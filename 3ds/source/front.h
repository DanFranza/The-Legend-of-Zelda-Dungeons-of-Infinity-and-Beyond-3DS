#ifndef FRONT_H
#define FRONT_H

#include <stdbool.h>
#include <stdint.h>
#include "controls.h"
#include "setup.h"
#include "users.h"

/* The original's menus between the title and the game (oMenu): Select User, name entry, the player's menu, Start Game with its
   bonus item and challenges, Options, Stats and the deletion question. Pure logic on a 400 x 225 view: main.c draws the windows. */
#define FRONT_VIEW_W 400
#define FRONT_MAIN_X 144 /* where the main window rests */
#define FRONT_MAIN_W 112
#define FRONT_TITLE_Y 16 /* the title bars */
#define FRONT_TITLE_H 32
#define FRONT_LIST_Y 56 /* the list windows */
#define FRONT_LIST_H 152
#define FRONT_SIDE_GAP 8
#define FRONT_SLIDE 5 /* pixels the main window slides each step */

#define FRONT_GRID_COLS 13
#define FRONT_GRID_ROWS 6
#define FRONT_GRID_W 13 /* cell size of the letter grid */
#define FRONT_GRID_H 18
#define FRONT_CHALLENGES 7
#define FRONT_TABS 4 /* the challenge pages: Survival, Dungeon, Restrictions and the original's seven */
#define FRONT_CREDIT_LINES 10 /* lines on a page of the credits */

typedef enum {
	FM_NONE = -1, FM_USERS, FM_NEW, FM_SAVED, FM_START, FM_OPTIONS, FM_NAME, FM_USER, FM_DELETE, FM_STATS, FM_BONUS, FM_CHALLENGES, FM_SETTINGS,
	FM_CHARACTER, FM_CONTROLS, FM_CREDITS, FM_SURVIVAL, FM_DUNGEON, FM_RESTRICT, FM_CLASSIC, FM_COUNT
} FrontMenu;

typedef enum { FRONT_NONE, FRONT_START, FRONT_CONTINUE, FRONT_QUIT, FRONT_TITLE, FRONT_VOLUME } FrontAction;

/* Bits of Front.out: what the caller should write. */
enum { FRONT_USERS_DIRTY = 1, FRONT_DELETE_SAVE = 2 };

typedef struct { int sfx, music; bool crt; Bindings keys; bool widescreen; bool fixed_camera; bool hires_2d; bool strong_3d; } FrontSettings;

typedef struct { int pos, end, dir; bool rebound; } FrontAxis;

typedef struct {
	int main, side; /* the menus the main and the side window show; side is FM_NONE when there is none */
	int sel_main, sel_side;
	bool main_active; /* input goes to the main window; otherwise to the side window */
	bool shifting, side_shown;
	int main_x, main_end;
	int slot; /* the user being handled */
	bool rename;
	char name[USER_NAME_MAX + 1];
	FrontAxis cx, cy; /* the name grid's crosshair in pixels from the grid's corner */
	int gx, gy; /* the grid cell under it */
	uint8_t saves; /* bit i: user i has a save */
	int tick;
	int sfx; /* SFX_* to play after this step, or -1 */
	unsigned out; /* FRONT_* bits, to be cleared by the caller once handled */
	int delete_slot;
	int page; /* the credits page showing */
	int char_sel; /* the character under the cursor of the character grid */
	int capture; /* the control verb waiting for a button, or -1 */
	bool confirm; /* the "reset this page?" question is open */
	bool has_custom; /* a custom mix of challenges is kept for the Preset row to come back to */
	uint8_t custom[GO_COUNT];
} Front;

/* Opens Select User on `slot`; `saves` says which users have a save. */
void front_enter(Front *f, int slot, uint8_t saves);
/* Advances one step with the buttons newly pressed and held (UI_* bits). */
FrontAction front_step(Front *f, Users *users, FrontSettings *settings, uint32_t pressed, uint32_t held);

/* Geometry and text of the menus. Row `i` of `menu` draws its text at (window x + 32, front_row_y) and the selector at window x + 12. */
int front_count(int menu);
const char *front_item(int menu, int i);
int front_row_y(int menu, int i);
int front_width(int menu); /* a menu's window width in pixels */
bool front_has_selector(int menu);
/* The title of the main (side = false) or side window: the player's name, the challenge under the cursor or the name typed so far. */
const char *front_title(const Front *f, const Users *users, bool side);
/* Where the side window sits, and the grid corner of the name entry. */
int front_side_x(const Front *f);
int front_grid_x(const Front *f);
int front_grid_y(void);
/* The letter under the crosshair: a printable character, or '!' for Ok and '#' for Back. */
char front_letter(int gx, int gy);
int front_cross_gx(const Front *f);
int front_cross_gy(const Front *f);
int front_selector_frame(const Front *f);
/* Texts of the Stats window and Settings window. */
const char *front_stat_label(int i);
void front_stat_value(const User *u, int i, char out[16]);
#define FRONT_SETTING_VALUE_SIZE 16
void front_setting_value(const FrontSettings *s, int i, char out[FRONT_SETTING_VALUE_SIZE]);
/* Challenge (0..6) names and the hover text under the cursor. */
const char *front_challenge_hint(int i);
/* The text at the right of a row, empty for none: the preset and level of Start Game, the value of a challenge, a control's button. */
void front_value(const Front *f, const Users *users, const FrontSettings *settings, int menu, int row, char out[24]);
/* The setup option a row of a challenge page changes, or -1 for Back and for the original's seven. */
int front_row_option(int menu, int row);
/* The credits as the Options page shows them: pages of FRONT_CREDIT_LINES lines. */
int front_credit_pages(void);
const char *front_credit_line(int page, int i);
/* Where cell `i` (0..8) of the character grid sits from the window's corner. */
void front_character_cell(int i, int *x, int *y);
/* The bonus item's picture: the FA_* sprite (-1 for none), its offset from the position given, and the small text written over it
   (empty for none) with its own offset. */
int front_gear(int bonus, int *dx, int *dy, const char **label, int *lx, int *ly);

#endif
