#include "Views.h"

#include <Bitmap.h>
#include <Font.h>
#include <Message.h>
#include <Window.h>

#include <cmath>
#include <cstring>
#include <algorithm>

namespace {

const rgb_color kPanelBg = { 14, 18, 16, 255 };
const rgb_color kGlow = { 120, 255, 214, 255 };      // lit segments, teal VFD
const rgb_color kGlowDim = { 26, 46, 40, 255 };      // unlit segments
const rgb_color kAmber = { 255, 182, 72, 255 };
const rgb_color kAmberDim = { 150, 110, 50, 255 };
const rgb_color kGray = { 120, 140, 132, 255 };
const rgb_color kRed = { 255, 90, 70, 255 };

rgb_color
Alpha(rgb_color c, uint8 a)
{
	c.alpha = a;
	return c;
}

// text with a soft glow: the same string drawn faintly around itself
void
GlowString(BView* v, const char* s, BPoint at, rgb_color c)
{
	v->SetDrawingMode(B_OP_ALPHA);
	v->SetHighColor(Alpha(c, 40));
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				v->DrawString(s, at + BPoint(dx, dy));
	v->SetHighColor(c);
	v->DrawString(s, at);
	v->SetDrawingMode(B_OP_COPY);
}

// seven-segment geometry from the web page (digit cell 28 x 54, pitch 40)
const float kSeg[7][4] = {
	{ 5, 0, 18, 5 }, { 23, 5, 5, 19 }, { 23, 30, 5, 19 }, { 5, 49, 18, 5 },
	{ 0, 30, 5, 19 }, { 0, 5, 5, 19 }, { 5, 24.5, 18, 5 } };
const char* kDigitSegs[] = { "abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc",
	"abcdefg", "abcdfg" };

} // namespace

// #pragma mark - PanelView

PanelView::PanelView()
	:
	BView("panel", B_WILL_DRAW | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE),
	fDigits("---.-"), fUnit("MHz"), fStation("FM RADIO"), fBand("FM"),
	fRds(false), fPlaying(false), fFm(false), fMuted(false),
	fSignal(0), fLeft(0), fRight(0), fVolume(8)
{
	SetViewColor(B_TRANSPARENT_COLOR);
	SetExplicitMinSize(BSize(520, 150));
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, 150));
}

void PanelView::SetFrequency(const std::string& d, const char* u) { fDigits = d; fUnit = u; Invalidate(); }
void PanelView::SetStation(const std::string& n) { fStation = n; Invalidate(); }
void PanelView::SetText(const std::string& t, bool rds) { fText = t; fRds = rds; Invalidate(); }
void PanelView::SetStatus(const std::string& s) { fStatus = s; Invalidate(); }
void PanelView::SetBand(const std::string& b) { fBand = b; Invalidate(); }
void PanelView::SetPlaying(bool p, bool fm) { fPlaying = p; fFm = fm; if (!p) fRds = false; Invalidate(); }
void PanelView::SetVolume(int l, bool m) { fVolume = l; fMuted = m; Invalidate(); }

void
PanelView::SetSignal(int b)
{
	if (b != fSignal) { fSignal = b; Invalidate(); }
}

void
PanelView::SetLevels(int l, int r)
{
	if (l != fLeft || r != fRight) { fLeft = l; fRight = r; Invalidate(); }
}

void
PanelView::FrameResized(float, float)
{
	Invalidate();
}

BRect PanelView::BandRect(int i) { return BRect(14 + i * 44, 118, 14 + i * 44 + 40, 140); }
BRect PanelView::PlayRect() { return BRect(160, 116, 190, 142); }
BRect PanelView::MuteRect() { float r = Bounds().right; return BRect(r - 218, 118, r - 196, 140); }
BRect PanelView::VolumeRect() { float r = Bounds().right; return BRect(r - 190, 114, r - 14, 142); }

