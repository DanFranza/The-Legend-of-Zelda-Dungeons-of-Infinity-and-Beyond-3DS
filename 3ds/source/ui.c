#include "game_int.h"
#include "ui.h"
#include "map.h"
#include "village_arcade.h"
#include <stdio.h>
#include <string.h>

#define SETTINGS_MAGIC 0x53494F44u /* "DOIS" */
#define SETTINGS_BASE 8 /* magic, the volumes, the screen effect and display mode */
#define SETTINGS_OLD 5 /* the controls before Map, Strafe and HUD: one byte each, in the order sword, action, item, cycle, inventory */
#define SETTINGS_KEYS_SIZE (SETTINGS_BASE + 2 * CV_COUNT) /* then one 16-bit button mask for each control, low byte first */
#define SETTINGS_CAMERA_SIZE (SETTINGS_KEYS_SIZE + 1) /* v58/v59 fixed-screen preference */
#define SETTINGS_SIZE (SETTINGS_KEYS_SIZE + 3) /* then 800px 2D and strong 3D preferences */

void ui_init(Ui *u, uint8_t saves)
{
	memset(u, 0, sizeof *u);
	u->saves = saves;
	arcade_init(&u->arc, 1);
	users_init(&u->users);
	u->sfx_vol = 8; u->music_vol = 6; u->crt = true; u->strong_3d = true;
	controls_defaults(&u->keys);
	u->front.sfx = -1;
	ui_to_title(u);
}

void ui_to_title(Ui *u)
{
	u->screen = SCR_TITLE;
	u->cursor = 0;
	u->inventory_cols = 0;
	title_init(&u->title);
	u->title_events = 0;
	u->credits_on = false;
	u->credits_timer = CREDITS_START;
}

int ui_inventory_use(const InventorySlot *s)
{
	return game_inventory_item_use(s);
}

static void inventory_legacy_add(const Game *g, InventorySlot *cells, int cls, int variant, int amount, bool separate)
{
	const bool stack = cls == 13 || cls == 33;
	int represented = 0, first_stack = -1;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		if (cells[i].item_class != cls || (cls != 7 && cells[i].item_index != variant)) continue;
		if (!separate && !stack) return;
		if (!cells[i].enabled) continue;
		represented += cells[i].amount;
		if (stack && first_stack < 0) first_stack = i;
	}
	if (separate || stack) {
		amount -= represented;
		if (amount <= 0) return;
	}
	if (first_stack >= 0) { cells[first_stack].amount += amount; return; }
	const int cols = inventory_columns(g->p.bag, g->p.extra_start_slots), limit = inventory_capacity(g->p.bag, g->p.extra_start_slots);
	for (int i = cols; i < limit; i++) if (cells[i].item_class == -1) {
		cells[i] = (InventorySlot){ cls, variant, separate ? 1 : amount, 1 };
		if (!separate || --amount <= 0) return;
	}
}

void ui_inventory_cells(const Game *g, InventorySlot out[INVENTORY_SLOT_COUNT])
{
	const Player *p = &g->p;
	memcpy(out, p->inventory, sizeof p->inventory);
	int cols = inventory_columns(p->bag, p->extra_start_slots);
	/* These two reserved positions expose the port's current ammunition model. */
	if (p->items & ITEM_ARROW_QUIVER) out[cols - 3] = (InventorySlot){ 0, 0, p->quiver, 1 };
	out[cols - 2] = (InventorySlot){ (p->items & ITEM_BOMB_BAG) ? 4 : 5, 0, p->bombs, 1 };
	if (p->items & ITEM_GEM_BAG) out[cols - 1] = (InventorySlot){ 15, 0, 0, 1 };
	if (p->items & ITEM_BOOMERANG) inventory_legacy_add(g, out, 6, 0, 0, false);
	if (p->items & ITEM_BOW) inventory_legacy_add(g, out, 7, 0, 0, false);
	if (p->items & ITEM_HOOKSHOT) inventory_legacy_add(g, out, 19, 0, 0, false);
	if (p->items & ITEM_CAPE) inventory_legacy_add(g, out, 9, 0, 0, false);
	for (int i = 0; i < 6; i++) if ((p->rod_owned & (1u << i)) || (i == 2 && (p->items & ITEM_ROD))) inventory_legacy_add(g, out, 39, i, p->rod_charges[i], false);
	for (int i = 0; i < 4; i++) if (p->rings & (1u << i)) inventory_legacy_add(g, out, 38, i, 0, false);
	for (int i = 0; i < 3; i++) if (p->orbs[i]) inventory_legacy_add(g, out, 33, i, p->orbs[i], false);
	for (int i = 0; i < FOOD_COUNT; i++) if (p->food[i]) inventory_legacy_add(g, out, 13, i, p->food[i], false);
	inventory_legacy_add(g, out, 36, 0, p->potions, true);
	inventory_legacy_add(g, out, 36, 1, p->potion_extra[0], true);
	inventory_legacy_add(g, out, 36, 2, p->potion_extra[1], true);
	inventory_legacy_add(g, out, 36, 3, p->antidotes, true);
	inventory_legacy_add(g, out, 36, 4, p->potion_extra[2], true);
}

