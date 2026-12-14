"""C++ の解読（firmware/src/core）が azarashi と同じ結果になるか比べる。

  g++ -std=gnu++17 -O1 -o test/build/decode_cli.exe test/decode_cli.cpp $(ls firmware/src/core/*.cpp | grep -v ui.cpp) -static
  .venv/Scripts/python -X utf8 test/compare.py [ランダムな電文の数]

1. 本物・試験用の電文（samples/ と test/messages/）
2. ランダムに作った電文（地域などの大きな表は、表にある番号を選んで入れる）
MT=43 は文を 1 文字ずつ、MT=44 は項目ごとに比べる。
北西太平洋津波は azarashi が英語だけなので、時刻・高さの番号・地域を比べる。
"""
import datetime as dt
import glob
import importlib
import os
import random
import re
import subprocess
import sys

import azarashi
from azarashi.reports import dcr, dcx

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CLI = os.path.join(ROOT, "test", "build", "decode_cli.exe")
PAT = re.compile(r"\$QZQSM,\d+,[0-9A-Fa-f]{63}\*[0-9A-Fa-f]{2}")


def crc24q(v226):
    crc = 0
    for i in reversed(range(226)):
        top = (crc >> 23 ^ v226 >> i) & 1
        crc = crc << 1 & 0xFFFFFF
        if top:
            crc ^= 0x864CFB
    return crc


def nmea(v226, sat=55):
    body = "QZQSM,%d,%063X" % (sat, (v226 << 24 | crc24q(v226)) << 2)
    x = 0
    for c in body:
        x ^= ord(c)
    return "$%s*%02X" % (body, x)


def table(name):
    return list(getattr(importlib.import_module("azarashi.definitions.qzss.dcr." + name), name))


LG, VO, EP, TR, WR, FR, MR = map(table, """local_government volcano_name epicenter_and_hypocenter
    tsunami_forecast_region weather_forecast_region flood_forecast_region marine_forecast_region""".split())
EX1 = list(importlib.import_module("azarashi.definitions.qzss.dcx.ex1_target_area_code").ex1_target_area_code_ja)
# 災害の種類 → (位置, 長さ, 表)
BIG = {
    1: [(112, 10, EP)], 2: [(112, 10, EP)], 5: [(100 + 26 * i, 10, TR) for i in range(5)],
    8: [(76, 12, VO)] + [(88 + 23 * i, 23, LG) for i in range(5)],
    9: [(71, 12, VO)] + [(89 + 29 * i, 23, LG) for i in range(4)],
    10: [(61 + 24 * i, 19, WR) for i in range(6)], 11: [(57 + 44 * i, 40, FR) for i in range(3)],
    14: [(58 + 19 * i, 14, MR) for i in range(8)],
}


def put(v, pos, n, x):
    sh = 226 - pos - n
    return v & ~(((1 << n) - 1) << sh) | x << sh


def random_message(rnd):
    v = rnd.getrandbits(226)
    v = put(v, 0, 8, rnd.choice((0x53, 0x9A, 0xC6)))
    if rnd.random() < 0.7:
        dc = rnd.choice((1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 14, rnd.randrange(16)))
        v = put(v, 8, 6, 43)
        v = put(v, 17, 4, dc)
        v = put(v, 21, 4, rnd.randrange(1, 13) if rnd.random() < .98 else rnd.randrange(16))
        v = put(v, 214, 6, 1 if rnd.random() < .98 else rnd.randrange(64))
        if rnd.random() < .95:
            v = put(v, 30, 5, rnd.randrange(24))
            v = put(v, 35, 6, rnd.randrange(60))
        for pos, n, t in BIG.get(dc, ()):
            if rnd.random() < 0.85:
                v = put(v, pos, n, rnd.choice(t))
        if rnd.random() < 0.4:  # 途中で終わる電文
            cut = rnd.randrange(53, 214)
            v = put(v, cut, 214 - cut, 0)
        if dc in (1, 2) and rnd.random() < .5:
            v = put(v, 53, 9, 0)
    else:
        v = put(v, 8, 6, 44)
        if rnd.random() < .85:
            v = put(v, 26, 9, 111)
            v = put(v, 35, 5, rnd.choice((1, 2, 3, 4, rnd.randrange(32))))
        v = put(v, 67, 3, 0 if rnd.random() < .9 else rnd.randrange(8))
        if rnd.random() < .5:
            v = put(v, 80, 49, 0)
        if rnd.random() < .7:
            v = put(v, 146, 16, rnd.choice(EX1))
    return nmea(v)


def jst(t):
    t = t + dt.timedelta(hours=9)
    return "%d日%d時%d分" % (t.day, t.hour, t.minute)


