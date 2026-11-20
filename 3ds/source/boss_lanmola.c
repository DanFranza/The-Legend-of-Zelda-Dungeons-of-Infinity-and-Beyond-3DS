#include "boss_int.h"

/* Lanmola (level 7), recovered from oBoss_Lanmola and oBoss_Lanmola_Body: three eight-section worms that burrow, surface at a random
   spot, arc over the room along one of three paths and dive again. Only a head can be hurt, and only while it is not flashing. */

#define WORMS 3
#define SECTIONS 8 /* head, six bodies, tail */
#define SPAWN_GAP 8
#define SPEED 0.75f
#define MAX_POINTS 33

typedef struct { int n; float k, step, reach; float pts[MAX_POINTS][2]; } Path;
/* The curves are the original's path resources: y against x, read as the section's z velocity (divided by `k`) along the path
   time, which runs 0 to 1 over the curve's length. `reach` is how far over the floor a section travels, plus a margin of 24. */
static const Path PATHS[3] = {
	{ 17, 45, 0.0075f, 107, { { 0.75f, 82.75f }, { 34.39f, 9.49f }, { 42.31f, -2.04f }, { 54.19f, -9.41f }, { 65.07f, -12.49f }, { 82.88f, -14.33f }, { 94.76f, -14.33f }, { 107.62f, -7.57f }, { 111.58f, -0.20f }, { 115.54f, 10.25f }, { 124.44f, 31.41f }, { 140.28f, 44.86f }, { 154.13f, 44.72f }, { 167.98f, 41.11f }, { 179.86f, 28.89f }, { 189.75f, 10.18f }, { 252.70f, -102.18f } } },
	{ 33, 85, 0.0065f, 122, { { 0.75f, 180.25f }, { 69.36f, -16.36f }, { 88.97f, -33.46f }, { 106.94f, -40.59f }, { 136.34f, -44.86f }, { 155.95f, -44.86f }, { 177.19f, -29.19f }, { 183.72f, -12.09f }, { 190.25f, 12.13f }, { 211.32f, 51.16f }, { 238.52f, 79.34f }, { 256.09f, 86.05f }, { 278.96f, 75.65f }, { 296.44f, 55.35f }, { 312.78f, 11.97f }, { 321.98f, -13.49f }, { 330.75f, -30.45f }, { 341.77f, -41.62f }, { 358.28f, -46.03f }, { 378.55f, -42.25f }, { 389.23f, -36.01f }, { 399.37f, -20.20f }, { 405.23f, 1.24f }, { 420.74f, 39.26f }, { 436.75f, 59.37f }, { 450.15f, 72.35f }, { 473.59f, 83.64f }, { 494.73f, 84.64f }, { 504.42f, 79.62f }, { 520.67f, 70.65f }, { 536.43f, 52.87f }, { 555.13f, 27.67f }, { 699.29f, -234.18f } } },
	{ 2, 40, 0.015f, 52, { { 1.31f, 81.96f }, { 162.19f, -97.41f } } },
};
/* LinkWeaponEffects of a head. */
static const float EFFECTS[WC_COUNT] = { FX_SWORD, -1, 1.5f, -1, -1, 0, 1, 1, -1, 1, 1 };

static float path_y(int path, float t)
{
	const Path *p = &PATHS[path - 1];
	float seg[MAX_POINTS], total = 0;
	for (int i = 0; i + 1 < p->n; i++) {
		seg[i] = hypotf(p->pts[i + 1][0] - p->pts[i][0], p->pts[i + 1][1] - p->pts[i][1]);
		total += seg[i];
	}
	float d = (t < 0 ? 0 : t > 1 ? 1 : t) * total;
	for (int i = 0; i + 1 < p->n; i++) {
		if (d <= seg[i] || i + 2 == p->n) {
			const float f = seg[i] > 0 ? fminf(d / seg[i], 1) : 0;
			return p->pts[i][1] + (p->pts[i + 1][1] - p->pts[i][1]) * f;
		}
		d -= seg[i];
	}
	return 0;
}

float lanmola_vz(int path, float time) { return path_y(path, time) / PATHS[path - 1].k; }
float lanmola_time_step(int path) { return PATHS[path - 1].step; }

void lanmola_spawn(Game *g)
{
	Boss *b = &g->boss;
	b->count = WORMS * SECTIONS;
	b->worms_left = WORMS;
	for (int w = 0; w < WORMS; w++) {
		b->worm[w] = (Worm){ .energy = combat_energy(game_energy_index(g, 11)), .phase = WORM_WAIT, .timer = game_irand(g, 160, 240) };
		for (int i = 0; i < SECTIONS; i++) b->pc[w * SECTIONS + i] = (BossPiece){ .role = i == 0 ? 0 : i == SECTIONS - 1 ? 2 : 1, .worm = w };
	}
}

