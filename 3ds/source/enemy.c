#include "game_int.h"
#include <string.h>

/* The ported enemies of the original, transcribed from their Create, Step and Alarm events and from
   Enemy_CheckHit / Enemy_UpdateState in ___Enemies. An enemy's x and y are the centre of its mask; z lifts it. */

#define RAD(a) ((a) * 3.14159265f / 180.0f)
#define DEG(a) ((a) * 180.0f / 3.14159265f)

static const EnemyDef DEFS[EN_COUNT] = {
	/* energy, attack, pack, from, special, item, effects: sword pot arrow boomerang hookshot bomb fire ice spin stone powder */
	[EN_OCTOROK] = { 4, 1.5f, 3, 16, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_KEESE] = { 0, 0.25f, 3, 15, false, false, { -10, 2, 2, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_ROPE] = { 1, 0.5f, 3, 15, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_ZOL] = { 2, 1.25f, 3, 16, false, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_RAT] = { 0, 0.25f, 2, 15, true, true, { -10, 2, 2, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_SOLDIER] = { 1, 0.5f, 3, 17, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_CRAB] = { 4, 1.25f, 3, 17, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_HOARDER] = { 0, 1.25f, 1, 15, true, true, { -10, 2, 2, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_POPO] = { 3, 1.25f, 3, 16, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_GIBDO] = { 4, 1.25f, 4, 18, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_BUZZ] = { 0, 0.75f, 1, 15, true, true, { -10, 2, 2, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_ROPA] = { 4, 1.75f, 3, 16, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_TEKTITE] = { 8, 3.0f, 5, 18, true, true, { -10, 2, 9, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_HARDHAT] = { 5, 2.25f, 3, 17, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_SNAP] = { 5, 2.0f, 4, 18, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_POE] = { 0, 1.0f, 3, 16, false, false, { -10, 2, 2, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_MINIMOLDORM] = { 4, 2.0f, 3, 17, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_BLOB] = { 3, 1.25f, 3, 16, false, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_BARI] = { 3, 1.25f, 3, 16, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_ARMOS] = { 9, 3.5f, 6, 18, true, true, { -10, 2, 2, -1, -1, 4, -6, -7, -10, -8, -9 } },
	[EN_LEEVER] = { 4, 1.75f, 3, 16, false, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_WIZZROBE] = { 4, 2.5f, 3, 17, false, true, { -10, 2, 9, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_KODONGO] = { 4, 1.75f, 3, 16, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_HELMASAUR] = { 4, 1.5f, 3, 16, true, true, { -10, -1, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_EYEGORE] = { 7, 3.0f, 6, 18, true, true, { -10, 2, 4, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_GELDMAN] = { 6, 2.0f, 5, 18, false, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_GORIYA] = { 6, 2.5f, 5, 18, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_ZAZAK] = { 7, 2.75f, 5, 18, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_ZIRRO] = { 6, 2.25f, 5, 17, false, false, { -10, 2, 9, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_BUBBLE] = { 0, 1.25f, 5, 15, false, false, { -10, 0, 0, 0, 0, 0, 0, 0, -10, -8, -9 } },
	[EN_SKELETON] = { 3, 1.0f, 4, 17, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_HINOX] = { 9, 3.75f, 6, 18, true, true, { -10, -1, -1, -1, -1, 0, -6, -7, -10, -8, -9 } },
	[EN_ADVANCED] = { 2, 0.5f, 4, 17, true, true, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_MACE] = { 4, 1.0f, 6, 18, true, true, { -10, 2, 2, -1, -1, 4, -6, -7, -10, -8, -9 } },
	[EN_PIKIT] = { 3, 1.25f, 3, 16, false, false, { -10, 2, 2, -3, -3, 4, -6, -7, -10, -8, -9 } },
	[EN_CANNON] = { 0, 0, 0, 16, false, false, { -10, 0, 0, 0, 0, 0, 0, 0, -10, -8, 0 } },
	[EN_MEDUSA] = { 0, 0, 0, 16, false, false, { -10, 0, 0, 0, 0, 0, 0, 0, -10, -8, 0 } },
	[EN_BEAMOS] = { 0, 2, 0, 16, false, false, { 0, 0, 0, 0, 0, 0, 0, 0, 0, -8, 0 } },
	[EN_SPIKEBLOCK] = { 0, 2, 0, 16, false, false, { -10, 0, 0, 0, 0, 0, 0, 0, -10, -8, 0 } },
	[EN_HOVER] = { 0, 1, 3, 15, true, true, { -10, 2, 2, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_KYAMERON_EMITTER] = { 0, 0, 3, 0, false, false, { 0 } },
	[EN_KYAMERON_MOVING] = { 0, 0.75f, 0, 0, false, false, { -10, 1, 1, 9, 9, 4, -6, -7, -10, -8, -9 } },
	[EN_GURU_BAR] = { 0, 0, 0, 0, false, false, { 0 } },
	[EN_GURU] = { 0, 1.5f, 0, 0, false, false, { 0 } },
	[EN_ROLLING_SPIKE] = { 0, 2, 0, 0, false, false, { 0, 0, 0, 0, 0, 0, 0, 0, 0, -8, 0 } },
};

const EnemyDef *game_enemy_def(int type)
{
	static const EnemyDef chicken = { .effects = { [WC_SWORD] = -1, [WC_SPIN] = -1, [WC_BOMB] = -1 } };
	return type == EN_CHICKEN ? &chicken : &DEFS[type < 0 || type >= EN_COUNT ? 0 : type];
}
int enemy_base_energy_index(const Enemy *e) { return e->base_index; }
static const Mask CHICKEN_MASK = { -7, -13, 7, 0, 0, 0, 0, NULL };
const Mask *enemy_mask(const Enemy *e) { return e->type == EN_CHICKEN ? &CHICKEN_MASK : e->type == EN_ROLLING_SPIKE ? &e->dynamic_mask : e->type >= EN_PIKIT && e->type <= EN_SPIKEBLOCK ? &MASK_FINAL5[e->type - EN_PIKIT] : e->type == EN_ADVANCED ? &MASK_ADVANCED[e->dir] : e->type == EN_MACE ? &MASK_MACE[e->dir] : e->type >= EN_BUBBLE && e->type <= EN_HINOX ? &MASK_THREE[e->type - EN_BUBBLE] : e->type == EN_ZIRRO ? &MASK_ZIRRO[e->dir] : e->type == EN_ZAZAK ? &MASK_ZAZAK[e->dir] : e->type >= EN_EYEGORE && e->type <= EN_ZAZAK ? &MASK_BATCH10B[e->type - EN_EYEGORE] : e->type >= EN_ARMOS && e->type <= EN_HELMASAUR ? &MASK_BATCH10A[e->type - EN_ARMOS] : e->type == EN_POE && e->variant ? &MASK_FLOATING_HEAD[0] : e->type == EN_BLOB && e->state == ES_SHOCK ? &MASK_BLOB_SHOCK[0] : e->type >= EN_SNAP && e->type <= EN_BARI ? &MASK_BATCH5[e->type - EN_SNAP] : e->type >= EN_GIBDO && e->type <= EN_HARDHAT ? &MASK_NEW_ENEMIES[e->type - EN_GIBDO] : e->type == EN_SOLDIER ? &MASK_SOLDIER[e->dir] : e->type == EN_CRAB ? &MASK_CRAB[0] : e->type == EN_HOARDER ? &MASK_HOARDER[0] : e->type == EN_POPO ? &MASK_POPO[0] : &MASK_ENEMY[e->type >= 0 && e->type < EN_SOLDIER ? e->type : 0]; }

static bool choose2(Game *g) { return game_prob(g, 0.5f); }

static void unit(float dx, float dy, float *ux, float *uy)
{
	const float len = hypotf(dx, dy);
	if (len < 0.001f) { *ux = *uy = 0; return; }
	*ux = dx / len; *uy = dy / len;
}

static void face(Enemy *e, float speed) { e->vx = (float)DIR_DX[e->dir] * speed; e->vy = (float)DIR_DY[e->dir] * speed; }

/* DirFaceLink: the facing whose axis is the longer one towards Link. */
static int face_link(const Game *g, const Enemy *e)
{
	const float dx = g->p.x - e->x, dy = g->p.y - e->y;
	if (fabsf(dx) > fabsf(dy)) return dx < 0 ? 2 : 3;
	return dy < 0 ? 0 : 1;
}

/* Octorok ---------------------------------------------------------------------------------------------------------- */

static float octorok_speed(const Enemy *e) { return e->slarok ? 1.75f : 1.5f; }
static int shot_delay(const Enemy *e) { return e->slarok ? 12 : 20; }

static void octorok_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK;
	e->dir = game_irand(g, 0, 3);
	e->count = 0;
	memset(e->alarm, 0, sizeof e->alarm);
	e->alarm[0] = game_irand(g, 90, 200);
	face(e, octorok_speed(e));
}

/* State 7: the Octorok stands, opens its mouth and fires a burst. */
static void octorok_aim(Game *g, Enemy *e)
{
	e->state = ES_SHOOT;
	e->vx = e->vy = 0;
	e->count = e->slarok ? 4 + 4 * (int)choose2(g) : 1 + 3 * (int)choose2(g);
	e->alarm[2] = 8;
	e->mouth = 0;
}

static void octorok_shoot(Game *g, Enemy *e)
{
	static const float OX[4] = { 0, 0, -11, 11 }, OY[4] = { -8, 6, 2, 2 };
	shot_fire(g, e->x + OX[e->dir], e->y + OY[e->dir], (float)DIR_DX[e->dir] * 2.5f, (float)DIR_DY[e->dir] * 2.5f, PROJ_ROCK, 1.25f, e->lower);
	e->count--;
	e->alarm[3] = shot_delay(e);
}

/* Keese ------------------------------------------------------------------------------------------------------------ */

static void keese_chase(Game *g, Enemy *e)
{
	e->state = ES_WALK;
	e->angle = DEG(atan2f(g->p.y - e->y, g->p.x - e->x)) + (float)game_irand(g, -30, 30);
	e->vx = cosf(RAD(e->angle)); e->vy = sinf(RAD(e->angle));
	e->angdir = choose2(g) ? 1 : -1;
	e->alarm[1] = game_irand(g, 60, 120);
	e->alarm[2] = game_irand(g, 5, 45);
}

static void keese_rest(Enemy *e)
{
	e->state = ES_STOP;
	e->vx = e->vy = 0;
	e->can_fly = false;
	e->alarm[0] = 60;
}

/* Rope ------------------------------------------------------------------------------------------------------------- */

static void rope_dir(Game *g, Enemy *e, int dir)
{
	e->dir = dir;
	face(e, e->state == ES_WALK ? 0.75f : 1.25f);
	e->alarm[0] = game_irand(g, 30, 120);
}

static void rope_state(Game *g, Enemy *e, int state)
{
	e->state = state;
	rope_dir(g, e, game_irand(g, 0, 3));
}

/* Enemy_WallCollisionNewDir for a rope that hit a wall on axis 1 (moving sideways) or 2 (moving up or down): it turns along the
   wall on a free side, or goes back. */
static int rope_new_dir(Game *g, const Enemy *e, int axis)
{
	int d1, d2, d3, d4;
	bool w1, w2;
	if (axis == 1) {
		d1 = 2; d2 = 3; d3 = 0; d4 = 1;
		w1 = game_wall_floor(g, e->x, e->y - 6, e->lower); w2 = game_wall_floor(g, e->x, e->y + 6, e->lower);
	} else {
		d1 = 0; d2 = 1; d3 = 2; d4 = 3;
		w1 = game_wall_floor(g, e->x - 6, e->y, e->lower); w2 = game_wall_floor(g, e->x + 6, e->y, e->lower);
	}
	const int opposite = e->dir == d1 ? d2 : d1;
	if (!w1 && !w2) { const int r = game_irand(g, 0, 2); return r == 0 ? d3 : r == 1 ? d4 : opposite; }
	if (!w1) return choose2(g) ? d3 : opposite;
	if (!w2) return choose2(g) ? d4 : opposite;
	return opposite;
}

/* Link cannot be seen or targeted from the other floor. */
static bool link_hidden(const Game *g, const Enemy *e)
{
	return g->p.cape_on || e->lower != g->p.lower_floor;
}

/* The simple soldier watches down a 100-pixel corridor and pauses before chasing. Its body origin is nine pixels below its centre. */
static bool enemy_sight(const Game *g, const Enemy *e, int dir, float width, float length)
{
	if (link_hidden(g, e)) return false; /* Enemy_LinkInSight */
	const Mask *m = enemy_mask(e);
	const float x = e->x + m->ax, y = e->y + m->ay;
	float l, t, r, b;
	if (dir == 0 || dir == 1) { l = x - width; r = x + width + 1; t = dir == 0 ? y - length : y; b = dir == 0 ? y + 1 : y + length + 1; }
	else { l = dir == 2 ? x - length : x; r = dir == 2 ? x + 1 : x + length + 1; t = y - 6 - width; b = y - 5 + width; }
	return mask_overlap_rect(&MASK_LINK_WALL, g->p.x, g->p.y + LINK_ORIGIN_Y, l, t, r, b);
}

static void soldier_dir(Enemy *e, int dir)
{
	e->dir = e->look = dir;
	face(e, e->state == ES_WALK ? 0.5f : e->state == ES_RUN ? 1.0f : 0.0f);
}

static bool guard(const Enemy *e)
{
	return e->type == EN_SOLDIER || e->type == EN_ADVANCED || e->type == EN_MACE;
}

/* Test the entire facing mask before turning, including the room movement limits. */
static void soldier_wall_turn(Game *g, Enemy *e, int axis)
{
	int preferred = rope_new_dir(g, e, axis);
	for (int n = 0; n < 4; n++) {
		int dir = (preferred + n) % 4;
		if (dir == e->dir) continue; /* the original heading just hit this wall */
		Enemy probe = *e;
		probe.dir = dir;
		float x = e->x + DIR_DX[dir] * 0.5f, y = e->y + DIR_DY[dir] * 0.5f;
		if (x < 16 || x > ROOM_W - 16 || y < 16 || y > ROOM_H - 16) continue;
		if (game_ground_at(g, x, y, e->lower) && box_clear_floor(g, x, y, enemy_mask(&probe), 0, e->lower)) { soldier_dir(e, dir); return; }
	}
	/* A facing change can widen the mask into the wall. Back away with
	   the current mask until there is room to turn. */
	float x = e->x - DIR_DX[e->dir] * 0.5f, y = e->y - DIR_DY[e->dir] * 0.5f;
	if (x >= 16 && x <= ROOM_W - 16 && y >= 16 && y <= ROOM_H - 16 && game_ground_at(g, x, y, e->lower) && box_clear_floor(g, x, y, enemy_mask(e), 0, e->lower)) {
		e->vx = -DIR_DX[e->dir] * 0.5f; e->vy = -DIR_DY[e->dir] * 0.5f;
	} else e->vx = e->vy = 0;
}

static void soldier_state(Game *g, Enemy *e, int state)
{
	e->state = state;
	if (state == ES_STOP) {
		e->vx = e->vy = 0;
		e->look = e->dir < 2 ? (choose2(g) ? 2 : 3) : (choose2(g) ? 0 : 1);
		e->alarm[0] = 20; e->alarm[1] = 0;
	} else if (state == ES_ALERT) {
		e->vx = e->vy = 0; e->alarm[0] = e->alarm[1] = 0; e->alarm[2] = 30;
	} else {
		soldier_dir(e, e->look);
		e->alarm[1] = state == ES_RUN ? game_irand(g, 60, 120) : game_irand(g, 60, 200);
	}
}

/* Crab_UpdateDir: horizontal bursts are three times faster than vertical movement. */
static void crab_dir(Game *g, Enemy *e)
{
	e->state = ES_WALK;
	const bool horizontal = choose2(g);
	const float sign = choose2(g) ? 1.0f : -1.0f;
	e->vx = horizontal ? sign * 1.5f : 0;
	e->vy = horizontal ? 0 : sign * 0.5f;
	e->alarm[0] = game_irand(g, 30, 120);
}

/* Hoarder_UpdateDir: choose Link when his collision box is within 56 pixels, otherwise wander. */
static void hoarder_target(Game *g, Enemy *e)
{
	float el, et, er, eb, pl, pt, pr, pb;
	mask_rect(enemy_mask(e), e->x, e->y, &el, &et, &er, &eb);
	mask_rect(&MASK_LINK_WALL, g->p.x, g->p.y + LINK_ORIGIN_Y, &pl, &pt, &pr, &pb);
	const float dx = fmaxf(0, fmaxf(el - pr, pl - er));
	const float dy = fmaxf(0, fmaxf(et - pb, pt - eb));
	if (hypotf(dx, dy) <= 56) {
		const Mask *m = enemy_mask(e);
		e->target_angle = DEG(atan2f(g->p.y + LINK_ORIGIN_Y - (e->y + m->ay), g->p.x - (e->x + m->ax)));
	} else {
		e->target_angle = e->angle + game_irand(g, -90, 90);
		e->speed = 0.8f;
	}
	e->alarm[0] = game_irand(g, 10, 30);
}

/* Popo alternates between rest and a pulsing, slowly drifting motion. */
static void popo_state(Game *g, Enemy *e, int state)
{
	e->state = state;
	if (state == ES_STOP) {
		e->vx = e->vy = 0;
		e->alarm[1] = game_irand(g, 60, 180);
	} else {
		const float a = RAD((float)game_irand(g, 0, 359));
		e->vx = cosf(a) * 0.4f; e->vy = sinf(a) * 0.4f;
		e->alarm[1] = game_irand(g, 180, 320);
		e->alarm[2] = 10;
	}
}

/* The Gibdo pauses every 60–150 ticks, then faces Link and walks again. */
static void gibdo_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = link_hidden(g, e) ? game_irand(g, 0, 3) : face_link(g, e);
	face(e, g->level >= 7 ? 1.0f : 0.75f);
	e->alarm[0] = game_irand(g, 60, 150); e->alarm[1] = 0;
}

static void buzz_rest(Game *g, Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = 0; e->z = e->vz = 0;
	e->alarm[0] = game_prob(g, 0.3f) ? 1 : game_irand(g, 30, 90);
}
static void buzz_hop(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = game_irand(g, 0, 3);
	const bool short_hops = choose2(g);
	e->count = short_hops ? game_irand(g, 1, 4) : 1;
	e->speed = short_hops ? 1.5f : 2.25f; e->vz = short_hops ? 2 : 3;
	face(e, e->speed);
}
static void ropa_rest(Game *g, Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = 0; e->z = e->vz = 0;
	e->alarm[0] = g->level >= 11 ? 40 : 60;
}
static void ropa_jump(Game *g, Enemy *e)
{
	e->state = ES_JUMP; unit(g->p.x - e->x, g->p.y + LINK_ORIGIN_Y - (e->y + enemy_mask(e)->ay), &e->vx, &e->vy);
	e->vz = (float)game_irand(g, 1, 3);
}
static void tektite_rest(Game *g, Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = 0; e->z = e->vz = 0;
	e->alarm[0] = game_irand(g, 30, 90);
}
static void tektite_jump(Game *g, Enemy *e)
{
	e->state = ES_JUMP; e->dir = game_irand(g, 0, 3); e->vz = 2; e->count = 1;
	static const int dx[4] = {1, -1, -1, 1}, dy[4] = {-1, 1, -1, 1};
	e->vx = 1.2f * dx[e->dir]; e->vy = 1.2f * dy[e->dir];
}

/* Snap Dragon: short diagonal hops in a sequence, then a one-second rest. */
static void snap_rest(Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = e->z = e->vz = 0; e->alarm[0] = 60;
}
static void snap_dir(Enemy *e, int dir)
{
	static const int dx[4] = {1, -1, -1, 1}, dy[4] = {-1, 1, -1, 1};
	e->dir = dir; e->vx = dx[dir] * e->speed; e->vy = dy[dir] * e->speed;
}
static void snap_hop(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->count = game_irand(g, 2, 8); e->speed = e->variant ? 1.0f : 0.75f;
	e->vz = e->variant ? 2.75f : 2.5f; snap_dir(e, game_irand(g, 0, 3));
}
static void blob_dir(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->vx = game_irand(g, -1, 1) * 0.15f; e->vy = game_irand(g, -1, 1) * 0.15f;
	e->alarm[0] = game_irand(g, 15, 90);
}
static void bari_direction(Game *g, Enemy *e)
{
	e->target_angle = (float)game_irand(g, 4, 8) * 0.25f * (e->variant ? 1.5f : 1.0f);
	e->angdir = e->angdir ? -e->angdir : (choose2(g) ? 1 : -1);
	e->alarm[1] = game_irand(g, 20, 120);
}
static void mini_moldorm_follow(Enemy *e)
{
	float dx = e->body_x - e->x, dy = e->body_y - e->y, d = hypotf(dx, dy);
	if (d > 9) { e->body_x = e->x + dx * 9 / d; e->body_y = e->y + dy * 9 / d; }
	dx = e->tail_x - e->body_x; dy = e->tail_y - e->body_y; d = hypotf(dx, dy);
	if (d > 7) { e->tail_x = e->body_x + dx * 7 / d; e->tail_y = e->body_y + dy * 7 / d; }
}

/* Dormant enemies use the distance between their collision boxes, not centre points. */
static float link_distance(const Game *g, const Enemy *e)
{
	if (e->lower != g->p.lower_floor) return INFINITY;
	float l, t, r, b, pl, pt, pr, pb;
	mask_rect(enemy_mask(e), e->x, e->y - e->z, &l, &t, &r, &b);
	mask_rect(&MASK_LINK_WALL, g->p.x, g->p.y + LINK_ORIGIN_Y, &pl, &pt, &pr, &pb);
	return hypotf(fmaxf(0, fmaxf(l - pr, pl - r)), fmaxf(0, fmaxf(t - pb, pt - b)));
}
static void leever_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->alarm[1] = game_irand(g, 200, 400);
}
static void wizard_hide(Enemy *e)
{
	e->state = ES_HIDE; e->frame = 0; e->alarm[0] = e->alarm[2] = e->alarm[3] = 0; e->alarm[1] = 40;
}
static void kodongo_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = game_irand(g, 0, 3); face(e, e->variant ? 1.25f : 1.0f);
	e->alarm[0] = game_irand(g, 90, 200); e->frame = 0;
}
static void kodongo_shoot(Game *g, Enemy *e)
{
	static const float ox[4] = {0, 0, -8, 8}, oy[4] = {-14, 6, -5, -5};
	const Mask *m = enemy_mask(e);
	shot_fire(g, e->x + m->ax + ox[e->dir], e->y + m->ay + oy[e->dir], DIR_DX[e->dir] * 1.5f, DIR_DY[e->dir] * 1.5f, PROJ_FIREBALL, 1.5f, e->lower);
	if (++e->count < (e->variant ? 4 : 3)) e->alarm[1] = 16;
	else { e->state = ES_STOP; e->frame = 1; e->alarm[0] = 30; }
}

static void eyegore_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = face_link(g, e); face(e, 1); e->alarm[0] = 30; e->alarm[1] = 200;
}
static void geldman_sleep(Enemy *e)
{
	e->state = ES_SLEEP; e->x = e->body_x; e->y = e->body_y; e->vx = e->vy = 0; e->can_fly = false; e->alarm[2] = 60;
}
static void geldman_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; unit(g->p.x - e->x, g->p.y + LINK_ORIGIN_Y - e->y - enemy_mask(e)->ay, &e->vx, &e->vy);
	e->vx *= 1.25f; e->vy *= 1.25f; e->alarm[1] = 120;
}
static void goriya_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = game_irand(g, 0, 3); e->electric = false; e->alarm[3] = game_irand(g, 30, 120);
}
static void zazak_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = e->look; face(e, 0.75f); e->alarm[1] = game_irand(g, 30, 90);
}
static void zazak_rest(Game *g, Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = 0; e->look = e->dir < 2 ? (choose2(g) ? 2 : 3) : (choose2(g) ? 0 : 1);
	e->alarm[0] = 20; e->alarm[1] = 0;
}
static void enemy_fireball2(Game *g, Enemy *e)
{
	static const float ox[4] = {0, 0, -8, 8}, oy[4] = {-18, 2, -7, -7};
	const Mask *m = enemy_mask(e);
	shot_fire(g, e->x + m->ax + ox[e->dir], e->y + m->ay + oy[e->dir], DIR_DX[e->dir] * 2.5f, DIR_DY[e->dir] * 2.5f, PROJ_FIREBALL2, 2.5f, e->lower);
}
static void zirro_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = game_prob(g, 0.6f) ? face_link(g, e) : game_irand(g, 0, 3);
	const int offset = game_irand(g, -1, 1);
	e->vx = e->dir < 2 ? 0.75f * offset : 0.75f * DIR_DX[e->dir];
	e->vy = e->dir < 2 ? 0.75f * DIR_DY[e->dir] : 0.75f * offset;
	e->alarm[0] = 48;
}
static void zirro_drop(Game *g, Enemy *e)
{
	const int d = face_link(g, e);
	static const float ox[4] = {0, 0, -6, 6}, oy[4] = {-12, 0, 0, 0};
	enemy_bomb_fire(g, e->x + ox[d], e->y + 6 + oy[d], DIR_DX[d], DIR_DY[d], d >= 2 ? 18 : 16, e->lower);
}

/* Rat -------------------------------------------------------------------------------------------------------------- */

/* Rat_UpdateDir: faces a way and walks it for 30 to 120 ticks. */
static void rat_dir(Game *g, Enemy *e, int dir)
{
	e->dir = dir;
	face(e, 1.5f);
	e->alarm[0] = game_irand(g, 30, 120);
}

/* Enemy_UpdateState for the rat: it stands for 30 to 160 ticks (state 2) or walks a random way (state 3). */
static void rat_state(Game *g, Enemy *e, int state)
{
	e->state = state;
	if (state == ES_STOP) { e->vx = e->vy = 0; e->alarm[0] = game_irand(g, 30, 160); }
	else rat_dir(g, e, game_irand(g, 0, 3));
}

/* Zol -------------------------------------------------------------------------------------------------------------- */

#define ZOL_WAKE_TICKS 16 /* the two-frame wake animation; its playback speed is not in the export, so 8 ticks a frame is assumed */
#define ZOL_GRAVITY 0.125f

static void zol_aim(Game *g, Enemy *e)
{
	unit(g->p.x - e->x, g->p.y - e->y, &e->mx, &e->my);
	e->count = game_irand(g, 3, 8);
	e->look = e->mx < 0 ? -1 : 1;
	e->alarm[0] = 20;
}

static void zol_hop(Game *g, Enemy *e)
{
	e->state = ES_WALK;
	e->vx = e->vy = 0;
	zol_aim(g, e);
}

static void zol_wake(Game *g, Enemy *e)
{
	e->state = ES_WAKE;
	e->alarm[0] = ZOL_WAKE_TICKS;
	if (box_clear_floor(g, g->p.x, g->p.y, enemy_mask(e), 0, e->lower)) { e->x = g->p.x; e->y = g->p.y; }
}

static void zol_jump(Game *g, Enemy *e)
{
	e->state = ES_JUMP;
	unit(g->p.x - e->x, g->p.y - e->y, &e->vx, &e->vy);
	e->vz = 2;
}

/* Hits ------------------------------------------------------------------------------------------------------------- */

static float effect_of(const Game *g, const Enemy *e, int wclass)
{
	if (e->type == EN_GURU)
		return e->color == 0 && wclass == WC_ICE ? -7 : e->color == 1 && wclass == WC_FIRE ? -6 : 0;
	if ((e->type == EN_BUBBLE || e->type == EN_CANNON || e->type == EN_MEDUSA || e->type == EN_SPIKEBLOCK) && (wclass == WC_SWORD || wclass == WC_SPIN) && g->p.sword < 4) return 0;
	if (e->type == EN_ZOL && (e->state == ES_SLEEP || e->state == ES_WAKE)) return 0;
	if (e->type == EN_GELDMAN && e->state != ES_WALK) return 0;
	if (e->type == EN_EYEGORE && e->state != ES_WALK) return (wclass == WC_BOMB || wclass == WC_ICE || wclass == WC_STONE || wclass == WC_POWDER) ? 0 : -1;
	if (e->type == EN_ARMOS && e->state != ES_WALK)
		return (wclass == WC_BOMB || wclass == WC_ICE || wclass == WC_STONE || wclass == WC_POWDER) ? 0 : -1;
	if (e->type == EN_LEEVER && e->state != ES_WALK)
		return (wclass == WC_POT || wclass == WC_BOOMERANG || wclass == WC_HOOKSHOT || wclass == WC_FIRE) ? -1 : 0;
	if (e->type == EN_WIZZROBE && e->state != ES_SHOOT) return 0;
	if (e->type == EN_HELMASAUR && wclass == WC_SWORD && g->p.sword < 5 && e->dir == (g->p.dir ^ 1)) return -2;
	if (wclass == WC_SWORD && g->p.sword < 3 && (e->type == EN_BLOB || (e->type == EN_BARI && e->electric))) return -5;
	return game_enemy_def(e->type)->effects[wclass];
}

bool enemy_weapon_hit(Game *g, Enemy *e, int wclass, float from_x, float from_y)
{
	if (!e->alive || e->energy <= 0.05f || effect_of(g, e, wclass) == 0) return false;
	if (e->type == EN_CHICKEN) {
		e->state = ES_RUN; e->vz = 0; g->events |= EV_HIT;
		return true;
	}
	if (e->type == EN_GURU) {
		if (e->head < 0 || e->head >= MAX_ACTORS || g->enemies[e->head].type != EN_GURU_BAR) return false;
		const int parent = e->head;
		for (int i = 0; i < MAX_ACTORS; i++) {
			Enemy *f = &g->enemies[i];
			if (!f->alive || f->type != EN_GURU || f->head != parent) continue;
			game_room_effect(g, FX_GURU_POOF, f->x, f->y, 20, false);
			f->alive = false;
		}
		const int origin=g->enemies[parent].origin_cell;
		g->guru_cleared[origin>0 && origin<=DUN_GRID*DUN_GRID?origin-1:g->cy*DUN_GRID+g->cx] = 1;
		g->events |= EV_HIT;
		return true;
	}
	e->hit = true;
	e->hit_class = wclass;
	unit(e->x - from_x, e->y - from_y, &e->hx, &e->hy);
	return true;
}

bool enemies_hit_rect(Game *g, int wclass, float from_x, float from_y, float l, float t, float r, float b, bool lower)
{
	bool any = false;
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (e->alive && e->lower == lower && mask_overlap_rect(enemy_mask(e), e->x, e->y - e->z, l, t, r, b)) any |= enemy_weapon_hit(g, e, wclass, from_x, from_y);
	}
	return any;
}

bool enemies_hit_circle(Game *g, int wclass, float cx, float cy, float radius, bool lower)
{
	bool any = false;
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (e->alive && e->lower == lower && mask_overlap_circle(enemy_mask(e), e->x, e->y - e->z, cx, cy, radius)) any |= enemy_weapon_hit(g, e, wclass, cx, cy);
	}
	return any;
}

