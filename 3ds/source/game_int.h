#ifndef GAME_INT_H
#define GAME_INT_H

/* Shared by game.c, enemy.c and boss.c; not part of the game's public interface. */
#include "game.h"
#include "masks.h"
#include <math.h>

extern const int DIR_DX[4], DIR_DY[4]; /* the unit step of dir 0 up, 1 down, 2 left, 3 right */
extern const Mask SHOT_MASK;

static inline float dist(float ax, float ay, float bx, float by) { return hypotf(ax - bx, ay - by); }

bool tile_solid(int t);
/* True when no solid tile touches the mask's box placed at (x, y). */
bool box_free(const Game *g, float x, float y, const Mask *m);
/* Same with the box grown by `margin` pixels on every side. */
bool box_clear(const Game *g, float x, float y, const Mask *m, int margin);

/* The level's random numbers: a xorshift kept in Game.rng so that saves and tests replay the same sequence. */
uint32_t game_rnd(Game *g);
int game_irand(Game *g, int lo, int hi);
bool game_prob(Game *g, float p);

/* LinkHit: true when the hit took all of Link's health. `hearts` is the attacker's damage before DEFENSE. */
bool game_link_hit(Game *g, float from_x, float from_y, float speed, int ticks, float hearts);
/* Shield_Hit: true when the projectile of kind PROJ_* at (x, y) was turned away. */
bool game_shield_blocks(const Game *g, float x, float y, int kind);
/* True when the blade, during the frames it hurts, overlaps the mask placed at (x, y). `front` adds InFrontOfLink. */
bool game_sword_hits(const Player *p, const Mask *m, float x, float y, bool front);
int game_sword_class(const Player *p); /* WC_SPIN during the charged spin, WC_SWORD otherwise */
void game_sword_cancel(Player *p);
/* True when Link's hit box overlaps the mask placed at (x, y). */
bool game_link_touches(const Player *p, const Mask *m, float x, float y);

bool game_wall_floor(const Game *g, float x, float y, bool lower);
void game_enemy_defeated(Game *g, const Enemy *e);
bool game_floor_supports(const Game *g, float x, float y, bool lower);
bool game_ground_at(const Game *g, float x, float y, bool lower);
bool game_water_at(const Game *g, float x, float y, bool lower);
void game_room_effect(Game *g, int kind, float x, float y, int life, bool lower);
bool game_sword_near(const Player *p, const Mask *m, float x, float y, float distance);
bool box_clear_floor(const Game *g, float x, float y, const Mask *m, int margin, bool lower);
void game_drop_item_floor(Game *g, float x, float y, int item, int from, bool lower);
void game_spawn_pickup(Game *g, float x, float y, int kind, int amount);
/* ItemExplosion for one DROP_* class (HELD_KEY drops a key); `from` is the source's size class. */
void game_drop_item(Game *g, float x, float y, int item, int from);
void game_drop_pot(Game *g, float x, float y);

/* enemy.c */
/* Creates enemy `type` at (x, y) in its starting state; `held` is what it carries. */
void enemy_restore_stolen(Game *g, Enemy *e);
void enemy_spawn(Game *g, Enemy *e, int type, float x, float y, int held);
/* The enemy's mask, centred on (x, y - z). */
const Mask *enemy_mask(const Enemy *e);
/* One tick: alarms, hits, the state machine, movement and contact with Link. True when Link died. */
bool enemy_update(Game *g, Enemy *e);
/* Enemy_LinkWeaponHit: weapon class WC_* strikes the enemy from (from_x, from_y); false when the enemy ignores it. */
bool enemy_weapon_hit(Game *g, Enemy *e, int wclass, float from_x, float from_y);
/* Hits every enemy whose mask overlaps the rectangle [l, r) x [t, b) with the weapon; true if any enemy took the hit. */
bool enemies_hit_rect(Game *g, int wclass, float from_x, float from_y, float l, float t, float r, float b, bool lower);
/* Hits every enemy touched by the circle (a bomb or a boomerang); true if any enemy took the hit. */
bool enemies_hit_circle(Game *g, int wclass, float cx, float cy, float radius, bool lower);
/* Hits every enemy whose mask meets `m` placed at (x, y), which is also where the blow comes from (the sword beam). */
bool enemies_hit_mask(Game *g, int wclass, const Mask *m, float x, float y, bool lower);
/* An enemy's or a boss's rock, beam or fireball; game_step moves it. */
void shot_fire(Game *g, float x, float y, float vx, float vy, int kind, float damage, bool lower);
void hinox_bomb_fire(Game *g, float x, float y, float vx, float vy, bool lower);
void enemy_bomb_fire(Game *g, float x, float y, float vx, float vy, float z, bool lower);
/* Same with LinkHit's speed and ticks and the shot's `style` (see Shot). */
void shot_fire_ex(Game *g, float x, float y, float vx, float vy, int kind, float damage, float knock, int ticks, int style, bool lower);
/* LinkBounceBack: Link is thrown away from (fx, fy) without damage or invincibility; false when he is already in the hurt state. */
bool game_link_bounce(Game *g, float fx, float fy, float speed, int ticks);

void game_drop_enemy_item(Game *g,const Enemy *e);

/* boss.c */
void boss_spawn(Game *g);
/* One tick of the boss and its contact with Link. True when Link died. */
bool boss_update(Game *g);
bool aghanim_scene_step(Game *g);
/* Runs down the explosions of pieces that are already gone. */
void boss_fade(Game *g);
/* A: lifts one of Aghanim's bombs lying in front of Link; true when he started to. */
bool boss_lift_bomb(Game *g);
/* A while carrying: throws the bomb Link holds; false when he holds a pot. */
bool boss_throw_bomb(Game *g);
/* A weapon of class WC_* strikes the rectangle [l, r) x [t, b); true when the boss took or turned the hit. */
bool boss_hit_rect(Game *g, int wclass, float l, float t, float r, float b);
bool boss_hit_circle(Game *g, int wclass, float cx, float cy, float radius);
bool boss_hit_mask(Game *g, int wclass, const Mask *m, float x, float y);
/* The sword's blade against the boss; true when it connected. */
bool boss_sword_hit(Game *g, int wclass);

#endif
