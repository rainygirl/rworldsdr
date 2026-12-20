#include "SdrClient.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

#include "Adpcm.h"
#include "JsonValue.h"
#include "WebSocket.h"

namespace {

double
Now()
{
	return std::chrono::duration<double>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string
Num(double v)
{
	char b[48];
	snprintf(b, sizeof(b), "%.0f", v);
	return b;
}

std::string
JsonString(const std::string& s)
{
	std::string o = "\"";
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '"' || s[i] == '\\') o += '\\';
		o += s[i];
	}
	return o + "\"";
}

int
Clamp12(double v)
{
	int n = (int)std::floor(v + 0.5);
	return n < 0 ? 0 : n > 12 ? 12 : n;
}

uint32_t
U32le(const std::string& d, size_t at)
{
	return (uint8_t)d[at] | ((uint8_t)d[at + 1] << 8) | ((uint8_t)d[at + 2] << 16)
		| ((uint32_t)(uint8_t)d[at + 3] << 24);
}

} // namespace

struct SdrConn {
	SdrListener* L;
	const Receiver* r;
	Station cur;
	std::mutex lock;          // everything below
	bool dead;
	bool gone;              // the (audio) connection has ended
	bool owrxUp;
	WebSocket ws, wf;         // wf: KiwiSDR waterfall only
	// shared receiver window
	double cf, sr;
	std::string curProfile;
	// OpenWebRX
	std::string fftComp, audComp;
	double mySwitch;          // when our selectprofile went out; 0: no switch of ours pending
	int switchTries;
	bool switchFailed;
	bool haveProfiles;        // the server's own profile list has arrived
	std::vector<std::string> liveProfiles;
	Adpcm hd, low;
	double metaFrom;
	std::string pi, prevPi, ps, radiotext, progType;
	// KiwiSDR
	bool sndUp, wfUp;
	double kbw;
	int zmax, krate;
	bool viewSet;
	int vz;
	double vcf, vsr;
	std::string viewId;
	Adpcm kc;
	std::vector<int16_t> pcm;

	SdrConn() : L(NULL), r(NULL), dead(false), gone(false), owrxUp(false), cf(0), sr(0), fftComp("adpcm"),
		audComp("adpcm"), mySwitch(0), switchTries(0), switchFailed(false), haveProfiles(false),
		metaFrom(0), sndUp(false), wfUp(false),
		kbw(30e6), zmax(14), krate(12000), viewSet(false), vz(0), vcf(0), vsr(0) {}

	// --- helpers (lock held) ---
	void Status(const std::string& t) { if (!dead) L->SdrStatus(t); }

	std::string PlayingText(const char* mode)
	{
		return "Playing · " + r->place + " · " + FormatFreq(cur.f) + " " + FreqUnit(cur) + " " + mode;
	}

	bool Covers(double f)
	{
		return (!curProfile.empty() || r->locked) && cf > 0 && sr > 0
			&& std::fabs(f - cf) < sr / 2 - (f > 30e6 ? 9e4 : 5e3);
	}

	const Profile* ProfileFor(double f)
	{
		const Profile* best = NULL;
		double bd = 1e18;
		for (size_t i = 0; i < r->profiles.size(); i++) {
			const Profile& p = r->profiles[i];
			if (f < p.cf - p.sr / 2 + 9e4 || f > p.cf + p.sr / 2 - 9e4) continue;
			double d = std::fabs(f - p.cf);
			if (d < bd) { bd = d; best = &p; }
		}
		return best != NULL ? best : (r->profiles.empty() ? NULL : &r->profiles[0]);
	}

	void ResetMeta()
	{
		prevPi = pi;
		pi.clear(); ps.clear(); radiotext.clear(); progType.clear();
		metaFrom = Now() + 1.5;
	}

	void DescLine()
	{
		if (dead || cur.band == "FM") return;
		OnAir o = StationOnAir(cur, time(NULL));
		L->SdrText(o.on ? o.desc : cur.desc, false);
	}

	// --- OpenWebRX ---
	// Our band switch: until the server reports a window that covers the
	// station, its spectrum rows (still the old band) are held back.
	static const int kSwitchTimeout = 8;

	bool Switching() { return mySwitch > 0 && !r->locked && !Covers(cur.f); }

	bool ProfileOffered(const std::string& id)
	{
		if (!haveProfiles) return true;
		for (size_t i = 0; i < liveProfiles.size(); i++)
			if (liveProfiles[i] == id) return true;
		return false;
	}

