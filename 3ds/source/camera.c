#include "camera.h"
#include <math.h>

RoomCamera camera_room(const Game *g)
{
	RoomCamera camera = {0};
	if (g->outside || g->tent || g->level <= 0 || g->cx < 0 || g->cx >= DUN_GRID || g->cy < 0 || g->cy >= DUN_GRID) return camera;
	const int room = g->dun.map[g->cy][g->cx];
	if (room < 0 || room >= g->dun.nrooms) return camera;
	const DunRoom *r = &g->dun.rooms[room];
	const float ox = (g->cx - r->gx) * ROOM_W, oy = (g->cy - r->gy) * ROOM_H;
	/* Cam_UpdatePos keeps Link 22 pixels below the centre, then clamps to
	   the whole room. Coordinates here use the port's 224-pixel cell span. */
	camera.x = roundf(fmaxf(0, fminf((r->gw - 1) * ROOM_W, ox + g->p.x - ROOM_W / 2))) - ox;
	camera.y = roundf(fmaxf(0, fminf((r->gh - 1) * ROOM_H, oy + g->p.y + LINK_ORIGIN_Y - ROOM_H / 2 - 22))) - oy;
	return camera;
}

bool camera_cell_visible(RoomCamera camera, int dx, int dy)
{
	const float x = dx * ROOM_W - camera.x, y = dy * ROOM_H - camera.y;
	return x < ROOM_W && x + ROOM_W > 0 && y < ROOM_H && y + ROOM_H > 0;
}

void camera_door_frame(int side, DoorFramePart p[3])
{
	if (side == SIDE_TOP || side == SIDE_BOTTOM) {
		p[0] = (DoorFramePart){0, side == SIDE_TOP ? 0 : 16, 32, 8};
		p[1] = (DoorFramePart){0, side == SIDE_TOP ? 8 : 0, 8, 16};
		p[2] = (DoorFramePart){24, p[1].y, 8, 16};
	} else {
		p[0] = (DoorFramePart){side == SIDE_LEFT ? 0 : 16, 0, 8, 32};
		p[1] = (DoorFramePart){side == SIDE_LEFT ? 8 : 0, 0, 16, 8};
		p[2] = (DoorFramePart){p[1].x, 24, 16, 8};
	}
}
