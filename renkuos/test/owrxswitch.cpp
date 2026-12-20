// Host test of the OpenWebRX band switch against a fake local server
// (macOS/Linux, no network): the receiver sits on a 70 cm profile, we tune an
// FM station and the server answers the selectprofile in different ways.
// The edge scenarios put the station near the edge of the other profile:
//   edgefm  WFM 90 kHz inside it, edgesw  AM 5 kHz inside a 40 m profile:
//           both switch to it and play;
//   nocover AM 3 kHz inside: no profile holds it, so no switch (not to the
//           first profile either) and a "doesn't cover ... try another" status.
//   owrxswitch [scenario...]   scenarios: ok late gone silent edgefm edgesw nocover (default: all)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "SdrClient.h"

namespace {

const double kOldCf = 438e6, kSr = 2.4e6;

// the other profile's centre and the station, per scenario
struct Case {
	double newCf, f;
	const char* mod;
};

Case CaseFor(const std::string& scenario)
{
	if (scenario == "edgefm") return Case{ 88e6, 88e6 - kSr / 2 + 90e3, "wfm" };
	if (scenario == "edgesw") return Case{ 7.1e6, 7.1e6 - kSr / 2 + 5e3, "am" };
	if (scenario == "nocover") return Case{ 7.1e6, 7.1e6 - kSr / 2 + 3e3, "am" };
	return Case{ 88e6, 88.1e6, "wfm" };
}

double Now()
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Probe : SdrListener {
	double station = 0;
	std::mutex m;
	std::vector<std::string> status;
	size_t rows = 0, badRows = 0, audio = 0;
	void SdrStatus(const std::string& t) override { std::lock_guard<std::mutex> l(m); status.push_back(t); }
	void SdrAudio(const int16_t*, size_t n, int) override { std::lock_guard<std::mutex> l(m); audio += n; }
	void SdrSpectrum(const std::vector<float>&, double cf, double sr) override
	{
		std::lock_guard<std::mutex> l(m);
		rows++;
		if (std::fabs(station - cf) > sr / 2) badRows++; // an axis that does not hold the station
	}
	void SdrSignal(int) override {}
	void SdrText(const std::string&, bool) override {}
	bool Saw(const char* s)
	{
		std::lock_guard<std::mutex> l(m);
		for (size_t i = 0; i < status.size(); i++) if (status[i].find(s) != std::string::npos) return true;
		return false;
	}
};

void SendFrame(int fd, int op, const std::string& p)
{
	std::string f;
	f += (char)(0x80 | op);
	if (p.size() < 126) f += (char)p.size();
	else { f += (char)126; f += (char)(p.size() >> 8); f += (char)(p.size() & 255); }
	f += p;
	if (send(fd, f.data(), f.size(), 0) < 0) {}
}

std::string Config(double cf)
{
	char b[200];
	snprintf(b, sizeof(b), "{\"type\":\"config\",\"value\":{\"center_freq\":%.0f,\"samp_rate\":%.0f,"
		"\"fft_compression\":\"none\",\"audio_compression\":\"none\"}}", cf, kSr);
	return b;
}

// one fake OpenWebRX session; counts the client's selectprofile/dspcontrol
struct Server {
	std::string scenario;
	double newCf = 0;
	int lfd = -1, port = 0;
	std::atomic<int> selects{0}, anySelect{0}, dsps{0};
	std::atomic<bool> stop{false};
	std::thread t;

	void Start()
	{
		lfd = socket(AF_INET, SOCK_STREAM, 0);
		sockaddr_in a = {};
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		bind(lfd, (sockaddr*)&a, sizeof(a));
		socklen_t n = sizeof(a);
		getsockname(lfd, (sockaddr*)&a, &n);
		port = ntohs(a.sin_port);
		listen(lfd, 1);
		t = std::thread([this] { Run(); });
	}

