"""Run actual audio requests with controlled NDSP, time and allocation failures."""
import subprocess
import tempfile
import unittest
from pathlib import Path

SOURCE=Path(__file__).resolve().parents[1]/'source'

STUB=r'''
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef uint64_t u64;
typedef struct {const int16_t *data_vaddr;uint32_t nsamples;int status;bool looping;} ndspWaveBuf;
#define NDSP_OUTPUT_STEREO 1
#define NDSP_INTERP_LINEAR 1
#define NDSP_FORMAT_MONO_PCM16 1
#define NDSP_WBUF_DONE 1
#define R_FAILED(v) ((v)<0)
#define ndspInit() 0
#define ndspExit() ((void)0)
#define ndspSetOutputMode(...) ((void)0)
#define ndspChnSetMix(...) ((void)0)
#define ndspChnReset(...) ((void)0)
#define ndspChnSetInterp(...) ((void)0)
#define ndspChnSetFormat(...) ((void)0)
#define ndspChnIsPlaying(...) false
#define ndspChnWaveBufClear(...) ((void)0)
#define ndspChnSetRate(...) ((void)0)
#define ndspChnWaveBufAdd(...) ((void)0)
#define DSP_FlushDataCache(...) ((void)0)
void *linearAlloc(size_t bytes);
void linearFree(void *p);
u64 osGetTime(void);
'''


class AudioRetryTest(unittest.TestCase):
    def test_oom_and_io_backoff_then_resume(self):
        code=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "audio.c"
static unsigned allocations,reads;
static bool oom=true,io_fail;
static u64 clock_ms;
u64 osGetTime(void){return clock_ms;}
void *linearAlloc(size_t n){allocations++;return oom?NULL:malloc(n);}
void linearFree(void *p){free(p);}
bool audiopack_open(AudioPack *p,const char *path){(void)p;(void)path;return false;}
void audiopack_close(AudioPack *p){(void)p;}
bool audiopack_read(const AudioPack *p,int i,int16_t *out){(void)p;(void)i;(void)out;reads++;return !io_fail;}
int sfx_synth(int id,int16_t *out){(void)id;(void)out;return 0;}
int main(void){
 g_ready=true;g_has_pack=true;g_pack.sfx=SFX_COUNT;g_pack.music=MUS_COUNT;
 for(int i=0;i<MUS_COUNT;i++){g_pack.e[SFX_COUNT+i].samples=100;g_pack.e[SFX_COUNT+i].rate=22050;}
 for(int i=0;i<60;i++)audio_music(MUS_DUNGEON1);
 assert(allocations==1 && g_track==MUS_NONE);
 audio_music(MUS_DUNGEON2);assert(allocations==2); /* new request is immediate */
 clock_ms=1999;audio_music(MUS_DUNGEON2);assert(allocations==2);
 clock_ms=2000;oom=false;audio_music(MUS_DUNGEON2);assert(allocations==3 && g_track==MUS_DUNGEON2);
 audio_music(MUS_DUNGEON2);assert(allocations==3);
 io_fail=true;audio_music(MUS_DUNGEON3);unsigned failed=allocations,read_failed=reads;
 for(int i=0;i<60;i++)audio_music(MUS_DUNGEON3);
 assert(allocations==failed && reads==read_failed);
 clock_ms+=2000;io_fail=false;audio_music(MUS_DUNGEON3);assert(g_track==MUS_DUNGEON3);
 oom=true;for(int i=0;i<60;i++)audio_loop(MUS_WATERFALL);
 failed=allocations;assert(g_loop_track==MUS_NONE);
 for(int i=0;i<60;i++){audio_loop(MUS_WATERFALL);}
 assert(allocations==failed);
 clock_ms+=2000;oom=false;audio_loop(MUS_WATERFALL);assert(g_loop_track==MUS_WATERFALL && allocations==failed+1);
 audio_loop_release();io_fail=true;audio_loop(MUS_RAIN);failed=allocations;
 for(int i=0;i<60;i++){audio_loop(MUS_RAIN);}
 assert(allocations==failed);
 clock_ms+=2000;io_fail=false;audio_loop(MUS_RAIN);assert(g_loop_track==MUS_RAIN);
 oom=true;audio_music(MUS_DUNGEON1);failed=allocations;
 audio_music(MUS_NONE);audio_music(MUS_DUNGEON1);assert(allocations==failed+1);
 audio_loop(MUS_WATERFALL);failed=allocations;
 audio_loop(MUS_NONE);audio_loop(MUS_WATERFALL);assert(allocations==failed+1);
 stop_music();audio_loop_release();g_ready=false;
 puts("Audio retry: unchanged requests are bounded, different tracks are immediate, memory/IO recovery resumes OK");
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);(p/'3ds.h').write_text(STUB);(p/'fixture.c').write_text(code)
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-Wno-unused-variable','-I',str(p),'-I',str(SOURCE),str(p/'fixture.c'),'-o',str(p/'fixture')],check=True)
            subprocess.run([str(p/'fixture')],check=True)
