#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "demo.h"
#include "rare_gen.h"
#include "timeutil.h"

namespace {

constexpr uint16_t rgb(uint32_t c) { return (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x7E0) | (c >> 3 & 0x1F)); }
const uint16_t C_BG = rgb(0x0E1420), C_BAR = rgb(0x1B2536), C_SEL = rgb(0x24344C), C_FG = rgb(0xF2F5F9),
               C_DIM = rgb(0x93A1B5), C_LINE = rgb(0x2C3A50), C_URGENT = rgb(0xE5383B), C_WARN = rgb(0xF08C00),
               C_NORMAL = rgb(0x2F7FD6), C_TRAIN = rgb(0x1E9E6A), C_OFF = rgb(0x5C6878), C_GOOD = rgb(0x3DD68C),
               C_HEAD = rgb(0x8FC7FF);

const int W = 240, H = 135, HEAD_H = 19, FOOT_H = 15;

void font_s(lgfx::LGFX_Sprite &g) { g.setFont(&fonts::lgfxJapanGothic_12); }
void font_m(lgfx::LGFX_Sprite &g) { g.setFont(&fonts::lgfxJapanGothic_16); }

/* UTF-8 の 1 文字の長さ */
int char_len(uint8_t c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }

/* ゴシックのフォントにない地名の漢字（狛江・砺波・宍粟 など）か。rare_gen.h の絵で描く。
 * sim の --shots が、コード表のすべての文字を確かめる */
bool is_rare(const std::string &ch) { return ch.size() == 3 && strstr(kRare, ch.c_str()); }

/* 文字の幅（ない漢字は、ほかの漢字と同じ幅とみなす） */
int width_of(lgfx::LGFX_Sprite &g, const std::string &s) {
    std::string t;
    for (size_t i = 0; i < s.size();) {
        int n = char_len((uint8_t)s[i]);
        std::string ch = s.substr(i, n);
        t += is_rare(ch) ? "国" : ch;
        i += n;
    }
    return g.textWidth(t.c_str());
}

/* 幅 w に入るだけ。あふれたら「…」 */
std::string fit(lgfx::LGFX_Sprite &g, const std::string &s, int w) {
    if (width_of(g, s) <= w) return s;
    std::string out;
    int room = w - g.textWidth("…");
    for (size_t i = 0; i < s.size();) {
        int n = char_len((uint8_t)s[i]);
        std::string next = out + s.substr(i, n);
        if (width_of(g, next) > room) break;
        out = next;
        i += n;
    }
    return out + "…";
}

void text(lgfx::LGFX_Sprite &g, int x, int y, const std::string &s, uint16_t color) {
    g.setTextColor(color);
    std::string run;
    auto flush = [&] {
        g.drawString(run.c_str(), x, y);
        x += g.textWidth(run.c_str());
        run.clear();
    };
    for (size_t i = 0; i < s.size();) {
        int n = char_len((uint8_t)s[i]);
        std::string ch = s.substr(i, n);
        if (is_rare(ch)) {
            flush();
            int w = g.textWidth("国");
            int k = (int)(strstr(kRare, ch.c_str()) - kRare) / 3;
            if (w < 14) g.drawBitmap(x, y, kRare12[k], 16, 12, color);
            else g.drawBitmap(x, y, kRare16[k], 16, 16, color);
            x += w;
        } else {
            run += ch;
        }
        i += n;
    }
    flush();
}

uint16_t color_of(const Report &r) {
    if (r.training) return C_TRAIN;
    if (r.cancelled) return C_OFF;
    return r.level == Level::Urgent ? C_URGENT : r.level == Level::Warning ? C_WARN : C_NORMAL;
}

/* 色つきの札。右端の x を返す */
int chip(lgfx::LGFX_Sprite &g, int x, int y, const std::string &s, uint16_t bg) {
    font_s(g);
    int w = width_of(g, s) + 8;
    g.fillRoundRect(x, y, w, 14, 3, bg);
    text(g, x + 4, y + 1, s, C_FG);
    return x + w;
}