bool ui_inventory_enabled(const Game *g, const InventorySlot *cells, int index)
{
	const int cols = inventory_columns(g->p.bag, g->p.extra_start_slots), cap = inventory_capacity(g->p.bag, g->p.extra_start_slots);
	if (index >= 32 && index < INVENTORY_SLOT_COUNT) return (g->p.items & ITEM_GEM_BAG) && cells[index].enabled;
	if (index < 0 || index >= cap) return false;
	if (index < cols && index != cols - 2 && !(index == cols - 3 && (g->p.items & ITEM_ARROW_QUIVER)) &&
	    !(index == cols - 1 && (g->p.items & ITEM_GEM_BAG))) return false;
	return cells[index].item_class == -1 || cells[index].enabled;
}

bool ui_inventory_action_enabled(const Game *g, const InventorySlot *slot, int index, int action)
{
	if (!slot || !slot->enabled || slot->item_class < 0) return false;
	if (action == 0) { if (slot->item_class == 4 && slot->amount == 0) return false; int use = ui_inventory_use(slot); return use >= 0 && game_item_owned(&g->p, use); }
	if (action == 1) return game_inventory_can_use(g, slot);
	return action == 3 || (action == 2 && game_inventory_can_drop(g, index));
}

const char *ui_inventory_info(const InventorySlot *s)
{
	if (!s) return "";
	switch (s->item_class) {
	case 0: return "Raises arrow capacity to 80.";
	case 4: return "Raises bomb capacity to 16.";
	case 5: return "Use to lift. Interact to throw.";
	case 6: return "Stuns enemies and retrieves items.";
	case 7: return "Shoots arrows at enemies.";
	case 9: return "Makes Link invisible while using magic.";
	case 13: return "Restores health when eaten.";
	case 14: return "Trade gems in pairs at Zora's pond.";
	case 35: return "Restores three hearts.";
	case 48:
		if (s->item_index == 3) return "Equip for free magic or a magic potion.";
		if (s->item_index == 4) return "Equip for free food or a health item.";
		if (s->item_index == 5) return "Equip for a free treasure chest.";
		return "Equip to discount one shop purchase.";
	case 15: return "Right: open the six gem and Kinstone cases.";
	case 23: return s->item_index == KINSTONE_UNTYPED ? "Older fragment with no recorded color." : "A colored half of a Kinstone.";
	case 19: return "Reaches objects and stuns enemies.";
	case 33: return s->item_index == 0 ? "Use to lift; throw to unleash fire towers." : s->item_index == 1 ? "Use to lift; throw to unleash ice towers." : "Use to lift; throw to release two fairies.";
	case 36: return s->item_index == 3 ? "Removes an active curse." : "Restores health, magic, or both.";
	case 38: return s->item_index == 0 ? "Converts magic into health." : s->item_index == 1 ? "Converts magic into rupees." : s->item_index == 2 ? "Converts magic into bombs." : "Converts magic into arrows.";
	case 39: return s->item_index == 0 ? "Turns enemies to stone; needs charges." : s->item_index == 1 ? "Freezes enemies; needs charges." : s->item_index == 2 ? "Ignites enemies; needs charges." : s->item_index == 3 ? "Turns enemies into bombs; needs charges." : s->item_index == 4 ? "Turns enemies into hearts; needs charges." : "Turns enemies into rupees; needs charges.";
	default: return "No description available.";
	}
}

/* Moves the cursor by `step` inside a list of `count` entries. */
static void move(Ui *u, int count, int step)
{
	u->cursor = (u->cursor + step + count) % count;
}

static void open(Ui *u, Screen s, int cursor)
{
	u->screen = s;
	u->cursor = cursor;
}

static void inventory_materialize(Game *g)
{
	InventorySlot cells[INVENTORY_SLOT_COUNT]; ui_inventory_cells(g, cells);
	const int cols = inventory_columns(g->p.bag, g->p.extra_start_slots);
	const int cap = inventory_capacity(g->p.bag, g->p.extra_start_slots);
	/* Move projected legacy items into real, free cells before enabling DROP. */
	for (int i = cols; i < cap; i++) {
		InventorySlot *real = &g->p.inventory[i];
		if (real->item_class == -1 && cells[i].item_class >= 0) *real = cells[i];
		else if ((real->item_class == 13 || real->item_class == 33) && real->enabled && cells[i].amount > real->amount)
			real->amount = cells[i].amount;
	}
	game_inventory_sync_gems(&g->p);
}

