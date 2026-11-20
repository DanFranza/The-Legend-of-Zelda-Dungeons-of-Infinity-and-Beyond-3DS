#include "boss_int.h"
#include <string.h>

/* Aghanim (level 13), recovered from oBoss_Aghanim, oAghanim_MorphBall, _GravityBall, _EnergyBall and _NewBlueBall. He runs a fixed
   56-step script: waits, charges in one or both hands, shoots, vanishes into a ball and reappears in another of nine spots, rains
   bombs, pulls Link in with a gravity ball. His sword is a trap (it shocks Link) and only a bomb hurts him, so Link picks up the
   bombs he drops and throws them back. The pre-fight dialogue and confiscation follow the original alarms. */

/* States (the original's own numbers). */
enum { A_HOLD = 0, A_APPEAR = 1, A_IDLE = 2, A_CHARGE = 6, A_ACT = 7, A_VANISH = 8, A_KNOCK = 10, A_DYING = 19 };
enum { MORPH_APPEAR, MORPH_MOVE, MORPH_VANISH }; /* pc[1].state while the morph ball lives */
#define ENERGY 24
#define START_X 128
#define START_Y 74 /* the room's y + 74; the cells below sit 16 under the points the morph ball flies to */
#define BALL_ABOVE 16
#define BOMBS_PER_RAIN 5
#define BOMB_FUSE 115
#define GRAVITY_TICKS 220
#define MORPH_FRAMES 15
#define BODY_VISIBLE 127

static const float MOVE_X[3] = { 64, 128, 192 };
static const float MOVE_Y[3] = { 58, 112, 176 };
/* Left hand and right hand, relative to the origin, by facing (1 up, 2 down, 3 left, 4 right, 8 and 9 the diagonals below). */
static const short HAND[10][4] = {
	[1] = { -9, -28, 9, -28 }, [2] = { 11, -22, -11, -22 }, [3] = { -8, -17, -8, -23 }, [4] = { 8, -23, 8, -17 },
	[8] = { -3, -14, -11, -22 }, [9] = { 11, -22, 3, -14 },
};
/* LinkWeaponEffects: while he acts a sword shocks Link and a bomb hurts; at other times everything is turned away. */
static const float ACTIVE[WC_COUNT] = { -5, -1, -1, -1, -1, 4, -1, -1, -1, -1, 0 };
static const float OTHER[WC_COUNT] = { 0, -1, -1, -1, -1, 0, -1, -1, -1, -1, 0 };

/* Types: 0 wait, 1 charge the left hand, 2 the right, 3 both, 4 shoot (0 energy ball, 1 blue ball), 5 vanish (a bit mask of the cells
   he may reappear in), 6 rain bombs, 7 gravity ball. The second number is the length, the shot or the cell mask. */
#define LAP { 1, 15 }, { 4, 1 }, { 0, 12 }, { 2, 15 }, { 4, 1 }, { 0, 12 }, { 1, 15 }, { 4, 1 }, { 0, 12 }, { 2, 15 }, { 4, 1 }, { 0, 20 }
static const short SCRIPT[AGHANIM_STEPS][2] = {
	{ 0, 20 }, { 5, 0x1FF }, { 0, 20 }, { 3, 30 }, { 4, 0 }, { 0, 10 },
	{ 5, 0x1FD }, { 0, 20 }, { 3, 30 }, { 4, 0 }, { 0, 10 },
	{ 5, 0x002 }, { 0, 10 }, { 6, 0 }, { 0, 75 },
	{ 5, 0x005 }, { 0, 20 }, LAP,
	{ 5, 0x17D }, { 0, 20 }, { 3, 30 }, { 4, 0 }, { 0, 10 },
	{ 5, 0x002 }, { 0, 10 }, { 6, 0 }, { 0, 75 },
	{ 5, 0x005 }, { 0, 20 }, LAP,
	{ 5, 0x080 }, { 0, 20 }, { 3, 30 }, { 7, 0 },
};

const short *aghanim_step(int i) { return SCRIPT[i]; }

static float cell_x(int c) { return MOVE_X[c % 3]; }
static float cell_y(int c) { return MOVE_Y[c / 3]; }
static float centre_y(const Boss *b) { return b->y - AGHANIM_AY; }
static bool body_visible(const Boss *b) { return b->blackball > BODY_VISIBLE && b->state != A_DYING; }

