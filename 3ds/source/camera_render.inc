/* CPU preparation is separate from drawing: rebuilding a neighbouring scene
   must never be a side effect of a draw call. Eight cells cover both rooms
   during a doorway transition, including two 2x2 source rooms. */
static struct {
	Game cells[8],current;
	bool used[8],valid,was_transition;
	int level,room,template_index,transform;
	bool tent;
	uint32_t seed,revision;
	CameraView view,previous,from,to;
} scene_camera;

static uint32_t camera_revision(const Game *g)
{
	uint32_t h=2166136261u;
#define HASH_FIELD(f) do { const unsigned char *p=(const unsigned char*)&g->f;for(size_t i=0;i<sizeof g->f;i++)h=(h^p[i])*16777619u; } while(0)
	HASH_FIELD(opened);HASH_FIELD(looted);HASH_FIELD(unlocked_doors);HASH_FIELD(secret_room_taken);
	HASH_FIELD(crystal_blue);HASH_FIELD(fixed_chest_open);HASH_FIELD(sold);HASH_FIELD(torch_on);
	HASH_FIELD(key_chest_open);HASH_FIELD(altar_looted);HASH_FIELD(kinstone_taken);
	HASH_FIELD(ground_rewards);HASH_FIELD(chicken_eggs);HASH_FIELD(p.quest);HASH_FIELD(opt);HASH_FIELD(challenges);
#undef HASH_FIELD
	return h;
}

static void camera_prepare(const Game *g,const Ui *u)
{
	const CameraView target=camera_view(g,u->widescreen);
	if(g->outside || g->level<=0 || target.room<0){scene_camera.valid=false;scene_camera.view=target;return;}
	const uint32_t revision=camera_revision(g);
	const bool reset=!scene_camera.valid || scene_camera.level!=g->level || scene_camera.seed!=g->seed ||
	    scene_camera.template_index!=g->dun.template_index || scene_camera.transform!=g->dun.transform || scene_camera.tent!=g->tent;
	if(reset){memset(scene_camera.used,0,sizeof scene_camera.used);scene_camera.previous=target;scene_camera.was_transition=false;}
	if(g->trans.active && !scene_camera.was_transition){scene_camera.from=scene_camera.previous;scene_camera.to=target;}
	scene_camera.view=target;
	if(g->trans.active){
		const float t=(float)g->trans.t/g->trans.dur;
		scene_camera.view.x=scene_camera.from.x+(scene_camera.to.x-scene_camera.from.x)*t;
		scene_camera.view.y=scene_camera.from.y+(scene_camera.to.y-scene_camera.from.y)*t;
	}
	/* Keep only the current room once a doorway transition has finished. */
	if(!g->trans.active)for(int i=0;i<8;i++)if(scene_camera.used[i] &&
	    g->dun.map[scene_camera.cells[i].cy][scene_camera.cells[i].cx]!=target.room)scene_camera.used[i]=false;
	const DunRoom *r=&g->dun.rooms[target.room];
	for(int cy=r->gy;cy<r->gy+r->gh;cy++)for(int cx=r->gx;cx<r->gx+r->gw;cx++){
		int slot=-1;
		for(int i=0;i<8;i++)if(scene_camera.used[i] && scene_camera.cells[i].cx==cx && scene_camera.cells[i].cy==cy){slot=i;break;}
		bool fresh=slot<0;
		if(fresh)for(int i=0;i<8;i++)if(!scene_camera.used[i]){slot=i;break;}
		if(slot<0)continue;
		Game *s=&scene_camera.cells[slot];
		if(cx==g->cx && cy==g->cy)*s=*g;
		else if(fresh || revision!=scene_camera.revision){
			if(!game_view_cell(g,cx,cy,s))continue;
		}
		s->trans.active=false;s->fade=0;s->stair_arrival=0;s->shake_ticks=0;
		s->p=g->p;s->p.x+=(g->cx-cx)*ROOM_W;s->p.y+=(g->cy-cy)*ROOM_H;
		scene_camera.used[slot]=true;
	}
	/* Keep Link and his light in world coordinates even in the part of
	   the previous room still visible during a doorway transition. Each
	   cell clips its own fragment of the sprite, avoiding seam cut-offs. */
	for(int i=0;i<8;i++)if(scene_camera.used[i]){
		Game *s=&scene_camera.cells[i];
		s->p=g->p;s->p.x+=(g->cx-s->cx)*ROOM_W;s->p.y+=(g->cy-s->cy)*ROOM_H;
		s->carry_bomb=g->carry_bomb;s->carry_shot=g->carry_shot;s->carry_chicken=g->carry_chicken;
		s->hinox_throw_anim=g->hinox_throw_anim;s->chicken_throw_anim=g->chicken_throw_anim;
	}
	scene_camera.current=*g;scene_camera.current.trans.active=false;scene_camera.current.shake_ticks=0;
	scene_camera.current.fade=0;scene_camera.current.stair_arrival=0;
	scene_camera.level=g->level;scene_camera.seed=g->seed;scene_camera.room=target.room;
	scene_camera.template_index=g->dun.template_index;scene_camera.transform=g->dun.transform;scene_camera.tent=g->tent;
	scene_camera.revision=revision;scene_camera.valid=true;scene_camera.was_transition=g->trans.active;
	scene_camera.previous=scene_camera.view;
}

