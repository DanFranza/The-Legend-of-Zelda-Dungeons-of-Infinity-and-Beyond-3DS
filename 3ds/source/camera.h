#ifndef DOI_CAMERA_H
#define DOI_CAMERA_H
#include "game.h"
typedef struct { float x,y,w,h,scale; int room; } CameraView;
CameraView camera_view(const Game *g,bool wide);
bool camera_scissor(float x,float y,float w,float h,float scale,int out[4]);
#endif
