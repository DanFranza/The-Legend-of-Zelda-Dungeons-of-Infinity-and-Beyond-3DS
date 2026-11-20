#include "dungeon.h"
#include "light.h"

#include <math.h>
#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

static float g_grid[LIGHT_ROWS][LIGHT_COLS][3];

static void curve_cases(void)
{
	CHECK(NEAR(light_curve(0), 2.2f / (1 + expf(-2.0f)), 1e-5f));
	CHECK(NEAR(light_curve(18), 1.1f, 1e-5f)); /* e^0 = 1 halves the 2.2 peak */
	CHECK(NEAR(light_curve(1000), 0.0185f, 1e-6f)); /* nothing falls below BaseLightIntensity */
	for (float d = 0; d < 80; d += 0.5f) CHECK(light_curve(d + 0.5f) <= light_curve(d) + 1e-6f);
}

static void grid_cases(void)
{
	LightSet s;
	light_clear(&s);
	CHECK(light_add(&s, 128, 112, 1.4f, 0.6f, 0.6f, 0.6f));
	light_grid(&s, 0, g_grid);
	const float peak = g_grid[14][16][0];
	CHECK(NEAR(peak, light_curve(0) * 0.6f + 0.0f, 0.02f)); /* the vertex under the light */
	CHECK(g_grid[0][0][0] < 0.03f); /* far corners keep only the floor */
	CHECK(g_grid[0][0][0] > 0.0f);
	CHECK(g_grid[14][17][0] < peak && g_grid[14][20][0] < g_grid[14][17][0]);
	/* more lights raise the floor, an ambient shifts everything */
	CHECK(light_add(&s, 40, 40, 1.8f, 0.5f, 0.5f, 0.5f));
	float before = g_grid[0][32][0];
	light_grid(&s, 0.2f, g_grid);
	CHECK(g_grid[0][32][0] > before + 0.19f);
	CHECK(g_grid[5][5][0] > g_grid[0][32][0]);
	/* the colour scales each channel */
	light_clear(&s);
	light_add(&s, 128, 112, 2.0f, 1.0f, 0.5f, 0.0f);
	light_grid(&s, 0, g_grid);
	CHECK(g_grid[14][16][0] > g_grid[14][16][1] && g_grid[14][16][1] > g_grid[14][16][2]);
	/* the cap: a 49th light is refused, as is an empty radius */
	light_clear(&s);
	for (int i = 0; i < LIGHT_MAX; i++) CHECK(light_add(&s, 10.0f * (float)i, 10, 1, 1, 1, 1));
	CHECK(!light_add(&s, 0, 0, 1, 1, 1, 1) && s.n == LIGHT_MAX);
	light_clear(&s);
	CHECK(!light_add(&s, 0, 0, 0, 1, 1, 1) && s.n == 0);
	/* a light off the screen still reaches in */
	light_add(&s, -8, 112, 2.25f, 0.65f, 0.65f, 0.65f);
	light_grid(&s, 0, g_grid);
	CHECK(g_grid[14][0][0] > g_grid[14][12][0]);
}

static void flicker_cases(void)
{
	Flicker f;
	light_flicker_init(&f, 7);
	float hi = 0, lo = 1;
	for (int i = 0; i < 5000; i++) {
		const float v = light_flicker(&f, 0.18f);
		if (v > hi) hi = v;
		if (v < lo) lo = v;
		CHECK(v >= 0 && v <= 0.18f + 1e-6f);
	}
	CHECK(hi > 0.1f && lo == 0);
	light_flicker_init(&f, 0);
	CHECK(light_flicker(&f, 0.15f) > 0); /* a zero seed still runs */
}

static void torch_cases(void)
{
	CHECK(NEAR(light_torch_radius(0), 0.6f, 1e-6f) && NEAR(light_torch_radius(4), 1.1f, 1e-6f) && NEAR(light_torch_radius(TORCH_RAMP), 1.8f, 1e-6f));
	CHECK(NEAR(light_torch_rgb(0), 0, 1e-6f) && NEAR(light_torch_rgb(4), 0.3f, 1e-6f) && NEAR(light_torch_rgb(TORCH_RAMP), 0.5f, 1e-6f));
	CHECK(light_torch_radius(50) == 1.8f && light_torch_rgb(50) == 0.5f);
	float r, c[3];
	light_explosion(0, &r, c);
	CHECK(r == 0.7f && c[0] == 1.5f && c[1] == 1.2f && c[2] == 0.5f);
	light_explosion(3, &r, c);
	CHECK(r == 1.3f && c[0] == 1.25f);
	light_explosion(99, &r, c);
	CHECK(r == 0.5f && c[2] == 0.025f);
	light_explosion(-4, &r, c);
	CHECK(r == 0.7f);
}

