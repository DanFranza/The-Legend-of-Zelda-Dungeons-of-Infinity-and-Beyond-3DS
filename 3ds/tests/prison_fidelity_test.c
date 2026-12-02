#include "game_int.h"
#include "save.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(int argc, char **argv)
{
	CHECK(argc == 3 && dungeon_load(argv[1]) && roomtpl_load(argv[2]));
	static Game g, restored;
	int special_models=0, jails=0, visits=0;
	for (unsigned seed=1;seed<=200;seed++) {
		game_init(&g);
		CHECK(game_start_level(&g,3,seed));
		for(int room=0;room<g.dun.nrooms;room++) {
			const DunRoom *r=&g.dun.rooms[room];
			const RtChoice model=g.room_models[room];
			const bool adjacent=room==g.dun.boss_adjacent;
			if(adjacent) {
				if(!model.valid || model.transform)printf("adjacent seed=%u room=%d model=%d/%d/%d valid=%d\n",seed,room,model.cls,model.index,model.transform,model.valid);
				CHECK(model.valid && model.transform==0);
				CHECK(!roomtpl_has_kind(model,RT_HOLE) && !roomtpl_no_boss_adjacent(model));
			}
			if(model.cls==6)CHECK(roomtpl_subclass(model)==0);
			if(room!=g.dun.boss_room && (r->special==8 || r->special==9)) {
				CHECK(g.room_models[room].valid && g.room_models[room].cls==3);
				CHECK(roomtpl_subclass(model)==(r->gw==1?(r->gh==1?0:1):2));
				special_models++;
			}
		}
		for(int i=0;i<g.njails;i++) {
			const PrisonJail initial=g.jails[i];
			const DunRoom *r=&g.dun.rooms[initial.room];
			const bool adjacent=initial.room==g.dun.boss_adjacent;
			/* Dungeon_Draw_SpecialObjs exits before SpawnJail in the
			   boss-adjacent room. Forced objects are a separate pass. */
			CHECK(!adjacent || initial.rect.kind==RT_JAIL_FORCED);
			const int x=initial.rect.x+(initial.cell%DUN_GRID-r->gx)*256+initial.rect.w/2;
			const int y=initial.rect.y+(initial.cell/DUN_GRID-r->gy)*256+DUN_Y_SHIFT+32;
			bool lower=roomtpl_lower_at(g.room_models[initial.room],x,y);
			if(!lower && !roomtpl_has_kind(g.room_models[initial.room],RT_LOWER_FLOOR)) {
				lower=r->ndoors>0;
				for(int k=0;k<r->ndoors;k++)if(r->doors[k].status!=DOOR_DISABLED && !r->doors[k].lower)lower=false;
			}
			CHECK(initial.lower==lower);
			for(int cy=r->gy;cy<r->gy+r->gh;cy++)for(int cx=r->gx;cx<r->gx+r->gw;cx++) {
				g.cx=cx;g.cy=cy;game_rebuild(&g);
				CHECK(g.jails[i].lower==initial.lower);
				RtRect q;
				if(prison_rect(&g,i,&q)) {
					CHECK(q.x==initial.rect.x+(initial.cell%DUN_GRID-cx)*256);
					CHECK(q.y==initial.rect.y+(initial.cell/DUN_GRID-cy)*256);
					visits++;
				}
			}
			jails++;
		}
		if(seed<=8) {
			CHECK(save_write(&g,"/tmp/doi_prison_fidelity.bin"));
			game_init(&restored);
			CHECK(save_read(&restored,"/tmp/doi_prison_fidelity.bin"));
			CHECK(restored.njails==g.njails);
			for(int i=0;i<g.njails;i++)CHECK(restored.jails[i].lower==g.jails[i].lower);
		}
	}
	remove("/tmp/doi_prison_fidelity.bin");
	CHECK(special_models>0 && jails>0 && visits>0);
	printf("Prison: 200 seeds, %d dedicated models, %d cells, %d visible visits; save/load OK\n",special_models,jails,visits);
	roomtpl_unload();dungeon_unload();
	return 0;
}
