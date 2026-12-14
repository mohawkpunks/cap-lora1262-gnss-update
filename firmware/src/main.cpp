/* 災危通報の受信アプリ（Cardputer ADV ＋ Cap LoRa-1262）。
 * core/ は機種によらない部分（解読・一覧・画面）で、PC のシミュレーター（sim/）とテスト（test/）でも使う。
 * hw/ は実機だけの部分。LoRa と外付けの画面のコードは入れない（G5 が LoRa の NSS と外付けの画面の CS を兼ねるため） */
#include <M5Cardputer.h>
#include <esp_heap_caps.h>

#include "core/ui.h"
#include "hw/gnss.h"
#include "hw/input.h"
#include "hw/store.h"

static AlertList g_alerts;
static Receiver g_rx;
static Ui g_ui(g_alerts, g_rx);
/* 画面はここで結びつけない（M5Cardputer の準備より先に作られることがあり、空の画面を指して落ちた） */
static lgfx::LGFX_Sprite g_canvas;

static void on_message(const Message &m, int sat) {
    uint32_t ms = millis();
    int64_t now = g_rx.time_known() ? g_rx.now(ms) : 0;
    Added a = g_alerts.add(m, now, ms);
    if (a == Added::New || a == Added::Page) g_ui.sd_ok = store_append(m, sat, now);
    if (a == Added::New) {
        printf("new: %s\n", m.hex().c_str());
        g_ui.on_new(ms);
    }
}

/* 確かめるための USB シリアルの命令：
 *   "stat"  受信の状態（位置は出さない）
 *   "$QZQSM,..."  その電文が届いたことにする（SD の記録にも残るので、本物の電文だけを使う） */
static void serial_command(const char *line) {
    uint32_t ms = millis();
    if (strcmp(line, "stat") == 0) {
        printf("stat: board %d nmea %d ver %s ack %d l1s %d msgs %u crc_bad %u line_bad %u alerts %d sd %d time %d heap %u\n",
               (int)M5.getBoard(), g_rx.last_nmea_ms && ms - g_rx.last_nmea_ms < 3000, g_rx.version, g_rx.acked,
               g_rx.best_l1s(ms), (unsigned)g_rx.messages, (unsigned)g_rx.crc_bad, (unsigned)g_rx.line_bad,
               g_alerts.size(), g_ui.sd_ok, g_rx.time_known(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
    } else if (line[0] == '$') {
        Message m;
        int sat = 0;
        if (message_from_nmea(line, &m, &sat) == Sentence::Ok && m.crc_ok()) on_message(m, sat);
        else printf("bad message\n");
    }
}

void setup() {
    store_quiet_lora(); /* 何よりも先に */
    input_begin();
    auto cfg = M5.config();
    cfg.serial_baudrate = 115200;
    cfg.internal_imu = false;
    cfg.internal_rtc = false;
    cfg.internal_mic = false;
    cfg.internal_spk = false;
    cfg.fallback_board = m5::board_t::board_M5CardputerADV;
    M5Cardputer.begin(cfg, true);
    store_quiet_lora(); /* 機種の自動判別が G5 を読むので、もう一度 */
    auto &lcd = M5Cardputer.Display;
    lcd.setRotation(1);
    lcd.setBrightness(96);
    g_canvas.setColorDepth(16);
    if (!g_canvas.createSprite(240, 135)) printf("no memory for the canvas\n");

    gnss_begin();
    g_rx.on_message = on_message;
    input_set_serial_hook(serial_command);
    g_ui.begin(millis());
    if (g_ui.draw(g_canvas, millis())) g_canvas.pushSprite(&M5Cardputer.Display, 0, 0);

    g_ui.sd_ok = store_begin();
    store_load(&g_alerts);
    serial_command("stat");
}

void loop() {
    uint32_t ms = millis();
    gnss_poll(g_rx, ms);

    KeyEvent e;
    while (input_poll(&e)) g_ui.key(e.code, ms);

    static uint32_t bat_ms;
    if (g_ui.battery < 0 || ms - bat_ms > 10000) {
        bat_ms = ms;
        g_ui.battery = M5.Power.getBatteryLevel();
    }
    if (g_ui.draw(g_canvas, ms)) g_canvas.pushSprite(&M5Cardputer.Display, 0, 0);
    delay(5);
}
