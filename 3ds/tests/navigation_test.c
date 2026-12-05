#include "game_int.h"
#include "roomtpl.h"
#include "masks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Game g, base, scene;
static int failures, cells, stairs, doors, skipped;
static unsigned orientations;
#define CHECK(c) do { if(!(c)) { if(failures<24)printf("line %d: %s (level%d seed%u cell%d,%d)\n",__LINE__,#c,g.level,g.seed,g.cx,g.cy); failures++; } } while(0)

static void tick(unsigned down) { const Input in={down,0}; game_step(&g,&in); }
static bool free_at(float x,float feet,bool lower)
{
	return game_floor_supports(&g,x,feet,lower) && box_clear_floor(&g,x,feet,&MASK_LINK_WALL,0,lower) &&
	    game_ground_at(&g,x,feet-LINK_ORIGIN_Y,lower);
}

static void calm(void)
{
	for(unsigned i=0;i<sizeof g.enemies/sizeof *g.enemies;i++)g.enemies[i].alive=false;
	memset(g.pickups,0,sizeof g.pickups);memset(g.shots,0,sizeof g.shots);
	g.boss=(Boss){0};g.intro=g.fade=g.auto_t=g.fall_timer=g.stair_dir=0;
	g.trans.active=g.dlg.active=false;g.p.state=PS_FREE;g.p.carry=false;
	g.p.bounce=g.p.shock=g.p.swing=0;g.p.hurt=9999;g.p.hp=g.p.maxhp=40;
	game_sword_cancel(&g.p);g.hook.mode=HOOK_IDLE;
}

static void island_regression(void)
{
	game_init(&g);g.level=1;g.cx=g.cy=3;g.dun.nrooms=1;
	g.outside=g.tent=false;g.relief=(RoomRelief){0};memset(g.edges,0,sizeof g.edges);
	for(int s=0;s<4;s++)g.secret_edge[s]=-1;
	memset(g.dun.map,-1,sizeof g.dun.map);g.dun.map[3][3]=0;
	g.dun.rooms[0]=(DunRoom){.gx=3,.gy=3,.gw=1,.gh=1};
	for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)g.tiles[y][x]=(x==0 || y==0 || x==COLS-1 || y==ROWS-1)?1:TILE_HOLE;
	for(int y=2;y<=8;y++)for(int x=3;x<=12;x++)g.tiles[y][x]=TILE_CARPET;
	for(int y=11;y<=12;y++)for(int x=7;x<=9;x++)g.tiles[y][x]=0;
	for(int x=7;x<=8;x++)g.tiles[1][x]=0;
	g.edges[SIDE_TOP]=(DunSide){.kind=DUN_DOORS,.n=1,.pos={128},.status={DOOR_LOCKED},.tile={8}};
	g.edges[SIDE_BOTTOM]=(DunSide){.kind=DUN_DOORS,.n=1,.pos={128}};
	g.key_x=g.key_y=g.key_pot_x=g.key_pot_y=g.switch_x=g.switch_y=-1;
	g.p.keys=2;
	CHECK(!game_routes_valid(&g));CHECK(game_repair_routes(&g));CHECK(game_routes_valid(&g));
	CHECK(game_finalize_routes(&g));
	CHECK(g.edges[SIDE_TOP].tile[0]==8 && g.p.keys==2);
	int holes=0;for(int y=1;y<ROWS-1;y++)for(int x=1;x<COLS-1;x++)holes+=g.tiles[y][x]==TILE_HOLE;
	CHECK(holes>24); /* A path is repaired, rather than deleting every pit. */
	calm();g.p.x=128;g.p.y=196;
	for(int t=0;t<60;t++) { tick(IN_UP); CHECK(!g.fall_timer); }
	CHECK(g.p.y<130);
	/* A lower-floor strip must remain a boundary for Link upstairs. */
	memset(g.tiles,0,sizeof g.tiles);g.relief=(RoomRelief){.split_floor=true};
	memset(g.edges,0,sizeof g.edges);
	g.edges[SIDE_LEFT]=(DunSide){.kind=DUN_DOORS,.n=1,.pos={120}};
	g.edges[SIDE_RIGHT]=(DunSide){.kind=DUN_DOORS,.n=1,.pos={120}};
	for(int y=0;y<ROWS;y++)g.relief.lower[y][COLS/2]=15;
	CHECK(!game_repair_routes(&g));CHECK(g.relief.lower[ROWS/2][COLS/2]==15);
	CHECK(!game_finalize_routes(&g));CHECK(g.relief.lower[ROWS/2][COLS/2]==15 && g.p.keys==2);
	/* An invisible lower wall and an upper railing have independent masks. */
	g.relief=(RoomRelief){.has_solids=true,.has_rails=true};
	g.relief.solid[1][10][10]=1;
	CHECK(game_wall_floor(&g,84,84,true) && !game_wall_floor(&g,84,84,false));
	g.tiles[7][7]=TILE_RAIL;g.relief.rails[7][7]=255;g.relief.rail_floor[0][7][7]=15;
	CHECK(game_wall_floor(&g,120,120,false) && !game_wall_floor(&g,120,120,true));
}

