#include "camera.h"
#include <math.h>

static float confine(float target,float lo,float extent,float view)
{
	if(extent<view)return lo+(extent-view)*.5f;
	return fmaxf(lo,fminf(lo+extent-view,target));
}

CameraView camera_view(const Game *g,bool wide)
{
	CameraView c={.w=VIEW_W,.h=VIEW_H,.scale=1,.room=-1};
	if(wide){c.scale=225.0f/VIEW_H;c.w=400/c.scale;}
	if(g->outside || g->level<=0){c.x=(VIEW_W-c.w)*.5f;return c;}
	const int id=g->dun.map[g->cy][g->cx];
	if(id<0 || id>=g->dun.nrooms)return c;
	c.room=id;
	const DunRoom *r=&g->dun.rooms[id];
	const float wx=g->cx*256+g->p.x,wy=g->cy*256+g->p.y+LINK_ORIGIN_Y;
	/* oCamera.Cam_UpdatePos: Link-centred, vertical bias 22, source
	   room bounds and a 16px bottom margin. Small rooms stay centred
	   in the wider view rather than being stretched to fill it. */
	c.x=confine(wx-c.w*.5f,r->gx*256,r->gw*256,c.w);
	c.y=confine(wy-c.h*.5f-22,r->gy*256,r->gh*256-16,c.h);
	return c;
}

/* The linked top framebuffer is rotated: screen (x,y) maps to (240-y,400-x).
   Keep this conversion testable without the GPU. */
bool camera_scissor(float x,float y,float w,float h,float scale,int out[4])
{
	float l=200+(x-200)*scale,t=120+(y-120)*scale;
	float r=l+w*scale,b=t+h*scale;
	l=fmaxf(0,l);r=fminf(400,r);t=fmaxf(0,t);b=fminf(240,b);
	if(l>=r || t>=b)return false;
	/* Adjacent cells share exactly one pixel boundary. Overlapping
	   masks would apply the multiplicative lighting twice at a seam. */
	out[0]=240-(int)floorf(b+.5f);out[1]=400-(int)floorf(r+.5f);
	out[2]=240-(int)floorf(t+.5f);out[3]=400-(int)floorf(l+.5f);
	return true;
}