float lanmola_health(const Game *g)
{
	float sum = 0;
	for (int w = 0; w < WORMS; w++) sum += g->boss.worm[w].energy > 0 ? g->boss.worm[w].energy : 0;
	return sum / (WORMS * combat_energy(game_energy_index(g, 11)));
}

static bool line_free(const Game *g, float x, float y, float deg, float len)
{
	for (float d = 0; d <= len; d += 4)
		if (game_wall(g, x + boss_lenx(d, deg), y + boss_leny(d, deg))) return false;
	return true;
}

/* Picks the path and the heading the worm surfaces with: any of the 72 headings but downwards (240 to 300 degrees) along which the
   whole arc stays off the walls; a straight dash on path 3 when none is free. */
static void choose_heading(Game *g, Worm *wm)
{
	int free_angles[72], n = 0;
	wm->path = game_irand(g, 1, 3);
	for (int a = 0; a < 360; a += 5)
		if ((a < 240 || a > 300) && line_free(g, wm->x, wm->y, (float)a, PATHS[wm->path - 1].reach + 24)) free_angles[n++] = a;
	if (n > 0) { wm->angle = (float)free_angles[game_irand(g, 0, n - 1)]; return; }
	wm->path = 3;
	do wm->angle = (float)(5 * game_irand(g, 0, 71)); while (wm->angle >= 240 && wm->angle <= 300);
}

static void surface(Game *g, int w)
{
	Boss *b = &g->boss;
	Worm *wm = &b->worm[w];
	choose_heading(g, wm);
	wm->vx = boss_lenx(SPEED, wm->angle);
	wm->vy = boss_leny(SPEED, wm->angle);
	wm->phase = WORM_LIVE;
	wm->spawned = 0;
	wm->delay = 0;
	/* The head breaks the ground in a ring of rocks, a second ring once it is the last worm. */
	for (int sx = -1; sx <= 1; sx += 2)
		for (int sy = -1; sy <= 1; sy += 2) shot_fire_ex(g, wm->x, wm->y, 2.25f * sx, 2.25f * sy, PROJ_ROCK, 2.0f, 1.25f, 12, 1, game_floor_at(g, ROOM_W / 2, ROOM_H / 2));
	if (b->worms_left == 1) {
		shot_fire_ex(g, wm->x, wm->y, 2.25f, 0, PROJ_ROCK, 2.0f, 1.25f, 12, 1, game_floor_at(g, ROOM_W / 2, ROOM_H / 2));
		shot_fire_ex(g, wm->x, wm->y, -2.25f, 0, PROJ_ROCK, 2.0f, 1.25f, 12, 1, game_floor_at(g, ROOM_W / 2, ROOM_H / 2));
		shot_fire_ex(g, wm->x, wm->y, 0, 2.25f, PROJ_ROCK, 2.0f, 1.25f, 12, 1, game_floor_at(g, ROOM_W / 2, ROOM_H / 2));
		shot_fire_ex(g, wm->x, wm->y, 0, -2.25f, PROJ_ROCK, 2.0f, 1.25f, 12, 1, game_floor_at(g, ROOM_W / 2, ROOM_H / 2));
	}
}

static void spawn_section(Boss *b, int w)
{
	Worm *wm = &b->worm[w];
	BossPiece *pc = &b->pc[w * SECTIONS + wm->spawned];
	const int role = pc->role;
	*pc = (BossPiece){ .x = wm->x, .y = wm->y, .vx = wm->vx, .vy = wm->vy, .alive = true, .role = role, .worm = w };
	wm->spawned++;
}

static const Mask *section_mask(const BossPiece *pc) { return &MASK_LANMOLA[pc->role]; }

