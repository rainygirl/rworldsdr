# Writes the app icon (HVIF) into src/app.rdef and an SVG preview to
# tools/icon-preview.svg: a blue globe standing behind the yellow BeOS-style
# radio, with gradients lit from the top left and dark contour outlines, as
# Haiku icons are drawn. Coordinates are on the 64-unit icon grid.
#   python3 tools/make_icon.py
import math, os, re, struct

# ---- geometry helpers --------------------------------------------------------
def ellipse(cx, cy, rx, ry, n=36, a0=0.0, a1=360.0, rot=0.0):
    pts = []
    closed = (a1 - a0) >= 360
    cnt = n if closed else n + 1
    c, s = math.cos(math.radians(rot)), math.sin(math.radians(rot))
    for i in range(cnt):
        t = math.radians(a0 + (a1 - a0) * i / n)
        x, y = rx * math.cos(t), ry * math.sin(t)
        pts.append((cx + x * c - y * s, cy + x * s + y * c))
    return pts

def bar(x1, y1, x2, y2, w):
    dx, dy = x2 - x1, y2 - y1; l = math.hypot(dx, dy)
    nx, ny = -dy / l * w / 2, dx / l * w / 2
    return [(x1 + nx, y1 + ny), (x2 + nx, y2 + ny), (x2 - nx, y2 - ny), (x1 - nx, y1 - ny)]

