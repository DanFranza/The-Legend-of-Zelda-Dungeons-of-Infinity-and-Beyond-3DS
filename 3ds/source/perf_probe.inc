/* Opt-in repeatable rendering/AI benchmark; never enabled in a playable build.
   Isolated from player saves by DOI_AUTOPLAY. Compare identical scene/run rows. */
#ifdef DOI_PERF_PROBE
#ifndef DOI_AUTOPLAY
#error DOI_PERF_PROBE requires DOI_AUTOPLAY
#endif
#include "game_int.h"
#ifdef DOI_DISPLAY_PROBE
#define PERF_SPAN 30
#else
#define PERF_SPAN 180
#endif
#define PERF_LIMIT (8*3*PERF_SPAN)
static unsigned perf_frame,perf_stage;
static float perf_stereo;
static double perf_step_ms,perf_prepare_ms,perf_draw_ms;
static FILE *perf_file;
static void perf_setup(Game *g,Ui *u)
{
 if(perf_frame>=PERF_LIMIT){u->screen=SCR_PAUSE;return;}
 if(!perf_file && perf_frame<PERF_LIMIT){
#ifdef DOI_PERF_AFTER
  perf_file=fopen(DATA_DIR "/performance-v54-after.csv","w");
#else
  perf_file=fopen(DATA_DIR "/performance-v54-before.csv","w");
#endif
  if(perf_file)fprintf(perf_file,"stage,repeat,frame,level,gw,gh,alive,step_ms,prepare_ms,draw_ms,gpu_ms,flushes,linear_free,columns,stereo,vram_free\n");
 }
 const unsigned stage=perf_frame/PERF_SPAN;
 if(perf_frame%PERF_SPAN==0){
  perf_stage=stage%8;
  const bool big=(perf_stage%4)>=2, crowded=(perf_stage%2)!=0;
  game_begin(g,0,0,41);
#ifdef DOI_PERF_LIT_PROBE
  game_start_level(g,1,41);
#else
  game_start_level(g,3,41);
#endif
  int wanted=1;
  if(big)for(int n=0;n<g->dun.nrooms;n++){const DunRoom *r=&g->dun.rooms[n];if(r->kind==ROOM_NORMAL && r->gw*r->gh>wanted)wanted=r->gw*r->gh;}
  int width=1,height=1;
  for(int n=0;n<g->dun.nrooms;n++){
   const DunRoom *r=&g->dun.rooms[n];
   if(r->gw*r->gh!=wanted || r->kind!=ROOM_NORMAL)continue;
   g->cx=r->gx;g->cy=r->gy;width=r->gw;height=r->gh;game_rebuild(g);break;
  }
  g->p.x=width>1?248:128;g->p.y=height>1?248:160;
  g->p.hurt=999;g->p.hp=g->p.maxhp;
  for(int n=0;n<MAX_ENEMIES;n++)g->enemies[n].alive=false;
  if(crowded)for(int n=0;n<8;n++)enemy_spawn(g,&g->enemies[n],EN_SOLDIER,64+(n%4)*32,72+(n/4)*48,DROP_NONE);
  g->intro=g->fade=g->auto_t=0;g->name_show=false;g->dlg.active=false;g->boss.alive=false;
  u->screen=SCR_PLAY;u->widescreen=true;
  perf_stereo=perf_stage>=4?1:0;
#ifdef DOI_DISPLAY_PROBE
  /* Repeat 400 -> 800 -> stereo -> 800 with both room sizes. */
  u->hires_2d=perf_stage%4==1 || perf_stage%4==3;
  u->strong_3d=true;perf_stereo=perf_stage%4==2?1:0;
#endif
 }
 g->p.hurt=999;g->p.hp=g->p.maxhp;
}
static void perf_record(const Game *g)
{
 if(perf_file && perf_frame<PERF_LIMIT && perf_frame%PERF_SPAN>=PERF_SPAN/6){
  int alive=0;for(int n=0;n<MAX_ENEMIES;n++)alive+=g->enemies[n].alive;
  const DunRoom *r=&g->dun.rooms[g->dun.map[g->cy][g->cx]];
  fprintf(perf_file,"%u,%u,%u,%d,%d,%d,%d,%.4f,%.4f,%.4f,%.4f,%u,%lu,%u,%u,%lu\n",perf_stage,perf_frame/(8*PERF_SPAN),perf_frame%PERF_SPAN,g->level,r->gw,r->gh,alive,perf_step_ms,perf_prepare_ms,perf_draw_ms,C3D_GetDrawingTime(),perf_flushes,linearSpaceFree(),g_screen_columns,g_display.mode==DISPLAY_STEREO,vramSpaceFree());
  if(perf_frame%PERF_SPAN==PERF_SPAN-1)fflush(perf_file);
 }
 perf_frame++;
 if(perf_file && perf_frame==PERF_LIMIT){fclose(perf_file);perf_file=NULL;}
}
#endif

/* Synthetic seam check: four contiguous cells with identical floor art.
   The camera crosses fractional positions; no game simulation/save is used. */
#ifdef DOI_SEAM_PROBE
#ifndef DOI_AUTOPLAY
#error DOI_SEAM_PROBE requires DOI_AUTOPLAY
#endif
static unsigned seam_frame;
static void seam_setup(Game *g,Ui *u)
{
 if(!seam_frame){
  game_begin(g,0,0,1);game_start_level(g,4,1);
  memset(g->dun.map,255,sizeof g->dun.map);g->dun.nrooms=1;
  g->dun.rooms[0]=(DunRoom){.gx=1,.gy=1,.gw=2,.gh=2,.kind=ROOM_NORMAL};
  for(int y=1;y<=2;y++)for(int x=1;x<=2;x++)g->dun.map[y][x]=0;
  g->cx=g->cy=1;g->intro=g->fade=g->auto_t=0;g->dlg.active=false;g->name_show=false;
 }
 g->p.x=256+24*sinf(seam_frame*.013f);g->p.y=256+24*cosf(seam_frame*.017f);
 u->screen=SCR_PLAY;u->widescreen=(seam_frame/240)%2==0;u->crt=(seam_frame/120)%2==0;
 seam_frame++;
}
static void seam_cells(const Game *g)
{
 for(int i=0;i<8;i++)if(scene_camera.used[i]){
  Game *s=&scene_camera.cells[i];int cx=s->cx,cy=s->cy;
  memset(s,0,sizeof *s);s->level=4;s->seed=g->seed;s->dun=g->dun;
  for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)s->tiles[y][x]=4;
  if(cx==1 && cy==1){s->tiles[14][14]=6;s->torch[14][14]=TORCH_LIT;}
  s->flick[0]=g->flick[0];
  s->cx=cx;s->cy=cy;s->p=g->p;s->p.x+=(g->cx-cx)*ROOM_W;s->p.y+=(g->cy-cy)*ROOM_H;
  for(int side=0;side<4;side++)s->edges[side].kind=DUN_OPEN;
 }
}
#endif
