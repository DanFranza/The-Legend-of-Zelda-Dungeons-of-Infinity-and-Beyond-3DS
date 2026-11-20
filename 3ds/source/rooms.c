#include "rooms.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static RoomData *g_rooms;
static int g_count;

static uint16_t rd16(const uint8_t **p) { uint16_t v = (*p)[0] | ((*p)[1] << 8); *p += 2; return v; }

void rooms_free(void)
{
	free(g_rooms);
	g_rooms = NULL;
	g_count = 0;
}

bool rooms_load(const char *path)
{
	rooms_free();
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size < 8 || size > (4 << 20)) { fclose(f); return false; }
	uint8_t *buf = malloc(size);
	if (!buf || fread(buf, 1, size, f) != (size_t)size) { free(buf); fclose(f); return false; }
	fclose(f);

	const uint8_t *p = buf, *end = buf + size;
	bool ok = memcmp(p, "DOIR", 4) == 0;
	p += 4;
	ok = ok && rd16(&p) == 1;
	int count = ok ? rd16(&p) : 0;
	RoomData *rooms = ok && count > 0 ? calloc(count, sizeof *rooms) : NULL;
	ok = ok && rooms;
	for (int i = 0; ok && i < count; i++) {
		RoomData *r = &rooms[i];
		if (end - p < 8 + ROWS * COLS * 3 + 2) { ok = false; break; }
		for (int d = 0; d < 4; d++) r->nbr[d] = (int16_t)rd16(&p);
		memcpy(r->solid, p, ROWS * COLS);
		p += ROWS * COLS;
		for (int y = 0; y < ROWS; y++)
			for (int x = 0; x < COLS; x++) r->tiles[y][x] = rd16(&p);
		r->ninst = rd16(&p);
		if (r->ninst > MAX_INST || end - p < r->ninst * 6) { ok = false; break; }
		for (int k = 0; k < r->ninst; k++) {
			r->inst[k].type = rd16(&p);
			r->inst[k].x = (int16_t)rd16(&p);
			r->inst[k].y = (int16_t)rd16(&p);
		}
		for (int d = 0; d < 4; d++)
			if (r->nbr[d] >= count) { ok = false; break; }
	}
	free(buf);
	if (!ok) { free(rooms); return false; }
	g_rooms = rooms;
	g_count = count;
	return true;
}

int rooms_count(void) { return g_count; }

const RoomData *rooms_get(int index)
{
	return index >= 0 && index < g_count ? &g_rooms[index] : NULL;
}
