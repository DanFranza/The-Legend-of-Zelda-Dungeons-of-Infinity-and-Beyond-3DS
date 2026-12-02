#include "dungeon.h"
#include "section_data.h"
#include "special_room_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CLASSES 8

static uint8_t *g_data;
static long g_size;
static int g_classes;
static int g_version;
static int g_count[MAX_CLASSES];
static uint32_t *g_offsets[MAX_CLASSES];

static uint32_t rng_next(uint32_t *s)
{
	uint32_t x = *s;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *s = x;
}

void dungeon_unload(void)
{
	for (int i = 0; i < MAX_CLASSES; i++) { free(g_offsets[i]); g_offsets[i] = NULL; g_count[i] = 0; }
	free(g_data);
	g_data = NULL;
	g_size = 0;
	g_classes = 0;
}

/* Walks the file once, checking every length, and records where each template starts. */
bool dungeon_load_memory(const uint8_t *data, long size)
{
	dungeon_unload();
	if (size < 7 || memcmp(data, "DOID", 4) != 0 || (data[4] != 1 && data[4] != 2 && data[4] != 3 && data[4] != 4 && data[4] != 5) || data[5] != 0) return false;
	int classes = data[6];
	int version = data[4];
	if (classes < 1 || classes > MAX_CLASSES) return false;
	long p = 7;
	uint32_t *offsets[MAX_CLASSES] = { 0 };
	int counts[MAX_CLASSES] = { 0 };
	for (int c = 0; c < classes; c++) {
		if (p + 2 > size) goto fail;
		int n = data[p] | (data[p + 1] << 8);
		p += 2;
		offsets[c] = malloc(sizeof(uint32_t) * (n ? n : 1));
		if (!offsets[c]) goto fail;
		counts[c] = n;
		for (int t = 0; t < n; t++) {
			offsets[c][t] = (uint32_t)p;
			if (p + 1 > size) goto fail;
			int rooms = data[p++];
			if (rooms < 1 || rooms > DUN_MAX_ROOMS) goto fail;
			for (int r = 0; r < rooms; r++) {
				const int room_bytes = version >= 5 ? 11 : version >= 3 ? 10 : version == 2 ? 9 : 7;
				if (p + room_bytes > size) goto fail;
				int gx = data[p], gy = data[p + 1], gw = data[p + 2], gh = data[p + 3], nd = data[p + 5];
				if ((gw != 1 && gw != 2) || (gh != 1 && gh != 2) || gx + gw > DUN_GRID || gy + gh > DUN_GRID ||
				    nd > DUN_MAX_DOORS) goto fail;
				if ((int8_t)data[p + 6] < -1 || (int8_t)data[p + 6] >= rooms) goto fail;
				if (version >= 2 && (data[p + 7] > 30 || data[p + 8] > 1)) goto fail;
				if (version >= 3 && data[p + 9] > 2) goto fail;
				if (version >= 5 && (int8_t)data[p + 10] < -1) goto fail;
				if (version >= 5 && (int8_t)data[p + 10] >= DUN_GRID * DUN_GRID) goto fail;
				p += room_bytes;
				const int door_bytes = version >= 4 ? 9 : 8;
				if (p + nd * door_bytes > size) goto fail;
				for (int k = 0; k < nd; k++) {
					const uint8_t *door = data + p + k * door_bytes;
					if (door[0] > 3 || (version >= 4 && (door[8] < 1 || door[8] > 24))) goto fail;
				}
				p += nd * door_bytes;
			}
		}
	}
	g_data = malloc(size);
	if (!g_data) goto fail;
	memcpy(g_data, data, size);
	g_size = size;
	g_classes = classes;
	g_version = version;
	for (int c = 0; c < classes; c++) { g_offsets[c] = offsets[c]; g_count[c] = counts[c]; }
	return true;
fail:
	for (int c = 0; c < MAX_CLASSES; c++) free(offsets[c]);
	return false;
}

bool dungeon_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size < 7 || size > (2 << 20)) { fclose(f); return false; }
	uint8_t *buf = malloc(size);
	bool ok = buf && fread(buf, 1, size, f) == (size_t)size && dungeon_load_memory(buf, size);
	free(buf);
	fclose(f);
	return ok;
}

int dungeon_template_count(int cls) { return cls >= 0 && cls < g_classes ? g_count[cls] : 0; }

int dungeon_class(int level)
{
	switch (level) {
	case 1: return 0;
	case 2: return 1;
	case 3: return 2;
	case 4: case 5: return 3;
	case 7: case 8: case 9: case 11: return 4;
	case 12: return 5;
	default: return 6; /* village, and the fixed levels 6, 10 and 13 */
	}
}