bool enemies_hit_mask(Game *g, int wclass, const Mask *m, float x, float y, bool lower)
{
	bool any = false;
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (e->alive && e->lower == lower && mask_overlap(m, x, y, enemy_mask(e), e->x, e->y - e->z)) any |= enemy_weapon_hit(g, e, wclass, x, y);
	}
	return any;
}

static int *pikit_stock(Player *p, const InventorySlot *s)
{
	int v = s->item_index;
	if (s->item_class == 13 && v >= 0 && v < FOOD_COUNT) return &p->food[v];
	if (s->item_class == 33 && v >= 0 && v < 3) return &p->orbs[v];
	if (s->item_class == 36) {
		if (v == 0) return &p->potions;
		if (v == 3) return &p->antidotes;
		if (v == 1 || v == 2) return &p->potion_extra[v - 1];
		if (v == 4) return &p->potion_extra[2];
	}
	return NULL;
}

void enemy_restore_stolen(Game *g, Enemy *e)
{
	if (e->stolen <= 0) return;
	if (e->stolen_kind == STOLEN_ITEM) {
		if (e->stolen_slot > 0 && e->stolen_slot <= INVENTORY_SLOT_COUNT) {
			InventorySlot *s = &g->p.inventory[e->stolen_slot - 1];
			if (e->stolen_unit) { int *stock = pikit_stock(&g->p, s); if (stock) (*stock)++; if (stock || s->item_class == 35 || s->item_class == 48) s->amount++; }
			s->enabled = 1;
		}
		if (e->stolen_item > USE_BOMB && e->stolen_item < USE_COUNT) {
			if (e->stolen_slot == 0 || game_select_available_variant(&g->p, e->stolen_item) ||
			    (e->stolen_item != USE_ROD && e->stolen_item != USE_RING && e->stolen_item != USE_POTION && e->stolen_item != USE_ORB && e->stolen_item != USE_FOOD && e->stolen_item != USE_ANTIDOTE && e->stolen_item != USE_SODA && e->stolen_item != USE_COUPON))
				g->p.stolen_items &= ~(1u << e->stolen_item);
		}
	} else if (e->stolen_kind == STOLEN_BOMBS) g->p.bombs += e->stolen;
	else if (e->stolen_kind == STOLEN_ARROWS) g->p.quiver += e->stolen;
	else g->p.rupees += e->stolen;
	e->stolen = 0; e->stolen_kind = STOLEN_RUPEES; e->stolen_slot = 0; e->stolen_unit = false;
}