static void open_inventory(Ui *u, Game *g)
{
	game_inventory_compact(g);
	inventory_materialize(g);
	InventorySlot cells[INVENTORY_SLOT_COUNT]; ui_inventory_cells(g, cells);
	const int cols = inventory_columns(g->p.bag, g->p.extra_start_slots), cap = inventory_capacity(g->p.bag, g->p.extra_start_slots);
	int cursor = cols;
	const int equipped = game_inventory_equipped(&g->p);
	for (int i = 0; i < cap; i++) {
		if (!ui_inventory_enabled(g, cells, i) || ui_inventory_use(&cells[i]) != g->p.sel) continue;
		const int v = cells[i].item_index;
		if ((g->p.sel == USE_ROD && v != g->p.rod_kind) || (g->p.sel == USE_RING && v != g->p.ring_kind) ||
		    (g->p.sel == USE_ORB && v != g->p.orb_kind) || (g->p.sel == USE_POTION && v != (g->p.potion_kind == 3 ? 4 : g->p.potion_kind))) continue;
		cursor = i; if (equipped == 0 || equipped == i + 1) break;
	}
	if (u->inventory_cols > 0) {
		int remembered = u->inventory_focus;
		if (remembered >= 32) {
			bool any = false;
			for (int i = 32; i < INVENTORY_SLOT_COUNT; i++) any |= cells[i].item_class >= 0;
			if (!any) remembered = cols - 1;
		} else if (remembered < u->inventory_cols) {
			remembered += cols - u->inventory_cols;
		} else {
			const int col = remembered % u->inventory_cols;
			remembered = remembered / u->inventory_cols * cols + (col < cols ? col : cols - 1);
		}
		if (ui_inventory_enabled(g, cells, remembered)) cursor = remembered;
	}
	u->inventory_focus = cursor;
	u->inventory_cols = cols;
	u->inventory_menu = u->inventory_info = false; u->inventory_action = 0;
	open(u, SCR_INVENTORY, cursor);
}

/* The intro plays on its own; once it lets the player in, A or Start opens the player menus. */
static UiAction title(Ui *u, uint32_t pressed)
{
	u->title_events = title_step(&u->title);
	if (u->title.allow_start && (pressed & (u->credits_on ? UI_START : UI_OK | UI_START))) {
		u->credits_on = false;
		u->screen = SCR_FRONT;
		front_enter(&u->front, u->slot, u->saves);
		return ACT_NONE;
	}
	if (u->credits_on) {
		credits_step(&u->credits, pressed & UI_OK, u->held & UI_DOWN);
		if (u->credits.done) { u->credits_on = false; u->credits_timer = CREDITS_RESTART; }
	} else if (u->credits_timer > 0 && --u->credits_timer == 0) {
		credits_init(&u->credits);
		u->credits_on = true;
	}
	return ACT_NONE;
}

static UiAction front(Ui *u, uint32_t pressed)
{
	FrontSettings st = { u->sfx_vol, u->music_vol, u->crt, u->keys, u->widescreen, u->fixed_camera, u->hires_2d, u->strong_3d };
	const FrontAction a = front_step(&u->front, &u->users, &st, pressed, u->held);
	u->sfx_vol = st.sfx; u->music_vol = st.music; u->crt = st.crt; u->keys = st.keys;
	u->widescreen = st.widescreen; u->fixed_camera = st.fixed_camera;
	u->hires_2d = st.hires_2d; u->strong_3d = st.strong_3d;
	switch (a) {
	case FRONT_START: u->slot = u->front.slot; u->screen = SCR_PLAY; return ACT_NEW_GAME;
	case FRONT_CONTINUE: u->slot = u->front.slot; u->screen = SCR_PLAY; return ACT_CONTINUE;
	case FRONT_QUIT: return ACT_QUIT;
	case FRONT_TITLE: ui_to_title(u); return ACT_NONE;
	case FRONT_VOLUME: return ACT_VOLUME;
	default: return ACT_NONE;
	}
}

static UiAction pause(Ui *u, uint32_t pressed)
{
	if (pressed & (UI_START | UI_BACK)) { open(u, SCR_PLAY, 0); return ACT_NONE; }
	if (pressed & UI_UP) move(u, PAUSE_COUNT, -1);
	if (pressed & UI_DOWN) move(u, PAUSE_COUNT, 1);
	if (!(pressed & UI_OK)) return ACT_NONE;
	switch (u->cursor) {
	case PAUSE_RESUME: open(u, SCR_PLAY, 0); return ACT_NONE;
	case PAUSE_ARCADE: u->arcade_from_village = false; open(u, SCR_ARCADE, ARC_SLOT); return ACT_NONE;
	case PAUSE_OPTIONS: open(u, SCR_OPTIONS, OPT_SFX); return ACT_NONE;
	default: ui_to_title(u); return ACT_TO_TITLE;
	}
}

