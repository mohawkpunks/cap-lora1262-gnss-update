#!/usr/bin/env python3
"""fw_bridge のリハーサル (T2〜T5)。

使い方: py bridge_test.py COM15 t2 t3 t5      (t3 は T4 も続けて行う)
        py bridge_test.py COM15 scan          (今の GNSS の速度を探すだけ)

設定保存命令 $PCAS00 は送らない。結果は logs/rehearsal_*.txt にも残す。
"""
import os
import sys
import time

import serial

os.makedirs("logs", exist_ok=True)
LOG = open(time.strftime("logs/rehearsal_%Y%m%d_%H%M%S.txt"), "w", encoding="utf-8", buffering=1)


def say(msg=""):
    line = f"{time.strftime('%H:%M:%S')} {msg}"
    print(line, flush=True)
    LOG.write(line + "\n")


def nmea(body):
    x = 0
    for ch in body.encode():
        x ^= ch
    return f"${body}*{x:02X}\r\n".encode()


def valid(line):
    body, star, cs = line.strip()[1:].rpartition(b"*")
    x = 0
    for ch in body:
        x ^= ch
    return line[:1] == b"$" and star == b"*" and cs.upper() == b"%02X" % x


def open_port(port, baud, dtr=True, rts=False):
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, baud, 0.1
    s.dtr, s.rts = dtr, rts
    s.open()
    return s


class Reader:
    """受信データを数え、行ごとにチェックサムを確かめる。"""

    def __init__(self, s):
        self.s, self.buf, self.synced = s, b"", False
        self.bytes = self.good = self.bad = self.sw = 0
        self.times, self.bad_lines = [], []

    def resync(self):
        self.s.reset_input_buffer()
        self.buf, self.synced = b"", False

    def run(self, seconds, action=None):
        end = time.time() + seconds
        while time.time() < end:
            if action:
                action()
            self.feed(self.s.read(max(1, self.s.in_waiting)))
        return self

    def feed(self, data):
        self.bytes += len(data)
        self.buf += data
        *lines, self.buf = self.buf.split(b"\n")
        for line in lines:
            if not self.synced:  # 開いた直後の途中からの行は数えない
                self.synced = True
                continue
            if valid(line):
                self.good += 1
                if b"SW=" in line:
                    self.sw += 1
                if line[3:6] == b"GGA":
                    self.times.append(line.split(b",")[1].decode())
            else:
                self.bad += 1
                self.bad_lines.append(line[:90])

    def gaps(self):
        """GGA の時刻が1秒ずつ進んでいない箇所の数。時刻が空なら None。"""
        if not self.times or not all(self.times):
            return None
        t = [int(x[:2]) * 3600 + int(x[2:4]) * 60 + int(x[4:6]) for x in self.times]
        return sum((b - a) % 86400 != 1 for a, b in zip(t, t[1:]))

    def summary(self):
        return (f"{self.bytes}バイト 正しい行={self.good} 壊れた行={self.bad} "
                f"GGA={len(self.times)} 時刻の飛び={self.gaps()}")


results = []


def judge(name, ok, detail):
    results.append((name, ok))
    say(f"[{'合格' if ok else '不合格'}] {name}: {detail}")


def t2(port):
    say("== T2a DTR/RTS を動かす")
    s = open_port(port, 115200)
    r = Reader(s).run(2)
    patterns = [(0, 0), (0, 1), (1, 1), (1, 0), (0, 0),      # 標準部品が再起動に使う順番
                (0, 1), (1, 0), (0, 0), (1, 1), (0, 1), (0, 0), (1, 0)]  # esptool 風ほか
    toggles = 0
    for _ in range(10):
        for d, t in patterns:
            s.dtr, s.rts = bool(d), bool(t)
            toggles += 1
            r.run(0.1)
    judge("T2a DTR/RTS", r.bad == 0 and r.gaps() in (0, None) and len(r.times) >= 12,
          f"{toggles}回操作 " + r.summary())

    s.dtr = s.rts = False
    r = Reader(s)
    r.resync()
    r.run(5)
    judge("T2b DTRオフのまま受信", r.good > 50 and r.bad == 0, r.summary())
    s.dtr = True

    say("== T2c 大量送信 (無害な改行 23040バイト ≒ 2秒ぶん)")
    s.write_timeout = 20
    r = Reader(s)
    r.resync()
    t = time.time()
    for _ in range(45):
        s.write(b"\r\n" * 256)
    s.write(nmea("PCAS06,0"))
    took = time.time() - t
    r.run(4)
    judge("T2c PCを待たせる・命令が届く", took > 1.5 and r.sw == 1 and r.bad == 0,
          f"送信に{took:.2f}秒 版の返事={r.sw}/1 " + r.summary())

    say("== T2d 1200bps で開いて戻す (標準部品ならリセットする操作)")
    s.baudrate = 1200
    s.dtr = False
    time.sleep(1)
    s.baudrate = 115200
    s.dtr = True
    time.sleep(0.5)
    r = Reader(s)
    r.resync()
    r.run(5)
    judge("T2d 1200bps", r.good > 50 and r.bad == 0, r.summary())
    s.close()


