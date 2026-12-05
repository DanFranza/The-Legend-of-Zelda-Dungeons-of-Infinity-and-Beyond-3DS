#include "camera.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

static float confine(float target,float lo,float extent,float view)
{
	if(extent<view)return lo+(extent-view)*.5f;
	return fmaxf(lo,fminf(lo+extent-view,target));
}

static void wide_view(CameraView *c,float room_width)
{
	/* Fill 400x225 without stretching. Narrow rooms use a closer camera;
	   broad rooms keep the wider field of view of the source-sized view. */
	c->w=fminf(room_width,400.0f/(225.0f/VIEW_H));
	c->scale=400.0f/c->w;c->h=225.0f/c->scale;
}

CameraView camera_view(const Game *g,bool wide)
{
	CameraView c={.w=VIEW_W,.h=VIEW_H,.scale=1,.room=-1};
	if(g->outside || g->level<=0){
		if(wide){
			wide_view(&c,ROOM_W);
			/* Exterior art and seams retain their original 224px slices. */
			if(g->outside)c.y=confine(g->p.y+LINK_ORIGIN_Y-c.h*.5f-22,0,VIEW_H,c.h);
		}
		return c;
	}
	const int id=g->dun.map[g->cy][g->cx];
	if(id<0 || id>=g->dun.nrooms)return c;
	c.room=id;
	const DunRoom *r=&g->dun.rooms[id];
	if(wide)wide_view(&c,r->gw*ROOM_W);
	const float wx=g->cx*256+g->p.x,wy=g->cy*256+g->p.y+LINK_ORIGIN_Y;
	/* Preserve source follow, the 22px vertical bias and the bottom margin.
	   Native has the source viewport; 16:9 adapts only its field of view. */
	c.x=confine(wx-c.w*.5f,r->gx*256,r->gw*256,c.w);
	c.y=confine(wy-c.h*.5f-22,r->gy*256,r->gh*256-16,c.h);
	return c;
}

CameraView camera_fixed_view(const Game *g,bool wide)
{
	const float height=g->outside || g->level<=0?VIEW_H:ROOM_H;
	return (CameraView){.x=0,.y=0,.w=ROOM_W,.h=height,
	    .scale=(wide?225.0f:VIEW_H)/height,.room=-1};
}

CameraView camera_blend(CameraView from,CameraView to,float t)
{
	t=fmaxf(0,fminf(1,t));
	CameraView c=to;
	c.scale=from.scale+(to.scale-from.scale)*t;
	c.w=(from.w*from.scale+(to.w*to.scale-from.w*from.scale)*t)/c.scale;
	c.h=(from.h*from.scale+(to.h*to.scale-from.h*from.scale)*t)/c.scale;
	c.x=from.x+from.w*.5f+(to.x+to.w*.5f-from.x-from.w*.5f)*t-c.w*.5f;
	c.y=from.y+from.h*.5f+(to.y+to.h*.5f-from.y-from.h*.5f)*t-c.h*.5f;
	return c;
}

/* The linked top framebuffer is rotated: screen (x,y) maps to (240-y,400-x).
   Keep this conversion testable without the GPU. */
bool camera_scissor(float x,float y,float w,float h,float scale,int out[4])
{
	return camera_scissor_columns(x,y,w,h,scale,400,out);
}

bool camera_scissor_columns(float x,float y,float w,float h,float scale,unsigned columns,int out[4])
{
	if(columns!=400 && columns!=800)return false;
	float l=200+(x-200)*scale,t=120+(y-120)*scale;
	/* Transform each source edge independently. top*scale + height*scale
	   can land on the other side of a half-pixel from (top+height)*scale,
	   making adjacent masks overlap or leave a one-pixel gap. */
	float r=200+(x+w-200)*scale,b=120+(y+h-120)*scale;
	l=fmaxf(0,l);r=fminf(400,r);t=fmaxf(0,t);b=fminf(240,b);
	if(l>=r || t>=b)return false;
	/* Adjacent cells share exactly one pixel boundary. Overlapping
	   masks would apply the multiplicative lighting twice at a seam. */
	const float samples=columns/400.0f;
	out[0]=240-(int)floorf(b+.5f);out[1]=columns-(int)floorf(r*samples+.5f);
	out[2]=240-(int)floorf(t+.5f);out[3]=columns-(int)floorf(l*samples+.5f);
	return true;
}

RoomCamera camera_room(const Game *g)
{
	if(g->outside || g->tent || g->level<=0)return (RoomCamera){0};
	const CameraView c=camera_view(g,false);
	return c.room<0?(RoomCamera){0}:(RoomCamera){c.x-g->cx*ROOM_W,c.y-g->cy*ROOM_H};
}

bool camera_cell_visible(RoomCamera camera,int dx,int dy)
{
	const float x=dx*ROOM_W-camera.x,y=dy*ROOM_H-camera.y;
	return x<VIEW_W && x+ROOM_W>0 && y<VIEW_H && y+ROOM_H>0;
}

