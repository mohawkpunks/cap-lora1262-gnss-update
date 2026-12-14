/* PC のシミュレーター。実機と同じ画面（firmware/src/core/ui.cpp）を窓に出す。
 *
 *   qzss_sim                         窓で動かす（矢印・Enter・Esc・Tab・D・H。samples の電文が数秒おきに「届く」）
 *   qzss_sim --shots <フォルダ> [$QZQSM の行]   決まった画面を BMP に書き出して終わる（窓は使わない）
 *   qzss_sim --rare firmware/src/core/rare_gen.h   フォントにない漢字の絵を作り直す
 */
#include <M5GFX.h>
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include <deque>
#include <fstream>
#include <set>
#include <string>

#include "../firmware/src/core/demo.h"
#include "../firmware/src/core/tables_gen.h"
#include "../firmware/src/core/timeutil.h"
#include "../firmware/src/core/ui.h"

#include "lgfx/v1/platforms/sdl/Panel_sdl.hpp"

static AlertList alerts;
static Receiver rx;
static Ui ui(alerts, rx);
static uint32_t now_ms;

static void on_message(const Message &m, int) {
    if (alerts.add(m, rx.now(now_ms), now_ms) == Added::New) ui.on_new(now_ms);
}

static std::string nmea(const std::string &body) {
    uint8_t x = 0;
    for (char c : body) x ^= (uint8_t)c;
    char s[8];
    snprintf(s, sizeof s, "*%02X\r\n", x);
    return "$" + body + s;
}
static void feed(const std::string &s) { rx.feed((const uint8_t *)s.data(), (int)s.size(), now_ms); }

/* 1 秒分の GNSS の出力（位置の欄は空） */
static void second(int64_t utc, int snr) {
    Civil c = to_civil(utc);
    char s[128];
    snprintf(s, sizeof s, "GNRMC,%02d%02d%02d.00,%c,,,,,,,%02d%02d%02d,,,N,V", c.hour, c.minute, c.second, snr ? 'A' : 'V', c.day,
             c.month, c.year % 100);
    feed(nmea(s));
    snprintf(s, sizeof s, "GNGGA,,,,,,1,%02d,0.8,,M,,M,,", snr ? 21 : 0);
    feed(nmea(s));
    if (snr) {
        snprintf(s, sizeof s, "GQGSV,1,1,02,02,60,181,%d,03,84,282,%d,4", snr, snr - 8);
        feed(nmea(s));
    }
}

static int save_bmp(lgfx::LGFX_Sprite &g, const std::string &path) {
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 240, 135, 24, SDL_PIXELFORMAT_BGR24);
    for (int y = 0; y < 135; y++)
        for (int x = 0; x < 240; x++) {
            auto c = g.readPixelRGB(x, y);
            uint8_t *p = (uint8_t *)s->pixels + y * s->pitch + x * 3;
            p[0] = c.B8(), p[1] = c.G8(), p[2] = c.R8();
        }
    int r = SDL_SaveBMP(s, path.c_str());
    SDL_FreeSurface(s);
    return r;
}

