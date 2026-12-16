#include "Views.h"

#include <Bitmap.h>
#include <Font.h>
#include <Message.h>
#include <UnicodeChar.h>
#include <Window.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "Stations.h"

// #pragma mark - Theme

namespace Theme {

const rgb_color kBg = { 20, 21, 23, 255 };        // --bg     #141517
const rgb_color kPanel = { 29, 31, 34, 255 };     // --panel  #1d1f22
const rgb_color kInk = { 236, 236, 238, 255 };    // --ink    #ececee
const rgb_color kMute = { 154, 158, 166, 255 };   // --mute   #9a9ea6
const rgb_color kLine = { 51, 54, 59, 255 };      // --line   #33363b
const rgb_color kAcc = { 255, 79, 0, 255 };       // --acc    #ff4f00
const rgb_color kVfd = { 111, 245, 224, 255 };    // --v      #6ff5e0

BFont
Geist(float size, int weight)
{
	BFont f(weight >= 600 ? be_bold_font : be_plain_font);
	f.SetFamilyAndStyle("Geist", weight >= 700 ? "Bold" : weight >= 500 ? "Medium" : "Regular");
	f.SetSize(size);
	return f;
}

BFont
Doto(float size, int weight)
{
	BFont f(be_fixed_font);
	if (f.SetFamilyAndStyle("Doto", weight >= 700 ? "ExtraBold" : "SemiBold") != B_OK)
		f.SetFace(B_BOLD_FACE);
	f.SetSize(size);
	return f;
}

static std::map<std::string, BBitmap*> sFlags;

void
LoadFlags(const std::string& path)
{
	// flags.bin (tools/make-flags.py): "FLG1", w, h, n (uint16 LE), n x (code[2], w*h BGRA)
	FILE* f = fopen(path.c_str(), "rb");
	if (f == NULL)
		return;
	unsigned char h[10];
	if (fread(h, 1, 10, f) == 10 && memcmp(h, "FLG1", 4) == 0) {
		int w = h[4] | h[5] << 8, ht = h[6] | h[7] << 8, n = h[8] | h[9] << 8;
		std::vector<unsigned char> px((size_t)w * ht * 4);
		for (int i = 0; i < n; i++) {
			char cc[3] = { 0, 0, 0 };
			if (fread(cc, 1, 2, f) != 2 || fread(&px[0], 1, px.size(), f) != px.size())
				break;
			BBitmap* b = new BBitmap(BRect(0, 0, w - 1, ht - 1), B_RGBA32);
			for (int y = 0; y < ht; y++)
				memcpy((uint8*)b->Bits() + y * b->BytesPerRow(), &px[(size_t)y * w * 4], w * 4);
			sFlags[cc] = b;
		}
	}
	fclose(f);
}

const BBitmap*
Flag(const std::string& cc)
{
	std::map<std::string, BBitmap*>::iterator it = sFlags.find(cc);
	return it == sFlags.end() ? NULL : it->second;
}

} // namespace Theme

using namespace Theme;

namespace {

rgb_color
Alpha(rgb_color c, float a)
{
	c.alpha = (uint8)(a * 255 + 0.5f);
	return c;
}

rgb_color
Mix(rgb_color a, rgb_color b, float t)
{
	rgb_color c = { (uint8)(a.red + (b.red - a.red) * t), (uint8)(a.green + (b.green - a.green) * t),
		(uint8)(a.blue + (b.blue - a.blue) * t), 255 };
	return c;
}

rgb_color
Gray(float v)
{
	uint8 g = (uint8)(std::max(0.0f, std::min(1.0f, v)) * 255 + 0.5f);
	return make_color(g, g, g);
}

// baseline of a line box (CSS line-height) whose top is at top
float
Baseline(const BFont& f, float top, float lineHeight)
{
	font_height fh;
	f.GetHeight(&fh);
	return std::floor(top + (lineHeight - fh.ascent - fh.descent) / 2 + fh.ascent + 0.5f);
}

// letter-spaced text (CSS letter-spacing)
float
SpacedWidth(const BFont& f, const char* s, float spacing)
{
	return f.StringWidth(s) + spacing * BString(s).CountChars();
}

void
DrawSpaced(BView* v, const char* s, BPoint at, float spacing)
{
	escapement_delta d = { spacing, spacing };
	v->DrawString(s, at, &d);
}

std::string
Upper(const std::string& s)
{
	std::string out;
	const char* p = s.c_str();
	while (*p) {
		uint32 c = BUnicodeChar::FromUTF8(&p);
		char buf[8];
		char* q = buf;
		BUnicodeChar::ToUTF8(BUnicodeChar::ToUpper(c), &q);
		out.append(buf, q - buf);
	}
	return out;
}

// three box passes ~ a gaussian; r = box radius
void
Blur(std::vector<float>& a, int w, int h, int r)
{
	if (r < 1) return;
	std::vector<float> t(std::max(w, h));
	float k = 1.0f / (2 * r + 1);
	for (int pass = 0; pass < 3; pass++) {
		for (int y = 0; y < h; y++) {
			float* row = &a[(size_t)y * w];
			float s = 0;
			for (int i = -r; i <= r; i++) s += row[std::max(0, std::min(w - 1, i))];
			for (int x = 0; x < w; x++) {
				t[x] = s * k;
				s += row[std::min(w - 1, x + r + 1)] - row[std::max(0, x - r)];
			}
			memcpy(row, &t[0], w * sizeof(float));
		}
		for (int x = 0; x < w; x++) {
			float s = 0;
			for (int i = -r; i <= r; i++) s += a[(size_t)std::max(0, std::min(h - 1, i)) * w + x];
			for (int y = 0; y < h; y++) {
				t[y] = s * k;
				s += a[(size_t)std::min(h - 1, y + r + 1) * w + x] - a[(size_t)std::max(0, y - r) * w + x];
			}
			for (int y = 0; y < h; y++) a[(size_t)y * w + x] = t[y];
		}
	}
}

// seven-segment geometry from the web page (viewBox 208 x 54, digit pitch 40)
const float kSeg[7][4] = {
	{ 5, 0, 18, 5 }, { 23, 5, 5, 19 }, { 23, 30, 5, 19 }, { 5, 49, 18, 5 },
	{ 0, 30, 5, 19 }, { 0, 5, 5, 19 }, { 5, 24.5f, 18, 5 } };
const char* kDigitSegs[] = { "abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc",
	"abcdefg", "abcdfg" };
const float kSegH = 60, kSegK = 60.0f / 54, kSegW = 208 * 60.0f / 54;
const rgb_color kBtnLine = { 42, 58, 57, 255 };   // #2a3a39
const rgb_color kBtnBg = { 8, 17, 16, 255 };      // #081110
const rgb_color kBtnOn = { 13, 27, 26, 255 };     // #0d1b1a
const float kOff = 0.07f;                         // unlit: rgba(111,245,224,.07)

} // namespace

