/* Included by game.c: validate the finished scene, using Link's wall mask.
   Locks and breakable pots are ignored only while planning; their state is restored. */
enum { NAV_S=4, NAV_W=ROOM_W/NAV_S+1, NAV_H=ROOM_H/NAV_S, NAV_N=NAV_W*NAV_H, NAV_TOTAL=2*NAV_N, NAV_GOALS=ROWS*COLS+64 };
static struct {
	uint16_t cost[NAV_TOTAL], saved[NAV_TOTAL], prev[NAV_TOTAL], heap[NAV_TOTAL], pos[NAV_TOTAL];
	uint8_t walk[NAV_TOTAL];
	uint32_t dist[NAV_TOTAL];
	int count;
} nav;

static int nav_node(int x,int feet,bool lower)
{
	int u=(x+NAV_S/2)/NAV_S,v=(feet-2+NAV_S/2)/NAV_S;
	if(u<1)u=1;
	if(u>=NAV_W-1)u=NAV_W-2;
	if(v<0)v=0;
	if(v>=NAV_H)v=NAV_H-1;
	return lower*NAV_N+v*NAV_W+u;
}

static int nav_point_cost(Game *g,int at,bool holes)
{
	const bool lower=at>=NAV_N;
	const int x=(at%NAV_W)*NAV_S,feet=((at%NAV_N)/NAV_W)*NAV_S+2;
	if(x<4 || x>ROOM_W-4 || !game_floor_supports(g,x,feet,lower))return 0;
	if(!box_clear_floor(g,x,feet,&MASK_LINK_WALL,0,lower))return 0;
	/* Falling checks for plain terrain use Link's position; bridge checks
	   use his feet. Require both so a route cannot skim the lip of a pit. */
	const int a=terrain_at_floor(g,x,feet,lower),b=terrain_at_floor(g,x,feet-LINK_ORIGIN_Y,lower);
	if(a==TILE_HOLE || b==TILE_HOLE)return holes?16384:0;
	return 1;
}

static void nav_push(int at)
{
	int p=nav.pos[at];
	if(p==UINT16_MAX)p=nav.count++;
	while(p>0){
		const int parent=(p-1)/2,other=nav.heap[parent];
		if(nav.dist[other]<=nav.dist[at])break;
		nav.heap[p]=other;nav.pos[other]=p;p=parent;
	}
	nav.heap[p]=at;nav.pos[at]=p;
}

static int nav_pop(void)
{
	const int out=nav.heap[0],last=nav.heap[--nav.count];
	nav.pos[out]=UINT16_MAX;
	if(nav.count){
		int p=0;
		while(p*2+1<nav.count){
			int c=p*2+1;
			if(c+1<nav.count && nav.dist[nav.heap[c+1]]<nav.dist[nav.heap[c]])c++;
			if(nav.dist[last]<=nav.dist[nav.heap[c]])break;
			nav.heap[p]=nav.heap[c];nav.pos[nav.heap[p]]=p;p=c;
		}
		nav.heap[p]=last;nav.pos[last]=p;
	}
	return out;
}

static void nav_relax(int from,int to)
{
	if(to<0 || to>=NAV_TOTAL || !nav.cost[to])return;
	const uint32_t distance=nav.dist[from]+nav.cost[to];
	if(distance>=nav.dist[to])return;
	nav.dist[to]=distance;nav.prev[to]=from;nav_push(to);
}

static void nav_search(int root,const int stairs[MAX_INTERIOR_STAIRS][2],int ns)
{
	for(int i=0;i<NAV_TOTAL;i++){nav.dist[i]=UINT32_MAX;nav.pos[i]=nav.prev[i]=UINT16_MAX;}
	nav.count=0;
	if(!nav.cost[root])return;
	nav.dist[root]=0;nav_push(root);
	while(nav.count){
		const int at=nav_pop(),u=at%NAV_W,v=(at%NAV_N)/NAV_W;
		if(u>1)nav_relax(at,at-1);
		if(u<NAV_W-2)nav_relax(at,at+1);
		if(v>0)nav_relax(at,at-NAV_W);
		if(v<NAV_H-1)nav_relax(at,at+NAV_W);
		for(int i=0;i<ns;i++){
			if(at==stairs[i][0])nav_relax(at,stairs[i][1]);
			if(at==stairs[i][1])nav_relax(at,stairs[i][0]);
		}
	}
}

