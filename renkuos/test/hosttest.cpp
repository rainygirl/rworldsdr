// Host test of the portable engine (macOS/Linux): tunes a station of the
// list and reports what arrives. Writes the audio to /tmp-free path given.
//   hosttest data/receivers.json <receiver key> <freq Hz | FM|AM|SW> [seconds] [out.wav]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <chrono>

#include "SdrClient.h"

struct Probe : SdrListener {
	std::mutex m;
	size_t samples = 0, rows = 0, binsLast = 0;
	int rate = 0, sigMax = 0;
	double sumsq = 0, cf = 0, sr = 0;
	std::string text;
	FILE* wav = NULL;
	void SdrStatus(const std::string& t) override { std::lock_guard<std::mutex> l(m); printf("status: %s\n", t.c_str()); fflush(stdout); }
	void SdrAudio(const int16_t* p, size_t n, int r) override {
		std::lock_guard<std::mutex> l(m);
		samples += n; rate = r;
		for (size_t i = 0; i < n; i++) sumsq += (double)p[i] * p[i];
		if (wav) fwrite(p, 2, n, wav);
	}
	void SdrSpectrum(const std::vector<float>& db, double c, double s) override { std::lock_guard<std::mutex> l(m); rows++; binsLast = db.size(); cf = c; sr = s; }
	void SdrSignal(int b) override { std::lock_guard<std::mutex> l(m); if (b > sigMax) sigMax = b; }
	void SdrText(const std::string& t, bool rds) override { std::lock_guard<std::mutex> l(m); if (t != text) { text = t; printf("text%s: %s\n", rds ? " (RDS)" : "", t.c_str()); } }
};

int main(int argc, char** argv)
{
	if (argc < 4) { fprintf(stderr, "usage\n"); return 2; }
	std::vector<Receiver> R; std::string err;
	if (!LoadReceivers(argv[1], R, err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
	const Receiver* r = NULL;
	for (size_t i = 0; i < R.size(); i++) if (R[i].key == argv[2]) r = &R[i];
	if (!r) { fprintf(stderr, "no receiver\n"); return 1; }
	const Station* s = NULL;
	bool byBand = !isdigit((unsigned char)argv[3][0]);
	for (size_t i = 0; i < r->stations.size() && !s; i++) {
		const Station& x = r->stations[i];
		if (byBand ? (x.band == argv[3] && StationOnAir(x, time(NULL)).on) : std::fabs(x.f - atof(argv[3])) < 1) s = &x;
	}
	if (!s) { fprintf(stderr, "no station\n"); return 1; }
	int secs = argc > 4 ? atoi(argv[4]) : 12;
	Probe p;
	if (argc > 5) p.wav = fopen(argv[5], "wb");
	printf("%zu receivers loaded; tuning %s %s %s\n", R.size(), r->key.c_str(), FormatFreq(s->f).c_str(), StationOnAir(*s, time(NULL)).name.c_str());
	SdrClient c(&p);
	c.Tune(r, s);
	std::this_thread::sleep_for(std::chrono::seconds(secs));
	{
		std::lock_guard<std::mutex> l(p.m);
		double rms = p.samples ? std::sqrt(p.sumsq / p.samples) : 0;
		printf("RESULT %s audio %.1f s @%d Hz rms %.0f | spectrum rows %zu bins %zu cf %.0f sr %.0f | sig max %d\n",
			r->key.c_str(), p.rate ? (double)p.samples / p.rate : 0, p.rate, rms, p.rows, p.binsLast, p.cf, p.sr, p.sigMax);
	}
	c.Stop();
	if (p.wav) fclose(p.wav);
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	return 0;
}
