#ifndef DOI_CAMERA_H
#define DOI_CAMERA_H
#include "game.h"
typedef struct { float x,y,w,h,scale; int room; } CameraView;
CameraView camera_view(const Game *g,bool wide);
/* Presentation-only single-screen view. Never used by movement or saves. */
CameraView camera_fixed_view(const Game *g,bool wide);
CameraView camera_blend(CameraView from,CameraView to,float t);
bool camera_scissor(float x,float y,float w,float h,float scale,int out[4]);
/* Rotated framebuffer: horizontal LCD samples occupy the second axis. */
bool camera_scissor_columns(float x,float y,float w,float h,float scale,unsigned columns,int out[4]);
/* Native view relative to the active storage cell, for engine queries. */
typedef struct { float x,y; } RoomCamera;
RoomCamera camera_room(const Game *g);
bool camera_cell_visible(RoomCamera camera,int dx,int dy);
typedef struct { int x,y,w,h; } DoorFramePart;
void camera_door_frame(int side,DoorFramePart parts[3]);
#endif
