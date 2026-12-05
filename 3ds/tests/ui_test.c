#include "ui.h"
#include <stdio.h>
#include <string.h>
#include "raw_file_fixture.h"
#include "sfx.h"
#include "map.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* One step of the front end with the buttons newly pressed, also held while `hold` says so. */
static UiAction tap(Ui *u, Game *g, uint32_t pressed)
{
	u->held = 0;
	return ui_step(u, g, pressed);
}

/* What the front end is given to show of the settings. */
static FrontSettings shown(const Ui *u)
{
	FrontSettings st = { u->sfx_vol, u->music_vol, u->crt, u->keys, u->widescreen, u->fixed_camera, u->hires_2d, u->strong_3d };
	return st;
}

static void settle(Ui *u, Game *g)
{
	for (int i = 0; i < 40 && u->front.shifting; i++) tap(u, g, 0);
	CHECK(!u->front.shifting);
}

/* Moves the name grid's crosshair onto cell (gx, gy): the arrows are held until it is within a few pixels of the cell's corner, then it
   glides the rest of the way by itself (letting go of a move's first 5 pixels would spring it back). */
static void aim(Ui *u, Game *g, int gx, int gy)
{
	const int tx = gx * FRONT_GRID_W, ty = gy * FRONT_GRID_H;
	for (int i = 0; i < 600; i++) {
		Front *f = &u->front;
		if (f->cx.pos == tx && f->cx.end == tx && f->cy.pos == ty && f->cy.end == ty) { u->held = 0; return; }
		u->held = (tx - f->cx.pos >= 6 ? UI_RIGHT : f->cx.pos - tx >= 6 ? UI_LEFT : 0) | (ty - f->cy.pos >= 6 ? UI_DOWN : f->cy.pos - ty >= 6 ? UI_UP : 0);
		ui_step(u, g, 0);
	}
	u->held = 0;
	CHECK(!"the crosshair reaches the cell");
}