void aghanim_spawn(Game *g)
{
	Boss *b = &g->boss;
	b->x = START_X; b->y = START_Y;
	b->energy = b->max_energy = ENERGY + ((g->challenges & CH_TOUGH) ? 8 : 0);
	b->state = A_HOLD;
	b->intro_phase = AG_INTRO_WAIT;
	b->intro_timer = 30;
	b->dir_code = 2;
	b->blackball = 255;
	b->cell = 1;
	b->finals = 16;
}

/* Inventory_ClearAll: empty the physical slots and their mirrored gameplay stock. Keep
   the heart meter, money and quest history so the encounter does not roll back progress. */
static void take_items(Game *g)
{
	Player *p = &g->p;
	p->items = p->stolen_items = p->rings = p->rod_owned = p->pendants = 0;
	p->sword = g->swordless ? -1 : 0;
	p->shield = p->tunic = p->glove = p->bag = 0;
	p->keys = p->bombs = p->quiver = p->magic = p->potions = p->antidotes = 0;
	p->sel = USE_BOMB;
	p->equipped_cell = p->ring_kind = p->orb_kind = p->rod_kind = p->potion_kind = 0;
	p->cape_on = p->carry = false;
	p->state = PS_FREE;
	p->carry_orb = p->st = p->use = 0;
	p->quest.items = 0;
	memset(p->orbs, 0, sizeof p->orbs);
	memset(p->rod_charges, 0, sizeof p->rod_charges);
	memset(p->potion_extra, 0, sizeof p->potion_extra);
	memset(p->loot, 0, sizeof p->loot);
	memset(p->gems, 0, sizeof p->gems);
	memset(p->food, 0, sizeof p->food);
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) p->inventory[i] = (InventorySlot){ -1, -1, 0, 1 };
	game_sword_cancel(p);
	g->boss.disarmed = true;
}

/* The dialogue already pauses the game's tick. Finish the receiving door walk before
   starting the original 30-tick wait so the shutter can close behind Link. */
bool aghanim_scene_step(Game *g)
{
	Boss *b = &g->boss;
	Player *p = &g->p;
	if (!b->alive || b->kind != BOSS_AGHANIM || g->auto_t) return false;
	if (b->state == A_DYING) { boss_update(g); return true; }
	if (!b->intro_phase) return false;
	p->dir = DIR_UP; p->anim = p->push = 0;
	switch (b->intro_phase) {
	case AG_INTRO_WAIT:
		if (--b->intro_timer > 0) break;
		dialogue_open(&g->dlg, "Well well, if it isn't my old friend Link. You are foolish to have come here, I have grown more powerful since the last time you saw me. This time you don't stand a chance. Say goodbye to your precious items. MWAH HA HA!");
		b->intro_phase = AG_INTRO_FIRST_LINE;
		break;
	case AG_INTRO_FIRST_LINE:
		b->intro_phase = AG_INTRO_REACH; b->intro_timer = 30;
		break;
	case AG_INTRO_REACH:
		if (--b->intro_timer > 0) break;
		b->bag_x = p->x; b->bag_y = p->y - 16; b->bag_v = 0;
		p->carry = false; p->carry_orb = 0; p->state = PS_FREE;
		b->intro_phase = AG_INTRO_BAG;
		break;
	case AG_INTRO_BAG:
		b->bag_y -= b->bag_v; b->bag_v += 0.15f;
		if (b->bag_y > b->y + 12) break;
		b->bag_y = b->y + 12;
		b->intro_phase = AG_INTRO_SHIELD; b->intro_timer = 100;
		g->events |= EV_FIRE;
		break;
	case AG_INTRO_SHIELD:
		if (--b->intro_timer > 0) break;
		boss_boom(g, b->x, b->y + 4);
		b->intro_phase = AG_INTRO_BLAST; b->intro_timer = 64;
		break;
	case AG_INTRO_BLAST:
		if (--b->intro_timer % 8 == 0) boss_boom(g, b->x + game_irand(g, -8, 8), b->y + 4 + game_irand(g, -8, 8));
		if (b->intro_timer > 0) break;
		take_items(g);
		b->intro_phase = AG_INTRO_LAST_LINE; b->intro_timer = 30;
		break;
	case AG_INTRO_LAST_LINE:
		if (b->intro_timer > 0) {
			if (--b->intro_timer == 0) dialogue_open(&g->dlg, "Now, prepare to meet your demise!");
			break;
		}
		b->intro_phase = AG_INTRO_NONE;
		b->state = A_IDLE;
		b->next = true;
		break;
	default: break;
	}
	for (int i = 8; i < BOSS_PIECES; i++) if (b->pc[i].boom > 0) b->pc[i].boom--;
	return true;
}

