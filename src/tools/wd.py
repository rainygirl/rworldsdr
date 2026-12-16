# Wikidata: FM stations (frequency P2144 in 87.5-108 MHz) with a coordinate within RADIUS km of (lat, lon).
import sys, json, urllib.request, urllib.parse
def fm_near(lat, lon, radius=90):
    q = """SELECT ?item ?itemLabel ?freq ?unitLabel ?coord ?dist WHERE {
      SERVICE wikibase:around { ?place wdt:P625 ?coord . bd:serviceParam wikibase:center "Point(%f %f)"^^geo:wktLiteral . bd:serviceParam wikibase:radius "%d" . bd:serviceParam wikibase:distance ?dist . }
      ?item wdt:P159|wdt:P131|wdt:P276|wdt:P2541 ?place .
      ?item p:P2144 ?st . ?st psv:P2144 ?v . ?v wikibase:quantityAmount ?freq ; wikibase:quantityUnit ?unit .
      SERVICE wikibase:label { bd:serviceParam wikibase:language "en,es,de,nl,it,fr,pl,ru,sl,hr,fi,tr,ko,ja". }
    }""" % (lon, lat, radius)
    u = 'https://query.wikidata.org/sparql?format=json&query=' + urllib.parse.quote(q)
    d = json.load(urllib.request.urlopen(urllib.request.Request(u, headers={'User-Agent': 'fm-picker/0.1 (local research script)'}), timeout=90))
    out = []
    for b in d['results']['bindings']:
        f = float(b['freq']['value']); unit = b['unitLabel']['value']
        if unit.lower().startswith('kilohertz'): f /= 1000
        elif unit.lower().startswith('hertz'): f /= 1e6
        if 87.5 <= f <= 108:
            out.append((round(f, 1), b['itemLabel']['value'], round(float(b['dist']['value']))))
    return sorted(set(out))
if __name__ == '__main__':
    for r in fm_near(float(sys.argv[1]), float(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 90): print(r)