/* "12/12 21:30" */
std::string short_time(int64_t t) {
    if (!t) return "--/-- --:--";
    Civil c = to_civil(t + JST);
    char s[64];
    snprintf(s, sizeof s, "%d/%d %d:%02d", c.month, c.day, c.hour, c.minute);
    return s;
}

std::string ago(uint32_t d_ms) {
    char s[32];
    uint32_t d = d_ms / 1000;
    if (d < 60) snprintf(s, sizeof s, "%u秒前", (unsigned)d);
    else if (d < 3600) snprintf(s, sizeof s, "%u分前", (unsigned)(d / 60));
    else snprintf(s, sizeof s, "%u時間前", (unsigned)(d / 3600));
    return s;
}

enum : uint8_t { S_BODY, S_HEAD, S_LABEL, S_AREA, S_GAP, S_ALERT, S_NOTE };

} // namespace

void Ui::begin(uint32_t ms) {
    page_ = Page::Splash;
    splash_ms_ = ms;
    dirty_ = true;
}

void Ui::load_demo(uint32_t ms) {
    demo_list_.clear();
    Message m;
    int sat;
    for (const char *s : kDemo)
        if (message_from_nmea(s, &m, &sat) == Sentence::Ok) demo_list_.add(m, rx_.now(ms), ms);
}

void Ui::open(int i, uint32_t) {
    if (i < 0 || i >= list().size()) return;
    sel_ = i;
    list().at(i).unread = false;
    rows_ready_ = false;
    scroll_ = 0;
    page_ = Page::Detail;
}

void Ui::on_new(uint32_t ms) {
    dirty_ = true;
    if (demo_) return;
    Report r = live_.report(0, rx_.now(ms));
    /* 一覧は先頭に 1 つ増えたので、見ているものがずれないようにする */
    if (page_ == Page::Detail || sel_ > 0) sel_++;
    if (sel_ >= live_.size()) sel_ = live_.size() - 1;
    /* 緊急の知らせは、どの画面にいてもすぐ開く（訓練・取消は開かない） */
    if (r.level == Level::Urgent && !r.training && !r.cancelled) open(0, ms);
}

void Ui::key(int code, uint32_t ms) {
    dirty_ = true;
    if (page_ == Page::Splash) {
        page_ = Page::List;
        return;
    }
    if (code == 'd' || code == 'D') { /* 見本を見る／やめる */
        demo_ = !demo_;
        if (demo_) load_demo(ms);
        sel_ = top_ = 0;
        page_ = Page::List;
        return;
    }
    if (code == 'h' || code == 'H' || code == '?') {
        if (page_ != Page::Help) back_ = page_ == Page::Status ? Page::Status : Page::List;
        page_ = page_ == Page::Help ? back_ : Page::Help;
        return;
    }
    if (code == K_TAB) {
        page_ = page_ == Page::Status ? Page::List : Page::Status;
        return;
    }
    switch (page_) {
        case Page::List:
            if (code == K_UP && sel_ > 0) sel_--;
            if (code == K_DOWN && sel_ < list().size() - 1) sel_++;
            if (code == K_ENTER || code == K_RIGHT) open(sel_, ms);
            break;
        case Page::Detail:
            if (code == K_ESC || code == K_BACKSPACE || code == K_ENTER) page_ = Page::List;
            if (code == K_UP) scroll_ -= 32;
            if (code == K_DOWN) scroll_ += 32;
            if (code == K_LEFT && sel_ > 0) open(sel_ - 1, ms);
            if (code == K_RIGHT && sel_ < list().size() - 1) open(sel_ + 1, ms);
            break;
        default:
            if (code == K_ESC || code == K_BACKSPACE || code == K_ENTER) page_ = Page::List;
            break;
    }
}

bool Ui::draw(lgfx::LGFX_Sprite &g, uint32_t ms) {
    if (page_ == Page::Splash && ms - splash_ms_ > 3500) {
        page_ = Page::List;
        dirty_ = true;
    }
    if (!dirty_ && ms / 1000 == drawn_s_) return false; /* 時計や「何秒前」のため、毎秒は描き直す */
    drawn_s_ = ms / 1000;
    dirty_ = false;
    g.setTextWrap(false);
    g.fillScreen(C_BG);
    switch (page_) {
        case Page::Splash: draw_splash(g); break;
        case Page::List: draw_list(g, ms); break;
        case Page::Detail: draw_detail(g, ms); break;
        case Page::Status: draw_status(g, ms); break;
        case Page::Help: draw_help(g); break;
    }
    return true;
}

