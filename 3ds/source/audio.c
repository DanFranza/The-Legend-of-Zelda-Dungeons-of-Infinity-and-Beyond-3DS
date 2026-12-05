#include "audio.h"
#include "audiopack.h"
#include "sfx.h"
#include <3ds.h>
#include <string.h>

#define SFX_CHANNELS 8
#define LOOP_CHANNEL 19
#define MUSIC_CHANNEL 20
#define SFX_FALLBACK_TOTAL (SFX_COUNT * SFX_MAX_SAMPLES)

static bool g_ready;
static AudioPack g_pack;
static bool g_has_pack;
static int16_t *g_bank;
static const int16_t *g_pcm[SFX_COUNT];
static uint32_t g_len[SFX_COUNT], g_rate[SFX_COUNT];
static ndspWaveBuf g_buf[SFX_CHANNELS], g_music_buf, g_intro_buf, g_loop_buf;
static int16_t *g_music, *g_intro, *g_loop_pcm;
static AudioStatus g_status = AUDIO_OFF;
static int g_loop_track = MUS_NONE, g_loop_cached = MUS_NONE;
static uint32_t g_loop_samples, g_loop_rate;
static int g_track = MUS_NONE, g_next_channel, g_sfx_vol = 10, g_music_vol = 10;

/* A failed PCM allocation/read must not be repeated on every video frame.
   A different request is tried immediately; the same one retries after 2s. */
typedef struct { int track; u64 until; } AudioRetry;
static AudioRetry g_music_retry={MUS_NONE,0},g_loop_retry={MUS_NONE,0};
static bool retry_allowed(const AudioRetry *r,int track)
{
	return r->track!=track || osGetTime()>=r->until;
}
static void retry_failed(AudioRetry *r,int track)
{
	r->track=track;r->until=osGetTime()+2000;
}

static float g_music_gain = 1.0f; /* the music channel's fade, 0 to 1 */
static float g_loop_gain = 1.0f; /* the loop channel's gain: the rain's, 1 for the claw machine's motor */

static void set_mix(int ch, int vol)
{
	float mix[12] = { 0 };
	mix[0] = mix[1] = vol / 10.0f * (ch == MUSIC_CHANNEL ? g_music_gain : ch == LOOP_CHANNEL ? g_loop_gain : 1.0f);
	ndspChnSetMix(ch, mix);
}

static bool load_pack_effects(void)
{
	if (!g_has_pack || g_pack.sfx != SFX_COUNT || g_pack.music != MUS_COUNT) return false;
	size_t total = 0;
	for (int i = 0; i < SFX_COUNT; i++) total += g_pack.e[i].samples;
	g_bank = linearAlloc(total * sizeof(int16_t));
	if (!g_bank) return false;
	size_t at = 0;
	for (int i = 0; i < SFX_COUNT; i++) {
		if (!audiopack_read(&g_pack, i, g_bank + at)) { linearFree(g_bank); g_bank = NULL; return false; }
		g_pcm[i] = g_bank + at;
		g_len[i] = g_pack.e[i].samples;
		g_rate[i] = g_pack.e[i].rate;
		at += g_len[i];
	}
	DSP_FlushDataCache(g_bank, total * sizeof(int16_t));
	return true;
}

static bool load_synth_effects(void)
{
	g_bank = linearAlloc(SFX_FALLBACK_TOTAL * sizeof(int16_t));
	if (!g_bank) return false;
	for (int i = 0; i < SFX_COUNT; i++) {
		int16_t *at = g_bank + (size_t)i * SFX_MAX_SAMPLES;
		g_pcm[i] = at;
		g_len[i] = (uint32_t)sfx_synth(i, at);
		g_rate[i] = SFX_RATE;
	}
	DSP_FlushDataCache(g_bank, SFX_FALLBACK_TOTAL * sizeof(int16_t));
	return true;
}

AudioStatus audio_status(void) { return g_status; }

int audio_intro_of(int track)
{
	switch (track) {
	case MUS_TITLE: return MUS_TITLE_INTRO;
	case MUS_START: return MUS_START_INTRO;
	case MUS_CASTLE: return MUS_CASTLE_INTRO;
	case MUS_CAVE: return MUS_CAVE_INTRO;
	case MUS_BOSS: return MUS_BOSS_INTRO;
	case MUS_FINAL: return MUS_FINAL_INTRO;
	default: return MUS_NONE;
	}
}

