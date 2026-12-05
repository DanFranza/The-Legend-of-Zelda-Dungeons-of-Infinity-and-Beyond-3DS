#include "front.h"
#include <stdio.h>
#include <string.h>
#include "credits.h"
#include "front_sprites.h"
#include "game.h"
#include "sfx.h"
#include "ui.h"

#define CROSS_SPEED 2
#define SELECTOR_BLINK 8

typedef struct {
	const char *title;
	int tiles; /* window width in 8 pixel tiles */
	bool selector;
	int count;
	const char *item[9]; /* a leading "{s}" leaves a gap before the row */
} MenuDef;

static const MenuDef MENUS[FM_COUNT] = {
	[FM_USERS] = { "Select User", 14, true, 6, { "1.", "2.", "3.", "4.", "5.", "{s}Exit" } },
	[FM_NEW] = { "", 14, true, 4, { "New Game", "{s}Options", "{s}Stats", "{s}Back" } },
	[FM_SAVED] = { "", 14, true, 5, { "Continue", "{s}New Game", "{s}Options", "{s}Stats", "{s}Back" } },
	[FM_START] = { "Start Game", 22, true, 5, { "Start", "{s}Character", "{s}Bonus Item", "{s}Challenges", "{s}Back" } },
	[FM_OPTIONS] = { "Options", 14, true, 5, { "Back", "{s}Controls", "{s}Settings", "{s}Credits", "{s}User" } },
	[FM_NAME] = { "Register Your Name", 24, false, 0, { 0 } },
	[FM_USER] = { "User", 14, true, 3, { "Back", "{s}Rename", "{s}Delete" } },
	[FM_DELETE] = { "Delete?", 10, true, 2, { "No", "Yes" } },
	[FM_STATS] = { "Stats", 22, false, 0, { 0 } },
	[FM_BONUS] = { "Pick a Bonus Item", 22, true, 8,
		{ "None", "100 Rupees", "+1 Inv Slot", "+1 Health", "Wooden Shield", "Rod of Stone", "10 Fire Orbs", "Antidote" } },
	[FM_CHALLENGES] = { "Challenges", 22, true, 7, { "Back", "Preset", "Classic", "Survival", "Dungeon", "Restrictions", "Defaults" } },
	[FM_SETTINGS] = { "Settings", 26, true, 8, { "Back", "Effects", "Music", "Frame", "Display", "Camera", "800px 2D", "3D depth" } },
	[FM_CHARACTER] = { "Select a Character", 22, false, 0, { 0 } },
	[FM_CONTROLS] = { "Controls", 22, true, 9, { "Back", "Sword", "Action", "Item", "Map", "Strafe", "Inventory", "HUD", "Cycle" } },
	[FM_CREDITS] = { "Credits", 32, false, 0, { 0 } },
	[FM_SURVIVAL] = { "Survival", 22, true, 6, { "Back", "Start hearts", "Max hearts", "Max defense", "Start slots", "Max rupees" } },
	[FM_DUNGEON] = { "Dungeon", 22, true, 5, { "Back", "Darkness", "Shop prices", "Enemies", "Curses" } },
	[FM_RESTRICT] = { "Restrictions", 22, true, 4, { "Back", "No map", "No food", "Wall Master" } },
	[FM_CLASSIC] = { "Enable Challenges", 22, true, 8,
		{ "Back", "Low Health", "Tiny Inventory", "Tough Enemies", "No Map", "Pitch Black", "No Shops", "Curses Galore" } },
};

/* The side windows Start Game swaps between in place: they share a width, so the main window never moves. */
static bool tab_menu(int menu) { return menu >= FM_SURVIVAL && menu <= FM_CLASSIC; }
static int tab_page(int menu) { return menu - FM_SURVIVAL; }

