#include "boss_int.h"
#include <string.h>

/* The four bosses of the original: Armos (level 3), Lanmola (7), Moldorm (11) and Aghanim (13). Each lives in its own file;
   this one holds what they share and dispatches Game's calls. */

float boss_dir(float x1, float y1, float x2, float y2)
{
	float a = atan2f(-(y2 - y1), x2 - x1) / DEG2RAD;
	if (a < 0) a += 360;
	return a >= 360 ? a - 360 : a;
}

float boss_angle_diff(float a, float b) { return fmodf(fmodf(a - b + 540.0f, 360.0f) + 360.0f, 360.0f) - 180.0f; }

void boss_unit(float dx, float dy, float *ux, float *uy)
{
	const float len = hypotf(dx, dy);
	if (len < 0.0001f) { *ux = *uy = 0; return; }
	*ux = dx / len; *uy = dy / len;
}

bool boss_alarm_due(Boss *b, int n)
{
	if (b->alarm[n] <= 0) return false;
	return --b->alarm[n] == 0;
}

void boss_shuffle(Game *g, int *a, int n)
{
	for (int i = n - 1; i > 0; i--) {
		const int j = game_irand(g, 0, i), t = a[i];
		a[i] = a[j]; a[j] = t;
	}
}

void boss_boom(Game *g, float x, float y)
{
	for (int i = 8; i < BOSS_PIECES; i++) {
		BossPiece *pc = &g->boss.pc[i];
		if (pc->alive || pc->boom > 0) continue;
		*pc = (BossPiece){ .x = x, .y = y, .boom = 24 };
		break;
	}
	g->events |= EV_BOMB_BLOW;
}

void boss_defeat(Game *g, float x, float y)
{
	Boss *b = &g->boss;
	b->alive = false;
	g->boss_dead = true;
	memset(g->shots, 0, sizeof g->shots);
	g->events |= EV_BOSS_DIE;
	g->stats[GS_KILLS]++;
	/* Curse_CheckTask counts each Lanmola worm and Moldorm's last explosion; Armos and Aghanim do not count. */
	if (b->kind == BOSS_LANMOLA) game_curse_task(g, CT_KILL, -1, 3);
	else if (b->kind == BOSS_MOLDORM) game_curse_task(g, CT_KILL, -1, 1);
	for (int side = 0; side < 4; side++) for (int k = 0; k < g->edges[side].n; k++) {
		const DunSide *edge = &g->edges[side];
		if (edge->status[k] != DOOR_EXIT && edge->status[k] != DOOR_SWITCH) continue;
		const int pos = edge->pos[k];
		for (int t = (pos - DUN_DOOR_HALF) / TILE; t <= (pos + DUN_DOOR_HALF - 1) / TILE; t++) {
			const bool horiz = side == SIDE_TOP || side == SIDE_BOTTOM;
			const int x = horiz ? t : side == SIDE_LEFT ? 0 : COLS - 1;
			const int y = !horiz ? t : side == SIDE_TOP ? 0 : ROWS - 1;
			if (g->tiles[y][x] == 9) g->tiles[y][x] = edge->status[k] == DOOR_EXIT ? 2 : 0;
		}
	}
	if (x < 24) x = 24;
	if (x > ROOM_W - 24) x = ROOM_W - 24;
	if (y < 32) y = 32;
	if (y > ROOM_H - 32) y = ROOM_H - 32;
	if (!g->container_taken && g->level != DUN_LEVELS) g->pickups[0] = (Pickup){ x, y, PICK_CONTAINER, 1, true, 0, game_floor_at(g, x, y) };
	if (g->level == DUN_LEVELS) {
		g->win_timer = FINAL_WIN_TICKS;
		g->stats[GS_WON]++;
		g->win_ticks = g->play_ticks ? g->play_ticks : 1;
	}
}

bool boss_touch(Game *g, const Mask *m, float ax, float ay, float from_x, float from_y, float speed, int ticks, float hearts)
{
	return game_link_touches(&g->p, m, ax, ay) && game_link_hit(g, from_x, from_y, speed, ticks, hearts);
}

void boss_spawn(Game *g)
{
	Boss *b = &g->boss;
	*b = (Boss){ 0 };
	b->kind = g->level == 3 ? BOSS_ARMOS : g->level == 7 ? BOSS_LANMOLA : g->level == 11 ? BOSS_MOLDORM : g->level == 13 ? BOSS_AGHANIM : BOSS_NONE;
	if (b->kind == BOSS_NONE) return;
	b->alive = true;
	switch (b->kind) {
	case BOSS_ARMOS: armos_spawn(g); break;
	case BOSS_LANMOLA: lanmola_spawn(g); break;
	case BOSS_MOLDORM: moldorm_spawn(g); break;
	default: aghanim_spawn(g); break;
	}
}

