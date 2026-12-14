/* 届いた知らせの記録。SD の /qzss/log.txt に 1 行ずつ足す：
 *   2026-12-12T12:34:56Z $QZQSM,56,...*70
 * 位置（緯度・経度）は書かない */
#pragma once
#include "../core/alerts.h"

/* ほかの SPI の相手（LoRa）を黙らせる。画面や SD を始める前に必ず呼ぶ */
void store_quiet_lora();
bool store_begin();
/* 記録を読んで、一覧の元にする（新しいものから AlertList::kMax まで） */
void store_load(AlertList *list);
/* 1 行足す。時刻が分からなければ now = 0 */
bool store_append(const Message &m, int sat, int64_t now);
