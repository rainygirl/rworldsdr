# Shared helpers: receiver data, EiBi shortwave schedule, FCC AM database.
import json, re, math, collections, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'data')
DL = os.path.join(DATA, 'dl')


def load_receivers():
    return json.load(open(os.path.join(DATA, 'receivers.json')))


def save_receivers(rec):
    json.dump(rec, open(os.path.join(DATA, 'receivers.json'), 'w'), ensure_ascii=False, indent=0)


def build():
    """Rebuild index.html from template + data."""
    t = open(os.path.join(ROOT, 'template.html')).read()
    rec = load_receivers()
    o = t.replace('/*RECEIVERS*/', 'const RECEIVERS = ' + json.dumps(rec, ensure_ascii=False) + ';')
    o = o.replace('/*ADPCM*/', open(os.path.join(ROOT, 'adpcm.js')).read())
    open(os.path.join(os.path.dirname(ROOT), 'index.html'), 'w').write(o)


# ---- EiBi ----
LNG = {'E': 'English', 'M': 'Mandarin', 'S': 'Spanish', 'F': 'French', 'A': 'Arabic', 'R': 'Russian', 'J': 'Japanese', 'K': 'Korean', 'G': 'German', 'TU': 'Turkish', 'P': 'Portuguese', 'HA': 'Hausa', 'CA': 'Cantonese', 'VN': 'Vietnamese', 'TB': 'Tibetan', 'UI': 'Uyghur', 'MO': 'Mongolian', 'DR': 'Dari', 'FS': 'Farsi', 'HK': 'Hakka', 'KNU': 'Kanuri', 'I': 'Italian', 'RO': 'Romanian', 'HI': 'Hindi', 'ML': 'Malay', 'KNK': 'Kinyarwanda', 'NL': 'Dutch', 'IN': 'Indonesian', 'B': 'Bengali', 'PS': 'Pashto', 'U': 'Urdu', 'T': 'Thai', 'C': 'Chinese', 'UK': 'Ukrainian', 'PL': 'Polish', 'HU': 'Hungarian', 'GR': 'Greek', 'AM': 'Amharic', 'SWA': 'Swahili', 'D': 'German', 'TW': 'Taiwanese', 'Q': 'Quechua', 'CR': 'Creole', 'BM': 'Bambara', 'SO': 'Somali', 'OO': 'Oromo'}
TGT = {'CHN': 'China', 'FE': 'Far East', 'WAf': 'West Africa', 'EAf': 'East Africa', 'CAf': 'Central Africa', 'NAf': 'North Africa', 'SAs': 'South Asia', 'CAs': 'Central Asia', 'SEA': 'SE Asia', 'ME': 'Middle East', 'Eu': 'Europe', 'CEu': 'Central Europe', 'EEu': 'Eastern Europe', 'WEu': 'Western Europe', 'NAm': 'North America', 'WNA': 'Western N. America', 'CAm': 'Central America', 'SAm': 'South America', 'CUB': 'Cuba', 'AFG': 'Afghanistan', 'IRN': 'Iran', 'TWN': 'Taiwan', 'Sib': 'Siberia', 'B': 'Brazil', 'KOR': 'Korea', 'J': 'Japan', 'Af': 'Africa', 'As': 'Asia', 'Oc': 'Oceania', 'Pac': 'Pacific', 'IND': 'India', 'RUS': 'Russia', 'KRE': 'North Korea', 'AUS': 'Australia', 'NZL': 'New Zealand'}
CC = {'CHN': 'CN', 'USA': 'US', 'G': 'GB', 'TUR': 'TR', 'IND': 'IN', 'F': 'FR', 'ROU': 'RO', 'J': 'JP', 'KOR': 'KR', 'KRE': 'KP', 'B': 'BR', 'CAN': 'CA', 'TCD': 'TD', 'CLA': 'US', 'HOL': 'NL', 'THA': 'TH', 'IRN': 'IR', 'RUS': 'RU', 'HNG': 'HU', 'D': 'DE', 'AUS': 'AU', 'NZL': 'NZ', 'VTN': 'VN', 'TWN': 'TW', 'ALG': 'DZ', 'ETH': 'ET', 'E': 'ES', 'I': 'IT', 'GRC': 'GR', 'EGY': 'EG', 'SAU': 'SA', 'PHL': 'PH', 'INS': 'ID', 'MLA': 'MY', 'ARS': 'SA', 'UAE': 'AE', 'PAK': 'PK', 'BGD': 'BD', 'NIG': 'NG', 'MDG': 'MG', 'ROC': 'TW', 'CUB': 'CU', 'MNG': 'MN', 'UZB': 'UZ', 'ARM': 'AM', 'AUT': 'AT', 'BUL': 'BG', 'CZE': 'CZ', 'SVK': 'SK', 'POL': 'PL', 'UKR': 'UA', 'VAT': 'VA', 'MRA': 'MP', 'GUM': 'GU', 'ASC': 'SH', 'BOT': 'BW', 'ZAF': 'ZA', 'SWZ': 'SZ', 'MLI': 'ML', 'CLM': 'CO', 'PRU': 'PE', 'ARG': 'AR', 'BOL': 'BO', 'EQA': 'EC', 'MEX': 'MX', 'GUF': 'GF', 'KWT': 'KW', 'IRQ': 'IQ', 'BHR': 'BH', 'QAT': 'QA', 'SYR': 'SY', 'JOR': 'JO', 'MRC': 'MA', 'TUN': 'TN', 'LBY': 'LY', 'POR': 'PT', 'SUI': 'CH', 'BEL': 'BE', 'DNK': 'DK', 'S': 'SE', 'NOR': 'NO', 'FIN': 'FI', 'EST': 'EE', 'LVA': 'LV', 'LTU': 'LT', 'BLR': 'BY', 'SRB': 'RS', 'HRV': 'HR', 'SVN': 'SI', 'BIH': 'BA', 'MKD': 'MK', 'ALB': 'AL', 'MLT': 'MT', 'LUX': 'LU', 'MDA': 'MD', 'IRL': 'IE', 'ISL': 'IS', 'CYP': 'CY', 'HKG': 'HK', 'MAC': 'MO', 'CLN': 'LK', 'NPL': 'NP', 'MYA': 'MM', 'CBG': 'KH', 'LAO': 'LA', 'SNG': 'SG', 'KAZ': 'KZ', 'TJK': 'TJ', 'KGZ': 'KG', 'TKM': 'TM', 'AZE': 'AZ', 'GEO': 'GE', 'URG': 'UY', 'PRG': 'PY', 'CHL': 'CL', 'VEN': 'VE', 'GTM': 'GT', 'HND': 'HN', 'NCG': 'NI', 'CTR': 'CR', 'PNR': 'PA', 'DOM': 'DO', 'HTI': 'HT', 'JMC': 'JM', 'PTR': 'PR', 'KEN': 'KE', 'TZA': 'TZ', 'UGA': 'UG', 'SDN': 'SD', 'SSD': 'SS', 'SOM': 'SO', 'ERI': 'ER', 'DJI': 'DJ', 'RRW': 'RW', 'BDI': 'BI', 'COD': 'CD', 'CTI': 'CI', 'GHA': 'GH', 'SEN': 'SN', 'GAB': 'GA', 'CME': 'CM', 'ZMB': 'ZM', 'ZWE': 'ZW', 'MOZ': 'MZ', 'AGL': 'AO', 'NMB': 'NA', 'LBR': 'LR', 'SRL': 'SL', 'GUI': 'GN', 'BFA': 'BF', 'NGR': 'NE', 'MTN': 'MR', 'CNR': 'ES', 'AFG': 'AF', 'ISR': 'IL', 'LBN': 'LB', 'OMA': 'OM', 'YEM': 'YE', 'ATN': 'AQ', 'PNG': 'PG', 'SLM': 'SB', 'FJI': 'FJ', 'VUT': 'VU', 'NCL': 'NC', 'OCE': 'PF', 'TWN': 'TW'}
EU = {'D', 'G', 'E', 'F', 'I', 'HOL', 'BEL', 'AUT', 'SUI', 'POL', 'CZE', 'SVK', 'HNG', 'ROU', 'BUL', 'GRC', 'POR', 'IRL', 'DNK', 'S', 'NOR', 'FIN', 'EST', 'LVA', 'LTU', 'UKR', 'BLR', 'RUS', 'SRB', 'HRV', 'SVN', 'BIH', 'MKD', 'ALB', 'MLT', 'LUX', 'MDA', 'VAT', 'TUR', 'CYP', 'ISL', 'MCO', 'AND', 'MNE', 'KOS'}
BAD = re.compile(r'jammer|firedrake|navy|meteo|fax|sub comms|digital|drm|volmet|time signal|beacon|sstv|weather', re.I)

