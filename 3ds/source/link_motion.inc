/* Link movement and doorway transitions; included by game.c. */
#include "door_probe.h"
static const int SIDE_DIR[4] = { DIR_UP, DIR_RIGHT, DIR_DOWN, DIR_LEFT };
#define AUTO_FRAMES 12 /* after the scroll Link walks this many ticks on his own (11 when he came out of a top door) */
#define DOOR_AIM_AHEAD 32 /* catch a diagonal approach before it drifts past the visible jamb */

static bool horizontal(int side) { return side == SIDE_LEFT || side == SIDE_RIGHT; }

/* CheckRoomTransition's thresholds. Link's origin is his feet, LINK_ORIGIN_Y below the position. In a doorway he is taken over 40 pixels
   from the left and right edges, 52 from the top and 30 from the bottom; between the cells of one big room, 16 and 28. */
static bool past_edge(const Player *p, int side, bool open)
{
	const float feet = p->y + LINK_ORIGIN_Y;
	switch (side) {
	case SIDE_LEFT: return p->x < (open ? 16 : 40);
	case SIDE_RIGHT: return p->x > ROOM_W - (open ? 16 : 40);
	case SIDE_TOP: return feet < (open ? 28 : 52);
	default: return feet > ROOM_H - (open ? 28 : 30);
	}
}

/* Is there an opening in front of Link, so that he could stand on the edge? */
static bool lane_at(const Game *g, int side, float along)
{
	switch (side) {
	case SIDE_LEFT: return player_free(g, 4, along);
	case SIDE_RIGHT: return player_free(g, ROOM_W - 4, along);
	case SIDE_TOP: return player_free(g, along, 4);
	default: return player_free(g, along, ROOM_H - 4);
	}
}

/* Check the whole short centering movement so a doorway does not pull Link
   through a pot, a railing or the edge of the upper floor. */
static bool door_walk_segment(const Game *g, float x, float y, float nx, float ny)
{
	const int steps = (int)ceilf(fmaxf(fabsf(nx - x), fabsf(ny - y)));
	for (int i = 1; i <= steps; i++) {
		const float f = (float)i / steps;
		const float px = x + (nx - x) * f, py = y + (ny - y) * f;
		if (!player_free(g, px, py) || link_terrain_at(g, px, py, link_tile_at(g, px, py)) == TILE_HOLE) return false;
	}
	return true;
}

typedef enum { DOOR_GUIDE_NONE, DOOR_GUIDE_STEP, DOOR_GUIDE_READY } DoorGuideResult;
typedef enum { SCROLL_NONE, SCROLL_GUIDED, SCROLL_TRANSITION } ScrollResult;

/* A bounded, collision-checked walk around a jamb/nearby prop. Cache only
   the short route; every segment is checked again against live obstacles.
   No position is teleported to the BFS goal, and no Game copy is retained. */
#define DOOR_GUIDE_STEPS 128
static struct {
 const Game *game;
 uint32_t seed;
 int level,cx,cy,side,count,next;
 bool lower;
 float target,expected_x,expected_y;
 float x[DOOR_GUIDE_STEPS],y[DOOR_GUIDE_STEPS];
} door_guide;

static bool door_guide_matches(const Game *g,int side)
{
 return door_guide.game==g && door_guide.count && door_guide.next<door_guide.count &&
  door_guide.seed==g->seed && door_guide.level==g->level &&
  door_guide.cx==g->cx && door_guide.cy==g->cy && door_guide.side==side &&
  door_guide.lower==g->p.lower_floor &&
  fabsf(door_guide.expected_x-g->p.x)<.001f && fabsf(door_guide.expected_y-g->p.y)<.001f;
}

static DoorGuideResult door_guide_walk(Game *g)
{
 float budget=1.5f;
 while(door_guide.next<door_guide.count && budget>.001f){
  const int at=door_guide.next;
  const float dx=door_guide.x[at]-g->p.x,dy=door_guide.y[at]-g->p.y;
  const float length=fmaxf(fabsf(dx),fabsf(dy));
  if(length<.001f){door_guide.next++;continue;}
  const float part=fminf(1,budget/length);
  const float x=g->p.x+dx*part,y=g->p.y+dy*part;
  if(!door_walk_segment(g,g->p.x,g->p.y,x,y)){
   door_guide.count=0;return DOOR_GUIDE_NONE;
  }
  g->p.x=x;g->p.y=y;budget-=length*part;
  if(part==1)door_guide.next++;
 }
 door_guide.expected_x=g->p.x;door_guide.expected_y=g->p.y;
 return door_guide.next==door_guide.count?DOOR_GUIDE_READY:DOOR_GUIDE_STEP;
}

