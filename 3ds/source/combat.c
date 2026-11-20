#include "combat.h"
#include <math.h>

/* EnemyHitsToKill[row][energy index]; row 0 repeats row 1. The last column never dies. */
static const short HITS[ENERGY_ROWS][ENERGY_INDICES] = {
	{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 14, 18, 24, 999 },
	{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 14, 18, 24, 999 },
	{ 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 13, 16, 22, 999 },
	{ 1, 1, 1, 2, 3, 4, 5, 6, 7, 8, 8, 12, 15, 20, 999 },
	{ 1, 1, 1, 2, 3, 3, 4, 5, 6, 7, 7, 10, 14, 18, 999 },
	{ 1, 1, 1, 1, 2, 3, 3, 4, 5, 6, 6, 9, 13, 16, 999 },
	{ 1, 1, 1, 1, 2, 2, 3, 3, 4, 5, 5, 8, 12, 15, 999 },
	{ 1, 1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 7, 11, 14, 999 },
	{ 1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 6, 10, 13, 999 },
};

static int clamp_index(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }

int combat_hits_to_kill(int row, int energy_index)
{
	return HITS[clamp_index(row, ENERGY_ROWS - 1)][clamp_index(energy_index, ENERGY_INDICES - 1)];
}

float combat_energy(int energy_index) { return (float)combat_hits_to_kill(0, energy_index); }

int combat_attack(int sword, int glove) { return sword + 1 + (glove > 0 ? glove : 0); }

int combat_defense(int tunic, int shield, int glove) { return tunic + (shield + 1) + (glove >= 0 ? 1 : 0); }

float combat_sword_damage(int attack, int energy_index)
{
	const int row = clamp_index(attack < 1 ? 1 : attack, ENERGY_ROWS - 1);
	return (float)HITS[1][clamp_index(energy_index, ENERGY_INDICES - 1)] / (float)HITS[row][clamp_index(energy_index, ENERGY_INDICES - 1)];
}

HitResult combat_weapon_hit(int wclass, float effect, int attack, int energy_index)
{
	float damage = 0;
	float fx = effect;
	if (wclass == WC_SWORD && fx == FX_SWORD) { damage = combat_sword_damage(attack, energy_index); fx = 1; }
	else if (wclass == WC_ARROW && fx >= 1) { damage = fx + floorf((float)attack / 2.5f); fx = 1; }
	else if (wclass == WC_BOMB && fx >= 1) { damage = 4; fx = 1; }
	else if (wclass == WC_SPIN && fx == FX_SWORD) { damage = combat_sword_damage(attack - 2 < 1 ? 1 : attack - 2, energy_index); fx = 1; }
	else if (fx >= 1) { damage = fx + (float)(attack - 1 > 0 ? attack - 1 : 0) * 0.25f; fx = 1; }
	HitResult r = { HIT_OTHER, damage };
	if (fx == 0.5f) r.kind = HIT_LOCK;
	else if (fx == 0) r.kind = HIT_IGNORE;
	else if (fx == -1) r.kind = HIT_CLINK;
	else if (fx == 1) r.kind = HIT_KNOCK;
	else if (fx == -3) r.kind = HIT_STUN;
	else if (fx == -4) { r.kind = HIT_STUN; r.damage = 2; }
	else if (fx == -2) r.kind = HIT_PUSH;
	else if (fx == -6) r.kind = HIT_BURN;
	else if (fx == -7) r.kind = HIT_FREEZE;
	else if (fx == -8) r.kind = HIT_STONE;
	else if (fx == -5) r.kind = HIT_SHOCK;
	return r;
}

int combat_link_damage(float hearts, int defense)
{
	const int base = (int)lroundf(hearts * HP_HEART);
	if (base <= 0) return 0;
	const int d = base - defense * 2;
	return d < 1 ? 1 : d;
}

float combat_bomb_damage(float distance, float *speed, int *ticks) { return combat_bomb_damage_max(distance, 2, speed, ticks); }

float combat_bomb_damage_max(float distance, float max, float *speed, int *ticks)
{
	if (distance > 24) return 0;
	float d = (max + 1) - floorf(distance / 3) * 0.25f;
	d = d < 0.5f ? 0.5f : d > max ? max : d;
	if (speed) *speed = 0.5f + d;
	if (ticks) *ticks = 8 + (int)floorf(3 * d);
	return d;
}

bool combat_shield_blocks(int shield, int dir, int kind, float angle)
{
	static const int NEEDED[7] = { 0, 2, 2, 1, 0, 0, 3 };
	if (kind < 0 || kind >= 7 || shield < NEEDED[kind]) return false;
	while (angle < 0) angle += 360;
	while (angle >= 360) angle -= 360;
	switch (dir) {
	case 0: return angle >= 10 && angle <= 150;
	case 1: return angle >= 190 && angle <= 320;
	case 2: return angle >= 120 && angle <= 220;
	default: return angle <= 55 || angle >= 305;
	}
}