// #pragma mark - PanelView

PanelView::PanelView()
	:
	BView("panel", B_WILL_DRAW | B_FRAME_EVENTS),
	fDigits("---.-"), fUnit("MHz"), fStation("FM RADIO"), fText("SELECT A STATION"),
	fStatus("Not connected"), fBand("FM"),
	fRds(false), fPlaying(false), fFm(false), fMuted(false), fDirty(true),
	fSignal(0), fLeft(0), fRight(0), fVolume(8),
	fLayer(NULL), fMask(NULL), fOut(NULL), fW(0), fH(0)
{
	SetViewColor(B_TRANSPARENT_COLOR);
	SetExplicitMinSize(BSize(640, 137));
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, 137));
}

PanelView::~PanelView()
{
	delete fLayer;
	delete fMask;
	delete fOut;
}

void PanelView::Changed() { fDirty = true; Invalidate(); }
void PanelView::SetFrequency(const std::string& d, const char* u) { fDigits = d; fUnit = u; Changed(); }
void PanelView::SetStation(const std::string& n) { fStation = n; Changed(); }
void PanelView::SetStatus(const std::string& s) { if (s != fStatus) { fStatus = s; Changed(); } }
void PanelView::SetBand(const std::string& b) { fBand = b; Changed(); }
void PanelView::SetVolume(int l, bool m) { fVolume = l; fMuted = m; Changed(); }

void
PanelView::SetText(const std::string& t, bool rds)
{
	// RDS stays lit once a programme service name was seen, as on the page
	if (t != fText || (rds && !fRds)) { fText = t; fRds = fRds || rds; Changed(); }
}

void
PanelView::SetPlaying(bool p, bool fm)
{
	fPlaying = p;
	fFm = fm;
	fRds = false;
	Changed();
}

void
PanelView::SetSignal(int b)
{
	if (b != fSignal) { fSignal = b; Changed(); }
}

void
PanelView::SetLevels(int l, int r)
{
	if (l != fLeft || r != fRight) { fLeft = l; fRight = r; Changed(); }
}

void
PanelView::FrameResized(float, float)
{
	Changed();
}

void
PanelView::LayoutParts(float w, float h)
{
	// .vfd: 1px border, padding 16px 20px, grid auto | 1fr | auto, gap 22px, centred rows
	float x0 = 21, y0 = 17, ch = h - 34, right = w - 21;
	BFont unit = Doto(13);
	float unitW = std::max(SpacedWidth(unit, "RDS", 1.04f), SpacedWidth(unit, "MHz", 1.04f));
	BFont sig = Doto(10);
	float meterW = sig.StringWidth("SIG ") + 12 * 11 - 2;
	float dialW = std::max(kSegW + 8 + unitW, meterW);
	float dialTop = std::floor(y0 + (ch - 104) / 2);
	fSeg = BPoint(x0, dialTop);
	fUnitX = x0 + kSegW + 8;
	fMeters = BPoint(x0, dialTop + 68);

	BFont band = Doto(15);
	fBandW = std::max(44.0f, std::ceil(SpacedWidth(band, "FM", 0.75f) + 20));
	float sideW = 44 + 8 + 3 * fBandW;
	float sideX = std::floor(right - sideW), sideTop = std::floor(y0 + (ch - 98) / 2);
	fPlay = BRect(sideX, sideTop, sideX + 43, sideTop + 43);
	for (int i = 0; i < 3; i++)
		fBands[i] = BRect(std::floor(sideX + 52 + i * fBandW), sideTop,
			std::floor(sideX + 52 + (i + 1) * fBandW) - 1, sideTop + 43);
	fMute = fPlay.OffsetByCopy(0, 54);
	fBars = BRect(sideX + 54, fMute.top + 7, right - 2, fMute.top + 37);

	fText0 = BPoint(std::floor(x0 + dialW + 22), std::floor(y0 + (ch - 87.4f) / 2));
	fTextW = sideX - 22 - fText0.x;
}

void
PanelView::DrawSegments(BView* v, bool glow)
{
	// up to 5 digits; '.' lights the point after the digit before it
	std::vector<char> ds;
	std::vector<bool> dp;
	for (size_t i = 0; i < fDigits.size(); i++) {
		if (fDigits[i] == '.') { if (!dp.empty()) dp.back() = true; }
		else { ds.push_back(fDigits[i]); dp.push_back(false); }
	}
	while (ds.size() < 5) { ds.insert(ds.begin(), ' '); dp.insert(dp.begin(), false); }
	const float tanSkew = 0.1051f; // skewX(-6deg) translate(6 0)
	BPoint o = fSeg;
	// one rounded-ish segment: a rectangle with its corners cut
	struct Seg {
		static void Fill(BView* v, BPoint o, float x, float y, float w, float h, float c)
		{
			const float tanSkew = 0.1051f;
			float px[8] = { x + c, x + w - c, x + w, x + w, x + w - c, x + c, x, x };
			float py[8] = { y, y, y + c, y + h - c, y + h, y + h, y + h - c, y + c };
			BPoint p[8];
			for (int i = 0; i < 8; i++)
				p[i] = BPoint(o.x + (px[i] + 6 - py[i] * tanSkew) * kSegK, o.y + py[i] * kSegK);
			v->FillPolygon(p, 8);
		}
	};
	(void)tanSkew;
	for (int d = 0; d < 5; d++) {
		const char* lit = ds[d] >= '0' && ds[d] <= '9' ? kDigitSegs[ds[d] - '0'] : ds[d] == '-' ? "g" : "";
		float x = d * 40;
		for (int s = 0; s < 7; s++) {
			bool on = strchr(lit, 'a' + s) != NULL;
			if (on != glow) continue;
			v->SetHighColor(glow ? Gray(1) : Alpha(kVfd, kOff));
			Seg::Fill(v, o, x + kSeg[s][0], kSeg[s][1], kSeg[s][2], kSeg[s][3], 1.4f);
		}
		if (dp[d] == glow) {
			v->SetHighColor(glow ? Gray(1) : Alpha(kVfd, kOff));
			Seg::Fill(v, o, x + 30, 48, 5, 6, 0);
		}
	}
}