	// gone: the server's list lacks the profile; else it ignored the switch
	void SwitchFailed(bool gone)
	{
		switchFailed = true;
		std::string f = FormatFreq(cur.f) + " " + FreqUnit(cur);
		Status((gone ? "This receiver no longer has " : "Receiver did not switch to ") + f + " · try another");
	}

	void SelectProfile()
	{
		if (!ProfileOffered(curProfile)) {
			SwitchFailed(true);
			return;
		}
		switchTries++;
		mySwitch = Now();
		ws.SendText("{\"type\":\"selectprofile\",\"params\":{\"profile\":" + JsonString(curProfile) + "}}");
		Status(switchTries > 1 ? "Switching band... (retrying)" : "Switching band...");
	}

	// called after every message: a switch the server ignores is retried once
	void OwrxCheck()
	{
		if (!Switching() || switchFailed || Now() - mySwitch < kSwitchTimeout) return;
		if (switchTries < 2) SelectProfile();
		else SwitchFailed(false);
	}

	void OwrxApply()
	{
		if (Covers(cur.f) || r->locked) { mySwitch = 0; SendDsp(); return; }
		const Profile* p = ProfileFor(cur.f);
		if (p == NULL) { SendDsp(); return; }
		if (p->id != curProfile || mySwitch == 0) {
			curProfile = p->id;
			mySwitch = 1; // pending even if the list says it is gone
			switchTries = 0;
			switchFailed = false;
			SelectProfile();
		} else if (switchFailed)
			SwitchFailed(!ProfileOffered(curProfile));
		else
			Status("Switching band...");
	}

	void SendDsp()
	{
		if (cf <= 0) return;
		double bw = cur.mod == "wfm" ? 75000 : 5000;
		ws.SendText("{\"type\":\"dspcontrol\",\"params\":{\"offset_freq\":" + Num(cur.f - cf)
			+ ",\"mod\":" + JsonString(cur.mod) + ",\"low_cut\":" + Num(-bw) + ",\"high_cut\":"
			+ Num(bw) + ",\"squelch_level\":-150}}");
		ws.SendText("{\"type\":\"dspcontrol\",\"action\":\"start\"}");
		hd.Reset();
		low.Reset();
		DescLine();
		std::string m = cur.mod;
		for (size_t i = 0; i < m.size(); i++) m[i] = toupper(m[i]);
		Status(PlayingText(m.c_str()));
	}

	void OwrxText(const std::string& text)
	{
		if (text.empty() || text[0] != '{') return;
		JsonValue j;
		try { j = JsonValue::Parse(text); } catch (...) { return; }
		const JsonValue* t = j.Find("type");
		const JsonValue* v = j.Find("value");
		if (t == NULL) return;
		std::string type = t->AsString();
		if (type == "config" && v != NULL && v->IsObject()) {
			const JsonValue* x;
			if ((x = v->Find("fft_compression"))) fftComp = x->AsString();
			if ((x = v->Find("audio_compression"))) audComp = x->AsString();
			bool changed = false;
			if ((x = v->Find("center_freq")) && x->AsDouble() != cf) { cf = x->AsDouble(); changed = true; }
			if ((x = v->Find("samp_rate")) && x->AsDouble() != sr) { sr = x->AsDouble(); changed = cf > 0; }
			if (changed) {
				if (std::fabs(cur.f - cf) <= sr / 2 - 9e4) {
					mySwitch = 0;
					switchFailed = false;
					SendDsp();
				} else if (mySwitch == 0) {
					// ours first report the old band: this is someone else moving the shared receiver
					curProfile.clear();
					Status("Another listener changed the band · pick the station again to return");
				}
			}
		} else if (type == "profiles" && v != NULL && v->IsArray()) {
			haveProfiles = true;
			liveProfiles.clear();
			for (size_t i = 0; i < v->arrayValue.size(); i++) {
				const JsonValue* id = v->arrayValue[i].Find("id");
				if (id != NULL) liveProfiles.push_back(id->AsString());
			}
			// receivers.json holds a snapshot of the ids; servers ignore unknown ones
			if (Switching() && !switchFailed && !ProfileOffered(curProfile))
				SwitchFailed(true);
		} else if (type == "metadata" && v != NULL && v->IsObject() && cur.band == "FM" && Now() > metaFrom) {
			const JsonValue* x;
			std::string vpi = (x = v->Find("pi")) ? x->AsString() : "";
			// the server's RDS decoder keeps the previous station's data for a while
			if (!vpi.empty() && vpi == prevPi && Now() < metaFrom + 10) return;
			if (!vpi.empty()) pi = vpi;
			if ((x = v->Find("ps"))) ps = x->AsString();
			if ((x = v->Find("radiotext"))) radiotext = x->AsString();
			if ((x = v->Find("prog_type"))) progType = x->AsString();
			std::string p = ps;
			while (!p.empty() && p[p.size() - 1] == ' ') p.erase(p.size() - 1);
			while (!p.empty() && p[0] == ' ') p.erase(0, 1);
			std::string line = !radiotext.empty() ? radiotext : !p.empty() ? "RDS " + p : progType;
			if (!dead) L->SdrText(line, !p.empty());
		} else if (type == "smeter" && v != NULL) {
			double p = v->AsDouble();
			if (p > 0 && !dead) L->SdrSignal(Clamp12((10 * std::log10(p) + 100) / 6));
		} else if (type == "backoff") {
			const JsonValue* reason = v != NULL ? v->Find("reason") : NULL;
			Status("Receiver busy: " + (reason ? reason->AsString() : std::string("try again later")));
		}
	}

