// Checks the page's band choice (fits / profFor in index.html) without a browser:
//   node src/tools/fitcheck.js
// 1. edge cases: an FM station needs 90 kHz to the window edge, AM/SW 5 kHz;
//    a station no profile holds gets null (the page then says "try another"),
//    never another band's profile.
// 2. every station of every OpenWebRX receiver in the built page has a profile.
const fs = require('fs'), path = require('path');
const html = fs.readFileSync(path.join(__dirname, '..', '..', 'index.html'), 'utf8');
const from = html.indexOf('const edgeMargin'), to = html.indexOf('\nfunction tune(');
if (from < 0 || to < from) throw new Error('fits/profFor not found in index.html');
const R = JSON.parse(html.match(/const RECEIVERS = (\[.*?\]);\n/)[1]);
const api = new Function('isKiwi', 'kiwiView', html.slice(from, to) + '\nreturn {edgeMargin, fits, profFor};');
const {fits, profFor} = api(r => r.type === 'kiwi', f => ({id: 'kiwi', cf: f, sr: 937500}));

let bad = 0;
const ok = (cond, what) => { if (!cond) { bad++; console.log('FAIL ' + what); } };
// a 2.048 MHz SW profile (6.076-8.124 MHz) next to a 1.384 MHz AM one, and two FM profiles
const rx = {key: 'test', profiles: [
  {id: 'am', cf: 1.2e6, sr: 1.384e6}, {id: '40m', cf: 7.1e6, sr: 2.048e6},
  {id: 'fm1', cf: 89.5e6, sr: 3.2e6}, {id: 'fm2', cf: 92.5e6, sr: 3.2e6}]};
const am = f => ({f, mod: 'am'}), fm = f => ({f, mod: 'wfm'});
const id = s => (profFor(rx, s) || {id: null}).id;
ok(id(am(6085e3)) === '40m', 'SW 9 kHz inside the edge plays on 40m');
ok(id(am(6081e3)) === '40m', 'SW 5 kHz inside the edge plays on 40m');
ok(id(am(6080e3)) === null, 'SW 4 kHz inside the edge: no profile');
ok(id(am(1885e3)) === 'am', 'AM 7 kHz inside the edge plays on am');
ok(id(am(1890e3)) === null, 'AM 2 kHz inside the edge: no profile');
ok(id(fm(91e6)) === 'fm1' || id(fm(91e6)) === 'fm2', 'FM 91.0: both hold it');
ok(id(fm(91.05e6)) === 'fm2', 'FM 91.05 is 50 kHz from fm1 edge: fm2');
ok(id(fm(87.99e6)) === 'fm1', 'FM 87.99 is 90 kHz from fm1 edge: fm1');
ok(id(fm(87.95e6)) === null, 'FM 87.95 is 50 kHz from fm1 edge: no profile');
ok(id(am(30e6)) === null, 'nothing near: no profile (not profiles[0])');
ok(fits(am(6081e3), 7.1e6, 2.048e6) && !fits(fm(6081e3), 7.1e6, 2.048e6), 'margin follows the mode');

// the real data
let n = 0;
for (const r of R) {
  if (r.type === 'kiwi' || r.locked) continue;
  for (const s of r.stations) { n++; if (!profFor(r, s)) { bad++; console.log('FAIL no profile: ' + r.key + ' ' + s.f + ' ' + s.name); } }
}
console.log((bad ? 'FAIL' : 'PASS') + ': edge cases, ' + n + ' OpenWebRX stations each on a profile that holds them');
process.exit(bad ? 1 : 0);