static DoorGuideResult guide_to_door(Game *g, int side, float target)
{
 if(door_guide_matches(g,side) && door_guide.target==target)
  return door_guide_walk(g);
 enum { R=36,W=2*R+1 };
 static const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
 static uint16_t parent[W*W],queue[W*W];
 const bool h=horizontal(side);
 const float x=g->p.x,y=g->p.y,base_x=h?x:target,base_y=h?target:y;
 const int sx=R+(int)roundf(x-base_x),sy=R+(int)roundf(y-base_y);
 door_guide.count=0;
 if(sx<0 || sx>=W || sy<0 || sy>=W ||
    !door_walk_segment(g,x,y,base_x+sx-R,base_y+sy-R))return DOOR_GUIDE_NONE;
 memset(parent,255,sizeof parent);
 const int start=sy*W+sx;int head=0,tail=0,goal=-1;
 queue[tail++]=start;parent[start]=start;
 while(head<tail){
  const int q=queue[head++],u=q%W,v=q/W;
  const float px=base_x+u-R,py=base_y+v-R;
  Player candidate=g->p;candidate.x=px;candidate.y=py;
  if((h?v:u)==R && past_edge(&candidate,side,false)){goal=q;break;}
  for(int d=0;d<4;d++){
   const int a=u+dx[d],b=v+dy[d];
   if(a<0 || a>=W || b<0 || b>=W)continue;
   const int k=b*W+a;
   if(parent[k]!=UINT16_MAX || !door_walk_segment(g,px,py,px+dx[d],py+dy[d]))continue;
   parent[k]=q;queue[tail++]=k;
  }
 }
 if(goal<0)return DOOR_GUIDE_NONE;
 /* The BFS queue is no longer needed; reuse it for the reversed path. */
 int count=0;
 for(int q=goal;;q=parent[q]){
  if(count==DOOR_GUIDE_STEPS)return DOOR_GUIDE_NONE;
  queue[count++]=q;if(q==start)break;
 }
 door_guide.game=g;door_guide.seed=g->seed;door_guide.level=g->level;
 door_guide.cx=g->cx;door_guide.cy=g->cy;door_guide.side=side;
 door_guide.lower=g->p.lower_floor;door_guide.target=target;
 door_guide.count=count;door_guide.next=0;
 for(int i=0;i<count;i++){
  const int q=queue[count-1-i];
  door_guide.x[i]=base_x+q%W-R;door_guide.y[i]=base_y+q/W-R;
 }
 return door_guide_walk(g);
}

/* Link's position while the camera scrolls, in the new cell's coordinates: he keeps walking at the transition's pace. */
static void scroll_link(Game *g)
{
	Player *p = &g->p;
	const Transition *t = &g->trans;
	const float ahead = t->dist - t->speed * (float)t->t;
	p->x = t->sx - SDX[t->side] * ahead;
	p->y = t->sy - SDY[t->side] * ahead;
}

/* Cam_InitTransitionRoom: through a door the camera moves 4 pixels a tick and Link walks at 1.25 (1.32 up); between the cells of
   one room it moves 8 and he walks at 0.8 (1.4 up and down). The old cell stays on screen until the scroll is over. */
