#ifndef WEBSDR_SDR_CLIENT_H
#define WEBSDR_SDR_CLIENT_H

// Listens to one receiver at a time: OpenWebRX (one WebSocket) or KiwiSDR
// (SND + W/F WebSockets). A port of the web page's client code. Callbacks
// arrive on the connection threads; they must not call back into SdrClient.

#include <stdint.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Stations.h"

class SdrListener {
public:
	virtual ~SdrListener() {}
	virtual void SdrStatus(const std::string& text) = 0;
	virtual void SdrAudio(const int16_t* pcm, size_t count, int rate) = 0;
	// one spectrum row in dB, covering cf - sr/2 .. cf + sr/2
	virtual void SdrSpectrum(const std::vector<float>& db, double cf, double sr) = 0;
	virtual void SdrSignal(int bars) = 0;               // 0..12
	virtual void SdrText(const std::string& text, bool rds) = 0; // RDS or station line
};

struct SdrConn;

class SdrClient {
public:
	explicit SdrClient(SdrListener* listener);
	~SdrClient();

	// Receiver and station must stay valid while playing (they live in the
	// list loaded at startup).
	void Tune(const Receiver* receiver, const Station* station);
	void Stop();
	const Receiver* CurrentReceiver();

private:
	SdrListener* fListener;
	std::mutex fLock;
	std::shared_ptr<SdrConn> fConn;
};

#endif
