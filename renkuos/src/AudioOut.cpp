#include "AudioOut.h"

#include <Autolock.h>
#include <SoundPlayer.h>

#include <cmath>
#include <cstring>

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
	fPeak(0)
{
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
	fRing.resize((size_t)(fOutRate * 4));
}

AudioOut::~AudioOut()
{
	fPlayer->Stop();
	delete fPlayer;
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
	// linear interpolation to the output rate; position -1 is the previous block's last sample
	double step = rate / fOutRate;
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

	size_t cap = fRing.size();
	for (size_t i = 0; i < fScratch.size(); i++) {
		if (fCount == cap) { fRead = (fRead + 1) % cap; fCount--; }
		fRing[(fRead + fCount) % cap] = fScratch[i];
		fCount++;
	}
	// too much latency built up (network burst): keep the newest 0.3 s
	size_t keep = (size_t)(fOutRate * 0.3);
	if (fCount > (size_t)(fOutRate * 1.5)) {
		fRead = (fRead + fCount - keep) % cap;
		fCount = keep;
	}
}

void
AudioOut::Clear()
{
	BAutolock lock(fLock);
	fRead = fCount = 0;
	fPrefill = true;
	fInRate = 0;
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
	if (fPrefill && fCount >= (size_t)(fOutRate * 0.3))
		fPrefill = false;
	size_t cap = fRing.size();
	for (size_t i = 0; i < frames; i++) {
		float v = 0;
		if (!fPrefill && fCount > 0) {
			v = fRing[fRead] * fGain;
			fRead = (fRead + 1) % cap;
			fCount--;
			if (v > 1) v = 1;
			if (v < -1) v = -1;
			if (std::fabs(v) > fPeak) fPeak = std::fabs(v);
		}
		for (int c = 0; c < channels; c++)
			out[i * channels + c] = v;
	}
	if (fCount == 0)
		fPrefill = true; // underrun: rebuild the buffer before playing on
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
