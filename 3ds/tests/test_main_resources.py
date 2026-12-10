"""Exercise the actual main-loop resource/persistence helpers with failures."""
import unittest
from test_render import run_c


class MainResourcesTest(unittest.TestCase):
    def test_character_replacement_waits_for_gpu_and_retries_failed_loads(self):
        run_c(r'''
#include "game.h"
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
typedef struct {int id;} Sheet;
typedef Sheet *C2D_SpriteSheet;
static Sheet sheets[16];
static C2D_SpriteSheet g_chars;
static int g_look;
static unsigned g_tick;
static bool gpu_busy,in_frame,allocation_fails;
static unsigned waits,ends,frees,loads,prepares;
static bool C3D_FrameBegin(unsigned flags){
 (void)flags;if(in_frame)return false;waits++;gpu_busy=false;in_frame=true;return true;
}
static void C3D_FrameEnd(unsigned flags){(void)flags;assert(in_frame);in_frame=false;ends++;}
static void C2D_SpriteSheetFree(C2D_SpriteSheet sheet){assert(sheet && !gpu_busy && !in_frame);frees++;}
static void C2D_Prepare(void){assert(!in_frame);prepares++;}
static C2D_SpriteSheet C2D_SpriteSheetLoad(const char *path){
 assert(strstr(path,"romfs:/gfx/char_"));loads++;
 return allocation_fails?NULL:&sheets[loads%16];
}
#include "character_resources.inc"
int main(void){
 assert(load_character(0,0));assert(!waits && !loads);
 assert(load_character(1,0));assert(g_chars && !waits && loads==1);
 C2D_SpriteSheet before=g_chars;int old=g_look;
 gpu_busy=true;assert(load_character(1,0));assert(g_chars==before && gpu_busy && !waits);
 assert(load_character(1,1));assert(!gpu_busy && waits==1 && ends==1 && frees==1 && prepares==1);
 before=g_chars;old=g_look;gpu_busy=true;in_frame=true;
 assert(!load_character(1,2));assert(g_chars==before && g_look==old && frees==1);
 in_frame=false;assert(load_character(1,2));assert(!gpu_busy && frees==2);
 static Game g;g.character=1;g.p.tunic=2;
 unsigned saved_waits=waits,saved_loads=loads;gpu_busy=true;
 for(int i=0;i<1000;i++)sync_character(&g);
 assert(gpu_busy && waits==saved_waits && loads==saved_loads);
 assert(load_character(0,0));assert(!gpu_busy && !g_chars && g_look==0);
 assert(load_character(1,0));gpu_busy=true;allocation_fails=true;g_tick=10;
 assert(!load_character(1,1));assert(!g_chars && g_look==0 && !gpu_busy);
 saved_loads=loads;g.character=1;g.p.tunic=1;
 for(g_tick=11;g_tick<130;g_tick++)sync_character(&g);
 assert(loads==saved_loads);
 allocation_fails=false;sync_character(&g);assert(g_chars && g_look==MAX_TUNIC+2 && loads==saved_loads+1);
 gpu_busy=true;assert(load_character(-1,5));assert(!gpu_busy && !g_chars && g_look==0);
 assert(waits==ends);
 return 0;
}
''')

    def test_pending_writes_retry_without_losing_stats_and_gate_quitting(self):
        run_c(r'''
#include "ui.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#define USERS_PATH "profiles"
#define SETTINGS_PATH "settings"
#define SAVE_PATH_FORMAT "slot%d"
static bool user_failure,setting_failure,delete_failure,read_failure,recover;
static unsigned user_calls,setting_calls,delete_calls;
static uint32_t persisted_stats;
static uint8_t disk_slots;
static char order[128];static unsigned pos;
bool users_save(const Users *users,const char *path){
 assert(!strcmp(path,USERS_PATH));user_calls++;order[pos++]='U';
 if(user_failure){return false;}
 persisted_stats=users->u[0].stats[0];return true;
}
bool ui_settings_save(const Ui *u,const char *path){
 (void)u;assert(!strcmp(path,SETTINGS_PATH));setting_calls++;order[pos++]='S';return !setting_failure;
}
void users_add_stats(Users *users,int slot,Game *g){
 users->u[slot].stats[0]+=g->stats[0];g->stats[0]=0;g->win_ticks=0;
}
bool durable_remove(const char *path){
 assert(!strncmp(path,"slot",4));delete_calls++;order[pos++]='R';recover=false;
 if(delete_failure){return false;}
 disk_slots&=(uint8_t)~(1u<<(path[4]-'0'));return true;
}
bool durable_exists(const char *path){return (disk_slots&(1u<<(path[4]-'0')))!=0;}
bool durable_last_recovered(void){return recover;}
bool save_read(Game *g,const char *path){(void)g;(void)path;return !read_failure;}
#include "persist_ui.inc"
int main(void){
 static Ui u;static Game g;u.slot=0;u.users.u[0].used=true;g.stats[0]=7;
 user_failure=true;flush_stats(&u,&g);assert(g.stats[0]==0 && u.users.u[0].stats[0]==7);
 assert(!persistence_flush(&u,100,true));assert(user_calls==1 && persistence.failed);
 flush_stats(&u,&g);assert(u.users.u[0].stats[0]==7);
 g.stats[0]=3;flush_stats(&u,&g);assert(u.users.u[0].stats[0]==10 && !g.stats[0]);
 assert(!persistence_flush(&u,1000,false) && user_calls==1);
 assert(!persistence_flush(&u,2099,false) && user_calls==1);
 assert(!persistence_can_quit(&u,1100) && user_calls==2);
 user_failure=false;assert(persistence_flush(&u,3100,false));
 assert(persisted_stats==10 && !persistence_pending() && !persistence.failed);
 setting_failure=true;persistence_settings_changed();
 assert(!persistence_flush(&u,3200,false));unsigned attempts=setting_calls;
 persistence_settings_changed();assert(!persistence_flush(&u,3300,false) && setting_calls==attempts);
 setting_failure=false;assert(persistence_can_quit(&u,3301));assert(!persistence_pending());
 disk_slots=3;assert(saved_slots()==3);u.saves=disk_slots;
 delete_failure=true;pos=0;persistence_delete_slot(&u,0);persistence_users_changed();
 assert(u.saves==2 && !persistence_flush(&u,4000,true));assert(order[0]=='R' && pos==1);
 assert(persistence.users_dirty && disk_slots==3);
 delete_failure=false;assert(persistence_flush(&u,4001,true));assert(order[1]=='R' && order[2]=='U');
 assert(saved_slots()==2 && !persistence_pending());
 /* An old pending deletion cannot erase the next checkpoint of that slot. */
 disk_slots|=1;delete_failure=true;persistence_delete_slot(&u,0);
 assert(!persistence_prepare_slot(&u,0,4100) && disk_slots==3);
 delete_failure=false;assert(persistence_prepare_slot(&u,0,4101));assert(disk_slots==2);
 disk_slots|=1;unsigned after_new_checkpoint=delete_calls;
 assert(persistence_flush(&u,4102,false) && disk_slots==3 && delete_calls==after_new_checkpoint);
 bool loaded,recovered;recover=true;
 assert(persistence_consume_tent(&g,"slot1",&loaded,&recovered));
 assert(loaded && recovered && !recover && saved_slots()==1);
 disk_slots=1;recover=true;delete_failure=true;
 assert(!persistence_consume_tent(&g,"slot0",&loaded,&recovered));assert(loaded && recovered && disk_slots==1);
 read_failure=true;unsigned removals=delete_calls;
 assert(!persistence_consume_tent(&g,"slot0",&loaded,&recovered));assert(!loaded && !recovered && delete_calls==removals);
 persistence_recovered(5000);persistence_flush(&u,5001,false);assert(persistence_banner());
 persistence_flush(&u,13000,false);assert(!persistence_banner());
 return 0;
}
''')
