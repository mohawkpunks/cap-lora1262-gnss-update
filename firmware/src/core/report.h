/* 電文を日本語にしたもの。画面はこれを見て描く（見た目の都合はここには入れない） */
#pragma once
#include <stdint.h>
#include <string>
#include <utility>
#include <vector>

#include "message.h"

enum class Kind : uint8_t {
    /* MT=43 気象庁の防災気象情報（番号は電文の「災害の種類」と同じ） */
    Eew = 1,
    Hypocenter = 2,
    Intensity = 3,
    Nankai = 4,
    Tsunami = 5,
    NwPacific = 6,
    Volcano = 8,
    AshFall = 9,
    Weather = 10,
    Flood = 11,
    Typhoon = 12,
    Marine = 14,
    /* MT=44 */
    LAlert = 32,
    JAlert,
    LocalGov,
    Outside,
    DcxUnknown,
    DcxNull, /* 中身なし（放送の空き） */
    Unknown = 63,
};

enum class Level : uint8_t { Normal, Warning, Urgent };

enum class LineKind : uint8_t {
    Text, /* 文 */
    Pair, /* 項目: 値 */
    Area, /* 地域 */
    Blank, /* すき間 */
};
struct Line {
    LineKind kind;
    std::string label, value;
};

struct Report {
    Kind kind = Kind::Unknown;
    Level level = Level::Normal;
    bool decoded = false;   /* 日本語にできた */
    bool training = false;  /* 訓練・試験 */
    bool cancelled = false; /* 取消・解除 */
    std::string name;       /* 種類の短い名前。例「海上」「Jアラート」 */
    std::string headline;   /* 一覧に出す 1 行 */
    std::string status;     /* 発表・訂正・取消・更新 など */
    std::string priority;   /* 最優先・優先・通常 */
    int64_t time = 0;       /* 発表時刻（UTC の秒）。分からなければ 0 */
    std::vector<Line> lines;

    void text(std::string s) { lines.push_back({LineKind::Text, "", std::move(s)}); }
    void pair(const char *k, std::string v) { lines.push_back({LineKind::Pair, k, std::move(v)}); }
    void area(std::string s) { lines.push_back({LineKind::Area, "", std::move(s)}); }
    void blank() { lines.push_back({LineKind::Blank, "", ""}); }
};

/* 南海トラフの情報は 1 つの文が何通にも分かれて届く。集めたページ */
struct NankaiPages {
    uint8_t text[63][18];
    uint64_t have; /* ページ p（1 から）があれば p-1 ビット目が 1 */
    int total;
    int count() const;
    bool complete() const { return total > 0 && count() == total; }
};
/* 南海トラフの電文のページ番号と総ページ数。置けない番号なら false */
bool nankai_page(const Message &m, int *page, int *total);
/* 同じ発表の一部か（発表時刻・区分・形態・情報の番号・総ページ数が同じ） */
bool nankai_same(const Message &a, const Message &b);
void nankai_put(NankaiPages *p, const Message &m);

/* 電文 → 日本語。now は受信したときの UTC の秒（年を決めるのに使う）。
 * 読めない電文も decoded=false で、種類と 16 進を入れて返す（捨てない） */
Report decode(const Message &m, int64_t now, const NankaiPages *pages = nullptr);

/* dcr.cpp：読めなければ理由を返す（読めたら空） */
std::string decode_dcr(const Message &m, int64_t now, const NankaiPages *pages, Report *r);

/* dcx.cpp：MT=44。下の部品は、確かめるため（test/）にも使う */
void decode_dcx(const Message &m, int64_t now, Report *r);
Kind dcx_kind(const Message &m);
/* 始まる時刻（A6・A7）。決められていなければ false */
bool dcx_onset(const Message &m, int64_t now, int64_t *t);
bool dcx_has_ellipse(const Message &m);
struct Ellipse {
    double lat, lon, major_km, minor_km, azimuth;
};
Ellipse dcx_ellipse(const Message &m);
std::vector<std::string> dcx_areas(const Message &m); /* 対象地域（EX1・EX9） */
std::string dcx_instruction(const Message &m);        /* 指示（A11） */

/* 時刻の書き方（日本時間）。"12月12日21時30分"・"12日21時30分" */
std::string jst_mdhm(int64_t t);
std::string jst_dhm(int64_t t);
