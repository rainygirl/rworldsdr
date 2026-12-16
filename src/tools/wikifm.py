# FM transmitter/station tables from Wikipedia wikitext (src/data/dl/wiki/*.txt).
# located(): rows with transmitter coordinates (DE, CH, NL lists); city(name): city station lists.
import re, os, glob, math
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../data/dl/wiki/')

def clean(t):
    t = re.sub(r'<ref[^>]*/>|<ref.*?</ref>', '', t, flags=re.S)
    t = re.sub(r'\[\[(?:[^|\]]*\|)?([^\]]*)\]\]', r'\1', t)
    t = re.sub(r'\{\{[^{}]*\}\}|<[^>]+>|\'\'+|&nbsp;', ' ', t)
    t = re.sub(r'\([^)]*\)', '', t)
    return re.sub(r'\s+', ' ', t).strip(' |!*-')

def freq(t):
    m = re.fullmatch(r"\s*(?:'''|\*)?\s*(\d{2,3})[.,](\d{1,2})\s*(?:&nbsp;|\s)*(?:MHz)?(?:''')?\s*", t)
    if m:
        f = float(m[1] + '.' + m[2])
        if 87.5 <= f <= 108: return round(f, 1)

def coord(t):
    m = re.search(r'Coor dms\|(\d+)\|(\d+)\|([\d.]+)\|([NS])\|(\d+)\|(\d+)\|([\d.]+)\|([EOW])', t)
    if m:
        la = int(m[1]) + int(m[2]) / 60 + float(m[3]) / 3600; lo = int(m[5]) + int(m[6]) / 60 + float(m[7]) / 3600
        return (-la if m[4] == 'S' else la, -lo if m[8] == 'W' else lo)
    m = re.search(r"(\d+)°(\d+)'(\d+)\"?\s*([NS])\s+(\d+)°(\d+)'(\d+)\"?\s*([EOW])", t)
    if m:
        la = int(m[1]) + int(m[2]) / 60 + int(m[3]) / 3600; lo = int(m[5]) + int(m[6]) / 60 + int(m[7]) / 3600
        return (-la if m[4] == 'S' else la, -lo if m[8] == 'W' else lo)

def rows(path):
    txt = open(path, encoding='utf-8').read()
    for r in re.split(r'\n\|-[^\n]*', txt):
        cells = re.split(r'\|\||\n\||\n!|!!', '\n' + r)[1:]
        yield cells

def located():
    out = []
    for p in glob.glob(W + 'de-*.txt') + glob.glob(W + 'nl-Lijst_van_omroepzendmasten*.txt'):
        for cells in rows(p):
            co = next((coord(c) for c in cells if coord(c)), None)
            if not co: continue
            for i, c in enumerate(cells):
                f = freq(c)
                if f is None: continue
                name = clean(cells[i + 1]) if i + 1 < len(cells) else ''
                if not re.search('[A-Za-z]', name): name = clean(cells[i - 1]) if i else ''
                kw = 0.1
                for c2 in cells[i + 2:]:
                    m = re.fullmatch(r'\s*(\d+(?:,\d+)?)\s*', c2)
                    if m and not coord(c2): kw = float(m[1].replace(',', '.')); break
                if re.search('[A-Za-z]', name): out.append(dict(f=f, name=name, lat=co[0], lon=co[1], kw=kw))
                break
    return out

def city(fname):
    out = []
    for cells in rows(W + fname):
        for i, c in enumerate(cells):
            f = freq(c)
            if f is not None and i + 1 < len(cells) and re.search('[A-Za-z]', clean(cells[i + 1])): out.append((f, clean(cells[i + 1])))
    for m in re.finditer(r'^\*\s*(.+?)\s+(\d{2,3}\.\d)\s*FM', open(W + fname, encoding='utf-8').read(), re.M):
        out.append((float(m[2]), clean(m[1])))
    return out

def dist(a, b, c, d):
    p = math.pi / 180
    return 6371 * math.acos(min(1, math.sin(a * p) * math.sin(c * p) + math.cos(a * p) * math.cos(c * p) * math.cos((b - d) * p)))

LOC = None
def near(f, lat, lon, maxkm=180):
    """Most likely station on f (MHz) at (lat, lon): ERP / distance^2 over transmitters within maxkm."""
    global LOC
    if LOC is None: LOC = located()
    best = None
    for s in LOC:
        if abs(s['f'] - f) > 0.05: continue
        d = max(dist(lat, lon, s['lat'], s['lon']), 3)
        if d > maxkm: continue
        sc = s['kw'] / d ** 2
        if not best or sc > best[0]: best = (sc, s, d)
    return best

if __name__ == '__main__':
    L = located(); print(len(L), L[:3])
    print(city('fr-Liste_des_radios_à_Lyon.txt')[:6]); print(city('en-List_of_FM_radio_stations_in_Bengaluru.txt')[:6])
    for f in (88.8, 91.2, 99.7, 101.0): print(f, near(f, 51.56, 7.38))
