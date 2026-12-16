# Headless-Chrome playback test: tune KEY (station f in Hz or "SW"/"AM" = first on-air of that band), report status after WAIT s.
import asyncio, websockets, json, sys, urllib.request, time, subprocess, shutil, os, tempfile
SP = os.path.join(tempfile.gettempdir(), 'rworldsdr-ptest') + '/'; os.makedirs(SP, exist_ok=True)
o = open(os.path.join(os.path.dirname(__file__), '../../index.html')).read()
i = o.rindex('</script>'); j = o.rindex('}', 0, i)
o = o[:j] + """window.T=(k,f)=>{const r=RECEIVERS.find(x=>x.key===k);if(!r)return 'nokey';const s=r.stations.find(isNaN(+f)?(x=>x.band===f&&onAir(x)):(x=>x.f===+f));if(!s)return 'nostation';tune(r,s);return r.key+' '+s.f+' '+s.name};
window.S=()=>JSON.stringify({status:$('status').textContent, fft: fft&&fft.length, playAt:Math.round(playAt), sig: document.querySelectorAll('#sig i.lit').length});
""" + o[j:]
open(SP + 'test.html', 'w').write(o)
WAIT = 14
async def one(key, f, port):
    ud = SP + 'chr%d' % port
    p = subprocess.Popen(["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "--headless=new", "--remote-debugging-port=%d" % port, "--user-data-dir=" + ud,
                          "--autoplay-policy=no-user-gesture-required", "file://" + SP + "test.html"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(50):
            try: t = json.load(urllib.request.urlopen('http://127.0.0.1:%d/json' % port)); break
            except Exception: await asyncio.sleep(0.3)
        page = [x for x in t if x['type'] == 'page'][0]
        async with websockets.connect(page['webSocketDebuggerUrl'], max_size=None) as ws:
            n = 0
            async def ev(e):
                nonlocal n; n += 1
                await ws.send(json.dumps(dict(id=n, method='Runtime.evaluate', params=dict(expression=e, returnByValue=True))))
                while True:
                    m = json.loads(await ws.recv())
                    if m.get('id') == n: return m['result'].get('result', {}).get('value', m['result'])
            for _ in range(40):
                if await ev('typeof T') == 'function': break
                await asyncio.sleep(0.5)
            a = await ev('T(%s,%s)' % (json.dumps(key), json.dumps(str(f))))
            await asyncio.sleep(WAIT)
            print(a, await ev('S()'), flush=True)
    finally:
        p.kill(); shutil.rmtree(ud, ignore_errors=True)
async def main():
    args = [a.split('=') for a in sys.argv[1:]]
    await asyncio.gather(*[one(k, f, 9400 + i) for i, (k, f) in enumerate(args)])
asyncio.run(main())