int dungeon_start_dir(int level) { return (level % 2 == 1 || level == 0) ? 1 : 2; }

bool dungeon_is_boss_level(int level) { return level == 3 || level == 7 || level == 11 || level == 13; }

static int fixed_template(int level)
{
	switch (level) {
	case 13: return 1;
	case 6: return 2;
	case 10: return 3;
	default: return 0;
	}
}

static int transformed_side(int side, int t)
{
	static const uint8_t map[8][4] = {
		{ SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM, SIDE_LEFT },
		{ SIDE_TOP, SIDE_LEFT, SIDE_BOTTOM, SIDE_RIGHT },
		{ SIDE_BOTTOM, SIDE_RIGHT, SIDE_TOP, SIDE_LEFT },
		{ SIDE_BOTTOM, SIDE_LEFT, SIDE_TOP, SIDE_RIGHT },
		{ SIDE_RIGHT, SIDE_BOTTOM, SIDE_LEFT, SIDE_TOP },
		{ SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM },
		{ SIDE_RIGHT, SIDE_TOP, SIDE_LEFT, SIDE_BOTTOM },
		{ SIDE_LEFT, SIDE_BOTTOM, SIDE_RIGHT, SIDE_TOP },
	};
	return map[t][side];
}

/* Transformations 1-3 mirror, 4-7 swap the axes (a rotation, optionally mirrored). */
static void transform_grid(int t, int x, int y, int w, int h, int *nx, int *ny, int *nw, int *nh)
{
	*nx = x; *ny = y; *nw = w; *nh = h;
	switch (t) {
	case 1: *nx = 8 - x - w; break;
	case 2: *ny = 8 - y - h; break;
	case 3: *nx = 8 - x - w; *ny = 8 - y - h; break;
	case 4: *nw = h; *nh = w; *ny = x; *nx = 8 - y - h; break;
	case 5: *nw = h; *nh = w; *nx = y; *ny = 8 - x - w; break;
	case 6: *nw = h; *nh = w; *nx = 8 - y - h; *ny = 8 - x - w; break;
	case 7: *nw = h; *nh = w; *nx = y; *ny = x; break;
	}
}

static void transform_point(int t, int w, int h, int x, int y, int *nx, int *ny)
{
	*nx = x; *ny = y;
	switch (t) {
	case 1: *nx = w - x; break;
	case 2: *ny = h - y; break;
	case 3: *nx = w - x; *ny = h - y; break;
	case 4: *nx = h - y; *ny = x; break;
	case 5: *nx = y; *ny = w - x; break;
	case 6: *nx = h - y; *ny = w - x; break;
	case 7: *nx = y; *ny = x; break;
	}
}

/* GetTransformedDoorPosition: the lower twelve slots follow the same permutation. */
static uint8_t transformed_position(int pos, int t)
{
	static const uint8_t map[8][12] = {
		{1,2,3,4,5,6,7,8,9,10,11,12}, {11,10,9,8,7,6,5,4,3,2,1,12},
		{5,4,3,2,1,12,11,10,9,8,7,6}, {7,8,9,10,11,12,1,2,3,4,5,6},
		{4,5,6,7,8,9,10,11,12,1,2,3}, {10,11,12,1,2,3,4,5,6,7,8,9},
		{2,1,12,11,10,9,8,7,6,5,4,3}, {8,7,6,5,4,3,2,1,12,11,10,9},
	};
	return map[t][(pos - 1) % 12] + (pos > 12 ? 12 : 0);
}

static bool usable(const DunDoor *door) { return door->status != DOOR_DISABLED && door->status != DOOR_SECRET; }

/* Boss levels: the stairs move into the boss arena that sits behind the exit door of the adjacent room. */
static void place_boss(Dungeon *d, int level, int start_dir)
{
	if (level == DUN_LEVELS) {
		if (d->nrooms > 1) d->boss_room = d->nrooms - 1;
		return;
	}
	if (d->exit_room < 0) return;
	DunRoom *adjacent = &d->rooms[d->exit_room];
	DunDoor *gate = NULL;
	for (int k = 0; k < adjacent->ndoors; k++)
		if (adjacent->doors[k].status == DOOR_EXIT && adjacent->doors[k].link >= 0) gate = &adjacent->doors[k];
	if (!gate || gate->link >= d->nrooms) return;
	DunRoom *arena = &d->rooms[gate->link];
	int exit_side = start_dir == 1 ? SIDE_TOP : SIDE_BOTTOM;
	DunDoor *stairs = NULL;
	for (int k = 0; k < arena->ndoors; k++) {
		DunDoor *door = &arena->doors[k];
		if (door->link == d->exit_room || door->status != DOOR_OPEN) continue;
		if (!stairs || (door->side == exit_side && stairs->side != exit_side)) stairs = door;
	}
	if (!stairs) return;
	d->boss_adjacent = d->exit_room;
	gate->status = DOOR_OPEN;
	for (int k = 0; k < arena->ndoors; k++) {
		DunDoor *door = &arena->doors[k];
		if (door != stairs && door->link != d->exit_room && door->status == DOOR_OPEN) door->status = DOOR_DISABLED;
	}
	stairs->status = DOOR_EXIT;
	stairs->link = -1;
	d->boss_room = gate->link;
	d->exit_room = gate->link;
}