/* 上の帯：題・L1S の強さ（棒 4 本）・時刻・電池 */
void Ui::header(lgfx::LGFX_Sprite &g, const char *title, uint32_t ms) {
    g.fillRect(0, 0, W, HEAD_H, C_BAR);
    font_m(g);
    int x = 5;
    if (demo_) x = chip(g, 4, 2, "見本", C_URGENT) + 5;
    font_m(g);
    text(g, x, 1, title, C_FG);

    int rx = W - 5;
    if (battery >= 0) {
        uint16_t c = battery <= 20 ? C_URGENT : C_FG;
        g.drawRect(rx - 17, 5, 15, 9, C_DIM);
        g.fillRect(rx - 2, 7, 2, 5, C_DIM);
        g.fillRect(rx - 15, 7, 11 * battery / 100, 5, c);
        rx -= 23;
    }
    font_s(g);
    if (rx_.time_known()) {
        Civil c = to_civil(rx_.now(ms) + JST);
        char s[32];
        snprintf(s, sizeof s, "%d:%02d", c.hour, c.minute);
        rx -= g.textWidth(s);
        text(g, rx, 4, s, C_FG);
        rx -= 7;
    }
    int snr = rx_.best_l1s(ms), bars = snr >= 38 ? 4 : snr >= 33 ? 3 : snr >= 28 ? 2 : snr > 0 ? 1 : 0;
    /* 電文が最近届いていれば緑、電波だけなら黄 */
    bool fresh = rx_.last_msg_ms && ms - rx_.last_msg_ms < 30000;
    rx -= 19;
    for (int i = 0; i < 4; i++) {
        int h = 4 + i * 3;
        g.fillRect(rx + i * 5, 15 - h, 4, h, i < bars ? (fresh ? C_GOOD : C_WARN) : C_LINE);
    }
}

void Ui::footer(lgfx::LGFX_Sprite &g, const char *hint) {
    g.fillRect(0, H - FOOT_H, W, FOOT_H, C_BAR);
    font_s(g);
    text(g, 5, H - FOOT_H + 2, hint, C_DIM);
}

void Ui::draw_splash(lgfx::LGFX_Sprite &g) {
    font_m(g);
    g.setTextColor(C_FG);
    g.setTextSize(1.5f);
    g.drawCenterString("災危通報", W / 2, 20);
    g.setTextSize(1);
    font_s(g);
    g.setTextColor(C_HEAD);
    g.drawCenterString("みちびきから届く防災の知らせ", W / 2, 52);
    g.drawFastHLine(20, 74, W - 40, C_LINE);
    g.setTextColor(C_DIM);
    g.drawCenterString("届かないことや遅れることがあります。", W / 2, 84);
    g.drawCenterString("命を守る判断は、テレビ・ラジオや", W / 2, 100);
    g.drawCenterString("自治体の情報で確かめてください。", W / 2, 115);
}

