#ifndef CAMERA_H
#define CAMERA_H

#include "game.h"

/* Camera top-left relative to the active cell. A large room can expose up to
   four cells; the viewport and HUD retain their original 256 x 224 size. */
typedef struct { float x, y; } RoomCamera;
RoomCamera camera_room(const Game *g);
bool camera_cell_visible(RoomCamera camera, int dx, int dy);

/* Opaque framing only: never redraw the floor inside an open doorway. */
typedef struct { int x, y, w, h; } DoorFramePart;
void camera_door_frame(int side, DoorFramePart parts[3]);

#endif
