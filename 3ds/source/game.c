#include <stdio.h>
#include "game_int.h"
#include "memory_probe.h"
#include "camera.h"
#include "prisoners.h"
#include "village_arcade.h"
#include "rooms.h"
#include "roomtpl.h"
#include "reward_data.h"
#include "village_data.h"
#include "village_npcs.h"
#include "orb_pattern.h"
#include "rupee_patterns.h"
#include "food_data.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

const int DIR_DX[4] = { 0, 0, -1, 1 }, DIR_DY[4] = { -1, 1, 0, 0 };
#define DX DIR_DX
#define DY DIR_DY

static const int SDX[4] = { 0, 1, 0, -1 }, SDY[4] = { -1, 0, 1, 0 };
static const int DIR_SIDE[4] = { SIDE_TOP, SIDE_BOTTOM, SIDE_LEFT, SIDE_RIGHT };
static const uint32_t DIR_BIT[4] = { IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT };
static int magic_cost(const Game *g, int amount);
static bool cell_routes(Game *g, bool repair);
static void room_runtime_init(Game *g);
static void room_geometry_store(Game *g);
static const Game *room_query(const Game *g,float *x,float *y);
static bool room_rebase(Game *g,int side);
static bool room_view_geometry(const Game *g,int cx,int cy,Game *view);
static bool retry_room_model(Game *g);
static void light_step(Game *g);
static void build_cell(Game *g);
static bool door_pot_lane(const Game *g, int x, int y, bool lower);

const char *game_food_name(int v) { return v >= 0 && v < FOOD_COUNT ? FOOD_NAMES[v] : "Meal"; }
int game_food_hearts(int v) { return v >= 0 && v < FOOD_COUNT ? FOOD_HEARTS[v] : 0; }
int game_food_pick(int group, uint32_t roll)
{
	if (group < 0 || group >= 5) return 0;
	return FOOD_GROUPS[group][roll % FOOD_GROUP_SIZE[group]];
}

static int food_group(int from, uint32_t roll)
{
	switch (from) {
	case 0: case 15: case 16: return 0;
	case 2: return 1 + roll % 4;
	case 4: return (const uint8_t[]){ 1, 2, 2, 3, 3, 4, 4 }[roll % 7];
	case 5: return 2 + roll % 2;
	case 6: return 3 + roll % 2;
	case 7: case 8: return 4;
	case 17: return roll % 5 == 4;
	case 18: return (const uint8_t[]){ 0, 0, 1, 1, 2 }[roll % 5];
	default: return roll % 3 == 2;
	}
}

bool tile_solid(int t) { return t != TILE_WARP_LANDING && (t == 1 || (t >= 4 && t <= 11) || t == TILE_MONUMENT || t == TILE_CRYSTAL || t == TILE_RED_UP || t == TILE_BLUE_UP || (t > TILE_WATERFALL && (t < TILE_BRIDGE_H_TOP || t > TILE_BRIDGE_H_SEAM))); }

/* Level 0 has no tile grid: its collisions are the original's oWall boxes (OUTSIDE_WALLS), the bushes, the walls oIntro and the castle gate
   add, and the edges of the four screens. A box is half open, [l, r) by [t, b); a point (l == r, t == b) is inside a box that holds it. */
#define DOOR_L 160 /* WallObj_Cutout_H(wall, x + 8, x + 23): the opening is 16 pixels, as wide as Link's own wall mask */
#define DOOR_R 176
#define DOOR_WALL_X 152 /* the gate's own 32 x 24 oWall: Link may pass it once it is open, but not with something in his hands */
#define DOOR_WALL_Y 40
#define DOOR_WALL_W 32
#define DOOR_WALL_H 24
#define ENTRANCE_Y 220 /* oIntro's WallObj_Create(oCamera.X, oCamera.Y + 212, 32, 4): the camera rests 8 pixels below this port's screen at the south end */

/* A mask at (mx, my) stands in for the rectangle when `m` is set (a projectile's own collision mask). */
typedef struct { float l, t, r, b; const Mask *m; float mx, my; } Box;

static bool box_meets(const Box *a, float wl, float wt, float wr, float wb)
{
	if (a->m) return mask_overlap_rect(a->m, a->mx, a->my, wl, wt, wr, wb);
	if (a->l == a->r && a->t == a->b) return a->l >= wl && a->l < wr && a->t >= wt && a->t < wb;
	return a->l < wr && a->r > wl && a->t < wb && a->b > wt;
}

/* What blocks inside a cell's edges: the entrance wall, the oWall boxes, the gate and, when `bushes` is set, the bushes still standing. */
static bool outside_solid(const Game *g, int cell, const Box *a, bool bushes)
{
	if (cell == OUTSIDE_START_CELL && g->intro == 0 && box_meets(a, 0, ENTRANCE_Y, ROOM_W, ROOM_H + 32)) return true;
	for (int i = 0; i < OUTSIDE_WALL_TOTAL; i++) {
		const OutsideWall *w = &OUTSIDE_WALLS[i];
		if (w->cell != cell) continue;
		if (w->castle && g->door_open) { /* the gate's WallObj_Cutout_H takes a 16-pixel column out of the wall over its whole height */
			if (box_meets(a, w->x, w->y, DOOR_L, w->y + w->h) || box_meets(a, DOOR_R, w->y, w->x + w->w, w->y + w->h)) return true;
		} else if (box_meets(a, w->x, w->y, w->x + w->w, w->y + w->h)) return true;
	}
	if (g->door_open && g->p.carry && cell == OUTSIDE_DOOR[0] && box_meets(a, DOOR_WALL_X, DOOR_WALL_Y, DOOR_WALL_X + DOOR_WALL_W, DOOR_WALL_Y + DOOR_WALL_H)) return true;
	for (int i = 0; bushes && i < OUTSIDE_BUSH_TOTAL; i++) {
		const OutsideBush *b = &OUTSIDE_BUSHES[i];
		if (g->bush_alive[i] && b->cell == cell && box_meets(a, b->x, b->y, b->x + 16, b->y + 16)) return true;
	}
	return false;
}

static bool outside_hit(const Game *g, int cell, const Box *a)
{
	if (a->l < 0 || a->t < 0 || a->r > ROOM_W || a->b > OUTSIDE_VIEW_H) return true;
	return outside_solid(g, cell, a, true);
}

/* A 32px doorway frame surrounds a 16px passage, even when it overlaps two grid cells. */
/* Runtime door tiles are keyed by the actual opening, including its floor. */
static int door_tile_at(const Game *g, int side, float along, bool lower)
{
	const DunSide *e = &g->edges[side];
	for (int k = 0; k < e->n; k++)
		if ((e->lower[k] != 0) == lower && along >= e->pos[k] - DUN_DOOR_HALF && along < e->pos[k] + DUN_DOOR_HALF)
			return e->tile[k];
	return 1;
}

static bool push_block_at(const Game *g, float x, float y)
{
	const PushSwitch *b = &g->relief.push;
	return !g->outside && b->present && x >= b->x && y >= b->y && x < b->x + 16 && y < b->y + 16;
}

static bool rail_blocks(const RoomRelief *r,float x,float y,bool lower)
{
	const int cx=(int)x/TILE,cy=(int)y/TILE;
	if(cx<0 || cy<0 || cx>=COLS || cy>=ROWS)return false;
	const int q=(x-cx*TILE>=8)+2*(y-cy*TILE>=8);
	const unsigned present=r->rail_floor[0][cy][cx]|r->rail_floor[1][cy][cx];
	return (!present || (r->rail_floor[lower][cy][cx]&(1u<<q))) && ((r->rails[cy][cx]>>(q*2))&3);
}

static bool bridge_tile(int t) { return t >= TILE_BRIDGE_H_TOP && t <= TILE_BRIDGE_H_SEAM; }

static bool on_bridge(const RoomRelief *r, float x, float y)
{
	for (int i = 0; i < r->nbridges; i++) {
		const RtRect *b = &r->bridges[i];
		if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) return true;
	}
	return false;
}

static bool bridge_rail_at(const RoomRelief *r, float x, float y)
{
	for (int i = 0; i < r->nbridges; i++) {
		const RtRect *b = &r->bridges[i];
		if (b->kind == RT_BRIDGE_H) {
			if (x >= b->x && x < b->x + b->w &&
			    ((y >= b->y - 11 && y < b->y - 4) || (y >= b->y + b->h - 1 && y < b->y + b->h + 6))) return true;
		} else if (y >= b->y && y < b->y + b->h &&
		    ((x >= b->x - 5 && x < b->x + 3) || (x >= b->x + b->w + 4 && x < b->x + b->w + 12))) return true;
	}
	return false;
}

static bool floor_at(const RoomRelief *r, float x, float y)
{
	const int u = (int)floorf(x / 8), v = (int)floorf(y / 8);
	return u >= 0 && u < COLS * 2 && v >= 0 && v < ROWS * 2 &&
	    (r->lower[v / 2][u / 2] & (1u << ((v & 1) * 2 + (u & 1))));
}

bool game_floor_at(const Game *g, float x, float y)
{
	if(x<0 || y<0 || x>=ROOM_W || y>=ROOM_H){
		const Game *q=room_query(g,&x,&y);
		if(q)return game_floor_at(q,x,y);
	}
	if (g->outside || g->level <= 0) return false;
	/* The upper floor has priority at a bridge, as in the original spawn check. */
	if (on_bridge(&g->relief, x, y)) return false;
	if (floor_at(&g->relief, x, y)) return true;
	/* Some fixed rooms have a single lower floor and no separate terrain rectangles. */
	const int id = g->dun.map[g->cy][g->cx];
	if (id >= 0 && id < g->dun.nrooms && !g->relief.nstairs) {
		const DunRoom *r = &g->dun.rooms[id];
		bool lower = false;
		for (int i = 0; i < r->ndoors; i++) {
			if (r->doors[i].status == DOOR_DISABLED) continue;
			if (!r->doors[i].lower) return false;
			lower = true;
		}
		return lower;
	}
	return false;
}

static int terrain_at_floor(const Game *g, float x, float y, bool lower)
{
	if(x<0 || y<0 || x>=ROOM_W || y>=ROOM_H){
		const Game *q=room_query(g,&x,&y);
		if(q)return terrain_at_floor(q,x,y,lower);
	}
	const int tx = (int)floorf(x / TILE), ty = (int)floorf(y / TILE);
	if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS) return 1;
	int t = g->tiles[ty][tx];
	if (!g->outside && bridge_tile(t) && (lower || !on_bridge(&g->relief, x, y)))
		t = g->relief.beneath[ty][tx];
	return t;
}

bool game_ground_at(const Game *g, float x, float y, bool lower)
{
	return game_floor_supports(g, x, y, lower) && terrain_at_floor(g, x, y, lower) != TILE_HOLE;
}

static int terrain_at(const Game *g, float x, float y)
{
	return terrain_at_floor(g, x, y, g->p.lower_floor);
}

bool game_water_at(const Game *g, float x, float y, bool lower)
{
 if(x<0 || y<0 || x>=ROOM_W || y>=ROOM_H){const Game *q=room_query(g,&x,&y);if(q)return game_water_at(q,x,y,lower);}
	if (g->outside || terrain_at_floor(g, x, y, lower) != TILE_WATER) return false;
	if (on_bridge(&g->relief, x, y)) return lower;
	return !g->relief.split_floor || floor_at(&g->relief, x, y) == lower;
}

static int link_tile_at(const Game *g, float x, float y)
{
	const int tx = (int)floorf(x / TILE), ty = (int)floorf(y / TILE);
	return tx >= 0 && tx < COLS && ty >= 0 && ty < ROWS ? g->tiles[ty][tx] : 1;
}

/* Bridge terrain is evaluated at Link's feet on the active floor. */
static int link_terrain_at(const Game *g, float x, float y, int tile)
{
	return bridge_tile(tile) ? terrain_at(g, x, y + LINK_ORIGIN_Y) : tile;
}

static unsigned outline_tile(const RoomRelief *r, int x, int y, bool lower)
{
	return x >= 0 && x < WALL_COLS && y >= 0 && y < WALL_ROWS ? r->outline[lower][y][x] : 0;
}

int game_outline_inset(const RoomRelief *r, int side, int pos, bool lower)
{
	for (int a = 0; a < 64; a += WALL_STEP) {
		const int x = side == SIDE_LEFT ? a : side == SIDE_RIGHT ? ROOM_W - 1 - a : pos;
		const int y = side == SIDE_TOP ? a : side == SIDE_BOTTOM ? ROOM_H - 1 - a : pos;
		if (outline_tile(r, x / WALL_STEP, y / WALL_STEP, lower) ||
		    outline_tile(r, (x - (side % 2 ? 0 : 1)) / WALL_STEP, (y - (side % 2 ? 1 : 0)) / WALL_STEP, lower)) return a;
	}
	return 0;
}

bool game_outline_gap(const RoomRelief *r, const DunSide edges[4], float x, float y, bool lower)
{
	for (int side = 0; side < 4; side++) {
		const bool horizontal = side % 2 == 0;
		const float depth = side == SIDE_TOP ? y : side == SIDE_BOTTOM ? ROOM_H - y :
		    side == SIDE_LEFT ? x : ROOM_W - x;
		if (depth > 96 || edges[side].kind != DUN_DOORS) continue;
		const float along = horizontal ? x : y;
		for (int k = 0; k < edges[side].n; k++) {
			const int pos = edges[side].pos[k];
			if ((edges[side].lower[k] != 0) != lower || along < pos - DUN_DOOR_HALF || along >= pos + DUN_DOOR_HALF) continue;
			int inner=game_outline_inset(r, side, pos, lower)+32;
			bool wall=false;
			/* A stepped contour can have a deeper jamb than its first tile.
			   Cut the entire continuous face crossed by this doorway, like
			   WallObj_Cutout, instead of leaving an 8px invisible inner lip. */
			for(int a=0;a<=96;a+=WALL_STEP){
				const int px=side==SIDE_LEFT?a:side==SIDE_RIGHT?ROOM_W-1-a:pos;
				const int py=side==SIDE_TOP?a:side==SIDE_BOTTOM?ROOM_H-1-a:pos;
				const bool face=outline_tile(r,px/WALL_STEP,py/WALL_STEP,lower) ||
				    outline_tile(r,(px-(horizontal?1:0))/WALL_STEP,(py-(horizontal?0:1))/WALL_STEP,lower);
				if(face){wall=true;if(a+WALL_STEP>inner)inner=a+WALL_STEP;}
				else if(wall)break;
			}
			if(depth<=inner)return true;
		}
	}
	return false;
}

/* Stairs cut a 16px passage through either wall layer. */
static bool stair_gap(const RoomRelief *r, float x, float y)
{
	for (int i = 0; i < r->nstairs; i++) {
		const RtRect *q = &r->stairs[i];
		const bool vertical = (q->kind - RT_STAIR_LOW_TOP) % 2 == 0;
		if (vertical ? x >= q->x + 8 && x < q->x + 24 && y >= q->y - 16 && y < q->y + q->h + 8 :
		    y >= q->y + 2 && y < q->y + 24 && x >= q->x - 8 && x < q->x + q->w + 8) return true;
	}
	return false;
}

/* Snapping a source prop to 16px tiles must not occupy the stair flight or
   either landing. Include Link's wall mask, rather than only its centre. */
static bool stair_prop_lane(const RoomRelief *r, int tx, int ty)
{
	for (int i=0;i<r->nstairs;i++) {
		const RtRect *q=&r->stairs[i];
		const bool vertical=(q->kind-RT_STAIR_LOW_TOP)%2==0;
		const int l=vertical?q->x+8:q->x-32, right=vertical?q->x+24:q->x+q->w+32;
		const int top=vertical?q->y-32:q->y+2, bottom=vertical?q->y+q->h+32:q->y+24;
		if(tx*TILE<right && (tx+1)*TILE>l && ty*TILE<bottom && (ty+1)*TILE>top)return true;
	}
	return false;
}

static bool outline_blocked(const Game *g, float x, float y, bool lower)
{
	const RoomRelief *r = &g->relief;
	if (!(lower ? r->exact_lower : r->exact_outline)) return false;
	const int tx = (int)floorf(x / WALL_STEP), ty = (int)floorf(y / WALL_STEP);
	if (tx < 0 || tx >= WALL_COLS || ty < 0 || ty >= WALL_ROWS) return false;
	return (r->outline[lower][ty][tx] || (!lower && r->exterior[ty][tx])) && !game_outline_gap(r, g->edges, x, y, lower) && !stair_gap(r, x, y);
}

static bool altar_rail_at(const RoomRelief *r, float x, float y, bool lower)
{
	const RtRect *a = &r->altar;
	if (!a->w || lower != r->altar_lower || x < a->x || x >= a->x + a->w || y < a->y || y >= a->y + a->h) return false;
	const int rx = (int)(x - a->x), ry = (int)(y - a->y);
	return ry < 8 || rx < 8 || rx >= a->w - 8 ||
	    (ry >= a->h - 16 && ((rx >= 16 && rx < 24) || (rx >= a->w - 24 && rx < a->w - 16))) ||
	    (ry >= a->h - 8 && (rx < 24 || rx >= a->w - 24));
}

static bool prop_floor(const Game *g, int tx, int ty);
static int altar_slot(const Game *g, int x, int y);

bool game_chest_tile(int t)
{
	return t == 7 || t == TILE_ALTAR_CHEST || t == TILE_KEY_CHEST || t == TILE_KEY_CHEST_OPEN ||
	    t == TILE_LARGE_CHEST || t == TILE_LARGE_CHEST_OPEN || t == TILE_CHEST_OPEN ||
	    t == TILE_KINSTONE_CHEST_0 || t == TILE_KINSTONE_CHEST_1;
}

bool game_chest_floor(const Game *g, int x, int y) { return prop_floor(g, x, y); }
static void spawn_pickup_floor(Game *g, float x, float y, int kind, int amount, bool lower);

static bool pezo_here(const Game *g)
{
	RtRect q;
	for (int i=0;i<g->njails;i++) if(prison_rect(g,i,&q)) return true;
	return false;
}

static bool wall_without_push_floor(const Game *g, float x, float y, bool lower)
{
	if (g->outside) {
		const Box point = { .l = x, .t = y, .r = x, .b = y };
		return outside_hit(g, g->room, &point);
	}
	if (!g->tent && g->level == 6) {
		int room = g->dun.map[g->cy][g->cx];
		if (room >= 0) {
			const DunRoom *r = &g->dun.rooms[room];
			for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
				const VillageDoor *d = &VILLAGE_DOORS[i];
				if (r->gx != d->dest_x || r->gy != d->dest_y) continue;
				if (d->template_index == VILLAGE_SODA_MODEL && g->cy == r->gy && x >= VILLAGE_SODA_X && x < VILLAGE_SODA_X + 22 &&
				    y >= VILLAGE_SODA_Y && y < VILLAGE_SODA_Y + 40) return true;
				for (unsigned j = 0; j < VILLAGE_MACHINE_COUNT; j++) {
					const VillageMachine *m = &VILLAGE_MACHINES[j];
					float mx = m->x - (g->cx - r->gx) * 256, my = m->y - (g->cy - r->gy) * 256;
					/* oArcades creates a 24 by 20 wall at x-12, y-28. */
					if (m->template_index == d->template_index && x >= mx - 12 && x < mx + 12 && y >= my - 28 && y < my - 8) return true;
				}
				break;
			}
		}
	}
	if (g->level == 10) for (int i = 0; i < MINE_STORE_COUNT; i++) {
		const RtRect *q = &g->mine_store[i];
		if (q->w && g->mine_store_lower[i] == lower && x >= q->x && x < q->x + q->w && y >= q->y + 8 && y < q->y + q->h - 8) return true;
	}
	for (int i = 0; i < g->nshops; i++) {
		const ShopSite *s = &g->shops[i];
		const RtRect *q = &s->rect;
		const int inset = q->kind == RT_SHOP_GENERAL ? 8 : 0;
		/* A general shop's rug is floor. Only the keeper's upper strip is
		   solid; the customer must be able to reach the goods on the rug. */
		const int bottom = q->kind == RT_SHOP_GENERAL ? (q->h - 8 < 32 ? q->h - 8 : 32) : q->h - 8;
		if (s->lower == lower && q->w && x >= q->x + inset && x < q->x + q->w - inset &&
		    y >= q->y + inset && y < q->y + bottom) return true;
	}
	for (int i = 0; i < g->nfixed_chests; i++) {
		const FixedChest *s = &g->fixed_chests[i];
		const RtRect *q = &s->rect;
		if (s->lower == lower && x >= q->x && x < q->x + q->w && y >= q->y && y < q->y + q->h) return true;
	}
	if (prison_wall(g, x, y, lower)) return true;
	int cx = (int)floorf(x / TILE), cy = (int)floorf(y / TILE);
	if (cx < 0 || cy < 0 || cx >= COLS || cy >= ROWS) return false;
	int t = g->tiles[cy][cx];
	if (outline_blocked(g, x, y, lower) || altar_rail_at(&g->relief, x, y, lower)) return true;
	if (bridge_tile(t) && (lower || !on_bridge(&g->relief, x, y))) t = g->relief.beneath[cy][cx];
	if (!lower && bridge_rail_at(&g->relief, x, y)) return true;
	const int ux=(int)x/WALL_STEP,uy=(int)y/WALL_STEP;
	if(g->relief.solid[lower][uy][ux] && !game_outline_gap(&g->relief,g->edges,x,y,lower))return true;
	if(t==TILE_RAIL)return rail_blocks(&g->relief,x,y,lower) && !game_outline_gap(&g->relief,g->edges,x,y,lower);
	if (g->relief.split_floor && (t == 5 || t == 6 || t == 10 || t == TILE_CRYSTAL ||
	    t == TILE_ROD_CHARGER || (t >= TILE_KINSTONE && t < TILE_KINSTONE + KINSTONE_TYPES) || game_chest_tile(t)) &&
	    prop_floor(g, cx, cy) != lower) return false;
	if (g->level > 0) {
		const int sides[2] = { cy == 0 ? SIDE_TOP : cy == ROWS - 1 ? SIDE_BOTTOM : -1,
		                       cx == 0 ? SIDE_LEFT : cx == COLS - 1 ? SIDE_RIGHT : -1 };
		bool door_edge = false;
		for (int i = 0; i < 2; i++) if (sides[i] >= 0 && g->edges[sides[i]].kind == DUN_DOORS) {
			door_edge = true;
			const int door = door_tile_at(g, sides[i], i ? y : x, lower);
			if (door != 1) return tile_solid(door);
		}
		if (door_edge) return true;
	}
	return tile_solid(t);
}

bool game_wall_floor(const Game *g, float x, float y, bool lower)
{
	if(x<0 || y<0 || x>=ROOM_W || y>=ROOM_H){
		const Game *q=room_query(g,&x,&y);
		if(q)return game_wall_floor(q,x,y,lower);
	}
	const PushSwitch *b = &g->relief.push;
	return (push_block_at(g, x, y) && game_floor_at(g, b->x + 8, b->y + 8) == lower) ||
	    wall_without_push_floor(g, x, y, lower);
}

bool game_wall(const Game *g, float x, float y) { return game_wall_floor(g, x, y, g->p.lower_floor); }

static bool projectile_wall_floor(const Game *g, float x, float y, bool lower)
{
	if(x<0 || y<0 || x>=ROOM_W || y>=ROOM_H){
		const Game *q=room_query(g,&x,&y);
		if(q)return projectile_wall_floor(q,x,y,lower);
	}
	const int tx = (int)floorf(x / TILE), ty = (int)floorf(y / TILE);
	if (!g->outside && tx >= 0 && ty >= 0 && tx < COLS && ty < ROWS &&
	    !outline_blocked(g, x, y, lower) && (lower || !bridge_rail_at(&g->relief, x, y))) {
		for (int i = 0; i < g->nshops; i++) {
			const ShopSite *s = &g->shops[i];
			const RtRect *q = &s->rect;
			if (s->lower == lower && q->w && x >= q->x && x < q->x + q->w && y >= q->y && y < q->y + q->h)
				return false; /* shop walls do not block projectiles */
		}
		const int t = g->tiles[ty][tx];
		if ((t == 7 || t == TILE_KEY_CHEST || t == TILE_ALTAR_CHEST || t == TILE_CHEST_OPEN ||
		    t == TILE_KEY_CHEST_OPEN || t == TILE_KINSTONE_CHEST_0 || t == TILE_KINSTONE_CHEST_1) &&
		    !altar_rail_at(&g->relief, x, y, lower)) return false;
		if (t == TILE_RAIL || (!tile_solid(t) && altar_rail_at(&g->relief, x, y, lower))) return false;
		if ((t == 5 || t == 6 || t == 7 || t == 10 || t == TILE_CRYSTAL || t == TILE_LARGE_CHEST) &&
		    prop_floor(g, tx, ty) != lower) return false;
	}
	return wall_without_push_floor(g, x, y, lower);
}

/* oWaterfall: nearest cascade controls loop volume; silent outside its radius. */
float game_waterfall_gain(const Game *g)
{
	if (g->outside) return 0;
	float best = 0;
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) {
		if (g->tiles[y][x] != TILE_WATERFALL) continue;
		float dx = g->p.x - (x * TILE + 8), dy = g->p.y - (y * TILE + 8);
		float gain = 0.5f - sqrtf(dx * dx + dy * dy) / 460.0f;
		if (gain > best) best = gain;
	}
	return best > 0.6f ? 0.6f : best;
}

/* CheckForWater and Obj_DrawInWater: only marked enemies on water and at
   ground height draw the animated waterline. */
bool game_enemy_in_water(const Game *g, const Enemy *e)
{
	if (g->outside || !e->alive || e->z > 3) return false;
	switch (e->type) {
	case EN_ARMOS: case EN_BEAMOS: case EN_BUZZ: case EN_BLOB: case EN_CRAB:
	case EN_EYEGORE: case EN_HARDHAT: case EN_HINOX: case EN_KEESE: case EN_KODONGO:
	case EN_PIKIT: case EN_POPO: case EN_RAT: case EN_ROPA: case EN_ROPE:
	case EN_SNAP: case EN_TEKTITE: case EN_WIZZROBE: case EN_ZAZAK: case EN_ZOL:
	case EN_ADVANCED: case EN_MACE: break;
	default: return false;
	}
	return game_water_at(g, e->x, e->y, e->lower);
}

int game_max_hp(const Game *g) { return setup_max_hearts(g->opt, (g->challenges & CH_LOW_HEALTH) != 0) * HP_HEART; }

int game_start_hp(const Game *g) { return setup_start_hearts(g->opt, (g->challenges & CH_LOW_HEALTH) != 0) * HP_HEART; }

int game_rupee_cap(const Game *g) { return setup_rupee_cap(g->opt); }

int game_defense_cap(const Game *g) { return setup_defense_cap(g->opt); }

/* AttackOrDefenseTooHigh: from `points` of defense on, a depth holds the next piece back (Level.Index 6 holds nothing back). */
static bool defense_too_high(int level, int points)
{
	if (level == 6) return false;
	return (points >= 3 && level <= 3) || (points >= 4 && level <= 5) || (points >= 5 && level <= 7) || (points >= 6 && level <= 9);
}

/* Receiving equipment checks owned gear. Reward selection also checks outstanding gear. */
bool game_equipment_blocked(const Game *g, int what)
{
	const Player *p = &g->p;
	const int attack = p->sword + 1 + (p->glove > 1 ? p->glove - 1 : 0);
	const int defense = p->tunic + p->shield + (p->glove > 0 ? 1 : 0);
	switch (what) {
	case GOT_SWORD: return g->swordless || p->sword >= MAX_SWORD || defense_too_high(g->level, attack);
	case GOT_SHIELD: return p->shield >= MAX_SHIELD || defense_too_high(g->level, defense);
	case GOT_TUNIC: return p->tunic >= MAX_TUNIC || defense_too_high(g->level, defense);
	case GOT_GLOVE: return p->glove >= MAX_GLOVE || defense_too_high(g->level, p->glove == 0 ? defense : attack);
	default: return false;
	}
}
bool game_tunic_blocked(const Game *g) { return game_equipment_blocked(g, GOT_TUNIC); }

bool game_cursed(const Game *g, int effect) { return curse_check(&g->curse, effect); }
bool game_pendant_active(const Game *g, int pendant)
{
	return pendant >= 0 && pendant < PENDANT_TYPES && (g->p.pendants & (1u << pendant)) && !game_cursed(g, CE_PENDANT);
}

bool game_pendant_secret(const Game *g)
{
	if (!game_pendant_active(g, PEND_SECRETS) || g->level <= 0 || g->tent || g->outside) return false;
	for (int side = 0; side < 4; side++) if (dungeon_secret_door(&g->dun, g->cx, g->cy, side, NULL)) return true;
	return false;
}

bool game_no_map(const Game *g) { return (g->challenges & CH_NO_MAP) || g->opt[GO_NO_MAP] || game_cursed(g, CE_MAP); }

bool game_can_open_menu(const Game *g)
{
	const Player *p = &g->p;
	if (g->death_tick || g->dlg.active || g->shop_pending || g->chest.tick || g->trans.active || g->stair_dir || g->final_gate_tick || g->win_timer || g->auto_t > 0 || g->intro > 0 || g->won || g->tent_ask || g->gem_trade_active || g->soda_offer || g->kinstone_offer || g->kinstone_timer || g->quest_offer || g->quest_phase || g->fall_timer > 0 || g->medallion_tick || g->powder_tick) return false;
	if (g->boss.alive && g->boss.kind == BOSS_AGHANIM) return false;
	return p->state == PS_FREE && p->bounce <= 0 && p->shock <= 0 && p->swing <= 0;
}

/* Challenges[2] or Curse_Check(12): enemies hit 1.5 times harder and sit one energy index higher. */
bool game_tough(const Game *g) { return (g->challenges & CH_TOUGH) || game_cursed(g, CE_TOUGH); }

int game_energy_index(const Game *g, int index)
{
	return index >= 13 || !game_tough(g) ? index : index + 1;
}


int game_potion_count(const Player *p)
{
	return p->potions + p->potion_extra[0] + p->potion_extra[1] + p->potion_extra[2];
}
#include "inventory_cells.inc"

int game_enemy_weight(int level, int type)
{
	return level >= 1 && level <= 12 && type >= 0 && type < EN_COUNT ? ENEMY_WEIGHT[type][level] : 0;
}

float game_enemy_pack(int level, int type)
{
	if (type == EN_RAT && level == 5) return 1.0f;
	return (float)game_enemy_def(type)->pack;
}

int game_next_level(int level)
{
	int next = level % DUN_LEVELS + 1;
	return next;
}

bool game_cell_seen(const Game *g, int cx, int cy)
{
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID) return false;
	int bit = cy * DUN_GRID + cx;
	return (g->seen[bit / 32] >> (bit % 32)) & 1;
}

bool game_locks_left(const Game *g)
{
	if (g->level < 1) return false;
	for(int i=0;i<g->njails;i++)if(g->jails[i].type==2 && !g->jails[i].opened)return true;
	for (int cy = 0; cy < DUN_GRID; cy++)
		for (int cx = 0; cx < DUN_GRID; cx++) {
			if (g->dun.map[cy][cx] < 0) continue;
			DunSide sides[4];
			dungeon_openings(&g->dun, cx, cy, sides);
			for (int s = 0; s < 4; s++) {
				if (sides[s].kind != DUN_DOORS) continue;
				for (int k = 0; k < sides[s].n; k++)
					if (sides[s].status[k] == DOOR_LOCKED && !(g->unlocked_doors[cy * DUN_GRID + cx][s] & (1u << sides[s].id[k]))) return true;
			}
		}
	return false;
}

static void reset_level_state(Game *g)
{
	memset(g->prisoner_lines, 0, sizeof g->prisoner_lines);
	memset(g->enemy_roster, 0, sizeof g->enemy_roster);
	memset(g->opened, 0, sizeof g->opened);
	memset(g->unlocked_doors, 0, sizeof g->unlocked_doors);
	memset(g->looted, 0, sizeof g->looted);
	memset(g->sold, 0, sizeof g->sold);
	memset(g->fixed_chest_open, 0, sizeof g->fixed_chest_open);
	memset(g->key_chest_open, 0, sizeof g->key_chest_open);
	memset(g->ground_rewards, 0, sizeof g->ground_rewards);
	memset(g->stock, 0, sizeof g->stock);
	memset(g->altar_looted, 0, sizeof g->altar_looted);
	memset(g->secret_room_taken, 0, sizeof g->secret_room_taken);
	memset(g->kinstone_taken, 0, sizeof g->kinstone_taken);
	memset(g->guru_cleared, 0, sizeof g->guru_cleared);
	memset(g->chicken_eggs, 0, sizeof g->chicken_eggs);
	memset(g->torch_on, 0, sizeof g->torch_on);
	g->has_map = g->has_compass = g->boss_dead = g->container_taken = g->won = false;
	g->crystal_blue = false; g->crystal_cooldown = 0;
	g->fairy_timer = 0;
	g->win_timer = g->final_gate_tick = 0;
	g->trans.active = false;
	g->auto_t = 0; g->village_machine = 0;
	g->boss = (Boss){ 0 };
}

static void unstick(Game *g);
static bool fall_spot_safe(const Game *g, float x, float y);

static bool in_boss_arena(const Game *g)
{
	return g->level > 0 && g->dun.boss_room >= 0 && g->dun.map[g->cy][g->cx] == g->dun.boss_room;
}

static void mark_seen(Game *g)
{
	int bit = g->cy * DUN_GRID + g->cx;
	g->seen[bit / 32] |= 1u << (bit % 32);
}


static bool tile_free(const Game *g, int x, int y)
{
	int v = x >= 0 && y >= 0 && x < COLS && y < ROWS ? g->tiles[y][x] : 1;
	if (outline_blocked(g, x * TILE + TILE / 2, y * TILE + TILE / 2, false)) return false;
	return (v != 1 && v != 4 && v < 6) || v == TILE_WARP_LANDING || v == TILE_WATER || v == TILE_SPIKES || v == TILE_SWITCH || v == TILE_CARPET || v == TILE_RED_DOWN || v == TILE_BLUE_DOWN || (v >= TILE_MOVE_LEFT && v <= TILE_WATERFALL) || (v >= TILE_BRIDGE_H_TOP && v <= TILE_BRIDGE_H_SEAM); /* pots can be broken; holes do not connect paths */
}

/* True when every free tile next to an opening (and the centre) can reach the others. */
static bool openings_connected(const Game *g, const int (*pts)[2], int n)
{
	if (n < 2) return true;
	uint8_t seen[ROWS][COLS] = { { 0 } };
	int qx[ROWS * COLS], qy[ROWS * COLS], head = 0, tail = 0;
	if (!tile_free(g, pts[0][0], pts[0][1])) return false;
	seen[pts[0][1]][pts[0][0]] = 1;
	qx[tail] = pts[0][0]; qy[tail++] = pts[0][1];
	while (head < tail) {
		int x = qx[head], y = qy[head++];
		for (int d = 0; d < 4; d++) {
			int nx = x + DX[d], ny = y + DY[d];
			if (!tile_free(g, nx, ny) || seen[ny][nx]) continue;
			seen[ny][nx] = 1;
			qx[tail] = nx; qy[tail++] = ny;
		}
	}
	for (int i = 1; i < n; i++)
		if (!seen[pts[i][1]][pts[i][0]]) return false;
	return true;
}

/* Find a path that cuts the fewest removable cells, keeping doors, chests,
   seams and the rest of the room intact. Used only if the model disconnects
   a required destination after projection to the 3DS grid. */
static bool clearable(int tile)
{
	return tile == 1 || tile == TILE_RAIL || tile == 4 || (tile >= 6 && tile <= 11 && tile != 7) ||
	    tile == TILE_HOLE || tile == TILE_MONUMENT ||
	    (tile >= TILE_VILLAGE_HOUSE && tile <= TILE_FURNITURE_LAST);
}

static void connect_openings(Game *g, const int (*pts)[2], int n)
{
	const int cells = ROWS * COLS;
	const int root = pts[0][1] * COLS + pts[0][0];
	for (int i = 1; i < n; i++) {
		if (openings_connected(g, pts, i + 1)) continue;
		uint16_t cost[ROWS * COLS], previous[ROWS * COLS];
		bool closed[ROWS * COLS] = {0};
		for (int k = 0; k < cells; k++) cost[k] = previous[k] = UINT16_MAX;
		const int dest = pts[i][1] * COLS + pts[i][0];
		cost[root] = 0;
		for (;;) {
			int next = -1;
			for (int k = 0; k < cells; k++)
				if (!closed[k] && cost[k] != UINT16_MAX && (next < 0 || cost[k] < cost[next])) next = k;
			if (next < 0 || next == dest) break;
			closed[next] = true;
			const int x = next % COLS, y = next / COLS;
			for (int d = 0; d < 4; d++) {
				const int nx = x + DX[d], ny = y + DY[d];
				if (nx < 1 || ny < 1 || nx >= COLS - 1 || ny >= ROWS - 1) continue;
				const bool pass = tile_free(g, nx, ny);
				if (!pass && !clearable(g->tiles[ny][nx])) continue;
				const int k = ny * COLS + nx;
				const int distance = cost[next] + (pass ? 1 : cells + 1);
				if (distance < cost[k]) { cost[k] = distance; previous[k] = next; }
			}
		}
		if (cost[dest] == UINT16_MAX) continue;
		for (int k = dest; k != root && previous[k] != UINT16_MAX; k = previous[k]) {
			const int x = k % COLS, y = k / COLS;
			if (!tile_free(g, x, y) && clearable(g->tiles[y][x])) g->tiles[y][x] = 0;
		}
		if (!tile_free(g, pts[0][0], pts[0][1]) && clearable(g->tiles[pts[0][1]][pts[0][0]]))
			g->tiles[pts[0][1]][pts[0][0]] = 0;
	}
}

static void clear_around(Game *g, int x, int y, int r)
{
	for (int j = y - r; j <= y + r; j++)
		for (int i = x - r; i <= x + r; i++)
			if (i > 0 && j > 0 && i < COLS - 1 && j < ROWS - 1 && ((g->tiles[j][i] == 1 || g->tiles[j][i] == TILE_RAIL) || (g->tiles[j][i] >= 4 && g->tiles[j][i] <= 11 && g->tiles[j][i] != 7) || g->tiles[j][i] == TILE_MONUMENT || (g->tiles[j][i] >= TILE_VILLAGE_HOUSE && g->tiles[j][i] <= TILE_FURNITURE_LAST))) g->tiles[j][i] = 0;
}

static void read_wall_art(RoomRelief *out, const RoomShapes *shapes)
{
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < shapes->nblocks; i++) {
			const RtRect *q = &shapes->blocks[i];
			if (q->kind < RT_WALL_UP_FIRST || q->kind > RT_WALL_LAST) continue;
			const int lower = q->kind >= RT_WALL_LOW_FIRST;
			const int kind = q->kind - (lower ? RT_WALL_LOW_FIRST : RT_WALL_UP_FIRST);
			if ((kind < 8) != (pass == 1)) continue; /* corners replace overlapping strips */
			for (int y = q->y, sy = 0; y < q->y + q->h; y += WALL_STEP, sy++) {
				if (y < 0 || y >= ROOM_H) continue;
				for (int x = q->x, sx = 0; x < q->x + q->w; x += WALL_STEP, sx++) {
					if (x < 0 || x >= ROOM_W) continue;
					int part;
					if (kind < 8) {
						if (sx >= 3 || sy >= 3) continue;
						part = 24 + 9 * kind + sy * 3 + sx;
					} else {
						const bool horizontal = kind % 2 == 0;
						const int strip = horizontal ? sy : sx;
						if (strip >= 3) continue;
						const int parity = (horizontal ? x : y) / WALL_STEP & 1;
						part = (kind - 8) * 6 + parity * 3 + strip;
					}
					out->outline[lower][y / WALL_STEP][x / WALL_STEP] = (uint8_t)(part + 1);
				}
			}
		}
	}
}

/* A single-screen outline encloses a room. What is visible outside it is
   empty, and cannot be used to walk around the real wall. */
static void mark_wall_exterior(RoomRelief *r)
{
	uint16_t queue[WALL_COLS * WALL_ROWS];
	int head = 0, tail = 0;
	for (int y = 0; y < WALL_ROWS; y++) for (int x = 0; x < WALL_COLS; x++) {
		if (x != 0 && x != WALL_COLS - 1 && y != 0 && y != WALL_ROWS - 1) continue;
		if (r->outline[0][y][x]) continue;
		r->exterior[y][x] = 1; queue[tail++] = (uint16_t)(y * WALL_COLS + x);
	}
	while (head < tail) {
		const int q = queue[head++], x = q % WALL_COLS, y = q / WALL_COLS;
		for (int d = 0; d < 4; d++) {
			const int nx = x + DX[d], ny = y + DY[d];
			if (nx < 0 || nx >= WALL_COLS || ny < 0 || ny >= WALL_ROWS || r->exterior[ny][nx] || r->outline[0][ny][nx]) continue;
			r->exterior[ny][nx] = 1; queue[tail++] = (uint16_t)(ny * WALL_COLS + nx);
		}
	}
}

/* Verify at the source tile resolution using the same 16px clearance as Link.
   Pots are breakable. A door is tested as if its lock or shutter were open. */
static bool outline_step(const Game *g, int x, int y, bool lower)
{
	if (x < 1 || y < 1 || x >= WALL_COLS || y >= WALL_ROWS) return false;
	for (int dy = -1; dy < 1; dy++) for (int dx = -1; dx < 1; dx++) {
		const int px = (x + dx) * WALL_STEP + WALL_STEP / 2, py = (y + dy) * WALL_STEP + WALL_STEP / 2;
		if (outline_blocked(g, px, py, lower) ||
		    (g->relief.solid[lower][py/WALL_STEP][px/WALL_STEP] && !game_outline_gap(&g->relief,g->edges,px,py,lower)) ||
		    altar_rail_at(&g->relief, px, py, lower)) return false;
		int t = g->tiles[py / TILE][px / TILE];
		if(t==TILE_RAIL && !rail_blocks(&g->relief,px,py,lower))t=0;
		if (bridge_tile(t) && (lower || !on_bridge(&g->relief, px, py))) t = g->relief.beneath[py / TILE][px / TILE];
		if (t == TILE_HOLE || (!lower && bridge_rail_at(&g->relief, px, py))) return false;
		if (t != 5 && tile_solid(t) && !game_outline_gap(&g->relief, g->edges, px, py, lower)) return false;
	}
	return true;
}

static bool outline_connects(const Game *g, bool lower, bool mixed, int extra_x, int extra_y)
{
	uint8_t seen[WALL_ROWS][WALL_COLS] = {{0}};
	uint16_t queue[WALL_COLS * WALL_ROWS];
	int head = 0, tail = 0;
	int points[4 * DUN_SIDE_DOORS + MAX_INTERIOR_STAIRS + VILLAGE_MACHINE_COUNT + 3][2], count = 0;
	for (int side = 0; side < 4; side++) {
		const DunSide *e = &g->edges[side];
		const bool seam = e->kind == DUN_OPEN;
		if (seam) continue;
		for (int k = 0; k < e->n; k++) {
			if ((e->lower[k] != 0) != lower) continue;
			const int p = (e->pos[k] + WALL_STEP / 2) / WALL_STEP;
			points[count][0] = side == SIDE_LEFT ? 1 : side == SIDE_RIGHT ? WALL_COLS - 1 : p;
			points[count++][1] = side == SIDE_TOP ? 1 : side == SIDE_BOTTOM ? WALL_ROWS - 1 : p;
		}
	}
	for (int i = 0; i < g->relief.nstairs; i++) {
		const RtRect *q = &g->relief.stairs[i];
		const bool vertical = (q->kind - RT_STAIR_LOW_TOP) % 2 == 0;
		const bool low_at_start = q->kind == RT_STAIR_LOW_TOP || q->kind == RT_STAIR_LOW_LEFT;
		const bool start = lower == low_at_start;
		points[count][0] = (q->x + (vertical ? 16 : start ? 0 : q->w)) / WALL_STEP;
		points[count++][1] = (q->y + (!vertical ? 16 : start ? 0 : q->h)) / WALL_STEP;
	}
	/* Door teleports and arcade cabinets have no dungeon edge of their own. */
	if (g->level == 6 && !lower) {
		const int id = g->dun.map[g->cy][g->cx];
		const DunRoom *r = &g->dun.rooms[id];
		for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
			const VillageDoor *d = &VILLAGE_DOORS[i];
			if (r->gx != d->dest_x || r->gy != d->dest_y) continue;
			if (g->cy == r->gy + r->gh - 1) {
				points[count][0] = 128 / WALL_STEP;
				points[count++][1] = (175 + LINK_ORIGIN_Y) / WALL_STEP;
			}
			for (unsigned j = 0; j < VILLAGE_MACHINE_COUNT; j++) {
				const VillageMachine *m = &VILLAGE_MACHINES[j];
				const int x = m->x - (g->cx - r->gx) * DUN_CELL, y = m->y + 8 - (g->cy - r->gy) * DUN_CELL;
				if (m->template_index != d->template_index || x < 8 || x >= ROOM_W || y < 8 || y >= ROOM_H) continue;
				points[count][0] = (x + WALL_STEP / 2) / WALL_STEP;
				points[count++][1] = (y + LINK_ORIGIN_Y + WALL_STEP / 2) / WALL_STEP;
			}
			break;
		}
	}
	if (g->tent) {
		points[count][0] = (TENT_X * TILE - 16) / WALL_STEP;
		points[count++][1] = (TENT_Y * TILE + TILE) / WALL_STEP;
	} else if (!mixed || !count) {
		points[count][0] = WALL_COLS / 2;
		points[count++][1] = WALL_ROWS / 2;
	}
	if (extra_x >= 0) {
		points[count][0] = extra_x;
		points[count++][1] = extra_y;
	}
	const int sx = points[0][0], sy = points[0][1];
	if (!outline_step(g, sx, sy, lower)) return false;
	seen[sy][sx] = 1; queue[tail++] = (uint16_t)(sy * WALL_COLS + sx);
	while (head < tail) {
		const int q = queue[head++], x = q % WALL_COLS, y = q / WALL_COLS;
		for (int d = 0; d < 4; d++) {
			const int nx = x + DX[d], ny = y + DY[d];
			if (nx < 1 || ny < 1 || nx >= WALL_COLS || ny >= WALL_ROWS || seen[ny][nx] || !outline_step(g, nx, ny, lower)) continue;
			seen[ny][nx] = 1; queue[tail++] = (uint16_t)(ny * WALL_COLS + nx);
		}
	}
	for (int i = 0; i < count; i++) {
		const int x = points[i][0], y = points[i][1];
		if (x < 1 || y < 1 || x >= WALL_COLS || y >= WALL_ROWS || !seen[y][x]) return false;
	}
	for (int side = 0; side < 4; side++) {
		if (g->edges[side].kind != DUN_OPEN) continue;
		const int span = side % 2 ? WALL_ROWS : WALL_COLS;
		bool crossing = false;
		for (int p = 1; p < span; p++) {
			const int x = side == SIDE_LEFT ? 1 : side == SIDE_RIGHT ? WALL_COLS - 1 : p;
			const int y = side == SIDE_TOP ? 1 : side == SIDE_BOTTOM ? WALL_ROWS - 1 : p;
			if (seen[y][x]) { crossing = true; break; }
		}
		if (!crossing) return false;
	}
	return true;
}

/* Door validation uses Link's real 16 px box, including the six-pixel
   difference between its centre and his feet at a side door. An 8 px
   centre-only grid cannot represent both axes of an original passage. */
enum { TRACE_STEP = 4, TRACE_W = ROOM_W / TRACE_STEP + 1, TRACE_H = ROOM_H / TRACE_STEP };

static bool outline_walk(const Game *g, int x, int feet, bool lower)
{
	if (!game_floor_supports(g, x, feet, lower)) return false;
	const int l = x + MASK_LINK_WALL.l, r = x + MASK_LINK_WALL.r;
	const int t = feet + MASK_LINK_WALL.t, b = feet + MASK_LINK_WALL.b;
	for (int dy = 0; dy <= 16; dy += 4) for (int dx = 0; dx <= 16; dx += 4) {
		const int px = l + dx > r ? r : l + dx, py = t + dy > b ? b : t + dy;
		if (px < 0 || py < 0 || px >= ROOM_W || py >= ROOM_H) continue;
		const bool gap = game_outline_gap(&g->relief, g->edges, px, py, lower);
		if (outline_blocked(g, px, py, lower) || (g->relief.solid[lower][py/WALL_STEP][px/WALL_STEP] && !gap)) return false;
		int tile = g->tiles[py / TILE][px / TILE];
		if(tile==TILE_RAIL && !rail_blocks(&g->relief,px,py,lower))tile=0;
		if (bridge_tile(tile) && (lower || !on_bridge(&g->relief, px, py)))
			tile = g->relief.beneath[py / TILE][px / TILE];
		if (tile == TILE_HOLE || (!lower && bridge_rail_at(&g->relief, px, py))) return false;
		if (tile_solid(tile) && tile != 5 && !gap &&
		    !(g->relief.split_floor && (tile == 6 || tile == 10 || tile == TILE_ROD_CHARGER ||
		        tile == TILE_CRYSTAL || game_chest_tile(tile)) && prop_floor(g, px / TILE, py / TILE) != lower)) return false;
	}
	return true;
}

static bool trace_outline(const Game *g, bool lower, int goal_x, int goal_feet)
{
	memory_probe_stack();
	/* Prefer exact entrances over an arbitrary centre on the wrong floor.
	   Include the stair landing for this floor as a separate destination. */
	int points[4 * DUN_SIDE_DOORS + MAX_INTERIOR_STAIRS + 1][2], n = 0;
	for (int side = 0; side < 4; side++) for (int k = 0; k < g->edges[side].n; k++) {
		const DunSide *e = &g->edges[side];
		if ((e->lower[k] != 0) != lower) continue;
		int along = e->pos[k];
		int x = side == SIDE_LEFT ? 4 : side == SIDE_RIGHT ? ROOM_W - 4 : along;
		int y = side == SIDE_TOP ? 6 : side == SIDE_BOTTOM ? ROOM_H - 2 : along + 6;
		points[n][0] = x / TRACE_STEP;
		points[n++][1] = (y - 2) / TRACE_STEP;
	}
	for (int i = 0; i < g->relief.nstairs; i++) {
		const RtRect *q = &g->relief.stairs[i];
		const bool vertical = (q->kind - RT_STAIR_LOW_TOP) % 2 == 0;
		const bool first = lower == (q->kind == RT_STAIR_LOW_TOP || q->kind == RT_STAIR_LOW_LEFT);
		int x = q->x + (vertical ? 16 : first ? 0 : q->w);
		int y = q->y + (!vertical ? 16 : first ? 0 : q->h);
		if (x <= 0 || x >= ROOM_W || y <= 0 || y >= ROOM_H) continue;
		points[n][0] = x / TRACE_STEP;
		points[n++][1] = y / TRACE_STEP;
	}
	/* Keep the interaction approach as a destination, not as a seed:
	   there must be a route from the doorway or the stair landing. */
	if (goal_x >= 0) {
		const int x = goal_x / TRACE_STEP, y = (goal_feet - 2) / TRACE_STEP;
		if (x <= 0 || x >= TRACE_W - 1 || goal_feet < 2 || y >= TRACE_H) return false;
		points[n][0] = x;
		points[n++][1] = y;
	}
	/* Shared bounded workspace: these synchronous searches never nest.
	   A stack copy used 12 KiB inside build_cell's own geometry frame. */
	static uint8_t seen[TRACE_H][TRACE_W];
	static uint16_t queue[TRACE_H * TRACE_W];
	memset(seen,0,sizeof seen);
	int head = 0, tail = 0;
	int x0 = n ? points[0][0] : ROOM_W / 2 / TRACE_STEP;
	int y0 = n ? points[0][1] : ROOM_H / 2 / TRACE_STEP;
	if (!outline_walk(g, x0 * TRACE_STEP, y0 * TRACE_STEP + 2, lower)) return false;
	seen[y0][x0] = 1; queue[tail++] = (uint16_t)(y0 * TRACE_W + x0);
	bool has_interior = false;
	while (head < tail) {
		int at = queue[head++], x = at % TRACE_W, y = at / TRACE_W;
		if (x * TRACE_STEP >= 44 && x * TRACE_STEP < ROOM_W - 44 &&
		    y * TRACE_STEP >= 48 && y * TRACE_STEP < ROOM_H - 44)
			has_interior = true;
		for (int d = 0; d < 4; d++) {
			int nx = x + DX[d], ny = y + DY[d];
			if (nx < 1 || nx >= TRACE_W - 1 || ny < 0 || ny >= TRACE_H || seen[ny][nx]) continue;
			if (outline_walk(g, nx * TRACE_STEP, ny * TRACE_STEP + 2, lower)) {
				seen[ny][nx] = 1; queue[tail++] = (uint16_t)(ny * TRACE_W + nx);
			} else seen[ny][nx] = 2;
		}
	}
	if (g->level == 1 && !has_interior) return false;
	for (int i = 0; i < n; i++)
		if (seen[points[i][1]][points[i][0]] != 1) return false;
	for (int side = 0; side < 4; side++) if (g->edges[side].kind == DUN_OPEN) {
		const bool lateral = side == SIDE_LEFT || side == SIDE_RIGHT;
		const int span = lateral ? TRACE_H : TRACE_W;
		bool has_floor = false, reached = false;
		for (int k = 2; k < span - 2; k++) {
			const int x = side == SIDE_LEFT ? 1 : side == SIDE_RIGHT ? TRACE_W - 2 : k;
			const int y = side == SIDE_TOP ? 1 : side == SIDE_BOTTOM ? TRACE_H - 2 : k;
			const int px = x * TRACE_STEP, py = y * TRACE_STEP + 2;
			const bool support = on_bridge(&g->relief, px, py) || !g->relief.split_floor ||
			    floor_at(&g->relief, px, py) == lower;
			if (support && !outline_blocked(g, px, py, lower)) has_floor = true;
			if (support && seen[y][x] == 1) reached = true;
		}
		if (has_floor && !reached) return false;
	}
	return true;
}

static void use_source_outline(Game *g, const RoomShapes *shapes, const DunRoom *room)
{
	if (!room || (g->level == 6 && g->dun.map[g->cy][g->cx] < 6)) return;
	const bool fixed = g->tent || g->level == 6 || g->level == 10 || g->level == 13 || in_boss_arena(g);
	bool upper = false, lower = false, upper_door = false, lower_door = false;
	for (int side = 0; side < 4; side++) {
		for (int k = 0; k < g->edges[side].n; k++) {
			if (g->edges[side].lower[k]) lower_door = true; else upper_door = true;
		}
		bool secret_lower;
		if (dungeon_secret_door_info(&g->dun, g->cx, g->cy, side, NULL, &secret_lower)) {
			if (secret_lower) lower_door = true; else upper_door = true;
		}
	}
	if (!upper_door && !lower_door) for (int i = 0; i < room->ndoors; i++) {
		if (room->doors[i].status == DOOR_DISABLED) continue;
		if (room->doors[i].lower) lower_door = true; else upper_door = true;
	}
	for (int i = 0; i < shapes->nblocks; i++) {
		const int t = shapes->blocks[i].kind;
		lower |= t >= RT_WALL_LOW_FIRST && t <= RT_WALL_LAST;
		upper |= t >= RT_WALL_UP_FIRST && t < RT_WALL_LOW_FIRST;
	}
	if (!upper && !lower) return;
	const bool mixed = (upper_door && lower_door) || g->relief.split_floor;
	read_wall_art(&g->relief, shapes);
	if (!lower && room->gw == 1 && room->gh == 1) {
		mark_wall_exterior(&g->relief);
		if (g->relief.exterior[WALL_ROWS / 2][WALL_COLS / 2]) memset(g->relief.exterior, 0, sizeof g->relief.exterior);
	}
	g->relief.exact_outline = upper && (!lower_door || mixed);
	g->relief.exact_lower = lower && (lower_door || mixed);
	/* Validate secret exits as well, without showing or opening them. */
	DunSide edges[4];
	memcpy(edges, g->edges, sizeof edges);
	for (int s = 0; s < 4; s++) if (g->secret_edge[s] >= 0 && g->edges[s].n < DUN_SIDE_DOORS) {
		DunSide *e = &g->edges[s];
		bool lower_door = false;
		dungeon_secret_door_info(&g->dun, g->cx, g->cy, s, NULL, &lower_door);
		e->kind = DUN_DOORS; e->pos[e->n] = g->secret_edge[s]; e->lower[e->n] = lower_door;
		e->n++;
	}
	const bool strict_routes = g->level == 1 || (!fixed && mixed);
	/* Keep the dedicated village and tent route checks: those also
	   cover teleport doors, cabinets and the save interaction point. */
	const bool trace_routes = strict_routes || (!g->tent && g->level != 6 &&
	    room->gw == 1 && room->gh == 1);
	const bool valid_upper = !g->relief.exact_outline || outline_connects(g, false, mixed, -1, -1) ||
	    (trace_routes && trace_outline(g, false, -1, -1));
	const bool valid_lower = !g->relief.exact_lower || outline_connects(g, true, mixed, -1, -1) ||
	    (trace_routes && trace_outline(g, true, -1, -1));
	g->relief.exact_outline &= valid_upper && (strict_routes || fixed || valid_lower);
	g->relief.exact_lower &= valid_lower && (strict_routes || fixed || valid_upper);
	memcpy(g->edges, edges, sizeof edges);
	if (!g->relief.exact_outline || lower) return;
	/* Source geometry takes precedence over scenery which was snapped to 16px cells. */
	for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) {
		int t = g->tiles[y][x];
		if (t == 0 || t == 3 || t == TILE_WARP_LANDING) continue;
		if (outline_blocked(g, x * TILE + 8, y * TILE + 8, false)) g->tiles[y][x] = 0;
	}
}

static void read_relief(RoomRelief *out, const RoomShapes *shapes)
{
	*out = (RoomRelief){0};
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i];
		if ((q->kind == RT_BRIDGE_H || q->kind == RT_BRIDGE_V) && out->nbridges < MAX_BRIDGES) {
			out->bridges[out->nbridges++] = *q;
		} else if (q->kind == RT_PUSH_SWITCH && q->w == 16 && q->h == 16) {
			out->push = (PushSwitch){ .x = q->x, .y = q->y, .present = true };
		} else if (q->kind == RT_LOWER_FLOOR) {
			for (int y = q->y / 8; y < (q->y + q->h) / 8; y++)
				for (int x = q->x / 8; x < (q->x + q->w) / 8; x++)
					out->lower[y / 2][x / 2] |= 1u << ((y & 1) * 2 + (x & 1));
		} else if (q->kind == RT_COLLISION_UP || q->kind == RT_COLLISION_LOW || q->kind == RT_COLLISION_BOTH) {
			out->has_solids = true;
			for(int f=0;f<2;f++)if(q->kind==RT_COLLISION_BOTH || f==(q->kind==RT_COLLISION_LOW))
				for(int y=q->y/8;y<(q->y+q->h)/8;y++)for(int x=q->x/8;x<(q->x+q->w)/8;x++)out->solid[f][y][x]=1;
		} else if (q->kind == RT_RAIL || (q->kind>=RT_RAIL_UP && q->kind<=RT_RAIL_BOTH)) {
			out->has_rails = true;
			for (int y = q->y / 8; y < (q->y + q->h) / 8; y++)
				for (int x = q->x / 8; x < (q->x + q->w) / 8; x++) {
					const bool horizontal = q->w > q->h;
					const int pos = (horizontal ? x - q->x / 8 : y - q->y / 8);
					const int length = (horizontal ? q->w : q->h) / 8;
					const int kind = pos == 0 || pos == length - 1 ? 1 : horizontal ? 2 : 3;
					const int shift = 2 * ((y & 1) * 2 + (x & 1));
					if(q->kind>=RT_RAIL_UP)for(int f=0;f<2;f++)if(q->kind==RT_RAIL_BOTH || f==(q->kind==RT_RAIL_LOW))
						out->rail_floor[f][y/2][x/2]|=1u<<((y&1)*2+(x&1));
					uint8_t *m = &out->rails[y / 2][x / 2];
					const int existing = (*m >> shift) & 3;
					*m = (*m & ~(3u << shift)) | ((existing && existing != kind ? 1u : (unsigned)kind) << shift);
				}
		} else if (q->kind >= RT_STAIR_LOW_TOP && q->kind <= RT_STAIR_LOW_LEFT && out->nstairs < MAX_INTERIOR_STAIRS) {
			out->stairs[out->nstairs++] = *q;
		}
	}
}

static bool plan_geometry(const Game *g, const DunRoom *r, int cls, uint32_t seed,
    int section, uint32_t doors, bool boss_adjacent, RtDeck *deck, RtChoice *choice)
{
	/* Class 3 contains distinct horizontal and vertical source families.
	   Matching only the transformed dimensions loses that distinction.
	   Castle Prison's obstacle selector permits only subclass 0 (pit). */
	const int subclass = cls == 3 ? (r->gw == 1 ? (r->gh == 1 ? 0 : 1) : 2) :
	    cls == 6 && g->level == 3 ? 0 : -1;
	return roomtpl_plan_restricted(cls,r->gw,r->gh,seed,section,doors,subclass,boss_adjacent,deck,choice);
}

static void plan_room_model(const Game *g, int room, RtDeck *deck, RtChoice *choice)
{
	const DunRoom *r = &g->dun.rooms[room];
	uint32_t s = g->seed ^ (uint32_t)(g->level * 977 + room * 131);
	bool upper = false, lower = false, warp_dest = false;
	const bool boss_adjacent = room == g->dun.boss_adjacent;
	for (int i = 0; i < r->ndoors; i++) {
		const DunDoor *d = &r->doors[i];
		if (d->lower) lower = true; else upper = true;
	}
	for (int i = 0; i < g->dun.nrooms; i++) if (g->dun.rooms[i].warp == room) warp_dest = true;
	const int normal_class = g->level == 6 ? 4 : g->level == 10 ? 5 :
	    r->special == 8 || r->special == 9 ? 3 : lower ? (upper ? 2 : 1) : 0;
	int cls = normal_class;
	/* The original picks an obstacle model only for an eligible upper-only room. */
	if (cls == 0 && r->section == 0 && room != g->dun.entrance && !boss_adjacent && !warp_dest &&
	    r->gw == 1 && r->gh == 1 && s % 100u < (unsigned)(15 + g->level * 100 / 38)) cls = 6;
	/* The six central village rooms use the numbered original templates in fixed order. */
	static const int village_centre[6] = { 3, 5, 4, 0, 1, 2 };
	int village_index = -1;
	if (g->level == 6) {
		if (room >= 0 && room < 6) village_index = village_centre[room];
		else if (r->gx == 0 && r->gy == 0) village_index = 24;
		else if (r->gx == 2 && r->gy == 0) village_index = 22;
		else if (r->gx == 2 && r->gy == 1) village_index = 23;
		else if (r->gx == 0 && r->gy == 2) village_index = 21;
		else if (r->gx == 0 && r->gy == 4) village_index = 25;
		else if (r->gx == 7 && r->gy == 2) village_index = 26;
	}
	if (g->level == 6 && village_index < 0) {
		for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++)
			if (r->gx == VILLAGE_DOORS[i].dest_x && r->gy == VILLAGE_DOORS[i].dest_y) { village_index = VILLAGE_DOORS[i].template_index; break; }
	}
	int kind = dungeon_cell_kind(&g->dun, r->gx, r->gy);
	bool special = kind != ROOM_NORMAL;
	bool picked = false;
	/* Reconstruct the original 24 door positions from the transformed door
	   location and floor. Points are tile origins, so mirrored centres can
	   lie between 112 and 144 pixels. */
	static const int position[4][3] = { {11,12,1}, {2,3,4}, {7,6,5}, {10,9,8} };
	uint32_t doors = 0;
	for (int i = 0; i < r->ndoors; i++) {
		const DunDoor *d = &r->doors[i];
		if (d->status == DOOR_DISABLED) continue;
		int along = d->side == SIDE_TOP || d->side == SIDE_BOTTOM ? d->x : d->y;
		int part = along < 96 ? 0 : along > 160 ? 2 : 1;
		int pos = d->position ? d->position : position[d->side][part] + (d->lower ? 12 : 0);
		doors |= 1u << (pos - 1);
	}
	/* Fixed-model indices are the stable order of original class 9. */
	int fixed = -1;
	if (g->tent) fixed = 10;
	else if (g->level == 13) fixed = room == g->dun.boss_room ? 5 : 4;
	else if (room == g->dun.boss_room) fixed = g->level == 11 ? 0 : 1;
	else if (g->level == 6 && r->gx == 3 && r->gy == 0 && r->special == 5) fixed = 6;
	else if (((g->level == 6 && r->gx == 6) || (g->level == 10 && r->gx == 7)) && r->gy == 1 && r->special == 5) fixed = 8;
	else if (g->level == 10 && r->gx == 3 && r->gy == 0 && r->special == 5) fixed = 9;
	if (fixed >= 0) {
		roomtpl_plan_fixed(9, fixed, r->gw, r->gh, choice);
	} else if (special) {
		int sub = kind == ROOM_SHOP ? 1 : kind == ROOM_SECRET_FAIRY ? 0 : kind == ROOM_SECRET_ZORA ? 2 : kind == ROOM_SECRET_LARGE_TREASURE ? 4 :
		    kind == ROOM_SECRET_RUPEE ? 5 : kind == ROOM_SECRET_GEM ? 6 : kind == ROOM_SECRET_KINSTONE ? 7 : 3;
		if (r->gw == 1 && r->gh == 1)
			roomtpl_plan_special(sub, doors, s, !dungeon_room_secret(r->kind) && (r->kind != ROOM_SHOP || r->special == 5), deck, choice);
	} else {
		picked = village_index >= 0 && roomtpl_plan_fixed(4, village_index, r->gw, r->gh, choice);
		/* Mine areas use their numbered fixed original model, not a random model. */
		if (!picked && g->level == 10) {
			static const int8_t ids[8][8] = {
				{-1,-1,-1,-1,-1,-1,0,-1}, {-1,-1,-1,-1,-1,1,0,-1},
				{-1,-1,-1,2,2,3,3,4}, {-1,-1,-1,2,2,3,3,-1},
				{8,9,10,11,5,6,6,12}, {13,14,15,16,17,18,19,20},
				{21,22,23,24,25,26,27,28}, {29,30,31,32,33,34,35,36}
			};
			static const int8_t index[37] = { 0,26,4,1,2,14,3,-1,27,6,12,13,34,28,15,16,17,18,19,35,31,29,7,8,10,11,5,9,32,30,20,21,22,23,24,25,33 };
			int id = ids[r->gy][r->gx];
			int model = r->special == 7 && r->gy == 0 && r->gx <= 2 ? 36 + r->gx : id >= 0 ? index[id] : -1;
			if (model >= 0) picked = roomtpl_plan_fixed(5, model, r->gw, r->gh, choice);
		}
		/* Dungeon_RoomInit exits after choosing class 3 for SpecialObj
		   8/9: a section must never replace that prison-room family. */
		if (!picked && cls != 3 && g->level != 6 && g->level != 10 && r->gw == 1 && r->gh == 1 && r->section > 0 &&
		    (r->section > 20 || (!r->section_wall && s % 5u == 0)))
			picked = roomtpl_plan_section(r->section, r->section_wall != 0, doors, s, deck, choice);
		if (!picked && r->section_wall && r->section > 0)
			picked = plan_geometry(g,r,cls,s,r->section,0,boss_adjacent,deck,choice);
		if (!picked && doors && g->level != 6 && g->level != 10) {
			picked = plan_geometry(g,r,cls,s,-1,doors,boss_adjacent,deck,choice);
			if (!picked && cls == 6)
				picked = plan_geometry(g,r,normal_class,s,-1,doors,boss_adjacent,deck,choice);
		}
		if (!picked && !plan_geometry(g,r,cls,s,-1,0,boss_adjacent,deck,choice))
			plan_geometry(g,r,0,s,-1,0,boss_adjacent,deck,choice);
	}
}

static uint32_t xs(uint32_t *s);

static void plan_room_models(Game *g)
{
	RtDeck deck = {0};
	memset(g->room_models, 0, sizeof g->room_models);
	memset(g->rolling_cell, 0, sizeof g->rolling_cell);
	memset(g->guru_cell, 0, sizeof g->guru_cell);
	memset(g->prisoner_jails, 0, sizeof g->prisoner_jails);
	memset(g->prisoner_id, 0, sizeof g->prisoner_id);
	g->pezo_cell = 0;
	g->pezo_lower = false;
	uint32_t rng = g->seed ^ 0xf17e424du;
	const int minimum = 1 + g->level / 6, maximum = 2 + g->level / 4;
	int rolling_left = minimum + (int)(xs(&rng) % (uint32_t)(maximum - minimum + 1));
	int guru_left = minimum + (int)(xs(&rng) % (uint32_t)(maximum - minimum + 1));
	for (int room = 0; room < g->dun.nrooms; room++)
		plan_room_model(g, room, &deck, &g->room_models[room]);
	prison_plan(g);
	for (int room = 0; room < g->dun.nrooms && (rolling_left || guru_left); room++) {
		const DunRoom *r = &g->dun.rooms[room];
		if (g->tent || room == g->dun.entrance || room == g->dun.boss_room || r->kind != ROOM_NORMAL || r->section) continue;
		bool warp_dest = false;
		for (int i = 0; i < g->dun.nrooms; i++) if (g->dun.rooms[i].warp == room) { warp_dest = true; break; }
		const RtChoice model = g->room_models[room];
		const bool rolling = !warp_dest && !r->special && rolling_left && game_hazard_weight(g->level, EN_ROLLING_SPIKE) && xs(&rng) % 100 < 30 &&
		    (roomtpl_has_kind(model, RT_ROLLING_H) || roomtpl_has_kind(model, RT_ROLLING_V));
		const bool guru = guru_left && game_hazard_weight(g->level, EN_GURU_BAR) && xs(&rng) % 100 < 45 &&
		    roomtpl_has_kind(model, RT_GURU_BAR);
		if (!rolling && !guru) continue;
		RoomShapes shapes;
		int roll_cells[16], guru_cells[16], nr = 0, ng = 0;
		for (int y = 0; y < r->gh; y++) for (int x = 0; x < r->gw; x++) {
			if (!roomtpl_shapes(model, r->gw, r->gh, x, y, &shapes)) continue;
			bool roll_here = false, guru_here = false;
			for (int i = 0; i < shapes.nblocks; i++) {
				const RtRect *q = &shapes.blocks[i];
				if (q->kind == RT_ROLLING_H || q->kind == RT_ROLLING_V) roll_here |= q->x >= 8 && q->y >= 8;
				if (q->kind == RT_GURU_BAR) guru_here |= q->x >= 16 && q->y >= 16 && q->x < ROOM_W - 32 && q->y < ROOM_H - 32;
			}
			const int id = (r->gy + y) * DUN_GRID + r->gx + x + 1;
			if (rolling && roll_here && nr < 16) roll_cells[nr++] = id;
			if (guru && guru_here && ng < 16) guru_cells[ng++] = id;
		}
		if (nr) { g->rolling_cell[room] = roll_cells[xs(&rng) % (uint32_t)nr]; rolling_left--; }
		else if (ng) { g->guru_cell[room] = guru_cells[xs(&rng) % (uint32_t)ng]; guru_left--; }
	}
}

/* Applies the planned template to the current screen; returns its enemy zones. */
static int apply_template(Game *g, const DunSide sides[4], RoomShapes *shapes)
{
	const int room = g->dun.map[g->cy][g->cx];
	const DunRoom *r = &g->dun.rooms[room];
	const uint32_t s = g->seed ^ (uint32_t)(g->level * 977 + room * 131);
	const bool special = dungeon_cell_kind(&g->dun, g->cx, g->cy) != ROOM_NORMAL;
	bool lower = false, upper = false;
	for (int i = 0; i < r->ndoors; i++) {
		if (r->doors[i].lower) lower = true; else upper = true;
	}
	RtChoice choice = g->room_models[room];
	if (!choice.valid) plan_room_model(g, room, NULL, &choice);
	if (!roomtpl_shapes(choice, r->gw, r->gh, g->cx - r->gx, g->cy - r->gy, shapes)) return 0;
	read_relief(&g->relief, shapes);
	/* The village's outdoor templates also mark lower-colored terrain. Its
	   adapted surface connections are not dungeon elevation changes. */
	g->relief.split_floor = g->level != 6 &&
	    (roomtpl_has_kind(choice, RT_STAIR_LOW_TOP) || roomtpl_has_kind(choice, RT_STAIR_LOW_RIGHT) ||
	     roomtpl_has_kind(choice, RT_STAIR_LOW_BOTTOM) || roomtpl_has_kind(choice, RT_STAIR_LOW_LEFT) ||
	     roomtpl_has_kind(choice, RT_BRIDGE_H) || roomtpl_has_kind(choice, RT_BRIDGE_V) || (upper && lower));
	const unsigned water_chance = g->level == 10 || g->level == 6 ? 100 : g->level == 5 || g->level == 9 ? 75 : g->level == 12 ? 55 : 0;
	const bool room_carpet = special || ((g->level == 1 || g->level == 9) && s % 100u < 40u);
	const bool room_water = special || (!room_carpet && s % 100u < water_chance);
	const bool spikes_allowed = g->level != 1 && g->level != 2 && g->level != 3 && g->level != 5 && g->level != 9 && !room_water;
	for (int b = 0; b < shapes->nblocks; b++) {
		const RtRect *q = &shapes->blocks[b];
		int tile = (q->kind == RT_RAIL || (q->kind>=RT_RAIL_UP && q->kind<=RT_RAIL_BOTH)) ? TILE_RAIL : q->kind == RT_INNER_WALL ? 1 : q->kind >= RT_FURNITURE_FIRST && q->kind <= RT_FURNITURE_LAST ? TILE_FURNITURE_FIRST + q->kind - RT_FURNITURE_FIRST : q->kind == RT_VILLAGE_HOUSE ? TILE_VILLAGE_HOUSE : q->kind == RT_WATER ? TILE_WATER : q->kind == RT_SPIKES ? TILE_SPIKES : q->kind == RT_CARPET ? TILE_CARPET : q->kind >= RT_MOVING_LEFT && q->kind <= RT_MOVING_DOWN ? TILE_MOVE_LEFT + q->kind - RT_MOVING_LEFT : q->kind == RT_WATERFALL ? TILE_WATERFALL : q->kind == RT_PIT || q->kind == RT_HOLE ? TILE_HOLE : 4;
		if ((q->kind >= RT_LOWER_FLOOR && q->kind != RT_RAIL && !(q->kind>=RT_RAIL_UP && q->kind<=RT_RAIL_BOTH)) || q->kind == RT_MONUMENT || q->kind == RT_ROLLING_H || q->kind == RT_ROLLING_V || q->kind == RT_SECTION_WALL || q->kind == RT_SECTION_CRYSTAL || q->kind == RT_BRIDGE_H || q->kind == RT_BRIDGE_V || q->kind == RT_ROD_CHARGER || q->kind == RT_CHARGER_CANDIDATE) continue;
		if ((q->kind == RT_WATER && !room_water) || (q->kind == RT_SPIKES && !spikes_allowed) || (q->kind == RT_CARPET && !room_carpet) || (q->kind >= RT_MOVING_LEFT && q->kind <= RT_MOVING_DOWN && room_water)) continue;
		for (int y = q->y / TILE; y < (q->y + q->h + TILE - 1) / TILE && y < ROWS; y++)
			for (int x = q->x / TILE; x < (q->x + q->w + TILE - 1) / TILE && x < COLS; x++)
				if (x > 0 && y > 0 && x < COLS - 1 && y < ROWS - 1 && (g->tiles[y][x] == 0 || (q->kind == RT_INNER_WALL && g->tiles[y][x] != 3 && g->tiles[y][x] != TILE_WARP_LANDING))) g->tiles[y][x] = (uint8_t)tile;
	}
	/* Bridges are drawn above holes and water. Open cell edges stay open,
	   allowing a bridge crossing a screen boundary to continue across it. */
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind != RT_BRIDGE_H && q->kind != RT_BRIDGE_V) continue;
		for (int y = q->y > 0 ? q->y / TILE : 0; y < (q->y + q->h + TILE - 1) / TILE && y < ROWS; y++)
			for (int x = q->x > 0 ? q->x / TILE : 0; x < (q->x + q->w + TILE - 1) / TILE && x < COLS; x++) {
				int tile = g->tiles[y][x];
				if (tile != 0 && tile != TILE_HOLE && tile != TILE_WATER && tile != TILE_CARPET) continue;
				bool first = q->kind == RT_BRIDGE_H ? y * TILE + TILE / 2 < q->y + q->h / 2 : x * TILE + TILE / 2 < q->x + q->w / 2;
				g->relief.beneath[y][x] = (uint8_t)tile;
				g->tiles[y][x] = q->kind == RT_BRIDGE_H ? (q->h < 24 ? TILE_BRIDGE_H_SEAM : first ? TILE_BRIDGE_H_TOP : TILE_BRIDGE_H_BOTTOM) : (first ? TILE_BRIDGE_V_LEFT : TILE_BRIDGE_V_RIGHT);
			}
	}
	/* Original fixed chargers and a deterministic subset of Kinstone sites. */
	for (int pass = 0; pass < 2; pass++) {
		if (pass && (g->level <= 1 || r->section || s % 20u != 0)) break;
		bool placed = false;
		for (int i = 0; i < shapes->nblocks; i++) {
			const RtRect *q = &shapes->blocks[i];
			if (q->kind != (pass ? RT_CHARGER_CANDIDATE : RT_ROD_CHARGER)) continue;
			int x = (q->x + q->w / 2) / TILE, y = (q->y + q->h / 2) / TILE;
			if (x < 2 || y < 2 || x >= COLS - 2 || y >= ROWS - 2 || g->tiles[y][x] != 0) continue;
			g->tiles[y][x] = TILE_ROD_CHARGER; placed = true; break;
		}
		if (placed) break;
	}
	for (int i = 0; i < shapes->nprops; i++) {
		int x = shapes->props[i].x / TILE, y = shapes->props[i].y / TILE;
		if(shapes->props[i].kind==RT_TORCH && (stair_prop_lane(&g->relief,x,y) ||
		    door_pot_lane(g,x,y,game_floor_at(g,x*TILE+8,y*TILE+8))))continue;
		if (x > 0 && y > 0 && x < COLS - 1 && y < ROWS - 1 && (g->tiles[y][x] == 0 || g->tiles[y][x] == TILE_CARPET)) g->tiles[y][x] = 5 + shapes->props[i].kind;
	}
	/* Use one monument rectangle from the source template, avoiding existing objects. */
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i]; if (q->kind != RT_MONUMENT) continue;
		int x = q->x / TILE, y = q->y / TILE; bool free = x > 1 && y > 1 && x + 1 < COLS - 1 && y + 1 < ROWS - 1;
		for (int dy = 0; dy < 2 && free; dy++) for (int dx = 0; dx < 2; dx++)
			if (g->tiles[y + dy][x + dx] != 0 ||
			    door_pot_lane(g,x+dx,y+dy,game_floor_at(g,(x+dx)*TILE+8,(y+dy)*TILE+8)) ||
			    stair_prop_lane(&g->relief,x+dx,y+dy)) free = false;
		if (!free) continue;
		for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) g->tiles[y + dy][x + dx] = TILE_MONUMENT;
		break;
	}
	int pts[1 + 4 * DUN_SIDE_DOORS + VILLAGE_DOOR_COUNT][2], np = 0;
	pts[np][0] = COLS / 2; pts[np++][1] = ROWS / 2;
	for (int sd = 0; sd < 4; sd++) {
		if (sides[sd].kind == DUN_WALL) continue;
		const bool horiz = sd == SIDE_TOP || sd == SIDE_BOTTOM;
		const bool seam = sides[sd].kind == DUN_OPEN;
		for (int k = 0; k < (seam ? 1 : sides[sd].n); k++) {
			int along = seam ? (horiz ? COLS : ROWS) / 2 : sides[sd].pos[k] / TILE;
			int x = sd == SIDE_LEFT ? 1 : sd == SIDE_RIGHT ? COLS - 2 : along;
			int y = sd == SIDE_TOP ? 1 : sd == SIDE_BOTTOM ? ROWS - 2 : along;
			clear_around(g, x, y, 1);
			pts[np][0] = x; pts[np++][1] = y;
		}
	}
	clear_around(g, COLS / 2, ROWS / 2, 1);
	/* Exterior house doors are destinations too: keep their approach connected
	   to the room openings, instead of relying on a teleport into the house. */
	if (g->level == 6) for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
		const VillageDoor *d = &VILLAGE_DOORS[i];
		if (room != d->area || g->cx != r->gx + d->x / 256 || g->cy != r->gy + d->y / 256) continue;
		float x = fmaxf(24, fminf(232, (float)(d->x % 256)));
		float y = fmaxf(24, fminf(175, (float)(d->y % 256 - DUN_Y_SHIFT)));
		int tx = (int)x / TILE, ty = (int)(y + 25) / TILE;
		if (ty >= ROWS - 1) ty = ROWS - 2;
		clear_around(g, tx, ty, 1);
		pts[np][0] = tx; pts[np++][1] = ty;
	}
	if (!g->relief.split_floor && !openings_connected(g, pts, np)) connect_openings(g, pts, np);
	return shapes->nzones;
}

/* Install the source section's coloured barriers and one of its crystal
   positions. Every entrance must be able to reach the crystal in the current
   state; otherwise keep the room's safe layout. */
static bool apply_section_switch(Game *g, const DunSide sides[4], const RoomShapes *shapes)
{
	int room = g->dun.map[g->cy][g->cx];
	if (room < 0) return false;
	const DunRoom *r = &g->dun.rooms[room];
	if (!r->section || !r->section_wall || r->section_color > 1) return false;
	uint8_t before[ROWS][COLS]; memcpy(before, g->tiles, sizeof before);
	bool red = r->section_color == 0;
	bool up = red ? g->crystal_blue : !g->crystal_blue;
	uint8_t wall = red ? (up ? TILE_RED_UP : TILE_RED_DOWN) : (up ? TILE_BLUE_UP : TILE_BLUE_DOWN);
	int blocks = 0;
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind != RT_SECTION_WALL) continue;
		for (int y = q->y / TILE; y < (q->y + q->h + TILE - 1) / TILE && y < ROWS - 1; y++)
			for (int x = q->x / TILE; x < (q->x + q->w + TILE - 1) / TILE && x < COLS - 1; x++)
				if (x > 0 && y > 0 && (g->tiles[y][x] == 0 || g->tiles[y][x] == TILE_CARPET || g->tiles[y][x] == TILE_WATER)) {
					g->tiles[y][x] = wall; blocks++;
				}
	}
	if (!blocks) return false;
	int starts[5][2], nstarts = 0;
	for (int d = 0; d < 4; d++) {
		if (sides[d].kind == DUN_WALL) continue;
		int a = sides[d].kind == DUN_DOORS ? sides[d].pos[0] / TILE : (d == SIDE_TOP || d == SIDE_BOTTOM ? COLS : ROWS) / 2;
		starts[nstarts][0] = d == SIDE_LEFT ? 1 : d == SIDE_RIGHT ? COLS - 2 : a;
		starts[nstarts++][1] = d == SIDE_TOP ? 1 : d == SIDE_BOTTOM ? ROWS - 2 : a;
	}
	if (!nstarts) { starts[0][0] = COLS / 2; starts[0][1] = ROWS / 2; nstarts = 1; }
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i]; if (q->kind != RT_SECTION_CRYSTAL) continue;
		int x = (q->x + q->w / 2) / TILE, y = (q->y + q->h / 2) / TILE;
		if (x < 1 || x >= COLS - 1 || y < 1 || y >= ROWS - 1 || g->tiles[y][x] != 0 ||
		    door_pot_lane(g, x, y, game_floor_at(g, x*TILE+8, y*TILE+8)) ||
		    stair_prop_lane(&g->relief,x,y)) continue;
		g->tiles[y][x] = TILE_CRYSTAL;
		bool all = true;
		for (int a = 0; a < nstarts && all; a++) {
			bool reach = false;
			for (int d = 0; d < 4 && !reach; d++) {
				int pts[2][2] = { { starts[a][0], starts[a][1] }, { x + DX[d], y + DY[d] } };
				if (tile_free(g, pts[1][0], pts[1][1])) reach = openings_connected(g, (const int (*)[2])pts, 2);
			}
			if (!reach) all = false;
		}
		if (all) return true;
		g->tiles[y][x] = 0;
	}
	memcpy(g->tiles, before, sizeof before);
	return false;
}

/* Secret doors that a bomb opened stay open: the dungeon is regenerated closed, the saved bits reopen them. */
static void open_secrets(Game *g)
{
	for (int s = 0; s < 4; s++)
		if ((g->opened[g->cy * DUN_GRID + g->cx] >> s) & 1) dungeon_open_secret(&g->dun, g->cx, g->cy, s);
}

static void read_edges(Game *g, bool preserve)
{
	DunSide old[4];
	if (preserve) memcpy(old, g->edges, sizeof old);
	dungeon_openings(&g->dun, g->cx, g->cy, g->edges);
	if (preserve) for (int side = 0; side < 4; side++)
		for (int k = 0; k < g->edges[side].n; k++)
			for (int j = 0; j < old[side].n; j++)
				if (g->edges[side].id[k] == old[side].id[j]) g->edges[side].tile[k] = old[side].tile[j];
	for (int side = 0; side < 4; side++) {
		g->secret_edge[side] = -1;
		dungeon_secret_door(&g->dun, g->cx, g->cy, side, &g->secret_edge[side]);
	}
}

static bool replace_door_tiles(Game *g, int side, int pos, int lower, int before, uint8_t after)
{
	bool horiz = side == SIDE_TOP || side == SIDE_BOTTOM, changed = false;
	DunSide *e = &g->edges[side];
	for (int k = 0; k < e->n; k++)
		if (e->pos[k] == pos && lower == e->lower[k] && e->tile[k] == before) {
			e->tile[k] = after;
			changed = true;
		}
	for (int t = (pos - DUN_DOOR_HALF) / TILE; t <= (pos + DUN_DOOR_HALF - 1) / TILE; t++) {
		int x = horiz ? t : (side == SIDE_LEFT ? 0 : COLS - 1), y = horiz ? (side == SIDE_TOP ? 0 : ROWS - 1) : t;
		if (x < 0 || y < 0 || x >= COLS || y >= ROWS) continue;
		/* Keep the coarse grid useful for maps and interaction hints. If
		   openings overlap, collision still uses their separate states. */
		int tile = e->n ? 1 : after;
		bool spans = false;
		for (int k = 0; k < e->n; k++) if (t * TILE < e->pos[k] + DUN_DOOR_HALF &&
		    (t + 1) * TILE > e->pos[k] - DUN_DOOR_HALF) {
			tile = e->tile[k]; spans = true;
		}
		if (spans && changed) g->tiles[y][x] = tile;
		else if (g->tiles[y][x] == before && (before == 1 || !e->n)) {
			g->tiles[y][x] = after;
			changed = true;
		}
	}
	return changed;
}

static uint32_t xs(uint32_t *s)
{
	uint32_t x = *s;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *s = x;
}

/* Enemies keep clear of the doors: the original refuses a spot within 32 pixels of one. */
static bool near_door(const Game *g, float x, float y)
{
	for(int i=0;i<g->njails;i++) {
		RtRect q;if(!prison_rect(g,i,&q))continue;
		if(x>=q.x+24 && x<q.x+q.w-24 && y>=q.y-16 && y<q.y+32)return true;
		const int centre=q.x+(q.w/8/2)*8;
		if(g->jails[i].type && x>=centre-8 && x<centre+8 && y>=q.y+32 && y<q.y+64)return true;
	}
	/* A framed door's receiving walk ends well inside the room, beyond
	   the old 40px circle measured at the screen border. */
	for (int s = 0; s < 4; s++) {
		const DunSide *e = &g->edges[s];
		const float depth = s == SIDE_TOP ? y : s == SIDE_BOTTOM ? ROOM_H - y :
		    s == SIDE_LEFT ? x : ROOM_W - x;
		if (e->kind == DUN_OPEN && depth < 48) return true;
		if (depth < 96) for (int k = 0; k < e->n; k++)
			if (fabsf((s % 2 ? y : x) - e->pos[k]) < 40) return true;
	}
	for (int i = 0; i < COLS * 2 + ROWS * 2 - 4; i++) {
		int tx = i < COLS ? i : i < COLS * 2 ? i - COLS : i < COLS * 2 + ROWS - 2 ? 0 : COLS - 1;
		int ty = i < COLS ? 0 : i < COLS * 2 ? ROWS - 1 : 1 + (i - COLS * 2) % (ROWS - 2);
		if (g->tiles[ty][tx] != 1 && dist(x, y, tx * TILE + TILE / 2, ty * TILE + TILE / 2) < 40) return true;
	}
	return false;
}

static bool enemy_overlaps_prop(const Game *g, int x, int y, int width, bool lower)
{
	for(int i=0;i<MAX_ACTORS;i++) {
		const Enemy *e=&g->enemies[i];
		if(e->alive && e->lower==lower && mask_overlap_rect(enemy_mask(e),e->x,e->y,
		    x*TILE,y*TILE,(x+width)*TILE,(y+1)*TILE)) return true;
	}
	return false;
}

/* Reserve the doorway's walking lane on its own floor, including the
   receiving walk after a scroll. An open seam is not a framed doorway. */
static bool door_pot_lane(const Game *g, int x, int y, bool lower)
{
	const int px = x * TILE + TILE / 2, py = y * TILE + TILE / 2;
	for (int s = 0; s < 4; s++) {
		const DunSide *edge = &g->edges[s];
		if (edge->kind != DUN_DOORS) continue;
		const int depth = s == SIDE_TOP ? py : s == SIDE_BOTTOM ? ROOM_H - py :
		    s == SIDE_LEFT ? px : ROOM_W - px;
		if (depth > 80) continue;
		for (int k = 0; k < edge->n; k++)
			if ((edge->lower[k] != 0) == lower &&
			    abs((s % 2 ? py : px) - edge->pos[k]) < TILE)
				return true;
	}
	return false;
}

static void clear_door_pots(Game *g)
{
	for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++)
		if (g->tiles[y][x] == 5 && (x != g->switch_x || y != g->switch_y) &&
		    (x != g->key_pot_x || y != g->key_pot_y) && altar_slot(g, x, y) < 0 &&
		    (door_pot_lane(g, x, y, prop_floor(g, x, y)) || stair_prop_lane(&g->relief,x,y))) g->tiles[y][x] = 0;
}

/* Move a chest as a whole, preserving its identity and reward. The search
   is deterministic and leaves its southern interaction point free. */
static void clear_door_chests(Game *g)
{
	for (int y = 1; y < ROWS-1; y++) for (int x = 1; x < COLS-1; x++) {
		const int t = g->tiles[y][x];
		if ((!game_chest_tile(t) && t!=TILE_CRYSTAL && t!=TILE_ROD_CHARGER) || altar_slot(g,x,y) >= 0 ||
		    (t >= TILE_KINSTONE_CHEST_0 && t <= TILE_KINSTONE_CHEST_1) ||
		    !(door_pot_lane(g,x,y,prop_floor(g,x,y)) || stair_prop_lane(&g->relief,x,y) ||
		      prison_reserved(g,x*TILE+8,y*TILE+8,prop_floor(g,x,y)))) continue;
		const bool lower = prop_floor(g,x,y);
		int bx=-1, by=-1, best=99999;
		for(int yy=2;yy<ROWS-2;yy++) for(int xx=2;xx<COLS-2;xx++) {
			const int d=abs(xx-x)+abs(yy-y);
			const int ground=g->tiles[yy][xx], approach=g->tiles[yy+1][xx];
			if(d>=best || (ground!=0 && ground!=TILE_WATER && ground!=TILE_CARPET) ||
			    (approach!=0 && approach!=TILE_WATER && approach!=TILE_CARPET) ||
			    game_floor_at(g,xx*TILE+8,yy*TILE+8)!=lower ||
			    door_pot_lane(g,xx,yy,lower) || stair_prop_lane(&g->relief,xx,yy) ||
			    prison_reserved(g,xx*TILE+8,yy*TILE+8,lower) ||
			    !box_clear_floor(g,xx*TILE+8,yy*TILE+8,&MASK_LINK_WALL,0,lower) ||
			    !box_clear_floor(g,xx*TILE+8,(yy+1)*TILE+8,&MASK_LINK_WALL,0,lower)) continue;
			bx=xx;by=yy;best=d;
		}
		if(bx<0) continue;
		g->tiles[y][x]=0;g->tiles[by][bx]=t;
		if(g->key_x==x && g->key_y==y) {
			g->key_x=bx;g->key_y=by;g->key_safe_x=bx;g->key_safe_y=by+1;
		}
		if(g->switch_chest_x==x && g->switch_chest_y==y) {g->switch_chest_x=bx;g->switch_chest_y=by;}
	}
}

static bool chest_blocks_entry(const Game *g, const RtRect *q, bool lower)
{
	for (int y=q->y/TILE;y<=(q->y+q->h-1)/TILE;y++)
		for(int x=q->x/TILE;x<=(q->x+q->w-1)/TILE;x++)
			if(door_pot_lane(g,x,y,lower)) return true;
	return false;
}

/* ---- Lights: which rooms are dark, and what lights them ---- */

static uint32_t light_hash(const Game *g, int room, uint32_t a, uint32_t salt)
{
	uint32_t h = g->seed ^ (uint32_t)g->level * 2654435761u ^ (uint32_t)(room + 1) * 40503u ^ a * 2246822519u ^ salt * 3266489917u;
	h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
	return h;
}

static float unit(uint32_t h) { return (float)(h >> 8) / 16777216.0f; }

bool game_no_lights(const Game *g) { return (g->challenges & CH_DARK) != 0 || (g->opt[GO_DARKNESS] & 3) == 3; }

bool game_cell_dark(const Game *g, int cx, int cy)
{
	/* Lighting_GetRoomStatus: oIntro leaves GlobalLighting on, so the way to the castle is a dark room under Pitch Black and open day otherwise */
	if (g->outside) return (g->challenges & CH_DARK) != 0;
	if (g->level < 1 || cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID) return false;
	const int room = g->dun.map[cy][cx];
	if (room < 0) return false;
	const bool arena = g->dun.boss_room == room;
	const LightRoom lr = {
		.level = g->level, .gx = g->dun.rooms[room].gx, .gy = g->dun.rooms[room].gy, .kind = dungeon_cell_kind(&g->dun, cx, cy),
		.tent = g->tent, .boss_arena = arena, .moldorm = arena && g->level == 11, .darkness = g->opt[GO_DARKNESS] & 3,
		.no_lights = (g->challenges & CH_DARK) != 0, .roll = unit(light_hash(g, room, 0, 11)),
	};
	return light_room_dark(&lr);
}

bool game_room_dark(const Game *g) { return game_cell_dark(g, g->cx, g->cy); }

static bool torch_saved(const Game *g, int cx, int cy, int tx, int ty)
{
	const int i = ty * COLS + tx;
	return (g->torch_on[cy * DUN_GRID + cx][i >> 3] >> (i & 7)) & 1;
}

/* How a torch of a cell stands when nothing is lighting it just now: lit in a lit room, else one in 0.45 of them, or one Link lit. */
static uint8_t torch_base(const Game *g, int cx, int cy, int tx, int ty)
{
	if (torch_saved(g, cx, cy, tx, ty) || !game_cell_dark(g, cx, cy)) return TORCH_LIT;
	return unit(light_hash(g, g->dun.map[cy][cx], (uint32_t)(ty * COLS + tx), 5)) < 0.45f ? TORCH_LIT : 0;
}

static void solve_door_switch(Game *g)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	if (g->looted[cell] & 2) return;
	g->looted[cell] |= 2;
	for (int d = 0; d < 4; d++) for (int k = 0; k < g->edges[d].n; k++)
		if (g->edges[d].status[k] == DOOR_SWITCH)
			replace_door_tiles(g, d, g->edges[d].pos[k], g->edges[d].lower[k], 9, 0);
	g->events |= EV_UNLOCK;
}

static bool switch_torch(const Game *g, int tx, int ty)
{
	for (int i = 0; i < g->nswitch_torches; i++)
		if (g->switch_torches[i] == ty * COLS + tx) return true;
	return false;
}

/* The centre may contain a chest, a warp or terrain. Find an accessible
   spot for the fallback pot without replacing the existing room objects. */
static bool door_switch_site(const Game *g, int x, int y)
{
	if (door_pot_lane(g, x, y, prop_floor(g, x, y)) || stair_prop_lane(&g->relief,x,y) ||
	    prison_reserved(g,x*TILE+8,y*TILE+8,prop_floor(g,x,y))) return false;
	int pts[4 * DUN_SIDE_DOORS + 2][2];
	int count = 0;
	for (int side = 0; side < 4; side++) {
		const DunSide *edge = &g->edges[side];
		const bool seam = edge->kind == DUN_OPEN, horiz = side % 2 == 0;
		for (int k = 0; k < (seam ? 1 : edge->n); k++) {
			const int a = seam ? (horiz ? COLS : ROWS) / 2 : edge->pos[k] / TILE;
			const int tx = horiz ? a : side == SIDE_LEFT ? 2 : COLS - 3;
			const int ty = !horiz ? a : side == SIDE_TOP ? 2 : ROWS - 3;
			if (tile_free(g, tx, ty)) { pts[count][0] = tx; pts[count++][1] = ty; }
		}
	}
	if (!count && tile_free(g, COLS / 2, ROWS / 2)) {
		pts[count][0] = COLS / 2; pts[count++][1] = ROWS / 2;
	}
	pts[count][0] = x; pts[count][1] = y;
	for (int d = 0; d < 4; d++) {
		pts[count + 1][0] = x + DX[d]; pts[count + 1][1] = y + DY[d];
		if (openings_connected(g, pts, count + 2)) return true;
	}
	return false;
}

static void reveal_switch_chest(Game *g)
{
	if (g->outside || g->switch_chest_x < 0) return;
	uint8_t *state = &g->looted[g->cy * DUN_GRID + g->cx];
	if (*state & 2) return;
	*state |= 2;
	if (!(*state & 1)) g->tiles[g->switch_chest_y][g->switch_chest_x] = 7;
	g->events |= EV_ITEM;
}

static bool push_destination(const Game *g, const PushSwitch *b, int dir)
{
	const int x = (int)b->x + DX[dir] * TILE, y = (int)b->y + DY[dir] * TILE;
	if (x < TILE || y < TILE || x + TILE > ROOM_W - TILE || y + TILE > ROOM_H - TILE) return false;
	const int cx = g->switch_chest_x * TILE, cy = g->switch_chest_y * TILE;
	if (x < cx + TILE && x + TILE > cx && y < cy + TILE && y + TILE > cy) return false;
	const bool lower = floor_at(&g->relief, b->x + 8, b->y + 8);
	for (int j = 0; j < TILE; j += 7) for (int i = 0; i < TILE; i += 7)
		if (wall_without_push_floor(g, x + i, y + j, lower)) return false;
	for (int ty = y / TILE; ty <= (y + 15) / TILE; ty++)
		for (int tx = x / TILE; tx <= (x + 15) / TILE; tx++)
			if (g->tiles[ty][tx] != 0 && g->tiles[ty][tx] != TILE_CARPET) return false;
	return true;
}

static bool place_treasure_switch(Game *g, const RoomShapes *shapes, uint32_t cs)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	const int moved = g->opened[cell] >> 4;
	PushSwitch *b = &g->relief.push;
	const int cx = g->switch_chest_x, cy = g->switch_chest_y;
	if (b->present) {
		int x = ((int)b->x + 8) / TILE, y = ((int)b->y + 8) / TILE;
		if (x >= 2 && x < COLS - 2 && y >= 2 && y < ROWS - 2 &&
		    !door_pot_lane(g,x,y,game_floor_at(g,b->x+8,b->y+8)) && !stair_prop_lane(&g->relief,x,y) &&
		    (g->tiles[y][x] == 0 || g->tiles[y][x] == TILE_CARPET)) {
			for (int d = 0; d < 4; d++) {
				const int ax = x - DX[d], ay = y - DY[d];
				int pts[2][2] = { { COLS / 2, ROWS / 2 }, { ax, ay } };
				if ((moved == 0 || moved == d + 1) && (x + DX[d] != cx || y + DY[d] != cy) &&
				    push_destination(g, b, d) && openings_connected(g, (const int (*)[2])pts, 2)) {
					if (moved) { b->x += DX[d] * TILE; b->y += DY[d] * TILE; b->done = true; }
					return true;
				}
			}
		}
		b->present = false;
	}
	if ((cs >> 12) % 3u != 0) return false;
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind != RT_MONUMENT || q->w < 32 || q->h < 32 || q->y + 80 > ROOM_H - TILE) continue;
		const int x = (q->x + 16) / TILE, y = (q->y + 40) / TILE;
		if (x < 2 || x >= COLS - 2 || y < 2 || y >= ROWS - 2) continue;
		bool clear = true;
		const bool lower = floor_at(&g->relief, q->x + 16, q->y + 16);
		for (int py = q->y + 32; py < q->y + 80 && clear; py += 8)
			clear = !wall_without_push_floor(g, q->x + 16, py, lower) && !(x == cx && py / TILE == cy);
		int pts[2][2] = { { COLS / 2, ROWS / 2 }, { x, y + 1 } };
		if (!clear || !openings_connected(g, (const int (*)[2])pts, 2)) continue;
		const int mx = q->x / TILE, my = q->y / TILE;
		bool base = mx >= 1 && my >= 1 && mx + 1 < COLS - 1 && my + 1 < ROWS - 1;
		for (int j = 0; j < 2 && base; j++) for (int k = 0; k < 2; k++) {
			int t = g->tiles[my + j][mx + k];
			if ((t != 0 && t != TILE_MONUMENT) || door_pot_lane(g,mx+k,my+j,lower) ||
			    stair_prop_lane(&g->relief,mx+k,my+j) ||
			    prison_reserved(g,(mx+k)*TILE+8,(my+j)*TILE+8,lower)) base = false;
		}
		if (!base) continue;
		for (int j = 0; j < 2; j++) for (int k = 0; k < 2; k++) g->tiles[my + j][mx + k] = TILE_MONUMENT;
		g->relief.has_target = true;
		g->relief.target = !(g->looted[cell] & 2);
		g->relief.target_lower = lower;
		g->relief.target_x = q->x + 11; g->relief.target_y = q->y + 10;
		return true;
	}
	return false;
}

static void torch_light_up(Game *g, int tx, int ty)
{
	if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS || g->tiles[ty][tx] != 6 || g->torch[ty][tx]) return;
	const int i = ty * COLS + tx;
	g->torch[ty][tx] = 1;
	g->torch_on[g->cy * DUN_GRID + g->cx][i >> 3] |= (uint8_t)(1 << (i & 7));
	g->events |= EV_FIRE;
}

/* oWallLight: where each side of a cell holds its fixture. A plain wall without a secret door takes one at its middle, never within 58 pixels
   of a torch. In a lit room it burns; in a dark one it does with a chance of 0.75, at most three to a screen; No lights leaves every one dead. */
static void wall_lights(const Game *g, int cx, int cy, const uint8_t tiles[ROWS][COLS], uint8_t out[4])
{
	static const float CX[4] = { 128, 248, 128, 8 }, CY[4] = { 8, 128, 248, 128 };
	memset(out, 0, 4);
	if (g->level < 1 || g->tent || g->dun.map[cy][cx] < 0) return;
	DunSide sides[4];
	dungeon_openings(&g->dun, cx, cy, sides);
	const int room = g->dun.map[cy][cx];
	const bool none = game_no_lights(g), dark = game_cell_dark(g, cx, cy);
	int burning = 0;
	for (int s = 0; s < 4; s++) {
		int pos;
		if (sides[s].kind != DUN_WALL || dungeon_secret_door(&g->dun, cx, cy, s, &pos)) continue;
		bool crowded = false;
		for (int y = 0; y < ROWS && !crowded; y++)
			for (int x = 0; x < COLS; x++)
				if (tiles[y][x] == 6 && dist((float)(x * TILE + 8), (float)(y * TILE + 8), CX[s], CY[s]) < 58) { crowded = true; break; }
		if (crowded) continue;
		const bool wanted = unit(light_hash(g, room, (uint32_t)(cy * DUN_GRID + cx), 20u + (uint32_t)s)) < 0.75f;
		out[s] = WL_OFF;
		if (!none && (!dark || (wanted && burning < 3))) { out[s] = WL_LIT; burning++; }
	}
}

/* One tick of the lights: the flickers wobble and a torch Link has lit grows towards its full strength. */
static void light_step_local(Game *g)
{
	for (int i = 0; i < 1 + LIGHT_FLICKERS; i++) light_flicker(&g->flick[i], i == 0 ? 0.18f : 0.15f);
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) {
			uint8_t *t = &g->torch[y][x];
			if (*t > 0 && *t < TORCH_LIT && ++*t >= TORCH_RAMP) *t = TORCH_LIT;
		}
	if (!g->nswitch_torches || !g->switch_door || g->outside) return;
	for (int i = 0; i < g->nswitch_torches; i++) {
		const int q = g->switch_torches[i];
		if (g->torch[q / COLS][q % COLS] != TORCH_LIT) return;
	}
	solve_door_switch(g);
}

/* Link's own light: LampStrength 1.4, or 2.2 with the Lamp, plus its flicker; it follows his chest. */
static float link_radius(const Game *g) { return ((g->p.items & ITEM_LAMP) ? 2.2f : 1.4f) + g->flick[0].v; }

static void door_lights(const Game *g, LightSet *s)
{
	static const float OFF_X[4] = { 0, 249, 0, 16 }, OFF_Y[4] = { 16, 0, 219, 0 };
	DunSide sides[4];
	dungeon_openings(&g->dun, g->cx, g->cy, sides);
	for (int sd = 0; sd < 4; sd++) {
		if (sides[sd].kind != DUN_DOORS) continue;
		for (int k = 0; k < sides[sd].n; k++) {
			int nx, ny;
			if (sides[sd].status[k] == DOOR_EXIT || sides[sd].status[k] == DOOR_ENTRANCE) continue;
			if (dungeon_cross(&g->dun, g->cx, g->cy, sd, sides[sd].pos[k], &nx, &ny) != DUN_MOVE || game_cell_dark(g, nx, ny)) continue;
			const float along = (float)sides[sd].pos[k];
			const bool horiz = sd == SIDE_TOP || sd == SIDE_BOTTOM;
			const float x = horiz ? along : OFF_X[sd], y = horiz ? OFF_Y[sd] : along;
			light_add(s, x, y, 0.47f, 0.6f, 0.6f, 0.6f);
			light_add(s, x - (sd == SIDE_RIGHT), y - (sd == SIDE_BOTTOM), 0.7f, 0.6f, 0.6f, 0.6f);
		}
	}
}

/* The torches and wall fixtures of one cell. `torch` gives each torch's state; `fl` the flicker the lit ones share out. */
static void fixed_lights(const Game *g, const uint8_t tiles[ROWS][COLS], const uint8_t torch[ROWS][COLS], const uint8_t wl[4], LightSet *s)
{
	static const float WX[4] = { 128, 264, 128, -8 }, WY[4] = { -8, 128, 264, 128 };
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) {
			if (tiles[y][x] != 6 || !torch[y][x]) continue;
			const int t = torch[y][x];
			float radius = 1.8f + g->flick[1 + (y * COLS + x) % LIGHT_FLICKERS].v, rgb = 0.5f;
			if (t < TORCH_LIT) { radius = light_torch_radius(t); rgb = light_torch_rgb(t); }
			light_add(s, (float)(x * TILE + 8), (float)(y * TILE + 8), radius, rgb, rgb, rgb);
		}
	for (int sd = 0; sd < 4; sd++)
		if (wl[sd] == WL_LIT) light_add(s, WX[sd], WY[sd], 2.25f, 0.65f, 0.65f, 0.65f);
}

int game_lights(const Game *g, LightSet *s)
{
	light_clear(s);
	if (!game_room_dark(g) || (g->level < 1 && !g->outside)) return 0;
	const Player *p = &g->p;
	const bool fading = g->intro > 0 && !g->outside;
	for (int i = 0; i < MAX_ACTORS; i++) {
		const Enemy *e = &g->enemies[i];
		if (e->alive && e->type == EN_GURU) {
			static const float rgb[3][3] = { {0.7f,0.3f,0.1f}, {0.1f,0.3f,0.7f}, {0.7f,0.1f,0.1f} };
			const float *c = rgb[e->color];
			light_add(s, e->x, e->y, 0.50f + (float)(e->age % 9) * 0.01f, c[0], c[1], c[2]);
		}
	}
	if (!fading) light_add(s, p->x, p->y + LINK_ORIGIN_Y - 6, link_radius(g), 0.6f, 0.6f, 0.6f);
	if (!g->outside) {
		fixed_lights(g, g->tiles, g->torch, g->wlight, s);
		if(!game_no_lights(g))for(int i=0;i<g->njails;i++){
			RtRect q;if(!g->jails[i].type && prison_rect(g,i,&q))
				light_add(s,q.x+(q.w/8/2)*8,q.y-40,2.25f,.65f,.65f,.65f);
		}
		if (g->tent) light_add(s, 128, 136, 1.6f, 0.9f, 0.5f, 0.2f);
		for (int i = 0; i < (g->nkinstone_sites ? g->nkinstone_sites : 1); i++) {
			const int x = g->nkinstone_sites ? g->kinstone_sites[i].x : g->kinstone_x;
			const int y = g->nkinstone_sites ? g->kinstone_sites[i].y : g->kinstone_y;
			const int color = g->nkinstone_sites ? g->kinstone_sites[i].color : g->kinstone_color;
			if (x < 0 || g->tiles[y][x] != TILE_KINSTONE + color) continue;
			static const float rgb[KINSTONE_TYPES][3] = { {.15f,.5f,.15f}, {.2f,.2f,.6f}, {.65f,.25f,.25f}, {.6f,.5f,.1f} };
			const float *c = rgb[color];
			light_add(s, x * TILE + 8, y * TILE + 8, 1.2f, c[0], c[1], c[2]);
		}
		door_lights(g, s);
	}
	for (int i = 0; i < MAX_BOMBS; i++) {
		const Bomb *b = &g->bombs[i];
		if (!b->alive || b->fuse > 0 || b->blast <= 0) continue;
		float radius, rgb[3];
		light_explosion((20 - b->blast) * EXPLOSION_FRAMES / 20, &radius, rgb);
		light_add(s, b->x, b->y, radius, rgb[0], rgb[1], rgb[2]);
	}
	/* Each original tower contributes a frame-dependent coloured light. */
	static const float tower_radius[14] = { .3f,.4f,.5f,.6f,.7f,.7f,.6f,.5f,.4f,.3f,.2f,.1f,.1f,.1f };
	static const float tower_red[14] = { 1,1.25f,1.5f,1.75f,2,1.75f,1.5f,1.25f,1,.8f,.6f,.4f,.4f,.4f };
	static const float tower_green[14] = { .8f,1,1,1,1,.8f,.6f,.5f,.4f,.4f,.2f,.1f,0,0 };
	static const float tower_blue[14] = { .8f,.8f,.7f,.6f,.4f,.2f,.1f,.05f,.025f,.025f,.025f,.025f,.025f,.025f };
	for (int i = 0; i < MAX_ORB_WAVES; i++) {
		const OrbWave *w = &g->orb_waves[i]; if (!w->alive) continue;
		for (int phase = 0; phase < 7; phase++) {
			int age = w->age - 1 - phase * 5; if (age < 0 || age >= 42) continue;
			int frame = age / 3;
			for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) {
				if (!(ORB_PATTERN[phase][y] & (1u << x))) continue;
				float r = w->kind == 1 ? tower_red[frame] : tower_blue[frame];
				float b = w->kind == 1 ? tower_blue[frame] : tower_red[frame];
				light_add(s, w->x + (x - 4) * 16, w->y + (y - 4) * 16, tower_radius[frame], r, tower_green[frame], b);
			}
		}
	}
	for (int i = 0; i < MAX_ARROWS; i++)
		if (g->arrows[i].alive && g->arrows[i].fire && g->arrows[i].rod_index == 2) light_add(s, g->arrows[i].x, g->arrows[i].y, 0.55f, 0.75f, 0.3f, 0.1f);
	if (g->beam.alive && g->beam.t > 0) {
		float bx[4], by[4];
		game_beam_parts(&g->beam, bx, by);
		if (game_beam_colour(&g->beam)) light_add(s, bx[0], by[0], 1, 0.2f, 0.4f, 0.7f);
		else light_add(s, bx[0], by[0], 1, 0.7f, 0.4f, 0.2f);
	}
	for (int i = 0; i < BEAM_HITS; i++)
		if (g->beam_hit[i].alive) light_add(s, g->beam_hit[i].x, g->beam_hit[i].y, 1.75f - (float)g->beam_hit[i].t * 0.4f / 4 * 0.75f, 0.7f, 0.4f, 0.1f);
	for (int i = 0; i < MAX_SHOTS; i++) {
		const Shot *h = &g->shots[i];
		if (!h->alive) continue;
		if (h->style == 2) light_add(s, h->x, h->y, 0.65f, 1.0f, 0.6f, 0.3f);
		else if (h->style == 3) light_add(s, h->x, h->y, 0.65f, 0.5f, 1.1f, 1.6f);
		else if (h->style == 0 && h->kind == PROJ_FIREBALL2) light_add(s, h->x, h->y, 0.65f, 1.2f, 0.6f, 0.2f);
		else if (h->style == 0 && h->kind == PROJ_BEAM) light_add(s, h->x, h->y, 0.5f, 0.7f, 0.7f, 0.7f);
	}
	const Boss *bo = &g->boss;
	if (bo->alive && bo->kind == BOSS_AGHANIM) {
		light_add(s, bo->x, bo->y - AGHANIM_AY, 0.2f, 0.6f, 0.6f, 0.6f);
		for (int i = 0; i < BOSS_BOMBS; i++)
			if (bo->bombs[i].alive) light_add(s, bo->bombs[i].x, bo->bombs[i].y - bo->bombs[i].z, 0.25f, 0.7f, 0, 0);
	}
	return s->n;
}

/* The cell a scroll is leaving: the new one's neighbour on the side Link left by. */
static void old_cell(const Game *g, int *ox, int *oy)
{
	static const int DX4[4] = { 0, 1, 0, -1 }, DY4[4] = { -1, 0, 1, 0 };
	*ox = g->cx - DX4[g->trans.side];
	*oy = g->cy - DY4[g->trans.side];
}

int game_torch_state(const Game *g, bool old, int x, int y)
{
	return old ? g->trans.old_torches[y][x] : g->torch[y][x];
}

void game_wall_lights(const Game *g, bool old, uint8_t out[4])
{
	if (!old) { memcpy(out, g->wlight, 4); return; }
	int ox, oy;
	old_cell(g, &ox, &oy);
	wall_lights(g, ox, oy, g->trans.old, out);
}

int game_old_lights(const Game *g, LightSet *s)
{
	light_clear(s);
	if (!g->trans.active || (g->level < 1 && !g->outside)) return -1;
	if (g->outside) {
		/* the same world, so the old screen keeps Link's light where it falls beyond its edge */
		static const int SX[4] = { 0, 1, 0, -1 }, SY[4] = { -1, 0, 1, 0 };
		if (!game_cell_dark(g, 0, 0)) return -1;
		const Player *p = &g->p;
		light_add(s, p->x + (float)(SX[g->trans.side] * g->trans.dist), p->y + LINK_ORIGIN_Y - 6 + (float)(SY[g->trans.side] * g->trans.dist), link_radius(g), 0.6f, 0.6f, 0.6f);
		return s->n;
	}
	int ox, oy;
	old_cell(g, &ox, &oy);
	if (!game_cell_dark(g, ox, oy)) return -1;
	uint8_t wl[4];
	wall_lights(g, ox, oy, g->trans.old, wl);
	fixed_lights(g, g->trans.old, g->trans.old_torches, wl, s);
	return s->n;
}

/* The stopwatch needs at least two ordinary non-tiny enemies, outside sections. */
static bool stopwatch_allowed(const Game *g)
{
	int eligible = 0;
	if (!g->outside && g->level > 0) {
		const int id = g->dun.map[g->cy][g->cx];
		if (id >= 0 && g->dun.rooms[id].section) return false;
	}
	for (int i = 0; i < MAX_PICKUPS; i++) if (g->pickups[i].alive && g->pickups[i].kind == PICK_STOPWATCH) return false;
	for (int i = 0; i < MAX_ACTORS; i++) {
		const Enemy *e = &g->enemies[i]; if (!e->alive) continue;
		if (e->type == EN_GURU_BAR) return false;
		if (e->type == EN_GURU || e->type == EN_LEEVER || e->type == EN_GELDMAN || e->type == EN_WIZZROBE ||
		    e->type == EN_ZOL || game_enemy_def(e->type)->from <= 15) continue;
		if ((e->type < EN_CANNON || e->type > EN_SPIKEBLOCK) && e->type != EN_CHICKEN && e->type != EN_ROLLING_SPIKE && e->type != EN_KYAMERON_EMITTER && !e->stopwatch && e->energy > 0.05f) eligible++;
	}
	return eligible >= 2;
}

static int pick_drop(const Game *g, bool enemy_list, uint32_t roll)
{
	const int item = combat_pick_drop(enemy_list, rod_mask(&g->p) != 0, (g->p.items & ITEM_BOW) != 0,
	    !g->opt[GO_NO_FOOD], true, true, !(g->challenges & CH_NO_SHOPS), roll);
	if (g->curse.on && g->curse.task == CT_COLLECT && g->curse.item == CI_HEARTS &&
	    item != DROP_HEART && (roll >> 16) % 100u < 12) return DROP_HEART;
	return item;
}

#define KINSTONE_FUSE_TICKS 72

static int kinstone_pick_color(uint32_t rng)
{
	static const uint8_t colors[] = { 0, 0, 0, 0, 1, 1, 1, 2, 2, 3 };
	return colors[rng % (sizeof colors / sizeof colors[0])];
}

static void kinstone_reset(Game *g)
{
	g->kinstone_x = g->kinstone_y = -1;
	g->kinstone_offer = g->soda_offer = false;
	g->kinstone_timer = 0;
	g->nkinstone_sites = 0;
	g->kinstone_active = -1;
}

static unsigned kinstone_state(const Game *g)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	if (g->kinstone_active < 0) return g->looted[cell];
	return ((g->kinstone_taken[cell] >> (3 * g->kinstone_active)) & 7u) * LOOTED_KINSTONE_FUSED;
}

static void mark_kinstone(Game *g, unsigned bit)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	if (g->kinstone_active < 0) g->looted[cell] |= bit;
	else g->kinstone_taken[cell] |= (uint16_t)((bit / LOOTED_KINSTONE_FUSED) << (3 * g->kinstone_active));
}

static void select_kinstone_site(Game *g, int i)
{
	g->kinstone_active = i;
	g->kinstone_x = g->kinstone_sites[i].x;
	g->kinstone_y = g->kinstone_sites[i].y;
	g->kinstone_color = g->kinstone_sites[i].color;
}

static void kinstone_chests(Game *g)
{
	const int x = g->kinstone_x, y = g->kinstone_y;
	const unsigned state = kinstone_state(g);
	g->tiles[y][x] = 0;
	g->tiles[y + 1][x - 1] = state & LOOTED_KINSTONE_LEFT ? TILE_CHEST_OPEN : TILE_KINSTONE_CHEST_0;
	g->tiles[y + 1][x] = state & LOOTED_KINSTONE_RIGHT ? TILE_CHEST_OPEN : TILE_KINSTONE_CHEST_1;
}

static void build_kinstone_room(Game *g, const RoomShapes *shapes, bool lower)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	uint32_t roll = (g->seed ^ (uint32_t)(cell + 1) * 2654435761u) | 1u;
	g->kinstone_lower = lower;
	for (int j = 0; j < shapes->nblocks && g->nkinstone_sites < SECRET_KINSTONE_SITES; j++) {
		const RtRect *r = &shapes->blocks[j];
		if (r->kind < RT_KINSTONE_GREEN || r->kind > RT_KINSTONE_RANDOM) continue;
		const int x = (r->x + r->w / 2) / TILE, y = (r->y + r->h / 2) / TILE;
		if (x < 2 || x >= COLS - 1 || y < 2 || y >= ROWS - 3) continue;
		const int color = r->kind == RT_KINSTONE_RANDOM ? (int)(xs(&roll) % KINSTONE_TYPES) : r->kind - RT_KINSTONE_GREEN;
		const int i = g->nkinstone_sites++;
		g->kinstone_sites[i].x = x;
		g->kinstone_sites[i].y = y;
		g->kinstone_sites[i].color = color;
		select_kinstone_site(g, i);
		if (kinstone_state(g) & LOOTED_KINSTONE_FUSED) kinstone_chests(g);
		else g->tiles[y][x] = TILE_KINSTONE + color;
	}
	g->kinstone_active = g->kinstone_x = g->kinstone_y = -1;
}

static void kinstone_place(Game *g, const RoomShapes *shapes, uint32_t seed)
{
	uint32_t roll = seed ^ 0xd89c51d3u;
	if (!roll) roll = 1;
	if (xs(&roll) % 100 >= 11) return;
	const bool fused = (g->looted[g->cy * DUN_GRID + g->cx] & LOOTED_KINSTONE_FUSED) != 0;
	bool have_floor=false, source_floor=false;
	/* Saved, unclaimed rewards need a safe replacement if their old site
	   occupied a doorway. Keep their room, floor and individual loot flags. */
	for (int i = 0; i < shapes->nblocks + (fused ? COLS*ROWS : 0); i++) {
		int x,y;
		if(i<shapes->nblocks){
			const RtRect *q=&shapes->blocks[i];
			if(q->kind!=RT_CHARGER_CANDIDATE)continue;
			x=(q->x+q->w/2)/TILE;y=(q->y+q->h/2)/TILE;
		}else{
			if(!have_floor)break;
			x=(i-shapes->nblocks)%COLS;y=(i-shapes->nblocks)/COLS;
		}
		if (x < 3 || x >= COLS - 2 || y < 2 || y >= ROWS - 3) continue;
		const bool lower=game_floor_at(g,x*TILE+8,y*TILE+8);
		if(!have_floor){source_floor=lower;have_floor=true;}
		if(i>=shapes->nblocks && lower!=source_floor)continue;
		bool reserved=false;
		for(int py=y;py<=y+2;py++)for(int px=x-1;px<=x;px++)
			if(door_pot_lane(g,px,py,lower) || stair_prop_lane(&g->relief,px,py) ||
			    prison_reserved(g,px*TILE+8,py*TILE+8,lower) ||
			    game_floor_at(g,px*TILE+8,py*TILE+8)!=lower)reserved=true;
		if(reserved || g->tiles[y][x] || g->tiles[y+1][x-1] || g->tiles[y+1][x] ||
		    g->tiles[y+2][x-1] || g->tiles[y+2][x])continue;
		g->kinstone_lower=lower;
		/* A site and its two possible chests must not disconnect the room. */
		int pts[2 * (ROWS + COLS) + 3][2], n = 0;
		for (int yy = 0; yy < ROWS; yy++) for (int xx = 0; xx < COLS; xx++)
			if ((xx == 0 || yy == 0 || xx == COLS - 1 || yy == ROWS - 1) && tile_free(g, xx, yy)) {
				pts[n][0] = xx; pts[n++][1] = yy;
			}
		pts[n][0] = x - 1; pts[n++][1] = y + 2;
		pts[n][0] = x; pts[n++][1] = y + 2;
		g->tiles[y][x] = TILE_KINSTONE;
		bool reachable = openings_connected(g, (const int (*)[2])pts, n) && cell_routes(g,false);
		g->tiles[y][x] = 0;
		/* Ordinary chest stand-ins make the precise validator check both
		   southern interaction points, as well as the room's through-route. */
		g->tiles[y + 1][x - 1] = 7; g->tiles[y + 1][x] = 7;
		reachable = reachable && openings_connected(g, (const int (*)[2])pts, n) && cell_routes(g,false);
		g->tiles[y + 1][x - 1] = g->tiles[y + 1][x] = 0;
		if (!reachable) continue;
		g->kinstone_x = x; g->kinstone_y = y;
		g->kinstone_color = kinstone_pick_color(xs(&roll));
		if(fused)kinstone_chests(g);
		else g->tiles[y][x] = TILE_KINSTONE + g->kinstone_color;
		return;
	}
}

/* Keep one slot free for a progression key, even if the room is full of loot. */
#define KEY_SLOT (MAX_PICKUPS - 1)

static bool key_spot(const Game *g, int x, int y)
{
	if (x < 2 || x >= COLS - 2 || y < 2 || y >= ROWS - 2 || !tile_free(g, x, y)) return false;
	if (g->tiles[y][x] == 5 || g->tiles[y][x] == TILE_SPIKES) return false;
	const int pts[2][2] = {{ g->key_safe_x, g->key_safe_y }, { x, y }};
	return !wall_without_push_floor(g, x * TILE + 8, y * TILE + 8, g->key_lower) &&
	    openings_connected(g, pts, 2);
}

static void release_objective_key(Game *g, float x, float y)
{
	if (g->outside || g->level < 1 || g->key_x < 0) return;
	uint8_t *state = &g->looted[g->cy * DUN_GRID + g->cx];
	if (*state & LOOTED_OBJECTIVE_KEY) return;
	if (wall_without_push_floor(g, x, y, g->key_lower) || !key_spot(g, (int)floorf(x / TILE), (int)floorf(y / TILE))) {
		x = g->key_safe_x * TILE + 8; y = g->key_safe_y * TILE + 8;
	}
	*state |= LOOTED_KEY_RELEASED;
	g->pickups[KEY_SLOT] = (Pickup){ x, y, PICK_OBJECTIVE_KEY, 600, true, 1, g->key_lower };
 g->pickup_origin[KEY_SLOT]=g->cy*DUN_GRID+g->cx+1;
}

static bool key_chest_open(const Game *g, int cell)
{
	return (g->key_chest_open[cell / 32] & (1u << (cell % 32))) != 0;
}

/* Align the interaction point with the lower edge of the lid. Link must
   fit on the same floor and have a route from the room's doors to this spot. */
static bool key_chest_approach(Game *g, int x, int y)
{
	const int sx = x * TILE + 8, sy = y * TILE + 26;
	const bool lower = g->key_lower;
	if (!game_floor_supports(g, sx, sy + LINK_ORIGIN_Y, lower) ||
	    !box_clear_floor(g, sx, sy + LINK_ORIGIN_Y, &MASK_LINK_WALL, 0, lower) ||
	    terrain_at_floor(g, sx, sy, lower) == TILE_HOLE ||
	    terrain_at_floor(g, sx, sy, lower) == TILE_WATER) return false;
	return !(lower ? g->relief.exact_lower : g->relief.exact_outline) ||
	    outline_connects(g, lower, g->relief.split_floor, sx / WALL_STEP, (sy + 6) / WALL_STEP) ||
	    trace_outline(g, lower, sx, sy + LINK_ORIGIN_Y);
}

/* Place the required key or crystal at a reachable source candidate when possible. */
static void place_room_objective(Game *g, const RoomShapes *shapes, int kind)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	const bool is_key = kind == TILE_KEY_CHEST;
	const bool taken = is_key && (g->looted[cell] & LOOTED_OBJECTIVE_KEY) != 0;
	int pts[2 + 4 * DUN_SIDE_DOORS][2] = { { COLS / 2, ROWS / 2 } };
	int n = 1;
	for (int side = 0; side < 4; side++) {
		const DunSide *edge = &g->edges[side];
		const bool horiz = side == SIDE_TOP || side == SIDE_BOTTOM;
		for (int k = 0; k < (edge->kind == DUN_OPEN ? 1 : edge->n); k++) {
			const int along = edge->kind == DUN_OPEN ? (horiz ? COLS : ROWS) / 2 : edge->pos[k] / TILE;
			const int x = horiz ? along : side == SIDE_LEFT ? 1 : COLS - 2;
			const int y = !horiz ? along : side == SIDE_TOP ? 1 : ROWS - 2;
			if (tile_free(g, x, y)) { pts[n][0] = x; pts[n++][1] = y; }
		}
	}
	const int candidates = is_key ? shapes->nprops : shapes->nblocks;
	for (int i = 0; i < candidates + COLS * ROWS; i++) {
		const bool model = i < candidates;
		const int j = i - candidates;
		int x, y;
		if (model && is_key) {
			const RtProp *q = &shapes->props[i];
			if (q->kind != RT_CHEST) continue;
			x = q->x / TILE; y = q->y / TILE;
		} else if (model) {
			const RtRect *q = &shapes->blocks[i];
			if (q->kind != RT_OBJECTIVE_CRYSTAL && q->kind != RT_SECTION_CRYSTAL) continue;
			x = (q->x + q->w / 2) / TILE; y = (q->y + q->h / 2) / TILE;
		} else {
			x = (j + COLS / 2 + 2) % COLS; y = (j / COLS + ROWS / 2 - 1) % ROWS;
		}
		if (x < 3 || x >= COLS - 3 || y < 3 || y >= ROWS - 3 ||
		    (x == COLS / 2 && y == ROWS / 2)) continue;
		if(is_key)g->key_lower=game_floor_at(g,x*TILE+8,y*TILE+8);
		if(prison_reserved(g,x*TILE+8,y*TILE+8,is_key?g->key_lower:game_floor_at(g,x*TILE+8,y*TILE+8)) ||
		    door_pot_lane(g,x,y,is_key?g->key_lower:game_floor_at(g,x*TILE+8,y*TILE+8)) ||
		    stair_prop_lane(&g->relief,x,y))continue;
		const int old = g->tiles[y][x];
		if (old != 0 && old != TILE_CARPET && !(model && is_key && old == 7)) continue;
		g->tiles[y][x] = kind;
		if (is_key) {
			g->key_x = x; g->key_y = y;
			pts[n][0] = x; pts[n][1] = y + 1;
			if (key_chest_approach(g, x, y) &&
			    (g->key_lower || openings_connected(g, (const int (*)[2])pts, n + 1))) {
				g->key_safe_x = x; g->key_safe_y = y + 1;
				if (taken) g->tiles[y][x] = key_chest_open(g, cell) ? TILE_KEY_CHEST_OPEN : old == 7 ? 0 : old;
				return;
			}
			g->key_x = g->key_y = -1;
		} else for (int d = 0; d < 4; d++) {
			pts[n][0] = x + DX[d]; pts[n][1] = y + DY[d];
			if (openings_connected(g, (const int (*)[2])pts, n + 1)) return;
		}
		g->tiles[y][x] = old;
	}
	/* Crowded or fallback layouts still need their progression object. */
	const int x = COLS / 2 + 2, y = ROWS / 2;
	clear_around(g, x - 1, y, 1);
	g->tiles[y][x - 1] = 0;
	g->tiles[y][x] = taken ? (key_chest_open(g, cell) ? TILE_KEY_CHEST_OPEN : 0) : kind;
	if (is_key) {
		g->key_x = x; g->key_y = y;
		g->key_safe_x = x; g->key_safe_y = y + 1;
		if (!taken && !key_chest_approach(g, x, y)) {
			/* In a cramped projection, use the already-connected southern
			   square as the key carrier rather than trapping the objective. */
			g->tiles[y][x] = 0;
			g->key_pot_x = x - 1; g->key_pot_y = y;
			g->tiles[y][x - 1] = 5;
			g->key_safe_x = x - 1; g->key_safe_y = y + 1;
		}
	}
}

static int altar_slot(const Game *g, int x, int y)
{
	const RoomRelief *r = &g->relief;
	if (g->outside || g->level < 1 || !r->altar.w || y != r->altar_row_y ||
	    x < r->altar_row_x || x >= r->altar_row_x + r->altar_row_count) return -1;
	return x - r->altar_row_x;
}

/* SpawnTreasureRow: each width has its own weighted list of arrangements.
   The star is the required key; lower/uppercase pots share one roll per group. */
static const char *altar_pattern(int count, uint32_t roll)
{
	static const char *const row[4][10] = {
		{"*"},
		{"*p", "*p", "p*", "p*", "*t", "t*"},
		{"p*p", "p*p", "p*p", "p*P", "p*P", "*pt", "tp*", "t*t"},
		{"p*tp", "p*tP", "pt*p", "pt*P", "*ppt", "tpp*", "tpP*", "*pPt", "t*tt", "tt*t"}
	};
	static const unsigned weights[] = {1, 6, 8, 10};
	return row[count - 1][roll % weights[count - 1]];
}

/* PlatformVerify and SpawnAltar: use a suitable source rectangle, narrow it
   to 64..112px and keep the southern stair lane and the key chest reachable. */
static bool place_key_altar(Game *g, const RoomShapes *shapes, uint32_t roll)
{
	const int cell = g->cy * DUN_GRID + g->cx, old_x = g->key_x, old_y = g->key_y;
	const bool taken = (g->looted[cell] & LOOTED_OBJECTIVE_KEY) != 0;
	const uint8_t old = g->tiles[old_y][old_x];
	g->tiles[old_y][old_x] = 0;
	for (int attempt = 0; attempt < shapes->nblocks * 4; attempt++) {
		const int i = attempt % shapes->nblocks;
		const RtRect *src = &shapes->blocks[i];
		if (src->kind != RT_ALTAR || src->w < 64 || src->h < 64 || src->x % 8 || src->y % 8 || src->h % 8 ||
		    src->y < 24 || src->y + src->h > ROOM_H - 24) continue;
		const unsigned choices = (unsigned)(src->w >= 112 ? 4 : (src->w - 64) / 16 + 1);
		const unsigned pass = (unsigned)(attempt / shapes->nblocks);
		if (pass >= choices) continue;
		const int width = 64 + 16 * (int)((roll + (uint32_t)i + pass) % choices);
		const RtRect a = {src->x + ((src->w - width) / 16) * 8, src->y, width, src->h, RT_ALTAR};
		if (a.x < 24 || a.x + a.w > ROOM_W - 24) continue;
		bool clear = true;
		for (int y = a.y; clear && y < a.y + a.h; y += 8)
			for (int x = a.x; x < a.x + a.w; x += 8) {
				const int t = g->tiles[y / TILE][x / TILE];
				if ((t != 0 && t != TILE_CARPET && t != TILE_WATER && t != 5 && t != 6 && t != 7) ||
				    outline_blocked(g, x + 4, y + 4, g->key_lower)) { clear = false; break; }
			}
		if (!clear) continue;
		const int count = 1 + (a.w - 64) / 16;
		const int start = (a.x + (a.w - count * TILE) / 2) / TILE;
		const int y = (a.y + 8 + (a.h > 80 ? 16 : a.h > 64 ? 8 : 0)) / TILE;
		const int ay = (y + 1) * TILE + 8;
		const char *pattern = altar_pattern(count, (roll ^ (uint32_t)(i + 1) * 2246822519u) >> 3);
		const int key = (int)(strchr(pattern, '*') - pattern);
		g->relief.altar = a; g->relief.altar_lower = g->key_lower;
		uint8_t before[ROWS][COLS];
		memcpy(before, g->tiles, sizeof before);
		/* The original reserves the platform before optional room props and drains its water. */
		for (int yy = a.y / TILE; yy <= (a.y + a.h - 1) / TILE; yy++)
			for (int xx = a.x / TILE; xx <= (a.x + a.w - 1) / TILE; xx++)
				if (g->tiles[yy][xx] != TILE_CARPET) g->tiles[yy][xx] = 0;
		uint8_t surface[4];
		for (int j = 0; j < count; j++) {
			if (door_pot_lane(g, start + j, y, g->key_lower)) clear = false;
			surface[j] = g->tiles[y][start + j];
			g->tiles[y][start + j] = j == key ? TILE_KEY_CHEST : pattern[j] == 't' ? TILE_ALTAR_CHEST : 5;
		}
		/* Rebuild with the full row for the same geometry check even after looting. */
		bool reachable = clear && outline_connects(g, g->key_lower, true, (start + key) * 2 + 1, ay / 8);
		for (int j = 0; reachable && j < count; j++)
			reachable = outline_step(g, (start + j) * 2 + 1, ay / 8, g->key_lower);
		if (!reachable) {
			g->relief.altar = (RtRect){0};
			memcpy(g->tiles, before, sizeof before);
			continue;
		}
		g->relief.altar_row_x = start; g->relief.altar_row_y = y; g->relief.altar_row_count = count;
		memcpy(g->relief.altar_row, pattern, (size_t)count);
		for (int j = 0; j < count; j++)
			if (j == key ? taken : ((g->altar_looted[cell] >> j) & 1))
				g->tiles[y][start + j] = j == key ? (key_chest_open(g, cell) ? TILE_KEY_CHEST_OPEN : surface[j]) : pattern[j] == 't' ? TILE_CHEST_OPEN : surface[j];
		g->key_x = start + key; g->key_y = y;
		g->opened[cell] = (g->opened[cell] & 15) | OPENED_KEY_ALTAR;
		/* Existing enemies inside the platform would be fenced in by the new rails. */
		for (int j = 0; j < MAX_ACTORS; j++) {
			Enemy *e = &g->enemies[j];
			if (e->alive && e->x >= a.x - 8 && e->x < a.x + a.w + 8 && e->y >= a.y - 8 && e->y < a.y + a.h + 8) e->alive = false;
		}
		return true;
	}
	g->tiles[old_y][old_x] = old;
	return false;
}

/* Keep the authored position if Link can collect there. Some projected walls
   leave no valid pickup approach; move only those rewards onto nearby floor. */
static void secret_prize_position(const Game *g, int *x, int *y)
{
	for (int dy = -12; dy <= 12; dy += 2)
		for (int dx = -12; dx <= 12; dx += 2)
			if (fall_spot_safe(g, *x + dx, *y + dy)) return;
	int best = ROOM_W * ROOM_W + ROOM_H * ROOM_H;
	int nx = *x, ny = *y;
	for (int py = TILE; py < ROOM_H - TILE; py += 2)
		for (int px = TILE; px < ROOM_W - TILE; px += 2) {
			const int dx = px - *x, dy = py - *y, d = dx * dx + dy * dy;
			if (d >= best || !fall_spot_safe(g, px, py)) continue;
			best = d; nx = px; ny = py;
		}
	*x = nx; *y = ny;
}

/* Forced object 266: a gem, or a Kinstone one time in three outside the mine.
   Keep each template slot independent and avoid duplicate variants within the room. */
static void build_gem_room(Game *g, const RoomShapes *shapes, bool lower)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	unsigned gems = 0, halves = 0;
	int slot = 0;
	uint32_t roll = (g->seed ^ (uint32_t)(cell + 1) * 2246822519u) | 1u;
	const bool previous_floor = g->p.lower_floor;
	g->p.lower_floor = lower;
	for (int i = 0; i < shapes->nblocks && slot < 3; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind != RT_SECRET_GEM) continue;
		int x = q->x + 8, y = q->y + 16;
		if (x < 16 || x >= ROOM_W - 16 || y < 16 || y >= ROOM_H - 16) continue;
		const bool half = g->level != 10 && xs(&roll) % 3 == 2;
		int index = half ? kinstone_pick_color(xs(&roll)) : gem_pick_index(xs(&roll));
		unsigned *used = half ? &halves : &gems;
		while (*used & (1u << index)) index = (index + 1) % (half ? KINSTONE_TYPES : GEM_TYPES);
		*used |= 1u << index;
		if (!(g->secret_room_taken[cell] & (1u << slot))) {
			secret_prize_position(g, &x, &y);
			g->pickups[slot] = (Pickup){ x, y, half ? PICK_KINSTONE : PICK_GEM, 600, true, index, lower };
			g->secret_room_live |= 1u << slot;
		}
		slot++;
	}
	/* A missing local room pack should not leave a marked room empty. */
	if (!slot && !(g->secret_room_taken[cell] & 1)) {
		int x = ROOM_W / 2, y = ROOM_H / 2 + TILE;
		secret_prize_position(g, &x, &y);
		g->pickups[0] = (Pickup){ x, y, PICK_GEM, 600, true, gem_pick_index(roll), lower };
		g->secret_room_live = 1;
	}
	g->p.lower_floor = previous_floor;
}

/* Forced objects 86–88: use the source pattern and preserve every coin independently. */
static void build_rupee_room(Game *g, const RoomShapes *shapes, bool lower)
{
	const int cell = g->cy * DUN_GRID + g->cx;
	uint32_t roll = (g->seed ^ (uint32_t)(cell + 1) * 2246822519u) | 1u;
	for (int i = 0; i < shapes->nblocks; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind < RT_RUPEE_5 || q->kind > RT_RUPEE_20) continue;
		const int w = q->w / TILE, h = q->h / TILE;
		const bool transpose = w == 7 && h == 3;
		uint32_t pattern;
		if (w == 5 && h == 5) pattern = RUPEE_PATTERN_1[xs(&roll) % (sizeof RUPEE_PATTERN_1 / sizeof RUPEE_PATTERN_1[0])];
		else if ((w == 3 && h == 7) || transpose) pattern = RUPEE_PATTERN_2[xs(&roll) % (sizeof RUPEE_PATTERN_2 / sizeof RUPEE_PATTERN_2[0])];
		else if (w == 1 && h == 1) pattern = 1;
		else continue;
		for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
			const int slot = transpose ? x * 3 + y : y * w + x;
			const uint32_t bit = 1u << slot;
			if (!(pattern & bit) || (g->secret_room_taken[cell] & bit)) continue;
			g->pickups[slot] = (Pickup){ q->x + x * TILE + 8, q->y + y * TILE + 14,
			    PICK_RUPEE, 600, true, 5 << (q->kind - RT_RUPEE_5), lower };
			g->secret_room_live |= bit;
		}
		return;
	}
}

/* SpawnSpecialObjs: shuffle the implemented source carriers and use the first
   viable candidate. Keep the chest when no optional carrier can be reached. */
static void choose_key_carrier(Game *g, const DunRoom *r, const RoomShapes *shapes, int enemies)
{
	if (g->key_x < 0) return;
	const int cell = g->cy * DUN_GRID + g->cx;
	const int cx = g->key_x, cy = g->key_y;
	if ((g->opened[cell] & 0xf0) == OPENED_KEY_ALTAR && place_key_altar(g, shapes, (uint32_t)g->seed ^ (uint32_t)cell)) return;
	if (g->looted[cell] & LOOTED_OBJECTIVE_KEY) return;
	if (g->looted[cell] & LOOTED_KEY_RELEASED) {
		if (g->key_pot_x >= 0) g->tiles[g->key_pot_y][g->key_pot_x] = 0;
		g->tiles[cy][cx] = 0;
		release_objective_key(g, g->key_safe_x * TILE + 8, g->key_safe_y * TILE + 8);
		return;
	}
	if (g->key_pot_x >= 0) return; /* fallback carrier for an inaccessible chest */
	bool upper = false, lower = false;
	for (int i = 0; i < r->ndoors; i++) {
		lower |= r->doors[i].lower != 0; upper |= r->doors[i].lower == 0;
	}
	/* Mixed heights and built-in sections need the objective's full floor/section metadata. */
	if ((upper && lower) || r->section || g->relief.nstairs) return;
	int methods[] = { 0, 1, 5, 6, 3 };
	const int count = g->level > 1 && !(lower && r->gw == 1 && r->gh == 1) ? 5 : 4;
	uint32_t roll = (g->seed ^ (uint32_t)(cell + 1) * 2654435761u ^ (uint32_t)g->level * 8053u) | 1u;
	for (int i = count - 1; i > 0; i--) {
		const int j = (int)(xs(&roll) % (uint32_t)(i + 1)), tmp = methods[i];
		methods[i] = methods[j]; methods[j] = tmp;
	}
	for (int m = 0; m < count; m++) {
		if (methods[m] == 1) return;
		if (methods[m] == 6) {
			if (place_key_altar(g, shapes, g->seed ^ (uint32_t)cell)) return;
		} else if (methods[m] == 3) {
			for (int i = 0; i < enemies; i++) {
				Enemy *e = &g->enemies[i];
				const EnemyDef *def = game_enemy_def(e->type);
				/* A carrier must be defeatable with the starting sword, even under a curse. */
				if (!e->alive || (e->spawn_id && (g->enemy_roster[cell].defeated & (UINT32_C(1) << (e->spawn_id - 1)))) ||
				    e->lower != g->key_lower || !def->item || !def->special || def->effects[WC_SWORD] != FX_SWORD ||
				    e->type == EN_HARDHAT || e->type == EN_BLOB || e->type == EN_BARI || e->type == EN_BUBBLE ||
				    e->type == EN_ARMOS || e->type == EN_EYEGORE || e->type == EN_LEEVER || e->type == EN_WIZZROBE || e->type == EN_GELDMAN ||
				    !key_spot(g, (int)(e->x / TILE), (int)(e->y / TILE))) continue;
				e->held = HELD_OBJECTIVE_KEY;
				g->tiles[cy][cx] = 0;
				return;
			}
		} else if (methods[m] == 0) {
			for (int i = 0; i < shapes->nprops; i++) {
				const RtProp *q = &shapes->props[i];
				const int x = q->x / TILE, y = q->y / TILE;
				if (q->kind != RT_POT || g->tiles[y][x] != 5) continue;
				if (door_pot_lane(g, x, y, g->key_lower)) continue;
				if (enemy_overlaps_prop(g,x,y,1,g->key_lower)) continue;
				/* Lifting or breaking the pot exposes a reachable pickup. */
				g->tiles[y][x] = 0;
				const bool clear = key_spot(g, x, y);
				g->tiles[y][x] = 5;
				if (!clear) continue;
				g->key_pot_x = x; g->key_pot_y = y;
				g->tiles[cy][cx] = 0;
				return;
			}
		} else {
			for (int i = 0; i < shapes->nblocks; i++) {
				const RtRect *q = &shapes->blocks[i];
				if (q->kind != RT_MONUMENT || q->w < 32 || q->h < 32) continue;
				const int x = q->x / TILE, y = q->y / TILE + 2;
				if (x < 2 || x + 1 >= COLS - 2 || y < 3 || y >= ROWS - 2 ||
				    enemy_overlaps_prop(g,x,y,2,g->key_lower) ||
				    door_pot_lane(g, x, y, g->key_lower) || door_pot_lane(g, x + 1, y, g->key_lower) ||
				    g->tiles[y - 1][x] != TILE_MONUMENT || !key_spot(g, x, y) || !key_spot(g, x + 1, y) ||
				    g->tiles[y][x] != 0 || g->tiles[y][x + 1] != 0 ||
				    (y == g->key_safe_y && g->key_safe_x >= x && g->key_safe_x <= x + 1)) continue;
				/* A pair of pots in front of the template monument, one holding the key. */
				g->tiles[y][x] = g->tiles[y][x + 1] = 5;
				g->key_pot_x = x + (int)(xs(&roll) & 1); g->key_pot_y = y;
				g->tiles[cy][cx] = 0;
				return;
			}
		}
	}
}

static bool final_gate_cell(const Game *g)
{
	if (g->level != DUN_LEVELS || g->tent || g->outside || g->dun.entrance < 0 || g->dun.entrance >= g->dun.nrooms) return false;
	const DunRoom *hall = &g->dun.rooms[g->dun.entrance];
	return g->dun.map[g->cy][g->cx] == g->dun.entrance && g->cy == hall->gy;
}

/* The three boss crystals clear the gate before Link can enter the last arena. */
static bool final_gate_step(Game *g)
{
	if (!final_gate_cell(g)) return false;
	const int cell = g->cy * DUN_GRID + g->cx;
	if (g->looted[cell] & LOOTED_FINAL_GATE) return false;
	if (!g->final_gate_tick) {
		if (g->p.y + LINK_ORIGIN_Y > 124 || g->auto_t > 0) return false;
		game_sword_cancel(&g->p);
		g->p.dir = DIR_UP;
		g->p.x = ROOM_W / 2;
	}
	const int tick = ++g->final_gate_tick;
	for (int i = 0; i < 3; i++)
		if (tick == FINAL_GATE_FIRST_ATTACK + i * FINAL_GATE_ATTACK_GAP + FINAL_GATE_FLIGHT)
			g->events |= EV_BOMB_BLOW;
	if (tick == FINAL_GATE_TICKS) {
		g->looted[cell] |= LOOTED_FINAL_GATE;
		g->final_gate_tick = 0;
		const DunSide *edge = &g->edges[SIDE_TOP];
		for (int k = 0; k < edge->n; k++)
			if (edge->status[k] == DOOR_OPEN) replace_door_tiles(g, SIDE_TOP, edge->pos[k], edge->lower[k], 9, 0);
		g->events |= EV_UNLOCK;
	}
	return true;
}

static void shop_sites(const Game *g, const RoomShapes *shapes, const DunRoom *r, int kind, ShopSite out[MAX_SHOP_SITES], uint8_t *count)
{
	int next = 0;
	*count = 0;
	for (int i = 0; i < shapes->nblocks && *count < MAX_SHOP_SITES; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind < RT_SHOP_GENERAL || q->kind > RT_SHOP_BOMBS) continue;
		if (q->kind == RT_SHOP_GENERAL && kind != ROOM_SHOP) continue;
		/* The mine models may also be picked as a geometry fallback. Only
		   the three original mine store cells can create a specialized shop. */
		if (q->kind != RT_SHOP_GENERAL && (g->level != 6 && (g->level != 10 || r->gy || r->gx > 2 || r->special != 7))) continue;
		const int n = q->w / 26 < 6 ? q->w / 26 : 6;
		if (!n || next + n > SHOP_ITEMS || q->x < 0 || q->y < 0 || q->x + q->w > ROOM_W || q->y + q->h > ROOM_H) continue;
		out[(*count)++] = (ShopSite){ *q, next, n, false };
		next += n;
	}
	if (!*count && kind == ROOM_SHOP)
		out[(*count)++] = (ShopSite){ {0,62,0,0,RT_SHOP_GENERAL}, 0, 3, false };
}

static void cell_merchants_and_chests(Game *g, const RoomShapes *shapes, const DunRoom *r, int kind)
{
	shop_sites(g, shapes, r, kind, g->shops, &g->nshops);
	for (int i = 0; i < g->nshops; i++) {
		ShopSite *s = &g->shops[i];
		s->lower = game_floor_at(g, s->rect.x + s->rect.w / 2, s->rect.y + s->rect.h / 2);
	}
	for (int i = 0; i < shapes->nblocks && g->nfixed_chests < MAX_FIXED_CHESTS; i++) {
		const RtRect *q = &shapes->blocks[i];
		if (q->kind < RT_CHEST_FIXED_RANDOM || q->kind > RT_CHEST_FIXED_LARGE ||
		    q->x < 0 || q->y < 0 || q->x + q->w > ROOM_W || q->y + q->h > ROOM_H) continue;
		RtRect rect = *q;
		const bool lower = game_floor_at(g,q->x+q->w/2,q->y+q->h/2);
		if (chest_blocks_entry(g,q,lower)) {
			int best=99999;
			for(int y=32;y+q->h+24<ROOM_H;y+=8) for(int x=24;x+q->w<ROOM_W-24;x+=8) {
				RtRect at={x,y,q->w,q->h,q->kind};
				const int d=abs(x-q->x)+abs(y-q->y);
				if(d>=best || chest_blocks_entry(g,&at,lower) ||
				    game_floor_at(g,x+q->w/2,y+q->h/2)!=lower) continue;
				bool clear=true;
				for(int py=y;clear && py<y+q->h+24;py+=4) for(int px=x;px<x+q->w;px+=4)
					if(game_wall_floor(g,px,py,lower) || terrain_at_floor(g,px,py,lower)==TILE_HOLE) {clear=false;break;}
				if(clear) {best=d;rect=at;}
			}
		}
		g->fixed_chests[g->nfixed_chests++] = (FixedChest){ rect, lower };
		/* A source chest takes precedence over a randomly placed pot or treasure. */
		for (int y = q->y / TILE; y <= (q->y + q->h - 1) / TILE; y++)
			for (int x = q->x / TILE; x <= (q->x + q->w - 1) / TILE; x++)
				if (g->tiles[y][x] == 5 || g->tiles[y][x] == 7 || g->tiles[y][x] == TILE_LARGE_CHEST) g->tiles[y][x] = 0;
	}
}

void game_enemy_defeated(Game *g, const Enemy *e)
{
	if (g->outside || g->tent || g->level <= 0 || !e->spawn_id) return;
	EnemyRoster *r = &g->enemy_roster[e->origin_cell?e->origin_cell-1:g->cy * DUN_GRID + g->cx];
	if (e->spawn_id <= MAX_ENEMIES) r->defeated |= UINT32_C(1) << (e->spawn_id - 1);
	else if (e->spawn_id == MAX_ENEMIES + 1) r->wall_defeated = true;
}

static void start_roster_enemy(Game *g, Enemy *e, const EnemyStart *start, int id)
{
	const uint32_t rng = g->rng;
	g->rng = start->rng;
	enemy_spawn(g, e, start->type_floor & 127, start->x, start->y, start->held);
	e->lower = (start->type_floor & 128) != 0;
	e->spawn_id = id; e->origin_cell = g->cy*DUN_GRID+g->cx+1;
	g->rng = rng;
}

/* One roll for all moving block sites in a room. Replaying the
   selection from the room seed makes it independent of entry order. */
static int select_spike_tracks(const Game *g, const DunRoom *room, int room_index,
                               int selected[RT_MAX_BLOCKS])
{
	if (!room || !game_hazard_weight(g->level, EN_SPIKEBLOCK)) return 0;
	uint32_t rng = (g->seed ^ (uint32_t)(room_index + 1) * UINT32_C(2246822519)) | 1u;
	if (xs(&rng) % 100 >= 35) return 0;
	/* Store the room cell and its local shape index for each candidate. */
	static uint16_t sites[DUN_GRID * DUN_GRID * RT_MAX_BLOCKS];
	int n = 0;
	RoomShapes shapes;
	for (int y = 0; y < room->gh; y++) for (int x = 0; x < room->gw; x++) {
		if (!roomtpl_shapes(g->room_models[room_index], room->gw, room->gh, x, y, &shapes)) continue;
		const int cell = (room->gy + y) * DUN_GRID + room->gx + x;
		for (int i = 0; i < shapes.nblocks; i++) {
			const RtRect *q = &shapes.blocks[i];
			if (q->kind != RT_SPIKE_TRACK || q->w < 16 || q->h < 16 ||
			    (q->w < 24 && q->h < 24)) continue;
			sites[n++] = (uint16_t)(cell * RT_MAX_BLOCKS + i);
		}
	}
	if (!n) return 0;
	const int cell = g->cy * DUN_GRID + g->cx;
	const int picks = 1 + (int)(xs(&rng) % (uint32_t)n);
	int count = 0;
	for (int i = 0; i < picks; i++) {
		const int k = (int)(xs(&rng) % (uint32_t)n), site = sites[k];
		sites[k] = sites[--n];
		if (site / RT_MAX_BLOCKS == cell) selected[count++] = site % RT_MAX_BLOCKS;
	}
	return count;
}

static bool retry_room_model(Game *g)
{
 static unsigned depth;
 if(g->room_runtime.preview || depth>=7 || g->outside || g->tent || g->level<=0)return false;
 const int room=g->dun.map[g->cy][g->cx];if(room<0)return false;
 const DunRoom *r=&g->dun.rooms[room];const RtChoice old=g->room_models[room];
 if(!old.valid || r->kind!=ROOM_NORMAL || old.cls>=8 || g->level==6 || g->level==10)return false;
 for(int i=0;i<g->njails;i++)if(g->jails[i].room==room)return false;
 RtChoice next;RtDeck deck={0};
 const uint32_t seed=g->seed ^ (uint32_t)(room+1)*UINT32_C(2246822519) ^ (depth+1)*UINT32_C(3266489917);
 if(!roomtpl_plan_restricted(old.cls,r->gw,r->gh,seed,old.section,0,roomtpl_subclass(old),
    room==g->dun.boss_adjacent,&deck,&next))return false;
 g->room_models[room]=next;
 for(int y=r->gy;y<r->gy+r->gh;y++)for(int x=r->gx;x<r->gx+r->gw;x++)g->enemy_roster[y*DUN_GRID+x]=(EnemyRoster){0};
 depth++;build_cell(g);depth--;return !g->room_invalid;
}

static void build_cell(Game *g)
{
	memory_probe_stack();
	if(!g->room_runtime.preview)g->room_runtime.ready=false;
	g->gem_trade_active = false;
	g->zora_reward = (Reward){0};
	g->zora_tick = 0;
	g->nshops = g->nfixed_chests = g->shop_pending = 0;
	g->chest = (ChestReveal){0};
	memset(g->ground_delay, 0, sizeof g->ground_delay);
	memset(g->mine_store, 0, sizeof g->mine_store);
	g->miner_keeper = (RtRect){0};
	g->pearl_gate = 0;
	if (g->carry_chicken) { g->carry_chicken = 0; g->p.carry = false; g->p.state = PS_FREE; }
	g->chicken_throw_anim = false;
	kinstone_reset(g);
	memset(g->effects, 0, sizeof g->effects);
	g->medallion_tick = g->shake_ticks = g->powder_tick = 0;
	g->final_gate_tick = g->stair_dir = 0;
	g->fall_valid = false; g->fall_timer = 0;
	g->switch_x = g->switch_y = g->switch_chest_x = g->switch_chest_y = -1;
	g->key_x = g->key_y = g->key_safe_x = g->key_safe_y = g->key_pot_x = g->key_pot_y = -1;
	g->key_lower = false;
	g->switch_door = false; g->nswitch_torches = 0; g->charger_delay = 0;
	game_restore_stolen(g);
	if (g->boss.carry || g->carry_shot || g->carry_bomb) { g->p.carry = false; if (g->p.state == PS_LIFT) g->p.state = PS_FREE; }
	g->carry_shot = 0; g->hinox_throw_anim = false; /* carried bombs stay in the room being left */
	g->thrown.alive = false; memset(g->orb_waves, 0, sizeof g->orb_waves);
	open_secrets(g);
	int kind = dungeon_cell_kind(&g->dun, g->cx, g->cy);
	bool special = kind != ROOM_NORMAL;
	read_edges(g, false);
	const DunSide *sides = g->edges;
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++)
			g->tiles[y][x] = (x == 0 || y == 0 || x == COLS - 1 || y == ROWS - 1) ? 1 : 0;
	bool arena = in_boss_arena(g);
	int room_index = g->dun.map[g->cy][g->cx];
	const DunRoom *room_data = room_index >= 0 ? &g->dun.rooms[room_index] : NULL;
	bool door_puzzle = room_data && room_data->special == 3 && !special && !arena && !g->tent;
	int puzzle_cell = door_puzzle ? room_data->gy * DUN_GRID + room_data->gx : 0;
	bool puzzle_solved = door_puzzle && (g->looted[puzzle_cell] & 2);
	if (arena && !g->boss_dead) boss_spawn(g);
	else g->boss = (Boss){ 0 };
	if (g->carry_bomb) { g->p.carry = false; if (g->p.state == PS_LIFT) g->p.state = PS_FREE; g->carry_bomb = 0; }
	memset(g->bombs, 0, sizeof g->bombs);
	memset(g->shots, 0, sizeof g->shots);
	memset(g->arrows, 0, sizeof g->arrows);
	g->hook = (Hook){ 0 };
	g->boomerang = (Boomerang){ 0 };
	g->beam = (Beam){ 0 };
	memset(g->beam_hit, 0, sizeof g->beam_hit);
	for (int s = 0; s < 4; s++) {
		DunSide *e = &g->edges[s];
		const bool horiz = s % 2 == 0;
		const int cell = g->cy * DUN_GRID + g->cx;
		for (int k = 0; k < e->n; k++) {
			const int status = e->status[k];
			const bool switch_locked = (status == DOOR_SWITCH &&
			    ((door_puzzle && !puzzle_solved) || (arena && !g->boss_dead))) ||
			    (s == SIDE_TOP && status == DOOR_OPEN && final_gate_cell(g) && !(g->looted[cell] & LOOTED_FINAL_GATE));
			const bool locked = status == DOOR_LOCKED &&
			    !(g->unlocked_doors[cell][s] & (1u << e->id[k]));
			e->tile[k] = status == DOOR_EXIT ? (arena && !g->boss_dead ? 9 : 2) : locked ? 8 : switch_locked ? 9 : 0;
		}
		for (int t = 0; t < (horiz ? COLS : ROWS); t++) {
			int tile = e->kind == DUN_OPEN ? 0 : 1;
			for (int k = 0; k < e->n; k++) if (t * TILE < e->pos[k] + DUN_DOOR_HALF &&
			    (t + 1) * TILE > e->pos[k] - DUN_DOOR_HALF) tile = e->tile[k];
			int x = horiz ? t : (s == SIDE_LEFT ? 0 : COLS - 1), y = horiz ? (s == SIDE_TOP ? 0 : ROWS - 1) : t;
			g->tiles[y][x] = tile;
		}
	}
	/* A seam inside a large room must not erase the end of a perpendicular wall. */
	g->tiles[0][0] = sides[SIDE_TOP].kind != DUN_OPEN || sides[SIDE_LEFT].kind != DUN_OPEN;
	g->tiles[0][COLS - 1] = sides[SIDE_TOP].kind != DUN_OPEN || sides[SIDE_RIGHT].kind != DUN_OPEN;
	g->tiles[ROWS - 1][0] = sides[SIDE_BOTTOM].kind != DUN_OPEN || sides[SIDE_LEFT].kind != DUN_OPEN;
	g->tiles[ROWS - 1][COLS - 1] = sides[SIDE_BOTTOM].kind != DUN_OPEN || sides[SIDE_RIGHT].kind != DUN_OPEN;
	int wx, wy;
	g->tiles[ROWS / 2][COLS / 2] = dungeon_warp(&g->dun, g->cx, g->cy, &wx, &wy) ? 3 : 0;
	if (!g->tiles[ROWS / 2][COLS / 2]) {
		for (int i = 0; i < g->dun.nrooms; i++) {
			const DunRoom *r = &g->dun.rooms[i];
			if (dungeon_warp(&g->dun, r->gx, r->gy, &wx, &wy) && wx == g->cx && wy == g->cy) {
				g->tiles[ROWS / 2][COLS / 2] = TILE_WARP_LANDING;
				break;
			}
		}
	}
	int sx, sy, px, py;
	dungeon_start(&g->dun, &sx, &sy, &px, &py);
	srand(g->seed ^ (uint32_t)(g->level * 977 + g->cy * 31 + g->cx * 7));
	uint32_t cs = (g->seed ^ (uint32_t)(g->level * 977 + g->cy * 31 + g->cx * 7)) * 2654435761u | 1u; /* the cell's own random stream */
	RoomShapes shapes = {0};
	g->relief = (RoomRelief){0};
	int nz = apply_template(g, sides, &shapes);
	prison_enter(g);
	use_source_outline(g, &shapes, room_data);
	clear_door_pots(g);
	for(int i=0;i<g->njails;i++) {
		RtRect q;if(!prison_rect(g,i,&q))continue;
		const int cell=g->cy*DUN_GRID+g->cx;
		if(g->prisoner_jails[cell].x==q.x && g->prisoner_jails[cell].y==q.y)g->pezo_lower=g->jails[i].lower;
		/* The source reserves the space behind the bars and the open passage. */
		const int centre=q.x+(q.w/8/2)*8;
		for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++) {
			const int px=x*TILE+8,py=y*TILE+8;
			const bool inside=px>=q.x+24 && px<q.x+q.w-24 && py>=q.y-16 && py<q.y+40;
			const bool passage=g->jails[i].type && px>=centre-8 && px<centre+8 && py>=q.y+32 && py<q.y+64;
			if((inside || passage) && (g->tiles[y][x]==5 || g->tiles[y][x]==6 || g->tiles[y][x]==7))g->tiles[y][x]=0;
		}
	}

	const bool section_switch = !arena && !special && !g->tent && apply_section_switch(g, sides, &shapes);
	const bool crystal_room = room_data && room_data->special == 2 && !g->tent && !arena;
	if (crystal_room && !section_switch && g->cx == room_data->gx && g->cy == room_data->gy)
		place_room_objective(g, &shapes, TILE_CRYSTAL);
	const bool key_room = room_data && dungeon_key_room(room_data) && !g->tent && g->level != 6 && g->level != 10 && !arena;
	if (key_room && g->cx == room_data->gx && g->cy == room_data->gy) {
		g->key_lower = room_data->ndoors > 0;
		for (int i = 0; i < room_data->ndoors; i++) g->key_lower &= room_data->doors[i].lower != 0;
		place_room_objective(g, &shapes, TILE_KEY_CHEST);
	}
	if (!crystal_room && !key_room && !arena && !special && !door_puzzle && !g->tent && g->level > 1 && g->level != 6 && room_data && !room_data->section)
		kinstone_place(g, &shapes, g->seed ^ (uint32_t)(g->cy * DUN_GRID + g->cx + 1) * 2654435761u);
	const bool switch_cell = door_puzzle && g->cx == room_data->gx && g->cy == room_data->gy;
	/* The original also draws a torch group as a door switch. Only use template
	   torches whose approaches can all be reached, and keep the pot alternative. */
	if (switch_cell && !game_no_lights(g) && ((cs >> 2) & 3) == 0) {
		for (int i = 0; i < shapes.nprops && g->nswitch_torches < 4; i++) {
			const RtProp *q = &shapes.props[i];
			if (q->kind != RT_TORCH) continue;
			const int x = q->x / TILE, y = q->y / TILE;
			if (g->tiles[y][x] != 6 || switch_torch(g, x, y)) continue;
			for (int d = 0; d < 4; d++) {
				int pts[2][2] = { { COLS / 2, ROWS / 2 }, { x + DX[d], y + DY[d] } };
				if (!openings_connected(g, (const int (*)[2])pts, 2)) continue;
				g->switch_torches[g->nswitch_torches++] = y * COLS + x;
				break;
			}
		}
	}
	for (int i = 0; i < g->nswitch_torches; i++) {
		int q = g->switch_torches[i];
		g->tiles[q / COLS][q % COLS] = 6;
	}
	if (g->nswitch_torches) g->switch_door = true;
	/* A switch room uses one source pot in its top-left cell; if none is
	   available, place a pot on its cleared central floor. */
	if (switch_cell && !g->nswitch_torches) {
		for (int i = 0; i < shapes.nprops; i++) {
			const RtProp *q = &shapes.props[i];
			if (q->kind != RT_POT) continue;
			int x = q->x / TILE, y = q->y / TILE;
			if (x < 2 || y < 2 || x >= COLS - 2 || y >= ROWS - 2) continue;
			if (g->tiles[y][x] != 5 && g->tiles[y][x] != 0) continue;
			if (!door_switch_site(g, x, y)) continue;
			g->switch_x = x; g->switch_y = y; break;
		}
		if (g->switch_x < 0) {
			int best = COLS + ROWS;
			for (int y = 2; y < ROWS - 2; y++) for (int x = 2; x < COLS - 2; x++) {
				const int d = abs(x - COLS / 2) + abs(y - ROWS / 2);
				const int t = g->tiles[y][x];
				if (d >= best || (t != 0 && t != 5 && t != TILE_CARPET) || !door_switch_site(g, x, y)) continue;
				best = d; g->switch_x = x; g->switch_y = y;
			}
		}
		if (g->switch_x >= 0) {
			g->switch_door = true;
			g->tiles[g->switch_y][g->switch_x] = puzzle_solved ? TILE_SWITCH : 5;
		}
	}
	/* Purple bush in village template 4 contains the lost book (data_r object 30625). */
	if (g->level == 6 && !arena && !special && !g->tent && g->cx == 3 && g->cy == 5 && !(g->p.quest.items & VQ_BOOK) && !(g->p.quest.completed & (1u << VQ_LIBRARIAN))) g->tiles[10][14] = TILE_QUEST_BUSH;

	if (g->tent)
		for (int y = TENT_Y; y < TENT_Y + 2; y++)
			for (int x = TENT_X; x < TENT_X + 2; x++) g->tiles[y][x] = 11;
	/* Keep the existing shop stock, fountain and chest interactions reachable. */
	if (special) {
		clear_around(g, COLS / 2, 5, 1);
		if (kind == ROOM_SHOP) { clear_around(g, 4, 6, 1); clear_around(g, 8, 6, 1); clear_around(g, 12, 6, 1); }
	}
	if (kind == ROOM_SECRET_TREASURE) g->tiles[5][COLS / 2] = 7;
	if (kind == ROOM_SECRET_LARGE_TREASURE) {
		for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++)
			if (g->tiles[y][x] == 7) g->tiles[y][x] = 0;
		g->tiles[5][COLS / 2] = TILE_LARGE_CHEST;
	}
	if (room_data && !g->tent) cell_merchants_and_chests(g, &shapes, room_data, kind);
	if (g->level == 10 && g->nshops) {
		for (int i = 0; i < shapes.nblocks; i++) if (shapes.blocks[i].kind == RT_MINE_SHOPKEEPER) {
			g->miner_keeper = shapes.blocks[i];
			g->miner_keeper_lower = game_floor_at(g, g->miner_keeper.x + 8, g->miner_keeper.y + 8);
		}
	}
	if (g->level == 10 && room_data && room_data->gx == 3 && room_data->gy == 2) {
		for (int i = 0; i < shapes.nblocks; i++) {
			const RtRect *q = &shapes.blocks[i];
			if (q->kind < RT_MINE_STORE_0 || q->kind > RT_MINE_STORE_2) continue;
			const int x = q->x + q->w / 2, y = q->y + q->h;
			if (x < 8 || x >= ROOM_W - 8 || y < 8 || y >= ROOM_H - 16) continue;
			const int shop = q->kind - RT_MINE_STORE_0, door_x = x - 8;
			const bool lower = game_floor_at(g, door_x, y + 16);
			g->mine_store[shop] = *q; g->mine_store_lower[shop] = lower;
			for (int py = y; py < y + 24 && py < ROOM_H - 16; py += 8)
				for (int px = door_x - 8; px < door_x + 16; px += 8) {
					if (px < 16 || px >= ROOM_W - 16) continue;
					const int tx = px / TILE, ty = py / TILE;
					if (g->tiles[ty][tx] != 3 && g->tiles[ty][tx] != TILE_WARP_LANDING) g->tiles[ty][tx] = 0;
					const int ox = px / 8, oy = py / 8;
					g->relief.outline[lower][oy][ox] = 0;
					if (!lower) g->relief.exterior[oy][ox] = 0;
				}
		}
	}
	if (kind == ROOM_SECRET_ZORA)
		for (int y = 4; y <= 5; y++)
			for (int x = 6; x <= 9; x++) g->tiles[y][x] = 10;
	clear_door_chests(g);
	int chest_x = -1, chest_y = -1;
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) {
			if (g->tiles[y][x] != 7 && g->tiles[y][x] != TILE_LARGE_CHEST) continue;
			if (chest_x >= 0) g->tiles[y][x] = 0;
			else {
				if (g->looted[g->cy * DUN_GRID + g->cx] & 1)
					g->tiles[y][x] = g->tiles[y][x] == 7 ? TILE_CHEST_OPEN : TILE_LARGE_CHEST_OPEN;
				chest_x = x; chest_y = y;
			}
		}
	/* A subset of ordinary rooms has the original's floor switch hidden under a pot.
	   Its hidden chest and pot are chosen from that room's actual template placements. */
	const int cell_id = g->cy * DUN_GRID + g->cx;
	const bool wants_treasure_switch = chest_x >= 0 && !key_room && g->kinstone_x < 0 && !door_puzzle && !arena && !special && !g->tent &&
	    g->level >= 2 && cs % 13u == 0;
	bool special_switch = false;
	if (wants_treasure_switch) {
		g->switch_chest_x = chest_x; g->switch_chest_y = chest_y;
		special_switch = place_treasure_switch(g, &shapes, cs);
		if (special_switch && !(g->looted[cell_id] & 3)) g->tiles[chest_y][chest_x] = 0;
	}
	if (!special_switch) g->relief.push.present = false;
	if (!special_switch && wants_treasure_switch && !(g->looted[cell_id] & 1)) {
		for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) {
			if (g->tiles[y][x] == 7) { g->switch_chest_x = x; g->switch_chest_y = y; }
			if (g->tiles[y][x] == 5 && g->switch_x < 0) { g->switch_x = x; g->switch_y = y; }
		}
		bool reachable = false;
		if (g->switch_x >= 0 && g->switch_chest_x >= 0) {
			int pts[3][2] = { { COLS / 2, ROWS / 2 }, { g->switch_x, g->switch_y }, { 0, 0 } };
			for (int d = 0; d < 4 && !reachable; d++) {
				pts[2][0] = g->switch_chest_x + DX[d]; pts[2][1] = g->switch_chest_y + DY[d];
				if (tile_free(g, pts[2][0], pts[2][1])) reachable = openings_connected(g, (const int (*)[2])pts, 3);
			}
		}
		if (reachable) {
			if (g->looted[g->cy * DUN_GRID + g->cx] & 2) g->tiles[g->switch_y][g->switch_x] = TILE_SWITCH;
			else g->tiles[g->switch_chest_y][g->switch_chest_x] = 0;
		} else g->switch_x = g->switch_y = g->switch_chest_x = g->switch_chest_y = -1;
	} else if (!special_switch && wants_treasure_switch) g->switch_chest_x = g->switch_chest_y = -1;
	if (game_no_lights(g))
		for (int y = 0; y < ROWS; y++)
			for (int x = 0; x < COLS; x++)
				if (g->tiles[y][x] == 6) g->tiles[y][x] = 0; /* SpawnTorches is off */
	memset(g->torch, 0, sizeof g->torch);
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++)
			if (g->tiles[y][x] == 6) {
				if (switch_torch(g, x, y))
					g->torch[y][x] = puzzle_solved || torch_saved(g, g->cx, g->cy, x, y) ? TORCH_LIT : 0;
				else g->torch[y][x] = torch_base(g, g->cx, g->cy, x, y);
			}
	wall_lights(g, g->cx, g->cy, g->tiles, g->wlight);
	clear_door_chests(g);
	if (!g->flick[0].s)
		for (int i = 0; i < 1 + LIGHT_FLICKERS; i++) light_flicker_init(&g->flick[i], 0x9e3779b9u * (uint32_t)(i + 1));
	float points = 0;
	const int area = room_data ? room_data->gw * room_data->gh : 1;
	uint32_t pack_rng = cs;
	if (!(arena || special || g->tent || g->nshops || g->level == 6 || (g->cx == sx && g->cy == sy))) {
		if (area == 1) {
			const int lo = (int)floorf(4 + g->level / 4.0f), hi = 10 + g->level;
			points = (float)(lo + (int)(xs(&cs) % (uint32_t)(hi - lo + 1))) * setup_enemy_scale(g->opt);
		} else if (nz > 0) {
			const int room = g->dun.map[g->cy][g->cx];
			const RtChoice model = g->room_models[room];
			const float factor = model.cls == 1 ? 0.7f : model.cls == 2 ? 0.5f : 1;
			const int lo = (int)(floorf((4 + g->level / 4.0f) * area) * factor);
			const int hi = (int)((10 + g->level) * area * factor);
			pack_rng = g->seed ^ (uint32_t)(room + 1) * UINT32_C(2654435761) ^ (uint32_t)g->level;
			pack_rng |= 1;
			const int roll = lo + (int)(xs(&pack_rng) % (uint32_t)(hi - lo + 1));
			const int total = (roll > 30 ? 30 : roll) * setup_enemy_scale(g->opt);
			/* Share the room budget in proportion to the number of source
			   zones, as the original draws a zone uniformly before a position. */
			unsigned weight = 0, before = 0, here = 0;
			RoomShapes other;
			for (int y = 0; y < room_data->gh; y++) for (int x = 0; x < room_data->gw; x++) {
				const int cx = room_data->gx + x, cy = room_data->gy + y;
				if ((cx == sx && cy == sy) ||
				    !roomtpl_shapes(model, room_data->gw, room_data->gh, x, y, &other)) continue;
				const unsigned w = (unsigned)other.nzones;
				if (cy < g->cy || (cy == g->cy && cx < g->cx)) before += w;
				if (cx == g->cx && cy == g->cy) here = w;
				weight += w;
			}
			if (weight) points = (float)((total * (before + here)) / weight - (total * before) / weight);
		}
	}
	uint32_t *choice_rng = area > 1 ? &pack_rng : &cs;
	/* SpawnEnemies: a pool holds each enemy of the level as many times as its weight, one to three kinds are drawn from it, and the
	   room is filled from those kinds until the points run out. */
	int choice[3], nchoice = 0;
	if (points > 0) {
		int pool[64], npool = 0, kinds = 0;
		const bool mixed_class = room_data && room_index >= 0 && g->room_models[room_index].cls == 2;
		const bool restrictive = mixed_class || (room_data && room_data->section >= 25);
		for (int t = 0; t < EN_COUNT; t++) {
			if (restrictive && (t == EN_BUBBLE || t == EN_GORIYA || t == EN_KODONGO ||
			    t == EN_WIZZROBE || t == EN_BARI || t == EN_MACE)) continue;
			if (mixed_class && (t == EN_HELMASAUR || t == EN_HARDHAT || t == EN_ROPA ||
			    t == EN_HOARDER || t == EN_LEEVER)) continue;
			const int w = game_enemy_weight(g->level, t);
			if (w > 0) kinds++;
			for (int k = 0; k < w && npool < 64; k++) pool[npool++] = t;
		}
		if (npool) {
			const int max = kinds < 3 ? kinds : 3;
			const int min = area > 1 && max > 1 ? 2 : 1;
			nchoice = min + (int)(xs(choice_rng) % (uint32_t)(max - min + 1));
			for (int i = npool - 1; i > 0; i--) {
				const int j = (int)(xs(choice_rng) % (uint32_t)(i + 1)), t = pool[i];
				pool[i] = pool[j]; pool[j] = t;
			}
			for (int i = 0; i < nchoice; i++) choice[i] = pool[i];
		}
	}
	memset(g->pickups, 0, sizeof g->pickups);
 memset(g->pickup_origin,0,sizeof g->pickup_origin);
	memset(g->enemies, 0, sizeof g->enemies);
	memset(g->egg_drop, 0, sizeof g->egg_drop);
	g->secret_room_live = 0;
	if (kind == ROOM_SECRET_GEM)
		build_gem_room(g, &shapes, room_data && room_data->ndoors && room_data->doors[0].lower);
	else if (kind == ROOM_SECRET_RUPEE)
		build_rupee_room(g, &shapes, room_data && room_data->ndoors && room_data->doors[0].lower);
	else if (kind == ROOM_SECRET_KINSTONE)
		build_kinstone_room(g, &shapes, room_data && room_data->ndoors && room_data->doors[0].lower);

	int n = 0;
	if (g->level == 6 && !g->tent && !special) {
		int bird = 0;
		for (int i = 0; i < shapes.nblocks && bird < 8; i++) {
			const RtRect *q = &shapes.blocks[i];
			if (q->kind != RT_CHICKEN) continue;
			const uint32_t roll = xs(&cs);
			Enemy *e = &g->enemies[n++];
			enemy_spawn(g, e, EN_CHICKEN, q->x + 8, q->y + 17, DROP_NONE);
			e->head = bird; e->lower = false;
			if (!(g->chicken_eggs[cell_id] & (1u << bird)) && roll % 100 < 10)
				e->held = 1 + ((roll / 100) % 10 == 0);
			bird++;
		}
	}
	EnemyRoster *roster = &g->enemy_roster[cell_id];
	const bool persistent = !g->tent && g->level > 0 && !arena && !special && g->level != 6;
	if (persistent && roster->initialized) {
		cs = roster->placement_rng;
		for (int i = 0; i < roster->count; i++) {
			const EnemyStart *q = &roster->start[i];
			start_roster_enemy(g, &g->enemies[n++], q, i + 1);
		}
	}
	const int room_limit = ENEMIES_BASE * setup_enemy_scale(g->opt);
	while (!(persistent && roster->initialized) && points > 0 && nchoice > 0 && n < room_limit) {
		const int pick = (int)(xs(&cs) % (uint32_t)nchoice);
		const int type = choice[pick];
		const EnemyDef *def = game_enemy_def(type);
		const Enemy probe = { .type = type, .dir = 1 };
		const Mask *m = enemy_mask(&probe);
		bool placed = false;
		float x = 0, y = 0;
		if (game_enemy_pack(g->level, type) <= points)
			for (int tries = 0; tries < (area > 1 ? 75 : 200) && !placed; tries++) {
				if (nz > 0 && tries < 75) {
					const RtRect *z = &shapes.zones[xs(&cs) % (uint32_t)nz];
					x = (float)z->x + (float)(xs(&cs) % (uint32_t)(z->w > 0 ? z->w : 1));
					y = (float)z->y + (float)(xs(&cs) % (uint32_t)(z->h > 0 ? z->h : 1));
				} else {
					x = (float)((2 + (int)(xs(&cs) % (COLS - 4))) * TILE + 8); y = (float)((2 + (int)(xs(&cs) % (ROWS - 4))) * TILE + 8);
				}
				const bool lower = game_floor_at(g, x, y);
				const bool swimmer = type == EN_HOVER || type == EN_KYAMERON_EMITTER;
				placed = !game_wall_floor(g, x, y, lower) && (!swimmer || game_water_at(g, x, y, lower)) &&
				    box_clear_floor(g, x, y, m, 8, lower) && terrain_at_floor(g, x, y, lower) != TILE_HOLE &&
				    !near_door(g, x, y) && (area > 1 || !(fabsf(x - g->p.x) < 40 && fabsf(y - g->p.y) < 40));
			}
		if (!placed) {
			/* too dear for what is left, or no room for it: the kind is dropped from the room */
			for (int i = pick; i < nchoice - 1; i++) choice[i] = choice[i + 1];
			nchoice--;
			continue;
		}
		int held = DROP_NONE;
		if (def->item && xs(&cs) % 100 < 22) {
			const uint32_t roll = xs(&cs);
			held = pick_drop(g, g->level != 6, roll);
			if (held == DROP_FAIRY) held = pick_drop(g, false, roll >> 8);
		}
		if (persistent) {
			const int id = roster->count++;
			const uint32_t spawn_rng = xs(&cs);
			roster->start[id] = (EnemyStart){ x, y, type | (game_floor_at(g, x, y) ? 128 : 0), held, spawn_rng };
			start_roster_enemy(g, &g->enemies[n++], &roster->start[id], id + 1);
		} else enemy_spawn(g, &g->enemies[n++], type, x, y, held);
		points -= game_enemy_pack(g->level, type);
	}
	if (persistent && !roster->initialized) {
		roster->wall.type_floor = UINT8_MAX;
		roster->initialized = true;
		roster->placement_rng = cs;
	}
	if (key_room) choose_key_carrier(g, room_data, &shapes, n);
	/* SpawnSpecialObjs allows a bonus treasure alongside a key chest only
	   when the room has a separate section. Template candidates are not
	   additional chests: leaving them solid can seal the stair approach. */
	if (key_room && !room_data->section && g->key_x >= 0 &&
	    (g->tiles[g->key_y][g->key_x] == TILE_KEY_CHEST ||
	     g->tiles[g->key_y][g->key_x] == TILE_KEY_CHEST_OPEN))
		for (int y=0;y<ROWS;y++) for (int x=0;x<COLS;x++)
			if (g->tiles[y][x] == 7) g->tiles[y][x]=0;
	clear_door_pots(g);
	/* Wall enemies and source-template hazards cost no ordinary pack points. */
	if (points >= 0 && !(arena || special || g->tent || (g->cx == sx && g->cy == sy))) {
		bool moving_hazard = false;
		/* Rolling spike locations and dimensions are carried by the original room template. */
		if (g->rolling_cell[g->dun.map[g->cy][g->cx]] == cell_id + 1 && n < MAX_ENEMIES) {
			int candidates[RT_MAX_BLOCKS], nc = 0;
			for (int i = 0; i < shapes.nblocks; i++) if (shapes.blocks[i].kind == RT_ROLLING_H || shapes.blocks[i].kind == RT_ROLLING_V) candidates[nc++] = i;
			while (nc > 0) {
				int k = (int)(xs(&cs) % (uint32_t)nc); const RtRect *q = &shapes.blocks[candidates[k]]; candidates[k] = candidates[--nc];
				const bool horizontal = q->kind == RT_ROLLING_H;
				const int w = horizontal ? 12 : q->w, h = horizontal ? q->h : 12;
				float x = q->x + w / 2.0f, y = q->y + h / 2.0f;
				Mask m = { -(w/2), -(h/2), (w-1)/2, (h-1)/2, 0, 0, 0, NULL };
				const bool lower = game_floor_at(g, x, y);
				if (w <= 0 || h <= 0 || x < 16 || y < 16 || x > ROOM_W - 16 || y > ROOM_H - 16 ||
				    !box_clear_floor(g, x, y, &m, 0, lower)) continue;
				const float along = horizontal ? x : y, limit = (horizontal ? ROOM_W : ROOM_H) - 16;
				float lo = along, hi = along;
				bool clear = true;
				/* Reserve the whole corridor up to the walls, in source 8px steps. */
				for (int dir = -1; dir <= 1 && clear; dir += 2)
					for (float at = along; at >= 16 && at <= limit; at += 8 * dir) {
						const float px = horizontal ? at : x, py = horizontal ? y : at;
						if (!game_floor_supports(g, px, py, lower) || !box_clear_floor(g, px, py, &m, 0, lower)) {
							if (at == along) clear = false;
							break;
						}
						const int tile = terrain_at_floor(g, px, py, lower);
						if (near_door(g, px, py) || tile == 3 || tile == TILE_WARP_LANDING || tile == TILE_HOLE) {
							clear = false; break;
						}
						if (dir < 0) lo = at; else hi = at;
					}
				const Mask sweep = { m.l - (int)(horizontal ? along - lo : 0), m.t - (int)(horizontal ? 0 : along - lo),
				    m.r + (int)(horizontal ? hi - along : 0), m.b + (int)(horizontal ? 0 : hi - along), 0, 0, 0, NULL };
				for (int j = 0; clear && j < n; j++) if (g->enemies[j].lower == lower &&
				    mask_overlap(&sweep, x, y, enemy_mask(&g->enemies[j]), g->enemies[j].x, g->enemies[j].y)) clear = false;
				if (!clear || hi - lo < 16) continue;
				Enemy *e = &g->enemies[n++]; enemy_spawn(g, e, EN_ROLLING_SPIKE, x, y, DROP_NONE);
				e->dynamic_mask = m; e->dir = horizontal ? DIR_RIGHT : DIR_DOWN;
				e->vx = horizontal ? 1 : 0; e->vy = horizontal ? 0 : 1;
				e->track_min = lo; e->track_max = hi;
				moving_hazard = true; break;
			}
		}
		/* The destructible wall sentry has a reserved identity separate
		   from the pack: even a full pack cannot reuse this identity. */
		if (n < MAX_ENEMIES && persistent && roster->wall.type_floor != UINT8_MAX) {
			cs = roster->after_wall_rng;
			if (roster->wall.rng) start_roster_enemy(g, &g->enemies[n++], &roster->wall, MAX_ENEMIES + 1);
		} else if (n < MAX_ENEMIES) {
			int wall_pool[16], nw = 0;
			for (int t = EN_CANNON; t <= EN_BEAMOS; t++)
				for (int k = 0; k < game_hazard_weight(g->level, t) && nw < 16; k++) wall_pool[nw++] = t;
			if (nw && xs(&cs) % 100 < 24) {
				const int type = wall_pool[xs(&cs) % (uint32_t)nw];
				const Enemy probe = { .type = type, .dir = 1 }; const Mask *m = enemy_mask(&probe);
				for (int tries = 0; tries < 100; tries++) {
					const float x = (float)((3 + (int)(xs(&cs) % (COLS - 6))) * TILE + 8), y = (float)((3 + (int)(xs(&cs) % (ROWS - 6))) * TILE + 8);
					const bool lower = game_floor_at(g, x, y);
					bool clear = !game_wall_floor(g, x, y, lower) && box_clear_floor(g, x, y, m, 24, lower) && !near_door(g, x, y) && dist(g->p.x, g->p.y, x, y) > 55;
					for (int j = 0; clear && j < n; j++)
						if (g->enemies[j].lower == lower && dist(x, y, g->enemies[j].x, g->enemies[j].y) < 36) clear = false;
					if (!clear) continue;
					if (persistent) {
						roster->wall = (EnemyStart){ x, y, type | (lower ? 128 : 0), DROP_NONE, g->rng };
						start_roster_enemy(g, &g->enemies[n++], &roster->wall, MAX_ENEMIES + 1);
					} else enemy_spawn(g, &g->enemies[n++], type, x, y, DROP_NONE);
					break;
				}
			}
			if (persistent) {
				if (roster->wall.type_floor == UINT8_MAX) roster->wall = (EnemyStart){0};
				roster->after_wall_rng = cs;
			}
		}
		{
			int track[RT_MAX_BLOCKS];
			const int count = select_spike_tracks(g, room_data, room_index, track);
			for (int i = 0; i < count && n < MAX_ACTORS; i++) {
				const RtRect *q = &shapes.blocks[track[i]];
				if (track[i] >= shapes.nblocks || q->kind != RT_SPIKE_TRACK) continue;
				const bool horizontal = q->w > 16;
				const int length = horizontal ? q->w : q->h;
				if (length < 24 || q->w < 16 || q->h < 16) continue;
				const float x = q->x + 8, y = q->y + 8;
				const bool lower = game_floor_at(g, x, y);
				const Enemy probe = { .type = EN_SPIKEBLOCK };
				const Mask *m = enemy_mask(&probe);
				const Mask sweep = { m->l, m->t, m->r + (horizontal ? length - 16 : 0),
				    m->b + (horizontal ? 0 : length - 16), 0, 0, 0, NULL };
				bool clear = box_clear_floor(g, x, y, &sweep, 0, lower);
				for (int j = 0; clear && j < n; j++) {
					const Enemy *e = &g->enemies[j];
					if (e->lower == lower && mask_overlap(&sweep, x, y, enemy_mask(e), e->x, e->y)) clear = false;
				}
				for (int d = 0; clear && d <= length - 16; d += 8) {
					const float px = x + (horizontal ? d : 0), py = y + (horizontal ? 0 : d);
					clear = game_floor_supports(g, px, py, lower) && !near_door(g, px, py) &&
					    dist(g->p.x, g->p.y, px, py) > 24;
				}
				if (!clear) continue;
				const float shift = (float)(8 * (xs(&cs) % (uint32_t)(length / 8 - 1)));
				Enemy *e = &g->enemies[n++];
				enemy_spawn(g, e, EN_SPIKEBLOCK, x + (horizontal ? shift : 0), y + (horizontal ? 0 : shift), DROP_NONE);
				e->lower = lower; e->dir = horizontal ? DIR_RIGHT : DIR_DOWN;
				e->vx = horizontal ? 2.5f : 0; e->vy = horizontal ? 0 : 2.5f;
				e->track_min = horizontal ? x : y; e->track_max = e->track_min + length - 16;
				moving_hazard = true;
			}
		}
		if (!moving_hazard && g->guru_cell[g->dun.map[g->cy][g->cx]] == cell_id + 1 &&
		    g->nkinstone_sites == 0 && n + 5 <= MAX_ENEMIES) {
			int choices[RT_MAX_BLOCKS], count = 0;
			for (int i = 0; i < shapes.nblocks; i++)
				if (shapes.blocks[i].kind == RT_GURU_BAR) choices[count++] = i;
			const Mask base_clearance = { -16, -16, 31, 31, 0, 0, 0, NULL };
			while (count) {
				const int k = (int)(xs(&cs) % (uint32_t)count);
				const RtRect *q = &shapes.blocks[choices[k]]; choices[k] = choices[--count];
				const float x = q->x, y = q->y;
				const bool lower = game_floor_at(g, x, y);
				bool clear = x >= 16 && y >= 16 && x < ROOM_W - 32 && y < ROOM_H - 32 &&
				    box_clear_floor(g, x, y, &base_clearance, 0, lower) && !near_door(g, x, y);
				for (int j = 0; clear && j < n; j++)
					if (g->enemies[j].lower == lower && mask_overlap(&base_clearance, x, y,
					    enemy_mask(&g->enemies[j]), g->enemies[j].x, g->enemies[j].y)) clear = false;
				if (!clear) continue;
				const int parent = n++;
				Enemy *bar = &g->enemies[parent];
				enemy_spawn(g, bar, EN_GURU_BAR, x, y, DROP_NONE);
				bar->angle = (float)(xs(&cs) % 360);
				for (int try = 0; try < 18; try++, bar->angle += 20) {
					const float a = bar->angle * 3.14159265f / 180;
					if (!near_door(g, x + cosf(a) * 58, y - sinf(a) * 58)) break;
				}
				if (!g->guru_cleared[g->cy * DUN_GRID + g->cx]) for (int j = 0; j < 4; j++) {
					const float a = bar->angle * 3.14159265f / 180, radius = 16 + 14 * j;
					Enemy *e = &g->enemies[n++];
					enemy_spawn(g, e, EN_GURU, x + cosf(a) * radius, y - sinf(a) * radius, DROP_NONE);
					e->lower = false; e->head = parent; e->count = j;
				}
				break;
			}
		}
	}
	if (persistent) for (int i = 0; i < n; i++) {
		Enemy *e = &g->enemies[i];
		if (e->spawn_id == MAX_ENEMIES + 1 ? roster->wall_defeated :
		    e->spawn_id && (roster->defeated & (UINT32_C(1) << (e->spawn_id - 1))))
			e->alive = false;
	}
	if (arena && g->level != DUN_LEVELS && g->boss_dead && !g->container_taken)
		g->pickups[0] = (Pickup){ ROOM_W / 2, ROOM_H / 2, PICK_CONTAINER, 1, true, 0, game_floor_at(g, ROOM_W / 2, ROOM_H / 2) };
	/* Keep the generated approach to a doorway clear of pits on its floor.
	   Bridge decks and the terrain beneath them are left intact. */
	if (g->level < DUN_LEVELS && !g->tent) for (int side = 0; side < 4; side++) {
		const DunSide *edge = &g->edges[side];
		for (int k = 0; k < edge->n; k++)
			for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) {
				if (g->tiles[y][x] != TILE_HOLE) continue;
				const int px = x * TILE + 8, py = y * TILE + 8;
				const int depth = side == SIDE_TOP ? py : side == SIDE_BOTTOM ? ROOM_H - py :
				    side == SIDE_LEFT ? px : ROOM_W - px;
				if (depth <= 80 && abs((side % 2 ? py : px) - edge->pos[k]) <= 20 &&
				    game_floor_at(g, px, py) == (edge->lower[k] != 0)) g->tiles[y][x] = 0;
			}
	}
	g->room_invalid=!game_finalize_routes(g);
	if(g->room_invalid && retry_room_model(g))return;
	if(g->room_invalid){g->events|=EV_ERROR;return;}
	mark_seen(g);
	room_runtime_init(g);
	if(g->room_invalid){if(retry_room_model(g))return;g->events|=EV_ERROR;}
}

#include "routes.inc"

void game_rebuild(Game *g) { build_cell(g); }

bool game_view_cell(const Game *g, int cx, int cy, Game *view)
{
	if (!g || !view || view == g || g->outside || g->tent || g->level <= 0 ||
	    cx < 0 || cx >= DUN_GRID || cy < 0 || cy >= DUN_GRID ||
	    g->cx < 0 || g->cx >= DUN_GRID || g->cy < 0 || g->cy >= DUN_GRID) return false;
	const int room = g->dun.map[g->cy][g->cx];
	if (room < 0 || g->dun.map[cy][cx] != room) return false;
	game_scene_copy(view,g);
	view->p.x += (g->cx - cx) * ROOM_W;
	view->p.y += (g->cy - cy) * ROOM_H;
	view->cx = cx; view->cy = cy;
	view->trans.active = false;
	view->auto_t = 0;
	if(!room_view_geometry(g,cx,cy,view))build_cell(view);
	return !view->room_invalid;
}

#include "room_state.inc"

/* Open special rooms still get a compatible reward model with No Shops. */
static void strip_shops(Game *g, uint32_t seed)
{
	if (!(g->challenges & CH_NO_SHOPS)) return;
	dungeon_remove_shops(&g->dun, seed);
}

static void shop_plan(Game *g, bool new_level);
static void reward_init(Game *g, uint32_t seed);

static void rain_to(Game *g, float goal, int ticks)
{
	g->rain_goal = goal;
	g->rain_rate = fabsf(goal - g->rain) / (float)ticks;
}

static void rain_step(Game *g)
{
	if (g->rain < g->rain_goal) g->rain = g->rain + g->rain_rate < g->rain_goal ? g->rain + g->rain_rate : g->rain_goal;
	else if (g->rain > g->rain_goal) g->rain = g->rain - g->rain_rate > g->rain_goal ? g->rain - g->rain_rate : g->rain_goal;
}

static bool begin_level(Game *g, int level, uint32_t seed, int tmpl)
{
	if (!dungeon_generate_with(&g->dun, level, seed, tmpl)) return false;
	strip_shops(g, seed);
	int px, py;
	if (level == 1 && g->rain > 0) rain_to(g, RAIN_GAIN, RAIN_RETURN);
	else if (level > 1 && g->rain > 0) rain_to(g, 0, RAIN_FADE);
	memset(g->village_walkers, 0, sizeof g->village_walkers);
	memset(g->village_dialogue, 0, sizeof g->village_dialogue);
	g->village_pending = 0; g->quest_actor = g->quest_npc = g->quest_phase = 0; g->quest_offer = false;
	g->death_tick = 0; g->reviving = false;
	g->tmpl = tmpl; g->tent = g->tent_ask = false;
	g->outside = false;
	g->level = level; g->seed = seed; g->rng = seed | 1; g->seen[0] = g->seen[1] = 0;
	reset_level_state(g);
	plan_room_models(g);
	shop_plan(g, true);
	dungeon_start(&g->dun, &g->cx, &g->cy, &px, &py);
	g->p.x = px < ROOM_W ? px : ROOM_W / 2;
	g->p.y = py < ROOM_H ? py : ROOM_H / 2;
	g->p.kx = g->p.ky = 0;
	g->p.bounce = g->p.hurt = 0;
	g->p.lower_floor = false;
	g->warp_lock = true;
	build_cell(g);
	const int here = g->dun.map[g->cy][g->cx];
	if (here >= 0) {
		const DunRoom *room = &g->dun.rooms[here];
		for (int i = 0; i < room->ndoors; i++) if (room->doors[i].status == DOOR_ENTRANCE) {
			g->p.lower_floor = room->doors[i].lower != 0;
			break;
		}
	}
	unstick(g);
	return !g->room_invalid;
}

/* Each class hands out its templates in the player's shuffled order, as the original's Dungeon_PickTemplateIndex does. */
const char *game_level_name(int level)
{
	static const char *const NAMES[14] = {
		"Destroy Agahnim", "Hyrule Castle", "Castle Basement", "Castle Prison", "Catacombs", "Sewers", "Rebel Village",
		"Lanmola's Lair", "Ancient Ruins", "Water Temple", "Dwarven Mining Town", "Moldorm's Lair", "Agahnim's Fortress", "Agahnim",
	};
	return level >= 0 && level < 14 ? NAMES[level] : "";
}

/* The HUD shows the level's name when Link arrives, after the alpha has climbed from -3. */
static void show_level_name(Game *g)
{
	g->name_show = true;
	g->name_hold = false;
	g->name_alpha = -3;
	g->name_dir = 1;
	g->name_timer = 0;
}

static void level_name_step(Game *g)
{
	if (!g->name_show) return;
	g->name_alpha += 0.05f * (float)g->name_dir;
	if (g->name_dir == 1 && g->name_alpha >= 1) {
		g->name_alpha = 1;
		if (!g->name_hold) { g->name_timer = NAME_HOLD; g->name_hold = true; }
	}
	if (g->name_timer > 0 && --g->name_timer == 0) { g->name_dir = -1; g->name_hold = false; }
	if (g->name_dir == -1 && g->name_alpha <= 0) { g->name_alpha = -3; g->name_dir = 1; g->name_show = false; }
}

bool game_start_level(Game *g, int level, uint32_t seed)
{
	int cls = dungeon_class(level), tmpl = -1;
	if (!g->seq_seed) g->seq_seed = seed | 1;
	if (cls >= 0 && cls < 6) tmpl = dungeon_sequence(g->seq_seed, cls, g->seq_pos[cls]);
	if (!begin_level(g, level, seed, tmpl)) return false;
	if (tmpl >= 0) g->seq_pos[cls]++;
	show_level_name(g);
	return true;
}

bool game_tent_after(int level) { return level >= 3 && level <= 11 && level % 2 == 1; }

static void enter_tent(Game *g)
{
	int px, py;
	g->tent = true; g->tent_ask = false;
	g->p.lower_floor = false;
	g->seen[0] = g->seen[1] = 0;
	reset_level_state(g);
	plan_room_models(g);
	dungeon_start(&g->dun, &g->cx, &g->cy, &px, &py);
	g->p.x = (float)px; g->p.y = (float)py;
	if(g->p.y<TENT_Y*TILE+TILE)g->p.y=TENT_Y*TILE+TILE;
	g->p.kx = g->p.ky = 0;
	g->p.bounce = g->p.hurt = 0;
	g->warp_lock = true;
	build_cell(g);
	unstick(g);
}

bool game_start_tent(Game *g)
{
	if (g->level < 1 || !dungeon_build_tent(&g->dun, g->level)) return false;
	enter_tent(g);
	return true;
}

bool game_restore(Game *g, int level, uint32_t seed, int cx, int cy, const uint32_t seen[2])
{
	if (level < 1) return false;
	g->death_tick = 0; g->reviving = false;
	g->outside = false;
	g->rain = g->rain_goal = 0; /* the sound begins with oIntro, which a saved game does not pass */
	if (g->tent) {
		g->level = level; g->seed = seed; g->rng = seed | 1;
		if (!dungeon_build_tent(&g->dun, level)) return false;
		enter_tent(g);
		return true;
	}
	if (!dungeon_generate_with(&g->dun, level, seed, g->tmpl)) return false;
	strip_shops(g, seed);
	if (cx < 0 || cy < 0 || cx >= DUN_GRID || cy >= DUN_GRID || g->dun.map[cy][cx] < 0) return false;
	g->level = level; g->seed = seed; g->rng = seed | 1; g->cx = cx; g->cy = cy;
	g->seen[0] = seen[0]; g->seen[1] = seen[1];
	reset_level_state(g);
	plan_room_models(g);
	shop_plan(g, false);
	g->p.lower_floor = false;
	g->warp_lock = true;
	build_cell(g);
	return !g->room_invalid;
}

static void build_room_from_data(Game *g, const RoomData *r)
{
	int n = 0;
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) g->tiles[y][x] = r->solid[y][x] ? 1 : 0;
	for (int i = 0; i < MAX_ACTORS; i++) g->enemies[i].alive = false;
	for (int i = 0; i < r->ninst && n < MAX_ACTORS; i++) {
		if (r->inst[i].type != INST_ENEMY) continue;
		enemy_spawn(g, &g->enemies[n], EN_OCTOROK, r->inst[i].x, r->inst[i].y, DROP_NONE);
		n++;
	}
}

static void build_room(Game *g, int room);
static void build_cell(Game *g);

void game_enter_room(Game *g, int room) { g->room = room; build_room(g, room); }

static void build_room(Game *g, int room)
{
	kinstone_reset(g);
	memset(g->pickups, 0, sizeof g->pickups);
 memset(g->pickup_origin,0,sizeof g->pickup_origin);
	if (g->carry_bomb) { g->p.carry = false; if (g->p.state == PS_LIFT) g->p.state = PS_FREE; g->carry_bomb = 0; }
	memset(g->bombs, 0, sizeof g->bombs);
	memset(g->shots, 0, sizeof g->shots);
	g->boomerang = (Boomerang){ 0 };
	g->beam = (Beam){ 0 };
	memset(g->beam_hit, 0, sizeof g->beam_hit);
	if (g->boss.carry || g->carry_shot || g->carry_bomb) { g->p.carry = false; if (g->p.state == PS_LIFT) g->p.state = PS_FREE; }
	g->carry_shot = 0; g->hinox_throw_anim = false;
	g->boss = (Boss){ 0 };
	const RoomData *data = rooms_get(room);
	if (data) { build_room_from_data(g, data); return; }
	srand(1000 + room);
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++)
			g->tiles[y][x] = (x == 0 || y == 0 || x == COLS - 1 || y == ROWS - 1) ? 1 : 0;
	g->tiles[0][COLS / 2] = g->tiles[ROWS - 1][COLS / 2] = 2;
	g->tiles[ROWS / 2][0] = g->tiles[ROWS / 2][COLS - 1] = 2;
	for (int i = 0; i < 10; i++) {
		int x = 2 + rand() % (COLS - 4), y = 2 + rand() % (ROWS - 4);
		if (abs(x - COLS / 2) > 1 || abs(y - ROWS / 2) > 1) g->tiles[y][x] = 1;
	}
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		*e = (Enemy){ 0 };
		if (i >= 3 + room % 3) continue;
		float x, y;
		do { x = (float)((2 + rand() % (COLS - 4)) * TILE + 8); y = (float)((2 + rand() % (ROWS - 4)) * TILE + 8); }
		while (game_wall(g, x, y));
		enemy_spawn(g, e, EN_OCTOROK, x, y, DROP_NONE);
	}
}

static void unstick(Game *g);

/* The way to the castle is four screens of the grid, none with tiles; the walls, bushes and gate stand on them as state of the Game. */
static void build_outside(Game *g)
{
	kinstone_reset(g);
	memset(g->effects, 0, sizeof g->effects);
	g->medallion_tick = g->shake_ticks = g->powder_tick = 0;
	memset(g->pickups, 0, sizeof g->pickups);
 memset(g->pickup_origin,0,sizeof g->pickup_origin);
	if (g->carry_bomb) { g->p.carry = false; if (g->p.state == PS_LIFT) g->p.state = PS_FREE; g->carry_bomb = 0; }
	memset(g->bombs, 0, sizeof g->bombs);
	memset(g->shots, 0, sizeof g->shots);
	memset(g->arrows, 0, sizeof g->arrows);
	memset(g->enemies, 0, sizeof g->enemies);
	g->boomerang = (Boomerang){ 0 };
	g->beam = (Beam){ 0 };
	memset(g->beam_hit, 0, sizeof g->beam_hit);
	g->hook = (Hook){ 0 };
	g->thrown.alive = false; memset(g->orb_waves, 0, sizeof g->orb_waves);
	g->boss = (Boss){ 0 };
	memset(g->tiles, 0, sizeof g->tiles);
}

void game_init(Game *g)
{
	memset(g, 0, sizeof *g);
	g->rng = 1; g->tmpl = -1;
	reward_init(g, 1);
	g->p = (Player){ .x = ROOM_W / 2, .y = ROOM_H / 2 + 24, .dir = 1, .hp = START_HP, .maxhp = START_HP };
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) g->p.inventory[i] = (InventorySlot){ -1, -1, 0, 1 };
	build_room(g, 0);
}

static void push(float *kx, float *ky, float dx, float dy, float speed)
{
	float len = sqrtf(dx * dx + dy * dy);
	if (len < 0.01f) { dx = 0; dy = 1; len = 1; }
	*kx = dx / len * speed;
	*ky = dy / len * speed;
}

uint32_t game_rnd(Game *g)
{
	uint32_t x = g->rng ? g->rng : 1;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return g->rng = x;
}

int game_irand(Game *g, int lo, int hi) { return lo + (int)(game_rnd(g) % (uint32_t)(hi - lo + 1)); }
bool game_prob(Game *g, float p) { return (float)(game_rnd(g) % 10000) < p * 10000.0f; }

int game_attack(const Player *p)
{
	const int a = combat_attack(p->sword, p->glove - 1) - p->curse_atk;
	return a > 0 ? a : 0;
}

int game_defense(const Player *p)
{
	const int d = combat_defense(p->tunic, p->shield - 1, p->glove - 1) - p->curse_def;
	return d > 0 ? d : 0;
}

static int normal_pickup_limit(const Game *g)
{
	/* Keep the ordinary loot limit; the extra slots are for source rupee patterns. */
	if (game_room_kind(g) == ROOM_SECRET_RUPEE) return MAX_PICKUPS;
 if(room_live(g))return g->room_runtime.count*8<KEY_SLOT?g->room_runtime.count*8:KEY_SLOT;
	return g->level > 0 && !g->outside && g->key_x >= 0 ? 7 : 8;
}

static void spawn_pickup_floor(Game *g, float x, float y, int kind, int amount, bool lower)
{
	for (int i = 0; i < normal_pickup_limit(g); i++) {
		if (g->pickups[i].alive) continue;
		g->pickups[i] = (Pickup){ x, y, kind, 600, true, amount, lower };
		g->egg_drop[i] = 0;
  g->pickup_origin[i]=0;
		return;
	}
}

void game_spawn_pickup(Game *g, float x, float y, int kind, int amount)
{
	spawn_pickup_floor(g, x, y, kind, amount, g->p.lower_floor);
}

/* Shared by treasure and enemy drops; the source type controls the coupon odds. */
static int coupon_pick_variant(int from, uint32_t roll)
{
	if (from == 2) return (const uint8_t[]){1,1,3,3,4,4,2}[roll % 7];
	if (from == 18) return (const uint8_t[]){0,0,0,0,1,1,1,1,1,1,2,3,3,4,4,5,5}[roll % 17];
	return (const uint8_t[]){0,0,0,1,5}[roll % 5];
}

static int orb_pick_variant(uint32_t roll)
{
	const int pick = roll % 9;
	return pick < 4 ? 0 : pick < 8 ? 1 : 2;
}

/* ItemExplosion for one class of the drop lists. `from` is the source's size class: 0 for pots, 15 or 16 for small enemies. */
void game_drop_item_floor(Game *g, float x, float y, int item, int from, bool lower)
{
	const Player *p = &g->p;
	if ((item == DROP_STOPWATCH && !stopwatch_allowed(g)) ||
	    (from == 15 && (item == DROP_LARGE_MAGIC || item == DROP_KINSTONE || item == DROP_ORB ||
	     item == DROP_GEM || item == DROP_SODA))) item = pick_drop(g, false, game_rnd(g));
	switch (item) {
	case HELD_OBJECTIVE_KEY: {
  const int cx=g->cx,cy=g->cy,old=room_context_enter(g,x,y);
  release_objective_key(g,x+(cx-g->cx)*ROOM_W,y+(cy-g->cy)*ROOM_H);
  room_context_leave(g,old);break;
 }
	case HELD_KEY: spawn_pickup_floor(g, x, y, PICK_KEY, 1, lower); break;
	case DROP_RUPEE: spawn_pickup_floor(g, x, y, PICK_RUPEE, combat_rupee_amount(from, game_rnd(g)), lower); break;
	case DROP_HEART: spawn_pickup_floor(g, x, y, PICK_HEART, HP_HEART, lower); break;
	case DROP_MAGIC: if (p->magic < MAX_MAGIC) spawn_pickup_floor(g, x, y, PICK_MAGIC, 4, lower); break;
	case DROP_LARGE_MAGIC: if (p->magic < MAX_MAGIC) spawn_pickup_floor(g, x, y, PICK_MAGIC, 32, lower); break;
	case DROP_BOMBS: spawn_pickup_floor(g, x, y, PICK_BOMBS, combat_bomb_amount(from, game_rnd(g)), lower); break;
	case DROP_ARROWS: if (p->quiver < arrow_room(g)) spawn_pickup_floor(g, x, y, PICK_ARROWS, combat_arrow_amount(from, game_rnd(g)), lower); break;
	case DROP_GEM: spawn_pickup_floor(g, x, y, PICK_GEM, gem_pick_index(game_rnd(g)), lower); break;
	case DROP_KINSTONE: spawn_pickup_floor(g, x, y, PICK_KINSTONE, kinstone_pick_color(game_rnd(g)), lower); break;
	case DROP_STOPWATCH: spawn_pickup_floor(g, x, y, PICK_STOPWATCH, 0, lower); break;
	case DROP_FAIRY: spawn_pickup_floor(g, x, y, PICK_FAIRY, 1, lower); break;
	case DROP_ORB: {
		const uint32_t roll = game_rnd(g);
		const int v = orb_pick_variant(roll), n = v < 2 && (roll >> 8) % 6 == 5 ? 2 : 1;
		spawn_pickup_floor(g, x, y, PICK_REWARD, (33 << 16) | (v << 8) | n, lower);
		break;
	}
	case DROP_SODA:
		spawn_pickup_floor(g, x, y, PICK_REWARD, (35 << 16) | ((game_rnd(g) % SODA_FLAVORS) << 8) | 1, lower);
		break;
	case DROP_COUPON:
		if (!(g->challenges & CH_NO_SHOPS))
			spawn_pickup_floor(g, x, y, PICK_REWARD, (48 << 16) | (coupon_pick_variant(from, game_rnd(g)) << 8) | 1, lower);
		break;
	case DROP_FOOD: {
		const int group = food_group(from, game_rnd(g));
		spawn_pickup_floor(g, x, y, PICK_FOOD, game_food_pick(group, game_rnd(g)), lower);
		break;
	}
	default: break;
	}
}

/* A defeated key carrier may be in a neighbouring cell or may have walked
   away from its original key site. Resolve the persistent key in its source. */
void game_drop_enemy_item(Game *g,const Enemy *e)
{
 int old=-1;
 if(e->held==HELD_OBJECTIVE_KEY && e->origin_cell){
  const int cell=e->origin_cell-1;
  old=room_context_enter(g,(cell%DUN_GRID-g->cx)*ROOM_W+128,(cell/DUN_GRID-g->cy)*ROOM_H+128);
 }
 if(e->held==HELD_OBJECTIVE_KEY)release_objective_key(g,e->x,e->y);
 else game_drop_item_floor(g,e->x,e->y,e->held,game_enemy_def(e->type)->from,e->lower);
 room_context_leave(g,old);
}

void game_drop_item(Game *g, float x, float y, int item, int from)
{
	game_drop_item_floor(g, x, y, item, from, g->p.lower_floor);
}

static bool chicken_lift(Game *g)
{
	Player *p = &g->p;
	if (g->level != 6 || g->tent) return false;
	const float x = p->x + DIR_DX[p->dir] * 14, y = p->y + LINK_ORIGIN_Y + DIR_DY[p->dir] * 13;
	int target = -1;
	float nearest = 1e6f;
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (!e->alive || e->type != EN_CHICKEN || e->lower != p->lower_floor ||
		    !mask_overlap_circle(enemy_mask(e), e->x, e->y - e->z, x, y, 8)) continue;
		const float distance = dist(x, y, e->x, e->y - e->z - 6);
		if (distance < nearest) { target = i; nearest = distance; }
	}
	if (target < 0) return false;
	Enemy *e = &g->enemies[target];
	g->carry_chicken = target + 1; p->state = PS_LIFT; p->st = LIFT_TICKS;
	p->carry_orb = p->carry_pot_drop = 0;
	e->vx = e->vy = 0;
	if (e->held) {
		/* Leave the egg accessible beside Link rather than under the bird. */
		for (int k = 0; k < normal_pickup_limit(g); k++) if (!g->pickups[k].alive) {
			spawn_pickup_floor(g, p->x, p->y + LINK_ORIGIN_Y, PICK_FOOD, e->held == 2 ? FOOD_GOLDEN_EGG : 18, e->lower);
			g->egg_drop[k] = e->head + 1;
			e->held = 0;
			break;
		}
	}
	return true;
}

static bool chicken_release(Game *g, bool thrown)
{
	if (!g->carry_chicken) return false;
	Player *p = &g->p;
	Enemy *e = &g->enemies[g->carry_chicken - 1];
	g->carry_chicken = 0;
	e->lower = p->lower_floor;
	e->x = p->x; e->y = p->y + LINK_ORIGIN_Y - 1;
	e->state = thrown ? ES_CHICKEN_THROW : ES_RUN;
	e->z = thrown ? 18 : 0; e->vz = thrown ? 0.75f : 0;
	e->vx = thrown ? DIR_DX[p->dir] * 4 : 0; e->vy = thrown ? DIR_DY[p->dir] * 4 : 0;
	p->carry = false;
	if (thrown) { p->state = PS_THROW; p->st = THROW_TICKS; g->chicken_throw_anim = true; }
	return true;
}

/* Probs_RandomItemClass_Pot gives an ordinary pot something with probability 0.22. */
static void drop_pot_floor(Game *g, float x, float y, bool lower)
{
	int item = DROP_NONE;
	if (game_prob(g, 0.22f)) item = combat_pick_drop(false, rod_mask(&g->p) != 0, g->p.items & ITEM_BOW, false, false, false, false, game_rnd(g));
	/* Probs_RandomItemClass_Pot: a heart-collecting curse makes a pot hold a heart a little more often */
	if (g->curse.on && g->curse.task == CT_COLLECT && g->curse.item == CI_HEARTS && item != DROP_HEART && game_prob(g, 0.12f)) item = DROP_HEART;
	game_drop_item_floor(g, x, y, item, 0, lower);
}

void game_drop_pot(Game *g, float x, float y) { drop_pot_floor(g, x, y, g->p.lower_floor); }

static void kill_link(Game *g)
{
	if (g->death_tick) return;
	game_restore_stolen(g);
	g->reviving = game_pendant_active(g, PEND_REVIVAL);
	if (g->reviving) {
		g->p.hurt = g->p.bounce = g->p.shock = 0;
		g->p.kx = g->p.ky = 0;
		g->p.cape_on = false;
	} else g->stats[GS_DEATHS]++;
	g->p.hp = 0;
	g->death_tick = 1;
	g->events |= EV_DIE;
}

/* LinkHit(dir, speed, time, damage): the hit lands unless Link is invincible; true when the hit took all of his health.
   `hearts` is the attacker's Attack, scaled by DEFENSE. The bounce holds Link at (speed, direction away from (fx, fy)) for `ticks`. */
bool game_link_hit(Game *g, float fx, float fy, float speed, int ticks, float hearts)
{
	Player *p = &g->p;
	if (g->death_tick || p->cape_on || p->hurt > 0 || p->bounce > 0) return false;
	p->hurt = HURT_TICKS;
	chicken_release(g, false);
	if (p->carry) { p->carry = false; g->events |= EV_BREAK; }
	p->state = PS_FREE; p->carry_orb = 0; g->hinox_throw_anim = false;
	game_sword_cancel(p);
	push(&p->kx, &p->ky, p->x - fx, p->y - fy, speed);
	p->bounce = ticks;
	g->events |= EV_HURT;
	if (game_tough(g)) hearts *= 1.5f; /* Enemy_Attack scales every hit LinkHit takes */
	const int armor = game_defense(p), cap = game_defense_cap(g);
	p->hp -= combat_link_damage(hearts, armor < cap ? armor : cap);
	if (p->hp > 0) return false;
	kill_link(g);
	return true;
}

/* Putting the sword away: UpdateState(1) ends the swing, the ready sword and the spin alike. */
void game_sword_cancel(Player *p)
{
	p->swing = 0;
	if (p->sword_mode == SM_SPIN) p->dir = p->sword_dir;
	p->sword_mode = SM_NONE;
	p->sword_t = 0;
}

/* LinkBounceBack: thrown away without damage and without the invincibility that follows a hit. */
bool game_link_bounce(Game *g, float fx, float fy, float speed, int ticks)
{
	Player *p = &g->p;
	if (p->bounce > 0) return false;
	chicken_release(g, false);
	if (p->carry) { p->carry = false; g->events |= EV_BREAK; }
	p->state = PS_FREE; p->carry_orb = 0; g->hinox_throw_anim = false;
	game_sword_cancel(p);
	push(&p->kx, &p->ky, p->x - fx, p->y - fy, speed);
	p->bounce = ticks;
	g->events |= EV_CLINK;
	return true;
}

/* Shield_Hit: true when the projectile at (x, y) was turned away. */
bool game_shield_blocks(const Game *g, float x, float y, int kind)
{
	const Player *p = &g->p;
	if (p->hurt > 0 || p->bounce > 0 || p->carry || p->state != PS_FREE || p->swing > 0 || p->sword_mode != SM_NONE || p->shield < 1) return false;
	const float angle = atan2f(-(y - (p->y - 6)), x - p->x) * 180.0f / 3.14159265f;
	return combat_shield_blocks(p->shield - 1, p->dir, kind, angle);
}

/* oSword's blade placement per facing (1 up, 2 down, 3 left, 4 right) and swing frame, relative to Link's origin minus one row. */
static const struct { signed char x, y, image, xs, ys; short a; } SWORD[5][14] = {
	[1] = { {5,-7,0,-1,1,-90}, {3,-11,1,-1,1,-90}, {1,-15,2,-1,1,-90}, {0,-21,3,-1,1,-90}, {-1,-17,1,1,1,0}, {-5,-21,0,1,1,0}, {-5,-21,0,1,1,0}, {-5,-21,0,1,1,0}, {-5,-21,0,1,1,0}, {-9,-15,1,-1,1,0}, {-11,-10,2,-1,1,0}, {-14,-6,3,-1,1,0}, {-14,-6,3,-1,1,0}, {-14,-6,3,-1,1,0}, },
	[2] = { {-2,-5,0,-1,1,90}, {-1,-2,1,-1,1,90}, {0,1,2,-1,1,90}, {1,5,3,-1,1,90}, {1,1,1,1,1,180}, {4,5,0,1,1,180}, {4,5,0,1,1,180}, {4,5,0,1,1,180}, {4,5,0,1,1,180}, {8,-1,1,-1,1,180}, {10,-3,2,-1,1,180}, {14,-5,3,-1,1,180}, {14,-5,3,-1,1,180}, {14,-5,3,-1,1,180}, },
	[3] = { {-1,-8,0,-1,1,0}, {-6,-7,1,-1,1,0}, {-8,-6,2,-1,1,0}, {-13,-6,3,-1,1,0}, {-9,-8,1,1,1,90}, {-14,-4,0,1,1,90}, {-14,-4,0,1,1,90}, {-14,-4,0,1,1,90}, {-14,-4,0,1,1,90}, {-9,0,1,-1,1,90}, {-6,4,2,-1,1,90}, {-1,7,3,-1,1,90}, {-1,7,3,-1,1,90}, {-1,7,3,-1,1,90}, },
	[4] = { {1,-8,0,1,1,0}, {6,-7,1,1,1,0}, {8,-6,2,1,1,0}, {13,-6,3,1,1,0}, {10,-7,1,1,-1,90}, {14,-4,0,1,-1,90}, {14,-4,0,1,-1,90}, {14,-4,0,1,-1,90}, {14,-4,0,1,-1,90}, {9,0,1,1,1,-90}, {6,4,2,1,1,-90}, {1,7,3,1,1,-90}, {1,7,3,1,1,-90}, {1,7,3,1,1,-90}, },
};

SwordPose game_sword_pose(const Player *p, int f)
{
	if (f < 0) f = 0;
	if (f > 13) f = 13;
	const int d = p->dir + 1;
	return (SwordPose){ p->x + SWORD[d][f].x, p->y + LINK_ORIGIN_Y - 1 + SWORD[d][f].y, SWORD[d][f].image,
	                    SWORD[d][f].xs, SWORD[d][f].ys, SWORD[d][f].a };
}

/* oSword's InFrontOfLink: a target counts only when its origin is on the side Link faces. */
static bool in_front_of_link(const Player *p, float x, float y)
{
	const float lx = p->x, ly = p->y + LINK_ORIGIN_Y;
	switch (p->dir) {
	case 0: return y <= ly;
	case 1: return y >= ly;
	case 2: return x <= lx;
	default: return x >= lx;
	}
}

/* True when the blade, during the frames it hurts, overlaps a target's mask: its sword-level pixels, placed, flipped and
   turned as oSword does. `front` adds InFrontOfLink, which every enemy hit needs. */
bool game_sword_hits(const Player *p, const Mask *m, float x, float y, bool front)
{
	if (!SWING_HITTING(p)) return false;
	/* The spin overrides SwordCollision: a circle of 16 plus the sword index about Link's chest, from every side. */
	if (p->sword_mode == SM_SPIN)
		return mask_overlap_circle(m, x, y, p->x, p->y + LINK_ORIGIN_Y - 6, 16.0f + (float)p->sword);
	if (front && !in_front_of_link(p, x + (float)m->ax, y + (float)m->ay)) return false;
	const SwordPose s = game_sword_pose(p, SWING_FRAME(p));
	const int level = p->sword < 0 ? 0 : p->sword > MAX_SWORD ? MAX_SWORD : p->sword;
	const Mask *blade = level == 0 ? &MASK_SWORD[s.image] : &MASK_SWORD_UPGRADES[(level - 1) * 4 + s.image];
	return mask_overlap_xf(blade, s.x, s.y, s.xscale, s.yscale, s.angle, m, x, y);
}

int game_sword_class(const Player *p) { return p->sword_mode == SM_SPIN ? WC_SPIN : WC_SWORD; }

/* GameMaker distance_to_object measures the gap between bounding boxes. */
bool game_sword_near(const Player *p, const Mask *m, float x, float y, float distance)
{
	if (!p->swing && p->sword_mode == SM_NONE) return false;
	const SwordPose s = game_sword_pose(p, SWING_FRAME(p));
	const int level = p->sword < 0 ? 0 : p->sword > MAX_SWORD ? MAX_SWORD : p->sword;
	const Mask *blade = level == 0 ? &MASK_SWORD[s.image] : &MASK_SWORD_UPGRADES[(level - 1) * 4 + s.image];
	float l, t, r, b;
	mask_rect(m, x, y, &l, &t, &r, &b);
	const float a = s.angle * 3.14159265f / 180, c = cosf(a), sn = sinf(a);
	float sl = s.x + 64, st = s.y + 64, sr = s.x - 64, sb = s.y - 64;
	for (int i = 0; i < 4; i++) {
		const float dx = ((i & 1) ? blade->r + 1 : blade->l) * s.xscale;
		const float dy = ((i & 2) ? blade->b + 1 : blade->t) * s.yscale;
		const float bx = s.x + dx * c + dy * sn, by = s.y - dx * sn + dy * c;
		sl = fminf(sl, bx); sr = fmaxf(sr, bx); st = fminf(st, by); sb = fmaxf(sb, by);
	}
	const float dx = fmaxf(0, fmaxf(l - sr, sl - r)), dy = fmaxf(0, fmaxf(t - sb, st - b));
	return dx * dx + dy * dy <= distance * distance;
}

bool game_link_touches(const Player *p, const Mask *m, float x, float y)
{
	return mask_overlap(&MASK_LINK_HIT[0], p->x, p->y + LINK_ORIGIN_Y, m, x, y);
}
static bool player_free(const Game *g, float x, float y);

/* After a room change, moves the player to the nearest free spot so they never start inside scenery. */
static void unstick(Game *g)
{
	Player *p = &g->p;
	if (player_free(g, p->x, p->y)) return;
	for (int d = 2; d < 120; d += 2)
		for (int oy = -d; oy <= d; oy += 2)
			for (int ox = -d; ox <= d; ox += 2) {
				if (ox != -d && ox != d && oy != -d && oy != d) continue;
				float x = p->x + ox, y = p->y + oy;
				if (x > 8 && y > 8 && x < ROOM_W - 8 && y < ROOM_H - 8 && player_free(g, x, y)) { p->x = x; p->y = y; return; }
			}
}

static void change_cell(Game *g, int side)
{
	Player *p = &g->p;
	if (g->outside) {
		g->room += side == SIDE_TOP ? -1 : 1;
		p->y = side == SIDE_TOP ? OUTSIDE_VIEW_H - 12 : 12;
		build_outside(g);
		unstick(g);
		return;
	}
	const float along = side % 2 ? p->y - 2 : p->x;
	int nx, ny;
	const DunSide *edge = &g->edges[side];
	/* Even a forced move past the scroll threshold must respect the live
	   lock/shutter on Link's floor. The dungeon graph only knows the link. */
	int r = edge->kind == DUN_OPEN || !tile_solid(door_tile_at(g, side, along, p->lower_floor))
	    ? dungeon_cross_floor(&g->dun, g->cx, g->cy, side, (int)floorf(along), p->lower_floor, &nx, &ny) : DUN_BLOCKED;
	if (r == DUN_BLOCKED || (r == DUN_EXIT && p->carry)) {
		p->x -= SDX[side] * 8; p->y -= SDY[side] * 8;
		return;
	}
	if (r == DUN_EXIT) {
		int hp = p->hp, level = g->level;
		const bool tent = g->tent;
		if (!g->tent && game_tent_after(g->level)) game_start_tent(g);
		else if (game_start_level(g, game_next_level(g->level), g->seed * 1664525u + 1013904223u)) p->hp = hp;
		if (level != g->level || tent != g->tent) g->stair_arrival = 24;
		g->events |= EV_STAIRS;
		return;
	}
	/* Keep a rollback only for genuine room changes; internal rebases never
	   rebuild. A rejected destination cannot strand Link inside its walls. */
	static Game before;
	game_scene_copy(&before,g);before.room_runtime=g->room_runtime;
	/* A doorway keeps Link on its own floor. Only stairs and warps change it. */
	g->cx = nx; g->cy = ny;
	if (side == SIDE_LEFT) p->x = ROOM_W - 12;
	else if (side == SIDE_RIGHT) p->x = 12;
	else if (side == SIDE_TOP) p->y = ROOM_H - 12;
	else p->y = 12;
	g->warp_lock = false;
	build_cell(g);
	if(g->room_invalid){*g=before;g->events|=EV_ERROR;g->got=GOT_SEALED_DOOR;g->got_timer=90;return;}
	unstick(g);
}

/* House destinations come from the original room-template properties. The return doorway
   is reconstructed from the destination, so a save inside needs no new save fields. */
static bool village_door_action(Game *g)
{
	if (g->outside || g->tent || g->level != 6) return false;
	int room = g->dun.map[g->cy][g->cx];
	for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
		const VillageDoor *d = &VILLAGE_DOORS[i];
		const DunRoom *outside = &g->dun.rooms[d->area];
		int cell_x = outside->gx + d->x / 256, cell_y = outside->gy + d->y / 256;
		float x = fmaxf(24, fminf(232, (float)(d->x % 256))), y = fmaxf(24, fminf(175, (float)(d->y % 256 - DUN_Y_SHIFT)));
		const int inside_id = g->dun.map[d->dest_y][d->dest_x];
		if (inside_id < 0 || inside_id >= g->dun.nrooms) continue;
		const DunRoom *inside = &g->dun.rooms[inside_id];
		int exit_y = d->dest_y + inside->gh - 1;
		if (room == d->area && g->cx == cell_x && g->cy == cell_y && g->p.dir == DIR_UP && fabsf(g->p.x - x) <= 20 && fabsf(g->p.y - y) <= 38) {
			g->cx = d->dest_x; g->cy = exit_y; g->p.x = 128; g->p.y = 175;
			g->warp_lock = true; build_cell(g); unstick(g); g->events |= EV_STAIRS; return true;
		}
		if (g->cx == d->dest_x && g->cy == exit_y && g->p.dir == DIR_DOWN && g->p.y >= 160 && fabsf(g->p.x - 128) < 30) {
			g->cx = cell_x; g->cy = cell_y; g->p.x = x; g->p.y = y + 25;
			g->warp_lock = true; build_cell(g); unstick(g); g->events |= EV_STAIRS; return true;
		}
	}
	return false;
}

/* The three isolated mine interiors have no dungeon-door link. Rebuild
   the exterior door from the source building on return, including on load. */
static bool mine_door_action(Game *g)
{
	Player *p = &g->p;
	if (g->outside || g->tent || g->level != 10) return false;
	if (p->dir == DIR_UP) for (int i = 0; i < MINE_STORE_COUNT; i++) {
		const RtRect *q = &g->mine_store[i];
		const int x = q->x + q->w / 2 - 8, y = q->y + q->h;
		if (!q->w || p->lower_floor != g->mine_store_lower[i] || fabsf(p->x - x) > 14 || p->y < y || p->y > y + 25 || g->dun.map[0][i] < 0) continue;
		g->cx = i; g->cy = 0; p->x = 128; p->y = 175; p->lower_floor = false;
		g->warp_lock = true; build_cell(g); unstick(g); g->events |= EV_STAIRS;
		return true;
	}
	if (g->cy != 0 || g->cx >= MINE_STORE_COUNT || p->dir != DIR_DOWN ||
	    p->y < 160 || fabsf(p->x - 128) > 24 || !g->nshops) return false;
	const int shop = g->cx;
	const int cx = shop == 1 ? 4 : 3, cy = shop == 0 ? 3 : 2;
	g->cx = cx; g->cy = cy;
	build_cell(g);
	const RtRect *q = &g->mine_store[shop];
	p->x = q->x + q->w / 2 - 8; p->y = q->y + q->h + 12;
	p->lower_floor = g->mine_store_lower[shop];
	g->warp_lock = true; unstick(g); g->events |= EV_STAIRS;
	return true;
}

/* Interact with a cabinet from below, in its own village interior. */
static bool village_machine_action(Game *g)
{
	if (g->outside || g->tent || g->level != 6 || g->p.dir != DIR_UP) return false;
	int room = g->dun.map[g->cy][g->cx];
	if (room < 0) return false;
	const DunRoom *r = &g->dun.rooms[room];
	int model = -1;
	for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++)
		if (r->gx == VILLAGE_DOORS[i].dest_x && r->gy == VILLAGE_DOORS[i].dest_y) { model = VILLAGE_DOORS[i].template_index; break; }
	if (model == VILLAGE_SODA_MODEL && g->cy == r->gy &&
	    g->p.x >= VILLAGE_SODA_X - 4 && g->p.x <= VILLAGE_SODA_X + 26 &&
	    g->p.y >= VILLAGE_SODA_Y + 36 && g->p.y <= VILLAGE_SODA_Y + 56) {
		g->soda_offer = true; return true;
	}

	for (unsigned i = 0; i < VILLAGE_MACHINE_COUNT; i++) {
		const VillageMachine *m = &VILLAGE_MACHINES[i];
		float x = m->x - (g->cx - r->gx) * 256, y = m->y - (g->cy - r->gy) * 256;
		if (m->template_index == model && fabsf(g->p.x - x) <= 11 && g->p.y >= y && g->p.y <= y + 28) {
			g->village_machine = (uint8_t)m->kind; return true;
		}
	}
	return false;
}

/* Original path points from each walking villager's Create event, relative to the template. */
typedef struct { int n, count; int16_t x[6], y[6]; int8_t order[9]; } VillagePath;
static const VillagePath VILLAGE_PATHS[4] = {
	{ 6, 9, {0,56,56,56,-56,-56}, {0,0,-48,48,0,-48}, {0,1,2,1,3,1,4,5,4} },
	{ 3, 4, {0,168,0}, {0,0,168}, {0,1,0,2} },
	{ 3, 4, {0,0,-80}, {0,-96,-96}, {0,1,2,1} },
	{ 3, 4, {0,80,-80}, {0,0,0}, {0,1,0,2} }
};
static int village_walker(const VillageNpc *n)
{
	if (n->model == 5 && n->x == 304 && n->y == 304) return 0;
	if (n->model == 0 && n->x == 264 && n->y == 248) return 1;
	if (n->model == 1 && n->x == 176 && n->y == 344) return 2;
	if (n->model == 1 && n->x == 336 && n->y == 248) return 3;
	return -1;
}
int game_village_npc_pose(const Game *g, int index, float *x, float *y, int *dir, bool *walking)
{
	if (index < 0 || (unsigned)index >= VILLAGE_NPC_COUNT) return -1;
	const VillageNpc *n = &VILLAGE_NPCS[index]; int id = village_walker(n);
	const VillageWalker *w = id < 0 ? NULL : &g->village_walkers[id];
	*x = w && w->initialized ? w->x : n->x; *y = w && w->initialized ? w->y : n->y;
	*dir = w && w->initialized ? w->dir : DIR_DOWN; *walking = w && w->initialized && w->wait == 0;
	return id;
}
static void village_walkers_step(Game *g)
{
	if (g->outside || g->tent || g->level != 6) return;
	for (unsigned i = 0; i < VILLAGE_NPC_COUNT; i++) {
		const VillageNpc *n = &VILLAGE_NPCS[i]; int id = village_walker(n); if (id < 0) continue;
		VillageWalker *w = &g->village_walkers[id]; const VillagePath *p = &VILLAGE_PATHS[id];
		if (!w->initialized) { *w = (VillageWalker){ .x = n->x, .y = n->y, .target = 1, .wait = game_irand(g, 45, 75), .dir = DIR_DOWN, .initialized = true }; continue; }
		if (w->wait > 0 && --w->wait == 0 && game_prob(g, 0.5f)) {
			w->dir = game_irand(g, DIR_UP, DIR_RIGHT); w->wait = game_irand(g, 45, 75);
		}
		if (w->wait > 0) continue;
		int point = p->order[w->target]; float dx = n->x + p->x[point] - w->x, dy = n->y + p->y[point] - w->y;
		if (fabsf(dx) <= 0.25f && fabsf(dy) <= 0.25f) { w->x = n->x + p->x[point]; w->y = n->y + p->y[point]; w->target = (w->target + 1) % p->count; w->wait = game_irand(g, 45, 75); continue; }
		if (fabsf(dx) > 0.25f) { w->dir = dx < 0 ? DIR_LEFT : DIR_RIGHT; w->x += dx < 0 ? -0.25f : 0.25f; }
		else if (fabsf(dy) > 0.25f) { w->dir = dy < 0 ? DIR_UP : DIR_DOWN; w->y += dy < 0 ? -0.25f : 0.25f; }
	}
}

static int village_quest_actor(const VillageNpc *n)
{
	if (n->model == 14 && n->x == 48 && n->y == 56) return VQ_LIBRARIAN;
	if (n->model == 18 && n->x == 128 && n->y == 80) return VQ_MIRROR_LADY;
	if (n->model == 12 && n->x == 176 && n->y == 160) return VQ_POTION_KEEPER;
	if (n->model == 3 && n->x == 424 && n->y == 40) return VQ_TREEMAN;
	if (n->model == 4 && n->x == 112 && n->y == 328) return VQ_KING;
	return -1;
}

bool game_quest_use_powder(Game *g)
{
	if (!g || !(g->p.quest.items & VQ_POWDER) || !game_can_open_menu(g) || g->p.carry) return false;
	const int cost = magic_cost(g, 3);
	if (g->p.magic < cost) { dialogue_open(&g->dlg, "Not enough magic."); return true; }
	g->p.magic -= cost;
	game_sword_cancel(&g->p);
	static const int dx[] = { 0, 0, -12, 12 }, dy[] = { -29, 2, -6, -6 };
	g->powder_dir = g->p.dir;
	g->powder_x = g->p.x + dx[g->p.dir]; g->powder_y = g->p.y + LINK_ORIGIN_Y + dy[g->p.dir];
	g->powder_lower = g->p.lower_floor; g->powder_hit = false; g->powder_tick = 1;
	g->events |= EV_POWDER;
	return true;
}

bool game_quest_use_medallion(Game *g)
{
	if (!g || !(g->p.quest.items & VQ_MEDALLION) || !game_can_open_menu(g) || g->p.carry) return false;
	const int cost = magic_cost(g, 16);
	if (g->p.magic < cost) { dialogue_open(&g->dlg, "Not enough magic."); return true; }
	g->p.magic -= cost;
	game_sword_cancel(&g->p);
	g->medallion_tick = 1;
	g->medallion_rng = g->rng ^ 0x705ba90du;
	g->shake_ticks = 300; g->shake_amount = 0.8f;
	g->events |= EV_FIRE;
	return true;
}

enum { QPH_PEZO_ASK = 4, QPH_PEZO_GIVE, QPH_DORIS_READ, QPH_DORIS_FAREWELL, QPH_PRISONER_GIFT };

static void add_rupees(Game *g, int amount);

static bool pezo_action(Game *g)
{
	int selected=-1;
	for(int i=0;i<g->njails;i++)if(prison_can_talk(g,i)){selected=i;break;}
	if(selected<0)return false;
	PrisonJail *j=&g->jails[selected];
	g->prison_talking=selected+1;j->frame=j->id==10;j->image=j->frame;j->timer=60;
	const int cell=j->cell,id=j->id;
	if (id) {
		uint8_t *state = &j->line;
		const unsigned count = PRISONER_DIALOGUE[id].count;
		const char *const *lines = PRISONER_DIALOGUE[id].lines;
		if (id == 9) {
			if (*state) dialogue_open(&g->dlg, "Only 1 fortune allowed, good luck to you.");
			else {
				char fortune[160];
				if (g->prisoner_fortunes == PRISONER_FORTUNE_MASK) g->prisoner_fortunes = 0;
				int unused[PRISONER_FORTUNE_COUNT], n = 0;
				for (unsigned i = 0; i < count; i++)
					if (!(g->prisoner_fortunes & (1u << i))) unused[n++] = i;
				const int reading = unused[game_irand(g, 0, n - 1)];
				g->prisoner_fortunes |= 1u << reading;
				snprintf(fortune, sizeof fortune, "Here is your fortune: %s", lines[reading]);
				dialogue_open(&g->dlg, fortune);
				*state = 1;
			}
		} else {
			const unsigned line = (*state & 127) % (count - (id == 1 && (*state & 128) ? 1 : 0));
			dialogue_open(&g->dlg, lines[line]);
			*state = (*state & 128) | (line + 1);
			if (id == 1 && line == 2) g->quest_phase = QPH_PRISONER_GIFT;
		}
		if(g->prisoner_id[cell]==id)g->prisoner_lines[cell]=j->line;
		return true;
	}
	if ((g->p.quest.completed & VQ_LETTER_DELIVERED) || (g->p.quest.items & VQ_LETTER))
		dialogue_open(&g->dlg, "Please deliver my letter to my friend. You will find her in the rebel village. Thank you.");
	else {
		dialogue_open(&g->dlg, "Hello young lad, my name is Pezo, could I ask you for a favor?");
		g->quest_actor = VQ_PEZO + 1; g->quest_phase = 1;
	}
	return true;
}

void game_quest_answer(Game *g, bool accept)
{
	if (!g || !g->quest_offer || !g->quest_actor) return;
	const int actor = g->quest_actor - 1;
	if (actor == VQ_PEZO) {
		g->quest_offer = false;
		if (!accept) {
			g->quest_actor = 0;
			dialogue_open(&g->dlg, "Ok, thanks anyways, goodbye my friend.");
		} else if (g->quest_phase != QPH_PEZO_ASK) {
			dialogue_open(&g->dlg, "Great! I have a friend who lives in the rebel village, she is ill and I can only assume she is on her last breath. Could you deliver a letter to her?");
			g->quest_phase = QPH_PEZO_ASK;
		} else {
			dialogue_open(&g->dlg, "Thank you! Here is the letter. You will find the rebel village through the catacombs and below the sewers. Stay safe and farewell!");
			g->quest_phase = QPH_PEZO_GIVE;
		}
		return;
	}
	if (!g->quest_npc) return;
	unsigned i = g->quest_npc - 1;
	g->quest_offer = false; g->quest_actor = g->quest_npc = 0;
	if (i >= VILLAGE_NPC_COUNT) return;
	const VillageNpc *n = &VILLAGE_NPCS[i]; int result = game_quest_exchange(g, actor, accept);
	int response = result == VQ_EXCHANGED ? 2 : 3;
	if (result == VQ_NO_CAPACITY) { dialogue_open(&g->dlg, "Not enough inventory space. Your item is safe."); return; }
	if (result != VQ_EXCHANGED && result != VQ_DECLINED) return;
	if (response < n->response_count) dialogue_open(&g->dlg, VILLAGE_DIALOGUE[n->response_first + response]);
	if (result == VQ_EXCHANGED) g->events |= EV_ITEM;
}

static bool village_npc_action(Game *g)
{
	if (g->outside || g->tent || g->level != 6) return false;
	int room = g->dun.map[g->cy][g->cx]; if (room < 0) return false;
	const DunRoom *r = &g->dun.rooms[room]; int model = room < 6 ? room : -1;
	for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) if (r->gx == VILLAGE_DOORS[i].dest_x && r->gy == VILLAGE_DOORS[i].dest_y) { model = VILLAGE_DOORS[i].template_index; break; }
	for (unsigned i = 0; i < VILLAGE_NPC_COUNT; i++) {
		const VillageNpc *n = &VILLAGE_NPCS[i]; if (n->model != model) continue;
		float nx, ny; int dir; bool walking; game_village_npc_pose(g, (int)i, &nx, &ny, &dir, &walking);
		float x = nx + 8 - (g->cx - r->gx) * 256, y = ny + 8 - (g->cy - r->gy) * 256 - DUN_Y_SHIFT;
		if (fabsf(g->p.x - x) <= 22 && fabsf(g->p.y - y) <= 22 && n->count > 0 && i < sizeof g->village_dialogue) {
			if (n->model == 9 && n->x == 192 && n->y == 338) {
				if (g->p.quest.items & VQ_LETTER) {
					dialogue_open(&g->dlg, "Cough, cough...I don't feel very good. I only wish I knew how my friend Pezo was doing. I haven't seen him in 8 years. He was captured during the rebellion. They would have sent him to jail. Oh! You have a letter from Pezo?! Thank you very much! Here, take this reward for your troubles, it is all that I own.");
					g->quest_phase = QPH_DORIS_READ;
				} else if (g->p.quest.completed & VQ_LETTER_DELIVERED)
					dialogue_open(&g->dlg, "Farewell...\\\\\\my...\\\\\\friend...");
				else dialogue_open(&g->dlg, VILLAGE_DIALOGUE[n->first]);
				return true;
			}
			int actor = village_quest_actor(n);
			int status = actor < 0 ? VQ_UNAVAILABLE : village_quest_status(&g->p.quest, actor);
			if (status == VQ_ALREADY_DONE && n->response_count) {
				int repeat = actor == VQ_TREEMAN ? 4 : actor == VQ_KING ? 2 : 1;
				if (repeat >= n->response_count) repeat = n->response_count - 1;
				dialogue_open(&g->dlg, VILLAGE_DIALOGUE[n->response_first + repeat]); return true;
			}
			if (status == VQ_OFFER && n->response_count) {
				g->quest_actor = (uint8_t)(actor + 1); g->quest_npc = (uint8_t)(i + 1);
				int response = 0;
				const char *text = VILLAGE_DIALOGUE[n->response_first + response];
				dialogue_open(&g->dlg, *text == '?' ? text + 1 : text);
				g->quest_phase = actor == VQ_LIBRARIAN ? 2 : actor == VQ_TREEMAN ? 3 : 1; return true;
			}
			/* Zelda switches to her response after the first conversation closes. */
			if (n->model == 9 && n->x == 100 && n->y == 288 && g->village_dialogue[i] && n->response_count) {
				dialogue_open(&g->dlg, VILLAGE_DIALOGUE[n->response_first]); return true;
			}
			/* The elder gives one wishing stone after his first dialogue. */
			if (n->model == 15 && n->x == 120 && n->y == 104 && n->response_count && (g->sold[g->cy * DUN_GRID + g->cx] & VILLAGE_ELDER_GIFT)) {
				int line = g->village_dialogue[i] > 1 ? 1 : g->village_dialogue[i];
				if (line >= n->response_count) line = n->response_count - 1;
				dialogue_open(&g->dlg, VILLAGE_DIALOGUE[n->response_first + line]);
				if (g->village_dialogue[i] < 1) g->village_dialogue[i]++;
				return true;
			}
			int line = g->village_dialogue[i] % n->count;
			dialogue_open(&g->dlg, VILLAGE_DIALOGUE[n->first + line]);
			g->village_dialogue[i] = (uint8_t)((line + 1) % n->count);
			if ((n->model == 9 && n->x == 100 && n->y == 288) || (n->model == 15 && n->x == 120 && n->y == 104)) g->village_pending = (uint8_t)(i + 1);
			return true;
		}
	}
	return false;
}

/* Link's wall mask, the 16x16 box every one of his sprites carries, as offsets from (x, y). His feet sit LINK_ORIGIN_Y
   below the position, so the box runs from 10 above it to 6 below. */
#define WL ((float)MASK_LINK_WALL.l)
#define WR ((float)MASK_LINK_WALL.r + 1)
#define WT ((float)(MASK_LINK_WALL.t + LINK_ORIGIN_Y))
#define WB ((float)(MASK_LINK_WALL.b + 1 + LINK_ORIGIN_Y))

/* LowerFloor removes the upper floor in the original. Keep this boundary
   even if we had to fall back to a simpler wall outline. The bridge deck,
   stair throat and projected upper door approaches replace that floor. */
bool game_floor_supports(const Game *g, float x, float feet, bool lower)
{
	if(x<0 || feet<0 || x>=ROOM_W || feet>=ROOM_H){
		const Game *q=room_query(g,&x,&feet);
		if(q)return game_floor_supports(q,x,feet,lower);
	}
	if (lower || g->outside || g->level <= 0 || !g->relief.split_floor) return true;
	const RoomRelief *r = &g->relief;
	return !floor_at(r, x, feet) || on_bridge(r, x, feet) ||
	    stair_gap(r, x, feet) || game_outline_gap(r, g->edges, x, feet, false);
}

static bool player_free(const Game *g, float x, float y)
{
	if (!game_floor_supports(g, x, y + LINK_ORIGIN_Y, g->p.lower_floor)) return false;
	if (!box_free(g, x, y + LINK_ORIGIN_Y, &MASK_LINK_WALL)) return false;
	for (int i = 0; i < MAX_ACTORS; i++) {
		const Enemy *e = &g->enemies[i];
		if (e->alive && e->type == EN_GURU_BAR && e->lower == g->p.lower_floor &&
		    mask_overlap_rect(&MASK_LINK_WALL, x, y + LINK_ORIGIN_Y, e->x - 8, e->y - 8, e->x + 8, e->y + 8)) return false;
		if (e->alive && e->lower == g->p.lower_floor && e->energy > 0.05f && e->type >= EN_CANNON && e->type <= EN_BEAMOS &&
		    mask_overlap_rect(&MASK_LINK_WALL, x, y + LINK_ORIGIN_Y, e->x - 8, e->y + (e->type == EN_BEAMOS ? 0 : -8), e->x + 8, e->y + (e->type == EN_BEAMOS ? 16 : 8))) return false;
	}
	return true;
}

bool game_player_free(const Game *g, float x, float y) { return player_free(g, x, y); }

static bool fall_spot_safe(const Game *g, float x, float y)
{
	const int tile = link_tile_at(g, x, y);
	const int terrain = link_terrain_at(g, x, y, tile);
	return x + WL >= 0 && x + WR <= ROOM_W && y + WT >= 0 && y + WB <= ROOM_H &&
	    tile != 3 && (tile < TILE_MOVE_LEFT || tile > TILE_MOVE_DOWN) &&
	    terrain != TILE_HOLE && terrain != TILE_SPIKES && player_free(g, x, y);
}

/* A doorway can lead straight onto a pit before this room has a recorded safe spot. */
static bool find_fall_spot(Game *g)
{
	const Player *p = &g->p;
	if (g->fall_valid && g->fall_lower == p->lower_floor && fall_spot_safe(g, g->fall_x, g->fall_y)) return true;
	g->fall_valid = false;
	g->fall_lower = p->lower_floor;
	/* Prefer an interior floor position; use a finer search for narrow walkways. */
	for (int stride = 8; stride >= 2 && !g->fall_valid; stride /= 4) {
		float best = INFINITY;
		for (int y = TILE; y < ROOM_H - TILE; y += stride)
			for (int x = TILE; x < ROOM_W - TILE; x += stride) {
				const float dx = x - p->x, dy = y - p->y;
				const float d = dx * dx + dy * dy;
				if (d >= best || !fall_spot_safe(g, x, y)) continue;
				best = d;
				g->fall_x = x; g->fall_y = y; g->fall_valid = true;
			}
	}
	return g->fall_valid;
}

#include "link_motion.inc"

/* oPushBlock: a single 16px move; reveal treasure only at the end. */
static void push_switch_step(Game *g)
{
	PushSwitch *b = &g->relief.push;
	if (g->outside || !b->moving) return;
	const float step = fminf(0.75f, 16 - b->moved);
	b->x += DX[b->dir] * step; b->y += DY[b->dir] * step;
	b->moved += step;
	if (b->moved < 16) return;
	b->moving = false; b->done = true;
	g->opened[g->cy * DUN_GRID + g->cx] |= (uint8_t)((b->dir + 1) << 4);
	reveal_switch_chest(g);
}

static void push_switch_start(Game *g, int dir)
{
	PushSwitch *b = &g->relief.push;
	Player *p = &g->p;
	if (g->outside || !b->present || b->done || b->moving || dir != p->dir || p->push < PUSH_DELAY) return;
	const float x = p->x + DX[dir] * 11;
	const float y = p->y + (WT + WB) * 0.5f + DY[dir] * 11;
	if (!push_block_at(g, x, y) || !push_destination(g, b, dir)) return;
	const Mask block = { 0, 0, 15, 15, 0, 0, 0, NULL };
	for (int i = 0; i < MAX_ACTORS; i++) {
		const Enemy *e = &g->enemies[i];
		if (e->alive && e->lower == g->p.lower_floor && mask_overlap(&block, b->x + DX[dir] * TILE, b->y + DY[dir] * TILE, enemy_mask(e), e->x, e->y)) return;
	}
	b->dir = dir; b->moving = true;
}

/* CheckStairs: the narrow centre takes over at 0.5 px/tick when both landings are clear. */
static bool interior_stair_step(Game *g, const Input *in)
{
	Player *p = &g->p;
	if (g->outside || g->level < 1 || g->auto_t || (!g->stair_dir && !g->relief.nstairs)) return false;
	if (!g->stair_dir) {
		if (p->state != PS_FREE || p->bounce || p->shock || p->sword_mode != SM_NONE || p->swing || g->hook.mode != HOOK_IDLE) return false;
		for (int i = 0; i < g->relief.nstairs; i++) {
			const RtRect *q = &g->relief.stairs[i];
			const bool vertical = (q->kind - RT_STAIR_LOW_TOP) % 2 == 0;
			const int start = vertical ? q->y : q->x, end = start + (vertical ? q->h : q->w);
			const float along = vertical ? p->y + LINK_ORIGIN_Y : p->x;
			const float lateral = vertical ? p->x : p->y + LINK_ORIGIN_Y;
			const float centre = (vertical ? q->x : q->y) + 16.0f;
			if (fabsf(lateral - centre) > 8 || along < start || along >= end) continue;
			const uint32_t positive = vertical ? IN_DOWN : IN_RIGHT, negative = vertical ? IN_UP : IN_LEFT;
			const bool forward = (in->down & positive) && !(in->down & negative);
			const bool backward = (in->down & negative) && !(in->down & positive);
			if (!((forward && along < start + 4) || (backward && along >= end - 4))) continue;
			const float goal = forward ? end : start - 1;
			float left,top,right,bottom;game_room_bounds(g,&left,&top,&right,&bottom);
   if(goal<(vertical?top:left)+8 || goal>=(vertical?bottom:right)-8)continue;
			bool clear = true;
			for (float a = lateral; fabsf(a - centre) >= 0.5f && clear; a += a < centre ? 0.5f : -0.5f)
				clear = player_free(g, vertical ? a : along, (vertical ? along : a) - LINK_ORIGIN_Y);
			const int sign = forward ? 1 : -1;
			const bool origin_floor = p->lower_floor;
			p->lower_floor = false; /* GameMaker draws and moves Link on Upper during the flight. */
			for (float a = along; clear && (a - goal) * sign < 0; a += sign * 0.5f)
				clear = player_free(g, vertical ? centre : a, (vertical ? a : centre) - LINK_ORIGIN_Y) &&
				    terrain_at_floor(g, vertical ? centre : a, vertical ? a : centre, p->lower_floor) != TILE_HOLE;
			const bool low_at_start = q->kind == RT_STAIR_LOW_TOP || q->kind == RT_STAIR_LOW_LEFT;
			const bool destination_lower = forward != low_at_start;
			if (origin_floor == destination_lower) { p->lower_floor = origin_floor; continue; }
			const bool origin = origin_floor;
			p->lower_floor = destination_lower;
			clear = clear && player_free(g, vertical ? centre : goal, (vertical ? goal : centre) - LINK_ORIGIN_Y) &&
			    terrain_at_floor(g, vertical ? centre : goal, vertical ? goal : centre, destination_lower) != TILE_HOLE;
			p->lower_floor = origin;
			if (!clear) continue;
			g->stair_start_x = p->x; g->stair_start_y = p->y;
			g->stair_origin = origin;
			if (vertical) p->x = centre; else p->y = centre - LINK_ORIGIN_Y;
			g->stair_lower = destination_lower;
			p->lower_floor = false;
			g->stair_end = goal;
			g->stair_dir = 1 + (vertical ? (forward ? DIR_DOWN : DIR_UP) : (forward ? DIR_RIGHT : DIR_LEFT));
			g->events |= EV_STAIRS;
			break;
		}
		if (!g->stair_dir) return false;
	}
	const int dir = g->stair_dir - 1;
	p->dir = dir;
	const float along = DY[dir] ? p->y + LINK_ORIGIN_Y : p->x;
	const float step = fminf(0.5f, fabsf(g->stair_end - along));
	const bool landing = fabsf(g->stair_end - along) <= 0.5f;
	if (landing) p->lower_floor = g->stair_lower;
	const float x = p->x + step * DX[dir], y = p->y + step * DY[dir];
	if (!player_free(g, x, y) || terrain_at_floor(g, x, y + LINK_ORIGIN_Y, p->lower_floor) == TILE_HOLE) {
		p->lower_floor = g->stair_origin;
		p->x = g->stair_start_x; p->y = g->stair_start_y;
		g->stair_dir = 0;
		return true;
	}
	p->x = x; p->y = y;
	p->anim++;
	if (landing) g->stair_dir = 0;
	return true;
}

static void change_room(Game *g, int dx, int dy)
{
	if (g->outside) {
		g->p.x -= dx * 8; g->p.y -= dy * 8; /* only the seam lanes lead out of a screen, and start_scroll takes those */
		return;
	}
	if (g->level > 0) {
		/* Internal boundaries are handled by the continuous rebase, even
		   while Link's centre is still just outside the receiving cell. */
		const int side=dy<0?SIDE_TOP:dy>0?SIDE_BOTTOM:dx<0?SIDE_LEFT:SIDE_RIGHT;
		if(dungeon_same_room(&g->dun,g->cx,g->cy,side)){
   if(g->p.x<0 || g->p.x>=ROOM_W || g->p.y<0 || g->p.y>=ROOM_H)room_rebase(g,side);
   return;
  }
		change_cell(g, dy < 0 ? SIDE_TOP : dy > 0 ? SIDE_BOTTOM : dx < 0 ? SIDE_LEFT : SIDE_RIGHT);
		return;
	}
	const RoomData *cur = rooms_get(g->room);
	if (cur) {
		int next = cur->nbr[dy < 0 ? 0 : dy > 0 ? 1 : dx < 0 ? 2 : 3];
		if (next < 0) { /* closed edge: push the player back inside */
			g->p.x += -dx * 8; g->p.y += -dy * 8;
			return;
		}
		g->room = next;
	} else {
		g->room += dx + dy * 4;
		if (g->room < 0) g->room = 0;
	}
	build_room(g, g->room);
	if (dx) g->p.x = dx > 0 ? 12 : ROOM_W - 12;
	if (dy) g->p.y = dy > 0 ? 12 : ROOM_H - 12;
	unstick(g);
}

static uint32_t cell_hash(const Game *g, uint32_t salt)
{
	uint32_t h = g->seed ^ (uint32_t)g->level * 2654435761u ^ (uint32_t)(g->cy * DUN_GRID + g->cx + 1) * 40503u ^ salt * 2246822519u;
	h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
	return h;
}

static int clampi(int v, int hi) { return v > hi ? hi : v; }

static void say(Game *g, int what, int frames)
{
	g->got = what; g->got_timer = frames;
}

/* A second full-inventory message while the first is still up would only stutter. */
static void refuse_full(Game *g)
{
	if (g->got == GOT_FULL && g->got_timer > 0) return;
	say(g, GOT_FULL, 90);
	g->events |= EV_ERROR;
}

void game_soda_answer(Game *g, bool accept)
{
	if (!g->soda_offer) return;
	g->soda_offer = false;
	if (!accept) return;
	if (g->p.rupees < 15) { say(g, GOT_POOR, 90); return; }
	const int flavor = game_irand(g, 0, SODA_FLAVORS - 1);
	const int slot = soda_slot(g, &g->p, game_slot_cap(g), flavor, 1);
	if (slot < 0 || !game_inventory_add_stock(&g->p, game_slot_cap(g), 35, flavor, 1)) { refuse_full(g); return; }
	g->p.rupees -= 15;
	g->got_index = flavor;
	say(g, GOT_SODA, 150);
	g->events |= EV_ITEM;
}


/* CurseTreasure_HeartPiece and CurseTreasure_Rupees: the treasure that ends a curse is not spoiled by it. */
static bool final_treasure;

/* HealthAdd: the health curse refuses a heal, and a heal under the drain curse restarts its countdown. */
static void heal(Game *g, int amount, bool force)
{
	Player *p = &g->p;
	if (amount > 0 && !force && !final_treasure) {
		if (game_cursed(g, CE_HEALTH)) return;
		if (game_cursed(g, CE_DRAIN)) g->curse.drain = CURSE_DRAIN_DELAY;
	}
	if (amount > 0 && !force && game_pendant_active(g, PEND_HEALTH)) amount = (amount * 5 + 3) / 4;
	p->hp = clampi(p->hp + amount, p->maxhp);
}

/* MagicAdd: the magic curse refuses a refill. */
static void add_magic(Game *g, int amount)
{
	if (game_cursed(g, CE_MAGIC)) return;
	g->p.magic = clampi(g->p.magic + amount, MAX_MAGIC);
}

/* Item_Consume for rupees: the collect task counts them first, then the rupee curse zeroes what the wallet would take. */
static void add_rupees(Game *g, int amount)
{
	if (amount > 0 && game_pendant_active(g, PEND_WEALTH)) amount = (amount * 6 + 4) / 5;
	game_curse_task(g, CT_COLLECT, CI_RUPEES, amount);
	if (game_cursed(g, CE_RUPEES) && !final_treasure) return;
	int cap = game_rupee_cap(g) - game_stolen_rupees(g);
	/* A legacy save may already exceed its challenge cap. Keep that balance. */
	if (g->p.rupees < cap) g->p.rupees = clampi(g->p.rupees + amount, cap);
	g->stats[GS_RUPEES] += (uint32_t)amount;
}

/* HeartPieceAdd after the collect task counted it. */
static void take_container(Game *g)
{
	Player *p = &g->p;
	game_curse_task(g, CT_COLLECT, CI_CONTAINER, 1);
	if (p->maxhp < game_max_hp(g)) p->maxhp += HP_HEART;
	heal(g, p->maxhp, false);
	g->events |= EV_CONTAINER;
}

static int tough_index(int index, bool tough) { return index >= 13 || !tough ? index : index + 1; }

/* The Tough curse moves every standing enemy one index up the energy table, keeping the damage it took; lifting it clamps them back. */
static void retune_enemies(Game *g, bool before, bool after)
{
	if (before == after) return;
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (!e->alive) continue;
		const int index = enemy_base_energy_index(e);
		const float old_max = combat_energy(tough_index(index, before)), new_max = combat_energy(tough_index(index, after));
		if (new_max > old_max) e->energy += new_max - old_max;
		else if (e->energy > new_max) e->energy = new_max;
	}
}

static void curse_lift(Game *g)
{
	const bool was = game_tough(g);
	g->curse.on = false;
	g->p.curse_atk = g->p.curse_def = 0;
	retune_enemies(g, was, game_tough(g));
}

void game_curse_task(Game *g, int task, int item, int amount)
{
	if (!curse_progress(&g->curse, task, item, amount)) return;
	curse_lift(g);
	dialogue_open(&g->dlg, "Task completed!\\You are now uncursed.");
}

/* GenerateCurse and the oCursed that stands in for the chest's item. The roll depends only on where the chest stands. */
static void curse_player(Game *g, uint32_t salt)
{
	const Player *p = &g->p;
	CurseWorld w = { .no_shops = (g->challenges & CH_NO_SHOPS) != 0, .no_map = game_no_map(g), .tough = (g->challenges & CH_TOUGH) != 0,
		.magic = rod_mask(p) != 0, .has_pendant = p->pendants != 0, .attack_over_3 = game_attack(p) > 3, .defense_at_least_3 = game_defense(p) >= 3,
		.container_ok = p->maxhp < game_max_hp(g) };
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++)
			if (g->tiles[y][x] == 7 || g->tiles[y][x] == TILE_LARGE_CHEST) w.treasures++;
	uint32_t rng = cell_hash(g, salt + 5) | 1;
	const bool was = game_tough(g);
	curse_generate(&g->curse, &w, &rng);
	if (g->curse.effect == CE_ATTACK) g->p.curse_atk = CURSE_PENALTY;
	if (g->curse.effect == CE_DEFENSE) g->p.curse_def = CURSE_PENALTY;
	retune_enemies(g, was, game_tough(g));
	char text[320];
	curse_message(&g->curse, text, sizeof text);
	dialogue_open(&g->dlg, text);
	g->events |= EV_ERROR;
}

/* Hands `what` over; `amount` is the class of a meal. False, with the message, when the inventory has no room for a new kind. */
static bool give_ex(Game *g, int what, int amount)
{
	Player *p = &g->p;
	if (what == GOT_BOW && (amount < 0 || amount > 1 ||
	    ((p->items & ITEM_BOW) && game_bow_variant(p) >= amount) ||
	    (p->stolen_items & (1u << USE_BOW)))) return false;
	const int tool_cell = reward_cell(p, what);
	if (tool_cell == -1) { refuse_full(g); return false; }
	const int cls = what == GOT_FOOD ? 13 : (what == GOT_POTION || what == GOT_ANTIDOTE) ? 36 : -1;
	const int variant = what == GOT_FOOD ? amount : what == GOT_ANTIDOTE ? 3 : 0;
	if (what == GOT_FOOD && (amount < 0 || amount >= FOOD_COUNT)) return false;
	if ((what == GOT_FOOD && p->food[amount] + held_consumable(g, 13, amount) >= MAX_FOOD) ||
	    (what == GOT_POTION && p->potions + held_consumable(g, 36, 0) >= MAX_POTIONS) ||
	    (what == GOT_ANTIDOTE && p->antidotes + held_consumable(g, 36, 3) >= MAX_POTIONS)) { refuse_full(g); return false; }
	if ((what == GOT_PENDANT && (amount < 0 || amount >= PENDANT_TYPES || (p->pendants & (1u << amount)))) || !slot_free(g, what) || ((what == GOT_TUNIC || what == GOT_SWORD || what == GOT_SHIELD || what == GOT_GLOVE) && game_equipment_blocked(g, what)) || (what == GOT_BAG && p->bag >= MAX_INVENTORY_BAG_LEVEL) || (what == GOT_FOOD && p->food[amount] >= MAX_FOOD)) {
		refuse_full(g);
		return false;
	}
	if (cls >= 0 && !game_inventory_add_stock(p, game_slot_cap(g), cls, variant, 1)) { refuse_full(g); return false; }
	switch (what) {
	case GOT_RUPEES: add_rupees(g, CHEST_RUPEES); break;
	case GOT_BOMBS: p->bombs = p->bombs >= bomb_room(g) ? p->bombs : clampi(p->bombs + 5, bomb_room(g)); g->events |= EV_ITEM; break;
	case GOT_KEY: if (p->keys < MAX_KEYS) p->keys++; g->events |= EV_ITEM; break;
	case GOT_MASTER_KEY: p->items |= ITEM_MASTER_KEY; g->events |= EV_ITEM; break;
	case GOT_MOON_PEARL: p->items |= ITEM_MOON_PEARL; g->events |= EV_ITEM; break;
	case GOT_MAP: g->has_map = true; g->events |= EV_ITEM; break;
	case GOT_COMPASS: g->has_compass = true; g->events |= EV_ITEM; break;
	case GOT_BOOMERANG: p->items |= ITEM_BOOMERANG; g->events |= EV_ITEM; break;
	case GOT_BOW: p->items |= ITEM_BOW; g->events |= EV_ITEM; break;
	case GOT_HOOKSHOT: p->items |= ITEM_HOOKSHOT; g->events |= EV_ITEM; break;
	case GOT_ROD: p->items |= ITEM_ROD; p->rod_owned |= 1u << 2; p->rod_kind = 2; p->rod_charges[2] = 16; add_magic(g, MAX_MAGIC); g->events |= EV_ITEM; break;
	case GOT_LAMP: p->items |= ITEM_LAMP; g->events |= EV_ITEM; break;
	case GOT_ARROWS: p->quiver = add_stock(p->quiver, 10, arrow_room(g)); g->events |= EV_ITEM; break;
	case GOT_POTION: if (!game_potion_selected_count(p)) p->potion_kind = 0; g->events |= EV_ITEM; break;
	case GOT_FOOD: g->got_index = amount; g->events |= EV_ITEM; break;
	case GOT_ANTIDOTE: g->events |= EV_ITEM; break;
	case GOT_BAG: p->bag++; game_inventory_compact(g); g->events |= EV_ITEM; break;
	case GOT_TUNIC: p->tunic++; g->events |= EV_ITEM; break;
	case GOT_SWORD: p->sword++; g->events |= EV_ITEM; break;
	case GOT_SHIELD: p->shield++; g->events |= EV_ITEM; break;
	case GOT_GLOVE: p->glove++; g->events |= EV_ITEM; break;
	case GOT_PENDANT: p->pendants |= 1u << amount; g->got_index = amount; g->events |= EV_ITEM; break;
	case GOT_HEALTH: heal(g, p->maxhp, false); break;
	case GOT_CONTAINER: take_container(g); break;
	}
	if (cls >= 0) {
		inventory_refresh_use(p, what == GOT_FOOD ? USE_FOOD : what == GOT_ANTIDOTE ? USE_ANTIDOTE : USE_POTION);
	}
	reward_store(p, tool_cell, what);
	if (what == GOT_BOW) { p->inventory[tool_cell].item_index = amount; g->got_index = amount; }
	g->got = what;
	g->got_timer = 150;
	return true;
}

static bool recover_inventory_pickup(Game *g, int payload);

int game_reward_kind(Reward r)
{
	switch (r.cls) {
	case 0: return r.amount ? GOT_ARROW_QUIVER : GOT_NONE;
	case 1: return GOT_ARROWS;
	case 2: return GOT_BAG;
	case 4: return GOT_BOMB_BAG;
	case 5: return GOT_BOMBS;
	case 6: return GOT_BOOMERANG;
	case 7: return GOT_BOW;
	case 9: return GOT_CAPE;
	case 10: return GOT_COMPASS;
	case 13: return GOT_FOOD;
	case 14: return GOT_GEM;
	case 15: return GOT_GEM_BAG;
	case 16: return GOT_GLOVE;
	case 18: return GOT_CONTAINER;
	case 19: return GOT_HOOKSHOT;
	case 20: return GOT_KEY;
	case 21: return GOT_MASTER_KEY;
	case 23: return GOT_KINSTONE;
	case 24: return GOT_LAMP;
	case 27: return GOT_MAGIC;
	case 28: return GOT_MAP;
	case 31: return GOT_MOON_PEARL;
	case 33: return GOT_ORB;
	case 34: return GOT_PENDANT;
	case 35: return GOT_SODA;
	case 36: return r.variant == 3 ? GOT_ANTIDOTE : GOT_POTION;
	case 38: return GOT_RING;
	case 39: return GOT_ROD_VARIANT;
	case 40: return GOT_RUPEES;
	case 41: return GOT_SHIELD;
	case 44: return GOT_SWORD;
	case 45: return GOT_SECRET;
	case 46: return GOT_TUNIC;
	case 48: return GOT_COUPON;
	default: return GOT_NONE;
	}
}

static bool reward_upgrade(int cls)
{
	return cls == 2 || cls == 7 || cls == 16 || cls == 41 || cls == 44 || cls == 46;
}

/* A stored offer is for a specific tier, independent of current equipment. */
static int reward_next_tier(const Player *p, int cls)
{
	switch (cls) {
	case 2: return p->bag;
	case 7: return (p->items & ITEM_BOW) ? game_bow_variant(p) + 1 : 0;
	case 16: return p->glove;
	case 41: return p->shield;
	case 44: return p->sword + 1;
	case 46: return p->tunic + 1;
	default: return -1;
	}
}

static bool reward_limit_eligible(int pool) { return pool == REWARD_CHEST; }
static bool store_pool(int pool) { return pool == REWARD_SHOP || pool >= REWARD_WEAPONS; }

static int reward_delay(int value, uint32_t roll) { return value * (1000 + roll % 1500u) / 1000; }

static void reward_init(Game *g, uint32_t seed)
{
	uint32_t rng = (seed ^ 0x63419f51u) | 1;
	for (int i = 0; i < REWARD_CLASSES; i++) g->reward_limit[i] = reward_delay(REWARD_START[i], xs(&rng));
}

static void reward_record(Game *g, Reward r, bool tick)
{
	if (r.cls == 20 || r.cls >= REWARD_CLASSES) return;
	if (tick) for (int i = 0; i < REWARD_CLASSES; i++) if (g->reward_limit[i]) g->reward_limit[i]--;
	if (REWARD_DELAY[r.cls]) g->reward_limit[r.cls] = reward_delay(REWARD_DELAY[r.cls], game_rnd(g));
}

/* The GameMaker non-duplicatable list includes goods anywhere on this level,
   even in shops Link hasn't visited. Sold goods no longer reserve a variant. */
typedef struct { uint8_t mask[REWARD_CLASSES]; } RewardPresence;

static void reserve_reward(RewardPresence *present, Reward r)
{
	if (!r.amount || r.variant >= 8) return;
	switch (r.cls) {
	case 0: case 2: case 4: case 6: case 7: case 9: case 10: case 15: case 16: case 19: case 21:
	case 24: case 28: case 31: case 34: case 38: case 39: case 41: case 44: case 46:
		present->mask[r.cls] |= 1u << r.variant;
		break;
	}
}

static RewardPresence reward_presence(const Game *g)
{
	RewardPresence present = {0};
	for (int i = 0; i < MAX_GROUND_REWARDS; i++) reserve_reward(&present, g->ground_rewards[i].item);
	for (int cell = 0; cell < CELLS; cell++) for (int i = 0; i < SHOP_ITEMS; i++)
		if (!(g->sold[cell] & (1u << i))) reserve_reward(&present, g->stock[cell][i].item);
	/* Equipment Link explicitly dropped in this screen uses the same reservation. */
	for (int i = 0; i < MAX_PICKUPS; i++) {
		const Pickup *k = &g->pickups[i];
		if (k->alive && k->kind == PICK_INVENTORY)
			reserve_reward(&present, (Reward){ k->amount >> 16, (k->amount >> 8) & 255, 1 });
	}
	return present;
}

static int highest_tier(unsigned mask, int owned, int offset)
{
	for (int v = 7; v >= 0 && v + offset > owned; v--)
		if (mask & (1u << v)) return v + offset;
	return owned;
}

static unsigned reward_available_variants(const Game *g, const RewardPresence *present, int cls, int pool)
{
	const Player *p = &g->p;
	if (cls == 38) return 15u & ~(p->rings | present->mask[cls]);
	if (cls == 39) return 63u & ~(rod_mask(p) | present->mask[cls]);
	unsigned mask = ((1u << PENDANT_TYPES) - 1u) & ~(p->pendants | present->mask[cls]);
	if (!store_pool(pool) || g->level < 6) mask &= ~(1u << PEND_SECRETS);
	if (game_no_map(g)) mask &= ~(1u << PEND_DIRECTION);
	return mask;
}

static bool reward_allowed(const Game *g, int cls, int pool, const RewardPresence *present)
{
	const Player *p = &g->p;
	if (reward_limit_eligible(pool) && g->reward_limit[cls]) return false;
	if (cls == 34 || cls == 38 || cls == 39) return reward_available_variants(g, present, cls, pool) != 0;
	const unsigned exists = present->mask[cls];
	if (reward_upgrade(cls) ? highest_tier(exists, -1, 0) >= reward_next_tier(p, cls) : exists != 0) return false;

	switch (cls) {
	case 0: return !(p->items & ITEM_ARROW_QUIVER);
	case 1: return store_pool(pool) || ((p->items & ITEM_BOW) && p->quiver < arrow_room(g));
	case 2: return !(g->challenges & CH_TINY_INVENTORY) && p->bag < MAX_INVENTORY_BAG_LEVEL;
	case 4: return !(p->items & ITEM_BOMB_BAG);
	case 5: return store_pool(pool) || p->bombs < bomb_room(g);
	case 6: return !(p->items & ITEM_BOOMERANG);
	case 7: return !(p->stolen_items & (1u << USE_BOW)) &&
	    (!(p->items & ITEM_BOW) || (store_pool(pool) && game_bow_variant(p) == 0));
	case 9: return !(p->items & ITEM_CAPE);
	case 10: case 28: {
		int visited = 0;
		for (int i = 0; i < g->dun.nrooms; i++) {
			const DunRoom *r = &g->dun.rooms[i];
			bool seen = false;
			for (int y = r->gy; y < r->gy + r->gh && !seen; y++)
				for (int x = r->gx; x < r->gx + r->gw && !seen; x++) {
					const int id = y * DUN_GRID + x;
					seen = ((g->seen[id / 32] >> (id % 32)) & 1u) != 0;
				}
			visited += seen;
		}
		return g->level > 0 && g->level != 6 && g->level != 10 && !game_no_map(g) &&
		    !(p->pendants & (1u << PEND_DIRECTION)) && visited * 5 <= g->dun.nrooms * 3 &&
		    !(cls == 10 ? g->has_compass : g->has_map);
	}
	case 13: return !g->opt[GO_NO_FOOD];
	case 15: return !(p->items & ITEM_GEM_BAG);
	case 16: case 41: case 44: case 46: {
		if (game_equipment_blocked(g, game_reward_kind((Reward){ .cls = cls }))) return false;
		const int glove = highest_tier(present->mask[16], p->glove, 1);
		const int sword = highest_tier(present->mask[44], p->sword, 0);
		const int shield = highest_tier(present->mask[41], p->shield, 1);
		const int tunic = highest_tier(present->mask[46], p->tunic, 0);
		const int points = (cls == 44 || (cls == 16 && p->glove > 0)) ?
		    sword + 1 + (glove > 1 ? glove - 1 : 0) : tunic + shield + (glove > 0);
		return !defense_too_high(g->level, points);
	}
	case 18: return p->maxhp < game_max_hp(g);
	case 19: return !(p->items & ITEM_HOOKSHOT);
	case 20: return p->keys < MAX_KEYS;
	case 21: return !(p->items & ITEM_MASTER_KEY);
	case 24: return !(p->items & ITEM_LAMP) && !game_no_lights(g);
	case 27: return store_pool(pool) || (p->magic < MAX_MAGIC && !game_cursed(g, CE_MAGIC));
	case 31: return !(p->items & ITEM_MOON_PEARL);
	case 45: return store_pool(pool);
	case 48: return !(g->challenges & CH_NO_SHOPS);
	default: return true;
	}
}

static int reward_variant(uint32_t mask, uint32_t roll)
{
	int n = 0;
	for (unsigned m = mask; m; m &= m - 1) n++;
	if (!n) return 0;
	int pick = roll % (uint32_t)n;
	for (int i = 0; i < 32; i++)
		if ((mask & (1u << i)) && pick-- == 0) return i;
	return 0;
}

static Reward reward_make(const Game *g, int cls, int pool, uint32_t h, const RewardPresence *present)
{
	Reward r = { .cls = cls, .amount = 1 };
	const Player *p = &g->p;
	if (reward_upgrade(cls)) r.variant = reward_next_tier(p, cls);
	switch (cls) {
	case 1: r.amount = combat_arrow_amount(store_pool(pool) ? 4 : 2, h); break;
	case 5: r.amount = combat_bomb_amount(store_pool(pool) ? 4 : 2, h); break;
	case 13: r.variant = game_food_pick(food_group(store_pool(pool) ? 4 : pool == REWARD_KIN_GREEN ? 5 : pool == REWARD_KIN_BLUE ? 6 : 2, h >> 9), h >> 17); break;
	case 14: r.variant = gem_pick_index(h); break;
	case 23: r.variant = kinstone_pick_color(h); break;
	case 33: {
		static const uint8_t count[] = {3,3,3,4,4,5};
		r.variant = pool == REWARD_TREASURES ? 2 : pool == REWARD_MAGIC ? (int)(h % 2) : orb_pick_variant(h);
		const bool large_stack = pool == REWARD_CHEST || pool == REWARD_LARGE || pool == REWARD_SHOP ||
		    pool == REWARD_MAGIC || pool == REWARD_KIN_GREEN;
		r.amount = r.variant == 2 ? 1 : large_stack ? count[(h >> 8) % 6] : 1 + ((h >> 8) % 6 == 5);
		break;
	}
	case 34: r.variant = reward_variant(reward_available_variants(g, present, cls, pool), h); break;
	case 35: {
		static const uint8_t shop[] = {1,2,2,3,3,4}, chest[] = {1,1,1,1,2,2,2,3};
		r.variant = h % SODA_FLAVORS;
		r.amount = pool == REWARD_SHOP ? shop[(h >> 8) % 6] : pool == REWARD_KIN_GREEN ? 2 + ((h >> 8) & 1) :
		    pool == REWARD_CHEST || pool == REWARD_LARGE ? chest[(h >> 8) % 8] : 1;
		break;
	}
	case 36: r.variant = pool == REWARD_FOODS ? 4 : pool == REWARD_POTIONS ? h % 4 : h % 5; break;
	case 38: r.variant = reward_variant(reward_available_variants(g, present, cls, pool), h); break;
	case 39: r.variant = reward_variant(reward_available_variants(g, present, cls, pool), h); r.amount = 16; break;
	case 48: r.variant = coupon_pick_variant(2, h); break;
	case 40: {
		const int amount = combat_rupee_amount(pool == REWARD_CHEST ? 2 : pool == REWARD_KIN_RED ? 7 : pool == REWARD_KIN_GOLD ? 8 : pool == REWARD_KIN_GREEN ? 5 : 6, h);
		r.amount = clampi(amount, pool == REWARD_CHEST && g->level <= 2 ? 150 : 300);
		break;
	}
	}
	return r;
}

/* These counters count offers created, even after a sale. The seven source
   counters are shared, but only a general shop checks most of them. */
static bool shop_created_limit(int cls, int pool)
{
	if (cls == 18 && store_pool(pool)) return true;
	return pool == REWARD_SHOP && (cls == 1 || cls == 5 || cls == 20 || cls == 27 || cls == 33 || cls == 35);
}

static Reward reward_roll(const Game *g, int pool, uint32_t *rng, const RewardPresence *present, const uint8_t *created)
{
	const RewardWeight *table = REWARD_POOLS[pool];
	int total = 0;
	Reward candidates[REWARD_POOL_CAP];
	uint8_t weight[REWARD_POOL_CAP] = {0};
	for (int i = 0; i < REWARD_POOL_CAP && table[i].weight; i++) {
		const int cls = table[i].cls;
		if ((created && created[cls] && shop_created_limit(cls, pool)) ||
		    !reward_allowed(g, cls, pool, present)) continue;
		candidates[i] = reward_make(g, cls, pool, xs(rng), present);
		weight[i] = table[i].weight; total += weight[i];
	}
	if (!total) return (Reward){0};
	int pick = xs(rng) % (uint32_t)total;
	for (int i = 0; i < REWARD_POOL_CAP; i++) {
		if (pick < weight[i]) return candidates[i];
		pick -= weight[i];
	}
	return (Reward){0};
}

static int reward_refusal(const Game *g, Reward r)
{
	const Player *p = &g->p;
	const int what = game_reward_kind(r), v = r.variant, cls = r.cls;
	if (!r.amount) return GOT_FULL;
	if (reward_upgrade(cls) && v < reward_next_tier(p, cls)) return GOT_OWNED;
	if (reward_upgrade(cls) && v != reward_next_tier(p, cls)) return GOT_FULL;
	switch (cls) {
	case 0: return p->items & ITEM_ARROW_QUIVER ? GOT_OWNED : 0;
	case 1: return !(p->items & ITEM_BOW) || p->quiver >= arrow_room(g) ? GOT_FULL : 0;
	case 2: return p->bag >= MAX_INVENTORY_BAG_LEVEL || (g->challenges & CH_TINY_INVENTORY) ? GOT_FULL : 0;
	case 4: return p->items & ITEM_BOMB_BAG ? GOT_OWNED : 0;
	case 5: return p->bombs >= bomb_room(g) ? GOT_FULL : 0;
	case 6: return p->items & ITEM_BOOMERANG ? GOT_OWNED : !slot_free(g, what) ? GOT_FULL : 0;
	case 7: return (p->stolen_items & (1u << USE_BOW)) ? GOT_OWNED : !slot_free(g, what) ? GOT_FULL : 0;
	case 15: return p->items & ITEM_GEM_BAG ? GOT_OWNED : 0;
	case 16: case 41: case 44: case 46: return game_equipment_blocked(g, what) ? GOT_FULL : 0;
	case 18: return p->maxhp >= game_max_hp(g) ? GOT_FULL : 0;
	case 20: return p->keys >= MAX_KEYS ? GOT_FULL : 0;
	case 19: return p->items & ITEM_HOOKSHOT ? GOT_OWNED : !slot_free(g, what) ? GOT_FULL : 0;
	case 21: return p->items & ITEM_MASTER_KEY ? GOT_OWNED : 0;
	case 31: return p->items & ITEM_MOON_PEARL ? GOT_OWNED : 0;
	case 24: return p->items & ITEM_LAMP ? GOT_OWNED : game_no_lights(g) ? GOT_FULL : 0;
	case 27: return p->magic >= MAX_MAGIC || game_cursed(g, CE_MAGIC) ? GOT_FULL : 0;
	case 28: return g->has_map ? GOT_OWNED : game_no_map(g) ? GOT_FULL : 0;
	case 10: return g->has_compass ? GOT_OWNED : game_no_map(g) ? GOT_FULL : 0;
	case 34: return (p->pendants & (1u << v)) ? GOT_OWNED : (v == PEND_DIRECTION && game_no_map(g)) ? GOT_FULL : 0;
	case 9: return p->items & ITEM_CAPE ? GOT_OWNED : 0;
	case 38: return p->rings & (1u << v) ? GOT_OWNED : 0;
	case 39: return rod_mask(p) & (1u << v) ? GOT_OWNED : 0;
	default: return 0; /* variant-specific capacity is checked atomically by the award function */
	}
}

static bool reward_give(Game *g, Reward r)
{
	const int what = game_reward_kind(r), cls = r.cls, v = r.variant, n = r.amount;
	const int why = reward_refusal(g, r);
	if (why) { say(g, why, 90); g->events |= EV_ERROR; return false; }
	switch (cls) {
	case 0: g->p.items |= ITEM_ARROW_QUIVER; break;
	case 1: g->p.quiver = add_stock(g->p.quiver, n, arrow_room(g)); break;
	case 4: g->p.items |= ITEM_BOMB_BAG; break;
	case 5: g->p.bombs = add_stock(g->p.bombs, n, bomb_room(g)); break;
	case 15: if (!give_treasure_bag(&g->p)) return false; break;
	case 27: add_magic(g, 32); break;
	case 40: add_rupees(g, n); break;
	case 9: case 13: case 14: case 23: case 33: case 35: case 36: case 38: case 39: case 48: {
		const int count = cls == 9 || cls == 38 ? 0 : n;
		if (!recover_inventory_pickup(g, (cls << 16) | (v << 8) | count)) { refuse_full(g); return false; }
		const int use = cls == 9 ? USE_CAPE : cls == 13 ? USE_FOOD : cls == 33 ? USE_ORB : cls == 35 ? USE_SODA :
		    cls == 36 ? (v == 3 ? USE_ANTIDOTE : USE_POTION) : cls == 38 ? USE_RING : cls == 39 ? USE_ROD : cls == 48 ? USE_COUPON : -1;
		if (use >= 0) inventory_refresh_use(&g->p, use);
		break;
	}
	default: return what != GOT_NONE && give_ex(g, what, v);
	}
	g->got_index = v;
	say(g, what, 150);
	g->events |= cls == 40 ? EV_RUPEE : EV_ITEM;
	return true;
}

/* A failed auto-pickup must not replace Link's message or replay the error sound. */
static bool reward_try_silent(Game *g, Reward r)
{
	const int got = g->got, index = g->got_index, timer = g->got_timer;
	const uint32_t events = g->events;
	if (reward_give(g, r)) return true;
	g->got = got; g->got_index = index; g->got_timer = timer; g->events = events;
	return false;
}

static bool chest_award(Game *g, Reward r)
{
	if (g->outside || g->level <= 0 || g->tent || !r.amount) return reward_give(g, r);
	int i = 0;
	while (i < MAX_GROUND_REWARDS && g->ground_rewards[i].item.amount) i++;
	if (i == MAX_GROUND_REWARDS) return reward_give(g, r);
	if (reward_try_silent(g, r)) return true;
	static const int8_t pos[][2] = { {-20,0}, {20,0}, {0,-20}, {-20,20}, {20,20}, {-20,-20}, {20,-20}, {0,20} };
	const bool lower = g->p.lower_floor;
	const int cell = g->cy * DUN_GRID + g->cx;
	int x = (int)fmaxf(0, fminf(ROOM_W - 1, g->p.x)), y = (int)fmaxf(0, fminf(ROOM_H - 1, g->p.y));
	for (unsigned j = 0; j < sizeof pos / sizeof *pos; j++) {
		const int nx = x + pos[j][0], ny = y + pos[j][1];
		if (nx < TILE || nx >= ROOM_W - TILE || ny < TILE || ny >= ROOM_H - TILE ||
		    !game_floor_supports(g, nx, ny + LINK_ORIGIN_Y, lower) || game_wall_floor(g, nx, ny - 6, lower) ||
		    game_wall_floor(g, nx, ny, lower)) continue;
		const int terrain = terrain_at_floor(g, nx, ny, lower);
		if (terrain == TILE_HOLE || terrain == TILE_WATER || terrain == TILE_SPIKES) continue;
		bool free = true;
		for (int k = 0; k < MAX_GROUND_REWARDS && free; k++) {
			const GroundReward *d = &g->ground_rewards[k];
			if (d->item.amount && d->cell == cell && d->lower == lower && abs(nx - d->x) < 12 && abs(ny - d->y) < 12) free = false;
		}
		for (int k = 0; k < MAX_PICKUPS && free; k++) {
			const Pickup *d = &g->pickups[k];
			if (d->alive && d->lower == lower && fabsf(nx - d->x) < 12 && fabsf(ny - d->y) < 12) free = false;
		}
		if (free) { x = nx; y = ny; break; }
	}
	g->ground_rewards[i] = (GroundReward){ r, x, y, cell, lower };
	g->ground_delay[i] = 16;
	return true;
}

static void collect_ground_rewards(Game *g)
{
	if (g->outside || g->level <= 0 || g->tent) return;
	const int cell = g->cy * DUN_GRID + g->cx;
	for (int i = 0; i < MAX_GROUND_REWARDS; i++) {
		GroundReward *d = &g->ground_rewards[i];
		if (!d->item.amount || d->cell != cell) continue;
		if (g->ground_delay[i] && --g->ground_delay[i]) continue;
		if (d->lower != g->p.lower_floor || fabsf(d->x - g->p.x) > 12 || fabsf(d->y - g->p.y) > 12) continue;
		if (reward_try_silent(g, d->item)) { *d = (GroundReward){0}; break; }
	}
}

int game_room_kind(const Game *g) { return g->level > 0 ? dungeon_cell_kind(&g->dun, g->cx, g->cy) : ROOM_NORMAL; }

static Reward chest_reward(Game *g, bool large, uint32_t salt)
{
	uint32_t rng = cell_hash(g, salt) | 1u;
	const RewardPresence present = reward_presence(g);
	Reward r = reward_roll(g, large ? REWARD_LARGE : REWARD_CHEST, &rng, &present, NULL);
	const unsigned sword_chance = g->level >= 6 ? 28u : 5u * (unsigned)g->level;
	if (g->swordless && r.cls != 7 && reward_allowed(g, 7, REWARD_LARGE, &present) && xs(&rng) % 25u == 0)
		r = reward_make(g, 7, REWARD_LARGE, xs(&rng), &present);
	if (!g->swordless && !large && g->level > 1 && g->p.sword == 0 && r.cls != 44 && reward_allowed(g, 44, REWARD_LARGE, &present) &&
	    xs(&rng) % 100u < sword_chance) r = reward_make(g, 44, REWARD_CHEST, xs(&rng), &present);
	if (!large && game_cursed(g, CE_NO_SALE) && g->curse.task == CT_COLLECT && g->curse.item == CI_CONTAINER &&
	    reward_allowed(g, 18, REWARD_LARGE, &present) && xs(&rng) % 100u < 15u) r = (Reward){18,0,1};
	if (!r.amount) {
		/* The original falls back to food when its filtered list is empty. */
		if (!g->opt[GO_NO_FOOD]) r = reward_make(g, 13, REWARD_CHEST, xs(&rng), NULL);
		else r = (Reward){40,0,5};
	}
	return r;
}

static bool chest_cursed(const Game *g, uint32_t salt)
{
	if (g->curse.on || g->outside || g->level < 1 || game_pendant_active(g, PEND_IMMUNITY)) return false;
	return (float)(cell_hash(g, salt + 4) % 10000u) < curse_chest_chance(g->level, (g->challenges & CH_CURSES) != 0, g->opt[GO_CURSES]) * 10000.0f;
}

/* Item_Price in half rupees so an odd arrow quantity is rounded only after
   multiplication by the counter's shared markup. */
static int shop_base(Reward r, uint32_t h)
{
	const int v = r.variant, n = r.amount;
	switch (r.cls) {
	case 0: case 4: return 2 * (60 + h % 26);
	case 1: return n;
	case 6: case 19: return 2 * (125 + h % 51);
	case 2: return 2 * (60 + h % 26 + 30 * v);
	case 5: return 6 * n;
	case 7: return v ? 2 * (125 + h % 51) : 2 * (60 + h % 26);
	case 9: case 15: return 2 * (90 + h % 36);
	case 13: return 10 * game_food_hearts(v);
	case 16: return 100 + 50 * v;
	case 18: return 100;
	case 20: return 2 * (10 + h % 11);
	case 21: case 31: return 2 * (175 + h % 76);
	case 23: return 20 + 20 * v;
	case 24: return 120;
	case 27: return 50;
	case 33: return v == 2 ? 50 : 12 * n;
	case 34: return 2 * (v <= PEND_PROTECTION ? 65 + h % 21 : v == PEND_WEALTH ? 100 + h % 26 :
	    v == PEND_SECRETS ? 125 + h % 26 : 80 + h % 21);
	case 35: return 16 * n;
	case 36: return 2 * (v == 4 ? 40 : v == 2 ? 60 : 50);
	case 38: return 2 * (v < 2 ? 90 + h % 31 : 70 + h % 21);
	case 39: return 2 * (v == 0 ? 40 + h % 21 : v < 4 ? 60 + h % 21 : 80 + h % 21);
	case 41: case 44: case 46: return 2 * (30 + h % 21 + 20 * v);
	case 45: return 60;
	default: return 40;
	}
}

static int shop_round(int half_price, unsigned factor, int scale_tenths)
{
	const int rounded = (half_price * (int)factor * scale_tenths + 50000) / 100000 * 5;
	return rounded > 999 ? 999 : rounded < 5 ? 5 : rounded;
}

/* GameMaker prepares all counters in room order and tracks single offers
   across them. Cache the result so shopping or changing gear never rerolls it. */
static Reward shop_roll(const Game *g, int kind, uint32_t *rng, RewardPresence *present, uint8_t created[REWARD_CLASSES])
{
	static const uint8_t pools[] = {REWARD_SHOP, REWARD_WEAPONS, REWARD_FOODS, REWARD_POTIONS,
	    REWARD_TREASURES, REWARD_MAGIC, REWARD_BOMBS};
	const int pool = pools[kind - RT_SHOP_GENERAL];
	Reward r;
	if (pool == REWARD_FOODS && g->opt[GO_NO_FOOD]) return (Reward){0};
	if (pool == REWARD_BOMBS) {
		int cls = 5;
		if (xs(rng) % 5 == 0 && reward_allowed(g, 4, pool, present)) cls = 4;
		else if (xs(rng) % 5 == 0 && (reward_available_variants(g, present, 38, pool) & 4u)) cls = 38;
		r = reward_make(g, cls, pool, xs(rng), present);
		if (cls == 38) r.variant = 2; /* Ring of Bombs */
		else if (cls == 5) r.amount = 1;
	} else {
		r = reward_roll(g, pool, rng, present, created);
		if (pool == REWARD_TREASURES && r.cls != 2 && reward_allowed(g, 2, pool, present))
			r = reward_make(g, 2, pool, xs(rng), present);
		if (pool == REWARD_SHOP && g->swordless && r.cls != 7 && reward_allowed(g, 7, pool, present) && xs(rng) % 100u < 12)
			r = reward_make(g, 7, pool, xs(rng), present);
		if (pool == REWARD_SHOP && r.cls != 44 && reward_allowed(g, 44, pool, present) && xs(rng) % 25u == 0)
			r = reward_make(g, 44, pool, xs(rng), present);
		if (!r.amount && !g->opt[GO_NO_FOOD]) r = reward_make(g, 13, pool, xs(rng), NULL);
	}
	if (r.amount) {
		reserve_reward(present, r);
		if (created[r.cls] < 255) created[r.cls]++;
	}
	return r;
}

static void shop_plan(Game *g, bool new_level)
{
	RewardPresence present = {0};
	uint8_t created[REWARD_CLASSES] = {0};
	memset(g->keeper, 0, sizeof g->keeper);
	if (g->tent || (g->challenges & CH_NO_SHOPS)) return;
	uint32_t portraits = (g->seed ^ 0x40eb5f4bu) | 1u;
	uint8_t deck[KEEPER_COUNT];
	for (int i = 0; i < KEEPER_COUNT; i++) deck[i] = i;
	for (int i = KEEPER_COUNT - 1; i > 0; i--) {
		const int j = xs(&portraits) % (i + 1);
		const uint8_t tmp = deck[i]; deck[i] = deck[j]; deck[j] = tmp;
	}
	int keepers = 0, ordinal = 0;
	const KeeperRound *replay = NULL;
	bool justin = new_level && g->keeper_justin_used;
	for (int i = 0; i < g->dun.nrooms; i++) {
		const DunRoom *room = &g->dun.rooms[i];
		if (room->kind != ROOM_SHOP && g->level != 6 && g->level != 10) continue;
		uint32_t h = (g->seed ^ (0x7c9d2b91u * (room->gy * DUN_GRID + room->gx + 1)) ^ ((uint32_t)g->level << 16)) | 1;
		const unsigned factor = 1000 + xs(&h) % 1001;
		const int scale = setup_shop_price(g->opt, 10);
		for (int y = 0; y < room->gh; y++) for (int x = 0; x < room->gw; x++) {
			const int cell = (room->gy + y) * DUN_GRID + room->gx + x;
			RoomShapes shapes = {0};
			ShopSite sites[MAX_SHOP_SITES];
			uint8_t count;
			roomtpl_shapes(g->room_models[i], room->gw, room->gh, x, y, &shapes);
			shop_sites(g, &shapes, room, room->kind, sites, &count);
			for (int j = 0; j < count; j++) {
				if (sites[j].rect.kind == RT_SHOP_GENERAL) {
					if (!ordinal && new_level) {
						uint8_t *round = &g->keeper_round[g->level];
						if (*round < UINT8_MAX) ++*round;
						replay = keepers_find(&g->keeper_trace, g->level, *round);
						if (replay) memcpy(deck, replay->deck, sizeof deck);
					}
					int which;
					if (replay && ordinal < replay->count) which = replay->portraits[ordinal];
					else if (g->level == 10) which = KEEPER_MINES;
					else if (!replay && g->level == 12 && !justin) which = KEEPER_JUSTIN;
					else which = keepers < KEEPER_COUNT ? deck[keepers] : (int)(xs(&portraits) % 22);
					if (which < KEEPER_COUNT) keepers++;
					if (which == KEEPER_JUSTIN) {
						justin = true;
						if (new_level) g->keeper_justin_used = true;
					}
					g->keeper[cell][j] = (uint8_t)which;
					ordinal++;
				}
				for (int k = 0; k < sites[j].count; k++) {
					const Reward r = shop_roll(g, sites[j].rect.kind, &h, &present, created);
					if (!r.amount) continue;
					const int price = shop_base(r, xs(&h));
					g->stock[cell][sites[j].first + k] = (ShopOffer){ r, shop_round(price, factor, scale), shop_round(price, 2000, scale) };
				}
			}
		}
	}
}

static int coupon_cell(const Player *p)
{
	const int equipped = game_inventory_equipped(p);
	return equipped && p->inventory[equipped - 1].item_class == 48 ? equipped - 1 : -1;
}

static int coupon_rate(int v, Reward r)
{
	switch (v) {
	case 0: return 85;
	case 1: return 70;
	case 2: return 50;
	case 3: return r.cls == 27 || (r.cls == 36 && (r.variant == 1 || r.variant == 2)) ? 0 : 100;
	case 4: return r.cls == 13 || r.cls == 18 || r.cls == 35 ||
	    (r.cls == 36 && (r.variant == 0 || r.variant == 2 || r.variant == 4)) ? 0 : 100;
	case 5: return r.cls == 45 ? 0 : 100;
	default: return 100;
	}
}

bool game_shop(const Game *g, ShopItem out[SHOP_ITEMS])
{
	if (g->outside || g->level <= 0 || !g->nshops) return false;
	const int cell = g->cy * DUN_GRID + g->cx;
	const int coupon = coupon_cell(&g->p);
	for (int i = 0; i < SHOP_ITEMS; i++) out[i] = (ShopItem){ .sold = true };
	for (int j = 0; j < g->nshops; j++) {
		const ShopSite *s = &g->shops[j];
		const RtRect *q = &s->rect;
		for (int k = 0; k < s->count; k++) {
			const int i = s->first + k;
			const ShopOffer *offer = &g->stock[cell][i];
			int price = game_cursed(g, CE_PRICES) ? offer->cursed_price : offer->price;
			if (coupon >= 0) price = (price * coupon_rate(g->p.inventory[coupon].item_index, offer->item) + 50) / 100;
			const float x = q->w ? q->x + q->w / 2.0f + (k - (s->count - 1) / 2.0f) * 27 : 64.0f + 64.0f * k;
			const float y = q->y + (q->kind == RT_SHOP_GENERAL ? 42 : 10);
			out[i] = (ShopItem){ game_reward_kind(offer->item), price, !offer->item.amount || ((g->sold[cell] >> i) & 1),
			    s->lower, x, y, offer->item };
		}
	}
	return true;
}

bool game_ground_reward_valid(GroundReward drop)
{
	const Reward r = drop.item;
	if (!r.amount) return !r.cls && !r.variant && !drop.cell && !drop.lower && !drop.x && !drop.y;
	if (drop.cell >= CELLS || drop.lower > 1) return false;
	switch (r.cls) {
	case 1: return !r.variant && r.amount >= 15 && r.amount <= 40;
	case 5: return !r.variant && r.amount >= 3 && r.amount <= 8;
	case 10: case 28: return !r.variant && r.amount == 1;
	case 14: return r.variant < GEM_TYPES && r.amount == 1;
	case 33: return r.variant < 2 ? r.amount <= 5 : r.variant == 2 && r.amount == 1;
	case 40: return !r.variant && r.amount <= 300;
	case 45: return false; /* a shop chest contains a separate reward */
	case 48: return r.variant < COUPON_TYPES && r.amount == 1;
	default: return game_shop_offer_valid((ShopOffer){r, 5, 5});
	}
}

bool game_shop_offer_valid(ShopOffer offer)
{
	const Reward r = offer.item;
	if (!r.amount) return !r.cls && !r.variant && !offer.price && !offer.cursed_price;
	if (offer.price < 5 || offer.price > offer.cursed_price || offer.cursed_price > 999 ||
	    r.cls >= REWARD_CLASSES || game_reward_kind(r) == GOT_NONE) return false;
	const int v = r.variant, n = r.amount;
	switch (r.cls) {
	case 1: return !v && n >= 20 && n <= 50;
	case 5: return !v && (n == 1 || (n >= 3 && n <= 10));
	case 23: return v < KINSTONE_TYPES && n == 1;
	case 13: return v < FOOD_COUNT && n == 1;
	case 33: return v < 2 ? n >= 3 && n <= 5 : v == 2 && n == 1;
	case 35: return v < SODA_FLAVORS && n <= 4;
	case 39: return v < 6 && n == 16;
	case 2: return v < MAX_INVENTORY_BAG_LEVEL && n == 1;
	case 7: return v <= 1 && n == 1;
	case 16: return v < MAX_GLOVE && n == 1;
	case 34: return v < PENDANT_TYPES && n == 1;
	case 36: return v < 5 && n == 1;
	case 38: return v < 4 && n == 1;
	case 41: return v < MAX_SHIELD && n == 1;
	case 44: return v > 0 && v <= MAX_SWORD && n == 1;
	case 46: return v > 0 && v <= MAX_TUNIC && n == 1;
	case 0: case 4: case 6: case 9: case 15: case 18: case 19: case 20: case 21: case 24: case 27: case 31: case 45:
		return !v && n == 1;
	default: return false;
	}
}

static bool shop_check(Game *g, ShopItem offer)
{
	if (game_cursed(g, CE_NO_SALE)) { dialogue_open(&g->dlg, "Beat it kid!"); return false; }
	int why = offer.item.cls == 45 ? 0 : reward_refusal(g, offer.item);
	if (!why && g->p.rupees < offer.price) why = GOT_POOR;
	if (why) { say(g, why, 90); g->events |= EV_ERROR; return false; }
	return true;
}

bool game_chest_holding(const Game *g)
{
	/* HoldUpItem switches to LinkSpr_HoldingItem; oCursed overrides it
	   with the frozen stand pose as soon as the curse appears. */
	return g->chest.tick && g->chest.bought && !g->chest.cursed;
}

static bool chest_can_start(Game *g, Reward r, bool cursed)
{
	if (g->chest.tick) return false;
	if (cursed || r.cls == 20) return true;
	for (int i = 0; i < MAX_GROUND_REWARDS; i++) if (!g->ground_rewards[i].item.amount) return true;
	refuse_full(g);
	return false;
}

static void chest_start(Game *g, Reward r, uint32_t salt, bool cursed, bool bought, float x, float y)
{
	g->chest = (ChestReveal){ r, x, y, salt, 1, g->p.lower_floor, cursed, bought };
	g->p.anim = g->p.push = 0;
	g->p.kx = g->p.ky = 0;
	g->got = GOT_NONE; g->got_timer = 0;
	g->stats[GS_TREASURES]++;
	g->events |= EV_CHEST;
}

/* Treasure_Open switches the lid immediately. oItem rises .25px a tick
   to 8px, then its 60-tick alarm hands over the exact rolled contents. */
static void chest_step(Game *g)
{
	const ChestReveal c = g->chest;
	if (g->chest.tick++ < (c.cursed ? CHEST_CURSE_TICKS : CHEST_RISE_TICKS + CHEST_HOLD_TICKS)) return;
	g->chest.tick = 0;
	if (c.cursed) {
		if (c.bought) game_curse_task(g, CT_BUY, -1, 1);
		curse_player(g, c.salt);
	} else {
		final_treasure = g->curse.on && g->curse.task == CT_TREASURE && g->curse.count == 1;
		chest_award(g, c.item);
		final_treasure = false;
		reward_record(g, c.item, true);
		if (c.item.cls == 20) g->events |= EV_KEY;
		game_curse_task(g, CT_TREASURE, -1, 1);
		if (c.bought) game_curse_task(g, CT_BUY, -1, 1);
	}
}

void game_shop_answer(Game *g, bool accept)
{
	const int i = g->shop_pending - 1;
	g->shop_pending = 0;
	ShopItem it[SHOP_ITEMS];
	if (!accept || g->chest.tick || i < 0 || i >= SHOP_ITEMS || !game_shop(g, it) ||
	    it[i].sold || it[i].lower != g->p.lower_floor || !shop_check(g, it[i])) return;
	Player *p = &g->p;
	const bool chest = it[i].item.cls == 45;
	const uint32_t salt = 221u + 13u * (unsigned)i;
	const bool cursed = chest && chest_cursed(g, salt);
	const Reward reward = !chest ? it[i].item : cursed ? (Reward){0} : chest_reward(g, false, salt);
	if (chest && !chest_can_start(g, reward, cursed)) return;
	const int balance = p->rupees, coupon = coupon_cell(p);
	const bool redeem = coupon >= 0 && coupon_rate(p->inventory[coupon].item_index, it[i].item) < 100;
	const InventorySlot saved = redeem ? p->inventory[coupon] : (InventorySlot){0};
	p->rupees -= it[i].price;
	if (redeem) consumable_remove_at(g, coupon, 48, saved.item_index);
	if (!chest && !reward_give(g, reward)) {
		p->rupees = balance;
		if (redeem) { p->inventory[coupon] = saved; p->equipped_cell = coupon + 1; }
		return;
	}
	if (p->sel == USE_COUPON && !game_inventory_equipped(p)) p->sel = USE_BOMB;
	g->sold[g->cy * DUN_GRID + g->cx] |= (uint16_t)(1u << i);
	if (chest) chest_start(g, reward, salt, cursed, true, p->x + 6, p->y + LINK_ORIGIN_Y - 19);
	else game_curse_task(g, CT_BUY, -1, 1);
}

#include "game_interactions.inc"

#include "projectiles.inc"

#define ENTRANCE_TEXT "Where are you going? The action is the other way!"
/* sFrog: 18 x 17 with its origin at (9, 14); oNPC's mask is the whole image, and the Frog's own wall is among OUTSIDE_WALLS. */
#define FROG_L (-9)
#define FROG_R 8
#define FROG_T (-14)
#define FROG_B 2

/* CheckInteraction: the point 5 pixels past Link's mask on the side he faces, tested against the oNPC under it. The original waits three
   frames to open the box (DB_Init); here it opens at once. */
static bool frog_talk(Game *g)
{
	const Player *p = &g->p;
	if (g->room != OUTSIDE_FROG.cell) return false;
	const float feet = p->y + LINK_ORIGIN_Y;
	float x, y;
	switch (p->dir) {
	case DIR_LEFT: x = p->x + MASK_LINK_WALL.l - 5; y = feet - 6; break;
	case DIR_RIGHT: x = p->x + MASK_LINK_WALL.r + 5; y = feet - 6; break;
	case DIR_UP: x = p->x; y = feet + MASK_LINK_WALL.t - 5; break;
	default: x = p->x; y = feet + MASK_LINK_WALL.b + 5; break;
	}
	x = floorf(x); y = floorf(y);
	if (x < OUTSIDE_FROG.x + FROG_L || x > OUTSIDE_FROG.x + FROG_R || y < OUTSIDE_FROG.y + FROG_T || y > OUTSIDE_FROG.y + FROG_B) return false;
	dialogue_open(&g->dlg, OUTSIDE_FROG_LINES[g->frog_line]);
	g->frog_line = (g->frog_line + 1) % OUTSIDE_FROG_LINE_TOTAL;
	return true;
}

/* The castle gate: once a blast has opened it, Link walks through into the first dungeon (true when that level began). Out of bombs
   with the gate shut, oIntro tells him he is stuck once nothing that could still give him one is left. */
static bool outside_step(Game *g)
{
	Player *p = &g->p;
	/* CheckSpecialItems: the point 4 below Link's feet inside oIntro's wall sends the message once, and arms again when he steps away */
	if (g->room == OUTSIDE_START_CELL && g->intro == 0) {
		const bool touching = p->y + LINK_ORIGIN_Y + 4 >= ENTRANCE_Y;
		if (!g->entrance_told && touching) {
			g->entrance_told = true;
			dialogue_open(&g->dlg, ENTRANCE_TEXT);
		} else if (g->entrance_told && !touching) g->entrance_told = false;
	}
	if (g->door_open) {
		g->door_time++;
		const float feet = p->y + LINK_ORIGIN_Y;
		/* Link_CheckCastleDoor: his mask, 6 pixels lower, touches the door while his feet are no lower than 4 below its top. */
		if (g->room != OUTSIDE_DOOR[0] || feet > OUTSIDE_DOOR[2] + 4 || p->x + WL >= OUTSIDE_DOOR[1] + OUTSIDE_DOOR[3] || p->x + WR <= OUTSIDE_DOOR[1] ||
		    feet + 6 + MASK_LINK_WALL.b + 1 <= OUTSIDE_DOOR[2] || feet + 6 + MASK_LINK_WALL.t >= OUTSIDE_DOOR[2] + OUTSIDE_DOOR[4]) return false;
		if (g->sword_left && !g->swordless) {
			g->swordless = true;
			dialogue_open(&g->dlg, "Swordless quest enabled! No swords will be generated during the game. Good Luck!");
			return true;
		}
		const int hp = p->hp;
		if (!game_start_level(g, 1, g->seed)) return false;
		p->hp = hp;
		g->events |= EV_STAIRS;
		return true;
	}
	if (g->no_bombs_told || p->bombs > 0) return false;
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) if (g->bush_alive[i]) return false;
	for (int i = 0; i < MAX_PICKUPS; i++) if (g->pickups[i].alive && g->pickups[i].kind == PICK_BOMBS) return false;
	for (int i = 0; i < MAX_BOMBS; i++) if (g->bombs[i].alive) return false;
	dialogue_open(&g->dlg, NO_MORE_BOMBS_TEXT);
	g->no_bombs_told = true;
	return false;
}

/* NovaCanAttack: the hand may lunge at, and hit, only a Link in state 1 (standing, or carrying a pot without walking), 12 (the sword out) or 6 (lifting).
   Walking (2, or 11 against a wall), the items (13 to 17), the throw (7), the hurt and shock states and the auto-walk (5) are all refused. The door passage
   (InDoor_Full) is not modelled: the hand can still strike a Link standing still in a doorway. The cape prevents attacks; stairs change the level at once. */
static bool wallmaster_can_attack(const Game *g, bool walking)
{
	const Player *p = &g->p;
	if (p->cape_on || p->hurt > 0 || p->bounce > 0 || p->shock > 0 || g->auto_t > 0 || p->use > 0 || g->hook.mode != HOOK_IDLE) return false;
	if (p->swing > 0 || p->sword_mode != SM_NONE || p->state == PS_LIFT) return true;
	return p->state == PS_FREE && !walking;
}

/* oLink's Step_2 creates the Wall Master when the level has none, and its own Step_0 removes it when the level or the option ends. */
static void wallmaster_update(Game *g, bool scrolling, bool walking)
{
	Wallmaster *w = &g->wm;
	Player *p = &g->p;
	const bool hunts = wallmaster_hunts(g->level, g->opt[GO_WALLMASTER] != 0);
	if (w->on && (!hunts || w->level != g->level)) w->on = false;
	const int room = g->cy * 256 + g->cx;
	if (!w->on) {
		if (!hunts) return;
		wallmaster_spawn(w, g->level, room, p->x - WM_BEHIND, p->y);
	}
	if (wallmaster_step(w, p->x, p->y, p->dir, room, scrolling, wallmaster_can_attack(g, walking))) game_link_hit(g, w->x, w->y, WM_KNOCK_SPEED, WM_KNOCK_TICKS, w->attack);
}

void game_room_effect(Game *g, int kind, float x, float y, int life, bool lower)
{
	for (int i = 0; i < MAX_ROOM_EFFECTS; i++) if (!g->effects[i].life) {
		g->effects[i] = (RoomEffect){ x, y, 0, life, kind, lower };
		return;
	}
}

/* oPowder can wake the tree before frame 6. Enemy contact is checked only
   from that frame onward and the cloud affects a single target. */
static void powder_step(Game *g)
{
	const float x = g->powder_x, y = g->powder_y;
	const int dir = g->powder_dir;
	const float l = x + (dir == DIR_LEFT ? -12 : dir == DIR_RIGHT ? -2 : -8);
	const float r = x + (dir == DIR_LEFT ? 2 : dir == DIR_RIGHT ? 12 : 8);
	const float t = y + (dir == DIR_DOWN ? 0 : -9), b = y + (dir == DIR_DOWN ? 15 : 7);
	if (!g->powder_hit && g->level == 6 && !g->tent && !g->powder_lower && !g->p.quest.treeman_transformed &&
	    g->dun.map[g->cy][g->cx] == 3) {
		const DunRoom *area = &g->dun.rooms[3];
		const float tx = 432 - (g->cx - area->gx) * DUN_CELL, ty = 40 - (g->cy - area->gy) * DUN_CELL;
		if (l < tx + 10 && r > tx - 10 && t < ty + 12 && b > ty - 12) {
			g->p.quest.treeman_transformed = g->powder_hit = true;
			g->events |= EV_ITEM;
		}
	}
	if (!g->powder_hit && g->powder_tick >= 25)
		for (int i = 0; i < MAX_ACTORS; i++) {
			Enemy *e = &g->enemies[i];
			if (!e->alive || e->lower != g->powder_lower ||
			    !mask_overlap_rect(enemy_mask(e), e->x, e->y - e->z, l, t, r, b)) continue;
			g->powder_hit = true;
			if (!enemy_weapon_hit(g, e, WC_POWDER, x, y)) break;
			const int type = e->type, held = e->held;
			const float ex = e->x, ey = e->y;
			const bool lower = e->lower;
			if (e->stolen) game_restore_stolen(g);
			game_room_effect(g, FX_GURU_POOF, ex, ey - e->z, 20, lower);
			if (type == EN_RAT || type == EN_BUBBLE) {
				game_enemy_defeated(g, e);
				e->alive = false;
				if (type == EN_RAT) spawn_pickup_floor(g, ex, ey, PICK_FOOD, game_food_pick(1, game_rnd(g)), lower);
				else spawn_pickup_floor(g, ex, ey, PICK_FAIRY, 0, lower);
				game_drop_item_floor(g, ex, ey, held, game_enemy_def(type)->from, lower);
			} else {
				const uint8_t id = e->spawn_id;
				enemy_spawn(g, e, EN_RAT, ex, ey - 4, held);
				e->spawn_id = id; e->origin_cell = g->cy*DUN_GRID+g->cx+1; e->lower = lower;
			}
			break;
		}
	if (++g->powder_tick > 48) g->powder_tick = 0;
}

/* oMedallion launches two fire spirals 36 ticks apart, then 20 explosions.
   The room is paused through the last blast; bosses are immune. */
static void medallion_step(Game *g)
{
	const int tick = g->medallion_tick++ - 1;
	for (int spiral = 0; spiral < 2; spiral++) {
		const int t = tick - spiral * 36;
		if (t < 0 || t % 6 || t / 6 >= 20) continue;
		const int i = t / 6;
		const float a = (270 + (spiral ? 28.43f : -28.43f) * i) * 3.14159265f / 180;
		const float radius = (spiral ? 16 : 32) + 3 * i;
		const float x = g->p.x + cosf(a) * radius, y = g->p.y + LINK_ORIGIN_Y - sinf(a) * radius;
		if (x >= 0 && y >= 0 && x < ROOM_W && y < ROOM_H)
			game_room_effect(g, FX_MEDALLION_FIRE, x, y, 42, game_floor_at(g, x, y));
	}
	if (tick >= 150 && (tick - 150) % 8 == 0) {
		const float x = 32 + xs(&g->medallion_rng) % 193u, y = 16 + xs(&g->medallion_rng) % 193u;
		game_room_effect(g, FX_MEDALLION_BLAST, x, y, 24, game_floor_at(g, x, y));
		g->events |= EV_BOMB_BLOW;
	}
	for (int i = 0; i < MAX_ROOM_EFFECTS; i++) {
		const RoomEffect *f = &g->effects[i];
		if (!f->life || f->kind != FX_MEDALLION_FIRE || f->age >= 30) continue;
		enemies_hit_rect(g, WC_FIRE, f->x, f->y, f->x - 8, f->y - 48, f->x + 8, f->y, f->lower);
		const int tx = (int)f->x / TILE, ty = (int)f->y / TILE;
		for (int y = ty > 3 ? ty - 3 : 0; y <= ty && y < ROWS; y++)
			if (g->tiles[y][tx] == 6 && prop_floor(g, tx, y) == f->lower) torch_light_up(g, tx, y);
	}
	if (tick < 150 + 19 * 8) return;
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (e->alive) enemy_weapon_hit(g, e, WC_FIRE, e->x, e->y);
	}
	g->medallion_tick = 0;
}

void game_step(Game *g, const Input *in)
{
	Player *p = &g->p;
	static const Input none = { 0, 0 };
	if (g->death_tick) {
		g->events = 0;
		if (g->reviving) {
			g->death_tick++;
			if (g->death_tick == REVIVE_SHATTER) p->pendants &= ~(1u << PEND_REVIVAL);
			if (g->death_tick == REVIVE_HEAL) {
				p->hp = p->maxhp;
				p->state = PS_FREE; p->anim = p->push = 0; p->carry = false;
				game_sword_cancel(p);
			}
			if (g->death_tick >= REVIVE_END) {
				g->reviving = false; g->death_tick = 0;
				p->hurt = HURT_TICKS;
			}
		} else if (g->death_tick < DEATH_MENU_TICK) g->death_tick++;
		return;
	}
	if(!g->outside && g->level>0){
  if(p->x<0 && dungeon_same_room(&g->dun,g->cx,g->cy,SIDE_LEFT))room_rebase(g,SIDE_LEFT);
  else if(p->x>=ROOM_W && dungeon_same_room(&g->dun,g->cx,g->cy,SIDE_RIGHT))room_rebase(g,SIDE_RIGHT);
  if(p->y<0 && dungeon_same_room(&g->dun,g->cx,g->cy,SIDE_TOP))room_rebase(g,SIDE_TOP);
  else if(p->y>=ROOM_H && dungeon_same_room(&g->dun,g->cx,g->cy,SIDE_BOTTOM))room_rebase(g,SIDE_BOTTOM);
 }
 g->play_ticks++;
	if (g->stair_arrival) g->stair_arrival--;
	if (g->zora_tick > 1 && !g->gem_trade_active && !g->dlg.active) g->zora_tick--;
	else if (g->zora_tick == 1) { g->zora_tick = 0; g->zora_reward = (Reward){0}; }
	if (g->chest.tick) { chest_step(g); return; }
	for (int i = 0; i < MAX_ROOM_EFFECTS; i++)
		if (g->effects[i].life > 0 && ++g->effects[i].age >= g->effects[i].life) g->effects[i].life = 0;
	if (g->shake_ticks > 0) g->shake_ticks--;
	if (g->medallion_tick) { medallion_step(g); return; }
	if (g->powder_tick) { powder_step(g); return; }
	level_name_step(g);
	rain_step(g);
	if (g->dlg.active) {
		dialogue_step(&g->dlg, (in->pressed & (IN_SWORD | IN_ACTION)) != 0);
		if (!g->dlg.active && g->quest_phase) {
			int phase = g->quest_phase; g->quest_phase = 0;
			if (phase == 1) g->quest_offer = true;
			else if (phase == 2) { int result = game_quest_exchange(g, VQ_LIBRARIAN, true); if (result == VQ_EXCHANGED) g->events |= EV_ITEM; else if (result == VQ_NO_CAPACITY) dialogue_open(&g->dlg, "Not enough inventory space. Your book is safe."); g->quest_actor = g->quest_npc = 0; }
			else if (phase == 3 && g->quest_npc > 0 && g->quest_npc <= VILLAGE_NPC_COUNT) {
				const VillageNpc *n = &VILLAGE_NPCS[g->quest_npc - 1];
				if (n->response_count > 1) { const char *t = VILLAGE_DIALOGUE[n->response_first + 1]; dialogue_open(&g->dlg, *t == '?' ? t + 1 : t); g->quest_phase = 1; }
			} else if (phase == QPH_PEZO_ASK) {
				g->quest_phase = QPH_PEZO_ASK; g->quest_offer = true;
			} else if (phase == QPH_PEZO_GIVE) {
				g->quest_actor = 0;
				if (!(g->p.quest.completed & VQ_LETTER_DELIVERED) && game_quest_receive(g, VQ_LETTER)) g->events |= EV_ITEM;
			} else if (phase == QPH_PRISONER_GIFT) {
				static const int rewards[] = { 60, 75, 80 };
				if(g->prison_talking && g->prison_talking<=g->njails){
					PrisonJail *j=&g->jails[g->prison_talking-1];j->line|=128;
					if(g->prisoner_id[j->cell]==j->id)g->prisoner_lines[j->cell]=j->line;
				}
				add_rupees(g, rewards[game_irand(g, 0, 2)]); g->got = GOT_RUPEES; g->got_timer = 92;
				g->events |= EV_ITEM;
			} else if (phase == QPH_DORIS_READ && (p->quest.items & VQ_LETTER)) {
				static const int rewards[] = { 125, 150, 175, 200, 225, 250 };
				p->quest.items &= ~VQ_LETTER;
				p->quest.completed |= VQ_LETTER_DELIVERED;
				add_rupees(g, rewards[game_irand(g, 0, 5)]);
				g->events |= EV_RUPEE;
				dialogue_open(&g->dlg, "Cough...Cough...Now please\\read me his letter...\\\\'My dearest Doris,\\I lay here in my cold cell, thinking\\about you.\\Jail is lonely at night and my\\heart aches living without you.\\Sleeping alone between these cold\\walls, I cry. I have thought about\\us under warm blankets, caressing\\you, as moonbeams guide us\\through our dreams.\\I sense you're not feeling well, my\\heart aches thinking of you in\\pain. I wish I could take it away\\from you, carry your burden.\\\\I will always be with you, in our\\dreams riding the clouds, holding\\hands, laughing and smiling, as we\\once did.\\Though distance may keep us apart\\for the moment, you are embedded\\deep within my heart.\\Love always,\\Pezo.'");
				g->quest_phase = QPH_DORIS_FAREWELL;
			} else if (phase == QPH_DORIS_FAREWELL) {
				dialogue_open(&g->dlg, "Thank you, that is what I needed\\to hear.\\\\Farewell...\\\\\\my...\\\\\\friend...");
			}
		}
		if (!g->dlg.active && g->village_pending) {
			unsigned i = g->village_pending - 1; g->village_pending = 0;
			if (i < VILLAGE_NPC_COUNT) {
				const VillageNpc *n = &VILLAGE_NPCS[i];
				if (n->model == 9 && n->x == 100 && n->y == 288) g->village_dialogue[i] = 1;
				else if (n->model == 15 && n->x == 120 && n->y == 104) {
					if (g->p.loot[LOOT_WISH] < MAX_LOOT) { g->p.loot[LOOT_WISH]++; g->sold[g->cy * DUN_GRID + g->cx] |= VILLAGE_ELDER_GIFT; g->events |= EV_ITEM; }
					else dialogue_open(&g->dlg, "You cannot carry another wishing stone.");
				}
			}
		}
		if (g->dlg.events & DLG_EV_TEXT) g->events |= EV_TEXT;
		if (g->dlg.events & DLG_EV_DONE) g->events |= EV_TEXT_DONE;
		return; /* the box pauses the game */
	}
	if (g->kinstone_timer > 0) {
		if (g->kinstone_timer == KINSTONE_FUSE_TICKS) g->events |= EV_KINSTONE;
		if (--g->kinstone_timer == 0) {
			kinstone_chests(g);
			/* Approaching the half from below can put Link on the new chests. */
			const float x = (g->kinstone_x + 0.5f) * TILE, y = (g->kinstone_y + 1.5f) * TILE;
			if (fabsf(g->p.y - y) < TILE && g->p.x > x - 2 * TILE && g->p.x < x + TILE &&
			    !game_player_free(g, g->p.x, g->p.y)) {
				g->p.x = g->p.x < x - TILE / 2 ? x - TILE : x;
				g->p.y = y + TILE + 2;
			}
			g->events |= EV_CHEST;
		}
		return;
	}
	if (g->kinstone_offer || g->soda_offer || g->shop_pending) return;
	if (g->gem_trade_active) { zora_input(g, in); return; }
	prison_step(g);
	village_walkers_step(g);
	light_step(g);
	if (g->intro > 0) { /* oIntro: Link walks up out of the dark, with the controls taken away */
		g->intro--;
		g->fade = g->fade > INTRO_FADE ? g->fade - INTRO_FADE : 0;
		p->dir = DIR_UP;
		p->y -= 1.5f;
		p->anim++;
		return;
	}
	if (g->trans.active) { wallmaster_update(g, true, false); scroll_step(g); return; }
	if (aghanim_scene_step(g)) return;
	if (g->fall_timer > 0) {
		if (--g->fall_timer == 0) {
			if (!find_fall_spot(g)) { kill_link(g); return; }
			p->x = g->fall_x; p->y = g->fall_y; p->hp -= HP_HEART; p->hurt = HURT_TICKS;
			g->events |= EV_HURT; if (p->hp <= 0) { kill_link(g); return; }
		}
		return;
	}
	if (!g->outside && (!g->fall_valid || p->x != g->fall_x || p->y != g->fall_y || p->lower_floor != g->fall_lower) &&
	    fall_spot_safe(g, p->x, p->y)) {
		g->fall_x = p->x; g->fall_y = p->y; g->fall_lower = p->lower_floor; g->fall_valid = true;
	}
	if (p->cape_on && p->sel != USE_CAPE) p->cape_on = false;
	if (p->cape_on && --p->cape_tick <= 0) {
		const int cost = magic_cost(g, 1);
		if (p->magic < cost) p->cape_on = false;
		else { p->magic -= cost; p->cape_tick = 30; }
	}
	const bool arrival_walk = g->auto_t > 0;
	if (p->bounce > 0 || arrival_walk) in = &none; /* the hurt state and the walk out of a door take the controls away */
	if (p->shock > 0) { /* ShockLink: frozen, then LinkHit */
		in = &none;
		if (--p->shock == 0 && game_link_hit(g, p->shock_x, p->shock_y, 1.25f, 12, p->shock_hearts)) return;
	}
	float vx = 0, vy = 0;
	/* NovaSwordFinishSwing: a swing that ends with the button still held keeps the blade out, and a long enough hold
	   spins on release. A spin turns Link through down, left, up and right, a quarter every 4 ticks. */
	if (p->swing > 0 && --p->swing == 0 && (in->down & IN_SWORD) && p->state == PS_FREE) {
		p->sword_mode = SM_CHARGE;
		p->sword_t = 0;
		p->sword_dir = p->dir;
	} else if (p->sword_mode == SM_CHARGE) {
		if (!(in->down & IN_SWORD)) {
			const bool charged = p->sword >= SPIN_LEVEL && p->sword_t >= CHARGE_TICKS;
			p->sword_mode = charged ? SM_SPIN : SM_NONE;
			p->sword_t = 0;
			if (charged) g->events |= EV_SWORD;
		} else p->sword_t++;
	} else if (p->sword_mode == SM_SPIN) {
		static const int TURN[4] = { 1, 2, 0, 3 };
		if (++p->sword_t >= SPIN_TICKS) game_sword_cancel(p);
		else p->dir = TURN[(p->sword_t / 4) % 4];
	}
	if (p->hurt > 0) p->hurt--;
	if (p->use > 0) p->use--;
	if (p->state != PS_FREE && --p->st <= 0) {
		if (p->state == PS_LIFT) p->carry = true;
		if (p->state == PS_THROW) g->hinox_throw_anim = g->chicken_throw_anim = false;
		p->state = PS_FREE;
	}
	if (g->crystal_cooldown > 0) g->crystal_cooldown--;
	if (g->got_timer > 0) g->got_timer--;
	if (final_gate_step(g)) return;
	if (g->win_timer > 0 && g->level == DUN_LEVELS) {
		if (--g->win_timer == 0) g->won = true;
		return;
	}
	room_geometry_store(g);
	push_switch_step(g);
	if (interior_stair_step(g, in)) return;
	const bool sword_out = p->sword_mode != SM_NONE;
	if((in->pressed&IN_ACTION) && !(in->pressed&IN_SWORD) && !p->carry && !p->swing &&
	   p->state==PS_FREE && !sword_out && g->hook.mode==HOOK_IDLE && chest_before_move(g))return;
	const int keep_dir = p->dir; /* the ready sword locks the facing, and so does the Strafe control (Facing_Check stops while it is held) */
	if (in->down & IN_UP) { vy = -1; p->dir = 0; }
	if (in->down & IN_DOWN) { vy = 1; p->dir = 1; }
	if (in->down & IN_LEFT) { vx = -1; p->dir = 2; }
	if (in->down & IN_RIGHT) { vx = 1; p->dir = 3; }
	if (sword_out || (in->down & IN_STRAFE)) p->dir = keep_dir;
	bool busy = g->hook.mode != HOOK_IDLE || p->state != PS_FREE || sword_out;
	/* Holding A runs (2 px a tick); carrying a pot slows to 1.25; walking is 1.5. */
	const float speed = p->carry ? 1.25f : (in->down & IN_ACTION) ? 2.0f : 1.5f;
	bool door_guided=false;
	if (!p->swing && !busy) {
		if (!g->outside && g->level > 0 && !g->auto_t) {
			const ScrollResult result=start_scroll(g,vx,vy,true);
			if(result==SCROLL_TRANSITION)return;
			door_guided=result==SCROLL_GUIDED;
		}
		if (door_guided || move_player(g, p, vx * speed, vy * speed)) { p->anim++; p->push = 0; }
		else if ((vx != 0) != (vy != 0) && !p->carry) {
			p->push++;
			push_switch_start(g, vx < 0 ? DIR_LEFT : vx > 0 ? DIR_RIGHT : vy < 0 ? DIR_UP : DIR_DOWN);
		}
		else p->push = 0;
		if (!vx && !vy && g->auto_t == 0) p->anim = p->push = 0;
	} else p->push = 0;
	if (!g->outside && g->auto_t == 0 && g->hook.mode == HOOK_IDLE) {
		int x = (int)floorf(p->x / TILE), y = (int)floorf(p->y / TILE);
		if (x >= 0 && x < COLS && y >= 0 && y < ROWS) {
			int t = g->tiles[y][x];
			if (t >= TILE_MOVE_LEFT && t <= TILE_MOVE_DOWN) {
				float dx = t == TILE_MOVE_LEFT ? -0.5f : t == TILE_MOVE_RIGHT ? 0.5f : 0;
				float dy = t == TILE_MOVE_UP ? -0.5f : t == TILE_MOVE_DOWN ? 0.5f : 0;
				move_player(g, p, dx, dy);
			}
		}
	}
	if (g->auto_t > 0) {
		g->auto_t--;
		p->dir = SIDE_DIR[g->trans.side];
		if (move_player(g, p, SDX[g->trans.side] * 1.5f, SDY[g->trans.side] * 1.5f)) p->anim++;
		if (g->auto_t == 0 && close_arrival_shutter(g)) unstick(g);
	}
	if (p->sword_mode == SM_CHARGE) {
		/* The NTSC SNES sword-ready speeds: 20/16 straight and 13/16 along each axis of a diagonal. */
		const float dx = ((in->down & IN_RIGHT) ? 1 : 0) - ((in->down & IN_LEFT) ? 1 : 0);
		const float dy = ((in->down & IN_DOWN) ? 1 : 0) - ((in->down & IN_UP) ? 1 : 0);
		const float sp = (dx != 0 && dy != 0 ? 13.0f : 20.0f) / 16.0f;
		p->sword_vx = dx * sp; p->sword_vy = dy * sp;
		move_player(g, p, p->sword_vx, p->sword_vy);
		p->anim = 0;
	} else if (p->sword_mode == SM_SPIN) {
		move_player(g, p, p->sword_vx, p->sword_vy);
	}
	moon_pearl_step(g);
	bool charging_rod = !busy && rod_charger_action(g, in);
	if (!busy && !g->boss.disarmed && !g->swordless && !g->sword_left && (in->pressed & IN_SWORD) && !p->swing && !p->carry) { p->swing = SWING_TICKS; g->events |= EV_SWORD; beam_launch(g); use_tile(g, true); }
	else if (!busy && !charging_rod && (in->pressed & IN_ACTION)) {
		if (p->carry) {
			if (!boss_throw_bomb(g) && !hinox_throw_bomb(g) && !throw_inventory_bomb(g) && !chicken_release(g, true)) {
				p->carry = false;
				p->state = PS_THROW;
				p->st = THROW_TICKS;
				g->thrown = (Thrown){ .x = p->x, .y = p->y + LINK_ORIGIN_Y - 1, .z = 18, .vz = 0.5f, .dir = p->dir, .alive = true, .orb = p->carry_orb, .pot_drop = p->carry_pot_drop, .lower = p->lower_floor };
				p->carry_pot_drop = DROP_NONE;
				p->carry_orb = 0;
			}
		} else if (!boss_lift_bomb(g) && !hinox_lift_bomb(g) && !lift_placed_bomb(g) && !prison_unlock(g) && !pezo_action(g) && !village_door_action(g) && !mine_door_action(g) && !chicken_lift(g) && !village_machine_action(g) && !shop_action(g, false) && !village_npc_action(g)) use_tile(g, false);
	}
	if (g->shop_pending || g->chest.tick || g->dlg.active) return;
	if (in->pressed & IN_CYCLE) cycle_item(g);
	if ((in->pressed & IN_ITEM) && !p->swing && !busy && !p->carry) use_item(g);
	if (!g->outside) {
		const int tile = link_terrain_at(g, p->x, p->y, link_tile_at(g, p->x, p->y));
		if (tile == TILE_HOLE) {
			chicken_release(g, false);
			if (g->auto_t > 0) {
				g->auto_t = 0;
				close_arrival_shutter(g);
			}
			p->carry = false; p->bounce = 0; game_sword_cancel(p); g->fall_timer = 30; return;
		}
		if (tile == TILE_SPIKES && !game_pendant_active(g, PEND_PROTECTION) && game_link_hit(g, p->x, p->y, 0, 1, 1.5f)) return;
		if (tile == TILE_SWITCH &&
		    p->lower_floor == prop_floor(g, (int)p->x / TILE, (int)p->y / TILE)) {
			if (g->switch_door) solve_door_switch(g);
			reveal_switch_chest(g);
		}
	}
	const bool unlocked = g->level > 0 && (in->down & DIR_BIT[p->dir]) && (prison_unlock(g) || push_door(g)); /* the door needs a moment: Link walks through on the next push */

	const bool walking = !p->swing && !busy;
	if (!unlocked && !door_guided && start_scroll(g, walking ? vx : 0, walking ? vy : 0,false)==SCROLL_TRANSITION) return;
	/* the scroll leaves Link just outside the new cell: the walk out of the door brings him in, the edge check must not send him back */
	if (g->auto_t > 0) {}
	else if (p->y < 4 && (p->y < 0 || g->level <= 0 || !dungeon_same_room(&g->dun, g->cx, g->cy, SIDE_TOP))) change_room(g, 0, -1);
	else if (p->y > ROOM_H - 4 && (p->y > ROOM_H || g->level <= 0 || !dungeon_same_room(&g->dun, g->cx, g->cy, SIDE_BOTTOM))) change_room(g, 0, 1);
	else if (p->x < 4 && (p->x < 0 || g->level <= 0 || !dungeon_same_room(&g->dun, g->cx, g->cy, SIDE_LEFT))) change_room(g, -1, 0);
	else if (p->x > ROOM_W - 4 && (p->x > ROOM_W || g->level <= 0 || !dungeon_same_room(&g->dun, g->cx, g->cy, SIDE_RIGHT))) change_room(g, 1, 0);

	if (g->outside && outside_step(g)) return;

	if (g->level > 0) {
		int tx = (int)(p->x / TILE), ty = (int)(p->y / TILE);
		bool on_pad = tx >= 0 && ty >= 0 && tx < COLS && ty < ROWS && g->tiles[ty][tx] == 3 &&
		    p->lower_floor == game_floor_at(g, tx * TILE + 8, ty * TILE + 8);
		int wx, wy;
		if (!on_pad) g->warp_lock = false;
		else if (!g->warp_lock && dungeon_warp(&g->dun, g->cx, g->cy, &wx, &wy)) {
			g->cx = wx; g->cy = wy;
			p->x = (COLS / 2) * TILE + 8; p->y = (ROWS / 2) * TILE + 8;
			g->warp_lock = true;
			g->events |= EV_WARP;
			build_cell(g);
			p->lower_floor = game_floor_at(g, p->x, p->y + LINK_ORIGIN_Y);
			unstick(g);
		}
	}

	/* Enemies and projectiles resume when control is returned to Link.
	   Do not let the forced receiving walk advance them into his mask. */
	if (arrival_walk) return;
	if (p->bounce > 0) {
		move_player(g, p, p->kx, p->ky);
		if (--p->bounce == 0) p->kx = p->ky = 0;
	}

	if (!g->outside && p->sword >= 2 && SWING_HITTING(p)) {
		const int px = (int)floorf(p->x / TILE), py = (int)floorf(p->y / TILE);
		for (int y = py - 2; y <= py + 2; y++) for (int x = px - 2; x <= px + 2; x++)
			if (x > 0 && y > 0 && x < COLS - 1 && y < ROWS - 1 && g->tiles[y][x] == 5 &&
			    prop_floor(g, x, y) == p->lower_floor &&
			    game_sword_hits(p, &MASK_POT[0], x * TILE + 8, y * TILE + 12, false)) break_pot(g, x, y);
	}
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (!e->alive) continue;
		if (e->lower == p->lower_floor && game_sword_hits(p, enemy_mask(e), e->x, e->y - e->z, true) && enemy_weapon_hit(g, e, game_sword_class(p), p->x, p->y)) beam_end(g); /* oSword: a blow that lands destroys the beam */
		if (enemy_update(g, e)) return;
	}

	if (g->boss.alive) {
		if (boss_sword_hit(g, game_sword_class(p))) beam_end(g);
		if (g->boss.alive && boss_update(g)) return;
	} else {
		boss_fade(g); /* the last explosions finish after the boss is gone */
	}
	if (update_bombs(g) || update_shots(g)) return;
	update_boomerang(g);
	update_arrows(g);
	update_beam(g);
	update_hook(g);
 if(p->x<0)change_room(g,-1,0);else if(p->x>=ROOM_W)change_room(g,1,0);
 if(p->y<0)change_room(g,0,-1);else if(p->y>=ROOM_H)change_room(g,0,1);
	update_thrown(g);
	update_orb_waves(g);
	update_fairy(g);
	collect_ground_rewards(g);

	for (int i = 0; i < MAX_PICKUPS; i++) {
		Pickup *k = &g->pickups[i];
		if (!k->alive) continue;
		const bool fixed_prize = !g->outside && g->level > 0 && (g->secret_room_live & (1u << i));
		if (k->kind == PICK_INVENTORY) { if (k->life > 0 && --k->life > 0) continue; }
		else if (!fixed_prize && k->kind != PICK_CONTAINER && k->kind != PICK_OBJECTIVE_KEY && --k->life <= 0) { k->alive = false; continue; }
		if (k->lower != p->lower_floor || fabsf(k->x - p->x) > 12 || fabsf(k->y - p->y) > 12) continue;
		if (collect(g, k)) return;
		if (fixed_prize && !k->alive) {
			g->secret_room_taken[g->cy * DUN_GRID + g->cx] |= 1u << i;
			g->secret_room_live &= ~(1u << i);
		}
	}
	if (game_cursed(g, CE_DRAIN) && --g->curse.drain <= 0) {
		/* oLink's Alarm 3: a quarter of a heart, never below two hearts */
		g->curse.drain = CURSE_DRAIN_DELAY;
		if (p->hp > 2 * HP_HEART) p->hp = p->hp - HP_HEART / 4 < 2 * HP_HEART ? 2 * HP_HEART : p->hp - HP_HEART / 4;
	}
	/* the original's Action pairs: opposite directions cancel, so Link counts as walking only with an unopposed direction */
	const bool walking_now = !!(in->down & IN_UP) != !!(in->down & IN_DOWN) || !!(in->down & IN_LEFT) != !!(in->down & IN_RIGHT);
	wallmaster_update(g, false, walking_now);
}

static void keep_belongings(Player *p, const Player *keep)
{
	memcpy(p->inventory, keep->inventory, sizeof p->inventory);
	p->rupees = keep->rupees;
	p->bombs = keep->bombs; p->items = keep->items; p->sel = keep->sel;
	p->equipped_cell = keep->equipped_cell; p->extra_start_slots = keep->extra_start_slots;
	p->quiver = keep->quiver; p->magic = keep->magic; p->potions = keep->potions;
	memcpy(p->potion_extra, keep->potion_extra, sizeof p->potion_extra); p->potion_kind = keep->potion_kind;
	p->rings = keep->rings; p->ring_kind = keep->ring_kind; memcpy(p->orbs, keep->orbs, sizeof p->orbs); p->orb_kind = keep->orb_kind; p->rod_owned = keep->rod_owned; p->rod_kind = keep->rod_kind; memcpy(p->rod_charges, keep->rod_charges, sizeof p->rod_charges);
	p->sword = keep->sword; p->shield = keep->shield; p->tunic = keep->tunic; p->glove = keep->glove;
	memcpy(p->loot, keep->loot, sizeof p->loot);
	memcpy(p->gems, keep->gems, sizeof p->gems); p->pendants = keep->pendants;
	memcpy(p->food, keep->food, sizeof p->food);
	p->bag = keep->bag; p->antidotes = keep->antidotes;
}

bool game_new_cycle(Game *g, uint32_t seed)
{
	Player keep = g->p;
	g->play_ticks = 0;
	if (!game_start_level(g, 1, seed)) return false;
	g->p.maxhp = keep.maxhp; g->p.hp = keep.maxhp;
	keep_belongings(&g->p, &keep);
	return true;
}

/* Puts Link back at the start of the castle approach, with what he carries, and the bushes and the gate as they were. */
void game_restart_outside(Game *g)
{
	Player *p = &g->p;
	g->outside = true;
	g->death_tick = 0; g->reviving = false;
	g->level = 0;
	g->room = OUTSIDE_START_CELL;
	g->cx = g->cy = 0;
	g->tent = g->tent_ask = false;
	g->won = false;
	g->win_timer = g->final_gate_tick = g->stair_dir = g->got_timer = g->auto_t = g->fairy_timer = 0;
	g->got = GOT_NONE;
	g->trans.active = false;
	for (int i = 0; i < OUTSIDE_BUSH_MAX; i++) g->bush_alive[i] = i < OUTSIDE_BUSH_TOTAL;
	g->door_open = g->no_bombs_told = g->entrance_told = false;
	g->frog_line = 0;
	g->door_time = 0;
	/* Link_SetStartingPos puts him 16 px past the entrance door of the first room, the South one, and oIntro walks him 60 px up to its (128, 468) */
	p->x = OUTSIDE_START_X; p->y = OUTSIDE_START_Y; p->dir = DIR_UP;
	g->dlg = (Dialogue){ 0 };
	p->hp = p->maxhp;
	p->kx = p->ky = 0;
	p->bounce = p->hurt = p->swing = p->shock = 0;
	p->state = PS_FREE;
	p->carry = false;
	p->sword_mode = SM_NONE;
	build_outside(g);
	unstick(g);
	/* oIntro starts Link INTRO_WALK ticks of walking below the spot, in the dark, with the level's name still to come */
	p->y += INTRO_DIST;
	g->intro = INTRO_WALK;
	g->fade = 1;
	g->rain = g->rain_goal = RAIN_GAIN;
	show_level_name(g);
}

/* The Start Game menu's bonus item, handed over before the first step. */
static void give_bonus(Game *g)
{
	Player *p = &g->p;
	switch (g->bonus) {
	case BONUS_RUPEES: p->rupees = clampi(p->rupees + 100, game_rupee_cap(g)); break;
	case BONUS_HEALTH: if (p->maxhp < game_max_hp(g)) p->maxhp += HP_HEART; break;
	case BONUS_SHIELD: p->shield = 1; break;
	case BONUS_ROD: {
		p->rod_owned |= 1u; p->rod_kind = 0; p->rod_charges[0] = 16;
		int cell = inventory_find_slot(p->inventory, p->bag, p->extra_start_slots, false, 39, 0, 4);
		if (cell >= 0) p->inventory[cell] = (InventorySlot){ 39, 0, 16, 1 };
		break;
	}
	case BONUS_ORBS: {
		if (game_inventory_add_stock(p, game_slot_cap(g), 33, 0, 10)) p->orb_kind = 0;
		break;
	}
	case BONUS_POTION: {
		game_inventory_add_stock(p, game_slot_cap(g), 36, 3, 1);
		break;
	}
	case BONUS_BAG: if (!(g->challenges & CH_TINY_INVENTORY)) p->extra_start_slots = true; break;
	default: break;
	}
}

void game_begin_setup(Game *g, const Setup *s, uint32_t seed)
{
	memset(g, 0, sizeof *g);
	g->seed = seed | 1;
	g->rng = g->seed;
	reward_init(g, g->seed);
	g->tmpl = -1;
	g->challenges = s->challenges & CH_ALL;
	if (setup_valid(s->opt)) memcpy(g->opt, s->opt, GO_COUNT);
	g->character = s->character < CHARACTER_COUNT ? s->character : 0;
	g->bonus = (uint8_t)(s->bonus > 0 && s->bonus < BONUS_COUNT ? s->bonus : BONUS_NONE);
	g->stats[GS_PLAYED] = 1;
	const int hp = game_start_hp(g);
	g->p = (Player){ .dir = DIR_UP, .hp = hp, .maxhp = hp };
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) g->p.inventory[i] = (InventorySlot){ -1, -1, 0, 1 };
	give_bonus(g);
	game_inventory_import_legacy(&g->p, game_slot_cap(g));
	game_restart_outside(g);
}

void game_begin(Game *g, int bonus, uint8_t challenges, uint32_t seed)
{
	Setup s;
	setup_defaults(&s);
	s.bonus = (uint8_t)(bonus > 0 && bonus < BONUS_COUNT ? bonus : BONUS_NONE);
	s.challenges = challenges;
	game_begin_setup(g, &s, seed);
}