static void pikit_stop(Game *g, Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = e->reach = 0; e->angdir = 0; e->alarm[0] = game_irand(g, 20, 40); e->alarm[1] = 45;
}
static void pikit_jump(Game *g, Enemy *e)
{
	e->state = ES_JUMP; e->dir = game_irand(g, 0, 3); face(e, (float)game_irand(g, 3, 5) * 0.25f); e->vz = 1.5f; e->alarm[0] = 0;
}
static void pikit_tongue(Game *g, Enemy *e)
{
	e->state = ES_SHOOT; e->vx = e->vy = 0; e->reach = 0; e->angdir = 1; e->alarm[0] = 4;
	e->angle = roundf(DEG(atan2f(g->p.y - 6 - e->y, g->p.x - e->x)) / 45) * 45;
}

static void skeleton_stop(Enemy *e)
{
	e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[0] = 32;
}
static void skeleton_walk(Game *g, Enemy *e)
{
	e->state = ES_WALK; e->dir = game_irand(g, 0, 3); face(e, 1); e->alarm[0] = game_irand(g, 4, 15) * 8;
}
static void skeleton_shoot(Enemy *e)
{
	e->state = ES_SHOOT; e->vx = e->vy = 0; e->alarm[0] = 30;
}
static void hinox_move(Game *g, Enemy *e, bool run)
{
	e->state = run ? ES_RUN : ES_WALK; e->dir = run ? face_link(g, e) : game_irand(g, 0, 3);
	face(e, run ? 1 : 0.5f); e->alarm[0] = game_irand(g, 40, 100); e->alarm[1] = 0;
}
static void hinox_shoot(Game *g, Enemy *e, int delay)
{
	e->state = ES_SHOOT; e->vx = e->vy = 0; e->dir = face_link(g, e); e->alarm[0] = e->alarm[1] = 0; e->alarm[2] = delay;
}