float game_boss_health(const Game *g)
{
	const Boss *b = &g->boss;
	if (!b->alive) return 0;
	float h = 0;
	switch (b->kind) {
	case BOSS_ARMOS: h = armos_health(g); break;
	case BOSS_LANMOLA: h = lanmola_health(g); break;
	case BOSS_MOLDORM: h = moldorm_health(g); break;
	case BOSS_AGHANIM: h = aghanim_health(g); break;
	default: break;
	}
	return h < 0 ? 0 : h > 1 ? 1 : h;
}

/* 0 up, 1 down, 2 left, 3 right. Only Aghanim turns; the others look down. */
int game_boss_facing(const Game *g)
{
	const Boss *b = &g->boss;
	if (b->kind != BOSS_AGHANIM) return 1;
	switch (b->dir_code) {
	case 1: return 0;
	case 3: return 2;
	case 4: return 3;
	default: return 1;
	}
}

void boss_fade(Game *g)
{
	for (int i = 0; i < BOSS_PIECES; i++)
		if (!g->boss.pc[i].alive && g->boss.pc[i].boom > 0) g->boss.pc[i].boom--;
}

bool boss_update(Game *g)
{
	Boss *b = &g->boss;
	boss_fade(g);
	switch (b->kind) {
	case BOSS_ARMOS: return armos_update(g);
	case BOSS_LANMOLA: return lanmola_update(g);
	case BOSS_MOLDORM: return moldorm_update(g);
	case BOSS_AGHANIM: return aghanim_update(g);
	default: return false;
	}
}

static bool part(const Game *g, int i, const Mask **m, float *ax, float *ay)
{
	switch (g->boss.kind) {
	case BOSS_ARMOS: return armos_part(g, i, m, ax, ay);
	case BOSS_LANMOLA: return lanmola_part(g, i, m, ax, ay);
	case BOSS_MOLDORM: return moldorm_part(g, i, m, ax, ay);
	case BOSS_AGHANIM: return aghanim_part(g, i, m, ax, ay);
	default: return false;
	}
}

static bool hit(Game *g, int i, int wclass, float fx, float fy)
{
	switch (g->boss.kind) {
	case BOSS_ARMOS: return armos_hit(g, i, wclass, fx, fy);
	case BOSS_LANMOLA: return lanmola_hit(g, i, wclass, fx, fy);
	case BOSS_MOLDORM: return moldorm_hit(g, i, wclass, fx, fy);
	case BOSS_AGHANIM: return aghanim_hit(g, i, wclass, fx, fy);
	default: return false;
	}
}

bool boss_hit_rect(Game *g, int wclass, float l, float t, float r, float bt)
{
	bool any = false;
	if (!g->boss.alive) return false;
	for (int i = 0; i < BOSS_PIECES; i++) {
		const Mask *m;
		float ax, ay;
		if (part(g, i, &m, &ax, &ay) && mask_overlap_rect(m, ax, ay, l, t, r, bt)) any |= hit(g, i, wclass, (l + r) / 2, (t + bt) / 2);
	}
	return any;
}

bool boss_hit_circle(Game *g, int wclass, float cx, float cy, float radius)
{
	bool any = false;
	if (!g->boss.alive) return false;
	for (int i = 0; i < BOSS_PIECES; i++) {
		const Mask *m;
		float ax, ay;
		if (part(g, i, &m, &ax, &ay) && mask_overlap_circle(m, ax, ay, cx, cy, radius)) any |= hit(g, i, wclass, cx, cy);
	}
	return any;
}

bool boss_hit_mask(Game *g, int wclass, const Mask *m, float x, float y)
{
	bool any = false;
	if (!g->boss.alive) return false;
	for (int i = 0; i < BOSS_PIECES; i++) {
		const Mask *pm;
		float ax, ay;
		if (part(g, i, &pm, &ax, &ay) && mask_overlap(m, x, y, pm, ax, ay)) any |= hit(g, i, wclass, x, y);
	}
	return any;
}

bool boss_sword_hit(Game *g, int wclass)
{
	bool any = false;
	if (!g->boss.alive) return false;
	for (int i = 0; i < BOSS_PIECES; i++) {
		const Mask *m;
		float ax, ay;
		if (part(g, i, &m, &ax, &ay) && game_sword_hits(&g->p, m, ax, ay, true)) any |= hit(g, i, wclass, g->p.x, g->p.y);
	}
	return any;
}

bool boss_lift_bomb(Game *g) { return g->boss.alive && g->boss.kind == BOSS_AGHANIM && aghanim_lift_bomb(g); }
bool boss_throw_bomb(Game *g) { return g->boss.alive && g->boss.kind == BOSS_AGHANIM && aghanim_throw_bomb(g); }