static bool worm_step(Game *g, int w)
{
	Boss *b = &g->boss;
	Worm *wm = &b->worm[w];
	BossPiece *pcs = &b->pc[w * SECTIONS];
	if (wm->flash > 0) wm->flash--;
	if (pcs[0].lock > 0) pcs[0].lock--;
	switch (wm->phase) {
	case WORM_WAIT:
		if (--wm->timer > 0) break;
		wm->x = (float)(64 + game_irand(g, 0, 128));
		wm->y = (float)(64 + game_irand(g, 0, 96));
		wm->phase = WORM_DIRT1;
		wm->timer = 30;
		break;
	case WORM_DIRT1:
		if (--wm->timer > 0) break;
		wm->phase = WORM_DIRT2;
		wm->timer = 60;
		break;
	case WORM_DIRT2:
		if (--wm->timer > 0) break;
		surface(g, w);
		spawn_section(b, w);
		wm->delay = SPAWN_GAP;
		break;
	case WORM_LIVE: {
		if (wm->spawned < SECTIONS && --wm->delay <= 0) {
			spawn_section(b, w);
			wm->delay = SPAWN_GAP;
		}
		const Path *path = &PATHS[wm->path - 1];
		for (int i = 0; i < SECTIONS; i++) {
			BossPiece *pc = &pcs[i];
			if (!pc->alive) continue;
			pc->vz = lanmola_vz(wm->path, pc->time);
			pc->time += path->step;
			pc->z += pc->vz;
			pc->x += pc->vx; pc->y += pc->vy;
			if (pc->vz < 0 && pc->z <= 8) {
				pc->alive = false;
				if (pc->role == 2) { wm->phase = WORM_WAIT; wm->timer = game_irand(g, 30, 60); wm->spawned = 0; }
			}
		}
		if (wm->phase != WORM_LIVE) break;
		for (int i = 0; i < SECTIONS; i++) {
			const BossPiece *pc = &pcs[i];
			if (!pc->alive) continue;
			const Mask *m = section_mask(pc);
			if (boss_touch(g, m, pc->x - m->ax, pc->y - pc->z - m->ay, pc->x, pc->y, 1.25f, 12, 2.25f)) return true;
		}
		break;
	}
	case WORM_DYING:
		if (--wm->timer > 0) break;
		wm->timer = 16;
		for (int i = SECTIONS - 1; i >= 0; i--) {
			BossPiece *pc = &pcs[i];
			if (!pc->alive) { if (i == 0) wm->phase = WORM_GONE; continue; }
			pc->alive = false;
			pc->boom = 24;
			g->events |= EV_BOMB_BLOW;
			if (i == 0) { wm->phase = WORM_GONE; b->hx = pc->x; b->hy = pc->y - pc->z; }
			break;
		}
		if (wm->phase == WORM_GONE && b->alarm[7] == 0) {
			bool all = true;
			for (int k = 0; k < WORMS; k++) all = all && b->worm[k].phase == WORM_GONE;
			if (all) b->alarm[7] = 24;
		}
		break;
	default: break;
	}
	return false;
}

bool lanmola_update(Game *g)
{
	Boss *b = &g->boss;
	if (boss_alarm_due(b, 7)) { boss_defeat(g, b->hx, b->hy); return false; }
	for (int w = 0; w < WORMS; w++)
		if (worm_step(g, w)) return true;
	return false;
}

bool lanmola_part(const Game *g, int i, const Mask **m, float *ax, float *ay)
{
	const int w = i / SECTIONS;
	if (w >= WORMS || i % SECTIONS != 0) return false;
	const BossPiece *head = &g->boss.pc[i];
	if (g->boss.worm[w].phase != WORM_LIVE || !head->alive) return false;
	*m = section_mask(head);
	*ax = head->x - (*m)->ax;
	*ay = head->y - head->z - (*m)->ay;
	return true;
}

bool lanmola_hit(Game *g, int i, int wclass, float fx, float fy)
{
	(void)fx; (void)fy;
	Boss *b = &g->boss;
	const int w = i / SECTIONS;
	if (w >= WORMS || i % SECTIONS != 0) return false;
	Worm *wm = &b->worm[w];
	BossPiece *head = &b->pc[i];
	if (wm->phase != WORM_LIVE || !head->alive || EFFECTS[wclass] == 0) return false;
	if (wm->flash > 0 || head->lock > 0) return true;
	const HitResult r = combat_weapon_hit(wclass, EFFECTS[wclass], game_attack(&g->p), game_energy_index(g, 11));
	if (r.kind == HIT_CLINK) {
		head->lock = 20;
		g->events |= EV_CLINK;
	} else if (r.kind == HIT_KNOCK || r.kind == HIT_STUN) {
		wm->energy -= r.damage;
		wm->flash = 40;
		g->events |= EV_HIT | EV_BOSS_HIT;
		if (wm->energy <= 0.05f) {
			wm->energy = 0;
			wm->phase = WORM_DYING;
			wm->timer = 16;
			b->worms_left--;
		}
	}
	return true;
}
