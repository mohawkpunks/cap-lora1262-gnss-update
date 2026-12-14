// fw_bridge: AT6668 (Cap LoRa-1262) ファームウェア更新用の完全素通しブリッジ
//
//   PC (GnssToolKit3) <-> USB CDC <-> ESP32-S3 <-> UART1 (RX=G15 / TX=G13) <-> AT6668
//
// - USB には中継データ以外を1バイトも出さない。状態は画面だけに表示する。
// - PC 側の速度変更に UART を追従させる。変更より前に届いたデータは、
//   必ず古い速度で送り切ってから切り替える (Change::boundary)。
// - DTR/RTS は表示するだけ。リセットには使わない。DTR がオフでも中継する。
// - LoRa (SX1262) のピンには触れない。画面も自動判別を使わず直接指定する。
//
// 標準の USBCDC クラスを使わない理由 (arduino-esp32 4.0.0 のソースで確認):
//   1. 受信キューが満杯だと約10msで残りを捨てる。更新データが欠けるおそれがある。
//   2. DTR がオフの間は write() が何も送らない。
//   3. 速度変更の通知が別キュー経由で、データとの前後関係が分からなくなる。
// ここでは TinyUSB を直接使う。読み取らない間は USB が自動で PC を待たせる。
//
// ビルド: USBMode=default (USB-OTG / TinyUSB), CDCOnBoot=default (Disabled)

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include "USB.h"
#include "driver/uart.h"
#include "esp32-hal-tinyusb.h"
#include "esp_system.h"

#if ARDUINO_USB_MODE || ARDUINO_USB_CDC_ON_BOOT
#error "Build with USBMode=default,CDCOnBoot=default"
#endif

static const char *VERSION = "1.0";

static const uart_port_t GNSS_UART = UART_NUM_1;
static const int PIN_RX = 15;
static const int PIN_TX = 13;
static const uint32_t INITIAL_BAUD = 115200;
static const int UART_RX_BUF = 32768;
static const uint32_t USB_STALL_MS = 1000;  // PC が読まないと判断するまでの時間

// ---------------------------------------------------------------- 共有状態

struct Change {
  uint32_t boundary;  // この累計バイト数までは古い速度で送る
  cdc_line_coding_t lc;
};
struct History {
  uint32_t ms, from, to;
  bool ok;
};

static const int MAX_CHANGES = 16;
static const int MAX_HISTORY = 4;

static SemaphoreHandle_t rxMutex;  // consumed と changes[] を守る
static uint32_t consumed = 0;      // USB から取り出した累計 (境界の計算用)
static Change changes[MAX_CHANGES];
static int changeCount = 0;
static cdc_line_coding_t lastRequested = {INITIAL_BAUD, 0, 0, 8};

static portMUX_TYPE histMux = portMUX_INITIALIZER_UNLOCKED;
static History history[MAX_HISTORY];
static uint32_t historyTotal = 0;

static TaskHandle_t toGnssTask, toPcTask;
static QueueHandle_t uartEvents;

static volatile uint32_t curBaud = INITIAL_BAUD;
static volatile uint32_t bytesToPc = 0, bytesToGnss = 0;
static volatile uint32_t uartLost = 0, frameErrors = 0, usbDiscarded = 0;
static volatile uint32_t lineStateChanges = 0;
static volatile bool dtrNow = false, rtsNow = false, dtrRose = false;

// ------------------------------------------------- TinyUSB からの通知
// すべて USB タスクから、バス上で起きた順番どおりに呼ばれる。

static uint16_t loadCdcDescriptor(uint8_t *dst, uint8_t *itf) {
  uint8_t str = tinyusb_add_string_descriptor("GNSS FW Bridge");
  uint8_t d[TUD_CDC_DESC_LEN] = {
    TUD_CDC_DESCRIPTOR(*itf, str, 0x85, CFG_TUD_ENDPOINT_SIZE, 0x03, 0x84, CFG_TUD_ENDPOINT_SIZE)
  };
  *itf += 2;
  memcpy(dst, d, sizeof(d));
  return sizeof(d);
}

