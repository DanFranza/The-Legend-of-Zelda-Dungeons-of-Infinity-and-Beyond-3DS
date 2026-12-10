#include "game_int.h"
#include "prison_data.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rnd(uint32_t *s)
{
	*s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5;
	return *s;
}

bool prison_rect_at(const Game *g, int index, int cx, int cy, RtRect *rect)
{
	if(g->outside || g->tent || g->level!=3 || index<0 || index>=g->njails ||
	    cx<0 || cy<0 || cx>=DUN_GRID || cy>=DUN_GRID)return false;
	const PrisonJail *j=&g->jails[index];
	if(g->dun.map[cy][cx]!=j->room)return false;
	*rect=j->rect;
	rect->x+=(j->cell%DUN_GRID-cx)*256;
	rect->y+=(j->cell/DUN_GRID-cy)*256;
	return rect->x<ROOM_W && rect->x+rect->w>0 && rect->y<ROOM_H && rect->y+64>0;
}

bool prison_rect(const Game *g,int index,RtRect *rect)
{
	return prison_rect_at(g,index,g->cx,g->cy,rect);
}

bool prison_can_talk(const Game *g,int index)
{
	RtRect q;
	if(g->p.dir!=DIR_UP || !prison_rect(g,index,&q))return false;
	const PrisonJail *j=&g->jails[index];
	if(j->type || j->lower!=g->p.lower_floor)return false;
	const PrisonSprite *sp=&PRISON_SPRITE[j->id];
	const float x=q.x+j->walk_x,y=q.y+8,ly=g->p.y+LINK_ORIGIN_Y;
	const int l=j->dir<0?-sp->r:sp->l,r=j->dir<0?-sp->l:sp->r;
	return x+l<=g->p.x+20 && x+r>=g->p.x-20 && y+sp->t<=ly && y+sp->b>=ly-48;
}

static void open_replaced_door(Game *g, int cx, int cy, int side, int slot)
{
	DunSide e[4];dungeon_openings(&g->dun,cx,cy,e);
	const int pos=e[side].pos[slot], floor=e[side].lower[slot];
	g->unlocked_doors[cy*DUN_GRID+cx][side]|=1u<<e[side].id[slot];
	static const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
	cx+=dx[side];cy+=dy[side];
	if(cx<0 || cy<0 || cx>=DUN_GRID || cy>=DUN_GRID) return;
	dungeon_openings(&g->dun,cx,cy,e);
	const int back=(side+2)%4;
	for(int k=0;k<e[back].n;k++) if(e[back].lower[k]==floor && abs(e[back].pos[k]-pos)<16)
		g->unlocked_doors[cy*DUN_GRID+cx][back]|=1u<<e[back].id[k];
}