float aghanim_health(const Game *g) { return g->boss.energy / g->boss.max_energy; }

static const Mask *body_mask(const Boss *b) { return &MASK_AGHANIM[b->dir_code == 1 ? 1 : 0]; }

static void hands(const Boss *b, float *lx, float *ly, float *rx, float *ry)
{
	const short *h = HAND[b->dir_code];
	*lx = b->x + h[0]; *ly = b->y + h[1];
	*rx = b->x + h[2]; *ry = b->y + h[3];
}

/* oBoss_Aghanim's facing: the way to Link, in the sectors the sprites cover. */
static int facing(float deg)
{
	if (deg >= 45 && deg < 135) return 1;
	if (deg >= 135 && deg < 210) return 3;
	if (deg >= 210 && deg < 235) return 8;
	if (deg >= 235 && deg < 305) return 2;
	if (deg >= 305 && deg < 330) return 9;
	return 4;
}

int game_boss_charge(const Game *g, float xy[2][2], float *radius)
{
	const Boss *b = &g->boss;
	if (b->kind != BOSS_AGHANIM || !b->alive || b->state != A_CHARGE || b->charge_len <= 0) return 0;
	float lx, ly, rx, ry;
	hands(b, &lx, &ly, &rx, &ry);
	const float t = (float)b->charge_t / b->charge_len;
	*radius = 2 + 6 * (t > 1 ? 1 : t);
	if (b->charge_hand == 1) { xy[0][0] = lx; xy[0][1] = ly; return 1; }
	if (b->charge_hand == 2) { xy[0][0] = rx; xy[0][1] = ry; return 1; }
	/* both hands: the two balls slide together and merge */
	const float mx = (lx + rx) / 2, my = (ly + ry) / 2;
	xy[0][0] = lx + (mx - lx) * t; xy[0][1] = ly + (my - ly) * t;
	xy[1][0] = rx + (mx - rx) * t; xy[1][1] = ry + (my - ry) * t;
	return 2;
}

static void shoot(Game *g, int kind)
{
	Boss *b = &g->boss;
	float lx, ly, rx, ry, sx, sy, ux, uy;
	hands(b, &lx, &ly, &rx, &ry);
	if (b->charge_hand == 1) { sx = lx; sy = ly; }
	else if (b->charge_hand == 2) { sx = rx; sy = ry; }
	else { sx = (lx + rx) / 2; sy = (ly + ry) / 2; }
	boss_unit(g->p.x - sx, g->p.y - 6 - sy, &ux, &uy);
	if (kind == 0) { shot_fire_ex(g, sx, sy, ux * 6.5f, uy * 6.5f, PROJ_ROCK, 1.5f, 4, 16, 2, game_floor_at(g, ROOM_W / 2, ROOM_H / 2)); g->events |= EV_FIRE; }
	else { shot_fire_ex(g, sx, sy, ux * 6.5f, uy * 6.5f, PROJ_ROCK, 1.0f, 3, 14, 3, game_floor_at(g, ROOM_W / 2, ROOM_H / 2)); g->events |= EV_ARROW; }
}

static void drop_bomb(Boss *b, float x, float y)
{
	for (int i = 0; i < BOSS_BOMBS; i++) {
		if (b->bombs[i].alive) continue;
		b->bombs[i] = (RedBomb){ .x = x, .y = y, .z = 48, .vz = -0.5f, .fuse = BOMB_FUSE, .state = RB_FALL, .alive = true };
		return;
	}
}

