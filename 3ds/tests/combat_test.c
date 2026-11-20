#include "combat.h"
#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static void damage_cases(void)
{
	/* EnemyHitsToKill: row 0 repeats row 1, a better attack row needs fewer blows, the last column never dies */
	for (int i = 0; i < ENERGY_INDICES; i++) CHECK(combat_hits_to_kill(0, i) == combat_hits_to_kill(1, i));
	CHECK(combat_hits_to_kill(1, 4) == 5 && combat_hits_to_kill(5, 4) == 2 && combat_hits_to_kill(8, 14) == 999);
	CHECK(combat_hits_to_kill(99, 99) == 999 && combat_hits_to_kill(-1, -1) == 1); /* indices clamp */
	for (int row = 2; row < ENERGY_ROWS; row++)
		for (int i = 0; i < ENERGY_INDICES; i++) CHECK(combat_hits_to_kill(row, i) <= combat_hits_to_kill(row - 1, i));
	CHECK(near(combat_energy(4), 5));

	/* ATTACK() and DEFENSE() */
	CHECK(combat_attack(0, -1) == 1 && combat_attack(2, 0) == 3 && combat_attack(5, 3) == 9);
	CHECK(combat_defense(0, -1, -1) == 0 && combat_defense(1, 0, 0) == 3 && combat_defense(2, 3, 2) == 7);

	/* LinkSwordDamage[ATTACK][EnergyIndex] is the blows the base sword needs over the blows this attack needs */
	for (int i = 0; i < 14; i++) CHECK(near(combat_sword_damage(1, i), 1));
	CHECK(near(combat_sword_damage(3, 5), 1.5f) && near(combat_sword_damage(9, 9), 10.0f / 3.0f));
	CHECK(near(combat_sword_damage(0, 5), 1)); /* below 1 counts as 1 */

	/* Enemy_CheckHit */
	HitResult r = combat_weapon_hit(WC_SWORD, FX_SWORD, 3, 5);
	CHECK(r.kind == HIT_KNOCK && near(r.damage, 1.5f));
	r = combat_weapon_hit(WC_SPIN, FX_SWORD, 3, 5); /* the spin hits as a sword two levels lower */
	CHECK(r.kind == HIT_KNOCK && near(r.damage, 1));
	r = combat_weapon_hit(WC_SPIN, FX_SWORD, 1, 5);
	CHECK(r.kind == HIT_KNOCK && near(r.damage, 1));
	r = combat_weapon_hit(WC_BOMB, 2, 9, 9);
	CHECK(r.kind == HIT_KNOCK && near(r.damage, 4));
	r = combat_weapon_hit(WC_ARROW, 2, 5, 3);
	CHECK(r.kind == HIT_KNOCK && near(r.damage, 4)); /* 2 + floor(5 / 2.5) */
	r = combat_weapon_hit(WC_BOOMERANG, 1, 5, 3);
	CHECK(r.kind == HIT_KNOCK && near(r.damage, 2)); /* 1 + (5 - 1) / 4 */
	CHECK(combat_weapon_hit(WC_SWORD, 0, 3, 3).kind == HIT_IGNORE && combat_weapon_hit(WC_SWORD, -1, 3, 3).kind == HIT_CLINK);
	CHECK(combat_weapon_hit(WC_SWORD, 0.5f, 3, 3).kind == HIT_LOCK && combat_weapon_hit(WC_HOOKSHOT, -3, 3, 3).kind == HIT_STUN);
	r = combat_weapon_hit(WC_HOOKSHOT, -4, 3, 3);
	CHECK(r.kind == HIT_STUN && near(r.damage, 2));
	CHECK(combat_weapon_hit(WC_FIRE, -6, 3, 3).kind == HIT_BURN && combat_weapon_hit(WC_ICE, -7, 3, 3).kind == HIT_FREEZE);
	CHECK(combat_weapon_hit(WC_STONE, -8, 3, 3).kind == HIT_STONE);
	CHECK(combat_weapon_hit(WC_SWORD, -5, 3, 3).kind == HIT_SHOCK && combat_weapon_hit(WC_SWORD, -2, 3, 3).kind == HIT_PUSH);

	/* Enemy_Attack: eighths of a heart, less DEFENSE / 4 hearts, never below one eighth, nothing stays nothing */
	CHECK(combat_link_damage(1.5f, 0) == 12 && combat_link_damage(1.5f, 2) == 8 && combat_link_damage(0.25f, 6) == 1);
	CHECK(combat_link_damage(0, 3) == 0 && combat_link_damage(0.125f, 0) == 1);

	/* Bomb_CheckLinkDamage: nothing beyond 24 pixels, the maximum at the centre, a quarter heart less every 3 pixels */
	float speed = 0; int ticks = 0;
	CHECK(near(combat_bomb_damage(25, &speed, &ticks), 0));
	CHECK(near(combat_bomb_damage(0, &speed, &ticks), 2) && near(speed, 2.5f) && ticks == 14);
	CHECK(near(combat_bomb_damage(24, &speed, &ticks), 1) && near(speed, 1.5f) && ticks == 11);
	CHECK(near(combat_bomb_damage_max(0, 4, NULL, NULL), 4) && near(combat_bomb_damage_max(30, 4, NULL, NULL), 0));
	for (float d = 0; d <= 24; d += 3) CHECK(combat_bomb_damage(d, NULL, NULL) >= combat_bomb_damage(d + 3, NULL, NULL));
}

