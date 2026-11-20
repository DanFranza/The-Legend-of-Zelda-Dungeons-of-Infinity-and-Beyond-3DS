#include "boss_int.h"
#include <string.h>

/* Moldorm (level 11), recovered from oBoss_Moldorm and its parts: a head that wheels around the room dragging three body links and a
   tail. The head bounces Link back without harm, the links hurt him, and only a blow on the tail counts, and only while the tail
   is clear of the rest. */

/* Controller states (the original's own numbers). */
enum { M_IDLE = 0, M_MOVE = 3, M_START = 8, M_STUNNED = 12, M_DYING = 19 };
#define BODIES 4 /* BodyL, BodyL, BodyS, tail */
#define TAIL 4 /* pc[TAIL] */
static const int TRAIL[BODIES][2] = { { 16, 10 }, { 29, 19 }, { 40, 26 }, { 48, 31 } };
static const float SPEED[2] = { 1.6f, 2.2f };
static const float HEAD_EFFECTS[WC_COUNT] = { 0.5f, -1, -1, -1, -1, 0, -1, -1, -1, -1, -1 };
static const float TAIL_EFFECTS[WC_COUNT] = { 0.5f, -1, 0.5f, -1, -1, 0, 0.5f, 0.5f, -1, 0.5f, 0.5f };

static const Mask *mask_of(int i) { return &MASK_MOLDORM[i == 0 ? 0 : i == TAIL ? 2 : 1]; }
static void origin(const BossPiece *pc, int i, float *ax, float *ay)
{
	const Mask *m = mask_of(i);
	*ax = pc->x - m->ax;
	*ay = pc->y - m->ay;
}

void moldorm_spawn(Game *g)
{
	Boss *b = &g->boss;
	b->count = BODIES + 1;
	b->pc[0] = (BossPiece){ .x = 128, .y = 80, .alive = true };
	for (int i = 1; i <= BODIES; i++) b->pc[i] = (BossPiece){ .x = 128, .y = 80, .alive = true, .role = i == 4 ? 3 : i == 3 ? 2 : 1 };
	b->dir = 270;
	b->energy = b->max_energy = combat_energy(game_energy_index(g, 12));
	b->state = M_START;
	b->alarm[0] = 200;
	b->finals = 8;
	b->death = BODIES - 1;
	for (int i = 0; i < BOSS_HISTORY; i++) { b->hist[i][0] = 128; b->hist[i][1] = 80; }
}

float moldorm_health(const Game *g) { return g->boss.energy / g->boss.max_energy; }

static bool sees_link(const Game *g)
{
	const Boss *b = &g->boss;
	const Mask *m = &MASK_LINK_HIT[0];
	const float lx = g->p.x - m->ax, ly = g->p.y + LINK_ORIGIN_Y - m->ay;
	for (float d = 0; d <= 128; d += 4) {
		const float x = b->pc[0].x + boss_lenx(d, b->dir), y = b->pc[0].y + boss_leny(d, b->dir);
		if (mask_overlap_rect(m, lx, ly, x, y, x + 1, y + 1)) return true;
	}
	return false;
}

static int choose2(Game *g, int a, int b) { return game_irand(g, 0, 1) ? a : b; }

static void destroy_body(Game *g, int i)
{
	BossPiece *pc = &g->boss.pc[1 + i];
	boss_boom(g, pc->x, pc->y);
	pc->alive = false;
}

/* Alarm 5 in state 19: the links go one by one, then the head blows up in a burst of explosions. */
static void death_chain(Game *g)
{
	Boss *b = &g->boss;
	BossPiece *head = &b->pc[0];
	for (int i = b->death; i >= 0; i--) {
		if (!b->pc[1 + i].alive) continue;
		destroy_body(g, i);
		b->death = i - 1;
		b->alarm[5] = i == 0 ? 60 : 20;
		return;
	}
	b->death = -1;
	boss_boom(g, head->x + game_irand(g, -12, 12), head->y + game_irand(g, -12, 12));
	if (b->finals <= 2) head->alive = false;
	if (--b->finals <= 0) b->alarm[7] = 20;
	else b->alarm[5] = 10;
}

static void move_head(Game *g)
{
	Boss *b = &g->boss;
	BossPiece *h = &b->pc[0];
	if (b->state != M_MOVE) return;
	b->pc[0].vx = boss_lenx(SPEED[b->speed_index], b->dir);
	b->pc[0].vy = boss_leny(SPEED[b->speed_index], b->dir);
	b->dir = fmodf(b->dir + b->dirv * 5 + 360, 360);
	if (b->hunt && sees_link(g)) {
		b->dirv = 0;
		b->alarm[1] = game_irand(g, 40, 60);
		b->hunt = false;
	}
	const Mask *m = mask_of(0);
	bool wall = false;
	float nx = h->x + h->vx;
	if (box_free(g, nx - m->ax, h->y - m->ay, m)) h->x = nx; else { h->vx = -h->vx; wall = true; }
	float ny = h->y + h->vy;
	if (box_free(g, h->x - m->ax, ny - m->ay, m)) h->y = ny; else { h->vy = -h->vy; wall = true; }
	/* only a wall turns the heading into the rebounded velocity; the wheeling of DirV is otherwise kept */
	if (wall && (h->vx != 0 || h->vy != 0)) b->dir = boss_dir(0, 0, h->vx, h->vy);
}