static UiAction tent_menu(Ui *u, uint32_t pressed)
{
	if (pressed & (UI_BACK | UI_START)) { open(u, SCR_PLAY, 0); return ACT_NONE; }
	if (pressed & (UI_UP | UI_DOWN | UI_LEFT | UI_RIGHT)) u->cursor = (u->cursor + 1) % TENT_COUNT;
	if (!(pressed & UI_OK)) return ACT_NONE;
	if (u->cursor == TENT_NO) { open(u, SCR_PLAY, 0); return ACT_NONE; }
	u->saves |= (uint8_t)(1u << u->slot);
	ui_to_title(u);
	return ACT_TENT_SAVE;
}

static UiAction arcade_menu(Ui *u, uint32_t pressed)
{
	if (pressed & (UI_BACK | UI_START)) { open(u, SCR_PAUSE, PAUSE_ARCADE); return ACT_NONE; }
	if (pressed & UI_UP) move(u, ARC_COUNT, -1);
	if (pressed & UI_DOWN) move(u, ARC_COUNT, 1);
	if (!(pressed & UI_OK)) return ACT_NONE;
	switch (u->cursor) {
	case ARC_SLOT: open(u, SCR_SLOT, 0); break;
	case ARC_CLAW: open(u, SCR_CLAW, 0); break;
	default: open(u, SCR_PAUSE, PAUSE_ARCADE); break;
	}
	return ACT_NONE;
}

static UiAction options(Ui *u, uint32_t pressed)
{
	if (pressed & UI_BACK || (pressed & UI_OK && u->cursor == OPT_BACK)) {
		open(u, SCR_PAUSE, PAUSE_OPTIONS);
		return ACT_NONE;
	}
	if (pressed & UI_UP) move(u, OPT_COUNT, -1);
	if (pressed & UI_DOWN) move(u, OPT_COUNT, 1);
	int delta = (pressed & UI_RIGHT) ? 1 : (pressed & UI_LEFT) ? -1 : 0;
	if (u->cursor >= OPT_CRT && u->cursor <= OPT_DEPTH) {
		if (!delta && !(pressed & UI_OK)) return ACT_NONE;
		bool *enabled = u->cursor == OPT_CRT ? &u->crt : u->cursor == OPT_DISPLAY ? &u->widescreen :
		    u->cursor == OPT_CAMERA ? &u->fixed_camera : u->cursor == OPT_HIRES ? &u->hires_2d : &u->strong_3d;
		*enabled = !*enabled;
		return ACT_VOLUME;
	}
	if (u->cursor == OPT_BACK || !delta) return ACT_NONE;
	int *v = u->cursor == OPT_SFX ? &u->sfx_vol : &u->music_vol;
	int next = *v + delta;
	if (next < 0 || next > VOLUME_MAX) return ACT_NONE;
	*v = next;
	return ACT_VOLUME;
}

/* oGame_Step_1: the HUD control flips Prefs[2] of the player and saves it, whenever the game runs. */
static UiAction hud_toggle(Ui *u)
{
	if (u->slot < 0 || u->slot >= USER_COUNT) return ACT_NONE;
	u->users.u[u->slot].hud_off ^= 1;
	return ACT_HUD;
}

static void inventory_equip(const Ui *u, Game *g, const InventorySlot *s)
{
	const int use = ui_inventory_use(s);
	if (!ui_inventory_action_enabled(g, s, u->cursor, 0)) return;
	if (use == USE_ROD && s->item_index >= 0 && s->item_index < 6) g->p.rod_kind = s->item_index;
	if (use == USE_RING && s->item_index >= 0 && s->item_index < 4) g->p.ring_kind = s->item_index;
	if (use == USE_ORB && s->item_index >= 0 && s->item_index < 3) g->p.orb_kind = s->item_index;
	if (use == USE_POTION && s->item_index >= 0 && s->item_index <= 4 && s->item_index != 3) g->p.potion_kind = s->item_index == 4 ? 3 : s->item_index;
	g->p.sel = use;
	g->p.equipped_cell = g->p.inventory[u->cursor].item_class == s->item_class ? u->cursor + 1 : 0;
}