extern "C" void tud_cdc_rx_cb(uint8_t itf) {
  if (toGnssTask) xTaskNotifyGive(toGnssTask);
}

extern "C" void tud_cdc_tx_complete_cb(uint8_t itf) {
  if (toPcTask) xTaskNotifyGive(toPcTask);
}

extern "C" void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
  if (dtr != dtrNow || rts != rtsNow) lineStateChanges = lineStateChanges + 1;
  if (dtr && !dtrNow) dtrRose = true;
  dtrNow = dtr;
  rtsNow = rts;
}

extern "C" void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *lc) {
  xSemaphoreTake(rxMutex, portMAX_DELAY);
  if (memcmp(lc, &lastRequested, sizeof(*lc)) != 0) {
    lastRequested = *lc;
    uint32_t boundary = consumed + tud_cdc_n_available(0);
    if (changeCount > 0 && changes[changeCount - 1].boundary == boundary) {
      changes[changeCount - 1].lc = *lc;  // 間にデータが無いので最後の指定だけでよい
    } else {
      if (changeCount == MAX_CHANGES) changeCount--;  // 通常は起こらない
      changes[changeCount++] = {boundary, *lc};
    }
  }
  xSemaphoreGive(rxMutex);
  if (toGnssTask) xTaskNotifyGive(toGnssTask);
}

// ---------------------------------------------------------------- PC -> GNSS

static bool applyLineCoding(const cdc_line_coding_t &lc) {
  // 呼び出し元が書いた分は UART の FIFO に入り終えている。線に出切るまで待つ。
  uart_wait_tx_done(GNSS_UART, portMAX_DELAY);

  bool ok = lc.bit_rate >= 1200 && lc.bit_rate <= 2000000
            && uart_set_baudrate(GNSS_UART, lc.bit_rate) == ESP_OK;
  if (lc.data_bits >= 5 && lc.data_bits <= 8) {
    uart_set_word_length(GNSS_UART, (uart_word_length_t)(lc.data_bits - 5));
  }
  uart_set_parity(GNSS_UART, lc.parity == 1   ? UART_PARITY_ODD
                             : lc.parity == 2 ? UART_PARITY_EVEN
                                              : UART_PARITY_DISABLE);
  uart_set_stop_bits(GNSS_UART, lc.stop_bits == 2   ? UART_STOP_BITS_2
                                : lc.stop_bits == 1 ? UART_STOP_BITS_1_5
                                                    : UART_STOP_BITS_1);
  portENTER_CRITICAL(&histMux);
  history[historyTotal % MAX_HISTORY] = {(uint32_t)millis(), curBaud, lc.bit_rate, ok};
  historyTotal++;
  portEXIT_CRITICAL(&histMux);
  if (ok) curBaud = lc.bit_rate;
  return ok;
}

static void toGnssLoop(void *) {
  uint8_t buf[64];
  for (;;) {
    bool apply = false;
    cdc_line_coding_t lc;
    uint32_t n = 0;

    xSemaphoreTake(rxMutex, portMAX_DELAY);
    uint32_t limit = sizeof(buf);
    if (changeCount > 0) {
      uint32_t before = changes[0].boundary - consumed;
      if (before == 0) {
        apply = true;
        lc = changes[0].lc;
        changeCount--;
        memmove(&changes[0], &changes[1], changeCount * sizeof(Change));
      } else if (before < limit) {
        limit = before;
      }
    }
    if (!apply) {
      n = tud_cdc_n_available(0) ? tud_cdc_n_read(0, buf, limit) : 0;
      consumed += n;
    }
    xSemaphoreGive(rxMutex);

    if (apply) {
      applyLineCoding(lc);
    } else if (n > 0) {
      uart_write_bytes(GNSS_UART, buf, n);  // FIFO に入り切るまで待つ
      bytesToGnss = bytesToGnss + n;
    } else {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
    }
  }
}