/* The state an enemy goes back to once a knockback or a stun is over. */
static void resume(Game *g, Enemy *e)
{
	if (e->stopwatch) { e->state = ES_FROZEN; e->vx = e->vy = e->vz = 0; return; }
	switch (e->type) {
	case EN_OCTOROK: e->dir = face_link(g, e); octorok_aim(g, e); break;
	case EN_HOVER: e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[0] = 45 + 15 * game_irand(g, 0, 3); break;
	case EN_KEESE: keese_chase(g, e); break;
	case EN_ROPE: rope_state(g, e, ES_RUN); break;
	case EN_RAT: rat_state(g, e, ES_WALK); break;
	case EN_ADVANCED:
	case EN_SOLDIER: e->look = face_link(g, e); soldier_state(g, e, ES_RUN); break;
	case EN_CRAB: crab_dir(g, e); break;
	case EN_HOARDER: e->state = ES_WALK; hoarder_target(g, e); e->speed = 1.05f; break;
	case EN_POPO: popo_state(g, e, choose2(g) ? ES_STOP : ES_WALK); break;
	case EN_GIBDO: gibdo_walk(g, e); break;
	case EN_BUZZ: buzz_rest(g, e); break;
	case EN_ROPA: ropa_rest(g, e); break;
	case EN_TEKTITE: tektite_rest(g, e); e->alarm[0] = 30; break;
	case EN_HARDHAT: e->state = ES_WALK; break;
	case EN_SNAP: snap_hop(g, e); break;
	case EN_POE: e->state = ES_WALK; break;
	case EN_MINIMOLDORM: e->state = ES_WALK; e->angle = DEG(atan2f(e->hy, e->hx)); break;
	case EN_BLOB: blob_dir(g, e); break;
	case EN_BARI: e->state = ES_WALK; e->electric = false; e->alarm[0] = 25; break;
	case EN_ARMOS: e->state = ES_WALK; e->vz = 2; break;
	case EN_LEEVER: leever_walk(g, e); break;
	case EN_WIZZROBE: wizard_hide(e); break;
	case EN_KODONGO: e->state = ES_STOP; e->frame = 0; e->vx = e->vy = 0; e->dir = face_link(g, e); e->alarm[0] = 30; e->alarm[1] = 0; break;
	case EN_HELMASAUR: e->state = ES_WALK; e->alarm[1] = 1; break;
	case EN_EYEGORE: eyegore_walk(g, e); break;
	case EN_GELDMAN: geldman_walk(g, e); break;
	case EN_GORIYA:
		if (e->variant) { e->state = ES_STOP; e->vx = e->vy = 0; e->dir = face_link(g, e); e->electric = true; e->alarm[0] = e->alarm[2] = e->alarm[3] = 0; e->alarm[1] = 10; }
		else { goriya_walk(g, e); e->dir = face_link(g, e) ^ 1; }
		break;
	case EN_ZAZAK: e->look = face_link(g, e); e->dir = e->look; e->state = ES_SHOOT; e->vx = e->vy = 0; e->alarm[0] = e->alarm[1] = e->alarm[3] = 0; e->alarm[2] = 15; break;
	case EN_ZIRRO: zirro_walk(g, e); break;
	case EN_BUBBLE: e->state = ES_WALK; e->vx = e->hx * (g->level >= 11 ? 1.25f : 1); e->vy = e->hy * (g->level >= 11 ? 1.25f : 1); break;
	case EN_SKELETON: if (e->variant) skeleton_shoot(e); else skeleton_walk(g, e); break;
	case EN_HINOX: hinox_shoot(g, e, 15); break;
	case EN_PIKIT: pikit_stop(g, e); break;
	case EN_CANNON: case EN_MEDUSA: case EN_BEAMOS: case EN_SPIKEBLOCK: e->state = ES_WALK; break;
	case EN_ROLLING_SPIKE: e->state = ES_WALK; e->vx = e->dir == 3 ? 1 : 0; e->vy = e->dir == 1 ? 1 : 0; break;
	case EN_MACE: e->state = ES_SHOOT; e->vx = e->vy = 0; if (e->reach <= 0) { e->reach = 16; e->alarm[2] = 60; e->angdir = 0; } break;
	default: zol_hop(g, e); break;
	}
}

static void knock(Enemy *e, bool stun, float damage)
{
	e->state = ES_KNOCK;
	e->ktime = ENEMY_HIT_TICKS;
	e->vx = e->hx * 4.5f; e->vy = e->hy * 4.5f;
	e->energy -= damage;
	e->stun_after = stun;
	if (e->type == EN_ZOL) e->frame = 1;
}

/* Enemy_CheckHit: resolves the hit a weapon registered this tick. */
static void check_hit(Game *g, Enemy *e)
{
	if (e->state == ES_KNOCK && e->hit && e->hit_class == WC_ARROW && e->energy > 0.05f) e->hit_allowed = true;
	if (!e->hit || !e->hit_allowed) { e->hit = false; return; }
	e->hit = false;
	if (e->type == EN_PIKIT) enemy_restore_stolen(g, e);
	e->hit_allowed = false;
	/* The beetle throws Link back on a sword hit unless he has the master sword. */
	if (e->type == EN_HARDHAT && e->hit_class == WC_SWORD && g->p.sword < 5 && e->state != ES_FROZEN)
		game_link_bounce(g, e->x, e->y, 2.5f, 8);
	const HitResult r = combat_weapon_hit(e->hit_class, effect_of(g, e, e->hit_class), game_attack(&g->p), game_energy_index(g, enemy_base_energy_index(e)));
	switch (r.kind) {
	case HIT_LOCK: e->lock = 30; break;
	case HIT_CLINK: e->lock = 20; g->events |= EV_CLINK; break;
	case HIT_KNOCK: knock(e, false, r.damage); g->events |= EV_HIT; break;
	case HIT_STUN: knock(e, true, r.damage); g->events |= EV_HIT; break;
	case HIT_PUSH:
		e->state = ES_PUSH; e->ktime = 15; e->vx = e->hx * 3; e->vy = e->hy * 3; g->events |= EV_CLINK; break;
	case HIT_SHOCK:
		e->state = ES_SHOCK; e->stun = 90; e->vx = e->vy = 0; e->alarm[0] = 0; e->lock = 20;
		if (e->lower == g->p.lower_floor && g->p.shock <= 0 && g->p.hurt <= 0) {
			g->p.shock = 30; g->p.shock_x = e->x; g->p.shock_y = e->y - e->z; g->p.shock_hearts = e->attack;
			game_sword_cancel(&g->p);
		}
		break;
	case HIT_FREEZE: case HIT_STONE:
		e->state = ES_FROZEN; e->stopwatch = true; e->hit_allowed = true; e->vx = e->vy = e->vz = 0; g->events |= EV_HIT; break;
	case HIT_BURN:
		e->state = ES_BURN;
		e->burn = ENEMY_BURN_TICKS;
		e->vx = e->vy = 0;
		g->events |= EV_HIT;
		break;
	default: e->hit_allowed = true; break; /* nothing these weapons can do to the current roster */
	}
}

/* The destroy effect: the enemy poofs and what it carried drops. */
static void die(Game *g, Enemy *e)
{
	game_enemy_defeated(g, e);
	if (e->type == EN_PIKIT) enemy_restore_stolen(g, e);
	g->events |= EV_KILL;
	g->stats[GS_KILLS]++;
	game_curse_task(g, CT_KILL, -1, 1); /* Enemy_Destroy */
	if (e->held != DROP_NONE) game_drop_enemy_item(g,e);
	e->held = DROP_NONE;
}