static UiAction inventory(Ui *u, Game *g, uint32_t pressed)
{
	u->inventory_focus = u->cursor;
	if (u->inventory_info) {
		if (pressed & (UI_OK | UI_BACK)) u->inventory_info = false;
		return ACT_NONE;
	}
	if (u->inventory_menu) {
		if (pressed & UI_BACK) { u->inventory_menu = false; return ACT_NONE; }
		InventorySlot cells[INVENTORY_SLOT_COUNT]; ui_inventory_cells(g, cells);
		const InventorySlot *s = &cells[u->cursor]; int use = ui_inventory_use(s);
		if (pressed & (UI_LEFT | UI_RIGHT)) {
			int dir = (pressed & UI_RIGHT) ? 1 : -1;
			for (int i = 0; i < 4; i++) { u->inventory_action = (u->inventory_action + dir + 4) % 4; if (ui_inventory_action_enabled(g, s, u->cursor, u->inventory_action)) break; }
		}
		if (!(pressed & UI_OK)) return ACT_NONE;
		if (!ui_inventory_action_enabled(g, s, u->cursor, u->inventory_action)) return ACT_NONE;
		if (u->inventory_action == 3) { u->inventory_info = true; u->inventory_menu = false; return ACT_NONE; }
		if (u->inventory_action == 2) {
			if (game_inventory_drop(g, u->cursor)) { inventory_materialize(g); u->inventory_menu = false; }
			return ACT_NONE;
		}
		if (u->inventory_action == 1) {
			if (!game_inventory_use(g, u->cursor, s)) return ACT_NONE;
			if (use != USE_RING) u->inventory_menu = false;
			/* Actions that start in the room resume play immediately. */
			if (g->dlg.active || use == USE_BOMB || use == USE_ORB || use == USE_CAPE) open(u, SCR_PLAY, 0);
			return ACT_INVENTORY_USE;
		}
		inventory_equip(u, g, s);
		u->inventory_menu = false;
		return ACT_NONE;
	}
	if (pressed & (UI_BACK | UI_SELECT | UI_START)) { open(u, SCR_PLAY, 0); return ACT_NONE; }
	if ((pressed & UI_L) && !(pressed & UI_EQUIP)) { open(u, SCR_QUEST, 0); return ACT_NONE; }
	if ((pressed & UI_R) && !(pressed & UI_EQUIP)) { open(u, SCR_COLLECTIONS, 0); return ACT_NONE; }
	InventorySlot cells[INVENTORY_SLOT_COUNT]; ui_inventory_cells(g, cells);
	const int cols = inventory_columns(g->p.bag, g->p.extra_start_slots), cap = inventory_capacity(g->p.bag, g->p.extra_start_slots);
	const bool gem_bag = (g->p.items & ITEM_GEM_BAG) != 0;
	if (u->cursor < 0 || (u->cursor >= cap && !(gem_bag && u->cursor >= 32 && u->cursor < INVENTORY_SLOT_COUNT))) u->cursor = cols;
	if (u->cursor >= 32) {
		const int i = u->cursor - 32;
		int next = u->cursor, stride = 0, steps = 0;
		if ((pressed & UI_LEFT) && !(i & 1)) {
			const int row = i / 2;
			const int target = row == 1 ? 2 * cols - 1 : row == 2 && g->p.bag > 0 ? 3 * cols - 1 : cols - 1;
			next = target;
			while (next > target - cols && !ui_inventory_enabled(g, cells, next)) next--;
			if (next <= target - cols) next = cols - 1;
		} else if (pressed & (UI_LEFT | UI_RIGHT)) { next = 32 + (i ^ 1); }
		else if (pressed & (UI_UP | UI_DOWN)) { stride = pressed & UI_UP ? 4 : 2; steps = 3; }
		for (int j = 0; j < steps; j++) {
			next = 32 + (next - 32 + stride) % 6;
			if (ui_inventory_enabled(g, cells, next)) break;
		}
		if (ui_inventory_enabled(g, cells, next)) u->cursor = next;
	} else if (gem_bag && u->cursor == cols - 1 && (pressed & UI_RIGHT)) {
		if (ui_inventory_enabled(g, cells, 32)) u->cursor = 32;
	}
	else if (pressed & (UI_LEFT | UI_RIGHT)) {
		const int row = u->cursor / cols, dir = (pressed & UI_RIGHT) ? 1 : -1;
		for (int n = 0; n < cols; n++) { u->cursor = row * cols + (u->cursor % cols + dir + cols) % cols; if (ui_inventory_enabled(g, cells, u->cursor)) break; }
	} else if (pressed & (UI_UP | UI_DOWN)) {
		const int dir = (pressed & UI_DOWN) ? cols : -cols;
		for (int n = 0; n < cap / cols; n++) { u->cursor = (u->cursor + dir + cap) % cap; if (ui_inventory_enabled(g, cells, u->cursor)) break; }
	}
	u->inventory_focus = u->cursor;
	if (pressed & UI_EQUIP) inventory_equip(u, g, &cells[u->cursor]);
	else if (pressed & UI_OK) {
		const InventorySlot *s = &cells[u->cursor];
		if (!s->enabled || s->item_class < 0) return ACT_NONE;
		u->inventory_menu = true;
		u->inventory_action = 0;
		while (u->inventory_action < 3 && !ui_inventory_action_enabled(g, s, u->cursor, u->inventory_action))
			u->inventory_action++;
	}
	return ACT_NONE;
}

/* oMap: it fades in, can only be closed once fully open, then fades out; the game waits throughout. */
static UiAction map_screen(Ui *u, uint32_t pressed)
{
	if (!u->map_closing) {
		const bool opening = u->map_alpha < 1;
		map_fade_step(&u->map_alpha, false);
		if (opening) return ACT_NONE;
		u->map_blink = (u->map_blink + MAP_BLINK) % 360;
		if (!(pressed & (UI_MAP | UI_BACK))) return ACT_NONE;
		u->map_closing = true;
		return ACT_MAP_CLOSE;
	}
	u->map_blink = (u->map_blink + MAP_BLINK) % 360;
	if (map_fade_step(&u->map_alpha, true)) open(u, SCR_PLAY, 0);
	return ACT_NONE;
}