/* The front end from Select User to a started game, with names, bonus items, challenges, stats, settings and deletion. */
static void front_tests(Ui *u, Game *g)
{
	Front *f = &u->front;
	char text[24];
	CHECK(f->main == FM_USERS && f->side == FM_NONE && f->sel_main == 0 && !f->shifting);
	CHECK(front_count(FM_USERS) == 6 && !strcmp(front_item(FM_USERS, 5), "Exit") && front_row_y(FM_USERS, 0) == 70);
	CHECK(front_row_y(FM_USERS, 1) == 86 && front_row_y(FM_USERS, 5) == 70 + 16 * 4 + 24);
	CHECK(front_width(FM_USERS) == 112 && front_width(FM_NAME) == 192 && front_width(FM_START) == 176 && front_width(FM_DELETE) == 80);

	/* an empty slot goes straight to name entry: the main window slides left by 5 pixels a step to make room */
	CHECK(tap(u, g, UI_DOWN) == ACT_NONE && f->sel_main == 1 && f->sfx == SFX_TEXT);
	CHECK(tap(u, g, UI_UP) == ACT_NONE && f->sel_main == 0);
	CHECK(tap(u, g, UI_OK) == ACT_NONE && f->sfx == SFX_TEXT_DONE && f->side == FM_NAME && f->shifting && f->main_end == 44);
	CHECK(tap(u, g, UI_OK) == ACT_NONE && f->main_x == FRONT_MAIN_X - FRONT_SLIDE); /* input waits for the slide */
	settle(u, g);
	CHECK(f->main_x == 44 && f->side_shown && front_side_x(f) == 44 + 112 + 8 && !strcmp(front_title(f, &u->users, true), "Register Your Name"));
	CHECK(front_letter(0, 0) == 'A' && front_letter(12, 1) == 'Z' && front_letter(0, 2) == 'a' && front_letter(0, 3) == 'n');
	CHECK(front_letter(0, 4) == '0' && front_letter(10, 4) == '-' && front_letter(0, 5) == '!' && front_letter(2, 5) == '#');

	/* a short press springs back to the cell, a longer one commits to the next */
	u->held = UI_RIGHT; ui_step(u, g, 0); ui_step(u, g, 0); u->held = 0;
	for (int i = 0; i < 20; i++) tap(u, g, 0);
	CHECK(f->gx == 0 && f->cx.pos == 0 && f->cx.end == 0);
	u->held = UI_RIGHT; ui_step(u, g, 0); ui_step(u, g, 0); ui_step(u, g, 0); u->held = 0;
	for (int i = 0; i < 20; i++) tap(u, g, 0);
	CHECK(f->gx == 1 && f->cx.pos == FRONT_GRID_W);
	aim(u, g, 0, 0);

	/* Ok with nothing typed is refused */
	aim(u, g, 0, 5);
	CHECK(f->gy == 5 && front_cross_gx(f) == 0 && front_cross_gy(f) == 5);
	CHECK(tap(u, g, UI_OK) == ACT_NONE && f->sfx == SFX_ERROR && f->side == FM_NAME && !u->users.u[0].used);
	/* letters, a space, deleting with B */
	aim(u, g, 0, 0);
	tap(u, g, UI_OK);
	CHECK(f->sfx == SFX_TEXT && !strcmp(f->name, "A") && !strcmp(front_title(f, &u->users, true), "A"));
	aim(u, g, 3, 0);
	tap(u, g, UI_OK);
	aim(u, g, 5, 4);
	tap(u, g, UI_OK);
	CHECK(!strcmp(f->name, "AD5"));
	tap(u, g, UI_BACK);
	CHECK(!strcmp(f->name, "AD") && f->sfx == SFX_THROW && f->side == FM_NAME);
	aim(u, g, 7, 3);
	tap(u, g, UI_OK);
	CHECK(!strcmp(f->name, "ADu"));
	for (int i = 0; i < 8; i++) { aim(u, g, 1, 1); tap(u, g, UI_OK); }
	CHECK(strlen(f->name) == USER_NAME_MAX && !strcmp(f->name, "ADuOOOOO"));
	/* Ok registers the user in the slot, shows Select User again with the slot picked */
	aim(u, g, 1, 5);
	CHECK(tap(u, g, UI_OK) == ACT_NONE && f->sfx == SFX_KINSTONE && (f->out & FRONT_USERS_DIRTY));
	CHECK(u->users.u[0].used && !strcmp(u->users.u[0].name, "ADuOOOOO") && f->main == FM_USERS && f->side == FM_NONE && f->sel_main == 0);
	f->out = 0;
	settle(u, g);
	CHECK(f->main_x == FRONT_MAIN_X);

	/* Back from the name grid returns to Select User; B with a name typed deletes a letter first */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	settle(u, g);
	CHECK(f->slot == 1 && f->side == FM_NAME);
	aim(u, g, 3, 5);
	CHECK(front_letter(f->gx, f->gy) == '$');
	tap(u, g, UI_OK);
	CHECK(f->main == FM_USERS && f->side == FM_NONE && f->sel_main == 0 && !u->users.u[1].used && f->sfx == SFX_THROW);
	settle(u, g);
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	settle(u, g);
	tap(u, g, UI_BACK);
	CHECK(f->main == FM_USERS && f->side == FM_NONE && !u->users.u[1].used);
	settle(u, g);

	/* the player's menu without a save: New Game, Options, Stats, Back; the name is the title */
	CHECK(f->sel_main == 0);
	tap(u, g, UI_OK);
	CHECK(f->main == FM_NEW && f->slot == 0 && f->sel_main == 0 && front_count(FM_NEW) == 4 && !strcmp(front_title(f, &u->users, false), "ADuOOOOO"));
	settle(u, g);
	/* Stats: a window to the side, nothing is selectable in it, A or B closes it */
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_STATS && !front_has_selector(FM_STATS));
	settle(u, g);
	front_stat_value(&u->users.u[0], 0, text);
	CHECK(!strcmp(text, "0") && !strcmp(front_stat_label(2), "Best Time:"));
	front_stat_value(&u->users.u[0], 2, text);
	CHECK(!strcmp(text, "0"));
	u->users.u[0].best_ms = 125430; u->users.u[0].stats[GS_KILLS] = 42;
	front_stat_value(&u->users.u[0], 2, text);
	CHECK(!strcmp(text, "2:05.43"));
	front_stat_value(&u->users.u[0], 4, text);
	CHECK(!strcmp(text, "42"));
	tap(u, g, UI_BACK);
	CHECK(f->side == FM_NONE && f->main == FM_NEW && f->main_end == FRONT_MAIN_X && f->sel_main == 0);
	settle(u, g);

	/* Start Game: Bonus Item opens the picker on the current choice, picking returns to Start Game */
	tap(u, g, UI_OK);
	CHECK(f->side == FM_START);
	settle(u, g);
	CHECK(f->main_x == (FRONT_VIEW_W - (112 + 176 + 8)) / 2 && f->main_x == 52);
	/* every side window Start Game swaps in place has the same width, so the main window never moves */
	for (int m = FM_SURVIVAL; m <= FM_CLASSIC; m++) CHECK(front_width(m) == 176);
	CHECK(front_width(FM_BONUS) == 176 && front_width(FM_CHALLENGES) == 176 && front_width(FM_CHARACTER) == 176);
	CHECK(front_count(FM_START) == 5 && !strcmp(front_item(FM_START, 1), "Character") && !strcmp(front_item(FM_START, 2), "Bonus Item"));

	/* Character: a 3 x 3 grid; Up and Down move a row, Left and Right a cell, both wrapping; A keeps the choice and B leaves it */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CHARACTER && f->char_sel == 0 && !front_has_selector(FM_CHARACTER) && !f->shifting);
	CHECK(!strcmp(front_title(f, &u->users, true), "Select a Character"));
	tap(u, g, UI_DOWN); CHECK(f->char_sel == 3 && f->sfx == SFX_TEXT);
	tap(u, g, UI_RIGHT); CHECK(f->char_sel == 4);
	tap(u, g, UI_UP); tap(u, g, UI_UP); CHECK(f->char_sel == 7);
	tap(u, g, UI_LEFT); CHECK(f->char_sel == 6);
	tap(u, g, UI_DOWN); CHECK(f->char_sel == 0);
	tap(u, g, UI_BACK);
	CHECK(f->side == FM_START && f->sel_side == 1 && u->users.u[0].character == 0 && !(f->out & FRONT_USERS_DIRTY) && f->sfx == SFX_THROW);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CHARACTER && f->char_sel == 0);
	tap(u, g, UI_LEFT);
	CHECK(f->char_sel == 8 && tap(u, g, UI_OK) == ACT_NONE);
	CHECK(f->side == FM_START && f->sel_side == 1 && u->users.u[0].character == 8 && (f->out & FRONT_USERS_DIRTY));
	tap(u, g, UI_OK);
	CHECK(f->char_sel == 8);
	{
		int x0, y0, x1, y1, x3, y3;
		front_character_cell(0, &x0, &y0); front_character_cell(1, &x1, &y1); front_character_cell(3, &x3, &y3);
		CHECK(x1 - x0 == 42 && y1 == y0 && x3 == x0 && y3 - y0 == 48 && y0 >= FRONT_LIST_Y);
		front_character_cell(8, &x1, &y1);
		CHECK(x1 + 16 <= front_width(FM_CHARACTER) && y1 + 24 < FRONT_LIST_Y + FRONT_LIST_H);
	}
	tap(u, g, UI_BACK);
	u->users.u[0].character = 0;
	f->out = 0;

	/* Bonus Item opens the picker on the current choice */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_BONUS && f->sel_side == BONUS_NONE && !f->shifting);
	CHECK(front_count(FM_BONUS) == BONUS_COUNT && !strcmp(front_item(FM_BONUS, 4), "Wooden Shield"));
	tap(u, g, UI_UP);
	CHECK(f->sel_side == BONUS_POTION);
	tap(u, g, UI_UP);
	tap(u, g, UI_UP);
	CHECK(f->sel_side == BONUS_ROD && tap(u, g, UI_OK) == ACT_NONE);
	CHECK(f->side == FM_START && f->sel_side == 2 && u->users.u[0].bonus == BONUS_ROD && (f->out & FRONT_USERS_DIRTY));
	f->out = 0;
	/* B closes the picker without choosing; reopening starts on what was chosen */
	tap(u, g, UI_OK);
	CHECK(f->side == FM_BONUS && f->sel_side == BONUS_ROD);
	tap(u, g, UI_UP);
	tap(u, g, UI_BACK);
	CHECK(f->side == FM_START && u->users.u[0].bonus == BONUS_ROD);
	{
		int dx, dy, lx, ly;
		const char *label;
		CHECK(front_gear(BONUS_NONE, &dx, &dy, &label, &lx, &ly) == -1);
		CHECK(front_gear(BONUS_ROD, &dx, &dy, &label, &lx, &ly) >= 0 && !strcmp(label, "16"));
		CHECK(front_gear(BONUS_RUPEES, &dx, &dy, &label, &lx, &ly) >= 0 && !strcmp(label, "100"));
		CHECK(front_gear(99, &dx, &dy, &label, &lx, &ly) == -1);
	}

	/* Challenges: a hub with the preset, the original's seven toggles and the three graded pages */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CHALLENGES && f->sel_side == 0 && front_count(FM_CHALLENGES) == 7 && !f->shifting);
	CHECK(!strcmp(front_title(f, &u->users, true), "Challenges  Level 0"));
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CHALLENGES, 1, text);
		CHECK(!strcmp(text, "Hero's Path"));
		front_value(f, &u->users, &fs, FM_CHALLENGES, 3, text);
		CHECK(!text[0]);
		for (int p = 0; p < SETUP_PAGES; p++) {
			CHECK(front_count(FM_SURVIVAL + p) == setup_page_size(p) + 1);
			for (int r = 1; r <= setup_page_size(p); r++) {
				CHECK(!strcmp(front_item(FM_SURVIVAL + p, r), setup_name(setup_page_option(p, r - 1))));
				CHECK(front_row_option(FM_SURVIVAL + p, r) == setup_page_option(p, r - 1));
			}
			CHECK(front_row_option(FM_SURVIVAL + p, 0) == -1);
		}
		CHECK(front_row_option(FM_CLASSIC, 1) == -1 && front_row_option(FM_CHALLENGES, 1) == -1);
	}
	/* Preset: A and Right go to the next, Left to the one before; it wraps and writes the user's options */
	tap(u, g, UI_DOWN);
	CHECK(tap(u, g, UI_OK) == ACT_NONE && setup_preset_of(u->users.u[0].opt) == PRESET_SECOND && (f->out & FRONT_USERS_DIRTY));
	CHECK(!strcmp(front_title(f, &u->users, true), "Challenges  Level 6"));
	tap(u, g, UI_RIGHT);
	CHECK(setup_preset_of(u->users.u[0].opt) == PRESET_MASTER && setup_level(u->users.u[0].opt) == 16);
	tap(u, g, UI_RIGHT);
	CHECK(setup_preset_of(u->users.u[0].opt) == PRESET_HERO);
	tap(u, g, UI_LEFT);
	CHECK(setup_preset_of(u->users.u[0].opt) == PRESET_MASTER && f->sfx == SFX_TEXT);
	f->out = 0;
	/* Survival: Left and Right change the value, which wraps; a changed mix is Custom */
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CHALLENGES, 3, text);
		CHECK(!strcmp(text, "5 set"));
	}
	tap(u, g, UI_OK);
	CHECK(f->side == FM_SURVIVAL && f->sel_side == 0 && !f->shifting);
	CHECK(!strcmp(front_title(f, &u->users, true), "Survival"));
	tap(u, g, UI_DOWN);
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_SURVIVAL, 1, text);
		CHECK(!strcmp(text, "2"));
		tap(u, g, UI_LEFT);
		front_value(f, &u->users, &fs, FM_SURVIVAL, 1, text);
		CHECK(!strcmp(text, "3") && u->users.u[0].opt[GO_START_HEARTS] == 1 && setup_preset_of(u->users.u[0].opt) == PRESET_CUSTOM);
		tap(u, g, UI_RIGHT); tap(u, g, UI_RIGHT);
		front_value(f, &u->users, &fs, FM_SURVIVAL, 1, text);
		CHECK(!strcmp(text, "1"));
		tap(u, g, UI_OK);
		front_value(f, &u->users, &fs, FM_SURVIVAL, 1, text);
		CHECK(!strcmp(text, "4") && u->users.u[0].opt[GO_START_HEARTS] == 0);
		tap(u, g, UI_DOWN); tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
		front_value(f, &u->users, &fs, FM_SURVIVAL, 4, text);
		CHECK(!strcmp(text, "4"));
	}
	f->out = 0;
	/* L and R turn the pages round: Survival, Dungeon, Restrictions, Classic */
	tap(u, g, UI_R); CHECK(f->side == FM_DUNGEON && f->sel_side == 0);
	tap(u, g, UI_R); CHECK(f->side == FM_RESTRICT);
	tap(u, g, UI_R); CHECK(f->side == FM_CLASSIC);
	tap(u, g, UI_R); CHECK(f->side == FM_SURVIVAL);
	tap(u, g, UI_L); CHECK(f->side == FM_CLASSIC);
	tap(u, g, UI_L); tap(u, g, UI_L); tap(u, g, UI_L);
	CHECK(f->side == FM_SURVIVAL && !f->shifting);
	/* X asks before it sets the page back to its first values; any other button cancels */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_LEFT);
	CHECK(u->users.u[0].opt[GO_START_HEARTS] == 3);
	tap(u, g, UI_X);
	CHECK(f->confirm && !strcmp(front_title(f, &u->users, true), "Reset? A: yes") && u->users.u[0].opt[GO_START_HEARTS] == 3);
	tap(u, g, UI_BACK);
	CHECK(!f->confirm && f->side == FM_SURVIVAL && u->users.u[0].opt[GO_START_HEARTS] == 3 && f->sfx == SFX_THROW);
	tap(u, g, UI_X);
	tap(u, g, UI_OK);
	CHECK(!f->confirm && f->sfx == SFX_KINSTONE && (f->out & FRONT_USERS_DIRTY));
	for (int r = 1; r <= setup_page_size(0); r++) CHECK(u->users.u[0].opt[setup_page_option(0, r - 1)] == 0);
	CHECK(u->users.u[0].opt[GO_DARKNESS] == 2 && u->users.u[0].opt[GO_WALLMASTER] == 1);
	f->out = 0;
	/* Back returns to the hub on the page's row; the Preset row remembers a custom mix */
	tap(u, g, UI_BACK);
	CHECK(f->side == FM_CHALLENGES && f->sel_side == 3);
	tap(u, g, UI_UP); tap(u, g, UI_UP);
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CHALLENGES, 1, text);
		CHECK(!strcmp(text, "Custom"));
	}
	uint8_t mix[GO_COUNT];
	memcpy(mix, u->users.u[0].opt, GO_COUNT);
	tap(u, g, UI_OK);
	CHECK(setup_preset_of(u->users.u[0].opt) == PRESET_HERO && f->has_custom);
	tap(u, g, UI_LEFT);
	CHECK(setup_preset_of(u->users.u[0].opt) == PRESET_CUSTOM && !memcmp(u->users.u[0].opt, mix, GO_COUNT));
	tap(u, g, UI_RIGHT); tap(u, g, UI_OK);
	CHECK(setup_preset_of(u->users.u[0].opt) == PRESET_SECOND);
	/* Defaults on the hub asks, then clears every graded option and the original's toggles */
	u->users.u[0].challenges = CH_DARK;
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CHALLENGES, 2, text);
		CHECK(!strcmp(text, "1 on"));
	}
	tap(u, g, UI_UP);
	CHECK(f->sel_side == 0);
	tap(u, g, UI_UP);
	CHECK(f->sel_side == 6 && !strcmp(front_item(FM_CHALLENGES, 6), "Defaults"));
	tap(u, g, UI_OK);
	CHECK(f->confirm && setup_preset_of(u->users.u[0].opt) == PRESET_SECOND && !strcmp(front_title(f, &u->users, true), "Reset? A: yes"));
	tap(u, g, UI_UP);
	CHECK(!f->confirm && f->side == FM_CHALLENGES && u->users.u[0].challenges == CH_DARK);
	tap(u, g, UI_OK);
	tap(u, g, UI_OK);
	CHECK(!f->confirm && setup_level(u->users.u[0].opt) == 0 && u->users.u[0].challenges == 0 && f->side == FM_CHALLENGES);
	f->out = 0;

	/* Classic: A toggles, the hovered one is explained in the title, Back returns */
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	CHECK(f->sel_side == 2);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CLASSIC && f->sel_side == 0 && !strcmp(front_title(f, &u->users, true), "Enable Challenges"));
	tap(u, g, UI_DOWN);
	CHECK(!strcmp(front_title(f, &u->users, true), "5 heart containers max"));
	tap(u, g, UI_OK);
	CHECK(u->users.u[0].challenges == CH_LOW_HEALTH && (f->out & FRONT_USERS_DIRTY));
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN); tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	CHECK(!strcmp(front_title(f, &u->users, true), "No lights, no lamps"));
	tap(u, g, UI_OK);
	CHECK(u->users.u[0].challenges == (CH_LOW_HEALTH | CH_DARK));
	tap(u, g, UI_OK);
	CHECK(u->users.u[0].challenges == CH_LOW_HEALTH);
	for (int i = 0; i < FRONT_CHALLENGES; i++) CHECK(front_challenge_hint(i)[0]);
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	CHECK(f->sel_side == 7 && !strcmp(front_item(FM_CLASSIC, 7), "Curses Galore"));
	tap(u, g, UI_DOWN);
	CHECK(f->sel_side == 0);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CHALLENGES && f->sel_side == 2);
	tap(u, g, UI_UP); tap(u, g, UI_UP);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_START && f->sel_side == 3);
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	CHECK(f->sel_side == 0);
	f->out = 0;

	/* Start begins the game for this user */
	CHECK(tap(u, g, UI_OK) == ACT_NEW_GAME && u->screen == SCR_PLAY && u->slot == 0 && u->users.u[0].challenges == CH_LOW_HEALTH);

	/* back at the front end the user has a save: Continue first, New Game second */
	ui_to_title(u);
	u->saves = 1;
	front_enter(f, u->slot, u->saves);
	u->screen = SCR_FRONT;
	tap(u, g, UI_OK);
	CHECK(f->main == FM_SAVED && front_count(FM_SAVED) == 5 && !strcmp(front_item(FM_SAVED, 0), "Continue"));
	settle(u, g);
	CHECK(tap(u, g, UI_OK) == ACT_CONTINUE && u->screen == SCR_PLAY && u->slot == 0);
	u->screen = SCR_FRONT;
	front_enter(f, 0, 1);
	tap(u, g, UI_OK);
	settle(u, g);
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	settle(u, g);
	CHECK(f->side == FM_START);
	tap(u, g, UI_BACK);
	settle(u, g);
	CHECK(f->main == FM_SAVED && f->side == FM_NONE && f->sel_main == 0);

	/* Options: Settings changes the volumes and the screen and reports it; User renames and deletes */
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->main == FM_OPTIONS && f->sel_main == 0 && front_count(FM_OPTIONS) == 5);
	CHECK(!strcmp(front_item(FM_OPTIONS, 1), "Controls") && !strcmp(front_item(FM_OPTIONS, 3), "Credits") && !strcmp(front_item(FM_OPTIONS, 4), "User"));
	settle(u, g);

	/* Controls: A waits for a button, which the control takes from whichever one had it; Start, the D-pad and a tap are not buttons */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CONTROLS && front_count(FM_CONTROLS) == 9 && f->capture == -1);
	settle(u, g);
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CONTROLS, 1, text); CHECK(!strcmp(text, "B"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 2, text); CHECK(!strcmp(text, "A"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 3, text); CHECK(!strcmp(text, "X"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 4, text); CHECK(!strcmp(text, "Y"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 5, text); CHECK(!strcmp(text, "L"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 6, text); CHECK(!strcmp(text, "Select"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 7, text); CHECK(!strcmp(text, "R"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 8, text); CHECK(!strcmp(text, "ZL / ZR"));
	}
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->capture == CV_SWORD && !strcmp(front_title(f, &u->users, true), "Press a button"));
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CONTROLS, 1, text); CHECK(!strcmp(text, "Press..."));
	}
	CHECK(tap(u, g, UI_UP | UI_DOWN | UI_START | UI_LEFT) == ACT_NONE && f->capture == CV_SWORD && f->sel_side == 1);
	CHECK(tap(u, g, UI_TOUCH) == ACT_NONE && f->capture == -1 && controls_is_default(&u->keys));
	tap(u, g, UI_OK);
	CHECK(tap(u, g, UI_X) == ACT_VOLUME);
	CHECK(f->capture == -1 && u->keys.mask[CV_SWORD] == 1u << PAD_X && u->keys.mask[CV_ITEM] == 1u << PAD_B && controls_valid(&u->keys));
	{
		FrontSettings fs = shown(u);
		front_value(f, &u->users, &fs, FM_CONTROLS, 1, text); CHECK(!strcmp(text, "X *"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 3, text); CHECK(!strcmp(text, "B *"));
		front_value(f, &u->users, &fs, FM_CONTROLS, 2, text); CHECK(!strcmp(text, "A"));
	}
	for (int i = 0; i < 7; i++) tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->sel_side == 8 && f->capture == CV_CYCLE);
	/* L is Strafe's: the two swap, so Strafe takes the ZL and ZR Cycle let go of */
	CHECK(tap(u, g, UI_L) == ACT_VOLUME && u->keys.mask[CV_CYCLE] == 1u << PAD_L && u->keys.mask[CV_STRAFE] == ((1u << PAD_ZL) | (1u << PAD_ZR)) && controls_valid(&u->keys));
	tap(u, g, UI_UP); tap(u, g, UI_UP);
	tap(u, g, UI_OK);
	CHECK(f->sel_side == 6 && f->capture == CV_INVENTORY);
	CHECK(tap(u, g, UI_BACK) == ACT_VOLUME && u->keys.mask[CV_INVENTORY] == 1u << PAD_B && u->keys.mask[CV_ITEM] == 1u << PAD_SELECT);
	CHECK(f->side == FM_CONTROLS && controls_valid(&u->keys));
	/* Defaults, or X, asks first */
	tap(u, g, UI_X);
	CHECK(f->confirm && !strcmp(front_title(f, &u->users, true), "Reset? A: yes"));
	tap(u, g, UI_LEFT);
	CHECK(!f->confirm && !controls_is_default(&u->keys));
	tap(u, g, UI_X);
	CHECK(f->confirm);
	CHECK(tap(u, g, UI_OK) == ACT_VOLUME && controls_is_default(&u->keys) && !f->confirm);
	tap(u, g, UI_BACK);
	CHECK(f->main == FM_OPTIONS && f->side == FM_NONE && f->sel_main == 1);
	settle(u, g);

	/* Settings */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_SETTINGS);
	settle(u, g);
	tap(u, g, UI_DOWN);
	u->sfx_vol = 5; u->music_vol = VOLUME_MAX; u->crt = true;
	CHECK(tap(u, g, UI_RIGHT) == ACT_VOLUME && u->sfx_vol == 6);
	tap(u, g, UI_DOWN);
	CHECK(tap(u, g, UI_RIGHT) == ACT_NONE && u->music_vol == VOLUME_MAX);
	CHECK(tap(u, g, UI_LEFT) == ACT_VOLUME && u->music_vol == VOLUME_MAX - 1);
	tap(u, g, UI_DOWN);
	CHECK(tap(u, g, UI_OK) == ACT_VOLUME && !u->crt);
	CHECK(tap(u, g, UI_LEFT) == ACT_VOLUME && u->crt);
	tap(u, g, UI_DOWN);
	CHECK(f->sel_side==4 && !u->widescreen);
	CHECK(tap(u, g, UI_OK)==ACT_VOLUME && u->widescreen);
	CHECK(tap(u, g, UI_LEFT)==ACT_VOLUME && !u->widescreen);
	tap(u,g,UI_DOWN);
	CHECK(front_count(FM_SETTINGS)==8 && f->sel_side==5 && !u->fixed_camera);
	CHECK(tap(u,g,UI_OK)==ACT_VOLUME && u->fixed_camera && !u->widescreen);
	CHECK(tap(u,g,UI_LEFT)==ACT_VOLUME && !u->fixed_camera);
	CHECK(tap(u,g,UI_RIGHT)==ACT_VOLUME && u->fixed_camera);
	CHECK(tap(u,g,UI_OK)==ACT_VOLUME && !u->fixed_camera);
	tap(u,g,UI_DOWN);
	CHECK(f->sel_side==6 && !strcmp(front_item(FM_SETTINGS,6),"800px 2D") && !u->hires_2d);
	CHECK(tap(u,g,UI_OK)==ACT_VOLUME && u->hires_2d && !u->fixed_camera);
	CHECK(tap(u,g,UI_LEFT)==ACT_VOLUME && !u->hires_2d);
	CHECK(tap(u,g,UI_RIGHT)==ACT_VOLUME && u->hires_2d);
	CHECK(tap(u,g,UI_OK)==ACT_VOLUME && !u->hires_2d);
	tap(u,g,UI_DOWN);
	CHECK(f->sel_side==7 && !strcmp(front_item(FM_SETTINGS,7),"3D depth") && u->strong_3d);
	CHECK(tap(u,g,UI_LEFT)==ACT_VOLUME && !u->strong_3d);
	CHECK(tap(u,g,UI_OK)==ACT_VOLUME && u->strong_3d);
	CHECK(front_row_y(FM_SETTINGS,7)+16<=FRONT_LIST_Y+FRONT_LIST_H-6);
	{
		FrontSettings st = { 3, 4, false, { { 0 } }, false, false, false, true };
		controls_defaults(&st.keys);
		front_setting_value(&st, 1, text); CHECK(!strcmp(text, "3"));
		front_setting_value(&st, 2, text); CHECK(!strcmp(text, "4"));
		front_setting_value(&st, 3, text); CHECK(!strcmp(text, "Off"));
		front_setting_value(&st, 4, text); CHECK(!strcmp(text, "Native"));
		st.widescreen=true;
		front_setting_value(&st, 4, text); CHECK(!strcmp(text, "16:9"));
		front_setting_value(&st, 5, text); CHECK(!strcmp(text, "Follow"));
		st.fixed_camera=true;
		front_setting_value(&st, 5, text); CHECK(!strcmp(text, "Fixed screens"));
		front_setting_value(&st,6,text); CHECK(!strcmp(text,"Off"));
		st.hires_2d=true;front_setting_value(&st,6,text); CHECK(!strcmp(text,"On"));
		front_setting_value(&st,7,text); CHECK(!strcmp(text,"Strong"));
		st.strong_3d=false;front_setting_value(&st,7,text); CHECK(!strcmp(text,"Normal"));
	}
	tap(u, g, UI_BACK);
	CHECK(f->side == FM_NONE && f->main == FM_OPTIONS && f->sel_main == 2);
	settle(u, g);

	/* Credits: pages of ten lines, turned with Left and Right or L and R, wrapping */
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_CREDITS && !front_has_selector(FM_CREDITS) && f->page == 0 && f->main_end == (FRONT_VIEW_W - (112 + 256 + 8)) / 2);
	settle(u, g);
	{
		const int pages = (credits_line_count() + 9) / 10;
		CHECK(front_credit_pages() == pages && pages > 1);
		snprintf(text, sizeof text, "Credits  1 / %d", pages);
		CHECK(!strcmp(front_title(f, &u->users, true), text));
		CHECK(!strcmp(front_credit_line(0, 0), credits_line(0)) && !strcmp(front_credit_line(1, 3), credits_line(13)));
		CHECK(!front_credit_line(pages - 1, 9)[0] || credits_line_count() % 10 == 0);
		tap(u, g, UI_RIGHT); CHECK(f->page == 1);
		tap(u, g, UI_L); tap(u, g, UI_L); CHECK(f->page == pages - 1);
		tap(u, g, UI_R); CHECK(f->page == 0);
		tap(u, g, UI_OK); CHECK(f->page == 1);
	}
	tap(u, g, UI_BACK);
	CHECK(f->side == FM_NONE && f->main == FM_OPTIONS && f->sel_main == 3);
	settle(u, g);
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->main == FM_USER);
	settle(u, g);
	/* Rename keeps the stats */
	u->users.u[0].stats[GS_KILLS] = 7;
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_NAME && f->rename && f->name[0] == 0);
	settle(u, g);
	aim(u, g, 11, 0);
	tap(u, g, UI_OK);
	aim(u, g, 0, 5);
	tap(u, g, UI_OK);
	CHECK(!strcmp(u->users.u[0].name, "L") && u->users.u[0].stats[GS_KILLS] == 7 && f->main == FM_USERS && !f->rename);
	f->out = 0;
	settle(u, g);

	/* Delete: the question starts on No; Yes wipes the user and asks the caller to delete the save */
	tap(u, g, UI_OK);
	settle(u, g);
	CHECK(f->main == FM_SAVED);
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	settle(u, g);
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN); tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->main == FM_USER && f->sel_main == 0);
	settle(u, g);
	tap(u, g, UI_DOWN); tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->side == FM_DELETE && f->sel_side == 0 && front_count(FM_DELETE) == 2);
	settle(u, g);
	tap(u, g, UI_OK);
	CHECK(f->main == FM_USER && f->side == FM_NONE && u->users.u[0].used && !f->out);
	settle(u, g);
	tap(u, g, UI_OK);
	settle(u, g);
	tap(u, g, UI_DOWN);
	tap(u, g, UI_OK);
	CHECK(f->main == FM_USERS && !u->users.u[0].used && f->delete_slot == 0 && f->out == (FRONT_USERS_DIRTY | FRONT_DELETE_SAVE) && !(f->saves & 1));
	f->out = 0;
	settle(u, g);

	/* Exit quits, B at Select User returns to the title and restarts the intro */
	f->sel_main = USER_COUNT;
	CHECK(tap(u, g, UI_OK) == ACT_QUIT);
	CHECK(tap(u, g, UI_BACK) == ACT_NONE && u->screen == SCR_TITLE && u->title.step == 0 && !u->title.allow_start);
}