def check_nw(r, out):
    """北西太平洋津波：日本語はこのアプリの訳なので、時刻・地域・並びの数を比べる"""
    ta = [x.split(": ", 1)[1] for x in out if x.startswith("津波到達予想時刻: ")]
    want = []
    for t, raw in zip(r.expected_tsunami_arrival_times, r.expected_tsunami_arrival_times_raw):
        if t is not None:
            want.append(jst(t))
        elif (raw["hour"], raw["minute"]) == (31, 63):
            want.append("到達済み、または不明")
        else:
            want.append("津波到達予想時刻(コード番号：%d)" % (raw["day"] << 11 | raw["hour"] << 6 | raw["minute"]))
    regions = [out[i + 1] for i, x in enumerate(out) if x.startswith("津波の高さ: ")]
    heights = [x.split(": ", 1)[1] for x in out if x.startswith("津波の高さ: ")]
    ja = {508: "10mより高い", 509: "巨大", 510: "高い", 511: "不明", 1: "0.3m~1m", 2: "1m~3m", 3: "3m~5m", 4: "5m~10m"}
    wh = [ja.get(h, "津波の高さ(コード番号：%d)" % h) for h in r.tsunami_heights_raw]
    return ta == want and regions == r.coastal_regions_en and heights == wh


def dcx_text(r):
    name = {dcx.LAlert: "L", dcx.JAlert: "J", dcx.MTInfo: "LOCAL", dcx.OutsideJapan: "OUTSIDE",
            dcx.Unknown: "UNKNOWN", dcx.NullMsg: "NULL"}[type(r)]
    s = ["DCX " + name]
    if name == "NULL":
        return s
    on = r.a6a7_hazard_onset_datetime
    s.append("onset none" if on is None else "onset %d" % on.timestamp())
    s.append("instruction " + (r.a11_japanese_library_ja or r.a11_international_library or ""))
    areas = []
    if not r.ignore_ex1 and name != "J":
        areas = [r.ex1_target_area_ja]
    if not r.ignore_ex8_to_ex9 and name == "J":
        areas = r.ex9_target_area_list_ja
    s.append("areas " + "".join("[%s]" % a for a in areas))
    if not r.ignore_a12_to_a16:
        c = r.camf
        from azarashi.decoders.camf.geometry import centre_latitude, centre_longitude, semi_axis
        s.append("ellipse %.5f %.5f %.2f %.2f %.4f" % (centre_latitude(c.a12), centre_longitude(c.a13),
                                                      semi_axis(c.a14), semi_axis(c.a15), -90 + 180 / 64 * c.a16))
    return s


def run(cases):
    """cases: (時刻, 行) か None（区切り）。違った数を返す"""
    inp = "".join("reset\n" if c is None else "%d %s\n" % (c[0].timestamp(), c[1]) for c in cases)
    out = subprocess.run([CLI], input=inp.encode(), stdout=subprocess.PIPE, check=True).stdout.decode().replace("\r\n", "\n")
    blocks = out.split("=====\n")[1:]
    cases_msg = [c for c in cases if c is not None]
    assert len(blocks) == len(cases_msg), (len(blocks), len(cases_msg))
    it = iter(blocks)
    bad, kinds = 0, {}
    for c in cases:
        if c is None:
            N = dcr.NankaiTroughEarthquake
            N.completed, N.reports, N.announcement = False, {}, None
            continue
        got = next(it)
        got = got[:-1] if got.endswith("\n") else got
        try:
            r = azarashi.decode(c[1], "nmea", timestamp=c[0])
        except azarashi.AzarashiInvalidMessageError as e:
            kinds["読めない"] = kinds.get("読めない", 0) + 1
            ok, want = got in ("UNREADABLE", "REJECTED"), "(azarashi: %s)" % e
        else:
            kinds[type(r).__name__] = kinds.get(type(r).__name__, 0) + 1
            if isinstance(r, dcr.NorthwestPacificTsunami):
                ok, want = check_nw(r, got.split("\n")), str(r)
            elif isinstance(r, dcx.Base):
                want = "\n".join(dcx_text(r))
                ok = got == want
            else:
                want = str(r)
                ok = got == want
        if not ok:
            bad += 1
            if bad <= 3:
                print("---- 違う:", c[0], c[1], "\n[azarashi]\n" + want + "\n[C++]\n" + got)
    return bad, kinds


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
    total = 0
    for path in sorted(glob.glob(os.path.join(ROOT, "samples", "*.txt")) +
                       glob.glob(os.path.join(ROOT, "test", "messages", "*.txt"))):
        day = re.search(r"(20\d\d)(\d\d)(\d\d)", os.path.basename(path))
        now = dt.datetime(*map(int, day.groups()), 3, 0, tzinfo=dt.timezone.utc)
        with open(path, encoding="utf-8") as f:
            cases = [None] + [(now, s) for s in PAT.findall(f.read())]
        bad, kinds = run(cases)
        total += bad
        print("%s: %d 件、違い %d  %s" % (os.path.basename(path), len(cases) - 1, bad, kinds))
    rnd = random.Random(1)
    cases = []
    for _ in range(n):
        t = dt.datetime(2026, 1, 1, tzinfo=dt.timezone.utc) + dt.timedelta(minutes=rnd.randrange(60 * 24 * 365 * 4))
        cases += [None, (t, random_message(rnd))]
    bad, kinds = run(cases)
    total += bad
    print("ランダム: %d 件、違い %d  %s" % (n, bad, kinds))
    sys.exit(1 if total else 0)


main()