HudRect ui_hud_rect(HudTarget target)
{
	static const HudRect bounds[HUD_TARGET_COUNT] = {
		[HUD_ITEM] = { 8, 131, 174, 42 },
		[HUD_INVENTORY] = { 8, 203, 98, 31 },
		[HUD_MAP] = { 111, 203, 98, 31 },
		[HUD_PAUSE] = { 214, 203, 98, 31 },
	};
	return target > HUD_NONE && target < HUD_TARGET_COUNT ? bounds[target] : (HudRect){0};
}

bool ui_hud_hidden(const Ui *u)
{
	return u->slot >= 0 && u->slot < USER_COUNT && u->users.u[u->slot].hud_off;
}

bool ui_hud_map_available(const Game *g)
{
	return g->level > 0 && !g->outside && !g->tent && !game_no_map(g);
}

bool ui_hud_enabled(const Ui *u, const Game *g, HudTarget target)
{
	if (ui_hud_hidden(u) || target <= HUD_NONE || target >= HUD_TARGET_COUNT) return false;
	if (u->screen == SCR_MAP) return target == HUD_MAP && !u->map_closing && u->map_alpha >= 1;
	if (u->screen != SCR_PLAY || g->village_machine || g->boss.intro_phase || !game_can_open_menu(g)) return false;
	return target != HUD_MAP || ui_hud_map_available(g);
}

HudTarget ui_hud_touch(const Ui *u, const Game *g, int x, int y)
{
	for (HudTarget t = HUD_ITEM; t < HUD_TARGET_COUNT; t++) {
		const HudRect r = ui_hud_rect(t);
		if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h && ui_hud_enabled(u, g, t)) return t;
	}
	return HUD_NONE;
}