static void begin_scroll(Game *g, int side, bool open)
{
	Player *p = &g->p;
	Transition *t = &g->trans;
	const float sx = p->x, sy = p->y;
	const RoomCamera camera = camera_room(g);
	t->camera_from_x = camera.x; t->camera_from_y = camera.y;
	memcpy(t->old, g->tiles, sizeof t->old);
	memcpy(t->old_edges, g->edges, sizeof t->old_edges);
	memcpy(t->old_secret, g->secret_edge, sizeof t->old_secret);
	t->old_relief = g->relief;
	t->old_lower = p->lower_floor;
	memcpy(t->old_torches, g->torch, sizeof t->old_torches);
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++)
		t->old_chest_lower[y][x] = game_chest_tile(g->tiles[y][x]) && prop_floor(g, x, y);
	t->from = g->room;
	const int from_cx=g->cx,from_cy=g->cy,from_room=g->room;
	change_cell(g, side);
	if(g->cx==from_cx && g->cy==from_cy && g->room==from_room)return;
	t->shutter_pos = -1;
	if (!g->outside && !open) {
		const int incoming = (side + 2) % 4;
		const DunSide *edge = &g->edges[incoming];
		const float along = horizontal(side) ? sy - 2 : sx;
		for (int k = 0; k < edge->n; k++) {
			const int pos = edge->pos[k];
			if ((edge->lower[k] != 0) == p->lower_floor && edge->status[k] == DOOR_SWITCH && fabsf(pos - along) < DUN_DOOR_HALF &&
			    replace_door_tiles(g, incoming, pos, p->lower_floor, 9, 0)) {
				t->shutter_pos = pos;
				break;
			}
		}
	}
	game_sword_cancel(p);
	p->dir = SIDE_DIR[side];
	p->anim = 0;
	const bool h = horizontal(side);
	t->active = true;
	t->side = side;
	t->t = 0;
	t->dur = (h ? 64 : 60) / (open ? 2 : 1);
	t->dist = h ? (float)ROOM_W : (float)(g->outside ? OUTSIDE_VIEW_H : ROOM_H);
	t->speed = open ? (h ? 0.8f : 1.4f) : side == SIDE_TOP ? 1.32f : 1.25f;
	t->sx = sx;
	t->sy = sy;
	t->t = t->dur;
	scroll_link(g);
	const RoomCamera arrival = camera_room(g);
	t->camera_to_x = arrival.x; t->camera_to_y = arrival.y;
	t->t = 0;
	scroll_link(g);
}

static void scroll_step(Game *g)
{
	Transition *t = &g->trans;
	t->t++;
	scroll_link(g);
	g->p.anim++;
	if (t->t < t->dur) return;
	t->active = false;
	g->auto_t = AUTO_FRAMES - (t->side == SIDE_TOP ? 1 : 0);
	unstick(g);
}

static bool close_arrival_shutter(Game *g)
{
	if (g->trans.shutter_pos <= 0) return false;
	replace_door_tiles(g, (g->trans.side + 2) % 4, g->trans.shutter_pos, g->p.lower_floor, 0, 9);
	g->trans.shutter_pos = -1;
	return true;
}

/* The four outside screens form one column. A seam is open where Link's box fits on both sides of it: in the strip of his width along the
   edge of the screen he leaves and along the edge of the one he enters. */
static bool outside_lane(const Game *g, int side)
{
	const int here = g->room, there = side == SIDE_TOP ? here - 1 : here + 1;
	Player edge_player=g->p;
	if(side==SIDE_BOTTOM)edge_player.y+=ROOM_H-OUTSIDE_VIEW_H;
	if ((side != SIDE_TOP && side != SIDE_BOTTOM) || there < 0 || there >= OUTSIDE_CELLS || !past_edge(&edge_player, side, true)) return false;
	const float l = g->p.x + WL, r = g->p.x + WR;
	const Box strip_here = { .l = l, .t = side == SIDE_TOP ? 0 : OUTSIDE_VIEW_H - TILE, .r = r, .b = side == SIDE_TOP ? TILE : OUTSIDE_VIEW_H };
	const Box strip_there = { .l = l, .t = side == SIDE_TOP ? OUTSIDE_VIEW_H - TILE : 0, .r = r, .b = side == SIDE_TOP ? OUTSIDE_VIEW_H : TILE };
	return !outside_hit(g, here, &strip_here) && !outside_hit(g, there, &strip_there);
}

/* Starts the scroll when Link walks towards an opening and is far enough in. Stairs and closed doors stay with the plain edge check. */
static bool door_alignment_lane(Game *g,int side,int slot,float target)
{
	/* A closed panel must still offer an approach to its centre line.
	   Otherwise an off-centre Link hits the jamb before getting close
	   enough to unlock it. Only inspect the hypothetical opening here;
	   walking and the eventual crossing keep testing the actual panel. */
	DunSide *edge=&g->edges[side];const int saved=edge->tile[slot];
	if(saved==8 || saved==9)edge->tile[slot]=0;
	const bool clear=lane_at(g,side,target);
	edge->tile[slot]=saved;
	return clear;
}

