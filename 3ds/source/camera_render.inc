/* CPU preparation is separate from drawing: rebuilding a neighbouring scene
   must never be a side effect of a draw call. Eight cells cover both rooms
   during a doorway transition, including two 2x2 source rooms. */
static struct {
	Game cells[8];
	bool used[8],valid,was_transition;
	int level,room,template_index,transform,cx,cy;
	bool tent,outside,fixed_camera;
	uint32_t seed,revision;
	CameraView view,previous,from,to;
	LightSet lights[2];int light_rooms[2],nlight_rooms;unsigned light_tick;
} scene_camera;

static uint32_t camera_revision(const Game *g)
{
	uint32_t h=2166136261u;
#define HASH_FIELD(f) do { const unsigned char *p=(const unsigned char*)&g->f;for(size_t i=0;i<sizeof g->f;i++)h=(h^p[i])*16777619u; } while(0)
	HASH_FIELD(opened);HASH_FIELD(looted);HASH_FIELD(unlocked_doors);HASH_FIELD(secret_room_taken);
	HASH_FIELD(crystal_blue);HASH_FIELD(fixed_chest_open);HASH_FIELD(sold);HASH_FIELD(torch_on);
	HASH_FIELD(key_chest_open);HASH_FIELD(altar_looted);HASH_FIELD(kinstone_taken);
	HASH_FIELD(room_runtime.generation);HASH_FIELD(room_runtime.revision);HASH_FIELD(ground_rewards);HASH_FIELD(chicken_eggs);HASH_FIELD(p.quest);HASH_FIELD(opt);HASH_FIELD(challenges);
#undef HASH_FIELD
	return h;
}

static void camera_prepare(const Game *g,const Ui *u)
{
	/* The legacy comparison draws the live cell directly. Do not construct
	   neighbouring scenes or advance gameplay to change presentation mode.
	   Finish an existing fixed-screen door scroll before switching back. */
	if(u->fixed_camera || (scene_camera.fixed_camera && g->trans.active)){
		scene_camera.fixed_camera=true;scene_camera.valid=false;
		memset(scene_camera.used,0,sizeof scene_camera.used);
		scene_camera.view=camera_fixed_view(g,u->widescreen);
		scene_camera.previous=scene_camera.view;scene_camera.was_transition=false;
		scene_camera.outside=g->outside;return;
	}
	scene_camera.fixed_camera=false;
	const CameraView target=camera_view(g,u->widescreen);
	if(g->outside){
		if(!scene_camera.outside){scene_camera.previous=target;scene_camera.was_transition=false;}
		if(g->trans.active && !scene_camera.was_transition){scene_camera.from=scene_camera.previous;scene_camera.to=target;}
		scene_camera.view=g->trans.active?camera_blend(scene_camera.from,scene_camera.to,(float)g->trans.t/g->trans.dur):target;
		scene_camera.previous=scene_camera.view;scene_camera.was_transition=g->trans.active;
		scene_camera.valid=false;scene_camera.outside=true;return;
	}
	scene_camera.outside=false;
	if(g->level<=0 || target.room<0){scene_camera.valid=false;scene_camera.view=target;return;}
	const uint32_t revision=camera_revision(g);
	const bool reset=!scene_camera.valid || scene_camera.level!=g->level || scene_camera.seed!=g->seed ||
	    scene_camera.template_index!=g->dun.template_index || scene_camera.transform!=g->dun.transform || scene_camera.tent!=g->tent;
	if(reset){memset(scene_camera.used,0,sizeof scene_camera.used);scene_camera.previous=target;scene_camera.was_transition=false;}
	if(g->trans.active && !scene_camera.was_transition){scene_camera.from=scene_camera.previous;scene_camera.to=target;}
	scene_camera.view=target;
	if(g->trans.active){
		const float t=(float)g->trans.t/g->trans.dur;
		scene_camera.view=camera_blend(scene_camera.from,scene_camera.to,t);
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
		if(cx==g->cx && cy==g->cy)game_scene_copy(s,g);
		else if(fresh || revision!=scene_camera.revision){
			if(!game_view_cell(g,cx,cy,s))continue;
		}
		if(cx!=g->cx || cy!=g->cy)game_scene_actors(g,s);
		s->trans.active=false;s->fade=0;s->stair_arrival=0;s->shake_ticks=0;
		s->p=g->p;s->p.x+=(g->cx-cx)*ROOM_W;s->p.y+=(g->cy-cy)*ROOM_H;
		scene_camera.used[slot]=true;
	}
	/* Keep Link and his light in world coordinates even in the part of
	   the previous room still visible during a doorway transition. Each
	   cell clips its own fragment of the sprite, avoiding seam cut-offs. */
	for(int i=0;i<8;i++)if(scene_camera.used[i]){
		Game *s=&scene_camera.cells[i];
		memcpy(s->jails,g->jails,sizeof g->jails);
		s->flick[0]=g->flick[0]; /* one lamp flicker across the entire room */
		s->p=g->p;s->p.x+=(g->cx-s->cx)*ROOM_W;s->p.y+=(g->cy-s->cy)*ROOM_H;
		s->stair_dir=g->stair_dir;s->stair_origin=g->stair_origin;s->stair_lower=g->stair_lower;
		s->stair_start_x=g->stair_start_x+(g->cx-s->cx)*ROOM_W;
		s->stair_start_y=g->stair_start_y+(g->cy-s->cy)*ROOM_H;
		s->stair_end=g->stair_end+(g->stair_dir-1<2?(g->cy-s->cy)*ROOM_H:(g->cx-s->cx)*ROOM_W);
		s->carry_bomb=g->carry_bomb;s->carry_shot=g->carry_shot;s->carry_chicken=g->carry_chicken;
		s->hinox_throw_anim=g->hinox_throw_anim;s->chicken_throw_anim=g->chicken_throw_anim;
	}
	scene_camera.cx=g->cx;scene_camera.cy=g->cy;
	scene_camera.level=g->level;scene_camera.seed=g->seed;scene_camera.room=target.room;
	scene_camera.template_index=g->dun.template_index;scene_camera.transform=g->dun.transform;scene_camera.tent=g->tent;
	scene_camera.revision=revision;scene_camera.valid=true;scene_camera.was_transition=g->trans.active;
	scene_camera.previous=scene_camera.view;
}

