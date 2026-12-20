#include "Stations.h"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "JsonValue.h"

bool
LoadReceivers(const std::string& path, std::vector<Receiver>& out, std::string& error)
{
	std::ifstream in(path.c_str(), std::ios::binary);
	if (!in) {
		error = "cannot open " + path;
		return false;
	}
	std::stringstream ss;
	ss << in.rdbuf();
	JsonValue root;
	try {
		root = JsonValue::Parse(ss.str());
	} catch (std::exception& e) {
		error = e.what();
		return false;
	}
	out.clear();
	for (size_t i = 0; i < root.arrayValue.size(); i++) {
		const JsonValue& j = root.arrayValue[i];
		Receiver r;
		const JsonValue* v;
		r.key = (v = j.Find("key")) ? v->AsString() : "";
		r.cc = (v = j.Find("cc")) ? v->AsString() : "";
		r.place = (v = j.Find("place")) ? v->AsString() : "";
		r.where = (v = j.Find("where")) ? v->AsString() : r.place;
		r.note = (v = j.Find("note")) ? v->AsString() : "";
		r.url = (v = j.Find("url")) ? v->AsString() : "";
		r.ws = (v = j.Find("ws")) ? v->AsString() : "";
		r.host = (v = j.Find("host")) ? v->AsString() : "";
		r.kiwi = (v = j.Find("type")) && v->AsString() == "kiwi";
		r.locked = (v = j.Find("locked")) && v->boolValue;
		if ((v = j.Find("profiles")))
			for (size_t k = 0; k < v->arrayValue.size(); k++) {
				const JsonValue& p = v->arrayValue[k];
				Profile pr;
				pr.id = p.Find("id") ? p.Find("id")->AsString() : "";
				pr.cf = p.Find("cf") ? p.Find("cf")->AsDouble() : 0;
				pr.sr = p.Find("sr") ? p.Find("sr")->AsDouble() : 0;
				r.profiles.push_back(pr);
			}
		if ((v = j.Find("stations")))
			for (size_t k = 0; k < v->arrayValue.size(); k++) {
				const JsonValue& s = v->arrayValue[k];
				const JsonValue* w;
				Station st;
				st.f = (w = s.Find("f")) ? w->AsDouble() : 0;
				st.band = (w = s.Find("band")) ? w->AsString() : "FM";
				st.mod = (w = s.Find("mod")) ? w->AsString() : "wfm";
				st.name = (w = s.Find("name")) ? w->AsString() : "";
				st.desc = (w = s.Find("desc")) ? w->AsString() : "";
				st.cc = (w = s.Find("cc")) ? w->AsString() : "";
				if ((w = s.Find("sched")))
					for (size_t m = 0; m < w->arrayValue.size(); m++) {
						const JsonValue& e = w->arrayValue[m];
						if (e.arrayValue.size() < 6)
							continue;
						Slot sl;
						sl.from = e.arrayValue[0].AsInt();
						sl.to = e.arrayValue[1].AsInt();
						sl.days = e.arrayValue[2].AsString();
						sl.name = e.arrayValue[3].AsString();
						sl.desc = e.arrayValue[4].AsString();
						sl.cc = e.arrayValue[5].AsString();
						st.sched.push_back(sl);
					}
				r.stations.push_back(st);
			}
		out.push_back(r);
	}
	return true;
}

static bool
AllWeekdayDigits(const std::string& d)
{
	if (d.empty())
		return false;
	for (size_t i = 0; i < d.size(); i++)
		if (d[i] < '1' || d[i] > '7')
			return false;
	return true;
}

OnAir
StationOnAir(const Station& s, time_t now)
{
	OnAir o;
	if (s.sched.empty()) {
		o.on = true;
		o.name = s.name;
		o.desc = s.desc;
		o.cc = s.cc;
		return o;
	}
	struct tm t;
	gmtime_r(&now, &t);
	int m = t.tm_hour * 60 + t.tm_min;
	char wd = '1' + (t.tm_wday + 6) % 7;
	for (size_t i = 0; i < s.sched.size(); i++) {
		const Slot& e = s.sched[i];
		bool inT = e.from < e.to ? (m >= e.from && m < e.to) : (m >= e.from || m < e.to);
		bool inD = !AllWeekdayDigits(e.days) || e.days.find(wd) != std::string::npos;
		if (inT && inD) {
			char hm[48];
			snprintf(hm, sizeof(hm), " · %02d%02d-%02d%02d UTC", e.from / 60, e.from % 60,
				e.to / 60, e.to % 60);
			o.on = true;
			o.name = e.name;
			o.desc = e.desc + hm;
			o.cc = e.cc;
			return o;
		}
	}
	o.on = false;
	return o;
}

std::string
FormatFreq(double f)
{
	char b[32];
	if (f >= 30e6)
		snprintf(b, sizeof(b), "%.1f", f / 1e6);
	else
		snprintf(b, sizeof(b), "%d", (int)std::floor(f / 1e3 + 0.5));
	return b;
}

const char*
FreqUnit(const Station& s)
{
	return s.band == "FM" ? "MHz" : "kHz";
}

double
EdgeMargin(const std::string& mod)
{
	return mod == "wfm" ? 9e4 : 5e3;
}

bool
Fits(const Station& s, double cf, double sr)
{
	return cf > 0 && sr > 0 && std::fabs(s.f - cf) <= sr / 2 - EdgeMargin(s.mod);
}

const Profile*
ProfileFor(const Receiver& r, const Station& s)
{
	const Profile* best = NULL;
	for (size_t i = 0; i < r.profiles.size(); i++) {
		const Profile& p = r.profiles[i];
		if (Fits(s, p.cf, p.sr) && (best == NULL || std::fabs(s.f - p.cf) < std::fabs(s.f - best->cf)))
			best = &p;
	}
	return best;
}

std::string
Fold(const std::string& text)
{
	// Latin-1 Supplement and Latin Extended-A letters -> ASCII base letter
	static const char* l1 = "aaaaaaaceeeeiiiidnooooo/ouuuuyty"; // U+00E0..U+00FF
	std::string out;
	for (size_t i = 0; i < text.size(); i++) {
		unsigned char c = text[i];
		if (c < 0x80) {
			out += (char)tolower(c);
			continue;
		}
		unsigned cp = 0;
		int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
		cp = c & (0x3F >> extra);
		for (int k = 0; k < extra && i + 1 < text.size(); k++)
			cp = (cp << 6) | (text[++i] & 0x3F);
		if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)
			out += l1[cp - 0xC0];
		else if (cp >= 0xE0 && cp <= 0xFF && cp != 0xF7)
			out += l1[cp - 0xE0];
		else if (cp >= 0x100 && cp <= 0x17F) {
			static const char* ext = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
			out += ext[cp - 0x100];
		} else
			out += '?';
	}
	return out;
}
