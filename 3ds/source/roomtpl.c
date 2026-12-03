#include "roomtpl.h"
#include "special_room_data.h"
#include "section_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCLASSES 10
#define SCREEN_W 256
#define SCREEN_H 256
#define CELL 256
#define Y_SHIFT 0 /* keep the full source cell; cropping belongs to the camera */

typedef struct { uint8_t w, h, mask, subclass, flags; uint16_t nblocks, nzones, nprops; const uint8_t *shapes, *doors; } Tpl;

static uint8_t *g_data;
static Tpl *g_tpl[NCLASSES];
static int g_count[NCLASSES];
static int g_version;

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

void roomtpl_unload(void)
{
	for (int i = 0; i < NCLASSES; i++) { free(g_tpl[i]); g_tpl[i] = NULL; g_count[i] = 0; }
	free(g_data);
	g_data = NULL;
}

int roomtpl_count(int cls) { return cls >= 0 && cls < NCLASSES ? g_count[cls] : 0; }

/* Takes ownership of the file allocation; no second full copy at load time. */
static bool parse_owned(uint8_t *data, long size)
{
	roomtpl_unload();
	g_data = data;
	if (size < 7 || memcmp(data, "DOIT", 4) != 0 || u16(data + 4) < 2 || u16(data + 4) > 5 || (data[6] != 4 && data[6] != 7 && data[6] != NCLASSES)) { roomtpl_unload(); return false; }
	g_version = u16(data + 4); const int classes = data[6];
	long pos = 7;
	for (int c = 0; c < classes; c++) {
		if (pos + 2 > size) goto bad;
		int n = u16(g_data + pos);
		pos += 2;
		g_tpl[c] = calloc((size_t)(n ? n : 1), sizeof(Tpl));
		if (!g_tpl[c]) goto bad;
		for (int i = 0; i < n; i++) {
			if (pos + (g_version >= 5 ? 43 : g_version >= 4 ? 41 : 9) > size) goto bad;
			Tpl *t = &g_tpl[c][i];
			t->w = g_data[pos]; t->h = g_data[pos + 1]; t->mask = g_data[pos + 2];
			t->nblocks = u16(g_data + pos + 3); t->nzones = u16(g_data + pos + 5); t->nprops = u16(g_data + pos + 7);
			pos += 9;
			if (g_version >= 4) { t->doors = g_data + pos; pos += 32; }
			if (g_version >= 5) { t->subclass = g_data[pos++]; t->flags = g_data[pos++]; if(t->flags & ~RT_NO_BOSS_ADJACENT) goto bad; }
			long bytes = (long)t->nblocks * (g_version >= 3 ? 10 : 8) + ((long)t->nzones + t->nprops) * 8;
			if (t->w < 1 || t->w > 4 || t->h < 1 || t->h > 4 || pos + bytes > size) goto bad;
			if (g_version >= 3) for (int b = 0; b < t->nblocks; b++) if (g_data[pos + b * 10 + 8] < RT_WATER || g_data[pos + b * 10 + 8] > RT_RAIL_BOTH) goto bad;
			t->shapes = g_data + pos;
			pos += bytes;
		}
		g_count[c] = n;
	}
	if (pos != size) goto bad;
	return true;
bad:
	roomtpl_unload();
	return false;
}

bool roomtpl_load_memory(const uint8_t *data, long size)
{
	if (!data || size < 7 || size > (32L << 20)) return false;
	uint8_t *copy = malloc((size_t)size);
	if (!copy) return false;
	memcpy(copy, data, (size_t)size);
	return parse_owned(copy, size);
}

bool roomtpl_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *buf = size > 0 && size < (32L << 20) ? malloc((size_t)size) : NULL;
	const bool read_ok = buf && fread(buf, 1, (size_t)size, f) == (size_t)size;
	fclose(f);
	if (!read_ok) { free(buf); return false; }
	return parse_owned(buf, size);
}

static uint32_t next(uint32_t *s)
{
	uint32_t x = *s ? *s : 0x9E3779B9u;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *s = x;
}

