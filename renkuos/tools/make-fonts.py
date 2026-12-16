# Static instances of the page's variable Google Fonts (OFL), named so
# app_server lists them as family + style:
#   pip install fonttools
#   python3 tools/make-fonts.py 'Doto[ROND,wght].ttf' Doto ExtraBold 800 fonts/Doto-ExtraBold.ttf
#   (Doto SemiBold 600; Geist Regular 400, Medium 500, Bold 700)
# Sources: github.com/google/fonts ofl/doto and ofl/geist.
import sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
src, fam, style, w, out = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
f = TTFont(src)
axes = {a.axisTag: a.defaultValue for a in f['fvar'].axes}
axes['wght'] = w
if 'ROND' in axes: axes['ROND'] = 0
f = instancer.instantiateVariableFont(f, axes)
n = f['name']
for rec in list(n.names):
    if rec.nameID in (16, 17, 21, 22, 25): n.removeNames(nameID=rec.nameID)
for pid, eid, lid in ((3, 1, 0x409), (1, 0, 0)):
    n.setName(fam, 1, pid, eid, lid); n.setName(style, 2, pid, eid, lid)
    n.setName(fam + ' ' + style, 4, pid, eid, lid); n.setName((fam + '-' + style).replace(' ', ''), 6, pid, eid, lid)
    n.setName('%s %s' % (fam, style), 3, pid, eid, lid)
f['OS/2'].usWeightClass = w
f.save(out)
print(out, axes)
