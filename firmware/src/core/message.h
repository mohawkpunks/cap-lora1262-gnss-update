/* 災危通報の電文 1 つ（250 ビット）。$QZQSM の行から取り出し、CRC を確かめる */
#pragma once
#include <stdint.h>
#include <string>

struct Message {
    uint8_t b[32]; /* 先頭 250 ビットが電文。残りは 0 */

    /* pos ビット目から len ビット（64 まで）を数として読む */
    uint64_t bits(int pos, int len) const {
        uint64_t v = 0;
        for (int i = pos; i < pos + len; i++) v = v << 1 | (b[i >> 3] >> (7 - (i & 7)) & 1);
        return v;
    }
    int mt() const { return (int)bits(8, 6); }
    bool crc_ok() const;
    /* 同じ知らせか。衛星・プリアンブル・版・CRC・衛星の指定（MT=44）は見ない */
    bool same_content(const Message &o) const;
    std::string hex() const; /* 63 文字 */
};

/* 16 進 63 文字 → 電文。形が違えば false */
bool message_from_hex(const char *hex, int len, Message *out);
/* "$QZQSM,56,<63 文字>*CS"。Empty は「この 1 秒は届かなかった」の行 */
enum class Sentence { NotQzqsm, Bad, Empty, Ok };
Sentence message_from_nmea(const char *line, Message *out, int *sat);
/* "$....*CS" のチェックサムが合うか */
bool nmea_checksum_ok(const char *line);