static void alarm_fire(Game *g, Enemy *e, int n)
{
	switch (e->type) {
	case EN_KYAMERON_EMITTER:
		if (n == 0 && e->state == ES_STOP) { e->state = ES_JUMP; e->alarm[0] = 25; }
		else if (n == 0 && e->state == ES_JUMP) {
			e->state = ES_STOP;
			int i; for (i = 0; i < MAX_ACTORS && g->enemies[i].alive; i++);
			if (i < MAX_ACTORS) { Enemy *child = &g->enemies[i]; enemy_spawn(g, child, EN_KYAMERON_MOVING, e->x, e->y, DROP_NONE); child->head = (int)(e - g->enemies); child->lower = e->lower; child->origin_cell=e->origin_cell; }
			else e->alarm[0] = 150;
		}
		break;
	case EN_KYAMERON_MOVING:
		if (n == 0) e->electric = true;
		if (n == 1) { game_room_effect(g, FX_KYAMERON_SPARK, e->x, e->y, 16, e->lower); e->alarm[1] = 8; }
		break;
	case EN_HOVER:
		if (n == 0 && e->state == ES_STOP) {
			float dx = g->p.x - e->x, dy = g->p.y - e->y;
			if (link_hidden(g, e)) { float a = RAD((float)game_irand(g, 0, 359)); dx = cosf(a); dy = sinf(a); }
			unit(dx, dy, &e->vx, &e->vy); e->vx *= 2; e->vy *= 2; e->speed = 2;
			e->reach = (const float[]){ 0.05f, 0.1f, 0.2f }[game_irand(g, 0, 2)]; e->look = e->vx < 0 ? -1 : 1; e->state = ES_WALK;
		}
		break;
	case EN_PIKIT:
		if (n == 0 && e->state == ES_STOP) pikit_jump(g, e);
		else if (n == 0 && e->state == ES_SHOOT) {
			e->reach += 6 * e->angdir;
			if (e->reach >= 30) { e->reach = 30; e->angdir = -1; }
			if (e->reach <= 0) { pikit_stop(g, e); break; }
			e->alarm[0] = 4;
		}
		break;
	case EN_MEDUSA:
		if (n == 0) { float ux, uy; unit(g->p.x - e->x, g->p.y - 6 - e->y, &ux, &uy); if (!link_hidden(g, e)) shot_fire(g, e->x, e->y + 2, ux * 2, uy * 2, PROJ_REDBALL, 1.75f, e->lower); e->alarm[0] = 120; }
		break;
	case EN_BEAMOS:
		if (n == 0 && e->state == ES_WALK) { e->angle += 6; if (e->angle >= 360) e->angle -= 360; e->alarm[0] = 4; }
		else if (n == 2 && e->state == ES_ALERT) { e->state = ES_SHOOT; e->reach = 0; e->alarm[3] = 60; }
		else if (n == 3 && e->state == ES_SHOOT) { e->state = ES_WALK; e->alarm[0] = 4; e->alarm[1] = 16; }
		break;
	case EN_SKELETON:
		if (n == 0 && e->state == ES_STOP) skeleton_walk(g, e);
		else if (n == 0 && e->state == ES_WALK) skeleton_stop(e);
		else if (n == 0 && e->state == ES_SHOOT) {
			float ux, uy; unit(g->p.x - e->x, g->p.y - 6 - e->y, &ux, &uy);
			shot_fire(g, e->x, e->y - 4, ux * 2.5f, uy * 2.5f, PROJ_BONE, e->attack, e->lower);
			e->alarm[1] = 30;
		} else if (n == 1 && e->state == ES_SHOOT) skeleton_stop(e);
		break;
	case EN_HINOX:
		if (n == 0 && (e->state == ES_WALK || e->state == ES_RUN)) { e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[1] = 40; }
		else if (n == 1 && e->state == ES_STOP) {
			if (!link_hidden(g, e) && link_distance(g, e) < 128 && game_irand(g, 0, 5) < 4) hinox_shoot(g, e, 40);
			else hinox_move(g, e, choose2(g));
		} else if (n == 2 && e->state == ES_SHOOT) {
			if (!link_hidden(g, e)) {
				float ux, uy; const float dx = g->p.x - e->x + game_irand(g, -12, 12), dy = g->p.y - e->y + game_irand(g, -12, 12);
				unit(dx, dy, &ux, &uy); const float speed = fmaxf(0.5f, fminf(5, hypotf(dx, dy) / 40));
				hinox_bomb_fire(g, e->x + DIR_DX[e->dir] * 7, e->y, ux * speed, uy * speed, e->lower);
			}
			e->state = ES_STOP; e->alarm[1] = 40;
		}
		break;
	case EN_OCTOROK:
		switch (n) {
		case 0: e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[1] = 30; break;
		case 1: octorok_aim(g, e); break;
		case 2:
			if (++e->mouth >= 3) { octorok_shoot(g, e); e->alarm[4] = shot_delay(e) / 2; e->mouth = 0; }
			else e->alarm[2] = 8;
			break;
		case 3: if (e->count <= 0) octorok_walk(g, e); else octorok_shoot(g, e); break;
		default:
			if (e->count <= 0) { e->count = 0; break; }
			e->dir = e->dir == 2 ? 0 : e->dir == 3 ? 1 : e->dir == 0 ? 3 : 2;
			e->alarm[4] = shot_delay(e);
		}
		break;
	case EN_KEESE:
		if (n == 0) e->can_fly = true;
		else if (n == 1) e->land = true;
		else if (n == 2 && e->state == ES_WALK) { e->angdir = choose2(g) ? 1 : -1; e->alarm[2] = game_irand(g, 5, 45); }
		break;
	case EN_ROPE:
		if (n == 0) rope_state(g, e, choose2(g) ? ES_WALK : ES_RUN);
		break;
	case EN_EYEGORE:
		if (n == 0 && e->state == ES_WALK && !link_hidden(g, e)) { e->dir = face_link(g, e); face(e, 1); e->alarm[0] = 30; }
		else if (n == 1 && e->state == ES_WALK) { e->state = ES_HIDE; e->vx = e->vy = 0; e->alarm[0] = 0; e->alarm[3] = 12; }
		else if (n == 2) e->can_fly = true;
		else if (n == 3 && e->state == ES_WAKE) eyegore_walk(g, e);
		else if (n == 3 && e->state == ES_HIDE) { e->state = ES_SLEEP; e->can_fly = false; e->alarm[2] = 60; }
		break;
	case EN_GELDMAN:
		if (n == 2) e->can_fly = true;
		else if (n == 0 && e->state == ES_WAKE) { e->state = ES_JUMP; e->alarm[0] = 8; }
		else if (n == 0 && e->state == ES_JUMP) geldman_walk(g, e);
		else if (n == 0 && e->state == ES_HIDE) geldman_sleep(e);
		else if (n == 1 && e->state == ES_WALK) { e->state = ES_HIDE; e->vx = e->vy = 0; e->alarm[0] = 16; }
		break;
	case EN_GORIYA:
		if (n == 0) e->electric = false;
		else if (n == 1) { enemy_fireball2(g, e); e->can_fly = false; e->alarm[2] = 45; }
		else if (n == 2) { e->can_fly = true; goriya_walk(g, e); }
		else if (n == 3) { if (e->state == ES_STOP || game_irand(g, 0, 2)) goriya_walk(g, e); else { e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[3] = game_irand(g, 60, 100); } }
		break;
	case EN_ZAZAK:
		if (n == 0) { e->dir = e->look; zazak_walk(g, e); }
		else if (n == 1) zazak_rest(g, e);
		else if (n == 2) { enemy_fireball2(g, e); e->can_fly = false; e->alarm[3] = 30; }
		else if (n == 3) { e->can_fly = true; zazak_rest(g, e); }
		break;
	case EN_ZIRRO:
		if (n == 0) { e->state = ES_SHOOT; e->vx = e->vy = 0; zirro_drop(g, e); e->alarm[1] = 24; }
		else if (n == 1) zirro_walk(g, e);
		break;
	case EN_ARMOS: if (n == 0 && e->state == ES_WAKE) { e->state = ES_WALK; e->vz = 2; } break;
	case EN_LEEVER:
		if (n == 0) { if (e->electric && !link_hidden(g, e)) { const float x = fmaxf(64, fminf(ROOM_W - 64, g->p.x)), y = fmaxf(64, fminf(ROOM_H - 64, g->p.y)); if (box_clear_floor(g, x, y, enemy_mask(e), 0, e->lower)) { e->x = x; e->y = y; } } e->electric = true; e->state = ES_WAKE; e->alarm[2] = 26; }
		else if (n == 1 && e->state == ES_WALK) { e->state = ES_HIDE; e->vx = e->vy = 0; e->alarm[2] = 26; }
		else if (n == 2 && e->state == ES_WAKE) leever_walk(g, e);
		else if (n == 2 && e->state == ES_HIDE) { e->state = ES_SLEEP; e->alarm[0] = game_irand(g, 90, 200); }
		break;
	case EN_WIZZROBE:
		if (n == 0) { if (link_hidden(g, e)) { e->state = ES_SLEEP; e->alarm[0] = 60; } else { e->state = ES_WAKE; e->dir = face_link(g, e); e->alarm[1] = 40; } }
		else if (n == 1 && e->state == ES_WAKE) { e->state = ES_SHOOT; e->frame = 0; e->alarm[2] = 8; }
		else if (n == 1 && e->state == ES_HIDE) { e->state = ES_SLEEP; e->alarm[0] = 60; }
		else if (n == 2 && e->state == ES_SHOOT) { e->frame = 1; e->alarm[3] = 25; }
		else if (n == 3 && e->state == ES_SHOOT) { shot_fire(g, e->x, e->y + 3, DIR_DX[e->dir] * 2.0f, DIR_DY[e->dir] * 2.0f, PROJ_BEAM, e->attack, e->lower); wizard_hide(e); }
		break;
	case EN_KODONGO:
		if (n == 0 && e->state == ES_WALK) { e->state = ES_STOP; e->vx = e->vy = 0; e->frame = 0; e->alarm[0] = 30; }
		else if (n == 0 && e->state == ES_STOP && e->frame == 0) { e->state = ES_SHOOT; e->count = 0; if (e->variant && !link_hidden(g, e)) e->dir = face_link(g, e); kodongo_shoot(g, e); }
		else if (n == 0 && e->state == ES_STOP) kodongo_walk(g, e);
		else if (n == 1 && e->state == ES_SHOOT) kodongo_shoot(g, e);
		break;
	case EN_HELMASAUR:
		if (n == 0 || n == 2) { e->state = ES_WALK; e->alarm[1] = 1; }
		else if (n == 1) { float a = fmodf(e->angle + 360.0f, 360.0f); e->dir = (a >= 45 && a < 135) ? 1 : (a >= 135 && a < 225) ? 2 : (a >= 225 && a < 315) ? 0 : 3; e->alarm[1] = game_irand(g, 5, 10); }
		break;
	case EN_SNAP: if (n == 0) snap_hop(g, e); break;
	case EN_POE: break;
	case EN_MINIMOLDORM:
		if (n == 0) { e->angdir = e->angdir ? (choose2(g) ? -e->angdir : 0) : (choose2(g) ? 1 : -1); e->alarm[0] = game_irand(g, 20, 40); }
		break;
	case EN_BLOB: if (n == 0) blob_dir(g, e); break;
	case EN_BARI:
		if (n == 0) { e->electric = !e->electric; e->alarm[0] = game_irand(g, 120, 200); }
		else if (n == 1) { e->angle += game_irand(g, -90, 90); bari_direction(g, e); }
		break;
	case EN_GIBDO:
		if (n == 0) { e->vx = e->vy = 0; e->alarm[1] = 30; }
		else if (n == 1) gibdo_walk(g, e);
		break;
	case EN_BUZZ: if (n == 0) buzz_hop(g, e); break;
	case EN_ROPA: if (n == 0) ropa_jump(g, e); break;
	case EN_TEKTITE: if (n == 0) tektite_jump(g, e); break;
	case EN_HARDHAT: break;
	case EN_HOARDER:
		if (n == 0) hoarder_target(g, e);
		break;
	case EN_POPO:
		if (n == 0) { e->frame = !e->frame; e->alarm[0] = game_irand(g, 90, 180); }
		else if (n == 1) popo_state(g, e, e->state == ES_STOP ? ES_WALK : ES_STOP);
		else if (n == 2) {
			if (e->state == ES_WALK) {
				if (e->vx != 0 || e->vy != 0) { e->mx = e->vx; e->my = e->vy; e->vx = e->vy = 0; }
				else { e->vx = e->mx; e->vy = e->my; }
			}
			e->alarm[2] = 10;
		}
		break;
	case EN_CRAB:
		if (n == 0) crab_dir(g, e);
		break;
	case EN_ADVANCED:
	case EN_SOLDIER:
		if (n == 0) { soldier_dir(e, e->look); soldier_state(g, e, enemy_sight(g, e, e->dir, 10, 100) ? ES_RUN : ES_WALK); }
		else if (n == 1) soldier_state(g, e, ES_STOP);
		else if (n == 2) soldier_state(g, e, ES_RUN);
		break;
	case EN_MACE:
		if (n == 2 && e->state == ES_SHOOT) e->angdir = 1;
		else if (n == 3 && e->state == ES_SHOOT) { e->state = ES_STOP; e->alarm[2] = 0; }
		break;
	case EN_RAT:
		if (n == 0) rat_state(g, e, e->state == ES_STOP ? ES_WALK : ES_STOP);
		break;
	default:
		if (n == 0 && e->state == ES_WAKE) zol_jump(g, e);
		else if (n == 0) { e->count--; e->vx = e->mx; e->vy = e->my; e->frame = 0; e->alarm[1] = 8; }
		else if (n == 1) {
			e->vx = e->vy = 0;
			if (e->count == 0) e->alarm[2] = 30;
			else { e->frame = 1; e->alarm[0] = 8; }
		} else if (n == 2) { zol_aim(g, e); e->alarm[0] = 10; }
	}
}