/* GameMaker stores Lights_Pos/RGB per logical room, not per 256px storage
   cell. Reconstruct that field once per frame and keep neighbouring rooms
   separate during doorway transitions. */
static bool camera_lights(const Game *g,LightSet *out,int *ox,int *oy)
{
#ifdef DOI_LIGHT_LOCAL_PROBE
 return false; /* diagnostic reference: the former cell-local lighting */
#endif
 if(!scene_camera.valid || g->outside)return false;
 const int room=g->dun.map[g->cy][g->cx];
 if(room<0)return false;
 if(scene_camera.light_tick!=g_tick){scene_camera.light_tick=g_tick;scene_camera.nlight_rooms=0;}
 int group=0;
 while(group<scene_camera.nlight_rooms && scene_camera.light_rooms[group]!=room)group++;
 if(group==scene_camera.nlight_rooms){
  if(group==2)return false;
  scene_camera.light_rooms[group]=room;scene_camera.nlight_rooms++;
  LightSet *field=&scene_camera.lights[group];light_clear(field);
  const DunRoom *r=&g->dun.rooms[room];
  static LightSet cell;
  /* Current actors/projectiles get priority if the source's 48-light cap is
     reached. A snapshot of Link's lamp must not be added once per cell. */
  for(int pass=0;pass<2;pass++)for(int i=0;i<8;i++)if(scene_camera.used[i]){
   const Game *s=&scene_camera.cells[i];
   if(s->dun.map[s->cy][s->cx]!=room || ((s->cx==scene_camera.cx && s->cy==scene_camera.cy)!=(pass==0)))continue;
   game_lights(s,&cell);
   light_merge(field,&cell,(s->cx-r->gx)*ROOM_W,(s->cy-r->gy)*ROOM_H);
  }
 }
 const DunRoom *r=&g->dun.rooms[room];
 *ox=(g->cx-r->gx)*ROOM_W;*oy=(g->cy-r->gy)*ROOM_H;
 *out=scene_camera.lights[group];return true;
}