bool dungeon_build(Dungeon *d, int level, int cls, int template_index, int transform)
{
	if (!g_data || cls < 0 || cls >= g_classes || template_index < 0 || template_index >= g_count[cls] ||
	    transform < 0 || transform > 7) return false;
	memset(d, 0, sizeof *d);
	memset(d->map, -1, sizeof d->map);
	d->level = level;
	d->cls = (uint8_t)cls;
	d->transform = (uint8_t)transform;
	d->template_index = template_index;
	d->entrance = d->exit_room = d->boss_room = d->boss_adjacent = -1;
	d->entrance_side = -1;

	const uint8_t *p = g_data + g_offsets[cls][template_index];
	d->nrooms = *p++;
	int sd = dungeon_start_dir(level);
	for (int i = 0; i < d->nrooms; i++) {
		DunRoom *r = &d->rooms[i];
		int gx = p[0], gy = p[1], gw = p[2], gh = p[3];
		r->special = p[4];
		r->ndoors = p[5];
		r->warp = (int8_t)p[6];
		r->section = g_version >= 2 ? SECTION_TRANSFORMS[transform][p[7]] : 0;
		r->section_wall = g_version >= 2 ? p[8] : 0;
		r->section_color = g_version >= 3 ? p[9] : 0;
		r->warp_cell = g_version >= 5 ? (int8_t)p[10] : -1;
		if (r->warp_cell >= 0) {
			int x, y, w, h;
			transform_grid(transform, r->warp_cell % DUN_GRID, r->warp_cell / DUN_GRID, 1, 1, &x, &y, &w, &h);
			r->warp_cell = (int8_t)(y * DUN_GRID + x);
		}
		p += g_version >= 5 ? 11 : g_version >= 3 ? 10 : g_version == 2 ? 9 : 7;
		int nx, ny, nw, nh;
		transform_grid(transform, gx, gy, gw, gh, &nx, &ny, &nw, &nh);
		r->gx = (uint8_t)nx; r->gy = (uint8_t)ny; r->gw = (uint8_t)nw; r->gh = (uint8_t)nh;
		for (int y = 0; y < nh; y++)
			for (int x = 0; x < nw; x++) d->map[ny + y][nx + x] = (int8_t)i;
		for (int k = 0; k < r->ndoors; k++, p += g_version >= 4 ? 9 : 8) {
			DunDoor *door = &r->doors[k];
			int px, py;
			/* data_d uses the top-left of the 32px door frame. Transform its centre. */
			transform_point(transform, gw * DUN_CELL, gh * DUN_CELL,
			    (p[4] | (p[5] << 8)) + 16, (p[6] | (p[7] << 8)) + 16, &px, &py);
			door->side = (uint8_t)transformed_side(p[0], transform);
			door->status = p[1];
			door->position = g_version >= 4 ? transformed_position(p[8], transform) : 0;
			door->lower = p[2];
			door->link = (int8_t)p[3];
			door->x = (uint16_t)px;
			door->y = (uint16_t)py;
			/* The entrance sits on the side facing the way the level descends; the other stairs are sealed. */
			if (door->status == DOOR_ENTRANCE && door->side != (sd == 1 ? SIDE_BOTTOM : SIDE_TOP)) door->status = DOOR_DISABLED;
			if (door->status == DOOR_EXIT && door->side != (sd == 1 ? SIDE_TOP : SIDE_BOTTOM)) door->status = DOOR_DISABLED;
			if (door->status == DOOR_ENTRANCE && d->entrance < 0) { d->entrance = i; d->entrance_side = (int8_t)door->side; }
			if (door->status == DOOR_EXIT && d->exit_room < 0) d->exit_room = i;
		}
	}
	/* Temporary connections for the central village rooms, whose open edges are stored
	   in the room templates rather than the dungeon's door list. */
	if (level == 6 && cls == 6 && template_index == 2 && transform == 0 && d->nrooms > 5) {
		static const int pairs[][4] = { {3, 4, SIDE_RIGHT, SIDE_LEFT}, {4, 5, SIDE_RIGHT, SIDE_LEFT}, {5, 2, SIDE_TOP, SIDE_BOTTOM} };
		for (unsigned i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
			for (int j = 0; j < 2; j++) {
				DunRoom *r = &d->rooms[pairs[i][j]];
				if (r->ndoors >= DUN_MAX_DOORS) return false;
				int side = pairs[i][2 + j];
				r->doors[r->ndoors++] = (DunDoor){ .side = side, .status = DOOR_OPEN, .link = pairs[i][1 - j], .x = side == SIDE_RIGHT ? r->gw * DUN_CELL - 16 : side == SIDE_LEFT ? 16 : 128, .y = side == SIDE_BOTTOM ? r->gh * DUN_CELL - 16 : side == SIDE_TOP ? 16 : 128 + DUN_Y_SHIFT };
			}
		}
	}
	if (dungeon_is_boss_level(level)) place_boss(d, level, sd);
	return d->entrance >= 0;
}

