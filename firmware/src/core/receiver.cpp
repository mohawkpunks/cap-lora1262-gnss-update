#include "receiver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "timeutil.h"

const char kCmdTrackL1s[] = "$PCAS04,FF*29\r\n";
const uint8_t kCmdQzqsmOn[14] = {0xBA, 0xCE, 0x04, 0x00, 0x06, 0x01, 0x4E, 0x19, 0x01, 0x00, 0x52, 0x19, 0x07, 0x01};
const char kCmdVersion[] = "$PCAS06,0*1B\r\n";

bool version_ok(const char *v) {
    int a = 0, b = 0, c = 0, d = 0;
    if (sscanf(v, "V%d.%d.%d.%d", &a, &b, &c, &d) < 3) return false;
    if (a != 6) return a > 6;
    if (b != 3) return b > 3;
    return c >= 8;
}

void Receiver::feed(const uint8_t *data, int n, uint32_t now_ms) {
    if (now_ms == 0) now_ms = 1; /* 0 は「まだない」の意味に使う */
    for (int i = 0; i < n; i++) {
        uint8_t c = data[i];
        if (bin_len_ > 0) { /* バイナリの途中：BA CE 長さ2 種類2 中身 合計4 */
            if (bin_len_ == 1 && c != 0xCE) {
                bin_len_ = 0; /* BA のあとが違う：バイナリではなかった */
            } else {
                if (bin_len_ < (int)sizeof bin_) bin_[bin_len_] = c;
                bin_len_++;
                if (bin_len_ == 4) {
                    bin_total_ = (bin_[2] | bin_[3] << 8) + 10;
                    if (bin_total_ > 2100) bin_len_ = 0; /* こんなに長いものは来ない */
                }
                if (bin_len_ >= 4 && bin_len_ == bin_total_) {
                    if (bin_total_ <= (int)sizeof bin_) frame();
                    bin_len_ = 0;
                }
                continue;
            }
        }
        if (c == 0xBA) {
            bin_[0] = c;
            bin_len_ = 1;
            bin_total_ = 0;
            len_ = 0;
        } else if (c == '$') {
            buf_[0] = '$';
            len_ = 1;
        } else if (c == '\n' || c == '\r') {
            if (len_ > 0) {
                buf_[len_] = 0;
                len_ = 0;
                line(now_ms);
            }
        } else if (len_ > 0) {
            if (len_ < (int)sizeof buf_ - 1) buf_[len_++] = (char)c;
            else len_ = 0; /* 長すぎる行は捨てる */
        }
    }
}

void Receiver::frame() {
    int size = bin_[2] | bin_[3] << 8;
    if (size % 4) return;
    auto le = [&](int p) {
        return (uint32_t)bin_[p] | (uint32_t)bin_[p + 1] << 8 | (uint32_t)bin_[p + 2] << 16 | (uint32_t)bin_[p + 3] << 24;
    };
    uint32_t ck = ((uint32_t)bin_[5] << 24) + ((uint32_t)bin_[4] << 16) + (uint32_t)size;
    for (int p = 6; p < 6 + size; p += 4) ck += le(p);
    if (ck != le(6 + size)) return;
    /* 05 01 = ACK。中身の先頭 2 バイトが、返事をした命令の種類（06 01） */
    if (bin_[4] == 5 && bin_[5] == 1 && size >= 2 && bin_[6] == 6 && bin_[7] == 1) acked = true;
}

void Receiver::line(uint32_t now_ms) {
    if (!nmea_checksum_ok(buf_)) {
        line_bad++;
        return;
    }
    last_nmea_ms = now_ms;

    Message m;
    int sat = 0;
    Sentence s = message_from_nmea(buf_, &m, &sat);
    if (s != Sentence::NotQzqsm) {
        last_qzqsm_ms = now_ms;
        if (s == Sentence::Ok) {
            if (m.crc_ok()) {
                messages++;
                last_msg_ms = now_ms;
                if (on_message) on_message(m, sat);
            } else {
                crc_bad++;
            }
        } else if (s == Sentence::Bad) {
            line_bad++;
        }
        return;
    }

    /* "," で分ける（* から後ろは切る） */
    *strchr(buf_, '*') = 0;
    char *f[32];
    int n = 0;
    for (char *p = buf_; p && n < 32;) {
        f[n++] = p;
        p = strchr(p, ',');
        if (p) *p++ = 0;
    }
    const char *id = f[0];
    if (strlen(id) < 6) return;
    if (strcmp(id, "$GPTXT") == 0 && n >= 5) {
        if (strncmp(f[4], "SW=", 3) == 0 && n >= 6) snprintf(version, sizeof version, "%s", f[5]);
    } else if (strcmp(id + 3, "RMC") == 0 && n >= 10) {
        fix = f[2][0] == 'A';
        if (fix && strlen(f[1]) >= 6 && strlen(f[9]) == 6) {
            long t = atol(f[1]), d = atol(f[9]);
            int y = 2000 + (int)(d % 100), mo = (int)(d / 100 % 100), day = (int)(d / 10000);
            if (y >= 2026 && mo >= 1 && mo <= 12 && day >= 1 && day <= days_in_month(y, mo)) {
                epoch_ = to_epoch(y, mo, day, (int)(t / 10000), (int)(t / 100 % 100), (int)(t % 100));
                epoch_ms_ = now_ms;
            }
        }
    } else if (strcmp(id + 3, "GGA") == 0 && n >= 8) {
        used_sats = atoi(f[7]);
    } else if (strcmp(id, "$GQGSV") == 0) {
        gsv(f, n, now_ms);
    }
}

/* $GQGSV,全体,番号,衛星数,{衛星,仰角,方位,強さ}...,信号。信号 4 が L1S */
void Receiver::gsv(char **f, int n, uint32_t now_ms) {
    if (n % 4 != 1 || strcmp(f[n - 1], "4") != 0) return;
    for (int i = 4; i + 3 < n - 1; i += 4) {
        int id = atoi(f[i]), snr = atoi(f[i + 3]), slot = -1;
        for (int k = 0; k < kSats; k++)
            if (l1s[k].id == id) slot = k;
        for (int k = 0; slot < 0 && k < kSats; k++)
            if (l1s[k].id == 0 || now_ms - l1s[k].ms > 10000) slot = k;
        if (slot >= 0) l1s[slot] = {id, snr, now_ms};
    }
}

int Receiver::best_l1s(uint32_t now_ms) const {
    int best = 0;
    for (const auto &s : l1s)
        if (s.id && now_ms - s.ms < 5000 && s.snr > best) best = s.snr;
    return best;
}

int64_t Receiver::now(uint32_t now_ms) const {
    /* 時刻がまだのときは、年を決めるためのおおよその値（このアプリを作った日） */
    if (!epoch_) return to_epoch(2026, 12, 12);
    return epoch_ + (now_ms - epoch_ms_) / 1000;
}
