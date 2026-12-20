# Adds the receivers found in the 2026-12-16 round (KiwiSDR + OpenWebRX FM). Idempotent.
import sys, json, re, collections, os
sys.path.insert(0, os.path.dirname(__file__))
import common as c
import wikifm, hashlib

SCAN = c.DATA + '/scan/'
# receivers that no longer play in a browser (dead kiwisdr.com proxy, or the Kiwi drops non-native clients after ~10 s)
DROP = {'chiba-kiwi', 'friesland-kiwi', 'conzano-kiwi', 'mayo-kiwi', 'adachi-kiwi', 'pardinho-kiwi',
        # gone by 2026-12-20 (check_receivers.py: no answer on repeated tries)
        'saarbrucken', 'beidweiler', 'bangalore', 'chaumont', 'danville',
        'fuerteventura-kiwi', 'palhoca-kiwi', 'chaam-kiwi', 'nowra-kiwi'}
REC = [r for r in c.load_receivers() if r['key'] not in DROP]

# Japanese MW from Wikipedia (station, region)
JP = collections.defaultdict(list); sec = ''
for line in open(c.DL + '/wiki_jp.txt'):
    m = re.match(r'^(=+)\s*(.*?)\s*=+\s*$', line)
    if m: sec = re.sub(r'\[\[(?:[^|\]]*\|)?([^\]]*)\]\]', r'\1', m[2]); continue
    t = re.sub(r'\[\[(?:[^|\]]*\|)?([^\]]*)\]\]', r'\1', line.strip())
    for cell in t.split('|'):
        for mm in re.finditer(r"((?:[^()]|\([^()]*\))*?)\s*\((?:'''[A-Z0-9-]+''';\s*|AM:\s*)([0-9]{3,4})\s*(?:&nbsp;)?\s*k[Hh][zZ]", cell):
            JP[int(mm[2])].append((re.sub('<br>', '', mm[1]).strip(' ★*'), sec))

ASIA = {'KOR', 'KRE', 'J', 'TWN', 'CHN', 'RUS', 'MNG', 'PHL', 'HKG', 'MAC', 'VTN', 'THA', 'INS', 'MLA'}
# host, key, cc, place, note, AM naming: set of EiBi ITUs | ('US', lat, lon) | ('JP', region) | None (no MW names)
KIWI = [
    ('44.31.191.63:8073', 'mullingar-kiwi', 'IE', 'Mullingar, Ireland', 'KiwiSDR · EI5IN beverage', c.EU),
    ('kiwisdr.ha2na.com:8073', 'esztergom-kiwi', 'HU', 'Esztergom, Hungary', 'KiwiSDR · HA2NA', c.EU),
    ('il38.ddns.net:8073', 'canary2-kiwi', 'ES', 'Fuerteventura (north), Canary Islands', 'KiwiSDR · EA8-DF4UE', {'E', 'MRC', 'ALG', 'CNR', 'MTN', 'SEN', 'POR'}),
    ('kb5ag.ddns.net:8074', 'knoxville-kiwi', 'US', 'Knoxville (Tennessee), USA', 'KiwiSDR · KB5AG', ('US', 35.92, -83.97)),
    ('jp7fso-kiwisdr.sytes.net:8073', 'fukushima-kiwi', 'JP', 'Fukushima, Japan', 'KiwiSDR · JP7FSO', ('JP', 'Tōhoku')),
    ('119.42.71.104:8073', 'chaam-kiwi', 'TH', 'Cha-Am, Thailand', 'KiwiSDR · LA6LU', {'THA', 'MLA', 'CBG', 'LAO', 'VTN', 'MYA', 'CHN'}),
    ('ktm.twrmon.net:8073', 'kathmandu-kiwi', 'NP', 'Kathmandu, Nepal', 'KiwiSDR · TWR monitor', {'NPL', 'IND', 'CHN', 'BGD', 'PAK'}),
    ('106.69.127.158:8073', 'nowra-kiwi', 'AU', 'Nowra (NSW), Australia', 'KiwiSDR · VK2BIO', None),
    ('sdr.ironstonerange.com:8074', 'ironstone-kiwi', 'AU', 'Ironstone Range (S. Australia), Australia', 'KiwiSDR · VK5PH', None),
    ('60.241.69.193:8073', 'ararat-kiwi', 'AU', 'Ararat (Victoria), Australia', 'KiwiSDR · VK3JTM active loop', None),
]


