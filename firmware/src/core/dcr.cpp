/* MT=43：気象庁の防災気象情報（DCR）。
 * 項目の位置と文の書き方は azarashi 0.17.1（MIT、Copyright (c) 2022 NBTK）の decoders/qzss/dcr.py・reports/dcr.py を移した。
 * test/compare.py で azarashi の出す文と 1 文字ずつ比べている（並びや言い回しを変えるときは、画面の側で行う） */
#include <stdio.h>

#include "report.h"
#include "tables_gen.h"
#include "timeutil.h"

namespace {

std::string num(const char *fmt, int v) {
    char s[96];
    snprintf(s, sizeof s, fmt, v);
    return s;
}

struct Dcr {
    const Message &m;
    const NankaiPages *pages;
    Report &r;
    int64_t at; /* 発表時刻 */

    uint64_t f(int pos, int len) const { return m.bits(pos, len); }

    void report_time() { r.pair("発表時刻", jst_mdhm(at)); }

    /* 日・時・分（5+5+6 ビット）。月は発表時刻に近いほうにする。時刻でなければ番号を出す */
    std::string day_hour_min(int pos, const char *undefined) const {
        int d = (int)f(pos, 5), h = (int)f(pos + 5, 5), mi = (int)f(pos + 10, 6);
        if (d >= 1 && h <= 23 && mi <= 59) {
            Civil c = to_civil(at);
            int y = c.year, mo = c.month;
            if (d - c.day > 15) {
                if (--mo == 0) mo = 12, y--;
            } else if (c.day - d > 15) {
                if (++mo == 13) mo = 1, y++;
            }
            if (d <= days_in_month(y, mo)) return jst_dhm(to_epoch(y, mo, d, h, mi));
        }
        return fill_code(undefined, f(pos, 16));
    }

    /* 防災上の留意事項（3 つまで） */
    void notifications(int pos) {
        for (int i = 0; i < 3; i++) {
            uint64_t co = f(pos + i * 9, 9);
            if (co == 0) {
                if (i == 0) r.blank(); /* 元の文では、留意事項がなくても 1 行あく */
                break;
            }
            r.text(lookup(tbl::notification_on_disaster_prevention, co));
        }
    }

    std::string depth(int pos) const {
        int v = (int)f(pos, 9);
        if (v <= 500) return num("%dkm", v);
        if (v == 501) return "500kmより深い";
        if (v == 511) return "不明";
        return num("深さ(コード番号：%d)", v);
    }

    std::string magnitude(int pos, bool hypocenter) const {
        int v = (int)f(pos, 7);
        if (v >= 1 && v <= 100) return num("%d", v / 10) + num(".%d", v % 10);
        if (v == 101) return "10.0より大きい";
        if (v == 126 && hypocenter) return "不明(8.0より大きい)";
        if (v == 127) return "不明";
        return num("マグニチュード(コード番号：%d)", v);
    }

    std::string lat_lon(int pos) const {
        int ns = (int)f(pos, 1), ad = (int)f(pos + 1, 7), am = (int)f(pos + 8, 6), as = (int)f(pos + 14, 6);
        int ew = (int)f(pos + 20, 1), od = (int)f(pos + 21, 8), om = (int)f(pos + 29, 6), os = (int)f(pos + 35, 6);
        if (ad >= 90 || am >= 60 || as >= 60 || od >= 180 || om >= 60 || os >= 60)
            return fill_code("緯度・経度(コード番号：%d)", f(pos, 41));
        char s[128];
        snprintf(s, sizeof s, "%s%d度%d分%d秒 %s%d度%d分%d秒", ns ? "南緯" : "北緯", ad, am, as, ew ? "西経" : "東経", od,
                 om, os);
        return s;
    }

    /* 「〜 ほか2件」 */
    static std::string more(const std::string &first, int n) {
        return n > 1 ? first + num(" ほか%d件", n - 1) : first;
    }

