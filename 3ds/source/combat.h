#ifndef COMBAT_H
#define COMBAT_H

#include <stdbool.h>
#include <stdint.h>

/* Everything here is recovered from the original GML (___Enemies, ___Link, ___Shield, ___Items, ___Bombs) and needs no game state.
   Health is counted in eighths of a heart: the original's smallest damage is 0.125 hearts. */
#define HP_HEART 8

/* Index into an enemy's LinkWeaponEffects: what hit it. */
enum { WC_SWORD, WC_POT, WC_ARROW, WC_BOOMERANG, WC_HOOKSHOT, WC_BOMB, WC_FIRE, WC_ICE, WC_SPIN, WC_STONE, WC_POWDER, WC_COUNT };

/* What a hit does to an enemy once Enemy_CheckHit has resolved the effect code. */
enum { HIT_IGNORE, HIT_LOCK, HIT_CLINK, HIT_KNOCK, HIT_STUN, HIT_PUSH, HIT_BURN, HIT_FREEZE, HIT_SHOCK, HIT_STONE, HIT_OTHER };
typedef struct { int kind; float damage; } HitResult;

/* Effect codes of LinkWeaponEffects: 0 ignore, 0.5 thirty-tick lockout, -1 clink, >= 1 damage, -2 pushback, -3 stun,
   -4 stun for 2, -5 shock, -6 burn, -7 freeze, -8 stone, -9 and -10 the sword and spin markers. */
#define FX_SWORD (-10)

#define ENERGY_ROWS 9
#define ENERGY_INDICES 15

int combat_hits_to_kill(int row, int energy_index);
float combat_energy(int energy_index); /* a fresh enemy's Energy */
int combat_attack(int sword, int glove); /* ATTACK(): the sword index + 1 plus the glove bonus */
int combat_defense(int tunic, int shield, int glove);
float combat_sword_damage(int attack, int energy_index); /* LinkSwordDamage[ATTACK][EnergyIndex] */
/* Enemy_CheckHit: the damage and outcome of weapon class `wclass` with effect code `effect` for Link's ATTACK. */
HitResult combat_weapon_hit(int wclass, float effect, int attack, int energy_index);
/* Enemy_Attack in eighths of a heart: the enemy's damage in hearts less DEFENSE / 4, never below one eighth, zero stays zero. */
int combat_link_damage(float hearts, int defense);

/* Bomb_CheckLinkDamage: 0 outside the 24-pixel radius, else the damage in hearts, and the knockback speed and ticks. */
float combat_bomb_damage(float distance, float *speed, int *ticks);
/* The same for an explosion whose MaxDamage is `max` (Aghanim's red bombs use 4, Link's own 2). */
float combat_bomb_damage_max(float distance, float max, float *speed, int *ticks);

enum { PROJ_ROCK, PROJ_BEAM, PROJ_FIREBALL2, PROJ_FIREBALL, PROJ_BONE, PROJ_REDBALL, PROJ_LASER };
/* Shield_Hit: true when the shield (-1 none, 0 wooden .. 3 golden) turns away a projectile of `kind` that flies at Link
   from `angle` degrees (GameMaker's: counter-clockwise, y up, measured from his chest) while he faces `dir` (0 up, 1 down, 2 left, 3 right). */
bool combat_shield_blocks(int shield, int dir, int kind, float angle);

/* Item classes of the original that the port can hand out. */
enum { DROP_NONE, DROP_RUPEE, DROP_HEART, DROP_MAGIC, DROP_BOMBS, DROP_ARROWS, DROP_LARGE_MAGIC, DROP_FOOD, DROP_STOPWATCH, DROP_GEM, DROP_KINSTONE, DROP_FAIRY, DROP_ORB, DROP_SODA, DROP_COUPON, DROP_COUNT };
/* Probs_RandomItemClass on the pot list (0) or the enemy list (1) in the original's numbering: the list is shuffled and the first
   class the player can use wins, so only owned tools count. `r` is a random 32-bit value. */
int combat_pick_drop(bool enemy_list, bool has_rod, bool has_bow, bool has_food, bool stopwatch_allowed, bool treasure_allowed, bool coupons_allowed, uint32_t r);
/* Rupee_PickAmount, Arrows_PickAmount and Bombs_PickAmount for the source (`From`): 0 a pot, 15 a tiny enemy (Keese, Rope),
   16 a small one (Octorok, Zol). */
int combat_rupee_amount(int size, uint32_t r);
int combat_arrow_amount(int size, uint32_t r);
int combat_bomb_amount(int size, uint32_t r);
/* Rupee_GetIndex: the colour of a rupee worth `amount` (0 green .. 5). */
int combat_rupee_colour(int amount);

#endif