/* The credits roll over the title after 1500 steps: the window fades in, the text scrolls up, A closes it and they return 1300 steps later. */
static void credits_tests(Ui *u, Game *g)
{
	ui_init(u, 0);
	for (int i = 0; i < CREDITS_START - 1; i++) ui_step(u, g, 0);
	CHECK(!u->credits_on);
	ui_step(u, g, 0);
	CHECK(u->credits_on && u->credits.alpha == 0 && u->credits.phase == CR_IN);
	float gain;
	CHECK(credits_track(&u->credits, &gain) == CT_TITLE && gain == 1);
	ui_step(u, g, UI_OK);
	CHECK(u->credits_on && u->credits.phase == CR_IN && u->credits.alpha > 0.019f && u->credits.alpha < 0.021f); /* A cannot close it yet */
	for (int i = 0; i < 25; i++) ui_step(u, g, 0);
	CHECK(credits_track(&u->credits, &gain) == CT_TITLE && gain > 0.45f && gain < 0.55f); /* the title music fades with the window */
	for (int i = 0; i < 26 && u->credits.phase == CR_IN; i++) ui_step(u, g, 0);
	CHECK(u->credits.phase == CR_ROLL && u->credits.alpha == 1 && credits_track(&u->credits, &gain) == CT_NONE);
	CHECK(u->credits.scroll == CREDITS_TEXT_H);
	/* the theme starts 35 steps after the window is open; the text moves 0.3125 pixels a step, twice that with Down held */
	for (int i = 0; i < 34; i++) ui_step(u, g, 0);
	CHECK(credits_track(&u->credits, &gain) == CT_NONE);
	ui_step(u, g, 0);
	CHECK(credits_track(&u->credits, &gain) == CT_THEME && gain == 1);
	CHECK(u->credits.scroll > CREDITS_TEXT_H - 35 * 0.3125f - 0.01f && u->credits.scroll < CREDITS_TEXT_H - 35 * 0.3125f + 0.01f);
	const float before = u->credits.scroll;
	u->held = UI_DOWN;
	ui_step(u, g, 0);
	u->held = 0;
	CHECK(u->credits.scroll > before - 0.626f && u->credits.scroll < before - 0.624f);
	/* Start goes straight to the player menu, even while the credits are rolling. */
	Ui start = *u;
	CHECK(start.title.allow_start && start.credits_on);
	CHECK(ui_step(&start, g, UI_START) == ACT_NONE && start.screen == SCR_FRONT && !start.credits_on && start.front.main == FM_USERS);
	for (int i = 0; i < 6000; i++) ui_step(u, g, 0);
	CHECK(u->credits.scroll == credits_scroll_min() && credits_scroll_min() == -credits_line_count() * 16 + 120);
	ui_step(u, g, UI_OK);
	CHECK(u->credits.phase == CR_OUT && credits_track(&u->credits, &gain) == CT_THEME && gain < 1);
	for (int i = 0; i < 60 && u->credits.phase == CR_OUT; i++) ui_step(u, g, 0);
	CHECK(u->credits.phase == CR_GAP && u->credits.alpha == 0 && credits_track(&u->credits, &gain) == CT_NONE);
	for (int i = 0; i < 24; i++) ui_step(u, g, 0);
	CHECK(u->credits_on);
	ui_step(u, g, 0);
	CHECK(!u->credits_on && u->credits_timer == CREDITS_RESTART);
	CHECK(ui_step(u, g, UI_OK) == ACT_NONE && u->screen == SCR_FRONT); /* the start works again */
	CHECK(credits_line_count() == 69 && !strcmp(credits_line(0), "Credits") && !strcmp(credits_line(credits_line_count() - 1), "discord.gg/doi"));
}

