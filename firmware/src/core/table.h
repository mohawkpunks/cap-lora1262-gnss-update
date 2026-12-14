/* コード表（番号 → 名前）。中身は tables_gen.cpp（tools/gen_tables.py が azarashi から作る） */
#pragma once
#include <stdint.h>
#include <string>

struct Entry {
    uint64_t code;
    const char *text;
};
struct Table {
    const Entry *e; /* code の小さい順 */
    int n;
    const char *undefined; /* 表にない番号のときの書き方（%d に番号が入る）。nullptr なら名前なし */
    const Entry *prefix;   /* 表にない番号を、上の桁で「北海道の市町村(…)」のように呼ぶ表 */
    int prefix_n;
    uint64_t prefix_div;
};

/* 番号の名前。表になければ undefined の書き方で返す（捨てない） */
std::string lookup(const Table &t, uint64_t code);
/* 表にある名前。なければ nullptr */
const char *lookup_exact(const Table &t, uint64_t code);
/* "%d" を番号に置き換える */
std::string fill_code(const char *fmt, uint64_t code);