// ---------------------------------------------------------------- GNSS -> PC

static bool usbStalled = false;

static void sendToPc(const uint8_t *data, uint32_t n) {
  uint32_t start = millis();
  while (n > 0) {
    uint32_t space = tud_mounted() ? tud_cdc_n_write_available(0) : 0;
    if (space > 0) {
      uint32_t w = tud_cdc_n_write(0, data, space < n ? space : n);
      tud_cdc_n_write_flush(0);
      data += w;
      n -= w;
      bytesToPc = bytesToPc + w;
      usbStalled = false;
      start = millis();
      continue;
    }
    // PC 側でポートが開かれていないときは溜め込まずに捨てる (通常の変換器と同じ)。
    if (usbStalled || millis() - start > USB_STALL_MS) {
      usbStalled = true;
      usbDiscarded = usbDiscarded + n;
      return;
    }
    tud_cdc_n_write_flush(0);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2));
  }
}

static void toPcLoop(void *) {
  static uint8_t buf[512];
  for (;;) {
    uart_event_t ev;
    TickType_t wait = pdMS_TO_TICKS(10);
    while (xQueueReceive(uartEvents, &ev, wait) == pdTRUE) {
      wait = 0;
      if (ev.type == UART_FIFO_OVF || ev.type == UART_BUFFER_FULL) uartLost = uartLost + 1;
      if (ev.type == UART_FRAME_ERR || ev.type == UART_PARITY_ERR) frameErrors = frameErrors + 1;
    }

    // ポートが閉じていた間の古い残りを消し、数え直す。
    // usbStalled のときだけ行うので、通信中に DTR が動いてもデータは消えない。
    if (dtrRose) {
      dtrRose = false;
      if (usbStalled) {
        tud_cdc_n_write_clear(0);
        bytesToPc = 0;
        bytesToGnss = 0;
        usbDiscarded = 0;
      }
    }

    size_t len = 0;
    while (uart_get_buffered_data_len(GNSS_UART, &len) == ESP_OK && len > 0) {
      int n = uart_read_bytes(GNSS_UART, buf, len < sizeof(buf) ? len : sizeof(buf), 0);
      if (n <= 0) break;
      sendToPc(buf, n);
    }
  }
}

// ---------------------------------------------------------------- 画面

class Lcd : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel;
  lgfx::Bus_SPI bus;

public:
  Lcd() {
    auto b = bus.config();
    b.spi_host = SPI3_HOST;
    b.freq_write = 40000000;
    b.spi_3wire = true;
    b.pin_sclk = 36;
    b.pin_mosi = 35;
    b.pin_miso = -1;
    b.pin_dc = 34;
    bus.config(b);
    panel.setBus(&bus);
    auto p = panel.config();
    p.pin_cs = 37;
    p.pin_rst = 33;
    p.pin_busy = -1;
    p.panel_width = 135;
    p.panel_height = 240;
    p.offset_x = 52;
    p.offset_y = 40;
    p.offset_rotation = 1;
    p.invert = true;
    p.readable = false;
    p.bus_shared = false;
    panel.config(p);
    setPanel(&panel);
  }
};

static Lcd lcd;
static lgfx::LGFX_Sprite canvas(&lcd);
static bool canvasOk = false;
static const int PIN_BACKLIGHT = 38;

static const char *resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "電源ON";
    case ESP_RST_BROWNOUT: return "電圧低下!";
    case ESP_RST_PANIC: return "異常停止!";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_SW: return "ソフト";
    default: return "リセット";
  }
}

