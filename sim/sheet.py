"""sim/shots の BMP を 1 枚に並べる：python sim/sheet.py 出力.png [番号の始まり 終わり]"""
import glob, sys
from PIL import Image
f = sorted(glob.glob("sim/shots/*.bmp"))
if len(sys.argv) > 3:
    f = f[int(sys.argv[2]):int(sys.argv[3])]
S, C = 2, 3
w, h = 240 * S + 8, 135 * S + 8
sheet = Image.new("RGB", (w * C, h * ((len(f) + C - 1) // C)), "white")
for i, p in enumerate(f):
    sheet.paste(Image.open(p).resize((240 * S, 135 * S), Image.NEAREST), (i % C * w + 4, i // C * h + 4))
sheet.save(sys.argv[1])
