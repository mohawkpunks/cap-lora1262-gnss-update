/* 日付と時刻の計算（UTC の秒）。機種によらず同じ結果にするため、自前で持つ */
#pragma once
#include <stdint.h>

struct Civil {
    int year, month, day, hour, minute, second;
};
static const int64_t JST = 9 * 3600;

int64_t to_epoch(int y, int mo, int d, int h = 0, int mi = 0, int s = 0);
Civil to_civil(int64_t t);
int days_in_month(int y, int mo);
bool is_leap(int y);
/* 曜日（月曜 = 0） */
int weekday_mon0(int64_t t);