/* The Save Tent is class 6's fifth template. The original always builds it with the entrance on top (StartDir 2) and the level it
   follows only lends its theme. Its second door on top is sealed in the data; the port opens it as the way out. */
bool dungeon_build_tent(Dungeon *d, int level)
{
	if (!dungeon_build(d, 2, 6, 4, 0)) return false;
	d->level = level;
	DunRoom *r = &d->rooms[0];
	for (int k = 0; k < r->ndoors; k++)
		if (r->doors[k].status == DOOR_DISABLED && d->exit_room < 0) { r->doors[k].status = DOOR_EXIT; d->exit_room = 0; }
	return d->exit_room >= 0;
}

static uint32_t mix(uint32_t a, uint32_t b, uint32_t c)
{
	uint32_t h = a * 2654435761u ^ b * 40503u ^ c * 2246822519u;
	h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
	return h;
}

bool dungeon_room_secret(int kind) { return (kind >= ROOM_SECRET_TREASURE && kind <= ROOM_SECRET_GEM) || kind == ROOM_SECRET_RUPEE || kind == ROOM_SECRET_KINSTONE; }

bool dungeon_key_room(const DunRoom *room) { return room->special == 1 || room->special == 9; }


/* Match the actual door, including the height and position along the wall. */
static DunDoor *twin_door(Dungeon *d, int i, const DunDoor *from)
{
	if (from->link < 0 || from->link >= d->nrooms || from->link == i) return NULL;
	const DunRoom *r = &d->rooms[i];
	DunRoom *other = &d->rooms[from->link];
	const bool horiz = from->side == SIDE_TOP || from->side == SIDE_BOTTOM;
	const int pos = horiz ? r->gx * DUN_CELL + from->x : r->gy * DUN_CELL + from->y;
	for (int k = 0; k < other->ndoors; k++) {
		DunDoor *door = &other->doors[k];
		if (door->link != i || door->side != (from->side + 2) % 4 || door->lower != from->lower) continue;
		const int to_pos = horiz ? other->gx * DUN_CELL + door->x : other->gy * DUN_CELL + door->y;
		if (pos == to_pos) return door;
	}
	return NULL;
}

static bool optional_room(const Dungeon *d, int i)
{
	const DunRoom *r = &d->rooms[i];
	if (r->gw != 1 || r->gh != 1 || r->warp >= 0 || i == d->entrance || i == d->exit_room || i == d->boss_room) return false;
	for (int j = 0; j < d->nrooms; j++) {
		if (d->rooms[j].warp == i) return false;
		for (int k = 0; k < d->rooms[j].ndoors; k++) {
			const DunDoor *door = &d->rooms[j].doors[k];
			if (j == i && (door->status == DOOR_EXIT || door->status == DOOR_ENTRANCE)) return false;
			if (door->link == i && d->boss_room >= 0 && j == d->boss_room) return false;
			if (j == i && door->link == d->boss_room && d->boss_room >= 0) return false;
		}
	}
	return true;
}

static void door_cell(const DunRoom *r, const DunDoor *door, int *cx, int *cy);

