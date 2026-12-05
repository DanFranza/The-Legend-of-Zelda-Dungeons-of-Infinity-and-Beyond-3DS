"""Exercise actual display mode transitions with a bounded GPU allocator."""
import unittest
from test_render import run_c


class DisplayTest(unittest.TestCase):
    def test_modes_release_before_reallocate_and_fall_back_on_failure(self):
        run_c(r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
enum {GFX_TOP,GFX_LEFT=0,GFX_RIGHT=1};
typedef struct {int width,height,side;size_t bytes;} C3D_RenderTarget;
static size_t bytes,peak,linear_free=8u*1024*1024,vram_limit=6u*1024*1024;
static int live,allocations,deletions,mode_changes,fail_call,fail_call2,hardware_mode;
static bool in_frame,previous_gpu_busy;
static size_t linearSpaceFree(void){return linear_free;}
static size_t vramSpaceFree(void){return vram_limit-bytes;}
static void gfxSet3D(bool enable){assert(!in_frame && !previous_gpu_busy);hardware_mode=enable?2:0;mode_changes++;}
static void gfxSetWide(bool enable){assert(!in_frame && !previous_gpu_busy);hardware_mode=enable?1:0;mode_changes++;}
static C3D_RenderTarget *C2D_CreateScreenTarget(int screen,int side){
 assert(!in_frame && !previous_gpu_busy && screen==GFX_TOP);
 allocations++;
 if(allocations==fail_call || allocations==fail_call2)return NULL;
 size_t required=240u*(hardware_mode==1?800:400)*6;
 if(required>vramSpaceFree())return NULL;
 C3D_RenderTarget *t=calloc(1,sizeof *t);assert(t);
 *t=(C3D_RenderTarget){240,hardware_mode==1?800:400,side,required};
 bytes+=required;if(bytes>peak)peak=bytes;live++;
 assert(bytes<=240u*800*6 && live<=2);return t;
}
static void C3D_RenderTargetDelete(C3D_RenderTarget *t){
 assert(!in_frame && t);previous_gpu_busy=false;
 bytes-=t->bytes;live--;deletions++;free(t);
}
#include "display_render.inc"
static void matches(TopDisplay *d,DisplayMode mode){
 assert(d->top && d->mode==mode && hardware_mode==(int)mode);
 assert(d->top->width==240 && d->top->height==(mode==DISPLAY_HIRES?800:400));
 assert(live==(mode==DISPLAY_STEREO?2:1));
 assert((d->right!=NULL)==(mode==DISPLAY_STEREO));
 if(d->right)assert(d->right->height==400 && d->right->side==GFX_RIGHT);
 assert(bytes==(size_t)(mode==DISPLAY_STANDARD?576000:1152000));
}
static void prepare(TopDisplay *d,int mode){
 assert(display_prepare(d,mode==DISPLAY_HIRES,mode==DISPLAY_STEREO,true));matches(d,mode);
}
int main(void){
 TopDisplay d={0};prepare(&d,DISPLAY_STANDARD);
 for(int i=0;i<1000;i++)for(int from=0;from<3;from++)for(int to=0;to<3;to++){
  prepare(&d,from);previous_gpu_busy=true;
  int old_allocations=allocations,old_changes=mode_changes;
  prepare(&d,to);
  if(from==to){assert(previous_gpu_busy && allocations==old_allocations && mode_changes==old_changes);previous_gpu_busy=false;}
  else assert(!previous_gpu_busy);
 }
 assert(peak==1152000);
 /* Stereo has priority over a simultaneously enabled high-resolution option. */
 assert(display_prepare(&d,true,true,true));matches(&d,DISPLAY_STEREO);
 /* Old 2DS cannot use 800px. */
 assert(display_prepare(&d,true,false,false));matches(&d,DISPLAY_STANDARD);
 /* Low linear or VRAM reserve skips the upgrade but retains a live 400px target. */
 linear_free=4u*1024*1024-1;
 assert(display_prepare(&d,true,false,true));matches(&d,DISPLAY_STANDARD);assert(d.hires_failed);
 int old=allocations;linear_free=8u*1024*1024;
 assert(display_prepare(&d,true,false,true));assert(allocations==old);
 prepare(&d,DISPLAY_STANDARD);prepare(&d,DISPLAY_HIRES);
 prepare(&d,DISPLAY_STANDARD);vram_limit=1152000+256u*1024-1;
 assert(display_prepare(&d,false,true,true));matches(&d,DISPLAY_STANDARD);assert(d.stereo_failed);
 vram_limit=6u*1024*1024;prepare(&d,DISPLAY_STANDARD);prepare(&d,DISPLAY_STEREO);
 /* Failure of first target, second stereo target, or recovery target cleans up. */
 for(int failed=1;failed<=2;failed++){
  prepare(&d,DISPLAY_STANDARD);fail_call=allocations+failed;
  assert(display_prepare(&d,false,true,true));matches(&d,DISPLAY_STANDARD);assert(d.stereo_failed);
  old=allocations;assert(display_prepare(&d,false,true,true));assert(old==allocations);
  fail_call=0;prepare(&d,DISPLAY_STANDARD);
 }
 fail_call=allocations+1;assert(display_prepare(&d,true,false,true));matches(&d,DISPLAY_STANDARD);assert(d.hires_failed);
 fail_call=0;prepare(&d,DISPLAY_STANDARD);
 fail_call=allocations+1;fail_call2=allocations+2;
 assert(!display_prepare(&d,true,false,true));
 assert(d.hires_failed && d.mode==DISPLAY_STANDARD && !d.top && !d.right && !live && !bytes);
 fail_call=fail_call2=0;prepare(&d,DISPLAY_STANDARD);
 display_release(&d);assert(bytes==0 && live==0);
 fail_call=allocations+1;assert(!display_prepare(&d,false,false,true));assert(!d.top && !d.right && !bytes);
 fail_call=0;prepare(&d,DISPLAY_STANDARD);display_release(&d);
 assert(!live && !bytes && deletions>12000);
 return 0;
}
''')
