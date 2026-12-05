#include "game_int.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static Game g;
static void setup(int tile,int fixed)
{
 game_init(&g);
 g.level=1;g.outside=g.tent=false;g.cx=g.cy=3;g.intro=g.fade=g.auto_t=g.fall_timer=g.stair_dir=0;
 g.trans.active=g.dlg.active=g.boss.alive=false;g.chest=(ChestReveal){0};g.relief=(RoomRelief){0};
 memset(g.tiles,0,sizeof g.tiles);memset(g.edges,0,sizeof g.edges);
 memset(g.enemies,0,sizeof g.enemies);memset(g.shots,0,sizeof g.shots);
 memset(g.dun.map,-1,sizeof g.dun.map);g.dun.map[3][3]=0;g.dun.nrooms=1;
 g.dun.rooms[0]=(DunRoom){.gx=3,.gy=3,.gw=1,.gh=1,.kind=ROOM_NORMAL};
 for(int side=0;side<4;side++)g.secret_edge[side]=-1;
 g.nshops=g.nfixed_chests=0;g.key_x=g.key_y=g.key_pot_x=g.key_pot_y=-1;
 g.p.x=120;g.p.y=122;g.p.dir=DIR_UP;g.p.state=PS_FREE;g.p.carry=false;g.p.lower_floor=false;
 g.p.swing=g.p.bounce=g.p.shock=g.p.hurt=0;game_sword_cancel(&g.p);g.hook.mode=HOOK_IDLE;
 g.p.hp=g.p.maxhp=START_HP;g.kinstone_x=g.kinstone_y=-1;g.kinstone_active=-1;g.nkinstone_sites=0;
 g.kinstone_lower=g.key_lower=false;
 if(fixed){g.nfixed_chests=1;g.fixed_chests[0]=(FixedChest){{112,96,16,16,fixed},false};}
 else g.tiles[6][7]=tile;
 if(tile==TILE_ALTAR_CHEST){g.relief.altar=(RtRect){96,64,64,64,0};g.relief.altar_row_x=7;g.relief.altar_row_y=6;g.relief.altar_row_count=1;g.relief.altar_row[0]='t';}
}
static void step(unsigned down,unsigned pressed){Input in={down,pressed};game_step(&g,&in);}
static void shop_setup(void)
{
 setup(0,0);g.nshops=1;g.shops[0]=(ShopSite){{0,62,0,0,RT_SHOP_GENERAL},0,1,false};
 const int cell=g.cy*DUN_GRID+g.cx;
 g.stock[cell][0]=(ShopOffer){{45,0,1},50,100};g.p.x=64;g.p.y=118;g.p.rupees=100;
}
int main(void)
{
 int cases=0,merchant_cases=0;
#ifndef DOI_MERCHANT_APPROACH_ONLY
 const unsigned held[]={IN_UP,IN_DOWN,IN_LEFT,IN_RIGHT,IN_UP|IN_LEFT,IN_UP|IN_RIGHT};
 const int tile[]={7,TILE_LARGE_CHEST,TILE_KEY_CHEST,TILE_ALTAR_CHEST,TILE_KINSTONE_CHEST_0,TILE_KINSTONE_CHEST_1};
 for(unsigned t=0;t<sizeof tile/sizeof *tile;t++)for(unsigned d=0;d<sizeof held/sizeof *held;d++)for(int x=0;x<64;x++)for(int y=0;y<4;y++){
  setup(tile[t],0);g.p.x=112+x*.25f;g.p.y=122+y;
  const float px=g.p.x,py=g.p.y;step(held[d]|IN_ACTION,IN_ACTION);
  assert(g.chest.tick==1 && g.p.x==px && g.p.y==py && g.p.dir==DIR_UP);
  assert(g.events&EV_CHEST);cases++;
 }
 for(int kind=RT_CHEST_FIXED_RANDOM;kind<=RT_CHEST_FIXED_LARGE;kind++)for(unsigned d=0;d<sizeof held/sizeof *held;d++)for(int x=0;x<64;x++)for(int y=0;y<4;y++){
  setup(0,kind);g.p.x=112+x*.25f;g.p.y=122+y;
  const float px=g.p.x,py=g.p.y;step(held[d]|IN_ACTION,IN_ACTION);
  assert(g.chest.tick==1 && g.p.x==px && g.p.y==py && g.p.dir==DIR_UP);
  assert(g.fixed_chest_open[g.cy*DUN_GRID+g.cx]&1);cases++;
 }
 // A real approach starts below the chest, before A is pressed. The wall
 // corner helper must guide towards the south face instead of ejecting Link.
 for(unsigned t=0;t<sizeof tile/sizeof *tile;t++)for(int x=0;x<96;x++){
  setup(tile[t],0);g.p.x=108+x*.25f;g.p.y=130;
  /* The interaction-only fixture has narrow altar railings across this
     approach. Use a wide altar with a physically clear southern opening. */
  if(tile[t]==TILE_ALTAR_CHEST)g.relief.altar=(RtRect){64,64,128,64,0};
  for(int n=0;n<16;n++){
   const float before=g.p.x;step(IN_UP,0);
   assert(fabsf(g.p.x-before)<=.751f);
   if(!game_player_free(&g,g.p.x,g.p.y))fprintf(stderr,"approach collision tile%d x%d frame%d at %.2f %.2f\n",tile[t],x,n,g.p.x,g.p.y);
   assert(game_player_free(&g,g.p.x,g.p.y));
  }
  assert(g.p.x>=112 && g.p.x<128 && g.p.dir==DIR_UP);
  step(IN_ACTION,IN_ACTION);assert(g.chest.tick==1);cases++;
 }
 for(int kind=RT_CHEST_FIXED_RANDOM;kind<=RT_CHEST_FIXED_LARGE;kind++)for(int x=0;x<96;x++){
  setup(0,kind);g.p.x=108+x*.25f;g.p.y=130;
  for(int n=0;n<16;n++)step(IN_UP,0);
  assert(g.p.x>=112 && g.p.x<128 && game_player_free(&g,g.p.x,g.p.y));
  step(IN_ACTION,IN_ACTION);assert(g.chest.tick==1);cases++;
 }
 // Clear walking beside a chest is not magnetic. Opened or other-floor
 // chests do not receive assistance intended for a usable south face.
 setup(7,0);g.p.x=103;g.p.y=130;step(IN_UP,0);assert(g.p.x==103 && g.p.y<130);
 setup(7,0);g.p.x=120;g.p.y=80;step(IN_UP,0);assert(g.p.x==120 && g.p.y<80);
 setup(0,RT_CHEST_FIXED_RANDOM);g.p.x=110;g.p.y=130;g.fixed_chests[0].lower=true;
 for(int n=0;n<16;n++)step(IN_UP,0);
 assert(g.p.x<112);step(IN_ACTION,IN_ACTION);assert(!g.chest.tick);
 // An already opened chest must not consume A or freeze deliberate walking.
 setup(TILE_CHEST_OPEN,0);step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick && g.p.x>120);
 setup(0,RT_CHEST_FIXED_RANDOM);g.fixed_chest_open[g.cy*DUN_GRID+g.cx]=1;
 step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick && g.p.x>120);
 // The early check keeps the original range, facing, floor and carrying rules.
 setup(7,0);g.p.y=140;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick && g.p.x>120);
 setup(7,0);g.p.dir=DIR_RIGHT;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick && g.p.x>120);
 setup(0,RT_CHEST_FIXED_RANDOM);g.fixed_chests[0].lower=true;
 step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick && g.p.x>120);
 setup(TILE_KEY_CHEST,0);g.key_lower=true;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick);
 setup(7,0);g.p.carry=true;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.chest.tick && !g.p.carry);
 setup(7,0);step(IN_RIGHT|IN_ACTION,0);assert(!g.chest.tick && g.p.x>120);
 setup(7,0);step(IN_RIGHT|IN_ACTION|IN_SWORD,IN_ACTION|IN_SWORD);assert(!g.chest.tick && g.p.swing);
 // A pressed just before reaching range can still open at the end of that step.
 setup(7,0);g.p.y=127;step(IN_UP|IN_ACTION,IN_ACTION);assert(g.chest.tick==1 && g.p.y==125);
