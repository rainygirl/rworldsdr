# Checks every receiver in ../data/receivers.json, one short visit each, by hand:
#   python3 check_receivers.py [--fix] [--out report.json] [key ...]
#
# OpenWebRX: GET /status.json (profile names, centre frequency, sample rate), then
# one websocket for the "profiles" message (profile ids), then close. No band
# switches, no audio. Our profile ids are compared with the server's:
#   ok       every id still offered, at the same centre frequency
#   changed  ids gone, but a profile with the same centre frequency and sample
#            rate exists (--fix rewrites the id)
#   gone     no profile at that centre frequency any more (--fix drops it, adds
#            another offered profile for each station it leaves uncovered, and
#            drops the stations nothing covers; a receiver left with no
#            stations is reported, not removed)
#   down     no answer after two tries (timeout 20 s, 30 s apart)
#   busy     the server said "backoff" (all slots in use): try again later
#   unknown  ids not offered, and no status.json to match them by frequency
# KiwiSDR: GET /status (the status page KiwiSDR serves to its directory).
#
# Only the standard library; at most 3 receivers are visited at a time.
# Receivers are never removed here: one that stays down over several days can be
# deleted from receivers.json by hand. After --fix, rebuild the page and the
# RenkuOS data (see the README).
import base64, concurrent.futures as cf, json, os, socket, ssl, struct, sys, time, urllib.parse, urllib.request

DATA = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'data', 'receivers.json')
TIMEOUT, TRIES, PAUSE, WORKERS = 20, 2, 30, 3
UA = 'rworldsdr-check/1'


class Backoff(Exception):
    pass


def http_get(url):
    req = urllib.request.Request(url, headers={'User-Agent': UA})
    ctx = ssl.create_default_context(); ctx.check_hostname = False; ctx.verify_mode = ssl.CERT_NONE
    with urllib.request.urlopen(req, timeout=TIMEOUT, context=ctx) as r:
        return r.read().decode('utf-8', 'replace')


class WS:  # just enough of RFC 6455 for one short client session
    def __init__(self, url):
        u = urllib.parse.urlsplit(url)
        port = u.port or (443 if u.scheme == 'wss' else 80)
        s = socket.create_connection((u.hostname, port), timeout=TIMEOUT)
        if u.scheme == 'wss':
            ctx = ssl.create_default_context(); ctx.check_hostname = False; ctx.verify_mode = ssl.CERT_NONE
            s = ctx.wrap_socket(s, server_hostname=u.hostname)
        key = base64.b64encode(os.urandom(16)).decode()
        host = u.hostname + ('' if u.port is None else ':%d' % u.port)
        s.sendall(('GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
                   'Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nOrigin: null\r\nUser-Agent: %s\r\n\r\n'
                   % (u.path or '/', host, key, UA)).encode())
        self.s, self.buf = s, b''
        while b'\r\n\r\n' not in self.buf:
            self._more()
        head, self.buf = self.buf.split(b'\r\n\r\n', 1)
        if b' 101 ' not in head.split(b'\r\n')[0]:
            raise IOError('websocket refused: ' + head.split(b'\r\n')[0].decode('latin-1'))

    def _more(self):
        d = self.s.recv(65536)
        if not d:
            raise IOError('closed')
        self.buf += d

    def _take(self, n):
        while len(self.buf) < n:
            self._more()
        d, self.buf = self.buf[:n], self.buf[n:]
        return d

    def send(self, text, op=1):
        p = text.encode() if isinstance(text, str) else text
        n = len(p); m = os.urandom(4)
        h = bytes([0x80 | op]) + (bytes([0x80 | n]) if n < 126 else bytes([0xFE]) + struct.pack('>H', n) if n < 65536 else bytes([0xFF]) + struct.pack('>Q', n))
        self.s.sendall(h + m + bytes(b ^ m[i & 3] for i, b in enumerate(p)))

    def recv(self):  # (opcode, payload) of one whole message
        data, op0 = b'', None
        while True:
            b0, b1 = self._take(2)
            n = b1 & 127
            if n == 126: n = struct.unpack('>H', self._take(2))[0]
            elif n == 127: n = struct.unpack('>Q', self._take(8))[0]
            m = self._take(4) if b1 & 128 else None
            p = self._take(n)
            if m: p = bytes(b ^ m[i & 3] for i, b in enumerate(p))
            op = b0 & 15
            if op == 9: self.send(p, 10); continue
            if op == 8: raise IOError('closed by server')
            if op in (1, 2): op0 = op
            data += p
            if b0 & 0x80:
                return op0, data

    def close(self):
        try:
            self.send(b'\x03\xe8', 8)
        except OSError:
            pass
        self.s.close()