static void run_step(Game *g)
{
	Boss *b = &g->boss;
	const short *s = SCRIPT[b->script];
	b->script = (b->script + 1) % AGHANIM_STEPS;
	switch (s[0]) {
	case 0:
		b->state = A_IDLE;
		b->alarm[0] = s[1];
		break;
	case 1: case 2: case 3:
		b->state = A_CHARGE;
		b->charge_hand = s[0];
		b->charge_len = s[1];
		b->charge_t = 0;
		break;
	case 4:
		b->state = A_ACT;
		shoot(g, s[1]);
		b->next = true;
		break;
	case 5: {
		int list[9], n = 0;
		for (int c = 0; c < 9; c++)
			if (s[1] & (1 << c)) list[n++] = c;
		boss_shuffle(g, list, n);
		b->target = n > 1 && b->cell == list[0] ? list[1] : list[0];
		b->state = A_VANISH;
		break;
	}
	case 6: {
		static const int ROW[6] = { 6, 6, 7, 7, 8, 8 };
		memcpy(b->bomb_pos, ROW, sizeof ROW);
		boss_shuffle(g, b->bomb_pos, 6);
		b->state = A_ACT;
		b->dir_code = 2;
		b->bomb_index = 0;
		b->bomb_script = (b->script + 1) % AGHANIM_STEPS;
		b->alarm[2] = 1;
		break;
	}
	default:
		b->state = A_ACT;
		b->grav = true;
		b->dir_code = 1;
		b->pc[0] = (BossPiece){ .x = b->x, .y = b->y - 54, .alive = true };
		b->alarm[6] = GRAVITY_TICKS;
		break;
	}
}

static void blow_bomb(Game *g, RedBomb *r, bool *killed)
{
	Boss *b = &g->boss;
	Player *p = &g->p;
	float speed;
	int ticks;
	r->blast = 20;
	r->fuse = 0;
	g->events |= EV_BOMB_BLOW;
	if (r->state == RB_CARRIED) {
		r->x = p->x; r->y = p->y;
		b->carry = 0;
		p->carry = false;
		if (p->state == PS_LIFT) p->state = PS_FREE;
	}
	boss_hit_circle(g, WC_BOMB, r->x, r->y, 24);
	const float hearts = combat_bomb_damage_max(dist(p->x, p->y, r->x, r->y), 4, &speed, &ticks);
	*killed = hearts > 0 && !game_pendant_active(g, PEND_PROTECTION) && game_link_hit(g, r->x, r->y, speed, ticks, hearts);
}

static bool update_bombs(Game *g)
{
	Boss *b = &g->boss;
	Player *p = &g->p;
	if (b->carry) {
		RedBomb *held = &b->bombs[b->carry - 1];
		if (!p->carry && p->state != PS_LIFT) { /* Link was hurt and let go */
			held->state = RB_LAND;
			held->x = p->x; held->y = p->y + 3; held->z = 0; held->vz = 0;
			b->carry = 0;
		}
	}
	for (int i = 0; i < BOSS_BOMBS; i++) {
		RedBomb *r = &b->bombs[i];
		if (!r->alive) continue;
		if (r->blast > 0) {
			if (--r->blast == 0) r->alive = false;
			continue;
		}
		switch (r->state) {
		case RB_FALL:
			r->vz -= 0.1f;
			r->z += r->vz;
			if (r->z <= 0) { r->z = 0; r->vz = 0; r->state = RB_LAND; }
			break;
		case RB_CARRIED:
			r->x = p->x; r->y = p->y; r->z = 18;
			break;
		case RB_THROWN: {
			const float nx = r->x + DIR_DX[r->dir] * 4, ny = r->y + DIR_DY[r->dir] * 4;
			if (!game_wall(g, nx, ny)) { r->x = nx; r->y = ny; }
			r->vz -= 0.1f;
			r->z += r->vz;
			if (r->z <= 0) { r->z = 0; r->vz = 0; r->state = RB_LAND; }
			break;
		}
		default: break;
		}
		if (--r->fuse <= 0) {
			bool killed;
			blow_bomb(g, r, &killed);
			if (killed) return true;
			if (!b->alive) return false;
		}
	}
	return false;
}

bool aghanim_lift_bomb(Game *g)
{
	Boss *b = &g->boss;
	Player *p = &g->p;
	if (b->intro_phase || b->state == A_DYING || b->carry) return false;
	const float fx = p->x + DIR_DX[p->dir] * 10, fy = p->y + LINK_ORIGIN_Y + DIR_DY[p->dir] * 10;
	for (int i = 0; i < BOSS_BOMBS; i++) {
		RedBomb *r = &b->bombs[i];
		if (!r->alive || r->blast > 0 || r->state != RB_LAND || dist(fx, fy, r->x, r->y) > 12) continue;
		r->state = RB_CARRIED;
		b->carry = i + 1;
		p->state = PS_LIFT;
		p->st = LIFT_TICKS;
		return true;
	}
	return false;
}

