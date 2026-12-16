# FM carriers seen in the waterfall of an OpenWebRX receiver, FFT only (no RDS).
# One connection; each FM profile is selected in turn, at least 25 s apart.
# A carrier must be wide (a ~200 kHz WFM signal), so DC spikes and birdies are left out.
# usage: fmpeaks.py KEY OUT.json      (receiver from ../data/receivers.json)
import sys, json, re, asyncio, time, struct, os
import websockets
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from owfm_codec import adpcm
KEY, OUT = sys.argv[1], sys.argv[2]
REC = next(r for r in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../data/receivers.json'))) if r['key'] == KEY)
GAP = 25


async def main():
    R = dict(key=KEY, url=REC['url'], profiles=[], peaks=[])
    profs = [p for p in REC['profiles'] if p['cf'] - p['sr'] / 2 < 108e6 and p['cf'] + p['sr'] / 2 > 87.5e6]
    async with websockets.connect(REC['ws'], max_size=None, ping_interval=None, open_timeout=15, origin='null') as ws:
        await ws.send('SERVER DE CLIENT client=openwebrx.js type=receiver')
        await ws.send(json.dumps({"type": "connectionproperties", "params": {"output_rate": 12000, "hd_output_rate": 48000}}))
        cfg = {}; ffts = []

        async def pump(secs, keep=False):
            t = time.time()
            while time.time() - t < secs:
                try: m = await asyncio.wait_for(ws.recv(), 1)
                except asyncio.TimeoutError: continue
                if isinstance(m, str):
                    if not m.startswith('{'): continue
                    j = json.loads(m)
                    if j['type'] == 'config': cfg.update(j['value'])
                    elif j['type'] == 'backoff': raise RuntimeError('backoff')
                elif keep and m[0] == 1 and cfg.get('center_freq'):
                    if cfg.get('fft_compression', 'adpcm') == 'adpcm': ffts.append(adpcm(m[1:]))
                    else: ffts.append(list(struct.unpack('<%df' % ((len(m) - 1) // 4), m[1:1 + (len(m) - 1) // 4 * 4])))
        await pump(4)
        last = 0
        for p in profs:
            if not REC.get('locked'):
                await pump(max(0, last + GAP - time.time()))  # keep reading: a stalled client is dropped
                await ws.send(json.dumps({"type": "selectprofile", "params": {"profile": p['id']}}))
                last = time.time()
                await pump(4)
            await ws.send(json.dumps({"type": "dspcontrol", "params": {"offset_freq": 0, "mod": "wfm", "squelch_level": -150}}))
            await ws.send(json.dumps({"type": "dspcontrol", "action": "start"}))
            await pump(2); ffts.clear(); await pump(6, True)
            cf, sr = cfg.get('center_freq'), cfg.get('samp_rate')
            if not cf or not ffts: print(KEY, 'no fft for', p['id'], file=sys.stderr); continue
            n = len(ffts[-1]); fr = [f for f in ffts if len(f) == n]
            acc = [sum(c) / len(fr) for c in zip(*fr)]; lo = cf - sr / 2; fl = sorted(acc)[len(acc) // 5]
            bins = lambda f, w: acc[max(0, int((f - w - lo) / sr * n)):int((f + w - lo) / sr * n) + 1] or [fl]
            pk = lambda f: max(bins(f, 30e3)); wide = lambda f: sum(bins(f, 60e3)) / len(bins(f, 60e3))
            R['profiles'].append(dict(id=p['id'], cf=cf, sr=sr))
            f = round((lo + 150e3) / 100e3) * 100e3
            while f < cf + sr / 2 - 150e3:
                if 87.5e6 <= f <= 108e6:
                    v = pk(f)
                    if v - fl >= 12 and wide(f) - fl >= 8 and v >= pk(f - 100e3) and v >= pk(f + 100e3) \
                            and not any(abs(q['f'] - f) < 150e3 for q in R['peaks']):
                        R['peaks'].append(dict(f=int(f), snr=round(v - fl, 1)))
                f += 100e3
    R['peaks'].sort(key=lambda q: q['f'])
    json.dump(R, open(OUT, 'w'))
    print(KEY, len(R['profiles']), 'profiles', len(R['peaks']), 'peaks', file=sys.stderr)
asyncio.run(main())