def owrx_profiles(r):
    """[(id, name, cf, sr)] the receiver offers now; cf/sr None where status.json has no match."""
    try:
        st = json.loads(http_get(r['url'].rstrip('/') + '/status.json'))
        sp = [(sd.get('name', ''), p.get('name', ''), p.get('center_freq'), p.get('sample_rate'))
              for sd in st.get('sdrs', []) for p in sd.get('profiles', [])]
    except Exception:
        sp = []  # status.json switched off: ids only
    ws = WS(r['ws'])
    profs = None
    try:
        ws.send('SERVER DE CLIENT client=openwebrx.js type=receiver')
        ws.send(json.dumps({"type": "connectionproperties", "params": {"output_rate": 12000, "hd_output_rate": 48000}}))
        t = time.time()
        while profs is None and time.time() - t < TIMEOUT:
            op, m = ws.recv()
            if op != 1 or not m.startswith(b'{'):
                continue
            j = json.loads(m)
            if j.get('type') == 'profiles': profs = j['value']
            elif j.get('type') == 'backoff': raise Backoff(str(j.get('reason') or j.get('value') or ''))
    finally:
        ws.close()
    if profs is None:
        raise IOError('no profiles message')
    out = []
    for p in profs:
        nm = p.get('name', '')
        hit = next((x for x in sp if nm == (x[0] + ' ' + x[1]).strip()), None) \
            or next((x for x in sp if x[1] and nm.endswith(x[1]) and x[0] in nm), None)
        out.append((p['id'], nm, hit[2] if hit else None, hit[3] if hit else None))
    return out


# the app's rule (template.html fits(), RenkuOS Stations.cpp): the demodulator's
# passband must lie inside the window, so 90 kHz from the edge for WFM, 5 kHz otherwise
def margin(mod):
    return 9e4 if mod == 'wfm' else 5e3


def covered(st, profiles):
    return any(abs(st['f'] - p['cf']) <= p['sr'] / 2 - margin(st['mod']) for p in profiles)


def check_owrx(r):
    if r.get('locked'):  # fixed band, no selectprofile: reachability only
        owrx_profiles(r)
        return dict(state='ok', note='locked')
    now = owrx_profiles(r)
    ids = {p[0]: p for p in now}
    res = dict(state='ok', changed=[], gone=[], offered=[list(p) for p in now])
    for p in r['profiles']:
        cur = ids.get(p['id'])
        if cur and (cur[2] is None or abs(cur[2] - p['cf']) < 1):
            continue
        same = [q for q in now if q[2] is not None and abs(q[2] - p['cf']) < 1 and (q[3] is None or abs(q[3] - p['sr']) < 1)]
        if same:
            res['changed'].append(dict(old=p['id'], new=same[0][0], name=same[0][1], cf=p['cf'], sr=p['sr']))
        else:
            res['gone'].append(dict(old=p['id'], cf=p['cf'], sr=p['sr']))
    if res['gone'] and not any(q[2] for q in now):  # no status.json to match by frequency
        return dict(state='unknown', note='%d id(s) not offered; no status.json to match them' % len(res['gone']))
    if res['changed'] or res['gone']:
        res['state'] = 'gone' if res['gone'] else 'changed'
    return res