void
PanelView::DrawDigits(BPoint o, float k)
{
	// up to 5 digits; '.' lights the point after the digit before it
	std::vector<char> ds;
	std::vector<bool> dp;
	for (size_t i = 0; i < fDigits.size(); i++) {
		if (fDigits[i] == '.') { if (!dp.empty()) dp.back() = true; }
		else { ds.push_back(fDigits[i]); dp.push_back(false); }
	}
	while (ds.size() < 5) { ds.insert(ds.begin(), ' '); dp.insert(dp.begin(), false); }
	SetDrawingMode(B_OP_ALPHA);
	for (int d = 0; d < 5; d++) {
		const char* lit = ds[d] >= '0' && ds[d] <= '9' ? kDigitSegs[ds[d] - '0'] : ds[d] == '-' ? "g" : "";
		float x0 = o.x + d * 40 * k;
		for (int s = 0; s < 7; s++) {
			bool on = strchr(lit, 'a' + s) != NULL;
			// slight italic: shift by height
			float skew = (54 - kSeg[s][1] - kSeg[s][3] / 2) * 0.1f * k;
			BRect r(x0 + kSeg[s][0] * k + skew, o.y + kSeg[s][1] * k,
				x0 + (kSeg[s][0] + kSeg[s][2]) * k + skew, o.y + (kSeg[s][1] + kSeg[s][3]) * k);
			if (on) {
				SetHighColor(Alpha(kGlow, 50));
				FillRoundRect(r.InsetByCopy(-2, -2), 3, 3);
			}
			SetHighColor(on ? kGlow : kGlowDim);
			FillRoundRect(r, 1.5f * k, 1.5f * k);
		}
		BRect p(x0 + 30 * k, o.y + 48 * k, x0 + 35 * k, o.y + 54 * k);
		SetHighColor(dp[d] ? kGlow : kGlowDim);
		FillRect(p);
	}
	SetDrawingMode(B_OP_COPY);
}

void
PanelView::DrawMeter(BPoint o, const char* label, int lit, rgb_color on)
{
	BFont f(be_plain_font);
	f.SetSize(9);
	SetFont(&f);
	SetHighColor(kGray);
	DrawString(label, BPoint(o.x, o.y + 8));
	for (int i = 0; i < 12; i++) {
		BRect r(o.x + 26 + i * 9, o.y, o.x + 26 + i * 9 + 6, o.y + 8);
		rgb_color c = i >= 10 && on.red < 200 ? kRed : on;
		SetHighColor(i < lit ? c : kGlowDim);
		FillRect(r);
	}
}

void
PanelView::Draw(BRect)
{
	BRect b = Bounds();
	SetHighColor(kPanelBg);
	FillRect(b);
	SetHighColor(40, 52, 48);
	StrokeLine(BPoint(b.left, b.bottom), BPoint(b.right, b.bottom));

	// band label and frequency
	BFont f(be_bold_font);
	f.SetSize(11);
	SetFont(&f);
	GlowString(this, fBand.c_str(), BPoint(14, 24), kAmber);
	DrawDigits(BPoint(42, 12), 0.92f);
	f.SetSize(14);
	SetFont(&f);
	GlowString(this, fUnit.c_str(), BPoint(232, 60), kGlow);

	// station, RDS / schedule line, status
	float tx = 290, tw = b.right - tx - 170;
	f.SetSize(22);
	SetFont(&f);
	BString name(fStation.c_str());
	f.TruncateString(&name, B_TRUNCATE_END, tw);
	GlowString(this, name.String(), BPoint(tx, 34), kAmber);
	BFont p(be_plain_font);
	p.SetSize(12);
	SetFont(&p);
	BString t(fText.c_str());
	p.TruncateString(&t, B_TRUNCATE_END, tw);
	SetHighColor(kGlow);
	DrawString(t.String(), BPoint(tx, 56));
	p.SetSize(10.5f);
	SetFont(&p);
	BString st(fStatus.c_str());
	p.TruncateString(&st, B_TRUNCATE_END, b.Width() - tx - 14);
	SetHighColor(kGray);
	DrawString(st.String(), BPoint(tx, 98));

	// indicators and meters
	f.SetSize(9);
	SetFont(&f);
	SetHighColor(fPlaying && fFm ? kAmber : kGlowDim);
	DrawString("ST", BPoint(b.right - 154, 18));
	SetHighColor(fRds ? kAmber : kGlowDim);
	DrawString("RDS", BPoint(b.right - 134, 18));
	DrawMeter(BPoint(b.right - 154, 28), "SIG", fSignal, kGlow);
	DrawMeter(BPoint(b.right - 154, 44), "L", fLeft, kGlow);
	DrawMeter(BPoint(b.right - 154, 60), "R", fRight, kGlow);

	// controls: FM AM SW | play/stop ...... speaker + volume bars
	const char* bands[] = { "FM", "AM", "SW" };
	f.SetSize(11);
	SetFont(&f);
	for (int i = 0; i < 3; i++) {
		BRect r = BandRect(i);
		bool on = fBand == bands[i];
		SetHighColor(on ? kAmber : kGlowDim);
		StrokeRect(r);
		if (on) {
			SetDrawingMode(B_OP_ALPHA);
			SetHighColor(Alpha(kAmber, 40));
			FillRect(r.InsetByCopy(1, 1));
			SetDrawingMode(B_OP_COPY);
		}
		SetHighColor(on ? kAmber : kAmberDim);
		DrawString(bands[i], BPoint(r.left + (r.Width() - f.StringWidth(bands[i])) / 2, r.bottom - 6));
	}
	BRect pr = PlayRect();
	SetHighColor(kGlow);
	if (fPlaying)
		FillRect(pr.InsetByCopy(8, 6));
	else {
		BPoint tri[3] = { BPoint(pr.left + 9, pr.top + 5), BPoint(pr.right - 7, pr.top + 13),
			BPoint(pr.left + 9, pr.bottom - 5) };
		FillPolygon(tri, 3);
	}
	BRect m = MuteRect();
	BPoint spk[6] = { BPoint(m.left, m.top + 8), BPoint(m.left + 5, m.top + 8), BPoint(m.left + 11, m.top + 2),
		BPoint(m.left + 11, m.bottom - 2), BPoint(m.left + 5, m.bottom - 8), BPoint(m.left, m.bottom - 8) };
	SetHighColor(kGlow);
	FillPolygon(spk, 6);
	if (fMuted || fVolume == 0) {
		SetHighColor(kRed);
		StrokeLine(BPoint(m.left + 14, m.top + 6), BPoint(m.right, m.bottom - 6));
		StrokeLine(BPoint(m.left + 14, m.bottom - 6), BPoint(m.right, m.top + 6));
	} else {
		StrokeArc(BPoint(m.left + 11, (m.top + m.bottom) / 2), 5, 6, -50, 100);
		StrokeArc(BPoint(m.left + 11, (m.top + m.bottom) / 2), 9, 10, -50, 100);
	}
	BRect v = VolumeRect();
	float w = v.Width() / 12;
	for (int i = 0; i < 12; i++) {
		float h = 8 + i * 1.5f;
		BRect r(v.left + i * w + 2, v.bottom - h, v.left + (i + 1) * w - 2, v.bottom);
		SetHighColor(!fMuted && i < fVolume ? kAmber : kGlowDim);
		FillRect(r);
	}
}

