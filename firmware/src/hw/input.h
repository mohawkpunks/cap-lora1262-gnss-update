/* キー入力（bluesky-cardputerADV と同じもの）。Cardputer ADV のキーボードを読み、押したキーを 1 つずつ渡す。
 * ; . , / がそのまま上・下・左・右（キーに印刷された矢印の位置）。`（左上）は Esc
 *
 * 確かめるため、USB シリアルから 1 行ずつ命令を受ける（tools/serial_keys.py）：
 *   "t <名前>"（up down left right enter esc del tab か 1 文字）、"mem"、"reboot" */
#pragma once
#include <stdint.h>

#include "../core/ui.h" /* キーの番号 K_* */

enum : int { K_F1 = 0x110 }; /* Fn＋1〜9 */

struct KeyEvent {
    int code;    /* 文字（0x20〜0x7E）か K_* */
    bool repeat; /* 押し続けの繰り返し */
};

void input_begin();
/* たまっている押したキーを 1 つ取り出す。なければ false */
bool input_poll(KeyEvent *ev);
/* 文字を打つ画面か（; . , / を文字として渡す） */
void input_set_text_mode(bool on);
bool input_text_mode();
/* いま押されている修飾キー */
bool input_ctrl();
/* USB シリアルの命令のうち、ここで分からないものを渡す先 */
void input_set_serial_hook(void (*fn)(const char *line));