	void OwrxBinary(const std::string& d)
	{
		if (d.empty() || dead) return;
		int type = (uint8_t)d[0];
		const uint8_t* b = (const uint8_t*)d.data() + 1;
		size_t n = d.size() - 1;
		if (type == 1) {
			if (cf <= 0 || Switching()) return; // not the old band's axis while switching
			std::vector<float> db;
			if (fftComp == "adpcm") {
				Adpcm a;
				a.Decode(b, n, pcm);
				if (pcm.size() <= 10) return;
				db.resize(pcm.size() - 10);
				for (size_t i = 0; i < db.size(); i++) db[i] = pcm[i + 10] / 100.0f;
			} else {
				db.resize(n / 4);
				memcpy(&db[0], b, db.size() * 4);
			}
			L->SdrSpectrum(db, cf, sr);
		} else if (type == 2 || type == 4) {
			Adpcm& c = type == 4 ? hd : low;
			if (audComp == "adpcm")
				c.DecodeSync(b, n, pcm);
			else {
				pcm.resize(n / 2);
				for (size_t i = 0; i < pcm.size(); i++) pcm[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8));
			}
			if (!pcm.empty()) L->SdrAudio(&pcm[0], pcm.size(), type == 4 ? 48000 : 12000);
		}
	}

	// --- KiwiSDR ---
	void KiwiView(double f)
	{
		if (f < 2e6) {
			vsr = kbw / 16; vz = 4;
			vcf = std::max(vsr / 2, 1.115e6);
			viewId = "k4";
		} else {
			vsr = kbw / 32; vz = 5;
			vcf = std::min(kbw - vsr / 2, std::max(vsr / 2, std::floor(f / 250e3 + 0.5) * 250e3));
			viewId = "k5@" + Num(vcf);
		}
		viewSet = true;
	}

	void KiwiZoom()
	{
		if (!wfUp || !viewSet) return;
		double start = std::floor((vcf - vsr / 2) / kbw * (double)(1024 << zmax) + 0.5);
		char b[96];
		snprintf(b, sizeof(b), "SET zoom=%d start=%.0f", vz, start);
		wf.SendText(b);
	}

	void KiwiTune()
	{
		if (!sndUp) return;
		if (!Covers(cur.f)) {
			KiwiView(cur.f);
			curProfile = viewId;
			cf = vcf;
			sr = vsr;
			KiwiZoom();
		}
		char b[128];
		snprintf(b, sizeof(b), "SET mod=am low_cut=-4500 high_cut=4500 freq=%.3f", cur.f / 1e3);
		ws.SendText(b);
		DescLine();
		Status(PlayingText("AM"));
	}

	void KiwiMsg(const std::string& d, bool isWf)
	{
		std::string s = d.substr(4);
		size_t p = 0;
		while (p < s.size()) {
			size_t e = s.find(' ', p);
			if (e == std::string::npos) e = s.size();
			std::string kv = s.substr(p, e - p);
			p = e + 1;
			size_t eq = kv.find('=');
			std::string k = kv.substr(0, eq), v = eq == std::string::npos ? "" : kv.substr(eq + 1);
			if (k == "badp" && v != "0")
				Status(std::string("Receiver refused the connection") + (v == "5" ? " (one connection per IP)" : ""));
			else if (k == "too_busy" && v != "0")
				Status("Receiver busy: all " + v + " channels in use");
			else if (k == "monitor")
				Status("Receiver busy: all channels in use");
			else if (k == "down")
				Status("Receiver is down");
			else if (k == "sample_rate") {
				krate = (int)std::floor(atof(v.c_str()) + 0.5);
				if (krate <= 0) krate = 12000;
			} else if (k == "bandwidth" && isWf) {
				kbw = atof(v.c_str());
				if (kbw <= 0) kbw = 30e6;
				if (viewSet) { KiwiView(cur.f); curProfile = viewId; cf = vcf; sr = vsr; }
				KiwiZoom();
			} else if (k == "zoom_max" && isWf) {
				zmax = atoi(v.c_str());
				if (zmax <= 0) zmax = 14;
				KiwiZoom();
			}
		}
	}

	void KiwiSnd(const std::string& d)
	{
		if (d.size() < 3 || dead) return;
		std::string tag = d.substr(0, 3);
		if (tag == "MSG") { KiwiMsg(d, false); return; }
		if (tag != "SND" || d.size() < 10) return;
		const uint8_t* u = (const uint8_t*)d.data();
		int flags = u[3], sm = (u[8] << 8) | u[9];
		L->SdrSignal(Clamp12((sm / 10.0 - 127 + 120) / 6));
		const uint8_t* b = u + 10;
		size_t n = d.size() - 10;
		if (flags & 0x10)
			kc.Decode(b, n, pcm);
		else {
			pcm.resize(n / 2);
			bool le = flags & 0x80;
			for (size_t i = 0; i < pcm.size(); i++)
				pcm[i] = (int16_t)(le ? (b[2 * i] | (b[2 * i + 1] << 8)) : ((b[2 * i] << 8) | b[2 * i + 1]));
		}
		if (!pcm.empty()) L->SdrAudio(&pcm[0], pcm.size(), krate);
	}

	void KiwiWf(const std::string& d)
	{
		if (d.size() < 3 || dead) return;
		std::string tag = d.substr(0, 3);
		if (tag == "MSG") { KiwiMsg(d, true); return; }
		if (tag != "W/F" || d.size() < 16 || curProfile.empty() || !viewSet) return;
		uint32_t xb = U32le(d, 4), zw = U32le(d, 8);
		if ((int)(zw & 0xffff) != vz) return;
		sr = vsr;
		cf = xb / (double)(1024 << zmax) * kbw + vsr / 2;
		const uint8_t* b = (const uint8_t*)d.data() + 16;
		size_t n = d.size() - 16;
		std::vector<float> db;
		if ((zw >> 16) & 1) { // ADPCM-compressed row (8-bit output, 10 samples of padding)
			int si = 0, pv = 0;
			std::vector<uint8_t> o;
			o.reserve(n * 2);
			for (size_t i = 0; i < n; i++)
				for (int h = 0; h < 2; h++) {
					int nib = h == 0 ? (b[i] & 15) : (b[i] >> 4);
					int st = kAdpcmStep[si], dd = st >> 3;
					if (nib & 1) dd += st >> 2;
					if (nib & 2) dd += st >> 1;
					if (nib & 4) dd += st;
					if (nib & 8) dd = -dd;
					pv = std::max(0, std::min(255, pv + dd));
					si = std::max(0, std::min(88, si + kAdpcmIndex[nib]));
					o.push_back((uint8_t)pv);
				}
			if (o.size() <= 10) return;
			for (size_t i = 10; i < o.size(); i++) db.push_back(o[i] - 255.0f);
		} else
			for (size_t i = 0; i < n; i++) db.push_back(b[i] - 255.0f);
		L->SdrSpectrum(db, cf, sr);
	}
};