UiAction ui_step(Ui *u, Game *g, uint32_t pressed)
{
	switch (u->screen) {
	case SCR_TITLE: return title(u, pressed);
	case SCR_FRONT: return front(u, pressed);
	case SCR_PAUSE: return pause(u, pressed);
	case SCR_TENT: return tent_menu(u, pressed);
	case SCR_OPTIONS: return options(u, pressed);
	case SCR_ARCADE: return arcade_menu(u, pressed);
	case SCR_POKER:
		if (poker_step(&u->arc, &g->p, game_rupee_cap(g) - game_stolen_rupees(g), pressed)) open(u, SCR_PLAY, 0);
		return ACT_NONE;
	case SCR_SLOT:
		u->arc.rupee_cap = game_rupee_cap(g) - game_stolen_rupees(g);
		if (slot_step(&u->arc, &g->p, pressed)) open(u, u->arcade_from_village ? SCR_PLAY : SCR_ARCADE, ARC_SLOT);
		return ACT_NONE;
	case SCR_CLAW:
		u->arc.max_hp = game_max_hp(g);
		u->arc.slot_cap = game_slot_cap(g);
		u->arc.no_food = g->opt[GO_NO_FOOD] != 0;
		u->arc.no_heal = game_cursed(g, CE_HEALTH);
		u->arc.no_magic = game_cursed(g, CE_MAGIC);
		if (claw_step(&u->arc, &g->p, pressed, u->held)) open(u, u->arcade_from_village ? SCR_PLAY : SCR_ARCADE, ARC_CLAW);
		return ACT_NONE;
	case SCR_INVENTORY: return inventory(u, g, pressed);
	case SCR_COLLECTIONS:
		if (pressed & UI_R) open(u, SCR_EXTRA, 0);
		else if (pressed & (UI_L | UI_BACK)) open_inventory(u, g);
		else if (pressed & (UI_SELECT | UI_START)) open(u, SCR_PLAY, 0);
		return ACT_NONE;
	case SCR_EXTRA:
		if (pressed & UI_R) open(u, SCR_QUEST, 0);
		else if (pressed & UI_L) open(u, SCR_COLLECTIONS, 0);
		else if (pressed & (UI_BACK | UI_START | UI_SELECT)) open(u, SCR_PLAY, 0);
		else {
			if (pressed & (UI_UP | UI_LEFT)) u->cursor = (u->cursor + 2) % 3;
			if (pressed & (UI_DOWN | UI_RIGHT)) u->cursor = (u->cursor + 1) % 3;
			if ((pressed & UI_X) && u->cursor == 0) game_ring_next(&g->p);
			if ((pressed & UI_X) && u->cursor == 2) game_orb_next(&g->p);
			if (pressed & UI_OK) { int selected = u->cursor == 0 ? USE_RING : u->cursor == 1 ? USE_CAPE : USE_ORB; if (game_item_owned(&g->p, selected)) g->p.sel = selected; }
		}
		return ACT_NONE;
	case SCR_QUEST:
		if (pressed & UI_L) open(u, SCR_EXTRA, 0);
		else if (pressed & UI_R) open_inventory(u, g);
		else if (pressed & (UI_BACK | UI_START | UI_SELECT)) open(u, SCR_PLAY, 0);
		else {
			if (pressed & UI_UP) move(u, g->outside ? 8 : 7, -1);
			if (pressed & UI_DOWN) move(u, g->outside ? 8 : 7, 1);
			if ((pressed & UI_OK) && g->outside && u->cursor == 7 && !g->swordless) {
				g->sword_left = !g->sword_left;
				g->p.sword = g->sword_left ? -1 : 0;
				game_sword_cancel(&g->p);
			}
			if ((pressed & UI_OK) && u->cursor == 3 && (g->p.quest.items & VQ_POWDER)) {
				if (!game_quest_use_powder(g)) dialogue_open(&g->dlg, "You cannot use the powder right now.");
				open(u, SCR_PLAY, 0);
			}
			if ((pressed & UI_OK) && u->cursor == 4 && (g->p.quest.items & VQ_MEDALLION)) {
				if (!game_quest_use_medallion(g)) dialogue_open(&g->dlg, "You cannot use Bombos here.");
				open(u, SCR_PLAY, 0);
			}
		}
		return ACT_NONE;
	case SCR_SHOP_CONFIRM:
		if (pressed & (UI_LEFT | UI_RIGHT | UI_UP | UI_DOWN)) u->cursor ^= 1;
		if (pressed & UI_BACK) { game_shop_answer(g, false); open(u, SCR_PLAY, 0); }
		else if (pressed & UI_OK) { game_shop_answer(g, u->cursor == 1); open(u, SCR_PLAY, 0); return ACT_SHOP_ANSWER; }
		return ACT_NONE;
	case SCR_SODA_CONFIRM:
		if (pressed & (UI_LEFT | UI_RIGHT | UI_UP | UI_DOWN)) u->cursor ^= 1;
		if (pressed & UI_BACK) { game_soda_answer(g, false); open(u, SCR_PLAY, 0); }
		else if (pressed & UI_OK) { game_soda_answer(g, u->cursor == 1); open(u, SCR_PLAY, 0); }
		return ACT_NONE;
	case SCR_KINSTONE_CONFIRM:
		if (pressed & (UI_LEFT | UI_RIGHT | UI_UP | UI_DOWN)) u->cursor ^= 1;
		if (pressed & UI_BACK) { game_kinstone_answer(g, false); open(u, SCR_PLAY, 0); }
		else if (pressed & UI_OK) { game_kinstone_answer(g, u->cursor == 1); open(u, SCR_PLAY, 0); }
		return ACT_NONE;
	case SCR_QUEST_CONFIRM:
		if (pressed & (UI_LEFT | UI_RIGHT | UI_UP | UI_DOWN)) u->cursor ^= 1;
		if (pressed & UI_BACK) { game_quest_answer(g, false); open(u, SCR_PLAY, 0); }
		else if (pressed & UI_OK) { game_quest_answer(g, u->cursor == 1); open(u, SCR_PLAY, 0); }
		return ACT_NONE;
	case SCR_MAP:
		if (pressed & UI_HUD) return hud_toggle(u);
		return map_screen(u, pressed);
	case SCR_GAME_OVER:
		if (pressed & UI_DOWN) u->cursor = (u->cursor + 1) % DEATH_COUNT;
		if (pressed & UI_UP) u->cursor = (u->cursor + DEATH_COUNT - 1) % DEATH_COUNT;
		if (!(pressed & (UI_OK | UI_START))) return ACT_NONE;
		if (u->cursor == DEATH_NEW) { open(u, SCR_PLAY, 0); return ACT_RESTART_AFTER_DEATH; }
		if (u->cursor == DEATH_QUIT) return ACT_QUIT;
		ui_to_title(u);
		return ACT_TO_TITLE;
	case SCR_ENDING:
		if (u->cursor < ENDING_HOLD_TICKS) { u->cursor++; return ACT_NONE; }
		if (u->cursor == ENDING_HOLD_TICKS && !(pressed & (UI_OK | UI_BACK | UI_START | UI_SELECT | UI_MAP | UI_X | UI_Y))) return ACT_NONE;
		if (++u->cursor < ENDING_HOLD_TICKS + ENDING_FADE_TICKS) return ACT_NONE;
		ui_to_title(u);
		return ACT_TO_TITLE;
	default:
		if (g->death_tick) {
			if (!g->reviving && g->death_tick >= DEATH_MENU_TICK) open(u, SCR_GAME_OVER, DEATH_NEW);
			return ACT_NONE;
		}
		if (pressed & UI_HUD) return hud_toggle(u);
		if (g->village_machine) {
			int machine = g->village_machine; g->village_machine = 0;
			u->arcade_from_village = true;
			open(u, machine == VAM_CLAW ? SCR_CLAW : machine == VAM_POKER ? SCR_POKER : SCR_SLOT, 0);
		}
		else if (g->shop_pending) open(u, SCR_SHOP_CONFIRM, 0);
		else if (g->soda_offer) open(u, SCR_SODA_CONFIRM, 0);
		else if (g->kinstone_offer) { open(u, SCR_KINSTONE_CONFIRM, 0); }
		else if (g->kinstone_timer || g->stair_dir || g->final_gate_tick || g->win_timer || g->boss.intro_phase || g->medallion_tick) return ACT_NONE;
		else if (g->quest_offer) { open(u, SCR_QUEST_CONFIRM, 0); }
		else if (g->tent_ask) { g->tent_ask = false; open(u, SCR_TENT, TENT_NO); }
		else if ((pressed & UI_START) && !g->gem_trade_active) open(u, SCR_PAUSE, PAUSE_RESUME);
		else if ((pressed & UI_SELECT) && game_can_open_menu(g)) open_inventory(u, g);
		else if ((pressed & UI_MAP) && game_can_open_menu(g)) {
			open(u, SCR_MAP, 0);
			u->map_alpha = 0; u->map_closing = false; u->map_blink = 0;
			return ACT_MAP_OPEN;
		}
		return ACT_NONE;
	}
}

