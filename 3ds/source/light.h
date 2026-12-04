#ifndef LIGHT_H
#define LIGHT_H

#include <stdbool.h>
#include <stdint.h>

/* The original's dark rooms: shd_PixelRender multiplies every pixel by an ambient level plus the sum of the room's lights, each one
   max(2.2 / (1 + e^(d / 9 - 2)), 0.0185) * rgb with d the distance in pixels over the light's radius. This module holds that model
   (no drawing, so the host tests can run it) and the rules that decide which rooms are dark (Lighting_GetRoomStatus). */

#define LIGHT_MAX 48 /* MaxLights */
#define LIGHT_STEP 8 /* the multiply pass is evaluated on a grid of this many pixels and interpolated between its corners */
#define LIGHT_COLS (256 / LIGHT_STEP + 1)
#define LIGHT_ROWS (256 / LIGHT_STEP + 1)

typedef struct { float x, y, radius, r, g, b; } Light;
typedef struct { Light l[LIGHT_MAX]; int n; } LightSet;

/* The intensity of one light at distance ratio d (pixels over radius). */
float light_curve(float d);
void light_clear(LightSet *s);
/* False when the room already holds LIGHT_MAX lights, as Lighting_CreateLight refuses a 49th. */
bool light_add(LightSet *s, float x, float y, float radius, float r, float g, float b);
/* The light at each grid vertex (x * LIGHT_STEP, y * LIGHT_STEP): `ambient` plus every light's contribution. Values above 1 brighten
   in the original; the 3DS multiply cannot, so the caller caps them. */
void light_grid(const LightSet *s, float ambient, float out[LIGHT_ROWS][LIGHT_COLS][3]);
/* Evaluate a storage cell in a shared room coordinate system. Identical world
   vertices use identical arithmetic, including at the boundary between cells. */
void light_grid_at(const LightSet *s,float ambient,int ox,int oy,float out[LIGHT_ROWS][LIGHT_COLS][3]);
/* Inclusive vertex rectangle. Vertices outside it are left untouched. */
void light_grid_region_at(const LightSet *s,float ambient,int ox,int oy,int x0,int y0,int x1,int y1,float out[LIGHT_ROWS][LIGHT_COLS][3]);
/* Union a cell's lights into a room field, translating by an exact cell offset.
   Repeated lights shared by snapshots (Link) are counted once. Multiplicity
   within a cell is preserved, and LIGHT_MAX is enforced for the whole room. */
void light_merge(LightSet *room,const LightSet *cell,int dx,int dy);

/* A radius that wobbles between 0 and a random top (0.01 to `cap`) at 0.005 a tick: Link's lamp (cap 0.18) and the torches (0.15). */
typedef struct { float v, top; int up; uint32_t s; } Flicker;
void light_flicker_init(Flicker *f, uint32_t seed);
float light_flicker(Flicker *f, float cap);

/* A torch Link has just lit: the radius starts at 0.6 and grows 0.125 a tick to 1.8, the colour 0.075 a tick to 0.5. */
#define TORCH_RAMP 10
float light_torch_radius(int t);
float light_torch_rgb(int t);

/* oExplosionLight: eight frames of a bomb's blast. */
#define EXPLOSION_FRAMES 8
void light_explosion(int frame, float *radius, float rgb[3]);

/* Lighting_GetRoomStatus for one room. */
typedef struct {
	int level, gx, gy; /* the level and the room's top-left grid cell */
	int kind; /* ROOM_* */
	bool tent, boss_arena, moldorm;
	int darkness; /* the Darkness option: 0 Normal, 1 More, 2 All dark, 3 No lights */
	bool no_lights; /* Challenges[4]: Pitch Black */
	float roll; /* [0, 1): the room's one draw for Prob() */
} LightRoom;
bool light_room_dark(const LightRoom *r);
/* The chance a plain room of this level is dark before More: 0 for a level that is never dark, 1 for one that always is. */
float light_natural_chance(int level);

#endif
