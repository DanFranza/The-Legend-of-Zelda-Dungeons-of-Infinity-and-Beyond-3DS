/* Real, generated rooms: coordinate rebases must not rebuild their actors. */
#include "game_int.h"
#include "roomtpl.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Game g, original, baseline, view, expected;
static int crossings, previews;

static void step(unsigned down)
{
 const Input in={.down=down};game_step(&g,&in);
 assert(!g.room_invalid);
}

static void quiet(void)
{
 g.intro=0;g.fade=0;g.auto_t=0;g.trans.active=false;g.dlg.active=false;
 g.fall_timer=g.stair_dir=g.stair_arrival=0;g.p.state=PS_FREE;g.p.carry=false;
 g.p.hurt=99999;g.p.bounce=g.p.swing=g.p.shock=g.p.use=0;g.p.cape_on=false;
 g.hook.mode=HOOK_IDLE;game_sword_cancel(&g.p);g.boss.alive=false;
 g.opt[GO_WALLMASTER]=0;
 memset(g.enemies,0,sizeof g.enemies);memset(g.pickups,0,sizeof g.pickups);
 memset(g.bombs,0,sizeof g.bombs);memset(g.arrows,0,sizeof g.arrows);
 memset(g.shots,0,sizeof g.shots);memset(g.effects,0,sizeof g.effects);
 memset(g.orb_waves,0,sizeof g.orb_waves);g.boomerang.alive=false;
 g.beam.alive=false;g.thrown.alive=false;
}

/* Find an actual walkable internal seam, without replacing generated walls,
   relief, door status, floor masks or room models with a synthetic rectangle. */
static void enter_large_room(int level)
{
 game_begin(&g,0,0,41);assert(game_start_level(&g,level,41));
 for(int cy=0;cy<DUN_GRID;cy++)for(int cx=0;cx<DUN_GRID;cx++){
  if(!dungeon_same_room(&g.dun,cx,cy,SIDE_RIGHT))continue;
  const uint32_t seen[2]={0};
  assert(game_restore(&g,level,41,cx,cy,seen));quiet();baseline=g;
  for(int lower=0;lower<2;lower++)for(int y=32;y<224;y+=4){
   g=baseline;g.p.x=255;g.p.y=y;g.p.lower_floor=lower;g.p.dir=DIR_RIGHT;
   if(!game_player_free(&g,g.p.x,g.p.y) || !game_ground_at(&g,g.p.x,g.p.y+LINK_ORIGIN_Y,lower))continue;
   original=g;step(IN_RIGHT);
   if(g.cx==cx+1 && g.cy==cy && !g.trans.active){
    g=original;assert(g.room_runtime.ready && g.room_runtime.count>=2);
    assert(!g.room_runtime.preview);return;
   }
  }
 }
 fprintf(stderr,"No playable large-room seam found: level%d seed41\n",level);assert(0);
}

static void inspect_preview(int cx,int cy)
{
 original=g;
 assert(game_view_cell(&g,cx,cy,&view));
 assert(!memcmp(&g,&original,sizeof g));
 assert(view.room_runtime.preview && !view.room_runtime.ready);
 assert(view.cx==cx && view.cy==cy);
 const float dx=(g.cx-cx)*ROOM_W,dy=(g.cy-cy)*ROOM_H;
 for(int i=0;i<MAX_ACTORS;i++)if(g.enemies[i].alive){
  assert(view.enemies[i].alive && view.enemies[i].age==g.enemies[i].age);
  assert(view.enemies[i].x==g.enemies[i].x+dx && view.enemies[i].y==g.enemies[i].y+dy);
  assert(view.enemies[i].hx==g.enemies[i].hx && view.enemies[i].hy==g.enemies[i].hy);
  assert(view.enemies[i].origin_cell==g.enemies[i].origin_cell);
 }
 if(g.bombs[0].alive)assert(view.bombs[0].x==g.bombs[0].x+dx && view.bombs[0].y==g.bombs[0].y+dy);
 if(g.arrows[0].alive)assert(view.arrows[0].x==g.arrows[0].x+dx && view.arrows[0].life==g.arrows[0].life);
 previews++;
}