static bool special_door_supported(int group, int pos)
{
	if (pos < 1 || pos > 24) return false;
	const uint32_t bit = 1u << (pos - 1);
	for (int i = SPECIAL_ROOM_OFFSETS[group]; i < SPECIAL_ROOM_OFFSETS[group + 1]; i++)
		for (int tr = 0; tr < 8; tr++) if (SPECIAL_ROOM_DOORS[i][tr] & bit) return true;
	return false;
}

/* The original class-8 draw differs for open and concealed doors. Only put
   templates with a compatible door into the draw. */
static int pick_special_kind(int level, int pos, bool hidden, bool allow_shop, bool allow_large, uint32_t h)
{
	const int weights[8] = { 0, !hidden && allow_shop ? (level == 3 ? 7 : 4) : 0, 0,
	    hidden ? 7 : (h >> 8) % 100 < 50 ? 3 : 0,
	    allow_large && (hidden || (h >> 16) % 100 < 45) ? 3 : 0,
	    4, hidden ? 3 : 2, level > 1 };
	static const int kinds[2][8] = {
	    { 0, ROOM_SHOP, 0, ROOM_OPEN_TREASURE, ROOM_OPEN_LARGE_TREASURE, ROOM_OPEN_RUPEE, ROOM_OPEN_GEM, ROOM_OPEN_KINSTONE },
	    { 0, 0, 0, ROOM_SECRET_TREASURE, ROOM_SECRET_LARGE_TREASURE, ROOM_SECRET_RUPEE, ROOM_SECRET_GEM, ROOM_SECRET_KINSTONE }
	};
	/* GameMaker shuffles the weighted subclass list, then walks it
	   until it finds a subclass with a compatible doorway. */
	int pool[32], n = 0;
	for (int k = 1; k < 8; k++) {
		const int weight = level == 10 ? (k == 6) : level == 6 ? (k == 3 || k == 5 || k == 6) : weights[k];
		for (int j = 0; j < weight; j++) pool[n++] = k;
	}
	uint32_t rng = h | 1u;
	for (int i = n - 1; i > 0; i--) {
		const int j = (int)(rng_next(&rng) % (uint32_t)(i + 1)), t = pool[i];
		pool[i] = pool[j]; pool[j] = t;
	}
	for (int i = 0; i < n; i++) if (special_door_supported(pool[i], pos)) return kinds[hidden][pool[i]];
	return ROOM_NORMAL;
}

void dungeon_place_specials(Dungeon *d, uint32_t seed)
{
	const int level = d->level;
	bool large_treasure = false, fairy = false, pond = false;
	int shops = 0;
	const int cap = (d->nrooms + 13) / 14;
	if (level < 1 || level >= DUN_LEVELS) return;
	if (level == 6 || level == 10) {
		const int x = level == 6 ? 6 : 7;
		const int room = d->map[1][x];
		if (room >= 0 && d->rooms[room].gx == x && d->rooms[room].gy == 1 && d->rooms[room].special == 5)
			d->rooms[room].kind = ROOM_OPEN_ZORA;
	}
	for (int i = 0; i < d->nrooms; i++) {
		DunRoom *r = &d->rooms[i];
		if (r->kind != ROOM_NORMAL || r->special != 5 || !optional_room(d, i) || r->ndoors != 1 || r->doors[0].status != DOOR_OPEN || r->doors[0].link < 0) continue;
		DunDoor *twin = twin_door(d, i, &r->doors[0]);
		if (!twin || twin->status != DOOR_OPEN) continue;
		uint32_t h = mix(seed, (uint32_t)level, (uint32_t)i + 1);
		const int pos = r->doors[0].position;
		/* The village treasury keeps its quest lock and fixed rewards. */
		if (level == 6 && r->gx == 3 && r->gy == 0) continue;
		/* The original reads the untransformed plan when flagging this candidate. */
		const bool pond_door = pos == transformed_position(6, d->transform) || pos == transformed_position(18, d->transform);
		const bool fairy_candidate = level != 1 && level != 6 && level != 10 &&
		    (!fairy || !pond) && pond_door && (h >> 8) % 100 < 60;
		if (fairy_candidate) {
			if (!fairy && ((h >> 23) & 1) && special_door_supported(0, pos)) {
				r->kind = ROOM_OPEN_FAIRY; fairy = true; continue;
			}
			if (!pond && special_door_supported(2, pos)) {
				r->kind = ROOM_OPEN_ZORA; pond = true; continue;
			}
		}
		const DunRoom *neighbour = &d->rooms[r->doors[0].link];
		int tx, ty;
		door_cell(neighbour, twin, &tx, &ty);
		const bool hidden = !fairy_candidate && (level == 6 || level == 10 || h % 100 < 65) &&
		    !dungeon_secret_door(d, tx, ty, twin->side, NULL);
		r->kind = pick_special_kind(level, pos, hidden, level > 1 && shops < cap, !large_treasure, h);
		if (hidden && dungeon_room_secret(r->kind)) {
			r->doors[0].status = DOOR_SECRET;
			twin->status = DOOR_SECRET;
		}
		large_treasure |= r->kind == ROOM_OPEN_LARGE_TREASURE || r->kind == ROOM_SECRET_LARGE_TREASURE;
		shops += r->kind == ROOM_SHOP;
	}
	if (level < 2 || level == 6 || level == 10) return;
	int candidates[DUN_MAX_ROOMS], n = 0;
	for (int i = 0; i < d->nrooms; i++)
		if (d->rooms[i].kind == ROOM_NORMAL && d->rooms[i].special == 0 && d->rooms[i].ndoors >= 1 && optional_room(d, i)) candidates[n++] = i;
	for (int i = shops; i < cap && n; i++) {
		const int pick = (int)(mix(seed, (uint32_t)level, 77u + (uint32_t)i) % (uint32_t)n);
		d->rooms[candidates[pick]].kind = ROOM_SHOP;
		candidates[pick] = candidates[--n];
	}
}