static void replay_stairs(void)
{
	static const unsigned key[]={IN_UP,IN_RIGHT,IN_DOWN,IN_LEFT};
	for(int i=0;i<scene.relief.nstairs;i++)for(int reverse=0;reverse<2;reverse++){
		g=scene;const RtRect q=g.relief.stairs[i];const int side=q.kind-RT_STAIR_LOW_TOP;
		const bool vertical=side%2==0,low_start=side==0 || side==3;
		const int start=vertical?q.y:q.x,end=start+(vertical?q.h:q.w);
		const float along=reverse?end+2:start-2;
		const bool origin=reverse?!low_start:low_start;
		g.p.x=vertical?q.x+16:along;g.p.y=(vertical?along:q.y+16)-LINK_ORIGIN_Y;g.p.lower_floor=origin;
		const int dir=vertical?(reverse?0:2):(reverse?3:1);
		stairs++;orientations|=1u<<side;
		CHECK(free_at(g.p.x,g.p.y+LINK_ORIGIN_Y,origin));
		for(int t=0;t<8 && !g.stair_dir;t++)tick(key[dir]);
		CHECK(g.stair_dir && !g.p.lower_floor);
		for(int t=0;t<100 && g.stair_dir;t++)tick(0);
		CHECK(!g.stair_dir && g.p.lower_floor!=origin && !g.fall_timer);
	}
}

static void replay_doors(void)
{
	static const unsigned key[]={IN_UP,IN_RIGHT,IN_DOWN,IN_LEFT};
	for(int side=0;side<4;side++)for(int slot=0;slot<scene.edges[side].n;slot++){
		const DunSide *e=&scene.edges[side];int nx,ny;
		if(dungeon_cross_floor(&scene.dun,scene.cx,scene.cy,side,e->pos[slot],e->lower[slot],&nx,&ny)!=DUN_MOVE)continue;
		for(int offset=-2;offset<=2;offset++){
			g=scene;const float across=e->pos[slot]+offset*7.75f;const bool lower=e->lower[slot];
			/* Test the passage after its story gate has been solved. The
			   dedicated final-gate tests cover its pendant requirement. */
			bool completion_changed=false;
			if(g.level==DUN_LEVELS && !(g.looted[g.cy*DUN_GRID+g.cx]&LOOTED_FINAL_GATE)){
				g.looted[g.cy*DUN_GRID+g.cx]|=LOOTED_FINAL_GATE;completion_changed=true;
			}
			/* Exercise ordinary key locks with their real interaction. Switch
			   and boss gates are opened through their persistent completion
			   state, rather than overwriting every runtime door panel. */
			g.p.keys=MAX_KEYS;
			const int room=g.dun.map[g.cy][g.cx];
			const DunRoom *r=&g.dun.rooms[room];
			if(r->special==3 && !(g.looted[r->gy*DUN_GRID+r->gx]&2)){
				g.looted[r->gy*DUN_GRID+r->gx]|=2;completion_changed=true;
			}
			if(room==g.dun.boss_room && !g.boss_dead){g.boss_dead=true;completion_changed=true;}
			if(completion_changed){game_rebuild(&g);calm();g.p.keys=MAX_KEYS;}
			bool found=false;
			for(int depth=64;depth>=28;depth-=4){
				g.p.x=side==SIDE_LEFT?depth:side==SIDE_RIGHT?ROOM_W-depth:across;
				g.p.y=(side==SIDE_TOP?depth:side==SIDE_BOTTOM?ROOM_H-depth:across+6)-LINK_ORIGIN_Y;
				g.p.lower_floor=lower;
				if(free_at(g.p.x,g.p.y+LINK_ORIGIN_Y,lower)){found=true;break;}
			}
			if(!found){
				/* An offset may lie behind the wall beside a narrow doorway.
				   The doorway itself still requires a usable approach. */
				skipped++;
				for(int depth=20;depth<=128;depth+=4){
					g.p.x=side==SIDE_LEFT?depth:side==SIDE_RIGHT?ROOM_W-depth:e->pos[slot];
					g.p.y=(side==SIDE_TOP?depth:side==SIDE_BOTTOM?ROOM_H-depth:e->pos[slot]+6)-LINK_ORIGIN_Y;
					if(free_at(g.p.x,g.p.y+LINK_ORIGIN_Y,lower)){found=true;break;}
				}
			}
			CHECK(found);if(!found)continue;doors++;
			for(int t=0;t<140 && !g.trans.active;t++)tick(key[side]);
			CHECK(g.trans.active && g.cx==nx && g.cy==ny);
			for(int t=0;t<100 && (g.trans.active || g.auto_t);t++)tick(0);
			CHECK(!g.trans.active && !g.auto_t && !g.fall_timer && g.p.lower_floor==lower);
		}
	}
}

int main(int argc,char **argv)
{
	island_regression();
	if(argc<3 || !dungeon_load(argv[1]) || !roomtpl_load(argv[2]))return 2;
	const int seeds=argc>3?atoi(argv[3]):200;
	for(int level=1;level<=DUN_LEVELS;level++){
		if(level==6 || level==10)continue;
		for(int seed=1;seed<=seeds;seed++){
			game_init(&g);if(!game_start_level(&g,level,seed))return 3;base=g;
			for(int y=0;y<DUN_GRID;y++)for(int x=0;x<DUN_GRID;x++){
				if(base.dun.map[y][x]<0)continue;
				g=base;g.cx=x;g.cy=y;game_rebuild(&g);cells++;
				CHECK(game_routes_valid(&g));calm();scene=g;
				replay_stairs();if(seed<=2)replay_doors();
			}
		}
	}
	/* Source room models permit the two vertical stair orientations.
	   game_test.c separately covers the four engine orientations. */
	CHECK((orientations&5)==5);CHECK(stairs>0 && doors>0);
	printf("cells=%d stairs=%d doors=%d rerouted_starts=%d failures=%d\n",cells,stairs,doors,skipped,failures);
	return failures?1:0;
}
