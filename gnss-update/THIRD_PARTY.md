# 使っている部品

`fw_bridge.merged.bin` に含まれるもの：

| 名前 | 版 | ライセンス |
|---|---|---|
| [arduino-esp32](https://github.com/espressif/arduino-esp32)（ESP-IDF、TinyUSB などを含む） | 4.0.0 | LGPL-2.1 ほか（各部品の表示に従う） |
| [LovyanGFX](https://github.com/lovyan03/LovyanGFX) | 1.3.1 | `licenses/LovyanGFX.txt` |
| LovyanGFX 内の日本語フォント（IPA フォントを変換したもの） | 同上 | `licenses/IPA_Font_License_Agreement_v1.0.txt` |

### 日本語フォントについて

画面表示に、IPA フォントから変換されたデータ（LovyanGFX の `lgfxJapanGothicP_12`）を使っています。このデータには IPA フォントライセンス v1.0 が適用されます。

- 変換後のデータ：[LovyanGFX 1.3.1 の `src/lgfx/Fonts/IPA`](https://github.com/lovyan03/LovyanGFX/tree/1.3.1/src/lgfx/Fonts/IPA)
- 元のフォント：[IPA フォント](https://moji.or.jp/ipafont/)
- 差し替える方法：元のフォントを LovyanGFX で使える形式に変換し、`src/fw_bridge/fw_bridge.ino` の `canvas.setFont(...)` に指定して、下の手順でビルドします。

実行時に pip で入れるもの（同梱していない）：pyserial、esptool、azarashi とその依存部品。

## ブリッジを自分でビルドする

```
arduino-cli core install esp32:esp32@4.0.0
arduino-cli lib install LovyanGFX@1.3.1
arduino-cli compile --fqbn esp32:esp32:m5stack_cardputer:USBMode=default,CDCOnBoot=default,DebugLevel=none src/fw_bridge
```