_by = None


def _eibi():
    global _by
    if _by is None:
        _by = collections.defaultdict(list)
        for line in open(os.path.join(DL, 'eibi.csv'), encoding='latin-1').read().splitlines()[1:]:
            p = line.split(';')
            try:
                f = round(float(p[0]))
            except ValueError:
                continue
            _by[f].append(dict(time=p[1], days=p[2], itu=p[3], st=p[4].strip(), lng=p[5], tgt=p[6], rem=p[7] if len(p) > 7 else ''))
    return _by


def sched(k, itus=None):
    """EiBi entries for kHz k: [startMin, endMin, days, name, desc, ITU]."""
    out = []
    for r in _eibi().get(k, []):
        if BAD.search(r['st']) or BAD.search(r['rem']) or (itus and r['itu'] not in itus):
            continue
        try:
            a, b = r['time'].split('-')
            a, b = int(a[:2]) * 60 + int(a[2:]), int(b[:2]) * 60 + int(b[2:])
        except ValueError:
            continue
        lng = LNG.get(r['lng'], r['lng']); tgt = TGT.get(r['tgt'], r['tgt'])
        out.append([a, b, r['days'], r['st'], (lng + ' → ' + tgt).strip(' →'), r['itu']])
    return out


def sched_station(k, band, itus=None):
    sc = sched(k, itus)
    if not sc:
        return None
    return dict(f=k * 1000, band=band, mod='am', name=sc[0][3], cc=CC.get(sc[0][5], ''), desc=sc[0][4],
                sched=[[a, b, d, n, ds, CC.get(i, '')] for a, b, d, n, ds, i in sc])


