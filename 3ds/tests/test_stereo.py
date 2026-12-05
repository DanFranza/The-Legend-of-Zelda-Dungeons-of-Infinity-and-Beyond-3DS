import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent

class StereoTest(unittest.TestCase):
    def test_strong_profile_preserves_normal_and_bounds_separation(self):
        code = r'''
#include "stereo.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <string.h>
static Game game,unchanged;
static void eq(float a,float b){assert(fabsf(a-b)<.00001f);}
int main(void){
 const float scales[]={.875f,1,225.f/224,1.5625f,4};
 for(unsigned si=0;si<sizeof scales/sizeof *scales;si++){
  float scale=scales[si];
  for(int strength=0;strength<=100;strength++)for(int depth=0;depth<=130;depth++){
   const float s=strength/100.f,d=depth/100.f;
   float old=stereo_offset(1,s,d,scale);
   eq(stereo_offset_profile(1,s,d,scale,false),old);
   float strong=stereo_offset_profile(1,s,d,scale,true);
   eq(strong,-stereo_offset_profile(-1,s,d,scale,true));
   eq(strong*scale,fminf(5,old*scale*1.7f));
   assert(strong>=old-.00001f && strong*scale<=5.00001f);
   eq(stereo_offset_profile(0,s,d,scale,true),0);
  }
  eq(stereo_offset_profile(1,1,1.3f,scale,true)*scale,5);
  eq(stereo_offset_profile(1,1,0,scale,true),0);
  eq(stereo_offset_profile(1,0,1.3f,scale,true),0);
  eq(stereo_offset_profile(1,2,2,scale,true)*scale,5);
  eq(stereo_offset_profile(1,-1,1,scale,true),0);
  eq(stereo_offset_profile(1,1,-1,scale,true),0);
  eq(stereo_offset_profile(1,NAN,1,scale,true),0);
  eq(stereo_offset_profile(1,1,NAN,scale,true),0);
  eq(stereo_offset_profile(1,INFINITY,1,scale,true),0);
 }
 eq(stereo_offset_profile(1,1,1,0,true),0);
 eq(stereo_offset_profile(1,1,1,-1,true),0);
 eq(stereo_offset_profile(1,1,1,NAN,true),0);
 eq(stereo_offset_profile(1,1,1,INFINITY,true),0);
 assert(isfinite(stereo_offset_profile(1,1,1,FLT_MIN/1000,true)));
 for(int dir=0;dir<4;dir++)for(int from=0;from<2;from++){
  game=(Game){0};game.stair_dir=dir+1;game.stair_origin=from;game.stair_lower=!from;
  game.stair_start_x=50;game.stair_start_y=50-LINK_ORIGIN_Y;
  game.stair_end=(dir==DIR_UP||dir==DIR_LEFT)?18:82;
  float previous=stereo_offset_profile(1,1,stereo_plane(from,18),1,true);
  for(int step=0;step<=32;step++){
   const float along=50+(game.stair_end-50)*step/32;
   game.p.x=along;game.p.y=along-LINK_ORIGIN_Y;unchanged=game;
   const float depth=stereo_link_plane(&game);
   const float shift=stereo_offset_profile(1,1,depth,1,true);
   if(!step)eq(shift,stereo_offset_profile(1,1,stereo_plane(from,18),1,true));
   if(step==32)eq(shift,stereo_offset_profile(1,1,stereo_plane(!from,18),1,true));
   assert(fabsf(shift-previous)<.061f);
   if(step)assert(from?shift<=previous:shift>=previous);
   previous=shift;assert(!memcmp(&game,&unchanged,sizeof game));
  }
 }
 float normal_gap=stereo_offset(1,1,stereo_plane(true,0),1)-stereo_offset(1,1,stereo_plane(false,0),1);
 float strong_gap=stereo_offset_profile(1,1,stereo_plane(true,0),1,true)-stereo_offset_profile(1,1,stereo_plane(false,0),1,true);
 eq(strong_gap,1.7f*normal_gap);assert(strong_gap>normal_gap);
 return 0;
}
'''
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)
            (path / 'test.c').write_text(code)
            subprocess.run(['cc','-Wall','-Wextra','-Werror','-I',str(source),str(path / 'test.c'),str(source / 'stereo.c'),'-lm','-o',str(path / 'test')],check=True)
            subprocess.run([str(path / 'test')],check=True)

    def test_depths_and_staircases(self):
        code = r'''
#include "stereo.h"
#include <assert.h>
#include <math.h>
static Game g;
static void eq(float a,float b){assert(fabsf(a-b)<.00001f);}
int main(void){
 assert(stereo_plane(true,0)>stereo_plane(false,0));
 assert(stereo_plane(false,0)>stereo_plane(false,18));
 for(int i=0;i<=100;i++){
  const float strength=i/100.f;
  float x=stereo_offset(-1,strength,1,1);
  eq(x,-stereo_offset(1,strength,1,1));
  eq(x,stereo_offset(-1,strength,1,225.f/224)*(225.f/224));
  eq(stereo_offset(1,strength,0,1),0);
  assert(fabsf(x)<=2.5f);
 }
 eq(stereo_offset(0,1,1,1),0);eq(stereo_offset(1,0,1,1),0);
 eq(stereo_offset(1,NAN,1,1),0);eq(stereo_offset(1,1,1,0),0);
 for(int dir=0;dir<4;dir++)for(int from=0;from<2;from++){
  g=(Game){0};g.stair_dir=dir+1;g.stair_origin=from;g.stair_lower=!from;
  g.stair_start_x=50;g.stair_start_y=50-LINK_ORIGIN_Y;
  g.stair_end=(dir==DIR_UP||dir==DIR_LEFT)?18:82;
  float previous=stereo_plane(from,18);
  for(int step=0;step<=32;step++){
   const float along=50+(g.stair_end-50)*step/32;
   g.p.x=along;g.p.y=along-LINK_ORIGIN_Y;
   const float plane=stereo_link_plane(&g);
   if(!step)eq(plane,stereo_plane(from,18));
   if(step==32)eq(plane,stereo_plane(!from,18));
   assert(fabsf(plane-previous)<.015f);previous=plane;
  }
 }
 return 0;
}
'''
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)
            (path / 'test.c').write_text(code)
            subprocess.run(['cc','-Wall','-Wextra','-Werror','-I',str(source),str(path / 'test.c'),str(source / 'stereo.c'),'-lm','-o',str(path / 'test')],check=True)
            subprocess.run([str(path / 'test')],check=True)

    def test_smdh_declares_stereo_and_preserves_other_metadata(self):
        import struct
        import sys
        sys.path.insert(0,str(HERE.parent / 'tools'))
        from enable_smdh_3d import enable
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'icon.smdh'
            data=bytearray(0x36C0);data[:4]=b'SMDH'
            struct.pack_into('<I',data,0x2028,0x141)
            path.write_bytes(data);enable(path)
            expected=bytearray(data);struct.pack_into('<I',expected,0x2028,0x145)
            self.assertEqual(path.read_bytes(),expected)
            enable(path);self.assertEqual(path.read_bytes(),expected)

    def test_smdh_rejects_an_incomplete_icon(self):
        import sys
        sys.path.insert(0,str(HERE.parent / 'tools'))
        from enable_smdh_3d import enable
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'icon.smdh';path.write_bytes(b'SMDH')
            with self.assertRaises(ValueError):enable(path)
            self.assertEqual(path.read_bytes(),b'SMDH')