def am_name(k, how):
    if how is None: return None
    if isinstance(how, set): return c.sched_station(k, 'AM', how)
    if how[0] == 'US': return c.us_am(k, how[1], how[2])
    if how[0] == 'JP':
        x = [e for e in JP.get(k, []) if e[1].startswith(how[1])]
        if x: return dict(f=k * 1000, band='AM', mod='am', name=x[0][0], cc='JP', desc=x[0][1].replace(' region', ''))
        return c.sched_station(k, 'AM', ASIA)


def kiwi_stations(path, how):
    R = json.load(open(path)); out = []; seen = set()
    for pk in sorted(R['peaks'], key=lambda p: -p['snr']):
        k = round(pk['f'] / 1e3)
        if (pk['band'], k) in seen: continue
        if pk['band'] == 'AM':
            if isinstance(how, tuple) and how[0] == 'US' and pk['snr'] < 15: continue
            v = am_name(k, how)
        else: v = c.sched_station(k, 'SW')
        if v: seen.add((pk['band'], k)); out.append(v)
    return sorted(out, key=lambda x: x['f'])


new = []
for host, key, cc, place, note, how in KIWI:
    p = SCAN + 'kiwi_' + host.replace(':', '_').replace('/', '_') + '.json'
    if not os.path.exists(p): print('skip', host); continue
    sts = kiwi_stations(p, how)
    if sts: new.append(dict(key=key, type='kiwi', host=host, url='http://' + host, cc=cc, place=place, note=note, profiles=[], stations=sts))

# ---- OpenWebRX FM: stable RDS names only ----
FMMETA = json.load(open(c.DATA + '/fm_meta.json')) if os.path.exists(c.DATA + '/fm_meta.json') else {}
PTY = {'Pop music': 'Pop', 'Rock music': 'Rock', 'Classics': 'Classical', 'Serious classical': 'Classical', 'Light classical': 'Light classical', 'News': 'News', 'Information': 'Information', 'Sport': 'Sport', 'Culture': 'Culture', 'Varied': 'Varied', 'Oldies music': 'Oldies', 'Folk music': 'Folk', 'National music': 'National music', 'Country music': 'Country', 'Jazz music': 'Jazz', 'Easy listening': 'Easy listening', 'Current affairs': 'Current affairs', 'Religion': 'Religion', 'Talk': 'Talk', 'Other music': 'Music', 'Education': 'Education', 'Children': 'Children', 'Documentary': 'Documentary', 'Social affairs': 'Social affairs', 'Phone-in': 'Phone-in', 'Drama': 'Drama', 'Science': 'Science'}
NAMEFIX = json.load(open(c.DATA + '/fm_names.json')) if os.path.exists(c.DATA + '/fm_names.json') else {}


def fm_names(R, key=''):
    best = {}
    for x in R['fm']:
        pi = x['pi']; ps = [p.strip() for q, p in x['pss'] if q == pi and p.strip()]
        if not pi or not ps or pi == '0x0000': continue
        cnt = collections.Counter(ps); name, n = cnt.most_common(1)[0]
        if n < 3 or (len(cnt) > 3 and n < 5): continue  # scrolling or unstable PS
        if not re.search('[A-Za-z]{2}', name): continue
        if pi not in best or x['snr'] > best[pi]['snr']:
            best[pi] = dict(f=x['f'], snr=x['snr'], name=name, pty=x.get('pty'))
    out = []
    for v in sorted(best.values(), key=lambda v: v['f']):
        n = v['name'].strip('*-_. ')
        if len(n) < 3 or re.search(r'(?i)^\W*radio\W*$|mhz|^\d+[.,]?\d*$|^music$|^on air$|^hits?$|^info$|^news$|^fm$', n): continue
        out.append(dict(f=v['f'], band='FM', mod='wfm', name=NAMEFIX.get(key + ':' + n, NAMEFIX.get(n, n)), desc=PTY.get(v['pty'] or '', v['pty'] or '') or 'FM'))
    return out