static LightRoom room(int level, int kind, float roll)
{
	LightRoom r = { 0 };
	r.level = level;
	r.kind = kind;
	r.roll = roll;
	return r;
}

static void room_cases(void)
{
	CHECK(light_natural_chance(0) == 0 && light_natural_chance(1) == 0 && light_natural_chance(13) == 0);
	CHECK(light_natural_chance(2) == 0.45f && light_natural_chance(9) == 0.45f && light_natural_chance(8) == 0.55f);
	CHECK(light_natural_chance(4) == 1 && light_natural_chance(11) == 1 && light_natural_chance(7) == 0.4f);
	/* a level that is never dark stays lit, however the roll falls */
	LightRoom r = room(1, ROOM_NORMAL, 0);
	CHECK(!light_room_dark(&r));
	r.darkness = 1;
	CHECK(light_room_dark(&r) == false); /* More does not darken a level with no chance */
	/* the roll against the chance */
	r = room(2, ROOM_NORMAL, 0.44f);
	CHECK(light_room_dark(&r));
	r.roll = 0.46f;
	CHECK(!light_room_dark(&r));
	r.darkness = 1; /* More adds 0.3 */
	CHECK(light_room_dark(&r));
	r.roll = 0.8f;
	CHECK(!light_room_dark(&r));
	r.darkness = 2;
	CHECK(light_room_dark(&r)); /* All dark forces it */
	r = room(4, ROOM_NORMAL, 0.99f);
	CHECK(light_room_dark(&r)); /* level 4 always is */
	/* forced states */
	r = room(1, ROOM_NORMAL, 0.9f);
	r.tent = true;
	CHECK(light_room_dark(&r));
	r = room(13, ROOM_NORMAL, 0.9f);
	r.no_lights = true;
	CHECK(light_room_dark(&r));
	r = room(3, ROOM_SHOP, 0.0f);
	CHECK(!light_room_dark(&r)); /* a shop is lit */
	r.darkness = 1;
	CHECK(!light_room_dark(&r));
	r.no_lights = true;
	CHECK(light_room_dark(&r)); /* unless Pitch Black */
	r = room(3, ROOM_SECRET_FAIRY, 0.0f);
	CHECK(!light_room_dark(&r));
	r = room(3, ROOM_SECRET_ZORA, 0.0f);
	CHECK(!light_room_dark(&r));
	/* boss arenas are lit, the Moldorm's is not */
	r = room(8, ROOM_NORMAL, 0.0f);
	r.boss_arena = true;
	CHECK(!light_room_dark(&r));
	r = room(11, ROOM_NORMAL, 0.99f);
	r.boss_arena = true;
	r.moldorm = true;
	CHECK(light_room_dark(&r));
	/* level 10: only a shop is lit */
	r = room(10, ROOM_NORMAL, 0.0f);
	CHECK(light_room_dark(&r));
	r.kind = ROOM_SHOP;
	CHECK(!light_room_dark(&r));
	/* level 6 follows the village map */
	r = room(6, ROOM_NORMAL, 0.99f);
	r.gx = 0; r.gy = 0;
	CHECK(light_room_dark(&r));
	r.gx = 7; r.gy = 7;
	CHECK(!light_room_dark(&r));
	r.gx = 6; r.gy = 1;
	CHECK(light_room_dark(&r));
	r.gx = 5; r.gy = 3;
	CHECK(!light_room_dark(&r));
	r.gx = 9; r.gy = 9;
	CHECK(!light_room_dark(&r));
}

int main(void)
{
	curve_cases();
	grid_cases();
	flicker_cases();
	torch_cases();
	room_cases();
	if (failures) { printf("%d failure(s)\n", failures); return 1; }
	puts("ok");
	return 0;
}