/* The remappable controls: one button each, swaps on conflict, marks what differs from the defaults. */
static void controls_tests(void)
{
	Bindings b;
	controls_defaults(&b);
	CHECK(controls_valid(&b) && controls_is_default(&b));
	CHECK(b.mask[CV_SWORD] == 1u << PAD_B && b.mask[CV_ACTION] == 1u << PAD_A && b.mask[CV_ITEM] == 1u << PAD_X);
	CHECK(b.mask[CV_MAP] == 1u << PAD_Y && b.mask[CV_STRAFE] == 1u << PAD_L && b.mask[CV_HUD] == 1u << PAD_R);
	CHECK(b.mask[CV_CYCLE] == ((1u << PAD_ZL) | (1u << PAD_ZR)) && b.mask[CV_INVENTORY] == 1u << PAD_SELECT);
	CHECK(controls_active(&b, CV_CYCLE, 1u << PAD_ZR) && controls_active(&b, CV_CYCLE, 1u << PAD_ZL) && !controls_active(&b, CV_CYCLE, 1u << PAD_A));
	CHECK(!controls_active(&b, CV_COUNT, ~0u) && !controls_active(&b, -1, ~0u));
	char label[16];
	controls_label(&b, CV_CYCLE, label); CHECK(!strcmp(label, "ZL / ZR"));
	controls_label(&b, CV_INVENTORY, label); CHECK(!strcmp(label, "Select"));
	CHECK(!strcmp(controls_verb_name(CV_SWORD), "Sword") && !strcmp(controls_button_name(PAD_Y), "Y"));
	/* a button the verb already has changes nothing */
	controls_bind(&b, CV_SWORD, PAD_B);
	CHECK(controls_is_default(&b));
	/* a button the verb has among others narrows it: Cycle drops ZR and keeps ZL */
	controls_bind(&b, CV_CYCLE, PAD_ZL);
	CHECK(b.mask[CV_CYCLE] == 1u << PAD_ZL && controls_valid(&b) && controls_differs(&b, CV_CYCLE) && !controls_differs(&b, CV_SWORD));
	/* a free button replaces the verb's: ZR is free now, and Sword lets go of B */
	controls_bind(&b, CV_SWORD, PAD_ZR);
	CHECK(b.mask[CV_SWORD] == 1u << PAD_ZR && controls_valid(&b));
	controls_defaults(&b);
	/* a taken button swaps: Sword takes A, and Action takes the B Sword let go of */
	controls_bind(&b, CV_SWORD, PAD_A);
	CHECK(b.mask[CV_SWORD] == 1u << PAD_A && b.mask[CV_ACTION] == 1u << PAD_B && controls_valid(&b));
	/* a verb that loses only some of its buttons keeps the rest */
	controls_defaults(&b);
	controls_bind(&b, CV_SWORD, PAD_ZL);
	CHECK(b.mask[CV_SWORD] == 1u << PAD_ZL && b.mask[CV_CYCLE] == 1u << PAD_ZR && b.mask[CV_ACTION] == 1u << PAD_A && controls_valid(&b));
	/* Map and Strafe swap like the rest */
	controls_defaults(&b);
	controls_bind(&b, CV_MAP, PAD_L);
	CHECK(b.mask[CV_MAP] == 1u << PAD_L && b.mask[CV_STRAFE] == 1u << PAD_Y && controls_valid(&b));
	/* out-of-range requests are ignored, and bad sets are refused */
	Bindings c = b;
	controls_bind(&b, -1, PAD_A); controls_bind(&b, CV_COUNT, PAD_A); controls_bind(&b, CV_SWORD, PAD_COUNT); controls_bind(&b, CV_SWORD, -1);
	CHECK(!memcmp(&b, &c, sizeof b));
	b.mask[CV_ITEM] = 0; CHECK(!controls_valid(&b));
	controls_defaults(&b);
	b.mask[CV_ITEM] = b.mask[CV_SWORD]; CHECK(!controls_valid(&b));
	controls_defaults(&b);
	b.mask[CV_ITEM] = 1u << PAD_COUNT; CHECK(!controls_valid(&b));
	for (int v = 0; v < CV_COUNT; v++) for (int k = 0; k < PAD_COUNT; k++) {
		controls_defaults(&b);
		controls_bind(&b, v, k);
		CHECK(controls_valid(&b) && (b.mask[v] & (1u << k)));
	}
	/* settings from before Map, Strafe and HUD: the old five keep their buttons and Cycle moves to the shoulder triggers */
	{
		const uint8_t old_default[5] = { 1u << PAD_B, 1u << PAD_A, 1u << PAD_X, (1u << PAD_L) | (1u << PAD_R), 1u << PAD_SELECT };
		CHECK(controls_migrate(&b, old_default) && controls_is_default(&b));
		/* Sword on L takes Strafe's default button: Strafe gets the first free one in line (Y is Map's, so R is next) */
		const uint8_t shoulder[5] = { 1u << PAD_L, 1u << PAD_A, 1u << PAD_X, 1u << PAD_R, 1u << PAD_SELECT };
		CHECK(controls_migrate(&b, shoulder) && b.mask[CV_SWORD] == 1u << PAD_L && b.mask[CV_CYCLE] == 1u << PAD_R && b.mask[CV_MAP] == 1u << PAD_Y && controls_valid(&b));
		CHECK(b.mask[CV_STRAFE] != b.mask[CV_HUD] && b.mask[CV_STRAFE] && b.mask[CV_HUD]);
		/* the old five on Y, A, X, with Cycle on B: Map cannot keep Y, so it takes another free button */
		const uint8_t crowded[5] = { 1u << PAD_Y, 1u << PAD_A, 1u << PAD_X, 1u << PAD_B, 1u << PAD_SELECT };
		CHECK(controls_migrate(&b, crowded) && b.mask[CV_SWORD] == 1u << PAD_Y && b.mask[CV_MAP] != 1u << PAD_Y && b.mask[CV_MAP] && controls_valid(&b));
		/* a clash or a button off the pad is refused and leaves the defaults */
		const uint8_t clash[5] = { 1u << PAD_B, 1u << PAD_B, 1u << PAD_X, 1u << PAD_L, 1u << PAD_SELECT };
		CHECK(!controls_migrate(&b, clash) && controls_is_default(&b));
		const uint8_t off[5] = { 1u << PAD_B, 1u << PAD_A, 1u << PAD_X, 1u << PAD_L, 0xFF };
		CHECK(!controls_migrate(&b, off) && controls_is_default(&b));
		const uint8_t none[5] = { 0, 1u << PAD_A, 1u << PAD_X, 1u << PAD_L, 1u << PAD_SELECT };
		CHECK(!controls_migrate(&b, none) && controls_is_default(&b));
	}
}

