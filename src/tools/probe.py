# One status.json request per OpenWebRX receiver not yet in the page: which have FM / HF profiles.
import sys, json, re, urllib.request, concurrent.futures as cf
sys.path.insert(0, '.')
import common as c
s = open(c.DL + '/rb.html').read()
m = re.search(r'var receivers = (\[.*?\]);\s*\n', s, re.S)
sites = json.loads(m.group(1))
have = {r.get('url', '').rstrip('/').split('://')[-1] for r in c.load_receivers()}
cand = []
for site in sites:
    for rx in site.get('receivers', []):
        if rx.get('type') != 'OpenWebRX': continue
        u = rx['url'].rstrip('/')
        if u.split('://')[-1] in have: continue
        cand.append((u, site['label'], site['location']['coordinates']))
def probe(x):
    u, label, (lon, lat) = x
    try:
        d = json.load(urllib.request.urlopen(u + '/status.json', timeout=8))
    except Exception:
        return None
    ps = [(sd.get('name'), p.get('name'), p.get('center_freq', 0), p.get('sample_rate', 0)) for sd in d.get('sdrs', []) for p in sd.get('profiles', [])]
    fm = [p for p in ps if 86e6 <= p[2] <= 109e6]
    hf = [p for p in ps if 0 < p[2] < 30e6]
    loc = (d.get('receiver') or {}).get('location', '')
    return dict(url=u, label=label, lat=lat, lon=lon, loc=loc, fm=len(fm), hf=len(hf), maxc=d.get('max_clients'), version=d.get('version'))
with cf.ThreadPoolExecutor(16) as ex:  # one GET per distinct server
    out = [r for r in ex.map(probe, cand) if r]
json.dump(out, open(c.DL + '/owrx_probe.json', 'w'), ensure_ascii=False)
print(len(cand), 'candidates,', len(out), 'reachable,', sum(1 for r in out if r['fm']), 'with FM,', sum(1 for r in out if r['hf']), 'with HF')
