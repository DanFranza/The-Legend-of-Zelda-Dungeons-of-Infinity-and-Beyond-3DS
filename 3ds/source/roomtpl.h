#ifndef ROOMTPL_H
#define ROOMTPL_H

#include <stdbool.h>
#include <stdint.h>

#define RT_MAX_BLOCKS 256
#define RT_MAX_ZONES 32
#define RT_MAX_PROPS 64

enum { RT_POT, RT_TORCH, RT_CHEST };
enum { RT_SOLID, RT_WATER, RT_PIT, RT_HOLE, RT_SPIKES, RT_CARPET, RT_MONUMENT, RT_MOVING_LEFT, RT_MOVING_RIGHT, RT_MOVING_UP, RT_MOVING_DOWN, RT_WATERFALL, RT_ROLLING_H, RT_ROLLING_V, RT_VILLAGE_WALL, RT_VILLAGE_HOUSE, RT_FURNITURE_FIRST, RT_FURNITURE_LAST = RT_FURNITURE_FIRST + 12, RT_INNER_WALL, RT_SECTION_WALL = 92, RT_SECTION_CRYSTAL = 93, RT_BRIDGE_H = 94, RT_BRIDGE_V = 95, RT_ROD_CHARGER = 96, RT_CHARGER_CANDIDATE = 97, RT_LOWER_FLOOR = 98,
       RT_STAIR_LOW_TOP = 99, RT_STAIR_LOW_RIGHT, RT_STAIR_LOW_BOTTOM, RT_STAIR_LOW_LEFT, RT_OBJECTIVE_CRYSTAL, RT_RAIL, RT_PUSH_SWITCH,
       RT_WALL_UP_FIRST, RT_WALL_LOW_FIRST = RT_WALL_UP_FIRST + 12, RT_WALL_LAST = RT_WALL_LOW_FIRST + 11, RT_ALTAR, RT_SECRET_GEM,
       RT_RUPEE_5, RT_RUPEE_10, RT_RUPEE_20, RT_KINSTONE_GREEN, RT_KINSTONE_RANDOM = RT_KINSTONE_GREEN + 4, RT_SPIKE_TRACK, RT_GURU_BAR, RT_PRISONER_JAIL, RT_CHICKEN,
       RT_SHOP_GENERAL, RT_SHOP_WEAPONS, RT_SHOP_FOODS, RT_SHOP_POTIONS, RT_SHOP_TREASURES, RT_SHOP_MAGIC, RT_SHOP_BOMBS,
       RT_CHEST_FIXED_RANDOM, RT_CHEST_FIXED_BOMBS, RT_CHEST_FIXED_GEM, RT_CHEST_FIXED_RUPEES, RT_CHEST_FIXED_LARGE,
       RT_MINE_STORE_0, RT_MINE_STORE_1, RT_MINE_STORE_2, RT_MINE_SHOPKEEPER, RT_JAIL_EMPTY,
       RT_JAIL_FORCED, RT_JAIL_WIDE, RT_JAIL_EMPTY_WIDE,
       RT_COLLISION_UP, RT_COLLISION_LOW, RT_COLLISION_BOTH, RT_RAIL_UP, RT_RAIL_LOW, RT_RAIL_BOTH };
#define RT_IS_JAIL(k) ((k)==RT_PRISONER_JAIL || ((k)>=RT_JAIL_EMPTY && (k)<=RT_JAIL_EMPTY_WIDE))

typedef struct { int16_t x, y, w, h; uint8_t kind; } RtRect;

typedef struct { int16_t x, y; uint8_t kind; } RtProp; /* x, y: centre of the 16 x 16 tile, screen pixels */

typedef struct {
	int nblocks, nzones, nprops;
	RtRect blocks[RT_MAX_BLOCKS], zones[RT_MAX_ZONES];
	RtProp props[RT_MAX_PROPS];
} RoomShapes;

/* The packed model and its orientation are shared by every screen of a room. */
typedef struct { uint16_t index; int8_t cls, transform, section; bool valid; } RtChoice;
#define RT_DECK_CLASSES 10
#define RT_DECK_MODELS 512
typedef struct { uint32_t used[RT_DECK_CLASSES][RT_DECK_MODELS / 32]; } RtDeck;

bool roomtpl_plan(int cls, int gw, int gh, uint32_t seed, int section, uint32_t doors, RtDeck *deck, RtChoice *out);
enum { RT_NO_BOSS_ADJACENT = 1 };
/* Preserve the source subclass and the boss-adjacent restrictions (no Holes,
   no NoBossAdjacent property, identity transform only). -1 accepts any subclass. */
bool roomtpl_plan_restricted(int cls, int gw, int gh, uint32_t seed, int section, uint32_t doors, int subclass, bool boss_adjacent, RtDeck *deck, RtChoice *out);
int roomtpl_subclass(RtChoice choice);
bool roomtpl_no_boss_adjacent(RtChoice choice);
bool roomtpl_plan_fixed(int cls, int index, int gw, int gh, RtChoice *out);
bool roomtpl_plan_special(int subclass, uint32_t doors, uint32_t seed, bool native_first, RtDeck *deck, RtChoice *out);
bool roomtpl_plan_section(int section, bool switch_wall, uint32_t doors, uint32_t seed, RtDeck *deck, RtChoice *out);
bool roomtpl_shapes(RtChoice choice, int gw, int gh, int cell_x, int cell_y, RoomShapes *out);
bool roomtpl_has_kind(RtChoice choice, int kind);
/* Floor at a point in the full transformed source room, before viewport cropping. */
bool roomtpl_lower_at(RtChoice choice, int x, int y);
/* All jail candidates, in source order and full-room source coordinates. */
int roomtpl_prison_sites(RtChoice choice, RtRect *out, int max);

bool roomtpl_load(const char *path);
bool roomtpl_load_memory(const uint8_t *data, long size);
void roomtpl_unload(void);
int roomtpl_count(int cls);

/* Picks a template of class `cls` covering gw x gh cells (mirrored or transposed like the
   original when it allows), and returns the obstacle and enemy-zone rectangles and props of the cell at
   (cell_x, cell_y) cells from the room's top-left, in 256 x 256 source pixels. False when no
   template fits. The same seed always picks the same template. */
bool roomtpl_pick_index(int cls, int index, int gw, int gh, int cell_x, int cell_y, RoomShapes *out);

/* Original class-8 subclasses: fairy, shop, gem pond and treasure. Door bits
   use the original DoorCode, allowing the selected template to be transformed. */
/* Find a model whose transformed door slots cover the dungeon room's doors. */
bool roomtpl_pick_with_doors(int cls, int gw, int gh, uint32_t seed, int cell_x, int cell_y, uint32_t doors, RoomShapes *out);
bool roomtpl_pick_for_section(int cls, int gw, int gh, uint32_t seed, int cell_x, int cell_y, int section, RoomShapes *out);

bool roomtpl_pick_section(int section, bool switch_wall, uint32_t doors, uint32_t seed, RoomShapes *out);

bool roomtpl_pick_open_special(int subclass, uint32_t doors, uint32_t seed, RoomShapes *out);
bool roomtpl_pick_special(int subclass, uint32_t doors, uint32_t seed, RoomShapes *out);

bool roomtpl_pick(int cls, int gw, int gh, uint32_t seed, int cell_x, int cell_y, RoomShapes *out);

#endif