void Ui::draw_list(lgfx::LGFX_Sprite &g, uint32_t ms) {
    AlertList &l = list();
    header(g, "災危通報", ms);
    if (l.size() == 0) {
        draw_waiting(g, ms);
        return;
    }
    const int rh = 34, rows = 3;
    if (sel_ >= l.size()) sel_ = l.size() - 1;
    if (sel_ < top_) top_ = sel_;
    if (sel_ >= top_ + rows) top_ = sel_ - rows + 1;
    for (int k = 0; k < rows && top_ + k < l.size(); k++) {
        int i = top_ + k, y = HEAD_H + k * rh;
        const Alert &a = l.at(i);
        Report r = l.report(i, rx_.now(ms));
        bool air = AlertList::on_air(a, ms);
        if (i == sel_) g.fillRect(0, y, W, rh - 1, C_SEL);
        g.fillRect(0, y, 3, rh - 1, color_of(r));
        g.drawFastHLine(0, y + rh - 1, W, C_LINE);
        int x = 7;
        if (r.training) x = chip(g, x, y + 2, "訓練", C_URGENT) + 3;
        x = chip(g, x, y + 2, r.name, color_of(r)) + 3;
        if (r.cancelled && !r.training) x = chip(g, x, y + 2, "解除", C_OFF) + 3;
        if (a.unread) x = chip(g, x, y + 2, "新", C_URGENT) + 3;
        font_s(g);
        std::string when = short_time(r.time ? r.time : a.first);
        g.setTextColor(air ? C_FG : C_DIM);
        g.drawRightString(when.c_str(), W - 8, y + 3);

        /* 見出し：「何が」を大きく、「どこで」を小さく */
        size_t sp = r.headline.find(' ');
        std::string what = r.headline.substr(0, sp), where = sp == std::string::npos ? "" : r.headline.substr(sp + 1);
        uint16_t c = air ? C_FG : C_DIM;
        font_m(g);
        what = fit(g, what, W - 16);
        text(g, 8, y + 17, what, c);
        int wx = 8 + width_of(g, what) + 6;
        font_s(g);
        if (W - 8 - wx > 24) text(g, wx, y + 19, fit(g, where, W - 8 - wx), c);
    }
    if (l.size() > rows) { /* 右端に、いまの位置 */
        int span = rows * rh, bar = span * rows / l.size();
        if (bar < 8) bar = 8;
        g.fillRect(W - 3, HEAD_H + (span - bar) * top_ / (l.size() - rows), 3, bar, C_DIM);
    }
    footer(g, demo_ ? "Enter:読む Tab:受信 D:見本をやめる" : "Enter:読む Tab:受信の状態 H:説明");
}

/* まだ何も届いていないとき：いま何を待っているか */
void Ui::draw_waiting(lgfx::LGFX_Sprite &g, uint32_t ms) {
    const char *big, *l1, *l2;
    bool nmea = rx_.last_nmea_ms && ms - rx_.last_nmea_ms < 5000;
    if (!nmea && ms > 6000) {
        big = "GNSS が見つかりません", l1 = "Cap LoRa-1262 が付いているか", l2 = "確かめてください。";
    } else if (rx_.version[0] && !version_ok(rx_.version)) {
        big = "GNSS の更新が必要です", l1 = "災危通報を受けるには", l2 = "V6.3.8.0 以上が要ります。";
    } else if (rx_.best_l1s(ms) == 0) {
        big = "みちびきを探しています", l1 = "空が広く見える場所に", l2 = "出してください（数分かかります）。";
    } else {
        big = "知らせを待っています", l1 = "みちびきの電波は届いています。", l2 = "知らせがなければ何も出ません。";
    }
    font_m(g);
    g.setTextColor(C_FG);
    g.drawCenterString(big, W / 2, 38);
    font_s(g);
    g.setTextColor(C_DIM);
    g.drawCenterString(l1, W / 2, 68);
    g.drawCenterString(l2, W / 2, 84);
    footer(g, "Tab:受信の状態 D:見本 H:説明");
}

void Ui::wrap(lgfx::LGFX_Sprite &g, uint8_t style, const std::string &s) {
    int width = W - 16;
    if (style == S_HEAD || style == S_ALERT || style == S_AREA) font_m(g);
    else font_s(g);
    if (style == S_AREA) width -= 8;
    std::string line;
    int w = 0;
    auto flush = [&] {
        rows_.push_back({style, line});
        line.clear();
        w = 0;
    };
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '\n' || s[i] == '\r') {
            if (s[i] == '\n') flush();
            i++;
            continue;
        }
        int n = char_len((uint8_t)s[i]);
        std::string ch = s.substr(i, n);
        /* 英語は単語の切れ目で折る */
        if (n == 1 && s[i] != ' ' && (line.empty() || line.back() == ' ')) {
            size_t e = i;
            while (e < s.size() && (uint8_t)s[e] < 0x80 && s[e] != ' ' && s[e] != '\n') e++;
            int ww = width_of(g, s.substr(i, e - i));
            if (w > 0 && w + ww > width && ww <= width) flush();
        }
        int cw = width_of(g, ch);
        /* 行のはじめに「、。」を置かない：少しはみ出しても前の行に付ける */
        if (w + cw > width && ch != "、" && ch != "。" && ch != "）" && ch != ")") flush();
        if (!(line.empty() && ch == " ")) {
            line += ch;
            w += cw;
        }
        i += n;
    }
    if (!line.empty()) flush();
}

