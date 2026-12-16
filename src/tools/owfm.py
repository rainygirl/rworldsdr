# Gentle FM scan of one OpenWebRX receiver: <=3 profile switches, >=25 s apart.
# Within a profile it only retunes its own demodulator (per-client), collecting RDS PI/PS per peak.
# usage: owfm.py URL OUT.json
import sys, json, re, asyncio, time, urllib.request
import websockets

URL = sys.argv[1].rstrip('/'); OUT = sys.argv[2]
WS = re.sub('^http', 'ws', URL) + '/ws/'
IDX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def adpcm(b):  # OpenWebRX FFT codec
    si = pred = step = 0; out = []
    for x in b:
        for n in (x & 15, x >> 4):
            si = min(max(si + IDX[n], 0), 88)
            d = step >> 3
            if n & 1: d += step >> 2
            if n & 2: d += step >> 1
            if n & 4: d += step
            if n & 8: d = -d
            pred = min(max(pred + d, -32768), 32767); step = STEP[si]; out.append(pred)
    return [v / 100 for v in out[10:]]


st = json.load(urllib.request.urlopen(URL + '/status.json', timeout=10))
FMP = [(sd.get('name', ''), p.get('name', ''), p['center_freq'], p['sample_rate']) for sd in st.get('sdrs', []) for p in sd.get('profiles', []) if 86e6 <= p.get('center_freq', 0) <= 109e6]
# greedy: fewest profiles covering 87.5-108 MHz
left = [(87.5e6 + i * 0.5e6) for i in range(41)]; pick = []
while left and len(pick) < 3:
    best = max(FMP, key=lambda p: (sum(abs(f - p[2]) < p[3] * 0.45 for f in left), -p[3]), default=None)
    if not best or not any(abs(f - best[2]) < best[3] * 0.45 for f in left): break
    pick.append(best); left = [f for f in left if abs(f - best[2]) >= best[3] * 0.45]


async def main():
    R = dict(url=URL, ws=WS, profiles=[], fm=[], details={})
    async with websockets.connect(WS, max_size=None, ping_interval=None, open_timeout=15, origin='null') as ws:
        await ws.send('SERVER DE CLIENT client=openwebrx.js type=receiver')
        await ws.send(json.dumps({"type": "connectionproperties", "params": {"output_rate": 12000, "hd_output_rate": 48000}}))
        cfg = {}; profs = None; meta = []; ffts = []
        async def pump(secs, keep_fft=False):
            nonlocal profs
            t = time.time()
            while time.time() - t < secs:
                try: m = await asyncio.wait_for(ws.recv(), 1)
                except asyncio.TimeoutError: continue
                if isinstance(m, str):
                    if not m.startswith('{'): continue
                    j = json.loads(m); v = j.get('value')
                    if j['type'] == 'config': cfg.update(v)
                    elif j['type'] == 'profiles': profs = v
                    elif j['type'] == 'receiver_details': R['details'] = v
                    elif j['type'] == 'metadata' and isinstance(v, dict): meta.append((time.time(), v))
                    elif j['type'] == 'backoff': raise RuntimeError('backoff ' + str(v))
                elif keep_fft and m[0] == 1 and cfg.get('center_freq'):
                    ffts.append(adpcm(m[1:]) if cfg.get('fft_compression', 'adpcm') == 'adpcm' else None)
        await pump(7)
        if not profs: raise RuntimeError('no profiles')
        last = 0
        for sdr, pname, cf, sr in pick:
            p = next((x for x in profs if x['name'].endswith(pname) and sdr in x['name']), None) or next((x for x in profs if pname in x['name']), None)
            if not p: continue
            if time.time() - last < 25: await pump(25 - (time.time() - last))
            last = time.time()
            await ws.send(json.dumps({"type": "selectprofile", "params": {"profile": p['id']}}))
            await pump(8)
            if cfg.get('center_freq') != cf: continue  # switch did not take effect
            ffts.clear(); await pump(4, True)
            sr = cfg.get('samp_rate', sr)
            if not ffts: continue
            R['profiles'].append(dict(id=p['id'], cf=cf, sr=sr))
            fr = [f for f in ffts if f]; n = len(fr[0]); fr = [f for f in fr if len(f) == n]
            acc = [sum(c) / len(fr) for c in zip(*fr)]
            lo = cf - sr / 2
            def pw(f):
                i = int((f - lo) / sr * n); w = max(1, int(30e3 / sr * n)); return max(acc[max(0, i - w):i + w + 1])
            fl = sorted(acc)[len(acc) // 5]
            peaks = []
            f = round((lo + 100e3) / 100e3) * 100e3
            while f < cf + sr / 2 - 100e3:
                if 87.5e6 <= f <= 108e6:
                    v = pw(f)
                    if v - fl >= 12 and v >= pw(f - 100e3) and v >= pw(f + 100e3): peaks.append((v - fl, f))
                f += 100e3
            for snr, f in sorted(peaks, reverse=True)[:30]:
                await ws.send(json.dumps({"type": "dspcontrol", "params": {"offset_freq": int(f - cf), "mod": "wfm", "low_cut": -75000, "high_cut": 75000, "squelch_level": -150}}))
                await ws.send(json.dumps({"type": "dspcontrol", "action": "start"}))
                t0 = time.time(); meta.clear()
                await pump(5)
                if cfg.get('center_freq') != cf: break  # someone else moved the receiver: stop here
                ok = [v for t, v in meta if t > t0 + 1.5]
                R['fm'].append(dict(f=int(f), snr=round(snr, 1), pi=next((v['pi'] for v in reversed(ok) if v.get('pi')), None),
                                    pss=[[v.get('pi'), v['ps']] for v in ok if v.get('ps')], pty=next((v['prog_type'] for v in reversed(ok) if v.get('prog_type')), None)))
    json.dump(R, open(OUT, 'w'), ensure_ascii=False)
    print(URL, 'profiles', len(R['profiles']), 'fm', len(R['fm']), 'rds', sum(1 for x in R['fm'] if x['pss']), file=sys.stderr)

asyncio.run(main())
