#include "boss_int.h"

/* Armos Knights (level 3), recovered from oBoss_Armos_C and oBoss_Armos. Six knights share one controller: they wake, shake, then walk
   in patterns while hopping together; once five are down the last one jumps at Link and stomps. */

#define KNIGHTS 6
#define KNIGHT_SPEED 1.25f
#define KNOCK_SPEED 4.0f
/* Controller and knight states (the original's own numbers). */
enum { A_SLEEP = 0, A_SHAKE = 1, A_WALK = 5, A_LAST = 7, A_DYING = 19 };
static const float START_ANGLE[KNIGHTS] = { -120, -60, 0, -180, -240, -300 };
static const int DURATION[4] = { 130, 460, 170, 120 };
/* LinkWeaponEffects, in WC_* order: table 0 while a knight can be hurt, table 1 otherwise. */
static const float T0[WC_COUNT] = { FX_SWORD, -1, 1.5f, -1, -1, 2, 1, 1, -1, 1, 1 };
static const float T1[WC_COUNT] = { -1, -1, -1, -1, -1, 0, -1, -1, -1, -1, -1 };

static void clamp_waypoint(float *x, float *y)
{
	*x = *x < 56 ? 56 : *x > 200 ? 200 : *x;
	*y = *y < 64 ? 64 : *y > 208 ? 208 : *y;
}

static void aim(BossPiece *k)
{
	float ux, uy;
	boss_unit(k->wx - k->x, k->wy - k->y, &ux, &uy);
	k->vx = ux * KNIGHT_SPEED; k->vy = uy * KNIGHT_SPEED;
}

/* MoveToWaypoint: each axis snaps onto the waypoint once the next step would reach it; true when both have. */
static bool move_to_waypoint(BossPiece *k)
{
	if (k->vx != 0 && ((k->vx > 0 && k->x + k->vx >= k->wx) || (k->vx < 0 && k->x + k->vx <= k->wx))) { k->x = k->wx; k->vx = 0; }
	if (k->vy != 0 && ((k->vy > 0 && k->y + k->vy >= k->wy) || (k->vy < 0 && k->y + k->vy <= k->wy))) { k->y = k->wy; k->vy = 0; }
	return k->x == k->wx && k->y == k->wy;
}

static bool living(const BossPiece *k) { return k->alive && k->energy > 0.05f; }

void armos_spawn(Game *g)
{
	Boss *b = &g->boss;
	b->count = KNIGHTS;
	b->left = KNIGHTS;
	b->last = -1;
	b->radius = 75;
	b->shake_dir = 1;
	b->lx = ROOM_W / 2; b->ly = ROOM_H / 2;
	for (int i = 0; i < KNIGHTS; i++)
		b->pc[i] = (BossPiece){ .x = 80 + (i % 3) * 48, .y = 100 + (i / 3) * 48, .energy = combat_energy(game_energy_index(g, 10)), .time = START_ANGLE[i], .angle = START_ANGLE[i], .alive = true };
	b->alarm[1] = 160;
}

float armos_health(const Game *g)
{
	float sum = 0;
	for (int i = 0; i < KNIGHTS; i++)
		if (living(&g->boss.pc[i])) sum += g->boss.pc[i].energy / combat_energy(game_energy_index(g, 10));
	return sum / KNIGHTS;
}

/* Waypoints_Set: every living knight heads for its point of the current pattern. */
static void waypoints_set(Boss *b)
{
	for (int i = 0; i < KNIGHTS; i++) {
		BossPiece *k = &b->pc[i];
		if (!living(k)) continue;
		k->angle = k->time;
		float x, y;
		switch (b->pattern) {
		case 0:
		case 1: x = roundf(128 + 75 * cosf(k->time * DEG2RAD)); y = roundf(128 + 75 * sinf(k->time * DEG2RAD)); break;
		case 2: x = 53 + i * 30; y = 64; break;
		default: x = 53 + i * 30; y = 216; break;
		}
		clamp_waypoint(&x, &y);
		k->wx = x; k->wy = y;
		if (k->state != ES_KNOCK) aim(k);
	}
	b->shrink = b->expand = false;
	b->alarm[0] = DURATION[b->pattern];
	if (b->pattern == 0) b->alarm[3] = 220;
}

static void enter_dying(Boss *b)
{
	b->state = A_DYING;
	for (int n = 0; n < 7; n++) b->alarm[n] = 0;
	b->alarm[7] = 30; /* the last knight's explosion, then the heart container */
}