void
PanelView::MouseDown(BPoint where)
{
	const char* bands[] = { "FM", "AM", "SW" };
	for (int i = 0; i < 3; i++)
		if (BandRect(i).InsetByCopy(-2, -2).Contains(where)) {
			BMessage msg(kMsgBand);
			msg.AddString("band", bands[i]);
			Window()->PostMessage(&msg);
			return;
		}
	if (PlayRect().InsetByCopy(-3, -3).Contains(where)) {
		Window()->PostMessage(kMsgPlayStop);
		return;
	}
	if (MuteRect().InsetByCopy(-3, -3).Contains(where)) {
		BMessage msg(kMsgVolume);
		msg.AddInt32("level", fVolume);
		msg.AddBool("mute", !fMuted);
		Window()->PostMessage(&msg);
		return;
	}
	BRect v = VolumeRect();
	if (v.InsetByCopy(0, -4).Contains(where)) {
		// nearest bar by x, so the gaps are clickable too; the lit top bar again lowers by one
		int n = (int)std::ceil((where.x - v.left) / v.Width() * 12);
		n = std::max(1, std::min(12, n));
		BMessage msg(kMsgVolume);
		msg.AddInt32("level", n == fVolume && !fMuted ? n - 1 : n);
		msg.AddBool("mute", false);
		Window()->PostMessage(&msg);
	}
}

// #pragma mark - WaterfallView

namespace {

const int kWfWidth = 1024, kWfHeight = 70, kLabelHeight = 18;

uint32 gLut[256];

void
InitLut()
{
	static bool done = false;
	if (done) return;
	static const int pal[9][3] = { { 0, 0, 20 }, { 20, 20, 110 }, { 30, 90, 200 }, { 40, 190, 220 },
		{ 120, 230, 120 }, { 250, 230, 60 }, { 255, 120, 20 }, { 255, 40, 20 }, { 255, 255, 255 } };
	for (int i = 0; i < 256; i++) {
		float x = i / 255.0f * 8;
		int k = std::min(7, (int)x);
		float t = x - k;
		int c[3];
		for (int j = 0; j < 3; j++) c[j] = (int)(pal[k][j] + (pal[k + 1][j] - pal[k][j]) * t);
		gLut[i] = 0xff000000 | (c[0] << 16) | (c[1] << 8) | c[2]; // B_RGB32: BGRA in memory
	}
	done = true;
}

} // namespace

