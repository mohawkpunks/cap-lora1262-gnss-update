"""USB シリアルを読んで表示する（ベンチ・ログを見るため）。

  python tools/serial_log.py COM7 [秒数] [止める文字列] [送る文字]

止める文字列が出たら、または秒数が過ぎたら終わる。送る文字を指定すると、開いたあとに送る（'r' でベンチをやり直すなど）
"""
import sys
import time

import serial

port = sys.argv[1]
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 60
stop = sys.argv[3] if len(sys.argv) > 3 else None
send = sys.argv[4] if len(sys.argv) > 4 else None

end = time.time() + secs
ser = None
while ser is None and time.time() < end:
    try:
        ser = serial.Serial(port, 115200, timeout=0.2)
    except serial.SerialException:
        time.sleep(0.3)
if ser is None:
    sys.exit("cannot open " + port)
if send:
    time.sleep(0.3)
    ser.write(send.encode())
buf = b""
while time.time() < end:
    try:
        data = ser.read(4096)
    except serial.SerialException:
        ser.close()
        time.sleep(0.5)
        try:
            ser = serial.Serial(port, 115200, timeout=0.2)
        except serial.SerialException:
            pass
        continue
    if data:
        sys.stdout.write(data.decode("utf-8", "replace"))
        sys.stdout.flush()
        buf += data
        if stop and stop.encode() in buf:
            break