static void assert_actor_rebase(const Game *before,float dx,float dy)
{
 /* Use the public translation contract to cover all coordinate-bearing
    pools. Explicit direction assertions prevent matching a wrong contract. */
 expected=*before;game_scene_shift(&expected,dx,dy,false);
 assert(!memcmp(g.enemies,expected.enemies,sizeof g.enemies));
 assert(!memcmp(g.bombs,expected.bombs,sizeof g.bombs));
 assert(!memcmp(g.arrows,expected.arrows,sizeof g.arrows));
 assert(!memcmp(g.shots,expected.shots,sizeof g.shots));
 assert(!memcmp(&g.boomerang,&expected.boomerang,sizeof g.boomerang));
 assert(!memcmp(&g.beam,&expected.beam,sizeof g.beam));
 assert(!memcmp(g.beam_hit,expected.beam_hit,sizeof g.beam_hit));
 assert(!memcmp(&g.thrown,&expected.thrown,sizeof g.thrown));
 assert(!memcmp(g.orb_waves,expected.orb_waves,sizeof g.orb_waves));
 /* Room effects are deliberately clocked before the movement/rebase. */
 expected.effects[0].age++;
 assert(!memcmp(g.effects,expected.effects,sizeof g.effects));
 assert(g.enemies[0].hx==.6f && g.enemies[0].hy==-.8f);
 assert(g.enemies[0].x==before->enemies[0].x+dx && g.enemies[0].y==before->enemies[0].y+dy);
 assert(g.bombs[0].x==before->bombs[0].x+dx && g.bombs[0].y==before->bombs[0].y+dy);
 crossings++;
}

static void population_round_trip(int level)
{
 enter_large_room(level);
 const int cx=g.cx,cy=g.cy;
 const int slot=inventory_columns(g.p.bag,g.p.extra_start_slots);
 g.p.inventory[slot]=(InventorySlot){6,0,1,0};g.p.items|=ITEM_BOOMERANG;
 g.p.stolen_items|=1u<<USE_BOOMERANG;
 g.enemies[0]=(Enemy){.type=EN_PIKIT,.alive=true,.state=ES_STUN,.stun=9999,
  .x=180,.y=180,.hx=.6f,.hy=-.8f,.energy=4,.stolen=1,.stolen_kind=STOLEN_ITEM,
  .stolen_item=USE_BOOMERANG,.stolen_slot=slot+1,.origin_cell=cy*DUN_GRID+cx+1};
 const bool lower=g.p.lower_floor;
 g.bombs[0]=(Bomb){.x=240,.y=g.p.y,.alive=true,.fuse=80,.lower=lower};
 g.arrows[0]=(Arrow){.x=240,.y=g.p.y,.alive=true,.life=50,.vx=2,.lower=lower};
 g.shots[0]=(Shot){.x=240,.y=g.p.y,.alive=true,.vx=2,.kind=PROJ_ROCK,.lower=lower};
 g.boomerang=(Boomerang){.x=200,.y=180,.alive=true,.dir=DIR_LEFT,.travelled=32,.lower=lower};
 g.beam=(Beam){.x=180,.y=160,.alive=true,.dir=DIR_RIGHT,.vx=BEAM_SPEED,.wall=-1,.lower=lower};
 g.beam_hit[0]=(BeamHit){.x=150,.y=160,.alive=true,.t=2,.lower=lower};
 g.thrown=(Thrown){.x=160,.y=150,.alive=true,.z=10,.vz=1,.dir=DIR_RIGHT,.lower=lower};
 g.orb_waves[0]=(OrbWave){.x=160,.y=120,.alive=true,.age=3,.lower=lower};
 g.effects[0]=(RoomEffect){.x=180,.y=130,.age=2,.life=16,.kind=FX_KYAMERON_SPARK,.lower=lower};
 inspect_preview(cx+1,cy);
 baseline=g;step(IN_RIGHT);
 assert(g.cx==cx+1 && g.cy==cy && !g.trans.active);
 assert_actor_rebase(&baseline,-ROOM_W,0);
 assert(!g.p.inventory[slot].enabled && !game_item_owned(&g.p,USE_BOOMERANG));
 assert(g.enemies[0].stolen==1 && g.p.stolen_items&(1u<<USE_BOOMERANG));
 inspect_preview(cx,cy);
 baseline=g;step(IN_LEFT);
 assert(g.cx==cx && g.cy==cy && !g.trans.active);
 assert_actor_rebase(&baseline,ROOM_W,0);
 assert(!g.p.inventory[slot].enabled && g.enemies[0].stolen==1);
 enemy_restore_stolen(&g,&g.enemies[0]);
 assert(g.p.inventory[slot].enabled && game_item_owned(&g.p,USE_BOOMERANG));
 assert(!g.enemies[0].stolen && !(g.p.stolen_items&(1u<<USE_BOOMERANG)));
 printf("level%d seed41: real room %d,%d <-> %d,%d, population and projectiles retained\n",level,cx,cy,cx+1,cy);
}

