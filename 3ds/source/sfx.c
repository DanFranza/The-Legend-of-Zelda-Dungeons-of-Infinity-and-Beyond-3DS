#include "sfx.h"
#include <math.h>

typedef struct { float f0, f1; int ms; int noise; float vol; } Voice;

/* Fallback used when romfs:/audio.bin is missing: a pitch sweep (square or noise) with a linear
   fade-out. Effects past the table stay silent. */
static const Voice VOICES[SFX_STAIRS + 1] = {
	[SFX_SWORD] = { 900, 400, 110, 1, 0.25f },
	[SFX_HIT] = { 300, 120, 90, 0, 0.30f },
	[SFX_KILL] = { 500, 80, 220, 1, 0.30f },
	[SFX_HURT] = { 220, 90, 260, 0, 0.35f },
	[SFX_PICKUP] = { 880, 1760, 120, 0, 0.25f },
	[SFX_BREAK] = { 400, 100, 180, 1, 0.30f },
	[SFX_CHEST] = { 660, 1320, 320, 0, 0.25f },
	[SFX_DIE] = { 440, 55, 480, 0, 0.35f },
	[SFX_STAIRS] = { 330, 990, 400, 0, 0.25f },
};

int sfx_synth(int id, int16_t *out)
{
	if (id < 0 || id > SFX_STAIRS) return 0;
	const Voice *v = &VOICES[id];
	int n = SFX_RATE * v->ms / 1000;
	if (n > SFX_MAX_SAMPLES) n = SFX_MAX_SAMPLES;
	float phase = 0;
	uint32_t seed = 12345u + (uint32_t)id * 7919u;
	for (int i = 0; i < n; i++) {
		float k = (float)i / (float)n, f = v->f0 + (v->f1 - v->f0) * k;
		phase += f / SFX_RATE;
		phase -= floorf(phase);
		float s;
		if (v->noise) {
			seed = seed * 1664525u + 1013904223u;
			s = ((seed >> 16) & 0xFF) / 127.5f - 1.0f;
		} else {
			s = phase < 0.5f ? 1.0f : -1.0f;
		}
		out[i] = (int16_t)(s * v->vol * (1.0f - k) * 32767.0f);
	}
	return n;
}