def t3(port):
    say("== T3 9600bps に下げる (開き直し)")
    s = open_port(port, 115200)
    Reader(s).run(2)
    s.write(nmea("PCAS01,1"))
    s.close()
    time.sleep(1)
    s = open_port(port, 9600)
    time.sleep(1)
    r = Reader(s)
    r.resync()
    r.run(12)
    judge("T3 9600bps", r.good > 30 and r.good > 10 * r.bad, r.summary())
    for b in r.bad_lines[:5]:
        say(f"   壊れた行: {b!r}")

    say("== T4 115200bps に戻す (開き直し)")
    s.write(nmea("PCAS01,5"))
    s.close()
    time.sleep(1)
    s = open_port(port, 115200)
    time.sleep(1)
    r = Reader(s)
    r.resync()
    r.run(8)
    judge("T4 115200bps", r.good > 80 and r.bad == 0, r.summary())

    say("== T4b 開いたまま、命令の直後に待たず速度を変える ×5往復")
    ok = 0
    for i in range(5):
        for code, baud in ((1, 9600), (5, 115200)):
            s.write(nmea(f"PCAS01,{code}"))
            s.baudrate = baud
            time.sleep(1.2)
            r = Reader(s)
            r.resync()
            r.run(3)
            good = r.good >= 10 and r.good > 5 * r.bad
            ok += good
            say(f"   {i + 1}往復目 {baud}: {'OK' if good else 'NG'} {r.summary()}")
            if not good:
                judge("T4b 即時の速度変更", False, f"{ok}回成功した後に失敗")
                s.close()
                return
    judge("T4b 即時の速度変更", ok == 10, f"{ok}/10回")
    s.close()


def t5(port, seconds=300):
    say(f"== T5 {seconds}秒流し続ける (10秒ごとに版を尋ねる)")
    time.sleep(3)  # 画面のバイト数を0から数え直させる
    s = open_port(port, 115200)
    r = Reader(s)
    sent, start = 0, time.time()
    while time.time() - start < seconds:
        r.run(10)
        if time.time() - start < seconds - 5:
            s.write(nmea("PCAS06,0"))
            sent += 1
    r.run(2)
    s.close()
    judge("T5 長時間", r.bad == 0 and r.gaps() in (0, None) and r.sw == sent
          and len(r.times) >= seconds - 2, f"版の返事={r.sw}/{sent} " + r.summary())
    for b in r.bad_lines[:10]:
        say(f"   壊れた行: {b!r}")
    say(f"画面と比べる値: GNSS→PC {r.bytes} / PC→GNSS {sent * len(nmea('PCAS06,0'))}")


def scan(port):
    for baud in (115200, 9600, 4800, 19200, 38400, 57600):
        s = open_port(port, baud)
        time.sleep(0.5)
        r = Reader(s)
        r.resync()
        r.run(3)
        s.close()
        say(f"{baud}: {r.summary()}")
        if r.good > 3:
            return


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    port = sys.argv[1]
    for name in sys.argv[2:]:
        {"t2": t2, "t3": t3, "t5": t5, "scan": scan}[name](port)
        if any(not ok for _, ok in results):
            say("不合格があるので、ここで止めます")
            break
    say("---- 結果 ----")
    for name, ok in results:
        say(f"{'合格' if ok else '不合格'}  {name}")


if __name__ == "__main__":
    main()
