/* MT=44：拡張メッセージ（DCX：L アラート・J アラート・自治体・海外の機関）。
 * 項目の位置は azarashi 0.17.1（MIT、Copyright (c) 2022 NBTK）の decoders/qzss/dcx.py・reports/dcx.py に合わせた。
 * 災害の種類などの日本語は、元の仕様が英語だけなので、このアプリの訳。
 * A17・A18（種類ごとの細かい数字）は日本語にせず、付いていることだけ出す */
#include <math.h>
#include <stdio.h>

#include "report.h"
#include "tables_gen.h"
#include "timeutil.h"

namespace {

/* 災害の種類（A4）。番号は CAMF の表の順 */
const char *const kHazard[114] = {
    "指定なし", "空襲", "ITシステムへの攻撃", "核兵器による攻撃", "生物災害", "化学災害", "爆発物の危険", "隕石の衝突",
    "ミサイル攻撃", "原子力災害", "原子力発電所の事故", "放射線災害", "人工衛星などの落下物", "サイレンの試験", "酸性雨",
    "大気汚染", "飲み水の汚染", "ガス漏れ", "海の汚染", "騒音", "害虫の大量発生", "川の汚染", "浮遊粉じん", "紫外線",
    "大火災", "消防隊の出動", "火災によるガス", "林野火災", "煙・ガス", "悪臭", "火災の危険", "建物・工場の火災", "降灰",
    "雪崩の危険", "地割れ・陥没", "土石流", "地震", "磁気嵐・太陽嵐", "氷河の崩落", "地すべり・がけ崩れ", "溶岩流",
    "火砕流", "雪の吹きだまり", "高波", "津波", "火山泥流", "火山の噴火", "暴風・波浪・高潮", "動物の感染症",
    "食品の安全情報", "健康への危険", "感染症の世界的流行", "害虫・害獣の発生", "感染の危険", "建物の倒壊",
    "緊急通報番号の障害", "ガスの供給停止", "ITシステムの障害", "停電", "下水の流出", "電話の障害", "路面の凍結",
    "沿岸の浸水", "寒波", "広域の暴風（デレチョ）", "干ばつ", "砂じん嵐", "流氷・氷山", "洪水", "濃霧", "ひょう", "熱波",
    "雷", "花粉", "大雨", "暴風雪", "大雪", "嵐・雷雨", "雪解け", "竜巻", "ハリケーン", "強い冷え込み・霜", "台風",
    "ダムの決壊", "堤防の決壊", "不発弾などの処理", "工場の事故", "鉱山・地雷の危険", "爆弾・弾薬の発見", "デモ",
    "危険物の事故", "命にかかわる事態", "大きな催し", "行方不明・誘拐", "爆発の危険", "安全に関する警告",
    "正体不明の飛行物体", "正体不明の動物", "化学兵器による攻撃", "ゲリラ攻撃", "ハイジャック", "銃撃・武器による危険",
    "特殊部隊による攻撃", "テロ", "航空機の墜落", "橋の崩落", "危険物の輸送事故", "内陸の水上交通の事故", "海の事故・災害",
    "油の流出", "道路の交通事故", "鉄道の事故", "トンネルの事故", "試験の警報"};

struct Fields {
    int a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a17, a18;
    bool ellipse_zero, extra_zero;
    explicit Fields(const Message &m) {
        a1 = (int)m.bits(24, 2);
        a2 = (int)m.bits(26, 9);
        a3 = (int)m.bits(35, 5);
        a4 = (int)m.bits(40, 7);
        a5 = (int)m.bits(47, 2);
        a6 = (int)m.bits(49, 1);
        a7 = (int)m.bits(50, 14);
        a8 = (int)m.bits(64, 2);
        a9 = (int)m.bits(66, 1);
        a10 = (int)m.bits(67, 3);
        a11 = (int)m.bits(70, 10);
        a17 = (int)m.bits(129, 2);
        a18 = (int)m.bits(131, 15);
        ellipse_zero = m.bits(80, 49) == 0; /* A12〜A16 */
        extra_zero = m.bits(163, 51) == 0;  /* EX3〜EX7 */
    }
};

double semi_axis_km(int code) { return pow(10, log10(216.2) + code * (log10(2500000.0) - log10(216.2)) / 31) / 1000; }

std::string ellipse_text(const Ellipse &e) {
    char s[160];
    snprintf(s, sizeof s, "%s%.2f度 %s%.2f度 を中心に 長い半径 %.1fkm・短い半径 %.1fkm", e.lat < 0 ? "南緯" : "北緯",
             fabs(e.lat), e.lon < 0 ? "西経" : "東経", fabs(e.lon), e.major_km, e.minor_km);
    return s;
}

} // namespace

