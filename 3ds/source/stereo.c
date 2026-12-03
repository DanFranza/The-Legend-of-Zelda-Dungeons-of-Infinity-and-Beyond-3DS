#include "stereo.h"
#include <math.h>
static float bounded(float v,float lo,float hi)
{
 if(!isfinite(v))return lo;
 return fmaxf(lo,fminf(hi,v));
}
float stereo_plane(bool lower,float height)
{
 return bounded(.65f+(lower?.45f:0)-bounded(height,0,96)*.0125f,.08f,1.3f);
}
float stereo_offset(int eye,float strength,float depth,float scale)
{
 if(!isfinite(scale) || scale<=0)return 0;
 return (eye<0?-1:eye>0?1:0)*2.5f*bounded(strength,0,1)*bounded(depth,0,1.3f)/scale;
}
float stereo_link_plane(const Game *g)
{
 float lower=g->p.lower_floor?1:0;
 if(g->stair_dir){
  const bool vertical=g->stair_dir-1<2;
  const float start=vertical?g->stair_start_y+LINK_ORIGIN_Y:g->stair_start_x;
  const float along=vertical?g->p.y+LINK_ORIGIN_Y:g->p.x;
  const float length=g->stair_end-start;
  const float t=fabsf(length)>.001f?bounded((along-start)/length,0,1):1;
  lower=g->stair_origin+(g->stair_lower-g->stair_origin)*t;
 }
 return stereo_plane(false,18)+lower*.45f;
}