    void eew() {
        r.text("緊急地震速報");
        notifications(53);
        r.blank();
        report_time();
        r.blank();
        const char *as = f(96, 9) == 10 && f(105, 7) == 10 ? "(仮定震源要素)" : "";
        std::string place = lookup(tbl::epicenter_and_hypocenter, f(112, 10));
        r.pair("震央地名", place);
        r.pair("地震発生時刻", day_hour_min(80, "地震発生時刻(コード番号：%d)"));
        r.pair("深さ", depth(96) + as);
        r.pair("マグニチュード", magnitude(105, false) + as);
        int ul = (int)f(126, 4);
        std::string lo = lookup(tbl::seismic_intensity_lower_limit, f(122, 4));
        std::string up = lookup(tbl::seismic_intensity_upper_limit, ul);
        r.pair("震度(下限)", lo);
        r.pair("震度(上限)", up);
        if (f(47, 3)) r.pair("長周期地震動階級(下限)", lookup(tbl::long_period_ground_motion_lower_limit, f(47, 3)));
        if (f(50, 3)) r.pair("長周期地震動階級(上限)", lookup(tbl::long_period_ground_motion_upper_limit, f(50, 3)));
        std::string areas;
        for (int i = 0; i < 80; i++)
            if (f(130 + i, 1)) areas += (areas.empty() ? "" : "、") + lookup(tbl::eew_forecast_region, i + 1);
        r.area(areas);
        /* 上限が「〜程度以上」や不明なら、下限のほうが手がかりになる */
        r.headline = place + " " + (ul == 11 ? lo + "以上" : ul > 11 ? lo : up);
    }

    void hypocenter() {
        r.text(day_hour_min(80, "地震発生時刻(コード番号：%d)") + "ころ、地震がありました。");
        notifications(53);
        r.blank();
        report_time();
        r.blank();
        std::string place = lookup(tbl::epicenter_and_hypocenter, f(112, 10)), mag = magnitude(105, true);
        r.pair("震央地名", place);
        r.pair("緯度・経度", lat_lon(122));
        r.pair("深さ", depth(96));
        r.pair("マグニチュード", mag);
        r.headline = place + " M" + mag;
    }

    void intensity() {
        r.text(day_hour_min(53, "地震発生時刻(コード番号：%d)") + "ころ、地震による強い揺れを感じました。");
        r.blank();
        report_time();
        int n = 0;
        std::string first;
        for (int i = 0; i < 16; i++) {
            int o = 69 + i * 9;
            if (f(o, 9) == 0) break;
            std::string s = lookup(tbl::seismic_intensity, f(o, 3)), p = lookup(tbl::prefecture, f(o + 3, 6));
            r.blank();
            r.pair("震度", s);
            r.area(p);
            if (n++ == 0) first = "震度" + s + " " + p;
        }
        r.headline = more(first, n);
    }

    /* 集めた文。UTF-8 として正しいところだけ残す（電文の 0 は文字なし） */
    static std::string join(const NankaiPages &p) {
        std::string raw, out;
        for (int i = 0; i < p.total; i++)
            for (uint8_t c : p.text[i])
                if (c) raw += (char)c;
        size_t i = 0;
        while (i < raw.size()) {
            uint8_t c = (uint8_t)raw[i];
            size_t n = c < 0x80                ? 1
                       : c >= 0xC2 && c < 0xE0 ? 2
                       : c >= 0xE0 && c < 0xF0 ? 3
                       : c >= 0xF0 && c < 0xF5 ? 4
                                               : 0;
            bool ok = n > 0 && i + n <= raw.size();
            for (size_t k = 1; ok && k < n; k++) {
                uint8_t d = (uint8_t)raw[i + k], lo = 0x80, hi = 0xBF;
                if (k == 1 && c == 0xE0) lo = 0xA0;
                if (k == 1 && c == 0xED) hi = 0x9F;
                if (k == 1 && c == 0xF0) lo = 0x90;
                if (k == 1 && c == 0xF4) hi = 0x8F;
                ok = d >= lo && d <= hi;
            }
            if (ok) out.append(raw, i, n);
            i += ok ? n : 1;
        }
        return out;
    }

    void nankai() {
        r.text("南海トラフ地震に関連する情報が発表されました。");
        r.blank();
        report_time();
        std::string info = lookup(tbl::information_serial_code, f(53, 4));
        r.pair("地震関連情報", info);
        int page, total;
        if (!nankai_page(m, &page, &total)) {
            r.text(fill_code("ページ番号・総ページ数(コード番号：%d)", f(201, 12)));
        } else if (pages && pages->complete()) {
            r.text(join(*pages));
        } else {
            char s[64];
            snprintf(s, sizeof s, "受信中 (%d) [%d/%d]", page, pages ? pages->count() : 1, total);
            r.text(s);
        }
        r.headline = info.substr(0, info.find("（"));
    }