# ---- styles --------------------------------------------------------------------
def solid(r, g, b, a=255): return ('solid', (r, g, b, a))
def linear(p0, p1, stops):
    # gradient space runs x = -64..64; map it onto p0 -> p1
    dx, dy = (p1[0] - p0[0]) / 128.0, (p1[1] - p0[1]) / 128.0
    m = (dx, dy, -dy, dx, (p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2)
    return ('grad', 0, m, stops)
def radial(c, r, stops):
    k = r / 64.0
    return ('grad', 1, (k, 0, 0, k, c[0], c[1]), stops)

BLACK = solid(0, 0, 0)
shapes = []  # (style, points, closed, transformer) transformer: None | ('contour', w) | ('stroke', w)
def add(st, pts, closed=True, tr=None): shapes.append((st, pts, closed, tr))
def outlined(st, pts, w=1):
    add(BLACK, pts, True, ('contour', w)); add(st, pts)

# ---- the globe ------------------------------------------------------------------
G, R = (25.0, 22.0), 17.0
def gp(u, v): return (G[0] + u * R, G[1] + v * R)
globe = ellipse(G[0], G[1], R, R, 48)
outlined(radial((19, 15), 28, [(0, (175, 228, 255, 255)), (110, (60, 140, 228, 255)), (255, (14, 46, 130, 255))]), globe)

land = linear((10, 8), (40, 36), [(0, (160, 228, 96, 255)), (255, (34, 120, 46, 255))])
for poly in (
    # Europe
    [(-0.15, -0.76), (0.05, -0.87), (0.36, -0.82), (0.56, -0.62), (0.46, -0.46), (0.22, -0.42),
     (0.06, -0.52), (-0.1, -0.46), (-0.27, -0.56)],
    # Africa
    [(-0.3, -0.32), (0.1, -0.37), (0.3, -0.27), (0.46, -0.06), (0.62, 0.1), (0.46, 0.26),
     (0.36, 0.55), (0.2, 0.8), (0.04, 0.74), (-0.05, 0.45), (-0.1, 0.2), (-0.36, 0.1), (-0.52, -0.12)],
    # the edge of South America
    [(-0.99, 0.04), (-0.8, -0.02), (-0.68, 0.2), (-0.74, 0.5), (-0.9, 0.42), (-0.98, 0.2)],
    # Arabia
    [(0.62, -0.38), (0.86, -0.3), (0.9, -0.06), (0.72, 0.02), (0.6, -0.18)],
):
    add(land, [gp(u, v) for u, v in poly])

grid = solid(255, 255, 255, 80)
add(grid, ellipse(G[0], G[1], R * 0.45, R, 24, -90, 90), False, ('stroke', 1))
add(grid, ellipse(G[0], G[1], R * 0.45, R, 24, 90, 270), False, ('stroke', 1))
add(grid, ellipse(G[0], G[1], R, R * 0.28, 24, 0, 180), False, ('stroke', 1))
add(solid(255, 255, 255, 150), ellipse(17.5, 13.0, 5.5, 3.2, 20, rot=-35))

# ---- the radio ---------------------------------------------------------------------
# antenna, behind the body
outlined(linear((52, 34), (60, 8), [(0, (120, 124, 134, 255)), (255, (220, 224, 230, 255))]), bar(52, 34, 60, 8, 1.6))
outlined(radial((59, 6), 4, [(0, (255, 255, 255, 255)), (255, (150, 154, 162, 255))]), ellipse(60, 7.5, 2.3, 2.3, 16))

FX0, FX1, FY0, FY1, DX, DY = 11.0, 50.0, 37.0, 60.0, 7.0, -5.0
add(BLACK, [(FX0, FY0), (FX0 + DX, FY0 + DY), (FX1 + DX, FY0 + DY), (FX1 + DX, FY1 + DY), (FX1, FY1), (FX0, FY1)], True, ('contour', 1))
add(linear((0, FY0 + DY), (0, FY0), [(0, (255, 244, 176, 255)), (255, (255, 222, 96, 255))]),
    [(FX0, FY0), (FX0 + DX, FY0 + DY), (FX1 + DX, FY0 + DY), (FX1, FY0)])
add(linear((FX1, 0), (FX1 + DX, 0), [(0, (214, 132, 0, 255)), (255, (160, 86, 0, 255))]),
    [(FX1, FY0), (FX1 + DX, FY0 + DY), (FX1 + DX, FY1 + DY), (FX1, FY1)])
add(linear((0, FY0), (0, FY1), [(0, (255, 212, 52, 255)), (255, (236, 140, 8, 255))]),
    [(FX0, FY0), (FX1, FY0), (FX1, FY1), (FX0, FY1)])
add(solid(255, 250, 210, 200), [(FX0 + 0.5, FY0), (FX1, FY0)], False, ('stroke', 1))

# speaker
outlined(radial((20, 46), 11, [(0, (96, 96, 100, 255)), (255, (22, 22, 26, 255))]), ellipse(22, 49, 7.6, 7.6, 32))
for dx, dy in [(-3, -3), (0, -4.2), (3, -3), (-4.2, 0), (0, 0), (4.2, 0), (-3, 3), (0, 4.2), (3, 3)]:
    add(solid(150, 150, 156), ellipse(22 + dx, 49 + dy, 0.85, 0.85, 8))

# tuning window, scale, needle
outlined(linear((0, 41), (0, 49), [(0, (8, 64, 58, 255)), (255, (2, 26, 24, 255))]), [(33, 41), (47, 41), (47, 49), (33, 49)])
add(solid(111, 245, 224), [(34.5, 46.5), (45.5, 46.5)], False, ('stroke', 1))
for x in (35, 37.5, 40, 42.5, 45):
    add(solid(111, 245, 224, 170), [(x, 43.0), (x, 45.6)], False, ('stroke', 1))
add(solid(255, 80, 0), bar(41.5, 42, 41.5, 48.2, 1.0))

# knobs
for cx in (37.0, 44.5):
    outlined(radial((cx - 1.2, 53.6), 4.6, [(0, (255, 255, 255, 255)), (255, (150, 154, 164, 255))]), ellipse(cx, 55.2, 2.6, 2.6, 18))

# ---- HVIF writer ---------------------------------------------------------------------
def coord(v):
    raw = int(round((v + 128.0) * 102.0))
    assert 0 <= raw < 32768, v
    return bytes([0x80 | (raw >> 8), raw & 0xFF])

def float24(v):
    if v == 0: return b"\0\0\0"
    bits = struct.unpack('<I', struct.pack('<f', v))[0]
    sign, exp, man = bits >> 31, ((bits >> 23) & 0xFF) - 127, bits & 0x7FFFFF
    assert -32 <= exp <= 31, v
    x = (sign << 23) | ((exp + 32) << 17) | (man >> 6)
    return bytes([(x >> 16) & 0xFF, (x >> 8) & 0xFF, x & 0xFF])

styles = []
def style_index(st):
    if st not in styles: styles.append(st)
    return styles.index(st)
shape_rec = [(style_index(st), pts, closed, tr) for st, pts, closed, tr in shapes]

out = bytearray(b"ncif")
out.append(len(styles))
for st in styles:
    if st[0] == 'solid':
        out.append(0x01); out += bytes(st[1])
    else:
        _, gtype, m, stops = st
        out += bytes([0x02, gtype, 0x02, len(stops)])
        for v in m: out += float24(v)
        for off, c in stops: out.append(off); out += bytes(c)
out.append(len(shape_rec))
for _, pts, closed, _ in shape_rec:
    out.append((0x02 if closed else 0) | 0x08); out.append(len(pts))
    for x, y in pts: out += coord(x) + coord(y)
out.append(len(shape_rec))
for i, (si, _, _, tr) in enumerate(shape_rec):
    out += bytes([0x0A, si, 1, i])
    if tr is None:
        out.append(0x00)
    else:
        out += bytes([0x10, 1])
        if tr[0] == 'contour': out += bytes([21, 128 + tr[1], 1, 4])       # round join
        else: out += bytes([23, 128 + tr[1], (1 << 4) | 1, 4])            # round cap, round join

here = os.path.dirname(os.path.abspath(__file__))
h = "".join("%02X" % b for b in out)
block = "resource vector_icon {\n" + "".join('\t$"%s"\n' % h[i:i + 64] for i in range(0, len(h), 64)) + "};\n"
p = os.path.join(here, "../src/app.rdef")
s = open(p).read()
s = re.sub(r"resource vector_icon \{.*?\};\n", block, s, flags=re.S)
open(p, "w").write(s)

# ---- SVG preview (same shapes) --------------------------------------------------------
def rgba(c): return 'rgb(%d,%d,%d)' % c[:3], c[3] / 255.0
defs, body = [], []
def paint(st):
    if st[0] == 'solid':
        col, a = rgba(st[1]); return col, a
    gid = 'g%d' % styles.index(st)
    _, gtype, m, stops = st
    tag = 'linearGradient x1="-64" y1="0" x2="64" y2="0"' if gtype == 0 else 'radialGradient cx="0" cy="0" r="64"'
    st_xml = "".join('<stop offset="%.3f" stop-color="%s" stop-opacity="%.3f"/>' % ((o / 255.0,) + rgba(c)) for o, c in stops)
    defs.append('<%s id="%s" gradientUnits="userSpaceOnUse" gradientTransform="matrix(%s)">%s</%s>'
                % (tag, gid, " ".join("%.4f" % v for v in m), st_xml, tag.split()[0]))
    return 'url(#%s)' % gid, 1.0
for st, pts, closed, tr in shapes:
    d = "M" + " L".join("%.3f,%.3f" % p for p in pts) + (" Z" if closed else "")
    col, a = paint(st)
    if tr is None:
        body.append('<path d="%s" fill="%s" fill-opacity="%.3f"/>' % (d, col, a))
    elif tr[0] == 'contour':
        body.append('<path d="%s" fill="%s" stroke="%s" stroke-width="%d" stroke-linejoin="round" opacity="%.3f"/>' % (d, col, col, 2 * tr[1], a))
    else:
        body.append('<path d="%s" fill="none" stroke="%s" stroke-width="%d" stroke-linecap="round" stroke-linejoin="round" stroke-opacity="%.3f"/>' % (d, col, tr[1], a))
open(os.path.join(here, "icon-preview.svg"), "w").write(
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="256" height="256"><defs>%s</defs>%s</svg>\n'
    % ("".join(defs), "".join(body)))
print(len(out), "bytes of HVIF,", len(shape_rec), "shapes,", len(styles), "styles")
