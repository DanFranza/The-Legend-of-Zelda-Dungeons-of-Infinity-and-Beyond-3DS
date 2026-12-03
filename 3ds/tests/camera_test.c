#include "camera.h"
#include <math.h>
#include <stdio.h>
#define CHECK(v) do {if(!(v)){printf("line %d: %s\n",__LINE__,#v);return 1;}}while(0)
#define NEAR(a,b) (fabsf((a)-(b))<.001f)
int main(void)
{
	static Game g;
	g.level=1;g.dun.nrooms=1;
	g.dun.rooms[0]=(DunRoom){.gx=2,.gy=3,.gw=2,.gh=2};
	g.cx=2;g.cy=3;g.p.x=128;g.p.y=140;
	CameraView c=camera_view(&g,false);
	CHECK(NEAR(c.x,512) && NEAR(c.y,778) && NEAR(c.w,256) && NEAR(c.h,224));
	/* Crossing a storage boundary cannot change the camera's world position. */
	g.p.x=257;CameraView before=camera_view(&g,false);
	g.cx=3;g.p.x=1;c=camera_view(&g,false);
	CHECK(NEAR(c.x,before.x) && NEAR(c.y,before.y));
	g.p.x=248;g.cy=4;g.p.y=240;c=camera_view(&g,false);
	CHECK(NEAR(c.x,768) && NEAR(c.y,1040));
	c=camera_view(&g,true);
	CHECK(NEAR(c.x,1024-c.w) && NEAR(c.y,1040));
	CHECK(NEAR(400/c.w,225/c.h) && NEAR(c.scale,225.0f/224));
	/* Narrow rooms fill 16:9 with a uniform zoom and vertical follow. */
	g.dun.rooms[0].gw=g.dun.rooms[0].gh=1;g.cx=2;g.cy=3;
	c=camera_view(&g,true);
	CHECK(NEAR(c.x,512) && NEAR(c.w,256) && NEAR(c.h,144));
	CHECK(NEAR(c.scale,1.5625f) && NEAR(c.w*c.scale,400) && NEAR(c.h*c.scale,225));
	CHECK(NEAR(16*c.scale,16*(400/c.w)));
	g.outside=true;c=camera_view(&g,false);CHECK(NEAR(c.x,0) && NEAR(c.y,0));
	for(int feet=24;feet<=216;feet++){
		g.p.y=feet-LINK_ORIGIN_Y;c=camera_view(&g,true);
		CHECK(NEAR(c.w*c.scale,400) && NEAR(c.h*c.scale,225));
		CHECK(c.y>=0 && c.y+c.h<=224.001f);
		CHECK(feet>=c.y && feet<=c.y+c.h);
	}
	CameraView narrow=c;
	g.outside=false;g.dun.rooms[0].gw=2;
	CameraView broad=camera_view(&g,true);
	for(int i=0;i<=64;i++){
		float t=i/64.f;CameraView blend=camera_blend(narrow,broad,t);
		CHECK(NEAR(blend.w*blend.scale,400) && NEAR(blend.h*blend.scale,225));
		CHECK(NEAR(blend.x+blend.w*.5f,(1-t)*(narrow.x+narrow.w*.5f)+t*(broad.x+broad.w*.5f)));
	}
	CHECK(NEAR(camera_blend(narrow,broad,0).scale,narrow.scale));
	CHECK(NEAR(camera_blend(narrow,broad,1).scale,broad.scale));
	int clip[4];
	CHECK(camera_scissor(0,0,200,120,1,clip));
	CHECK(clip[0]==120 && clip[1]==200 && clip[2]==240 && clip[3]==400);
	CHECK(camera_scissor(200,120,200,120,1,clip));
	CHECK(clip[0]==0 && clip[1]==0 && clip[2]==120 && clip[3]==200);
	CHECK(!camera_scissor(-256,0,256,256,1,clip));
	for(int i=0;i<200;i++){
		int a[4],b[4];float offset=i*.37f,scale=225.0f/224;
		CHECK(camera_scissor(-offset,0,256,256,scale,a));
		CHECK(camera_scissor(256-offset,0,256,256,scale,b));
		CHECK(a[1]==b[3]);
	}
	g.outside=false;g.dun.map[g.cy][g.cx]=-1;
	CHECK(camera_view(&g,true).room==-1);
	puts("Camera: native/large/narrow/outside, uniform full-width 16:9 and smooth transitions OK");
	return 0;
}