    void tsunami() {
        int dw = (int)f(80, 4);
        std::string code = lookup(tbl::tsunami_warning_code, dw);
        r.text(code + "を発表しました。");
        notifications(53);
        r.blank();
        report_time();
        int n = 0;
        std::string first;
        for (int i = 0; i < 5; i++) {
            int o = 84 + i * 26;
            if (f(o, 26) == 0) break;
            std::string region = lookup(tbl::tsunami_forecast_region, f(o + 16, 10));
            r.blank();
            r.pair("津波到達予想時刻", arrival(o, false));
            r.pair("津波の高さ", lookup(tbl::tsunami_height, f(o + 12, 4)));
            r.area(region);
            if (n++ == 0) first = region;
        }
        r.headline = code + (n ? " " + more(first, n) : "");
        if (dw == 1 || dw == 2) r.cancelled = true; /* 津波なし・警報解除 */
    }

    /* 津波の到達予想時刻（日 1・時 5・分 6 ビット）。日は、発表の日か次の日か */
    std::string arrival(int pos, bool northwest) const {
        int d = (int)f(pos, 1), h = (int)f(pos + 1, 5), mi = (int)f(pos + 6, 6);
        if (h == 31 && mi == 63) return northwest ? "到達済み、または不明" : "津波到達中と推測";
        if (!northwest && d == 0 && h == 30 && mi == 62) return "該当情報なし";
        if (h > 23 || mi > 59) return fill_code("津波到達予想時刻(コード番号：%d)", f(pos, 12));
        Civil c = to_civil(at + d * 86400);
        return jst_dhm(to_epoch(c.year, c.month, c.day, h, mi));
    }

    /* 元の電文も azarashi も英語だけなので、ここの日本語はこのアプリの訳 */
    void northwest_pacific() {
        static const char *const kPotential[8] = {"津波の可能性はありません",
                                                  "太平洋の広い範囲で破壊的な津波の可能性があります",
                                                  "震源に近い地域で破壊的な津波の可能性があります",
                                                  "震源のごく近くで破壊的な津波の可能性があります",
                                                  "震源の近くで破壊的な津波の可能性は非常に小さいです",
                                                  nullptr,
                                                  nullptr,
                                                  "その他の津波発生の可能性"};
        int tp = (int)f(53, 3);
        std::string pot = kPotential[tp] ? kPotential[tp] : num("津波発生の可能性(コード番号：%d)", tp);
        r.text(pot);
        r.blank();
        report_time();
        for (int i = 0; i < 5; i++) {
            int o = 56 + i * 28;
            if (f(o, 28) == 0) break;
            int h = (int)f(o + 12, 9);
            const char *known = lookup_exact(tbl::northwest_pacific_tsunami_height_en, h);
            r.blank();
            r.pair("津波到達予想時刻", arrival(o, true));
            r.pair("津波の高さ", h == 508   ? std::string("10mより高い")
                                 : h == 509 ? std::string("巨大")
                                 : h == 510 ? std::string("高い")
                                 : h == 511 ? std::string("不明")
                                 : known    ? std::string(known)
                                            : num("津波の高さ(コード番号：%d)", h));
            r.area(lookup(tbl::coastal_region_en, f(o + 21, 7)));
        }
        r.headline = pot;
        if (tp == 0) r.cancelled = true;
    }

    void volcano() {
        r.text("火山に関連する情報をお知らせします。");
        r.blank();
        report_time();
        r.blank();
        std::string name = lookup(tbl::volcano_name, f(76, 12)), code = lookup(tbl::volcanic_warning_code, f(69, 7));
        r.pair("火山名", name);
        int du = (int)f(50, 3);
        if (du < 6) r.pair("日時", activity_time(du));
        r.pair("現象", code);
        r.blank();
        std::string areas;
        for (int i = 0; i < 5; i++) {
            uint64_t lg = f(88 + i * 23, 23);
            if (lg == 0) break;
            areas += (i ? "、" : "") + lookup(tbl::local_government, lg);
        }
        r.area(areas);
        r.headline = name + " " + code;
    }

    /* 火山の活動の時刻。du はあいまいさ（4：時まで、5：日まで正しい）。発表より前の、いちばん近い日にする */
    std::string activity_time(int du) const {
        int d = (int)f(53, 5), h = du <= 4 ? (int)f(58, 5) : 0, mi = du <= 3 ? (int)f(63, 6) : 0;
        if (d < 1 || h > 23 || mi > 59) return fill_code("日時(コード番号：%d)", f(53, 16));
        Civil c = to_civil(at);
        int y = c.year, mo = c.month;
        auto back = [&] {
            if (--mo == 0) mo = 12, y--;
        };
        if (d > c.day) back();
        while (d > days_in_month(y, mo)) back();
        if (du == 5) return num("%d月", mo) + num("%d日頃", d); /* 日だけのときは、元の日付のまま */
        int64_t t = to_epoch(y, mo, d, h, mi);
        if (du == 4) {
            Civil j = to_civil(t + JST);
            return num("%d月", j.month) + num("%d日", j.day) + num("%d時頃", j.hour);
        }
        return jst_mdhm(t) + (du ? "頃" : "");
    }