/* コード表に出てくる文字が、すべてフォントにあるか */
static void check_glyphs() {
    std::set<std::string> miss;
    int n = 0;
    auto check = [&](const char *t) {
        for (const char *p = t; p && *p;) {
            uint8_t c = (uint8_t)*p;
            int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            uint32_t u = len == 1 ? c : c & (0x7F >> len);
            for (int i = 1; i < len; i++) u = u << 6 | ((uint8_t)p[i] & 0x3F);
            for (auto f : {&fonts::lgfxJapanGothic_12, &fonts::lgfxJapanGothic_16}) {
                lgfx::FontMetrics m;
                f->getDefaultMetric(&m);
                if (u >= 0x80 && (u > 0xFFFF || !f->updateFontMetric(&m, (uint16_t)u))) miss.insert(std::string(p, len));
            }
            n++;
            p += len;
        }
    };
    const Table *all[] = {&tbl::notification_on_disaster_prevention, &tbl::epicenter_and_hypocenter, &tbl::local_government,
                          &tbl::flood_forecast_region, &tbl::ex1_target_area_code_ja, &tbl::volcano_name,
                          &tbl::volcanic_warning_code, &tbl::weather_forecast_region, &tbl::tsunami_forecast_region,
                          &tbl::marine_forecast_region, &tbl::a11_japanese_library_ja, &tbl::information_serial_code,
                          &tbl::weather_related_disaster_sub_category, &tbl::seismic_intensity_upper_limit};
    for (auto t : all)
        for (int i = 0; i < t->n; i++) check(t->e[i].text);
    check("↑↓←→…【】（）：、。・〜");
    /* 足りない字は ui.cpp の kRare で efont に替える。どちらにもない字があれば知らせる */
    static const char rare[] = "匝咋姶嬬孀宍嶽揖梼椹燧狛畷砺肱舘苅苓蘂騨";
    for (auto it = miss.begin(); it != miss.end();) {
        const char *p = it->c_str();
        uint16_t u = (uint16_t)((p[0] & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63));
        lgfx::FontMetrics m;
        bool ok = strstr(rare, p);
        for (auto f : {&fonts::efontJA_12, &fonts::efontJA_16}) {
            f->getDefaultMetric(&m);
            ok = ok && f->updateFontMetric(&m, u);
        }
        it = ok ? miss.erase(it) : std::next(it);
    }
    printf("glyphs: %d chars, missing %d:", n, (int)miss.size());
    for (auto &s : miss) printf(" %s", s.c_str());
    printf("\n");
}

static int shots(const std::string &dir, const char *extra) {
    lgfx::LGFX_Sprite g;
    g.setColorDepth(16);
    g.createSprite(240, 135);
    int n = 0;
    auto snap = [&](const char *name) {
        ui.draw(g, now_ms);
        char s[16];
        snprintf(s, sizeof s, "%02d_", n++);
        if (save_bmp(g, dir + "/" + s + name + ".bmp")) printf("cannot write %s\n", name);
    };
    check_glyphs();
    rx.on_message = on_message;
    ui.battery = 78;
    ui.sd_ok = true;
    int64_t t = to_epoch(2026, 12, 12, 12, 28, 0);
    now_ms = 10;
    ui.begin(now_ms);
    snap("splash");
    ui.key(K_ENTER, now_ms);
    now_ms = 8000;
    snap("no_gnss");
    now_ms += 1000;
    second(t, 0);
    feed(nmea("GPTXT,01,01,02,SW=URANUS6,V6.3.8.0"));
    snap("searching");
    now_ms += 1000;
    second(++t, 44);
    snap("waiting");
    for (int i = 0; i < 4; i++) {
        now_ms += 4000;
        second(t += 4, 44);
        feed(std::string(kDemo[i]) + "\r\n");
    }
    now_ms += 1000;
    snap("list_live");
    ui.key(K_DOWN, now_ms);
    ui.key(K_ENTER, now_ms);
    snap("marine");
    ui.key(K_DOWN, now_ms);
    ui.key(K_DOWN, now_ms);
    ui.key(K_DOWN, now_ms);
    ui.key(K_DOWN, now_ms);
    snap("marine_end");
    ui.key(K_TAB, now_ms);
    snap("status");
    ui.key('h', now_ms);
    snap("help");
    ui.key('h', now_ms);
    ui.key(K_TAB, now_ms);
    ui.key('d', now_ms);
    snap("demo_list");
    for (int i = 0; i < 7; i++) ui.key(K_DOWN, now_ms);
    snap("demo_list2");
    for (int i = 0; i < 7; i++) ui.key(K_UP, now_ms);
    ui.key(K_ENTER, now_ms);
    for (int i = 0; i < 12; i++) {
        char name[16];
        snprintf(name, sizeof name, "demo%02d", i);
        snap(name);
        ui.key(K_DOWN, now_ms);
        ui.key(K_DOWN, now_ms);
        ui.key(K_DOWN, now_ms);
        snprintf(name, sizeof name, "demo%02d_b", i);
        snap(name);
        ui.key(K_RIGHT, now_ms);
    }
    if (extra) { /* 好きな電文の見え方を確かめる */
        ui.key('d', now_ms);
        feed(std::string(extra) + "\r\n");
        for (int i = 0; i < 9; i++) ui.key(K_UP, now_ms);
        snap("extra_list");
        ui.key(K_ENTER, now_ms);
        snap("extra");
        for (int i = 0; i < 4; i++) ui.key(K_DOWN, now_ms);
        snap("extra_b");
    }
    return 0;
}