WaterfallView::WaterfallView()
	:
	BView("waterfall", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE),
	fRows(0), fFloor(-90), fCf(0), fSr(0), fCurrent(-1)
{
	InitLut();
	SetViewColor(B_TRANSPARENT_COLOR);
	fBitmap = new BBitmap(BRect(0, 0, kWfWidth - 1, kWfHeight - 1), B_RGB32);
	Clear();
	SetExplicitMinSize(BSize(200, kWfHeight + kLabelHeight));
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, kWfHeight + kLabelHeight));
}

WaterfallView::~WaterfallView()
{
	delete fBitmap;
}

void
WaterfallView::Clear()
{
	uint32* p = (uint32*)fBitmap->Bits();
	for (int i = 0; i < kWfWidth * kWfHeight; i++) p[i] = 0xff000014;
	fRows = 0;
	fCf = fSr = 0;
	Invalidate();
}

void
WaterfallView::AddRow(const float* f, size_t n, double cf, double sr)
{
	if (n == 0) return;
	if (cf != fCf || sr != fSr) {
		bool had = fSr > 0;
		fCf = cf;
		fSr = sr;
		if (had) { // new window: start over
			uint32* p = (uint32*)fBitmap->Bits();
			for (int i = 0; i < kWfWidth * kWfHeight; i++) p[i] = 0xff000014;
			fRows = 0;
		}
	}
	std::vector<float> col(kWfWidth);
	for (int x = 0; x < kWfWidth; x++) {
		size_t i0 = (size_t)((double)x / kWfWidth * n);
		size_t i1 = std::max(i0 + 1, (size_t)((double)(x + 1) / kWfWidth * n));
		float m = -200;
		for (size_t i = i0; i < i1 && i < n; i++) m = std::max(m, f[i]);
		col[x] = m;
	}
	std::vector<float> srt(col);
	std::nth_element(srt.begin(), srt.begin() + kWfWidth / 5, srt.end());
	float lo = srt[kWfWidth / 5];
	fFloor = fRows ? fFloor * 0.95f + lo * 0.05f : lo;
	fRows++;
	uint32* p = (uint32*)fBitmap->Bits();
	int bpr = fBitmap->BytesPerRow() / 4;
	memmove(p + bpr, p, (size_t)bpr * 4 * (kWfHeight - 1));
	for (int x = 0; x < kWfWidth; x++) {
		int v = (int)std::floor((col[x] - fFloor + 3) / 50 * 255 + 0.5f);
		p[x] = gLut[std::max(0, std::min(255, v))];
	}
	Invalidate();
}

void
WaterfallView::SetLabels(const std::vector<double>& freqs, const std::vector<std::string>& names, int current)
{
	fFreqs = freqs;
	fNames = names;
	fCurrent = current;
	Invalidate();
}

float
WaterfallView::XOf(double f)
{
	return (float)((f - (fCf - fSr / 2)) / fSr * Bounds().Width());
}

void
WaterfallView::Draw(BRect)
{
	BRect b = Bounds();
	BRect wf(b.left, b.top, b.right, b.top + kWfHeight - 1);
	DrawBitmap(fBitmap, fBitmap->Bounds(), wf, B_FILTER_BITMAP_BILINEAR);
	BRect lab(b.left, wf.bottom + 1, b.right, b.bottom);
	SetHighColor(10, 13, 12);
	FillRect(lab);
	fHit.clear();
	if (fSr <= 0) return;
	BFont f(be_plain_font);
	f.SetSize(10);
	SetFont(&f);
	float lastRight = -1e9;
	for (size_t i = 0; i < fFreqs.size(); i++) {
		float x = XOf(fFreqs[i]);
		if (x < 0 || x > b.right) { fHit.push_back(BRect()); continue; }
		bool cur = (int)i == fCurrent;
		SetHighColor(cur ? kAmber : kGray);
		StrokeLine(BPoint(x, wf.bottom - 4), BPoint(x, wf.bottom));
		float w = f.StringWidth(fNames[i].c_str());
		float left = std::max(0.0f, std::min(b.right - w, x - w / 2));
		if (left < lastRight + 4 && !cur) { fHit.push_back(BRect()); continue; } // no room
		DrawString(fNames[i].c_str(), BPoint(left, lab.bottom - 4));
		fHit.push_back(BRect(left - 2, lab.top, left + w + 2, lab.bottom));
		lastRight = left + w;
	}
}