static void shield_cases(void)
{
	/* a rock needs any shield; a beam and a fireball need the large one; the shield covers the side Link faces */
	CHECK(!combat_shield_blocks(2, 0, PROJ_LASER, 90) && combat_shield_blocks(3, 0, PROJ_LASER, 90));
	CHECK(!combat_shield_blocks(-1, 0, PROJ_ROCK, 90) && combat_shield_blocks(0, 0, PROJ_ROCK, 90));
	CHECK(!combat_shield_blocks(0, 0, PROJ_FIREBALL, 90) && combat_shield_blocks(1, 0, PROJ_FIREBALL, 90));
	CHECK(!combat_shield_blocks(0, 0, PROJ_BEAM, 90) && combat_shield_blocks(2, 0, PROJ_BEAM, 90));
	CHECK(!combat_shield_blocks(2, 0, PROJ_FIREBALL2, 270) && combat_shield_blocks(2, 1, PROJ_FIREBALL2, 270));
	CHECK(combat_shield_blocks(0, 2, PROJ_ROCK, 180) && !combat_shield_blocks(0, 2, PROJ_ROCK, 0));
	CHECK(combat_shield_blocks(0, 3, PROJ_ROCK, 0) && combat_shield_blocks(0, 3, PROJ_ROCK, -20) && !combat_shield_blocks(0, 3, PROJ_ROCK, 180));
	CHECK(combat_shield_blocks(0, 0, PROJ_ROCK, 10) && !combat_shield_blocks(0, 0, PROJ_ROCK, 9) && !combat_shield_blocks(0, 0, PROJ_ROCK, 151));
}

static void drop_cases(void)
{
	/* One complete weighted cycle, including the fairy roll replaced by a pot roll at enemy spawn. */
	int seen[DROP_COUNT] = {0};
	for (uint32_t r = 0; r < 137; r++) seen[combat_pick_drop(true, true, true, true, true, true, true, r)]++;
	CHECK(seen[DROP_RUPEE] == 49 && seen[DROP_HEART] == 29 && seen[DROP_MAGIC] == 26 &&
	    seen[DROP_BOMBS] == 5 && seen[DROP_ARROWS] == 5 && seen[DROP_LARGE_MAGIC] == 1 &&
	    seen[DROP_FOOD] == 3 && seen[DROP_STOPWATCH] == 4 && seen[DROP_GEM] == 4 &&
	    seen[DROP_KINSTONE] == 2 && seen[DROP_FAIRY] == 3 && seen[DROP_ORB] == 3 &&
	    seen[DROP_SODA] == 2 && seen[DROP_COUPON] == 1);
	for (int i = 0; i < DROP_COUNT; i++) seen[i] = 0;
	for (uint32_t r = 0; r < 102; r++) seen[combat_pick_drop(true, false, true, false, false, true, false, r)]++;
	CHECK(!seen[DROP_MAGIC] && !seen[DROP_LARGE_MAGIC] && !seen[DROP_FOOD] &&
	    !seen[DROP_STOPWATCH] && !seen[DROP_COUPON] && seen[DROP_ORB] == 3 && seen[DROP_SODA] == 2);
	for (int i = 0; i < DROP_COUNT; i++) seen[i] = 0;
	for (uint32_t r = 0; r < 17; r++) seen[combat_pick_drop(false, false, false, true, true, true, true, r)]++;
	CHECK(seen[DROP_RUPEE] == 10 && seen[DROP_HEART] == 5 && seen[DROP_BOMBS] == 2 &&
	    !seen[DROP_FOOD] && !seen[DROP_MAGIC] && !seen[DROP_ARROWS] && !seen[DROP_ORB] && !seen[DROP_COUPON]);
	CHECK(combat_rupee_amount(17, 16) == 40 && combat_rupee_amount(18, 20) == 40 &&
	    combat_rupee_amount(17, 17) == 1 && combat_rupee_amount(18, 21) == 1);

	/* the amounts depend on where they come from */
	int top = 0, tiny_top = 0, small_top = 0, golds = 0;
	for (uint32_t r = 0; r < 240; r++) {
		const int pot = combat_rupee_amount(0, r), tiny = combat_rupee_amount(15, r), small = combat_rupee_amount(16, r);
		top = pot > top ? pot : top; tiny_top = tiny > tiny_top ? tiny : tiny_top; small_top = small > small_top ? small : small_top;
		CHECK(pot == 1 || pot == 5 || pot == 10 || pot == 20);
		CHECK(tiny == 1 || tiny == 5 || tiny == 10);
		CHECK(small == 1 || small == 5 || small == 10 || small == 20);
		golds += pot == 20;
	}
	CHECK(top == 20 && tiny_top == 10 && small_top == 20 && golds == 2 * 12); /* 2 of the pot list's 20 entries */
	for (uint32_t r = 0; r < 60; r++) {
		CHECK(combat_arrow_amount(15, r) >= 1 && combat_arrow_amount(15, r) <= 5);
		CHECK(combat_arrow_amount(16, r) >= 1 && combat_arrow_amount(16, r) <= 10);
		CHECK(combat_bomb_amount(0, r) >= 1 && combat_bomb_amount(0, r) <= 2 && combat_bomb_amount(16, r) <= 2);
		CHECK(combat_bomb_amount(7, r) == 1);
	}

	/* Rupee_GetIndex */
	static const int worth[] = { 1, 4, 5, 19, 20, 60, 61, 100, 101, 199, 200, 300 };
	static const int colour[] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5 };
	for (int i = 0; i < 12; i++) CHECK(combat_rupee_colour(worth[i]) == colour[i]);
}

int main(void)
{
	damage_cases();
	shield_cases();
	drop_cases();
	if (fails) { printf("%d failure(s)\n", fails); return 1; }
	printf("ok\n");
	return 0;
}
