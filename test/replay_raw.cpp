/* GNSS の生の記録（バイト列）を Receiver に流し、読み分けを確かめる。位置は出さない。
 *   replay_raw <ファイル> */
#include <stdio.h>
#include <stdlib.h>

#include "../firmware/src/core/alerts.h"
#include "../firmware/src/core/receiver.h"
#include "../firmware/src/core/timeutil.h"

static AlertList list;

int main(int argc, char **argv) {
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (!f) return 1;
    Receiver rx;
    rx.on_message = [](const Message &m, int) { list.add(m, 0, 1); };
    uint8_t buf[256];
    uint32_t total = 0;
    size_t n;
    srand(1);
    while ((n = fread(buf, 1, 1 + rand() % sizeof buf, f)) > 0) { /* いろいろな長さに切って渡す */
        total += (uint32_t)n;
        rx.feed(buf, (int)n, 1000 + total / 4);
    }
    Civil c = to_civil(rx.now(1000 + total / 4));
    printf("bytes %u, messages %u, crc_bad %u, line_bad %u, alerts %d, ack %d, version %s, time %04d-%02d-%02d %02d:%02d UTC\n",
           (unsigned)total, (unsigned)rx.messages, (unsigned)rx.crc_bad, (unsigned)rx.line_bad, list.size(), rx.acked,
           rx.version, c.year, c.month, c.day, c.hour, c.minute);
    for (const auto &s : rx.l1s)
        if (s.id) printf("L1S Q%02d %d dB\n", s.id, s.snr);
    return 0;
}