static void draw() {
  if (!canvasOk) return;
  canvas.fillScreen(TFT_BLACK);
  canvas.setCursor(0, 0);
  canvas.setTextColor(TFT_CYAN);
  canvas.printf("更新用ブリッジ v%s  %s\n", VERSION, resetReason());
  canvas.setTextColor(TFT_WHITE);
  canvas.printf("起動から %lu 秒   USB:%s\n", (unsigned long)(millis() / 1000),
                tud_mounted() ? "接続" : "なし");
  canvas.setTextColor(TFT_YELLOW);
  canvas.printf("速度 %lu   DTR:%d RTS:%d (%lu回)\n", (unsigned long)curBaud, dtrNow, rtsNow,
                (unsigned long)lineStateChanges);
  canvas.setTextColor(TFT_GREEN);
  canvas.printf("GNSS→PC %lu\n", (unsigned long)bytesToPc);
  canvas.printf("PC→GNSS %lu\n", (unsigned long)bytesToGnss);
  canvas.setTextColor(uartLost ? TFT_RED : TFT_LIGHTGREY);
  canvas.printf("欠け:%lu 波形異常:%lu 未読破棄:%lu\n", (unsigned long)uartLost,
                (unsigned long)frameErrors, (unsigned long)usbDiscarded);

  History h[MAX_HISTORY];
  portENTER_CRITICAL(&histMux);
  uint32_t total = historyTotal;
  memcpy(h, history, sizeof(h));
  portEXIT_CRITICAL(&histMux);
  canvas.setTextColor(TFT_ORANGE);
  canvas.printf("速度変更 %lu回\n", (unsigned long)total);
  for (uint32_t i = 0; i < MAX_HISTORY && i < total; i++) {
    const History &e = h[(total - 1 - i) % MAX_HISTORY];
    canvas.printf(" %lu秒 %lu→%lu%s\n", (unsigned long)(e.ms / 1000), (unsigned long)e.from,
                  (unsigned long)e.to, e.ok ? "" : " 失敗");
  }
  canvas.pushSprite(0, 0);
}

// ---------------------------------------------------------------- 起動

void setup() {
  rxMutex = xSemaphoreCreateMutex();

  uart_config_t cfg = {};
  cfg.baud_rate = INITIAL_BAUD;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_XTAL;
  // 送信バッファは0。uart_write_bytes が戻った時点で FIFO に入り切っているようにする。
  ESP_ERROR_CHECK(uart_driver_install(GNSS_UART, UART_RX_BUF, 0, 64, &uartEvents, 0));
  ESP_ERROR_CHECK(uart_param_config(GNSS_UART, &cfg));
  ESP_ERROR_CHECK(uart_set_pin(GNSS_UART, PIN_TX, PIN_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
  uart_set_rx_full_threshold(GNSS_UART, 48);
  uart_set_rx_timeout(GNSS_UART, 3);

  // ダウンロードモード (PID 1001) と見分けられるように PID を変える。
  USB.VID(0x303A);
  USB.PID(0x1002);
  USB.productName("GNSS FW Bridge");
  tinyusb_enable_interface(USB_INTERFACE_CDC, TUD_CDC_DESC_LEN, loadCdcDescriptor);
  USB.begin();

  // USB の初期化後に中継を始める。それまでの GNSS 出力は UART のバッファに溜まる。
  xTaskCreatePinnedToCore(toGnssLoop, "toGnss", 4096, nullptr, 10, &toGnssTask, 0);
  xTaskCreatePinnedToCore(toPcLoop, "toPc", 4096, nullptr, 11, &toPcTask, 0);

  // 画面は最後。失敗しても中継は動き続ける。
  lcd.init();
  pinMode(PIN_BACKLIGHT, OUTPUT);
  digitalWrite(PIN_BACKLIGHT, HIGH);
  canvas.setColorDepth(8);
  canvasOk = canvas.createSprite(240, 135) != nullptr;
  canvas.setFont(&fonts::lgfxJapanGothicP_12);
  canvas.setTextWrap(false);
}

void loop() {
  draw();
  delay(400);
}
