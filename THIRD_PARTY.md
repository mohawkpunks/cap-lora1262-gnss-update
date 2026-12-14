# ライセンスの範囲と、使っている部品

`gnss-update/`（GNSS の更新キット）は別の扱いです。[MIT ライセンス](gnss-update/LICENSE)と[部品の一覧](gnss-update/THIRD_PARTY.md)を見てください。以下はアプリの説明です。

このアプリの**自作の部分は [CC0 1.0](LICENSE)** です。作者は権利をできるかぎり手放しているので、だれでも、どんな目的でも、断りなく使えます。

**CC0 は、ほかの人が作った部分には及びません。** 下の表のものは、それぞれのライセンスに従ってください。

## ソースの中にある、ほかの人の成果

| ファイル | 出どころ | ライセンス |
|---|---|---|
| `firmware/src/core/dcr.cpp`、`dcx.cpp` | [azarashi](https://github.com/nbtk/azarashi) 0.17.1 の解読の手順と文を C++ に移したもの | MIT、Copyright (c) 2022 NBTK（[全文](third_party/azarashi/LICENSE)） |
| `firmware/src/core/tables_gen.cpp`、`tables_gen.h` | azarashi のコード表を変換したもの | 同上 |
| `firmware/src/core/demo.h` | azarashi のテスト用の電文と、`samples/` の電文 | azarashi の分は同上 |
| `test/messages/` | azarashi のテスト用の電文 | 同上 |
| `firmware/src/core/rare_gen.h` | efont の漢字 20 字の絵 | 3 条項 BSD（[全文](licenses/efont.txt)） |

これらを移植・変換するときに作者が書いた部分も、CC0 です。元の著作物の分は、上の表のライセンスのままです。再配布するときは、著作権表示とライセンス文を残してください。

`firmware/src/core/timeutil.cpp` の日付の計算は、Howard Hinnant さんが公開しているアルゴリズム（[chrono-Compatible Low-Level Date Algorithms](https://howardhinnant.github.io/date_algorithms.html)、パブリックドメイン）と同じ方法です。

GNSS の受信を有効にする命令は、[qpsk1234 さんの L1S-SPEC.md](https://github.com/qpsk1234/firmware/blob/l1s-develop/docs/L1S-SPEC.md) を参考にしました。コードは写していません。

## 完成品（QZSS.bin）に入っている部品

ビルドの結果の一覧（リンクマップ）で、入っていることを確かめたものです。

| 名前 | 版 | ライセンス | 全文 |
|---|---|---|---|
| [M5GFX](https://github.com/m5stack/M5GFX) | 0.2.34 | MIT | [M5GFX.txt](licenses/M5GFX.txt) |
| [M5Unified](https://github.com/m5stack/M5Unified) | 0.2.27 | MIT | [M5Unified.txt](licenses/M5Unified.txt) |
| [M5Cardputer](https://github.com/m5stack/M5Cardputer) | 1.1.1 | MIT | [M5Cardputer.txt](licenses/M5Cardputer.txt) |
| [LovyanGFX](https://github.com/lovyan03/LovyanGFX) | M5GFX に含まれる | 2 条項 BSD ほか | [LovyanGFX.txt](licenses/LovyanGFX.txt) |
| IPA フォントを変換したデータ | M5GFX に含まれる | IPA フォントライセンス v1.0 | [IPA_Font_License_Agreement_v1.0.txt](licenses/IPA_Font_License_Agreement_v1.0.txt) |
| efont（漢字 20 字） | M5GFX に含まれる | 3 条項 BSD | [efont.txt](licenses/efont.txt) |
| Adafruit GFX の文字 | M5GFX に含まれる | 2 条項 BSD | [Adafruit_GFX.txt](licenses/Adafruit_GFX.txt) |
| Adafruit TCA8418 | M5Cardputer に含まれる | 3 条項 BSD | [Adafruit_TCA8418.txt](licenses/Adafruit_TCA8418.txt) |
| azarashi から作った部分 | 0.17.1 | MIT | [LICENSE](third_party/azarashi/LICENSE) |
| [arduino-esp32](https://github.com/espressif/arduino-esp32) | 3.3.5 | LGPL-2.1（一部は Apache-2.0） | [LGPL-2.1.txt](licenses/LGPL-2.1.txt) |
| [ESP-IDF](https://github.com/espressif/esp-idf) | 5.5 系 | Apache-2.0 | [Apache-2.0.txt](licenses/Apache-2.0.txt) |

次は ESP-IDF と一緒に入る部品です。

| 名前 | ライセンス | 全文 |
|---|---|---|
| FreeRTOS | MIT | [FreeRTOS.txt](licenses/FreeRTOS.txt) |
| FatFs | BSD 形式 | [FatFs.txt](licenses/FatFs.txt) |
| TLSF | 3 条項 BSD | [TLSF.txt](licenses/TLSF.txt) |
| Mbed TLS（暗号の部品だけ） | Apache-2.0 または GPL-2.0 以降。ここでは Apache-2.0 を選ぶ | [Apache-2.0.txt](licenses/Apache-2.0.txt) |
| newlib | BSD など | [newlib.txt](licenses/newlib.txt) |
| Xtensa HAL | MIT | [Xtensa_HAL.txt](licenses/Xtensa_HAL.txt) |
| GCC の実行時ライブラリ（libgcc、libstdc++） | GPL-3.0 ＋ 実行時ライブラリ例外 | [GPL-3.0.txt](licenses/GPL-3.0.txt)、[例外](licenses/GCC_Runtime_Library_Exception.txt) |

## QZSS.bin を配るとき

- この `THIRD_PARTY.md`、`licenses/`、`third_party/azarashi/LICENSE` を一緒に配る
- その `QZSS.bin` を作ったソースも、同じ場所で公開する。arduino-esp32（LGPL-2.1）を別の版に替えて作り直せるようにするため。作り方は APP.md にある。使う版は `firmware/platformio.ini` で指定している

### 日本語フォントについて

画面の文字に、IPA フォントから変換されたデータ（M5GFX の `lgfxJapanGothic_12` と `lgfxJapanGothic_16`）を使っています。このデータには IPA フォントライセンス v1.0 が適用されます。

- 変換後のデータと変換の手順：[M5GFX 0.2.34 の `src/lgfx/Fonts/IPA`](https://github.com/m5stack/M5GFX/tree/0.2.34/src/lgfx/Fonts/IPA)
- 元のフォント：[IPA フォント](https://moji.or.jp/ipafont/)
- 差し替える方法：元のフォントを上の手順で変換し、`firmware/src/core/ui.cpp` の `font_s` と `font_m` の `setFont(...)` に指定して、ビルドし直す

## 同梱していないもの

- テストだけで使う：azarashi（MIT）とその依存部品
- PC のシミュレーターだけで使う：SDL2（zlib ライセンス）、pillow
- ビルドで取り込まれるが、`QZSS.bin` には入っていない：IRremote（MIT）