void audio_init(void)
{
	if (R_FAILED(ndspInit())) { g_status = AUDIO_NO_DSP; return; }
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	g_has_pack = audiopack_open(&g_pack, "romfs:/audio.bin");
	bool full = load_pack_effects();
	if (!full && !load_synth_effects()) { ndspExit(); g_status = AUDIO_NO_DSP; return; }
	g_status = full ? AUDIO_OK : g_has_pack ? AUDIO_BAD_PACK : AUDIO_NO_PACK;
	for (int i = 0; i <= MUSIC_CHANNEL; i++) { ndspChnReset(i); ndspChnSetInterp(i, NDSP_INTERP_LINEAR); ndspChnSetFormat(i, NDSP_FORMAT_MONO_PCM16); }
	g_ready = true;
}

void audio_play(int sfx)
{
	if (!g_ready || sfx < 0 || sfx >= SFX_COUNT || !g_len[sfx]) return;
	int ch = -1;
	for (int i = 0; i < SFX_CHANNELS && ch < 0; i++)
		if (!ndspChnIsPlaying(i)) ch = i;
	if (ch < 0) { ch = g_next_channel; g_next_channel = (g_next_channel + 1) % SFX_CHANNELS; }
	ndspChnWaveBufClear(ch);
	memset(&g_buf[ch], 0, sizeof g_buf[ch]);
	g_buf[ch].data_vaddr = g_pcm[sfx];
	g_buf[ch].nsamples = g_len[sfx];
	ndspChnSetRate(ch, (float)g_rate[sfx]);
	set_mix(ch, g_sfx_vol);
	ndspChnWaveBufAdd(ch, &g_buf[ch]);
}

static void stop_music(void)
{
	ndspChnWaveBufClear(MUSIC_CHANNEL);
	if (g_music) { linearFree(g_music); g_music = NULL; }
	if (g_intro) { linearFree(g_intro); g_intro = NULL; }
	g_track = MUS_NONE;
}

/* Loads pack track `track` into linear memory; NULL when it cannot. */
static int16_t *load_track(int track)
{
	int index = g_pack.sfx + track;
	size_t bytes = (size_t)g_pack.e[index].samples * sizeof(int16_t);
	int16_t *pcm = linearAlloc(bytes);
	if (!pcm) return NULL;
	if (!audiopack_read(&g_pack, index, pcm)) { linearFree(pcm); return NULL; }
	DSP_FlushDataCache(pcm, bytes);
	return pcm;
}

void audio_music(int track)
{
	if (!g_ready) return;
	if(track==MUS_NONE){
		g_music_retry=(AudioRetry){MUS_NONE,0};
		if(g_track!=MUS_NONE)stop_music();
		return;
	}
	/* The queued loop no longer needs the one-shot introduction once
	   NDSP has returned its buffer. Do this even if the song is unchanged. */
	if (g_intro && g_intro_buf.status == NDSP_WBUF_DONE) {
		linearFree(g_intro); g_intro = NULL;
	}
	if (track == g_track) return;
	if(!retry_allowed(&g_music_retry,track))return;
	stop_music();
	if (!g_has_pack || track < 0 || track >= MUS_COUNT || g_pack.music != MUS_COUNT) {
		g_music_retry=(AudioRetry){MUS_NONE,0};return;
	}
	int index = g_pack.sfx + track, intro = audio_intro_of(track);
	g_music = load_track(track);
	if (!g_music) {retry_failed(&g_music_retry,track);return;}
	g_music_retry=(AudioRetry){MUS_NONE,0};
	if (intro != MUS_NONE) g_intro = load_track(intro);
	ndspChnSetRate(MUSIC_CHANNEL, (float)g_pack.e[index].rate);
	set_mix(MUSIC_CHANNEL, g_music_vol);
	if (g_intro) {
		memset(&g_intro_buf, 0, sizeof g_intro_buf);
		g_intro_buf.data_vaddr = g_intro;
		g_intro_buf.nsamples = g_pack.e[g_pack.sfx + intro].samples;
		ndspChnWaveBufAdd(MUSIC_CHANNEL, &g_intro_buf);
	}
	memset(&g_music_buf, 0, sizeof g_music_buf);
	g_music_buf.data_vaddr = g_music;
	g_music_buf.nsamples = g_pack.e[index].samples;
	g_music_buf.looping = track != MUS_BOSS_DEFEATED && track != MUS_CRYSTALS && track != MUS_ENDING;
	ndspChnWaveBufAdd(MUSIC_CHANNEL, &g_music_buf);
	g_track = track;
}

