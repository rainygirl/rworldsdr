#include "MainWindow.h"

#include <Application.h>
#include <GroupView.h>
#include <LayoutBuilder.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <Screen.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

#include "AudioOut.h"
#include "Views.h"

namespace {

enum {
	kMsgStatus = 'stat',
	kMsgText = 'text',
	kMsgSignal = 'sign',
	kMsgSpectrum = 'spec',
	kMsgTick = 'tick',
	kMsgMinute = 'minu',
};

// the window the page shows for a station: KiwiSDR zoom, or the OpenWebRX
// profile closest to it
void
ViewFor(const Receiver& r, double f, double& cf, double& sr)
{
	cf = sr = 0;
	if (r.kiwi) {
		const double bw = 30e6;
		if (f < 2e6) { sr = bw / 16; cf = std::max(sr / 2, 1.115e6); return; }
		sr = bw / 32;
		cf = std::min(bw - sr / 2, std::max(sr / 2, std::floor(f / 250e3 + 0.5) * 250e3));
		return;
	}
	double bd = 1e18;
	for (size_t i = 0; i < r.profiles.size(); i++) {
		const Profile& p = r.profiles[i];
		if (f < p.cf - p.sr / 2 + 9e4 || f > p.cf + p.sr / 2 - 9e4) continue;
		if (std::fabs(f - p.cf) < bd) { bd = std::fabs(f - p.cf); cf = p.cf; sr = p.sr; }
	}
	if (sr == 0 && !r.profiles.empty()) { cf = r.profiles[0].cf; sr = r.profiles[0].sr; }
}

// The window's first frame: the page's 1040 x 740 at 40, 40, in screen
// pixels; scaled up, kept on the screen (the layout's minimum still wins)
BRect
FirstFrame()
{
	using Theme::S;
	BRect r(40, 40, 1080, 780);
	if (Theme::gScale == 1)
		return r;
	BRect screen = BScreen().Frame();
	float w = std::min(S(1040), screen.Width() + 1 - S(40) - S(8));
	float h = std::min(S(740), screen.Height() + 1 - S(40) - S(8));
	return BRect(S(40), S(40), S(40) + std::floor(w) - 1, S(40) + std::floor(h) - 1);
}

} // namespace

// Engine callbacks (connection threads) -> window messages; audio goes straight out.
class WindowListener : public SdrListener {
public:
	WindowListener(BWindow* w, AudioOut* a) : fTarget(w), fAudio(a) {}

	void SdrStatus(const std::string& t)
	{
		BMessage m(kMsgStatus);
		m.AddString("text", t.c_str());
		fTarget.SendMessage(&m);
	}
	void SdrAudio(const int16_t* pcm, size_t n, int rate) { fAudio->Push(pcm, n, rate); }
	void SdrSpectrum(const std::vector<float>& db, double cf, double sr)
	{
		BMessage m(kMsgSpectrum);
		m.AddData("db", B_RAW_TYPE, &db[0], db.size() * sizeof(float));
		m.AddDouble("cf", cf);
		m.AddDouble("sr", sr);
		fTarget.SendMessage(&m);
	}
	void SdrSignal(int bars)
	{
		BMessage m(kMsgSignal);
		m.AddInt32("bars", bars);
		fTarget.SendMessage(&m);
	}
	void SdrText(const std::string& t, bool rds)
	{
		BMessage m(kMsgText);
		m.AddString("text", t.c_str());
		m.AddBool("rds", rds);
		fTarget.SendMessage(&m);
	}

private:
	BMessenger fTarget;
	AudioOut* fAudio;
};