void dungeon_remove_shops(Dungeon *d, uint32_t seed)
{
	for (int i = 0; i < d->nrooms; i++) {
		DunRoom *r = &d->rooms[i];
		if (r->kind != ROOM_SHOP) continue;
		r->kind = r->special == 5 && r->ndoors == 1 ?
		    pick_special_kind(d->level, r->doors[0].position, false, false, false, mix(seed, d->level, i + 1)) :
		    ROOM_NORMAL;
	}
}

/* array_shuffle_ext(seq, from, count): Fisher-Yates on one stretch of the list. */
static void shuffle_span(int *seq, int from, int count, uint32_t *s)
{
	for (int i = count - 1; i > 0; i--) {
		int j = (int)(rng_next(s) % (uint32_t)(i + 1)), t = seq[from + i];
		seq[from + i] = seq[from + j]; seq[from + j] = t;
	}
}

#define SEQ_MAX 64

int dungeon_sequence(uint32_t seq_seed, int cls, int pos)
{
	int n = dungeon_template_count(cls);
	if (n < 1 || n > SEQ_MAX || pos < 0) return -1;
	int seq[SEQ_MAX];
	uint32_t s = (seq_seed ? seq_seed : 1u) ^ (uint32_t)(cls + 1) * 0x9E3779B1u;
	for (int i = 0; i < 4; i++) rng_next(&s);
	for (int i = 0; i < n; i++) seq[i] = i;
	shuffle_span(seq, 0, n, &s);
	/* DungeonSeq_Randomize: both halves and the band across the middle are shuffled again once the list is spent. */
	int left = (n + 1) / 2, right = n - left, centre = n / 12 * 2, side = (centre + 1) / 2;
	for (int round = pos / n; round > 0; round--) {
		shuffle_span(seq, 0, left, &s);
		shuffle_span(seq, left, right, &s);
		shuffle_span(seq, left - side, centre, &s);
	}
	return seq[pos % n];
}

bool dungeon_generate(Dungeon *d, int level, uint32_t seed) { return dungeon_generate_with(d, level, seed, -1); }

bool dungeon_generate_with(Dungeon *d, int level, uint32_t seed, int template_index)
{
	if (level < 0 || level > DUN_LEVELS) return false;
	uint32_t s = seed ? seed : 0x9E3779B9u;
	for (int i = 0; i < 4; i++) rng_next(&s);
	int cls = dungeon_class(level);
	int index, transform = 0;
	if (cls == 6) {
		index = fixed_template(level);
	} else {
		int n = dungeon_template_count(cls);
		if (n < 1) return false;
		index = (int)(rng_next(&s) % (uint32_t)n);
		if (template_index >= 0) index = template_index;
		if (index >= n) return false;
		static const uint8_t first[6] = { 0, 1, 4, 5, 6, 7 }, second[6] = { 2, 3, 4, 5, 6, 7 };
		transform = (dungeon_start_dir(level) == 1 ? first : second)[rng_next(&s) % 6];
	}
	if (!dungeon_build(d, level, cls, index, transform)) return false;
	dungeon_place_specials(d, s);
	return true;
}

static void door_cell(const DunRoom *r, const DunDoor *door, int *cx, int *cy)
{
	int ox = door->x / DUN_CELL, oy = door->y / DUN_CELL;
	if (ox >= r->gw) ox = r->gw - 1;
	if (oy >= r->gh) oy = r->gh - 1;
	*cx = r->gx + ox;
	*cy = r->gy + oy;
}