static void draw_camera_world(const Game *g)
{
	g_tick++;g_composing=true;
	CameraView c=scene_camera.view;
	if(scene_camera.valid && g->shake_ticks){
		const unsigned jitter=g_tick*2654435761u;
		c.x-=g->shake_amount*((int)((jitter>>16)&255)-127)/128;
		c.y-=g->shake_amount*((int)((jitter>>24)&255)-127)/128;
	}
	if(!scene_camera.valid){g_camx=g_camy=0;draw_world(g);}
	else {
		for(int pass=0;pass<2;pass++)for(int i=0;i<(pass?1:8);i++){
			if(!pass && !scene_camera.used[i])continue;
			const Game *s=pass?&scene_camera.current:&scene_camera.cells[i];
			if(!pass && s->cx==g->cx && s->cy==g->cy)continue;
			g_camx=s->cx*256-c.x+(VIEW_W-c.w)*.5f;
			g_camy=s->cy*256-c.y;g_shx=g_shy=0;
			if(BASE_OX+g_camx+ROOM_W<0 || BASE_OX+g_camx>TOP_W ||
			    BASE_OY+g_camy+ROOM_H<0 || BASE_OY+g_camy>TOP_H)continue;
			g_preview=false;
			int clip[4];
			if(!camera_scissor(BASE_OX+g_camx,BASE_OY+g_camy,ROOM_W,ROOM_H,c.scale,clip))continue;
			C2D_Flush();
			C3D_SetScissor(GPU_SCISSOR_NORMAL,clip[0],clip[1],clip[2],clip[3]);
			draw_world(s);
		}
	}
	C2D_Flush();C3D_SetScissor(GPU_SCISSOR_DISABLE,0,0,0,0);
	g_camx=g_camy=g_shx=g_shy=0;g_preview=g_composing=false;
	/* Screen overlays belong to the viewport, never to an individual cell. */
	if(scene_camera.valid){
		if(g->boss.alive){
			C2D_DrawRectSolid(BASE_OX+68,BASE_OY+4,0,120,5,C2D_Color32(40,0,0,220));
			C2D_DrawRectSolid(BASE_OX+68,BASE_OY+4,0,120*game_boss_health(g),5,C2D_Color32(220,40,40,255));
		}
		const float x=BASE_OX+(VIEW_W-c.w)*.5f;
		if(g->fade>0)C2D_DrawRectSolid(x,BASE_OY,0,c.w,VIEW_H,C2D_Color32(0,0,0,255*fminf(1,g->fade)));
		if(g->stair_arrival)C2D_DrawRectSolid(x,BASE_OY,0,c.w,VIEW_H,C2D_Color32(0,0,0,255*g->stair_arrival/24));
	}
}
