#include "light.h"
#include "dungeon.h"

#include <math.h>
#include <string.h>

#define BASE_INTENSITY 0.0185f /* BaseLightIntensity: no light ever falls below it */
#define CUTOFF 61.0f /* the distance ratio past which a light is below BASE_INTENSITY */
#define LUT_PER_UNIT 4
#define LUT_SIZE ((int)CUTOFF * LUT_PER_UNIT + 2)

float light_curve(float d)
{
	const float v = 2.2f / (1.0f + expf(d / 9.0f - 2.0f));
	return v > BASE_INTENSITY ? v : BASE_INTENSITY;
}

static float g_lut[LUT_SIZE];
static bool g_lut_ready;

static void lut_init(void)
{
	for (int i = 0; i < LUT_SIZE; i++) g_lut[i] = light_curve((float)i / LUT_PER_UNIT);
	g_lut_ready = true;
}

void light_clear(LightSet *s) { s->n = 0; }

bool light_add(LightSet *s, float x, float y, float radius, float r, float g, float b)
{
	if (s->n >= LIGHT_MAX || radius <= 0) return false;
	s->l[s->n++] = (Light){ x, y, radius, r, g, b };
	return true;
}

void light_grid_region_at(const LightSet *s,float ambient,int ox,int oy,int x0,int y0,int x1,int y1,float out[LIGHT_ROWS][LIGHT_COLS][3])
{
	if (!g_lut_ready) lut_init();
	if(x0<0)x0=0;
	if(y0<0)y0=0;
	if(x1>=LIGHT_COLS)x1=LIGHT_COLS-1;
	if(y1>=LIGHT_ROWS)y1=LIGHT_ROWS-1;
	float base[3] = { ambient, ambient, ambient };
	for (int n = 0; n < s->n; n++) {
		base[0] += BASE_INTENSITY * s->l[n].r;
		base[1] += BASE_INTENSITY * s->l[n].g;
		base[2] += BASE_INTENSITY * s->l[n].b;
	}
	for (int j = y0; j <= y1; j++)
		for (int i = x0; i <= x1; i++) memcpy(out[j][i], base, sizeof base);
	for (int n = 0; n < s->n; n++) {
		const Light *l = &s->l[n];
		const float reach = CUTOFF * l->radius, inv = 1.0f / l->radius;
		int i0 = (int)floorf((l->x - ox - reach) / LIGHT_STEP), i1 = (int)ceilf((l->x - ox + reach) / LIGHT_STEP);
		int j0 = (int)floorf((l->y - oy - reach) / LIGHT_STEP), j1 = (int)ceilf((l->y - oy + reach) / LIGHT_STEP);
		if (i0 < x0) i0 = x0;
		if (j0 < y0) j0 = y0;
		if (i1 > x1) i1 = x1;
		if (j1 > y1) j1 = y1;
		for (int j = j0; j <= j1; j++) {
			const float dy = (float)(oy + j * LIGHT_STEP) - l->y;
			for (int i = i0; i <= i1; i++) {
				const float dx = (float)(ox + i * LIGHT_STEP) - l->x;
				const float d = sqrtf(dx * dx + dy * dy) * inv;
				if (d >= CUTOFF) continue;
				const float f = d * LUT_PER_UNIT;
				const int k = (int)f;
				const float v = (g_lut[k] + (g_lut[k + 1] - g_lut[k]) * (f - (float)k)) - BASE_INTENSITY;
				out[j][i][0] += v * l->r;
				out[j][i][1] += v * l->g;
				out[j][i][2] += v * l->b;
			}
		}
	}
}

void light_grid_at(const LightSet *s,float ambient,int ox,int oy,float out[LIGHT_ROWS][LIGHT_COLS][3])
{
 light_grid_region_at(s,ambient,ox,oy,0,0,LIGHT_COLS-1,LIGHT_ROWS-1,out);
}

void light_grid(const LightSet *s,float ambient,float out[LIGHT_ROWS][LIGHT_COLS][3])
{
 light_grid_at(s,ambient,0,0,out);
}

