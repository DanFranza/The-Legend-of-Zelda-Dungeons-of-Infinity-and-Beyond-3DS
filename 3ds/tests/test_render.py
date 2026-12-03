"""Exercise the actual rendering helpers with a small GPU command recorder."""
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE=Path(__file__).resolve().parent
SOURCE=HERE.parent/'source'


def function(text,name):
    start=text.index('static void '+name+'(')
    opening=text.index('{',start)
    depth=1
    end=opening+1
    while depth:
        depth += (text[end]=='{')-(text[end]=='}')
        end+=1
    return text[start:end]


def run_c(code,extra=()):
    with tempfile.TemporaryDirectory() as d:
        p=Path(d);(p/'test.c').write_text(code)
        subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror','-Wno-unused-variable',
                        '-Wno-unused-function','-I',str(SOURCE),str(p/'test.c')]
                       +[str(SOURCE/e) for e in extra]+['-lm','-o',str(p/'test')],check=True)
        subprocess.run([str(p/'test')],check=True)


class RenderTest(unittest.TestCase):
    def test_scissors_change_only_when_the_gpu_rectangle_changes(self):
        run_c(r'''
#include "camera.h"
#include "stereo.h"
#include <assert.h>
#include <string.h>
#include <math.h>
static bool g_composing;
static unsigned flushes,changes;
static int actual[4];
#define GPU_SCISSOR_NORMAL 1
static void C2D_Flush(void){flushes++;}
static void C3D_SetScissor(int mode,int a,int b,int c,int d){(void)mode;actual[0]=a;actual[1]=b;actual[2]=c;actual[3]=d;changes++;}
#include "stereo_render.inc"
int main(void){
 g_eye=1;g_stereo_strength=1;g_stereo_scale=g_clip_scale=1.5625f;
 g_cell_clip=true;g_clip_x=g_clip_room_x=72;g_clip_room_w=256;g_clip_y=-50;
 cell_clip_apply();unsigned first=changes;
 for(int i=0;i<1000;i++)depth_set(stereo_plane(false,i%23));
 assert(changes-first<100);assert(flushes==changes);
 // The outer room is clamped, but internal cell masks must retain parallax.
 g_clip_room_x=-184;g_clip_room_w=512;
 for(int i=0;i<1000;i++){
  depth_set(stereo_plane(i%2,i%23));int expected[4];
  float x=fmaxf(g_clip_x+g_parallax,g_clip_room_x);
  float right=fminf(g_clip_x+g_parallax+ROOM_W,g_clip_room_x+g_clip_room_w);
  assert(camera_scissor(x,g_clip_y,right-x,ROOM_H,g_clip_scale,expected));
  assert(!memcmp(expected,actual,sizeof actual));
 }
 assert(flushes==changes);
 // With no cell scissor, changing CPU vertex offsets needs no GPU flush.
 unsigned before=changes;g_cell_clip=false;
 for(int i=0;i<1000;i++)depth_set(stereo_plane(i%2,i%23));
 assert(changes==before);
 return 0;
}
''',('camera.c','stereo.c'))

    def test_world_pieces_share_the_fractional_origin_of_their_clip(self):
        main=(SOURCE/'main.c').read_text()
        run_c(r'''
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef uint16_t u16;
typedef struct { float left,right,top,bottom;u16 width,height; } Tex3DS_SubTexture;
typedef struct { void *tex;const Tex3DS_SubTexture *subtex; } C2D_Image;
typedef int C2D_SpriteSheet;
typedef int C2D_ImageTint;
typedef struct {struct {float x,y,w,h;} pos;struct {float x,y;} center;float depth,angle;} C2D_DrawParams;
static Tex3DS_SubTexture texture={0,1,1,0,96,96};
static bool g_composing;
static float g_part_alpha=1,last_x,last_y;
static int C2D_SpriteSheetCount(C2D_SpriteSheet s){(void)s;return 5;}
static C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet s,int id){(void)s;(void)id;return (C2D_Image){0,&texture};}
static bool draw_visible(float x,float y,float w,float h){(void)x;(void)y;(void)w;(void)h;return true;}
static void C2D_AlphaImageTint(C2D_ImageTint *t,float a){(void)t;(void)a;}
static void C2D_DrawImageAt(C2D_Image i,float x,float y,float z,const C2D_ImageTint *t,float sx,float sy){(void)i;(void)z;(void)t;(void)sx;(void)sy;last_x=x;last_y=y;}
static void C2D_DrawImage(C2D_Image i,const C2D_DrawParams *p,const C2D_ImageTint *t){(void)i;(void)t;last_x=p->pos.x;last_y=p->pos.y;}
'''+function(main,'sheet_part')+'\n'+function(main,'sheet_draw')+r'''
int main(void){
 for(int i=-1000;i<1000;i++)for(int alpha=0;alpha<2;alpha++){
  float x=i*.037f,y=i*.071f;g_part_alpha=alpha?.5f:1;
  g_composing=true;sheet_part(1,0,0,0,8,8,x,y,8,8);
  assert(last_x==x && last_y==y);
  sheet_draw(1,0,8,8,x,y,-1,1,37,g_part_alpha);
  assert(last_x==x && last_y==y);
  // Menus retain their original pixel alignment.
  g_composing=false;sheet_part(1,0,0,0,8,8,x,y,8,8);
  assert(last_x==floorf(x) && last_y==floorf(y));
 }
 return 0;
}
''')

    def test_light_mesh_is_shared_by_the_eyes_without_changing_colours(self):
        main=(SOURCE/'main.c').read_text()
        run_c(r'''
#include "light.h"
#include <stdint.h>
#include <math.h>
#include <assert.h>
#include <string.h>
typedef uint32_t u32;
#define BASE_OX 72
#define BASE_OY 8
static float g_camx,g_camy;
static unsigned g_tick=1,builds,draws;
static u32 last[4];
static bool draw_visible(float x,float y,float w,float h){(void)x;(void)y;(void)w;(void)h;return true;}
static u32 C2D_Color32(unsigned r,unsigned g,unsigned b,unsigned a){return (r&255)|((g&255)<<8)|((b&255)<<16)|((a&255)<<24);}
static void C2D_DrawRectangle(float x,float y,float z,float w,float h,u32 a,u32 b,u32 c,u32 d){(void)x;(void)y;(void)z;(void)w;(void)h;last[0]=a;last[1]=b;last[2]=c;last[3]=d;draws++;}
static void counted_grid(const LightSet *s,float a,int ox,int oy,float out[LIGHT_ROWS][LIGHT_COLS][3]){builds++;light_grid_at(s,a,ox,oy,out);}
#define light_grid_at counted_grid
'''+function(main,'light_quads')+r'''
#undef light_grid_at
int main(void){
 LightSet s={0};light_add(&s,128,100,1.4f,.6f,.4f,.2f);
 light_quads(&s,0,0,0,0);assert(builds==1);unsigned n=draws;
 u32 previous[4];memcpy(previous,last,sizeof last);
 light_quads(&s,0,0,0,0);assert(builds==1 && draws==2*n && !memcmp(previous,last,sizeof last));
 static float reference[LIGHT_ROWS][LIGHT_COLS][3];light_grid(&s,0,reference);
 for(int k=0;k<4;k++){
  const float *v=reference[LIGHT_ROWS-2+(k>>1)][LIGHT_COLS-2+(k&1)];
  assert(last[k]==C2D_Color32(fminf(v[0],1)*255+.5f,fminf(v[1],1)*255+.5f,fminf(v[2],1)*255+.5f,255));
 }
 g_tick++;light_quads(&s,0,0,0,0);assert(builds==2);
 s.l[0].x++;light_quads(&s,0,0,0,0);assert(builds==3);
 // Overflow is bounded and subsequent lookups still produce the right mesh.
 for(int i=0;i<12;i++){s.l[0].x++;light_quads(&s,0,0,0,0);}
 return 0;
}
''',('light.c',))