int combat_pick_drop(bool enemy_list, bool has_rod, bool has_bow, bool has_food, bool stopwatch_allowed, bool treasure_allowed, bool coupons_allowed, uint32_t r)
{
	/* Class weights from PossibleItemLists[0] (enemy) and [1] (pot). */
	const struct { int what, pot, enemy; } LIST[] = {
		{ DROP_RUPEE, 10, 49 }, { DROP_HEART, 5, 29 }, { DROP_MAGIC, 4, 26 }, { DROP_BOMBS, 2, 5 }, { DROP_ARROWS, 2, 5 }, { DROP_LARGE_MAGIC, 0, 1 }, { DROP_FOOD, 0, 3 }, { DROP_STOPWATCH, 0, 4 }, { DROP_GEM, 0, 4 }, { DROP_KINSTONE, 0, 2 },
		{ DROP_FAIRY, 0, 3 }, { DROP_ORB, 0, 3 }, { DROP_SODA, 0, 2 }, { DROP_COUPON, 0, 1 },
	};
	enum { N_DROPS = sizeof LIST / sizeof LIST[0] };
	int weight[N_DROPS], total = 0;
	for (int i = 0; i < N_DROPS; i++) {
		int w = enemy_list ? LIST[i].enemy : LIST[i].pot;
		if ((LIST[i].what == DROP_MAGIC || LIST[i].what == DROP_LARGE_MAGIC) && !has_rod) w = 0;
		if (LIST[i].what == DROP_ARROWS && !has_bow) w = 0;
		if (LIST[i].what == DROP_FOOD && !has_food) w = 0;
		if (LIST[i].what == DROP_STOPWATCH && !stopwatch_allowed) w = 0;
		if (!treasure_allowed && (LIST[i].what == DROP_GEM || LIST[i].what == DROP_KINSTONE ||
		    LIST[i].what == DROP_ORB || LIST[i].what == DROP_SODA)) w = 0;
		if (LIST[i].what == DROP_COUPON && !coupons_allowed) w = 0;
		weight[i] = w;
		total += w;
	}
	int at = (int)(r % (uint32_t)total);
	for (int i = 0; i < N_DROPS; i++) {
		if (at < weight[i]) return LIST[i].what;
		at -= weight[i];
	}
	return DROP_RUPEE;
}

static int choose(const int *table, int n, uint32_t r) { return table[r % (uint32_t)n]; }

int combat_rupee_amount(int from, uint32_t r)
{
	static const int POT[] = { 1, 1, 1, 1, 1, 1, 1, 5, 5, 5, 5, 5, 5, 5, 10, 10, 10, 10, 20, 20 };
	static const int TINY[] = { 1, 1, 1, 1, 1, 1, 5, 5, 10 };
	static const int SMALL[] = { 1, 1, 1, 1, 1, 1, 5, 5, 5, 10, 10, 20 };
	static const int CHEST[] = { 1, 5, 10, 20, 25, 30, 40, 50, 60, 75, 80, 100, 125, 150 };
	static const int WEIGHT[] = { 1, 2, 3, 5, 7, 9, 12, 15, 20, 16, 13, 8, 4, 2 };
	static const int BONUS[] = { 150,150,150,175,175,175,200,200,225,250,275,300 };
	if (from == 2) {
		int pick = r % 118;
		for (unsigned i = 0; i < sizeof WEIGHT / sizeof *WEIGHT; i++) {
			if (pick < WEIGHT[i]) return CHEST[i];
			pick -= WEIGHT[i];
		}
		return choose(BONUS, 12, r / 118);
	}
	if (from == 6) return r & 1 ? 100 : 80;
	if (from == 5) return (int[]){60,75,80}[r % 3];
	if (from == 7) return (int[]){100,125,150}[r % 3];
	if (from == 8) return (int[]){150,150,150,150,175,175,175,200,200,225,250,275,300}[r % 13];
	if (from == 15) return choose(TINY, 9, r);
	if (from == 16) return choose(SMALL, 12, r);
	if (from == 17) return (int[]){1,1,1,1,5,5,5,5,5,5,5,10,10,10,20,20,40}[r % 17];
	if (from == 18) return (int[]){1,1,5,5,5,5,5,5,5,10,10,10,10,10,10,10,20,20,20,40,40}[r % 21];
	return choose(POT, 20, r);
}

int combat_arrow_amount(int from, uint32_t r)
{
	static const int BASIC[] = { 1, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 5, 8, 10 };
	static const int TINY[] = { 1, 1, 1, 2, 2, 3, 3, 4, 5 };
	static const int CHEST[] = { 15, 20, 20, 25, 25, 30, 30, 40 };
	static const int SHOP[] = { 20, 25, 30, 40, 50 };
	if (from == 2 || from == 5) return choose(CHEST, 8, r);
	if (from == 4 || from == 9) return choose(SHOP, 5, r);
	if (from == 17) return (int[]){3,4,4,5,5,5,5,8,8,10,10,10}[r % 12];
	if (from == 18) return (int[]){5,5,8,8,10,10,10,10,20}[r % 9];
	return from == 15 ? choose(TINY, 9, r) : choose(BASIC, 15, r);
}

int combat_bomb_amount(int from, uint32_t r)
{
	static const int BASIC[] = { 1, 1, 1, 1, 1, 2 };
	if (from == 2 || from == 5) return (int[]){3,3,4,5,6,8}[r % 6];
	if (from == 4 || from == 9) return (int[]){3,4,5,6,8,10}[r % 6];
	if (from == 17) return (int[]){1,1,1,2}[r % 4];
	if (from == 18) return (int[]){1,1,2,3}[r % 4];
	return from == 0 || from == 15 || from == 16 ? choose(BASIC, 6, r) : 1;
}

int combat_rupee_colour(int amount)
{
	if (amount < 5) return 0;
	if (amount < 20) return 1;
	if (amount <= 60) return 2;
	if (amount <= 100) return 3;
	if (amount < 200) return 4;
	return 5;
}