void
WaterfallView::MouseDown(BPoint where)
{
	int best = -1;
	float bd = 1e9;
	for (size_t i = 0; i < fHit.size(); i++) {
		if (fHit[i].IsValid() && fHit[i].Contains(where)) { best = i; break; }
		// on the waterfall itself: nearest station within 12 px
		if (where.y < kWfHeight && fSr > 0) {
			float d = std::fabs(XOf(fFreqs[i]) - where.x);
			if (d < 12 && d < bd) { bd = d; best = i; }
		}
	}
	if (best < 0) return;
	BMessage msg(kMsgTuneAt);
	msg.AddInt32("station", best);
	Window()->PostMessage(&msg);
}

// #pragma mark - station table

StationItem::StationItem(int r, int s, const std::string& fq, const char* u, const std::string& n,
	const std::string& d, const std::string& w, bool f, bool p)
	: receiver(r), station(s), freq(fq), unit(u), name(n), desc(d), where(w), filtered(f), playing(p)
{
}

void
StationItem::Update(BView* owner, const BFont* font)
{
	BListItem::Update(owner, font);
	SetHeight(22);
}

float
StationListView::LocationWidth(float total)
{
	return std::min(220.0f, total * 0.3f);
}

void
StationItem::DrawItem(BView* v, BRect r, bool)
{
	rgb_color bg = ui_color(B_LIST_BACKGROUND_COLOR);
	if (IsSelected() || playing) bg = ui_color(B_LIST_SELECTED_BACKGROUND_COLOR);
	v->SetHighColor(bg);
	v->FillRect(r);
	v->SetLowColor(bg);
	rgb_color text = ui_color(IsSelected() || playing ? B_LIST_SELECTED_ITEM_TEXT_COLOR : B_LIST_ITEM_TEXT_COLOR);
	rgb_color dim = tint_color(text, text.red + text.green + text.blue > 384 ? B_DARKEN_2_TINT : B_LIGHTEN_1_TINT);
	float base = r.bottom - 6;
	BFont f(be_bold_font);
	f.SetSize(12);
	v->SetFont(&f);
	v->SetHighColor(text);
	float fw = f.StringWidth(freq.c_str());
	v->DrawString(freq.c_str(), BPoint(r.left + 58 - fw, base));
	BFont s(be_plain_font);
	s.SetSize(9);
	v->SetFont(&s);
	v->SetHighColor(dim);
	v->DrawString(unit.c_str(), BPoint(r.left + 61, base));

	float lw = StationListView::LocationWidth(r.Width());
	float x = r.left + 90, room = r.right - lw - 10 - x;
	f.SetSize(12);
	v->SetFont(&f);
	v->SetHighColor(text);
	BString n(name.c_str());
	f.TruncateString(&n, B_TRUNCATE_END, room * 0.55f);
	v->DrawString(n.String(), BPoint(x, base));
	float nw = f.StringWidth(n.String()) + 12;
	BFont p(be_plain_font);
	p.SetSize(11);
	v->SetFont(&p);
	v->SetHighColor(dim);
	BString d(desc.c_str());
	p.TruncateString(&d, B_TRUNCATE_END, std::max(0.0f, room - nw));
	v->DrawString(d.String(), BPoint(x + nw, base));

	BString w(where.c_str());
	p.TruncateString(&w, B_TRUNCATE_END, lw - 8);
	BRect loc(r.right - lw, r.top + 2, r.right - 4, r.bottom - 2);
	if (filtered) {
		v->SetHighColor(255, 182, 72);
		v->StrokeRoundRect(loc, 3, 3);
	}
	v->SetHighColor(filtered ? make_color(200, 120, 20) : text);
	v->DrawString(w.String(), BPoint(loc.left + 4, base));
}

StationListView::StationListView()
	: BListView("stations", B_SINGLE_SELECTION_LIST, B_WILL_DRAW | B_NAVIGABLE | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE)
{
}

void
StationListView::MouseDown(BPoint where)
{
	int32 i = IndexOf(where);
	BListView::MouseDown(where);
	if (i < 0) return;
	BMessage msg(kMsgListClick);
	msg.AddInt32("index", i);
	msg.AddBool("location", where.x > Bounds().right - LocationWidth(Bounds().Width()));
	Window()->PostMessage(&msg);
}

void
StationListView::KeyDown(const char* bytes, int32 count)
{
	if (bytes[0] == B_ENTER || bytes[0] == B_SPACE) {
		if (CurrentSelection() >= 0) {
			BMessage msg(kMsgListClick);
			msg.AddInt32("index", CurrentSelection());
			msg.AddBool("location", false);
			Window()->PostMessage(&msg);
		}
		return;
	}
	BListView::KeyDown(bytes, count);
}