void light_merge(LightSet *room,const LightSet *cell,int dx,int dy)
{
 const int prior=room->n;
 bool matched[LIGHT_MAX]={false};
 for(int i=0;i<cell->n;i++){
  Light l=cell->l[i];l.x+=dx;l.y+=dy;
  int k;
  for(k=0;k<prior;k++){
   const Light *p=&room->l[k];
   if(!matched[k] && fabsf(p->x-l.x)<.001f && fabsf(p->y-l.y)<.001f &&
      p->radius==l.radius && p->r==l.r && p->g==l.g && p->b==l.b){matched[k]=true;break;}
  }
  if(k==prior)light_add(room,l.x,l.y,l.radius,l.r,l.g,l.b);
 }
}

void light_flicker_init(Flicker *f, uint32_t seed)
{
	*f = (Flicker){ 0, 0.05f, 1, seed ? seed : 1u };
}

static float flicker_rand(Flicker *f)
{
	f->s ^= f->s << 13; f->s ^= f->s >> 17; f->s ^= f->s << 5;
	return (float)(f->s >> 8) / 16777216.0f;
}

float light_flicker(Flicker *f, float cap)
{
	f->v += f->up ? 0.005f : -0.005f;
	if (f->v >= f->top) { f->v = f->top; f->up = 0; }
	if (f->v <= 0) {
		f->v = 0;
		f->up = 1;
		f->top = 0.01f + flicker_rand(f) * (cap - 0.01f);
	}
	return f->v;
}

float light_torch_radius(int t)
{
	const float r = 0.6f + 0.125f * (float)t;
	return r > 1.8f ? 1.8f : r;
}

float light_torch_rgb(int t)
{
	const float c = 0.075f * (float)t;
	return c > 0.5f ? 0.5f : c;
}

void light_explosion(int frame, float *radius, float rgb[3])
{
	static const float S[EXPLOSION_FRAMES] = { 0.7f, 0.9f, 1.1f, 1.3f, 1.1f, 0.9f, 0.7f, 0.5f };
	static const float R[EXPLOSION_FRAMES] = { 1.5f, 1.75f, 2, 1.25f, 1, 0.8f, 0.6f, 0.4f };
	static const float G[EXPLOSION_FRAMES] = { 1.2f, 1.2f, 1.2f, 0.75f, 0.5f, 0.3f, 0.2f, 0.1f };
	static const float B[EXPLOSION_FRAMES] = { 0.5f, 0.5f, 0.5f, 0.3f, 0.2f, 0.1f, 0.05f, 0.025f };
	if (frame < 0) frame = 0;
	if (frame >= EXPLOSION_FRAMES) frame = EXPLOSION_FRAMES - 1;
	*radius = S[frame];
	rgb[0] = R[frame]; rgb[1] = G[frame]; rgb[2] = B[frame];
}

/* global.VillageLightingMap[GridY][GridX]: 1 where Rebel Village's screen is dark. */
static const uint8_t VILLAGE[8][8] = {
	{ 1, 1, 1, 1, 0, 0, 0, 0 }, { 1, 1, 1, 1, 0, 0, 1, 1 }, { 1, 0, 0, 0, 0, 0, 0, 1 }, { 1, 0, 0, 0, 0, 0, 0, 1 },
	{ 1, 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0, 0, 1, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0 },
};

float light_natural_chance(int level)
{
	switch (level) {
	case 0: case 1: case 13: return 0;
	case 2: case 3: case 5: case 9: return 0.45f; /* the original's fall-through leaves 0.35 overwritten by 0.45 */
	case 8: case 12: return 0.55f;
	case 4: case 11: return 1;
	default: return 0.4f;
	}
}

bool light_room_dark(const LightRoom *r)
{
	if (r->tent) return true; /* SaveLevel */
	if (r->no_lights || r->darkness >= 2) return true;
	if (r->level == 6) return r->gx >= 0 && r->gx < 8 && r->gy >= 0 && r->gy < 8 && VILLAGE[r->gy][r->gx];
	if (r->level == 10) return r->kind != ROOM_SHOP; /* only the houses (the shops here) are lit */
	if (r->kind == ROOM_SHOP || r->kind == ROOM_SECRET_FAIRY || r->kind == ROOM_SECRET_ZORA ||
	    r->kind == ROOM_OPEN_FAIRY || r->kind == ROOM_OPEN_ZORA) return false;
	if (r->moldorm) return true;
	if (r->boss_arena) return false;
	const float p = light_natural_chance(r->level);
	if (p <= 0) return false;
	float q = p + (float)r->darkness * 0.3f;
	if (q > 1) q = 1;
	return r->roll < q;
}