void prison_plan(Game *g)
{
	g->njails=g->prison_talking=0;
	g->jail_view_cell=g->njails_visible=0;
	memset(g->jails,0,sizeof g->jails);
	memset(g->prisoner_jails,0,sizeof g->prisoner_jails);
	memset(g->prisoner_id,0,sizeof g->prisoner_id);
	g->pezo_cell=0;g->pezo_lower=false;
	if(g->level!=3 || g->tent)return;
	uint32_t rng=(g->seed^UINT32_C(0x4a41494c))|1;
	int order[14],next=0;
	for(int i=0;i<14;i++)order[i]=i;
	for(int i=13;i>1;i--){int k=1+rnd(&rng)%i,t=order[k];order[k]=order[i];order[i]=t;}
	for(int room=0;room<g->dun.nrooms;room++){
		const DunRoom *r=&g->dun.rooms[room];RoomShapes shapes;
		if(room==g->dun.boss_room)continue;
		shapes.nblocks=roomtpl_prison_sites(g->room_models[room],shapes.blocks,RT_MAX_BLOCKS);
		/* Forced objects are drawn first, in source order. Optional jail
		   candidates are then shuffled once for the entire room. */
		int indices[RT_MAX_BLOCKS],n=0,forced_count=0;
		for(int i=0;i<shapes.nblocks;i++)if(shapes.blocks[i].kind==RT_JAIL_FORCED)indices[n++]=i;
		forced_count=n;
		/* The source returns before SpawnJail in the room adjoining the
		   boss arena. Forced jail objects belong to an earlier draw pass. */
		const bool boss_adjacent=room==g->dun.boss_adjacent;
		const bool optional=!boss_adjacent && rnd(&rng)%100<80;
		if(optional){
			for(int i=0;i<shapes.nblocks;i++)if(RT_IS_JAIL(shapes.blocks[i].kind) && shapes.blocks[i].kind!=RT_JAIL_FORCED)indices[n++]=i;
			for(int i=n-1;i>forced_count;i--){int k=forced_count+rnd(&rng)%(i-forced_count+1),t=indices[i];indices[i]=indices[k];indices[k]=t;}
		}
		for(int i=0;i<n && g->njails<MAX_PRISON_JAILS;i++){
			RtRect q=shapes.blocks[indices[i]];
			const bool forced=q.kind==RT_JAIL_FORCED;
			if(q.w<80 || q.h<40)continue;
			bool overlaps=false;
			int above=0,locked_side=-1,locked_slot=-1,locked_cx=0,locked_cy=0;
			const bool wide=q.kind==RT_JAIL_WIDE || q.kind==RT_JAIL_EMPTY_WIDE;
			/* oDoor uses sDoorMaskH (32x24) or sDoorMaskV (24x32).
			   Count the actual source masks, including secret doors, rather
			   than their clamped positions at a 3DS screen boundary. */
			for(int k=0;k<r->ndoors;k++){
				const DunDoor *door=&r->doors[k];const int side=door->side;
				if(door->status==DOOR_DISABLED)continue;
				const int dx=door->x-16,dy=door->y-16-DUN_Y_SHIFT;
				const int dw=side%2?24:32,dh=side%2?32:24;
				if(dx<q.x+q.w && dx+dw>q.x && dy<q.y+q.h && dy+dh>q.y)overlaps=true;
				if(dy<=q.y && dy+dh>8 && (wide || (dx<q.x+q.w && dx+dw>q.x))){
					above++;
					if(door->status==DOOR_LOCKED){
						int cx=r->gx+door->x/256,cy=r->gy+door->y/256;
						if(cx>=r->gx+r->gw)cx=r->gx+r->gw-1;
						if(cy>=r->gy+r->gh)cy=r->gy+r->gh-1;
						DunSide edges[4];dungeon_openings(&g->dun,cx,cy,edges);
						for(int slot=0;slot<edges[side].n;slot++)if(edges[side].id[slot]==k){
							locked_side=side;locked_slot=slot;locked_cx=cx;locked_cy=cy;
						}
					}
				}
			}
			if(overlaps && !forced)continue;
			const bool no_prisoner=q.kind==RT_JAIL_EMPTY || q.kind==RT_JAIL_EMPTY_WIDE;
			int type=above || no_prisoner?1:0;
			if(forced)type=rnd(&rng)%3?1:0;
			if(!forced && above==1 && locked_side>=0 && !r->section){
				type=2;open_replaced_door(g,locked_cx,locked_cy,locked_side,locked_slot);
			}
			/* Assign an owner screen without clipping the source rectangle. */
			const int floor_x=q.x+q.w/2,floor_y=q.y+32+DUN_Y_SHIFT;
			/* Dungeon_Draw_Jail checks source (x + width/2, y + 32).
			   The geometry now retains those full source coordinates. */
			bool lower=roomtpl_lower_at(g->room_models[room],floor_x,floor_y);
			if(!lower && !roomtpl_has_kind(g->room_models[room],RT_LOWER_FLOOR)){
				lower=r->ndoors>0;
				for(int k=0;k<r->ndoors;k++)if(r->doors[k].status!=DOOR_DISABLED && !r->doors[k].lower)lower=false;
			}
			int x=q.x/256,y=(q.y+DUN_Y_SHIFT)/256;
			if(x<0)x=0;
			if(x>=r->gw)x=r->gw-1;
			if(y<0)y=0;
			if(y>=r->gh)y=r->gh-1;
			q.x-=x*256;q.y-=y*256;
			const int cell=(r->gy+y)*DUN_GRID+r->gx+x;
			PrisonJail *j=&g->jails[g->njails++];
			*j=(PrisonJail){.rect=q,.cell=cell,.room=room,.type=type,.id=255,.lower=lower,.rng=rnd(&rng)|1,.dir=rnd(&rng)%2?1:-1};
			j->timer=60+rnd(&rng)%101;
			j->walk_x=40+(rnd(&rng)%(q.w/8-9))*8;
			if(!type)j->id=next<14?order[next++]:11+(int)(rnd(&rng)%3);
			if(!g->prisoner_jails[cell].w || (!type && g->prisoner_jails[cell].kind==RT_JAIL_EMPTY)){
				g->prisoner_jails[cell]=q;g->prisoner_jails[cell].kind=type?RT_JAIL_EMPTY:RT_PRISONER_JAIL;g->prisoner_id[cell]=j->id;
			}
			if(j->id==0 && !type){g->pezo_cell=cell+1;g->pezo_jail=q;}
		}
	}
}

void prison_enter(Game *g)
{
	g->jail_view_cell=g->cy*DUN_GRID+g->cx+1;g->njails_visible=0;
	for(int i=0;i<g->njails;i++){
		RtRect q;if(!prison_rect(g,i,&q))continue;
		g->jail_visible[g->njails_visible++]=i;
		/* Keep the floor assigned from the complete source room. A local
		   screen can contain a bridge or repaired landing at this point;
		   visiting it must not move the entire jail to another floor. */
	}
}