static ScrollResult start_scroll(Game *g, float vx, float vy,bool allow_guidance)
{
	memory_probe_stack();
	static const int ORDER[4] = { SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM };
	Player *p = &g->p;
	if ((g->level <= 0 && !g->outside) || (vx == 0 && vy == 0)) return SCROLL_NONE;
	const float start_x=p->x,start_y=p->y;
	for (int i = 0; i < 4; i++) {
		const int side = ORDER[i];
		if (SDX[side] * vx + SDY[side] * vy <= 0) continue;
		if (g->outside) {
			if (!outside_lane(g, side)) continue;
			begin_scroll(g, side, true);
			return SCROLL_TRANSITION;
		}
		const bool open = dungeon_same_room(&g->dun, g->cx, g->cy, side);
		if(open){
			/* A grid boundary inside one source room is not a doorway.
			   Rebase coordinates without pausing input or moving Link. */
			const bool crossing=side==SIDE_LEFT?p->x<0:side==SIDE_RIGHT?p->x>=ROOM_W:
			    side==SIDE_TOP?p->y<0:p->y>=ROOM_H;
			if(!crossing || !lane_at(g,side,horizontal(side)?p->y:p->x))continue;
			if(room_rebase(g,side))return SCROLL_TRANSITION;
			/* A caller may use an ad-hoc single-cell fixture without a
			   prepared room cache. Return stolen objects before the snapshot. */
			game_restore_stolen(g);
			const Player keep=*p;
			const int cx=g->cx,cy=g->cy;
			change_cell(g,side);
			if(g->cx==cx && g->cy==cy)continue;
			*p=keep;p->x-=SDX[side]*ROOM_W;p->y-=SDY[side]*ROOM_H;
			g->auto_t=0;g->trans.active=false;
			return SCROLL_TRANSITION;
		}
		bool at_threshold = past_edge(p, side, open);
		const bool continuing=door_guide_matches(g,side);
		if (!at_threshold) {
			if (open) continue;
			Player ahead = *p;
			ahead.x += DOOR_AIM_AHEAD * SDX[side]; ahead.y += DOOR_AIM_AHEAD * SDY[side];
			if (!continuing && !past_edge(&ahead, side, false)) continue;
		}
		float *lateral = horizontal(side) ? &p->y : &p->x;
		float along = *lateral;
		bool has_target=false;
		if (!open) {
			const DunSide *edge = &g->edges[side];
			/* Link's box is as wide as the opening. Aim assistance needs
			   to start while the box still overlaps the visible jamb. */
			/* The visible frame is 32px wide. Include Link's half-width,
			   including drift on a moving floor before reaching the jamb. */
			float nearest = continuing?36:DUN_DOOR_HALF + 16.0f;
			for (int k = 0; k < edge->n; k++) {
				if ((edge->lower[k] != 0) != p->lower_floor ||
				    (tile_solid(edge->tile[k]) && edge->tile[k]!=8 && edge->tile[k]!=9)) continue;
				const float target = edge->pos[k] + (horizontal(side) ? -(WT + WB) / 2 : 0);
				if(continuing && target!=door_guide.target)continue;
				const float delta = fabsf(target - *lateral);
				if (delta <= nearest && door_alignment_lane(g,side,k,target)) {
					nearest = delta; along = target;has_target=true;
				}
			}
		}
		/* A diagonal input still contains the forward direction. Once the
		   doorway has claimed the approach, face its panel so the real key
		   interaction does not look at the perpendicular wall instead. */
		if(has_target)p->dir=SIDE_DIR[side];
		if(along!=*lateral){
			if(!allow_guidance)return SCROLL_NONE;
			const float x=horizontal(side)?p->x:along,y=horizontal(side)?along:p->y;
			if(!door_walk_segment(g,p->x,p->y,x,y)){
				const DoorGuideResult result=guide_to_door(g,side,along);
				if(result==DOOR_GUIDE_NONE)continue;
				if(result==DOOR_GUIDE_STEP)return SCROLL_GUIDED;
				at_threshold=true;
			}else{
				const float delta=along-*lateral;
				*lateral+=fmaxf(-1.5f,fminf(1.5f,delta));
				if(fabsf(delta)>1.5f || !at_threshold){
					/* Small conveyor drift must not make centering consume
					   every frame forever. Walk forward while aligning when
					   the actual collision mask allows that short segment. */
					if(!at_threshold){
						const float nx=p->x+1.5f*SDX[side],ny=p->y+1.5f*SDY[side];
						if(door_walk_segment(g,p->x,p->y,nx,ny)){p->x=nx;p->y=ny;}
					}
					return SCROLL_GUIDED;
				}
			}
		}
		if(!at_threshold)continue;
		if (!open && tile_solid(door_tile_at(g, side, horizontal(side) ? along - 2 : along, p->lower_floor))) continue;
		if (!lane_at(g, side, along)) continue;
		int nx, ny;
		int cross = dungeon_cross_floor(&g->dun, g->cx, g->cy, side, (int)floorf(horizontal(side) ? along - 2 : along), p->lower_floor, &nx, &ny);
		if (cross == DUN_BLOCKED) continue;
		*lateral = along;
		if (cross == DUN_EXIT) {
			/* Descend when Link reaches the steps within the framed passage. */
			const float feet = p->y + LINK_ORIGIN_Y;
			if (!p->carry && ((side == SIDE_TOP && feet < 24) ||
			                  (side == SIDE_BOTTOM && feet > ROOM_H - 20))) {
				change_cell(g, side);
				return SCROLL_TRANSITION;
			}
			continue;
		}
		begin_scroll(g, side, open);
		return SCROLL_TRANSITION;
	}
	return p->x!=start_x || p->y!=start_y?SCROLL_GUIDED:SCROLL_NONE;
}

