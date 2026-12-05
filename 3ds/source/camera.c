#include "camera.h"
#include <math.h>

static float confine(float target,float lo,float extent,float view)
{
	if(extent<view)return lo+(extent-view)*.5f;
	return fmaxf(lo,fminf(lo+extent-view,target));
}

static void wide_view(CameraView *c,float room_width)
{
	/* Fill 400x225 without stretching. Narrow rooms use a closer camera;
	   broad rooms keep the wider field of view of the source-sized view. */
	c->w=fminf(room_width,400.0f/(225.0f/VIEW_H));
	c->scale=400.0f/c->w;c->h=225.0f/c->scale;
}

CameraView camera_view(const Game *g,bool wide)
{
	CameraView c={.w=VIEW_W,.h=VIEW_H,.scale=1,.room=-1};
	if(g->outside || g->level<=0){
		if(wide){
			wide_view(&c,ROOM_W);
			/* Exterior art and seams retain their original 224px slices. */
			if(g->outside)c.y=confine(g->p.y+LINK_ORIGIN_Y-c.h*.5f-22,0,VIEW_H,c.h);
		}
		return c;
	}
	const int id=g->dun.map[g->cy][g->cx];
	if(id<0 || id>=g->dun.nrooms)return c;
	c.room=id;
	const DunRoom *r=&g->dun.rooms[id];
	if(wide)wide_view(&c,r->gw*ROOM_W);
	const float wx=g->cx*256+g->p.x,wy=g->cy*256+g->p.y+LINK_ORIGIN_Y;
	/* Preserve source follow, the 22px vertical bias and the bottom margin.
	   Native has the source viewport; 16:9 adapts only its field of view. */
	c.x=confine(wx-c.w*.5f,r->gx*256,r->gw*256,c.w);
	c.y=confine(wy-c.h*.5f-22,r->gy*256,r->gh*256-16,c.h);
	return c;
}

CameraView camera_fixed_view(const Game *g,bool wide)
{
	const float height=g->outside || g->level<=0?VIEW_H:ROOM_H;
	return (CameraView){.x=0,.y=0,.w=ROOM_W,.h=height,
	    .scale=(wide?225.0f:VIEW_H)/height,.room=-1};
}

CameraView camera_blend(CameraView from,CameraView to,float t)
{
	t=fmaxf(0,fminf(1,t));
	CameraView c=to;
	c.scale=from.scale+(to.scale-from.scale)*t;
	c.w=(from.w*from.scale+(to.w*to.scale-from.w*from.scale)*t)/c.scale;
	c.h=(from.h*from.scale+(to.h*to.scale-from.h*from.scale)*t)/c.scale;
	c.x=from.x+from.w*.5f+(to.x+to.w*.5f-from.x-from.w*.5f)*t-c.w*.5f;
	c.y=from.y+from.h*.5f+(to.y+to.h*.5f-from.y-from.h*.5f)*t-c.h*.5f;
	return c;
}

/* The linked top framebuffer is rotated: screen (x,y) maps to (240-y,400-x).
   Keep this conversion testable without the GPU. */
bool camera_scissor(float x,float y,float w,float h,float scale,int out[4])
{
	return camera_scissor_columns(x,y,w,h,scale,400,out);
}

bool camera_scissor_columns(float x,float y,float w,float h,float scale,unsigned columns,int out[4])
{
	if(columns!=400 && columns!=800)return false;
	float l=200+(x-200)*scale,t=120+(y-120)*scale;
	/* Transform each source edge independently. top*scale + height*scale
	   can land on the other side of a half-pixel from (top+height)*scale,
	   making adjacent masks overlap or leave a one-pixel gap. */
	float r=200+(x+w-200)*scale,b=120+(y+h-120)*scale;
	l=fmaxf(0,l);r=fminf(400,r);t=fmaxf(0,t);b=fminf(240,b);
	if(l>=r || t>=b)return false;
	/* Adjacent cells share exactly one pixel boundary. Overlapping
	   masks would apply the multiplicative lighting twice at a seam. */
	const float samples=columns/400.0f;
	out[0]=240-(int)floorf(b+.5f);out[1]=columns-(int)floorf(r*samples+.5f);
	out[2]=240-(int)floorf(t+.5f);out[3]=columns-(int)floorf(l*samples+.5f);
	return true;
}

RoomCamera camera_room(const Game *g)
{
	if(g->outside || g->tent || g->level<=0)return (RoomCamera){0};
	const CameraView c=camera_view(g,false);
	return c.room<0?(RoomCamera){0}:(RoomCamera){c.x-g->cx*ROOM_W,c.y-g->cy*ROOM_H};
}

bool camera_cell_visible(RoomCamera camera,int dx,int dy)
{
	const float x=dx*ROOM_W-camera.x,y=dy*ROOM_H-camera.y;
	return x<VIEW_W && x+ROOM_W>0 && y<VIEW_H && y+ROOM_H>0;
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