Kind dcx_kind(const Message &m) {
    Fields f(m);
    if (f.a1 == 0 && m.bits(35, 64) == 0 && m.bits(99, 64) == 0 && m.bits(163, 57) == 0) return Kind::DcxNull;
    if (f.a2 != 111) return Kind::Outside;
    switch (f.a3) {
        case 1: return Kind::LAlert;
        case 2:
        case 3: return Kind::JAlert;
        case 4: return Kind::LocalGov;
        default: return Kind::DcxUnknown;
    }
}

bool dcx_onset(const Message &m, int64_t now, int64_t *t) {
    Fields f(m);
    if (f.a7 < 1 || f.a7 > 10080) return false;
    int64_t today = now - ((now % 86400) + 86400) % 86400;
    *t = today - weekday_mon0(now) * 86400LL + f.a6 * 7 * 86400LL + (f.a7 - 1) * 60LL;
    return true;
}

bool dcx_has_ellipse(const Message &m) {
    Kind k = dcx_kind(m);
    if (k == Kind::JAlert || k == Kind::DcxNull) return false;
    return k != Kind::LAlert || !Fields(m).ellipse_zero;
}

Ellipse dcx_ellipse(const Message &m) {
    Ellipse e;
    e.lat = -90 + 180.0 / 0xFFFF * (double)m.bits(80, 16);
    e.lon = -180 + 360.0 / 0x1FFFF * (double)m.bits(96, 17);
    e.major_km = semi_axis_km((int)m.bits(113, 5));
    e.minor_km = semi_axis_km((int)m.bits(118, 5));
    e.azimuth = -90 + 180.0 / 0x40 * (double)m.bits(123, 6);
    return e;
}

std::vector<std::string> dcx_areas(const Message &m) {
    std::vector<std::string> v;
    Kind k = dcx_kind(m);
    if (k == Kind::LocalGov || (k == Kind::LAlert && Fields(m).ellipse_zero)) {
        v.push_back(lookup(tbl::ex1_target_area_code_ja, m.bits(146, 16)));
    } else if (k == Kind::JAlert) {
        if (m.bits(146, 1) == 0) { /* 都道府県：右の端から 1 ビットずつ北海道・青森… */
            for (int i = 0; i < 47; i++)
                if (m.bits(193 - i, 1)) v.push_back(lookup(tbl::prefecture, i + 1));
        } else { /* 市区町村が 4 つまで */
            for (int i = 0; i < 4; i++)
                if (uint64_t c = m.bits(147 + i * 16, 16)) v.push_back(lookup(tbl::ex1_target_area_code_ja, c));
        }
    }
    return v;
}

std::string dcx_instruction(const Message &m) {
    Fields f(m);
    if (f.a10 != 0) return ""; /* 新しい版の文は持っていない */
    if (f.a9 == 0) {           /* 各国共通の文（英語だけ） */
        std::string a = lookup(tbl::a11_international_library_a, f.a11 >> 5);
        std::string b = lookup(tbl::a11_international_library_b, f.a11 & 31);
        return a + (a.empty() || b.empty() ? "" : " ") + b;
    }
    return f.a2 == 111 ? lookup(tbl::a11_japanese_library_ja, f.a11) : "";
}

