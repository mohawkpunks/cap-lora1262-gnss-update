"""USB シリアルからキーを送り、出てくる記録を表示する（実機を手で触らずに確かめるため。firmware/src/hw/input.cpp）。

  python tools/serial_keys.py COM7 "<台本>" [最後に待つ秒数]

台本は空白で区切った並び（firmware/src/hw/input.cpp の命令になる）：
  t:<名前>     押す（up down left right enter esc del tab space f1..f9 か 1 文字）
  type:<文字>  文字を打つ（空白は + で書く）
  w:<ms>       待つ
  mem          空いている RAM を出す
例： python tools/serial_keys.py COM7 "t:down t:enter w:2000 type:hello+world mem" 3
"""
import sys
import threading
import time

import serial

port, script = sys.argv[1], sys.argv[2]
tail = float(sys.argv[3]) if len(sys.argv) > 3 else 2

ser = serial.Serial(port, 115200, timeout=0.1)
stop = False


def reader():
    while not stop:
        try:
            d = ser.read(4096)
        except serial.SerialException:
            return
        if d:
            sys.stdout.write(d.decode("utf-8", "replace"))
            sys.stdout.flush()


th = threading.Thread(target=reader, daemon=True)
th.start()
time.sleep(0.3)
for tok in script.split():
    if tok.startswith("w:"):
        time.sleep(int(tok[2:]) / 1000)
        continue
    if ":" not in tok:
        ser.write((tok + "\n").encode())  # mem・sd・ed・reboot など、そのまま送る命令
    else:
        kind, _, name = tok.partition(":")  # ls:/GB → "ls /GB"、t:start → "t start"
        ser.write(("%s %s\n" % (kind, name.replace("+", " "))).encode())
    time.sleep(0.15)
time.sleep(tail)
stop = True
th.join(1)