def check_kiwi(r):
    t = http_get(r['url'].rstrip('/') + '/status')
    kv = dict(l.split('=', 1) for l in t.splitlines() if '=' in l)
    if kv.get('offline') == 'yes' or kv.get('status') not in (None, 'active'):
        return dict(state='down', note='status=%s offline=%s' % (kv.get('status'), kv.get('offline')))
    return dict(state='ok', note='users %s/%s' % (kv.get('users', '?'), kv.get('users_max', '?')))


def check(r):
    err = None
    for i in range(TRIES):
        if i: time.sleep(PAUSE)
        try:
            return (check_kiwi if r.get('type') == 'kiwi' else check_owrx)(r)
        except Backoff as e:
            return dict(state='busy', note=str(e))
        except Exception as e:
            err = '%s: %s' % (type(e).__name__, e)
    return dict(state='down', note=err)


def fix(rec, report):
    for r in rec:
        res = report.get(r['key'])
        if not res or res['state'] not in ('changed', 'gone'):
            continue
        new = {c['old']: c['new'] for c in res['changed']}
        gone = {g['old'] for g in res['gone']}
        profs = []
        for p in r['profiles']:
            if p['id'] not in gone and new.get(p['id'], p['id']) not in [q['id'] for q in profs]:
                profs.append(dict(p, id=new.get(p['id'], p['id'])))
        # a station the remaining profiles miss: take the offered profile nearest to it, if any covers it
        offered = [dict(id=i, cf=c, sr=s) for i, _, c, s in res['offered'] if c and s]
        for st in sorted(r['stations'], key=lambda s: s['f']):
            if covered(st, profs):
                continue
            cand = [p for p in offered if covered(st, [p])]
            if cand:
                profs.append(min(cand, key=lambda p: abs(p['cf'] - st['f'])))
        r['profiles'] = sorted(profs, key=lambda p: p['cf'])
        before = len(r['stations'])
        r['stations'] = [s for s in r['stations'] if covered(s, r['profiles'])]
        res['dropped_stations'] = before - len(r['stations'])


def main():
    args = sys.argv[1:]
    do_fix = '--fix' in args
    out = args[args.index('--out') + 1] if '--out' in args else None
    keys = [a for a in args if not a.startswith('--') and a != out]
    rec = json.load(open(DATA))
    todo = [r for r in rec if not keys or r['key'] in keys]
    report = {}
    with cf.ThreadPoolExecutor(WORKERS) as ex:
        for r, res in zip(todo, ex.map(check, todo)):
            report[r['key']] = res
            extra = res.get('note') or ''
            if res.get('changed'): extra += ' %d id(s) changed' % len(res['changed'])
            if res.get('gone'): extra += ' %d band(s) gone: %s MHz' % (len(res['gone']), ', '.join('%g' % (g['cf'] / 1e6) for g in res['gone']))
            print('%-18s %-5s %-7s %s' % (r['key'], 'kiwi' if r.get('type') == 'kiwi' else 'owrx', res['state'], extra.strip()), flush=True)
    if do_fix:
        fix(rec, report)
        for k, res in report.items():
            if 'dropped_stations' in res:
                left = len(next(r for r in rec if r['key'] == k)['stations'])
                print('fixed %s: %d station(s) dropped, %d left%s' % (k, res['dropped_stations'], left, '  <- no stations left' if not left else ''))
        json.dump(rec, open(DATA, 'w'), ensure_ascii=False, indent=0)
    if out:
        json.dump(report, open(out, 'w'), ensure_ascii=False, indent=1)
    n = {}
    for res in report.values(): n[res['state']] = n.get(res['state'], 0) + 1
    print(' '.join('%s %d' % kv for kv in sorted(n.items())))


if __name__ == '__main__':
    main()
