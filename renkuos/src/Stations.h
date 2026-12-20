#ifndef WEBSDR_STATIONS_H
#define WEBSDR_STATIONS_H

// The receiver/station list the web page is built from (data/receivers.json).

#include <string>
#include <vector>

struct Slot {           // one EiBi schedule entry of a shortwave frequency
	int from, to;       // minutes UTC
	std::string days;   // "" = daily, else weekday digits 1=Mon..7=Sun
	std::string name, desc, cc;
};

struct Station {
	double f;           // Hz
	std::string band;   // FM, AM, SW
	std::string mod;    // wfm, am
	std::string name, desc, cc;
	std::vector<Slot> sched;
};

struct Profile {
	std::string id;
	double cf, sr;
};

struct Receiver {
	std::string key, cc, place, where, note, url, ws, host;
	bool kiwi, locked;
	std::vector<Profile> profiles;
	std::vector<Station> stations;
};

struct OnAir {
	bool on;
	std::string name, desc, cc;
};

bool LoadReceivers(const std::string& path, std::vector<Receiver>& out, std::string& error);
// What is on air now (shortwave follows the schedule; FM/AM always on).
OnAir StationOnAir(const Station& s, time_t now);
std::string FormatFreq(double f);           // 88.1 / 1215
const char* FreqUnit(const Station& s);     // MHz / kHz
// A receiver window (cf +- sr/2) holds a station when the demodulator's
// passband fits inside it: 90 kHz from the edge for WFM, 5 kHz otherwise
// (the web page's fits() and src/tools/check_receivers.py use the same rule).
double EdgeMargin(const std::string& mod);
bool Fits(const Station& s, double cf, double sr);
// The OpenWebRX profile that holds the station (centred nearest to it), or
// NULL when none does: never another band's profile.
const Profile* ProfileFor(const Receiver& r, const Station& s);
// lower-case ASCII with accents folded, for searching
std::string Fold(const std::string& text);

#endif
