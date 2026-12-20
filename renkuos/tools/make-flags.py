# Packs country flags into data/flags.bin for the station table:
#   pip install pillow
#   python3 tools/make-flags.py <region-flags png dir> data/flags.bin
#   python3 tools/make-flags.py <region-flags png dir> data/flags@2x.bin 2
# (the second: 32 x 24, for HiDPI screens)
# PNGs: github.com/googlefonts/noto-emoji third_party/region-flags/png (public
# domain); a few are git symlinks there, copy their targets in first.
# Format: "FLG1", uint16 w, h, n (LE), then n x (2-byte code, w*h*4 BGRA, straight alpha)
import sys, os, struct
from PIL import Image, ImageDraw
src, out = sys.argv[1], sys.argv[2]
k = int(sys.argv[3]) if len(sys.argv) > 3 else 1
W, H = 16 * k, 12 * k
codes = sorted(f[:2] for f in os.listdir(src) if len(f) == 6 and f.endswith('.png'))
mask = Image.new('L', (W * 4, H * 4), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, W * 4 - 1, H * 4 - 1), radius=6 * k, fill=255)
mask = mask.resize((W, H), Image.LANCZOS)
with open(out, 'wb') as o:
    o.write(b'FLG1' + struct.pack('<HHH', W, H, len(codes)))
    for c in codes:
        im = Image.open(os.path.join(src, c + '.png')).convert('RGBA').resize((W, H), Image.LANCZOS)
        im.putalpha(mask)
        px = im.tobytes('raw', 'BGRA')
        o.write(c.encode() + px)
print(len(codes), os.path.getsize(out))