/* One tick of a type's Step event for the states in which it thinks. */
static void think(Game *g, Enemy *e)
{
	const Player *p = &g->p;
	switch (e->type) {
	case EN_KYAMERON_EMITTER: break;
	case EN_KYAMERON_MOVING:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		break;
	case EN_ROLLING_SPIKE:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		break;
	case EN_HOVER:
		if (e->state == ES_WALK) {
			e->speed -= e->reach;
			if (e->speed <= 0 || e->wall_x || e->wall_y) { e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[0] = 45 + 15 * game_irand(g, 0, 3); }
			else { float vx, vy; unit(e->vx, e->vy, &vx, &vy); e->vx = vx * e->speed; e->vy = vy * e->speed; }
		}
		break;
	case EN_PIKIT:
		if (!link_hidden(g, e) && e->state == ES_STOP && e->alarm[1] == 0 && e->stolen == 0 && link_distance(g, e) <= 32) pikit_tongue(g, e);
		if (!link_hidden(g, e) && e->state == ES_SHOOT && e->reach >= 20 && !e->stolen && p->hurt <= 0) {
			const float tx = e->x + cosf(RAD(e->angle)) * e->reach, ty = e->y - 5 + sinf(RAD(e->angle)) * e->reach;
			if (mask_overlap_circle(&MASK_LINK_HIT[0], p->x, p->y + LINK_ORIGIN_Y, tx, ty, 4)) {
				int items[INVENTORY_SLOT_COUNT + USE_COUNT], nitems = 0;
				uint32_t represented = 0;
				for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
					const InventorySlot *s = &p->inventory[i];
					int use = game_inventory_item_use(s);
					if (use <= USE_BOMB) continue;
					represented |= 1u << use;
					if (s->enabled && game_item_owned(p, use)) items[nitems++] = i;
				}
				for (int use = USE_BOOMERANG; use < USE_COUNT; use++)
					if (!(represented & (1u << use)) && game_item_owned(p, use)) items[nitems++] = -1 - use;
				bool stock = p->rupees > 0 || p->bombs > 0 || p->quiver > 0;
				if (nitems && (!stock || game_prob(g, 0.4f))) {
					int choice = items[game_irand(g, 0, nitems - 1)];
					int slot = choice < 0 ? -1 : choice;
					int use = slot < 0 ? -1 - choice : game_inventory_item_use(&p->inventory[slot]);
					e->stolen = 1; e->stolen_kind = STOLEN_ITEM; e->stolen_item = use;
					e->stolen_slot = slot + 1;
					if (slot >= 0) {
						InventorySlot *s = &g->p.inventory[slot];
						int *stock = pikit_stock(&g->p, s);
						e->stolen_unit = ((stock && *stock > 0) || s->item_class == 35 || s->item_class == 48) && s->amount > 0;
						if (e->stolen_unit) { if (stock) (*stock)--; s->amount--; }
						s->enabled = e->stolen_unit && (s->item_class == 13 || s->item_class == 33 || s->item_class == 35 || s->item_class == 48) && s->amount > 0;
						if (!s->enabled && g->p.equipped_cell == slot + 1) g->p.equipped_cell = 0;
					}
					bool alternate = slot >= 0 && game_select_available_variant(&g->p, use);
					if (!alternate) {
						g->p.stolen_items |= 1u << use;
						if (g->p.sel == use) g->p.sel = USE_BOMB;
					}
					if (use == USE_CAPE) g->p.cape_on = false;
					break;
				}
				int choices[5], count = 0;
				if (g->p.rupees > 0) { choices[count++] = STOLEN_RUPEES; choices[count++] = STOLEN_RUPEES; choices[count++] = STOLEN_RUPEES; }
				if (g->p.bombs > 0) choices[count++] = STOLEN_BOMBS;
				if (g->p.quiver > 0) choices[count++] = STOLEN_ARROWS;
				if (count) {
					static const int money[] = { 1, 1, 5, 5, 10, 20, 40 }, bombs[] = { 1, 2, 3 }, arrows[] = { 1, 1, 2, 2, 3, 5, 8, 10 };
					int kind = choices[game_irand(g, 0, count - 1)];
					int *stock = kind == STOLEN_BOMBS ? &g->p.bombs : kind == STOLEN_ARROWS ? &g->p.quiver : &g->p.rupees;
					int amount = kind == STOLEN_BOMBS ? bombs[game_irand(g, 0, 2)] : kind == STOLEN_ARROWS ? arrows[game_irand(g, 0, 7)] : money[game_irand(g, 0, 6)];
					if (amount > *stock) amount = 1;
					*stock -= amount; e->stolen = amount; e->stolen_kind = kind;
				}
			}
		}
		if (e->state == ES_JUMP) { if (e->wall_x) e->vx = -e->vx; if (e->wall_y) e->vy = -e->vy; }
		break;
	case EN_CANNON:
		if ((p->swing > 0 || p->sword_mode != SM_NONE) && !e->electric) {
			const int d = face_link(g, e); shot_fire(g, e->x + DIR_DX[d] * 8, e->y + DIR_DY[d] * 8, DIR_DX[d] * 2, DIR_DY[d] * 2, PROJ_REDBALL, 1.75f, e->lower); e->electric = true;
		} else if (p->swing <= 0 && p->sword_mode == SM_NONE) e->electric = false;
		break;
	case EN_MEDUSA: break;
	case EN_BEAMOS:
		if (!link_hidden(g, e) && e->state == ES_WALK && e->alarm[1] == 0) {
			const float dx = p->x - e->x, dy = p->y - 6 - (e->y - 3), target = DEG(atan2f(dy, dx));
			float diff = fmodf(target - e->angle + 540, 360) - 180; bool clear = true;
			const float d = hypotf(dx, dy); for (float r = 4; r < d && clear; r += 4) if (game_wall_floor(g, e->x + cosf(RAD(target)) * r, e->y - 3 + sinf(RAD(target)) * r, e->lower)) clear = false;
			if (d <= 140 && fabsf(diff) <= 4 && clear) { e->state = ES_ALERT; e->target_angle = target; e->alarm[0] = 0; e->alarm[2] = 14; }
		} else if (e->state == ES_SHOOT) {
			const float a = RAD(e->target_angle);
			for (int k = 0; k < 3 && e->state == ES_SHOOT; k++) {
				e->reach += 3; const float x = e->x + cosf(a) * e->reach, y = e->y - 3 + sinf(a) * e->reach;
				if (game_wall_floor(g, x, y, e->lower) || e->reach > 140) { e->state = ES_WALK; e->alarm[0] = 4; e->alarm[1] = 16; e->alarm[3] = 0; break; }
				if (e->lower == p->lower_floor && mask_overlap_circle(&MASK_LINK_HIT[0], p->x, p->y + LINK_ORIGIN_Y, x, y, 3)) {
					shot_fire_ex(g, x, y, 0, 0, PROJ_LASER, e->attack, 4, 16, 8, e->lower);
					e->state = ES_WALK; e->alarm[0] = 4; e->alarm[1] = 16; e->alarm[3] = 0; break;
				}
			}
		}
		break;
	case EN_SPIKEBLOCK: if (e->wall_x) e->vx = -e->vx; if (e->wall_y) e->vy = -e->vy; break;
	case EN_BUBBLE:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		break;
	case EN_SKELETON:
		if (!link_hidden(g, e) && e->state != ES_JUMP && game_sword_near(p, enemy_mask(e), e->x, e->y - e->z, 9)) {
			e->state = ES_JUMP; e->dir = face_link(g, e); unit(e->x - p->x, e->y - p->y, &e->vx, &e->vy);
			e->vx *= 2.75f; e->vy *= 2.75f; e->vz = 2.5f; e->alarm[0] = e->alarm[1] = 0;
		} else if (e->state == ES_WALK) {
			if (e->wall_x) { e->dir = rope_new_dir(g, e, 1); face(e, 1); }
			if (e->wall_y) { e->dir = rope_new_dir(g, e, 2); face(e, 1); }
		}
		break;
	case EN_HINOX:
		if (e->state == ES_SHOOT && !link_hidden(g, e)) e->dir = face_link(g, e);
		else if (e->state == ES_WALK || e->state == ES_RUN) {
			const float speed = e->state == ES_RUN ? 1 : 0.5f;
			if (e->wall_x) { e->dir = rope_new_dir(g, e, 1); face(e, speed); }
			if (e->wall_y) { e->dir = rope_new_dir(g, e, 2); face(e, speed); }
		}
		break;
	case EN_OCTOROK:
		if (e->state != ES_WALK) break;
		if (e->wall_x) { e->dir = e->dir == 2 ? 3 : 2; face(e, octorok_speed(e)); }
		if (e->wall_y) { e->dir = e->dir == 0 ? 1 : 0; face(e, octorok_speed(e)); }
		break;
	case EN_KEESE:
		if (e->state == ES_STOP) {
			if (!link_hidden(g, e) && e->can_fly && dist(p->x, p->y, e->x, e->y) <= 44) keese_chase(g, e);
			break;
		}
		if (e->wall_x || e->wall_y) e->angle += 180;
		e->angle += (float)e->angdir * 3;
		e->vx = cosf(RAD(e->angle)); e->vy = sinf(RAD(e->angle));
		if (e->land) {
			e->z -= 0.5f;
			if (e->z <= 0) { e->z = 0; e->land = false; keese_rest(e); }
		} else if (e->z < 20) e->z += 0.5f;
		break;
	case EN_ROPE:
		if (e->wall_x) rope_dir(g, e, rope_new_dir(g, e, 1));
		if (e->wall_y) rope_dir(g, e, rope_new_dir(g, e, 2));
		break;
	case EN_EYEGORE:
		if (!link_hidden(g, e) && e->state == ES_SLEEP && e->can_fly && link_distance(g, e) <= 30) { e->state = ES_WAKE; e->alarm[3] = 12; }
		if (e->state == ES_WALK) { if (e->wall_x) { e->dir = rope_new_dir(g, e, 1); face(e, 1); } if (e->wall_y) { e->dir = rope_new_dir(g, e, 2); face(e, 1); } }
		break;
	case EN_GELDMAN:
		if (!link_hidden(g, e) && e->state == ES_SLEEP && e->can_fly && link_distance(g, e) <= 32) { e->state = ES_WAKE; e->alarm[0] = 40; }
		if (e->state == ES_WALK && (e->wall_x || e->wall_y)) { e->state = ES_HIDE; e->vx = e->vy = 0; e->alarm[0] = 16; e->alarm[1] = 0; }
		break;
	case EN_GORIYA:
		if (e->state == ES_WALK) {
			face(e, 1); float ux, uy; unit(p->x - e->x, p->y + LINK_ORIGIN_Y - e->y - enemy_mask(e)->ay, &ux, &uy);
			if (!link_hidden(g, e)) { e->vx += ux * (e->variant ? 0.25f : -0.25f); e->vy += uy * (e->variant ? 0.25f : -0.25f); }
			if (e->wall_x) e->dir = rope_new_dir(g, e, 1);
			if (e->wall_y) e->dir = rope_new_dir(g, e, 2);
		}
		if (e->variant && e->can_fly && !e->electric && enemy_sight(g, e, e->dir, 2, 196)) {
			e->state = ES_STOP; e->vx = e->vy = 0; e->electric = true; e->alarm[0] = 30; e->alarm[1] = 20; e->alarm[3] = 0;
		}
		break;
	case EN_ZAZAK:
		if (e->state == ES_WALK && e->can_fly && enemy_sight(g, e, e->look, 10, 100)) { e->state = ES_SHOOT; e->dir = e->look = face_link(g, e); e->vx = e->vy = 0; e->alarm[0] = e->alarm[1] = 0; e->alarm[2] = 30; }
		else if (e->state == ES_WALK && (e->wall_x || e->wall_y)) zazak_rest(g, e);
		break;
	case EN_ZIRRO: break;
	case EN_ARMOS:
		if (!link_hidden(g, e) && e->state == ES_SLEEP && link_distance(g, e) <= 24) { e->state = ES_WAKE; e->alarm[0] = 60; }
		if (e->state == ES_WALK) { if (link_hidden(g, e)) e->vx = e->vy = 0; else { unit(p->x - e->x, p->y + LINK_ORIGIN_Y - e->y - enemy_mask(e)->ay, &e->vx, &e->vy); e->vx *= 0.75f; e->vy *= 0.75f; } }
		break;
	case EN_LEEVER:
		if (e->state == ES_WALK && !link_hidden(g, e)) { unit(p->x - e->x, p->y + LINK_ORIGIN_Y - e->y - enemy_mask(e)->ay, &e->vx, &e->vy); e->vx *= e->variant ? 0.75f : 0.5f; e->vy *= e->variant ? 0.75f : 0.5f; }
		break;
	case EN_WIZZROBE: break;
	case EN_KODONGO:
		if (e->state == ES_WALK) { if (e->wall_x) { e->dir = rope_new_dir(g, e, 1); face(e, e->variant ? 1.25f : 1.0f); } if (e->wall_y) { e->dir = rope_new_dir(g, e, 2); face(e, e->variant ? 1.25f : 1.0f); } }
		if (e->state == ES_SHOOT && e->variant && !link_hidden(g, e)) e->dir = face_link(g, e);
		break;
	case EN_HELMASAUR:
		if (e->state == ES_WALK) {
			if (link_hidden(g, e)) { e->vx = e->vy = 0; break; }
			const float target = DEG(atan2f(p->y + LINK_ORIGIN_Y - e->y - enemy_mask(e)->ay, p->x - e->x));
			const float diff = remainderf(target - e->angle, 360.0f);
			if (diff != 0) e->angle += diff > 0 ? 3 : -3;
			e->vx = cosf(RAD(e->angle)); e->vy = sinf(RAD(e->angle));
		}
		break;
	case EN_SNAP:
		if (e->state == ES_WALK) {
			if (e->wall_x) snap_dir(e, e->dir == 2 ? 3 : 2);
			if (e->wall_y) snap_dir(e, e->dir == 0 ? 1 : 0);
		}
		break;
	case EN_POE: {
		const int id = g->dun.map[g->cy][g->cx];
		const DunRoom *r = id >= 0 && id < g->dun.nrooms ? &g->dun.rooms[id] : NULL;
		e->vx = 1.3f * cosf(2.0f * e->angle / (r && r->gw == 2 ? 2 : 1)) * (float)e->angdir;
		e->vy = 1.6f * sinf(3.0f * e->angle / (r && r->gh == 2 ? 3 : 1));
		e->angle += 0.008f;
		break;
	}
	case EN_MINIMOLDORM:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		if (e->wall_x || e->wall_y) e->angle = DEG(atan2f(e->vy, e->vx));
		e->vx = 1.5f * cosf(RAD(e->angle)); e->vy = 1.5f * sinf(RAD(e->angle));
		e->angle += e->angdir * 5.0f;
		break;
	case EN_BLOB:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		break;
	case EN_BARI:
		if (e->electric) e->vx = e->vy = 0;
		else { e->angle += e->angdir * e->target_angle; e->vx = cosf(RAD(e->angle + 90)) * e->speed; e->vy = sinf(RAD(e->angle + 90)) * e->speed; }
		break;
	case EN_GIBDO:
		if (e->wall_x) { e->dir = rope_new_dir(g, e, 1); face(e, g->level >= 7 ? 1.0f : 0.75f); }
		if (e->wall_y) { e->dir = rope_new_dir(g, e, 2); face(e, g->level >= 7 ? 1.0f : 0.75f); }
		break;
	case EN_BUZZ:
		if (e->state == ES_WALK && (e->wall_x || e->wall_y)) {
			int dirs[3];
			if (e->wall_x) { dirs[0] = e->dir == 2 ? 3 : 2; dirs[1] = 0; dirs[2] = 1; }
			else { dirs[0] = e->dir == 0 ? 1 : 0; dirs[1] = 2; dirs[2] = 3; }
			e->dir = dirs[game_irand(g, 0, 2)]; face(e, e->speed);
		}
		break;
	case EN_ROPA: break;
	case EN_TEKTITE:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		break;
	case EN_HARDHAT:
		if (link_hidden(g, e)) { e->vx = e->vy = 0; break; }
		unit(p->x - e->x, p->y + LINK_ORIGIN_Y - (e->y + enemy_mask(e)->ay), &e->vx, &e->vy);
		e->vx *= 0.5f; e->vy *= 0.5f;
		break;
	case EN_HOARDER: {		if (e->wall_x || e->wall_y) {
			e->angle += (float)game_irand(g, 90, 180) * (choose2(g) ? 1 : -1);
			hoarder_target(g, e);
		}
		const float diff = remainderf(e->target_angle - e->angle, 360.0f);
		if (diff != 0) e->angle += (float)game_irand(g, 3, 7) * (diff > 0 ? 1 : -1);
		e->vx = cosf(RAD(e->angle)) * e->speed; e->vy = sinf(RAD(e->angle)) * e->speed;
		break;
	}
	case EN_POPO:
		if (e->wall_x) { e->vx = -e->vx; e->mx = -e->mx; }
		if (e->wall_y) { e->vy = -e->vy; e->my = -e->my; }
		e->count += e->frame ? 1 : 2;
		break;
	case EN_CRAB:
		if (e->wall_x) e->vx = -e->vx;
		if (e->wall_y) e->vy = -e->vy;
		break;
	case EN_ADVANCED:
	case EN_SOLDIER:
		if (e->type == EN_ADVANCED && link_hidden(g, e) && e->state == ES_RUN) soldier_state(g, e, ES_STOP);
		if (e->state == ES_WALK && enemy_sight(g, e, e->look, 10, 100)) soldier_state(g, e, ES_ALERT);
		if (e->state == ES_WALK || e->state == ES_RUN) {
			if (e->wall_x) soldier_wall_turn(g, e, 1);
			else if (e->wall_y) soldier_wall_turn(g, e, 2);
			else if (e->vx * DIR_DX[e->dir] + e->vy * DIR_DY[e->dir] < 0)
				soldier_wall_turn(g, e, DIR_DX[e->dir] ? 1 : 2);
		}
		break;
	case EN_MACE:
		if (link_hidden(g, e) && e->state == ES_WALK) { e->state = ES_STOP; e->vx = e->vy = 0; }
		if (!link_hidden(g, e) && e->state == ES_STOP && link_distance(g, e) <= 80) e->state = ES_WALK;
		if (e->state == ES_WALK) {
			e->dir = e->look = face_link(g, e); face(e, 0.75f);
			if (link_distance(g, e) <= 30) { e->state = ES_SHOOT; e->vx = e->vy = 0; e->reach = 16; e->angdir = 0; e->alarm[2] = 60; }
		} else if (e->state == ES_SHOOT) {
			if (!link_hidden(g, e)) e->dir = e->look = face_link(g, e);
			e->angle += 20;
			if (e->angdir == 1 && ++e->reach >= 52) e->angdir = -1;
			if (e->angdir == -1 && --e->reach <= 0) { e->reach = 0; e->angdir = 0; e->alarm[3] = 24; }
		}
		break;
	case EN_RAT:
		if (e->state != ES_WALK) break;
		if (e->wall_x) rat_dir(g, e, rope_new_dir(g, e, 1));
		if (e->wall_y) rat_dir(g, e, rope_new_dir(g, e, 2));
		break;
	default:
		if (e->state == ES_SLEEP) {
			if (!link_hidden(g, e) && dist(p->x, p->y, e->x, e->y) <= 24) zol_wake(g, e);
		} else if (e->state == ES_JUMP) {
			e->vz -= ZOL_GRAVITY;
			e->z += e->vz;
			if (e->z <= 0) { e->z = 0; e->vz = 0; zol_hop(g, e); }
		} else if (e->state == ES_WALK) {
			if (e->wall_x) { e->vx = -e->vx; e->mx = -e->mx; e->look = -e->look; }
			if (e->wall_y) { e->vy = -e->vy; e->my = -e->my; }
		}
	}
}