/* 解読した文を、画面の行に並べ直す。同じ警報が続くときは、地域を 1 つにまとめる */
void Ui::build_rows(lgfx::LGFX_Sprite &g, const Report &r, const Alert &a) {
    rows_.clear();
    auto gap = [&] {
        if (!rows_.empty() && rows_.back().style != S_GAP) rows_.push_back({S_GAP, ""});
    };
    if (r.training) wrap(g, S_ALERT, "これは訓練・試験です");
    else if (r.cancelled) wrap(g, S_HEAD, "解除・取消の知らせです");
    const auto &v = r.lines;
    for (size_t i = 0; i < v.size(); i++) {
        switch (v[i].kind) {
            case LineKind::Blank: gap(); break;
            case LineKind::Text: wrap(g, r.kind == Kind::JAlert && i == 0 ? S_ALERT : S_BODY, v[i].value); break;
            case LineKind::Area: wrap(g, S_AREA, v[i].value); break;
            case LineKind::Pair:
                if (i + 1 < v.size() && v[i + 1].kind == LineKind::Area) {
                    /* 「警報の名前」と「地域」の組。同じ名前が続くあいだ、地域を集める */
                    std::string areas = v[i + 1].value;
                    size_t k = i + 2;
                    while (k + 2 < v.size() && v[k].kind == LineKind::Blank && v[k + 1].kind == LineKind::Pair &&
                           v[k + 1].label == v[i].label && v[k + 1].value == v[i].value &&
                           v[k + 2].kind == LineKind::Area && (i == 0 || v[i - 1].kind != LineKind::Pair)) {
                        areas += "、" + v[k + 2].value;
                        k += 3;
                    }
                    bool named = v[i].label == "警報等情報要素" || v[i].label == "警報レベル";
                    wrap(g, S_HEAD, named ? v[i].value : v[i].label + " " + v[i].value);
                    wrap(g, S_AREA, areas);
                    i = k - 1;
                } else {
                    wrap(g, S_LABEL, v[i].label + "：" + v[i].value);
                }
                break;
        }
    }
    gap();
    char s[96];
    if (a.first) wrap(g, S_NOTE, "はじめて届いた：" + short_time(a.first));
    if (a.last && a.last != a.first) wrap(g, S_NOTE, "最後に届いた：" + short_time(a.last));
    snprintf(s, sizeof s, "届いた回数：%u回%s", (unsigned)a.count, a.from_log ? "（前の記録）" : "");
    wrap(g, S_NOTE, s);
    wrap(g, S_NOTE, "気象庁などの発表を、みちびきの電波から読んだものです。");
}

void Ui::draw_detail(lgfx::LGFX_Sprite &g, uint32_t ms) {
    AlertList &l = list();
    if (sel_ >= l.size()) {
        page_ = Page::List;
        draw_list(g, ms);
        return;
    }
    Report r = l.report(sel_, rx_.now(ms));
    build_rows(g, r, l.at(sel_));

    auto height = [](uint8_t st) { return st == S_GAP ? 6 : st == S_HEAD || st == S_ALERT || st == S_AREA ? 19 : 15; };
    const int top = 23, view = H - FOOT_H - top;
    int total = 4;
    for (const auto &row : rows_) total += height(row.style);
    scroll_max_ = total > view ? total - view : 0;
    if (scroll_ > scroll_max_) scroll_ = scroll_max_;
    if (scroll_ < 0) scroll_ = 0;

    int y = top + 3 - scroll_;
    for (const auto &row : rows_) {
        int h = height(row.style);
        if (y + h > top - 4 && y < H - FOOT_H) {
            bool big = row.style == S_HEAD || row.style == S_ALERT || row.style == S_AREA;
            if (big) font_m(g);
            else font_s(g);
            uint16_t c = row.style == S_HEAD    ? C_HEAD
                         : row.style == S_ALERT ? C_WARN
                         : row.style == S_NOTE  ? C_DIM
                                                : C_FG;
            text(g, row.style == S_AREA ? 14 : 7, y + 1, row.text, c);
        }
        y += h;
    }
    if (scroll_max_) {
        int bar = view * view / total;
        g.fillRect(W - 3, top + (view - bar) * scroll_ / scroll_max_, 3, bar, C_DIM);
    }

    /* 題の帯：種類の色で塗る（文の上に重ねて描く） */
    g.fillRect(0, 0, W, 22, color_of(r));
    font_m(g);
    std::string title = std::string(demo_ ? "見本 " : "") + (r.training ? "【訓練】" : "") + r.name;
    font_s(g);
    std::string right = r.status + (r.priority.empty() || r.training ? "" : "・" + r.priority);
    int rw = g.textWidth(right.c_str());
    text(g, W - 6 - rw, 5, right, C_FG);
    font_m(g);
    text(g, 6, 3, fit(g, title, W - 18 - rw), C_FG);

    char s[96];
    snprintf(s, sizeof s, "↑↓:送る ←→:前後(%d/%d) Esc:戻る", sel_ + 1, l.size());
    footer(g, s);
}

