/* Exercise real locks and controller paths, including fractional approaches. */
#define main prior_chest_regressions
#include "chest_approach_test.c"
#undef main
#include "door_probe.h"

static const int sx[]={0,1,0,-1},sy[]={-1,0,1,0};
static const unsigned input[]={IN_UP,IN_RIGHT,IN_DOWN,IN_LEFT};
static const int facing[]={DIR_UP,DIR_RIGHT,DIR_DOWN,DIR_LEFT};
static int checks;
static unsigned extra_input;
static void door_setup(int side,int lower,int status)
{
 setup(0,0);g.level=2;g.cx=g.cy=2;g.seed=41;
 memset(g.dun.map,-1,sizeof g.dun.map);memset(g.edges,0,sizeof g.edges);
 memset(g.room_models,0,sizeof g.room_models);memset(g.enemies,0,sizeof g.enemies);
 g.dun.nrooms=2;g.dun.entrance=g.dun.boss_room=g.dun.exit_room=-1;
 g.dun.map[2][2]=0;g.dun.map[2+sy[side]][2+sx[side]]=1;
 g.dun.rooms[0]=(DunRoom){.gx=2,.gy=2,.gw=1,.gh=1,.warp=-1,.ndoors=1};
 g.dun.rooms[1]=(DunRoom){.gx=2+sx[side],.gy=2+sy[side],.gw=1,.gh=1,.warp=-1,.ndoors=1};
 for(int i=0;i<2;i++){
  const int d=i?(side+2)%4:side;
  g.dun.rooms[i].doors[0]=(DunDoor){.side=d,.status=status,.lower=lower,.link=1-i,
    .x=d==SIDE_LEFT?16:d==SIDE_RIGHT?240:128,.y=d==SIDE_TOP?16:d==SIDE_BOTTOM?240:128};
 }
 for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)g.tiles[y][x]=!x || !y || x==COLS-1 || y==ROWS-1;
 g.edges[side]=(DunSide){.kind=DUN_DOORS,.n=1,.pos={128},.lower={lower},.status={status},.tile={status==DOOR_LOCKED?8:status==DOOR_SWITCH?9:0}};
 g.switch_door=false;g.switch_x=g.switch_y=g.switch_chest_x=g.switch_chest_y=-1;
 g.p.lower_floor=lower;g.p.dir=facing[side];g.p.keys=1;g.p.hurt=99999;
}
static void put_approach(int side,float offset)
{
 g.p.x=side==SIDE_LEFT?64:side==SIDE_RIGHT?ROOM_W-64:128+offset;
 g.p.y=side==SIDE_TOP?64:side==SIDE_BOTTOM?ROOM_H-64:130+offset;
 assert(game_player_free(&g,g.p.x,g.p.y));
}
static void reach(int side)
{
 for(int n=0;n<240 && !g.trans.active;n++){
  const float x=g.p.x,y=g.p.y;step(input[side]|extra_input,0);
  if(!g.trans.active){
   if(fabsf(g.p.x-x)>1.501f || fabsf(g.p.y-y)>1.501f)fprintf(stderr,"door movement side%d extra%u frame%d from%.2f %.2f to%.2f %.2f keys%d\n",side,extra_input,n,x,y,g.p.x,g.p.y,g.p.keys);
   assert(fabsf(g.p.x-x)<=1.501f && fabsf(g.p.y-y)<=1.501f);
   assert(game_player_free(&g,g.p.x,g.p.y));
  }
 }
 if(!g.trans.active)fprintf(stderr,"door failed side%d floor%d position%.2f %.2f keys%d\n",side,g.p.lower_floor,g.p.x,g.p.y,g.p.keys);
 assert(g.trans.active && g.cx==2+sx[side] && g.cy==2+sy[side]);checks++;
}
int main(void)
{
 for(int side=0;side<4;side++)for(int lower=0;lower<2;lower++)
  for(int locked=0;locked<2;locked++)for(int quarter=-80;quarter<=80;quarter++){
   door_setup(side,lower,locked?DOOR_LOCKED:DOOR_OPEN);put_approach(side,quarter*.25f);reach(side);
   assert(g.p.keys==(locked?0:1));
  }
 const float offsets[]={-18.75f,-.25f,0,.25f,18.75f};
 for(int side=0;side<4;side++)for(int floor=0;floor<2;floor++)
  for(int locked=0;locked<2;locked++)for(int diagonal=0;diagonal<2;diagonal++)
   for(unsigned at=0;at<sizeof offsets/sizeof *offsets;at++){
    extra_input=(side==SIDE_TOP || side==SIDE_BOTTOM)?(diagonal?IN_LEFT:IN_RIGHT):(diagonal?IN_UP:IN_DOWN);
    door_setup(side,floor,locked?DOOR_LOCKED:DOOR_OPEN);put_approach(side,offsets[at]);reach(side);
    assert(g.p.keys==(locked?0:1));
   }
 extra_input=0;
 // No key and wrong-floor approaches must still respect the live lock.
 for(int side=0;side<4;side++)for(int floor=0;floor<2;floor++){
  door_setup(side,floor,DOOR_LOCKED);put_approach(side,0);g.p.keys=0;
  for(int n=0;n<100;n++)step(input[side],0);
  assert(!g.trans.active && g.cx==2 && g.cy==2 && g.edges[side].tile[0]==8);
  assert(game_door_probe(&g,NULL)==DOOR_PROBE_LOCKED);
  door_setup(side,floor,DOOR_LOCKED);put_approach(side,0);g.p.lower_floor=!floor;
  for(int n=0;n<100;n++)step(input[side],0);
  assert(!g.trans.active && g.cx==2 && g.cy==2 && g.p.keys==1);
  assert(game_door_probe(&g,NULL)==DOOR_PROBE_OTHER_FLOOR);
 }
 // A genuine plate action opens a switch gate; merely pressing against it
 // does not bypass the mechanism or spend a key.
 door_setup(SIDE_TOP,0,DOOR_SWITCH);put_approach(SIDE_TOP,9.25f);
 for(int n=0;n<100;n++)step(IN_UP,0);
 assert(!g.trans.active && g.edges[SIDE_TOP].tile[0]==9 && g.p.keys==1);
 static Game before;before=g;int side=-1;
 assert(game_door_probe(&g,&side)==DOOR_PROBE_SEALED && side==SIDE_TOP);
 assert(!memcmp(&g,&before,sizeof g));
 g.switch_door=true;g.switch_x=g.switch_y=8;g.tiles[8][8]=TILE_SWITCH;
 g.p.x=g.p.y=136;step(0,0);assert(g.edges[SIDE_TOP].tile[0]==0);
 put_approach(SIDE_TOP,9.25f);reach(SIDE_TOP);assert(g.p.keys==1);
 // The centering walk consumes input, not simulation: live bomb timers
 // continue while Link is guided sideways across a doorway approach.
 door_setup(SIDE_TOP,0,DOOR_OPEN);put_approach(SIDE_TOP,20);
 g.bombs[0]=(Bomb){.x=64,.y=180,.fuse=80,.alive=true};
 step(IN_UP,0);assert(g.p.x<148 && g.p.y<64 && g.bombs[0].fuse<80);
 // Repeated half-pixel conveyor drift cannot consume every frame in
 // lateral centering and leave Link permanently outside the threshold.
 door_setup(SIDE_RIGHT,0,DOOR_OPEN);put_approach(SIDE_RIGHT,10.25f);
 for(int y=1;y<ROWS-1;y++)for(int x=1;x<COLS-1;x++)g.tiles[y][x]=TILE_MOVE_DOWN;
 reach(SIDE_RIGHT);
 // A jamb/prop detour is walked gradually, including a short step away
 // from the door. It must not teleport or oscillate at the assist boundary.
 door_setup(SIDE_TOP,0,DOOR_OPEN);g.p.x=152;g.p.y=70;g.tiles[3][8]=5;
 assert(game_player_free(&g,g.p.x,g.p.y));reach(SIDE_TOP);
 printf("Controller door approach: %d fractional/locked/floor passages, closed gates and live simulation OK\n",checks);
 return 0;
}