namespace {

void
OwrxThread(std::shared_ptr<SdrConn> c)
{
	std::string err;
	if (!c->ws.Connect(c->r->ws, err)) {
		std::lock_guard<std::mutex> lock(c->lock);
		c->gone = true;
		c->Status("Connection error (receiver offline or full): " + err);
		return;
	}
	{
		std::lock_guard<std::mutex> lock(c->lock);
		c->ws.SendText("SERVER DE CLIENT client=rworldradio type=receiver");
		c->ws.SendText("{\"type\":\"connectionproperties\",\"params\":{\"output_rate\":12000,\"hd_output_rate\":48000}}");
		c->owrxUp = true;
		c->Status("Connected");
		c->OwrxApply();
	}
	int op;
	std::string msg;
	while (c->ws.Receive(op, msg)) {
		std::lock_guard<std::mutex> lock(c->lock);
		if (c->dead) break;
		if (op == WebSocket::kText) c->OwrxText(msg);
		else c->OwrxBinary(msg);
		c->OwrxCheck();
	}
	std::lock_guard<std::mutex> lock(c->lock);
	c->gone = true;
	c->Status("Disconnected");
}

void
KiwiThread(std::shared_ptr<SdrConn> c, bool isWf, std::string base)
{
	WebSocket& w = isWf ? c->wf : c->ws;
	std::string err, path = isWf ? "W/F" : "SND";
	if (!w.Connect(base + path, err)) {
		std::lock_guard<std::mutex> lock(c->lock);
		if (!isWf) { c->gone = true; c->Status("Connection error (receiver offline or full): " + err); }
		return;
	}
	{
		std::lock_guard<std::mutex> lock(c->lock);
		w.SendText("SET auth t=kiwi p=");
		w.SendText("SERVER DE CLIENT openwebrx.js " + path);
		if (isWf) {
			const char* m[] = { "SET send_dB=1", "SET maxdb=0 mindb=-100", "SET wf_speed=3", "SET wf_comp=0" };
			for (int i = 0; i < 4; i++) w.SendText(m[i]);
			c->wfUp = true;
			c->KiwiZoom();
		} else {
			const char* m[] = { "SET AR OK in=12000 out=48000", "SET squelch=0 param=0",
				"SET agc=1 hang=0 thresh=-100 slope=6 decay=1000 manGain=50", "SET compression=1",
				"SET ident_user=rworldradio" };
			for (int i = 0; i < 5; i++) w.SendText(m[i]);
			c->sndUp = true;
			c->Status("Connected");
			c->KiwiTune();
		}
	}
	double ka = Now();
	int op;
	std::string msg;
	while (w.Receive(op, msg)) {
		std::lock_guard<std::mutex> lock(c->lock);
		if (c->dead) break;
		if (Now() - ka > 5) { w.SendText("SET keepalive"); ka = Now(); }
		if (isWf) c->KiwiWf(msg);
		else c->KiwiSnd(msg);
	}
	std::lock_guard<std::mutex> lock(c->lock);
	if (!isWf) { c->gone = true; c->Status("Disconnected"); }
}

} // namespace