static void kill(Game *g, int i)
{
	Boss *b = &g->boss;
	BossPiece *k = &b->pc[i];
	k->alive = false;
	k->boom = 24;
	k->vx = k->vy = 0;
	g->events |= EV_KILL;
	b->left--;
	b->lx = k->x; b->ly = k->y;
	if (b->left != 1) return;
	for (int j = 0; j < KNIGHTS; j++)
		if (living(&b->pc[j])) { b->last = j; b->pc[j].energy = combat_energy(game_energy_index(g, 10)); }
}

/* Armos_Last_JumpInit: the last knight leaps to where Link stands now, 22 ticks away. */
static void last_jump_init(Game *g)
{
	Boss *b = &g->boss;
	if (b->last < 0 || !living(&b->pc[b->last])) return;
	BossPiece *l = &b->pc[b->last];
	float x = g->p.x, y = g->p.y;
	clamp_waypoint(&x, &y);
	l->wx = x; l->wy = y;
	l->vx = (x - l->x) / 22; l->vy = (y - l->y) / 22;
	b->vz = 30.0f / 22;
	b->jump = true;
}

static void walk_step(Game *g)
{
	Boss *b = &g->boss;
	if (b->left <= 0) { enter_dying(b); return; }
	b->vz -= 0.2f;
	b->z += b->vz;
	if (b->z <= 0) {
		b->z = 0;
		g->shake_ticks = 4; g->shake_amount = 0.8f;
		if (b->left == 1 && b->last >= 0) {
			BossPiece *l = &b->pc[b->last];
			b->state = A_LAST;
			if (l->state != ES_KNOCK) { l->state = A_LAST; l->vx = l->vy = 0; }
			l->z = 0;
			b->vz = 0;
			b->alarm[6] = 15;
			return;
		}
		b->vz = 3;
	}
	for (int i = 0; i < KNIGHTS; i++)
		if (living(&b->pc[i])) b->pc[i].z = b->z;
	if (b->pattern != 1) return;
	if (b->shrink && b->radius > 40) b->radius = b->radius - 0.75f < 40 ? 40 : b->radius - 0.75f;
	if (b->expand && b->radius < 75) b->radius = b->radius + 0.75f > 75 ? 75 : b->radius + 0.75f;
	for (int i = 0; i < KNIGHTS; i++) {
		BossPiece *k = &b->pc[i];
		if (!living(k)) continue;
		k->angle = fmodf(k->angle - 1.25f - ((75 - b->radius) / 40) * 0.4f, 360);
		float x = roundf(128 + b->radius * cosf(k->angle * DEG2RAD)), y = roundf(128 + b->radius * sinf(k->angle * DEG2RAD));
		clamp_waypoint(&x, &y);
		k->wx = x; k->wy = y;
		if (k->state != ES_KNOCK) aim(k);
	}
}

static void last_step(Game *g)
{
	Boss *b = &g->boss;
	if (b->left <= 0 || b->last < 0) { enter_dying(b); return; }
	BossPiece *l = &b->pc[b->last];
	if (l->state == ES_KNOCK) { b->vz = -3; b->alarm[5] = b->alarm[6] = 0; b->jump = b->stomp = false; }
	b->z += b->vz;
	if (b->z < 0) { b->z = 0; b->vz = 0; }
	l->z = b->z;
	if (b->jump && move_to_waypoint(l) && b->z >= 30) { b->z = 30; b->jump = false; b->vz = 0; b->alarm[5] = 5; }
	if (b->stomp && b->z == 0) {
		b->vz = 0; b->alarm[6] = 15; b->stomp = false; l->lock = 0;
		g->shake_ticks = 6; g->shake_amount = 1.2f;
	}
}

/* A knight thrown back moves a pixel at a time and stops at walls. */
static void knock_move(const Game *g, BossPiece *k)
{
	const Mask *m = &MASK_ARMOS[0];
	for (int axis = 0; axis < 2; axis++) {
		const float v = axis ? k->vy : k->vx;
		const int steps = (int)ceilf(fabsf(v));
		for (int s = 0; s < steps; s++) {
			const float step = v / steps, nx = k->x + (axis ? 0 : step), ny = k->y + (axis ? step : 0);
			if (!box_free(g, nx - m->ax, ny - m->ay, m)) break;
			k->x = nx; k->y = ny;
		}
	}
}

/* KnockBackDone: the knight takes up the controller's state again. */
static void knock_done(Boss *b, BossPiece *k)
{
	k->state = b->state;
	k->lock = 0;
	if (b->state == A_WALK) aim(k);
	else if (b->state == A_LAST) {
		k->vx = k->vy = 0;
		k->lock = -1; /* it cannot be hit again until it has stomped */
		b->alarm[6] = 8;
	}
}