	void Run()
	{
		int fd = accept(lfd, NULL, NULL);
		std::string in;
		char b[4096];
		while (in.find("\r\n\r\n") == std::string::npos) {
			ssize_t r = recv(fd, b, sizeof(b), 0);
			if (r <= 0) { close(fd); return; }
			in.append(b, r);
		}
		in.erase(0, in.find("\r\n\r\n") + 4);
		const char* ok = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n";
		send(fd, ok, strlen(ok), 0);
		SendFrame(fd, 1, "CLIENT DE SERVER server=openwebrx version=fake");
		SendFrame(fd, 1, Config(kOldCf));
		SendFrame(fd, 1, scenario == "gone"
			? "{\"type\":\"profiles\",\"value\":[{\"id\":\"s|70cm\",\"name\":\"70 cm\"}]}"
			: "{\"type\":\"profiles\",\"value\":[{\"id\":\"s|70cm\",\"name\":\"70 cm\"},{\"id\":\"s|fm\",\"name\":\"FM\"}]}");
		std::string fft(1 + 256 * 4, '\0');
		fft[0] = 1;
		std::string pcm(1 + 1200 * 2, '\0');
		pcm[0] = 2;
		double switchAt = 0, lastFft = 0;
		bool moved = false;
		while (!stop) {
			fd_set rs;
			FD_ZERO(&rs);
			FD_SET(fd, &rs);
			timeval tv = { 0, 20000 };
			if (select(fd + 1, &rs, NULL, NULL, &tv) > 0) {
				ssize_t r = recv(fd, b, sizeof(b), 0);
				if (r <= 0) break;
				in.append(b, r);
			}
			// client frames (masked, short)
			while (in.size() >= 6) {
				size_t len = in[1] & 127, at = 2;
				if (len == 126) { if (in.size() < 8) break; len = ((uint8_t)in[2] << 8) | (uint8_t)in[3]; at = 4; }
				if (in.size() < at + 4 + len) break;
				std::string p = in.substr(at + 4, len);
				for (size_t i = 0; i < len; i++) p[i] ^= in[at + (i & 3)];
				in.erase(0, at + 4 + len);
				if (p.find("selectprofile") != std::string::npos) anySelect++;
				if (p.find("selectprofile") != std::string::npos && p.find("s|fm") != std::string::npos) {
					int n = ++selects;
					// ok: honoured; late: the first one is lost; gone/silent: ignored
					if (scenario != "gone" && scenario != "silent" && (scenario != "late" || n == 2)) switchAt = Now() + 0.4;
				}
				if (p.find("dspcontrol") != std::string::npos && p.find("offset_freq") != std::string::npos) dsps++;
			}
			if (switchAt > 0 && Now() > switchAt && !moved) {
				SendFrame(fd, 1, Config(kOldCf + 1e3)); // an intermediate config, still the old band
				SendFrame(fd, 1, Config(newCf));
				moved = true;
			}
			if (Now() - lastFft > 0.1) {
				SendFrame(fd, 2, fft.substr(0, 125)); // short frames are enough for the client
				SendFrame(fd, 2, pcm.substr(0, 101));
				lastFft = Now();
			}
		}
		close(fd);
	}

	void Stop()
	{
		stop = true;
		if (t.joinable()) t.join();
		close(lfd);
	}
};

bool RunScenario(const std::string& scenario)
{
	Case k = CaseFor(scenario);
	Server srv;
	srv.scenario = scenario;
	srv.newCf = k.newCf;
	srv.Start();
	Receiver r;
	r.key = "fake";
	r.place = "Fake";
	r.kiwi = r.locked = false;
	r.ws = "ws://127.0.0.1:" + std::to_string(srv.port) + "/ws/";
	r.profiles.push_back(Profile{ "s|70cm", kOldCf, kSr });
	r.profiles.push_back(Profile{ "s|fm", k.newCf, kSr });
	Station s;
	s.f = k.f;
	s.band = std::string(k.mod) == "wfm" ? "FM" : "SW";
	s.mod = k.mod;
	s.name = "Test FM";
	r.stations.push_back(s);
	Probe p;
	p.station = k.f;
	SdrClient c(&p);
	c.Tune(&r, &r.stations[0]);
	double secs = scenario == "late" || scenario == "silent" ? 19 : 3;
	std::this_thread::sleep_for(std::chrono::milliseconds((int)(secs * 1000)));
	c.Stop();
	srv.Stop();

	bool noCover = p.Saw("doesn't cover"), moved = p.Saw("Another listener");
	bool pass;
	std::lock_guard<std::mutex> l(p.m);
	bool plays = scenario == "ok" || scenario == "late" || scenario == "edgefm" || scenario == "edgesw";
	if (plays)
		pass = p.badRows == 0 && p.rows > 0 && srv.dsps > 0 && p.audio > 0
			&& srv.selects == (scenario == "late" ? 2 : 1);
	else if (scenario == "nocover") // no selectprofile at all: not s|fm, not the first profile
		pass = srv.anySelect == 0 && srv.dsps == 0 && noCover && !moved;
	else if (scenario == "gone")
		pass = p.badRows == 0 && p.rows == 0 && srv.dsps == 0 && srv.selects <= 1;
	else // silent: one retry, then a clear status
		pass = p.badRows == 0 && p.rows == 0 && srv.dsps == 0 && srv.selects == 2;
	bool told = false;
	for (size_t i = 0; i < p.status.size(); i++)
		if (p.status[i].find(" · try another") != std::string::npos) told = true;
	if (!plays) pass = pass && told;
	else pass = pass && !told;
	printf("%s %-7s rows %zu (wrong axis %zu) audio %zu selectprofile %d dspcontrol %d | last status: %s\n",
		pass ? "PASS" : "FAIL", scenario.c_str(), p.rows, p.badRows, p.audio, srv.selects.load(), srv.dsps.load(),
		p.status.empty() ? "" : p.status.back().c_str());
	return pass;
}

} // namespace

int main(int argc, char** argv)
{
	std::vector<std::string> sc;
	for (int i = 1; i < argc; i++) sc.push_back(argv[i]);
	if (sc.empty()) sc = { "ok", "late", "gone", "silent", "edgefm", "edgesw", "nocover" };
	std::vector<std::thread> t;
	std::atomic<int> failed{0};
	for (size_t i = 0; i < sc.size(); i++)
		t.push_back(std::thread([&, i] { if (!RunScenario(sc[i])) failed++; }));
	for (size_t i = 0; i < t.size(); i++) t[i].join();
	return failed ? 1 : 0;
}
