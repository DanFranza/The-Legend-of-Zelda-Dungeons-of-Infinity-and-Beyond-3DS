#include "map.h"
#include <string.h>

/* One cell is a 256 x 224 screen drawn MAP_CELL pixels square, so a position along the left and right walls is scaled by the screen's height. */
static int along(int pos, int length) { return pos * MAP_CELL / length; }

static bool room_seen(const Game *g, int room)
{
	for (int cy = 0; cy < DUN_GRID; cy++)
		for (int cx = 0; cx < DUN_GRID; cx++)
			if (g->dun.map[cy][cx] == room && game_cell_seen(g, cx, cy)) return true;
	return false;
}

static void add_mark(MapPlan *p, int kind, int x, int y)
{
	if (p->nmarks < MAP_MARKS) p->marks[p->nmarks++] = (MapMark){ (uint8_t)kind, (int16_t)x, (int16_t)y };
}

static void add_door(MapPlan *p, int cx, int cy, int side, int pos)
{
	if (p->ndoors >= MAP_DOORS) return;
	const bool wide = side == SIDE_TOP || side == SIDE_BOTTOM;
	int x = cx * MAP_CELL, y = cy * MAP_CELL;
	if (wide) { x += along(pos, DUN_CELL); y += side == SIDE_BOTTOM ? MAP_CELL : 0; }
	else { y += along(pos, ROOM_H); x += side == SIDE_RIGHT ? MAP_CELL : 0; }
	p->doors[p->ndoors++] = (MapDoor){ (int16_t)x, (int16_t)y, wide };
}

void map_plan(const Game *g, MapPlan *p)
{
	memset(p, 0, sizeof *p);
	const Dungeon *d = &g->dun;
	const bool direction = game_pendant_active(g, PEND_DIRECTION);
	const bool has_map = g->has_map || direction, has_compass = g->has_compass || direction;
	/* Curse_Check(11), the No Map challenge and the option all draw the frame without the plan; so do the places with no level (oMap_Draw_0 exits before the plan). */
	if (g->level <= 0 || g->tent || g->outside || game_no_map(g)) { p->empty = true; return; }

	for (int cy = 0; cy < DUN_GRID; cy++)
		for (int cx = 0; cx < DUN_GRID; cx++) {
			const int room = d->map[cy][cx];
			if (room < 0) continue;
			const int kind = d->rooms[room].kind;
			/* Map_Init leaves the secret rooms, the shop and the boss arena out of the all-rooms layer: they show only once visited. */
			if (room_seen(g, room)) p->shown[cy][cx] = MAP_VISITED;
			else if (has_map && (direction || (!dungeon_room_secret(kind) && kind != ROOM_SHOP && room != d->boss_room))) p->shown[cy][cx] = MAP_UNVISITED;
			if (!p->shown[cy][cx]) continue;
			DunSide sides[4];
			dungeon_openings(d, cx, cy, sides);
			for (int s = 0; s < 4; s++) {
				if (!dungeon_same_room(d, cx, cy, s)) p->wall[cy][cx] |= 1u << s;
				if (!has_compass || sides[s].kind != DUN_DOORS) continue;
				for (int k = 0; k < sides[s].n; k++) add_door(p, cx, cy, s, sides[s].pos[k]);
			}
		}

	if (has_compass) {
		for (int i = 0; i < d->nrooms; i++) {
			const DunRoom *r = &d->rooms[i];
			/* Items in a secret room nobody has entered are not given away. */
			if (dungeon_room_secret(r->kind) && !room_seen(g, i) && !direction) continue;
			const int mx = r->gx * MAP_CELL + r->gw * MAP_CELL / 2, my = r->gy * MAP_CELL + r->gh * MAP_CELL / 2;
			if (i == d->boss_room) add_mark(p, MK_BOSS, mx, my);
			if (r->kind == ROOM_SHOP) add_mark(p, MK_SHOP, mx, my);
			if (r->kind == ROOM_SECRET_FAIRY || r->kind == ROOM_OPEN_FAIRY) add_mark(p, MK_FAIRY, mx, my);
			if (r->kind == ROOM_SECRET_ZORA || r->kind == ROOM_OPEN_ZORA) add_mark(p, MK_POND, mx, my);
			if (r->warp >= 0) add_mark(p, MK_WARP, r->gx * MAP_CELL + MAP_CELL / 2, r->gy * MAP_CELL + MAP_CELL / 2);
		}
		/* the locked doors and the stairs down sit on the walls they are in */
		for (int cy = 0; cy < DUN_GRID; cy++)
			for (int cx = 0; cx < DUN_GRID; cx++) {
				const int room = d->map[cy][cx];
				if (room < 0 || (dungeon_room_secret(d->rooms[room].kind) && !room_seen(g, room) && !direction)) continue;
				DunSide sides[4];
				dungeon_openings(d, cx, cy, sides);
				for (int s = 0; s < 4; s++) {
					if (sides[s].kind != DUN_DOORS) continue;
					for (int k = 0; k < sides[s].n; k++) {
						const int status = sides[s].status[k];
						if (status != DOOR_LOCKED && status != DOOR_EXIT) continue;
						if(status==DOOR_LOCKED && (g->unlocked_doors[cy*DUN_GRID+cx][s]&(1u<<sides[s].id[k])))continue;
						const bool wide = s == SIDE_TOP || s == SIDE_BOTTOM;
						const int x = cx * MAP_CELL + (wide ? along(sides[s].pos[k], DUN_CELL) : s == SIDE_RIGHT ? MAP_CELL : 0);
						const int y = cy * MAP_CELL + (wide ? (s == SIDE_BOTTOM ? MAP_CELL : 0) : along(sides[s].pos[k], ROOM_H));
						add_mark(p, status == DOOR_LOCKED ? MK_LOCKED : MK_DOWN, x, y);
					}
				}
			}
		for(int i=0;i<g->njails;i++){
			const PrisonJail *j=&g->jails[i];
			if(j->type!=2 || j->opened || (dungeon_room_secret(d->rooms[j->room].kind) && !room_seen(g,j->room) && !direction))continue;
			const int x=(j->cell%DUN_GRID)*MAP_CELL+along(j->rect.x+(j->rect.w/8/2)*8,ROOM_W);
			const int y=(j->cell/DUN_GRID)*MAP_CELL+along(j->rect.y+24,ROOM_H);
			add_mark(p,MK_LOCKED,x,y);
		}
	}

	const int px = g->p.x < 0 ? 0 : g->p.x > ROOM_W - 1 ? ROOM_W - 1 : (int)g->p.x;
	const int py = g->p.y < 0 ? 0 : g->p.y > ROOM_H - 1 ? ROOM_H - 1 : (int)g->p.y;
	p->link_x = g->cx * MAP_CELL + along(px, DUN_CELL);
	p->link_y = g->cy * MAP_CELL + along(py, ROOM_H);
}

bool map_fade_step(float *alpha, bool closing)
{
	if (closing) {
		*alpha -= MAP_FADE;
		if (*alpha <= 0) { *alpha = 0; return true; }
		return false;
	}
	*alpha += MAP_FADE;
	if (*alpha > 1) *alpha = 1;
	return false;
}