static void nav_fill_pit(Game *g,int at)
{
	const bool lower=at>=NAV_N;
	const int x=at%NAV_W*NAV_S,feet=(at%NAV_N/NAV_W)*NAV_S+2;
	for(int y=feet-8;y<=feet;y+=4)for(int px=x-4;px<=x+4;px+=4){
		if(px<16 || px>=ROOM_W-16 || y<16 || y>=ROOM_H-16)continue;
		const int tx=px/TILE,ty=y/TILE;
		if(bridge_tile(g->tiles[ty][tx])){
			if(lower && g->relief.beneath[ty][tx]==TILE_HOLE)g->relief.beneath[ty][tx]=0;
		}else if(g->tiles[ty][tx]==TILE_HOLE)g->tiles[ty][tx]=0;
	}
}

static bool nav_stair_flight(const Game *g,const RtRect *q,bool holes)
{
	const bool vertical=(q->kind-RT_STAIR_LOW_TOP)%2==0;
	const int start=vertical?q->y:q->x,end=start+(vertical?q->h:q->w);
	for(int a=start;a<=end;a+=2){
		const int x=vertical?q->x+16:a,feet=vertical?a:q->y+16;
		if(!game_floor_supports(g,x,feet,false) || !box_clear_floor(g,x,feet,&MASK_LINK_WALL,0,false) ||
		    (!holes && terrain_at_floor(g,x,feet,false)==TILE_HOLE))return false;
	}
	return true;
}

/* Open seams are alternatives, not doors at the screen midpoint. A source
   room can have several alcoves touching the same seam. Choose the lane
   reached by the actual entrance, rather than requiring a false shortcut. */
static int nav_seam(int side,int root)
{
	const bool lower=root>=NAV_N,horizontal=side%2==0;
	int best=-1,fallback=-1;uint32_t distance=UINT32_MAX;
	for(int p=24;p<(horizontal?ROOM_W:ROOM_H)-24;p+=NAV_S){
		const int at=nav_node(side==SIDE_LEFT?8:side==SIDE_RIGHT?ROOM_W-8:p,
		    side==SIDE_TOP?6:side==SIDE_BOTTOM?ROOM_H-2:p+6,lower);
		if(nav.cost[at])fallback=at;
		if(nav.cost[at] && nav.dist[at]<distance){best=at;distance=nav.dist[at];}
	}
	return best>=0?best:fallback;
}

static int nav_anchor(bool lower)
{
	/* Largest walkable region when a screen contains only open seams. */
	memset(nav.walk,0,sizeof nav.walk);
	int best=-1,size=0;
	for(int at=lower*NAV_N;at<(lower+1)*NAV_N;at++){
		if(!nav.cost[at] || nav.cost[at]>1 || nav.walk[at])continue;
		int head=0,tail=0,centre=at,near=99999;
		nav.heap[tail++]=at;nav.walk[at]=1;
		while(head<tail){
			const int q=nav.heap[head++],x=q%NAV_W,y=q%NAV_N/NAV_W;
			const int d=abs(x-NAV_W/2)+abs(y-NAV_H/2);
			if(d<near){centre=q;near=d;}
			const int adjacent[]={q-1,q+1,q-NAV_W,q+NAV_W};
			for(int k=0;k<4;k++){
				if((k==0 && x<=1)||(k==1 && x>=NAV_W-2)||(k==2 && y==0)||(k==3 && y==NAV_H-1))continue;
				const int n=adjacent[k];
				if(!nav.walk[n] && nav.cost[n]==1){nav.walk[n]=1;nav.heap[tail++]=n;}
			}
		}
		if(tail>size){size=tail;best=centre;}
	}
	return best;
}

static int nav_chest_front(int x,int y,bool lower)
{
	int best=-1,fallback=-1;uint32_t distance=UINT32_MAX;
	/* use_tile faces up and samples 14px above Link's position. His full
	   wall mask fits with feet 30..33px below the chest tile's top. */
	for(int px=x*TILE;px<(x+1)*TILE;px+=NAV_S){
		const int at=nav_node(px,y*TILE+30,lower);
		if(nav.cost[at])fallback=at;
		if(nav.cost[at] && nav.dist[at]<distance){best=at;distance=nav.dist[at];}
	}
	return best>=0?best:fallback;
}