bool prison_reserved(const Game *g,float x,float y,bool lower)
{
	for(int i=0;i<g->njails;i++){
		const PrisonJail *j=&g->jails[i];RtRect q;
		if(!prison_rect(g,i,&q) || j->lower!=lower)continue;
		if(x>=q.x+24 && x<q.x+q.w-24 && y>=q.y-16 && y<q.y+32)return true;
		const int centre=q.x+(q.w/8/2)*8;
		if(j->type && x>=centre-8 && x<=centre+8 && y>=q.y+32 && y<=q.y+64)return true;
	}
	return false;
}

bool prison_wall(const Game *g,float x,float y,bool lower)
{
	if(g->outside || g->tent || g->level!=3)return false;
	const bool cached=g->jail_view_cell==g->cy*DUN_GRID+g->cx+1;
	const int count=cached?g->njails_visible:g->njails;
	for(int k=0;k<count;k++){
		const int i=cached?g->jail_visible[k]:k;
		const PrisonJail *j=&g->jails[i];RtRect q;
		if(j->lower!=lower || !prison_rect(g,i,&q))continue;
		const int centre=q.x+(q.w/8/2)*8;
		if(y>=q.y+24 && y<q.y+40 && x>=q.x+24 && x<q.x+q.w-24 &&
		    (!j->type || x<centre-8 || x>=centre+8))return true;
		if(j->type==2 && !j->opened && x>=centre-8 && x<centre+8 && y>=q.y+16 && y<q.y+32)return true;
	}
	return false;
}

bool prison_unlock(Game *g)
{
	const Player *p=&g->p;
	const float x=p->x+DIR_DX[p->dir]*1.5f,y=p->y+LINK_ORIGIN_Y+DIR_DY[p->dir]*1.5f;
	for(int i=0;i<g->njails;i++){
		PrisonJail *j=&g->jails[i];RtRect q;
		if(j->type!=2 || j->opened || j->unlock_ticks || j->lower!=p->lower_floor || !prison_rect(g,i,&q))continue;
		const float centre=q.x+(q.w/8/2)*8;
		if(!mask_overlap_rect(&MASK_LINK_WALL,x,y,centre-8,q.y+16,centre+8,q.y+32))continue;
		if(!p->keys && !(p->items&ITEM_MASTER_KEY)){
			g->got=GOT_NEED_KEY;g->got_timer=90;g->events|=EV_LOCKED;return true;
		}
		if(!(p->items&ITEM_MASTER_KEY))g->p.keys--;
		j->unlock_ticks=6;g->events|=EV_UNLOCK;return true;
	}
	return false;
}

void prison_step(Game *g)
{
	if(g->outside || g->tent || g->level!=3)return;
	for(int i=0;i<g->njails;i++){
		PrisonJail *j=&g->jails[i];RtRect q;
		if(j->room!=g->dun.map[g->cy][g->cx])continue;
		q=j->rect;q.x+=(j->cell%DUN_GRID-g->cx)*ROOM_W;q.y+=(j->cell/DUN_GRID-g->cy)*ROOM_H;
		if(j->unlock_ticks && !--j->unlock_ticks)j->opened=1;
		if(j->type)continue;
		if(g->dlg.active && g->prison_talking==i+1){j->frame=j->id==10;j->image=j->frame;continue;}
		j->image+=PRISON_SPRITE[j->id].fps/60.0f;
		if(--j->timer<=0){
			j->timer=60+rnd(&j->rng)%101;
			if(j->id<=2){j->dir=-j->dir;j->image=1;}
			else if(j->id==3 || j->id==5 || j->id==7)j->image=j->image?0:1+rnd(&j->rng)%2;
			else j->image=0;
		}
		if(j->id<=2){
			const float nx=j->walk_x+0.25f*j->dir;
			const PrisonSprite *sp=&PRISON_SPRITE[j->id];
			const float px=q.x+j->walk_x+4*j->dir;
			const int l=j->dir<0?-sp->r:sp->l,r=j->dir<0?-sp->l:sp->r;
			bool blocked=nx<32 || nx>q.w-32;
			for(int yy=sp->t;yy<=sp->b && !blocked;yy++)
				for(int xx=l;xx<=r;xx++)if(game_wall_floor(g,px+xx,q.y+8+yy,j->lower)){blocked=true;break;}
			if(blocked){j->dir=-j->dir;j->timer=60+rnd(&j->rng)%101;}
			else j->walk_x=nx;
			if(j->image>=2.9f || j->image<1)j->image=1;
		}else if(j->image>=PRISON_SPRITE[j->id].frames)j->image=0;
		j->frame=(int)j->image;
	}
}
