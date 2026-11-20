#include "audiopack.h"
#include <string.h>

static bool rd16(FILE *f, uint16_t *v)
{
	uint8_t b[2];
	if (fread(b, 1, 2, f) != 2) return false;
	*v = (uint16_t)(b[0] | b[1] << 8);
	return true;
}

static bool rd32(FILE *f, uint32_t *v)
{
	uint8_t b[4];
	if (fread(b, 1, 4, f) != 4) return false;
	*v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
	return true;
}

bool audiopack_open(AudioPack *p, const char *path)
{
	memset(p, 0, sizeof *p);
	p->file = fopen(path, "rb");
	if (!p->file) return false;
	char magic[4];
	uint16_t version, nsfx, nmusic, pad;
	if (fseek(p->file, 0, SEEK_END) != 0) goto fail;
	long size = ftell(p->file);
	rewind(p->file);
	if (fread(magic, 1, 4, p->file) != 4 || memcmp(magic, "DOIA", 4) != 0) goto fail;
	if (!rd16(p->file, &version) || version != 1 || !rd16(p->file, &nsfx) || !rd16(p->file, &nmusic) || !rd16(p->file, &pad)) goto fail;
	if (nsfx + nmusic > AUDIOPACK_MAX) goto fail;
	p->sfx = nsfx;
	p->music = nmusic;
	for (int i = 0; i < nsfx + nmusic; i++) {
		if (!rd32(p->file, &p->e[i].rate) || !rd32(p->file, &p->e[i].samples) || !rd32(p->file, &p->e[i].offset)) goto fail;
		if (p->e[i].rate < 4000 || p->e[i].rate > 48000) goto fail;
		if ((uint64_t)p->e[i].offset + (uint64_t)p->e[i].samples * 2 > (uint64_t)size) goto fail;
	}
	return true;
fail:
	audiopack_close(p);
	return false;
}

void audiopack_close(AudioPack *p)
{
	if (p->file) fclose(p->file);
	memset(p, 0, sizeof *p);
}

int audiopack_count(const AudioPack *p) { return p->sfx + p->music; }

bool audiopack_read(const AudioPack *p, int i, int16_t *out)
{
	if (!p->file || i < 0 || i >= audiopack_count(p)) return false;
	if (fseek(p->file, (long)p->e[i].offset, SEEK_SET) != 0) return false;
	size_t n = p->e[i].samples;
	/* Samples are stored little endian; the console and the host test machines are too. */
	return fread(out, 2, n, p->file) == n;
}
