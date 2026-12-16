#include "MainWindow.h"

#include <Application.h>
#include <LayoutBuilder.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <ScrollView.h>
#include <StringView.h>
#include <TextControl.h>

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
	kMsgSearch = 'srch',
	kMsgSearchEnter = 'srEn',
	kMsgTick = 'tick',
	kMsgMinute = 'minu',
};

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
	BWindow(BRect(80, 60, 980, 700), "R WorldSDR", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_QUIT_ON_WINDOW_CLOSE),
	fReceivers(receivers),
	fBand("FM"), fCurR(-1), fCurS(-1), fLastR(-1), fLastS(-1), fFilter(-1),
	fVolume(8), fMuted(false), fHoldL(0), fHoldR(0)
{
	fPanel = new PanelView();
	fWaterfall = new WaterfallView();
	fSearch = new BTextControl("search", "Search", "", new BMessage(kMsgSearchEnter));
	fSearch->SetModificationMessage(new BMessage(kMsgSearch));
	fCount = new BStringView("count", "");
	fCount->SetExplicitMinSize(BSize(150, B_SIZE_UNSET));
	fCount->SetAlignment(B_ALIGN_RIGHT);
	fList = new StationListView();
	BScrollView* scroll = new BScrollView("scroll", fList, 0, false, true);

	BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
		.Add(fPanel)
		.Add(fWaterfall)
		.AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING)
			.SetInsets(B_USE_SMALL_SPACING)
			.Add(fSearch)
			.Add(fCount)
		.End()
		.Add(scroll);

	fAudio = new AudioOut();
	fListener = new WindowListener(this, fAudio);
	fClient = new SdrClient(fListener);
	ApplyVolume();
	if (!loadError.empty())
		fPanel->SetStatus("Station list: " + loadError);
	else
		fPanel->SetStatus("Pick a station");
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
	fPanel->SetText("TUNING...", false);
	fPanel->SetPlaying(true, s.band == "FM");
	fAudio->Clear();
	if (newReceiver)
		fWaterfall->Clear();
	fClient->Tune(&r, &s);
	UpdateLabels();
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
	fPanel->SetText("", false);
	fPanel->SetStatus("Stopped");
	fWaterfall->Clear();
	UpdateLabels();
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
	RenderList();
}

void
MainWindow::UpdateLabels()
{
	std::vector<double> f;
	std::vector<std::string> n;
	if (fCurR >= 0) {
		const Receiver& r = fReceivers[fCurR];
		time_t now = time(NULL);
		for (size_t i = 0; i < r.stations.size(); i++) {
			OnAir o = StationOnAir(r.stations[i], now);
			f.push_back(o.on ? r.stations[i].f : -1); // off-air: never inside the window
			n.push_back(o.name);
		}
	}
	fWaterfall->SetLabels(f, n, fCurS);
}

void
MainWindow::RenderList()
{
	std::string q = Fold(fSearch->Text());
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
		for (size_t i = 0; i < rows.size(); i++) {
			const Row& x = rows[i];
			const Receiver& r = fReceivers[x.r];
			const Station& s = r.stations[x.s];
			bool playing = x.r == fCurR && x.s == fCurS;
			if (playing) sel = i;
			items.AddItem(new StationItem(x.r, x.s, FormatFreq(s.f), FreqUnit(s), x.o.name, x.o.desc,
				r.where, x.r == fFilter, playing));
		}
		fList->AddList(&items);
		fList->ScrollTo(0, top);
		if (sel >= 0) fList->ScrollToSelection();
		(void)sel;
	}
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
	fCount->SetText(c.c_str());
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
			UpdateLabels();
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
				if (it != NULL) Tune(it->receiver, it->station);
			}
			break;
		case kMsgVolume:
			fVolume = msg->GetInt32("level", fVolume);
			fMuted = msg->GetBool("mute", false);
			ApplyVolume();
			break;
		case kMsgTuneAt:
			if (fCurR >= 0) Tune(fCurR, msg->GetInt32("station", 0));
			break;
		case kMsgListClick: {
			StationItem* it = (StationItem*)fList->ItemAt(msg->GetInt32("index", -1));
			if (it == NULL) break;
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
			if (it != NULL) Tune(it->receiver, it->station);
			break;
		}
		default:
			BWindow::MessageReceived(msg);
	}
}