# peaks without RDS: Wikipedia transmitter lists (DE, CH: nearest strong transmitter) or a city station list
WIKI = {'DE': 'near', 'CH': 'near', 'miribel': 'fr-Liste_des_radios_à_Lyon.txt', 'bangalore': 'en-List_of_FM_radio_stations_in_Bengaluru.txt'}
PROBE = {p['url']: p for p in json.load(open(c.DL + '/owrx_probe.json'))}


def wiki_names(R, key, cc, have):
    how = WIKI.get(key) or WIKI.get(cc)
    if not how: return []
    pr = PROBE[R['url']]; out = []
    lst = None if how == 'near' else wikifm.city(how)
    for x in sorted(R['fm'], key=lambda x: -x['snr']):
        f = round(x['f'] / 1e6, 1)
        if x['snr'] < 15 or any(abs(f - h) < 0.15 for h in have): continue
        if lst is None:
            b = wikifm.near(f, pr['lat'], pr['lon'])
            if not b or b[0] < 0.001: continue
            name = b[1]['name']
        else:
            name = next((n for g, n in lst if abs(g - f) < 0.05), None)
            if not name: continue
        have.append(f); out.append(dict(f=int(f * 1e6), band='FM', mod='wfm', name=name, desc='FM'))
    return out


ADJ = ['Amber', 'Blue', 'Silver', 'Coral', 'Velvet', 'Golden', 'Crystal', 'Northern', 'Midnight', 'Sunny', 'Electric', 'Polar', 'Quiet', 'Lucky', 'Cosmic', 'Wild']
NOUN = ['Wave', 'Lighthouse', 'Harbor', 'Comet', 'Orchard', 'Meadow', 'Lantern', 'Breeze', 'Atlas', 'Echo', 'Horizon', 'Signal', 'Tide', 'Falcon', 'Garden', 'Pulse']


def random_name(url, f):  # stable across rebuilds
    h = hashlib.md5(('%s%d' % (url, f)).encode()).digest()
    return '%s %s FM' % (ADJ[h[0] % len(ADJ)], NOUN[h[1] % len(NOUN)])


for url, (key, cc, place, note) in FMMETA.items():
    n = re.sub(r'[^A-Za-z0-9.]', '_', url)  # same naming as runfm.sh
    p = SCAN + 'fm_' + n + '.json'
    if not os.path.exists(p): continue
    R = json.load(open(p)); sts = fm_names(R, key)
    sts += wiki_names(R, key, cc, [s['f'] / 1e6 for s in sts]); sts.sort(key=lambda s: s['f'])
    for s in sts: s['cc'] = cc
    if sts: new.append(dict(key=key, cc=cc, place=place, note=note, ws=R['ws'], url=R['url'], profiles=R['profiles'], stations=sts))

# receivers locked to one band for anonymous users (no selectprofile): RDS names, else a random name
LOCKED = {'https://vosrx.nl': ['dokkum', 'NL', 'Dokkum, Netherlands', 'Friesland · fixed band 83-93 MHz']}
for url, (key, cc, place, note) in LOCKED.items():
    R = json.load(open(SCAN + 'lock_' + re.sub(r'[^A-Za-z0-9.]', '_', url) + '.json'))
    named = {x['f']: s['name'] for s in fm_names(dict(fm=[dict(x, pty=None) for x in R['peaks'] if x.get('pss')]), key) for x in [s]}
    sts = []
    for x in R['peaks']:
        if x['band'] != 'FM' or x['snr'] < 15: continue
        nm = named.get(x['f'])
        sts.append(dict(f=x['f'], band='FM', mod='wfm', name=nm or '%s %.1fMHz' % (place.split(',')[0], x['f'] / 1e6), desc='FM', cc=cc))
    new.append(dict(key=key, cc=cc, place=place, note=note, ws=R['ws'], url=url, locked=True, profiles=[], stations=sts))

keys = {r['key'] for r in new}
REC = [r for r in REC if r['key'] not in keys] + new
c.save_receivers(REC); c.build()
print('added', len(new), 'receivers; total', len(REC), collections.Counter(s['band'] for r in new for s in r['stations']))
for r in new: print(' ', r['key'], dict(collections.Counter(s['band'] for s in r['stations'])), [s['name'] for s in r['stations'] if s['band'] != 'SW'][:12])
