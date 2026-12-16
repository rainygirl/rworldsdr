# FM carriers in a receiver's waterfall that have no name (no RDS, no list entry)
# become "<city> <freq>MHz" stations, so every station on the air is listed.
# Reads ../data/scan/peaks/<key>.json (fmpeaks.py). Idempotent: run after gen_new.py.
import json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as c

AUTO = re.compile(r' \d{2,3}\.\dMHz$')
def city(place): return re.sub(r'\s*\(.*?\)', '', place.split(',')[0]).strip()

REC = c.load_receivers(); added = 0
for r in REC:
    p = c.DATA + '/scan/peaks/' + r['key'] + '.json'
    if not os.path.exists(p): continue
    P = json.load(open(p))
    if not P['profiles']: continue  # nothing scanned (e.g. a locked receiver): keep what it has
    r['stations'] = [s for s in r['stations'] if not (s['band'] == 'FM' and AUTO.search(s['name']))]
    have = [s['f'] for s in r['stations'] if s['band'] == 'FM']
    for q in P['peaks']:
        if any(abs(q['f'] - f) < 150e3 for f in have): continue
        r['stations'].append(dict(f=q['f'], band='FM', mod='wfm', name='%s %.1fMHz' % (city(r['place']), q['f'] / 1e6), desc='FM', cc=r['cc']))
        have.append(q['f']); added += 1
    r['stations'] = sorted((s for s in r['stations'] if s['band'] == 'FM'), key=lambda s: s['f']) + [s for s in r['stations'] if s['band'] != 'FM']
c.save_receivers(REC); c.build()
print('unnamed FM stations:', added)