    void ash_fall() {
        r.text("降灰に関連する情報をお知らせします。");
        r.blank();
        report_time();
        r.blank();
        std::string type = lookup(tbl::ash_fall_warning_type, f(69, 2)), name = lookup(tbl::volcano_name, f(71, 12));
        r.text(type);
        r.pair("火山名", name);
        r.pair("日時", day_hour_min(53, "日時(コード番号：%d)"));
        for (int i = 0; i < 4; i++) {
            int o = 83 + i * 29;
            if (f(o, 29) == 0) break;
            r.blank();
            r.pair("基点時刻からの時間", lookup(tbl::expected_ash_fall_time, f(o, 3)));
            r.pair("現象", lookup(tbl::ash_fall_warning_code, f(o + 3, 3)));
            r.area(lookup(tbl::local_government, f(o + 6, 23)));
        }
        r.headline = name + " 降灰予報(" + type + ")";
    }

    void weather() {
        r.text("気象に関連する情報をお知らせします。");
        r.blank();
        report_time();
        std::string state = lookup(tbl::weather_warning_state, f(53, 3)), first;
        int n = 0;
        for (int i = 0; i < 6; i++) {
            int o = 56 + i * 24;
            if (f(o, 24) == 0) break;
            std::string w = lookup(tbl::weather_related_disaster_sub_category, f(o, 5));
            std::string a = lookup(tbl::weather_forecast_region, f(o + 5, 19));
            r.blank();
            r.pair("警報等情報要素", w + "(" + state + ")");
            r.area(a);
            if (n++ == 0) first = w + " " + a;
        }
        r.headline = more(first, n);
        if (f(53, 3) == 2) r.cancelled = true;
    }

    void flood() {
        r.text("河川の氾濫に関連する情報をお知らせします。");
        r.blank();
        report_time();
        std::string first;
        int n = 0;
        bool all_clear = true;
        for (int i = 0; i < 3; i++) {
            int o = 53 + i * 44;
            if (f(o, 44) == 0) break;
            std::string w = lookup(tbl::flood_warning_level, f(o, 4));
            std::string a = lookup(tbl::flood_forecast_region, f(o + 4, 40));
            r.blank();
            r.pair("警報レベル", w);
            r.area(a);
            all_clear = all_clear && f(o, 4) == 1;
            if (n++ == 0) first = w + " " + a;
        }
        r.headline = more(first, n);
        if (n && all_clear) r.cancelled = true;
    }

    void marine() {
        r.text("海上警報が発表されました。");
        r.blank();
        report_time();
        std::string first;
        int n = 0;
        bool all_clear = true;
        for (int i = 0; i < 8; i++) {
            int o = 53 + i * 19;
            if (f(o, 19) == 0) break;
            std::string w = lookup(tbl::marine_warning_code, f(o, 5));
            std::string a = lookup(tbl::marine_forecast_region, f(o + 5, 14));
            r.blank();
            r.pair("警報等情報要素", w);
            r.area(a);
            all_clear = all_clear && f(o, 5) == 0;
            if (n++ == 0) first = w + " " + a;
        }
        r.headline = more(first, n);
        if (n && all_clear) r.cancelled = true;
    }

    std::string wind(int pos, const char *undefined) const {
        int v = (int)f(pos, 7);
        if (v == 0) return "不明";
        return v >= 15 && v <= 105 ? num("%dm/s", v) : fill_code(undefined, v);
    }

    void typhoon() {
        r.text("台風解析・予報情報が発表されました。");
        r.blank();
        report_time();
        r.blank();
        int tn = (int)f(87, 7), pr = (int)f(143, 11), after = (int)f(80, 7);
        std::string no = tn >= 1 && tn <= 99 ? num("%d号", tn) : num("台風番号(コード番号：%d)", tn);
        std::string hpa = pr <= 1100 ? num("%dhPa", pr) : num("中心気圧(コード番号：%d)", pr);
        std::string type = lookup(tbl::typhoon_reference_time_type, f(69, 3));
        r.pair("台風番号", no);
        r.pair("基点時刻", day_hour_min(53, "基点時刻(コード番号：%d)"));
        r.pair("基点時刻分類", type);
        r.pair("情報の基点時刻(実況)からの経過時間", num("%d時間後", after));
        r.pair("大きさ", lookup(tbl::typhoon_scale_category, f(94, 4)));
        r.pair("強さ", lookup(tbl::typhoon_intensity_category, f(98, 4)));
        r.pair("緯度・経度", lat_lon(102));
        r.pair("中心気圧", hpa);
        r.pair("最大風速", wind(154, "最大風速(コード番号：%d)"));
        r.pair("最大瞬間風速", wind(161, "最大瞬間風速(コード番号：%d)"));
        r.headline = "台風" + no + " " + hpa + " " + (after ? num("%d時間後", after) : type);
    }
};

} // namespace