SdrClient::SdrClient(SdrListener* listener)
	: fListener(listener)
{
}

SdrClient::~SdrClient()
{
	Stop();
}

void
SdrClient::Tune(const Receiver* receiver, const Station* station)
{
	std::lock_guard<std::mutex> guard(fLock);
	if (fConn && fConn->r == receiver) {
		std::lock_guard<std::mutex> lock(fConn->lock);
		if (!fConn->dead && !fConn->gone) {
			fConn->cur = *station;
			fConn->ResetMeta();
			if (receiver->kiwi) fConn->KiwiTune();
			else if (fConn->owrxUp) fConn->OwrxApply(); // else the connect step applies it
			return;
		}
	}
	if (fConn) {
		std::lock_guard<std::mutex> lock(fConn->lock);
		fConn->dead = true;
		fConn->ws.Close();
		fConn->wf.Close();
	}
	std::shared_ptr<SdrConn> c(new SdrConn);
	c->L = fListener;
	c->r = receiver;
	c->cur = *station;
	c->ResetMeta();
	c->L->SdrStatus(receiver->place + ": connecting...");
	fConn = c;
	if (receiver->kiwi) {
		char ts[32];
		snprintf(ts, sizeof(ts), "%lld", (long long)time(NULL) * 1000 + rand() % 1000);
		std::string base = "ws://" + receiver->host + "/ws/kiwi/" + ts + "/";
		std::thread(KiwiThread, c, false, base).detach();
		std::thread(KiwiThread, c, true, base).detach();
	} else
		std::thread(OwrxThread, c).detach();
}

void
SdrClient::Stop()
{
	std::lock_guard<std::mutex> guard(fLock);
	if (!fConn) return;
	{
		std::lock_guard<std::mutex> lock(fConn->lock);
		fConn->dead = true;
		fConn->ws.Close();
		fConn->wf.Close();
	}
	fConn.reset();
}

const Receiver*
SdrClient::CurrentReceiver()
{
	std::lock_guard<std::mutex> guard(fLock);
	return fConn ? fConn->r : NULL;
}
