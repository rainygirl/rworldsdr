#ifndef WEBSDR_VIEWS_H
#define WEBSDR_VIEWS_H

#include <ListItem.h>
#include <ListView.h>
#include <String.h>
#include <View.h>

#include <string>
#include <vector>

class BBitmap;

// Messages the views send to the window
enum {
	kMsgBand = 'band',        // "band": string
	kMsgPlayStop = 'plst',
	kMsgVolume = 'volu',      // "level": int32 0..12, "mute": bool
	kMsgTuneAt = 'tuat',      // "station": int32 (index in the current receiver)
	kMsgListClick = 'lscl',   // "index": int32 row, "location": bool
};

// The glowing radio display: band, seven-segment frequency, station, RDS or
// schedule line, status, SIG/L/R meters, and the band/play/volume controls.
class PanelView : public BView {
public:
	PanelView();

	void SetFrequency(const std::string& digits, const char* unit);
	void SetStation(const std::string& name);
	void SetText(const std::string& text, bool rds);
	void SetStatus(const std::string& status);
	void SetBand(const std::string& band);
	void SetPlaying(bool playing, bool fm);
	void SetSignal(int bars);
	void SetLevels(int left, int right);
	void SetVolume(int level, bool muted);

	void Draw(BRect update);
	void MouseDown(BPoint where);
	void FrameResized(float w, float h);

private:
	void DrawDigits(BPoint origin, float scale);
	void DrawMeter(BPoint origin, const char* label, int lit, rgb_color on);
	BRect BandRect(int i);
	BRect PlayRect();
	BRect MuteRect();
	BRect VolumeRect();

	std::string fDigits, fUnit, fStation, fText, fStatus, fBand;
	bool fRds, fPlaying, fFm, fMuted;
	int fSignal, fLeft, fRight, fVolume;
};

// Scrolling waterfall of the receiver's window with the station names of the
// current receiver underneath; clicking a name tunes to it.
class WaterfallView : public BView {
public:
	WaterfallView();
	~WaterfallView();

	void AddRow(const float* db, size_t count, double cf, double sr);
	void Clear();
	// labels: frequencies (Hz) and names of the current receiver's stations
	void SetLabels(const std::vector<double>& freqs, const std::vector<std::string>& names, int current);

	void Draw(BRect update);
	void MouseDown(BPoint where);

private:
	float XOf(double f);

	BBitmap* fBitmap;
	int fRows;
	float fFloor;
	double fCf, fSr;
	std::vector<double> fFreqs;
	std::vector<std::string> fNames;
	std::vector<BRect> fHit;
	int fCurrent;
};

// One row of the station table
class StationItem : public BListItem {
public:
	StationItem(int receiver, int station, const std::string& freq, const char* unit,
		const std::string& name, const std::string& desc, const std::string& where,
		bool filtered, bool playing);

	void DrawItem(BView* owner, BRect frame, bool complete);
	void Update(BView* owner, const BFont* font);

	int receiver, station;
	std::string freq, unit, name, desc, where;
	bool filtered, playing;
};

class StationListView : public BListView {
public:
	StationListView();
	void MouseDown(BPoint where);
	void KeyDown(const char* bytes, int32 count);
	static float LocationWidth(float total);
};

#endif