void
PanelView::DrawParts(BView* v, bool glow)
{
	// glow pass: white (scaled by opacity) on black, becomes glowing teal;
	// plain pass: unlit parts and button chrome, drawn as they are
	DrawSegments(v, glow);

	// ST / RDS / unit, bottom-aligned with the digits
	BFont unit = Doto(13);
	v->SetFont(&unit);
	float bottom = fSeg.y + kSegH - 4;
	const char* rows[3] = { "ST", "RDS", fUnit.c_str() };
	bool lit[3] = { fPlaying && fFm, fRds, true };
	for (int i = 0; i < 3; i++) {
		float top = bottom - 13 - (2 - i) * 19;
		if (lit[i] != glow) continue;
		v->SetHighColor(glow ? Gray(1) : Alpha(kVfd, kOff));
		DrawSpaced(v, rows[i], BPoint(fUnitX, Baseline(unit, top, 13)), 1.04f);
	}

	// SIG / L / R: label, then 12 cells of 9 x 4 (opacity .8)
	BFont sig = Doto(10);
	v->SetFont(&sig);
	const char* labels[3] = { "SIG ", "L   ", "R   " };
	int values[3] = { fSignal, fLeft, fRight };
	float cellX = fMeters.x + sig.StringWidth("SIG ");
	for (int r = 0; r < 3; r++) {
		float top = fMeters.y + r * 13;
		if (glow) {
			v->SetHighColor(Gray(0.8f));
			v->DrawString(labels[r], BPoint(fMeters.x, Baseline(sig, top, 10)));
		}
		for (int i = 0; i < 12; i++) {
			bool on = i < values[r];
			if (on != glow) continue;
			v->SetHighColor(glow ? Gray(0.8f) : Alpha(kVfd, kOff * 0.8f));
			v->FillRect(BRect(cellX + i * 11, top + 3, cellX + i * 11 + 8, top + 6));
		}
	}

	// station name (uppercase), RDS / schedule line, status
	if (glow) {
		BFont ps = Doto(34);
		v->SetFont(&ps);
		BString name(Upper(fStation).c_str());
		ps.TruncateString(&name, B_TRUNCATE_END, fTextW);
		v->SetHighColor(Gray(1));
		v->DrawString(name.String(), BPoint(fText0.x, Baseline(ps, fText0.y, 35.7f)));
		BFont rt = Doto(16);
		v->SetFont(&rt);
		BString t(fText.c_str());
		rt.TruncateString(&t, B_TRUNCATE_END, fTextW);
		v->SetHighColor(Gray(0.85f));
		v->DrawString(t.String(), BPoint(fText0.x, Baseline(rt, fText0.y + 39.7f, 24.8f)));
	} else {
		BFont st = Doto(13, 600); // .status has no glow
		v->SetFont(&st);
		BString s(fStatus.c_str());
		st.TruncateString(&s, B_TRUNCATE_END, fTextW);
		v->SetHighColor(Alpha(kVfd, 0.6f));
		v->DrawString(s.String(), BPoint(fText0.x, Baseline(st, fText0.y + 70.5f, 16.9f)));
	}

	// play / stop and mute buttons
	BRect btn[2] = { fPlay, fMute };
	for (int i = 0; i < 2; i++) {
		BRect r = btn[i];
		if (!glow) {
			v->SetHighColor(kBtnBg);
			v->FillRect(r);
			v->SetHighColor(kBtnLine);
			v->StrokeRect(r);
			continue;
		}
		// 20 x 20 icon centred, coordinates from the page's SVGs
		BPoint o(r.left + 12, r.top + 12);
		v->SetHighColor(Gray(1));
		if (i == 0) {
			if (fPlaying)
				v->FillRect(BRect(o.x + 4, o.y + 4, o.x + 16, o.y + 16));
			else {
				BPoint p[3] = { o + BPoint(5, 3), o + BPoint(17, 10), o + BPoint(5, 17) };
				v->FillPolygon(p, 3);
			}
			continue;
		}
		BPoint p[6] = { o + BPoint(2, 7), o + BPoint(6, 7), o + BPoint(11, 3), o + BPoint(11, 17),
			o + BPoint(6, 13), o + BPoint(2, 13) };
		v->FillPolygon(p, 6);
		if (fMuted || fVolume == 0) {
			v->SetPenSize(1.8f);
			v->StrokeLine(o + BPoint(13, 7), o + BPoint(18, 13));
			v->StrokeLine(o + BPoint(18, 7), o + BPoint(13, 13));
		} else {
			v->SetPenSize(1.6f);
			v->StrokeArc(o + BPoint(9.93f, 10), 5, 5, -44.4f, 88.8f);
			v->StrokeArc(o + BPoint(9.69f, 10), 8, 8, -43.4f, 86.8f);
		}
		v->SetPenSize(1);
	}

	// FM | AM | SW
	BFont band = Doto(15);
	v->SetFont(&band);
	const char* bands[3] = { "FM", "AM", "SW" };
	if (!glow) {
		for (int i = 0; i < 3; i++) {
			v->SetHighColor(fBand == bands[i] ? kBtnOn : kBtnBg);
			v->FillRect(fBands[i]);
		}
		v->SetHighColor(kBtnLine);
		v->StrokeRect(BRect(fBands[0].left, fBands[0].top, fBands[2].right, fBands[2].bottom));
		for (int i = 1; i < 3; i++)
			v->StrokeLine(BPoint(fBands[i].left, fBands[i].top), BPoint(fBands[i].left, fBands[i].bottom));
	}
	for (int i = 0; i < 3; i++) {
		bool on = fBand == bands[i];
		if (on != glow) continue;
		v->SetHighColor(glow ? Gray(1) : Alpha(kVfd, 0.35f));
		float tw = SpacedWidth(band, bands[i], 0.75f);
		DrawSpaced(v, bands[i], BPoint(std::floor((fBands[i].left + fBands[i].right + 1 - tw) / 2 + 0.4f),
			Baseline(band, fBands[i].top + 1, 42)), 0.75f);
	}

	// volume bars: 12, rising 8..24.5px, each up to 10px wide, 2px apart
	float bw = std::min(10.0f, (fBars.Width() - 22) / 12);
	for (int i = 0; i < 12; i++) {
		bool on = !fMuted && i < fVolume;
		if (on != glow) continue;
		float x = fBars.left + i * (bw + 2), hgt = 8 + i * 1.5f;
		v->SetHighColor(glow ? Gray(1) : Alpha(kVfd, kOff));
		v->FillRect(BRect(x, fBars.bottom - hgt + 1, x + bw - 1, fBars.bottom));
	}
}

