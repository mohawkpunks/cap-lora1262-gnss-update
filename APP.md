# みちびきアプリ（災危通報 for Cardputer ADV）

みちびき（日本の測位衛星）が流している防災の知らせ「災危通報」を、Cardputer ADV だけで受信して日本語で出すアプリです。
Wi-Fi も PC も要りません。M5Launcher から起動します。

> 届かないことや遅れることがあります。命を守る判断は、テレビ・ラジオや自治体の情報で確かめてください。

**いまの状態（2026-12-14）：実機（Cardputer ADV ＋ Cap LoRa-1262）で、M5Launcher からの起動と災危通報の受信を確かめた。拡張（MT=44）の実際の放送は、まだ確かめていない。**

> **先に Cap の GNSS の更新が必要な方が多いと思われます。** 更新の方法と注意は[最初のページ](README.md)にあります。更新しなくても、D キーの「見本」で画面を試せます。

**更新の確認にも使えます。** Tab キーの画面で GNSS の版が分かります。更新のあと、空の見える場所で災危通報が届けば、更新が効いている証拠です（作者の Cap では、更新前の V6.3.2.0 では、受信の命令を送っても 0 件でした）。

## 要るもの
- M5Stack Cardputer ADV と Cap LoRa-1262（GNSS のソフトが **V6.3.8.0 以上**。古いと受信できない。版は Tab キーの画面で分かる。更新の道具は [gnss-update](gnss-update/README.md)。公式の更新ソフトが **Windows 専用**なので、更新には Windows の PC が要る。**失敗すると直せないことがある**）
- microSD カード（なくても動くが、記録が残らない）
- 空が広く見える場所

## 使い方
| キー | すること |
|---|---|
| `;` `.`（↑↓） | 選ぶ・文を送る |
| Enter | 読む |
| `,` `/`（←→） | 読んでいるとき、前・次の知らせ |
| `` ` ``（Esc） | 戻る |
| Tab | 受信の状態（衛星の強さ・最後に届いた時刻など） |
| D | 見本を見る・やめる（受信していなくても、地震・津波などの画面を見られる） |
| H | 説明 |

- 色：赤＝最優先、橙＝優先、青＝通常、緑＝訓練・試験、灰＝解除
- 同じ知らせは何度も届くので、1 つにまとめて回数を数える
- 最優先の知らせ（訓練を除く）は、届くとすぐに開く
- 上の棒 4 本：みちびきの電波の強さ。緑なら知らせも届いている、橙なら電波だけ

## 記録
届いた知らせは SD の `/qzss/log.txt` に残り、次に起動したときも一覧に出ます。**今いる場所（緯度・経度）は記録しません。**

## 日本語にできるもの
- 気象庁の防災気象情報（MT=43）：緊急地震速報・震源・震度・南海トラフ・津波・北西太平洋津波・火山・降灰・気象・洪水・台風・海上の全部
- 拡張（MT=44）：L アラート・J アラート・自治体・海外の機関。災害ごとの細かい数字（A17・A18）は「付いている」とだけ出す。海外の機関の指示の文は英語のまま
- 読めない電文も、種類と 16 進で出す

## 作る・入れる（PowerShell から）
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e cardputer -d firmware
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/make_launcher_bin.py
```
できた `dist/QZSS.bin`（または[配布ページ](https://github.com/mohawkpunks/cap-lora1262-gnss-update/releases)の `QZSS.bin`）を SD に置き、M5Launcher の「SD」から入れます。

## 確かめ方
- 解読：`test/compare.py`（azarashi の出す文と比べる。使い方はファイルの先頭）
- 画面：`sim/`（PC の窓で同じ画面が動く。作り方は `sim/CMakeLists.txt` の先頭）
- 実機：`tools/serial_keys.py COM7 "stat"`（受信の状態を出す）

## ライセンス
自作の部分は [CC0 1.0](LICENSE) です（`gnss-update/` だけは [MIT](gnss-update/LICENSE)）。権利をできるかぎり手放しているので、自由に使ってください。
**ほかの人が作った部分（azarashi、フォント、ライブラリなど）は、それぞれのライセンスのままです。** 範囲と一覧は [THIRD_PARTY.md](THIRD_PARTY.md) にあります。

## 出典
- 解読の決まりとコード表は [azarashi](https://github.com/nbtk/azarashi) 0.17.1（MIT、Copyright (c) 2022 NBTK）から作りました。全文は `third_party/azarashi/LICENSE`
- M5Cardputer・M5Unified・M5GFX（MIT）を使います
- GNSS の命令は [qpsk1234 さんの仕様書](https://github.com/qpsk1234/firmware/blob/l1s-develop/docs/L1S-SPEC.md) によります
