import unittest
from test_render import run_c,function,SOURCE


class LightSeamsTest(unittest.TestCase):
    def test_room_field_keeps_shared_vertices_identical(self):
        run_c(r'''
#include "light.h"
#include <assert.h>
#include <string.h>
#include <math.h>
static float left[LIGHT_ROWS][LIGHT_COLS][3],right[LIGHT_ROWS][LIGHT_COLS][3],below[LIGHT_ROWS][LIGHT_COLS][3];
int main(void){
 for(int frame=0;frame<1000;frame++){
  LightSet a={0},b={0},room={0};
  float x=220+frame*.071f,y=230+frame*.037f,r=1.4f+frame%17*.005f;
  light_add(&a,x,y,r,.6f,.6f,.6f);
  light_add(&a,248,248,2.25f,.65f,.4f,.3f); // torch near both cell boundaries
  light_add(&b,x-256,y,r,.6f,.6f,.6f); // the same Link, in the next cell
  light_merge(&room,&a,0,0);light_merge(&room,&b,256,0);
  assert(room.n==2); // Link's shared light is not multiplied by cell count
  light_grid_at(&room,0,0,0,left);light_grid_at(&room,0,256,0,right);light_grid_at(&room,0,0,256,below);
  for(int j=0;j<LIGHT_ROWS;j++)assert(!memcmp(left[j][LIGHT_COLS-1],right[j][0],sizeof left[j][0]));
  for(int i=0;i<LIGHT_COLS;i++)assert(!memcmp(left[LIGHT_ROWS-1][i],below[0][i],sizeof left[0][i]));
  if(!frame){ // the former cell-local lighting has a visible seam
   light_grid(&a,0,left);light_grid(&b,0,right);
   assert(fabsf(left[31][32][0]-right[31][0][0])>.1f);
  }
 }
 // Distinct coincident lights within a cell are retained, not collapsed.
 LightSet cell={0},room={0};light_add(&cell,1,1,1,1,0,0);light_add(&cell,1,1,1,1,0,0);
 light_merge(&room,&cell,0,0);assert(room.n==2);
 light_merge(&room,&cell,0,0);assert(room.n==2);
 for(int i=0;i<100;i++){LightSet one={0};light_add(&one,i,20,1,1,1,1);light_merge(&room,&one,0,0);}
 assert(room.n==LIGHT_MAX);
 return 0;
}
''',('light.c',))

    def test_composed_rooms_keep_independent_fields(self):
        src=(SOURCE/'camera_render.inc').read_text()
        # camera_lights returns bool, so the common helper's void prefix is replaced for extraction.
        body=function(src.replace('static bool camera_lights(','static void camera_lights('),'camera_lights').replace('static void camera_lights(','static bool camera_lights(')
        run_c(r'''
#include "game.h"
#include "light.h"
#include <assert.h>
#include <string.h>
static unsigned g_tick=1,builds;
static struct {bool valid,used[8];Game cells[8];LightSet lights[2];int light_rooms[2],nlight_rooms,cx,cy;unsigned light_tick;} scene_camera;
int game_lights(const Game *g,LightSet *s){
 builds++;light_clear(s);light_add(s,g->p.x,g->p.y,1.4f,.6f,.6f,.6f);
 if(g->tiles[0][0]){light_add(s,40,40,2,.8f,.4f,.1f);}
 return s->n;
}
'''+body+r'''
int main(void){
 scene_camera.valid=true;
 for(int i=0;i<3;i++){
  scene_camera.used[i]=true;Game *g=&scene_camera.cells[i];g->cx=i;g->cy=0;
  g->dun.nrooms=2;g->dun.map[0][0]=g->dun.map[0][1]=0;g->dun.map[0][2]=1;
  g->dun.rooms[0]=(DunRoom){.gx=0,.gy=0,.gw=2,.gh=1};
  g->dun.rooms[1]=(DunRoom){.gx=2,.gy=0,.gw=1,.gh=1};
  g->p.x=300-i*256;g->p.y=100;
 }
 scene_camera.cells[0].tiles[0][0]=6;
 LightSet a,b;int x,y;
 assert(camera_lights(&scene_camera.cells[1],&a,&x,&y) && x==256 && y==0 && a.n==2 && builds==2);
 assert(camera_lights(&scene_camera.cells[0],&b,&x,&y) && x==0 && b.n==2 && builds==2);
 assert(!memcmp(a.l,b.l,a.n*sizeof(Light)));
 assert(camera_lights(&scene_camera.cells[2],&a,&x,&y) && a.n==1 && builds==3);
 g_tick++;assert(camera_lights(&scene_camera.cells[0],&a,&x,&y) && builds==5);
 scene_camera.valid=false;assert(!camera_lights(&scene_camera.cells[0],&a,&x,&y));
 return 0;
}
''',('light.c',))

    def test_retro_frame_has_no_scanline_rows(self):
        body=function((SOURCE/'main.c').read_text(),'crt_overlay')
        run_c(r'''
#include <assert.h>
#include <stdint.h>
typedef uint32_t u32;
#define TOP_W 400
#define TOP_H 240
static unsigned stripes,corners,gradients;
#define C2D_Color32(r,g,b,a) ((u32)(a)<<24)
static void C2D_DrawRectSolid(float x,float y,float z,float w,float h,u32 c){(void)x;(void)y;(void)z;(void)c;if(w>250 && h<=1)stripes++;else corners++;}
static void C2D_DrawRectangle(float x,float y,float z,float w,float h,u32 a,u32 b,u32 c,u32 d){(void)x;(void)y;(void)z;(void)w;(void)h;(void)a;(void)b;(void)c;(void)d;gradients++;}
'''+body+r'''
int main(void){crt_overlay(256,224);crt_overlay(400,225);assert(!stripes && corners==32 && gradients==8);return 0;}
''')

    def test_partial_light_grid_matches_full_grid_and_leaves_hidden_vertices(self):
        run_c(r'''
#include "light.h"
#include <assert.h>
#include <string.h>
static float whole[LIGHT_ROWS][LIGHT_COLS][3],part[LIGHT_ROWS][LIGHT_COLS][3];
int main(void){
 for(int n=0;n<1000;n++){
  LightSet s={0};light_add(&s,220+n*.017f,230+n*.023f,1.4f,.6f,.2f,.4f);
  light_add(&s,270,240,2.25f,.2f,.4f,.7f);
  int x0=n%15,y0=n%19,x1=x0+1+n%17,y1=y0+1+n%13;
  light_grid_at(&s,.05f,256*(n%2),256*((n/2)%2),whole);
  for(int y=0;y<33;y++)for(int x=0;x<33;x++)for(int c=0;c<3;c++)part[y][x][c]=-123;
  light_grid_region_at(&s,.05f,256*(n%2),256*((n/2)%2),x0,y0,x1,y1,part);
  for(int y=0;y<33;y++)for(int x=0;x<33;x++){
   if(x>=x0 && x<=x1 && y>=y0 && y<=y1)assert(!memcmp(whole[y][x],part[y][x],sizeof part[0][0]));
   else for(int c=0;c<3;c++)assert(part[y][x][c]==-123);
  }
 }
 return 0;
}
''',('light.c',))