DoorProbe game_door_probe(const Game *g,int *out_side)
{
	const Player *p=&g->p;
	const int side=p->dir>=0 && p->dir<4?DIR_SIDE[p->dir]:SIDE_TOP;
	if(out_side)*out_side=side;
	if(g->outside || g->level<=0 || dungeon_same_room(&g->dun,g->cx,g->cy,side))return DOOR_PROBE_NOT_NEAR;
	Player ahead=*p;ahead.x+=DOOR_AIM_AHEAD*SDX[side];ahead.y+=DOOR_AIM_AHEAD*SDY[side];
	if(!past_edge(&ahead,side,false))return DOOR_PROBE_NOT_NEAR;
	const bool h=horizontal(side);const float along=h?p->y:p->x;
	const DunSide *e=&g->edges[side];
	int slot=-1;float distance=DUN_DOOR_HALF+16;
	bool other_floor=false;
	for(int k=0;k<e->n;k++){
		const float target=e->pos[k]+(h?-(WT+WB)/2:0),d=fabsf(target-along);
		if(d>distance)continue;
		if((e->lower[k]!=0)!=p->lower_floor){other_floor=true;continue;}
		distance=d;slot=k;
	}
	if(slot<0)return other_floor?DOOR_PROBE_OTHER_FLOOR:DOOR_PROBE_NO_OPENING;
	const int tile=e->tile[slot];
	if(tile==8)return DOOR_PROBE_LOCKED;
	if(tile==9)return DOOR_PROBE_SEALED;
	if(tile_solid(tile))return DOOR_PROBE_NO_OPENING;
	const float target=e->pos[slot]+(h?-(WT+WB)/2:0);
	if(!lane_at(g,side,target))return DOOR_PROBE_GEOMETRY;
	int nx,ny;
	const int cross=dungeon_cross_floor(&g->dun,g->cx,g->cy,side,e->pos[slot],p->lower_floor,&nx,&ny);
	if(cross==DUN_BLOCKED)return DOOR_PROBE_NO_DESTINATION;
	if(cross==DUN_EXIT && p->carry)return DOOR_PROBE_CARRYING;
	if(!door_walk_segment(g,p->x,p->y,h?p->x:target,h?target:p->y))return DOOR_PROBE_ALIGNMENT;
	return DOOR_PROBE_READY;
}

const char *game_door_probe_name(DoorProbe reason)
{
	static const char *const names[DOOR_PROBE_COUNT]={"ready","not-near","no-opening","other-floor","key-lock","sealed",
	    "edge-geometry","no-destination","carrying-at-exit","approach-obstacle"};
	return reason>=0 && reason<DOOR_PROBE_COUNT?names[reason]:"unknown";
}

/* Approaching an unopened chest from the south means facing its front,
   rather than walking around its edge. Keep this separate from wall assist:
   the latter must remain available for narrow passages and ordinary props. */
static void chest_face_candidate(const Game *g,float left,float top,float width,float height,
    bool lower,float *target,float *distance)
{
	const Player *p=&g->p;
	const float bottom=top+height;
	if(lower!=p->lower_floor || p->y+WT<bottom-.01f || p->y+WT>bottom+4 ||
	   p->x<left-6 || p->x>left+width+6)return;
	/* The interaction ray samples Link's centre, with a half-open right
	   bound. A small inward margin is enough; do not magnetize to the centre. */
	const float x=fmaxf(left,fminf(left+width-.25f,p->x));
	const float d=fabsf(x-p->x);
	if(d<*distance){*target=x;*distance=d;}
}

