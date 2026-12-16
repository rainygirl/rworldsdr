#ifndef WEBSDR_MAIN_WINDOW_H
#define WEBSDR_MAIN_WINDOW_H

#include <Window.h>

#include <string>
#include <vector>

#include "SdrClient.h"
#include "Stations.h"

class AudioOut;
class BMessageRunner;
class PanelView;
class SearchView;
class StationListView;
class WaterfallView;
class WindowListener;

class MainWindow : public BWindow {
public:
	MainWindow(const std::vector<Receiver>& receivers, const std::string& loadError);
	~MainWindow();

	void MessageReceived(BMessage* message);
	bool QuitRequested();

private:
	void Tune(int receiver, int station);
	void StopPlaying();
	void SetBand(const std::string& band);
	void RenderList();
	void UpdateDial();
	void ApplyVolume();

	std::vector<Receiver> fReceivers;
	std::vector<std::pair<int, int> > fAll; // every station, by frequency
	PanelView* fPanel;
	WaterfallView* fWaterfall;
	SearchView* fSearch;
	StationListView* fList;
	BMessageRunner* fTick;
	BMessageRunner* fMinute;

	AudioOut* fAudio;
	WindowListener* fListener;
	SdrClient* fClient;

	std::string fBand;
	int fCurR, fCurS;        // playing (-1 when stopped)
	int fLastR, fLastS;      // for the play button
	int fFilter;             // receiver picked by clicking its location, or -1
	int fVolume;
	bool fMuted;
	float fHoldL, fHoldR;
	std::string fListKey;    // avoids rebuilding an unchanged list
};

#endif