void
PanelView::Render()
{
	BRect b = Bounds();
	int W = b.IntegerWidth() + 1, H = b.IntegerHeight() + 1;
	if (W < 2 || H < 2) return;
	if (W != fW || H != fH || fLayer == NULL) {
		delete fLayer;
		delete fMask;
		delete fOut;
		BRect r(0, 0, W - 1, H - 1);
		fLayer = new BBitmap(r, B_RGB32, true);
		fLayer->AddChild(new BView(r, "layer", B_FOLLOW_NONE, 0));
		fMask = new BBitmap(r, B_RGB32, true);
		fMask->AddChild(new BView(r, "mask", B_FOLLOW_NONE, 0));
		fOut = new BBitmap(r, B_RGB32);
		fW = W;
		fH = H;
		LayoutParts(W, H);

		// background: radial-gradient(120% 140% at 30% 20%, #0f2321, #050b0b 70%),
		// 1px #23302f border, inset 4px #0a0f0f ring, inset 30px rgba(0,0,0,.8) shadow
		fBg.assign((size_t)W * H, 0);
		float cx = W * 0.3f, cy = H * 0.2f, rx = W * 1.2f, ry = H * 1.4f;
		float iw = W - 2, ih = H - 2;
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++) {
				float t = std::min(1.0f, std::sqrt(((x - cx) / rx) * ((x - cx) / rx)
					+ ((y - cy) / ry) * ((y - cy) / ry)) / 0.7f);
				float c[3] = { 15 + (5 - 15) * t, 35 + (11 - 35) * t, 33 + (11 - 33) * t };
				if (x == 0 || y == 0 || x == W - 1 || y == H - 1) {
					c[0] = 0x23; c[1] = 0x30; c[2] = 0x2f;
				} else if (x < 5 || y < 5 || x >= W - 5 || y >= H - 5) {
					c[0] = 0x0a; c[1] = 0x0f; c[2] = 0x0f;
				} else {
					// distance to each inner edge -> inside probability of a 15px gaussian
					float d[4] = { x - 1.0f, y - 1.0f, iw - x, ih - y };
					float in = 1;
					for (int k = 0; k < 4; k++)
						in *= 0.5f * (1 + std::erf(d[k] / (15 * 1.41421f)));
					float a = 0.8f * (1 - in);
					for (int k = 0; k < 3; k++) c[k] *= 1 - a;
				}
				fBg[(size_t)y * W + x] = 0xff000000 | (uint32)(c[0] + 0.5f) << 16
					| (uint32)(c[1] + 0.5f) << 8 | (uint32)(c[2] + 0.5f);
			}
	}

	fLayer->Lock();
	BView* lv = fLayer->ChildAt(0);
	for (int y = 0; y < H; y++)
		memcpy((uint8*)fLayer->Bits() + y * fLayer->BytesPerRow(), &fBg[(size_t)y * W], W * 4);
	lv->SetDrawingMode(B_OP_ALPHA);
	lv->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	DrawParts(lv, false);
	lv->Sync();
	fLayer->Unlock();

	fMask->Lock();
	BView* mv = fMask->ChildAt(0);
	mv->SetDrawingMode(B_OP_COPY);
	mv->SetHighColor(0, 0, 0);
	mv->FillRect(mv->Bounds());
	mv->SetDrawingMode(B_OP_OVER);
	mv->SetLowColor(0, 0, 0);
	DrawParts(mv, true);
	mv->Sync();
	fMask->Unlock();

	// glow: text-shadow 0 0 3px rgba(v,.9), 0 0 12px rgba(v,.45)
	std::vector<float> m((size_t)W * H), g1, g2;
	for (int y = 0; y < H; y++) {
		const uint8* row = (const uint8*)fMask->Bits() + y * fMask->BytesPerRow();
		for (int x = 0; x < W; x++) m[(size_t)y * W + x] = row[x * 4 + 1] / 255.0f;
	}
	g1 = m;
	g2 = m;
	Blur(g1, W, H, 1);
	Blur(g2, W, H, 6);

	// ::after: scanlines every 3px (rgba(0,0,0,.22)), sheen linear-gradient(160deg, rgba(255,255,255,.06), transparent 40%)
	float sn = 0.342f, cs = 0.940f, len = std::fabs(W * sn) + std::fabs(H * cs);
	for (int y = 0; y < H; y++) {
		const uint8* lrow = (const uint8*)fLayer->Bits() + y * fLayer->BytesPerRow();
		uint8* orow = (uint8*)fOut->Bits() + y * fOut->BytesPerRow();
		bool scan = (H - 1 - y) % 3 == 0;
		for (int x = 0; x < W; x++) {
			size_t i = (size_t)y * W + x;
			float ga = 1 - (1 - 0.9f * std::min(1.0f, g1[i])) * (1 - 0.45f * std::min(1.0f, g2[i]));
			float a = 1 - (1 - m[i]) * (1 - ga);
			float c[3] = { (float)lrow[x * 4 + 2], (float)lrow[x * 4 + 1], (float)lrow[x * 4] };
			float v[3] = { (float)kVfd.red, (float)kVfd.green, (float)kVfd.blue };
			float t = ((x - W / 2.0f) * sn + (y - H / 2.0f) * cs) / len + 0.5f;
			float sheen = t < 0.4f ? 0.06f * (1 - t / 0.4f) : 0;
			for (int k = 0; k < 3; k++) {
				c[k] = c[k] * (1 - a) + v[k] * a;
				if (scan) c[k] *= 0.78f;
				c[k] = c[k] * (1 - sheen) + 255 * sheen;
			}
			orow[x * 4] = (uint8)std::min(255.0f, c[2]);
			orow[x * 4 + 1] = (uint8)std::min(255.0f, c[1]);
			orow[x * 4 + 2] = (uint8)std::min(255.0f, c[0]);
			orow[x * 4 + 3] = 255;
		}
	}
	fDirty = false;
}

