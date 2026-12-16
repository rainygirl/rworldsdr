# Receivers that refuse anonymous band switching: read only the band they are fixed on (no selectprofile).
# Peaks in broadcast bands; FM peaks also get an RDS attempt by retuning our own demodulator.
# usage: lockscan.py URL OUT.json
import sys, json, re, asyncio, time, struct
import websockets
import os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from owfm_codec import adpcm
URL = sys.argv[1].rstrip('/'); OUT = sys.argv[2]
WS = re.sub('^http', 'ws', URL) + '/ws/'
SWB = [(2.3e6, 2.5e6), (3.2e6, 3.4e6), (3.9e6, 4.0e6), (4.75e6, 5.06e6), (5.9e6, 6.2e6), (7.2e6, 7.6e6), (9.4e6, 9.9e6), (11.6e6, 12.1e6), (13.57e6, 13.87e6), (15.1e6, 15.8e6), (17.48e6, 17.9e6), (21.45e6, 21.85e6), (25.67e6, 26.1e6)]
def band(f):
    if 87.5e6 <= f <= 108e6: return 'FM'
    if 522e3 <= f <= 1710e3: return 'AM'
    if any(a <= f <= b for a, b in SWB): return 'SW'

async def main():
    R = dict(url=URL, ws=WS, cf=None, sr=None, peaks=[])
    async with websockets.connect(WS, max_size=None, ping_interval=None, open_timeout=15, origin='null') as ws:
        await ws.send('SERVER DE CLIENT client=openwebrx.js type=receiver')
        await ws.send(json.dumps({"type": "connectionproperties", "params": {"output_rate": 12000, "hd_output_rate": 48000}}))
        cfg = {}; meta = []; ffts = []
        async def pump(secs, keep=False):
            t = time.time()
            while time.time() - t < secs:
                try: m = await asyncio.wait_for(ws.recv(), 1)
                except asyncio.TimeoutError: continue
                if isinstance(m, str):
                    if not m.startswith('{'): continue
                    j = json.loads(m); v = j.get('value')
                    if j['type'] == 'config': cfg.update(v)
                    elif j['type'] == 'metadata' and isinstance(v, dict): meta.append((time.time(), v))
                    elif j['type'] == 'backoff': raise RuntimeError('backoff')
                elif keep and m[0] == 1 and cfg.get('center_freq'):
                    if cfg.get('fft_compression', 'adpcm') == 'adpcm': ffts.append(adpcm(m[1:]))
                    else: ffts.append(list(struct.unpack('<%df' % ((len(m) - 1) // 4), m[1:1 + (len(m) - 1) // 4 * 4])))
        await pump(4)
        if cfg.get('center_freq'):  # some servers only stream FFT once a demodulator runs
            await ws.send(json.dumps({"type": "dspcontrol", "params": {"offset_freq": 0, "mod": "wfm" if cfg['center_freq'] > 30e6 else "am", "squelch_level": -150}}))
            await ws.send(json.dumps({"type": "dspcontrol", "action": "start"}))
        await pump(6, True)
        cf, sr = cfg.get('center_freq'), cfg.get('samp_rate')
        R.update(cf=cf, sr=sr, allow=cfg.get('allow_center_freq_changes'))
        if not cf or not ffts: raise RuntimeError('no config/fft')
        n = len(ffts[-1]); fr = [f for f in ffts if len(f) == n]
        acc = [sum(c) / len(fr) for c in zip(*fr)]; lo = cf - sr / 2; fl = sorted(acc)[len(acc) // 5]
        def pw(f, w):
            i = int((f - lo) / sr * n); k = max(1, int(w / sr * n)); return max(acc[max(0, i - k):i + k + 1])
        step = 100e3 if cf > 30e6 else (9e3 if cf < 1.8e6 else 5e3)
        w = 30e3 if cf > 30e6 else 2e3; thr = 12 if cf > 30e6 else 10
        f = (int((lo + step) / step) + 1) * step; peaks = []
        while f < cf + sr / 2 - step:
            b = band(f)
            if b:
                v = pw(f, w)
                if v - fl >= thr and v >= pw(f - step, w) and v >= pw(f + step, w): peaks.append(dict(f=int(f), band=b, snr=round(v - fl, 1)))
            f += step
        for p in sorted(peaks, key=lambda p: -p['snr'])[:30]:
            if p['band'] != 'FM': continue
            await ws.send(json.dumps({"type": "dspcontrol", "params": {"offset_freq": int(p['f'] - cf), "mod": "wfm", "low_cut": -75000, "high_cut": 75000, "squelch_level": -150}}))
            await ws.send(json.dumps({"type": "dspcontrol", "action": "start"}))
            t0 = time.time(); meta.clear(); await pump(5)
            ok = [v for t, v in meta if t > t0 + 1.5]
            p['pi'] = next((v['pi'] for v in reversed(ok) if v.get('pi')), None)
            p['pss'] = [[v.get('pi'), v['ps']] for v in ok if v.get('ps')]
        R['peaks'] = sorted(peaks, key=lambda p: p['f'])
    json.dump(R, open(OUT, 'w'), ensure_ascii=False)
    print(URL, 'cf', cf, 'sr', sr, 'peaks', len(R['peaks']), dict((b, sum(p['band'] == b for p in R['peaks'])) for b in ('FM', 'AM', 'SW')), file=sys.stderr)
asyncio.run(main())
