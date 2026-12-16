# KiwiSDR band scan: own zoomed waterfall per band (per-user, does not affect others) + an idle audio channel.
# usage: kiwiscan.py HOST:PORT OUT.json [AM raster kHz, 9 or 10]
import asyncio, websockets, time, sys, struct, json

HOST = sys.argv[1]; OUT = sys.argv[2]; RASTER = int(sys.argv[3]) if len(sys.argv) > 3 else 9
SWB = [(5.9e6, 6.2e6), (7.2e6, 7.6e6), (9.4e6, 9.9e6), (11.6e6, 12.1e6), (13.57e6, 13.87e6), (15.1e6, 15.8e6), (17.48e6, 17.9e6), (21.45e6, 21.85e6)]
BANDS = [(0.52e6, 1.71e6, 'AM', 4)] + [(a, b, 'SW', 5) for a, b in SWB]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def wfdec(b):  # Kiwi waterfall ADPCM (8-bit output, 10 samples of padding)
    i = p = 0; o = []
    for x in b:
        for n in (x & 15, x >> 4):
            st = STEP[i]; d = st >> 3
            if n & 1: d += st >> 2
            if n & 2: d += st >> 1
            if n & 4: d += st
            if n & 8: d = -d
            p = max(0, min(255, p + d)); i = max(0, min(88, i + IDX[n])); o.append(p)
    return o[10:]


async def main():
    R = dict(host=HOST, peaks=[])
    ts = int(time.time() * 1000)
    info = {}

    def msgs(m):
        for kv in m[4:].decode('latin-1').split():
            if '=' in kv:
                k, v = kv.split('=', 1); info[k] = v
                if k == 'badp' and v != '0': raise RuntimeError('badp ' + v)
                if k in ('too_busy', 'down') and v not in ('0', ''): raise RuntimeError(kv)
            elif kv == 'monitor': raise RuntimeError('full (monitor)')

    snd = await websockets.connect('ws://%s/ws/kiwi/%d/SND' % (HOST, ts), max_size=None, ping_interval=None, open_timeout=15)
    for m in ["SET auth t=kiwi p=", "SERVER DE CLIENT openwebrx.js SND", "SET AR OK in=12000 out=48000", "SET mod=am low_cut=-4500 high_cut=4500 freq=1000.000",
              "SET agc=1 hang=0 thresh=-100 slope=6 decay=1000 manGain=50", "SET compression=1", "SET ident_user=fmpicker-scan"]:
        await snd.send(m)

    async def drain():
        ka = time.time()
        async for m in snd:
            if isinstance(m, bytes) and m[:3] == b'MSG': msgs(m)
            if time.time() - ka > 4: await snd.send("SET keepalive"); ka = time.time()
    dt = asyncio.create_task(drain())
    try:
        async with websockets.connect('ws://%s/ws/kiwi/%d/W/F' % (HOST, ts), max_size=None, ping_interval=None, open_timeout=15) as ws:
            for m in ["SET auth t=kiwi p=", "SERVER DE CLIENT openwebrx.js W/F", "SET send_dB=1", "SET maxdb=0 mindb=-100", "SET wf_speed=4"]:
                await ws.send(m)

            async def frames(z, start, secs, N, zmax):
                out = []; t = time.time(); ka = time.time()
                while time.time() - t < secs:
                    if dt.done(): dt.result(); raise RuntimeError('audio closed')
                    try: m = await asyncio.wait_for(ws.recv(), 2)
                    except asyncio.TimeoutError: continue
                    if m[:3] == b'MSG': msgs(m)
                    elif m[:3] == b'W/F' and z >= 0:
                        xb, zf, seq = struct.unpack('<III', m[4:16])
                        if (zf & 0xffff) == z and abs(xb - start) <= (N << zmax) // (1 << z) // 8 and time.time() - t > 1:
                            out.append(wfdec(m[16:]) if (zf >> 16) & 1 else list(m[16:])); info['_xb'] = xb
                    if time.time() - ka > 4: await ws.send("SET keepalive"); ka = time.time()
                return out
            await frames(-1, -1, 2.5, 1024, 14)
            bw = float(info.get('bandwidth', 30e6)); zmax = int(info.get('zoom_max', 14)); N = int(info.get('wf_fft_size', 1024))
            R['bandwidth'] = bw
            for a, b, band, z in BANDS:
                span = bw / (1 << z); f0 = max(0, min((a + b) / 2 - span / 2, bw - span))
                start = int(round(f0 / bw * (N << zmax)))
                await ws.send('SET zoom=%d start=%d' % (z, start))
                fr = await frames(z, start, 5, N, zmax)
                if not fr: continue
                acc = [sum(c) / len(fr) for c in zip(*fr)]; n = len(acc)
                lo = info['_xb'] / (N << zmax) * bw
                step = 5e3 if band == 'SW' else RASTER * 1e3

                def pk(f):
                    i = int((f - lo) / span * n); w = max(1, int(1.2e3 / span * n)); return max(acc[max(0, i - w):i + w + 1])
                f = (int(max(a, lo) / step) + 1) * step
                while f < min(b, lo + span) - step:
                    v = pk(f)
                    j0 = max(0, int((f - 60e3 - lo) / span * n)); j1 = min(n, int((f + 60e3 - lo) / span * n)); fl = sorted(acc[j0:j1])[(j1 - j0) // 5]
                    if v - fl >= 10 and v >= pk(f - step) and v >= pk(f + step): R['peaks'].append(dict(f=f, band=band, snr=round(v - fl, 1)))
                    f += step
                await asyncio.sleep(0.5)
    finally:
        dt.cancel(); await snd.close()
    json.dump(R, open(OUT, 'w'))
    print(HOST, 'done', len(R['peaks']), file=sys.stderr)

asyncio.run(main())
