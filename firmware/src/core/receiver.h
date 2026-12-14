/* GNSS から届くバイトの列を読み分ける。NMEA の行と、CASIC のバイナリ（命令への返事）が混ざって届く。
 * 緯度・経度は読まない・持たない（位置を画面や記録に残さない約束）。時刻・衛星の強さ・災危通報だけを取り出す */
#pragma once
#include <stdint.h>

#include "message.h"

struct L1sSat {
    int id;       /* NMEA の衛星番号（2 など） */
    int snr;      /* いまの強さ（dB-Hz）。0 は受からず */
    uint32_t ms;  /* 最後に見えた時刻 */
};

class Receiver {
public:
    /* CRC の合った電文が届いたら呼ばれる */
    void (*on_message)(const Message &m, int sat) = nullptr;

    void feed(const uint8_t *data, int n, uint32_t now_ms);

    /* 受信の状態（画面に出す） */
    uint32_t last_nmea_ms = 0;  /* 正しい NMEA の行が最後に届いた時刻。0 なら一度もない */
    uint32_t last_qzqsm_ms = 0; /* $QZQSM（空も含む）が最後に届いた時刻 */
    uint32_t last_msg_ms = 0;   /* 電文が最後に届いた時刻 */
    uint32_t messages = 0, crc_bad = 0, line_bad = 0;
    bool acked = false;         /* $QZQSM を出す命令に ACK が返った */
    char version[24] = "";      /* 例 "V6.3.8.0" */
    int used_sats = 0;          /* 測位に使っている衛星の数 */
    bool fix = false;           /* 測位できている（時刻を信じてよい） */

    static const int kSats = 4;
    L1sSat l1s[kSats] = {};     /* みちびきの L1S（$GQGSV の信号 4） */
    int best_l1s(uint32_t now_ms) const;

    /* 時計（UTC の秒）。GNSS の時刻に合わせて、あとは ms で進める */
    bool time_known() const { return epoch_ != 0; }
    int64_t now(uint32_t now_ms) const;

private:
    void line(uint32_t now_ms);
    void frame();
    void gsv(char **f, int n, uint32_t now_ms);

    char buf_[160];
    int len_ = 0;
    uint8_t bin_[64]; /* 返事は短い。長いバイナリは中身を捨てて長さだけ数える */
    int bin_len_ = 0, bin_total_ = 0;
    int64_t epoch_ = 0;
    uint32_t epoch_ms_ = 0;
};

/* 起動のたびに送る命令（保存はしない。$PCAS00 は送らない約束） */
extern const char kCmdTrackL1s[];     /* L1S の追尾を有効にする */
extern const uint8_t kCmdQzqsmOn[14]; /* $QZQSM を出す */
extern const char kCmdVersion[];      /* 版を聞く */
/* 災危通報を受けられる版か（V6.3.8.0 以上） */
bool version_ok(const char *v);