static void animated_neighbor(void)
{
 enter_large_room(1);
 const int cx=g.cx,cy=g.cy,bar=MAX_ENEMIES+1,child=bar+1;
 const int origin=cy*DUN_GRID+cx+2;
 g.enemies[bar]=(Enemy){.type=EN_GURU_BAR,.alive=true,.x=ROOM_W+128,.y=128,.speed=2,.origin_cell=origin};
 g.enemies[child]=(Enemy){.type=EN_GURU,.alive=true,.x=ROOM_W+144,.y=128,.energy=4,.head=bar,.origin_cell=origin};
 /* Stand at the valid seam without crossing. Both pieces live beyond the
    current 256px storage cell and must still animate every simulation tick. */
 for(int tick=1;tick<=12;tick++){
  step(0);assert(g.cx==cx && g.cy==cy);
  assert(g.enemies[bar].angle==tick*2 && g.enemies[child].age==tick);
  inspect_preview(cx+1,cy);
  assert(view.enemies[bar].angle==g.enemies[bar].angle);
  assert(view.enemies[child].x==g.enemies[child].x-ROOM_W);
 }
 /* Refreshing a cached visual scene copies newly animated actors without
    advancing RNG, timers or local geometry in the actual game. */
 original=g;view.enemies[child].age=0;game_scene_actors(&g,&view);
 assert(view.enemies[child].age==12 && !memcmp(&g,&original,sizeof g));
 /* Clearing a remote chain belongs to the source cell of the bar, even if
    Link and the current geometry still belong to its left neighbor. */
 assert(enemy_weapon_hit(&g,&g.enemies[child],WC_ICE,g.p.x,g.p.y));
 assert(g.guru_cleared[origin-1] && !g.guru_cleared[cy*DUN_GRID+cx]);
 assert(!g.enemies[child].alive && g.enemies[bar].alive);
}

static void remote_pot_and_live_fuse(void)
{
 enter_large_room(5);
 const int cx=g.cx,cy=g.cy;
 int px=-1,py=-1;bool lower=false;
 for(int y=32;y<224 && px<0;y+=16)for(int x=32;x<224;x+=16){
  lower=game_floor_at(&g,x,y);
  if(!game_wall_floor(&g,x,y,lower) && g.tiles[y/TILE][x/TILE]==0){px=x;py=y;break;}
 }
 assert(px>=0);const int tx=px/TILE,ty=py/TILE;
 g.tiles[ty][tx]=5;
 g.arrows[0]=(Arrow){.x=px-1,.y=py,.vx=1,.alive=true,.life=50,.lower=lower};
 g.bombs[0]=(Bomb){.x=px+32,.y=py,.alive=true,.fuse=80,.lower=lower};
 step(IN_RIGHT);assert(g.cx==cx+1 && g.cy==cy);
 assert(g.arrows[0].alive && g.bombs[0].alive && g.bombs[0].fuse==80);
 step(0);
 assert(g.bombs[0].alive && g.bombs[0].fuse==79);
 inspect_preview(cx,cy);assert(view.tiles[ty][tx]==0);
 /* Return across the same physical seam: the broken pot is not restored by
    changing the local geometry view. */
 step(IN_LEFT);assert(g.cx==cx && g.cy==cy);
 assert(g.tiles[ty][tx]==0 && g.bombs[0].alive && g.bombs[0].fuse==79);
}