/* Transform t: 0-3 mirror (bit 0 = X, bit 1 = Y); 4-7 transpose first, then mirror like t - 4. */
static void xform(int t, int W, int H, int *x, int *y, int *w, int *h)
{
	if (t >= 4) {
		int tmp = *x; *x = *y; *y = tmp;
		tmp = *w; *w = *h; *h = tmp;
		tmp = W; W = H; H = tmp;
	}
	if (t & 1) *x = W - *x - *w;
	if (t & 2) *y = H - *y - *h;
}

static bool emit(const uint8_t *p, int t, const Tpl *tpl, int cx, int cy, RtRect *dst, int *n, int max, uint8_t kind)
{
	int x = u16(p), y = u16(p + 2), w = u16(p + 4), h = u16(p + 6);
	xform(t, tpl->w * CELL, tpl->h * CELL, &x, &y, &w, &h);
	if (t >= 4 && (kind == RT_ROLLING_H || kind == RT_ROLLING_V)) kind = kind == RT_ROLLING_H ? RT_ROLLING_V : RT_ROLLING_H;
	if (t >= 4 && (kind == RT_BRIDGE_H || kind == RT_BRIDGE_V)) kind = kind == RT_BRIDGE_H ? RT_BRIDGE_V : RT_BRIDGE_H;
	if (kind >= RT_MOVING_LEFT && kind <= RT_MOVING_DOWN) {
		int dx = kind == RT_MOVING_LEFT ? -1 : kind == RT_MOVING_RIGHT ? 1 : 0;
		int dy = kind == RT_MOVING_UP ? -1 : kind == RT_MOVING_DOWN ? 1 : 0;
		if (t >= 4) { int tmp = dx; dx = dy; dy = tmp; }
		if (t & 1) dx = -dx;
		if (t & 2) dy = -dy;
		kind = dx < 0 ? RT_MOVING_LEFT : dx > 0 ? RT_MOVING_RIGHT : dy < 0 ? RT_MOVING_UP : RT_MOVING_DOWN;
	}
	if (kind >= RT_STAIR_LOW_TOP && kind <= RT_STAIR_LOW_LEFT) {
		/* Directions transform along with the source rectangle. */
		static const uint8_t dir[8][4] = {
			{0,1,2,3}, {0,3,2,1}, {2,1,0,3}, {2,3,0,1},
			{3,2,1,0}, {1,2,3,0}, {3,0,1,2}, {1,0,3,2},
		};
		kind = RT_STAIR_LOW_TOP + dir[t][kind - RT_STAIR_LOW_TOP];
	}
	int x0 = x - cx * CELL, y0 = y - cy * CELL - Y_SHIFT, x1 = x0 + w, y1 = y0 + h;
	if (kind >= RT_WALL_UP_FIRST && kind <= RT_WALL_LAST) {
		const int base = kind >= RT_WALL_LOW_FIRST ? RT_WALL_LOW_FIRST : RT_WALL_UP_FIRST;
		int face = kind - base;
		if (face < 8) {
			const int group = face & 4;
			int right = (face & 3) == 1 || (face & 3) == 2, bottom = (face & 3) >= 2;
			if (t >= 4) { int swap = right; right = bottom; bottom = swap; }
			right ^= t & 1; bottom ^= (t >> 1) & 1;
			face = group + (bottom ? 3 - right : right);
		} else {
			static const uint8_t side[8][4] = {
				{0,1,2,3}, {0,3,2,1}, {2,1,0,3}, {2,3,0,1},
				{3,2,1,0}, {1,2,3,0}, {3,0,1,2}, {1,0,3,2},
			};
			face = 8 + side[t][face - 8];
		}
		kind = base + face;
	}
	if ((kind >= RT_STAIR_LOW_TOP && kind <= RT_STAIR_LOW_LEFT) || (kind >= RT_WALL_UP_FIRST && kind <= RT_WALL_LAST) || RT_IS_JAIL(kind) ||
	    (kind >= RT_SHOP_GENERAL && kind <= RT_MINE_SHOPKEEPER)) {
		/* Keep the unclipped extent to locate each original tile inside the rectangle. */
		if (x1 <= 0 || y1 <= 0 || x0 >= SCREEN_W || y0 >= SCREEN_H) return true;
		if (*n >= max) return false;
		dst[(*n)++] = (RtRect){ (int16_t)x0, (int16_t)y0, (int16_t)w, (int16_t)h, kind };
		return true;
	}
	/* Bridges may span the 32 pixels removed between 256-pixel source cells
	   and 224-pixel screens. Project their whole height into each screen so
	   both sides of a seam remain connected. */
	if (kind == RT_BRIDGE_H || kind == RT_BRIDGE_V) {
		int start = y - cy * CELL, end = start + h;
		y0 = (int)((float)start * SCREEN_H / CELL);
		y1 = (int)((float)end * SCREEN_H / CELL + 0.999f);
		/* Preserve the uncut span: rail positions must not restart on the next screen. */
		if (x1 + 12 <= 0 || y1 + 12 <= 0 || x0 - 12 >= SCREEN_W || y0 - 12 >= SCREEN_H) return true;
		if (*n >= max) return false;
		dst[(*n)++] = (RtRect){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0), kind };
		return true;
	}
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > SCREEN_W) x1 = SCREEN_W;
	if (y1 > SCREEN_H) y1 = SCREEN_H;
	if (x1 <= x0 || y1 <= y0) return true;
	if (*n >= max) return false;
	dst[(*n)++] = (RtRect){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0), kind };
	return true;
}

