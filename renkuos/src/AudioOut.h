#ifndef WEBSDR_AUDIO_OUT_H
#define WEBSDR_AUDIO_OUT_H

// Mono PCM from the receiver -> BSoundPlayer, through an adaptive jitter
// buffer. Playing starts once the buffer holds its target (0.6 s at first);
// each underrun raises the target by 0.2 s, up to 1.2 s, and a long stretch
// without one lowers it again. The resampler runs up to 0.5% faster or
// slower to keep the buffer near its target, so the receiver's clock and the
// sound card's (a virtual machine's especially) may differ without the
// buffer running dry or overflowing. An underrun fades out and back in
// instead of cutting off. Only a buffer far past its target (a burst after
// the network stalled) is trimmed, with a short crossfade.
//
// RWORLDSDR_AUDIO_LOG=1 prints the buffer's statistics every 10 s to
// stderr (=<path>: appends them to that file).

#include <Locker.h>
#include <MediaDefs.h>

#include <stdint.h>
#include <stdio.h>
#include <vector>

class BSoundPlayer;

class AudioOut {
public:
	AudioOut();
	~AudioOut();

	void Push(const int16_t* pcm, size_t count, int rate); // any thread
	void Clear();
	void SetGain(float gain);
	float TakePeak(); // peak of what was played since the last call, 0..1

private:
	static void PlayProc(void* cookie, void* buffer, size_t size,
		const media_raw_audio_format& format);
	void Fill(float* out, size_t frames, int channels);
	void Log(bigtime_t now);
	size_t Frames(double seconds) const { return (size_t)(seconds * fOutRate); }

	BSoundPlayer* fPlayer;
	BLocker fLock;
	std::vector<float> fRing;
	size_t fRead, fCount;
	double fOutRate;
	bool fPrefill;
	// resampler state
	int fInRate;
	double fPhase;
	float fPrev;
	float fGain, fPeak;
	std::vector<float> fScratch;
	// jitter buffer
	double fTarget;          // s
	double fAvgFill;         // s, smoothed
	double fCorrection;      // resampling step factor, 1 +- 0.005
	float fLast;             // last sample played, for the fade out
	size_t fFadeIn;          // samples of fade-in left
	bigtime_t fLastUnderrun;
	bool fStarted;           // has played since the last Clear
	// statistics
	struct {
		uint64_t underruns, trims, silent;
	} fStats;
	FILE* fLog;
	bigtime_t fLogNext, fLastFill, fMaxGap, fLogStart;
	double fMinFill, fMaxFill;
	uint64_t fLogPushed, fLogPlayed;
};

#endif
