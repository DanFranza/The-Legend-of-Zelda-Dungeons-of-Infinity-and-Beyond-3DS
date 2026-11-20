#ifndef AUDIOPACK_H
#define AUDIOPACK_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define AUDIOPACK_MAX 96

typedef struct {
	FILE *file;
	int sfx, music;
	struct { uint32_t rate, samples, offset; } e[AUDIOPACK_MAX];
} AudioPack;

/* Opens a pack written by tools/export_audio.py. Every entry is validated against the file size. */
bool audiopack_open(AudioPack *p, const char *path);
void audiopack_close(AudioPack *p);
/* Entry numbers run through the effects first, then the music tracks. */
int audiopack_count(const AudioPack *p);
/* Reads the whole entry into `out` (room for p->e[i].samples int16 values). */
bool audiopack_read(const AudioPack *p, int index, int16_t *out);

#endif
