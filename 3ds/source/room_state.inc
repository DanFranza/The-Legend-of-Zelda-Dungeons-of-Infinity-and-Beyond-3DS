/* One live actor pool per logical room, plus bounded local geometry views.
   Reframing a large room never destroys actors or restores stolen inventory. */
#include <stddef.h>
static bool room_live(const Game *g)
{
 return g->room_runtime.ready && !g->outside && !g->tent && g->level>0 &&
  g->room_runtime.level==g->level && g->room_runtime.seed==g->seed &&
  g->cx>=0 && g->cy>=0 && g->cx<DUN_GRID && g->cy<DUN_GRID &&
  g->dun.map[g->cy][g->cx]==g->room_runtime.room;
}
static int room_slot(const Game *g,int cx,int cy)
{
 if(!room_live(g))return -1;
 for(int i=0;i<g->room_runtime.count;i++)
  if(g->room_runtime.cells[i].cx==cx && g->room_runtime.cells[i].cy==cy)return i;
 return -1;
}
static void geometry_capture(RoomGeometry *out,const Game *g)
{
#define ROOM_COPY(type,name,array) memcpy(&out->name,&g->name,sizeof g->name);
 ROOM_LOCAL_FIELDS(ROOM_COPY)
#undef ROOM_COPY
 out->blue=g->crystal_blue;out->cx=g->cx;out->cy=g->cy;
}
static void geometry_apply(Game *g,const RoomGeometry *in)
{
#define ROOM_COPY(type,name,array) memcpy(&g->name,&in->name,sizeof g->name);
 ROOM_LOCAL_FIELDS(ROOM_COPY)
#undef ROOM_COPY
 if(in->blue!=g->crystal_blue)for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++){
  uint8_t *t=&g->tiles[y][x];
  if(*t==TILE_RED_UP || *t==TILE_BLUE_UP)(*t)++;
  else if(*t==TILE_RED_DOWN || *t==TILE_BLUE_DOWN)(*t)--;
 }
 g->cx=in->cx;g->cy=in->cy;prison_enter(g);
}
static void room_geometry_store(Game *g)
{
 const int slot=room_slot(g,g->cx,g->cy);
 if(slot<0)return;
 RoomGeometry *old=&g->room_runtime.cells[slot];
 const bool changed=memcmp(old->tiles,g->tiles,sizeof g->tiles) ||
  memcmp(&old->relief,&g->relief,sizeof g->relief) || memcmp(old->edges,g->edges,sizeof g->edges) ||
  memcmp(old->torch,g->torch,sizeof g->torch);
 geometry_capture(old,g);if(changed)g->room_runtime.revision++;
}
static void room_shift(Game *g,float dx,float dy,bool player)
{game_scene_shift(g,dx,dy,player);}
static bool room_view_geometry(const Game *g,int cx,int cy,Game *view)
{
 const int slot=room_slot(g,cx,cy);
 if(slot<0)return false;
 geometry_apply(view,&g->room_runtime.cells[slot]);
 room_shift(view,(g->cx-cx)*ROOM_W,(g->cy-cy)*ROOM_H,false);
 return true;
}
static void room_runtime_init(Game *g)
{
 if(g->room_runtime.preview || g->outside || g->tent || g->level<=0)return;
 const int id=g->dun.map[g->cy][g->cx];
 if(id<0 || id>=g->dun.nrooms)return;
 const DunRoom *r=&g->dun.rooms[id];
 if(r->gw*r->gh<=1 || r->gw*r->gh>4)return;
 RoomRuntime *w=&g->room_runtime;
 static uint32_t generation;w->generation=++generation;
 w->ready=true;w->level=g->level;w->seed=g->seed;w->room=id;w->count=0;w->revision++;
 const int live_x=g->cx,live_y=g->cy;
 geometry_capture(&w->cells[w->count++],g);
 static Game other;
 for(int cy=r->gy;cy<r->gy+r->gh;cy++)for(int cx=r->gx;cx<r->gx+r->gw;cx++){
  if(cx==live_x && cy==live_y)continue;
  game_scene_copy(&other,g);other.cx=cx;other.cy=cy;
  other.p.x+=(live_x-cx)*ROOM_W;other.p.y+=(live_y-cy)*ROOM_H;
  build_cell(&other);if(other.room_invalid){g->room_invalid=true;w->ready=false;return;}geometry_capture(&w->cells[w->count++],&other);
  g->enemy_roster[cy*DUN_GRID+cx]=other.enemy_roster[cy*DUN_GRID+cx];
  const int base=MAX_ENEMIES*(w->count-1);
  for(int n=0;n<MAX_ENEMIES;n++){
   Enemy e=other.enemies[n];if(!e.alive)continue;
   e.x+=(cx-live_x)*ROOM_W;e.y+=(cy-live_y)*ROOM_H;
   e.body_x+=(cx-live_x)*ROOM_W;e.body_y+=(cy-live_y)*ROOM_H;
   e.tail_x+=(cx-live_x)*ROOM_W;e.tail_y+=(cy-live_y)*ROOM_H;
   if((e.type==EN_GURU || e.type==EN_KYAMERON_MOVING) && e.head>=0)e.head+=base;
   const float d=e.dir==DIR_RIGHT?(cx-live_x)*ROOM_W:(cy-live_y)*ROOM_H;
   e.track_min+=d;e.track_max+=d;e.origin_cell=cy*DUN_GRID+cx+1;
   g->enemies[base+n]=e;
  }
  for(int n=0;n<MAX_PICKUPS;n++)if(other.pickups[n].alive){
   const bool key=other.pickups[n].kind==PICK_OBJECTIVE_KEY;
   for(int k=key?KEY_SLOT:0;k<(key?MAX_PICKUPS:KEY_SLOT);k++)if(!g->pickups[k].alive){
    g->pickups[k]=other.pickups[n];g->pickup_origin[k]=other.pickup_origin[n];g->pickups[k].x+=(cx-live_x)*ROOM_W;g->pickups[k].y+=(cy-live_y)*ROOM_H;break;
   }
  }
 }
}
static bool room_rebase(Game *g,int side)
{
 const int cx=g->cx+SDX[side],cy=g->cy+SDY[side];
 const int slot=room_slot(g,cx,cy);
 if(slot<0)return false;
 room_geometry_store(g);
 room_shift(g,-SDX[side]*ROOM_W,-SDY[side]*ROOM_H,true);
 geometry_apply(g,&g->room_runtime.cells[slot]);
 g->fall_valid=false;g->trans.active=false;g->auto_t=0;g->warp_lock=false;
 g->room_runtime.revision++;mark_seen(g);return true;
}
static const Game *room_query(const Game *g,float *x,float *y)
{
 if(!room_live(g))return NULL;
 const int dx=(int)floorf(*x/ROOM_W),dy=(int)floorf(*y/ROOM_H);
 const int slot=room_slot(g,g->cx+dx,g->cy+dy);
 if(slot<0)return NULL;
 static struct {Game scene;const Game *owner;uint32_t revision,tick,generation;int slot;} query[4];
 if(query[slot].owner!=g || query[slot].generation!=g->room_runtime.generation || query[slot].revision!=g->room_runtime.revision ||
    query[slot].tick!=g->play_ticks || query[slot].scene.crystal_blue!=g->crystal_blue || query[slot].slot!=slot){
  Game *q=&query[slot].scene;game_scene_copy(q,g);
  geometry_apply(q,&g->room_runtime.cells[slot]);
  query[slot].owner=g;query[slot].generation=g->room_runtime.generation;query[slot].revision=g->room_runtime.revision;
  query[slot].tick=g->play_ticks;query[slot].slot=slot;
 }
 *x-=dx*ROOM_W;*y-=dy*ROOM_H;return &query[slot].scene;
}
void game_room_bounds(const Game *g,float *l,float *t,float *r,float *b)
{
 *l=*t=0;*r=ROOM_W;*b=ROOM_H;
 if(!room_live(g))return;
 const DunRoom *room=&g->dun.rooms[g->room_runtime.room];
 *l=(room->gx-g->cx)*ROOM_W;*t=(room->gy-g->cy)*ROOM_H;
 *r=*l+room->gw*ROOM_W;*b=*t+room->gh*ROOM_H;
}
bool game_room_contains(const Game *g,float x,float y,float inset)
{
 float l,t,r,b;game_room_bounds(g,&l,&t,&r,&b);
 return x>=l+inset && x<r-inset && y>=t+inset && y<b-inset;
}