static void draw_camera_world(const Game *g)
{
	g_composing=true;
	CameraView c=scene_camera.view;
	if(scene_camera.valid && g->shake_ticks){
		const unsigned jitter=g_tick*2654435761u;
		c.x-=g->shake_amount*((int)((jitter>>16)&255)-127)/128;
		c.y-=g->shake_amount*((int)((jitter>>24)&255)-127)/128;
	}
	if(!scene_camera.valid){
		g_camx=(VIEW_W-c.w)*.5f-c.x;g_camy=(VIEW_H-c.h)*.5f-c.y;
		if(scene_camera.fixed_camera){
			/* One viewport mask, independent of depth: bypass the assembly
			   and per-cell scissors being compared in this diagnostic mode. */
			int clip[4];
			if(camera_scissor_columns(BASE_OX+g_camx,BASE_OY+g_camy,c.w,c.h,c.scale,g_screen_columns,clip)){
				C2D_Flush();C3D_SetScissor(GPU_SCISSOR_NORMAL,clip[0],clip[1],clip[2],clip[3]);
			}
		}
		draw_world(g);
	}
	else {
		/* The current cell is already cached above. Draw that slot last;
		   a ninth full Game snapshot only duplicated its 89 KiB. */
		for(int pass=0;pass<(g_eye?6:2);pass++)for(int i=0;i<8;i++){
			if(!scene_camera.used[i])continue;
			const Game *s=&scene_camera.cells[i];
			if((s->cx==g->cx && s->cy==g->cy)!=((pass&1)!=0))continue;
			g_camx=s->cx*256-c.x+(VIEW_W-c.w)*.5f;
			g_camy=s->cy*256-c.y+(VIEW_H-c.h)*.5f;g_shx=g_shy=0;
			const float edge_shift=stereo_offset_profile(g_eye,g_stereo_strength,1.3f,c.scale,g_strong_3d);
			if(BASE_OX+g_camx+ROOM_W+fabsf(edge_shift)<0 || BASE_OX+g_camx-fabsf(edge_shift)>TOP_W ||
			    BASE_OY+g_camy+ROOM_H<0 || BASE_OY+g_camy>TOP_H)continue;
			g_preview=false;
			int clip[4];
			if(!camera_scissor_columns(BASE_OX+g_camx-fabsf(edge_shift),BASE_OY+g_camy,ROOM_W+2*fabsf(edge_shift),ROOM_H,c.scale,g_screen_columns,clip))continue;
			g_cell_clip=true;g_clip_x=BASE_OX+g_camx;g_clip_y=BASE_OY+g_camy;g_clip_scale=c.scale;
			const DunRoom *room=&s->dun.rooms[s->dun.map[s->cy][s->cx]];
			g_clip_room_x=BASE_OX+g_camx+(room->gx-s->cx)*ROOM_W;
			g_clip_room_w=room->gw*ROOM_W;
			cell_clip_apply();
			/* Light the fully assembled stereo scene after every world cell.
			   A later cell must not paint an unlit parallax strip over it. */
			g_defer_lighting=g_eye && pass<2;
			if(pass<2)draw_world(s);
			else if(pass<4)dark_draw(s);
			else {depth_set(stereo_link_plane(s));draw_chest_reveal(s);depth_set(0);}
		}
	}
	depth_set(0);g_cell_clip=g_defer_lighting=false;
	C2D_Flush();C3D_SetScissor(GPU_SCISSOR_DISABLE,0,0,0,0);g_clip_valid=false;
	g_camx=g_camy=g_shx=g_shy=0;g_preview=g_composing=false;
	/* Screen overlays belong to the viewport, never to an individual cell. */
	if(scene_camera.valid || scene_camera.fixed_camera){
		if(g->boss.alive){
			/* The direct world has already faded. Match a bar drawn before
			   that black overlay by attenuating its RGB, keeping its alpha. */
			const float shade=scene_camera.fixed_camera?
			    (1-fmaxf(0,fminf(1,g->fade)))*(1-g->stair_arrival/24.0f):1;
			C2D_DrawRectSolid(BASE_OX+68,BASE_OY+(VIEW_H-c.h)*.5f+4,0,120,5,C2D_Color32(40*shade,0,0,220));
			C2D_DrawRectSolid(BASE_OX+68,BASE_OY+(VIEW_H-c.h)*.5f+4,0,120*game_boss_health(g),5,C2D_Color32(220*shade,40*shade,40*shade,255));
		}
		const float x=BASE_OX+(VIEW_W-c.w)*.5f;
		if(scene_camera.valid && g->fade>0)C2D_DrawRectSolid(x,BASE_OY+(VIEW_H-c.h)*.5f,0,c.w,c.h,C2D_Color32(0,0,0,255*fminf(1,g->fade)));
		if(scene_camera.valid && g->stair_arrival)C2D_DrawRectSolid(x,BASE_OY+(VIEW_H-c.h)*.5f,0,c.w,c.h,C2D_Color32(0,0,0,255*g->stair_arrival/24));
	}
}
