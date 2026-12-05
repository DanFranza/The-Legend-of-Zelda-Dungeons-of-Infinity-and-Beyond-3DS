#include "camera.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(v) do {if(!(v)){printf("line %d: %s\n",__LINE__,#v);return 1;}}while(0)
#define NEAR(a,b) (fabsf((a)-(b))<.001f)

/* Apply the same centred, uniform view transform used by the top screen. */
static float screen_y(CameraView c,float y)
{
	const float local=(VIEW_H-c.h)*.5f-c.y;
	return 120+(8+local+y-120)*c.scale;
}

int main(void)
{
	static Game g,unchanged;
	g.level=3;g.seed=41;g.rng=1234;g.dun.nrooms=1;
	g.dun.rooms[0]=(DunRoom){.gx=2,.gy=3,.gw=2,.gh=2};
	g.cx=2;g.cy=3;g.dun.map[g.cy][g.cx]=0;
	g.p.x=128;g.p.y=140;
	for(int wide=0;wide<2;wide++){
		CameraView follow=camera_view(&g,wide);
		RoomCamera engine=camera_room(&g);
		for(int lower=0;lower<2;lower++)for(int n=-12;n<=268;n++){
			g.p.x=n;g.p.y=256-n;g.p.lower_floor=lower;
			g.stair_dir=((n+12)%4)+1;g.stair_start_x=10;g.stair_start_y=210;
			g.stair_end=248;g.stair_origin=lower;g.stair_lower=!lower;
			unchanged=g;
			CameraView c=camera_fixed_view(&g,wide);
			CHECK(c.x==0 && c.y==0 && c.w==256 && c.h==256);
			CHECK(NEAR(c.scale,(wide?225.0f:224.0f)/256));
			CHECK(NEAR(c.w*c.scale,c.h*c.scale));
			CHECK(NEAR(screen_y(c,0),wide?7.5f:8));
			CHECK(NEAR(screen_y(c,256),wide?232.5f:232));
			/* The bottom 32 source pixels contain real doors and landings.
			   A fixed 224px crop must not hide them again. */
			for(int y=224;y<=256;y++)CHECK(screen_y(c,y)>=0 && screen_y(c,y)<=240);
			CHECK(!memcmp(&g,&unchanged,sizeof g));
		}
		/* Switching the presentation mode never changes engine coordinates,
		   door-scroll queries, floor state, RNG or the tracked camera API. */
		g.p.x=128;g.p.y=140;g.p.lower_floor=false;g.stair_dir=0;
		CameraView again=camera_view(&g,wide);
		RoomCamera again_engine=camera_room(&g);
		CHECK(!memcmp(&follow,&again,sizeof follow));
		CHECK(!memcmp(&engine,&again_engine,sizeof engine));
	}
	for(int outside=0;outside<2;outside++)for(int wide=0;wide<2;wide++){
		g.outside=outside;g.level=0;
		for(int y=-16;y<=256;y++){
			g.p.y=y;CameraView c=camera_fixed_view(&g,wide);
			CHECK(c.x==0 && c.y==0 && c.w==256 && c.h==224);
			CHECK(NEAR(c.scale,(wide?225.0f:224.0f)/224));
		}
	}
	puts("Fixed camera: complete cells, bottom doors/stairs, exterior, transient coordinates and mode independence OK");
	return 0;
}