/* NewUserChrMap: 13 columns by 6 rows. '!' and '@' are the two cells of Ok, '#' and '$' those of Back. */
static const char GRID[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-.,!@#$         ";

static const char *const STAT_LABELS[7] = {
	"Games Played:", "Games Won:", "Best Time:", "Deaths:", "Monsters Killed:", "Rupees Collected:", "Treasures Opened:"
};

static const char *const CHALLENGE_HINTS[FRONT_CHALLENGES] = {
	"5 heart containers max", "Level 1 inventory max", "Enemies are tougher", "Map isn't visible", "No lights, no lamps",
	"No shops anywhere", "Higher risk of curses"
};

static bool in_range(int menu) { return menu >= 0 && menu < FM_COUNT; }

int front_count(int menu) { return in_range(menu) ? MENUS[menu].count : 0; }
bool front_has_selector(int menu) { return in_range(menu) && MENUS[menu].selector; }
int front_width(int menu) { return in_range(menu) ? MENUS[menu].tiles * 8 : 0; }

static bool gap(const char *s) { return s[0] == '{' && s[1] == 's' && s[2] == '}'; }

const char *front_item(int menu, int i)
{
	if (!in_range(menu) || i < 0 || i >= MENUS[menu].count) return "";
	const char *s = MENUS[menu].item[i];
	return gap(s) ? s + 3 : s;
}

int front_row_y(int menu, int i)
{
	int y = 70;
	if (!in_range(menu)) return y;
	for (int k = 1; k <= i && k < MENUS[menu].count; k++) y += 16 + (gap(MENUS[menu].item[k]) ? 8 : 0);
	return y;
}

const char *front_challenge_hint(int i) { return i >= 0 && i < FRONT_CHALLENGES ? CHALLENGE_HINTS[i] : ""; }

int front_row_option(int menu, int row)
{
	if (menu < FM_SURVIVAL || menu > FM_RESTRICT) return -1;
	const int page = tab_page(menu);
	return row >= 1 && row - 1 < setup_page_size(page) ? setup_page_option(page, row - 1) : -1;
}

static int changed_options(const uint8_t opt[GO_COUNT], int page)
{
	int n = 0;
	for (int r = 0; r < setup_page_size(page); r++) n += opt[setup_page_option(page, r)] != 0;
	return n;
}

void front_value(const Front *f, const Users *users, const FrontSettings *settings, int menu, int row, char out[24])
{
	out[0] = 0;
	const User *u = &users->u[f->slot >= 0 && f->slot < USER_COUNT ? f->slot : 0];
	if (menu == FM_CHALLENGES) {
		int n = 0;
		switch (row) {
		case 1: snprintf(out, 24, "%s", setup_preset_name(setup_preset_of(u->opt))); break;
		case 2:
			for (int i = 0; i < FRONT_CHALLENGES; i++) n += (u->challenges >> i) & 1;
			if (n) snprintf(out, 24, "%d on", n);
			break;
		case 3: case 4: case 5:
			n = changed_options(u->opt, row - 3);
			if (n) snprintf(out, 24, "%d set", n);
			break;
		}
	} else if (menu >= FM_SURVIVAL && menu <= FM_RESTRICT) {
		const int o = front_row_option(menu, row);
		if (o >= 0) snprintf(out, 24, "%s", setup_value_name(o, u->opt[o]));
	} else if (menu == FM_CONTROLS && row >= 1 && row <= CV_COUNT) {
		const int verb = row - 1;
		if (f->capture == verb) { snprintf(out, 24, "Press..."); return; }
		char label[16];
		controls_label(&settings->keys, verb, label);
		snprintf(out, 24, "%s%s", label, controls_differs(&settings->keys, verb) ? " *" : "");
	}
}

int front_credit_pages(void) { return (credits_line_count() + FRONT_CREDIT_LINES - 1) / FRONT_CREDIT_LINES; }

const char *front_credit_line(int page, int i)
{
	const int k = page * FRONT_CREDIT_LINES + i;
	return page >= 0 && i >= 0 && i < FRONT_CREDIT_LINES && k < credits_line_count() ? credits_line(k) : "";
}

/* The 3 x 3 grid of oMenu's character window: portraits 42 pixels apart across and 48 down, centred in the window. */
void front_character_cell(int i, int *x, int *y)
{
	*x = (front_width(FM_CHARACTER) - 100) / 2 + (i % 3) * 42;
	*y = FRONT_LIST_Y + 16 + (i / 3) * 48;
}
const char *front_stat_label(int i) { return i >= 0 && i < 7 ? STAT_LABELS[i] : ""; }

void front_stat_value(const User *u, int i, char out[16])
{
	uint32_t v = 0;
	switch (i) {
	case 0: v = u->stats[GS_PLAYED]; break;
	case 1: v = u->stats[GS_WON]; break;
	case 2:
		if (u->best_ms) users_time_str(u->best_ms, out); else strcpy(out, "0");
		return;
	case 3: v = u->stats[GS_DEATHS]; break;
	case 4: v = u->stats[GS_KILLS]; break;
	case 5: v = u->stats[GS_RUPEES]; break;
	case 6: v = u->stats[GS_TREASURES]; break;
	}
	snprintf(out, 16, "%u", (unsigned)v);
}

void front_setting_value(const FrontSettings *s, int i, char out[FRONT_SETTING_VALUE_SIZE])
{
	out[0] = 0;
	if (i == 1) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%d", s->sfx);
	else if (i == 2) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%d", s->music);
	else if (i == 3) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%s", s->crt ? "On" : "Off");
	else if (i == 4) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%s", s->widescreen ? "16:9" : "Native");
	else if (i == 5) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%s", s->fixed_camera ? "Fixed screens" : "Follow");
	else if (i == 6) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%s", s->hires_2d ? "On" : "Off");
	else if (i == 7) snprintf(out, FRONT_SETTING_VALUE_SIZE, "%s", s->strong_3d ? "Strong" : "Normal");
}

/* GearSprites: the sprite, then its offset from where the list draws it; the small value is drawn over it. */
int front_gear(int bonus, int *dx, int *dy, const char **label, int *lx, int *ly)
{
	static const struct { short sprite, dx, dy; const char *label; short lx, ly; } GEAR[BONUS_COUNT] = {
		[BONUS_NONE] = { -1, 0, 0, "", 0, 0 },
		[BONUS_RUPEES] = { FA_gear_rupee, -1, -3, "100", -1, -6 },
		[BONUS_BAG] = { FA_gear_bag, 0, -1, "+", 2, -7 },
		[BONUS_HEALTH] = { FA_gear_heart, 0, -2, "", 0, 0 },
		[BONUS_SHIELD] = { FA_gear_shield, 0, -2, "", 0, 0 },
		[BONUS_ROD] = { FA_gear_rod, 0, -1, "16", 0, -6 },
		[BONUS_ORBS] = { FA_gear_orb, 0, -2, "10", 3, -6 },
		[BONUS_POTION] = { FA_gear_potion, 0, 0, "", 0, 0 },
	};
	if (bonus < 0 || bonus >= BONUS_COUNT) bonus = BONUS_NONE;
	*dx = GEAR[bonus].dx; *dy = GEAR[bonus].dy; *label = GEAR[bonus].label; *lx = GEAR[bonus].lx; *ly = GEAR[bonus].ly;
	return GEAR[bonus].sprite;
}

char front_letter(int gx, int gy)
{
	if (gx < 0 || gx >= FRONT_GRID_COLS || gy < 0 || gy >= FRONT_GRID_ROWS) return ' ';
	return GRID[gy * FRONT_GRID_COLS + gx];
}

int front_cross_gx(const Front *f) { return f->gx; }
int front_cross_gy(const Front *f) { return f->gy; }
int front_selector_frame(const Front *f) { return (f->tick / SELECTOR_BLINK) & 1; }

int front_side_x(const Front *f)
{
	const int w = f->side != FM_NONE ? front_width(f->side) : 0;
	return (FRONT_VIEW_W - (FRONT_MAIN_W + w + FRONT_SIDE_GAP)) / 2 + FRONT_MAIN_W + FRONT_SIDE_GAP;
}

int front_grid_x(const Front *f) { return front_side_x(f) + 14; }
int front_grid_y(void) { return FRONT_LIST_Y + 20; }

const char *front_title(const Front *f, const Users *users, bool side)
{
	const int menu = side ? f->side : f->main;
	if (menu == FM_NAME) return f->name[0] ? f->name : MENUS[FM_NAME].title;
	static char text[48];
	if (menu == FM_CLASSIC && f->sel_side > 0 && !f->confirm) return CHALLENGE_HINTS[f->sel_side - 1];
	if (f->confirm && (menu == FM_CHALLENGES || tab_menu(menu) || menu == FM_CONTROLS)) return "Reset? A: yes";
	if (menu == FM_CONTROLS && f->capture >= 0) return "Press a button";
	if (menu == FM_CHALLENGES) {
		const User *u = &users->u[f->slot >= 0 && f->slot < USER_COUNT ? f->slot : 0];
		snprintf(text, sizeof text, "Challenges  Level %d", setup_level(u->opt));
		return text;
	}
	if (menu == FM_CREDITS) {
		snprintf(text, sizeof text, "Credits  %d / %d", f->page + 1, front_credit_pages());
		return text;
	}
	if ((menu == FM_NEW || menu == FM_SAVED) && f->slot >= 0 && f->slot < USER_COUNT) return users->u[f->slot].name;
	return in_range(menu) ? MENUS[menu].title : "";
}

static void say(Front *f, int sfx) { f->sfx = sfx; }

static void activate_main(Front *f, int menu, bool reset)
{
	f->main = menu;
	f->side = FM_NONE;
	f->main_active = true;
	f->main_end = FRONT_MAIN_X;
	f->shifting = true;
	f->side_shown = false;
	f->confirm = false;
	f->capture = -1;
	if (reset) f->sel_main = 0;
}

static void open_side(Front *f, int menu)
{
	f->side = menu;
	f->main_active = false;
	f->main_end = (FRONT_VIEW_W - (FRONT_MAIN_W + front_width(menu) + FRONT_SIDE_GAP)) / 2;
	f->shifting = true;
	f->side_shown = false;
	f->sel_side = 0;
	f->confirm = false;
	f->capture = -1;
	if (menu == FM_CREDITS) f->page = 0;
}

static void slot_menu(Front *f)
{
	activate_main(f, (f->saves >> f->slot) & 1 ? FM_SAVED : FM_NEW, true);
}

static void begin_name(Front *f, bool rename)
{
	open_side(f, FM_NAME);
	memset(f->name, 0, sizeof f->name);
	memset(&f->cx, 0, sizeof f->cx);
	memset(&f->cy, 0, sizeof f->cy);
	f->gx = f->gy = 0;
	f->rename = rename;
}

void front_enter(Front *f, int slot, uint8_t saves)
{
	memset(f, 0, sizeof *f);
	f->slot = slot >= 0 && slot < USER_COUNT ? slot : 0;
	f->saves = saves;
	f->main = FM_USERS;
	f->side = FM_NONE;
	f->sel_main = f->slot;
	f->main_active = true;
	f->main_x = f->main_end = FRONT_MAIN_X;
	f->sfx = -1;
	f->delete_slot = -1;
	f->capture = -1;
}

/* One axis of the name grid's crosshair, which glides two pixels a step towards the next cell and springs back when the
   button is let go early. `grid` is the cell it was over last step, `half` how far a released move may have got. */
static void axis_step(FrontAxis *a, bool plus, bool minus, int cells, int spacing, int half, int grid)
{
	if (a->pos != a->end) {
		a->pos += CROSS_SPEED * a->dir;
		if (a->dir == 1) {
			if (a->pos >= a->end) {
				if (plus && a->end / spacing < cells - 1) a->end += spacing;
				else { a->pos = a->end; a->rebound = false; }
			} else if (!plus && !a->rebound && a->pos <= a->end - half) {
				a->end -= spacing; a->dir = -1; a->rebound = true;
			}
		} else if (a->dir == -1) {
			if (a->pos <= a->end) {
				if (minus && grid > 0) a->end -= spacing;
				else { a->pos = a->end; a->rebound = false; }
			} else if (!minus && !a->rebound && a->pos >= a->end + half) {
				a->end += spacing; a->dir = 1; a->rebound = true;
			}
		}
	} else {
		if (plus && grid < cells - 1) { a->dir = 1; a->end += spacing; }
		if (minus && grid > 0) { a->dir = -1; a->end -= spacing; }
	}
}

static FrontAction name_step(Front *f, Users *users, uint32_t pressed, uint32_t held)
{
	axis_step(&f->cx, held & UI_RIGHT, held & UI_LEFT, FRONT_GRID_COLS, FRONT_GRID_W, 8, f->gx);
	axis_step(&f->cy, held & UI_DOWN, held & UI_UP, FRONT_GRID_ROWS, FRONT_GRID_H, 13, f->gy);
	f->gx = f->cx.pos / FRONT_GRID_W;
	f->gy = f->cy.pos / FRONT_GRID_H;
	const size_t len = strlen(f->name);
	if (pressed & UI_OK) {
		const char c = front_letter(f->gx, f->gy);
		if (c == '!' || c == '@') {
			if (!len) { say(f, SFX_ERROR); return FRONT_NONE; }
			if (f->rename) users_rename(users, f->slot, f->name);
			else users_register(users, f->slot, f->name);
			f->out |= FRONT_USERS_DIRTY;
			activate_main(f, FM_USERS, true);
			f->sel_main = f->slot;
			f->rename = false;
			say(f, SFX_KINSTONE);
		} else if (c == '#' || c == '$') {
			activate_main(f, FM_USERS, true);
			say(f, SFX_THROW);
		} else if (len < USER_NAME_MAX) {
			f->name[len] = c;
			say(f, SFX_TEXT);
		}
		return FRONT_NONE;
	}
	if (pressed & UI_BACK) {
		if (len) { f->name[len - 1] = 0; say(f, SFX_THROW); }
		else { activate_main(f, FM_USERS, true); say(f, SFX_THROW); }
	}
	return FRONT_NONE;
}

static FrontAction settings_step(Front *f, FrontSettings *st, uint32_t pressed)
{
	const int delta = (pressed & UI_RIGHT) ? 1 : (pressed & UI_LEFT) ? -1 : 0;
	if (f->sel_side >= 3 && f->sel_side <= 7) {
		if (!(pressed & (UI_LEFT | UI_RIGHT | UI_OK))) return FRONT_NONE;
		bool *enabled = f->sel_side == 3 ? &st->crt : f->sel_side == 4 ? &st->widescreen :
		    f->sel_side == 5 ? &st->fixed_camera : f->sel_side == 6 ? &st->hires_2d : &st->strong_3d;
		*enabled = !*enabled;
		say(f, SFX_TEXT);
		return FRONT_VOLUME;
	}
	if (f->sel_side == 0 || !delta) return FRONT_NONE;
	int *v = f->sel_side == 1 ? &st->sfx : &st->music;
	if (*v + delta < 0 || *v + delta > VOLUME_MAX) return FRONT_NONE;
	*v += delta;
	say(f, SFX_TEXT);
	return FRONT_VOLUME;
}

static void back_to_start(Front *f, int row)
{
	f->side = FM_START;
	f->sel_side = row;
	f->confirm = false;
}

/* The Preset row: Hero's Path, Second Quest, Master Quest, then the player's own mix once there is one. */
static void preset_cycle(Front *f, User *u, int delta)
{
	const int now = setup_preset_of(u->opt);
	if (now == PRESET_CUSTOM) { memcpy(f->custom, u->opt, GO_COUNT); f->has_custom = true; }
	const int count = PRESET_CUSTOM + (f->has_custom ? 1 : 0);
	const int next = (now + delta + count) % count;
	if (next == PRESET_CUSTOM) memcpy(u->opt, f->custom, GO_COUNT);
	else setup_preset(u->opt, next);
}

static void option_cycle(User *u, int option, int delta)
{
	const int n = setup_values(option);
	u->opt[option] = (uint8_t)((u->opt[option] + delta + n) % n);
}

/* L and R turn the pages of the challenges, which wrap round: Survival, Dungeon, Restrictions, then the original's seven. */
static void turn_tab(Front *f, int delta)
{
	const int page = (tab_page(f->side) + delta + FRONT_TABS) % FRONT_TABS;
	f->side = FM_SURVIVAL + page;
	f->sel_side = 0;
}

static void reset_options(Front *f, Users *users, FrontSettings *st, int menu)
{
	User *u = &users->u[f->slot];
	if (menu == FM_CHALLENGES) { memset(u->opt, 0, GO_COUNT); u->challenges = 0; }
	else if (menu == FM_CLASSIC) u->challenges = 0;
	else if (tab_menu(menu)) for (int r = 0; r < setup_page_size(tab_page(menu)); r++) u->opt[setup_page_option(tab_page(menu), r)] = 0;
	else if (menu == FM_CONTROLS) controls_defaults(&st->keys);
	f->out |= FRONT_USERS_DIRTY;
}

/* Changing the value under the cursor of a challenge page: A and Right go on, Left goes back. */
static void tab_adjust(Front *f, User *u, int menu, int sel, int delta)
{
	if (menu == FM_CLASSIC) {
		u->challenges ^= (uint8_t)(1u << (sel - 1));
	} else {
		const int option = front_row_option(menu, sel);
		if (option < 0) return;
		option_cycle(u, option, delta);
	}
	f->out |= FRONT_USERS_DIRTY;
	say(f, SFX_TEXT);
}

static FrontAction character_step(Front *f, User *u, uint32_t pressed)
{
	int c = f->char_sel;
	if (pressed & UI_DOWN) c = (c + 3) % CHARACTER_COUNT;
	if (pressed & UI_UP) c = (c + CHARACTER_COUNT - 3) % CHARACTER_COUNT;
	if (pressed & UI_RIGHT) c = (c + 1) % CHARACTER_COUNT;
	if (pressed & UI_LEFT) c = (c + CHARACTER_COUNT - 1) % CHARACTER_COUNT;
	if (c != f->char_sel) { f->char_sel = c; say(f, SFX_TEXT); }
	if (pressed & UI_OK) {
		u->character = (uint8_t)c;
		f->out |= FRONT_USERS_DIRTY;
		back_to_start(f, 1);
		say(f, SFX_TEXT_DONE);
	} else if (pressed & UI_BACK) {
		back_to_start(f, 1);
		say(f, SFX_THROW);
	}
	return FRONT_NONE;
}

static FrontAction pages_step(Front *f, uint32_t pressed)
{
	const int pages = front_credit_pages();
	if (pressed & (UI_RIGHT | UI_R | UI_OK)) { f->page = (f->page + 1) % pages; say(f, SFX_TEXT); }
	if (pressed & (UI_LEFT | UI_L)) { f->page = (f->page + pages - 1) % pages; say(f, SFX_TEXT); }
	if (pressed & UI_BACK) { activate_main(f, FM_OPTIONS, false); f->sel_main = 3; say(f, SFX_THROW); }
	return FRONT_NONE;
}

/* The remapper: A on a control waits for the next pad button. Start stays the pause button and is not offered; a tap on the touch screen gives up. */
static FrontAction capture_step(Front *f, FrontSettings *st, uint32_t pressed)
{
	static const struct { uint32_t ui; int pad; } PADS[PAD_COUNT] = {
		{ UI_OK, PAD_A }, { UI_BACK, PAD_B }, { UI_X, PAD_X }, { UI_Y, PAD_Y }, { UI_L, PAD_L }, { UI_R, PAD_R }, { UI_SELECT, PAD_SELECT },
		{ UI_ZL, PAD_ZL }, { UI_ZR, PAD_ZR },
	};
	if (pressed & UI_TOUCH) { f->capture = -1; say(f, SFX_THROW); return FRONT_NONE; }
	for (int i = 0; i < PAD_COUNT; i++) {
		if (!(pressed & PADS[i].ui)) continue;
		controls_bind(&st->keys, f->capture, PADS[i].pad);
		f->capture = -1;
		say(f, SFX_TEXT_DONE);
		return FRONT_VOLUME;
	}
	return FRONT_NONE;
}

/* What choosing row `sel` of `menu` does; the original's Menu_Step with its sounds. */
static FrontAction choose(Front *f, Users *users, int menu, int sel)
{
	User *u = &users->u[f->slot];
	switch (menu) {
	case FM_USERS:
		if (sel == USER_COUNT) return FRONT_QUIT;
		f->slot = sel;
		say(f, SFX_TEXT_DONE);
		if (!users->u[sel].used) begin_name(f, false);
		else slot_menu(f);
		break;
	case FM_NEW:
	case FM_SAVED: {
		const int row = menu == FM_SAVED ? sel : sel + 1; /* the rows after Continue are the same in both menus */
		say(f, SFX_TEXT_DONE);
		switch (row) {
		case 0: return FRONT_CONTINUE;
		case 1: open_side(f, FM_START); break;
		case 2: activate_main(f, FM_OPTIONS, true); break;
		case 3: open_side(f, FM_STATS); break;
		default: activate_main(f, FM_USERS, true); f->sel_main = f->slot; say(f, SFX_THROW); break;
		}
		break;
	}
	case FM_START:
		switch (sel) {
		case 0: say(f, SFX_TEXT_DONE); return FRONT_START;
		case 1: f->side = FM_CHARACTER; f->char_sel = u->character < CHARACTER_COUNT ? u->character : 0; f->sel_side = 0; say(f, SFX_TEXT_DONE); break;
		case 2: f->side = FM_BONUS; f->sel_side = u->bonus < BONUS_COUNT ? u->bonus : 0; say(f, SFX_TEXT_DONE); break;
		case 3: f->side = FM_CHALLENGES; f->sel_side = 0; say(f, SFX_TEXT_DONE); break;
		default: slot_menu(f); say(f, SFX_THROW); break;
		}
		break;
	case FM_STATS:
		slot_menu(f);
		say(f, SFX_THROW);
		break;
	case FM_BONUS:
		u->bonus = (uint8_t)sel;
		f->out |= FRONT_USERS_DIRTY;
		back_to_start(f, 2);
		say(f, SFX_TEXT_DONE);
		break;
	case FM_CHALLENGES:
		switch (sel) {
		case 0: back_to_start(f, 3); say(f, SFX_THROW); break;
		case 1: preset_cycle(f, u, 1); f->out |= FRONT_USERS_DIRTY; say(f, SFX_TEXT); break;
		case 2: f->side = FM_CLASSIC; f->sel_side = 0; say(f, SFX_TEXT_DONE); break;
		case 3: case 4: case 5: f->side = FM_SURVIVAL + sel - 3; f->sel_side = 0; say(f, SFX_TEXT_DONE); break;
		default: f->confirm = true; say(f, SFX_TEXT); break;
		}
		break;
	case FM_SURVIVAL: case FM_DUNGEON: case FM_RESTRICT: case FM_CLASSIC:
		if (sel == 0) { f->side = FM_CHALLENGES; f->sel_side = menu == FM_CLASSIC ? 2 : 3 + tab_page(menu); say(f, SFX_THROW); }
		else tab_adjust(f, u, menu, sel, 1);
		break;
	case FM_CHARACTER:
		return character_step(f, u, UI_OK);
	case FM_OPTIONS:
		switch (sel) {
		case 0: slot_menu(f); say(f, SFX_THROW); break;
		case 1: open_side(f, FM_CONTROLS); say(f, SFX_TEXT_DONE); break;
		case 2: open_side(f, FM_SETTINGS); say(f, SFX_TEXT_DONE); break;
		case 3: open_side(f, FM_CREDITS); say(f, SFX_TEXT_DONE); break;
		default: activate_main(f, FM_USER, true); say(f, SFX_TEXT_DONE); break;
		}
		break;
	case FM_SETTINGS:
		if (sel == 0) { activate_main(f, FM_OPTIONS, false); f->sel_main = 2; say(f, SFX_THROW); }
		break;
	case FM_CONTROLS:
		if (sel == 0) { activate_main(f, FM_OPTIONS, false); f->sel_main = 1; say(f, SFX_THROW); }
		else { f->capture = sel - 1; say(f, SFX_TEXT_DONE); }
		break;
	case FM_CREDITS:
		return pages_step(f, UI_BACK);
	case FM_USER:
		if (sel == 0) { activate_main(f, FM_OPTIONS, false); f->sel_main = 4; say(f, SFX_THROW); }
		else if (sel == 1) { begin_name(f, true); say(f, SFX_THROW); }
		else { open_side(f, FM_DELETE); say(f, SFX_THROW); }
		break;
	case FM_DELETE:
		if (sel == 0) { activate_main(f, FM_USER, false); f->sel_main = 2; say(f, SFX_THROW); break; }
		users_delete(users, f->slot);
		f->saves &= (uint8_t)~(1u << f->slot);
		f->out |= FRONT_USERS_DIRTY | FRONT_DELETE_SAVE;
		f->delete_slot = f->slot;
		activate_main(f, FM_USERS, true);
		say(f, SFX_KINSTONE);
		break;
	default:
		break;
	}
	return FRONT_NONE;
}

/* The row B counts as choosing in each menu: its Back (or No) row. */
static int back_row(int menu)
{
	switch (menu) {
	case FM_NEW: return 3;
	case FM_SAVED: return 4;
	case FM_START: return 4;
	case FM_BONUS: return -2; /* closes without choosing */
	case FM_USERS: return -3;
	default: return 0;
	}
}

FrontAction front_step(Front *f, Users *users, FrontSettings *st, uint32_t pressed, uint32_t held)
{
	f->sfx = -1;
	f->tick++;
	if (f->shifting) {
		const int dir = f->main_end >= f->main_x ? 1 : -1;
		int x = f->main_x + dir * FRONT_SLIDE;
		if ((dir == 1 && x >= f->main_end) || (dir == -1 && x <= f->main_end)) { x = f->main_end; f->shifting = false; }
		f->main_x = x;
		if (f->shifting) return FRONT_NONE;
		if (f->side != FM_NONE) f->side_shown = true;
	}
	const int menu = f->side != FM_NONE ? f->side : f->main;
	int *sel = f->side != FM_NONE ? &f->sel_side : &f->sel_main;
	if (f->capture >= 0) return capture_step(f, st, pressed);
	if (f->confirm) {
		if (pressed & (UI_OK | UI_X)) {
			reset_options(f, users, st, menu);
			f->confirm = false;
			say(f, SFX_KINSTONE);
			return menu == FM_CONTROLS ? FRONT_VOLUME : FRONT_NONE;
		}
		if (pressed) { f->confirm = false; say(f, SFX_THROW); }
		return FRONT_NONE;
	}
	if (MENUS[menu].selector) {
		const int n = MENUS[menu].count;
		if (pressed & UI_DOWN) { *sel = (*sel + 1) % n; say(f, SFX_TEXT); }
		if (pressed & UI_UP) { *sel = (*sel + n - 1) % n; say(f, SFX_TEXT); }
	}
	if (menu == FM_NAME) return name_step(f, users, pressed, held);
	if (menu == FM_CHARACTER) return character_step(f, &users->u[f->slot], pressed);
	if (menu == FM_CREDITS) return pages_step(f, pressed);
	if (menu == FM_CHALLENGES && *sel == 1 && (pressed & (UI_LEFT | UI_RIGHT))) {
		preset_cycle(f, &users->u[f->slot], (pressed & UI_RIGHT) ? 1 : -1);
		f->out |= FRONT_USERS_DIRTY;
		say(f, SFX_TEXT);
		return FRONT_NONE;
	}
	if (tab_menu(menu)) {
		if (pressed & (UI_L | UI_R)) { turn_tab(f, (pressed & UI_R) ? 1 : -1); say(f, SFX_TEXT); return FRONT_NONE; }
		if (pressed & UI_X) { f->confirm = true; say(f, SFX_TEXT); return FRONT_NONE; }
		if (*sel > 0 && (pressed & (UI_LEFT | UI_RIGHT)) && menu != FM_CLASSIC) {
			tab_adjust(f, &users->u[f->slot], menu, *sel, (pressed & UI_RIGHT) ? 1 : -1);
			return FRONT_NONE;
		}
	}
	if (menu == FM_CONTROLS && (pressed & UI_X)) { f->confirm = true; say(f, SFX_TEXT); return FRONT_NONE; }
	if (menu == FM_SETTINGS) {
		FrontAction a = settings_step(f, st, pressed);
		if (a != FRONT_NONE) return a;
	}
	if (pressed & UI_BACK) {
		const int row = back_row(menu);
		if (row == -3) { say(f, SFX_THROW); return FRONT_TITLE; }
		if (row == -2) { back_to_start(f, 2); say(f, SFX_THROW); return FRONT_NONE; }
		*sel = row;
		pressed |= UI_OK;
	}
	if (pressed & UI_OK) return choose(f, users, menu, *sel);
	return FRONT_NONE;
}
