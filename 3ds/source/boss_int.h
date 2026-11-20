#ifndef BOSS_INT_H
#define BOSS_INT_H

/* Shared by boss.c and the four bosses' files; not part of the game's public interface. */
#include "game_int.h"

#define DEG2RAD 0.017453292f
static inline float boss_lenx(float len, float deg) { return len * cosf(deg * DEG2RAD); }
static inline float boss_leny(float len, float deg) { return -len * sinf(deg * DEG2RAD); } /* GameMaker's angles run counter-clockwise, y down */

/* point_direction, in [0, 360). */
float boss_dir(float x1, float y1, float x2, float y2);
/* angle_difference(a, b): how far to turn from b to reach a, in (-180, 180]. */
float boss_angle_diff(float a, float b);
void boss_unit(float dx, float dy, float *ux, float *uy);
/* True on the tick alarm `n` runs out; alarms start with `alarm[n] = ticks` and 0 means off. */
bool boss_alarm_due(Boss *b, int n);
/* A large explosion at (x, y) in one of the free slots pc[8..23]. */
void boss_boom(Game *g, float x, float y);
/* The boss is dead: the stairs open and the heart container (and the ending on the last level) follow. */
void boss_defeat(Game *g, float x, float y);
/* Link's hit box against a mask placed at (ax, ay): LinkHit when they touch; true when it killed him. */
bool boss_touch(Game *g, const Mask *m, float ax, float ay, float from_x, float from_y, float speed, int ticks, float hearts);
void boss_shuffle(Game *g, int *a, int n);

/* Each boss: spawn; one tick (true when Link died); part `i` (< BOSS_PIECES) as a mask and its anchor, false when it cannot be hit
   now; a weapon of class WC_* striking part `i` from (fx, fy), true when the hit counted; how much is left (1 down to 0). */
void armos_spawn(Game *g);
bool armos_update(Game *g);
bool armos_part(const Game *g, int i, const Mask **m, float *ax, float *ay);
bool armos_hit(Game *g, int i, int wclass, float fx, float fy);
float armos_health(const Game *g);

void lanmola_spawn(Game *g);
bool lanmola_update(Game *g);
bool lanmola_part(const Game *g, int i, const Mask **m, float *ax, float *ay);
bool lanmola_hit(Game *g, int i, int wclass, float fx, float fy);
float lanmola_health(const Game *g);
/* A section's climb: the z velocity at path time `time` (0..1) on path 1..3, and how far the time advances each tick. */
float lanmola_vz(int path, float time);
float lanmola_time_step(int path);

void moldorm_spawn(Game *g);
bool moldorm_update(Game *g);
bool moldorm_part(const Game *g, int i, const Mask **m, float *ax, float *ay);
bool moldorm_hit(Game *g, int i, int wclass, float fx, float fy);
float moldorm_health(const Game *g);

void aghanim_spawn(Game *g);
bool aghanim_update(Game *g);
bool aghanim_part(const Game *g, int i, const Mask **m, float *ax, float *ay);
bool aghanim_hit(Game *g, int i, int wclass, float fx, float fy);
float aghanim_health(const Game *g);
bool aghanim_lift_bomb(Game *g);
bool aghanim_throw_bomb(Game *g);
/* The Aghanim script: its length, and step `i` as {type, argument}. */
#define AGHANIM_STEPS 56
const short *aghanim_step(int i);

#endif
