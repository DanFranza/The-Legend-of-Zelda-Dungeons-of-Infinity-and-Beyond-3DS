/* One scene is prepared per game tick, then drawn with two projections.
   No scene, sprite sheet or gameplay state is duplicated for the right eye. */
static int g_eye;
static unsigned g_screen_columns=400;
static bool g_strong_3d;
static float g_stereo_strength,g_stereo_scale=1,g_parallax;
static bool g_cell_clip,g_defer_lighting,g_clip_valid;
static int g_applied_clip[4];
static float g_clip_x,g_clip_y,g_clip_scale,g_clip_room_x,g_clip_room_w;
static void cell_clip_apply(void)
{
 int clip[4];
 float x=g_clip_x+g_parallax,right=x+ROOM_W;
 /* At an outer room boundary, keep protruding pixels inside the room's
    lighting footprint. Internal cell masks still follow each depth. */
 if(g_eye){x=fmaxf(x,g_clip_room_x);right=fminf(right,g_clip_room_x+g_clip_room_w);}
 if(!camera_scissor_columns(x,g_clip_y,right-x,ROOM_H,g_clip_scale,g_screen_columns,clip))memset(clip,0,sizeof clip);
 /* Parallax changes vertex positions on the CPU. Flush only if it also
    changes the integer GPU scissor, not for every tile/actor depth. */
 if(!g_clip_valid || memcmp(clip,g_applied_clip,sizeof clip)){
  C2D_Flush();
  C3D_SetScissor(GPU_SCISSOR_NORMAL,clip[0],clip[1],clip[2],clip[3]);
  memcpy(g_applied_clip,clip,sizeof clip);g_clip_valid=true;
 }
}
static void depth_set(float depth)
{
 if(!g_eye){g_parallax=0;return;}
 const float shift=stereo_offset_profile(g_eye,g_stereo_strength,depth,g_stereo_scale,g_strong_3d);
 if(shift==g_parallax)return;
 g_parallax=shift;
 if(g_cell_clip)cell_clip_apply();
}
/* Reject invisible quads before filling the finite GPU vertex buffer. */
static bool draw_visible(float x,float y,float w,float h)
{
 if(!g_composing)return true;
 const float left=w<0?x+w:x,right=w<0?x:x+w,top=h<0?y+h:y,bottom=h<0?y:y+h;
 /* The viewport is shared by every tile and both eyes; avoid two divisions
    for every visibility query in a scrolling room. */
 static float scale=-1,sx,sy;
 if(scale!=g_stereo_scale){scale=g_stereo_scale;sx=200-200/scale;sy=120-120/scale;}
 if(right<sx || left>400-sx || bottom<sy || top>240-sy)return false;
 return !g_cell_clip || !(right<g_clip_x+g_parallax || left>g_clip_x+g_parallax+ROOM_W || bottom<g_clip_y || top>g_clip_y+ROOM_H);
}