bool moldorm_update(Game *g)
{
	Boss *b = &g->boss;
	BossPiece *h = &b->pc[0];
	if (boss_alarm_due(b, 0)) { b->state = M_MOVE; b->alarm[1] = 30; }
	if (boss_alarm_due(b, 1)) {
		b->dirv = b->dirv == 0 ? choose2(g, -1, 1) : choose2(g, -b->dirv, 0);
		b->alarm[1] = game_irand(g, 20, 60);
	}
	if (boss_alarm_due(b, 2)) { b->state = M_IDLE; b->alarm[3] = 32; }
	if (boss_alarm_due(b, 3)) {
		b->state = M_MOVE;
		const float turn = boss_angle_diff(boss_dir(h->x, h->y, g->p.x, g->p.y), b->dir);
		b->dirv = turn > 0 ? 1 : turn < 0 ? -1 : 0;
		b->hunt = true;
		b->alarm[1] = 0;
		b->alarm[6] = 90;
		if (b->energy <= 7) b->speed_index = 1;
	}
	if (boss_alarm_due(b, 6)) { b->hunt = false; b->dirv = 0; b->alarm[1] = game_irand(g, 20, 60); }
	if (boss_alarm_due(b, 5)) death_chain(g);
	if (boss_alarm_due(b, 7)) { boss_defeat(g, h->x, h->y); return false; }

	for (int i = 0; i <= BODIES; i++)
		if (b->pc[i].lock > 0) b->pc[i].lock--;
	if (b->state != M_DYING) {
		float ax, ay;
		origin(h, 0, &ax, &ay);
		if (game_link_touches(&g->p, mask_of(0), ax, ay)) game_link_bounce(g, h->x, h->y, 3, 14);
		for (int i = 1; i < BODIES; i++) {
			if (!b->pc[i].alive) continue;
			origin(&b->pc[i], i, &ax, &ay);
			if (boss_touch(g, mask_of(i), ax, ay, b->pc[i].x, b->pc[i].y, 2, 12, 2.75f)) return true;
		}
		memmove(b->hist[1], b->hist[0], (BOSS_HISTORY - 1) * sizeof b->hist[0]);
		b->hist[0][0] = h->x; b->hist[0][1] = h->y;
	}
	move_head(g);
	if (b->state != M_DYING)
		for (int i = 0; i < BODIES; i++) {
			b->pc[1 + i].x = b->hist[TRAIL[i][b->speed_index]][0];
			b->pc[1 + i].y = b->hist[TRAIL[i][b->speed_index]][1];
		}
	return false;
}

bool moldorm_part(const Game *g, int i, const Mask **m, float *ax, float *ay)
{
	const Boss *b = &g->boss;
	if (i != 0 && i != TAIL) return false;
	if (!b->pc[i].alive || b->state == M_DYING) return false;
	*m = mask_of(i);
	origin(&b->pc[i], i, ax, ay);
	return true;
}

static bool tail_clear(const Game *g)
{
	const Boss *b = &g->boss;
	float tx, ty, ax, ay;
	origin(&b->pc[TAIL], TAIL, &tx, &ty);
	for (int i = 0; i <= 2; i++) { /* the head and the two BodyL; BodyS (pc[3]) does not count */
		if (!b->pc[i].alive) continue;
		origin(&b->pc[i], i, &ax, &ay);
		if (mask_overlap(mask_of(TAIL), tx, ty, mask_of(i), ax, ay)) return false;
	}
	return true;
}

bool moldorm_hit(Game *g, int i, int wclass, float fx, float fy)
{
	(void)fx; (void)fy;
	Boss *b = &g->boss;
	BossPiece *pc = &b->pc[i];
	if (i != 0 && i != TAIL) return false;
	if (!pc->alive || b->state == M_DYING) return false;
	const float effect = (i == 0 ? HEAD_EFFECTS : TAIL_EFFECTS)[wclass];
	if (effect == 0) return false;
	if (pc->lock > 0) return true;
	const HitResult r = combat_weapon_hit(wclass, effect, game_attack(&g->p), game_energy_index(g, 12));
	if (r.kind == HIT_CLINK) {
		pc->lock = 20;
		g->events |= EV_CLINK;
		return true;
	}
	if (r.kind != HIT_LOCK) return true;
	pc->lock = 30;
	if (i == 0) {
		game_link_bounce(g, pc->x, pc->y, 3, 14);
		return true;
	}
	if (g->p.bounce > 0 || b->state != M_MOVE || !tail_clear(g)) return true;
	const float damage = wclass == WC_SWORD ? combat_sword_damage(game_attack(&g->p), game_energy_index(g, 12)) : wclass == WC_ARROW ? 1.5f : 1.0f;
	b->energy -= damage;
	g->events |= EV_BOSS_HIT;
	if (b->energy <= 0.05f) {
		b->energy = 0;
		b->state = M_DYING;
		destroy_body(g, BODIES - 1);
		b->death = BODIES - 2;
		b->alarm[5] = 120;
		for (int n = 0; n < 5; n++) b->alarm[n] = 0;
		b->alarm[6] = 0;
	} else {
		b->state = M_STUNNED;
		b->alarm[2] = 30;
	}
	return true;
}
