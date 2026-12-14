#!/usr/bin/env python3
"""AT6668 version query / L1S enable test through gnss_bridge.

Usage:
  python3 l1s_test.py PORT version          # read-only: $PCAS06 queries
  python3 l1s_test.py PORT enable [SECONDS] # enable L1S + $QZQSM, then observe

Nothing is saved to the module: $PCAS00 is never sent.
Raw bytes and timestamped TX/RX lines are written to logs/.
Commands from https://github.com/qpsk1234/firmware (docs/L1S-SPEC.md).
"""
import os
import sys
import time
from collections import Counter, defaultdict

import serial

CFG_MSG_QZQSM_ON = bytes.fromhex("BACE040006014E19010052190701")


def checksum(body):
    x = 0
    for ch in body:
        x ^= ord(ch)
    return f"{x:02X}"


def nmea(body):
    return f"${body}*{checksum(body)}\r\n".encode()


def casic_ok(frame):
    """CASIC checksum: (id<<24)+(class<<16)+len + sum of LE uint32 payload."""
    n = int.from_bytes(frame[2:4], "little")
    ck = (frame[5] << 24) + (frame[4] << 16) + n
    for i in range(6, 6 + n, 4):
        ck += int.from_bytes(frame[i:i + 4], "little")
    return (ck & 0xFFFFFFFF) == int.from_bytes(frame[6 + n:10 + n], "little")


def crc24q(value):
    """CRC-24Q as the remainder of polynomial division by 0x1864CFB."""
    rest = value << 24
    while rest.bit_length() > 24:
        rest ^= 0x1864CFB << (rest.bit_length() - 25)
    return rest


def main():
    port, mode = sys.argv[1], sys.argv[2]
    if mode not in ("version", "enable"):
        sys.exit(__doc__)
    queries = [(3, nmea("PCAS06,0")), (5, nmea("PCAS06,1"))]
    if mode == "version":
        plan, duration = queries, 12
    else:
        plan = [(3, nmea("PCAS04,FF")), (5, CFG_MSG_QZQSM_ON),
                (7, nmea("PCAS06,0"))]
        duration = int(sys.argv[3]) if len(sys.argv) > 3 else 300
    assert casic_ok(CFG_MSG_QZQSM_ON)

    os.makedirs("logs", exist_ok=True)
    base = time.strftime(f"logs/l1s_{mode}_%Y%m%d_%H%M%S")
    raw_log = open(base + ".log", "wb", buffering=0)
    txt_log = open(base + ".lines.txt", "w", buffering=1)

    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.2
    s.dtr, s.rts = True, False
    s.open()

    def note(msg, show=True):
        line = f"{time.strftime('%H:%M:%S')} {msg}"
        txt_log.write(line + "\n")
        if show:
            print(line, flush=True)

    counts, gq, frames = Counter(), defaultdict(int), []
    buf = b""
    start = time.time()
    while time.time() - start < duration:
        if plan and time.time() - start >= plan[0][0]:
            data = plan.pop(0)[1]
            s.write(data)
            note("SENT " + (data.decode().strip() if data[:1] == b"$"
                            else data.hex(" ").upper()))
        chunk = s.read(4096)
        raw_log.write(chunk)
        buf += chunk
        while True:
            # Binary CASIC frame and text lines share the stream.
            b, nl = buf.find(b"\xba\xce"), buf.find(b"\n")
            if b >= 0 and (nl < 0 or b < nl):
                if len(buf) < b + 4:
                    break
                size = int.from_bytes(buf[b + 2:b + 4], "little") + 10
                if size > 2100:
                    buf = buf[:b] + buf[b + 2:]
                    continue
                if len(buf) < b + size:
                    break
                fr = buf[b:b + size]
                buf = buf[:b] + buf[b + size:]
                kind = {(5, 1): "ACK", (5, 0): "NAK"}.get((fr[4], fr[5]), "CASIC")
                ok = size % 4 == 2 and casic_ok(fr)
                counts[kind] += 1
                note(f"{kind} checksum_ok={ok} {fr.hex(' ')}")
                continue
            if nl < 0:
                break
            line = buf[:nl].decode("ascii", "replace").strip()
            buf = buf[nl + 1:]
            if not line:
                continue
            if line[0] == "#":
                note(line)
                continue
            body, star, cs = line[1:].rpartition("*")
            if line[0] != "$" or not star or checksum(body) != cs.upper():
                counts["bad line"] += 1
                note("BAD " + line, show=False)
                continue
            sid = body[:5]
            counts[sid] += 1
            f = body.split(",")
            show = sid == "GPTXT" and "ANTENNA" not in line
            if sid == "GQGSV" and len(f) % 4 == 1:  # NMEA 4.1: signal ID last
                for i in range(4, len(f) - 4, 4):
                    snr = int(f[i + 3]) if f[i + 3].isdigit() else 0
                    key = (f[-1], f[i])
                    gq[key] = max(gq[key], snr)
            if sid == "QZQSM":
                if len(f) == 3 and len(f[2]) == 63:
                    v = int(f[2], 16) >> 2
                    good = crc24q(v >> 24) == v & 0xFFFFFF
                    mt = (v >> 236) & 0x3F
                    frames.append((f[1], mt, good))
                    note(f"MT={mt} CRC_OK={good} {line}")
                    show = False
                else:
                    counts["QZQSM empty"] += 1
            note(line, show=show)

    print("---- summary ----")
    print(dict(counts.most_common()))
    print("GQGSV (signal ID, satellite) -> max SNR:", dict(sorted(gq.items())))
    print(f"QZQSM data frames: {len(frames)}",
          Counter(frames).most_common())
    print("log:", base + ".log")


if __name__ == "__main__":
    main()