MainWindow::MainWindow(const std::vector<Receiver>& receivers, const std::string& loadError)
	:
	BWindow(FirstFrame(), "R WorldSDR", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_QUIT_ON_WINDOW_CLOSE),
	fReceivers(receivers),
	fBand("FM"), fCurR(-1), fCurS(-1), fLastR(-1), fLastS(-1), fFilter(-1),
	fVolume(8), fMuted(false), fHoldL(0), fHoldR(0)
{
	for (size_t ri = 0; ri < fReceivers.size(); ri++)
		for (size_t si = 0; si < fReceivers[ri].stations.size(); si++)
			fAll.push_back(std::make_pair((int)ri, (int)si));
	std::stable_sort(fAll.begin(), fAll.end(), [this](const std::pair<int, int>& a, const std::pair<int, int>& b) {
		return fReceivers[a.first].stations[a.second].f < fReceivers[b.first].stations[b.second].f;
	});

	fPanel = new PanelView();
	fWaterfall = new WaterfallView();
	fSearch = new SearchView();
	fList = new StationListView();
	// the list's 1px --line border
	BGroupView* frame = new BGroupView(B_VERTICAL, 0);
	frame->SetViewColor(Theme::kLine);
	frame->GroupLayout()->SetInsets(Theme::T(1));
	frame->AddChild(fList);

	// .band: padding, then VFD, dial (12px), search (12px), list (8px)
	BGroupView* root = new BGroupView(B_VERTICAL, 0);
	root->SetViewColor(Theme::kBg);
	BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
		.Add(root);
	using Theme::S;
	BLayoutBuilder::Group<>(root)
		.SetInsets(S(16), S(24), S(16), S(24))
		.Add(fPanel)
		.AddStrut(S(12))
		.Add(fWaterfall)
		.AddStrut(S(12))
		.Add(fSearch)
		.AddStrut(S(8))
		.Add(frame, 1);

	fAudio = new AudioOut();
	fListener = new WindowListener(this, fAudio);
	fClient = new SdrClient(fListener);
	ApplyVolume();
	if (!loadError.empty())
		fPanel->SetStatus("Station list: " + loadError);
	else
		fPanel->SetStatus("Not connected");
	UpdateDial();
	RenderList();
	fTick = new BMessageRunner(BMessenger(this), new BMessage(kMsgTick), 60000);
	fMinute = new BMessageRunner(BMessenger(this), new BMessage(kMsgMinute), 60000000);
	fSearch->MakeFocus(true);
}

MainWindow::~MainWindow()
{
	delete fTick;
	delete fMinute;
	delete fClient;   // closes the sockets; threads end on their own
	delete fAudio;
	// fListener stays: a connection thread may still be returning through it
}

bool
MainWindow::QuitRequested()
{
	fClient->Stop();
	return true;
}

void
MainWindow::ApplyVolume()
{
	float g = fMuted ? 0 : 1.5f * std::pow(fVolume / 12.0f, 1.6f);
	fAudio->SetGain(g);
	fPanel->SetVolume(fVolume, fMuted);
}

void
MainWindow::Tune(int ri, int si)
{
	const Receiver& r = fReceivers[ri];
	const Station& s = r.stations[si];
	bool newReceiver = fCurR != ri;
	fCurR = fLastR = ri;
	fCurS = fLastS = si;
	if (s.band != fBand)
		SetBand(s.band);
	OnAir o = StationOnAir(s, time(NULL));
	fPanel->SetFrequency(FormatFreq(s.f), FreqUnit(s));
	fPanel->SetStation(o.on ? o.name : s.name);
	fPanel->SetPlaying(true, s.band == "FM");
	fPanel->SetText("TUNING...", false);
	fAudio->Clear();
	if (newReceiver || !fWaterfall->Shows(s.f)) // no old band under the new station
		fWaterfall->Clear();
	fWaterfall->SetMessage("Waiting for waterfall...");
	fClient->Tune(&r, &s);
	UpdateDial();
	RenderList();
}

void
MainWindow::StopPlaying()
{
	fClient->Stop();
	fAudio->Clear();
	fCurR = fCurS = -1;
	fPanel->SetPlaying(false, false);
	fPanel->SetSignal(0);
	fPanel->SetFrequency("---.-", fBand == "FM" ? "MHz" : "kHz");
	fPanel->SetStation(fLastR >= 0 ? fReceivers[fLastR].stations[fLastS].name : "FM RADIO");
	fPanel->SetText("STOPPED", false);
	fPanel->SetStatus("Not connected");
	fWaterfall->Clear();
	fWaterfall->SetMessage("Pick a station to show the waterfall");
	UpdateDial();
	RenderList();
}

void
MainWindow::SetBand(const std::string& band)
{
	fBand = band;
	fPanel->SetBand(band);
	if (fCurR < 0) {
		fPanel->SetFrequency("---.-", band == "FM" ? "MHz" : "kHz");
		fPanel->SetStation(band + " RADIO");
	}
	UpdateDial();
	RenderList();
}