static bool guide_chest_face(Game *g)
{
	Player *p=&g->p;
	if(g->outside || p->carry || p->state!=PS_FREE || p->bounce || p->swing ||
	   p->sword_mode!=SM_NONE || g->hook.mode!=HOOK_IDLE)return false;
	float target=p->x,distance=INFINITY;
	const int cell=g->cy*DUN_GRID+g->cx;
	for(int i=0;i<g->nfixed_chests;i++){
		const FixedChest *s=&g->fixed_chests[i];const RtRect *q=&s->rect;
		if(!(g->fixed_chest_open[cell]&(1u<<i)))
			chest_face_candidate(g,q->x,q->y,q->w,q->h,s->lower,&target,&distance);
	}
	const int row=(int)floorf((p->y+WT-1)/TILE),col=(int)floorf(p->x/TILE);
	if(row>0 && row<ROWS-1)for(int x=col-1;x<=col+1;x++){
		if(x<1 || x>=COLS-1)continue;
		const int t=g->tiles[row][x];
		if(t!=7 && t!=TILE_LARGE_CHEST && t!=TILE_ALTAR_CHEST && t!=TILE_KEY_CHEST &&
		   t!=TILE_KINSTONE_CHEST_0 && t!=TILE_KINSTONE_CHEST_1)continue;
		chest_face_candidate(g,x*TILE,row*TILE,TILE,TILE,prop_floor(g,x,row),&target,&distance);
	}
	if(!isfinite(distance))return false;
	const float x=p->x+fmaxf(-.75f,fminf(.75f,target-p->x));
	if(x!=p->x && door_walk_segment(g,p->x,p->y,x,p->y))p->x=x;
	return true;
}

/* Moves Link, then slides him around a corner the way the original's move assist does: when a wall blocks only one
   side of his leading edge, he is pushed one pixel towards the free side. Returns true if he moved. */
static bool move_player(Game *g, Player *p, float dx, float dy)
{
	float ox = p->x, oy = p->y;
	if (dx != 0 && player_free(g, p->x + dx, p->y)) p->x += dx;
	if (dy != 0 && player_free(g, p->x, p->y + dy)) p->y += dy;
	if(dx==0 && dy<0 && p->y==oy && guide_chest_face(g))return p->x!=ox;
	/* A 16-pixel gap can require an exact centre. Fixed quarter-pixel
	   nudges skip that position when Link arrives at a fractional offset. */
	if (!g->outside && p->x == ox && p->y == oy && ((dx != 0) != (dy != 0))) {
		const float across = dx ? oy : ox;
		for (int d = 0; d <= 4; d++) for (int sign = -1; sign <= 1; sign += 2) {
			const float target = roundf(across) + sign * d;
			if (target == across || fabsf(target - across) > 4) continue;
			const float x = dx ? ox : target, y = dx ? target : oy;
			if (!door_walk_segment(g, ox, oy, x, y) ||
			    !door_walk_segment(g, x, y, x + dx, y + dy)) continue;
			p->x = x + dx; p->y = y + dy;
			return true;
		}
	}
	if (dx != 0 && dy == 0 && p->x == ox) {
		float ex = p->x + dx + (dx > 0 ? WR - 0.01f : WL);
		bool top = game_wall(g, ex, p->y + WT), bot = game_wall(g, ex, p->y + WB - 0.01f);
		if (top != bot && !game_wall(g, ex, p->y + (WT + WB) / 2)) {
			float sign = top ? 1 : -1;
			for (float n = 0.25f; n <= 1; n += 0.25f) {
				if (!player_free(g, p->x, p->y + sign * n)) break;
				if (player_free(g, p->x + dx, p->y + sign * n) || n == 1) { p->y += sign * n; break; }
			}
		}
	} else if (dy != 0 && dx == 0 && p->y == oy) {
		float ey = p->y + dy + (dy > 0 ? WB - 0.01f : WT);
		bool l = game_wall(g, p->x + WL, ey), r = game_wall(g, p->x + WR - 0.01f, ey);
		if (l != r && !game_wall(g, p->x + (WL + WR) / 2, ey)) {
			float sign = l ? 1 : -1;
			for (float n = 0.25f; n <= 1; n += 0.25f) {
				if (!player_free(g, p->x + sign * n, p->y)) break;
				if (player_free(g, p->x + sign * n, p->y + dy) || n == 1) { p->x += sign * n; break; }
			}
		}
	}
	return p->x != ox || p->y != oy;
}

bool game_move_link(Game *g, float dx, float dy) { return move_player(g, &g->p, dx, dy); }