void
PanelView::Draw(BRect)
{
	BRect b = Bounds();
	if (fDirty || fOut == NULL || b.IntegerWidth() + 1 != fW || b.IntegerHeight() + 1 != fH)
		Render();
	if (fOut != NULL)
		DrawBitmap(fOut, BPoint(0, 0));
}

void
PanelView::MouseDown(BPoint where)
{
	const char* bands[] = { "FM", "AM", "SW" };
	for (int i = 0; i < 3; i++)
		if (fBands[i].Contains(where)) {
			BMessage msg(kMsgBand);
			msg.AddString("band", bands[i]);
			Window()->PostMessage(&msg);
			return;
		}
	if (fPlay.Contains(where)) {
		Window()->PostMessage(kMsgPlayStop);
		return;
	}
	if (fMute.Contains(where)) {
		BMessage msg(kMsgVolume);
		msg.AddInt32("level", fVolume);
		msg.AddBool("mute", !fMuted);
		Window()->PostMessage(&msg);
		return;
	}
	if (fBars.InsetByCopy(0, -7).Contains(where)) {
		// nearest bar by x, so the gaps are clickable too; the lit top bar again lowers by one
		int n = (int)std::ceil((where.x - fBars.left) / fBars.Width() * 12);
		n = std::max(1, std::min(12, n));
		BMessage msg(kMsgVolume);
		msg.AddInt32("level", n == fVolume && !fMuted ? n - 1 : n);
		msg.AddBool("mute", false);
		Window()->PostMessage(&msg);
	}
}

// #pragma mark - WaterfallView

namespace {

const int kWfWidth = 1024, kWfHeight = 400;
const rgb_color kFigBg = { 13, 14, 16, 255 };      // #0d0e10
const rgb_color kCInk = { 232, 233, 235, 255 };    // canvas ink #e8e9eb
const rgb_color kCMute = { 139, 144, 152, 255 };   // canvas mute #8b9098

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
	fRows(0), fFloor(-90), fCf(0), fSr(0), fNomCf(0), fNomSr(0), fBw(0), fFm(true),
	fMessage("Pick a station to show the waterfall"), fReceiver(-1), fCurrent(-1)
{
	InitLut();
	SetViewColor(B_TRANSPARENT_COLOR);
	fBitmap = new BBitmap(BRect(0, 0, kWfWidth - 1, kWfHeight - 1), B_RGB32);
	Clear();
	SetExplicitMinSize(BSize(200, 124));
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, 124));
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
WaterfallView::SetRange(double cf, double sr, bool fm)
{
	fNomCf = cf;
	fNomSr = sr;
	fFm = fm;
	Invalidate();
}

