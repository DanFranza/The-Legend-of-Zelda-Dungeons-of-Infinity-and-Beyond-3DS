/* One scene is prepared per game tick, then drawn with two projections.
   No scene, sprite sheet or gameplay state is duplicated for the right eye. */
static int g_eye;
static float g_stereo_strength,g_stereo_scale=1,g_parallax;
static bool g_cell_clip,g_defer_lighting;
static float g_clip_x,g_clip_y,g_clip_scale,g_clip_room_x,g_clip_room_w;
static void cell_clip_apply(void)
{
 int clip[4];
 float x=g_clip_x+g_parallax,right=x+ROOM_W;
 /* At an outer room boundary, keep protruding pixels inside the room's
    lighting footprint. Internal cell masks still follow each depth. */
 if(g_eye){x=fmaxf(x,g_clip_room_x);right=fminf(right,g_clip_room_x+g_clip_room_w);}
 if(camera_scissor(x,g_clip_y,right-x,ROOM_H,g_clip_scale,clip))
  C3D_SetScissor(GPU_SCISSOR_NORMAL,clip[0],clip[1],clip[2],clip[3]);
 else C3D_SetScissor(GPU_SCISSOR_NORMAL,0,0,0,0);
}
static void depth_set(float depth)
{
 const float shift=stereo_offset(g_eye,g_stereo_strength,depth,g_stereo_scale);
 if(shift==g_parallax)return;
 C2D_Flush();g_parallax=shift;
 if(g_cell_clip)cell_clip_apply();
}
/* Reject invisible quads before filling the finite GPU vertex buffer. */
static bool draw_visible(float x,float y,float w,float h)
{
 if(!g_composing)return true;
 const float left=fminf(x,x+w),right=fmaxf(x,x+w),top=fminf(y,y+h),bottom=fmaxf(y,y+h);
 const float sx=200-200/g_stereo_scale,sy=120-120/g_stereo_scale;
 if(right<sx || left>400-sx || bottom<sy || top>240-sy)return false;
 return !g_cell_clip || !(right<g_clip_x+g_parallax || left>g_clip_x+g_parallax+ROOM_W || bottom<g_clip_y || top>g_clip_y+ROOM_H);
}