void decode_dcx(const Message &m, int64_t now, Report *r) {
    static const char *const kType[4] = {"試験", "警報", "更新", "解除"};
    static const char *const kSeverity[4] = {"不明", "中くらい（命や財産への危険のおそれ）", "重大（命や財産への大きな危険）",
                                             "きわめて重大（命や財産への非常に大きな危険）"};
    static const char *const kDuration[4] = {"不明", "6時間未満", "6〜12時間", "12〜24時間"};
    Fields f(m);
    r->decoded = true;
    r->kind = dcx_kind(m);
    switch (r->kind) {
        case Kind::LAlert: r->name = "Lアラート"; break;
        case Kind::JAlert: r->name = "Jアラート"; break;
        case Kind::LocalGov: r->name = "自治体"; break;
        case Kind::Outside: r->name = "海外"; break;
        case Kind::DcxNull:
            r->name = "空き";
            r->headline = "中身のない電文";
            return;
        default: r->name = "拡張"; break;
    }
    bool japanese = f.a9 == 1 && f.a10 == 0 && f.a2 == 111;
    /* 試験の印のほか、「テストです」の文や試験用の種類のときも試験として扱う */
    r->training = f.a1 == 0 || f.a4 == 13 || f.a4 == 113 || (japanese && (f.a11 == 126 || f.a11 == 136));
    r->cancelled = f.a1 == 3;
    r->status = kType[f.a1];
    r->level = r->kind == Kind::JAlert || f.a5 == 3 ? Level::Urgent : f.a5 >= 1 ? Level::Warning : Level::Normal;
    r->priority = r->level == Level::Urgent ? "最優先" : r->level == Level::Warning ? "優先" : "通常";

    std::string hazard = f.a4 < 114 ? kHazard[f.a4] : lookup(tbl::a4_hazard_type, f.a4);
    std::string instruction = dcx_instruction(m);
    std::vector<std::string> areas = dcx_areas(m);

    if (!instruction.empty() && !(japanese && f.a11 == 0)) {
        r->text(instruction);
        r->blank();
    } else if (f.a10 != 0) {
        char s[96];
        snprintf(s, sizeof s, "指示の文はこのアプリにない版です（版 %d・番号 %d）", f.a10 + 1, f.a11);
        r->text(s);
        r->blank();
    }
    r->pair("災害の種類", hazard);
    if (dcx_onset(m, now, &r->time)) r->pair("始まり", jst_mdhm(r->time));
    r->pair("続く時間", kDuration[f.a8]);
    r->pair("深刻さ", kSeverity[f.a5]);
    if (r->kind == Kind::Outside) r->pair("国・地域", lookup(tbl::a2_country_region_name, f.a2));
    if (r->kind == Kind::JAlert) r->pair("送り手", f.a3 == 2 ? "消防庁" : "関係省庁");
    if (r->kind == Kind::DcxUnknown) {
        char s[48];
        snprintf(s, sizeof s, "コード番号：%d", f.a3);
        r->pair("送り手", s);
    }
    if (!areas.empty()) {
        std::string all;
        for (const auto &a : areas) all += (all.empty() ? "" : "、") + a;
        r->blank();
        r->text("対象の地域");
        r->area(all);
    }
    if (dcx_has_ellipse(m) && !f.ellipse_zero) {
        r->blank();
        r->text("対象の範囲（だ円）");
        r->area(ellipse_text(dcx_ellipse(m)));
    }
    if (r->kind == Kind::LocalGov && !f.extra_zero) {
        Ellipse e;
        e.lat = -90 + 180.0 / 0x1FFFF * (double)m.bits(163, 17);
        e.lon = 45 + 180.0 / 0x1FFFF * (double)m.bits(180, 17);
        e.major_km = semi_axis_km((int)m.bits(197, 5));
        e.minor_km = semi_axis_km((int)m.bits(202, 5));
        e.azimuth = 0;
        r->blank();
        r->text(m.bits(162, 1) ? "この範囲へ避難" : "この範囲から離れる");
        r->area(ellipse_text(e));
    }
    if (r->kind != Kind::JAlert && (f.a17 || f.a18)) {
        r->blank();
        r->text("ほかに細かい数字の情報が付いています（このアプリでは読めません）");
    }

    r->headline = hazard;
    if (!areas.empty()) {
        r->headline += " " + areas[0];
        if (areas.size() > 1) {
            char s[32];
            snprintf(s, sizeof s, " ほか%d", (int)areas.size() - 1);
            r->headline += s;
        }
    }
}