void Ui::draw_status(lgfx::LGFX_Sprite &g, uint32_t ms) {
    header(g, "受信の状態", ms);
    int y = HEAD_H + 4;
    auto row = [&](const char *label, const std::string &v, uint16_t c = C_FG) {
        font_s(g);
        text(g, 7, y, label, C_DIM);
        text(g, 78, y, fit(g, v, W - 84), c);
        y += 16;
    };
    bool nmea = rx_.last_nmea_ms && ms - rx_.last_nmea_ms < 5000;
    char s[96];
    if (!nmea) row("GNSS", "つながっていません", C_URGENT);
    else if (!rx_.version[0]) row("GNSS", "つながっています");
    else if (version_ok(rx_.version)) row("GNSS", rx_.version);
    else row("GNSS", std::string(rx_.version) + " 更新が必要です", C_URGENT);

    std::string sats;
    for (const auto &q : rx_.l1s)
        if (q.id && ms - q.ms < 5000) {
            snprintf(s, sizeof s, "%sQ%02d:%d", sats.empty() ? "" : "  ", q.id, q.snr);
            sats += s;
        }
    row("みちびき", sats.empty() ? "まだ見えません" : sats + " dB", sats.empty() ? C_WARN : C_GOOD);
    snprintf(s, sizeof s, "%d個で測位%s", rx_.used_sats, rx_.fix ? "中" : "待ち");
    row("衛星", s);
    if (rx_.last_msg_ms) row("最後の電文", ago(ms - rx_.last_msg_ms));
    else row("最後の電文", "まだ届いていません", C_DIM);
    snprintf(s, sizeof s, "%u通（こわれた電文 %u）", (unsigned)rx_.messages, (unsigned)rx_.crc_bad);
    row("届いた数", s);
    row("記録", sd_ok ? "SD に残しています" : "SD がないので残りません", sd_ok ? C_FG : C_WARN);
    footer(g, "Tab:一覧へ H:説明");
}

void Ui::draw_help(lgfx::LGFX_Sprite &g) {
    g.fillRect(0, 0, W, HEAD_H, C_BAR);
    font_m(g);
    text(g, 5, 1, "説明", C_FG);
    font_s(g);
    static const char *const kLines[] = {"; . で上下、Enter で読む、` で戻る", "Tab：受信の状態  D：見本を見る",
                                         "赤:最優先 橙:優先 青:通常 緑:訓練"};
    int y = HEAD_H + 3;
    for (const char *s : kLines) {
        text(g, 7, y, s, C_FG);
        y += 16;
    }
    g.drawFastHLine(7, y, W - 14, C_LINE);
    y += 4;
    static const char *const kNote[] = {"届かないことや遅れることがあります。", "命を守る判断は、テレビ・ラジオや",
                                        "自治体の情報で確かめてください。"};
    for (const char *s : kNote) {
        text(g, 7, y, s, C_WARN);
        y += 15;
    }
    footer(g, "H:閉じる");
}
