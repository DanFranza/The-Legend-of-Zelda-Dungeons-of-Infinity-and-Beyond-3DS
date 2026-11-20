#ifndef MAP_H
#define MAP_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* The large map of the original (oMap, opened by the Map control). It shows the level in a 204 x 204 frame over the playfield: the rooms Link has been in, all the
   rooms once the map is owned, the doors and the places worth a visit once the compass is owned. The original draws the level at 1/8 scale with 0.75 on top; the
   port's dungeon is a grid of screens, so each screen is a MAP_CELL square. The numbers below are in screen pixels, from the top left of the playfield. */
#define MAP_FRAME_X 26 /* oMap.FrameX = oCamera.X + 26 */
#define MAP_FRAME_Y 10
#define MAP_FRAME_SIZE 204
#define MAP_INSET 6 /* the plan starts this far inside the frame (MapX = FrameX + 6) */
#define MAP_CELL 24 /* a 32-pixel screen of the 256-pixel plan at 0.75 */
#define MAP_WALL 2
#define MAP_MARKS 48
#define MAP_DOORS 96
#define MAP_FADE 0.18f /* AlphaSpeed */
#define MAP_BLINK 3 /* LinkAlpha advances by this many degrees a step */

enum { MAP_CLEAR, MAP_UNVISITED, MAP_VISITED }; /* how a screen shows: not at all, from the map alone, or because Link has been there */
enum { MK_BOSS, MK_LOCKED, MK_DOWN, MK_SHOP, MK_WARP, MK_FAIRY, MK_POND };

typedef struct { uint8_t kind; int16_t x, y; } MapMark; /* centre of the marker, in pixels from the plan's corner */
typedef struct { int16_t x, y; bool wide; } MapDoor; /* centre of a door's grey mark; wide for a door in the top or bottom wall */

typedef struct {
	bool empty; /* the frame shows with nothing in it: No Map (MapHidden), the castle approach and the tent have no plan */
	uint8_t shown[DUN_GRID][DUN_GRID];
	uint8_t wall[DUN_GRID][DUN_GRID]; /* bit SIDE_*: a wall is drawn on that side of the screen */
	int nmarks, ndoors;
	MapMark marks[MAP_MARKS];
	MapDoor doors[MAP_DOORS];
	int link_x, link_y; /* centre of Link's head, in pixels from the plan's corner */
} MapPlan;

/* The plan for the level Link is in: what Map_Sprite_All, Explored, Doors_Explored and Doors_All hold, and what oMap_Create draws on them. */
void map_plan(const Game *g, MapPlan *out);

/* Steps the opening and closing fade: `alpha` rises by MAP_FADE to 1 while it opens and falls by it to 0 once `closing`. True once it has gone. */
bool map_fade_step(float *alpha, bool closing);

#endif
