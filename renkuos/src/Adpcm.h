#ifndef WEBSDR_ADPCM_H
#define WEBSDR_ADPCM_H

// IMA ADPCM as OpenWebRX and KiwiSDR use it (port of the page's adpcm.js).

#include <stdint.h>
#include <vector>

static const int kAdpcmIndex[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
static const int kAdpcmStep[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
	50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371,
	408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
	2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
	10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };

class Adpcm {
public:
	Adpcm() { Reset(); }
	void Reset() { si = 0; pred = 0; step = 0; sync = 0; phase = 0; sbi = 0; cnt = 0; }

	int16_t Nibble(int n)
	{
		si += kAdpcmIndex[n];
		if (si < 0) si = 0;
		if (si > 88) si = 88;
		int d = step >> 3;
		if (n & 1) d += step >> 2;
		if (n & 2) d += step >> 1;
		if (n & 4) d += step;
		if (n & 8) d = -d;
		pred += d;
		if (pred < -32768) pred = -32768;
		if (pred > 32767) pred = 32767;
		step = kAdpcmStep[si];
		return (int16_t)pred;
	}

	// plain stream (OpenWebRX FFT, KiwiSDR audio)
	void Decode(const uint8_t* b, size_t n, std::vector<int16_t>& out)
	{
		out.resize(n * 2);
		for (size_t i = 0; i < n; i++) {
			out[2 * i] = Nibble(b[i] & 15);
			out[2 * i + 1] = Nibble(b[i] >> 4);
		}
	}

	// OpenWebRX audio: "SYNC" + int16 index + int16 predictor every 1000 bytes
	void DecodeSync(const uint8_t* b, size_t n, std::vector<int16_t>& out)
	{
		out.clear();
		out.reserve(n * 2);
		for (size_t i = 0; i < n; i++) {
			if (phase == 0) {
				if (b[i] != (uint8_t)"SYNC"[sync++]) sync = 0;
				if (sync == 4) { sbi = 0; phase = 1; }
			} else if (phase == 1) {
				sb[sbi++] = b[i];
				if (sbi == 4) {
					si = (int16_t)(sb[0] | (sb[1] << 8));
					pred = (int16_t)(sb[2] | (sb[3] << 8));
					cnt = 1000;
					phase = 2;
				}
			} else {
				out.push_back(Nibble(b[i] & 15));
				out.push_back(Nibble(b[i] >> 4));
				if (cnt-- == 0) { sync = 0; phase = 0; }
			}
		}
	}

	int si, pred, step;

private:
	int sync, phase, sbi, cnt;
	uint8_t sb[4];
};

#endif
