// Host test of the band choice (Fits / ProfileFor in Stations.cpp), no network:
//   edgefit data/receivers.json
// Edge cases for the WFM (90 kHz) and AM/SW (5 kHz) margins and the no-cover
// case, then every station of every OpenWebRX receiver in the list must lie
// on a profile that holds it.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Stations.h"

namespace {

int gFailed = 0;

void Check(bool ok, const char* what)
{
	if (!ok) { gFailed++; printf("FAIL %s\n", what); }
}

Station S(double f, const char* mod)
{
	Station s;
	s.f = f;
	s.mod = mod;
	s.band = std::string(mod) == "wfm" ? "FM" : f < 1.8e6 ? "AM" : "SW";
	return s;
}

std::string Id(const Receiver& r, const Station& s)
{
	const Profile* p = ProfileFor(r, s);
	return p != NULL ? p->id : "-";
}

} // namespace

int main(int argc, char** argv)
{
	// AM 0.508-1.892 MHz, 40 m 6.076-8.124 MHz, FM 87.9-91.1 and 90.9-94.1 MHz
	Receiver r;
	r.kiwi = r.locked = false;
	r.profiles.push_back(Profile{ "am", 1.2e6, 1.384e6 });
	r.profiles.push_back(Profile{ "40m", 7.1e6, 2.048e6 });
	r.profiles.push_back(Profile{ "fm1", 89.5e6, 3.2e6 });
	r.profiles.push_back(Profile{ "fm2", 92.5e6, 3.2e6 });
	Check(Id(r, S(6085e3, "am")) == "40m", "SW 9 kHz inside the edge plays on 40m");
	Check(Id(r, S(6081e3, "am")) == "40m", "SW 5 kHz inside the edge plays on 40m");
	Check(Id(r, S(6080e3, "am")) == "-", "SW 4 kHz inside the edge: no profile");
	Check(Id(r, S(1885e3, "am")) == "am", "AM 7 kHz inside the edge plays on am");
	Check(Id(r, S(1890e3, "am")) == "-", "AM 2 kHz inside the edge: no profile");
	Check(Id(r, S(91.05e6, "wfm")) == "fm2", "FM 50 kHz inside fm1's edge plays on fm2");
	Check(Id(r, S(87.99e6, "wfm")) == "fm1", "FM 90 kHz inside the edge plays on fm1");
	Check(Id(r, S(87.95e6, "wfm")) == "-", "FM 50 kHz inside the edge: no profile");
	Check(Id(r, S(30e6, "am")) == "-", "nothing near: no profile (not the first one)");
	Check(Fits(S(6081e3, "am"), 7.1e6, 2.048e6) && !Fits(S(6081e3, "wfm"), 7.1e6, 2.048e6), "the margin follows the mode");
	Check(!Fits(S(6.5e6, "am"), 0, 0), "no window yet: nothing fits");

	size_t n = 0;
	if (argc > 1) {
		std::vector<Receiver> R;
		std::string err;
		if (!LoadReceivers(argv[1], R, err)) { printf("FAIL %s\n", err.c_str()); return 1; }
		for (size_t i = 0; i < R.size(); i++) {
			if (R[i].kiwi || R[i].locked) continue;
			for (size_t j = 0; j < R[i].stations.size(); j++, n++) {
				const Station& s = R[i].stations[j];
				if (ProfileFor(R[i], s) == NULL) {
					gFailed++;
					printf("FAIL no profile: %s %.0f %s\n", R[i].key.c_str(), s.f, s.name.c_str());
				}
			}
		}
	}
	printf("%s: edge cases, %zu OpenWebRX stations each on a profile that holds them\n", gFailed ? "FAIL" : "PASS", n);
	return gFailed ? 1 : 0;
}