static void emit_prop(const uint8_t *p, int t, const Tpl *tpl, int cx, int cy, RoomShapes *out)
{
	int x = u16(p), y = u16(p + 2), w = 16, h = 16;
	xform(t, tpl->w * CELL, tpl->h * CELL, &x, &y, &w, &h);
	x += 8 - cx * CELL;
	y += 8 - cy * CELL - Y_SHIFT;
	if (x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H || out->nprops >= RT_MAX_PROPS || p[4] > RT_CHEST) return;
	out->props[out->nprops++] = (RtProp){ (int16_t)x, (int16_t)y, p[4] };
}

static bool deck_used(const RtDeck *deck, int cls, int index)
{
	return deck && index < RT_DECK_MODELS && (deck->used[cls][index / 32] & (1u << (index % 32)));
}

static void deck_mark(RtDeck *deck, int cls, int index)
{
	if (deck && index < RT_DECK_MODELS) deck->used[cls][index / 32] |= 1u << (index % 32);
}

static bool plan(int cls, int gw, int gh, uint32_t seed, int selected, int forced_transform, int section, uint32_t doors, int subclass, bool boss_adjacent, RtDeck *deck, RtChoice *out)
{
	*out = (RtChoice){0};
	if (cls < 0 || cls >= NCLASSES || g_count[cls] == 0) return false;
	uint32_t s = seed * 2654435761u + (uint32_t)cls;
	int n = g_count[cls], start = (int)(next(&s) % (uint32_t)n), tstart = (int)(next(&s) % 8);
	if (selected >= 0) { if (selected >= n) return false; start = selected; n = 1; tstart = 0; }
	for (int pass = deck ? 0 : 1; pass < 2; pass++) for (int i = 0; i < n; i++) {
		const int index = (start + i) % g_count[cls];
		const Tpl *t = &g_tpl[cls][index];
		if (subclass >= 0 && (g_version < 5 || t->subclass != subclass)) continue;
		if (boss_adjacent) {
			bool excluded = (t->flags & RT_NO_BOSS_ADJACENT) != 0;
			for(int b=0;g_version>=3 && b<t->nblocks;b++)if(t->shapes[b*10+8]==RT_HOLE)excluded=true;
			if(excluded)continue;
		}
		if (!pass && deck_used(deck, cls, index)) continue;
		for (int k = 0; k < 8; k++) {
			int tr = (tstart + k) % 8;
			if (selected >= 0 && tr != forced_transform) continue;
			if (boss_adjacent && tr != 0) continue;
			int w = tr >= 4 ? t->h : t->w, h = tr >= 4 ? t->w : t->h;
			if (w != gw || h != gh || !((t->mask >> tr) & 1)) continue;
			if (doors) {
				static const int original_transform[8] = { 0, 1, 2, 3, 7, 4, 5, 6 };
				if (!t->doors) continue;
				const uint8_t *code = t->doors + 4 * original_transform[tr];
				const uint32_t mask = u16(code) | (uint32_t)u16(code + 2) << 16;
				if ((mask & doors) != doors) continue;
			}
			int source_section = section;
			if (cls == 7 && section >= 0) source_section = 0;
			else if (section > 0) {
				static const int original_transform[8] = { 0, 1, 2, 3, 7, 4, 5, 6 };
				for (int i = 1; i <= 30; i++) if (SECTION_TRANSFORMS[original_transform[tr]][i] == section) { source_section = i; break; }
			}
			if (section > 0 && cls != 7) {
				bool has_wall = false;
				for (int i = 0; g_version >= 3 && i < t->nblocks; i++) if (t->shapes[i * 10 + 8] == 30 + source_section) { has_wall = true; break; }
				if (!has_wall) continue;
			}
			*out = (RtChoice){ .index = (uint16_t)index, .cls = cls, .transform = tr, .section = source_section, .valid = true };
			deck_mark(deck, cls, index);
			return true;
		}
	}
	return false;
}

