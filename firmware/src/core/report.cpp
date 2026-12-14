#include "report.h"

#include <stdio.h>

#include "timeutil.h"

std::string jst_mdhm(int64_t t) {
    Civil c = to_civil(t + JST);
    char s[64];
    snprintf(s, sizeof s, "%d月%d日%d時%d分", c.month, c.day, c.hour, c.minute);
    return s;
}

std::string jst_dhm(int64_t t) {
    Civil c = to_civil(t + JST);
    char s[64];
    snprintf(s, sizeof s, "%d日%d時%d分", c.day, c.hour, c.minute);
    return s;
}

Report decode(const Message &m, int64_t now, const NankaiPages *pages) {
    Report r;
    std::string why;
    int mt = m.mt();
    if (mt == 43) {
        why = decode_dcr(m, now, pages, &r);
    } else if (mt == 44) {
        decode_dcx(m, now, &r);
    } else {
        why = "この種類の電文には対応していません";
    }
    if (!why.empty()) { /* 読めなくても、種類と 16 進を出す */
        r.decoded = false;
        r.lines.clear();
        if (r.name.empty()) r.name = "不明";
        r.headline = "読めない電文（" + r.name + "）";
        r.text(why);
        r.blank();
        char s[16];
        snprintf(s, sizeof s, "%d", mt);
        r.pair("電文の種類（MT）", s);
        r.text(m.hex());
    }
    return r;
}
