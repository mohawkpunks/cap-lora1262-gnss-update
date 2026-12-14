/* 画面（240x135）。実機と PC のシミュレーター（sim/）で同じものを使う。
 * 描くのは 1 枚の絵（スプライト）で、できあがったら呼んだ側が画面に送る */
#pragma once
#include <M5GFX.h>

#include "alerts.h"
#include "receiver.h"

/* キーの番号（hw/input.h と同じ。文字はそのまま） */
enum : int {
    K_NONE = 0,
    K_BACKSPACE = 0x08,
    K_TAB = 0x09,
    K_ENTER = 0x0D,
    K_ESC = 0x1B,
    K_UP = 0x100,
    K_DOWN,
    K_LEFT,
    K_RIGHT,
};

class Ui {
public:
    Ui(AlertList &live, Receiver &rx) : live_(live), rx_(rx) {}

    /* 実機の側から知らせるもの */
    int battery = -1;       /* %。分からなければ -1 */
    bool sd_ok = false;     /* 記録を残せる */

    void begin(uint32_t ms);
    void key(int code, uint32_t ms);
    /* 新しい知らせが届いた（一覧の先頭に入っている） */
    void on_new(uint32_t ms);
    /* 描き直したら true。変わりがなければ何もしない */
    bool draw(lgfx::LGFX_Sprite &g, uint32_t ms);

private:
    enum class Page { Splash, List, Detail, Status, Help };
    struct Row { /* くわしい画面の 1 行（折り返したあと） */
        uint8_t style;
        std::string text;
    };

    AlertList &list() { return demo_ ? demo_list_ : live_; }
    void open(int i, uint32_t ms);
    void load_demo(uint32_t ms);
    void build_rows(lgfx::LGFX_Sprite &g, const Report &r, const Alert &a);
    void wrap(lgfx::LGFX_Sprite &g, uint8_t style, const std::string &s);

    void header(lgfx::LGFX_Sprite &g, const char *title, uint32_t ms);
    void footer(lgfx::LGFX_Sprite &g, const char *hint);
    void draw_splash(lgfx::LGFX_Sprite &g);
    void draw_list(lgfx::LGFX_Sprite &g, uint32_t ms);
    void draw_waiting(lgfx::LGFX_Sprite &g, uint32_t ms);
    void draw_detail(lgfx::LGFX_Sprite &g, uint32_t ms);
    void draw_status(lgfx::LGFX_Sprite &g, uint32_t ms);
    void draw_help(lgfx::LGFX_Sprite &g);

    AlertList &live_;
    Receiver &rx_;
    AlertList demo_list_;
    bool demo_ = false;
    Page page_ = Page::Splash, back_ = Page::List;
    uint32_t splash_ms_ = 0, drawn_s_ = 0;
    bool dirty_ = true;
    int sel_ = 0, top_ = 0;
    std::vector<Row> rows_;
    bool rows_ready_ = false;
    int scroll_ = 0, scroll_max_ = 0;
};
