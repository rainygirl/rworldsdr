#include "AudioOut.h"

#include <Autolock.h>
#include <OS.h>
#include <SoundPlayer.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

// The jitter buffer's target, in seconds: where it starts, how far an
// underrun raises it, and its limit. A virtual machine's sound card takes
// its buffers in bursts, so 0.3 s (what this used to keep) ran dry there.
static const double kTargetStart = 0.6;
static const double kTargetStep = 0.2;
static const double kTargetMax = 1.2;
// a stretch without underruns after which the target comes down a step
static const bigtime_t kTargetRelax = 120000000;
// The resampler runs at most this much faster or slower than the nominal
// ratio, to bring the buffer back to its target: inaudible, and enough for
// clocks a few tenths of a percent apart.
static const double kMaxCorrection = 0.005;
// how quickly the fill level the correction follows reacts, in seconds
static const double kFillSmoothing = 4.0;
// beyond the target by this much (a burst after the network stalled), the
// oldest audio is dropped down to the target
static const double kTrimExcess = 1.0;
static const double kFadeIn = 0.02, kFadeOut = 0.01, kCrossfade = 0.01;

AudioOut::AudioOut()
	:
	fPlayer(NULL),
	fLock("audio ring"),
	fRead(0),
	fCount(0),
	fOutRate(48000),
	fPrefill(true),
	fInRate(0),
	fPhase(0),
	fPrev(0),
	fGain(1),
	fPeak(0),
	fTarget(kTargetStart),
	fAvgFill(0),
	fCorrection(1),
	fLast(0),
	fFadeIn(0),
	fLastUnderrun(0),
	fStarted(false),
	fLog(NULL),
	fLogNext(0),
	fLastFill(0),
	fMaxGap(0),
	fLogStart(0),
	fMinFill(1e9),
	fMaxFill(0),
	fLogPushed(0),
	fLogPlayed(0)
{
	memset(&fStats, 0, sizeof(fStats));
	const char* log = getenv("RWORLDSDR_AUDIO_LOG");
	if (log != NULL && log[0] != '\0' && strcmp(log, "0") != 0) {
		fLog = strcmp(log, "1") == 0 ? stderr : fopen(log, "a");
		if (fLog != NULL)
			setvbuf(fLog, NULL, _IOLBF, 0);
	}

	media_raw_audio_format format = media_raw_audio_format::wildcard;
	format.frame_rate = 48000;
	format.channel_count = 2;
	format.format = media_raw_audio_format::B_AUDIO_FLOAT;
	format.byte_order = B_MEDIA_HOST_ENDIAN;
	format.buffer_size = 2048 * sizeof(float);
	fPlayer = new BSoundPlayer(&format, "WebSDR", PlayProc, NULL, this);
	if (fPlayer->InitCheck() == B_OK) {
		fOutRate = fPlayer->Format().frame_rate > 0 ? fPlayer->Format().frame_rate : 48000;
		fPlayer->Start();
		fPlayer->SetHasData(true);
	}
	fRing.resize(Frames(4));
}

AudioOut::~AudioOut()
{
	fPlayer->Stop();
	delete fPlayer;
	if (fLog != NULL && fLog != stderr)
		fclose(fLog);
}

void
AudioOut::Push(const int16_t* pcm, size_t count, int rate)
{
	if (count == 0 || rate <= 0)
		return;
	BAutolock lock(fLock);
	if (rate != fInRate) {
		fInRate = rate;
		fPhase = 0;
		fPrev = 0;
	}
	// linear interpolation to the output rate, a little faster or slower to
	// keep the buffer at its target; position -1 is the previous block's
	// last sample
	double step = rate / fOutRate * fCorrection;
	fScratch.clear();
	for (;;) {
		double pos = fPhase - 1;
		if (pos >= (double)count - 1)
			break;
		int i = (int)std::floor(pos);
		float a = i < 0 ? fPrev : pcm[i] / 32768.0f;
		float b = pcm[i + 1] / 32768.0f;
		fScratch.push_back(a + (b - a) * (float)(pos - i));
		fPhase += step;
	}
	fPhase -= count;
	fPrev = pcm[count - 1] / 32768.0f;
	fLogPushed += count;

	size_t cap = fRing.size();
	for (size_t i = 0; i < fScratch.size(); i++) {
		if (fCount == cap) { fRead = (fRead + 1) % cap; fCount--; }
		fRing[(fRead + fCount) % cap] = fScratch[i];
		fCount++;
	}
	// far too much built up (the network stalled, then delivered it all at
	// once): drop the oldest down to the target, crossfading from what was
	// next to play into what is next now
	size_t keep = Frames(fTarget);
	if (!fPrefill && fCount > Frames(fTarget + kTrimExcess)) {
		size_t from = fRead, to = (fRead + fCount - keep) % cap;
		size_t n = std::min(Frames(kCrossfade), keep);
		for (size_t i = 0; i < n; i++) {
			float w = (float)(i + 1) / (n + 1);
			float& s = fRing[(to + i) % cap];
			s = fRing[(from + i) % cap] * (1 - w) + s * w;
		}
		fRead = to;
		fCount = keep;
		fStats.trims++;
	}
}

void
AudioOut::Clear()
{
	BAutolock lock(fLock);
	fRead = fCount = 0;
	fPrefill = true;
	fStarted = false;
	fInRate = 0;
	fAvgFill = 0;
	fCorrection = 1;
	fLast = 0;
}

