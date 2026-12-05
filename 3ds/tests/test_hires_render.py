"""Exercise the real 400/800-column camera and edge helpers without a GPU."""
import unittest
from test_render import run_c


class HiresRenderTest(unittest.TestCase):
    def test_scissors_and_pixel_edges_use_the_selected_column_grid(self):
        run_c(r'''
#include "camera.h"
#include "stereo.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u32;
typedef struct {unsigned width,height;} Tex3DS_SubTexture;
typedef struct {void *tex;const Tex3DS_SubTexture *subtex;} C2D_Image;
typedef struct {int unused;} C2D_ImageTint;
typedef struct {struct {float x,y,w,h;} pos;struct {float x,y;} center;float depth,angle;} C2D_DrawParams;
static bool g_composing=true;
static unsigned masks;
static int actual[4];
static C2D_DrawParams last;
static float box[4];
#define GPU_SCISSOR_NORMAL 1
static void C2D_Flush(void){}
static void C3D_SetScissor(int mode,int a,int b,int c,int d){
 assert(mode==GPU_SCISSOR_NORMAL);actual[0]=a;actual[1]=b;actual[2]=c;actual[3]=d;masks++;
}
static bool C2D_DrawImage(C2D_Image img,const C2D_DrawParams *p,const C2D_ImageTint *t){(void)img;(void)t;last=*p;return true;}
static bool C2D_DrawRectangle(float x,float y,float z,float w,float h,u32 a,u32 b,u32 c,u32 d){
 (void)z;(void)a;(void)b;(void)c;(void)d;box[0]=x;box[1]=y;box[2]=w;box[3]=h;return true;
}
#include "stereo_render.inc"
#include "pixel_render.inc"
static float projected(float p,float centre){return centre+(p-centre)*g_stereo_scale;}
static void near(float a,float b){assert(fabsf(a-b)<.0006f);}
static void range(const int a[4],unsigned columns){
 assert(a[0]>=0 && a[0]<=240 && a[2]>=0 && a[2]<=240);
 assert(a[1]>=0 && a[1]<=(int)columns && a[3]>=0 && a[3]<=(int)columns);
 assert(a[0]<=a[2] && a[1]<=a[3]);
}
int main(void){
 const float scales[]={.875f,225.f/256,1,1.5625f,225.f/224,1.234567f};
 for(unsigned columns=400;columns<=800;columns+=400){
  g_screen_columns=pixel_columns=columns;g_eye=0;
  const float ratio=columns/400.f;
  for(unsigned k=0;k<sizeof scales/sizeof *scales;k++)for(int n=-3500;n<=3500;n++){
   g_stereo_scale=g_clip_scale=scales[k];
   const float x=n*.037f,y=n*.071f;
   int clip[4],old[4],next[4];
   if(camera_scissor_columns(x,y,256,256,g_stereo_scale,columns,clip)){
    range(clip,columns);
    if(columns==400){assert(camera_scissor(x,y,256,256,g_stereo_scale,old));assert(!memcmp(old,clip,sizeof old));}
    pixel_rectangle(x,y,0,256,256,0,0,0,0);
    if(projected(x,200)>0 && projected(x,200)<400)
     near(projected(box[0],200)*ratio,columns-clip[3]);
    if(projected(x+256,200)>0 && projected(x+256,200)<400)
     near(projected(box[0]+box[2],200)*ratio,columns-clip[1]);
    if(projected(y,120)>0 && projected(y,120)<240)
     near(projected(box[1],120),240-clip[2]);
    if(projected(y+256,120)>0 && projected(y+256,120)<240)
     near(projected(box[1]+box[3],120),240-clip[0]);
    if(camera_scissor_columns(x+256,y,256,256,g_stereo_scale,columns,next))assert(clip[1]==next[3]);
    if(camera_scissor_columns(x,y+256,256,256,g_stereo_scale,columns,next))assert(clip[0]==next[2]);
    g_clip_x=x;g_clip_y=y;g_clip_room_x=x;g_clip_room_w=256;g_parallax=0;g_clip_valid=false;
    cell_clip_apply();assert(!memcmp(actual,clip,sizeof clip));
   }
  }
 }
 /* The extra columns retain genuine half-pixel positions; they are not
    copies of a rectangle already rounded to a 400-column image. */
 g_stereo_scale=1;pixel_prepare();
 pixel_columns=400;float normal=pixel_edge(200.3f,200),vertical=pixel_edge(120.3f,120);
 pixel_columns=800;float high=pixel_edge(200.3f,200);
 near(normal,200);near(high,200.5f);near(pixel_edge(120.3f,120),vertical);
 assert(high!=normal);
 g_cell_clip=true;g_clip_x=200.3f;g_clip_y=80;g_parallax=0;
 Tex3DS_SubTexture texture={16,16};C2D_Image image={0,&texture};
 C2D_DrawParams sprite={{200.3f,80,16,16},{0,0},0,0};
 pixel_image(image,&sprite,0);near(last.pos.x,200.5f);
 pixel_columns=400;pixel_image(image,&sprite,0);near(last.pos.x,200);
 /* Switching back restores the original grid in the same process. */
 pixel_columns=400;near(pixel_edge(200.3f,200),normal);
 g_screen_columns=400;g_clip_valid=false;g_clip_scale=1;
 g_clip_x=72.3f;g_clip_y=8.3f;g_clip_room_x=g_clip_x;g_clip_room_w=256;
 cell_clip_apply();int legacy[4];assert(camera_scissor(g_clip_x,g_clip_y,256,256,1,legacy));
 assert(!memcmp(actual,legacy,sizeof legacy));assert(masks>0);
 /* The actual depth setter selects the profile, keeping both stereo
    eyes and their per-cell masks synchronized at 400 columns. */
 g_stereo_strength=1;g_clip_room_x=-184;g_clip_room_w=768;
 for(int strong=0;strong<2;strong++)for(int eye=-1;eye<=1;eye+=2){
  g_strong_3d=strong;g_eye=eye;
  for(int d=0;d<=130;d++){
   depth_set(d/100.f);
   near(g_parallax,stereo_offset_profile(eye,1,d/100.f,1,strong));
   assert(camera_scissor_columns(g_clip_x+g_parallax,g_clip_y,256,256,1,400,legacy));
   assert(!memcmp(actual,legacy,sizeof legacy));
  }
 }
 return 0;
}
''', ('camera.c', 'stereo.c'))

    def test_room_bounds_and_natural_proportions_do_not_depend_on_columns(self):
        run_c(r'''
#include "camera.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
static Game game,unchanged;
static void near(float a,float b){assert(fabsf(a-b)<.0001f);}
int main(void){
 memset(game.dun.map,255,sizeof game.dun.map);
 game.level=3;game.cx=2;game.cy=3;game.p.x=120;game.p.y=140;
 game.dun.nrooms=1;game.dun.map[3][2]=0;
 game.dun.rooms[0]=(DunRoom){.gx=2,.gy=3,.gw=2,.gh=2};
 game.seed=1234;game.rng=5678;unchanged=game;
 for(int fixed=0;fixed<2;fixed++)for(int wide=0;wide<2;wide++){
  CameraView c=fixed?camera_fixed_view(&game,wide):camera_view(&game,wide);
  const float x=72+(256-c.w)*.5f,y=8+(224-c.h)*.5f;
  int normal[4],high[4];
  assert(camera_scissor_columns(x,y,c.w,c.h,c.scale,400,normal));
  assert(camera_scissor_columns(x,y,c.w,c.h,c.scale,800,high));
  /* The physical sampling doubles only horizontal columns. Logical
     dimensions, uniform camera scale and vertical coverage stay put. */
  assert(normal[0]==high[0] && normal[2]==high[2]);
  assert(abs(high[1]-2*normal[1])<=1 && abs(high[3]-2*normal[3])<=1);
  if(fixed)near(c.w*c.scale,c.h*c.scale);
  else if(wide)near(c.w*c.scale/c.h/c.scale,400.f/225);
  CameraView again=fixed?camera_fixed_view(&game,wide):camera_view(&game,wide);
  assert(!memcmp(&c,&again,sizeof c) && !memcmp(&game,&unchanged,sizeof game));
 }
 return 0;
}
''', ('camera.c',))