static void remote_progression_key(void)
{
 enter_large_room(1);
 const int cx=g.cx,cy=g.cy,owner=cy*DUN_GRID+cx,neighbor=owner+1;
 const bool lower=g.p.lower_floor;
 const float seam_y=g.p.y;
 /* Reserve a room key in the owner cell. The real room and its walkable
    seam remain unchanged; only the enemy's progression payload is staged. */
 g.key_x=g.key_safe_x=8;g.key_y=g.key_safe_y=8;g.key_lower=lower;
 g.looted[owner]&=~(LOOTED_KEY_RELEASED|LOOTED_OBJECTIVE_KEY);
 g.looted[neighbor]&=~(LOOTED_KEY_RELEASED|LOOTED_OBJECTIVE_KEY);
 step(IN_RIGHT);assert(g.cx==cx+1 && g.cy==cy);
 game_drop_item_floor(&g,136-ROOM_W,136,HELD_OBJECTIVE_KEY,16,lower);
 Pickup *key=&g.pickups[MAX_PICKUPS-1];
 assert(key->alive && key->kind==PICK_OBJECTIVE_KEY && key->x<0);
 assert((g.looted[owner]&LOOTED_KEY_RELEASED) && !(g.looted[neighbor]&LOOTED_KEY_RELEASED));
 /* A key left 2px across a seam is within Link's real 12px collection
    radius. Ownership still belongs to the source cell of the pickup. */
 key->x=-2;key->y=seam_y;g.p.x=8;g.p.y=seam_y;g.p.lower_floor=lower;
 assert(game_player_free(&g,g.p.x,g.p.y));
 const int keys=g.p.keys;step(0);
 assert(!key->alive && g.p.keys==keys+1);
 assert((g.looted[owner]&LOOTED_OBJECTIVE_KEY) && !(g.looted[owner]&LOOTED_KEY_RELEASED));
 assert(!(g.looted[neighbor]&(LOOTED_KEY_RELEASED|LOOTED_OBJECTIVE_KEY)));
}

static void remote_torch_switch(void)
{
 enter_large_room(1);
 const int cx=g.cx,cy=g.cy,owner=cy*DUN_GRID+cx;
 g.tiles[4][4]=6;g.torch[4][4]=1;g.nswitch_torches=1;
 g.switch_torches[0]=4*COLS+4;g.switch_door=true;g.looted[owner]&=~2;
 step(IN_RIGHT);assert(g.cx==cx+1 && g.cy==cy);
 for(int i=0;i<TORCH_RAMP;i++)step(0);
 assert(g.cx==cx+1 && g.cy==cy && (g.looted[owner]&2));
 inspect_preview(cx,cy);assert(view.torch[4][4]==TORCH_LIT);
}

static void projectiles_cross_without_link(void)
{
 enter_large_room(1);
 const int cx=g.cx,cy=g.cy;const bool lower=g.p.lower_floor;
 g.arrows[0]=(Arrow){.x=249,.y=g.p.y,.vx=BEAM_SPEED,.alive=true,.life=50,.lower=lower};
 g.beam=(Beam){.x=249,.y=g.p.y,.vx=BEAM_SPEED,.dir=DIR_RIGHT,.t=BEAM_ARM_TICKS+1,.wall=-1,.alive=true,.lower=lower};
 g.hook=(Hook){.x=249,.y=g.p.y,.dir=DIR_RIGHT,.mode=HOOK_OUT,.lower=lower};
 for(int n=0;n<3;n++)step(0);
 assert(g.cx==cx && g.cy==cy && g.p.x==255);
 assert(g.arrows[0].alive && g.arrows[0].x==249+3*BEAM_SPEED);
 assert(g.beam.alive && g.beam.wall==-1 && g.beam.x==249+3*BEAM_SPEED);
 assert(g.hook.mode==HOOK_OUT && g.hook.x==264);
 inspect_preview(cx+1,cy);
 assert(view.hook.mode==HOOK_OUT && view.hook.x==8);
}

