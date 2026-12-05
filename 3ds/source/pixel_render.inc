/* Quantize shared edges after the camera zoom, not each sprite's origin
   before it. Integer screen edges stay away from the rasterizer's half-pixel
   ownership threshold, including when a tile meets an integer scissor. */
static float pixel_scale=-1,pixel_inverse;
static unsigned pixel_columns=400;
static void pixel_prepare(void)
{
 if(pixel_scale!=g_stereo_scale){pixel_scale=g_stereo_scale;pixel_inverse=1/pixel_scale;}
}
static float pixel_edge(float p,float centre)
{
 const float samples=centre==200?pixel_columns/400.0f:1;
 const float screen=(centre+(p-centre)*pixel_scale)*samples+.5f;
 /* ARMv6 has truncation in hardware, but floorf is a library call. */
 int edge=(int)screen;
 if(screen<edge)edge--;
 return centre+(edge/samples-centre)*pixel_inverse;
}
static bool pixel_image(C2D_Image img,const C2D_DrawParams *params,const C2D_ImageTint *tint)
{
 if(!g_composing || !g_cell_clip || params->angle!=0)return C2D_DrawImage(img,params,tint);
 const float l=params->pos.x-params->center.x,t=params->pos.y-params->center.y;
 const float right=l+fabsf(params->pos.w),bottom=t+fabsf(params->pos.h);
 const float cx=g_clip_x+g_parallax,cy=g_clip_y;
 if(l>cx+1 && right<cx+ROOM_W-1 && t>cy+1 && bottom<cy+ROOM_H-1)
  return C2D_DrawImage(img,params,tint);
 /* Interior sprites already share exact source edges and need no rounding.
    Only an edge within one screen pixel of the integer mask can disagree
    with pixel ownership at a cell boundary. */
 pixel_prepare();
 const bool xl=fabsf(l-cx)<=pixel_inverse || fabsf(l-cx-ROOM_W)<=pixel_inverse;
 const bool xr=fabsf(right-cx)<=pixel_inverse || fabsf(right-cx-ROOM_W)<=pixel_inverse;
 const bool yt=fabsf(t-cy)<=pixel_inverse || fabsf(t-cy-ROOM_H)<=pixel_inverse;
 const bool yb=fabsf(bottom-cy)<=pixel_inverse || fabsf(bottom-cy-ROOM_H)<=pixel_inverse;
 if(!xl && !xr && !yt && !yb)return C2D_DrawImage(img,params,tint);
 C2D_DrawParams p=*params;
 const float r=xr?pixel_edge(right,200):right,b=yb?pixel_edge(bottom,120):bottom;
 p.pos.x=xl?pixel_edge(l,200):l;p.pos.y=yt?pixel_edge(t,120):t;
 p.pos.w=copysignf(r-p.pos.x,p.pos.w);p.pos.h=copysignf(b-p.pos.y,p.pos.h);
 p.center.x=p.center.y=0;
 return C2D_DrawImage(img,&p,tint);
}
static bool pixel_image_at(C2D_Image img,float x,float y,float z,const C2D_ImageTint *tint,float sx,float sy)
{
 const C2D_DrawParams p={{x,y,img.subtex->width*sx,img.subtex->height*sy},{0,0},z,0};
 return pixel_image(img,&p,tint);
}
static bool pixel_rectangle(float x,float y,float z,float w,float h,u32 a,u32 b,u32 c,u32 d)
{
 if(g_composing){
  pixel_prepare();
  const float r=pixel_edge(x+w,200),bottom=pixel_edge(y+h,120);
  x=pixel_edge(x,200);y=pixel_edge(y,120);w=r-x;h=bottom-y;
 }
 return C2D_DrawRectangle(x,y,z,w,h,a,b,c,d);
}
static bool pixel_rect_solid(float x,float y,float z,float w,float h,u32 colour)
{
 return pixel_rectangle(x,y,z,w,h,colour,colour,colour,colour);
}
#define C2D_DrawImage pixel_image
#define C2D_DrawImageAt pixel_image_at
#define C2D_DrawRectangle pixel_rectangle
#define C2D_DrawRectSolid pixel_rect_solid