/* Moves in pixel-sized steps so a fast knockback stops against a wall rather than short of it, then keeps the enemy 16 pixels inside the room. */
static void move_enemy(Game *g, Enemy *e)
{
	const Mask *m = enemy_mask(e);
	const bool ghost = e->type == EN_KEESE || e->type == EN_POE || e->type == EN_ZIRRO; /* IgnoreWalls */
	e->wall_x = e->wall_y = false;
	for (int axis = 0; axis < 2; axis++) {
		const float v = axis ? e->vy : e->vx;
		if (v == 0) continue;
		const int steps = (int)ceilf(fabsf(v));
		const float step = v / (float)steps;
		for (int i = 0; i < steps; i++) {
			const float nx = axis ? e->x : e->x + step, ny = axis ? e->y + step : e->y;
			const bool swimmer = e->type == EN_HOVER || e->type == EN_KYAMERON_MOVING;
			const float along = e->dir == DIR_RIGHT ? nx : ny;
			if (((e->type == EN_SPIKEBLOCK || e->type == EN_ROLLING_SPIKE) &&
			     e->track_max > e->track_min && (along < e->track_min || along > e->track_max)) ||
			    (swimmer && !game_water_at(g, nx, ny, e->lower)) ||
			    (guard(e) && !game_ground_at(g, nx, ny, e->lower)) ||
			    (!ghost && (!game_floor_supports(g, nx, ny, e->lower) || !box_clear_floor(g, nx, ny, m, 0, e->lower)))) {
				if (axis) e->wall_y = true; else e->wall_x = true;
				break;
			}
			e->x = nx; e->y = ny;
		}
	}
	float left,top,right,bottom;game_room_bounds(g,&left,&top,&right,&bottom);
	if (e->x < left+16) { e->x = left+16; e->wall_x = true; } else if (e->x > right-16) { e->x = right-16; e->wall_x = true; }
	if (e->y < top+16) { e->y = top+16; e->wall_y = true; } else if (e->y > bottom-16) { e->y = bottom-16; e->wall_y = true; }
}

/* EnemyCanHurtLink: knocked back, pushed, asleep, waking, stunned, frozen or burning enemies do not touch. */
static bool can_hurt_link(const Enemy *e)
{
	return e->type != EN_KYAMERON_EMITTER && e->type != EN_CANNON && e->type != EN_MEDUSA && e->type != EN_BEAMOS && e->energy > 0.05f && e->state != ES_KNOCK && e->state != ES_PUSH && e->state != ES_SLEEP && e->state != ES_WAKE &&
	       e->state != ES_STUN && e->state != ES_HIDE && e->state != ES_FROZEN && e->state != ES_BURN;
}

void enemy_spawn(Game *g, Enemy *e, int type, float x, float y, int held)
{
	const EnemyDef *d = game_enemy_def(type);
	*e = (Enemy){ .x = x, .y = y, .type = type, .alive = true, .hit_allowed = true, .energy = 0,
	              .attack = d->attack, .held = held, .dir = 1, .look = 1, .lower = game_floor_at(g, x, y) };
	e->origin_cell=g->cy*DUN_GRID+g->cx+1;
	e->slarok = type == EN_OCTOROK && g->level > 7;
	e->variant = (type == EN_SNAP && g->level > 7) || (type == EN_POE && g->level == 12) || (type == EN_BARI && g->level == 12) || (type == EN_WIZZROBE && g->level == 12) || (type == EN_KODONGO && g->level > 8) || (type == EN_LEEVER && choose2(g)) || (type == EN_GORIYA && choose2(g));
	e->base_index = e->slarok ? 5 : type == EN_SOLDIER ? (g->level == 3 ? 2 : 1) : type == EN_GIBDO && g->level >= 7 ? 6 : type == EN_ROPA && g->level >= 11 ? 6 : type == EN_SNAP && e->variant ? 7 : type == EN_POE && g->level != 4 ? (e->variant ? 6 : 3) : type == EN_BARI && e->variant ? 5 : type == EN_WIZZROBE && e->variant ? 5 : type == EN_KODONGO && e->variant ? 6 : d->energy_index;
	if (type == EN_ADVANCED) {
		e->color = g->level == 1 ? 1 : g->level == 3 || g->level == 4 ? 3 : g->level == 12 ? 2 : 0;
		e->head = g->level == 3 ? 1 : g->level == 4 ? 3 : g->level == 9 ? 6 : g->level == 12 ? (int[]){4, 5, 7}[game_irand(g, 0, 2)] : 0;
		e->weapon = e->head == 1 || e->head == 5 ? 1 : e->head == 4 || e->head == 6 ? 2 : e->head == 3 ? 3 : 0;
		e->base_index = g->level == 12 ? (e->head == 4 ? 7 : e->head == 5 ? 8 : 9) : g->level == 9 ? 6 : g->level >= 3 ? 3 : 2;
		e->attack = g->level == 12 ? (e->head == 4 ? 2.5f : e->head == 5 ? 2.75f : 3) : g->level == 9 ? 1.75f : g->level >= 3 ? 0.75f : 0.5f;
	}
	if (type == EN_MACE) { e->base_index = g->level == 12 ? 9 : 4; e->attack = g->level == 12 ? 3.25f : 1; e->color = g->level == 12 ? 4 : 3; e->head = g->level == 12 ? 2 : 1; }
	e->energy = combat_energy(game_energy_index(g, enemy_base_energy_index(e)));
	if (e->slarok) e->attack = 2;
	if (type == EN_BUBBLE && g->level >= 11) e->attack = 2.25f;
	if (type == EN_KEESE && g->level > 8) e->attack = 1.5f;
	if (type == EN_GIBDO && g->level >= 7) e->attack = 2.25f;
	if (type == EN_ROPA && g->level >= 11) e->attack = 2.5f;
	if (type == EN_SNAP && e->variant) e->attack = 2.75f;
	if (type == EN_POE && g->level != 4) e->attack = e->variant ? 2.0f : 1.5f;
	if (type == EN_BARI && e->variant) e->attack = 2.25f;
	if (type == EN_WIZZROBE && e->variant) e->attack = 3;
	if (type == EN_KODONGO && e->variant) e->attack = 2.5f;
	switch (type) {
	case EN_CHICKEN: {
		e->state = ES_JUMP; e->count = game_irand(g, 2, 8); e->vz = 1.5f;
		const float a = RAD(game_irand(g, 0, 359)); e->vx = cosf(a) * 0.75f; e->vy = sinf(a) * 0.75f;
		break;
	}
	case EN_KYAMERON_EMITTER: e->state = ES_STOP; e->alarm[0] = game_irand(g, 150, 350); break;
	case EN_KYAMERON_MOVING: e->state = ES_WALK; e->vx = choose2(g) ? 1.5f : -1.5f; e->vy = choose2(g) ? 1.5f : -1.5f; e->alarm[0] = 200; e->alarm[1] = 8; e->head = -1; break;
	case EN_ROLLING_SPIKE: e->state = ES_WALK; e->dynamic_mask = (Mask){ -6, -6, 5, 5, 0, 0, 0, NULL }; e->vx = 1; break;
	case EN_OCTOROK: octorok_walk(g, e); break;
	case EN_HOVER: e->state = ES_STOP; e->look = choose2(g) ? 1 : -1; e->alarm[0] = 45 + 15 * game_irand(g, 0, 3); break;
	case EN_KEESE: e->state = ES_STOP; e->can_fly = true; e->alarm[0] = 60; break;
	case EN_ROPE: rope_state(g, e, choose2(g) ? ES_WALK : ES_RUN); break;
	case EN_RAT: e->dir = game_irand(g, 0, 3); rat_state(g, e, game_irand(g, 0, 2) == 0 ? ES_STOP : ES_WALK); break;
	case EN_ADVANCED:
	case EN_SOLDIER: e->look = game_irand(g, 0, 3); soldier_state(g, e, ES_WALK); break;
	case EN_CRAB: crab_dir(g, e); break;
	case EN_HOARDER: e->state = ES_WALK; e->speed = 0.8f; e->angle = (float)game_irand(g, 0, 360); hoarder_target(g, e); break;
	case EN_POPO: e->frame = choose2(g); e->alarm[0] = game_irand(g, 90, 180); popo_state(g, e, choose2(g) ? ES_STOP : ES_WALK); e->mx = e->vx; e->my = e->vy; break;
	case EN_GIBDO: gibdo_walk(g, e); break;
	case EN_BUZZ: e->dir = game_irand(g, 0, 3); if (game_irand(g, 0, 2) == 0) buzz_hop(g, e); else buzz_rest(g, e); break;
	case EN_ROPA: ropa_rest(g, e); break;
	case EN_TEKTITE: if (choose2(g)) tektite_jump(g, e); else tektite_rest(g, e); break;
	case EN_HARDHAT: e->state = ES_WALK; break;
	case EN_SNAP: snap_hop(g, e); break;
	case EN_POE: e->state = ES_WALK; e->z = 12; e->angdir = choose2(g) ? 1 : -1; break;
	case EN_MINIMOLDORM: e->state = ES_WALK; e->angle = (float)game_irand(g, 0, 360); e->alarm[0] = game_irand(g, 20, 40); e->body_x = e->tail_x = x; e->body_y = e->tail_y = y; break;
	case EN_BLOB: blob_dir(g, e); break;
	case EN_BARI: e->state = ES_WALK; e->z = 8; e->speed = e->variant ? 0.65f : 0.25f; e->angle = (float)game_irand(g, 0, 360); bari_direction(g, e); e->alarm[0] = game_irand(g, 120, 300); break;
	case EN_ARMOS: e->state = ES_SLEEP; break;
	case EN_LEEVER: e->state = ES_SLEEP; e->alarm[0] = game_irand(g, 45, 180); break;
	case EN_WIZZROBE: e->state = ES_SLEEP; e->alarm[0] = 60; break;
	case EN_KODONGO: kodongo_walk(g, e); break;
	case EN_HELMASAUR: e->state = ES_STOP; e->alarm[2] = game_irand(g, 15, 60); break;
	case EN_EYEGORE: e->state = ES_SLEEP; e->can_fly = false; e->alarm[2] = 60; break;
	case EN_GELDMAN: e->body_x = x; e->body_y = y; geldman_sleep(e); break;
	case EN_GORIYA: e->can_fly = true; goriya_walk(g, e); break;
	case EN_ZAZAK: e->can_fly = true; e->look = game_irand(g, 0, 3); zazak_walk(g, e); break;
	case EN_ZIRRO: e->z = 16; zirro_walk(g, e); break;
	case EN_BUBBLE: e->state = ES_WALK; e->speed = g->level >= 11 ? 1.25f : 1; e->vx = choose2(g) ? e->speed : -e->speed; e->vy = choose2(g) ? e->speed : -e->speed; break;
	case EN_SKELETON: e->variant = choose2(g); e->dir = game_irand(g, 0, 3); if (choose2(g)) skeleton_walk(g, e); else skeleton_stop(e); break;
	case EN_HINOX: hinox_move(g, e, false); break;
	case EN_MACE: e->state = ES_STOP; break;
	case EN_PIKIT: if (choose2(g)) pikit_stop(g, e); else pikit_jump(g, e); break;
	case EN_CANNON: e->state = ES_WALK; break;
	case EN_MEDUSA: e->state = ES_WALK; e->alarm[0] = 120; break;
	case EN_BEAMOS: e->state = ES_WALK; e->alarm[0] = 4; e->alarm[1] = 16; e->attack = g->level == 12 ? 3.5f : g->level == 9 ? 2.75f : 2; break;
	case EN_SPIKEBLOCK: e->state = ES_WALK; e->dir = choose2(g) ? 3 : 1; face(e, 2.5f); break;
	case EN_GURU_BAR: e->state = ES_WALK; e->speed = g->level == 9 ? 2.2f : g->level >= 11 ? 2.4f : 2; break;
	case EN_GURU:
		e->state = ES_WALK; e->color = g->level == 9 ? 1 : g->level >= 11 ? 2 : 0;
		e->attack = (const float[]){ 1.5f, 2.5f, 3.25f }[e->color];
		e->head = -1; e->lower = false;
		break;
	default: e->state = ES_SLEEP; break;
	}
}

