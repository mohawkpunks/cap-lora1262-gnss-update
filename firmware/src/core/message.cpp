#include "message.h"

#include <stdlib.h>
#include <string.h>

bool Message::crc_ok() const {
    uint32_t crc = 0;
    for (int i = 0; i < 226; i++) {
        uint32_t top = (crc >> 23 ^ (uint32_t)bits(i, 1)) & 1;
        crc = crc << 1 & 0xFFFFFF;
        if (top) crc ^= 0x864CFB;
    }
    return crc == bits(226, 24);
}

bool Message::same_content(const Message &o) const {
    int m = mt();
    if (m != o.mt()) return false;
    int from = m == 44 ? 24 : 14; /* MT=44 の 14〜23 ビットは「どの衛星が送るか」なので見ない */
    for (int p = from; p < 214; p += 50) {
        int n = 214 - p < 50 ? 214 - p : 50;
        if (bits(p, n) != o.bits(p, n)) return false;
    }
    return true;
}

std::string Message::hex() const {
    static const char d[] = "0123456789ABCDEF";
    std::string s;
    for (int i = 0; i < 63; i++) s += d[bits(i * 4, 4)];
    return s;
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool message_from_hex(const char *hex, int len, Message *out) {
    if (len != 63) return false;
    memset(out->b, 0, sizeof out->b);
    for (int i = 0; i < 63; i++) {
        int v = hexval(hex[i]);
        if (v < 0) return false;
        out->b[i / 2] |= (uint8_t)(i % 2 ? v : v << 4);
    }
    out->b[31] &= 0xC0; /* 250 ビットより後ろは詰め物 */
    return true;
}

bool nmea_checksum_ok(const char *line) {
    if (line[0] != '$') return false;
    uint8_t x = 0;
    const char *p = line + 1;
    for (; *p && *p != '*'; p++) x ^= (uint8_t)*p;
    if (*p != '*') return false;
    int h = hexval(p[1]), l = h < 0 ? -1 : hexval(p[2]);
    return l >= 0 && !p[3] && (h << 4 | l) == x;
}

Sentence message_from_nmea(const char *line, Message *out, int *sat) {
    if (strncmp(line, "$QZQSM,", 7) != 0) return Sentence::NotQzqsm;
    if (!nmea_checksum_ok(line)) return Sentence::Bad;
    const char *p = line + 7, *comma = strchr(p, ',');
    if (!comma) return Sentence::Bad;
    const char *hex = comma + 1, *star = strchr(hex, '*');
    if (star == hex) return Sentence::Empty;
    *sat = atoi(p);
    return message_from_hex(hex, (int)(star - hex), out) ? Sentence::Ok : Sentence::Bad;
}