bool aghanim_throw_bomb(Game *g)
{
	Boss *b = &g->boss;
	Player *p = &g->p;
	if (!b->carry) return false;
	RedBomb *r = &b->bombs[b->carry - 1];
	r->state = RB_THROWN;
	r->x = p->x; r->y = p->y + 3; r->z = 18; r->vz = 0.5f; r->dir = p->dir;
	b->carry = 0;
	p->carry = false;
	p->state = PS_THROW;
	p->st = THROW_TICKS;
	g->hinox_throw_anim = true;
	return true;
}

static void start_death(Game *g)
{
	Boss *b = &g->boss;
	b->state = A_DYING;
	b->grav = false;
	b->pc[0].alive = b->pc[1].alive = false;
	for (int n = 0; n < BOSS_ALARMS; n++) b->alarm[n] = 0;
	for (int i = 0; i < BOSS_BOMBS; i++) b->bombs[i].alive = false;
	if (b->carry) {
		g->p.carry = false;
		if (g->p.state == PS_LIFT) g->p.state = PS_FREE;
		b->carry = 0;
	}
	b->alarm[4] = 30;
	g->p.dir = DIR_UP; g->p.anim = 0;
	game_sword_cancel(&g->p);
}

static void knock_step(Game *g)
{
	Boss *b = &g->boss;
	b->x += b->mx; b->y += b->my;
	b->x = b->x < 32 ? 32 : b->x > ROOM_W - 32 ? ROOM_W - 32 : b->x;
	b->y = b->y < 40 ? 40 : b->y > ROOM_H - 16 ? ROOM_H - 16 : b->y;
	if (--b->flash == 10) b->mx = b->my = 0;
	if (b->flash > 0) return;
	if (b->energy <= 0.05f) { start_death(g); return; }
	b->state = A_HOLD;
	b->alarm[0] = b->alarm[2] = 0;
	b->script = b->bomb_script;
	b->next = true;
}

static void morph_step(Game *g)
{
	Boss *b = &g->boss;
	BossPiece *ball = &b->pc[1];
	switch (b->state) {
	case A_VANISH:
		b->blackball -= 20;
		if (b->blackball > 0) break;
		b->blackball = 0;
		b->state = A_HOLD;
		*ball = (BossPiece){ .x = b->x, .y = b->y - BALL_ABOVE, .wx = cell_x(b->target), .wy = cell_y(b->target), .alive = true, .state = MORPH_APPEAR, .ktime = MORPH_FRAMES };
		break;
	case A_APPEAR:
		b->blackball += 20;
		if (b->blackball < 255) break;
		b->blackball = 255;
		b->state = A_IDLE;
		b->cell = b->target;
		b->next = true;
		break;
	default: break;
	}
	if (!ball->alive) return;
	switch (ball->state) {
	case MORPH_APPEAR:
		if (--ball->ktime > 0) break;
		ball->state = MORPH_MOVE;
		{
			const float a = boss_dir(ball->x, ball->y, ball->wx, ball->wy);
			ball->vx = boss_lenx(4, a); ball->vy = boss_leny(4, a);
		}
		break;
	case MORPH_MOVE:
		ball->x += ball->vx; ball->y += ball->vy;
		if ((ball->vx == 0 || (ball->vx < 0 && ball->x <= ball->wx) || (ball->vx > 0 && ball->x >= ball->wx)) &&
		    (ball->vy == 0 || (ball->vy < 0 && ball->y <= ball->wy) || (ball->vy > 0 && ball->y >= ball->wy))) {
			ball->x = ball->wx; ball->y = ball->wy;
			ball->state = MORPH_VANISH;
			ball->ktime = MORPH_FRAMES;
		}
		break;
	default:
		if (--ball->ktime > 0) break;
		ball->alive = false;
		b->state = A_APPEAR;
		break;
	}
	b->x = ball->x;
	b->y = ball->y + BALL_ABOVE;
}