void audio_loop_release(void)
{
	if (!g_ready) return;
	ndspChnWaveBufClear(LOOP_CHANNEL);
	if (g_loop_pcm) linearFree(g_loop_pcm);
	g_loop_pcm = NULL;
	g_loop_track = g_loop_cached = MUS_NONE;
	g_loop_retry=(AudioRetry){MUS_NONE,0};
}

void audio_loop(int track)
{
	if(track==MUS_NONE)g_loop_retry=(AudioRetry){MUS_NONE,0};
	if (!g_ready || track == g_loop_track) return;
	if(!retry_allowed(&g_loop_retry,track))return;
	ndspChnWaveBufClear(LOOP_CHANNEL);
	g_loop_track = MUS_NONE;
	if (!g_has_pack || track < 0 || track >= MUS_COUNT || g_pack.music != MUS_COUNT) return;
	if (g_loop_cached != track) {
		audio_loop_release();
		int index = g_pack.sfx + track;
		size_t bytes = (size_t)g_pack.e[index].samples * sizeof(int16_t);
		g_loop_pcm = linearAlloc(bytes);
		if (!g_loop_pcm) {retry_failed(&g_loop_retry,track);return;}
		if (!audiopack_read(&g_pack, index, g_loop_pcm)) { linearFree(g_loop_pcm); g_loop_pcm = NULL; retry_failed(&g_loop_retry,track);return; }
		DSP_FlushDataCache(g_loop_pcm, bytes);
		g_loop_cached = track;
		g_loop_samples = g_pack.e[index].samples;
		g_loop_rate = g_pack.e[index].rate;
	}
	memset(&g_loop_buf, 0, sizeof g_loop_buf);
	g_loop_buf.data_vaddr = g_loop_pcm;
	g_loop_buf.nsamples = g_loop_samples;
	g_loop_buf.looping = true;
	ndspChnSetRate(LOOP_CHANNEL, (float)g_loop_rate);
	set_mix(LOOP_CHANNEL, g_sfx_vol);
	ndspChnWaveBufAdd(LOOP_CHANNEL, &g_loop_buf);
	g_loop_track = track;
}

void audio_music_gain(float gain)
{
	gain = gain < 0 ? 0 : gain > 1 ? 1 : gain;
	if (gain == g_music_gain) return;
	g_music_gain = gain;
	if (g_ready && g_track != MUS_NONE) set_mix(MUSIC_CHANNEL, g_music_vol);
}

void audio_loop_gain(float gain)
{
	gain = gain < 0 ? 0 : gain > 1 ? 1 : gain;
	if (gain == g_loop_gain) return;
	g_loop_gain = gain;
	if (g_ready && g_loop_track != MUS_NONE) set_mix(LOOP_CHANNEL, g_sfx_vol);
}

void audio_set_volume(int sfx, int music)
{
	g_sfx_vol = sfx < 0 ? 0 : sfx > 10 ? 10 : sfx;
	g_music_vol = music < 0 ? 0 : music > 10 ? 10 : music;
	if (g_ready && g_track != MUS_NONE) set_mix(MUSIC_CHANNEL, g_music_vol);
	if (g_ready && g_loop_track != MUS_NONE) set_mix(LOOP_CHANNEL, g_sfx_vol);
}

void audio_exit(void)
{
	if (!g_ready) return;
	for (int i = 0; i < SFX_CHANNELS; i++) ndspChnWaveBufClear(i);
	stop_music();
	audio_loop_release();
	linearFree(g_bank);
	g_bank = NULL;
	if (g_has_pack) audiopack_close(&g_pack);
	ndspExit();
	g_ready = false;
	g_music_retry=(AudioRetry){MUS_NONE,0};
}