static void hook_pull_crosses_storage_cell(void)
{
 enter_large_room(1);
 const int cx=g.cx,cy=g.cy;const bool lower=g.p.lower_floor;
 g.hook=(Hook){.x=300,.y=g.p.y,.dir=DIR_RIGHT,.len=51,.mode=HOOK_PULL,.lower=lower};
 g.bombs[0]=(Bomb){.x=220,.y=g.p.y,.alive=true,.fuse=80,.lower=lower};
 for(int n=0;n<3;n++)step(0);
 assert(g.cx==cx+1 && g.cy==cy && !g.trans.active);
 assert(g.p.x<ROOM_W && g.p.x>=0);
 assert(g.bombs[0].alive && g.bombs[0].fuse==77 && g.bombs[0].x==220-ROOM_W);
 assert(g.hook.mode==HOOK_PULL && g.hook.x==44);
}

static void cached_reveal_and_powder(void)
{
 enter_large_room(1);
 const int cx=g.cx,cy=g.cy;
 g.chest=(ChestReveal){.item={40,0,20},.x=249,.y=g.p.y,.tick=3,.bought=true};
 g.powder_tick=5;g.powder_dir=DIR_RIGHT;g.powder_x=249;g.powder_y=g.p.y;g.powder_lower=true;
 original=g;assert(game_view_cell(&g,cx+1,cy,&view));
 assert(!memcmp(&g,&original,sizeof g));
 assert(view.chest.tick==3 && view.chest.x==-7 && view.chest.y==g.chest.y);
 assert(view.powder_tick==5 && view.powder_x==-7 && view.powder_y==g.powder_y);
 /* The renderer refreshes actors in a cached scene every frame, without
    reconstructing its unchanged geometry. Advancing visual state must reach
    that neighboring fragment at its translated world position too. */
 g.chest.tick=7;g.chest.x=251;g.powder_tick=9;g.powder_x=253;g.powder_dir=DIR_DOWN;
 int slot=-1;
 for(int i=0;i<g.room_runtime.count;i++)
  if(g.room_runtime.cells[i].cx==cx+1 && g.room_runtime.cells[i].cy==cy)slot=i;
 assert(slot>=0);
 g.room_runtime.cells[slot].flick[1].v=.135f;
 view.flick[1].v=-.125f;
 original=g;game_scene_actors(&g,&view);assert(!memcmp(&g,&original,sizeof g));
 assert(view.chest.tick==7 && view.chest.x==-5 && view.chest.y==g.chest.y);
 assert(view.powder_tick==9 && view.powder_x==-3 && view.powder_y==g.powder_y);
 assert(view.powder_dir==DIR_DOWN && view.powder_lower);
 assert(view.flick[1].v==.135f);
 assert(!memcmp(view.flick,g.room_runtime.cells[slot].flick,sizeof view.flick));
 previews+=2;
}

static void capture_geometry(RoomGeometry *out)
{
#define TEST_COPY(type,name,array) memcpy(&out->name,&g.name,sizeof g.name);
 ROOM_LOCAL_FIELDS(TEST_COPY)
#undef TEST_COPY
 out->blue=g.crystal_blue;out->cx=g.cx;out->cy=g.cy;
}

