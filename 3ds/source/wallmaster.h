#ifndef WALLMASTER_H
#define WALLMASTER_H

#include <stdbool.h>

/* The patch's Wall Master (src/gml/gameplay/wallmaster_*.gml, the "Wall Master" challenge): one hand per dungeon level that
   hovers after Link, lunges when he is within 32 pixels and takes hearts. It flies, ignores walls and cannot be hurt. */
#define WM_SPAWN_FIRST 200 /* ticks before the first appearance of a level */
#define WM_SPAWN_ROOM 60 /* ticks before it shows up in a room Link has just entered */
#define WM_HOVER 24 /* height above the floor, in pixels */
#define WM_LUNGE_TICKS 36
#define WM_LUNGE_SPEED 1.5f
#define WM_REACH 32 /* it lunges from within this distance of Link's centre */
#define WM_HIT_DIST 12
#define WM_KNOCK_SPEED 1.5f
#define WM_KNOCK_TICKS 12
#define WM_BEHIND 80 /* it appears this far behind Link in a new room */
#define WM_SHADOW_W 16

typedef struct {
	bool on, visible;
	int level, room;
	float x, y;
	int spawn_wait, wait, lunge, idle, hover, bob;
	float ux, uy; /* the unit vector of the lunge */
	float attack, chase; /* hearts per hit, pixels per tick of the chase */
} Wallmaster;

/* NovaCanHunt: levels 1 to 12 except 6 and 10, with the challenge on. */
bool wallmaster_hunts(int level, bool challenge);
/* Create_0: appears at (x, y) in dungeon `level`, where Link is in cell `room`. */
void wallmaster_spawn(Wallmaster *w, int level, int room, float x, float y);
/* One Step_0 with Link standing at (lx, ly) facing `dir` (0 up, 1 down, 2 left, 3 right) in cell `room`. `frozen` is a room scroll or a
   state that takes Link out of reach; `can_attack` is NovaCanAttack: he is standing, with the sword out or lifting, and not hurt. True
   when the hand lands one: the caller then hurts Link for w->attack hearts, knocking him away from (w->x, w->y). */
bool wallmaster_step(Wallmaster *w, float lx, float ly, int dir, int room, bool frozen, bool can_attack);
/* Where the draw event puts the sprite's origin (it bobs), and its frame (1 while lunging). */
float wallmaster_draw_y(const Wallmaster *w);
int wallmaster_frame(const Wallmaster *w);

#endif