static int nav_interaction(int x,int y,bool lower)
{
	int best=-1,fallback=-1;uint32_t distance=UINT32_MAX;
	/* Match use_tile's 14px interaction ray and Link's asymmetric wall mask.
	   A generic 20px offset overshoots a southern 16px-wide landing. */
	for(int side=0;side<5;side++)for(int p=0;p<4;p++){
		const int px=x*TILE+(side==2?-12:side==3?28:side==4?8:p*4);
		const int feet=y*TILE+(side==0?-2:side==1?30:side==4?14:6+p*4);
		const int at=nav_node(px,feet,lower);
		if(nav.cost[at])fallback=at;
		if(nav.cost[at] && nav.dist[at]<distance){best=at;distance=nav.dist[at];}
	}
	return best>=0?best:fallback;
}

static int nav_move_prop(Game *g,int x,int y,bool lower,uint8_t movable[ROWS][COLS],int root,
    const int stairs[MAX_INTERIOR_STAIRS][2],int ns,bool holes,const int *goals,int ng)
{
	const int tile=movable[y][x]?movable[y][x]:g->tiles[y][x];
	const bool pot=tile==5;
	if(tile==TILE_ALTAR_CHEST || tile==TILE_KINSTONE_CHEST_0 || tile==TILE_KINSTONE_CHEST_1)return -1;
	g->tiles[y][x]=0;
	for(int at=0;at<NAV_TOTAL;at++)nav.cost[at]=nav_point_cost(g,at,holes);
	memcpy(nav.saved,nav.cost,sizeof nav.cost);
	nav_search(root,stairs,ns);
	bool keep[NAV_GOALS];
	for(int i=0;i<ng;i++)keep[i]=nav.dist[goals[i]]!=UINT32_MAX;
	int bx=-1,by=-1,best=INT_MAX;
	const Mask chest={0,0,15,15,0,0,0,NULL};
	for(int yy=2;yy<ROWS-2;yy++)for(int xx=2;xx<COLS-2;xx++){
		if(xx==x && yy==y)continue;
		const int proximity=(abs(xx-x)+abs(yy-y))*16;
		if(proximity>=best)continue;
		const int t=g->tiles[yy][xx];
		if((t!=0 && t!=TILE_CARPET && t!=TILE_WATER && t!=TILE_SPIKES) || movable[yy][xx] ||
		    game_floor_at(g,xx*TILE+8,yy*TILE+8)!=lower || door_pot_lane(g,xx,yy,lower) ||
		    stair_prop_lane(&g->relief,xx,yy) || prison_reserved(g,xx*TILE+8,yy*TILE+8,lower) ||
		    !box_clear_floor(g,xx*TILE,yy*TILE,&chest,0,lower))continue;
		bool occupied=false;
		for(int i=0;i<MAX_ENEMIES;i++){
			const Enemy *e=&g->enemies[i];
			if(e->lower==lower && mask_overlap_rect(enemy_mask(e),e->x,e->y,
			    xx*TILE,yy*TILE,(xx+1)*TILE,(yy+1)*TILE)){occupied=true;break;}
		}
		if(occupied)continue;
		/* Test the chest already occupying its candidate square. Otherwise
		   the selected route may walk through the very chest being moved. */
		memcpy(nav.cost,nav.saved,sizeof nav.cost);
		for(int at=lower*NAV_N;!pot && at<(lower+1)*NAV_N;at++){
			const int px=at%NAV_W*NAV_S,py=at%NAV_N/NAV_W*NAV_S+2;
			if(px+8>xx*TILE && px-8<(xx+1)*TILE && py+2>yy*TILE && py-14<(yy+1)*TILE)nav.cost[at]=0;
		}
		nav_search(root,stairs,ns);
		bool connected=true;
		for(int i=0;i<ng;i++)if(keep[i] && nav.dist[goals[i]]==UINT32_MAX){connected=false;break;}
		if(!connected)continue;
		const int at=nav_chest_front(xx,yy,lower);
		if(at<0 || nav.dist[at]==UINT32_MAX)continue;
		const int score=proximity+(nav.dist[at]>=16384?10000:0);
		if(score<best){bx=xx;by=yy;best=score;}
	}
	memcpy(nav.cost,nav.saved,sizeof nav.cost);
	if(bx<0){g->tiles[y][x]=pot?0:tile;return -1;}
	g->tiles[by][bx]=pot?0:tile;
	if(g->tiles[by+1][bx]==TILE_SPIKES)g->tiles[by+1][bx]=0;
	if(pot){movable[y][x]=0;movable[by][bx]=5;}
	if(g->key_x==x && g->key_y==y){g->key_x=bx;g->key_y=by;g->key_safe_x=bx;g->key_safe_y=by+1;}
	if(g->switch_chest_x==x && g->switch_chest_y==y){g->switch_chest_x=bx;g->switch_chest_y=by;}
	if(g->switch_x==x && g->switch_y==y){g->switch_x=bx;g->switch_y=by;}
	if(g->key_pot_x==x && g->key_pot_y==y){g->key_pot_x=bx;g->key_pot_y=by;g->key_safe_x=bx;g->key_safe_y=by+1;}
	if(tile==6){
		const int cell=g->cy*DUN_GRID+g->cx,old=y*COLS+x,next=by*COLS+bx;
		uint8_t *lit=g->torch_on[cell];
		const bool burning=g->torch[y][x] || (lit[old/8]&(1u<<(old%8))) || (lit[next/8]&(1u<<(next%8)));
		lit[old/8]&=~(1u<<(old%8));
		if(burning)lit[next/8]|=1u<<(next%8);
		g->torch[by][bx]=burning;g->torch[y][x]=0;
		for(int i=0;i<g->nswitch_torches;i++)if(g->switch_torches[i]==y*COLS+x)g->switch_torches[i]=by*COLS+bx;
	}
	for(int at=0;at<NAV_TOTAL;at++)nav.cost[at]=nav_point_cost(g,at,holes);
	nav_search(root,stairs,ns);
	return nav_chest_front(bx,by,lower);
}

