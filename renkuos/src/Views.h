#ifndef WEBSDR_VIEWS_H
#define WEBSDR_VIEWS_H

#include <Font.h>
#include <ListItem.h>
#include <ListView.h>
#include <String.h>
#include <TextView.h>
#include <View.h>

#include <string>
#include <vector>

class BBitmap;

// Messages the views send to the window
enum {
	kMsgBand = 'band',        // "band": string
	kMsgPlayStop = 'plst',
	kMsgVolume = 'volu',      // "level": int32 0..12, "mute": bool
	kMsgTuneAt = 'tuat',      // "receiver", "station": int32
	kMsgListClick = 'lscl',   // "index": int32 row, "location": bool
	kMsgSearch = 'srch',      // search text changed
	kMsgSearchEnter = 'srEn',
};

// The page's colours and fonts (Geist and Doto, installed by the package;
// system fonts when they are missing)
namespace Theme {
extern const rgb_color kBg, kPanel, kInk, kMute, kLine, kAcc, kVfd;
BFont Geist(float size, int weight = 400);
BFont Doto(float size, int weight = 800);
// country flag (16 x 12 page pixels, alpha), NULL when unknown
const BBitmap* Flag(const std::string& cc);
// flags.bin in dir, or flags@2x.bin when the UI is scaled up
void LoadFlags(const std::string& dir);

// UI scale: screen pixels per page pixel. 1 at the system's default 12 pt
// font; 1.5 or 2 when the system font is set larger (RenkuOS's UI scale
// 150% / 200%) or, with the default font, on a Retina-density screen.
// InitScale() picks it once, at start; RWORLDSDR_SCALE=2 overrides it.
extern float gScale;
void InitScale();
// a length in page pixels, in screen pixels
inline float S(float x) { return x * gScale; }
// the screen pixel of an inclusive page coordinate's far edge: S(x + 1) - 1
inline float E(float x) { return S(x + 1) - 1; }
// a line width: whole screen pixels, at least 1
float T(float x);
}

// The glowing VFD: seven-segment frequency, ST/RDS/unit, SIG/L/R meters,
// station name, RDS or schedule line, status, and the play/band/volume controls.
class PanelView : public BView {
public:
	PanelView();
	~PanelView();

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
	void Changed();
	void Render();
	void LayoutParts(float w, float h);
	void DrawParts(BView* v, bool glow);
	void DrawSegments(BView* v, bool glow);

	std::string fDigits, fUnit, fStation, fText, fStatus, fBand;
	bool fRds, fPlaying, fFm, fMuted, fDirty;
	int fSignal, fLeft, fRight, fVolume;

	BBitmap* fLayer;     // background and unlit parts
	BBitmap* fMask;      // glowing parts, white on black
	BBitmap* fOut;       // composed
	std::vector<uint32> fBg;
	int fW, fH;
	// layout
	BPoint fSeg, fMeters, fText0;
	float fUnitX, fTextW, fBandW;
	BRect fPlay, fBands[3], fMute, fBars;
};

// The tuning dial: station labels on top, the waterfall, and the frequency
// scale with the orange pointer. Clicking a label tunes to it.
class WaterfallView : public BView {
public:
	WaterfallView();
	~WaterfallView();

	void AddRow(const float* db, size_t count, double cf, double sr);
	void Clear();
	// rows are on screen and their window holds f
	bool Shows(double f) const { return fRows > 0 && fSr > 0 && f > fCf - fSr / 2 && f < fCf + fSr / 2; }
	// expected window while no spectrum has arrived
	void SetRange(double cf, double sr, bool fm);
	void SetMessage(const char* text);
	// labels of one receiver: frequency (Hz, <0 = hide), name; current = tuned station or -1
	void SetLabels(int receiver, const std::vector<double>& freqs, const std::vector<std::string>& names,
		int current, double bandwidth);

	void Draw(BRect update);
	void MouseDown(BPoint where);

private:
	double Lo();
	double Hi();

	BBitmap* fBitmap;      // the waterfall at screen resolution
	int fBW, fBH, fRowH;   // its size; screen rows per spectrum line
	int fRows;
	float fFloor;
	double fCf, fSr, fNomCf, fNomSr, fBw;
	bool fFm;
	std::string fMessage;
	int fReceiver;
	std::vector<double> fFreqs;
	std::vector<std::string> fNames;
	struct Hit { float a, b; int station; };
	std::vector<Hit> fHits;
	int fCurrent;
};

// The search box: icon, text, inline completion, station count
class SearchText : public BTextView {
public:
	SearchText();
	void Draw(BRect update);
	void KeyDown(const char* bytes, int32 count);
	void MakeFocus(bool focus = true);
	void InsertText(const char* text, int32 length, int32 offset, const text_run_array* runs);
	void DeleteText(int32 from, int32 to);

	std::string suggestion;
};

class SearchView : public BView {
public:
	SearchView();
	const char* Text();
	void SetText(const char* text);
	void SetCount(const std::string& count);
	void SetSuggestion(const std::string& full);
	void MakeFocus(bool focus = true);

	void Draw(BRect update);
	void FrameResized(float w, float h);
	void MouseDown(BPoint where);

private:
	SearchText* fText;
	std::string fCount;
};

// One row of the station table (an empty table shows one row with a message)
class StationItem : public BListItem {
public:
	StationItem(int receiver, int station, const std::string& freq, const char* unit,
		const std::string& name, const std::string& nameCc, const std::string& desc,
		const std::string& where, const std::string& whereCc, const std::string& match,
		bool filtered, bool playing);
	explicit StationItem(const std::string& message);

	void DrawItem(BView* owner, BRect frame, bool complete);
	void Update(BView* owner, const BFont* font);

	int receiver, station;
	std::string freq, unit, name, nameCc, desc, where, whereCc, match, message;
	bool filtered, playing;
};

class StationListView : public BListView {
public:
	StationListView();
	void Draw(BRect update);
	void MouseDown(BPoint where);
	void MouseUp(BPoint where);
	void MouseMoved(BPoint where, uint32 transit, const BMessage* drag);
	void KeyDown(const char* bytes, int32 count);
	void MessageReceived(BMessage* message);
	using BListView::ScrollTo;
	void ScrollTo(BPoint where);
	void FrameResized(float w, float h);

	int32 Hover() const { return fHover; }
	// column starts, as the page's table lays them out
	static float NameX(float) { return Theme::S(105); }
	static float DescX(float width) { return width * 0.457f; }
	static float WhereX(float width) { return width * 0.732f; }

private:
	float MaxScroll();
	BRect Thumb();
	void ScrollClamped(float y);

	int32 fHover;
	bool fDragging;
	float fDragOffset;
};

#endif