bool roomtpl_plan(int cls, int gw, int gh, uint32_t seed, int section, uint32_t doors, RtDeck *deck, RtChoice *out)
{
	return plan(cls, gw, gh, seed, -1, 0, section, doors, -1, false, deck, out);
}

bool roomtpl_plan_restricted(int cls, int gw, int gh, uint32_t seed, int section, uint32_t doors, int subclass, bool boss_adjacent, RtDeck *deck, RtChoice *out)
{
	return plan(cls, gw, gh, seed, -1, 0, section, doors, subclass, boss_adjacent, deck, out);
}

bool roomtpl_plan_fixed(int cls, int index, int gw, int gh, RtChoice *out)
{
	return plan(cls, gw, gh, 0, index, 0, -1, 0, -1, false, NULL, out);
}

static const Tpl *chosen_template(RtChoice c)
{
	return c.valid && c.cls >= 0 && c.cls < NCLASSES && c.index < g_count[c.cls] ? &g_tpl[c.cls][c.index] : NULL;
}

bool roomtpl_has_kind(RtChoice c, int kind)
{
	const Tpl *t = chosen_template(c);
	if (!t || g_version < 3) return false;
	for (int b = 0; b < t->nblocks; b++) if (t->shapes[b * 10 + 8] == kind) return true;
	return false;
}

int roomtpl_subclass(RtChoice c)
{
	const Tpl *t=chosen_template(c);
	return t && g_version>=5?t->subclass:-1;
}

bool roomtpl_no_boss_adjacent(RtChoice c)
{
	const Tpl *t=chosen_template(c);
	return t && (t->flags & RT_NO_BOSS_ADJACENT);
}

bool roomtpl_lower_at(RtChoice c,int px,int py)
{
	const Tpl *tpl=chosen_template(c);
	if(!tpl || g_version<3)return false;
	bool lower=false;
	for(int b=0;b<tpl->nblocks;b++){
		const uint8_t *p=tpl->shapes+b*10;const int kind=p[8];
		if(kind!=RT_LOWER_FLOOR && kind!=RT_BRIDGE_H && kind!=RT_BRIDGE_V)continue;
		int x=u16(p),y=u16(p+2),w=u16(p+4),h=u16(p+6);
		xform(c.transform,tpl->w*CELL,tpl->h*CELL,&x,&y,&w,&h);
		if(px>=x && px<x+w && py>=y && py<y+h){
			if(kind!=RT_LOWER_FLOOR)return false;
			lower=true;
		}
	}
	return lower;
}

int roomtpl_prison_sites(RtChoice c,RtRect *out,int max)
{
	const Tpl *tpl=chosen_template(c);
	if(!tpl || g_version<3)return 0;
	static const uint8_t facing[8][4]={
		{0,1,2,3},{0,3,2,1},{2,1,0,3},{2,3,0,1},
		{3,2,1,0},{1,2,3,0},{3,0,1,2},{1,0,3,2}
	};
	int n=0;
	for(int b=0;b<tpl->nblocks && n<max;b++){
		const uint8_t *p=tpl->shapes+b*10;const int kind=p[8];
		if(!RT_IS_JAIL(kind))continue;
		if(!(p[9]&128) && ((p[9]&31)!=(c.section<0?1:c.section+1) || facing[c.transform][(p[9]>>5)&3]))continue;
		int x=u16(p),y=u16(p+2),w=u16(p+4),h=u16(p+6);
		xform(c.transform,tpl->w*CELL,tpl->h*CELL,&x,&y,&w,&h);
		out[n++]=(RtRect){x,y-Y_SHIFT,w,h,kind};
	}
	return n;
}

