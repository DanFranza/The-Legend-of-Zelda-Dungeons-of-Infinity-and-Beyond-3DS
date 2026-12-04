#include "camera.h"
#include <math.h>
#include <stdio.h>

#define CHECK(v) do {if(!(v)){printf("line %d: %s\n",__LINE__,#v);return 1;}}while(0)

int main(void)
{
	int a[4],b[4];
	/* Actual v56 failures: the same shared edge rounded differently on the
	   bottom of one mask and top of the next. Both gaps and overlaps occur. */
	const float failed[]={-211.199997f,-207.360001f,-160.639999f,-173.440002f};
	for(unsigned n=0;n<sizeof failed/sizeof *failed;n++){
		CHECK(camera_scissor(40,failed[n],256,256,1.5625f,a));
		CHECK(camera_scissor(40,failed[n]+256,256,256,1.5625f,b));
		CHECK(a[0]==b[2]);
	}
	/* Fine fractional motion crosses half-pixel thresholds missed by a
	   coarse pixel-step test. Include native, narrow/broad widescreen and
	   an intermediate transition zoom, on both axes. */
	const float scales[]={1,1.5625f,225.0f/224.0f,1.234567f};
	for(unsigned s=0;s<sizeof scales/sizeof *scales;s++)for(int n=-2200000;n<0;n++){
		float p=n*.0001f,scale=scales[s];
		if(camera_scissor(40,p,256,256,scale,a) && camera_scissor(40,p+256,256,256,scale,b))
			CHECK(a[0]==b[2]);
		if(camera_scissor(p,40,256,256,scale,a) && camera_scissor(p+256,40,256,256,scale,b))
			CHECK(a[1]==b[3]);
	}
	/* Exercise the actual independent per-cell origin calculations, rather
	   than assuming that a neighbour was obtained by adding a cell width. */
	for(unsigned s=0;s<sizeof scales/sizeof *scales;s++)for(int cy=1;cy<16;cy++)for(int n=-40000;n<40000;n++){
		const float scale=scales[s],camera=cy*256+n*.01f;
		const float height=s?225/scale:224,bias=(224-height)*.5f;
		float y=8+(cy*256-camera+bias),next=8+((cy+1)*256-camera+bias);
		if(camera_scissor(40,y,256,256,scale,a) && camera_scissor(40,next,256,256,scale,b))
			CHECK(a[0]==b[2]);
	}
	puts("Camera masks: subpixel horizontal/vertical seams, both gap/overlap thresholds and cell origins OK");
	return 0;
}
