#include "memory_probe.h"
#include "door_probe.h"
#ifdef __3DS__
#include <3ds.h>
#include <malloc.h>
#include <stdio.h>
#include <citro2d.h>
#if defined(DOI_MEMORY_PROBE) || defined(DOI_PERF_PROBE) || defined(DOI_SEAM_PROBE)
#include "audio.h"
#include "audiopack.h"
#include <string.h>
#endif
static FILE *log_file;
static u32 top_sp,low_sp;
static unsigned count;
#ifdef DOI_DRAW_PROBE
static unsigned objects,peak_objects,dropped;
bool __real_C2D_DrawImage(C2D_Image,const C2D_DrawParams*,const C2D_ImageTint*);
bool __wrap_C2D_DrawImage(C2D_Image i,const C2D_DrawParams *p,const C2D_ImageTint *t)
{
 objects++;bool ok=__real_C2D_DrawImage(i,p,t);dropped+=!ok;return ok;
}
bool __real_C2D_DrawRectangle(float,float,float,float,float,u32,u32,u32,u32);
bool __wrap_C2D_DrawRectangle(float x,float y,float z,float w,float h,u32 a,u32 b,u32 c,u32 d)
{
 objects++;bool ok=__real_C2D_DrawRectangle(x,y,z,w,h,a,b,c,d);dropped+=!ok;return ok;
}
#endif
void memory_probe_stack(void)
{
 u32 sp; __asm__ volatile("mov %0, sp":"=r"(sp));
 if(!low_sp || sp<low_sp)low_sp=sp;
}
void memory_probe_begin(const char *path)
{
 __asm__ volatile("mov %0, sp":"=r"(top_sp));low_sp=top_sp;
 log_file=fopen(path,"w");if(!log_file)return;
 extern u32 __stacksize__;
 fprintf(log_file,"heap=%lu linear_heap=%lu stack_setting=%lu sizeof_Game=%u\n",
   envGetHeapSize(),envGetLinearHeapSize(),__stacksize__,(unsigned)sizeof(Game));fflush(log_file);
#if defined(DOI_MEMORY_PROBE) || defined(DOI_PERF_PROBE) || defined(DOI_SEAM_PROBE)
 /* This emulator has no DSP firmware. Reserve a conservative upper bound
    for the real PCM allocations instead of profiling an artificially empty
    audio heap. This code is never part of a production run. */
 if(audio_status()!=AUDIO_OK){
  AudioPack pack;
  if(audiopack_open(&pack,"romfs:/audio.bin")){
   size_t effects=0,music=0,ambient=0;
   for(int i=0;i<pack.sfx;i++)effects+=(size_t)pack.e[i].samples*2;
   for(int t=0;t<MUS_COUNT;t++){
    int intro=audio_intro_of(t);
    size_t bytes=(size_t)pack.e[pack.sfx+t].samples*2;
    if(intro>=0)bytes+=(size_t)pack.e[pack.sfx+intro].samples*2;
    if(bytes>music)music=bytes;
   }
   const int loops[]={MUS_RAIN,MUS_WATERFALL,MUS_CLAW_MOTOR};
   for(unsigned i=0;i<sizeof loops/sizeof *loops;i++){
    size_t bytes=(size_t)pack.e[pack.sfx+loops[i]].samples*2;
    if(bytes>ambient)ambient=bytes;
   }
   size_t bytes=effects+music+ambient+128*1024;
   static void *audio_reserve;audio_reserve=linearAlloc(bytes);
   if(audio_reserve)memset(audio_reserve,0,bytes);
   fprintf(log_file,"audio_reserve=%u reserve_ok=%d\n",(unsigned)bytes,audio_reserve!=NULL);fflush(log_file);
   audiopack_close(&pack);
  }
 }
#endif
}
void memory_probe_frame(const Game *g,float commands)
{
 static int level=-99,cx=-99,cy=-99;static float peak;
 static uint32_t seed;
 if(commands>peak)peak=commands;
#ifdef DOI_DRAW_PROBE
 if(objects>peak_objects)peak_objects=objects;
 objects=0;
#endif
 if(!log_file)return;
 /* Record a changed blocked approach without writing every frame. */
 static int last_reason=-1,last_side=-1;static uint32_t last_door_tick;
 if(g->p.push>0 || g->room_invalid){
  int side=-1;const int reason=game_door_probe(g,&side);
  if(reason!=last_reason || side!=last_side || g->play_ticks-last_door_tick>=300){
   fprintf(log_file,"door level=%d cell=%d,%d pos=%.2f,%.2f floor=%d side=%d reason=%s invalid=%d\n",g->level,g->cx,g->cy,g->p.x,g->p.y,g->p.lower_floor,side,game_door_probe_name(reason),g->room_invalid);
   last_reason=reason;last_side=side;last_door_tick=g->play_ticks;
  }
 }else{last_reason=last_side=-1;}
 if(level==g->level && seed==g->seed && cx==g->cx && cy==g->cy && ++count%300){
  if(ftell(log_file)>=256*1024){fclose(log_file);log_file=NULL;}return;
 }
 level=g->level;seed=g->seed;cx=g->cx;cy=g->cy;
 struct mallinfo m=mallinfo();
 fprintf(log_file,"level=%d seed=%lu cell=%d,%d heap_used=%d heap_free=%d linear_free=%lu vram_free=%lu stack_peak=%lu cmd_peak=%.4f\n",
   level,g->seed,cx,cy,m.uordblks,m.fordblks,linearSpaceFree(),vramSpaceFree(),top_sp-low_sp,peak);
#ifdef DOI_DRAW_PROBE
 fprintf(log_file,"quads_peak=%u dropped=%u\n",peak_objects,dropped);
#endif
 fflush(log_file);
 /* Keep a hardware crash trace without allowing a long session to fill SD. */
 if(ftell(log_file)>=256*1024){fclose(log_file);log_file=NULL;}
}
#endif