bool aghanim_update(Game *g)
{
	Boss *b = &g->boss;
	Player *p = &g->p;

	if (b->next && b->state != A_KNOCK && b->state != A_DYING) { b->next = false; run_step(g); }
	if (boss_alarm_due(b, 4)) {
		dialogue_open(&g->dlg, "ARRRGH! HOW COULD THIS BE!? I'LL GET YOU NEXT TIME LINK...NEXT TIME!");
		b->alarm[3] = 9; /* Alarm 3 starts after the dialogue pauses the scene. */
	}
	if (boss_alarm_due(b, 0) && b->state != A_KNOCK) b->next = true;
	if (boss_alarm_due(b, 2) && b->state != A_KNOCK) {
		if (b->bomb_index >= BOMBS_PER_RAIN) b->next = true;
		else {
			const int c = b->bomb_pos[b->bomb_index++];
			drop_bomb(b, cell_x(c) + game_irand(g, -16, 16), cell_y(c) + game_irand(g, -16, 16));
			b->alarm[2] = 24;
		}
	}
	if (boss_alarm_due(b, 6)) { b->grav = false; b->pc[0].alive = false; b->next = true; }
	if (boss_alarm_due(b, 3)) {
		boss_boom(g, b->x + game_irand(g, -12, 12), b->y - 11 + game_irand(g, -12, 12));
		if (b->finals <= 2) b->blackball = -1; /* the sprite is gone behind the blasts */
		if (--b->finals <= 0) { boss_defeat(g, b->x, b->y); return false; }
		b->alarm[3] = 8;
	}

	if (update_bombs(g)) return true;
	if (!b->alive) return false;

	if (b->state == A_APPEAR || b->state == A_IDLE || b->state == A_CHARGE)
		b->dir_code = facing(boss_dir(b->x, b->y, p->x, p->y));
	switch (b->state) {
	case A_CHARGE:
		if (++b->charge_t >= b->charge_len) b->next = true;
		break;
	case A_VANISH:
	case A_APPEAR: morph_step(g); break;
	case A_KNOCK: knock_step(g); break;
	default: break;
	}
	if (b->pc[1].alive && b->state != A_VANISH && b->state != A_APPEAR) morph_step(g);

	if (b->grav) {
		const BossPiece *ball = &b->pc[0];
		float ux, uy;
		boss_unit(ball->x - p->x, ball->y - p->y, &ux, &uy);
		game_move_link(g, ux * 1.75f, uy * 1.75f);
		if (p->bounce > 0 && b->alarm[6] > 1) b->alarm[6] = 1;
		const Mask *lm = &MASK_LINK_HIT[0];
		if (mask_overlap_circle(lm, p->x - lm->ax, p->y + LINK_ORIGIN_Y - lm->ay, ball->x, ball->y, 18) && game_link_hit(g, ball->x, ball->y, 3, 12, 3.0f)) return true;
	}

	if (body_visible(b) && (b->state == A_IDLE || b->state == A_CHARGE || b->state == A_ACT)) {
		const Mask *m = body_mask(b);
		if (boss_touch(g, m, b->x - m->ax, b->y - m->ay, b->x, centre_y(b), 3.5f, 12, 1.75f)) return true;
	}
	return false;
}

bool aghanim_part(const Game *g, int i, const Mask **m, float *ax, float *ay)
{
	const Boss *b = &g->boss;
	if (i != 0 || !body_visible(b)) return false;
	*m = body_mask(b);
	*ax = b->x - (*m)->ax;
	*ay = b->y - (*m)->ay;
	return true;
}

bool aghanim_hit(Game *g, int i, int wclass, float fx, float fy)
{
	Boss *b = &g->boss;
	Player *p = &g->p;
	if (i != 0 || b->intro_phase || !body_visible(b)) return false;
	const float effect = (b->state == A_IDLE || b->state == A_ACT ? ACTIVE : OTHER)[wclass];
	if (effect == 0) return false;
	const HitResult r = combat_weapon_hit(wclass, effect, game_attack(p), 12);
	switch (r.kind) {
	case HIT_CLINK:
		g->events |= EV_CLINK;
		break;
	case HIT_SHOCK:
		if (p->shock > 0 || p->hurt > 0) break;
		p->shock = 30;
		p->shock_x = b->x; p->shock_y = centre_y(b);
		p->shock_hearts = 1.75f;
		game_sword_cancel(p);
		break;
	case HIT_KNOCK:
	case HIT_STUN: {
		float ux, uy;
		boss_unit(b->x - fx, centre_y(b) - fy, &ux, &uy);
		const bool lethal = b->energy <= r.damage;
		b->state = A_KNOCK;
		b->flash = ENEMY_HIT_TICKS;
		b->mx = lethal ? 0 : ux * 4; b->my = lethal ? 0 : uy * 4;
		b->energy -= r.damage;
		b->next = false;
		b->grav = false;
		b->pc[0].alive = false;
		b->alarm[0] = b->alarm[2] = b->alarm[6] = 0;
		g->events |= EV_HIT | EV_BOSS_HIT;
		break;
	}
	default: break;
	}
	return true;
}