void
MainWindow::UpdateDial()
{
	// the playing receiver, or (idle) the one with the lowest on-air station of the band
	time_t now = time(NULL);
	int ri = fCurR, si = fCurS;
	if (ri < 0)
		for (size_t i = 0; i < fAll.size(); i++) {
			const Station& s = fReceivers[fAll[i].first].stations[fAll[i].second];
			if (s.band == fBand && StationOnAir(s, now).on) { ri = fAll[i].first; si = fAll[i].second; break; }
		}
	std::vector<double> f;
	std::vector<std::string> n;
	if (ri < 0) {
		fWaterfall->SetRange(0, 0, fBand == "FM");
		fWaterfall->SetLabels(-1, f, n, -1, 0);
		return;
	}
	const Receiver& r = fReceivers[ri];
	const Station& cur = r.stations[si];
	double cf, sr;
	ViewFor(r, cur.f, cf, sr);
	fWaterfall->SetRange(cf, sr, cur.band == "FM");
	for (size_t i = 0; i < r.stations.size(); i++) {
		OnAir o = StationOnAir(r.stations[i], now);
		// off-air or another band: never inside the window
		f.push_back(o.on && r.stations[i].band == cur.band ? r.stations[i].f : -1);
		n.push_back(o.name);
	}
	fWaterfall->SetLabels(ri, f, n, fCurR >= 0 ? fCurS : -1, cur.mod == "wfm" ? 150000 : 10000);
}

void
MainWindow::RenderList()
{
	std::string raw = fSearch->Text();
	std::string q = Fold(raw);
	std::vector<std::string> terms;
	size_t p = 0;
	while (p < q.size()) {
		size_t e = q.find(' ', p);
		if (e == std::string::npos) e = q.size();
		if (e > p) terms.push_back(q.substr(p, e - p));
		p = e + 1;
	}
	time_t now = time(NULL);
	struct Row { int r, s; double f; OnAir o; int rank; };
	std::vector<Row> rows;
	int inBand = 0;
	for (size_t ri = 0; ri < fReceivers.size(); ri++) {
		if (fFilter >= 0 && (int)ri != fFilter) continue;
		const Receiver& r = fReceivers[ri];
		for (size_t si = 0; si < r.stations.size(); si++) {
			const Station& s = r.stations[si];
			if (s.band != fBand) continue;
			OnAir o = StationOnAir(s, now);
			if (!o.on) continue;
			inBand++;
			int rank = 0;
			if (!terms.empty()) {
				std::string hay = Fold(o.name + " " + o.desc + " " + r.where + " " + r.place + " " + FormatFreq(s.f));
				bool all = true;
				for (size_t t = 0; t < terms.size() && all; t++)
					all = hay.find(terms[t]) != std::string::npos;
				if (!all) continue;
				std::string nm = Fold(o.name);
				rank = nm.compare(0, terms[0].size(), terms[0]) == 0 ? 2 : nm.find(terms[0]) != std::string::npos ? 1 : 0;
			}
			Row row = { (int)ri, (int)si, s.f, o, rank };
			rows.push_back(row);
		}
	}
	std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
		return a.rank != b.rank ? a.rank > b.rank : a.f < b.f;
	});

	// rebuild only when something visible changed
	std::string key = fBand + "|" + q + "|" + std::to_string(fFilter) + "|" + std::to_string(fCurR) + ":"
		+ std::to_string(fCurS) + "|";
	for (size_t i = 0; i < rows.size(); i++) key += rows[i].o.name + ";";
	if (key != fListKey) {
		fListKey = key;
		float top = fList->Bounds().top;
		fList->MakeEmpty();
		BList items;
		int sel = -1;
		std::string t0 = terms.empty() ? "" : terms[0];
		for (size_t i = 0; i < rows.size(); i++) {
			const Row& x = rows[i];
			const Receiver& r = fReceivers[x.r];
			const Station& s = r.stations[x.s];
			bool playing = x.r == fCurR && x.s == fCurS;
			if (playing) sel = i;
			items.AddItem(new StationItem(x.r, x.s, FormatFreq(s.f), FreqUnit(s), x.o.name,
				s.band != "FM" ? x.o.cc : "", x.o.desc, r.where, r.cc, t0, x.r == fFilter, playing));
		}
		if (rows.empty())
			items.AddItem(new StationItem(terms.empty() ? "Nothing on air in this band right now" : "No stations match"));
		fList->AddList(&items);
		fList->ScrollTo(0, top);
		if (sel >= 0) { // scrollIntoView({block: 'nearest'})
			BRect fr = fList->ItemFrame(sel), b = fList->Bounds();
			if (fr.top < b.top) fList->ScrollTo(0, fr.top);
			else if (fr.bottom > b.bottom) fList->ScrollTo(0, fr.bottom - b.Height());
		}
	}
	// inline completion: the first station name (by frequency) that starts with what was typed
	std::string sug;
	if (!q.empty())
		for (size_t i = 0; i < fAll.size() && sug.empty(); i++) {
			const Station& s = fReceivers[fAll[i].first].stations[fAll[i].second];
			if (s.band != fBand) continue;
			OnAir o = StationOnAir(s, now);
			if (o.on && o.name.size() > raw.size() && Fold(o.name.substr(0, raw.size())) == q)
				sug = raw + o.name.substr(raw.size());
		}
	fSearch->SetSuggestion(sug);
	char cnt[128];
	if (!terms.empty())
		snprintf(cnt, sizeof(cnt), "%d / %d", (int)rows.size(), inBand);
	else
		snprintf(cnt, sizeof(cnt), "%d %s", inBand, fBand == "SW" ? "on air now" : "stations");
	std::string c = cnt;
	if (fFilter >= 0) {
		const std::string& pl = fReceivers[fFilter].place;
		c += " · " + pl.substr(0, pl.find(','));
	}
	fSearch->SetCount(c);
}