void
WaterfallView::SetMessage(const char* text)
{
	fMessage = text;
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
WaterfallView::SetLabels(int receiver, const std::vector<double>& freqs, const std::vector<std::string>& names,
	int current, double bandwidth)
{
	fReceiver = receiver;
	fFreqs = freqs;
	fNames = names;
	fCurrent = current;
	fBw = bandwidth;
	Invalidate();
}

double WaterfallView::Lo() { return fRows && fSr > 0 ? fCf - fSr / 2 : fNomCf - fNomSr / 2; }
double WaterfallView::Hi() { return fRows && fSr > 0 ? fCf + fSr / 2 : fNomCf + fNomSr / 2; }

void
WaterfallView::Draw(BRect)
{
	// .fig: 124px, 1px --line border, #0d0e10; inside it the page's canvas
	BRect b = Bounds();
	SetHighColor(kLine);
	StrokeRect(b);
	SetHighColor(kFigBg);
	FillRect(b.InsetByCopy(1, 1));
	SetOrigin(1, 1);
	float W = b.Width() - 1, H = b.Height() - 1;
	const float top = 30, scaleY = H - 24;
	double lo = Lo(), hi = Hi();
	fHits.clear();

	float wh = std::min((float)kWfHeight, scaleY - top);
	if (fRows > 0)
		DrawBitmap(fBitmap, BRect(0, 0, kWfWidth - 1, wh - 1), BRect(0, top, W - 1, top + wh - 1));
	else {
		BFont f = Geist(14);
		SetFont(&f);
		SetHighColor(kCMute);
		SetLowColor(kFigBg);
		DrawString(fMessage.c_str(), BPoint(std::floor((W - f.StringWidth(fMessage.c_str())) / 2),
			std::floor((top + scaleY) / 2 + 5)));
	}
	SetHighColor(kFigBg);
	FillRect(BRect(0, scaleY, W, H));
	if (hi <= lo) { SetOrigin(0, 0); return; }

	SetLowColor(kFigBg);
	// scale: a label roughly every 90px
	double span = hi - lo, want = span * 90 / std::max(W, 1.0f);
	double mag = std::pow(10.0, std::floor(std::log10(want)));
	double major = 10 * mag;
	const double ks[3] = { 1, 2, 5 };
	for (int i = 0; i < 3; i++) if (ks[i] * mag >= want) { major = ks[i] * mag; break; }
	char first[32];
	snprintf(first, sizeof(first), "%g", major);
	double minor = major / (first[0] == '2' ? 4 : 5);
	BFont sf = Geist(12);
	SetFont(&sf);
	SetHighColor(kCMute);
	for (double f = std::ceil(lo / minor) * minor; f <= hi; f += minor) {
		float X = (float)((f - lo) / span * W);
		bool isMaj = std::fabs(f / major - std::floor(f / major + 0.5)) < 1e-6;
		StrokeLine(BPoint(std::floor(X), scaleY), BPoint(std::floor(X), scaleY + (isMaj ? 7 : 2)));
		if (!isMaj) continue;
		char l[32];
		if (span > 4e6 || fFm)
			snprintf(l, sizeof(l), "%.*f", major >= 1e6 ? 0 : major >= 1e5 ? 1 : 2, f / 1e6);
		else
			snprintf(l, sizeof(l), "%d", (int)std::floor(f / 1e3 + 0.5));
		DrawString(l, BPoint(std::floor(X - sf.StringWidth(l) / 2), H - 4));
	}

	// station labels: the tuned one first, then any that fit
	BFont lf = Geist(11);
	SetFont(&lf);
	std::vector<int> order;
	for (size_t i = 0; i < fFreqs.size(); i++)
		if (fFreqs[i] >= lo && fFreqs[i] <= hi) order.push_back(i);
	std::stable_sort(order.begin(), order.end(), [this](int a, int c) {
		return (a == fCurrent) > (c == fCurrent);
	});
	std::vector<std::pair<float, float> > taken;
	for (size_t k = 0; k < order.size(); k++) {
		int i = order[k];
		float X = (float)((fFreqs[i] - lo) / span * W);
		bool cur = i == fCurrent;
		SetHighColor(cur ? kAcc : kCInk);
		FillRect(BRect(std::floor(X), 20, std::floor(X), 25));
		float a = X - 6, c = X + 6;
		// unnamed "<city> 88.0MHz": the frequency is enough here
		std::string t = fNames[i];
		size_t sp = t.rfind(' ');
		if (t.size() > 3 && t.compare(t.size() - 3, 3, "MHz") == 0 && sp != std::string::npos
			&& t.find_first_not_of("0123456789.", sp + 1) == t.size() - 3)
			t = t.substr(sp + 1, t.size() - sp - 4);
		BString bs(t.c_str());
		if (bs.CountChars() > 11) {
			bs.TruncateChars(10);
			bs << "…";
		}
		float w = lf.StringWidth(bs.String());
		float tx = std::max(w / 2 + 2, std::min(W - w / 2 - 2, X));
		float l = tx - w / 2 - 3, r = tx + w / 2 + 3;
		bool free = true;
		for (size_t j = 0; j < taken.size() && free; j++)
			free = !(l < taken[j].second && r > taken[j].first);
		if (free) {
			DrawString(bs.String(), BPoint(std::floor(tx - w / 2), 14));
			taken.push_back(std::make_pair(l, r));
			a = std::min(a, l);
			c = std::max(c, r);
		}
		Hit h = { a + 1, c + 1, i };
		fHits.push_back(h);
	}

	// pointer: bandwidth box and a 2px line at the tuned frequency
	if (fCurrent >= 0 && fCurrent < (int)fFreqs.size() && fRows > 0) {
		double f = fFreqs[fCurrent];
		if (f >= lo && f <= hi) {
			float X = (float)((f - lo) / span * W);
			float bw = std::max(3.0f, (float)(fBw / span * W));
			SetDrawingMode(B_OP_ALPHA);
			SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
			SetHighColor(Alpha(kAcc, 0.7f));
			StrokeRect(BRect(X - bw / 2, top, X + bw / 2, scaleY - 1));
			SetDrawingMode(B_OP_COPY);
			SetHighColor(kAcc);
			FillRect(BRect(std::floor(X) - 1, top, std::floor(X), scaleY - 1));
		}
	}
	SetOrigin(0, 0);
}

void
WaterfallView::MouseDown(BPoint where)
{
	if (where.y > 31) return;
	int best = -1;
	float bd = 1e9;
	for (size_t i = 0; i < fHits.size(); i++)
		if (where.x >= fHits[i].a && where.x <= fHits[i].b) {
			float d = std::fabs(where.x - (fHits[i].a + fHits[i].b) / 2);
			if (d < bd) { bd = d; best = fHits[i].station; }
		}
	if (best < 0 || fReceiver < 0) return;
	BMessage msg(kMsgTuneAt);
	msg.AddInt32("receiver", fReceiver);
	msg.AddInt32("station", best);
	Window()->PostMessage(&msg);
}

// #pragma mark - search box

SearchText::SearchText()
	: BTextView("search")
{
	SetWordWrap(false);
	SetStylable(false);
	SetViewColor(kPanel);
	SetLowColor(kPanel);
	BFont f = Geist(16);
	SetFontAndColor(&f, B_FONT_ALL, &kInk);
	DisallowChar(B_ENTER);
	DisallowChar(B_TAB);
}

void
SearchText::Draw(BRect update)
{
	BTextView::Draw(update);
	BFont f = Geist(16);
	SetFont(&f);
	SetDrawingMode(B_OP_OVER);
	font_height fh;
	f.GetHeight(&fh);
	float base = TextRect().top + std::ceil(fh.ascent);
	if (TextLength() == 0) {
		SetHighColor(kMute);
		DrawString("Search stations, genres, places, frequency", BPoint(TextRect().left, base));
	} else if (suggestion.size() > (size_t)TextLength()
		&& Fold(suggestion.substr(0, TextLength())) == Fold(Text())) {
		// inline completion, dimmed (.55)
		float h;
		BPoint p = PointAt(TextLength(), &h);
		SetHighColor(Mix(kPanel, kMute, 0.55f));
		DrawString(suggestion.c_str() + TextLength(), BPoint(p.x, base));
	}
	SetDrawingMode(B_OP_COPY);
}

void
SearchText::InsertText(const char* text, int32 length, int32 offset, const text_run_array* runs)
{
	BTextView::InsertText(text, length, offset, runs);
	if (Window() != NULL) Window()->PostMessage(kMsgSearch);
}

void
SearchText::DeleteText(int32 from, int32 to)
{
	BTextView::DeleteText(from, to);
	if (Window() != NULL) Window()->PostMessage(kMsgSearch);
}

void
SearchText::MakeFocus(bool focus)
{
	BTextView::MakeFocus(focus);
	if (Parent() != NULL) Parent()->Invalidate();
}

void
SearchText::KeyDown(const char* bytes, int32 count)
{
	int32 s, e;
	GetSelection(&s, &e);
	bool atEnd = s == e && e == TextLength();
	bool canComplete = suggestion.size() > (size_t)TextLength()
		&& Fold(suggestion.substr(0, TextLength())) == Fold(Text());
	switch (bytes[0]) {
		case B_TAB:
		case B_RIGHT_ARROW:
			if (atEnd && canComplete && TextLength() > 0) {
				SetText(suggestion.c_str());
				Select(TextLength(), TextLength());
				Window()->PostMessage(kMsgSearch);
				return;
			}
			if (bytes[0] == B_TAB) {
				BView::KeyDown(bytes, count); // keyboard navigation
				return;
			}
			break;
		case B_ENTER:
			Window()->PostMessage(kMsgSearchEnter);
			return;
		case B_ESCAPE:
			SetText("");
			Window()->PostMessage(kMsgSearch);
			return;
		case B_DOWN_ARROW: {
			BMessage m(kMsgSearchEnter);
			m.AddBool("focus", true);
			Window()->PostMessage(&m);
			return;
		}
	}
	BTextView::KeyDown(bytes, count);
}

SearchView::SearchView()
	: BView("searchbox", B_WILL_DRAW | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE)
{
	SetViewColor(kPanel);
	fText = new SearchText();
	AddChild(fText);
	SetExplicitMinSize(BSize(300, 45));
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, 45));
}

