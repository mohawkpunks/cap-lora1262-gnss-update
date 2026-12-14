#!/bin/sh
# 見本の電文（firmware/src/core/demo.h）を test/messages と samples から作る。並びは古い順（最後のものが一覧の先頭）
cd "$(dirname "$0")/.."
all=$(cat samples/*.txt test/messages/azarashi_*.txt)
pick() { echo "$all" | grep -m1 "$1" | sed 's/.*/    "&",/'; }
{
cat <<'H'
// tools/make_demo.sh が作ったファイル。画面で D を押すと出る見本。
// 実際に放送された電文（訓練・試験のものを多く含む）。samples/ と、azarashi の試験用の電文（MIT、third_party/azarashi/LICENSE）から
#pragma once
static const char *const kDemo[] = {
H
echo "$all" | awk -F, '/^\$QZQSM/{k=substr($3,3,50); if(!s[k]++ && n++<4) print "    \""$0"\","}'   # 海上警報 4 種類
pick ADE4E01900064003003068004D                          # 台風
pick AD14540200035C                                      # 震源
pick AFC454450005445341                                  # 火山
pick AFDC5451800160A8F5                                  # 洪水
echo "$all" | grep "AFA454318002" | awk '!s[$0]++{print "    \""$0"\","}'   # 南海トラフ（27 通で 1 つの文）
pick AD54E0170001B02EE0                                  # 竜巻注意情報
pick AFD454518001113880                                  # 大雨特別警報
pick "B0840DE2119159208000000000000000001FFFFFFFFFFFC0"                                             # J アラートの試験
pick AF9C54228005422CB2                                  # 震度
pick AFAC542C8001E8F67C                                  # 津波
pick AF8C542000DB240000                                  # 緊急地震速報
echo "};"
} > firmware/src/core/demo.h