int NankaiPages::count() const {
    int n = 0;
    for (uint64_t v = have; v; v &= v - 1) n++;
    return n;
}

bool nankai_page(const Message &m, int *page, int *total) {
    *page = (int)m.bits(201, 6);
    *total = (int)m.bits(207, 6);
    return *page >= 1 && *total >= 1 && *page <= *total;
}

bool nankai_same(const Message &a, const Message &b) {
    return a.mt() == 43 && b.mt() == 43 && a.bits(14, 43) == b.bits(14, 43) && a.bits(207, 6) == b.bits(207, 6);
}

void nankai_put(NankaiPages *p, const Message &m) {
    int page, total;
    if (!nankai_page(m, &page, &total)) return;
    uint8_t t[18];
    for (int i = 0; i < 18; i++) t[i] = (uint8_t)m.bits(57 + i * 8, 8);
    uint64_t bit = 1ULL << (page - 1);
    bool differs = p->total != total;
    if (p->have & bit)
        for (int i = 0; i < 18; i++) differs = differs || p->text[page - 1][i] != t[i];
    if (differs) p->have = 0; /* 中身が変わった：集め直す */
    p->total = total;
    for (int i = 0; i < 18; i++) p->text[page - 1][i] = t[i];
    p->have |= bit;
}

std::string decode_dcr(const Message &m, int64_t now, const NankaiPages *pages, Report *r) {
    if (m.bits(214, 6) != 1) return "新しい版の電文です（このアプリは版1だけ読めます）";
    int rc = (int)m.bits(14, 3), dc = (int)m.bits(17, 4), it = (int)m.bits(41, 2);
    r->priority = lookup(tbl::report_classification, rc);
    r->training = rc == 7;
    r->level = rc == 1 ? Level::Urgent : rc == 2 ? Level::Warning : Level::Normal;
    const char *name = lookup_exact(tbl::disaster_category, dc);
    if (!name) return "知らない災害の種類です";
    r->name = name;
    r->kind = (Kind)dc;

    int mo = (int)m.bits(21, 4), d = (int)m.bits(25, 5), h = (int)m.bits(30, 5), mi = (int)m.bits(35, 6);
    if (mo < 1 || mo > 12 || d < 1 || h > 23 || mi > 59) return "発表時刻が正しくありません";
    Civil c = to_civil(now);
    int y = c.year;
    if (mo - c.month > 6) y--;
    else if (c.month - mo > 6) y++;
    if (mo == 2 && d == 29 && !is_leap(y)) { /* 受信した時刻にいちばん近い、うるう日 */
        int a = y - 1, b = y + 1;
        while (!is_leap(a)) a--;
        while (!is_leap(b)) b++;
        y = now - to_epoch(a, 2, 29, h, mi) <= to_epoch(b, 2, 29, h, mi) - now ? a : b;
    }
    if (d > days_in_month(y, mo)) return "発表時刻が正しくありません";
    r->time = to_epoch(y, mo, d, h, mi);
    r->status = lookup(tbl::information_type, it);

    Dcr x{m, pages, *r, r->time};
    switch (r->kind) {
        case Kind::Eew: x.eew(); break;
        case Kind::Hypocenter: x.hypocenter(); break;
        case Kind::Intensity: x.intensity(); break;
        case Kind::Nankai: x.nankai(); break;
        case Kind::Tsunami: x.tsunami(); break;
        case Kind::NwPacific: x.northwest_pacific(); break;
        case Kind::Volcano: x.volcano(); break;
        case Kind::AshFall: x.ash_fall(); break;
        case Kind::Weather: x.weather(); break;
        case Kind::Flood: x.flood(); break;
        case Kind::Typhoon: x.typhoon(); break;
        case Kind::Marine: x.marine(); break;
        default: return "対応していない災害の種類です";
    }
    if (it == 2) r->cancelled = true;
    if (r->headline.empty()) r->headline = r->name + "の情報";
    r->decoded = true;
    return "";
}
