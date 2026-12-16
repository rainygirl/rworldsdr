import sys, json, urllib.request, urllib.parse
lang, q = sys.argv[1], sys.argv[2]
u = 'https://%s.wikipedia.org/w/api.php?action=query&list=search&format=json&srlimit=6&srsearch=%s' % (lang, urllib.parse.quote(q))
for x in json.load(urllib.request.urlopen(urllib.request.Request(u, headers={'User-Agent': 'fm-picker/0.1'}), timeout=30))['query']['search']:
    print(lang, '|', x['title'])