static int along_edge(const DunDoor *door)
{
	int pos, lo = 24, hi;
	if (door->side == SIDE_TOP || door->side == SIDE_BOTTOM) { pos = door->x % DUN_CELL; hi = DUN_CELL - 24; }
	else { pos = door->y % DUN_CELL - DUN_Y_SHIFT; hi = DUN_SCREEN_H - 24; }
	return pos < lo ? lo : pos > hi ? hi : pos;
}

static const int SDX[4] = { 0, 1, 0, -1 }, SDY[4] = { -1, 0, 1, 0 };

void dungeon_openings(const Dungeon *d, int cx, int cy, DunSide sides[4])
{
	memset(sides, 0, sizeof(DunSide) * 4);
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || d->map[cy][cx] < 0) return;
	int room = d->map[cy][cx];
	const DunRoom *r = &d->rooms[room];
	for (int s = 0; s < 4; s++) {
		int nx = cx + SDX[s], ny = cy + SDY[s];
		if (nx >= 0 && ny >= 0 && nx < DUN_GRID && ny < DUN_GRID && d->map[ny][nx] == room) sides[s].kind = DUN_OPEN;
	}
	for (int k = 0; k < r->ndoors; k++) {
		const DunDoor *door = &r->doors[k];
		int dx, dy;
		door_cell(r, door, &dx, &dy);
		DunSide *side = &sides[door->side];
		if (dx != cx || dy != cy || !usable(door) || side->kind == DUN_OPEN) continue;
		int nx = cx + SDX[door->side], ny = cy + SDY[door->side];
		if (door->status != DOOR_ENTRANCE && door->status != DOOR_EXIT &&
		    (door->link < 0 || nx < 0 || ny < 0 || nx >= DUN_GRID || ny >= DUN_GRID || d->map[ny][nx] != door->link)) continue;
		int pos = along_edge(door), dup = 0;
		for (int i = 0; i < side->n; i++) if (side->lower[i] == door->lower && abs(side->pos[i] - pos) < 8) dup = 1;
		if (dup || side->n == DUN_SIDE_DOORS) continue;
		side->kind = DUN_DOORS;
		side->status[side->n] = door->status;
		side->lower[side->n] = door->lower;
		side->id[side->n] = k;
		side->pos[side->n++] = pos;
	}
}

int dungeon_cross_floor(const Dungeon *d, int cx, int cy, int side, int pos, int lower, int *ncx, int *ncy)
{
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || d->map[cy][cx] < 0) return DUN_BLOCKED;
	int room = d->map[cy][cx];
	int tx = cx + SDX[side], ty = cy + SDY[side];
	bool inside = tx >= 0 && ty >= 0 && tx < DUN_GRID && ty < DUN_GRID;
	if (inside && d->map[ty][tx] == room) { *ncx = tx; *ncy = ty; return DUN_MOVE; }
	const DunRoom *r = &d->rooms[room];
	const DunDoor *best = NULL;
	int best_gap = 1 << 30;
	for (int k = 0; k < r->ndoors; k++) {
		const DunDoor *door = &r->doors[k];
		int dx, dy;
		door_cell(r, door, &dx, &dy);
		if (dx != cx || dy != cy || door->side != side || !usable(door) || (lower >= 0 && door->lower != lower)) continue;
		int gap = abs(along_edge(door) - pos);
		if (gap < best_gap) { best_gap = gap; best = door; }
	}
	if (!best || pos < along_edge(best) - DUN_DOOR_HALF || pos >= along_edge(best) + DUN_DOOR_HALF) return DUN_BLOCKED;
	if (best->status == DOOR_EXIT) return DUN_EXIT;
	if (best->status == DOOR_ENTRANCE || best->link < 0 || !inside || d->map[ty][tx] != best->link) return DUN_BLOCKED;
	*ncx = tx; *ncy = ty;
	return DUN_MOVE;
}

int dungeon_cross(const Dungeon *d, int cx, int cy, int side, int pos, int *ncx, int *ncy)
{
	return dungeon_cross_floor(d, cx, cy, side, pos, -1, ncx, ncy);
}

bool dungeon_same_room(const Dungeon *d, int cx, int cy, int side)
{
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || d->map[cy][cx] < 0) return false;
	int tx = cx + SDX[side], ty = cy + SDY[side];
	return tx >= 0 && ty >= 0 && tx < DUN_GRID && ty < DUN_GRID && d->map[ty][tx] == d->map[cy][cx];
}