void
AudioOut::SetGain(float gain)
{
	BAutolock lock(fLock);
	fGain = gain;
}

float
AudioOut::TakePeak()
{
	BAutolock lock(fLock);
	float p = fPeak;
	fPeak = 0;
	return p;
}

void
AudioOut::Fill(float* out, size_t frames, int channels)
{
	BAutolock lock(fLock);
	bigtime_t now = system_time();
	if (fLastFill > 0 && now - fLastFill > fMaxGap)
		fMaxGap = now - fLastFill;
	fLastFill = now;

	double fill = fCount / fOutRate;
	if (fill < fMinFill) fMinFill = fill;
	if (fill > fMaxFill) fMaxFill = fill;
	if (fPrefill && fCount >= Frames(fTarget)) {
		fPrefill = false;
		fStarted = true;
		fFadeIn = Frames(kFadeIn);
		fAvgFill = fill;
		fLastUnderrun = fLastUnderrun > 0 ? fLastUnderrun : now;
	}

	size_t n = 0;
	if (!fPrefill) {
		// the correction follows the smoothed fill level: a buffer above
		// its target is played down a little faster, one below it slower
		double a = std::min(1.0, frames / fOutRate / kFillSmoothing);
		fAvgFill += (fill - fAvgFill) * a;
		double c = (fAvgFill - fTarget) / fTarget * 2 * kMaxCorrection;
		fCorrection = 1 + std::max(-kMaxCorrection, std::min(kMaxCorrection, c));
		n = std::min(frames, fCount);
		// a long stretch without underruns: try a shorter delay again
		if (fTarget > kTargetStart && now - fLastUnderrun > kTargetRelax) {
			fTarget = std::max(kTargetStart, fTarget - kTargetStep / 2);
			fLastUnderrun = now;
		}
	}
	size_t cap = fRing.size();
	size_t fadeOut = n < frames ? std::min(n, Frames(kFadeOut)) : 0;
	size_t i = 0;
	for (; i < n; i++) {
		float v = fRing[fRead];
		fRead = (fRead + 1) % cap;
		fCount--;
		if (fFadeIn > 0) {
			v *= 1 - (float)fFadeIn / Frames(kFadeIn);
			fFadeIn--;
		}
		if (fadeOut > 0 && i >= n - fadeOut)
			v *= (float)(n - i) / (fadeOut + 1);
		fLast = v;
		v *= fGain;
		if (v > 1) v = 1;
		if (v < -1) v = -1;
		if (std::fabs(v) > fPeak) fPeak = std::fabs(v);
		for (int c = 0; c < channels; c++)
			out[i * channels + c] = v;
	}
	// what was not there: silence, reached from the last sample played
	// without a click when the buffer ran dry exactly at a buffer's start
	size_t ramp = fadeOut == 0 && fLast != 0 ? std::min(frames - i, (size_t)64) : 0;
	for (size_t r = 0; i < frames; i++, r++) {
		float v = r < ramp ? fLast * fGain * (float)(ramp - r) / (ramp + 1) : 0;
		for (int c = 0; c < channels; c++)
			out[i * channels + c] = v;
	}
	if (n < frames)
		fLast = 0;
	fLogPlayed += frames;
	if (n < frames)
		fStats.silent += frames - n;
	if (!fPrefill && n < frames) {
		// underrun: wait for a deeper buffer before playing on
		fPrefill = true;
		fStats.underruns++;
		fTarget = std::min(kTargetMax, fTarget + kTargetStep);
		fLastUnderrun = now;
	}
	if (fLog != NULL)
		Log(now);
}

void
AudioOut::Log(bigtime_t now)
{
	if (fLogNext == 0) {
		fLogNext = now + 10000000;
		fLogStart = now;
		return;
	}
	if (now < fLogNext)
		return;
	double secs = (now - fLogStart) / 1e6;
	fprintf(fLog, "rworldsdr audio: fill %.2f s (%.2f..%.2f) target %.2f s"
		" correction %+.0f ppm in %.0f/s out %.0f/s longest wait %.0f ms"
		" underruns %llu trims %llu silent %.2f s\n",
		fCount / fOutRate, fMinFill > 1e8 ? 0 : fMinFill, fMaxFill, fTarget,
		(fCorrection - 1) * 1e6, fLogPushed / secs, fLogPlayed / secs,
		fMaxGap / 1000.0, (unsigned long long)fStats.underruns,
		(unsigned long long)fStats.trims, fStats.silent / fOutRate);
	fLogNext = now + 10000000;
	fLogStart = now;
	fLogPushed = fLogPlayed = 0;
	fMaxGap = 0;
	fMinFill = 1e9;
	fMaxFill = 0;
}

void
AudioOut::PlayProc(void* cookie, void* buffer, size_t size,
	const media_raw_audio_format& format)
{
	AudioOut* self = (AudioOut*)cookie;
	int channels = format.channel_count > 0 ? format.channel_count : 2;
	if (format.format == media_raw_audio_format::B_AUDIO_FLOAT) {
		self->Fill((float*)buffer, size / (sizeof(float) * channels), channels);
	} else if (format.format == media_raw_audio_format::B_AUDIO_SHORT) {
		size_t frames = size / (sizeof(int16) * channels);
		std::vector<float> tmp(frames * channels);
		self->Fill(&tmp[0], frames, channels);
		int16* o = (int16*)buffer;
		for (size_t i = 0; i < tmp.size(); i++)
			o[i] = (int16)(tmp[i] * 32767);
	} else
		memset(buffer, 0, size);
}