void camera_door_frame(int side, DoorFramePart p[3])
{
	if (side == SIDE_TOP || side == SIDE_BOTTOM) {
		p[0] = (DoorFramePart){0, side == SIDE_TOP ? 0 : 16, 32, 8};
		p[1] = (DoorFramePart){0, side == SIDE_TOP ? 8 : 0, 8, 16};
		p[2] = (DoorFramePart){24, p[1].y, 8, 16};
	} else {
		p[0] = (DoorFramePart){side == SIDE_LEFT ? 0 : 16, 0, 8, 32};
		p[1] = (DoorFramePart){side == SIDE_LEFT ? 8 : 0, 0, 16, 8};
		p[2] = (DoorFramePart){p[1].x, 24, 16, 8};
	}
}

void game_scene_copy(Game *dst,const Game *src)
{
 memcpy(dst,src,offsetof(Game,room_runtime));
 dst->room_runtime.ready=false;dst->room_runtime.preview=true;
 dst->room_runtime.count=0;dst->room_runtime.revision=0;
}

void game_scene_shift(Game *g,float dx,float dy,bool player)
{
 if(player){
  g->p.x+=dx;g->p.y+=dy;g->p.shock_x+=dx;g->p.shock_y+=dy;
  g->fall_x+=dx;g->fall_y+=dy;
  g->stair_start_x+=dx;g->stair_start_y+=dy;
  if(g->stair_dir)g->stair_end+=g->stair_dir-1<2?dy:dx;
 }
 for(int i=0;i<MAX_ACTORS;i++){
  Enemy *e=&g->enemies[i];e->x+=dx;e->y+=dy; /* hx/hy are unit knockback directions. */
  e->body_x+=dx;e->body_y+=dy;e->tail_x+=dx;e->tail_y+=dy;
  const float along=e->dir==DIR_RIGHT?dx:dy;e->track_min+=along;e->track_max+=along;
 }
#define SHIFT_ALL(field,n) for(int i=0;i<n;i++){g->field[i].x+=dx;g->field[i].y+=dy;}
 SHIFT_ALL(pickups,MAX_PICKUPS) SHIFT_ALL(bombs,MAX_BOMBS) SHIFT_ALL(shots,MAX_SHOTS)
 SHIFT_ALL(arrows,MAX_ARROWS) SHIFT_ALL(beam_hit,BEAM_HITS) SHIFT_ALL(orb_waves,MAX_ORB_WAVES)
 SHIFT_ALL(effects,MAX_ROOM_EFFECTS)
#undef SHIFT_ALL
 g->boomerang.x+=dx;g->boomerang.y+=dy;g->hook.x+=dx;g->hook.y+=dy;
 g->beam.x+=dx;g->beam.y+=dy;g->thrown.x+=dx;g->thrown.y+=dy;
 g->powder_x+=dx;g->powder_y+=dy;g->chest.x+=dx;g->chest.y+=dy;
 if(g->boss.alive){
  Boss *b=&g->boss;b->x+=dx;b->y+=dy;b->lx+=dx;b->ly+=dy;
  b->hx+=dx;b->hy+=dy;b->bag_x+=dx;b->bag_y+=dy;
  for(int i=0;i<BOSS_PIECES;i++){
   BossPiece *p=&b->pc[i];p->x+=dx;p->y+=dy;p->wx+=dx;p->wy+=dy;
  }
  for(int i=0;i<3;i++){b->worm[i].x+=dx;b->worm[i].y+=dy;}
  for(int i=0;i<BOSS_HISTORY;i++){b->hist[i][0]+=dx;b->hist[i][1]+=dy;}
  for(int i=0;i<BOSS_BOMBS;i++){b->bombs[i].x+=dx;b->bombs[i].y+=dy;}
 }
}

void game_scene_actors(const Game *g,Game *view)
{
 const int cx=view->cx,cy=view->cy;
 if(g->room_runtime.ready)for(int i=0;i<g->room_runtime.count;i++){
  const RoomGeometry *q=&g->room_runtime.cells[i];
  if(q->cx==cx && q->cy==cy)memcpy(view->flick,q->flick,sizeof view->flick);
 }
#define ACTOR_COPY(field) memcpy(&view->field,&g->field,sizeof g->field)
 ACTOR_COPY(enemies);ACTOR_COPY(pickups);ACTOR_COPY(pickup_origin);ACTOR_COPY(egg_drop);ACTOR_COPY(bombs);
 ACTOR_COPY(shots);ACTOR_COPY(arrows);ACTOR_COPY(boomerang);ACTOR_COPY(beam);
 ACTOR_COPY(beam_hit);ACTOR_COPY(hook);ACTOR_COPY(thrown);ACTOR_COPY(orb_waves);
 ACTOR_COPY(effects);ACTOR_COPY(boss);ACTOR_COPY(jails);
 ACTOR_COPY(chest);ACTOR_COPY(powder_tick);ACTOR_COPY(powder_x);ACTOR_COPY(powder_y);
 ACTOR_COPY(powder_dir);ACTOR_COPY(powder_lower);ACTOR_COPY(powder_hit);
 ACTOR_COPY(medallion_tick);ACTOR_COPY(medallion_rng);
 ACTOR_COPY(carry_shot);ACTOR_COPY(carry_bomb);ACTOR_COPY(carry_chicken);
 ACTOR_COPY(hinox_throw_anim);ACTOR_COPY(chicken_throw_anim);
#undef ACTOR_COPY
 game_scene_shift(view,(g->cx-cx)*ROOM_W,(g->cy-cy)*ROOM_H,false);
}
