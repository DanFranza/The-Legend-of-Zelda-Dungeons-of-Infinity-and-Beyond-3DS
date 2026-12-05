#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>
#include "arcade.h"
#include "controls.h"
#include "credits.h"
#include "front.h"
#include "game.h"
#include "title.h"
#include "users.h"

/* Menu flow between title, the player menus (SCR_FRONT), play, pause, inventory, options and the ending. Pure logic: main.c draws it. */
typedef enum { SCR_TITLE, SCR_FRONT, SCR_PLAY, SCR_PAUSE, SCR_INVENTORY, SCR_OPTIONS, SCR_ENDING, SCR_ARCADE, SCR_SLOT, SCR_CLAW, SCR_TENT, SCR_MAP, SCR_COLLECTIONS, SCR_EXTRA, SCR_QUEST, SCR_QUEST_CONFIRM, SCR_POKER, SCR_KINSTONE_CONFIRM, SCR_SODA_CONFIRM, SCR_SHOP_CONFIRM, SCR_GAME_OVER } Screen;
/* Menu buttons: A is UI_OK and B is UI_BACK. X, Y, L, R, ZL and ZR, and a tap on the touch screen, are for the pages that use them.
   In the game UI_MAP and UI_HUD are the Map and HUD controls, whatever buttons they are bound to, as UI_SELECT is the Inventory control. */
enum { UI_UP = 1, UI_DOWN = 2, UI_LEFT = 4, UI_RIGHT = 8, UI_OK = 16, UI_BACK = 32, UI_START = 64, UI_SELECT = 128, UI_L = 256, UI_R = 512,
	UI_X = 1024, UI_Y = 2048, UI_TOUCH = 4096, UI_ZL = 8192, UI_ZR = 16384, UI_MAP = 32768, UI_HUD = 65536, UI_EQUIP = 131072 };
typedef enum { ACT_NONE, ACT_NEW_GAME, ACT_CONTINUE, ACT_TENT_SAVE, ACT_TO_TITLE, ACT_QUIT, ACT_VOLUME, ACT_NEW_CYCLE,
	ACT_HUD, /* the HUD control flipped the player's HUD preference: write the users file */
	ACT_MAP_OPEN, ACT_MAP_CLOSE, /* the map began to open (Sound_Pickup) or to close (Sound_Throw) */
	ACT_INVENTORY_USE, ACT_SHOP_ANSWER, ACT_RESTART_AFTER_DEATH
} UiAction;

enum { DEATH_NEW, DEATH_TITLE, DEATH_QUIT, DEATH_COUNT };
enum { PAUSE_RESUME, PAUSE_ARCADE, PAUSE_OPTIONS, PAUSE_TITLE, PAUSE_COUNT };
/* The Save Tent's question, "Take a break? Save and quit?": the cursor starts on No. */
enum { TENT_NO, TENT_YES, TENT_COUNT };
enum { ARC_SLOT, ARC_CLAW, ARC_BACK, ARC_COUNT };
enum { OPT_SFX, OPT_MUSIC, OPT_CRT, OPT_DISPLAY, OPT_CAMERA, OPT_HIRES, OPT_DEPTH, OPT_BACK, OPT_COUNT };
#define VOLUME_MAX 10
#define ENDING_HOLD_TICKS 1000
#define ENDING_FADE_TICKS 100

typedef struct {
	Screen screen; /* Options, reached from the pause menu, returns there */
	int cursor;
	int sfx_vol, music_vol;
	Title title; /* the intro sequence, running while the screen is SCR_TITLE */
	unsigned title_events; /* TITLE_EV_* that fell on this step */
	Credits credits; /* the rolling credits, over the title while credits_on */
	bool credits_on;
	int credits_timer; /* steps of title left before the credits roll */
	Front front;
	Users users;
	uint8_t saves; /* bit i: user i has a save */
	int slot; /* the user playing or being handled */
	bool crt; /* soft retro border on the playfield */
	bool widescreen; /* wider room camera, uniform scale into a 400 x 225 viewport */
	bool fixed_camera; /* fixed storage screens instead of continuous room follow */
	bool hires_2d; /* 800x240 physical output while stereo is off */
	bool strong_3d; /* stronger separation between depth planes */
	Bindings keys; /* the remapped gameplay buttons */
	uint32_t held; /* UI_* buttons held this frame; the claw is steered with them */
	bool arcade_from_village; /* return directly to the room when leaving a cabinet */
	bool inventory_menu, inventory_info;
	int inventory_focus, inventory_cols; /* remembered separately from other pages */
	int inventory_action; /* 0 equip, 1 use, 2 drop, 3 info */
	Arcade arc;
	float map_alpha; /* the map's fade: it rises while the map opens and falls once it closes */
	bool map_closing;
	int map_blink; /* LinkAlpha: degrees, the mark of Link shows |sin| of it */
} Ui;

typedef enum { HUD_NONE, HUD_ITEM, HUD_INVENTORY, HUD_MAP, HUD_PAUSE, HUD_TARGET_COUNT } HudTarget;
typedef struct { int x, y, w, h; } HudRect;
HudRect ui_hud_rect(HudTarget target);
bool ui_hud_hidden(const Ui *u);
bool ui_hud_map_available(const Game *g);
bool ui_hud_enabled(const Ui *u, const Game *g, HudTarget target);
HudTarget ui_hud_touch(const Ui *u, const Game *g, int x, int y);

/* Starts on the title screen with default volumes and no users; `saves` has a bit for each user that has a save. Load the settings and users afterwards. */
void ui_init(Ui *u, uint8_t saves);
/* Back to the intro: after the pause menu's Title entry, a tent save or the front-end's Back. */
void ui_to_title(Ui *u);
/* Handles the buttons newly pressed this frame (UI_* bits). The caller performs the returned action;
   New game and Continue (for user `u->slot`) already switch to SCR_PLAY. The game is saved only in a Save Tent: ACT_TENT_SAVE asks the caller to write the save and returns to the title.
   Afterwards the caller plays `front.sfx` when it is not -1 and writes the users or deletes a save as `front.out` says, then clears `front.out`. */
UiAction ui_step(Ui *u, Game *g, uint32_t pressed);
/* Build the displayed inventory, including legacy items not yet stored in cells. */
void ui_inventory_cells(const Game *g, InventorySlot out[INVENTORY_SLOT_COUNT]);
int ui_inventory_use(const InventorySlot *s);
bool ui_inventory_enabled(const Game *g, const InventorySlot *cells, int index);
bool ui_inventory_action_enabled(const Game *g, const InventorySlot *slot, int index, int action);
const char *ui_inventory_info(const InventorySlot *slot);
bool ui_settings_load(Ui *u, const char *path);
bool ui_settings_save(const Ui *u, const char *path);

#endif