/* ゴシックにない漢字だけを efont から絵にして、firmware/src/core/rare_gen.h に書く */
static int make_rare(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    const std::string rare = "匝咋姶嬬孀宍嶽揖梼椹燧狛畷砺肱舘苅苓蘂騨";
    fprintf(f, "// qzss_sim --rare が作ったファイル。手で直さない。\n"
               "// lgfxJapanGothic にない地名の漢字。M5GFX に入っている efont（12・16 ドット）から\n"
               "#pragma once\n#include <stdint.h>\n"
               "static const char kRare[] = \"%s\";\n", rare.c_str());
    for (int size : {12, 16}) {
        lgfx::LGFX_Sprite g;
        g.setColorDepth(8);
        g.createSprite(16, 16);
        g.setFont(size == 12 ? (const lgfx::IFont *)&fonts::efontJA_12 : (const lgfx::IFont *)&fonts::efontJA_16);
        g.setTextColor(TFT_WHITE);
        fprintf(f, "static const uint8_t kRare%d[][%d] = {\n", size, size * 2);
        for (size_t i = 0; i < rare.size(); i += 3) {
            g.fillScreen(TFT_BLACK);
            g.drawString(rare.substr(i, 3).c_str(), 0, 0);
            fprintf(f, "    {");
            for (int y = 0; y < size; y++) {
                int v = 0;
                for (int x = 0; x < 16; x++) v = v << 1 | (g.readPixel(x, y) != 0);
                fprintf(f, "0x%02X,0x%02X%s", v >> 8, v & 255, y < size - 1 ? "," : "");
            }
            fprintf(f, "},\n");
        }
        fprintf(f, "};\n");
    }
    fclose(f);
    return 0;
}

/* ---- 窓で動かす ---- */
static M5GFX lcd;
static lgfx::LGFX_Sprite canvas(&lcd);
static std::deque<int> keys;

static int key_watch(void *, SDL_Event *e) {
    if (e->type != SDL_KEYDOWN) return 0;
    switch (e->key.keysym.sym) {
        case SDLK_UP: keys.push_back(K_UP); break;
        case SDLK_DOWN: keys.push_back(K_DOWN); break;
        case SDLK_LEFT: keys.push_back(K_LEFT); break;
        case SDLK_RIGHT: keys.push_back(K_RIGHT); break;
        case SDLK_RETURN: keys.push_back(K_ENTER); break;
        case SDLK_ESCAPE: keys.push_back(K_ESC); break;
        case SDLK_TAB: keys.push_back(K_TAB); break;
        case SDLK_BACKSPACE: keys.push_back(K_BACKSPACE); break;
        default:
            if (e->key.keysym.sym < 0x80) keys.push_back((int)e->key.keysym.sym);
    }
    return 0;
}

static int user_main(bool *running) {
    lcd.init();
    canvas.setColorDepth(16);
    canvas.createSprite(240, 135);
    SDL_AddEventWatch(key_watch, nullptr);
    rx.on_message = on_message;
    ui.battery = 78;
    ui.sd_ok = true;
    uint32_t start = SDL_GetTicks();
    int64_t t0 = (int64_t)time(nullptr);
    ui.begin(0);
    feed(nmea("GPTXT,01,01,02,SW=URANUS6,V6.3.8.0"));
    uint32_t last = 0;
    while (*running) {
        now_ms = SDL_GetTicks() - start;
        uint32_t s = now_ms / 1000;
        if (s != last) {
            last = s;
            second(t0 + s, s < 8 ? 0 : 40 + (int)(s % 5));
            if (s >= 12 && s % 4 == 0) feed(std::string(kDemo[s / 4 % 4]) + "\r\n");
        }
        while (!keys.empty()) {
            ui.key(keys.front(), now_ms);
            keys.pop_front();
        }
        if (ui.draw(canvas, now_ms)) canvas.pushSprite(0, 0);
        SDL_Delay(10);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 2 && strcmp(argv[1], "--shots") == 0) return shots(argv[2], argc > 3 ? argv[3] : nullptr);
    if (argc > 2 && strcmp(argv[1], "--rare") == 0) return make_rare(argv[2]);
    return lgfx::Panel_sdl::main(user_main, 8);
}