static bool knight_step(Game *g, int i)
{
	Boss *b = &g->boss;
	BossPiece *k = &b->pc[i];
	if (!k->alive) return false;
	if (k->lock > 0) k->lock--;
	if (k->state == ES_KNOCK) {
		knock_move(g, k);
		if (k->ktime == 11) k->vx = k->vy = 0;
		if (--k->ktime <= 0) {
			if (k->energy <= 0.05f) { kill(g, i); return false; }
			knock_done(b, k);
		}
	} else {
		k->x += k->vx; k->y += k->vy;
		if (k->state == A_WALK) move_to_waypoint(k);
	}
	if (k->state != A_WALK && k->state != A_LAST) return false;
	if (k->state == A_LAST && k->z >= 10) return false;
	const Mask *m = &MASK_ARMOS[0];
	return boss_touch(g, m, k->x - m->ax, k->y - m->ay - k->z, k->x, k->y - ARMOS_AY, 1.25f, 12, 1.0f);
}

bool armos_update(Game *g)
{
	Boss *b = &g->boss;
	if (boss_alarm_due(b, 1)) {
		b->state = A_SHAKE;
		for (int i = 0; i < KNIGHTS; i++)
			if (living(&b->pc[i])) b->pc[i].state = A_SHAKE;
		b->alarm[2] = 90;
	}
	if (boss_alarm_due(b, 2)) {
		b->state = A_WALK;
		b->shake = 0;
		for (int i = 0; i < KNIGHTS; i++)
			if (living(&b->pc[i])) b->pc[i].state = A_WALK;
		waypoints_set(b);
	}
	if (boss_alarm_due(b, 0) && b->state != A_LAST) {
		b->pattern = (b->pattern + 1) % 4;
		waypoints_set(b);
	}
	if (boss_alarm_due(b, 3)) { b->shrink = true; b->alarm[4] = 180; }
	if (boss_alarm_due(b, 4)) { b->shrink = false; b->expand = true; }
	if (boss_alarm_due(b, 5)) { b->stomp = true; b->vz = -4; }
	if (boss_alarm_due(b, 6)) last_jump_init(g);
	if (boss_alarm_due(b, 7)) { boss_defeat(g, b->lx, b->ly); return false; }

	switch (b->state) {
	case A_SHAKE:
		b->shake += b->shake_dir;
		if (b->shake >= 1 || b->shake <= -1) b->shake_dir = -b->shake_dir;
		break;
	case A_WALK: walk_step(g); break;
	case A_LAST: last_step(g); break;
	default: break;
	}
	for (int i = 0; i < KNIGHTS; i++)
		if (knight_step(g, i)) return true;
	if (b->state != A_DYING && b->left <= 0) enter_dying(b);
	return false;
}

bool armos_part(const Game *g, int i, const Mask **m, float *ax, float *ay)
{
	if (i >= KNIGHTS || !living(&g->boss.pc[i])) return false;
	const BossPiece *k = &g->boss.pc[i];
	*m = &MASK_ARMOS[0];
	*ax = k->x - (*m)->ax;
	*ay = k->y - (*m)->ay - k->z;
	return true;
}

bool armos_hit(Game *g, int i, int wclass, float fx, float fy)
{
	Boss *b = &g->boss;
	if (i >= KNIGHTS || !living(&b->pc[i])) return false;
	BossPiece *k = &b->pc[i];
	const bool vulnerable = i == b->last ? wclass != WC_ARROW : (k->state == A_WALK || k->state == A_LAST);
	const float effect = (vulnerable ? T0 : T1)[wclass];
	if (effect == 0) return false;
	boss_unit(k->x - fx, k->y - ARMOS_AY - k->z - fy, &k->hx, &k->hy);
	const bool again = k->state == ES_KNOCK && wclass == WC_ARROW;
	if (k->lock != 0 && !again) return true;
	const HitResult r = combat_weapon_hit(wclass, effect, game_attack(&g->p), game_energy_index(g, 10));
	switch (r.kind) {
	case HIT_LOCK: k->lock = 30; break;
	case HIT_CLINK: k->lock = 20; g->events |= EV_CLINK; break;
	case HIT_KNOCK:
	case HIT_STUN:
		k->state = ES_KNOCK;
		k->ktime = ENEMY_HIT_TICKS;
		k->vx = k->hx * KNOCK_SPEED; k->vy = k->hy * KNOCK_SPEED;
		k->energy -= r.damage;
		k->lock = -1;
		g->events |= EV_HIT | EV_BOSS_HIT;
		break;
	default: break;
	}
	return true;
}