void dungeon_start(const Dungeon *d, int *cx, int *cy, int *px, int *py)
{
	*cx = *cy = 0; *px = 128; *py = 112;
	if (d->entrance < 0) return;
	const DunRoom *r = &d->rooms[d->entrance];
	for (int k = 0; k < r->ndoors; k++) {
		const DunDoor *door = &r->doors[k];
		if (door->status != DOOR_ENTRANCE) continue;
		door_cell(r, door, cx, cy);
		int pos = along_edge(door);
		switch (door->side) {
		case SIDE_TOP: *px = pos; *py = 40; break;
		case SIDE_BOTTOM: *px = pos; *py = DUN_SCREEN_H - 40; break;
		case SIDE_LEFT: *px = 40; *py = pos; break;
		default: *px = DUN_CELL - 40; *py = pos; break;
		}
		return;
	}
}

bool dungeon_secret_door_info(const Dungeon *d, int cx, int cy, int side, int *pos, bool *lower)
{
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || d->map[cy][cx] < 0) return false;
	const DunRoom *r = &d->rooms[d->map[cy][cx]];
	for (int k = 0; k < r->ndoors; k++) {
		const DunDoor *door = &r->doors[k];
		int dx, dy;
		door_cell(r, door, &dx, &dy);
		if (door->status != DOOR_SECRET || door->side != side || dx != cx || dy != cy) continue;
		if (pos) *pos = along_edge(door);
		if (lower) *lower = door->lower != 0;
		return true;
	}
	return false;
}

bool dungeon_secret_door(const Dungeon *d, int cx, int cy, int side, int *pos)
{
	return dungeon_secret_door_info(d, cx, cy, side, pos, NULL);
}

bool dungeon_open_secret(Dungeon *d, int cx, int cy, int side)
{
	if (!dungeon_secret_door(d, cx, cy, side, NULL)) return false;
	int room = d->map[cy][cx];
	DunRoom *r = &d->rooms[room];
	for (int k = 0; k < r->ndoors; k++) {
		DunDoor *door = &r->doors[k];
		int dx, dy;
		door_cell(r, door, &dx, &dy);
		if (door->status != DOOR_SECRET || door->side != side || dx != cx || dy != cy) continue;
		door->status = DOOR_REVEALED;
		DunDoor *twin = twin_door(d, room, door);
		if (twin && twin->status == DOOR_SECRET) twin->status = DOOR_REVEALED;
		return true;
	}
	return false;
}

int dungeon_cell_kind(const Dungeon *d, int cx, int cy)
{
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || d->map[cy][cx] < 0) return ROOM_NORMAL;
	const int kind = d->rooms[d->map[cy][cx]].kind;
	switch (kind) {
	case ROOM_OPEN_FAIRY: return ROOM_SECRET_FAIRY;
	case ROOM_OPEN_ZORA: return ROOM_SECRET_ZORA;
	case ROOM_OPEN_TREASURE: return ROOM_SECRET_TREASURE;
	case ROOM_OPEN_LARGE_TREASURE: return ROOM_SECRET_LARGE_TREASURE;
	case ROOM_OPEN_GEM: return ROOM_SECRET_GEM;
	case ROOM_OPEN_RUPEE: return ROOM_SECRET_RUPEE;
	case ROOM_OPEN_KINSTONE: return ROOM_SECRET_KINSTONE;
	default: return kind;
	}
}

bool dungeon_warp(const Dungeon *d, int cx, int cy, int *ncx, int *ncy)
{
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || d->map[cy][cx] < 0) return false;
	const DunRoom *r = &d->rooms[d->map[cy][cx]];
	if (r->warp < 0 || r->warp >= d->nrooms || r->gx != cx || r->gy != cy) return false;
	if (r->warp_cell >= 0 && d->map[r->warp_cell / DUN_GRID][r->warp_cell % DUN_GRID] == r->warp) {
		*ncx = r->warp_cell % DUN_GRID;
		*ncy = r->warp_cell / DUN_GRID;
	} else {
		*ncx = d->rooms[r->warp].gx;
		*ncy = d->rooms[r->warp].gy;
	}
	return true;
}

bool dungeon_exit_cell(const Dungeon *d, int *cx, int *cy)
{
	if (d->exit_room < 0) return false;
	const DunRoom *r = &d->rooms[d->exit_room];
	for (int k = 0; k < r->ndoors; k++) {
		if (r->doors[k].status != DOOR_EXIT) continue;
		door_cell(r, &r->doors[k], cx, cy);
		return true;
	}
	return false;
}