# ---- FCC AM (US) ----
_fcc = None


def fcc():
    global _fcc
    if _fcc is None:
        _fcc = collections.defaultdict(list)
        for line in open(os.path.join(DL, 'fcc_am.txt'), encoding='latin-1'):
            p = [x.strip() for x in line.split('|')]
            if len(p) < 28 or p[9] != 'LIC' or p[5] not in ('NIG', 'UNL'):
                continue
            try:
                f = int(float(p[2].split()[0])); kw = float(p[14].split()[0])
                lat = (int(p[20]) + int(p[21]) / 60 + float(p[22]) / 3600) * (1 if p[19] == 'N' else -1)
                lon = (int(p[24]) + int(p[25]) / 60 + float(p[26]) / 3600) * (-1 if p[23] == 'W' else 1)
            except (ValueError, IndexError):
                continue
            _fcc[f].append(dict(call=p[1], city=p[10].title(), st=p[11], kw=kw, lat=lat, lon=lon))
    return _fcc


def dist(a, b, c, d):
    a, b, c, d = map(math.radians, (a, b, c, d))
    return 6371 * math.acos(min(1, math.sin(a) * math.sin(c) + math.cos(a) * math.cos(c) * math.cos(b - d)))


def us_am(k, lat, lon, maxkm=2200):
    """Most likely US AM station on k kHz heard at (lat, lon): power over distance^1.6."""
    best = None
    for s in fcc().get(k, []):
        d = max(dist(lat, lon, s['lat'], s['lon']), 15)
        if d > maxkm:
            continue
        sc = s['kw'] / d ** 1.6
        if best is None or sc > best[0]:
            best = (sc, s)
    if best:
        s = best[1]
        return dict(f=k * 1000, band='AM', mod='am', name=s['call'], cc='US', desc='%s, %s · %g kW night' % (s['city'], s['st'], s['kw']))