bool roomtpl_shapes(RtChoice c, int gw, int gh, int cell_x, int cell_y, RoomShapes *out)
{
	memset(out, 0, sizeof *out);
	const Tpl *t = chosen_template(c);
	if (!t || cell_x < 0 || cell_y < 0 || cell_x >= gw || cell_y >= gh ||
	    (c.transform >= 4 ? t->h : t->w) != gw || (c.transform >= 4 ? t->w : t->h) != gh) return false;
	const uint8_t *p = t->shapes;
	for (int b = 0; b < t->nblocks; b++, p += g_version >= 3 ? 10 : 8) {
		int kind = g_version >= 3 ? p[8] : RT_SOLID;
		if (kind == RT_SPIKE_TRACK && p[9] != (c.section < 0 ? 1 : c.section + 1)) continue;
		if (RT_IS_JAIL(kind)) {
			if (!(p[9] & 128) && (p[9] & 31) != (c.section < 0 ? 1 : c.section + 1)) continue;
			static const uint8_t facing[8][4] = {
				{0,1,2,3},{0,3,2,1},{2,1,0,3},{2,3,0,1},
				{3,2,1,0},{1,2,3,0},{3,0,1,2},{1,0,3,2}
			};
			if (!(p[9]&128) && facing[c.transform][(p[9] >> 5) & 3] != 0) continue;
		}
		if (kind >= 30 && kind <= 91) {
			if (c.section != (kind < 61 ? kind - 30 : kind - 61)) continue;
			kind = kind < 61 ? RT_SECTION_WALL : RT_SECTION_CRYSTAL;
		}
		emit(p, c.transform, t, cell_x, cell_y, out->blocks, &out->nblocks, RT_MAX_BLOCKS, (uint8_t)kind);
	}
	for (int z = 0; z < t->nzones; z++, p += 8) emit(p, c.transform, t, cell_x, cell_y, out->zones, &out->nzones, RT_MAX_ZONES, 0);
	for (int q = 0; q < t->nprops; q++, p += 8) emit_prop(p, c.transform, t, cell_x, cell_y, out);
	return true;
}

/* Village room models are fixed by position; do not shuffle or mirror them. */
bool roomtpl_pick_index(int cls, int index, int gw, int gh, int cell_x, int cell_y, RoomShapes *out)
{
	RtChoice c; roomtpl_plan_fixed(cls, index, gw, gh, &c);
	return roomtpl_shapes(c, gw, gh, cell_x, cell_y, out);
}

bool roomtpl_pick(int cls, int gw, int gh, uint32_t seed, int cell_x, int cell_y, RoomShapes *out)
{
	RtChoice c; roomtpl_plan(cls, gw, gh, seed, -1, 0, NULL, &c);
	return roomtpl_shapes(c, gw, gh, cell_x, cell_y, out);
}

bool roomtpl_pick_with_doors(int cls, int gw, int gh, uint32_t seed, int cell_x, int cell_y, uint32_t doors, RoomShapes *out)
{
	RtChoice c = {0}; if (doors) roomtpl_plan(cls, gw, gh, seed, -1, doors, NULL, &c);
	return roomtpl_shapes(c, gw, gh, cell_x, cell_y, out);
}

bool roomtpl_pick_for_section(int cls, int gw, int gh, uint32_t seed, int cell_x, int cell_y, int section, RoomShapes *out)
{
	if (section < 0 || section > 30) return false;
	RtChoice c; roomtpl_plan(cls, gw, gh, seed, section, 0, NULL, &c);
	return roomtpl_shapes(c, gw, gh, cell_x, cell_y, out);
}

/* Class 8 is ordered by subclass in the export. Try every compatible original
   template and transformation, starting at a stable seed-derived offset. */