#endif
 // Merchant chests are ShopOffer class 45, not chest tiles or FixedChest.
 // Confirm their offer before a held direction moves/turns Link away.
 const unsigned offer_held[]={IN_RIGHT,IN_UP|IN_RIGHT,IN_UP|IN_LEFT,IN_LEFT,IN_UP,IN_DOWN};
 for(unsigned d=0;d<sizeof offer_held/sizeof *offer_held;d++)for(int x=0;x<96;x++){
  shop_setup();const int cell=g.cy*DUN_GRID+g.cx;g.p.x=52+x*.25f;
  const float px=g.p.x,py=g.p.y;step(offer_held[d]|IN_ACTION,IN_ACTION);
  assert(g.shop_pending==1 && !g.chest.tick && g.p.rupees==100 && !g.sold[cell]);
  assert(g.p.x==px && g.p.y==py && g.p.dir==DIR_UP);
  game_shop_answer(&g,false);assert(!g.chest.tick && g.p.rupees==100 && !g.sold[cell]);merchant_cases++;
 }
 // An ordinary offer, an unavailable chest or a chest on the other floor
 // must not pre-empt intentional walking or other activities.
 shop_setup();int cell=g.cy*DUN_GRID+g.cx;g.stock[cell][0].item=(Reward){40,0,25};
 step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.shop_pending && !g.chest.tick && g.p.x>64);
 shop_setup();g.sold[cell]=1;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.shop_pending && !g.chest.tick && g.p.x>64);
 shop_setup();g.shops[0].lower=true;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.shop_pending && !g.chest.tick && g.p.x>64);
 shop_setup();g.p.rupees=25;step(IN_RIGHT|IN_ACTION,IN_ACTION);assert(!g.shop_pending && !g.chest.tick && g.p.rupees==25 && g.got==GOT_POOR);
 // Payment, cancellation and repeated purchases use the original shop path.
 shop_setup();
 step(IN_UP|IN_ACTION,IN_ACTION);assert(g.shop_pending==1 && !g.chest.tick && g.p.rupees==100 && !g.sold[cell]);
 game_shop_answer(&g,false);assert(!g.chest.tick && g.p.rupees==100 && !g.sold[cell]);
 step(IN_UP|IN_ACTION,IN_ACTION);assert(g.shop_pending==1 && !g.chest.tick);
 game_shop_answer(&g,true);assert(g.chest.tick==1 && g.chest.bought && g.p.rupees==50 && (g.sold[cell]&1));
 for(int i=0;i<CHEST_CURSE_TICKS && g.chest.tick;i++)step(0,0);
 assert(!g.chest.tick);const int after_reward=g.p.rupees;g.shop_pending=1;game_shop_answer(&g,true);
 assert(!g.chest.tick && g.p.rupees==after_reward && (g.sold[cell]&1));
 printf("Chest approach: %d dungeon cases, %d merchant offset/direction cases plus negative, arrival and payment checks passed\n",cases,merchant_cases);
 return 0;
}
