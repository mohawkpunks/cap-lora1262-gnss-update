"""M5Launcher で SD から入れるための .bin を作る。

  python tools/make_launcher_bin.py

先に PowerShell で `pio run -e cardputer` をしておく。dist/QZSS.bin（ブートローダー・区画表・アプリをまとめたもの）を作る。
M5Launcher はまとめた .bin からアプリを取り出して入れる。SD のルートなどに置き、Launcher の「SD」から選んで入れる。
dist/ は git に入れない
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(HERE, "firmware", ".pio", "build", "cardputer")
OUT = os.path.join(HERE, "dist", "QZSS.bin")

parts = [("0x0", "bootloader.bin"), ("0x8000", "partitions.bin"), ("0x10000", "firmware.bin")]
for _, name in parts:
    if not os.path.exists(os.path.join(BUILD, name)):
        sys.exit("not built yet: %s (run pio run -e cardputer)" % name)
os.makedirs(os.path.dirname(OUT), exist_ok=True)
cmd = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "merge-bin", "-o", OUT,
       "--flash-mode", "dio", "--flash-size", "8MB"]
for off, name in parts:
    cmd += [off, os.path.join(BUILD, name)]
subprocess.run(cmd, check=True)
print("wrote", OUT, os.path.getsize(OUT), "bytes")