int main(void)
{
	static Game g;
	static Ui u;
	game_init(&g);

	/* title: the intro runs by itself and lets the player in only once it has played */
	ui_init(&u, 0);
	CHECK(u.screen == SCR_TITLE && !u.title.allow_start);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_NONE && u.screen == SCR_TITLE);
	for (int i = 0; i < 4000 && !u.title.allow_start; i++) ui_step(&u, &g, 0);
	CHECK(u.title.allow_start && u.screen == SCR_TITLE);
	CHECK(ui_step(&u, &g, UI_START) == ACT_NONE && u.screen == SCR_FRONT && u.front.main == FM_USERS);
	controls_tests();
	front_tests(&u, &g);
	credits_tests(&u, &g);
	ui_init(&u, 0);
	u.screen = SCR_PLAY;

	/* pause: Start and B resume, Options returns to the pause menu; the pause menu offers no save */
	CHECK(ui_step(&u, &g, UI_START) == ACT_NONE && u.screen == SCR_PAUSE && u.cursor == PAUSE_RESUME);
	ui_step(&u, &g, UI_BACK);
	CHECK(u.screen == SCR_PLAY);
	ui_step(&u, &g, UI_START);
	ui_step(&u, &g, UI_START);
	CHECK(u.screen == SCR_PLAY);
	ui_step(&u, &g, UI_START);
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor == PAUSE_ARCADE);
	ui_step(&u, &g, UI_DOWN);
	ui_step(&u, &g, UI_OK);
	CHECK(u.screen == SCR_OPTIONS && u.cursor == OPT_SFX);
	ui_step(&u, &g, UI_BACK);
	CHECK(u.screen == SCR_PAUSE && u.cursor == PAUSE_OPTIONS);
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor == PAUSE_TITLE && PAUSE_COUNT == 4 && ui_step(&u, &g, UI_OK) == ACT_TO_TITLE && u.screen == SCR_TITLE && u.title.step == 0);

	/* options: volumes stay within 0..VOLUME_MAX and report a change only when one happened */
	u.screen = SCR_PAUSE; u.cursor = PAUSE_OPTIONS;
	ui_step(&u, &g, UI_OK);
	CHECK(u.screen == SCR_OPTIONS);
	u.sfx_vol = VOLUME_MAX;
	CHECK(ui_step(&u, &g, UI_RIGHT) == ACT_NONE && u.sfx_vol == VOLUME_MAX);
	CHECK(ui_step(&u, &g, UI_LEFT) == ACT_VOLUME && u.sfx_vol == VOLUME_MAX - 1);
	ui_step(&u, &g, UI_DOWN);
	u.music_vol = 0;
	CHECK(ui_step(&u, &g, UI_LEFT) == ACT_NONE && u.music_vol == 0);
	CHECK(ui_step(&u, &g, UI_RIGHT) == ACT_VOLUME && u.music_vol == 1);
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor == OPT_CRT && u.crt);
	CHECK(ui_step(&u, &g, UI_LEFT) == ACT_VOLUME && !u.crt && u.music_vol == 1 && u.sfx_vol == VOLUME_MAX - 1);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_VOLUME && u.crt);
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor==OPT_DISPLAY && !u.widescreen);
	CHECK(ui_step(&u, &g, UI_OK)==ACT_VOLUME && u.widescreen);
	CHECK(ui_step(&u, &g, UI_LEFT)==ACT_VOLUME && !u.widescreen);
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor==OPT_CAMERA && !u.fixed_camera);
	CHECK(ui_step(&u,&g,UI_OK)==ACT_VOLUME && u.fixed_camera && !u.widescreen);
	CHECK(ui_step(&u,&g,UI_LEFT)==ACT_VOLUME && !u.fixed_camera);
	CHECK(ui_step(&u,&g,UI_RIGHT)==ACT_VOLUME && u.fixed_camera && u.crt);
	ui_step(&u,&g,UI_BACK);
	CHECK(u.screen==SCR_PAUSE && u.fixed_camera);
	ui_step(&u,&g,UI_OK);u.cursor=OPT_CAMERA;
	CHECK(ui_step(&u,&g,UI_OK)==ACT_VOLUME && !u.fixed_camera);
	ui_step(&u,&g,UI_DOWN);CHECK(u.cursor==OPT_HIRES && !u.hires_2d);
	CHECK(ui_step(&u,&g,UI_OK)==ACT_VOLUME && u.hires_2d && !u.fixed_camera);
	CHECK(ui_step(&u,&g,UI_LEFT)==ACT_VOLUME && !u.hires_2d);
	CHECK(ui_step(&u,&g,UI_RIGHT)==ACT_VOLUME && u.hires_2d);
	ui_step(&u,&g,UI_DOWN);CHECK(u.cursor==OPT_DEPTH && u.strong_3d);
	CHECK(ui_step(&u,&g,UI_OK)==ACT_VOLUME && !u.strong_3d && u.hires_2d);
	CHECK(ui_step(&u,&g,UI_RIGHT)==ACT_VOLUME && u.strong_3d);
	CHECK(ui_step(&u,&g,UI_LEFT)==ACT_VOLUME && !u.strong_3d);
	ui_step(&u,&g,UI_BACK);CHECK(u.screen==SCR_PAUSE && u.hires_2d && !u.strong_3d);
	ui_step(&u,&g,UI_OK);u.cursor=OPT_DEPTH;
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor == OPT_BACK && ui_step(&u, &g, UI_RIGHT) == ACT_NONE && u.crt);
	ui_step(&u, &g, UI_OK);
	CHECK(u.screen == SCR_PAUSE && u.cursor == PAUSE_OPTIONS);

	/* Inventory: seven columns initially, original item cases and per-variant selection. */
	game_init(&g); ui_init(&u, 0); u.screen = SCR_PLAY;
	g.p.sel = USE_BOMB; g.p.items = ITEM_BOOMERANG; g.p.rod_owned = 2; g.p.rod_kind = 1; g.p.rod_charges[1] = 7;
	g.p.inventory[7] = (InventorySlot){ 6, 0, 0, 1 };
	g.p.inventory[8] = (InventorySlot){ 39, 1, 7, 1 };
	g.p.inventory[9] = (InventorySlot){ 33, 0, 1, 0 };
	ui_step(&u, &g, UI_SELECT);
	CHECK(u.screen == SCR_INVENTORY && u.cursor == 5);
	ui_step(&u, &g, UI_DOWN); CHECK(u.cursor == 12);
	ui_step(&u, &g, UI_RIGHT); CHECK(u.cursor == 13);
	ui_step(&u, &g, UI_RIGHT); CHECK(u.cursor == 7);
	ui_step(&u, &g, UI_OK); CHECK(u.inventory_menu && g.p.sel == USE_BOMB);
	ui_step(&u, &g, UI_LEFT); CHECK(u.inventory_action == 3);
	ui_step(&u, &g, UI_OK); CHECK(u.inventory_info && !u.inventory_menu && g.p.sel == USE_BOMB);
	ui_step(&u, &g, UI_BACK); CHECK(!u.inventory_info && u.screen == SCR_INVENTORY);
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_OK); CHECK(g.p.sel == USE_BOOMERANG && !u.inventory_menu);
	ui_step(&u, &g, UI_RIGHT); ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_OK);
	CHECK(u.cursor == 8 && g.p.sel == USE_ROD && g.p.rod_kind == 1);
	ui_step(&u, &g, UI_RIGHT); CHECK(u.cursor == 10); /* the stolen case is skipped */
	ui_step(&u, &g, UI_OK); CHECK(g.p.sel == USE_ROD && !u.inventory_menu);
	g.p.items |= ITEM_ARROW_QUIVER; u.cursor = 4;
	ui_step(&u, &g, UI_OK); CHECK(u.inventory_menu && u.inventory_action == 3);
	ui_step(&u, &g, UI_LEFT); CHECK(u.inventory_action == 3); /* the quiver cannot be equipped */
	ui_step(&u, &g, UI_OK); CHECK(u.inventory_info);
	ui_step(&u, &g, UI_BACK); CHECK(!u.inventory_info && u.screen == SCR_INVENTORY);
	InventorySlot displayed[INVENTORY_SLOT_COUNT];
	g.p.potions = 2; ui_inventory_cells(&g, displayed);
	CHECK(displayed[10].item_class == 36 && displayed[11].item_class == 36);
	g.p.bag = 1; CHECK(inventory_columns(g.p.bag, false) == 6 && inventory_capacity(g.p.bag, false) == 18);
	ui_step(&u, &g, UI_R); CHECK(u.screen == SCR_COLLECTIONS);
	g.p.rings = 3; g.p.ring_kind = 0; g.p.items |= ITEM_CAPE; g.p.orbs[1] = 2; g.p.orb_kind = 1;
	ui_step(&u, &g, UI_R); CHECK(u.screen == SCR_EXTRA && u.cursor == 0);
	ui_step(&u, &g, UI_X); CHECK(g.p.ring_kind == 1);
	ui_step(&u, &g, UI_OK); CHECK(g.p.sel == USE_RING);
	ui_step(&u, &g, UI_DOWN); ui_step(&u, &g, UI_OK); CHECK(g.p.sel == USE_CAPE);
	ui_step(&u, &g, UI_DOWN); ui_step(&u, &g, UI_OK); CHECK(g.p.sel == USE_ORB);
	ui_step(&u, &g, UI_R); CHECK(u.screen == SCR_QUEST);
	ui_step(&u, &g, UI_L); CHECK(u.screen == SCR_EXTRA);
	ui_step(&u, &g, UI_L); CHECK(u.screen == SCR_COLLECTIONS);
	ui_step(&u, &g, UI_BACK); CHECK(u.screen == SCR_INVENTORY);
	ui_step(&u, &g, UI_SELECT); CHECK(u.screen == SCR_PLAY);
	ui_step(&u, &g, UI_SELECT); CHECK(u.screen == SCR_INVENTORY);
	ui_step(&u, &g, UI_BACK); CHECK(u.screen == SCR_PLAY);
	/* Using a case consumes that exact variant without advancing the game. */
	game_init(&g); ui_init(&u, 0); u.screen = SCR_PLAY;
	g.p.food[0] = 1; g.p.food[4] = 1; g.p.hp = g.p.maxhp - HP_HEART;
	g.p.inventory[7] = (InventorySlot){ 13, 0, 1, 1 }; g.p.inventory[8] = (InventorySlot){ 13, 4, 1, 1 };
	ui_step(&u, &g, UI_SELECT); u.cursor = 8;
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT); CHECK(u.inventory_action == 1);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE && u.screen == SCR_INVENTORY);
	CHECK(g.p.food[4] == 0 && g.p.food[0] == 1 && g.p.hp == g.p.maxhp && g.p.inventory[8].item_class == -1 && g.p.sel == USE_BOMB);
	u.cursor = 7; ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action != 1); /* full health disables USE */
	ui_step(&u, &g, UI_BACK);
	g.p.potions = 2; g.p.hp -= HP_HEART;
	g.p.inventory[9] = (InventorySlot){ 36, 0, 1, 1 }; g.p.inventory[10] = (InventorySlot){ 36, 0, 1, 1 };
	u.cursor = 10; ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(g.p.potions == 1 && g.p.inventory[9].item_class == 36 && g.p.inventory[10].item_class == -1);
	g.p.antidotes = 1; g.curse.on = true; g.p.inventory[10] = (InventorySlot){ 36, 3, 1, 1 };
	u.cursor = 10; ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(g.p.antidotes == 0 && !g.curse.on && g.dlg.active && u.screen == SCR_PLAY);

	/* An inventory ring uses the highlighted variant and keeps the menu open. */
	game_init(&g); ui_init(&u, 0); u.screen = SCR_PLAY;
	g.p.rings = 7; g.p.ring_kind = 0; g.p.magic = 16; g.p.bombs = 8;
	g.p.inventory[7] = (InventorySlot){ 38, 1, 0, 1 };
	g.p.inventory[8] = (InventorySlot){ 38, 2, 0, 1 };
	ui_step(&u, &g, UI_SELECT); u.cursor = 7;
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(g.p.magic == 8 && g.p.rupees == 10 && g.p.ring_kind == 0 && g.p.sel == USE_BOMB && u.screen == SCR_INVENTORY);
	CHECK(u.inventory_menu && u.inventory_action == 1);
	ui_step(&u, &g, UI_BACK);
	u.cursor = 8; ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action != 1 && g.p.magic == 8 && g.p.bombs == 8); /* bomb stock full */
	ui_step(&u, &g, UI_BACK);

	/* Bombs return to play in the lift animation; a full bomb pool spends nothing. */
	u.cursor = 5;
	for (int i = 0; i < MAX_BOMBS; i++) g.bombs[i].alive = true;
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 3 && g.p.bombs == 8);
	ui_step(&u, &g, UI_BACK); g.bombs[0].alive = false;
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(g.p.bombs == 7 && g.bombs[0].alive && g.carry_bomb == 1 && g.p.state == PS_LIFT && u.screen == SCR_PLAY);

	/* The cape equips on use and can be turned off without spending magic. */
	g.carry_bomb = 0; g.p.state = PS_FREE;
	g.p.items |= ITEM_CAPE; g.p.inventory[9] = (InventorySlot){ 9, 0, 0, 1 };
	ui_step(&u, &g, UI_SELECT); u.cursor = 9;
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(g.p.cape_on && g.p.magic == 7 && g.p.sel == USE_CAPE && u.screen == SCR_PLAY);
	ui_step(&u, &g, UI_SELECT);
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(!g.p.cape_on && g.p.magic == 7 && u.screen == SCR_PLAY);

	/* Lifting the highlighted orb consumes its exact cell, even with a matching stack. */
	g.p.orbs[1] = 2; g.p.orb_kind = 0;
	g.p.inventory[10] = (InventorySlot){ 33, 1, 1, 1 };
	g.p.inventory[11] = (InventorySlot){ 33, 1, 1, 1 };
	ui_step(&u, &g, UI_SELECT); u.cursor = 11;
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 1 && ui_step(&u, &g, UI_OK) == ACT_INVENTORY_USE);
	CHECK(g.p.orbs[1] == 1 && g.p.inventory[10].amount == 1 && g.p.inventory[11].item_class == -1);
	CHECK(g.p.state == PS_LIFT && g.p.carry_orb == 2 && g.p.sel == USE_CAPE && u.screen == SCR_PLAY);

	/* A boomerang from a legacy counter gets a real case on opening and can be dropped. */
	game_init(&g); ui_init(&u, 0); u.screen = SCR_PLAY;
	g.p.items |= ITEM_BOOMERANG; g.p.sel = USE_BOOMERANG;
	g.p.food[2] = 4; g.p.inventory[7] = (InventorySlot){ 13, 2, 1, 1 };
	ui_step(&u, &g, UI_SELECT);
	CHECK(g.p.inventory[7].amount == 4); /* old meal count joins the existing pile */
	CHECK(u.cursor == 8 && g.p.inventory[8].item_class == 6 && game_inventory_can_drop(&g, 8));
	ui_step(&u, &g, UI_OK); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.inventory_action == 2);
	ui_step(&u, &g, UI_OK);
	CHECK(!(g.p.items & ITEM_BOOMERANG) && g.pickups[0].kind == PICK_INVENTORY && g.pickups[0].alive);

	/* The gem panel connects to the corresponding main grid rows. */
	game_init(&g); ui_init(&u, 0); u.screen = SCR_PLAY;
	g.p.items = ITEM_GEM_BAG; g.p.gems[2] = 4; g.p.loot[LOOT_KINSTONE] = 1;
	game_inventory_sync_gems(&g.p);
	ui_step(&u, &g, UI_SELECT); ui_step(&u, &g, UI_RIGHT);
	CHECK(u.cursor == 6);
	ui_step(&u, &g, UI_RIGHT); CHECK(u.cursor == 32);
	ui_inventory_cells(&g, displayed);
	CHECK(displayed[32].item_class == 14 && displayed[32].amount == 4 && displayed[33].item_class == 23);
	ui_step(&u, &g, UI_DOWN); CHECK(u.cursor == 34);
	ui_step(&u, &g, UI_LEFT); CHECK(u.cursor == 13);
	ui_step(&u, &g, UI_BACK); ui_step(&u, &g, UI_SELECT);
	CHECK(u.cursor == 13); /* reopening remembers the cursor, not the equipped bomb */
	g.p.items |= ITEM_BOOMERANG; g.p.inventory[7] = (InventorySlot){ 6, 0, 0, 1 };
	ui_step(&u, &g, UI_RIGHT); CHECK(u.cursor == 7);
	ui_step(&u, &g, UI_EQUIP);
	CHECK(g.p.sel == USE_BOOMERANG && game_inventory_equipped(&g.p) == 8 && !u.inventory_menu);
	g.p.inventory[34].enabled = false; u.cursor = 32;
	ui_step(&u, &g, UI_DOWN); CHECK(u.cursor == 36);

	/* the large map: the Map press opens it where Link is free; it fades in, closes by Map or B once it is open and fades out to the game */
	game_init(&g);
	ui_init(&u, 0);
	u.screen = SCR_PLAY;
	g.p.swing = 3;
	CHECK(ui_step(&u, &g, UI_MAP) == ACT_NONE && u.screen == SCR_PLAY);
	CHECK(ui_step(&u, &g, UI_SELECT) == ACT_NONE && u.screen == SCR_PLAY);
	g.p.swing = 0;
	CHECK(ui_step(&u, &g, UI_MAP) == ACT_MAP_OPEN && u.screen == SCR_MAP && u.map_alpha == 0 && !u.map_closing);
	for (int i = 0; i < 5; i++) CHECK(ui_step(&u, &g, UI_BACK) == ACT_NONE && !u.map_closing); /* a press while it fades in does nothing */
	CHECK(u.map_alpha < 1);
	CHECK(ui_step(&u, &g, 0) == ACT_NONE && u.map_alpha == 1);
	CHECK(ui_step(&u, &g, UI_SELECT) == ACT_NONE && u.screen == SCR_MAP); /* the bag stays shut while the map is up */
	CHECK(ui_step(&u, &g, 0) == ACT_NONE && u.map_blink == 2 * MAP_BLINK);
	CHECK(ui_step(&u, &g, UI_MAP) == ACT_MAP_CLOSE && u.map_closing);
	int fade = 0;
	while (u.screen == SCR_MAP && fade < 20) { CHECK(ui_step(&u, &g, UI_MAP | UI_OK) == ACT_NONE); fade++; }
	CHECK(u.screen == SCR_PLAY && fade == 6 && u.map_alpha == 0);
	ui_step(&u, &g, UI_MAP);
	for (int i = 0; i < 7; i++) ui_step(&u, &g, 0);
	CHECK(ui_step(&u, &g, UI_BACK) == ACT_MAP_CLOSE && u.map_closing);
	/* the Start button's pause menu and the tent are left as they were */
	u.screen = SCR_PLAY; u.map_closing = false; u.map_alpha = 0;
	CHECK(ui_step(&u, &g, UI_START) == ACT_NONE && u.screen == SCR_PAUSE);

	/* HUD: the press flips the player's preference, on the map screen as well, and asks for the save */
	u.screen = SCR_PLAY;
	u.slot = 0;
	u.users.u[0].hud_off = 0;
	CHECK(ui_step(&u, &g, UI_HUD) == ACT_HUD && u.users.u[0].hud_off == 1 && u.screen == SCR_PLAY);
	CHECK(ui_step(&u, &g, UI_HUD) == ACT_HUD && u.users.u[0].hud_off == 0);
	ui_step(&u, &g, UI_MAP);
	CHECK(u.screen == SCR_MAP && ui_step(&u, &g, UI_HUD) == ACT_HUD && u.users.u[0].hud_off == 1 && u.screen == SCR_MAP);
	u.slot = -1;
	u.screen = SCR_PLAY;
	CHECK(ui_step(&u, &g, UI_HUD) == ACT_NONE);
	u.users.u[0].hud_off = 0;
	u.slot = 0;

	/* A touch uses the visible controls only and never enters a menu from a modal screen. */
	g.level = 1;
	CHECK(ui_hud_touch(&u, &g, 30, 150) == HUD_ITEM);
	CHECK(ui_hud_touch(&u, &g, 55, 220) == HUD_INVENTORY);
	CHECK(ui_hud_touch(&u, &g, 160, 220) == HUD_MAP);
	CHECK(ui_hud_touch(&u, &g, 263, 220) == HUD_PAUSE);
	CHECK(ui_hud_touch(&u, &g, 108, 220) == HUD_NONE);
	CHECK(ui_hud_touch(&u, &g, 244, 110) == HUD_NONE);
	g.gem_trade_active = true;
	CHECK(ui_hud_touch(&u, &g, 30, 150) == HUD_NONE);
	CHECK(ui_hud_touch(&u, &g, 263, 220) == HUD_NONE);
	g.gem_trade_active = false;
	u.users.u[0].hud_off = 1;
	CHECK(ui_hud_touch(&u, &g, 55, 220) == HUD_NONE);
	u.users.u[0].hud_off = 0;
	g.challenges = CH_NO_MAP;
	CHECK(ui_hud_touch(&u, &g, 160, 220) == HUD_NONE);
	CHECK(ui_hud_touch(&u, &g, 55, 220) == HUD_INVENTORY);
	g.challenges = 0;
	g.tent = true;
	CHECK(ui_hud_touch(&u, &g, 160, 220) == HUD_NONE);
	g.tent = false;
	u.screen = SCR_MAP;
	CHECK(ui_hud_touch(&u, &g, 160, 220) == HUD_NONE);
	u.map_alpha = 1;
	CHECK(ui_hud_touch(&u, &g, 55, 220) == HUD_NONE);
	CHECK(ui_hud_touch(&u, &g, 160, 220) == HUD_MAP);
	u.map_closing = true;
	CHECK(ui_hud_touch(&u, &g, 160, 220) == HUD_NONE);
	u.map_alpha = 0; u.map_closing = false;
	g.level = 0;

	/* Save Tent: A against the tent opens the question on No; B and Start decline, Yes saves and leaves for the title */
	u.screen = SCR_PLAY;
	g.tent_ask = true;
	CHECK(ui_step(&u, &g, 0) == ACT_NONE && u.screen == SCR_TENT && u.cursor == TENT_NO && !g.tent_ask);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_NONE && u.screen == SCR_PLAY);
	g.tent_ask = true;
	ui_step(&u, &g, 0);
	CHECK(ui_step(&u, &g, UI_BACK) == ACT_NONE && u.screen == SCR_PLAY);
	g.tent_ask = true;
	ui_step(&u, &g, 0);
	ui_step(&u, &g, UI_DOWN);
	CHECK(u.cursor == TENT_YES && ui_step(&u, &g, UI_UP) == ACT_NONE && u.cursor == TENT_NO);
	ui_step(&u, &g, UI_LEFT);
	CHECK(u.cursor == TENT_YES && ui_step(&u, &g, UI_OK) == ACT_TENT_SAVE && u.screen == SCR_TITLE && u.saves == 1 && u.title.step == 0);
	u.screen = SCR_PLAY;

	/* ending waits for input, then fades to the title without a second press */
	u.screen = SCR_ENDING;
	CHECK(ui_step(&u, &g, UI_UP) == ACT_NONE && u.screen == SCR_ENDING);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_NONE && u.screen == SCR_ENDING);
	u.cursor = ENDING_HOLD_TICKS;
	CHECK(ui_step(&u, &g, 0) == ACT_NONE && u.cursor == ENDING_HOLD_TICKS);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_NONE && u.screen == SCR_ENDING);
	for (int i = 1; i < ENDING_FADE_TICKS - 1; i++) CHECK(ui_step(&u, &g, 0) == ACT_NONE);
	CHECK(ui_step(&u, &g, 0) == ACT_TO_TITLE && u.screen == SCR_TITLE);

	/* settings persist and bad files are ignored */
	ui_init(&u, 0);
	u.sfx_vol = 3; u.music_vol = 9; u.crt = false; u.widescreen = true; u.fixed_camera = true; u.hires_2d=true; u.strong_3d=false;
	CHECK(ui_settings_save(&u, "/tmp/doi_settings.bin"));
	static Ui v;
	ui_init(&v, 0);
	CHECK(v.crt && !v.widescreen && !v.fixed_camera && !v.hires_2d && v.strong_3d && ui_settings_load(&v, "/tmp/doi_settings.bin") && v.sfx_vol == 3 && v.music_vol == 9 && !v.crt && v.widescreen && v.fixed_camera && v.hires_2d && !v.strong_3d);
	u.fixed_camera=false;
	CHECK(ui_settings_save(&u,"/tmp/doi_settings.bin") && ui_settings_load(&v,"/tmp/doi_settings.bin") && !v.fixed_camera && v.widescreen);
	u.fixed_camera=true;
	CHECK(ui_settings_save(&u,"/tmp/doi_settings.bin") && ui_settings_load(&v,"/tmp/doi_settings.bin") && v.fixed_camera);
	fixture_damage_mirror("/tmp/doi_settings.bin");
	CHECK(ui_settings_load(&v,"/tmp/doi_settings.bin") && durable_last_recovered() &&
	    v.fixed_camera && v.hires_2d && !v.strong_3d && v.sfx_vol==3 && v.music_vol==9);
	CHECK(ui_settings_save(&u,"/tmp/doi_settings.bin"));
	FILE *display = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(display, 7, SEEK_SET); fputc(2, display); fclose(display);
	CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin") && v.widescreen && v.fixed_camera);
	display = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(display, 7, SEEK_SET); fputc(0, display); fclose(display);
	CHECK(ui_settings_load(&v, "/tmp/doi_settings.bin") && !v.widescreen && v.fixed_camera);
	display = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(display,8+2*CV_COUNT,SEEK_SET);fputc(2,display);fclose(display);
	CHECK(!ui_settings_load(&v,"/tmp/doi_settings.bin") && v.fixed_camera && v.sfx_vol==3 && !v.widescreen);
	display = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(display,8+2*CV_COUNT,SEEK_SET);fputc(0,display);fclose(display);
	CHECK(ui_settings_load(&v,"/tmp/doi_settings.bin") && !v.fixed_camera);
	/* Corrupt either new byte: reject atomically, without changing preferences. */
	for(int byte=8+2*CV_COUNT+1;byte<=8+2*CV_COUNT+2;byte++){
		display=fopen("/tmp/doi_settings.bin","r+b");fseek(display,byte,SEEK_SET);fputc(2,display);fclose(display);
		CHECK(!ui_settings_load(&v,"/tmp/doi_settings.bin") && v.hires_2d && !v.strong_3d && !v.fixed_camera && v.sfx_vol==3);
		display=fopen("/tmp/doi_settings.bin","r+b");fseek(display,byte,SEEK_SET);fputc(byte==8+2*CV_COUNT+1,display);fclose(display);
		CHECK(ui_settings_load(&v,"/tmp/doi_settings.bin") && v.hires_2d && !v.strong_3d);
	}
	/* settings written before the CRT option (byte 6 zero) load with it on */
	FILE *old = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(old, 6, SEEK_SET); fputc(0, old); fclose(old);
	v.crt = false;
	CHECK(ui_settings_load(&v, "/tmp/doi_settings.bin") && v.crt);
	old = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(old, 6, SEEK_SET); fputc(7, old); fclose(old);
	CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin"));
	old = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(old, 6, SEEK_SET); fputc(2, old); fclose(old);
	FILE *f = fopen("/tmp/doi_settings.bin", "r+b");
	fseek(f, 4, SEEK_SET); fputc(VOLUME_MAX + 1, f); fclose(f);
	ui_init(&v, 0);
	CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin") && v.sfx_vol == 8 && v.music_vol == 6);
	CHECK(!ui_settings_load(&v, "/tmp/doi_missing_settings.bin"));
	/* the buttons follow the settings; a file from before them keeps the defaults and a broken set of buttons refuses the file */
	ui_init(&u, 0);
	controls_bind(&u.keys, CV_SWORD, PAD_Y);u.fixed_camera=true;
	CHECK(ui_settings_save(&u, "/tmp/doi_settings.bin"));
	uint8_t raw[64];
	f = fopen("/tmp/doi_settings.bin", "rb");
	const size_t size = fread(raw, 1, sizeof raw, f);
	fclose(f);
	CHECK(size == 8 + 2 * CV_COUNT + 3);
	ui_init(&v, 0);
	CHECK(ui_settings_load(&v, "/tmp/doi_settings.bin") && v.keys.mask[CV_SWORD] == 1u << PAD_Y && controls_valid(&v.keys) && v.fixed_camera);
	/* v58/v59 retain Camera, while 800px and depth use their defaults. */
	f=fopen("/tmp/doi_settings.bin","wb");fwrite(raw,1,size-2,f);fclose(f);
	v.hires_2d=true;v.strong_3d=false;
	CHECK(ui_settings_load(&v,"/tmp/doi_settings.bin") && v.fixed_camera && !v.hires_2d && v.strong_3d);
	/* The previous full format has bindings but no camera byte: follow is its default. */
	f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(raw,1,size-3,f); fclose(f);
	CHECK(ui_settings_load(&v,"/tmp/doi_settings.bin") && v.keys.mask[CV_SWORD]==1u<<PAD_Y && !v.fixed_camera && !v.hires_2d && v.strong_3d);
	v.fixed_camera=true;
	f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(raw, 1, 8, f); fclose(f);
	CHECK(ui_settings_load(&v, "/tmp/doi_settings.bin") && controls_is_default(&v.keys) && !v.fixed_camera && !v.hires_2d && v.strong_3d);
	{
		/* the file from before Map, Strafe and HUD (one byte per control) loads through the migration */
		const uint8_t old_five[5] = { 1u << PAD_Y, 1u << PAD_A, 1u << PAD_X, (1u << PAD_L) | (1u << PAD_R), 1u << PAD_SELECT };
		uint8_t legacy[8 + 5];
		memcpy(legacy, raw, 8);
		memcpy(legacy + 8, old_five, 5);
		f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(legacy, 1, sizeof legacy, f); fclose(f);
		ui_init(&v, 0);v.fixed_camera=true;
		CHECK(ui_settings_load(&v, "/tmp/doi_settings.bin") && v.keys.mask[CV_SWORD] == 1u << PAD_Y && v.keys.mask[CV_CYCLE] == ((1u << PAD_ZL) | (1u << PAD_ZR)) && controls_valid(&v.keys) && !v.fixed_camera && !v.hires_2d && v.strong_3d);
		legacy[8] = 0;
		f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(legacy, 1, sizeof legacy, f); fclose(f);
		ui_init(&v, 0);
		CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin") && controls_is_default(&v.keys));
	}
	raw[8 + 2 * CV_SWORD] = raw[8 + 2 * CV_SWORD + 1] = 0;
	f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(raw, 1, size, f); fclose(f);
	ui_init(&v, 0);
	CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin") && controls_is_default(&v.keys));
	raw[8 + 2 * CV_SWORD] = raw[8 + 2 * CV_ACTION]; raw[8 + 2 * CV_SWORD + 1] = raw[8 + 2 * CV_ACTION + 1];
	f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(raw, 1, size, f); fclose(f);
	CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin"));
	f = fopen("/tmp/doi_settings.bin", "wb"); fwrite(raw, 1, size - 1, f); fclose(f);
	CHECK(!ui_settings_load(&v, "/tmp/doi_settings.bin"));

		/* arcade: reached from the pause menu, B leaves each machine */
	ui_init(&u, 0);
	game_init(&g);
	g.p.rupees = 200;
	u.screen = SCR_PAUSE; u.cursor = PAUSE_ARCADE;
	CHECK(ui_step(&u, &g, UI_OK) == ACT_NONE && u.screen == SCR_ARCADE && u.cursor == ARC_SLOT);
	ui_step(&u, &g, UI_OK);
	CHECK(u.screen == SCR_SLOT);
	ui_step(&u, &g, UI_BACK);
	CHECK(u.screen == SCR_ARCADE);
	ui_step(&u, &g, UI_DOWN); ui_step(&u, &g, UI_OK);
	CHECK(u.screen == SCR_CLAW);
	ui_step(&u, &g, UI_BACK);
	ui_step(&u, &g, UI_BACK);
	CHECK(u.screen == SCR_PAUSE && u.cursor == PAUSE_ARCADE);

	/* slot machine: prize tiers, stake, payout and the reels land on the drawn symbols */
	CHECK(slot_result(0) == 6 && slot_result(15) == 6 && slot_result(16) == 5 && slot_result(100) == 5 && slot_result(101) == 4);
	CHECK(slot_result(275) == 4 && slot_result(276) == 3 && slot_result(625) == 3 && slot_result(626) == 2);
	CHECK(slot_result(1125) == 2 && slot_result(1126) == 1 && slot_result(2725) == 1 && slot_result(2726) == 0 && slot_result(10000) == 0);
	CHECK(slot_multiplier(6) == 100 && slot_multiplier(0) == 0);
	static Arcade a;
	int wins = 0, rounds = 0;
	for (uint32_t seed = 1; seed < 40; seed++) {
		arcade_init(&a, seed);
		g.p.rupees = 100;
		slot_step(&a, &g.p, UI_RIGHT); /* bet 2 */
		CHECK(a.slot.bet == 1);
		slot_step(&a, &g.p, UI_OK);
		CHECK(a.slot.paid && g.p.rupees == 98);
		int symbols[3] = { a.slot.symbols[0], a.slot.symbols[1], a.slot.symbols[2] }, tier = a.slot.result;
		int ticks = 0;
		while (a.slot.paid && ticks < 5000) { slot_step(&a, &g.p, 0); ticks++; }
		CHECK(!a.slot.paid && ticks < 3000);
		for (int i = 0; i < 3; i++) CHECK(!a.slot.spinning[i] && slot_symbol((int)(a.slot.pos[i] / 16)) == symbols[i]);
		CHECK(g.p.rupees == 98 + slot_multiplier(tier) * 2);
		rounds++; wins += tier > 0;
	}
	CHECK(rounds == 39 && wins < rounds);
	/* too poor: nothing is spent */
	arcade_init(&a, 7);
	g.p.rupees = 0;
	slot_step(&a, &g.p, UI_OK);
	CHECK(!a.slot.paid && a.slot.status == SLOT_POOR && g.p.rupees == 0);
	/* leaving mid-spin pays the round out */
	g.p.rupees = 50;
	a.slot.cooldown = 0;
	slot_step(&a, &g.p, UI_OK);
	CHECK(a.slot.paid && slot_step(&a, &g.p, UI_BACK) && !a.slot.paid && g.p.rupees == 49 + slot_multiplier(a.slot.result));

	/* claw machine: 10 rupees per play; a missed grab refunds on leaving; a grab can win a prize */
	arcade_init(&a, 3);
	g.p.rupees = 5;
	claw_step(&a, &g.p, UI_OK, 0);
	CHECK(!a.claw.paid && g.p.rupees == 5);
	g.p.rupees = 30;
	claw_step(&a, &g.p, UI_OK, 0);
	CHECK(a.claw.paid && g.p.rupees == 20 && a.claw.state == CLAW_MOVE);
	claw_step(&a, &g.p, UI_OK, 0);
	CHECK(a.claw.state == CLAW_MOVE); /* the claw must be over the pile (x > 6) */
	CHECK(claw_step(&a, &g.p, UI_BACK, 0) && !a.claw.paid && g.p.rupees == 30);
	int got = 0;
	for (uint32_t seed = 1; seed < 60; seed++) {
		arcade_init(&a, seed);
		g.p.rupees = 100; g.p.hp = 2; g.p.maxhp = 6;
		claw_step(&a, &g.p, UI_OK, 0);
		CHECK(!a.claw.motor);
		for (int i = 0; i < 80; i++) { claw_step(&a, &g.p, 0, UI_RIGHT); CHECK(a.claw.motor); }
		CHECK(a.claw.x > 6 && a.claw.x <= 11);
		claw_step(&a, &g.p, 0, 0);
		CHECK(!a.claw.motor);
		claw_step(&a, &g.p, 0, UI_LEFT | UI_RIGHT);
		CHECK(!a.claw.motor);
		claw_step(&a, &g.p, 0, UI_RIGHT);
		claw_step(&a, &g.p, UI_OK, UI_RIGHT);
		CHECK(a.claw.state == CLAW_DROP && !a.claw.motor);
		for (int i = 0; i < 2000 && a.claw.paid; i++) claw_step(&a, &g.p, 0, 0);
		CHECK(!a.claw.paid && a.claw.state == CLAW_IDLE);
		if (a.claw.prize != PRIZE_NONE) { got++; CHECK(a.claw.prizes == CLAW_PRIZES - 1 && g.p.rupees >= 90); }
		else CHECK(g.p.rupees == (a.claw.grabbed && a.claw.win ? 100 : 90) && a.claw.prizes == CLAW_PRIZES);
	}
	CHECK(got > 20 && got < 59);

	printf(fails ? "%d failure(s)\n" : "ok\n", fails);
	return fails != 0;
}