static void crossing_stair(int vertical)
{
 /* A 32px source stair straddles the storage seam. The destination view
    initially has no staircase object: the already active flight must still
    reach its world-space landing, exactly once. */
 static unsigned generation=0xf17a0000u;
 game_init(&g);g.level=1;g.seed=41;g.outside=g.tent=false;g.cx=g.cy=2;quiet();
 memset(g.dun.map,-1,sizeof g.dun.map);memset(g.edges,0,sizeof g.edges);
 g.dun.nrooms=1;g.dun.map[2][2]=g.dun.map[2+vertical][3-vertical]=0;
 g.dun.rooms[0]=(DunRoom){.gx=2,.gy=2,.gw=2-vertical,.gh=1+vertical,.kind=ROOM_NORMAL};
 memset(g.tiles,0,sizeof g.tiles);g.relief=(RoomRelief){.split_floor=true,.nstairs=1};
 const RtRect stair=vertical?(RtRect){112,240,32,32,RT_STAIR_LOW_TOP}:
                                    (RtRect){240,112,32,32,RT_STAIR_LOW_LEFT};
 g.relief.stairs[0]=stair;
 for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)
  if((vertical?y:x)<15)g.relief.lower[y][x]=15;
 g.room_runtime=(RoomRuntime){.ready=true,.level=1,.room=0,.count=2,.seed=41,.generation=++generation};
 capture_geometry(&g.room_runtime.cells[0]);
 g.cx+=!vertical;g.cy+=vertical;g.relief=(RoomRelief){.split_floor=true};
 capture_geometry(&g.room_runtime.cells[1]);
 g.cx=g.cy=2;
 g.relief=g.room_runtime.cells[0].relief;
 g.p.x=vertical?128:240;g.p.y=vertical?236:124;g.p.lower_floor=true;
 const unsigned forward=vertical?IN_DOWN:IN_RIGHT,backward=vertical?IN_UP:IN_LEFT;
 step(forward);assert(g.stair_dir && !g.p.lower_floor);
 const int goal=2*ROOM_W+272;
 for(int n=0;n<100 && g.stair_dir;n++){
  const float before=vertical?g.cy*ROOM_H+g.p.y+LINK_ORIGIN_Y:g.cx*ROOM_W+g.p.x;
  step(forward);
  const float after=vertical?g.cy*ROOM_H+g.p.y+LINK_ORIGIN_Y:g.cx*ROOM_W+g.p.x;
  assert(after>=before && after-before<=.501f);
 }
 assert(!g.stair_dir && !g.p.lower_floor);
 assert(g.cx==3-vertical && g.cy==2+vertical);
 assert((vertical?g.cy*ROOM_H+g.p.y+LINK_ORIGIN_Y:g.cx*ROOM_W+g.p.x)==goal);
 assert((vertical?g.stair_start_y+LINK_ORIGIN_Y:g.stair_start_x)==-16);
 assert(g.stair_end==16 && g.room_runtime.count==2);
 /* Register the same source flight in this receiving view for a genuine
    reverse entry; each cell describes one fragment of that single stair. */
 g.relief.nstairs=1;g.relief.stairs[0]=stair;
 if(vertical)g.relief.stairs[0].y-=ROOM_H;else g.relief.stairs[0].x-=ROOM_W;
 if(vertical)g.p.y-=.5f;else g.p.x-=.5f;
 step(backward);assert(g.stair_dir && !g.p.lower_floor);
 int floor_changes=0;bool lower=g.p.lower_floor;
 for(int n=0;n<100 && g.stair_dir;n++){
  const float before=vertical?g.cy*ROOM_H+g.p.y+LINK_ORIGIN_Y:g.cx*ROOM_W+g.p.x;
  step(backward);
  const float after=vertical?g.cy*ROOM_H+g.p.y+LINK_ORIGIN_Y:g.cx*ROOM_W+g.p.x;
  assert(after<=before && before-after<=.501f);
  if(lower!=g.p.lower_floor){floor_changes++;lower=g.p.lower_floor;}
 }
 assert(!g.stair_dir && g.p.lower_floor && floor_changes==1);
 assert(g.cx==2 && g.cy==2 && g.stair_end==239);
 assert((vertical?g.p.y+LINK_ORIGIN_Y:g.p.x)==239);
 assert(g.room_runtime.count==2 && !g.trans.active);
}

int main(int argc,char **argv)
{
 assert(argc==3 && dungeon_load(argv[1]) && roomtpl_load(argv[2]));
 population_round_trip(1);population_round_trip(5);
 animated_neighbor();remote_pot_and_live_fuse();remote_progression_key();remote_torch_switch();
 projectiles_cross_without_link();hook_pull_crosses_storage_cell();cached_reveal_and_powder();
 crossing_stair(0);crossing_stair(1);
 printf("Room runtime: %d seamless crossings, %d pure previews, four stair flights, remote animation, Pikit recovery, progression keys, torches, projectiles and hook pull OK (Game %zu bytes)\n",crossings,previews,sizeof(Game));
 return 0;
}