/* Temporary geometry context for a world projectile. Actor coordinates are
   translated together; this never rebuilds or discards the live population. */
static int room_context_enter(Game *g,float x,float y)
{
 if(!room_live(g))return -1;
 const int cx=g->cx+(int)floorf(x/ROOM_W),cy=g->cy+(int)floorf(y/ROOM_H);
 const int next=room_slot(g,cx,cy),old=room_slot(g,g->cx,g->cy);
 if(next<0 || next==old)return -1;
 room_geometry_store(g);room_shift(g,(g->cx-cx)*ROOM_W,(g->cy-cy)*ROOM_H,true);
 geometry_apply(g,&g->room_runtime.cells[next]);return old;
}
static void room_context_leave(Game *g,int old)
{
 if(old<0)return;
 room_geometry_store(g);const RoomGeometry *q=&g->room_runtime.cells[old];
 room_shift(g,(g->cx-q->cx)*ROOM_W,(g->cy-q->cy)*ROOM_H,true);geometry_apply(g,q);
}

/* Off-screen torches and their switches keep advancing in the same room. */
static void light_step(Game *g)
{
 light_step_local(g);if(!room_live(g))return;
 for(int i=0;i<g->room_runtime.count;i++){
  RoomGeometry *q=&g->room_runtime.cells[i];
  if(q->cx==g->cx && q->cy==g->cy)continue;
  for(int n=1;n<1+LIGHT_FLICKERS;n++)light_flicker(&q->flick[n],.15f);
  bool changed=false;
  for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++){
   uint8_t *t=&q->torch[y][x];
   if(*t>0 && *t<TORCH_LIT){if(++*t>=TORCH_RAMP)*t=TORCH_LIT;changed=true;}
  }
  if(changed)g->room_runtime.revision++;
  bool solved=q->switch_door && q->nswitch_torches;
  for(int n=0;n<q->nswitch_torches;n++){
   const int pos=q->switch_torches[n];if(q->torch[pos/COLS][pos%COLS]!=TORCH_LIT)solved=false;
  }
  if(solved){
   int old=room_context_enter(g,(q->cx-g->cx)*ROOM_W+128,(q->cy-g->cy)*ROOM_H+128);
   solve_door_switch(g);room_context_leave(g,old);
  }
 }
}