bool ui_settings_load(Ui *u, const char *path)
{
	uint8_t raw[SETTINGS_SIZE + 1] = {0};
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	size_t n = fread(raw, 1, sizeof raw, f);
	fclose(f);
	uint32_t magic;
	memcpy(&magic, raw, 4);
	/* A file of 8 bytes is from before the controls could be remapped: it keeps the default buttons. */
	if ((n != SETTINGS_BASE && n != SETTINGS_BASE + SETTINGS_OLD && n != SETTINGS_KEYS_SIZE && n != SETTINGS_CAMERA_SIZE && n != SETTINGS_SIZE) || magic != SETTINGS_MAGIC || raw[4] > VOLUME_MAX || raw[5] > VOLUME_MAX || raw[6] > 2 || raw[7] > 1 ||
	    (n >= SETTINGS_CAMERA_SIZE && raw[SETTINGS_KEYS_SIZE] > 1) ||
	    (n == SETTINGS_SIZE && (raw[SETTINGS_KEYS_SIZE + 1] > 1 || raw[SETTINGS_KEYS_SIZE + 2] > 1))) return false;
	Bindings keys;
	controls_defaults(&keys);
	if (n == SETTINGS_BASE + SETTINGS_OLD) {
		if (!controls_migrate(&keys, raw + SETTINGS_BASE)) return false;
	} else if (n == SETTINGS_KEYS_SIZE || n == SETTINGS_CAMERA_SIZE || n == SETTINGS_SIZE) {
		for (int v = 0; v < CV_COUNT; v++) keys.mask[v] = (uint16_t)(raw[SETTINGS_BASE + 2 * v] | raw[SETTINGS_BASE + 2 * v + 1] << 8);
		if (!controls_valid(&keys)) return false;
	}
	u->sfx_vol = raw[4]; u->music_vol = raw[5];
	u->crt = raw[6] != 1; /* 0 is a file from before the overlay existed: default on */
	u->widescreen = raw[7] != 0;
	u->fixed_camera = n >= SETTINGS_CAMERA_SIZE && raw[SETTINGS_KEYS_SIZE] != 0;
	u->hires_2d = n == SETTINGS_SIZE && raw[SETTINGS_KEYS_SIZE + 1] != 0;
	u->strong_3d = n != SETTINGS_SIZE || raw[SETTINGS_KEYS_SIZE + 2] != 0;
	u->keys = keys;
	return true;
}

bool ui_settings_save(const Ui *u, const char *path)
{
	uint8_t raw[SETTINGS_SIZE] = { 0 };
	uint32_t magic = SETTINGS_MAGIC;
	memcpy(raw, &magic, 4);
	raw[4] = (uint8_t)u->sfx_vol; raw[5] = (uint8_t)u->music_vol; raw[6] = u->crt ? 2 : 1;
	raw[7] = u->widescreen ? 1 : 0;
	raw[SETTINGS_KEYS_SIZE] = u->fixed_camera ? 1 : 0;
	raw[SETTINGS_KEYS_SIZE + 1] = u->hires_2d ? 1 : 0;
	raw[SETTINGS_KEYS_SIZE + 2] = u->strong_3d ? 1 : 0;
	for (int v = 0; v < CV_COUNT; v++) {
		raw[SETTINGS_BASE + 2 * v] = (uint8_t)(u->keys.mask[v] & 0xFF);
		raw[SETTINGS_BASE + 2 * v + 1] = (uint8_t)(u->keys.mask[v] >> 8);
	}
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(raw, sizeof raw, 1, f) == 1;
	return fclose(f) == 0 && ok;
}