static int nav_goal_score(const int *goals,int ng,const int stairs[MAX_INTERIOR_STAIRS][2],int ns,bool joins)
{
	int score=0;
	for(int root=0;root<ng;root++){
		nav_search(goals[root],stairs,ns);
		for(int k=root;k<ng;k++)if((joins || (goals[k]>=NAV_N)==(goals[root]>=NAV_N)) &&
		    nav.dist[goals[k]]!=UINT32_MAX)score++;
	}
	return score;
}

static bool cell_routes(Game *g,bool repair)
{
	if(g->outside || g->tent || g->level<=0 || g->level==6 || g->level==10)return true;
	const bool requested_repair=repair;
	static int relocation_depth;
	uint8_t movable[ROWS][COLS];DunSide doors[4];bool jail_open[MAX_PRISON_JAILS];
	for(int i=0;i<g->njails;i++){
		jail_open[i]=g->jails[i].opened;
		if(g->jails[i].type==2)g->jails[i].opened=true;
	}
	memcpy(doors,g->edges,sizeof doors);
	for(int s=0;s<4;s++)if(g->secret_edge[s]>=0 && g->edges[s].n<DUN_SIDE_DOORS){
		bool lower=false;
		if(!dungeon_secret_door_info(&g->dun,g->cx,g->cy,s,NULL,&lower))continue;
		DunSide *e=&g->edges[s];int k=e->n++;e->kind=DUN_DOORS;e->pos[k]=g->secret_edge[s];e->lower[k]=lower;e->tile[k]=0;
	}
	memset(movable,0,sizeof movable);
	for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++){
		const int t=g->tiles[y][x];
		if(t==5 || t==TILE_RED_UP || t==TILE_BLUE_UP){
			movable[y][x]=t;g->tiles[y][x]=t==5?0:t+1;
		}
	}
	for(int s=0;s<4;s++)for(int k=0;k<g->edges[s].n;k++){g->edges[s].tile[k]=0;}
	int goals[NAV_GOALS],ng=0,stairs[MAX_INTERIOR_STAIRS][2],ns=0;
	for(int s=0;s<4;s++)for(int k=0;k<g->edges[s].n;k++){
		const int along=g->edges[s].pos[k];
		const int x=s==SIDE_LEFT?8:s==SIDE_RIGHT?ROOM_W-8:along;
		const int feet=s==SIDE_TOP?6:s==SIDE_BOTTOM?ROOM_H-2:along+6;
		goals[ng++]=nav_node(x,feet,g->edges[s].lower[k]);
	}
	for(int i=0;i<g->relief.nstairs;i++){
		const RtRect *q=&g->relief.stairs[i];
		const bool vertical=(q->kind-RT_STAIR_LOW_TOP)%2==0;
		const int x=q->x+(vertical?16:0),y=q->y+(vertical?0:16);
		const int ex=vertical?x:q->x+q->w,ey=vertical?q->y+q->h:y;
		if(x<8 || y<8 || ex>=ROOM_W-8 || ey>=ROOM_H-8)continue;
		if(repair && nav_stair_flight(g,q,true))for(int a=vertical?y:x;a<=(vertical?ey:ex);a+=NAV_S)
			nav_fill_pit(g,nav_node(vertical?x:a,vertical?a:y,false));
		const bool low_first=q->kind==RT_STAIR_LOW_TOP || q->kind==RT_STAIR_LOW_LEFT;
		const int first=nav_node(x,y,low_first),last=nav_node(ex,ey,!low_first);
		goals[ng++]=first;goals[ng++]=last;
		if(nav_stair_flight(g,q,false)){
			stairs[ns][0]=first;stairs[ns++][1]=last;
		}
	}
	for(int at=0;at<NAV_TOTAL;at++)nav.cost[at]=nav_point_cost(g,at,repair);
	for(int f=0;f<2;f++){
		int root=-1;
		for(int k=0;k<ng;k++)if((goals[k]>=NAV_N)==f){root=goals[k];break;}
		if(root<0){
			if(f && !g->relief.split_floor)continue;
			root=nav_anchor(f);
		}
		if(root<0)continue;
		nav_search(root,stairs,ns);
		for(int s=0;s<4;s++)if(g->edges[s].kind==DUN_OPEN){
			const int at=nav_seam(s,root);
			if(at>=0)goals[ng++]=at;
		}
	}
	/* Required interactions are destinations too. An entrance connected to
	   another entrance is insufficient if the key or crystal sits on an island. */
	const int entrances=ng;
	for(int y=1;y<ROWS-1;y++)for(int x=1;x<COLS-1;x++){
		const int t=g->tiles[y][x];
		const bool chest=t==7 || t==TILE_LARGE_CHEST || t==TILE_KEY_CHEST;
		bool torch=false;
		for(int i=0;i<g->nswitch_torches;i++)if(g->switch_torches[i]==y*COLS+x)torch=true;
		if(!chest && t!=TILE_CRYSTAL && t!=TILE_SWITCH &&
		    !torch && !(x==g->key_pot_x && y==g->key_pot_y) && !(x==g->switch_x && y==g->switch_y))continue;
		const bool lower=x==g->key_pot_x && y==g->key_pot_y?g->key_lower:prop_floor(g,x,y);
		int root=-1;
		for(int k=0;k<entrances;k++)if((goals[k]>=NAV_N)==lower){root=goals[k];break;}
		if(root<0)continue; /* This floor may be reached on another screen. */
		if(chest){
			nav_search(root,stairs,ns);
			int at=nav_chest_front(x,y,lower);
			if(repair && (at<0 || nav.dist[at]==UINT32_MAX))
				at=nav_move_prop(g,x,y,lower,movable,root,stairs,ns,repair,goals,ng);
			goals[ng++]=at>=0?at:nav_node(x*TILE+8,y*TILE+30,lower);
		}else{
			nav_search(root,stairs,ns);
			int best=nav_interaction(x,y,lower);
			if(repair && (best<0 || nav.dist[best]==UINT32_MAX))
				best=nav_move_prop(g,x,y,lower,movable,root,stairs,ns,repair,goals,ng);
			goals[ng++]=best>=0?best:nav_node(x*TILE+8,y*TILE+14,lower);
		}
	}
	/* A room without a dungeon door can be entered by a scripted teleport;
	   its own interaction checks choose that landing. */
	bool valid=true;
	unsigned floors=0;
	for(int k=0;k<ng;k++)floors|=1u<<(goals[k]>=NAV_N);
	for(int pass=0;pass<2;pass++){
		for(int at=0;at<NAV_TOTAL;at++)nav.cost[at]=(floors&(1u<<(at>=NAV_N)))?nav_point_cost(g,at,repair):0;
		bool done[NAV_GOALS]={0};valid=true;
		for(int root=0;root<ng;root++){
			if(done[root])continue;
			nav_search(goals[root],stairs,ns);done[root]=true;
			if(repair && pass==0)nav_fill_pit(g,goals[root]);
			for(int k=root;k<ng;k++){
				/* A multi-screen room may join its heights on another screen. */
				if(!g->relief.nstairs && (goals[k]>=NAV_N)!=(goals[root]>=NAV_N))continue;
				if(nav.dist[goals[k]]==UINT32_MAX){
#ifdef DOI_ROUTE_TRACE
					printf("route %d,%d f%d -> %d,%d f%d (goal %d/%d, cost %d/%d, repair%d)\n",
					    goals[root]%NAV_W*NAV_S,goals[root]%NAV_N/NAV_W*NAV_S+2,goals[root]>=NAV_N,
					    goals[k]%NAV_W*NAV_S,goals[k]%NAV_N/NAV_W*NAV_S+2,goals[k]>=NAV_N,k,ng,nav.cost[goals[root]],nav.cost[goals[k]],repair);
#endif
					valid=false;continue;
				}
				done[k]=true;
				if(repair && pass==0)for(int at=goals[k];at!=goals[root] && nav.prev[at]!=UINT16_MAX;at=nav.prev[at])nav_fill_pit(g,at);
			}
		}
		if(!repair)break;
		/* Re-evaluate repaired geometry with pits forbidden. */
		if(pass==0)repair=false;
	}
	/* A chest can be usable from the entrance while still blocking the
	   only route to a stair. Check whether removing one solid prop joins
	   the disconnected goals, then relocate it on the same floor. */
	bool relocated=false;
	if(!valid && requested_repair && relocation_depth<4 && ng){
		const int before=nav_goal_score(goals,ng,stairs,ns,g->relief.nstairs!=0);
		for(int y=1;y<ROWS-1 && !relocated;y++)for(int x=1;x<COLS-1 && !relocated;x++){
			const int tile=g->tiles[y][x];
			if(tile!=6 && tile!=7 && tile!=TILE_KEY_CHEST && tile!=TILE_CRYSTAL)continue;
			const bool lower=prop_floor(g,x,y);
			g->tiles[y][x]=0;
			for(int at=0;at<NAV_TOTAL;at++)nav.cost[at]=nav_point_cost(g,at,false);
			const bool improves=nav_goal_score(goals,ng,stairs,ns,g->relief.nstairs!=0)>before;
			g->tiles[y][x]=tile;
			int root=goals[0];
			for(int k=0;k<ng;k++)if((goals[k]>=NAV_N)==lower){root=goals[k];break;}
			if(improves)relocated=nav_move_prop(g,x,y,lower,movable,root,stairs,ns,false,goals,ng)>=0;
		}
		/* Two consecutive blockers can hide any improvement from moving
		   either alone. Reserve the second prop's square while finding a
		   placement for the first; the next bounded pass handles the second. */
		for(int a=COLS+1;a<(ROWS-1)*COLS && !relocated;a++){
			const int ax=a%COLS,ay=a/COLS,ta=g->tiles[ay][ax];
			if(!ax || ax==COLS-1 || (ta!=6 && ta!=7 && ta!=TILE_KEY_CHEST && ta!=TILE_CRYSTAL))continue;
			for(int b=a+1;b<(ROWS-1)*COLS && !relocated;b++){
				const int bx=b%COLS,by=b/COLS,tb=g->tiles[by][bx];
				if(!bx || bx==COLS-1 || (tb!=6 && tb!=7 && tb!=TILE_KEY_CHEST && tb!=TILE_CRYSTAL))continue;
				const bool lower=prop_floor(g,ax,ay);
				g->tiles[ay][ax]=g->tiles[by][bx]=0;
				for(int at=0;at<NAV_TOTAL;at++)nav.cost[at]=nav_point_cost(g,at,false);
				const bool improves=nav_goal_score(goals,ng,stairs,ns,g->relief.nstairs!=0)>before;
				g->tiles[ay][ax]=ta;
				if(improves){
					const uint8_t reserved=movable[by][bx];movable[by][bx]=tb;
					int root=goals[0];for(int k=0;k<ng;k++)if((goals[k]>=NAV_N)==lower){root=goals[k];break;}
					relocated=nav_move_prop(g,ax,ay,lower,movable,root,stairs,ns,false,goals,ng)>=0;
					movable[by][bx]=reserved;
				}
				g->tiles[by][bx]=tb;
			}
		}
	}
	memcpy(g->edges,doors,sizeof doors);
	for(int i=0;i<g->njails;i++)g->jails[i].opened=jail_open[i];
	for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)if(movable[y][x])g->tiles[y][x]=movable[y][x];
	if(relocated){relocation_depth++;valid=cell_routes(g,true);relocation_depth--;}
	return valid;
}

bool game_routes_valid(Game *g){return cell_routes(g,false);}
bool game_repair_routes(Game *g){return cell_routes(g,true);}

/* A failed repair is a generation failure, never an accepted scene. The
   caller can try another compatible source model; this routine deliberately
   does not flatten walls, replace stairs or bypass a progression gate. */
bool game_finalize_routes(Game *g)
{
	for(int attempt=0;attempt<3;attempt++){
		if(cell_routes(g,false))return true;
		if(cell_routes(g,true) && cell_routes(g,false))return true;
	}
	return cell_routes(g,false);
}