bool enemy_update(Game *g, Enemy *e)
{
	if (!e->alive) return false;
	if (e->type == EN_CHICKEN) {
		if (g->carry_chicken && e == &g->enemies[g->carry_chicken - 1]) return false;
		e->age++;
		if (e->state == ES_STOP) {
			if (--e->alarm[0] > 0) return false;
			const float a = RAD(game_irand(g, 0, 359));
			e->state = ES_JUMP; e->count = game_irand(g, 2, 8); e->vz = 1.5f;
			e->vx = cosf(a) * 0.75f; e->vy = sinf(a) * 0.75f;
		} else if (e->state == ES_RUN) {
			unit(e->x - g->p.x, e->y - g->p.y, &e->vx, &e->vy);
			e->vx *= 1.25f; e->vy *= 1.25f;
		}
		move_enemy(g, e);
		if (e->state == ES_JUMP || e->state == ES_CHICKEN_THROW) {
			const bool thrown = e->state == ES_CHICKEN_THROW;
			const float bounce = thrown ? -0.25f : -1.0f;
			if (e->wall_x) e->vx *= bounce;
			if (e->wall_y) e->vy *= bounce;
			e->z += e->vz; e->vz -= thrown ? 0.1f : 0.2f;
			if (e->z <= 0 && e->vz <= 0) {
				e->z = e->vz = 0;
				if (thrown) e->state = ES_RUN;
				else if (--e->count > 0) e->vz = 1.5f;
				else { e->state = ES_STOP; e->vx = e->vy = 0; e->alarm[0] = 60; }
			}
		}
		if (e->vx != 0) e->dir = e->vx < 0 ? DIR_LEFT : DIR_RIGHT;
		return false;
	}
	if (e->type == EN_GURU_BAR) { e->angle = fmodf(e->angle + e->speed, 360); return false; }
	if (e->type == EN_GURU) {
		if (e->head < 0 || e->head >= MAX_ACTORS) return false;
		const Enemy *bar = &g->enemies[e->head];
		if (!bar->alive || bar->type != EN_GURU_BAR) { e->alive = false; return false; }
		const float a = RAD(bar->angle), r = 16 + 14 * e->count;
		e->x = bar->x + r * cosf(a); e->y = bar->y - r * sinf(a); e->age++;
		return !g->p.lower_floor && game_link_touches(&g->p, enemy_mask(e), e->x, e->y) &&
		    game_link_hit(g, e->x, e->y, 1.5f, 12, e->attack);
	}
	if (e->state != ES_FROZEN) e->age++;
	const bool frozen = e->state == ES_KNOCK || e->state == ES_PUSH || e->state == ES_STUN || e->state == ES_SHOCK || e->state == ES_FROZEN || e->state == ES_BURN;
	if (!frozen)
		for (int n = 0; n < 5; n++)
			if (e->alarm[n] > 0 && --e->alarm[n] == 0) alarm_fire(g, e, n);
	if (e->lock > 0 && --e->lock == 0 && e->energy > 0.05f) e->hit_allowed = true;

	if (e->state == ES_KNOCK) {
		e->ktime--;
		if (e->ktime == 10) e->vx = e->vy = 0;
		if (e->ktime == 0) {
			if (e->energy <= 0.05f) { die(g, e); e->hit_allowed = false; }
			else {
				e->hit_allowed = true;
				if (e->stun_after && !e->stopwatch) { e->state = ES_STUN; e->stun = ENEMY_STUN_TICKS; e->stun_after = false; e->vx = e->vy = 0; }
				else resume(g, e);
			}
		} else if (e->ktime <= -ENEMY_DEATH_TICKS) { e->alive = false; return false; }
	} else if (e->state == ES_PUSH) {
		if (--e->ktime <= 0) { e->vx = e->vy = 0; e->hit_allowed = true; resume(g, e); }
	} else if (e->state == ES_SHOCK) {
		if (--e->stun <= 0) {
			if (e->type == EN_BARI) { e->state = ES_WALK; e->electric = false; e->alarm[0] = game_irand(g, 120, 300); }
			else if (e->type == EN_BLOB) blob_dir(g, e);
		}
	} else if (e->state == ES_STUN) {
		if (--e->stun <= 0) resume(g, e);
	} else if (e->state == ES_BURN) {
		if (--e->burn <= 0) { die(g, e); e->alive = false; return false; }
	}

	check_hit(g, e);
	if (e->type == EN_KYAMERON_MOVING && (e->state == ES_KNOCK || (e->electric && (e->wall_x || e->wall_y)))) {
		if (e->head >= 0 && e->head < MAX_ACTORS && g->enemies[e->head].alive && g->enemies[e->head].type == EN_KYAMERON_EMITTER) g->enemies[e->head].alarm[0] = 150;
		game_room_effect(g, FX_KYAMERON_BURST, e->x, e->y, 20, e->lower);
		e->alive = false; return false;
	}
	if (!(e->state == ES_KNOCK || e->state == ES_PUSH || e->state == ES_STUN || e->state == ES_SHOCK || e->state == ES_FROZEN || e->state == ES_BURN)) think(g, e);
	if (e->z > 0 && e->type == EN_ZOL && (e->state == ES_KNOCK || e->state == ES_STUN)) {
		e->vz -= ZOL_GRAVITY;
		e->z += e->vz;
		if (e->z <= 0) { e->z = 0; e->vz = 0; }
	}
	if (e->type == EN_PIKIT && e->state == ES_JUMP && (e->z > 0 || e->vz > 0)) {
		e->z += e->vz; e->vz -= 0.1f;
		if (e->z <= 0) { e->z = e->vz = 0; pikit_stop(g, e); }
	}
	if (e->type == EN_SKELETON && e->state == ES_JUMP && (e->z > 0 || e->vz > 0)) {
		e->z += e->vz; e->vz -= 0.175f;
		if (e->z <= 0) { e->z = e->vz = 0; if (e->variant && !link_hidden(g, e)) skeleton_shoot(e); else skeleton_stop(e); }
	}
	if (e->state != ES_FROZEN && (e->type == EN_BUZZ || e->type == EN_ROPA || e->type == EN_TEKTITE || e->type == EN_SNAP || e->type == EN_ARMOS) && (e->z > 0 || e->vz > 0)) {
		const float gravity = e->type == EN_BUZZ ? 0.2f : e->type == EN_ROPA ? 0.125f : e->type == EN_SNAP ? 0.4f : e->type == EN_ARMOS ? 0.2f : 0.075f;
		e->z += e->vz; e->vz -= gravity;
		if (e->z <= 0) {
			e->z = e->vz = 0;
			if (e->type == EN_BUZZ && e->state == ES_WALK) {
				if (--e->count > 0) e->vz = 2; else buzz_rest(g, e);
			} else if (e->type == EN_SNAP && e->state == ES_WALK) {
				if (--e->count > 0) e->vz = e->variant ? 2.75f : 2.5f; else snap_rest(e);
			} else if (e->type == EN_ROPA && e->state == ES_JUMP) ropa_rest(g, e);
			else if (e->type == EN_TEKTITE && e->state == ES_JUMP) tektite_rest(g, e);
			else if (e->type == EN_ARMOS && e->state == ES_WALK) e->vz = 2;
		}
	}
	if (e->type == EN_MINIMOLDORM) mini_moldorm_follow(e);
	move_enemy(g, e);
	if (e->lower != g->p.lower_floor) return false;
	if (can_hurt_link(e) && (e->type == EN_ADVANCED || (e->type == EN_MACE && e->reach > 0))) {
		float wx, wy;
		if (e->type == EN_MACE) { wx = e->x + cosf(RAD(e->angle)) * e->reach; wy = e->y + sinf(RAD(e->angle)) * e->reach; }
		else { const float length = e->weapon == 0 ? 14 : 19; wx = e->x + DIR_DX[e->look] * length; wy = e->y + DIR_DY[e->look] * length; }
		if (mask_overlap_circle(&MASK_LINK_HIT[0], g->p.x, g->p.y + LINK_ORIGIN_Y, wx, wy, e->type == EN_MACE ? 6 : 4))
			if (game_link_hit(g, wx, wy, 1.25f, 12, e->attack)) return true;
	}
	if (g->p.shock <= 0 && can_hurt_link(e) && game_link_touches(&g->p, enemy_mask(e), e->x, e->y - e->z))
		return game_link_hit(g, e->x, e->y - e->z, e->type == EN_ROLLING_SPIKE ? 1.75f : 1.25f, 12, e->attack);
	return false;
}
