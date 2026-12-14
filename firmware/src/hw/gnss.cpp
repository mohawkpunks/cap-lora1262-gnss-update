#include "gnss.h"

#include <Arduino.h>

namespace {
constexpr int kRx = 15, kTx = 13;
uint32_t g_next; /* 次に命令を送ってよい時刻 */
int g_step;
} // namespace

void gnss_begin() {
    Serial1.setRxBufferSize(16384); /* 画面や SD に時間がかかっても 1 秒あまりためておける */
    Serial1.begin(115200, SERIAL_8N1, kRx, kTx);
}

void gnss_poll(Receiver &rx, uint32_t ms) {
    static uint8_t buf[512];
    while (int n = Serial1.available()) {
        n = Serial1.read(buf, n < (int)sizeof buf ? n : sizeof buf);
        if (n <= 0) break;
        rx.feed(buf, n, ms);
    }

    /* 有効化の命令は、GNSS の電源を切ると消える。起動のときと、$QZQSM の行（届かない秒も空の行が出る）が
     * 20 秒とだえたときに送る。GNSS に保存はしない（$PCAS00 は送らない約束） */
    if (!rx.last_nmea_ms || ms - rx.last_nmea_ms > 3000) return; /* GNSS がいない */
    if ((int32_t)(ms - g_next) < 0) return;
    bool quiet = !rx.last_qzqsm_ms || ms - rx.last_qzqsm_ms > 20000;
    if (g_step == 0 && !quiet && rx.version[0]) {
        g_next = ms + 1000;
        return;
    }
    switch (g_step) {
        case 0:
            rx.acked = false;
            Serial1.print(kCmdTrackL1s);
            break;
        case 1: Serial1.write(kCmdQzqsmOn, sizeof kCmdQzqsmOn); break;
        case 2: Serial1.print(kCmdVersion); break;
        default:
            printf("gnss: ack %s, version %s\n", rx.acked ? "ok" : "none", rx.version[0] ? rx.version : "?");
            break;
    }
    g_next = ms + (g_step == 3 ? 10000 : 1000);
    g_step = (g_step + 1) % 4;
}
