"""Run the actual camera composition entry points against a GPU recorder."""
import unittest
from test_render import run_c


class FixedRenderTest(unittest.TestCase):
    def test_fixed_cell_bypasses_composition_and_can_return_to_follow(self):
        run_c(r'''
#include "camera.h"
#include "stereo.h"
#include "ui.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
typedef uint32_t u32;
#define TOP_W 400
#define TOP_H 240
#define BASE_OX 72
#define BASE_OY 8
#define GPU_SCISSOR_NORMAL 1
#define GPU_SCISSOR_DISABLE 0
static bool g_composing,g_preview;
static float g_camx,g_camy,g_shx,g_shy;
static unsigned g_tick=1;
static unsigned previews,draws,live_draws,dark_draws,reveals,masks,unmasks,bars,flushes;
static int actual_clip[4],expected_clip[4];
static u32 bar_colours[2];static unsigned other_overlays;
static const Game *live;
static bool require_fixed;
static void C2D_Flush(void){flushes++;}
static void C3D_SetScissor(int mode,int a,int b,int c,int d){
 if(mode==GPU_SCISSOR_NORMAL){masks++;actual_clip[0]=a;actual_clip[1]=b;actual_clip[2]=c;actual_clip[3]=d;}
 else unmasks++;
}
#include "stereo_render.inc"
static void C2D_DrawRectSolid(float x,float y,float z,float w,float h,u32 colour){
 (void)x;(void)y;(void)z;
 assert(!g_composing);
 if(h==5){assert(w==120 || w==60);assert(bars<2);bar_colours[bars++]=colour;}
 else other_overlays++;
}
static u32 C2D_Color32(unsigned r,unsigned g,unsigned b,unsigned a){return r|(g<<8)|(b<<16)|(a<<24);}
bool game_view_cell(const Game *g,int cx,int cy,Game *view){
 previews++;*view=*g;view->cx=cx;view->cy=cy;return true;
}
int game_lights(const Game *g,LightSet *out){(void)g;light_clear(out);return 0;}
float game_boss_health(const Game *g){(void)g;return .5f;}
static void draw_world(const Game *g){
 draws++;live_draws+=g==live;
 assert(g_composing);
 if(require_fixed){
  assert(g==live && !g_cell_clip && !g_defer_lighting);
  assert(masks==1 && !memcmp(actual_clip,expected_clip,sizeof actual_clip));
  /* Changing depth inside a live-cell draw cannot create per-cell masks. */
  unsigned before=masks;depth_set(.65f);depth_set(.08f);depth_set(0);assert(masks==before);
 }
}
static void dark_draw(const Game *g){(void)g;dark_draws++;}
static void draw_chest_reveal(const Game *g){(void)g;reveals++;}
#include "camera_render.inc"
static Game game,unchanged;
static void render_fixed(int eye){
 g_eye=eye;g_parallax=0;g_stereo_strength=1;g_stereo_scale=scene_camera.view.scale;
 masks=unmasks=bars=draws=live_draws=dark_draws=reveals=flushes=other_overlays=0;
 CameraView c=scene_camera.view;
 assert(camera_scissor(BASE_OX+(VIEW_W-c.w)*.5f-c.x,BASE_OY+(VIEW_H-c.h)*.5f-c.y,c.w,c.h,c.scale,expected_clip));
 unchanged=game;require_fixed=true;draw_camera_world(&game);require_fixed=false;
 assert(draws==1 && live_draws==1 && !dark_draws && !reveals);
 assert(masks==1 && unmasks==1 && bars==2);
 assert(!g_composing && !g_cell_clip && !g_defer_lighting && !g_preview);
 assert(!memcmp(&game,&unchanged,sizeof game));
}
int main(void){
 Ui u={0};u.fixed_camera=true;live=&game;
 memset(game.dun.map,255,sizeof game.dun.map);
 game.level=3;game.seed=41;game.rng=1234;game.cx=2;game.cy=3;
 game.dun.nrooms=1;game.dun.rooms[0]=(DunRoom){.gx=2,.gy=3,.gw=2,.gh=2};
 for(int y=3;y<5;y++)for(int x=2;x<4;x++)game.dun.map[y][x]=0;
 game.p.x=120;game.p.y=140;game.boss.alive=true;
 for(int wide=0;wide<2;wide++){
  u.widescreen=wide;unchanged=game;unsigned old=previews;
  camera_prepare(&game,&u);
  assert(scene_camera.fixed_camera && !scene_camera.valid && previews==old);
  for(int i=0;i<8;i++)assert(!scene_camera.used[i]);
  assert(!memcmp(&game,&unchanged,sizeof game));
  render_fixed(0);render_fixed(-1);render_fixed(1);
  assert(bar_colours[0]==C2D_Color32(40,0,0,220) && bar_colours[1]==C2D_Color32(220,40,40,255));
 }
 /* The live-cell drawing already applied its black fades. The boss bar
    must receive the corresponding colour attenuation exactly once. */
 game.fade=.5f;game.stair_arrival=0;render_fixed(0);
 assert(bar_colours[0]==C2D_Color32(20,0,0,220) && bar_colours[1]==C2D_Color32(110,20,20,255));
 game.fade=0;game.stair_arrival=12;render_fixed(-1);
 assert(bar_colours[0]==C2D_Color32(20,0,0,220) && bar_colours[1]==C2D_Color32(110,20,20,255));
 game.fade=.5f;game.stair_arrival=12;render_fixed(1);
 assert(bar_colours[0]==C2D_Color32(10,0,0,220) && bar_colours[1]==C2D_Color32(55,10,10,255));
 game.fade=0;game.stair_arrival=0;render_fixed(0);
 assert(bar_colours[0]==C2D_Color32(40,0,0,220) && bar_colours[1]==C2D_Color32(220,40,40,255));
 /* Switching to follow rebuilds the neighbouring scenes only at prepare,
    never during a draw. Switching back discards those cached portions. */
 u.fixed_camera=false;game.fade=.5f;game.stair_arrival=12;unchanged=game;unsigned before=previews;
 camera_prepare(&game,&u);assert(scene_camera.valid && !scene_camera.fixed_camera);
 assert(previews==before+3);assert(!memcmp(&game,&unchanged,sizeof game));
 before=previews;camera_prepare(&game,&u);assert(previews==before);
 g_eye=0;g_parallax=0;g_stereo_scale=scene_camera.view.scale;
 draws=live_draws=bars=other_overlays=0;unchanged=game;draw_camera_world(&game);
 assert(draws>=2 && !live_draws && previews==before);
 assert(bars==2 && other_overlays==2);
 assert(bar_colours[0]==C2D_Color32(40,0,0,220) && bar_colours[1]==C2D_Color32(220,40,40,255));
 assert(!memcmp(&game,&unchanged,sizeof game));
 game.fade=0;game.stair_arrival=0;
 u.fixed_camera=true;camera_prepare(&game,&u);assert(!scene_camera.valid && previews==before);
 for(int i=0;i<8;i++)assert(!scene_camera.used[i]);
 render_fixed(1);
 /* A fixed-screen door animation completes in its original presentation
    even if the user requests follow mode while it is active. */
 game.trans.active=true;game.trans.side=SIDE_BOTTOM;game.trans.t=12;game.trans.dur=60;game.trans.dist=256;
 unchanged=game;camera_prepare(&game,&u);u.fixed_camera=false;
 camera_prepare(&game,&u);assert(scene_camera.fixed_camera && !scene_camera.valid && previews==before);
 assert(!memcmp(&game,&unchanged,sizeof game));render_fixed(-1);
 game.trans.active=false;unchanged=game;camera_prepare(&game,&u);
 assert(!scene_camera.fixed_camera && scene_camera.valid && previews==before+3);
 assert(!memcmp(&game,&unchanged,sizeof game));
 return 0;
}
''', ('camera.c', 'stereo.c', 'light.c'))
