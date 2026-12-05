"""Exercise the real journal against destructive FAT rename and torn writes."""
import subprocess
import tempfile
import unittest
from pathlib import Path

SOURCE=Path(__file__).resolve().parents[1]/'source'


class DurableFileTest(unittest.TestCase):
    def test_interrupted_generations_mirror_failure_and_consumption(self):
        code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static bool fail_rename,fail_open;
static int write_budget=-1;
static FILE *fault_open(const char *p,const char *mode){
 if(fail_open && strchr(mode,'w') && strstr(p,".gen")){errno=ENOSPC;return NULL;}
 return fopen(p,mode);
}
static size_t fault_write(const void *p,size_t size,size_t n,FILE *f){
 if(write_budget<0)return fwrite(p,size,n,f);
 size_t bytes=size*n,allowed=bytes<(size_t)write_budget?bytes:(size_t)write_budget;
 size_t actual=fwrite(p,1,allowed,f);write_budget-=(int)actual;
 return size?actual/size:0;
}
static int fat_rename(const char *from,const char *to){
 remove(to); /* libctru's replacing rename first deletes the destination. */
 if(fail_rename){errno=EIO;return -1;}
 return rename(from,to);
}
#define fopen fault_open
#define fwrite fault_write
#define rename fat_rename
#include "durable_file.c"
#undef fopen
#undef fwrite
#undef rename
typedef struct {uint32_t magic,value,check;} Data;
static Data record(unsigned n){return (Data){123,n,n^0xf00d};}
static bool valid(const void *p,size_t n,void *context){
 (void)context;if(n!=sizeof(Data))return false;
 const Data *d=p;return d->magic==123 && d->check==(d->value^0xf00d);
}
static unsigned load(const char *p){Data d;size_t n;assert(durable_read(p,&d,sizeof d,&n,valid,NULL));return d.value;}
static void damage(const char *path){FILE *f=fopen(path,"wb");assert(f);fputs("bad",f);fclose(f);}
int main(int argc,char **argv){
 assert(argc==2);const char *p=argv[1];char name[300];Data a=record(1),b=record(2),c=record(3);
 assert(durable_write(p,&a,sizeof a,valid,NULL));assert(load(p)==1 && !durable_last_recovered());
 /* Failure of the inactive journal leaves the previous complete generation. */
 fail_open=true;assert(!durable_write(p,&b,sizeof b,valid,NULL));fail_open=false;assert(load(p)==1);
 write_budget=sizeof(Generation)+3;assert(!durable_write(p,&b,sizeof b,valid,NULL));write_budget=-1;
 assert(load(p)==1);
 /* A committed journal remains usable after FAT has deleted the mirror. */
 fail_rename=true;assert(durable_write(p,&b,sizeof b,valid,NULL));fail_rename=false;
 assert(load(p)==2 && durable_last_recovered());assert(durable_exists(p));
 assert(durable_write(p,&c,sizeof c,valid,NULL));assert(load(p)==3 && !durable_last_recovered());
 /* Corrupt canonical + newest generation: recover the other valid one. */
 damage(p);snprintf(name,sizeof name,"%s.gen0",p);damage(name);
 assert(load(p)==2 && durable_last_recovered());
 /* A newer complete but semantically invalid payload must never be adopted. */
 Data bad={123,4,0};assert(!durable_write(p,&bad,sizeof bad,valid,NULL));assert(load(p)==2);
 /* Failed/partial tombstone writing must leave the save resumable. */
 write_budget=3;assert(!durable_remove(p));write_budget=-1;assert(load(p)==2 && durable_exists(p));
 fail_rename=true;assert(!durable_remove(p));fail_rename=false;assert(load(p)==2);
 /* Consuming a save is durable, even if an old file reappears after cleanup. */
 assert(durable_remove(p));assert(!durable_exists(p));
 write_budget=0;assert(durable_remove(p));write_budget=-1; /* idempotent consume */
 FILE *f=fopen(p,"wb");assert(f);fwrite(&a,sizeof a,1,f);fclose(f);
 Data out;size_t n;assert(!durable_read(p,&out,sizeof out,&n,valid,NULL));
 assert(durable_write(p,&c,sizeof c,valid,NULL));assert(load(p)==3);
 assert(durable_remove(p));assert(!durable_exists(p));
 /* Raw v38/profile/settings files without journals remain loadable. */
 snprintf(name,sizeof name,"%s.legacy",p);f=fopen(name,"wb");assert(f);fwrite(&a,sizeof a,1,f);fclose(f);
 assert(load(name)==1 && !durable_last_recovered());
 snprintf(name,sizeof name,"%s.orphan.pending",p);f=fopen(name,"wb");assert(f);fwrite(&a,sizeof a,1,f);fclose(f);
 snprintf(name,sizeof name,"%s.orphan",p);assert(durable_exists(name));
 assert(load(name)==1 && durable_last_recovered());
 puts("Durable journal: FAT delete/rename failure, partial write, corruption, last generation, tombstone and legacy OK");
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);(p/'fixture.c').write_text(code)
            subprocess.run(['cc','-std=c11','-D_POSIX_C_SOURCE=200809L','-Wall','-Wextra','-Werror','-I',str(SOURCE),str(p/'fixture.c'),'-o',str(p/'fixture')],check=True)
            subprocess.run([str(p/'fixture'),str(p/'save.bin')],check=True)