const char* SearchView::Text() { return fText->Text(); }
void SearchView::SetText(const char* t) { fText->SetText(t); }
void SearchView::MakeFocus(bool focus) { fText->MakeFocus(focus); }

void
SearchView::SetCount(const std::string& c)
{
	if (c != fCount) {
		fCount = c;
		FrameResized(Bounds().Width(), Bounds().Height());
		Invalidate();
	}
}

void
SearchView::SetSuggestion(const std::string& full)
{
	if (full != fText->suggestion) { fText->suggestion = full; fText->Invalidate(); }
}

void
SearchView::FrameResized(float w, float h)
{
	// input: 16px Geist, padding 12px 90px 12px 40px (more when the count is wider)
	float cw = Geist(13).StringWidth(fCount.c_str()) + 24;
	fText->MoveTo(40, 1);
	fText->ResizeTo(std::max(10.0f, w - 40 - std::max(90.0f, cw)), h - 2);
	font_height fh;
	Geist(16).GetHeight(&fh);
	float lh = std::ceil(fh.ascent + fh.descent + fh.leading);
	BRect tr = fText->Bounds();
	tr.top = std::floor((tr.Height() - lh) / 2);
	tr.bottom = tr.top + lh;
	tr.right = 4000;
	fText->SetTextRect(tr);
}

void
SearchView::MouseDown(BPoint)
{
	fText->MakeFocus(true);
}

void
SearchView::Draw(BRect)
{
	BRect b = Bounds();
	SetHighColor(fText->IsFocus() ? kAcc : kLine);
	StrokeRect(b);
	// magnifier, 18px at left 12px (viewBox 24, stroke 2)
	float k = 0.75f, ox = 12, oy = std::floor((b.Height() - 18) / 2);
	SetHighColor(kMute);
	SetPenSize(1.5f);
	StrokeEllipse(BPoint(ox + 10.5f * k, oy + 10.5f * k), 6.5f * k, 6.5f * k);
	StrokeLine(BPoint(ox + 15.5f * k, oy + 15.5f * k), BPoint(ox + 21 * k, oy + 21 * k));
	SetPenSize(1);
	BFont f = Geist(13);
	SetFont(&f);
	SetLowColor(kPanel);
	DrawString(fCount.c_str(), BPoint(b.right - 12 - f.StringWidth(fCount.c_str()), Baseline(f, 0, b.Height() + 1)));
}

// #pragma mark - station table

namespace {

const float kRowH = 40;  // 15px * 1.55 + 2 * 8px padding + 1px border
const rgb_color kHover = { 37, 40, 44, 255 };     // #25282c
const rgb_color kPlaying = { 58, 34, 24, 255 };   // #3a2218

// byte offset of the n-th code point
size_t
ByteOfChar(const std::string& s, size_t n)
{
	size_t i = 0;
	while (i < s.size() && n > 0) {
		i++;
		while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
		n--;
	}
	return i;
}

// text truncated to width, the first match of q in orange (<mark>)
float
DrawMarked(BView* v, const BFont& f, const std::string& text, const std::string& q, float x, float y,
	float width, rgb_color color)
{
	BString t(text.c_str());
	f.TruncateString(&t, B_TRUNCATE_END, width);
	std::string s(t.String());
	size_t k = q.empty() ? std::string::npos : Fold(s).find(q);
	v->SetFont(&f);
	if (k == std::string::npos) {
		v->SetHighColor(color);
		v->DrawString(s.c_str(), BPoint(x, y));
		return f.StringWidth(s.c_str());
	}
	size_t a = ByteOfChar(s, k), b = ByteOfChar(s, k + q.size());
	std::string parts[3] = { s.substr(0, a), s.substr(a, b - a), s.substr(b) };
	float px = x;
	for (int i = 0; i < 3; i++) {
		v->SetHighColor(i == 1 ? kAcc : color);
		v->DrawString(parts[i].c_str(), BPoint(px, y));
		px += f.StringWidth(parts[i].c_str());
	}
	return px - x;
}

void
DrawFlag(BView* v, const std::string& cc, float x, float base)
{
	const BBitmap* b = Flag(cc);
	if (b == NULL) return;
	v->SetDrawingMode(B_OP_ALPHA);
	v->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	v->DrawBitmap(b, BPoint(x, base - 11));
	v->SetDrawingMode(B_OP_COPY);
}

} // namespace

StationItem::StationItem(int r, int s, const std::string& fq, const char* u, const std::string& n,
	const std::string& ncc, const std::string& d, const std::string& w, const std::string& wcc,
	const std::string& m, bool f, bool p)
	: receiver(r), station(s), freq(fq), unit(u), name(n), nameCc(ncc), desc(d), where(w), whereCc(wcc),
	  match(m), filtered(f), playing(p)
{
}

StationItem::StationItem(const std::string& msg)
	: receiver(-1), station(-1), message(msg), filtered(false), playing(false)
{
}

void
StationItem::Update(BView* owner, const BFont* font)
{
	BListItem::Update(owner, font);
	SetHeight(message.empty() ? kRowH : 71);
}

