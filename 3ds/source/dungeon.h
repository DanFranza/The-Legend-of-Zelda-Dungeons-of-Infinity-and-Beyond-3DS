#ifndef DUNGEON_H
#define DUNGEON_H

#include <stdbool.h>
#include <stdint.h>

#define DUN_GRID 8
#define DUN_MAX_ROOMS 64
#define DUN_MAX_DOORS 16
#define DUN_CELL 256
#define DUN_SCREEN_H 256
#define DUN_Y_SHIFT 0
#define DUN_DOOR_HALF 8
#define DUN_LEVELS 13

enum { SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM, SIDE_LEFT };
enum { DOOR_OPEN = 0, DOOR_SWITCH = 1, DOOR_LOCKED = 2, DOOR_ENTRANCE = 3, DOOR_EXIT = 4, DOOR_SECRET = 8, DOOR_REVEALED = 9, DOOR_DISABLED = 11 };
/* What a room is used for. The secret kinds sit behind a wall that only a bomb opens. */
enum { ROOM_NORMAL, ROOM_SHOP, ROOM_SECRET_TREASURE, ROOM_SECRET_FAIRY, ROOM_SECRET_ZORA, ROOM_SECRET_LARGE_TREASURE, ROOM_SECRET_GEM, ROOM_OPEN_FAIRY, ROOM_OPEN_ZORA, ROOM_SECRET_RUPEE, ROOM_SECRET_KINSTONE, ROOM_OPEN_TREASURE, ROOM_OPEN_LARGE_TREASURE, ROOM_OPEN_GEM, ROOM_OPEN_RUPEE, ROOM_OPEN_KINSTONE, ROOM_KIND_COUNT };
enum { DUN_BLOCKED, DUN_MOVE, DUN_EXIT };
enum { DUN_WALL, DUN_OPEN, DUN_DOORS };
#define DUN_SIDE_DOORS 4

typedef struct {
	uint8_t side, status, lower, position; /* original door code position, 1..24 */
	int8_t link; /* room index, or -1 for stairs */
	uint16_t x, y; /* door centre inside the room, in pixels, after transformation */
} DunDoor;

typedef struct {
	uint8_t gx, gy, gw, gh, special, ndoors, kind, section, section_wall, section_color;
	int8_t warp; /* destination room of this room's warp pad, or -1 */
	int8_t warp_cell; /* transformed destination screen within that room, or -1 */
	DunDoor doors[DUN_MAX_DOORS];
} DunRoom;

typedef struct {
	int level;
	uint8_t cls, transform;
	int template_index;
	int nrooms;
	DunRoom rooms[DUN_MAX_ROOMS];
	int8_t map[DUN_GRID][DUN_GRID]; /* room index per grid cell, -1 when empty */
	int entrance, exit_room;
	int8_t entrance_side;
	int boss_room; /* room index of the boss arena, -1 when the level has none */
	int boss_adjacent; /* the original exit room, before its gate becomes the boss entrance */
} Dungeon;

bool dungeon_load(const char *path);
bool dungeon_load_memory(const uint8_t *data, long size);
void dungeon_unload(void);
int dungeon_template_count(int cls);

int dungeon_class(int level);
int dungeon_start_dir(int level);
bool dungeon_is_boss_level(int level);

/* Picks a template for `level`, mirrors/rotates it like the original and places the
   entrance and exit doors. A given seed always yields the same dungeon. */
bool dungeon_generate(Dungeon *d, int level, uint32_t seed);
/* Same, with the template chosen by the caller (negative: by the seed). The seed still decides the transformation and the special rooms. */
bool dungeon_generate_with(Dungeon *d, int level, uint32_t seed, int template_index);
/* The original's DungeonSeq: the templates of class `cls` in a shuffled order per player, walked once before the list is reshuffled, so no
   template repeats until all of them were drawn. `pos` counts the dungeons already drawn from the class; -1 when the class has none. */
int dungeon_sequence(uint32_t seq_seed, int cls, int pos);

/* Turns some dead-end rooms into secret rooms (their door becomes DOOR_SECRET) and one room into a shop.
   Deterministic in (level, seed); dungeon_generate calls it, dungeon_build does not. */
void dungeon_place_specials(Dungeon *d, uint32_t seed);
void dungeon_remove_shops(Dungeon *d, uint32_t seed);
bool dungeon_room_secret(int kind);
bool dungeon_key_room(const DunRoom *room);

/* The wall of cell (cx, cy) that hides a secret door on `side`; `pos` is where along the edge it sits. */
bool dungeon_secret_door_info(const Dungeon *d, int cx, int cy, int side, int *pos, bool *lower);
bool dungeon_secret_door(const Dungeon *d, int cx, int cy, int side, int *pos);
/* Opens that secret door and its twin in the next room; false when there was none. */
bool dungeon_open_secret(Dungeon *d, int cx, int cy, int side);
/* ROOM_* of the room that holds cell (cx, cy). */
int dungeon_cell_kind(const Dungeon *d, int cx, int cy);

/* Builds one specific template; used by tests to walk every layout and transformation. */
bool dungeon_build(Dungeon *d, int level, int cls, int template_index, int transform);
/* The Save Tent that follows `level`: one screen with the entrance and a way out on top. No special rooms are placed. */
bool dungeon_build_tent(Dungeon *d, int level);

/* One side of a screen: a wall, fully open (the cell continues into the same room) or
   `n` door openings at pixel positions along the edge. */
typedef struct { int kind, n, pos[DUN_SIDE_DOORS], status[DUN_SIDE_DOORS], lower[DUN_SIDE_DOORS], id[DUN_SIDE_DOORS]; uint8_t tile[DUN_SIDE_DOORS]; } DunSide;

void dungeon_openings(const Dungeon *d, int cx, int cy, DunSide sides[4]);

/* Leaving cell (cx, cy) through `side` at `pos` pixels along the edge. */
/* lower = -1 for map queries that do not have a player floor. */
int dungeon_cross_floor(const Dungeon *d, int cx, int cy, int side, int pos, int lower, int *ncx, int *ncy);
int dungeon_cross(const Dungeon *d, int cx, int cy, int side, int pos, int *ncx, int *ncy);

/* True when the cell across `side` belongs to the same room: no door lies between the two. */
bool dungeon_same_room(const Dungeon *d, int cx, int cy, int side);

/* Warp pad in cell (cx, cy): fills the destination cell and returns true. The source pad sits in
   its room's first cell; the original layout specifies the destination cell. */
bool dungeon_warp(const Dungeon *d, int cx, int cy, int *ncx, int *ncy);

/* The cell holding the exit stairs; false when the layout has none. */
bool dungeon_exit_cell(const Dungeon *d, int *cx, int *cy);

/* The cell holding the entrance door and where the player stands beside it. */
void dungeon_start(const Dungeon *d, int *cx, int *cy, int *px, int *py);

#endif