bool roomtpl_plan_special(int subclass, uint32_t doors, uint32_t seed, bool native_first, RtDeck *deck, RtChoice *out)
{
	const int groups = (int)(sizeof SPECIAL_ROOM_OFFSETS / sizeof SPECIAL_ROOM_OFFSETS[0]) - 1;
	const int total = (int)(sizeof SPECIAL_ROOM_DOORS / sizeof SPECIAL_ROOM_DOORS[0]);
	*out = (RtChoice){0};
	if (subclass < 0 || subclass >= groups || g_count[8] != total || doors == 0) return false;
	int first = SPECIAL_ROOM_OFFSETS[subclass], count = SPECIAL_ROOM_OFFSETS[subclass + 1] - first;
	if (!count) return false;
	uint32_t state = seed ^ 0x8ed023a1u;
	int order[RT_DECK_MODELS];
	if (count > RT_DECK_MODELS) return false;
	for (int i = 0; i < count; i++) order[i] = first + i;
	for (int i = count - 1; i > 0; i--) {
		const int j = (int)(next(&state) % (uint32_t)(i + 1));
		const int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
	}
	const int rotation = (int)(next(&state) % 8);
	/* Exhaust unused compatible models before recycling a model, keeping
	   native orientation ahead of the transformed-plan fallback. */
	for (int reuse = deck ? 0 : 1; reuse < 2; reuse++) for (int pass = native_first ? 0 : 1; pass < 2; pass++) for (int i = 0; i < count; i++) {
		const int index = order[i];
		if (!reuse && deck_used(deck, 8, index)) continue;
		for (int j = 0; j < (pass ? 8 : 1); j++) {
			const int tr = pass ? (rotation + j) % 8 : 0;
			if (native_first && pass && tr == 0) continue;
			static const int original_transform[8] = { 0, 1, 2, 3, 7, 4, 5, 6 };
			if ((SPECIAL_ROOM_DOORS[index][original_transform[tr]] & doors) != doors) continue;
			if (plan(8, 1, 1, seed, index, tr, -1, 0, -1, false, NULL, out)) { deck_mark(deck, 8, index); return true; }
		}
	}
	return false;
}

bool roomtpl_pick_special(int subclass, uint32_t doors, uint32_t seed, RoomShapes *out)
{
	RtChoice c; roomtpl_plan_special(subclass, doors, seed, false, NULL, &c);
	return roomtpl_shapes(c, 1, 1, 0, 0, out);
}

bool roomtpl_pick_open_special(int subclass, uint32_t doors, uint32_t seed, RoomShapes *out)
{
	RtChoice c; roomtpl_plan_special(subclass, doors, seed, true, NULL, &c);
	return roomtpl_shapes(c, 1, 1, 0, 0, out);
}

/* Built-in section templates must transform into the dungeon's section ID. */
bool roomtpl_plan_section(int section, bool switch_wall, uint32_t doors, uint32_t seed, RtDeck *deck, RtChoice *out)
{
	const int total = (int)(sizeof SECTION_TEMPLATES / sizeof SECTION_TEMPLATES[0]);
	static const int original_transform[8] = { 0, 1, 2, 3, 7, 4, 5, 6 };
	*out = (RtChoice){0};
	if (section < 1 || section > 30 || !doors || g_count[7] != total) return false;
	uint32_t state = seed ^ 0x74fc0213u;
	int start = (int)(next(&state) % (uint32_t)total), rotation = (int)(next(&state) % 8);
	for (int pass = deck ? 0 : 1; pass < 2; pass++) for (int i = 0; i < total; i++) {
		int index = (start + i) % total;
		if (!pass && deck_used(deck, 7, index)) continue;
		const SectionTemplateInfo *info = &SECTION_TEMPLATES[index];
		if (switch_wall && !info->switch_block) continue;
		for (int j = 0; j < 8; j++) {
			int tr = (rotation + j) % 8, original = original_transform[tr];
			if (SECTION_TRANSFORMS[original][info->section] != section || (info->doors[original] & doors) != doors) continue;
			if (plan(7, 1, 1, seed, index, tr, section, 0, -1, false, NULL, out)) { deck_mark(deck, 7, index); return true; }
		}
	}
	return false;
}

bool roomtpl_pick_section(int section, bool switch_wall, uint32_t doors, uint32_t seed, RoomShapes *out)
{
	RtChoice c; roomtpl_plan_section(section, switch_wall, doors, seed, NULL, &c);
	return roomtpl_shapes(c, 1, 1, 0, 0, out);
}
