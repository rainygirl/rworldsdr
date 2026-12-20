#ifndef WEBSDR_AUDIO_OUT_H
#define WEBSDR_AUDIO_OUT_H

// Mono PCM from the receiver -> BSoundPlayer, through a jitter buffer
// (0.3 s before playing, trimmed back when it grows past 1.5 s).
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
	// statistics
	FILE* fLog;
	uint64_t fUnderruns, fTrims, fSilent, fLogPushed, fLogPlayed;
	bigtime_t fLogNext, fLogStart, fLastFill, fMaxGap;
	double fMinFill, fMaxFill;
};

#endif