void
MainWindow::MessageReceived(BMessage* msg)
{
	switch (msg->what) {
		case kMsgStatus:
			if (fCurR >= 0) fPanel->SetStatus(msg->GetString("text", ""));
			break;
		case kMsgText:
			if (fCurR >= 0) fPanel->SetText(msg->GetString("text", ""), msg->GetBool("rds", false));
			break;
		case kMsgSignal:
			if (fCurR >= 0) fPanel->SetSignal(msg->GetInt32("bars", 0));
			break;
		case kMsgSpectrum: {
			const void* d;
			ssize_t n;
			if (fCurR >= 0 && msg->FindData("db", B_RAW_TYPE, &d, &n) == B_OK) {
				fWaterfall->AddRow((const float*)d, n / sizeof(float), msg->GetDouble("cf", 0), msg->GetDouble("sr", 0));
			}
			break;
		}
		case kMsgTick: {
			// output level, decaying like the page's meters (mono: L and R alike)
			float pk = fAudio->TakePeak();
			int n = 0;
			if (fCurR >= 0 && pk > 0)
				n = std::max(0, std::min(12, (int)std::floor((20 * std::log10(pk) + 48) / 4 + 0.5f)));
			fHoldL = std::max((float)n, fHoldL - 0.35f);
			fHoldR = fHoldL;
			fPanel->SetLevels((int)(fHoldL + 0.5f), (int)(fHoldR + 0.5f));
			break;
		}
		case kMsgMinute:
			RenderList(); // shortwave schedules change by the minute
			UpdateDial();
			break;
		case kMsgBand:
			SetBand(msg->GetString("band", "FM"));
			break;
		case kMsgPlayStop:
			if (fCurR >= 0)
				StopPlaying();
			else if (fLastR >= 0)
				Tune(fLastR, fLastS);
			else {
				StationItem* it = (StationItem*)fList->ItemAt(0);
				if (it != NULL && it->receiver >= 0) Tune(it->receiver, it->station);
			}
			break;
		case kMsgVolume:
			fVolume = msg->GetInt32("level", fVolume);
			fMuted = msg->GetBool("mute", false);
			ApplyVolume();
			break;
		case kMsgTuneAt: {
			int ri = msg->GetInt32("receiver", -1), si = msg->GetInt32("station", -1);
			if (ri >= 0 && ri < (int)fReceivers.size() && si >= 0 && si < (int)fReceivers[ri].stations.size())
				Tune(ri, si);
			break;
		}
		case kMsgListClick: {
			StationItem* it = (StationItem*)fList->ItemAt(msg->GetInt32("index", -1));
			if (it == NULL || it->receiver < 0) break;
			if (msg->GetBool("location", false)) {
				fFilter = fFilter == it->receiver ? -1 : it->receiver;
				RenderList();
			} else
				Tune(it->receiver, it->station);
			break;
		}
		case kMsgSearch:
			RenderList();
			break;
		case kMsgSearchEnter: {
			StationItem* it = (StationItem*)fList->ItemAt(0);
			if (it == NULL || it->receiver < 0) break;
			if (msg->GetBool("focus", false)) { // arrow down: into the table
				fList->MakeFocus(true);
				fList->Select(0);
			} else
				Tune(it->receiver, it->station);
			break;
		}
		default:
			BWindow::MessageReceived(msg);
	}
}