void
StationItem::DrawItem(BView* v, BRect r, bool)
{
	StationListView* lv = dynamic_cast<StationListView*>(v);
	bool hover = lv != NULL && lv->Hover() >= 0 && lv->ItemAt(lv->Hover()) == this;
	rgb_color bg = playing ? kPlaying : hover && message.empty() ? kHover : kPanel;
	v->SetHighColor(bg);
	v->FillRect(r);
	v->SetLowColor(bg);
	v->SetHighColor(kLine);
	v->StrokeLine(BPoint(r.left, r.bottom), BPoint(r.right, r.bottom));
	BFont g = Geist(15);
	if (!message.empty()) {
		v->SetFont(&g);
		v->SetHighColor(kMute);
		v->DrawString(message.c_str(), BPoint(r.left + std::floor((r.Width() - g.StringWidth(message.c_str())) / 2),
			Baseline(g, r.top + 24, 23.25f)));
		return;
	}
	if (IsSelected() && !playing) { // keyboard focus: 2px --acc outline inside
		v->SetHighColor(kAcc);
		v->StrokeRect(r);
		v->StrokeRect(r.InsetByCopy(1, 1));
	}
	float base = Baseline(g, r.top + 8, 23.25f), W = r.Width() + 1;

	// frequency, right-aligned, with a small unit
	BFont fq = Geist(15, 500), un = Geist(12);
	float uw = un.StringWidth(unit.c_str()), right = r.left + 81;
	v->SetFont(&un);
	v->SetHighColor(kMute);
	v->DrawString(unit.c_str(), BPoint(right - uw, base));
	v->SetFont(&fq);
	v->SetHighColor(playing ? kAcc : kInk);
	v->DrawString(freq.c_str(), BPoint(right - uw - 3 - fq.StringWidth(freq.c_str()), base));

	float nx = r.left + StationListView::NameX(W), dx = r.left + StationListView::DescX(W),
		wx = r.left + StationListView::WhereX(W);
	BFont nm = Geist(15, 700);
	float x = nx;
	if (!nameCc.empty() && Flag(nameCc) != NULL) {
		DrawFlag(v, nameCc, x, base);
		x += 16 + nm.StringWidth(" ");
	}
	DrawMarked(v, nm, name, match, x, base, dx - 24 - x, kInk);
	DrawMarked(v, g, desc, match, dx, base, std::min(260.0f, wx - 24 - dx), kMute);
	x = wx;
	if (Flag(whereCc) != NULL) {
		DrawFlag(v, whereCc, x, base);
		x += 16 + g.StringWidth(" ");
	}
	DrawMarked(v, g, where, match, x, base, std::min(260.0f, r.right - 12 - x), filtered ? kAcc : kMute);
}

StationListView::StationListView()
	: BListView("stations", B_SINGLE_SELECTION_LIST, B_WILL_DRAW | B_NAVIGABLE | B_FRAME_EVENTS
		| B_FULL_UPDATE_ON_RESIZE),
	fHover(-1), fDragging(false), fDragOffset(0)
{
	SetViewColor(kPanel);
	SetLowColor(kPanel);
}

float
StationListView::MaxScroll()
{
	int32 n = CountItems();
	if (n == 0) return 0;
	return std::max(0.0f, ItemFrame(n - 1).bottom + 1 - (Bounds().Height() + 1));
}

BRect
StationListView::Thumb()
{
	BRect b = Bounds();
	float total = MaxScroll() + b.Height() + 1, h = b.Height() + 1;
	float th = std::max(28.0f, h * h / total);
	float ty = b.top + (MaxScroll() > 0 ? b.top / MaxScroll() * (h - th) : 0);
	return BRect(b.right - 9, ty + 2, b.right - 3, ty + th - 3);
}

void
StationListView::ScrollClamped(float y)
{
	BListView::ScrollTo(BPoint(0, std::max(0.0f, std::min(MaxScroll(), std::floor(y)))));
}

void
StationListView::ScrollTo(BPoint where)
{
	BListView::ScrollTo(where);
	Invalidate(); // the overlay thumb moves with the content
}

void
StationListView::FrameResized(float w, float h)
{
	BListView::FrameResized(w, h);
	if (Bounds().top > MaxScroll()) ScrollClamped(MaxScroll());
	Invalidate();
}

void
StationListView::Draw(BRect update)
{
	BListView::Draw(update);
	if (MaxScroll() <= 0) return;
	// thin overlay scroll thumb, like the page's scrollbar
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
	SetHighColor(255, 255, 255, fDragging ? 110 : 60);
	FillRoundRect(Thumb(), 3, 3);
	SetDrawingMode(B_OP_COPY);
}

void
StationListView::MouseDown(BPoint where)
{
	MakeFocus(true);
	if (MaxScroll() > 0 && where.x > Bounds().right - 12) {
		BRect t = Thumb();
		if (where.y < t.top || where.y > t.bottom) // page up / down
			ScrollClamped(Bounds().top + (where.y < t.top ? -1 : 1) * Bounds().Height() * 0.9f);
		fDragging = true;
		fDragOffset = where.y - Thumb().top;
		SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);
		Invalidate();
		return;
	}
	int32 i = IndexOf(where);
	if (i < 0) return;
	StationItem* it = (StationItem*)ItemAt(i);
	if (!it->message.empty()) return;
	Select(i);
	BMessage msg(kMsgListClick);
	msg.AddInt32("index", i);
	msg.AddBool("location", where.x >= Bounds().left + WhereX(Bounds().Width() + 1));
	Window()->PostMessage(&msg);
}

void
StationListView::MouseUp(BPoint)
{
	if (fDragging) { fDragging = false; Invalidate(); }
}

void
StationListView::MouseMoved(BPoint where, uint32 transit, const BMessage* drag)
{
	if (fDragging) {
		BRect b = Bounds();
		float h = b.Height() + 1, th = Thumb().Height() + 5;
		float y = where.y - b.top - fDragOffset;
		if (h > th) ScrollClamped(y / (h - th) * MaxScroll());
		return;
	}
	int32 i = transit == B_EXITED_VIEW || transit == B_OUTSIDE_VIEW ? -1 : IndexOf(where);
	if (i != fHover) {
		if (fHover >= 0 && fHover < CountItems()) InvalidateItem(fHover);
		fHover = i;
		if (fHover >= 0) InvalidateItem(fHover);
	}
	BListView::MouseMoved(where, transit, drag);
}

void
StationListView::MessageReceived(BMessage* msg)
{
	if (msg->what == B_MOUSE_WHEEL_CHANGED) {
		float dy = 0;
		if (msg->FindFloat("be:wheel_delta_y", &dy) == B_OK && dy != 0)
			ScrollClamped(Bounds().top + dy * kRowH * 2);
		return;
	}
	BListView::MessageReceived(msg);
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
