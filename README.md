# Cap LoRa-1262 の GNSS を更新して、みちびきの災危通報を受信する

※ ブラウザの自動翻訳は**オフ**にしてお読みください（文章が変わることがあります）。

## 📢 テスター募集中

**更新の手順を試してくださる方を募集しています。** 更新せずに、アプリの画面を見た感想や、お持ちの Cap の GNSS の版を教えていただくだけでも助かります。
👉 **[参加のしかたと注意](TESTERS.md)**

⬇️ ダウンロード：**[配布ページ（Releases）](https://github.com/mohawkpunks/cap-lora1262-gnss-update/releases)**

---

> **English summary:** M5Stack's official AT6668 update guide does not list the **Cap LoRa-1262** and assumes a USB-TTL adapter wired to the module. This kit updates the Cap's AT6668 GNSS to **V6.3.8.0** using the Cardputer ADV itself as the USB-UART bridge, with the Cap attached. V6.3.8.0 can output QZSS L1S disaster reports (`$QZQSM`). A standalone receiver app for the Cardputer ADV is also included. The Cap LoRa-1262 is **not** listed in M5Stack's official update guide, the update has been confirmed on **one unit only**, and a failed update may not be recoverable. Windows is required, because the official update tool runs only on Windows. **Testers wanted.** Documents and tools are in Japanese.

M5Stack の Cap LoRa-1262 に入っている GNSS（AT6668）を **V6.3.8.0** に更新する方法と道具です。
M5Stack の公式の更新ガイドは、GNSS の端子に変換器（USB-TTL）をつなぐ方法で、Cap LoRa-1262 は対象機器に載っていません。このキットでは **Cardputer ADV を変換器の代わり**にして、Cap を付けたまま更新します。
更新すると、みちびき（日本の測位衛星）が流している防災の知らせ「**災危通報**」を受信できるようになります。受信できれば、更新が効いている確かな証拠にもなります。

- 更新の前に Cardputer 本体のバックアップを取り、通信リハーサルを行います。不合格なら先に進めません
- 「[みちびきアプリ](APP.md)」で、更新が必要かを調べ、更新後は災危通報を Cardputer だけで日本語で読めます

## ⚠️ 重要事項（必ずお読みください）

- **テスト版です。** 更新に成功したと確認できているのは、まだ作者の 1 台だけです（2026-12-12、V6.3.2.0 → V6.3.8.0）
- **Cap LoRa-1262 は、M5Stack の公式の更新ガイドの対象機器に載っていません。** 更新は自己責任です
- 失敗すると、GNSS が動かなくなり、**直せないことがあります**
- **Windows 10 / 11 の PC が必要です。** 公式の更新ソフト（GnssToolKit3）が Windows 専用のためです
- 更新ソフトとファームウェアはここには入っていません。[公式ガイド](https://docs.m5stack.com/ja/guide/common/at6668_internal_fw_upgrade)から入手します

## 更新が必要か調べる

多くの方は更新が必要になると思われます。[みちびきアプリ](APP.md)を入れて Tab キーを押すと、GNSS の版が出ます。

| 版 | すること |
|---|---|
| V6.3.8.0 以上 | 更新は不要。そのまま[みちびきアプリ](APP.md)を使えます |
| それより古い | 下の流れで更新します |

## 更新の流れ

**今はテスター募集中です。** 更新する前に [TESTERS.md](TESTERS.md) を読み、Issue で知らせてください。

1. Cardputer の中のアプリと設定を PC に保存する
2. Cardputer に更新用ブリッジを入れる
3. 念のため、GNSS の版を確かめる（ほとんどの方は未更新だと思います。V6.3.8.0 以上なら更新は不要です）
4. 通信のリハーサルをする（約 7 分）
5. **公式の更新ソフトで GNSS を更新する（⚠️ ここだけは引き返せません。1〜4 でやめれば GNSS は元のままです）**
6. 災危通報を受信してみる（10 分）
7. Cardputer のアプリと設定を元に戻す

くわしい手順：**[更新キットの説明](gnss-update/README.md)**

## 更新後の確認（作者の 1 台）

- 災危通報を 10 分間で 148 件受信し、誤りは 0 件
- 更新キットの、更新以外の手順（バックアップ、リハーサル、受信、元に戻す）を、Windows の実機で最後まで確認
- GPS の位置と時刻も正常（10 分間、毎秒とぎれず測位）
- 電源を切っても更新は残り、3 日間とも受信できた

## 中身

| 場所 | 内容 |
|---|---|
| [gnss-update/](gnss-update/README.md) | GNSS の更新キット（Windows） |
| [APP.md](APP.md)、`firmware/` | みちびきアプリ（災危通報を日本語で読む。Cardputer ADV 用） |
| [TESTERS.md](TESTERS.md) | テスターの募集と、報告のしかた |

## ライセンスと出典

- みちびきアプリの自作の部分は [CC0 1.0](LICENSE)、更新キットの自作の部分は [MIT](gnss-update/LICENSE) です。ほかの人が作った部品は [THIRD_PARTY.md](THIRD_PARTY.md) と[キットの一覧](gnss-update/THIRD_PARTY.md)を見てください
- 受信を有効にする命令は、[qpsk1234 さんの L1S-SPEC](https://github.com/qpsk1234/firmware/blob/l1s-develop/docs/L1S-SPEC.md) によります
- M5Stack や、みちびきを運用する内閣府の公式なものではありません

受信は防災の参考用です。命を守る判断は、テレビ・ラジオや自治体の情報で確かめてください。
