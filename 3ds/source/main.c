#include "orb_pattern.h"
#include "camera.h"
#include "stereo.h"
#include "village_arcade.h"
#include <math.h>
#include <time.h>
#include <3ds.h>
#include <citro2d.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "arcade.h"
#include "village_data.h"
#include "village_npcs.h"
#include "audio.h"
#include "combat.h"
#include "dialogue.h"
#include "drinks.h"
#include "front.h"
#include "front_sprites.h"
#include "game.h"
#include "memory_probe.h"
#include "prison_data.h"
#include "hud_font.h"
#include "link_frames.h"
#include "map.h"
#include "menu_font.h"
#include "outside.h"
#include "rooms.h"
#include "roomtpl.h"
#include "save.h"
#include "sfx.h"
#include "sprites.h"
#include "title.h"
#include "ui.h"
#include "users.h"

/* Keep a fixed, modest stack budget on both Old and New 3DS. Geometry
   scratch arrays live outside this stack; this also leaves call-chain margin. */
u32 __stacksize__ = 64 * 1024;

#define SAVE_DIR "sdmc:/3ds/doi3ds"
#ifdef DOI_AUTOPLAY
/* The emulator checks start from nothing and keep their own files, so they never touch a real player's. */
#define DATA_DIR SAVE_DIR "/autoplay"
#else
#define DATA_DIR SAVE_DIR
#endif
#define LEGACY_SAVE_PATH DATA_DIR "/save.bin" /* before the user menus there was one save for everyone */
#define SETTINGS_PATH DATA_DIR "/settings.bin"
#define USERS_PATH DATA_DIR "/users.bin"
#define SAVE_PATH_FORMAT DATA_DIR "/save%d.bin"
#define TOP_W 400
#define TOP_H 240
#define BASE_OX ((TOP_W - ROOM_W) / 2)
#define BASE_OY ((TOP_H - VIEW_H) / 2)
static float g_camx,g_camy;
static bool g_preview,g_composing;
#define OX (BASE_OX + g_camx + g_shx + g_parallax)
#define OY (BASE_OY + g_camy + g_shy)
#define WHITE C2D_Color32(255, 255, 255, 255)
#define GREY C2D_Color32(140, 140, 160, 255)
#define GOLD C2D_Color32(240, 210, 80, 255)
#define RED C2D_Color32(240, 80, 80, 255)

static C2D_SpriteSheet g_sheet, g_front, g_outside, g_dungeon_art, g_drinks;
static C2D_SpriteSheet g_chars; /* Link's frames drawn as the character picked in the tunic worn, by position in LINK_FRAMES; NULL for green-tunic Link */
static int g_look; /* character * (MAX_TUNIC + 1) + tunic of what g_chars holds */
static C2D_TextBuf g_text;
static unsigned g_tick; /* frames drawn, drives the small animations */
static float g_shx, g_shy; /* where the cell being drawn sits, relative to the playfield: non-zero only while the camera scrolls */
static unsigned g_death_tick;
static unsigned g_death_sprite;
static bool g_revival_glow;
static bool g_carry_bomb; /* what Link holds overhead is one of Aghanim's bombs, not a pot */
static bool g_carry_chicken;
static int g_throw_orb;

#ifdef DOI_PERF_PROBE
static unsigned perf_flushes;
#define C2D_Flush() (perf_flushes++, (C2D_Flush)())
#endif
#include "display_render.inc"
static TopDisplay g_display;
static bool g_hires_supported,g_stereo_supported=true;
#include "stereo_render.inc"
#include "pixel_render.inc"

static void rect(float x, float y, float w, float h, u32 c) { if(draw_visible(OX+x,OY+y,w,h)) C2D_DrawRectSolid(OX + x, OY + y, 0, w, h, c); }

/* Draws a sprite centred at (cx, cy) scaled by k; `world` coordinates are room coordinates, otherwise screen ones.
   False when no art is loaded. */
static int inventory_icon(int cls, int variant)
{
	int id = -1, v = variant;
	switch (cls) {
	case 0: id = SPR_item_arrows; break;
	case 4: case 5: id = SPR_bombs_item; break;
	case 6: id = SPR_boomerang_item; break;
	case 7: id = v == 1 ? SPR_COUNT + SODA_FLAVORS + 2 : SPR_item_bow; break;
	case 9: id = SPR_extra_cape; break;
	case 19: id = SPR_item_hookshot; break;
	case 13: if (v >= 0 && v < FOOD_COUNT) id = SPR_COUNT + SODA_FLAVORS + 3 + v; break;
	case 14: if (v >= 0 && v < GEM_TYPES) id = SPR_collect_gem_0 + v; break;
	case 35: if (v >= 0 && v < SODA_FLAVORS) id = SPR_COUNT + v; break;
	case 48: if (v >= 0 && v < COUPON_TYPES) id = SPR_COUNT + 189 + v; break;
	case 15: id = SPR_COUNT + SODA_FLAVORS; break;
	case 23: id = v >= 0 && v < KINSTONE_TYPES ? SPR_kinstone_fragment_0 + v : SPR_collect_gem_0; break;
	case 33: if (v >= 0 && v < 3) id = SPR_extra_orb_0 + v; break;
	case 36: if (v == 0) id = SPR_item_potion; else if (v == 3) id = SPR_item_antidote; else if (v == 1 || v == 2 || v == 4) id = SPR_potion_extra_0 + (v == 4 ? 2 : v - 1); break;
	case 38: if (v >= 0 && v < 4) id = SPR_extra_ring_0 + v; break;
	case 39: if (v >= 0 && v < 6) id = SPR_extra_rod_0 + v; break;
	}
	return id;
}

static bool image(int id, float cx, float cy, float k, bool world)
{
	C2D_SpriteSheet sheet = id >= SPR_COUNT ? g_drinks : g_sheet;
	if (id >= SPR_COUNT) id -= SPR_COUNT;
	if (!sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(sheet)) return false;
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	float x = cx - img.subtex->width * k / 2.0f, y = cy - img.subtex->height * k / 2.0f;
	if(world && !draw_visible(OX+x,OY+y,img.subtex->width*k,img.subtex->height*k))return true;
	C2D_DrawImageAt(img, world ? OX + x : x, world ? OY + y : y, 0, NULL, k, k);
	return true;
}

static bool sprite(int id, float cx, float cy) { return image(id, cx, cy, 1.0f, true); }

/* Like sprite(), rotated by `angle` radians around its centre (the pivot sits at `pos`) (the sword art points up). */
static bool sprite_rot(int id, float cx, float cy, float angle)
{
	if (!g_sheet || id >= (int)C2D_SpriteSheetCount(g_sheet)) return false;
	C2D_Image img = C2D_SpriteSheetGetImage(g_sheet, id);
	float w = img.subtex->width, h = img.subtex->height;
	C2D_DrawParams p = { { OX + cx, OY + cy, w, h }, { w / 2, h / 2 }, 0, angle };
	const float radius=fabsf(p.pos.w)+fabsf(p.pos.h);
	if(draw_visible(p.pos.x-radius,p.pos.y-radius,2*radius,2*radius)) C2D_DrawImage(img, &p, NULL);
	return true;
}

/* Draws a sprite with its origin (ox, oy) at world (wx, wy) (citro2d places the pivot, `center`, at `pos`), scaled by (xs, ys) and rotated `deg` degrees counter-clockwise
   (GameMaker's image_xscale, image_yscale and image_angle). */
static bool sheet_xf(C2D_SpriteSheet sheet, int id, float ox, float oy, float wx, float wy, float xs, float ys, float deg)
{
	if (!sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(sheet)) return false;
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	float w = img.subtex->width, h = img.subtex->height;
	/* A negative scale flips the texture; citro2d then measures the pivot from the left (top) edge of the drawn quad. */
	C2D_DrawParams p = { { OX + wx, OY + wy, w * xs, h * ys }, { (xs < 0 ? w - ox : ox) * fabsf(xs), (ys < 0 ? h - oy : oy) * fabsf(ys) }, 0, -deg * 3.14159265f / 180.0f };
	const float radius=fabsf(p.pos.w)+fabsf(p.pos.h);
	if(draw_visible(p.pos.x-radius,p.pos.y-radius,2*radius,2*radius)) C2D_DrawImage(img, &p, NULL);
	return true;
}

static bool sprite_xf(int id, float ox, float oy, float wx, float wy, float xs, float ys, float deg)
{
	return sheet_xf(g_sheet, id, ox, oy, wx, wy, xs, ys, deg);
}

/* Loads the frames of character `character` (setup.h) in the colour of tunic level `tunic` (the palette rows of sPalette_<name>), or frees them for Link
   in the green tunic, whose frames are part of the main sheet. */
static void load_character(int character, int tunic)
{
	if (g_chars) { C2D_SpriteSheetFree(g_chars); g_chars = NULL; }
	if (character < 0 || character >= CHARACTER_COUNT || tunic < 0 || tunic > MAX_TUNIC) character = tunic = 0;
	g_look = character * (MAX_TUNIC + 1) + tunic;
	if (g_look == 0) return;
	char path[48];
	snprintf(path, sizeof path, "romfs:/gfx/char_%d_%d.t3x", character, tunic);
	g_chars = C2D_SpriteSheetLoad(path);
}

/* A tunic picked up recolours Link: the sheet is swapped when the character or the tunic is not the one loaded. */
static void sync_character(const Game *g)
{
	if (g->character * (MAX_TUNIC + 1) + g->p.tunic != g_look) load_character(g->character, g->p.tunic);
}

static void text(float x, float y, float scale, u32 color, const char *fmt, ...)
{
	char s[160];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s, sizeof s, fmt, ap);
	va_end(ap);
	C2D_Text t;
	C2D_TextParse(&t, g_text, s);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor, x, y, 0, scale, scale, color);
}

/* Like text(), centred on x. */
static void text_centered(float x, float y, float scale, u32 color, const char *fmt, ...)
{
	char s[96];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s, sizeof s, fmt, ap);
	va_end(ap);
	C2D_Text t;
	C2D_TextParse(&t, g_text, s);
	C2D_TextOptimize(&t);
	float w, h;
	C2D_TextGetDimensions(&t, scale, scale, &w, &h);
	C2D_DrawText(&t, C2D_WithColor, x - w / 2, y, 0, scale, scale, color);
}

static float g_part_alpha = 1; /* the opacity sheet_part and nine_slice draw with */

/* Draws part (sx, sy, sw, sh) of image `id` of `sheet` into the rectangle (dx, dy, dw, dh), on screen. */
static void sheet_part(C2D_SpriteSheet sheet, int id, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh)
{
	if (!sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(sheet) || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || !draw_visible(dx,dy,dw,dh)) return;
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	Tex3DS_SubTexture st = *img.subtex;
	float w = img.subtex->width, h = img.subtex->height;
	float l = img.subtex->left, r = img.subtex->right, t = img.subtex->top, b = img.subtex->bottom;
	st.left = l + (r - l) * sx / w; st.right = l + (r - l) * (sx + sw) / w;
	st.top = t + (b - t) * sy / h; st.bottom = t + (b - t) * (sy + sh) / h;
	st.width = (u16)fmaxf(1, sw); st.height = (u16)fmaxf(1, sh);
	C2D_Image part = { img.tex, &st };
	if (g_part_alpha < 1) {
		C2D_ImageTint tint;
		C2D_AlphaImageTint(&tint, g_part_alpha);
		C2D_DrawImageAt(part, g_composing?dx:floorf(dx), g_composing?dy:floorf(dy), 0, &tint, dw / st.width, dh / st.height);
	} else {
		C2D_DrawImageAt(part, g_composing?dx:floorf(dx), g_composing?dy:floorf(dy), 0, NULL, dw / st.width, dh / st.height);
	}
}

/* Draws image `id` of `sheet` with its origin (ox, oy) at the screen position (x, y), scaled by (xs, ys) (a negative scale mirrors it about the origin),
   rotated `deg` degrees counter-clockwise and faded by `alpha`. Only the alpha of a tint is used: the blend of a colour tint is not applied by Azahar. */
static void sheet_draw(C2D_SpriteSheet sheet, int id, float ox, float oy, float x, float y, float xs, float ys, float deg, float alpha)
{
	if (!sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(sheet) || alpha <= 0) return;
	const C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	const float w = img.subtex->width, h = img.subtex->height;
	const C2D_DrawParams p = { { g_composing?x:floorf(x), g_composing?y:floorf(y), w * xs, h * ys }, { (xs < 0 ? w - ox : ox) * fabsf(xs), (ys < 0 ? h - oy : oy) * fabsf(ys) }, 0, -deg * 3.14159265f / 180.0f };
	const float radius=fabsf(w*xs)+fabsf(h*ys);
	if(!draw_visible(x-radius,y-radius,2*radius,2*radius))return;
	if (alpha < 1) {
		C2D_ImageTint tint;
		C2D_AlphaImageTint(&tint, alpha);
		C2D_DrawImage(img, &p, &tint);
	} else {
		C2D_DrawImage(img, &p, NULL);
	}
}

/* Title and menu art (front.t3x): frame `frame` of the FA_* sprite `a`, with its GameMaker origin at (x, y). */
static void fa_draw(int a, int frame, float x, float y, float xs, float ys, int shade, float alpha)
{
	const FrontSprite *s = &FRONT_SPRITES[a];
	if (frame < 0) return;
	if (frame >= s->frames) frame = s->frames - 1;
	sheet_draw(g_front, s->first + frame, s->ox, s->oy, x, y, xs, ys, 0, alpha);
	/* The multiply blend of the title text: a black copy of the sprite over it, as opaque as the shade is dark. */
	const int black = a == FA_text ? FA_text_blk : a == FA_cover ? FA_cover_blk : -1;
	if (shade < 255 && black >= 0) sheet_draw(g_front, FRONT_SPRITES[black].first, s->ox, s->oy, x, y, xs, ys, 0, alpha * (255 - shade) / 255.0f);
}

static void fa(int a, int frame, float x, float y) { fa_draw(a, frame, x, y, 1, 1, 255, 1); }

/* The menu font: one 16 x 16 image per ASCII character from the space on, advanced by the widths measured on sFont_Menu. align: 0 left, 1 centre, 2 right. */
static int menu_text_width(const char *s)
{
	int w = 0;
	for (; *s; s++)
		if (*s >= 32 && *s <= 126) w += MENU_FONT_ADVANCE[*s - 32];
	return w;
}

static void menu_text(float x, float y, int align, const char *s, bool active)
{
	if (align) x -= floorf((align == 1 ? menu_text_width(s) / 2.0f : (float)menu_text_width(s)));
	for (; *s; s++) {
		if (*s < 32 || *s > 126) continue;
		if (*s != ' ') fa_draw(active ? FA_font : FA_font_off, *s - 32, x, y, 1, 1, 255, 1);
		x += MENU_FONT_ADVANCE[*s - 32];
	}
}

/* sFont_ItemValues: "0123456789O-+", proportional; the small figures written over the bonus items. */
static void value_text(float x, float y, const char *s)
{
	static const char glyphs[] = "0123456789O-+";
	static const unsigned char advance[13] = { 5, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6 };
	for (; *s; s++) {
		const char *at = strchr(glyphs, *s);
		if (!at) continue;
		const int i = (int)(at - glyphs);
		fa(FA_values, i, x, y);
		x += advance[i];
	}
}

/* sMenuWin stretched to w x h as the original does: the corner and edge strips keep their size, and since the strips are uniform along their length stretching them looks like tiling them. */
static void nine_slice_in(C2D_SpriteSheet sheet, int id, int sw, int sh, int ml, int mr, int mt, int mb, float x, float y, float w, float h)
{
	const float cw = sw - ml - mr, ch = sh - mt - mb, dw = w - ml - mr, dh = h - mt - mb;
	sheet_part(sheet, id, 0, 0, ml, mt, x, y, ml, mt);
	sheet_part(sheet, id, sw - mr, 0, mr, mt, x + w - mr, y, mr, mt);
	sheet_part(sheet, id, 0, sh - mb, ml, mb, x, y + h - mb, ml, mb);
	sheet_part(sheet, id, sw - mr, sh - mb, mr, mb, x + w - mr, y + h - mb, mr, mb);
	sheet_part(sheet, id, ml, 0, cw, mt, x + ml, y, dw, mt);
	sheet_part(sheet, id, ml, sh - mb, cw, mb, x + ml, y + h - mb, dw, mb);
	sheet_part(sheet, id, 0, mt, ml, ch, x, y + mt, ml, dh);
	sheet_part(sheet, id, sw - mr, mt, mr, ch, x + w - mr, y + mt, mr, dh);
	sheet_part(sheet, id, ml, mt, cw, ch, x + ml, y + mt, dw, dh);
}

static void nine_slice(int id, int sw, int sh, int ml, int mr, int mt, int mb, float x, float y, float w, float h)
{
	nine_slice_in(g_front, id, sw, sh, ml, mr, mt, mb, x, y, w, h);
}

static void menu_window(float x, float y, float w, float h, bool active)
{
	const int ml = active ? 6 : 7;
	nine_slice(FRONT_SPRITES[active ? FA_menu_win : FA_menu_win_off].first, 16, 16, ml, ml, 6, 6, x, y, w, h);
}

static void play_events(Game *g)
{
	static const struct { uint32_t ev; int sfx; } map[] = {
		{ EV_SWORD, SFX_SWORD }, { EV_HIT, SFX_HIT }, { EV_KILL, SFX_KILL }, { EV_HURT, SFX_HURT }, { EV_RUPEE, SFX_RUPEE },
		{ EV_BREAK, SFX_BREAK },
		{ EV_HEART, SFX_HEART }, { EV_KEY, SFX_KEY }, { EV_UNLOCK, SFX_DOOR_UNLOCK }, { EV_LOCKED, SFX_ERROR },
		{ EV_BOMB_DROP, SFX_BOMB_DROP }, { EV_BOMB_BLOW, SFX_BOMB_BLOW }, { EV_BOOMERANG, SFX_BOOMERANG },
		{ EV_BOSS_HIT, SFX_BOSS_HIT }, { EV_BOSS_DIE, SFX_BOSS_DIE }, { EV_ITEM, SFX_ITEM_GET },
		{ EV_CONTAINER, SFX_HEART_CONTAINER }, { EV_ERROR, SFX_ERROR }, { EV_WARP, SFX_WARP },
		{ EV_SECRET, SFX_SECRET }, { EV_ARROW, SFX_ARROW }, { EV_FIRE, SFX_SWORD }, { EV_HOOK, SFX_BOOMERANG }, { EV_CLINK, SFX_HIT },
		{ EV_TEXT, SFX_TEXT }, { EV_TEXT_DONE, SFX_TEXT_DONE }, { EV_BEAM, SFX_SWORD_BEAM }, { EV_KINSTONE, SFX_KINSTONE },
		{ EV_POWDER, SFX_POWDER }, { EV_POWDER, SFX_FAIRY_SPRINKLE },
	};
	if (g->events & EV_CHEST) audio_play(g->chest.tick && g->chest.cursed ? SFX_CURSED : SFX_CHEST);
	if (g->events & EV_STAIRS)
		audio_play(g->stair_dir ? (g->stair_lower ? SFX_STAIRS_FLOOR_DOWN : SFX_STAIRS_UP) : SFX_STAIRS);
	for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
		if (g->events & map[i].ev) audio_play(map[i].sfx);
	g->events = 0;
}

#ifdef DOI_ARCADE
unsigned g_arcade_frame;
#endif
/* The arrows held: the name grid's crosshair, the claw and the fast credits all read them, vertical ones included. */
static uint32_t menu_held(void)
{
	u32 h = hidKeysHeld();
#ifdef DOI_ARCADE
	extern unsigned g_arcade_frame;
	if (DOI_ARCADE == SCR_CLAW && g_arcade_frame > 120 && g_arcade_frame < 230) return UI_RIGHT;
#endif
#if defined(DOI_AUTOPLAY) && defined(DOI_FRONT) && DOI_FRONT == 7
	static unsigned held_frame;
	held_frame++;
	if (held_frame >= 1100 && held_frame < 1160) return UI_DOWN; /* debug: the name grid's crosshair is held down */
#endif
	return ((h & KEY_UP) ? UI_UP : 0) | ((h & KEY_DOWN) ? UI_DOWN : 0) | ((h & KEY_LEFT) ? UI_LEFT : 0) | ((h & KEY_RIGHT) ? UI_RIGHT : 0);
}

/* The pad buttons in `k` as the bits of PadButton. */
static unsigned pad_mask(u32 k)
{
	return ((k & KEY_A) ? 1u << PAD_A : 0) | ((k & KEY_B) ? 1u << PAD_B : 0) | ((k & KEY_X) ? 1u << PAD_X : 0) | ((k & KEY_Y) ? 1u << PAD_Y : 0) |
	       ((k & KEY_L) ? 1u << PAD_L : 0) | ((k & KEY_R) ? 1u << PAD_R : 0) | ((k & KEY_SELECT) ? 1u << PAD_SELECT : 0) |
	       ((k & KEY_ZL) ? 1u << PAD_ZL : 0) | ((k & KEY_ZR) ? 1u << PAD_ZR : 0); /* ZL and ZR exist on the New 3DS only */
}

/* The menus' buttons. A, B and Start never move; in the game the Inventory, Map and HUD controls are what open the bag and the map and hide the HUD, so they arrive as Select, Map and HUD. */
static uint32_t menu_buttons(const Ui *ui)
{
	u32 d = hidKeysDown();
	uint32_t b = 0;
#ifdef DOI_ARCADE
	extern unsigned g_arcade_frame;
	g_arcade_frame++;
	if (g_arcade_frame == 60 || (DOI_ARCADE == SCR_CLAW && g_arcade_frame == 240)) b |= UI_OK;
#endif
	if (d & KEY_UP) b |= UI_UP;
	if (d & KEY_DOWN) b |= UI_DOWN;
	if (d & KEY_LEFT) b |= UI_LEFT;
	if (d & KEY_RIGHT) b |= UI_RIGHT;
	if (d & KEY_A) b |= UI_OK;
	if (d & KEY_B) b |= UI_BACK;
	if (d & KEY_START) b |= UI_START;
	if (d & KEY_X) b |= UI_X;
	if (d & KEY_Y) b |= UI_Y;
	if (d & KEY_L) b |= UI_L;
	if (d & KEY_R) b |= UI_R;
	if (d & KEY_ZL) b |= UI_ZL;
	if (d & KEY_ZR) b |= UI_ZR;
	if (d & KEY_TOUCH) b |= UI_TOUCH;
	if (d & KEY_SELECT) b |= UI_SELECT;
	if (ui->screen == SCR_INVENTORY && controls_active(&ui->keys, CV_ITEM, pad_mask(d))) b |= UI_EQUIP;
	if (ui->screen == SCR_PLAY || ui->screen == SCR_INVENTORY || ui->screen == SCR_MAP) {
		b &= ~(uint32_t)UI_SELECT;
		if (controls_active(&ui->keys, CV_INVENTORY, pad_mask(d))) b |= UI_SELECT;
		if (ui->screen != SCR_INVENTORY) {
			if (controls_active(&ui->keys, CV_MAP, pad_mask(d))) b |= UI_MAP;
			if (controls_active(&ui->keys, CV_HUD, pad_mask(d))) b |= UI_HUD;
		}
	}
#ifdef DOI_MAP
	/* Emulator check of the large map: it opens at frame 90 (DOI_MAP 1 with the map, 2 with the compass too, 3 as 2 with the HUD hidden first). */
	static unsigned map_frame;
	map_frame++;
	if (map_frame == 90) b |= UI_MAP;
	if (DOI_MAP == 3 && map_frame == 30) b |= UI_HUD;
#endif
#ifdef DOI_AUTOPLAY
	/* The intro lets the player in at about frame 640; then Select User, New Game and Start Game take an A each. DOI_FRONT stops in the menus
	   instead: 1 on Select User, 2 on the name of an empty slot, where two letters are typed. */
	static unsigned frame;
	frame++;
#ifndef DOI_FRONT
#define DOI_FRONT 0
#endif
	if (frame == 700) b |= UI_OK;
	if (DOI_FRONT == 0 && (frame == 740 || frame == 780 || frame == 820)) b |= UI_OK;
	if ((DOI_FRONT == 2 || DOI_FRONT == 7) && frame == 1000) b |= UI_DOWN;
	if (DOI_FRONT == 2 && (frame == 1040 || frame == 1100 || frame == 1130)) b |= UI_OK;
	if (DOI_FRONT == 7 && (frame == 1040 || frame == 1220)) b |= UI_OK;
#if DOI_FRONT >= 3 && DOI_FRONT != 7
	/* 3 Character grid, 4 Controls while it waits for a button, 5 the Challenges hub with a preset and the Survival page, 6 the credits pages, 7 the name grid with Down held */
	static const struct { unsigned frame; uint32_t key; } press[] = {
		{ 740, UI_OK },
#if DOI_FRONT == 3
		{ 780, UI_OK }, { 820, UI_DOWN }, { 860, UI_OK }, { 940, UI_RIGHT }, { 980, UI_DOWN },
#elif DOI_FRONT == 4
		{ 780, UI_DOWN }, { 820, UI_OK }, { 860, UI_DOWN }, { 900, UI_OK }, { 960, UI_DOWN }, { 1000, UI_OK },
#elif DOI_FRONT == 5
		{ 780, UI_OK }, { 820, UI_DOWN }, { 840, UI_DOWN }, { 860, UI_DOWN }, { 900, UI_OK }, { 960, UI_DOWN }, { 1000, UI_RIGHT },
		{ 1060, UI_DOWN }, { 1080, UI_DOWN }, { 1100, UI_DOWN }, { 1140, UI_OK }, { 1200, UI_DOWN }, { 1240, UI_RIGHT },
#else
		{ 780, UI_DOWN }, { 820, UI_OK }, { 860, UI_DOWN }, { 880, UI_DOWN }, { 900, UI_DOWN }, { 940, UI_OK }, { 1000, UI_RIGHT }, { 1060, UI_RIGHT },
#endif
	};
	for (unsigned i = 0; i < sizeof press / sizeof press[0]; i++)
		if (frame == press[i].frame) b |= press[i].key;
#endif
#ifdef DOI_INVENTORY
	if (frame == 1100) b |= UI_SELECT;
	if (frame == 1160) b |= UI_DOWN;
#endif
#endif
	return b;
}

static Input read_input(const Bindings *keys)
{
	static uint32_t prev;
	u32 k = hidKeysHeld(), cur = 0;
	circlePosition cp;
	hidCircleRead(&cp);
	if ((k & KEY_DUP) || cp.dy > 40) cur |= IN_UP;
	if ((k & KEY_DDOWN) || cp.dy < -40) cur |= IN_DOWN;
	if ((k & KEY_DLEFT) || cp.dx < -40) cur |= IN_LEFT;
	if ((k & KEY_DRIGHT) || cp.dx > 40) cur |= IN_RIGHT;
	const unsigned pad = pad_mask(k);
	if (controls_active(keys, CV_SWORD, pad)) cur |= IN_SWORD;
	if (controls_active(keys, CV_ACTION, pad)) cur |= IN_ACTION;
	if (controls_active(keys, CV_ITEM, pad)) cur |= IN_ITEM;
	if (controls_active(keys, CV_CYCLE, pad)) cur |= IN_CYCLE;
	if (controls_active(keys, CV_STRAFE, pad)) cur |= IN_STRAFE;
#ifdef DOI_AUTOPLAY
	/* Emulator smoke test: wander, swing and drop bombs so rooms, enemies and transitions can be observed without a controller. */
	static unsigned frame, dir_bits = IN_RIGHT;
	static const unsigned dirs[4] = { IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT };
	if (frame++ % 45 == 0) dir_bits = dirs[(frame * 2654435761u >> 16) & 3];
	cur = dir_bits | ((frame / 8) & 1 ? IN_SWORD : 0) | (frame % 200 < 4 ? IN_ITEM : 0);
#ifdef DOI_SHOWCASE
	cur = frame % 100 < 4 ? IN_ITEM : 0;
#endif
#ifdef DOI_DIALOGUE
	cur = DOI_DIALOGUE > 1 && frame % 120 == 0 ? IN_SWORD : 0; /* 0 slows the intro, 1 leaves the first page of the no-bombs box open, 2 turns its pages */
#endif
#endif
	Input in = { cur, cur & ~prev };
	prev = cur;
	return in;
}

/* Music_LevelSongIndex of the original: the Cave plays on level 6 and the final hallway's song on level 13. */
static int level_music(int level)
{
	switch (level) {
	case 0: return MUS_START;
	case 1: case 2: case 3: return MUS_CASTLE;
	case 7: case 11: return MUS_DUNGEON2;
	case 6: return MUS_CAVE;
	case 10: return MUS_MINES;
	case 12: return MUS_DUNGEON3;
	case 13: return MUS_HALLWAY;
	default: return MUS_DUNGEON1;
	}
}

enum { ART_OPEN, ART_LOCKED, ART_SWITCH, ART_STAIRS, ART_ENTRANCE, ART_SECRET, ART_CRACK, ART_STATES };
#define ART_WALLS 8
#define ART_PER_LEVEL (ART_WALLS + 4 * ART_STATES)
#define ART_RELIEF_START (DUN_LEVELS * ART_PER_LEVEL)
#define ART_RELIEF_PER_LEVEL 13 /* one full floor tile, four quarters, eight stairs */
#define ART_WARP_START (ART_RELIEF_START + DUN_LEVELS * ART_RELIEF_PER_LEVEL)
#define ART_FINAL_START (ART_WARP_START + 4)
#define ART_RAIL_START (ART_FINAL_START + 10)
#define ART_PUZZLE_START (ART_RAIL_START + DUN_LEVELS * 3)
#define ART_BRIDGE_START (ART_PUZZLE_START + 3)
#define ART_OUTLINE_START (ART_BRIDGE_START + 2)
#define ART_TARGET_MONUMENT_START (ART_OUTLINE_START + DUN_LEVELS * 2)

#define ART_ALTAR_START (ART_TARGET_MONUMENT_START + DUN_LEVELS)

static void draw_chest(float x, float y, bool large, bool key, bool open)
{
	if (large) {
		if (open) sheet_xf(g_drinks, drinks_treasure_large_open_idx, 16, 12, x, y, 1, 1, 0);
		else sheet_xf(g_dungeon_art, ART_FINAL_START + 8, 16, 12, x, y, 1, 1, 0);
	} else if (key) {
		sheet_xf(g_drinks, drinks_sItem_Treasure_Key_0_idx + open, 8, 8, x, y, 1, 1, 0);
	} else if (open) {
		sheet_xf(g_drinks, drinks_sItem_Treasure_1_idx, 8, 8, x, y, 1, 1, 0);
	} else sprite(SPR_chest, x, y);
}

static void draw_altar(int level, const RoomRelief *r, const uint8_t tiles[ROWS][COLS], bool lower)
{
	const RtRect *a = &r->altar;
	if (!a->w || lower != r->altar_lower || !g_dungeon_art) return;
	for (int y = 0; y < a->h; y += 8) for (int x = 0; x < a->w; x += 8) {
		int col = x == 0 ? 0 : x == a->w - 8 ? 2 : 1;
		int row = y == 0 ? 1 : y == a->h - 8 ? 3 : 2;
		if (y >= a->h - 16) {
			if (x >= 24 && x < a->w - 24) { col = 1; row = 0; }
			else if (x == 16 || x == a->w - 24) {
				col = x == 16 ? 2 : 0;
				row = y == a->h - 8 ? 3 : 0;
			}
		}
		sheet_part(g_dungeon_art, ART_ALTAR_START + level - 1, 8 * col, 8 * row, 8, 8,
		    OX + a->x + x, OY + a->y + y, 8, 8);
	}
	const int y = r->altar_row_y;
	for (int x = r->altar_row_x; x < r->altar_row_x + r->altar_row_count; x++) {
		const int t = tiles[y][x];
		if (t == 5) sprite(SPR_pot, x * TILE + 8, y * TILE + 8);
	}
}

static void draw_treasure_switch(const RoomRelief *r, int level)
{
	if (r->push.present)
		sheet_xf(g_dungeon_art, ART_PUZZLE_START + 1, 0, 0, r->push.x, r->push.y, 1, 1, 0);
	if (r->has_target)
		sheet_xf(g_dungeon_art, ART_TARGET_MONUMENT_START + level - 1, 0, 0, r->target_x - 11, r->target_y - 10, 1, 1, 0);
	if (r->target)
		sheet_xf(g_dungeon_art, ART_PUZZLE_START + 2, 0, 0, r->target_x, r->target_y, 1, 1, 0);
}

static int relief_ground(const RoomRelief *r, int t, int x, int y)
{
	if (t >= TILE_BRIDGE_H_TOP && t <= TILE_BRIDGE_H_SEAM) return r->beneath[y][x];
	if (game_chest_tile(t)) return 0;
	if (r->altar.w && g_dungeon_art && y == r->altar_row_y && x >= r->altar_row_x && x < r->altar_row_x + r->altar_row_count &&
	    (t == 5 || t == TILE_KEY_CHEST || t == TILE_ALTAR_CHEST)) return 0;
	if (t == TILE_MONUMENT && r->has_target && g_dungeon_art) {
		const int mx = (r->target_x - 11) / TILE, my = (r->target_y - 10) / TILE;
		if (x >= mx && x < mx + 2 && y >= my && y < my + 2) return 0;
	}
	return t;
}

static void draw_bridges(const RoomRelief *r)
{
	depth_set(stereo_plane(false,0));
	for (int i = 0; i < r->nbridges; i++) {
		const RtRect *b = &r->bridges[i];
		if (b->kind == RT_BRIDGE_H) {
			const int y = b->y < 0 ? 0 : b->y;
			const int y2 = b->y + b->h > ROOM_H ? ROOM_H : b->y + b->h;
			if (y2 <= y) continue;
			const float scale = 32.0f / b->h;
			for (int x = b->x < 0 ? 0 : b->x; x < b->x + b->w && x < ROOM_W; x += 8)
				sheet_part(g_dungeon_art, ART_BRIDGE_START, 0, (y - b->y) * scale, 8, (y2 - y) * scale, OX + x, OY + y, 8, y2 - y);
		} else {
			const int x = b->x < 0 ? 0 : b->x;
			const int x2 = b->x + b->w > ROOM_W ? ROOM_W : b->x + b->w;
			if (x2 <= x) continue;
			for (int y = b->y; y < b->y + b->h && y < ROOM_H; y += 7) {
				const int start = y < 0 ? 0 : y, end = (int)fminf(y + 7, fminf(ROOM_H, b->y + b->h));
				if (start >= end) continue;
				sheet_part(g_dungeon_art, ART_BRIDGE_START + 1, x - b->x, (start - y) * 8.0f / 7, x2 - x, (end - start) * 8.0f / 7, OX + x, OY + start, x2 - x, end - start);
			}
		}
	}
}

/* Conservative source-grid window for the current camera. Keep tall sprites
   and every stereo plane in the padding, without visiting invisible rows. */
static void draw_grid_bounds(int step,int cols,int rows,float padding,int out[4])
{
 out[0]=out[1]=0;out[2]=cols;out[3]=rows;
 if(!g_composing)return;
 const float left=200-200/g_stereo_scale,top=120-120/g_stereo_scale;
 out[0]=(int)fmaxf(0,floorf((left-OX-padding)/step));
 out[1]=(int)fmaxf(0,floorf((top-OY-padding)/step));
 out[2]=(int)fminf(cols,ceilf((400-left-OX+padding)/step));
 out[3]=(int)fminf(rows,ceilf((240-top-OY+padding)/step));
}

static void draw_source_outline(int level, const RoomRelief *r, const DunSide edges[4], bool lower)
{
	int bounds[4];draw_grid_bounds(WALL_STEP,WALL_COLS,WALL_ROWS,32,bounds);
	if (r->split_floor && (r->exact_outline || r->exact_lower) && g_dungeon_art) {
		/* A room with two visible heights has one stable projection. Overlay
		   upper walls where the layers meet, except through its doorways. */
		const int atlas = ART_OUTLINE_START + (level - 1) * 2;
		for (int y = bounds[1]; y < bounds[3]; y++) for (int x = bounds[0]; x < bounds[2]; x++) {
			if(!draw_visible(OX+x*WALL_STEP-4,OY+y*WALL_STEP,16,8))continue;
			const float px = x * WALL_STEP + 4, py = y * WALL_STEP + 4;
			const int up = r->exact_outline && r->outline[0][y][x] &&
			    !game_outline_gap(r, edges, px, py, false) ? r->outline[0][y][x] : 0;
			const int low = !up && r->exact_lower && r->outline[1][y][x] &&
			    !game_outline_gap(r, edges, px, py, true) ? r->outline[1][y][x] : 0;
			if (up || low) {
				depth_set(stereo_plane(!up,22));
				const int tile = up ? up : low;
				sheet_part(g_dungeon_art, atlas + !up, (tile - 1) % 12 * 8, (tile - 1) / 12 * 8,
				    8, 8, OX + x * WALL_STEP, OY + y * WALL_STEP, 8, 8);
			}
		}
		return;
	}
	if (!(lower ? r->exact_lower : r->exact_outline) || !g_dungeon_art) return;
	depth_set(stereo_plane(lower,22));
	const int start = ART_OUTLINE_START + (level - 1) * 2 + lower;
	for (int y = bounds[1]; y < bounds[3]; y++) for (int x = bounds[0]; x < bounds[2]; x++) {
		if(!draw_visible(OX+x*WALL_STEP,OY+y*WALL_STEP,8,8))continue;
		const int tile = r->outline[lower][y][x];
		if ((!tile && (lower || !r->exterior[y][x])) || game_outline_gap(r, edges, x * WALL_STEP + 4, y * WALL_STEP + 4, lower)) continue;
		if (tile) sheet_part(g_dungeon_art, start, (tile - 1) % 12 * 8, (tile - 1) / 12 * 8, 8, 8, OX + x * WALL_STEP, OY + y * WALL_STEP, 8, 8);
		else rect(x * WALL_STEP, y * WALL_STEP, WALL_STEP, WALL_STEP, C2D_Color32(0, 0, 0, 255));
	}
}

/* Upper wall faces occlude actors below the platform. They must be drawn
   again between lower actors and upper actors, just like bridge decks. */
static void draw_upper_cover(int level,const RoomRelief *r,const DunSide edges[4])
{
	depth_set(stereo_plane(false,22));
	if(!r->split_floor || !g_dungeon_art)return;
	const int atlas=ART_OUTLINE_START+(level-1)*2;
	for(int y=0;y<WALL_ROWS;y++)for(int x=0;x<WALL_COLS;x++){
		if(!draw_visible(OX+x*WALL_STEP,OY+y*WALL_STEP,8,8))continue;
		const int tile=r->outline[0][y][x];
		if(r->exact_outline && tile && !game_outline_gap(r,edges,x*8+4,y*8+4,false))
			sheet_part(g_dungeon_art,atlas,(tile-1)%12*8,(tile-1)/12*8,8,8,OX+x*8,OY+y*8,8,8);
	}
	for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)for(int q=0;q<4;q++){
		/* FloorLevel 2 collides on both planes but its source art is on Lower. */
		if(!(r->rail_floor[0][y][x]&(1u<<q)) || (r->rail_floor[1][y][x]&(1u<<q)))continue;
		if(game_outline_gap(r,edges,x*TILE+(q&1)*8+4,y*TILE+(q>>1)*8+4,false))continue;
		const int art=(r->rails[y][x]>>(q*2))&3;
		if(art)sheet_xf(g_dungeon_art,ART_RAIL_START+(level-1)*3+art-1,0,0,
		    x*TILE+(q&1)*8,y*TILE+(q>>1)*8,1,1,0);
	}
}

static void draw_door_art(int level, int side, int along, int state, int inset)
{
	const bool horiz = side == SIDE_TOP || side == SIDE_BOTTOM;
	const int x = horiz ? along - 16 : side == SIDE_LEFT ? inset : ROOM_W - 24 - inset;
	const int y = horiz ? (side == SIDE_TOP ? inset : ROOM_H - 24 - inset) : along - 16;
	const int id = (level - 1) * ART_PER_LEVEL + ART_WALLS + side * ART_STATES + state;
	sheet_xf(g_dungeon_art, id, 0, 0, x, y, 1, 1, 0);
}

static void draw_room_edges(int level, const DunSide sides[4], const int secrets[4], const RoomRelief *r)
{
	if (!g_dungeon_art || level < 1 || level > DUN_LEVELS) return;
	for (int side = 0; side < 4; side++) {
		depth_set(stereo_plane(false,18));
		if (level == 1 && secrets[side] >= 0) draw_door_art(level, side, secrets[side], ART_CRACK, r->exact_outline ? game_outline_inset(r, side, secrets[side], false) : 0);
		for (int k = 0; k < sides[side].n; k++) {
			const int pos = sides[side].pos[k];
			const int t = sides[side].tile[k], status = sides[side].status[k];
			const int art = status == DOOR_ENTRANCE ? ART_ENTRANCE : t == 2 ? ART_STAIRS :
			    t == 8 ? ART_LOCKED : t == 9 ? ART_SWITCH : status == DOOR_REVEALED ? ART_SECRET : ART_OPEN;
			const bool lower = sides[side].lower[k] != 0;
			depth_set(stereo_plane(lower,18));
			const bool source_wall = lower ? r->exact_lower : r->exact_outline;
			draw_door_art(level, side, pos, art, source_wall ? game_outline_inset(r, side, pos, lower) : 0);
		}
	}
}

/* The lintel and jambs belong in front of Link, including the door he is
   leaving during a scroll. The central floor remains in the ground pass. */
static void draw_door_frames(const Game *g)
{
	if (!g_dungeon_art || g->level < 1 || g->level > DUN_LEVELS) return;
	for (int side = 0; side < 4; side++) for (int k = 0; k < g->edges[side].n; k++) {
		const DunSide *edge = &g->edges[side];
		const bool lower = edge->lower[k] != 0;
		if (lower != g->p.lower_floor) continue;
		depth_set(stereo_plane(lower,18));
		const int pos = edge->pos[k], tile = edge->tile[k], status = edge->status[k];
		const int art = status == DOOR_ENTRANCE ? ART_ENTRANCE : tile == 2 ? ART_STAIRS :
		    tile == 8 ? ART_LOCKED : tile == 9 ? ART_SWITCH : status == DOOR_REVEALED ? ART_SECRET : ART_OPEN;
		const bool exact = lower ? g->relief.exact_lower : g->relief.exact_outline;
		const int inset = exact ? game_outline_inset(&g->relief, side, pos, lower) : 0;
		const bool horizontal = side == SIDE_TOP || side == SIDE_BOTTOM;
		const int x = horizontal ? pos - 16 : side == SIDE_LEFT ? inset : ROOM_W - 24 - inset;
		const int y = horizontal ? (side == SIDE_TOP ? inset : ROOM_H - 24 - inset) : pos - 16;
		const int id = (g->level - 1) * ART_PER_LEVEL + ART_WALLS + side * ART_STATES + art;
		DoorFramePart parts[3];
		camera_door_frame(side, parts);
		for (int i = 0; i < 3; i++) {
			const DoorFramePart *p = &parts[i];
			sheet_part(g_dungeon_art, id, p->x, p->y, p->w, p->h, OX + x + p->x, OY + y + p->y, p->w, p->h);
		}
	}
}

static void draw_final_gate(const Game *g, bool old)
{
	if (g->level != DUN_LEVELS || g->tent || g->dun.entrance < 0) return;
	int cx = g->cx, cy = g->cy;
	if (old) {
		static const int dx[4] = {0,1,0,-1}, dy[4] = {-1,0,1,0};
		cx -= dx[g->trans.side]; cy -= dy[g->trans.side];
	}
	const DunRoom *hall = &g->dun.rooms[g->dun.entrance];
	if (cx != hall->gx || cy != hall->gy) return;
	const bool closed = !(g->looted[cy * DUN_GRID + cx] & LOOTED_FINAL_GATE);
	const int phase = closed ? (g_tick / 4) % 2 : 0;
	sheet_xf(g_dungeon_art, ART_FINAL_START + phase, 3, 15, 93, 52, 1, 1, 0);
	sheet_xf(g_dungeon_art, ART_FINAL_START + phase, 3, 15, 162, 52, 1, 1, 0);
	if (!closed) return;
	if ((g_tick / 2) & 1) for (int i = 0; i < 4; i++)
		sheet_xf(g_dungeon_art, ART_FINAL_START + 2 + phase, 0, 0, 97 + 16 * i, 36, 1, 1, 0);
	sheet_xf(g_dungeon_art, ART_FINAL_START + 4 + phase, 7, 15, 128, 50, 1, 1, 0);
	if (!old && g->final_gate_tick >= 60) for (int i = 0; i < 3; i++) {
		const int fly = g->final_gate_tick - FINAL_GATE_FIRST_ATTACK - i * FINAL_GATE_ATTACK_GAP;
		if (fly >= FINAL_GATE_FLIGHT) continue;
		const float phase = (g->final_gate_tick - 60) * 0.019f + 2.0944f * i;
		const float f = fly > 0 ? (float)(fly * fly) / (FINAL_GATE_FLIGHT * FINAL_GATE_FLIGHT) : 0;
		const float start_x = 128 + 24 * cosf(phase);
		const float start_y = g->p.y - 26 + 7 * sinf(phase);
		sheet_xf(g_dungeon_art, ART_FINAL_START + 6, 5, 7, start_x + (128 - start_x) * f,
		    start_y + (42 - start_y) * f, 1, 1, 0);
	}
}

static void draw_interior_stairs(const RoomRelief *relief, int level)
{
	if (!g_dungeon_art || level < 1 || level > DUN_LEVELS) return;
	depth_set((stereo_plane(false,0)+stereo_plane(true,0))*.5f);
	const int start = ART_RELIEF_START + (level - 1) * ART_RELIEF_PER_LEVEL + 5;
	for (int i = 0; i < relief->nstairs; i++) {
		const RtRect *q = &relief->stairs[i];
		const int side = q->kind - RT_STAIR_LOW_TOP;
		const int along = side % 2 ? q->w : q->h;
		sheet_xf(g_dungeon_art, start + side * 2 + (along == 24), 0, 0, q->x, q->y, 1, 1, 0);
	}
}

/* `torch` is the state of a torch tile: 0 unlit, otherwise burning (see game_torch_state). */
static void draw_cell(const uint8_t tiles[ROWS][COLS], const DunSide edges[4], int t, int x, int y, int level, int torch, bool switch_on, unsigned lower, unsigned rails, bool outline)
{
	/* Include tall pots/fixtures and the maximum stereo offset in this
	   conservative bound; offscreen cells need no tile or doorway work. */
	if(!draw_visible(OX+x*TILE-24,OY+y*TILE-32,TILE+48,TILE+64))return;
	const int L = level > 0 && level <= DUN_LEVELS ? level : 1;
	const u32 floor_c = C2D_Color32(48, 96, 48, 255), wall_c = C2D_Color32(96, 72, 40, 255), door_c = C2D_Color32(16, 16, 16, 255);
	const float cx = x * TILE + 8, cy = y * TILE + 8;
	if (t == 1) {
		depth_set(stereo_plane(lower==15,22));
		if (outline && g_dungeon_art && (x == 0 || x == COLS - 1 || y == 0 || y == ROWS - 1)) return;
		int wall = SPR_wall_1 + L - 1;
		int face = -1;
		if (y == 0 || y == ROWS - 1) {
			const int side = y == 0 ? SIDE_TOP : SIDE_BOTTOM;
			face = side;
			if (x == 0 || x == COLS - 1) {
				const int lateral = x == 0 ? SIDE_LEFT : SIDE_RIGHT;
				if (edges[side].kind == DUN_OPEN) face = lateral;
				else if (edges[lateral].kind != DUN_OPEN)
					face = y == 0 ? (x == 0 ? 4 : 5) : (x == 0 ? 7 : 6);
			}
		}
		else if (x == 0 || x == COLS - 1) face = x == 0 ? SIDE_LEFT : SIDE_RIGHT;
		else if (y + 1 < ROWS && tiles[y + 1][x] != 1) face = SIDE_TOP;
		else if (y > 0 && tiles[y - 1][x] != 1) face = SIDE_BOTTOM;
		else if (x + 1 < COLS && tiles[y][x + 1] != 1) face = SIDE_LEFT;
		else if (x > 0 && tiles[y][x - 1] != 1) face = SIDE_RIGHT;
		if (face >= 0 && sheet_xf(g_dungeon_art, (L - 1) * ART_PER_LEVEL + face, 8, 8, cx, cy, 1, 1, 0)) return;
		if (!sprite(wall, cx, cy)) rect(x * TILE, y * TILE, TILE, TILE, wall_c);
		return;
	}
	depth_set(stereo_plane(lower==15,0));
	const int floor_art = ART_RELIEF_START + (L - 1) * ART_RELIEF_PER_LEVEL;
	if (!(lower == 15 && sheet_xf(g_dungeon_art, floor_art, 8, 8, cx, cy, 1, 1, 0))) {
		if (!sprite(SPR_floor_1 + L - 1, cx, cy)) rect(x * TILE, y * TILE, TILE, TILE, floor_c);
		for (int q = 0; lower && q < 4; q++)
			if (lower & (1u << q)) {
				depth_set(stereo_plane(true,0));
				sheet_xf(g_dungeon_art, floor_art + 1 + q, 0, 0, x * TILE + (q & 1) * 8, y * TILE + (q >> 1) * 8, 1, 1, 0);
			}
	}
	depth_set(stereo_plane(lower==15,(t==5 || t==6 || t==TILE_CRYSTAL || t==TILE_RAIL)?16:0));
	if (t >= TILE_FURNITURE_FIRST && t <= TILE_FURNITURE_LAST) return; /* rendered as complete source objects */
	switch (t) {
	case 2: if (!g_dungeon_art || level == 0) rect(x * TILE, y * TILE, TILE, TILE, C2D_Color32(200, 200, 90, 255)); break;
	case 3:
		if (!sheet_xf(g_dungeon_art, ART_WARP_START + 1 + (g_tick / 10) % 3, 8, 8, cx, cy, 1, 1, 0))
			rect(x * TILE, y * TILE, TILE, TILE, C2D_Color32(80, 120, 230, 255));
		break;
	case TILE_WARP_LANDING:
		sheet_xf(g_dungeon_art, ART_WARP_START, 8, 8, cx, cy, 1, 1, 0);
		break;
	case 4: rect(x * TILE, y * TILE, TILE, TILE, C2D_Color32(40, 70, 150, 255)); break;
	case 5: case 6: {
		int id = t == 5 ? SPR_pot : torch ? SPR_torch_lit_0 + (int)((g_tick / 6 + x + y) & 3) : SPR_torch;
		if (!sprite(id, cx, cy))
			rect(x * TILE + 2, y * TILE + 2, 12, 12, t == 5 ? C2D_Color32(170, 110, 60, 255) : C2D_Color32(230, 130, 40, 255));
		break;
	}
	case TILE_MOVE_LEFT: case TILE_MOVE_RIGHT: case TILE_MOVE_UP: case TILE_MOVE_DOWN:
		sprite(SPR_floor_move_left + (t - TILE_MOVE_LEFT), cx, cy); break;
	case TILE_WATERFALL: break; /* drawn in separate lower and upper passes */
	case TILE_CRYSTAL:
		sprite(SPR_crystal_switch, cx, cy); break;
	case TILE_RED_UP: case TILE_RED_DOWN: case TILE_BLUE_UP: case TILE_BLUE_DOWN: {
		bool red = t == TILE_RED_UP || t == TILE_RED_DOWN, up = t == TILE_RED_UP || t == TILE_BLUE_UP;
		rect(x * TILE + 1, y * TILE + (up ? 1 : 10), TILE - 2, up ? 14 : 5, red ? C2D_Color32(220, 65, 65, 255) : C2D_Color32(65, 110, 230, 255)); break;
	}
	case TILE_KINSTONE: case TILE_KINSTONE + 1: case TILE_KINSTONE + 2: case TILE_KINSTONE + 3:
		sprite(SPR_kinstone_site_0 + t - TILE_KINSTONE, cx, cy - (float)((g_tick / 8) % 4)); break;
	case TILE_RAIL:
		for (int q = 0; q < 4; q++) {
			const int art = (rails >> (q * 2)) & 3;
			if (art && !sheet_xf(g_dungeon_art, ART_RAIL_START + (L - 1) * 3 + art - 1, 0, 0,
			    x * TILE + (q & 1) * 8, y * TILE + (q >> 1) * 8, 1, 1, 0))
				rect(x * TILE + (q & 1) * 8, y * TILE + (q >> 1) * 8, 8, 8, wall_c);
		}
		break;
	case TILE_ROD_CHARGER:
		sprite(SPR_rod_charger, cx, cy); break;
	case TILE_BRIDGE_H_SEAM:
		sprite(SPR_bridge_h_top, cx, cy); break;
	case TILE_BRIDGE_H_TOP: case TILE_BRIDGE_H_BOTTOM: case TILE_BRIDGE_V_LEFT: case TILE_BRIDGE_V_RIGHT:
		sprite(SPR_bridge_h_top + (t - TILE_BRIDGE_H_TOP), cx, cy); break;
	case TILE_QUEST_BUSH:
		sprite(SPR_quest_book_bush, cx, cy); break;
	case TILE_VILLAGE_HOUSE:
		sprite(SPR_village_roof, cx, cy); break;
	case TILE_MONUMENT:
		sprite(SPR_terrain_monument, cx, cy); break;
	case TILE_CARPET:
		sprite(level == 9 ? SPR_terrain_carpet_9 : SPR_terrain_carpet_1, cx, cy); break;
	case TILE_WATER:
		sprite(SPR_terrain_water_0 + ((x + y + (int)(g_tick / 18)) & 1), cx, cy); break;
	case TILE_SPIKES:
		sprite(SPR_terrain_spikes, cx, cy); break;
	case TILE_SWITCH:
		sprite(SPR_terrain_switch_0 + (switch_on ? 1 : 0), cx, cy); break;
	case TILE_HOLE:
		rect(x * TILE, y * TILE, TILE, TILE, C2D_Color32(5, 4, 9, 255)); break;
	case 8:
		if ((!g_dungeon_art || level == 0) && !sprite(SPR_keyblock, cx, cy)) rect(x * TILE, y * TILE, TILE, TILE, C2D_Color32(190, 150, 40, 255));
		break;
	case 9: if (!g_dungeon_art || level == 0) rect(x * TILE, y * TILE, TILE, TILE, door_c); break;
	case 11:
		if (x == TENT_X && y == TENT_Y && !sprite(SPR_tent, cx + 8, cy + 8)) rect(x * TILE, y * TILE, TILE * 2, TILE * 2, C2D_Color32(120, 60, 50, 255));
		if (x == TENT_X && y == TENT_Y + 1) sprite(SPR_tent_fire, cx + 8, cy + 16);
		break;
	case 10: {
		rect(x * TILE, y * TILE, TILE, TILE, C2D_Color32(28, 84, 190, 255));
		float wave = (float)((g_tick / 12 + x + y) & 1) * 4;
		rect(x * TILE + 2 + wave, y * TILE + 5, 6, 2, C2D_Color32(120, 170, 255, 255));
		rect(x * TILE + 8 - wave, y * TILE + 11, 6, 2, C2D_Color32(120, 170, 255, 255));
		break;
	}
	}
}

static void disc(float x, float y, float r, u32 c) { if(draw_visible(OX+x-r,OY+y-r,2*r,2*r)) C2D_DrawCircleSolid(OX + x, OY + y, 0, r, c); }
static void shadow(float x, float y, float w) { rect(x - w / 2, y - 1, w, 3, C2D_Color32(0, 0, 0, 110)); }

/* A piece that has gone and is still blowing up; (x, y) is the centre of the blast. */
static void draw_boom(const BossPiece *pc, float x, float y)
{
	if (!sprite(SPR_explosion_0 + (24 - pc->boom) * 4 / 24, x, y)) rect(x - 12, y - 12, 24, 24, C2D_Color32(255, 200, 80, 200));
}

static void draw_armos(const Game *g)
{
	const Boss *b = &g->boss;
	const u32 red = C2D_Color32(200, 40, 40, 255);
	for (int i = 0; i < 6; i++) {
		const BossPiece *k = &b->pc[i];
		if (!k->alive) continue;
		if (k->state == ES_KNOCK && (g_tick & 4)) continue;
		const float x = k->x + b->shake, y = k->y - ARMOS_AY - k->z;
		if (k->z > 0) shadow(k->x, k->y, 22);
		if (!sprite(SPR_armos_0 + (i == b->last ? 1 : 0), x, y)) rect(x - 11, y - 11, 22, 22, red);
	}
}

static void draw_lanmola(const Game *g)
{
	const Boss *b = &g->boss;
	const u32 red = C2D_Color32(200, 40, 40, 255);
	for (int w = 0; w < 3; w++) {
		const Worm *wm = &b->worm[w];
		if (wm->phase == WORM_DIRT1) rect(wm->x - 6, wm->y - 2, 12, 5, C2D_Color32(120, 84, 50, 255));
		if (wm->phase == WORM_DIRT2) { rect(wm->x - 8, wm->y - 4, 16, 8, C2D_Color32(120, 84, 50, 255)); rect(wm->x - 4, wm->y - 6, 8, 4, C2D_Color32(150, 110, 70, 255)); }
		for (int i = 7; i >= 0; i--) {
			const BossPiece *pc = &b->pc[w * 8 + i];
			if (pc->alive) {
				if (i == 0 && wm->flash > 0 && (g_tick & 4)) continue;
				const int id = pc->role == 0 ? SPR_lanmola_head : pc->role == 2 ? SPR_lanmola_tail : SPR_lanmola_body;
				shadow(pc->x, pc->y, 12);
				if (!sprite(id, pc->x, pc->y - pc->z)) rect(pc->x - 7, pc->y - 7 - pc->z, 14, 14, red);
			} else if (pc->boom > 0) {
				draw_boom(pc, pc->x, pc->y - pc->z);
			}
		}
	}
}

static void draw_moldorm(const Game *g)
{
	const Boss *b = &g->boss;
	const u32 red = C2D_Color32(200, 40, 40, 255);
	for (int i = 4; i >= 0; i--) {
		const BossPiece *pc = &b->pc[i];
		if (!pc->alive || (pc->lock > 0 && (g_tick & 4))) continue;
		const int id = i == 0 ? SPR_moldorm_head : i == 4 ? SPR_moldorm_tail : SPR_moldorm_body;
		if (!sprite(id, pc->x, pc->y)) rect(pc->x - 8, pc->y - 8, 16, 16, red);
	}
}

static void draw_aghanim(const Game *g)
{
	const Boss *b = &g->boss;
	const u32 red = C2D_Color32(200, 40, 40, 255);
	for (int i = 0; i < BOSS_BOMBS; i++) {
		const RedBomb *r = &b->bombs[i];
		if (!r->alive) continue;
		if (r->blast > 0) { if (!sprite(SPR_explosion_0 + (20 - r->blast) * 4 / 20, r->x, r->y)) rect(r->x - 20, r->y - 20, 40, 40, C2D_Color32(255, 200, 80, 200)); continue; }
		if (r->state != RB_CARRIED) shadow(r->x, r->y, 10);
		else continue; /* Link draws it over his head */
		if (r->fuse > 30 || (g_tick & 4) == 0)
			if (!sprite(SPR_bomb_0 + ((r->fuse / 6) & 1), r->x, r->y - r->z)) rect(r->x - 5, r->y - 5 - r->z, 10, 10, C2D_Color32(190, 30, 30, 255));
	}
	if (b->blackball > 127) {
		static const int FACE[4] = { SPR_aghanim_up, SPR_aghanim_down, SPR_aghanim_left, SPR_aghanim_right };
		const float y = b->y - AGHANIM_AY;
		if (!sprite(FACE[game_boss_facing(g)], b->x, y)) rect(b->x - 14, y - 14, 28, 28, red);
	}
	if (b->intro_phase >= AG_INTRO_BAG && b->intro_phase <= AG_INTRO_BLAST) {
		sprite(SPR_item_bag, b->bag_x, b->bag_y);
		if (b->intro_phase == AG_INTRO_SHIELD) {
			const int pulse = (g_tick / 4) & 1;
			disc(b->x, b->y + 4, 10 + pulse, C2D_Color32(135, 65, 240, 180));
			disc(b->x, b->y + 4, 6, C2D_Color32(205, 145, 255, 220));
		}
	}
	const BossPiece *ball = &b->pc[1];
	if (ball->alive) {
		const float t = ball->state == 0 ? 1.0f - ball->ktime / 15.0f : ball->state == 2 ? ball->ktime / 15.0f : 1.0f;
		disc(ball->x, ball->y, 2 + 8 * t, C2D_Color32(150, 80, 220, 255));
		disc(ball->x, ball->y, 1 + 4 * t, C2D_Color32(230, 200, 255, 255));
	}
	float xy[2][2], radius;
	const int n = game_boss_charge(g, xy, &radius);
	for (int i = 0; i < n; i++) {
		disc(xy[i][0], xy[i][1], radius, C2D_Color32(255, 150, 60, 255));
		disc(xy[i][0], xy[i][1], radius * 0.5f, C2D_Color32(255, 240, 160, 255));
	}
	if (b->grav && b->pc[0].alive) {
		const float pulse = (float)((g_tick / 4) & 1);
		disc(b->pc[0].x, b->pc[0].y, 14 + pulse, C2D_Color32(60, 20, 110, 255));
		disc(b->pc[0].x, b->pc[0].y, 8, C2D_Color32(10, 0, 30, 255));
	}
}

static void draw_boss(const Game *g)
{
	const Boss *b = &g->boss;
	if (b->kind == BOSS_NONE) return;
	if (b->alive) {
		switch (b->kind) {
		case BOSS_ARMOS: draw_armos(g); break;
		case BOSS_LANMOLA: draw_lanmola(g); break;
		case BOSS_MOLDORM: draw_moldorm(g); break;
		default: draw_aghanim(g); break;
		}
	}
	/* Armos' knights blow up where they fell; the slots from 8 up are the free explosions and sit on their own centre. */
	for (int i = 0; i < BOSS_PIECES; i++) {
		const BossPiece *pc = &b->pc[i];
		if (pc->alive || pc->boom <= 0 || b->kind == BOSS_LANMOLA) continue;
		draw_boom(pc, pc->x, pc->y - (b->kind == BOSS_ARMOS && i < 6 ? ARMOS_AY + pc->z : 0));
	}
}

static const char *got_text(int got);

/* The meals in the pack are one per class; each is named after the dish its icon shows. */
static const char *got_name(int what)
{
	switch (what) {
	case GOT_FOOD: return "Meal";
	case GOT_ANTIDOTE: return "Antidote";
	case GOT_BAG: return "Bag";
	case GOT_KEY: return "Key";
	case GOT_MASTER_KEY: return "Master Key";
	case GOT_MOON_PEARL: return "Moon Pearl";
	case GOT_KINSTONE: return "Kinstone Piece";
	case GOT_BOOMERANG: return "Boomerang";
	case GOT_BOMBS: return "Bombs";
	case GOT_ARROWS: return "Arrows";
	case GOT_POTION: return "Potion";
	case GOT_MAP: return "Map";
	case GOT_COMPASS: return "Compass";
	case GOT_BOW: return "Bow";
	case GOT_HOOKSHOT: return "Hookshot";
	case GOT_ROD: return "Fire rod";
	case GOT_ROD_VARIANT: return "Rod";
	case GOT_CAPE: return "Magic Cape";
	case GOT_RING: return "Ring";
	case GOT_ORB: return "Orb";
	case GOT_MAGIC: return "Large Magic";
	case GOT_ARROW_QUIVER: return "Quiver";
	case GOT_BOMB_BAG: return "Bomb Bag";
	case GOT_GEM_BAG: return "Treasure Bag";
	case GOT_SECRET: return "Treasure Chest";
	case GOT_LAMP: return "Lamp";
	case GOT_TUNIC: return "Tunic";
	case GOT_SWORD: return "Sword";
	case GOT_SHIELD: return "Shield";
	case GOT_GLOVE: return "Gloves";
	case GOT_PENDANT: return "Pendant";
	case GOT_CONTAINER: return "Heart";
	default: return "";
	}
}

/* The tunic on offer is the next level up. */
static int tunic_sprite(const Game *g) { return SPR_item_tunic_0 + (g->p.tunic < MAX_TUNIC ? g->p.tunic + 1 : MAX_TUNIC); }

static int got_sprite(const Game *g, int what)
{
	switch (what) {
	case GOT_TUNIC: return tunic_sprite(g);
	case GOT_SWORD: return SPR_upgrade_sword_0 + (g->p.sword < MAX_SWORD ? g->p.sword + 1 : MAX_SWORD);
	case GOT_SHIELD: return SPR_upgrade_shield_0 + (g->p.shield < MAX_SHIELD ? g->p.shield : MAX_SHIELD - 1);
	case GOT_GLOVE: return SPR_upgrade_glove_0 + (g->p.glove < MAX_GLOVE ? g->p.glove : MAX_GLOVE - 1);
	case GOT_KEY: return SPR_key_item;
	case GOT_BOMBS: return SPR_bombs_item;
	case GOT_ARROWS: return SPR_item_arrows;
	case GOT_POTION: return SPR_item_potion;
	case GOT_FOOD: return SPR_item_food_0;
	case GOT_ANTIDOTE: return SPR_item_antidote;
	case GOT_BAG: return SPR_item_bag;
	case GOT_MAP: return SPR_map_item;
	case GOT_COMPASS: return SPR_item_compass;
	case GOT_BOW: return SPR_item_bow;
	case GOT_HOOKSHOT: return SPR_item_hookshot;
	case GOT_ROD: return SPR_item_rod;
	case GOT_LAMP: return SPR_item_lamp;
	default: return SPR_heart_piece;
	}
}

enum { ART_MASTER_KEY = 195, ART_MOON_PEARL, ART_HUD_PEARL,
       ART_COUNTER = ART_HUD_PEARL + 4, ART_STORE_RUG = ART_COUNTER + 12, ART_MINE_KEEPER = ART_STORE_RUG + 9, ART_MINE_STORE };

static int shop_icon(const Game *g, ShopItem offer)
{
	const Reward item = offer.item;
	const int v = item.variant;
	switch (item.cls) {
	case 16: return SPR_upgrade_glove_0 + v;
	case 21: return SPR_COUNT + ART_MASTER_KEY;
	case 27: return SPR_item_magic_large;
	case 31: return SPR_COUNT + ART_MOON_PEARL;
	case 34: return SPR_collect_pendant_0 + v;
	case 41: return SPR_upgrade_shield_0 + v;
	case 44: return SPR_upgrade_sword_0 + v;
	case 40: return SPR_rupee_0 + combat_rupee_colour(item.amount);
	case 45: return SPR_chest;
	case 46: return SPR_item_tunic_0 + v;
	default: {
		int id = inventory_icon(item.cls, v);
		return id >= 0 ? id : got_sprite(g, offer.what);
	}
	}
}

static const char *shop_name(ShopItem offer)
{
	const int v = offer.item.variant;
	switch (offer.item.cls) {
	case 7: return v ? "Spread Bow" : "Bow";
	case 13: return game_food_name(v);
	case 16: return (const char *const[]){"Leather Gloves","Power Gloves","Super-Duper Gloves"}[v];
	case 33: return (const char *const[]){"Fire Orb","Ice Orb","Fairy Orb"}[v];
	case 34: return pendant_name(v);
	case 35: return game_soda_name(v);
	case 36: return (const char *const[]){"Health Potion","Magic Potion","Health & Magic Potion","Antidote Potion","Lon Lon Milk"}[v];
	case 38: return (const char *const[]){"Ring of Health","Ring of Rupees","Ring of Bombs","Ring of Arrows"}[v];
	case 39: return (const char *const[]){"Rod of Stone","Rod of Ice","Rod of Fire","Rod of Bombs","Rod of Hearts","Rod of Wealth"}[v];
	default: return got_name(offer.what);
	}
}

/* Origins from the source sprite manifest. Only variants 4 and 10 have a second frame. */
static void draw_keeper(unsigned variant, float x, float y, bool sold_out)
{
	static const uint8_t origin[][2] = {
		{8,21},{9,21},{8,21},{8,21},{8,22},{8,22},{8,21},{8,23},{8,21},{8,21},
		{8,21},{7,23},{7,22},{9,22},{8,24},{8,21},{10,23},{7,22},{9,20},{7,21},
		{8,21},{7,21},{8,21},{7,15},{8,20}
	};
	if (variant > KEEPER_JUSTIN) return;
	int id = drinks_sShopKeeper0_0_idx + variant + (variant > 4) + (variant > 10);
	if ((variant == 4 || variant == 10) && (g_tick / 30) % 2) id++;
	sheet_xf(g_drinks, id, origin[variant][0], origin[variant][1], x, y, 1, 1, 0);
	if (sold_out) {
		sheet_xf(g_drinks, drinks_sShadow_Sign_0_idx, 12, 2, x, y + 24, 1, 1, 0);
		sheet_xf(g_drinks, drinks_sSoldOut_0_idx, 17, 16, x, y + 24, 1, 1, 0);
	}
}

static void draw_tile_chests(const Game *g, bool lower, bool old)
{
	depth_set(stereo_plane(lower,18));
	const uint8_t (*tiles)[COLS] = old ? g->trans.old : g->tiles;
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) {
		const int t = tiles[y][x];
		if (!game_chest_tile(t) || (old ? g->trans.old_chest_lower[y][x] : game_chest_floor(g, x, y)) != lower) continue;
		const bool large = t == TILE_LARGE_CHEST || t == TILE_LARGE_CHEST_OPEN;
		const bool key = t == TILE_KEY_CHEST || t == TILE_KEY_CHEST_OPEN;
		const bool open = t == TILE_CHEST_OPEN || t == TILE_KEY_CHEST_OPEN || t == TILE_LARGE_CHEST_OPEN;
		draw_chest(x * TILE + 8, y * TILE + 8, large, key, open);
	}
}

static void draw_merchants_and_chests(const Game *g, bool lower)
{
	depth_set(stereo_plane(lower,18));
	if (g->outside || g->level < 1) return;
	if (g->level == 10) for (int i = 0; i < MINE_STORE_COUNT; i++) {
		const RtRect *q = &g->mine_store[i];
		if (q->w && g->mine_store_lower[i] == lower) sheet_xf(g_drinks, ART_MINE_STORE + i, 0, 0, q->x, q->y, 1, 1, 0);
	}
	if (g->miner_keeper.w && g->miner_keeper_lower == lower)
		sheet_xf(g_drinks, ART_MINE_KEEPER, 0, 0, g->miner_keeper.x, g->miner_keeper.y, 1, 1, 0);
	const int cell = g->cy * DUN_GRID + g->cx;
	for (int j = 0; j < g->nfixed_chests; j++) {
		const FixedChest *c = &g->fixed_chests[j];
		const RtRect *q = &c->rect;
		if (c->lower != lower) continue;
		const bool open = (g->fixed_chest_open[cell] & (1u << j)) != 0;
		const float x = q->x + q->w / 2, y = q->y + q->h / 2;
		const bool large = q->kind == RT_CHEST_FIXED_LARGE;
		draw_chest(x, y + (large ? 0 : 3), large, false, open);
	}
	ShopItem it[SHOP_ITEMS];
	if (!game_shop(g, it)) return;
	for (int j = 0; j < g->nshops; j++) {
		const ShopSite *s = &g->shops[j];
		const RtRect *q = &s->rect;
		if (s->lower != lower) continue;
		const bool general = q->kind == RT_SHOP_GENERAL;
		for (int y = 0; y < q->h; y += 8) for (int x = 0; x < q->w; x += 8) {
			const int col = x == 0 ? 0 : x == q->w - 8 ? 2 : 1;
			const int row = y == 0 ? 0 : y == q->h - 8 ? 3 : y == q->h - 16 ? 2 : 1;
			const int tile = general ? ART_STORE_RUG + (row == 3 ? 2 : row > 0 ? 1 : 0) * 3 + col : ART_COUNTER + row * 3 + col;
			sprite(SPR_COUNT + tile, q->x + x + 4, q->y + y + 4);
		}
		if (general) {
			bool sold_out = true;
			for (int k = 0; k < s->count; k++) if (!it[s->first + k].sold) sold_out = false;
			draw_keeper(g->keeper[cell][j], q->w ? q->x + q->w / 2 : ROOM_W / 2,
			    q->w ? q->y + 21 : 48, sold_out && !(g->chest.tick && g->chest.bought));
		}
	}
	for (int i = 0; i < SHOP_ITEMS; i++) {
		if (it[i].sold || it[i].lower != lower) continue;
		sprite(shop_icon(g, it[i]), it[i].x, it[i].y);
		text_centered(OX + it[i].x, OY + it[i].y + 9, 0.42f, g->p.rupees >= it[i].price ? GOLD : GREY, "%d", it[i].price);
	}
}

static void draw_chest_reveal(const Game *g)
{
	const ChestReveal *c = &g->chest;
	if (!c->tick) return;
	if (c->bought) draw_chest(c->x, c->y - 8, false, false, true);
	if (c->cursed) {
		const int frame = (c->tick - 1) * 28 / CHEST_CURSE_TICKS;
		sheet_xf(g_drinks, drinks_sCursed_0_idx + frame, 29, 47, c->x, c->y - (c->bought ? 12 : 6), 1, 1, 0);
	} else {
		const float z = fminf(c->tick * 0.25f, 8);
		const float y = floorf(c->y - (c->bought ? 6 : 0) - z);
		sprite(shop_icon(g, (ShopItem){ .what = game_reward_kind(c->item), .item = c->item }), c->x, y - 6);
		if (c->item.amount > 1)
			text_centered(OX + c->x + 10, OY + y - 10, 0.4f, WHITE, "%u", (unsigned)c->item.amount);
	}
}

/* Draw the fountain's occupants beneath the player. */
static void draw_special(const Game *g)
{
	switch (game_room_kind(g)) {
	case ROOM_SECRET_FAIRY: {
		float bob = sinf(g_tick / 9.0f) * 4;
		rect(ROOM_W / 2 - 22, ROOM_H / 2 - 22, 44, 44, C2D_Color32(120, 200, 255, 40));
		sprite(SPR_fairy_0 + ((g_tick / 8) & 1), ROOM_W / 2, ROOM_H / 2 - 6 + bob);
		break;
	}
	case ROOM_SECRET_ZORA:
		sprite_xf(SPR_zora_0 + (g->zora_reward.amount && g->zora_tick > 120 ? 2 :
		    g->gem_trade_active || g->zora_tick ? 1 : (g_tick / 40) % 2), 16, 26, ROOM_W / 2, 82, 1, 1, 0);
		if (g->zora_reward.amount && g->zora_tick) {
			const Reward r = g->zora_reward;
			sprite(shop_icon(g, (ShopItem){ .what = g->got, .item = r }), ROOM_W / 2, 50);
			text_centered(OX + ROOM_W / 2, OY + 103, 0.43f, GOLD, "Trade complete");
		} else if (g->zora_tick && g->got == GOT_FULL && g->got_timer > 0)
			text_centered(OX + ROOM_W / 2, OY + 104, 0.43f, GOLD, "No room for the prize. Gems kept.");
		else if (!g->gem_trade_active && !g->dlg.active && game_zora_reachable(g))
			text_centered(OX + ROOM_W / 2, OY + 104, 0.43f, GOLD, "Interact: trade two gems");
		break;
	default: break;
	}
}

/* Draws a sprite centred at (wx, wy), mirrored when xs is negative. */
static bool sprite_mid(int id, float wx, float wy, float xs)
{
	if (!g_sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(g_sheet)) return false;
	const C2D_Image img = C2D_SpriteSheetGetImage(g_sheet, id);
	return sprite_xf(id, img.subtex->width / 2.0f, img.subtex->height / 2.0f, wx, wy, xs, 1.0f, 0);
}

/* Original GameMaker seqGameOver letter motion. The shared left sweep
   starts at frame 98; a few letters begin that sweep a few ticks early. */
static void draw_game_over(unsigned age)
{
	static const struct { int sprite, start, land, x, sweep, home; } letters[] = {
		{0, 0, 15, -63, 98, 103}, {1, 15, 29, -47, 96, 105},
		{2, 29, 42, -31, 94, 106}, {3, 42, 53, -15, 92, 108},
		{4, 53, 62,   9, 90, 113}, {5, 62, 70,  25, 88, 114},
		{3, 70, 77,  41, 86, 116}, {6, 77, 98, -63, 98, 117},
	};
	for (unsigned i = 0; i < sizeof letters / sizeof letters[0]; i++) {
		const int t = age, x = letters[i].x, end = i < 4 ? -39 + i * 8 : 9 + (i - 4) * 8;
		float px;
		if (t < letters[i].start) continue;
		if (t < letters[i].land)
			px = 128 + (x - 128) * (float)(t - letters[i].start) / (letters[i].land - letters[i].start);
		else if (t < letters[i].sweep) px = x;
		else if (t < 98) px = fmaxf(-63, x - (t - letters[i].sweep) * 9);
		else if (t < letters[i].home) px = fminf(end, -63 + (t - 98) * 5);
		else px = end;
		sheet_xf(g_drinks, drinks_sGameOver0_0_idx + letters[i].sprite, 0, 0, 128 + px, 88, 1, 1, 0);
	}
}

/* The pose from LinkSprites_Construct, with the same foot origin as Stand.
   Keep its full image independent of direction, shield and walking frames. */
static bool draw_chest_holder(const Game *g, float x, float y)
{
	if (!game_chest_holding(g)) return false;
	const int id = drinks_chest_hold_0_0_idx + g->character * (MAX_TUNIC + 1) + g->p.tunic;
	return sheet_xf(g_drinks, id, 8, 21, x, y, 1, 1, 0);
}

/* Draws Link as the game does: his animation for the state he is in, the pot he lifts or carries, and the sword blade, with
   his feet origin at (lx, ly) in room coordinates and everything scaled by k. */
static void draw_link(const Player *p, float lx, float ly, float k)
{
	if (g_death_tick >= DEATH_RED_TICK) {
		const int age = g_death_tick - DEATH_RED_TICK;
		static const uint8_t spin[] = { DIR_LEFT, DIR_UP, DIR_RIGHT, DIR_DOWN };
		if (age >= 72) {
			const int fall = (age - 72) / 5;
			const int id = g_death_sprite + (fall < 2 ? fall : 2);
			if (g_revival_glow && g_drinks && id < (int)C2D_SpriteSheetCount(g_drinks)) {
				const C2D_Image img = C2D_SpriteSheetGetImage(g_drinks, id);
				static const uint32_t colors[] = { 0xff6464, 0xffffff, 0x75ff88, 0xffffff, 0x89aaff, 0xffffff, 0xffffff, 0xffffff };
				const uint32_t c = colors[(g_death_tick - REVIVE_ORBIT) % 8];
				C2D_ImageTint tint;
				C2D_PlainImageTint(&tint, C2D_Color32(c >> 16, c >> 8, c, 255), 0.65f);
				if(draw_visible(OX+lx-8*k,OY+ly-22*k,img.subtex->width*k,img.subtex->height*k))
					C2D_DrawImageAt(img, OX + lx - 8 * k, OY + ly - 22 * k, 0, &tint, k, k);
				return;
			}
			if (sheet_xf(g_drinks, id, 8, 22, lx, ly, k, k, 0)) return;
		}
		const LinkAnim *a = &LINK_ANIMS[LA_STAND][spin[(age / 6) % 4]];
		const float ox = a->flip ? a->w - a->ox : a->ox, xs = a->flip ? -k : k;
		if (!(g_chars && sheet_xf(g_chars, a->first, ox, a->oy, lx, ly, xs, k, 0)))
			sprite_xf(SPR_COUNT + LINK_FRAMES[a->first], ox, a->oy, lx, ly, xs, k, 0);
		return;
	}
	if (p->cape_on) return;
	if (!(p->hurt > 0 && (p->hurt / 3) & 1)) {
		int anim = LA_STAND, frame = 0;
		const bool moving = p->anim > 0;
		if (p->bounce > 0) anim = LA_HURT;
		else if (p->state == PS_LIFT) { anim = LA_PICKUP; frame = (LIFT_TICKS - p->st) * LINK_ANIMS[LA_PICKUP][p->dir].fps / 60; }
		else if (p->state == PS_THROW) { anim = LA_THROWING; frame = (THROW_TICKS - p->st) * LINK_ANIMS[LA_THROWING][p->dir].fps / 60; }
		else if (p->swing > 0 || p->sword_mode != SM_NONE) { anim = LA_SWORD; frame = SWING_FRAME(p); }
		else if (p->carry) { anim = moving ? LA_CARRYING : LA_STAND; frame = moving ? p->anim * LINK_ANIMS[LA_CARRYING][p->dir].fps / 60 : 1; }
		else if (p->push >= PUSH_DELAY) { anim = LA_PUSH; frame = (p->push - PUSH_DELAY) * LINK_ANIMS[LA_PUSH][p->dir].fps / 60; }
		else if (moving) { anim = LA_WALK; frame = p->anim * LINK_ANIMS[LA_WALK][p->dir].fps / 60; }
		const LinkAnim *a = &LINK_ANIMS[anim][p->dir];
		frame %= a->count;
		/* Left reuses the right-facing frames mirrored about the origin. */
		const float ox = a->flip ? a->w - a->ox : a->ox;
		const float xs = a->flip ? -k : k;
		if (!(g_chars && sheet_xf(g_chars, a->first + frame, ox, a->oy, lx, ly, xs, k, 0)) &&
		    !sprite_xf(SPR_COUNT + LINK_FRAMES[a->first + frame], ox, a->oy, lx, ly, xs, k, 0))
			rect(lx - 6 * k, ly - 10 * k, 12 * k, 12 * k, C2D_Color32(60, 200, 80, 255));
		if (p->carry || (p->state == PS_LIFT && frame >= a->count / 2) || (p->state == PS_THROW && frame == 0)) {
			const float cy = ly + (-18 + (p->carry && moving ? (p->anim / 5) % 3 : 0)) * k;
			if (g_carry_bomb) sprite_mid(SPR_bomb_0 + ((g_tick / 6) & 1), lx, cy - 4 * k, k);
			else if (g_carry_chicken) sheet_xf(g_drinks, 185 + ((g_tick / 6) & 1), 8, 13, lx, cy, p->dir == DIR_LEFT ? -k : k, k, 0);
			else if (p->carry_orb || g_throw_orb) sprite_mid(SPR_extra_orb_0 + (p->carry_orb ? p->carry_orb : g_throw_orb) - 1, lx, cy - 4 * k, k);
			else sprite_xf(SPR_pot, 8, 12, lx, cy, k, k, 0);
		}
	}
	/* Shield_Draw: the original offsets the shield from Link's feet. The walking bob and
	   special-action poses are simplified until their separate animation tables are ported. */
	if (p->shield > 0 && p->shield <= MAX_SHIELD && !p->carry && p->state == PS_FREE && p->swing <= 0 && p->sword_mode == SM_NONE && !(p->hurt > 0 && (p->hurt / 3) & 1)) {
		static const float dx[4] = { 5, -5, -6, 6 }, dy[4] = { -7, -4, -8, -8 };
		static const int ox[4][4] = { {6,6,4,0}, {7,7,4,0}, {6,6,4,0}, {6,6,4,0} };
		static const int oy[4][4] = { {7,6,6,6}, {8,8,7,7}, {7,7,7,7}, {8,8,7,7} };
		const int tier = p->shield - 1, dir = p->dir;
		sprite_xf(SPR_equipped_shield_0_up + tier * 4 + dir, ox[tier][dir], oy[tier][dir], lx + dx[dir] * k, ly + dy[dir] * k, k, k, 0);
	}
	if (SWING_HITTING(p) || (p->swing > 0 && p->swing < SWING_TICKS)) {
		const SwordPose sp = game_sword_pose(p, SWING_FRAME(p));
		static const int blade[4] = { SPR_sword, SPR_sword_1, SPR_sword_2, SPR_sword_3 };
		const int level = p->sword < 0 ? 0 : p->sword > MAX_SWORD ? MAX_SWORD : p->sword;
		static const int origin_y[6] = { 14, 14, 15, 18, 18, 18 };
		const int blade_sprite = level == 0 ? blade[sp.image] : SPR_sword_level_1_0 + (level - 1) * 4 + sp.image;
		sprite_xf(blade_sprite, 8, origin_y[level], lx + (sp.x - p->x) * k, ly + (sp.y - (p->y + LINK_ORIGIN_Y)) * k, sp.xscale * k, sp.yscale * k, sp.angle);
		if (p->sword_mode == SM_CHARGE && p->sword >= SPIN_LEVEL && p->sword_t >= CHARGE_TICKS) { /* oSword's charge spark */
			const float r = (1 + (p->sword_t / 5) % 2) * k;
			rect(lx + (sp.x - p->x) * k - r, ly + (sp.y - (p->y + LINK_ORIGIN_Y)) * k - r, 2 * r, 2 * r, C2D_Color32(255, 255, 255, 255));
		}
	}
}

/* ---- Level 0, the castle approach in the rain ----
   The ground, the bushes and the gate are drawn from the atlas of tools/export_front.py. The rain, the leaves and the lightning follow oIntro, oRainDrop,
   oRainSplash and oLeaf_Outside. The bush effect runs at sBush_Destroy's 12 fps (a frame every 5 ticks) and a splash at sRainSplash's 16 fps
   (frame = t * 16 / 60, over 12 ticks). */
/* outside.t3x: the floor and over layers of each screen, then the sprites in the order tools/export_front.py lists them */
enum { OB = OUTSIDE_CELLS * 2, OI_BUSH = OB, OI_GATE = OB + 2, OI_DROP = OB + 4, OI_SPLASH = OB + 5, OI_LEAF = OB + 8, OI_CUT = OB + 9, OI_FROG = OB + 17, OI_SHADOW = OB + 20,
       OI_DROP_DARK = OB + 21, OI_SPLASH_DARK = OB + 22, CUT_FRAMES = 8, CUT_TICKS = 5, SPLASH_LEN = 12 };
#define RAIN_DROPS 160
#define RAIN_SPLASHES 48
#define RAIN_LEAVES 24
#define RAIN_CUTS 16

typedef struct { float x, y, vx; bool alive; } Drop;
typedef struct { short x, y, t; bool alive; } Splash;
typedef struct { float x, y, vx, vy, speed, angle; int flip_x, flip_y, rot, spin_left, spin_dir, timer; bool alive, spinning; } Leaf;
typedef struct { short x, y, t; bool alive; } BushCut;

static struct {
	Drop drops[RAIN_DROPS];
	Splash splashes[RAIN_SPLASHES];
	Leaf leaves[RAIN_LEAVES];
	BushCut cuts[RAIN_CUTS];
	bool bush_was[OUTSIDE_BUSH_MAX];
	int next_drops, next_splash, next_leaf, next_flash, flash;
	float fade; /* DarkScreenAlpha: the black the adventure fades in from */
	uint32_t seed;
} g_wx;

static int wx_int(int lo, int hi)
{
	g_wx.seed = g_wx.seed * 1664525u + 1013904223u;
	return lo + (int)((g_wx.seed >> 8) % (unsigned)(hi - lo + 1));
}

static float wx_float(float lo, float hi) { return lo + (hi - lo) * (float)wx_int(0, 9999) / 9999.0f; }
static bool wx_prob(float p) { return wx_float(0, 1) < p; }

static void wx_drop(float x, float y)
{
	for (int i = 0; i < RAIN_DROPS; i++)
		if (!g_wx.drops[i].alive) { g_wx.drops[i] = (Drop){ x, y, -3, true }; return; }
}

static void wx_splash(void)
{
	for (int i = 0; i < RAIN_SPLASHES; i++)
		if (!g_wx.splashes[i].alive) { g_wx.splashes[i] = (Splash){ (short)wx_int(0, ROOM_W), (short)wx_int(0, ROOM_H), 0, true }; return; }
}

static void wx_leaf(float x, float y)
{
	for (int i = 0; i < RAIN_LEAVES; i++) {
		if (g_wx.leaves[i].alive) continue;
		Leaf *l = &g_wx.leaves[i];
		memset(l, 0, sizeof *l);
		l->alive = true; l->x = x; l->y = y;
		l->speed = wx_float(3, 5); l->angle = wx_float(220, 260);
		l->vx = l->speed * cosf(l->angle * 3.14159265f / 180); l->vy = -l->speed * sinf(l->angle * 3.14159265f / 180);
		l->flip_x = wx_int(0, 1) ? 1 : -1; l->flip_y = wx_int(0, 1) ? 1 : -1; l->rot = 90 * wx_int(0, 3);
		l->spin_dir = wx_int(0, 1) ? 1 : -1; l->spin_left = wx_int(340, 380); l->timer = wx_int(30, 180);
		return;
	}
}

/* Syncs the bush bookkeeping with the game just begun or loaded and, for a new adventure, starts the fade in from black. */
static void weather_reset(const Game *g, bool fade)
{
	memset(&g_wx, 0, sizeof g_wx);
	g_wx.seed = (uint32_t)time(NULL) | 1;
	memcpy(g_wx.bush_was, g->bush_alive, sizeof g_wx.bush_was);
	g_wx.next_flash = wx_int(60, 100);
	g_wx.fade = fade && g->outside ? 1.0f : 0.0f;
	for (int n = wx_int(10, 20); n > 0; n--) wx_drop((float)wx_int(0, ROOM_W - 1), (float)wx_int(0, ROOM_H - 1));
	for (int n = wx_int(10, 20); n > 0; n--) wx_splash();
	for (int n = wx_int(5, 12); n > 0; n--) wx_leaf((float)wx_int(0, ROOM_W - 1), (float)wx_int(0, ROOM_H - 1));
}

static void weather_step(const Game *g)
{
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) {
		if (g_wx.bush_was[i] && !g->bush_alive[i]) {
			for (int k = 0; k < RAIN_CUTS; k++)
				if (!g_wx.cuts[k].alive) {
					/* oBush_Step_2 spawns the effect at the bush's centre, 8 pixels higher */
					g_wx.cuts[k] = (BushCut){ (short)(OUTSIDE_BUSHES[i].x + 8), (short)OUTSIDE_BUSHES[i].y, 0, true };
					break;
				}
		}
		g_wx.bush_was[i] = g->bush_alive[i];
	}
	for (int k = 0; k < RAIN_CUTS; k++)
		if (g_wx.cuts[k].alive && ++g_wx.cuts[k].t >= CUT_FRAMES * CUT_TICKS) g_wx.cuts[k].alive = false;
	if (!g->outside) return;

	if (g_wx.fade > 0 && (g_wx.fade -= 0.075f) < 0) g_wx.fade = 0;
	for (int i = 0; i < RAIN_DROPS; i++) {
		Drop *d = &g_wx.drops[i];
		if (!d->alive) continue;
		d->x += d->vx; d->y += 8; d->vx += wx_float(-0.025f, 0.025f);
		if (d->y > ROOM_H - 1 + 20) d->alive = false;
	}
	if (--g_wx.next_drops <= 0) {
		g_wx.next_drops = 2;
		for (int n = wx_int(3, 6); n > 0; n--) wx_drop((float)wx_int(8, ROOM_W * 3 / 2), (float)wx_int(-64, 0));
	}
	for (int i = 0; i < RAIN_SPLASHES; i++)
		if (g_wx.splashes[i].alive && ++g_wx.splashes[i].t >= SPLASH_LEN) g_wx.splashes[i].alive = false;
	if (--g_wx.next_splash <= 0) {
		g_wx.next_splash = wx_int(1, 5);
		for (int n = wx_int(2, 4); n > 0; n--) wx_splash();
	}
	for (int i = 0; i < RAIN_LEAVES; i++) {
		Leaf *l = &g_wx.leaves[i];
		if (!l->alive) continue;
		l->x += l->vx; l->y += l->vy;
		if (wx_prob(0.075f)) l->flip_x = -l->flip_x;
		else if (wx_prob(0.075f)) l->flip_y = -l->flip_y;
		if (l->timer > 0 && --l->timer == 0) { l->spinning = true; l->spin_dir = wx_int(0, 1) ? 1 : -1; l->spin_left = wx_int(340, 380); }
		if (l->spinning) {
			const int a = wx_int(8, 30) * l->spin_dir;
			l->angle += a;
			l->spin_left -= a < 0 ? -a : a;
			if (l->spin_left <= 0) { l->spinning = false; l->timer = wx_int(30, 180); }
		} else if (wx_prob(0.8f)) {
			l->angle += wx_float((float)wx_int(-15, -2), (float)wx_int(2, 15));
			l->angle = fminf(260, fmaxf(220, l->angle));
		}
		l->vx = l->speed * cosf(l->angle * 3.14159265f / 180); l->vy = -l->speed * sinf(l->angle * 3.14159265f / 180);
		if (l->x < 0 || l->y > ROOM_H - 1) l->alive = false;
	}
	if (--g_wx.next_leaf <= 0) {
		g_wx.next_leaf = wx_int(1, 40);
		for (int n = wx_int(1, 3); n > 0; n--) wx_leaf((float)wx_int(0, ROOM_W * 3 / 2), 0);
	}
	if (g_wx.flash > 0) {
		if (--g_wx.flash == 0) g_wx.next_flash = wx_int(30, 180);
	} else if (--g_wx.next_flash <= 0) {
		g_wx.flash = wx_int(0, 2) < 2 ? 2 : 3;
	}
}

static void outside_ground(const Game *g, int cell)
{
	sheet_draw(g_outside, cell * 2, 0, 0, OX, OY, 1, 1, 0, 1);
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++)
		if (OUTSIDE_BUSHES[i].cell == cell && g->bush_alive[i]) sheet_draw(g_outside, OI_BUSH, 0, 0, OX + OUTSIDE_BUSHES[i].x, OY + OUTSIDE_BUSHES[i].y, 1, 1, 0, 1);
	if (OUTSIDE_DOOR[0] == cell) sheet_draw(g_outside, OI_GATE + (g->door_open ? 1 : 0), 0, 0, OX + OUTSIDE_DOOR[1], OY + OUTSIDE_DOOR[2], 1, 1, 0, 1);
}

/* oFrog: sShadow_Large under it, then sFrog, which blinks for 30 ticks of every 120 (Alarm_2 waits 90, Alarm_3 30; it starts mid-blink). */
static void frog_draw(const Game *g)
{
	if (g->room != OUTSIDE_FROG.cell) return;
	sheet_draw(g_outside, OI_SHADOW, 6, 3, OX + OUTSIDE_FROG.x, OY + OUTSIDE_FROG.y - 1, 1, 1, 0, 1);
	sheet_draw(g_outside, OI_FROG + (g_tick % 120 < 30 ? 1 : 0), 9, 14, OX + OUTSIDE_FROG.x, OY + OUTSIDE_FROG.y, 1, 1, 0, 1);
}

static void outside_over(int cell) { sheet_draw(g_outside, cell * 2 + 1, 0, 0, OX, OY, 1, 1, 0, 1); }

static void outside_cuts(void)
{
	for (int k = 0; k < RAIN_CUTS; k++)
		if (g_wx.cuts[k].alive) sheet_draw(g_outside, OI_CUT + g_wx.cuts[k].t / CUT_TICKS, 16, 22, OX + g_wx.cuts[k].x, OY + g_wx.cuts[k].y, 1, 1, 0, 1);
}

/* The black bars around the 256 x 224 playfield: whatever was drawn past it is hidden again. */
static void crop_playfield(void)
{
	if(g_composing)return; /* camera compositing clips the complete viewport */
	g_shx = g_shy = 0;
	const u32 black = C2D_Color32(0, 0, 0, 255);
	rect(-BASE_OX, -BASE_OY, BASE_OX, TOP_H, black);
	rect(ROOM_W, -BASE_OY, BASE_OX, TOP_H, black);
	rect(0, -BASE_OY, ROOM_W, BASE_OY, black);
	rect(0, VIEW_H, ROOM_W, BASE_OY, black);
}

static void dark_draw(const Game *g);
static bool camera_lights(const Game *g,LightSet *out,int *ox,int *oy);

static void weather_draw(const Game *g)
{
	const bool dark = (g->challenges & CH_DARK) != 0;
	for (int i = 0; i < RAIN_DROPS; i++)
		if (g_wx.drops[i].alive) sheet_draw(g_outside, dark ? OI_DROP_DARK : OI_DROP, 0, 16, OX + g_wx.drops[i].x, OY + g_wx.drops[i].y, 1, 1, 0, 1);
	for (int i = 0; i < RAIN_SPLASHES; i++)
		if (g_wx.splashes[i].alive) sheet_draw(g_outside, (dark ? OI_SPLASH_DARK : OI_SPLASH) + g_wx.splashes[i].t * 16 / 60, 4, 5, OX + g_wx.splashes[i].x, OY + g_wx.splashes[i].y, 1, 1, 0, 1);
	for (int i = 0; i < RAIN_LEAVES; i++)
		if (g_wx.leaves[i].alive) sheet_draw(g_outside, OI_LEAF, 4, 3, OX + g_wx.leaves[i].x, OY + g_wx.leaves[i].y, (float)g_wx.leaves[i].flip_x, (float)g_wx.leaves[i].flip_y, (float)g_wx.leaves[i].rot, 1);
	/* Pitch Black darkens the scene with Link's light; the lightning turns the lighting off for its two or three ticks. */
	if (dark) dark_draw(g);
	/* oIntro_Draw: a dark blue night at 65%, white while the lightning strikes; Pitch Black keeps the day and only flashes. */
	if (dark) {
		if (g_wx.flash) rect(0, 0, ROOM_W, ROOM_H, C2D_Color32(255, 255, 255, 128));
	} else {
		rect(0, 0, ROOM_W, ROOM_H, g_wx.flash ? C2D_Color32(255, 255, 255, 166) : C2D_Color32(0, 0, 0x30, 166));
	}
	if (g_wx.fade > 0) rect(0, 0, ROOM_W, ROOM_H, C2D_Color32(0, 0, 0, (u32)(255 * g_wx.fade)));
	crop_playfield();
}

/* shd_PixelRender on a dark room: every pixel is multiplied by the light that reaches it. The light is worked out on a grid of
   LIGHT_STEP pixels and the GPU blends it between the corners; `x` and `y` place the cell on the playfield while the camera scrolls.
   The original lets a bright light lift a pixel past its own colour; this multiply can only darken, so the light stops at 1. */
/* Light colours are independent of the eye. Eight visible cached cells (or
   the two exterior transition slices) share one packed mesh per frame. */
static void light_quads(const LightSet *set, float x, float y,int ox,int oy)
{
	static struct { LightSet set; int ox,oy,bounds[4]; uint32_t colours[LIGHT_ROWS][LIGHT_COLS]; } cache[8];
	static unsigned tick,count;
	static float grid[LIGHT_ROWS][LIGHT_COLS][3];
	if(tick!=g_tick){tick=g_tick;count=0;}
	int bounds[4]={0,0,LIGHT_COLS-1,LIGHT_ROWS-1};
	if(g_composing){
		const float left=200-200/g_stereo_scale,top=120-120/g_stereo_scale;
		const float px=BASE_OX+g_camx+x,py=BASE_OY+g_camy+y;
		/* One extra grid step covers edge snapping and the adjacent vertices
		   used by interpolation. No offscreen light samples are evaluated. */
		bounds[0]=(int)fmaxf(0,floorf((left-px)/LIGHT_STEP)-1);
		bounds[1]=(int)fmaxf(0,floorf((top-py)/LIGHT_STEP)-1);
		bounds[2]=(int)fminf(LIGHT_COLS-1,ceilf((400-left-px)/LIGHT_STEP)+1);
		bounds[3]=(int)fminf(LIGHT_ROWS-1,ceilf((240-top-py)/LIGHT_STEP)+1);
		if(bounds[0]>=bounds[2] || bounds[1]>=bounds[3])return;
	}
	unsigned slot=0;
	while(slot<count && (memcmp(cache[slot].bounds,bounds,sizeof bounds) || cache[slot].ox!=ox || cache[slot].oy!=oy || cache[slot].set.n!=set->n || memcmp(cache[slot].set.l,set->l,set->n*sizeof(Light))))slot++;
	/* At most eight camera cells are assembled. Outside transitions use two.
	   A bounded fallback remains correct if a future renderer needs more. */
	if(slot==count){
		if(count<8)count++;else slot=7;
		cache[slot].set=*set;cache[slot].ox=ox;cache[slot].oy=oy;memcpy(cache[slot].bounds,bounds,sizeof bounds);
		light_grid_region_at(set,0,ox,oy,bounds[0],bounds[1],bounds[2],bounds[3],grid);
		for(int j=bounds[1];j<=bounds[3];j++)for(int i=bounds[0];i<=bounds[2];i++){
			const float *v=grid[j][i];
			cache[slot].colours[j][i]=C2D_Color32((u32)(fminf(v[0],1)*255+.5f),
			    (u32)(fminf(v[1],1)*255+.5f),(u32)(fminf(v[2],1)*255+.5f),255);
		}
	}
	/* Uniform dark areas need one rectangle, not a mosaic of 8px quads.
	   Merge only bit-identical colours: varying gradients keep their vertices. */
	uint32_t covered[LIGHT_ROWS-1]={0};
	for(int j=bounds[1];j<bounds[3];j++)for(int i=bounds[0];i<bounds[2];i++){
		if(covered[j]&(1u<<i))continue;
		const u32 *top=cache[slot].colours[j],*bottom=cache[slot].colours[j+1];
		if((top[i]&top[i+1]&bottom[i]&bottom[i+1])==0xffffffffu)continue;
		int w=1,h=1;
		const u32 colour=top[i];
		if(colour==top[i+1] && colour==bottom[i] && colour==bottom[i+1]){
			while(i+w<bounds[2] && !(covered[j]&(1u<<(i+w))) && top[i+w+1]==colour && bottom[i+w+1]==colour)w++;
			const uint32_t mask=w==32?UINT32_MAX:((1u<<w)-1)<<i;
			while(j+h<bounds[3] && !(covered[j+h]&mask)){
				int x=i;while(x<=i+w && cache[slot].colours[j+h+1][x]==colour)x++;
				if(x<=i+w)break;
				covered[j+h]|=mask;h++;
			}
			i+=w-1;
		}
		const int first=i-w+1;
		const float px=BASE_OX+g_camx+x+first*LIGHT_STEP,py=BASE_OY+g_camy+y+j*LIGHT_STEP;
		if(draw_visible(px,py,w*LIGHT_STEP,h*LIGHT_STEP))
			C2D_DrawRectangle(px,py,0,w*LIGHT_STEP,h*LIGHT_STEP,top[first],top[first+w],cache[slot].colours[j+h][first],cache[slot].colours[j+h][first+w]);
	}
}

static void dark_draw(const Game *g)
{
	static const int DSX[4] = { 0, 1, 0, -1 }, DSY[4] = { -1, 0, 1, 0 };
	static LightSet now, before;
	int ox=0,oy=0;
	if(!camera_lights(g,&now,&ox,&oy))game_lights(g,&now);
	const bool dark = (now.n > 0 || game_room_dark(g)) && !(g->outside && g_wx.flash);
	const Transition *tr = &g->trans;
	const bool old_dark = tr->active && game_old_lights(g, &before) >= 0;
	if (!dark && !old_dark) return;
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_COLOR, GPU_ZERO, GPU_ZERO, GPU_ONE);
	if (tr->active) {
		const float shift = tr->dist * (float)tr->t / (float)tr->dur;
		if (old_dark) light_quads(&before, -DSX[tr->side] * shift, -DSY[tr->side] * shift,0,0);
		if (dark) light_quads(&now, DSX[tr->side] * (tr->dist - shift), DSY[tr->side] * (tr->dist - shift),ox,oy);
	} else {
		light_quads(&now, 0, 0,ox,oy);
	}
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
	crop_playfield();
}

/* oWallLight: the fixture on each plain wall, burning (its fire cycles through four frames) or dead. */
static void wall_fixtures(const uint8_t wl[4])
{
	static const int BACK[4] = { SPR_wl_t_back_0, SPR_wl_r_back_0, SPR_wl_b_back_0, SPR_wl_l_back_0 };
	static const int OFF[4] = { SPR_wl_t_off, SPR_wl_r_off, SPR_wl_b_off, SPR_wl_l_off };
	static const int FIRE[4] = { SPR_wl_t_torch_0, SPR_wl_r_torch_0, SPR_wl_b_torch_0, SPR_wl_l_torch_0 };
	static const float PX[4] = { 128, 248, 128, 8 }, PY[4] = { 8, 128, 248, 128 };
	for (int sd = 0; sd < 4; sd++) {
		if (wl[sd] == WL_NONE) continue;
		if (wl[sd] == WL_OFF) { sprite(OFF[sd], PX[sd], PY[sd]); continue; }
		const int f = (int)((g_tick / 8) & 3);
		sprite(BACK[sd] + f, PX[sd], PY[sd]);
		sprite(FIRE[sd] + f, PX[sd], PY[sd]);
	}
}

/* The original draws the foam on the lower floor and the falling sheet above Link. */
static void draw_waterfalls(const uint8_t tiles[ROWS][COLS], bool upper)
{
	depth_set(stereo_plane(!upper,0));
	const int frame = (int)((g_tick / 8) % 3);
	for (int x = 0; x < COLS; x++) for (int y = 0; y < ROWS; y++) {
		if (tiles[y][x] != TILE_WATERFALL || (y > 0 && tiles[y - 1][x] == TILE_WATERFALL)) continue;
		int bottom = y + 1; while (bottom < ROWS && tiles[bottom][x] == TILE_WATERFALL) bottom++;
		float height = (float)((bottom - y) * TILE);
		if (upper) {
			float body = height > 11 ? height - 11 : height;
			sprite_xf(SPR_floor_waterfall_0 + frame, 0, 0, x * TILE, y * TILE, 1, body / 53.0f, 0);
		} else sprite_xf(SPR_waterfall_base_0 + frame, 0, 0, x * TILE, bottom * TILE - 11, 1, 1, 0);
	}
}

static const int PRISONER_SPRITES[14] = { drinks_sPrisoner0_0_idx, drinks_sPrisoner1_0_idx, drinks_sPrisoner2_0_idx, drinks_sPrisoner3_0_idx, drinks_sPrisoner4_0_idx, drinks_sPrisoner5_0_idx, drinks_sPrisoner6_0_idx, drinks_sPrisoner7_0_idx, drinks_sPrisoner8_0_idx, drinks_sPrisoner9_0_idx, drinks_sPrisoner10_0_idx, drinks_sPrisoner11_0_idx, drinks_sPrisoner12_0_idx, drinks_sPrisoner13_0_idx };
static void draw_prison_at(const Game *g, bool lower, bool caps, int cx, int cy)
{
	depth_set(stereo_plane(lower,caps?22:18));
	for(int n=0;n<g->njails;n++){
		const PrisonJail *j=&g->jails[n];RtRect q;
		if(j->lower!=lower || !prison_rect_at(g,n,cx,cy,&q))continue;
		const int w=q.w/8,left=w/2,right=w-left,centre=q.x+left*8;
		if(caps){
			for(int i=0;i<w;i++)sprite(SPR_COUNT+(i==0?drinks_jail_56_0_idx:i==w-1?drinks_jail_61_0_idx:drinks_jail_57_0_idx),q.x+i*8+4,q.y+4);
			continue;
		}
		if(!j->type){
			sprite(SPR_COUNT+drinks_sShadow_Large_0_idx,q.x+j->walk_x,q.y+7);
			sheet_xf(g_drinks,PRISONER_SPRITES[j->id]+j->frame,PRISON_SPRITE[j->id].ox,PRISON_SPRITE[j->id].oy,q.x+j->walk_x,q.y+8,j->dir,1,0);
			if(game_cell_dark(g,cx,cy) && !game_no_lights(g)){
				const int f=(g_tick/8)&3;
				sprite_xf(SPR_wl_t_back_0+f,0,0,centre-16,q.y-32,1,1,0);
				sprite_xf(SPR_wl_t_torch_0+f,0,0,centre-8,q.y-32,1,1,0);
			}
		}
		const int first=SPR_COUNT+drinks_jail_56_0_idx;
		/* These three tile layers reproduce Dungeon_Draw_Jail, including the
		   different right half of an open cell and the 16px centre passage. */
		for(int side=0;side<(j->type?2:1);side++){
			const int start=side?left+1:2,end=j->type?(side?w-2:left-1):w-2;
			for(int i=start;i<end;i++){
				sprite(side?SPR_COUNT+drinks_jail_60_1_idx:first+3,q.x+i*8+4,q.y+12);
				sprite(side?SPR_COUNT+drinks_jail_59_2_idx:first+6,q.x+i*8+4,q.y+20);
				sprite(side?SPR_COUNT+drinks_jail_59_3_idx:first+7,q.x+i*8+4,q.y+28);
			}
		}
		sprite(first+4,q.x+12,q.y+20);sprite(first+5,q.x+q.w-12,q.y+20);
		if(!j->type){
			sprite(first+8,centre-4,q.y+20);sprite(first+9,centre-4,q.y+28);
			sprite(first+10,q.x+28,q.y+36);
			for(int i=0;i<w-8;i++)sprite(first+11,q.x+36+i*8,q.y+36);
			sprite(first+10,q.x+q.w-28,q.y+36);
		}else{
			sprite(first+10,q.x+28,q.y+36);
			for(int i=0;i<left-6;i++)sprite(first+11,q.x+36+i*8,q.y+36);
			sprite(first+10,centre-12,q.y+36);
			sprite(first+10,centre+12,q.y+36);
			for(int i=0;i<right-6;i++)sprite(first+11,centre+20+i*8,q.y+36);
			sprite(first+10,q.x+q.w-28,q.y+36);
			if(j->type==2 && !j->opened)sprite(SPR_keyblock,centre,q.y+24);
		}
	}
}

static void draw_prison(const Game *g, bool lower, bool caps)
{
	draw_prison_at(g,lower,caps,g->cx,g->cy);
}

static void draw_floor_actors(const Game *g, bool lower)
{
	depth_set(stereo_plane(lower,18));
	draw_prison(g,lower,false);
	static const int octorok[4] = { SPR_octorok_up_0, SPR_octorok_down_0, SPR_octorok_left_0, SPR_octorok_right_0 };
	static const int rope[4] = { SPR_rope_up_0, SPR_rope_down_0, SPR_rope_left_0, SPR_rope_right_0 };
	for (int i = 0; i < MAX_ENEMIES; i++) {
		const Enemy *e = &g->enemies[i];
		if (!e->alive || e->lower != lower || (e->state == ES_SLEEP && e->type != EN_ARMOS && e->type != EN_EYEGORE)) continue;
		if (e->type == EN_WIZZROBE && (e->state == ES_WAKE || e->state == ES_HIDE) && (e->age & 1)) continue;
		depth_set(stereo_plane(lower,18+e->z));
		/* A Zol is drawn mirrored by the way it last looked; its feet stay on the floor while z lifts the sprite. */
		const int flap = (e->age / 8) & 1;
		const bool dying = e->state == ES_KNOCK && e->energy <= 0.05f && e->ktime < 0;
		if (dying && (e->ktime & 2)) continue;
		if (e->type == EN_CHICKEN) {
			if (g->carry_chicken == i + 1) continue;
			const float flip = e->dir == DIR_LEFT ? -1 : 1, y = e->y - e->z;
			const int frame = e->state == ES_STOP ? 0 : flap;
			sheet_xf(g_drinks, 185 + frame, 8, 13, e->x, y, flip, 1, 0);
			if (e->state == ES_RUN || e->state == ES_CHICKEN_THROW)
				sheet_xf(g_drinks, 187 + flap, 8, 3, e->x, y - 12, flip, 1, 0);
			continue;
		}
		if (e->type == EN_GURU_BAR || e->type == EN_GURU) {
			const int guru = SPR_COUNT + SODA_FLAVORS + 3 + FOOD_COUNT + 17;
			sprite(guru + (e->type == EN_GURU_BAR ? 12 : e->color * 4 + ((e->age / 4) & 3)), e->x, e->y);
			continue;
		}
		int id;
		switch (e->type) {
		case EN_PIKIT: id = e->state == ES_SHOOT ? SPR_pikit_shoot_0 + (e->reach > 0 ? 1 : 0) : SPR_pikit_0 + (e->state == ES_JUMP ? 1 : 0); break;
		case EN_CANNON: id = SPR_hazard_cannon; break;
		case EN_MEDUSA: id = SPR_hazard_medusa; break;
		case EN_BEAMOS: id = SPR_beamos_0 + (g->level == 12 ? 26 : g->level == 9 ? 13 : 0); break;
		case EN_SPIKEBLOCK: id = SPR_hazard_movingspikeblock; break;
		case EN_ROLLING_SPIKE: id = (e->dir == 3 ? SPR_rolling_H_0 : SPR_rolling_V_0) + flap; break;
		case EN_KYAMERON_EMITTER: id = e->state == ES_JUMP ? SPR_kyameron_jump_0 + ((25 - e->alarm[0]) * 10 / 25) : SPR_kyameron_emitter_0; break;
		case EN_KYAMERON_MOVING: id = SPR_kyameron_move_0 + flap; break;
		case EN_ADVANCED: id = SPR_advanced_0_up_0 + e->color * 8 + e->dir * 2 + ((e->state == ES_WALK || e->state == ES_RUN) ? flap : 0); break;
		case EN_MACE: id = SPR_mace_body_3_up_0 + (e->color - 3) * 8 + e->dir * 2 + (e->state == ES_WALK ? flap : 0); break;
		case EN_BUBBLE: id = SPR_bubble_0; break;
		case EN_SKELETON:
			if (e->state == ES_JUMP) id = SPR_skeleton_0_jump_0 + (e->variant ? 21 : 0) + (e->dir < 2 ? e->dir : 2);
			else if (e->state == ES_WALK) id = SPR_skeleton_0_walk_updown_0 + (e->variant ? 21 : 0) + (e->dir < 2 ? 0 : e->dir == 2 ? 2 : 4) + flap;
			else id = SPR_skeleton_0_stand_0 + (e->variant ? 21 : 0) + e->dir;
			break;
		case EN_HINOX: id = e->state == ES_SHOOT ? SPR_hinox_throw_up + e->dir : SPR_hinox_up_0 + e->dir * 2 + ((e->state == ES_WALK || e->state == ES_RUN) ? flap : 0); break;
		case EN_HOVER: id = e->state == ES_WALK ? SPR_hover_walk_0 + flap : SPR_hover_idle_0 + flap; break;
		case EN_KEESE: id = SPR_keese_0 + (e->state == ES_WALK ? flap : 0); break;
		case EN_ZOL: id = SPR_zol_0 + (e->state == ES_KNOCK ? 1 : e->frame & 1); break;
		case EN_ROPE: id = rope[e->dir]; break;
		case EN_RAT: id = e->state == ES_WALK ? SPR_rat_walk_up_0 + e->dir * 2 + flap : SPR_rat_stand_up_0 + e->dir; break;
		case EN_EYEGORE:
			if (e->state == ES_WALK || e->state == ES_KNOCK) id = SPR_eyegore_up_0 + e->dir * 2 + flap;
			else if (e->state == ES_WAKE) id = SPR_eyegore_stand_0 + (e->alarm[3] > 8 ? 0 : e->alarm[3] > 4 ? 1 : 2);
			else if (e->state == ES_HIDE) id = SPR_eyegore_stand_0 + (e->alarm[3] > 8 ? 2 : e->alarm[3] > 4 ? 1 : 0);
			else id = SPR_eyegore_stand_0;
			break;
		case EN_GELDMAN: id = e->state == ES_WAKE ? SPR_geldman_wake : e->state == ES_JUMP ? SPR_geldman_jump : e->state == ES_HIDE ? SPR_geldman_sleep_0 + ((16 - e->alarm[0]) / 4 > 3 ? 3 : (16 - e->alarm[0]) / 4) : SPR_geldman_walk_0 + flap; break;
		case EN_GORIYA: id = e->state == ES_STOP ? SPR_goriya_0_stand_0 + (e->variant ? 4 : 0) + e->dir : SPR_goriya_0_up_0 + (e->variant ? 8 : 0) + e->dir * 2 + flap; break;
		case EN_ZAZAK: id = SPR_zazak_up_0 + e->dir * 2 + ((e->state == ES_WALK) ? flap : 0); break;
		case EN_ZIRRO: id = e->state == ES_SHOOT && e->dir > 0 ? SPR_zirro_attack_down + (e->dir - 1) : SPR_zirro_up_0 + e->dir * 2 + flap; break;
		case EN_ARMOS: id = SPR_enemy_armos_0 + (e->state == ES_WALK || e->state == ES_KNOCK ? 1 : 0); break;
		case EN_LEEVER: {
			int phase = e->state == ES_WAKE ? 0 : e->state == ES_HIDE ? 13 : 26;
			int frame = phase == 26 ? flap : 13 - (e->alarm[2] + 1) / 2;
			if (frame < 0) frame = 0;
			if (frame > (phase == 26 ? 1 : 12)) frame = phase == 26 ? 1 : 12;
			id = SPR_leever_0_wake_0 + (e->variant ? 28 : 0) + phase + frame; break;
		}
		case EN_WIZZROBE: id = SPR_wizzrobe_0_up_0 + (e->variant ? 8 : 0) + 2 * e->dir + (e->frame != 0); break;
		case EN_KODONGO: id = e->state == ES_SHOOT ? SPR_kodongo_shoot_0_up + (e->variant ? 4 : 0) + e->dir : SPR_kodongo_0_up_0 + (e->variant ? 8 : 0) + 2 * e->dir + (e->state == ES_WALK ? flap : 0); break;
		case EN_HELMASAUR: id = SPR_helmasaur_up_0 + 2 * e->dir + flap; break;
		case EN_SNAP: id = SPR_snap_0_up_0 + (e->variant ? 4 : 0) + ((e->dir == 0 || e->dir == 2) ? 0 : 2) + (e->state == ES_STOP ? flap : 0); break;
		case EN_POE:
			if (e->variant) {
				float a = fmodf(360.0f - atan2f(e->vy, e->vx) * 180.0f / 3.14159265f, 360.0f);
				if (a < 0) a += 360.0f;
				id = SPR_floating_head_0 + (int)(a / 30.0f);
			} else id = SPR_poe_0 + (g->level == 4 ? 1 : 0);
			break;
		case EN_MINIMOLDORM: id = SPR_mini_moldorm_head; break;
		case EN_BLOB: id = e->state == ES_SHOCK ? SPR_blob_shock_0 + (e->age / 8 & 3) : SPR_blob_0 + (e->age / 8 & 3); break;
		case EN_BARI: id = SPR_bari_0_walking_0 + (e->variant ? 4 : 0) + ((e->electric || e->state == ES_SHOCK) ? 2 : 0) + flap; break;
		case EN_GIBDO: id = SPR_gibdo_0_up_0 + (g->level >= 7 ? 8 : 0) + e->dir * 2 + ((e->vx != 0 || e->vy != 0) ? flap : 0); break;
		case EN_BUZZ: id = SPR_buzz_up_0 + e->dir * 4 + (e->age / 8 & 3); break;
		case EN_ROPA: id = SPR_ropa_0_0 + (g->level >= 11 ? 4 : 0) + (e->age / 8 & 3); break;
		case EN_TEKTITE: id = e->state == ES_JUMP ? SPR_tektite_jump : SPR_tektite_stand_0 + flap; break;
		case EN_HARDHAT: id = SPR_hardhat_0 + flap; break;
		case EN_HOARDER: id = SPR_hoarder_0 + ((e->age / 8) & 3); break;
		case EN_POPO: id = SPR_popo_0 + ((e->count / 16) & 3); break;
		case EN_CRAB: id = SPR_crab_0 + (e->age / (fabsf(e->vx) > 0 ? 8 : 16) & 1); break;
		case EN_SOLDIER: id = SPR_soldier_0_up_0 + ((g->level < 1 ? 1 : g->level > 3 ? 3 : g->level) - 1) * 8 + e->dir * 2 + ((e->state == ES_WALK || e->state == ES_RUN) ? flap : 0); break;
		default: id = octorok[e->dir] + (e->state == ES_WALK ? flap : e->state == ES_SHOOT && e->mouth > 0 ? 1 : 0); break;
		}
		if ((e->type == EN_KEESE && e->z > 0) || e->type == EN_POPO || e->type == EN_GIBDO || e->type == EN_ROPA || e->type == EN_TEKTITE || (e->type == EN_BUZZ && e->z > 0) || e->type == EN_SNAP || e->type == EN_POE || e->type == EN_BARI || e->type == EN_ARMOS || e->type == EN_EYEGORE || e->type == EN_GORIYA || e->type == EN_ZAZAK || e->type == EN_ZIRRO) rect(e->x - 4, e->y + 2, 8, 2, C2D_Color32(0, 0, 0, 110));
		const float shake = e->state == ES_STUN && e->stun < 60 ? (float)((e->stun & 2) ? 1 : -1) : 0;
		if (e->type == EN_MINIMOLDORM) {
			sprite(SPR_mini_moldorm_tail, e->tail_x, e->tail_y);
			sprite(SPR_mini_moldorm_body, e->body_x, e->body_y);
		}
		const bool mirror = (e->type == EN_HOVER && e->look < 0) || (e->type == EN_ZOL && e->look < 0) || (e->type == EN_SNAP && e->dir >= 2) || (e->type == EN_POE && !e->variant && e->vx < 0);
		const float draw_y = e->y - e->z - (e->type == EN_BLOB && e->state == ES_SHOCK ? 1.5f : 0) + (e->type == EN_LEEVER && (e->state == ES_WAKE || e->state == ES_HIDE) ? 1 : 0);
		const float draw_x = e->x + shake + (e->type == EN_ZIRRO && e->dir == 2 ? 1 : e->type == EN_ZIRRO && e->dir == 3 ? -1 : 0);
		const float adjusted_y = draw_y + (e->type == EN_GELDMAN && e->state == ES_WAKE ? 3.5f : e->type == EN_GELDMAN && e->state == ES_HIDE ? 1 : 0);
		if (e->type == EN_ROLLING_SPIKE) {
			float w = (float)(e->dynamic_mask.r - e->dynamic_mask.l + 1), h = (float)(e->dynamic_mask.b - e->dynamic_mask.t + 1);
			sprite_xf(id, 0, 0, e->x + e->dynamic_mask.l, e->y + e->dynamic_mask.t, w / (e->dir == 3 ? 12 : 24), h / (e->dir == 3 ? 24 : 12), 0);
		} else if (!sprite_mid(id, draw_x, adjusted_y, mirror ? -1.0f : 1.0f))
			rect(e->x - 6, e->y - 6 - e->z, 12, 12, C2D_Color32(200, 40, 40, 255));
		if (e->type == EN_PIKIT && e->state == ES_SHOOT && e->reach > 0) {
			const float a = e->angle * 3.14159265f / 180.0f;
			for (int j = 1; j <= 4; j++) sprite(SPR_pikit_tongue_centre, e->x + cosf(a) * e->reach * j / 4, e->y - 5 + sinf(a) * e->reach * j / 4);
		}
		if (e->type == EN_BEAMOS) {
			const float a = e->angle * 3.14159265f / 180.0f;
			const int color = g->level == 12 ? 2 : g->level == 9 ? 1 : 0;
			const int frame = ((int)((e->angle + 15) / 30)) % 12;
			sprite(SPR_beamos_eye_0_0 + color * 13 + frame, e->x + cosf(a) * 10, e->y - 3 + sinf(a) * 5);
			if (e->state == ES_SHOOT) {
				const float target = e->target_angle * 3.14159265f / 180.0f;
				for (float d = fmaxf(3, e->reach - 75); d < e->reach; d += 3) sprite(SPR_beamos_laser, e->x + cosf(target) * d, e->y - 3 + sinf(target) * d);
			}
		}
		if (e->type == EN_ADVANCED || e->type == EN_MACE) {
			const int headbase = e->color == 1 ? SPR_advanced_head_1_0_up : e->color == 4 ? SPR_advanced_head_4_2_up : e->color == 3 ? (e->head == 3 ? SPR_advanced_head_3_3_up : SPR_advanced_head_3_1_up) : e->color == 0 ? (e->head == 6 ? SPR_advanced_head_0_6_up : SPR_advanced_head_0_0_up) : (e->head == 4 ? SPR_advanced_head_2_4_up : e->head == 5 ? SPR_advanced_head_2_5_up : SPR_advanced_head_2_7_up);
			sprite(headbase + e->look, e->x + shake, e->y - 8 - e->z);
			if (e->type == EN_ADVANCED) {
				const float length = e->weapon == 0 ? 14 : 19;
				sprite(SPR_advanced_weapon_sword_up + e->weapon * 4 + e->look, e->x + (e->look == 2 ? -length : e->look == 3 ? length : 0), e->y + (e->look == 0 ? -length : e->look == 1 ? length : 0) - e->z);
			} else if (e->reach > 0) {
				const float a = e->angle * 3.14159265f / 180.0f;
				for (int j = 1; j < 5; j++) sprite(SPR_weapon_mace_chain, e->x + cosf(a) * e->reach * j / 5, e->y + sinf(a) * e->reach * j / 5);
				sprite(SPR_weapon_mace, e->x + cosf(a) * e->reach, e->y + sinf(a) * e->reach);
			}
		}
		if (e->type == EN_BUBBLE) {
			const float a = e->age * 4 * 3.14159265f / 180.0f;
			for (int j = 0; j < 4; j++) sprite(SPR_bubble_1, e->x + 5 * cosf(a + j * 3.14159265f / 2), e->y + 5 * sinf(a + j * 3.14159265f / 2));
		}
		if (e->type == EN_SKELETON) sprite(SPR_skeleton_0_head_0 + (e->variant ? 21 : 0) + e->dir, e->x, e->y - e->z - 5);
		if (e->type == EN_GORIYA && e->variant && e->electric && e->dir != 0) {
			const int mouth = e->dir == 2 ? 0 : e->dir == 3 ? 1 : 2;
			const float dx = e->dir == 2 ? -6 : e->dir == 3 ? 6 : 0;
			sprite(SPR_goriya_mouth_1_0 + mouth, e->x + dx, e->y + (e->dir == 1 ? 1.5f : 2.5f));
		}
		if (e->type == EN_ZAZAK) {
			const int head = e->state == ES_SHOOT && e->dir > 0 ? SPR_zazak_shoot_head_down + e->dir - 1 : SPR_zazak_head_up + e->look;
			const float dx = e->look == 3 ? -1 : 0;
			sprite(head, e->x + shake + dx, e->y - 9 - e->z);
		}
		if (e->type == EN_MINIMOLDORM) {
			const float a = e->angle * 3.14159265f / 180.0f;
			for (int side = -1; side <= 1; side += 2)
				sprite(SPR_mini_moldorm_eye, e->x + 5 * cosf(a + side * 3.14159265f / 6), e->y + 5 * sinf(a + side * 3.14159265f / 6));
		}
		if (e->state == ES_FROZEN) rect(e->x - 7, e->y - e->z - 7, 14, 14, C2D_Color32(120, 200, 255, 75));
		if (e->type == EN_SOLDIER) {
			const int color = (g->level < 1 ? 1 : g->level > 3 ? 3 : g->level) - 1;
			static const float hx[4] = {0, 0, 1, -2};
			sprite(SPR_soldier_head_0_up + color * 4 + e->look, e->x + shake + hx[e->look], e->y - 8 - e->z);
		}
		if (game_enemy_in_water(g, e)) {
			int water = g->level == 10 ? 1 : g->level == 12 ? 2 : 0;
			sprite_xf(SPR_enemy_water_0_0 + water * 3 + (g_tick / 8) % 3, 8, 4, e->x, e->y - 3, 1.25f, 1, 0);
		}
	}
	depth_set(stereo_plane(lower,18));
	if (g->kinstone_timer > 0 && g->kinstone_lower == lower) {
		const float x = g->kinstone_x * TILE + 8, y = g->kinstone_y * TILE + 8;
		sprite(SPR_kinstone_fragment_0 + g->kinstone_color, x - g->kinstone_timer * 0.45f, y - 4);
	}
	if (lower == game_floor_at(g, ROOM_W / 2, ROOM_H / 2)) draw_boss(g);
	if (!g->outside && g->level > 0 && !g->tent) {
		const int cell = g->cy * DUN_GRID + g->cx;
		for (int i = 0; i < MAX_GROUND_REWARDS; i++) {
			const GroundReward *d = &g->ground_rewards[i];
			if (d->item.amount && d->cell == cell && d->lower == lower)
				sprite(shop_icon(g, (ShopItem){.what = game_reward_kind(d->item), .item = d->item}), d->x, d->y);
		}
	}
	for (int i = 0; i < MAX_PICKUPS; i++) {
		const Pickup *k = &g->pickups[i];
		if (!k->alive || k->lower != lower || (k->kind != PICK_CONTAINER && k->kind != PICK_INVENTORY && k->life < 120 && (k->life & 8))) continue;
		if (k->kind == PICK_INVENTORY || k->kind == PICK_REWARD) { sprite(inventory_icon(k->amount >> 16, (k->amount >> 8) & 255), k->x, k->y); continue; }
		if (k->kind == PICK_OBJECTIVE_KEY) { sprite(SPR_key_item, k->x, k->y); continue; }
		if (k->kind == PICK_KINSTONE) { sprite(inventory_icon(23, k->amount), k->x, k->y); continue; }
		static const int ids[] = { SPR_rupee_icon, SPR_heart_4, SPR_key_item, SPR_bombs_item, SPR_heart_piece, SPR_item_arrows, SPR_item_magic, SPR_item_food_0, SPR_item_stopwatch, SPR_collect_gem_0, SPR_fairy_0 };
		static const u32 cols[] = { 0xFF5ADC3C, 0xFF3C28DC, 0xFF3CD2F0, 0xFF808080, 0xFF3C28DC, 0xFFC8A060, 0xFF50C850, 0xFF50A0E0, 0xFFB0D0FF, 0xFFFFD080, 0xFFFFD0FF };
		const int id = k->kind == PICK_RUPEE ? SPR_rupee_0 + combat_rupee_colour(k->amount) :
		               k->kind == PICK_GEM ? SPR_collect_gem_0 + (k->amount >= 0 && k->amount < GEM_TYPES ? k->amount : 0) :
		               k->kind == PICK_FOOD ? inventory_icon(13, k->amount) : ids[k->kind];
		if (!sprite(id, k->x, k->y)) rect(k->x - 4, k->y - 4, 8, 8, cols[k->kind]);
	}
	for (int i = 0; i < MAX_BOMBS; i++) {
		const Bomb *b = &g->bombs[i];
		if (!b->alive || b->lower != lower || g->carry_bomb == i + 1) continue;
		depth_set(stereo_plane(lower,12+b->z));
		if (b->fuse > 0) {
			if (!sprite(SPR_bomb_0 + ((b->fuse / 6) & 1), b->x, b->y - b->z)) rect(b->x - 5, b->y - b->z - 5, 10, 10, C2D_Color32(60, 60, 80, 255));
		} else if (!sprite(SPR_explosion_0 + (20 - b->blast) * 4 / 20, b->x, b->y)) {
			rect(b->x - 20, b->y - 20, 40, 40, C2D_Color32(255, 200, 80, 200));
		}
	}
	depth_set(stereo_plane(lower,18));
	if (g->boomerang.alive && g->boomerang.lower == lower && !sprite(SPR_boomerang_0 + ((g->boomerang.travelled / 3) & 3), g->boomerang.x, g->boomerang.y))
		rect(g->boomerang.x - 4, g->boomerang.y - 4, 8, 8, C2D_Color32(200, 160, 80, 255));
	static const float dir_angle[4] = { 0, 3.14159265f, -1.57079633f, 1.57079633f };
	for (int i = 0; i < MAX_ARROWS; i++) {
		const Arrow *a = &g->arrows[i];
		if (!a->alive || a->lower != lower) continue;
		if (a->fire && a->rod_index != 2) {
			static const u32 colors[6] = { 0xff909090u, 0xffffb060u, 0xff2080ffu, 0xff3060ffu, 0xff6060ffu, 0xff40d0e0u };
			rect(a->x - 4, a->y - 4, 8, 8, colors[a->rod_index]);
		} else if (a->fire) {
			if (!sprite(SPR_fire_0 + ((a->life / 3) & 3), a->x, a->y)) rect(a->x - 5, a->y - 5, 10, 10, C2D_Color32(255, 120, 30, 255));
		} else if (!sprite_rot(SPR_arrow, a->x, a->y, atan2f(a->vx, -a->vy))) {
			rect(a->x - 2, a->y - 2, 4, 4, C2D_Color32(220, 220, 220, 255));
		}
	}
	if (g->beam.alive && g->beam.lower == lower) { /* oSwordBeam_Effect: four blades circling the beam, a colour every eight ticks */
		float bx[4], by[4];
		game_beam_parts(&g->beam, bx, by);
		const int base = game_beam_colour(&g->beam) ? SPR_beam_b_0 : SPR_beam_a_0;
		for (int i = 0; i < 4; i++)
			if (!sprite(base + i, bx[i], by[i])) rect(bx[i] - 3, by[i] - 3, 6, 6, C2D_Color32(120, 200, 255, 255));
	}
	for (int i = 0; i < BEAM_HITS; i++)
		if (g->beam_hit[i].alive && g->beam_hit[i].lower == lower) sprite(SPR_beam_hit_0 + game_beam_hit_frame(&g->beam_hit[i]), g->beam_hit[i].x, g->beam_hit[i].y);
	if (g->hook.mode != HOOK_IDLE && g->hook.lower == lower) {
		float hx = g->hook.x - g->p.x, hy = g->hook.y - g->p.y, len = sqrtf(hx * hx + hy * hy);
		for (float d = 8; d < len - 4; d += 8) sprite(SPR_hook_chain, g->p.x + hx * d / len, g->p.y + hy * d / len);
		if (!sprite_rot(SPR_hook_spear, g->hook.x, g->hook.y, dir_angle[g->hook.dir])) rect(g->hook.x - 3, g->hook.y - 3, 6, 6, C2D_Color32(200, 200, 200, 255));
	}
	for (int i = 0; i < MAX_SHOTS; i++) {
		const Shot *sh = &g->shots[i];
		if (!sh->alive || sh->lower != lower) continue;
		depth_set(stereo_plane(lower,18+sh->z));
		if (sh->style == 7) continue;
		if (sh->style == 4 || sh->style == 6) {
			sprite(sh->style == 6 ? SPR_bomb_1 - (sh->life <= 60 && (sh->life / 5) % 2) : SPR_zirro_bomb, sh->x, sh->y - sh->z);
		} else if (sh->style == 5) {
			int frame = (20 - sh->life) / 4;
			if (frame < 0) frame = 0;
			if (frame > 4) frame = 4;
			sprite(SPR_zirro_explode_0 + frame, sh->x, sh->y);
		} else if (sh->style == SHOT_RED_BOMB_BLAST) {
			sprite(SPR_explosion_0 + (20 - sh->life) / 5, sh->x, sh->y);
		} else if (sh->style == 1) { /* Lanmola's rock */
			rect(sh->x - 3, sh->y - 3, 6, 6, C2D_Color32(120, 100, 80, 255));
			rect(sh->x - 2, sh->y - 2, 3, 3, C2D_Color32(170, 150, 120, 255));
		} else if (sh->style == 3) { /* Aghanim's blue ball */
			disc(sh->x, sh->y, 5, C2D_Color32(60, 110, 255, 255));
			disc(sh->x, sh->y, 2.5f, C2D_Color32(200, 225, 255, 255));
		} else if (sh->style == 0 && sh->kind == PROJ_REDBALL) {
			sprite(SPR_enemy_redball, sh->x, sh->y);
		} else if (sh->style == 0 && sh->kind == PROJ_BONE) {
			sprite(SPR_bone_0_0 + ((g_tick / 6) & 3), sh->x, sh->y - 8);
		} else if (sh->style == 0 && sh->kind == PROJ_FIREBALL) {
			sprite(SPR_enemy_fireball_0 + ((g_tick / 6) & 3), sh->x, sh->y);
		} else if (sh->style == 0 && sh->kind == PROJ_FIREBALL2) {
			sprite_rot(SPR_fireball2_0 + ((g_tick / 6) & 1), sh->x, sh->y, atan2f(sh->vy, sh->vx));
		} else if (sh->style == 0 && sh->kind == PROJ_BEAM) {
			int dir = fabsf(sh->vx) > fabsf(sh->vy) ? (sh->vx < 0 ? 2 : 3) : (sh->vy < 0 ? 0 : 1);
			sprite(SPR_beam_enemy_up_0 + dir * 2 + ((g_tick / 6) & 1), sh->x, sh->y);
		} else if (!sprite(SPR_aghanim_ball, sh->x, sh->y)) {
			rect(sh->x - 5, sh->y - 5, 10, 10, C2D_Color32(255, 150, 60, 255));
		}
	}

	for (int i = 0; i < MAX_ORB_WAVES; i++) {
		const OrbWave *w = &g->orb_waves[i]; if (!w->alive || w->lower != lower) continue;
		for (int phase = 0; phase < 7; phase++) {
			int age = w->age - 1 - phase * 5;
			if (age < 0 || age >= 42) continue; /* 14 frames at 20 fps */
			int id = (w->kind == 1 ? SPR_fire_tower_0 : SPR_ice_tower_0) + age / 3;
			for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) {
				if (!(ORB_PATTERN[phase][y] & (1u << x))) continue;
				float px = w->x + (x - 4) * 16, py = w->y + (y - 4) * 16;
				sprite_xf(id, 8, 48, px, py, 1, 1, 0);
			}
		}
	}

	if (g->thrown.alive && g->thrown.lower == lower) {
		const Thrown *t = &g->thrown;
		if (t->orb) sprite(SPR_extra_orb_0 + t->orb - 1, t->x, t->y - t->z);
		else sprite_xf(SPR_pot, 8, 12, t->x, t->y - t->z, 1, 1, 0);
	}
	for (int i = 0; i < MAX_ROOM_EFFECTS; i++) {
		const RoomEffect *f = &g->effects[i];
		if (!f->life || f->lower != lower) continue;
		const int base = SPR_COUNT + SODA_FLAVORS + 3 + FOOD_COUNT;
		if (f->kind == FX_KYAMERON_SPARK) sprite(base + f->age / 4, f->x, f->y);
		else if (f->kind == FX_KYAMERON_BURST) sprite(base + 4 + f->age / 4, f->x, f->y);
		else if (f->kind == FX_MEDALLION_FIRE) sprite_xf(SPR_fire_tower_0 + f->age / 3, 8, 48, f->x, f->y, 1, 1, 0);
		else if (f->kind == FX_MEDALLION_BLAST) sprite(base + 9 + f->age / 3, f->x, f->y);
		else if (f->kind == FX_GURU_POOF) sprite(SPR_COUNT + 112 + f->age / 4, f->x, f->y);
	}
	if (g->powder_tick && g->powder_lower == lower) {
		static const float ox[] = { 9, 10, 15, 6 }, oy[] = { 8, 8, 11, 11 };
		const int d = g->powder_dir, frame = (g->powder_tick - 1) / 4;
		sheet_xf(g_drinks, 137 + 12 * d + frame, ox[d], oy[d], g->powder_x, g->powder_y, 1, 1, 0);
	}
}

static void draw_world(const Game *g)
{
	depth_set(stereo_plane(false,0));
	rect(0, 0, ROOM_W, ROOM_H, C2D_Color32(0, 0, 0, 255));
	const Transition *tr = &g->trans;
	static const int DSX[4] = { 0, 1, 0, -1 }, DSY[4] = { -1, 0, 1, 0 };
	if (tr->active) {
		/* The camera travels `shift` towards the side Link left by: the old cell slides away and the new one slides in behind it. */
		const float shift = tr->dist * (float)tr->t / (float)tr->dur;
		g_shx = -DSX[tr->side] * shift; g_shy = -DSY[tr->side] * shift;
		if (g->outside) {
			outside_ground(g, tr->from);
			outside_over(tr->from);
		} else {
			int bounds[4];draw_grid_bounds(TILE,COLS,ROWS,64,bounds);
			for (int y = bounds[1]; y < bounds[3]; y++)
				for (int x = bounds[0]; x < bounds[2]; x++) draw_cell(tr->old, tr->old_edges, relief_ground(&tr->old_relief, tr->old[y][x], x, y), x, y, g->level, tr->old[y][x] == 6 ? game_torch_state(g, true, x, y) : 0, false, tr->old_relief.lower[y][x], tr->old_relief.rails[y][x], tr->old_relief.split_floor ? tr->old_relief.exact_outline || tr->old_relief.exact_lower : tr->old_lower ? tr->old_relief.exact_lower : tr->old_relief.exact_outline);
			draw_source_outline(g->level, &tr->old_relief, tr->old_edges, tr->old_lower);
			draw_altar(g->level, &tr->old_relief, tr->old, tr->old_lower);
			draw_interior_stairs(&tr->old_relief, g->level); draw_treasure_switch(&tr->old_relief, g->level);
			draw_room_edges(g->level, tr->old_edges, tr->old_secret, &tr->old_relief);
			draw_final_gate(g, true);
			draw_waterfalls(tr->old, false); draw_waterfalls(tr->old, true);
			uint8_t wl[4];
			game_wall_lights(g, true, wl);
			wall_fixtures(wl);
			const int cx=g->cx-DSX[tr->side],cy=g->cy-DSY[tr->side];
			draw_prison_at(g,true,false,cx,cy);draw_prison_at(g,true,true,cx,cy);
			draw_prison_at(g,false,false,cx,cy);draw_prison_at(g,false,true,cx,cy);
		}
		g_shx = DSX[tr->side] * (tr->dist - shift); g_shy = DSY[tr->side] * (tr->dist - shift);
	}
	if (!tr->active && g->shake_ticks) {
		const unsigned jitter = g_tick * 2654435761u;
		g_shx = g->shake_amount * ((int)((jitter >> 16) & 255) - 127) / 128;
		g_shy = g->shake_amount * ((int)((jitter >> 24) & 255) - 127) / 128;
	}
	if (g->outside) {
		outside_ground(g, g->room);
	} else {
		int bounds[4];draw_grid_bounds(TILE,COLS,ROWS,64,bounds);
		for (int y = bounds[1]; y < bounds[3]; y++)
			for (int x = bounds[0]; x < bounds[2]; x++) draw_cell(g->tiles, g->edges, relief_ground(&g->relief, g->tiles[y][x], x, y), x, y, g->level, g->tiles[y][x] == 6 ? g->torch[y][x] : 0, (g->looted[g->cy * DUN_GRID + g->cx] & 2) != 0, g->relief.lower[y][x], g->relief.rails[y][x], g->relief.split_floor ? g->relief.exact_outline || g->relief.exact_lower : g->p.lower_floor ? g->relief.exact_lower : g->relief.exact_outline);
		draw_source_outline(g->level, &g->relief, g->edges, g->p.lower_floor);
		draw_altar(g->level, &g->relief, g->tiles, g->p.lower_floor);
		draw_interior_stairs(&g->relief, g->level); draw_treasure_switch(&g->relief, g->level);
		draw_room_edges(g->level, g->edges, g->secret_edge, &g->relief);
		draw_final_gate(g, false);
		wall_fixtures(g->wlight);
		draw_waterfalls(g->tiles, false);
	}

	if (!g->outside && !g->tent && g->level == 6) {
		int room = g->dun.map[g->cy][g->cx];
		if (room >= 0) {
			const DunRoom *r = &g->dun.rooms[room];
			int template_index = -1;
			for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++)
				if (r->gx == VILLAGE_DOORS[i].dest_x && r->gy == VILLAGE_DOORS[i].dest_y) { template_index = VILLAGE_DOORS[i].template_index; break; }
			for (unsigned i = 0; i < VILLAGE_FURNITURE_COUNT; i++) {
				const VillageFurniture *f = &VILLAGE_FURNITURE[i];
				if (f->template_index != template_index) continue;
				sprite_xf(SPR_village_object_158_0 + f->sprite, 0, 0, f->x - (g->cx - r->gx) * 256, f->y - (g->cy - r->gy) * 256 - DUN_Y_SHIFT, 1, 1, 0);
			}
		}
		if (room >= 0) {
			const DunRoom *r = &g->dun.rooms[room];
			for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
				const VillageDoor *d = &VILLAGE_DOORS[i];
				if (r->gx != d->dest_x || r->gy != d->dest_y) continue;
				if (d->template_index == VILLAGE_SODA_MODEL && g->cy == r->gy)
					sprite(SPR_COUNT + SODA_FLAVORS + 1, VILLAGE_SODA_X + 11, VILLAGE_SODA_Y + 20);
				for (unsigned j = 0; j < VILLAGE_MACHINE_COUNT; j++) {
					const VillageMachine *m = &VILLAGE_MACHINES[j];
					if (m->template_index != d->template_index) continue;
					float x = m->x - (g->cx - r->gx) * 256, y = m->y - (g->cy - r->gy) * 256;
					sprite(m->kind == VAM_CLAW ? SPR_claw_body : m->kind == VAM_POKER ? SPR_poker_cabinet : SPR_village_cabinet, x, y - (m->kind == VAM_CLAW ? 21.5f : m->kind == VAM_POKER ? 23.5f : 20));
				}
				break;
			}
		}
		if (room >= 0) {
			const DunRoom *r = &g->dun.rooms[room]; int model = room < 6 ? room : -1;
			for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) if (r->gx == VILLAGE_DOORS[i].dest_x && r->gy == VILLAGE_DOORS[i].dest_y) { model = VILLAGE_DOORS[i].template_index; break; }
			for (unsigned i = 0; i < VILLAGE_NPC_COUNT; i++) {
				const VillageNpc *n = &VILLAGE_NPCS[i]; if (n->model != model) continue;
				float x, y; int dir; bool walking; int walker = game_village_npc_pose(g, (int)i, &x, &y, &dir, &walking);
				if (n->model == 9 && n->x == 192 && n->y == 338) {
					x -= (g->cx - r->gx) * 256; y -= (g->cy - r->gy) * 256 + DUN_Y_SHIFT;
					const bool delivered = (g->p.quest.completed & VQ_LETTER_DELIVERED) != 0;
					sprite(SPR_COUNT + 121 + (delivered ? 3 : 0), x + 8, y + 9);
					if (delivered) sprite(SPR_COUNT + 120, x + 8, y + 26);
					continue;
				}
				int id = walker < 0 ? SPR_village_npc_0 + n->sprite : SPR_village_walk_0_0_0 + walker * 8 + dir * 2 + (walking ? ((int)(g_tick / 8) & 1) : 0);
				sprite_xf(id, 0, 0, x - (g->cx - r->gx) * 256, y - (g->cy - r->gy) * 256 - DUN_Y_SHIFT, 1, 1, 0);
			}
		}
		for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
			const VillageDoor *d = &VILLAGE_DOORS[i]; const DunRoom *r = &g->dun.rooms[d->area];
			if (room == d->area && g->cx == r->gx + d->x / 256 && g->cy == r->gy + d->y / 256)
				sprite(SPR_village_door, fmaxf(24, fminf(232, (float)(d->x % 256))), fmaxf(24, fminf(175, (float)(d->y % 256 - DUN_Y_SHIFT))));
		}
	}
	depth_set(stereo_plane(game_floor_at(g,ROOM_W/2,ROOM_H/2),18));
	draw_special(g);


	const Player *p = &g->p;
	const float lx = p->x, ly = p->y + LINK_ORIGIN_Y;
	const bool link_behind_upper = p->lower_floor && !g->stair_dir;
	g_carry_bomb = g->boss.carry != 0 || g->carry_shot != 0 || g->carry_bomb != 0 || (g->hinox_throw_anim && p->state == PS_THROW);
	g_carry_chicken = g->carry_chicken || (g->chicken_throw_anim && p->state == PS_THROW);
	g_throw_orb = p->state == PS_THROW && g->thrown.alive ? g->thrown.orb : 0;
	if (!g->outside) {
		draw_tile_chests(g, true, false);
		draw_merchants_and_chests(g, true);
		draw_floor_actors(g, true);
		depth_set(stereo_link_plane(g));
		if (!g_preview && link_behind_upper && !g->fall_timer && !draw_chest_holder(g, lx, ly)) draw_link(p, lx, ly, 1.0f);
		draw_prison(g,true,true);
		if (tr->active) {
			const float x = g_shx, y = g_shy;
			g_shx -= DSX[tr->side] * tr->dist; g_shy -= DSY[tr->side] * tr->dist;
			draw_tile_chests(g, true, true);
			draw_upper_cover(g->level,&tr->old_relief,tr->old_edges);
			if(tr->old_relief.split_floor)draw_interior_stairs(&tr->old_relief,g->level);
			draw_bridges(&tr->old_relief);
			draw_tile_chests(g, false, true);
			g_shx = x; g_shy = y;
		}
		draw_upper_cover(g->level,&g->relief,g->edges);
		if(g->relief.split_floor)draw_interior_stairs(&g->relief,g->level);
		draw_bridges(&g->relief);
	}
	if (!g->outside) draw_tile_chests(g, false, false);
	draw_merchants_and_chests(g, false);
	draw_floor_actors(g, false);
	const bool frog_first = g->outside && OUTSIDE_FROG.y <= ly;
	if (frog_first) frog_draw(g);
	depth_set(stereo_link_plane(g));
	if (!g_preview && !link_behind_upper && !g->fall_timer && !draw_chest_holder(g, lx, ly)) draw_link(p, lx, ly, 1.0f);
	draw_prison(g,false,true);
	if (!g->outside) draw_waterfalls(g->tiles, true);
	if (g->outside && !frog_first) frog_draw(g);
	g_carry_bomb = g_carry_chicken = false; g_throw_orb = 0;
	if (!g->outside) draw_door_frames(g);
	if (g->wm.on && g->wm.visible) { /* depth -10000: over everything in the room */
		static const int shadow_w[5] = { 8, 14, 16, 14, 8 };
		const Wallmaster *w = &g->wm;
		for (int i = 0; i < 5; i++) rect(w->x - shadow_w[i] / 2.0f, w->y - 3 + i, (float)shadow_w[i], 1, C2D_Color32(0, 0, 0, 89));
		fa(FA_wallmaster, wallmaster_frame(w), OX + w->x, OY + wallmaster_draw_y(w));
	}
	depth_set(stereo_plane(false,24));
	if (g->outside) {
		outside_cuts();
		outside_over(g->room);
	}
	depth_set(0);
	if (tr->active || g->shake_ticks) crop_playfield(); /* keep the display fixed while the world moves */
	if (g->outside) weather_draw(g);
	else if(!g_defer_lighting)dark_draw(g);
	depth_set(stereo_link_plane(g));
	if(!g_defer_lighting)draw_chest_reveal(g); /* the revealed object is unlit and drawn above the room */
	depth_set(0);
	if (g->boss.alive && !g_composing) {
		float w = 120.0f * game_boss_health(g);
		rect(68, 4, 120, 5, C2D_Color32(40, 0, 0, 220));
		rect(68, 4, w, 5, C2D_Color32(220, 40, 40, 255));
	}
	if (g->fade > 0) rect(0, 0, ROOM_W, ROOM_H, C2D_Color32(0, 0, 0, (u32)(255.0f * (g->fade > 1 ? 1 : g->fade))));
	if (g->stair_arrival) rect(0, 0, ROOM_W, ROOM_H, C2D_Color32(0, 0, 0, 255 * g->stair_arrival / 24));
}

#include "camera_render.inc"

/* sHUD_Font, the font of the original's HUD and message box: one 16 x 16 image per ASCII character from the space on. */
static int hud_text_width(const char *s)
{
	int w = 0;
	for (; *s; s++)
		if (*s >= 32 && *s <= 126) w += HUD_FONT_ADVANCE[*s - 32];
	return w;
}

/* The level's name, centred on the playfield while its alpha is above 0. */
static void draw_level_name(const Game *g)
{
	const char *name = game_level_name(g->level);
	if (!g->name_show || g->name_alpha <= 0 || !name[0]) return;
	float x = OX + ROOM_W / 2 - floorf(hud_text_width(name) / 2.0f);
	for (; *name; name++) {
		if (*name != ' ') fa_draw(FA_hud_font, *name - 32, x, OY + 100, 1, 1, 255, g->name_alpha > 1 ? 1 : g->name_alpha);
		x += HUD_FONT_ADVANCE[*name - 32];
	}
}

/* oDialogueBox: the bordered box and its text, cut off at the surface the original draws it to, a line of 16 pixels at a time. */
static void draw_dialogue(const Dialogue *d)
{
	if (!d->active) return;
	const float x = OX + DLG_X, y = OY + DLG_Y;
	nine_slice(FRONT_SPRITES[FA_dlg_box].first, 13, 15, 6, 6, 7, 7, x, y, DLG_W, DLG_H);
	for (int i = 0; i < d->count; i++) {
		const int top = d->y + i * DLG_LINE_H, r0 = top < 0 ? -top : 0, r1 = top + DLG_LINE_H > d->height ? d->height - top : DLG_LINE_H;
		if (r1 <= r0) continue;
		float cx = 0;
		for (const char *s = d->lines[i]; *s && cx < DLG_TEXT_W; s++) {
			if (*s < 32 || *s > 126) continue;
			if (*s != ' ') {
				const float w = DLG_TEXT_W - cx < 16 ? DLG_TEXT_W - cx : 16;
				sheet_part(g_front, FRONT_SPRITES[FA_hud_font].first + *s - 32, 0, (float)r0, w, (float)(r1 - r0), x + 7 + cx, y + 7 + top + r0, w, (float)(r1 - r0));
			}
			cx += HUD_FONT_ADVANCE[*s - 32];
		}
	}
}

#ifdef DOI_LINKSHEET
/* Emulator check of Link's sprites: DOI_LINKSHEET (0 to 3) draws two animations in all four directions at 2x through
   draw_link(), with his origin (red), the 16x16 wall box (cyan) and the 12x12 enemy hit box (yellow). */
static void outline(float x, float y, float w, float h, u32 c)
{
	rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c); rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c);
}

static void draw_link_sheet(unsigned page)
{
	static const int PAGES[4][2] = { { LA_STAND, LA_WALK }, { LA_SWORD, LA_PUSH }, { LA_CARRYING, LA_THROWING }, { LA_PICKUP, LA_HURT } };
	static const char *const NAMES[LA_COUNT] = { "stand", "walk", "sword", "push", "carry", "throw", "lift", "hurt" };
	static const char *const DIRS[4] = { "up", "down", "left", "right" };
	const float k = 2.0f;
	g_tick++;
	for (int row = 0; row < 2; row++)
		for (int dir = 0; dir < 4; dir++) {
			const int anim = PAGES[page & 3][row];
			Player p = { .dir = dir, .hp = START_HP, .maxhp = START_HP };
			const unsigned t = g_tick;
			switch (anim) {
			case LA_WALK: p.anim = t + 1; break;
			case LA_SWORD: p.swing = SWING_TICKS - (t / 6) % SWING_TICKS; break;
			case LA_PUSH: p.push = PUSH_DELAY + t; break;
			case LA_CARRYING: p.carry = true; p.anim = t + 1; break;
			case LA_THROWING: p.state = PS_THROW; p.st = THROW_TICKS - (t / 3) % THROW_TICKS; break;
			case LA_PICKUP: p.state = PS_LIFT; p.st = LIFT_TICKS - (t / 3) % LIFT_TICKS; break;
			case LA_HURT: p.bounce = 1; break;
			default: break;
			}
			const float cx = dir * 100 + 50 - OX, cy = row * 112 + 100 - OY;
			rect(dir * 100 - OX + 2, row * 112 + 14 - OY, 96, 106, C2D_Color32(24, 24, 40, 255));
			outline(cx - 8 * k, cy + (-14) * k, 16 * k, 16 * k, C2D_Color32(0, 200, 220, 255));
			outline(cx - 5 * k, cy + (-10) * k, 12 * k, 12 * k, C2D_Color32(230, 210, 40, 255));
			draw_link(&p, cx, cy, k);
			rect(cx - 3, cy, 7, 1, C2D_Color32(255, 40, 40, 255));
			rect(cx, cy - 3, 1, 7, C2D_Color32(255, 40, 40, 255));
			text(dir * 100 + 6, row * 112 + 16, 0.4f, WHITE, "%s %s", NAMES[anim], DIRS[dir]);
		}
}
#endif

static void dim_top(u32 alpha)
{
	/* Fixed screens can be smaller than 1:1. Cover the full viewport even
	   while a death/revival overlay is drawn before the view is reset. */
	const float inv=scene_camera.fixed_camera && scene_camera.view.scale<1?1/scene_camera.view.scale:1;
	C2D_DrawRectSolid(200-200*inv,120-120*inv,0,TOP_W*inv,TOP_H*inv,C2D_Color32(0,0,0,alpha));
}

/* Optional retro frame: soft rim and rounded corners, without artificial
   scanlines that stripe the moving image on the 3DS LCD. */
static void crt_overlay(float width,float height)
{
	const float ox=(TOP_W-width)*.5f,oy=(TOP_H-height)*.5f;
	const u32 dark = C2D_Color32(0, 0, 0, 110), clear = C2D_Color32(0, 0, 0, 0);
	const float e = 14;
	C2D_DrawRectangle(ox, oy, 0, width, e, dark, dark, clear, clear);
	C2D_DrawRectangle(ox, oy + height - e, 0, width, e, clear, clear, dark, dark);
	C2D_DrawRectangle(ox, oy, 0, e, height, dark, clear, dark, clear);
	C2D_DrawRectangle(ox + width - e, oy, 0, e, height, clear, dark, clear, dark);
	const u32 black = C2D_Color32(0, 0, 0, 255);
	for (int i = 0; i < 4; i++) {
		float w = 4 - i;
		C2D_DrawRectSolid(ox, oy + i, 0, w, 1, black);
		C2D_DrawRectSolid(ox + width - w, oy + i, 0, w, 1, black);
		C2D_DrawRectSolid(ox, oy + height - 1 - i, 0, w, 1, black);
		C2D_DrawRectSolid(ox + width - w, oy + height - 1 - i, 0, w, 1, black);
	}
}

/* The pick-up message; a tunic names the level now worn and its defense, as Item_GetDialogue and Item_Info do. */
static const char *got_line(const Game *g)
{
	static char line[64];
	if (g->got == GOT_BOW && game_bow_variant(&g->p)) return "Spread Bow!";
	if (g->got == GOT_FOOD) { snprintf(line, sizeof line, "%s!", game_food_name(g->got_index)); return line; }
	if (g->got == GOT_SODA) { snprintf(line, sizeof line, "Can of %s", game_soda_name(g->got_index)); return line; }
	if (g->got == GOT_COUPON) return game_coupon_name(g->got_index);
	if (g->got == GOT_GEM) { snprintf(line, sizeof line, "%s gem!", gem_name(g->got_index)); return line; }
	if (g->got == GOT_PENDANT) { snprintf(line, sizeof line, "Pendant of %s!", pendant_name(g->got_index)); return line; }
	if (g->got == GOT_SWORD) { snprintf(line, sizeof line, "Level %d Sword! +%d Attack", g->p.sword + 1, g->p.sword + 1); return line; }
	if (g->got == GOT_SHIELD) { snprintf(line, sizeof line, "Level %d Shield! +%d Defense", g->p.shield, g->p.shield); return line; }
	if (g->got == GOT_GLOVE) { snprintf(line, sizeof line, "Level %d Gloves!", g->p.glove); return line; }
	if (g->got != GOT_TUNIC) return got_text(g->got);
	snprintf(line, sizeof line, "Level %d Tunic! +%d Defense", g->p.tunic + 1, g->p.tunic);
	return line;
}

static const char *got_text(int got)
{
	switch (got) {
	case GOT_RUPEES: return "Rupees!";
	case GOT_BOMBS: return "Bombs!";
	case GOT_KEY: return "Small key!";
	case GOT_MASTER_KEY: return "Master Key!";
	case GOT_MOON_PEARL: return "Moon Pearl! Colored gates open on approach.";
	case GOT_MAP: return "Dungeon map!";
	case GOT_BOOMERANG: return "Boomerang!";
	case GOT_HEALTH: return "Recovered hearts";
	case GOT_MAGIC: return "Recovered magic";
	case GOT_RING: return "Ring obtained!";
	case GOT_CAPE: return "Magic cape obtained!";
	case GOT_ORB: return "Orbs obtained!";
	case GOT_ROD_VARIANT: return "Rod obtained!";
	case GOT_ARROW_QUIVER: return "Arrow quiver: capacity 80!";
	case GOT_BOMB_BAG: return "Bomb bag: capacity 16!";
	case GOT_GEM_BAG: return "Treasure Bag: six extra cases!";
	case GOT_SODA: return "Soda";
	case GOT_CONTAINER: return "Heart container!";
	case GOT_NEED_KEY: return "Locked - a small key is needed";
	case GOT_ROYAL_KEY: return "Locked - the Treasure Key is needed";
	case GOT_SWITCH_DOOR: return "Shutter - find the room's switch";
	case GOT_SEALED_DOOR: return "Sealed - complete the room first";
	case GOT_ARROWS: return "Arrows!";
	case GOT_BOW: return "Bow!";
	case GOT_HOOKSHOT: return "Hookshot!";
	case GOT_ROD: return "Fire rod!";
	case GOT_LAMP: return "Lamp! Your light reaches further";
	case GOT_POTION: return "Potion!";
	case GOT_FOOD: return "Meal!";
	case GOT_ANTIDOTE: return "Antidote! Lifts a curse.";
	case GOT_BAG: return "Bag! One more slot";
	case GOT_TUNIC: return "Tunic!";
	case GOT_STOPWATCH: return "Enemies frozen!";
	case GOT_GEM: return "Gem!";
	case GOT_KINSTONE: return "Kinstone piece!";
	case GOT_PENDANT: return "Pendant!";
	case GOT_COMPASS: return "Compass! It marks the exit";
	case GOT_POOR: return "Not enough rupees";
	case GOT_OWNED: return "You already have that";
	case GOT_FULL: return "You can't carry any more";
	case GOT_SECRET: return "A secret passage opens!";
	case GOT_FAIRY: return "The fairy's light heals you";
	case GOT_ZORA: return "Zora's pond has nothing more";
	default: return "";
	}
}

static const char *item_name(int sel)
{
	static const char *const names[USE_COUNT] = { "Bombs", "Boomerang", "Bow", "Hookshot", "Fire rod", "Potion", "Meal", "Antidote", "Ring", "Magic cape", "Orb", "Soda", "Coupon" };
	return sel >= 0 && sel < USE_COUNT ? names[sel] : "";
}

/* The meal that shows is the lowest class the pack holds. */
static int item_sprite(const Player *p, int sel)
{
	if (sel == USE_BOW) return inventory_icon(7, game_bow_variant(p));
	if (sel == USE_SODA || sel == USE_COUPON) {
		const int cls = sel == USE_SODA ? 35 : 48;
		const int equipped = game_inventory_equipped(p);
		if (equipped) return inventory_icon(cls, p->inventory[equipped - 1].item_index);
		for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
			if (p->inventory[i].item_class == cls && p->inventory[i].enabled) return inventory_icon(cls, p->inventory[i].item_index);
	}
	static const int ids[USE_COUNT] = { SPR_bombs_item, SPR_boomerang_item, SPR_item_bow, SPR_item_hookshot, SPR_item_rod, SPR_item_potion, SPR_item_food_0, SPR_item_antidote, SPR_extra_ring_0, SPR_extra_cape, SPR_extra_orb_0, SPR_COUNT, SPR_COUNT + 189 };
	if (sel == USE_ROD && p->rod_kind >= 0 && p->rod_kind < 6) return SPR_extra_rod_0 + p->rod_kind;
	if (sel == USE_ORB && p->orb_kind >= 0 && p->orb_kind < 3) return SPR_extra_orb_0 + p->orb_kind;
	if (sel == USE_RING && p->ring_kind >= 0 && p->ring_kind < 4) return SPR_extra_ring_0 + p->ring_kind;
	if (sel == USE_POTION && p->potion_kind > 0 && p->potion_kind <= 3) return SPR_potion_extra_0 + p->potion_kind - 1;
	if (sel == USE_FOOD) {
		const int equipped = game_inventory_equipped(p);
		if (equipped) return inventory_icon(13, p->inventory[equipped - 1].item_index);
		for (int c = 0; c < FOOD_COUNT; c++)
			if (p->food[c] > 0) return inventory_icon(13, c);
	}
	return sel >= 0 && sel < USE_COUNT ? ids[sel] : SPR_bombs_item;
}

/* The bottom screen is 320x240 on both models of 3DS. Panels stay in place
   as the character grows, and nothing is drawn over the notice or touch rows. */
#define HUD_BG C2D_Color32(14, 20, 29, 255)
#define HUD_PANEL C2D_Color32(26, 37, 49, 255)
#define HUD_EDGE C2D_Color32(65, 86, 103, 255)
#define HUD_MUTED C2D_Color32(184, 204, 219, 255)
#define HUD_TOUCH C2D_Color32(31, 64, 76, 255)
#define HUD_TEAL C2D_Color32(138, 224, 205, 255)
#define HUD_WARN C2D_Color32(255, 153, 144, 255)

static void hud_fill(float x, float y, float w, float h, u32 color)
{
	C2D_DrawRectSolid(x, y, 0, w, h, color);
}

static void hud_panel(HudRect r, u32 edge, u32 fill)
{
	hud_fill(r.x, r.y, r.w, r.h, edge);
	hud_fill(r.x + 1, r.y + 1, r.w - 2, r.h - 2, fill);
}

static void hud_label(float x, float y, float width, float scale, u32 color, bool center, const char *s)
{
	C2D_Text t;
	C2D_TextParse(&t, g_text, s);
	C2D_TextOptimize(&t);
	float w, h;
	C2D_TextGetDimensions(&t, scale, scale, &w, &h);
	if (w > width) { scale *= width / w; w = width; }
	C2D_DrawText(&t, C2D_WithColor, center ? x + (width - w) / 2 : x, y, 0, scale, scale, color);
}

static void hud_location(const Game *g)
{
	char loc[64];
	if (g->tent) snprintf(loc, sizeof loc, "Save Tent");
	else if (!g->level) snprintf(loc, sizeof loc, "Castle Grounds");
	else snprintf(loc, sizeof loc, "%d  %s", g->level, game_level_name(g->level));
	hud_panel((HudRect){8, 6, 304, 27}, HUD_EDGE, HUD_PANEL);
	hud_label(16, 11, 197, 0.55f, WHITE, false, loc);
	if (g->p.items & ITEM_MOON_PEARL) image(SPR_COUNT + ART_HUD_PEARL + 1 + g->crystal_blue, 228, 20, 1, false);
	if (g->p.items & ITEM_LAMP) image(SPR_item_lamp, 248, 20, 1, false);
	const int armor = game_defense(&g->p), cap = game_defense_cap(g);
	image(SPR_hud_tunic_0 + g->p.tunic, 267, 20, 1, false);
	image(SPR_icon_defense, 282, 20, 1, false);
	text(292, 13, 0.46f, WHITE, "%d", armor < cap ? armor : cap);
}

static void hud_vitals(const Game *g)
{
	const Player *p = &g->p;
	const int hearts = p->maxhp / HP_HEART, hp = p->hp;
	const bool low = hp <= 2 * HP_HEART && 2 * hp <= p->maxhp;
	hud_panel((HudRect){8, 38, 174, 63}, low ? HUD_WARN : HUD_EDGE, HUD_PANEL);
	text(16, 40, 0.44f, low ? HUD_WARN : HUD_MUTED, "%s", low ? "Low health" : "Health");
	const bool magic = p->magic > 0 || (p->items & (ITEM_ROD | ITEM_CAPE)) || p->rod_owned || p->rings;
	if (magic) {
		const int fill = p->magic < 0 ? 0 : p->magic > MAX_MAGIC ? MAX_MAGIC : p->magic;
		text(99, 41, 0.37f, HUD_MUTED, "Magic");
		hud_panel((HudRect){131, 44, 42, 8}, HUD_EDGE, HUD_BG);
		if (fill) hud_fill(132, 45, 40.0f * fill / MAX_MAGIC, 6, HUD_TEAL);
	}
	for (int i = 0; i < hearts && i < MAX_HP / HP_HEART; i++) {
		const int remain = hp - i * HP_HEART;
		const int quarters = remain <= 0 ? 0 : remain >= HP_HEART ? 4 : (remain + 1) / 2;
		const float x = 25 + i % 8 * 20, y = (hearts > 8 ? 65 : 75) + i / 8 * 21;
		if (!image(SPR_heart_0 + quarters, x, y, 2.0f, false))
			hud_fill(x - 7, y - 7, 14, 14, quarters > 0 ? HUD_WARN : HUD_EDGE);
	}
}

static void hud_resources(const Player *p)
{
	hud_panel((HudRect){8, 106, 174, 21}, HUD_EDGE, HUD_PANEL);
	image(SPR_rupee_icon, 19, 116, 1, false);
	text(27, 109, 0.47f, GOLD, "%d", p->rupees);
	image(SPR_icon_keys, 67, 116, 1, false);
	text(76, 109, 0.47f, WHITE, "%d", p->keys);
	image(SPR_icon_bombs, 105, 116, 1, false);
	text(115, 109, 0.47f, WHITE, "%d", p->bombs);
	if ((p->items & ITEM_BOW) || p->quiver > 0) {
		image(SPR_icon_arrows, 146, 116, 1, false);
		text(156, 109, 0.47f, WHITE, "%d", p->quiver);
	}
	if (p->items & ITEM_MASTER_KEY) image(SPR_COUNT + ART_MASTER_KEY, 94, 116, 0.6f, false);
}

static void hud_minimap(const Game *g)
{
	const HudRect r = { 188, 38, 124, 135 };
	hud_panel(r, HUD_EDGE, HUD_PANEL);
	hud_label(196, 41, 108, 0.49f, WHITE, false, "Mini-map");
	if (!ui_hud_map_available(g)) {
		hud_label(194, 96, 112, 0.47f, HUD_MUTED, true,
			g->tent ? "Inside the tent" : g->outside || !g->level ? "Outside the dungeon" : "Map unavailable");
		return;
	}
	const int pitch = 11, size = DUN_GRID * pitch, x0 = r.x + (r.w - size) / 2, y0 = 60;
	hud_fill(x0 - 2, y0 - 2, size + 4, size + 4, HUD_BG);
	for (int y = 0; y < DUN_GRID; y++)
		for (int x = 0; x < DUN_GRID; x++) {
			const int room = g->dun.map[y][x];
			if (room < 0) continue;
			const int kind = g->dun.rooms[room].kind;
			const bool seen = game_cell_seen(g, x, y);
			if (!seen && (!g->has_map || dungeon_room_secret(kind))) continue;
			const bool here = x == g->cx && y == g->cy;
			const u32 c = kind == ROOM_SHOP ? C2D_Color32(59, 147, 99, 255) :
				dungeon_room_secret(kind) ? C2D_Color32(138, 98, 168, 255) :
				seen ? C2D_Color32(82, 128, 162, 255) : HUD_EDGE;
			hud_fill(x0 + x * pitch, y0 + y * pitch, 10, 10, here ? WHITE : c);
			if (here) hud_fill(x0 + x * pitch + 2, y0 + y * pitch + 2, 6, 6, HUD_BG);
		}
	int ex, ey;
	const bool exit_shown = dungeon_exit_cell(&g->dun, &ex, &ey) && (game_cell_seen(g, ex, ey) || g->has_map || g->has_compass);
	const u32 exit_color = g->boss_dead || g->dun.boss_room < 0 ? GOLD : HUD_WARN;
	if (exit_shown) {
		hud_fill(x0 + ex * pitch + 4, y0 + ey * pitch + 2, 2, 6, exit_color);
		hud_fill(x0 + ex * pitch + 2, y0 + ey * pitch + 4, 6, 2, exit_color);
	}
	hud_fill(198, 158, 7, 7, WHITE);
	hud_fill(200, 160, 3, 3, HUD_PANEL);
	text(209, 154, 0.40f, HUD_MUTED, "You");
	if (exit_shown) {
		hud_fill(247, 158, 2, 7, exit_color);
		hud_fill(245, 160, 6, 2, exit_color);
		hud_label(254, 154, 53, 0.40f, HUD_MUTED, false, g->boss_dead || g->dun.boss_room < 0 ? "Exit" : "Locked exit");
	}
}

static void hud_item(const Game *g, const Ui *ui)
{
	const Player *p = &g->p;
	const HudRect r = ui_hud_rect(HUD_ITEM);
	const bool enabled = ui_hud_enabled(ui, g, HUD_ITEM);
	const int sel = p->sel;
	const bool owned = game_item_owned(p, sel);
	const char *name = owned ? item_name(sel) : "No item equipped";
	int icon = owned ? item_sprite(p, sel) : -1;
	int remaining = -1;
	const char *action = "Use", *hint = NULL;
	const int equipped = game_inventory_equipped(p);
	switch (owned ? sel : -1) {
	case USE_BOMB: remaining = p->bombs; action = "Place"; break;
	case USE_BOOMERANG: action = "Throw"; break;
	case USE_BOW: name = game_bow_variant(p) ? "Spread Bow" : "Bow"; remaining = p->quiver; action = "Shoot"; break;
	case USE_HOOKSHOT: action = "Fire"; break;
	case USE_ROD:
		if (p->rod_kind >= 0 && p->rod_kind < 6) {
			name = shop_name((ShopItem){.item = {.cls = 39, .variant = p->rod_kind}});
			if (p->rod_owned & (1u << p->rod_kind)) remaining = p->rod_charges[p->rod_kind];
		}
		action = "Cast";
		break;
	case USE_POTION:
		if (p->potion_kind >= 0 && p->potion_kind < 4) {
			name = shop_name((ShopItem){.item = {.cls = 36, .variant = p->potion_kind == 3 ? 4 : p->potion_kind}});
			remaining = game_potion_selected_count(p);
		}
		action = "Drink";
		break;
	case USE_FOOD:
		if (equipped) {
			const InventorySlot *s = &p->inventory[equipped - 1];
			name = game_food_name(s->item_index);
			remaining = s->amount;
		}
		action = "Eat";
		break;
	case USE_ANTIDOTE: remaining = p->antidotes; action = "Drink"; break;
	case USE_RING:
		if (p->ring_kind >= 0 && p->ring_kind < 4) name = shop_name((ShopItem){.item = {.cls = 38, .variant = p->ring_kind}});
		action = "Activate";
		break;
	case USE_CAPE: action = p->cape_on ? "Remove" : "Wear"; break;
	case USE_ORB:
		if (p->orb_kind >= 0 && p->orb_kind < 3) {
			name = shop_name((ShopItem){.item = {.cls = 33, .variant = p->orb_kind}});
			remaining = p->orbs[p->orb_kind];
		}
		action = "Lift";
		break;
	case USE_SODA: case USE_COUPON: {
		const int cls = sel == USE_SODA ? 35 : 48;
		for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
			const InventorySlot *s = &p->inventory[equipped ? equipped - 1 : i];
			if (!s->enabled || s->item_class != cls || s->amount <= 0) continue;
			name = sel == USE_SODA ? game_soda_name(s->item_index) : game_coupon_name(s->item_index);
			icon = inventory_icon(cls, s->item_index);
			remaining = s->amount;
			break;
		}
		if (sel == USE_COUPON) hint = "Used at shops";
		else action = "Drink";
		break;
	}
	}
	hud_panel(r, enabled ? HUD_TEAL : HUD_EDGE, enabled ? HUD_TOUCH : HUD_PANEL);
	hud_panel((HudRect){r.x + 6, r.y + 6, 30, 30}, HUD_EDGE, HUD_BG);
	if (icon >= 0) image(icon, r.x + 21, r.y + 21, 1.5f, false);
	hud_label(r.x + 42, r.y + 2, r.w - 48, 0.50f, WHITE, false, name);
	if (owned) {
		char key[16], detail[48];
		controls_label(&ui->keys, CV_ITEM, key);
		if (hint) snprintf(detail, sizeof detail, "%s", hint);
		else if (remaining == 0) snprintf(detail, sizeof detail, "None left");
		else if (remaining > 0) snprintf(detail, sizeof detail, "%s: %s   %d left", key, action, remaining);
		else snprintf(detail, sizeof detail, "%s: %s", key, action);
		hud_label(r.x + 42, r.y + 16, r.w - 48, 0.40f, remaining == 0 ? HUD_WARN : HUD_MUTED, false, detail);
	}
	if (enabled) text(r.x + 42, r.y + 28, 0.37f, HUD_TEAL, "Tap to swap");
}

static void hud_notices(const Game *g, const Ui *ui, bool hidden)
{
	if (!hidden) {
		if (g->curse.on) {
			char task[CURSE_TEXT_LEN], label[CURSE_TEXT_LEN + 8];
			curse_task_text(&g->curse, task, sizeof task);
			snprintf(label, sizeof label, "Curse: %s", task);
			hud_fill(8, 176, 304, 13, C2D_Color32(62, 32, 39, 255));
			hud_label(14, 175, 292, 0.44f, HUD_WARN, false, label);
		} else {
			char sword[16], act[16], strafe[16];
			controls_label(&ui->keys, CV_SWORD, sword);
			controls_label(&ui->keys, CV_ACTION, act);
			controls_label(&ui->keys, CV_STRAFE, strafe);
			char keys[96];
			snprintf(keys, sizeof keys, "%s: Sword    %s: Interact    %s: Strafe", sword, act, strafe);
			hud_label(14, 175, 292, 0.44f, HUD_MUTED, false, keys);
		}
	}
	if (g->got != GOT_NONE && g->got_timer > 0) {
		const int y = hidden ? 200 : 190;
		hud_fill(8, y, 304, hidden ? 23 : 12, C2D_Color32(64, 47, 28, 255));
		hud_label(14, hidden ? y + 4 : y - 1, 292, 0.44f, GOLD, false, got_line(g));
	} else if (!hidden && game_pendant_secret(g)) {
		hud_label(14, 189, 292, 0.44f, GOLD, false, "Secret nearby!");
	} else if (!hidden) {
		const int slots = game_slots_used(&g->p), capacity = game_slot_cap(g);
		text(14, 189, 0.44f, slots >= capacity ? GOLD : HUD_MUTED, "Bag slots: %d/%d", slots, capacity);
	}
}

static void hud_shortcut(const Game *g, const Ui *ui, HudTarget target, const char *label, const char *key)
{
	const HudRect r = ui_hud_rect(target);
	const bool enabled = ui_hud_enabled(ui, g, target);
	hud_panel(r, enabled ? HUD_TEAL : HUD_EDGE, enabled ? HUD_TOUCH : HUD_PANEL);
	hud_label(r.x + 4, r.y + 2, r.w - 8, 0.53f, enabled ? WHITE : HUD_MUTED, true, label);
	hud_label(r.x + 4, r.y + 17, r.w - 8, 0.39f, enabled ? HUD_TEAL : HUD_MUTED, true, key);
}

static void draw_hud(const Game *g, const Ui *ui)
{
	hud_fill(0, 0, 320, 240, HUD_BG);
	if (g->gem_trade_active) {
		text(12, 6, 0.6f, GOLD, "Zora: choose gem %d of 2", g->gem_trade_first < 0 ? 1 : 2);
		for (int i = 0; i < GEM_TYPES; i++) {
			const float x = 10 + (i % 3) * 102, y = 40 + (i / 3) * 50;
			const int available = g->p.gems[i] - (g->gem_trade_first == i ? 1 : 0);
			hud_fill(x, y, 96, 44, i == g->gem_trade_cursor ? C2D_Color32(90, 80, 30, 255) : HUD_PANEL);
			image(SPR_collect_gem_0 + i, x + 13, y + 14, 1.0f, false);
			text(x + 26, y + 5, 0.35f, available ? WHITE : GREY, "%s", gem_name(i));
			text(x + 26, y + 23, 0.4f, available ? WHITE : GREY, "x%d", available);
		}
		if (g->gem_trade_first >= 0) text(12, 194, 0.4f, WHITE, "First: %s", gem_name(g->gem_trade_first));
		text(12, 214, 0.4f, HUD_MUTED, "D-pad: choose   A: select   B: cancel");
		return;
	}
	const bool hidden = ui_hud_hidden(ui);
	if (hidden) {
		char key[16];
		controls_label(&ui->keys, CV_HUD, key);
		text_centered(160, 100, 0.55f, HUD_MUTED, "HUD hidden: %s to show", key);
		hud_notices(g, ui, true);
		return;
	}
	hud_location(g);
	hud_vitals(g);
	hud_resources(&g->p);
	hud_item(g, ui);
	hud_minimap(g);
	hud_notices(g, ui, false);
	char inv[16], map[16];
	controls_label(&ui->keys, CV_INVENTORY, inv);
	controls_label(&ui->keys, CV_MAP, map);
	hud_shortcut(g, ui, HUD_INVENTORY, "Inventory", inv);
	hud_shortcut(g, ui, HUD_MAP, ui->screen == SCR_MAP ? "Close map" : "Map",
		ui->screen == SCR_MAP ? "B" : !ui_hud_map_available(g) ? "Unavailable" : map);
	hud_shortcut(g, ui, HUD_PAUSE, "Pause", "Start");
}

static void map_sprite(int id, float x, float y, float k, float a);

/* A marker centred on (cx, cy) at scale k. */
static void image_alpha_centre(int id, float cx, float cy, float k, float a)
{
	if (!g_sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(g_sheet)) return;
	const C2D_Image img = C2D_SpriteSheetGetImage(g_sheet, id);
	map_sprite(id, cx - img.subtex->width * k / 2, cy - img.subtex->height * k / 2, k, a);
}

static void map_sprite(int id, float x, float y, float k, float a)
{
	if (!g_sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(g_sheet)) return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, a);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(g_sheet, id), floorf(x), floorf(y), 0, &tint, k, k);
}

/* oMap_Draw_0: the playfield darkens by Alpha / 2.2, the frame fades in and the plan sits inside it; No Map leaves the frame empty. */
static void draw_map(const Game *g, const Ui *ui)
{
	static const int MARK_SPRITE[] = { SPR_map_boss, SPR_map_locked, SPR_map_down, SPR_map_shop, SPR_map_warp, SPR_map_fairy, SPR_map_pond };
	const float a = ui->map_alpha;
	const u8 a8 = (u8)(a * 255);
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, C2D_Color32(0, 0, 0, (u8)(255 * a / 2.2f)));
	const float fx = OX + MAP_FRAME_X, fy = OY + MAP_FRAME_Y;
	g_part_alpha = a;
	nine_slice_in(g_sheet, SPR_map_frame, 13, 13, 6, 6, 6, 6, fx, fy, MAP_FRAME_SIZE, MAP_FRAME_SIZE);
	g_part_alpha = 1;
	MapPlan plan;
	map_plan(g, &plan);
	if (plan.empty) return;
	const float px = fx + MAP_INSET, py = fy + MAP_INSET;
	for (int y = 0; y < DUN_GRID; y++)
		for (int x = 0; x < DUN_GRID; x++) {
			if (!plan.shown[y][x]) continue;
			const bool seen = plan.shown[y][x] == MAP_VISITED;
			const u32 bg = seen ? C2D_Color32(0, 30, 60, a8) : C2D_Color32(36, 36, 36, a8);
			const u32 floor_c = seen ? C2D_Color32(0, 60, 90, a8) : C2D_Color32(0, 0, 0, a8);
			const u32 wall_c = seen ? C2D_Color32(0, 85, 130, a8) : C2D_Color32(64, 64, 64, a8);
			const float x0 = px + x * MAP_CELL, y0 = py + y * MAP_CELL;
			const unsigned w = plan.wall[y][x];
			const float l = w & (1u << SIDE_LEFT) ? 1 : 0, r = w & (1u << SIDE_RIGHT) ? 1 : 0, t = w & (1u << SIDE_TOP) ? 1 : 0, b = w & (1u << SIDE_BOTTOM) ? 1 : 0;
			C2D_DrawRectSolid(x0, y0, 0, MAP_CELL, MAP_CELL, bg);
			C2D_DrawRectSolid(x0 + l, y0 + t, 0, MAP_CELL - l - r, MAP_CELL - t - b, floor_c);
			if (t) C2D_DrawRectSolid(x0 + l, y0 + 1, 0, MAP_CELL - l - r, MAP_WALL, wall_c);
			if (b) C2D_DrawRectSolid(x0 + l, y0 + MAP_CELL - 1 - MAP_WALL, 0, MAP_CELL - l - r, MAP_WALL, wall_c);
			if (l) C2D_DrawRectSolid(x0 + 1, y0 + t, 0, MAP_WALL, MAP_CELL - t - b, wall_c);
			if (r) C2D_DrawRectSolid(x0 + MAP_CELL - 1 - MAP_WALL, y0 + t, 0, MAP_WALL, MAP_CELL - t - b, wall_c);
		}
	for (int i = 0; i < plan.ndoors; i++) {
		const MapDoor *d = &plan.doors[i];
		if (d->wide) C2D_DrawRectSolid(px + d->x - 3, py + d->y - 1, 0, 6, 3, C2D_Color32(110, 110, 110, a8));
		else C2D_DrawRectSolid(px + d->x - 1, py + d->y - 3, 0, 3, 6, C2D_Color32(110, 110, 110, a8));
	}
	for (int i = 0; i < plan.nmarks; i++) {
		const MapMark *m = &plan.marks[i];
		image_alpha_centre(MARK_SPRITE[m->kind], px + m->x, py + m->y, 0.75f, a);
	}
	/* LinkSpr_MapIcon: the head of the character, origin (8, 21), blinking by |sin(LinkAlpha)| */
	const float blink = fabsf(sinf(ui->map_blink * 3.14159265f / 180.0f)) * a;
	map_sprite(SPR_map_head_0 + (g->character > 0 && g->character < CHARACTER_COUNT ? g->character : 0), px + plan.link_x - 8 * 0.75f, py + plan.link_y - 21 * 0.75f, 0.75f, blink);
}

/* Tells the player when the music and the sound effects cannot play, so a silent game is not a mystery. */
static void audio_hint(void)
{
	const char *line, *detail;
	switch (audio_status()) {
	case AUDIO_NO_DSP: line = "No sound: DSP firmware missing."; detail = "Dump it with DSP1."; break;
	case AUDIO_NO_PACK: line = "Synthesised effects only."; detail = "romfs:/audio.bin is missing."; break;
	case AUDIO_BAD_PACK: line = "Synthesised effects only."; detail = "romfs:/audio.bin is damaged."; break;
	default: return;
	}
	text_centered(160, 212, 0.42f, GOLD, "%s", line);
	text_centered(160, 224, 0.42f, GOLD, "%s", detail);
}

static void menu_list(const char *const *items, int n, int cursor, const bool *enabled, float y0)
{
	for (int i = 0; i < n; i++) {
		bool on = !enabled || enabled[i];
		text(60, y0 + i * 28, 0.8f, i == cursor ? GOLD : on ? WHITE : GREY, "%s%s", i == cursor ? "> " : "  ", items[i]);
	}
}

/* ---- The title screen and the player menus: a 400 x 225 view, centred on the top screen like the original's room ---- */
#define FV_Y ((TOP_H - TITLE_H) / 2)

/* The view is 15 pixels shorter than the screen: what the layers draw past it is covered. */
static void view_bars(void)
{
	const u32 black = C2D_Color32(0, 0, 0, 255);
	C2D_DrawRectSolid(0, 0, 0, TOP_W, FV_Y, black);
	C2D_DrawRectSolid(0, FV_Y + TITLE_H, 0, TOP_W, TOP_H - FV_Y - TITLE_H, black);
}

static void fa_y(int a, int frame, float x, float y, float xs, float ys) { fa_draw(a, frame, x, FV_Y + y, xs, ys, 255, 1); }

/* Room_Title: the sky, the water and the castle behind the title, fading in as the intro ends, then the logo, the triforce and the sword of seqTitle. */
/* One line of the credits in the HUD font, centred on x and cut off at the rows [r0, r1) of the box's text surface (top is the line's y in it). */
static void credits_line_draw(const char *s, float cx, float top, float surface_y, float alpha)
{
	const int r0 = top < 0 ? (int)-top : 0, r1 = top + CREDITS_LINE_H > CREDITS_TEXT_H ? (int)(CREDITS_TEXT_H - top) : CREDITS_LINE_H;
	if (r1 <= r0) return;
	float x = cx - floorf(hud_text_width(s) / 2.0f);
	g_part_alpha = alpha;
	for (; *s; s++) {
		if (*s < 32 || *s > 126) continue;
		if (*s != ' ') sheet_part(g_front, FRONT_SPRITES[FA_hud_font].first + *s - 32, 0, (float)r0, 16, (float)(r1 - r0), x, surface_y + top + r0, 16, (float)(r1 - r0));
		x += HUD_FONT_ADVANCE[*s - 32];
	}
	g_part_alpha = 1;
}

/* oCredits: the window fading in over the greyed title, the text rolling up inside. The greyscale of the scenery is done in draw_title. */
static void draw_credits(const Credits *c)
{
	const float bx = (TITLE_W - CREDITS_BOX_W) / 2.0f, by = FV_Y + CREDITS_BOX_Y;
	g_part_alpha = c->alpha;
	nine_slice(FRONT_SPRITES[FA_dlg_box].first, 13, 15, 6, 6, 7, 7, bx, by, CREDITS_BOX_W, CREDITS_BOX_H); /* draw_sprite_stretched(sHUD_Window_DialogueBox) */
	g_part_alpha = 1;
	for (int i = 0; i < credits_line_count(); i++) {
		const float top = c->scroll + i * CREDITS_LINE_H;
		if (top + CREDITS_LINE_H > 0 && top < CREDITS_TEXT_H) credits_line_draw(credits_line(i), bx + 5 + CREDITS_TEXT_W / 2.0f, top, by + 5, c->alpha);
	}
}

/* One sprite of the scenery and, over it, its grey twin at the filter's intensity: mix(colour, luma, intensity) for pixels that are opaque. */
static void scenery(int sprite, int grey_sprite, float grey, float x, float y, float xs, float ys)
{
	fa_y(sprite, 0, x, y, xs, ys);
	if (grey > 0) fa_draw(grey_sprite, 0, x, FV_Y + y, xs, ys, 255, grey);
}

#define SCENERY(name, grey, x, y, xs, ys) scenery(FA_##name, FA_##name##_grey, grey, x, y, xs, ys)

/* The layers of Room_Title under Effect_Contrast, where oCredits puts _filter_greyscale at `grey` intensity (its window's opacity).
   `water` is Backgrounds_1 and the Water layer after Effect_Water and Effect_Pixelate (tools/title_water.py), so it is opaque. */
static void title_scenery(float grey)
{
	scenery(FA_water, FA_water_grey, grey, 0, 0, 1, 1);
	SCENERY(fg_sky, grey, 0, 139, 1, 1);
	SCENERY(fg_mountain, grey, 0, 137, 1, 1);
	SCENERY(fg_trees, grey, 0, 156, 1, 1);
	SCENERY(fg_cloud, grey, 1, 130, 1, 1); SCENERY(fg_cloud, grey, 48, 130, 1, 1); SCENERY(fg_cloud, grey, 337, 130, 1, 1);
	SCENERY(fg_castle, grey, 360, 84, 1, 1);
}

static void draw_title(const Ui *ui)
{
	const Title *t = &ui->title;
	title_scenery(ui->credits_on ? ui->credits.alpha : 0);
	const float hidden = 1.0f - title_reveal(t);
	if (hidden > 0) C2D_DrawRectSolid(0, FV_Y, 0, TITLE_W, TITLE_H, C2D_Color32(0, 0, 0, (u32)(255 * hidden)));
	const bool credits = ui->credits_on;
	const int frame = credits ? -1 : title_seq_frame(t);
	if (frame >= 0) {
		TitleItem item[TITLE_ITEMS];
		const int n = title_sequence(frame, item);
		for (int i = 0; i < n; i++) fa_draw(item[i].sprite, item[i].frame, item[i].x, FV_Y + item[i].y, item[i].xs, item[i].ys, item[i].shade, 1);
	}
	int sx, sy, sf;
	if (!credits && title_sparkle(t, &sx, &sy, &sf)) fa_y(FA_sparkle, sf, (float)sx, (float)sy, 1, 1);
	if (credits) draw_credits(&ui->credits);
	if (!credits) fa_draw(FA_version, 0, 8, FV_Y + 212, 1, 1, 255, title_version_alpha(t)); /* oTitle's own draw: its layer is hidden while the credits show */
	view_bars();
}

/* One window of the player menus: its title bar, its list and the selector. The window that does not have the input uses the grey-outlined sFont_Menu_Innactive. */
static void front_window(const Ui *u, int menu, float x, bool side)
{
	const Front *f = &u->front;
	const bool active = side || f->main_active;
	const int w = front_width(menu);
	menu_window(x, FV_Y + FRONT_TITLE_Y, (float)w, FRONT_TITLE_H, active);
	menu_window(x, FV_Y + FRONT_LIST_Y, (float)w, FRONT_LIST_H, active);
	menu_text(x + w / 2.0f, FV_Y + FRONT_TITLE_Y + 8, 1, front_title(f, &u->users, side), active);
	const FrontSettings fs = { u->sfx_vol, u->music_vol, u->crt, u->keys, u->widescreen, u->fixed_camera, u->hires_2d, u->strong_3d };
	for (int i = 0; i < front_count(menu); i++) {
		const float ry = (float)(FV_Y + front_row_y(menu, i));
		char value[24];
		menu_text(x + 32, ry, 0, front_item(menu, i), active);
		if (menu == FM_USERS && i < USER_COUNT && u->users.u[i].used) menu_text(x + 43, ry, 0, u->users.u[i].name, active);
		front_value(f, &u->users, &fs, menu, i, value);
		if (value[0]) menu_text(x + w - 12, ry, 2, value, active);
	}
	const int sel = side ? f->sel_side : f->sel_main;
	if (front_has_selector(menu) && (!side || !f->main_active))
		fa(active ? FA_selector : FA_selector_off, front_selector_frame(f), x + 12, (float)(FV_Y + front_row_y(menu, sel)));

	const User *user = &u->users.u[f->slot >= 0 && f->slot < USER_COUNT ? f->slot : 0];
	int dx, dy, lx, ly;
	const char *label;
	if (menu == FM_START) {
		menu_text(x + w - 12, (float)(FV_Y + front_row_y(FM_START, 1)), 2, setup_character_name(user->character), active);
		menu_text(x + w - 12, (float)(FV_Y + front_row_y(FM_START, 3)), 2, setup_preset_name(setup_preset_of(user->opt)), active);
		const int gear = front_gear(user->bonus, &dx, &dy, &label, &lx, &ly);
		if (gear >= 0) {
			const float gx = x + 102, gy = (float)(FV_Y + front_row_y(FM_START, 2) + 17 + dy);
			fa(gear, 0, gx, gy);
			value_text(gx + lx, gy + ly, label);
		}
	} else if (menu == FM_CHARACTER) {
		int cx, cy;
		for (int i = 0; i < CHARACTER_COUNT; i++) {
			front_character_cell(i, &cx, &cy);
			fa(FA_portrait, i, x + cx, (float)(FV_Y + cy));
		}
		front_character_cell(f->char_sel, &cx, &cy);
		fa(FA_char_sel, 0, x + cx - 3, (float)(FV_Y + cy - 2));
	} else if (menu == FM_CREDITS) {
		for (int i = 0; i < FRONT_CREDIT_LINES; i++) {
			const char *line = front_credit_line(f->page, i);
			if (*line) menu_text(x + w / 2.0f, (float)(FV_Y + FRONT_LIST_Y + 8 + 13 * i), 1, line, active);
		}
	} else if (menu == FM_BONUS) {
		for (int i = 0; i < 8; i++) {
			const int gear = front_gear(i, &dx, &dy, &label, &lx, &ly);
			if (gear < 0) continue;
			const float gx = x + 123 + dx, gy = (float)(FV_Y + 86 + 16 * i + dy);
			fa(gear, 0, gx, gy);
			value_text(gx + lx, gy + ly, label);
		}
	} else if (menu == FM_CLASSIC) {
		for (int i = 0; i < FRONT_CHALLENGES; i++) {
			const bool on = (user->challenges >> i) & 1;
			fa(on ? FA_checkbox : FA_checkbox_off, on ? 1 : 0, x + 120, (float)(FV_Y + front_row_y(FM_CLASSIC, i + 1) + 1));
		}
	} else if (menu == FM_STATS) {
		for (int i = 0; i < 7; i++) {
			char v[16];
			front_stat_value(user, i, v);
			menu_text(x + 112, (float)(FV_Y + 70 + 16 * i), 2, front_stat_label(i), true);
			menu_text(x + 116, (float)(FV_Y + 70 + 16 * i), 0, v, true);
		}
	} else if (menu == FM_SETTINGS) {
		const FrontSettings st = fs;
		for (int i = 1; i < front_count(FM_SETTINGS); i++) {
			char v[FRONT_SETTING_VALUE_SIZE];
			front_setting_value(&st, i, v);
			menu_text(x + 104, (float)(FV_Y + front_row_y(FM_SETTINGS, i)), 0, v, true);
		}
	} else if (menu == FM_NAME) {
		const float gx = (float)front_grid_x(f), gy = (float)(FV_Y + front_grid_y());
		for (int row = 0; row < FRONT_GRID_ROWS; row++)
			for (int col = 0; col < FRONT_GRID_COLS; col++) {
				const char c = front_letter(col, row);
				if (c == '!') menu_text(gx + col * FRONT_GRID_W, gy + row * FRONT_GRID_H, 0, "Ok", true);
				else if (c == '#') menu_text(gx + col * FRONT_GRID_W, gy + row * FRONT_GRID_H, 0, "Back", true);
				else if (c != '@' && c != '$' && c != ' ') {
					const char s[2] = { c, 0 };
					menu_text(gx + col * FRONT_GRID_W + 3, gy + row * FRONT_GRID_H, 1, s, true);
				}
			}
		const u32 line = C2D_Color32(255, 255, 255, 128);
		C2D_DrawRectSolid(x + 6, gy + f->cy.pos + 8, 0, w - 12, 1, line);
		C2D_DrawRectSolid(gx + f->cx.pos + 3, FV_Y + FRONT_LIST_Y + 6, 0, 1, FRONT_LIST_H - 12, line);
	}
}

static void draw_front(const Ui *u)
{
	const Front *f = &u->front;
	for (int y = 0; y < TITLE_H; y += 16) {
		const float h = fminf(16.0f, (float)(TITLE_H - y));
		for (int x = 0; x < TITLE_W; x += 16) sheet_part(g_front, FRONT_SPRITES[FA_menu_bg].first, 0, 0, 16, h, (float)x, (float)(FV_Y + y), 16, h);
	}
	front_window(u, f->main, (float)f->main_x, false);
	if (f->side != FM_NONE && f->side_shown) front_window(u, f->side, (float)front_side_x(f), true);
	view_bars();
}

static void draw_menu(const Ui *u, const Game *g, const char *notice)
{
	C2D_DrawRectSolid(0, 0, 0, 320, 240, C2D_Color32(24, 24, 40, 255));
	switch (u->screen) {
	case SCR_TITLE:
		text_centered(160, 70, 0.8f, WHITE, "Dungeons of Infinity");
		text_centered(160, 94, 0.8f, WHITE, "and Beyond");
		text_centered(160, 126, 0.5f, GREY, "Nintendo 3DS port - unofficial");
		if (u->title.allow_start) {
			if (u->credits_on) text_centered(160, 172, 0.5f, GOLD, "A: close credits   Start: begin");
			else text_centered(160, 172, 0.6f, GOLD, "A or Start: begin");
		}
		if (*notice) text_centered(160, 196, 0.5f, GOLD, "%s", notice);
		audio_hint();
		break;
	case SCR_FRONT: {
		const Front *f = &u->front;
		const int menu = f->main_active ? f->main : f->side;
		if (menu == FM_NAME) {
			text(16, 60, 0.5f, WHITE, "D-pad: move the cross   A: type the letter");
			text(16, 78, 0.5f, WHITE, "B: erase a letter   Ok: register the name");
			text(16, 100, 0.5f, GREY, "A name has up to %d letters.", USER_NAME_MAX);
		} else if (menu == FM_SETTINGS) {
			text(16, 60, 0.5f, WHITE, "Left/Right: change the value");
			text(16, 78, 0.5f, GREY, "16:9 shows more of large rooms, with natural proportions.");
		} else if (menu == FM_CHALLENGES) {
			text(16, 60, 0.5f, WHITE, "A: open a page   Left/Right on Preset: change it");
			text(16, 78, 0.5f, GREY, "The level adds up the values of the three pages.");
			text(16, 92, 0.5f, GREY, "X, or Defaults: put everything back (asks first).");
		} else if (menu >= FM_SURVIVAL && menu <= FM_RESTRICT) {
			const int o = front_row_option(menu, f->sel_side);
			text(16, 60, 0.5f, WHITE, "Left/Right: change   L/R: page   X: defaults");
			if (o >= 0) text(16, 78, 0.5f, GREY, "%s", setup_help(o));
		} else if (menu == FM_CLASSIC) {
			text(16, 60, 0.5f, WHITE, "A: switch the challenge on or off   L/R: page");
			text(16, 78, 0.5f, GREY, "Tiny Inventory: no bags. Curses Galore: far more curses.");
		} else if (menu == FM_CONTROLS) {
			text(16, 60, 0.5f, WHITE, "A: pick a control, then press its new button");
			text(16, 78, 0.5f, GREY, "A button already used swaps places with this one.");
			text(16, 92, 0.5f, GREY, "A, B and Start stay fixed in the menus. * = changed.");
			text(16, 106, 0.5f, GREY, "X: defaults. No keyboard tab: a 3DS has no keyboard.");
		} else if (menu == FM_CHARACTER) {
			text(16, 60, 0.5f, WHITE, "D-pad: choose   A: pick   B: back");
			text(16, 78, 0.5f, GOLD, "%s", setup_character_name(f->char_sel));
		} else if (menu == FM_CREDITS) {
			text(16, 60, 0.5f, WHITE, "Left/Right or L/R: turn the page   B: back");
		} else {
			text(16, 60, 0.5f, WHITE, "D-pad: choose   A: confirm   B: back");
		}
		text(16, 150, 0.5f, GREY, "Your name, character, bonus item and challenges are remembered");
		text(16, 164, 0.5f, GREY, "for the next adventure of this player.");
		audio_hint();
		break;
	}
	case SCR_PAUSE: {
		static const char *const items[PAUSE_COUNT] = { "Resume", "Arcade", "Options", "Quit to title (no save)" };
		text(60, 20, 0.9f, WHITE, "Paused");
		menu_list(items, PAUSE_COUNT, u->cursor, NULL, 54);
		text(16, 164, 0.45f, GREY, "The game is saved only in a Save Tent.");
		text(16, 178, 0.45f, GREY, "Quitting from here loses the progress since the last tent.");
		text(16, 196, 0.5f, GOLD, "%s", *notice ? notice : g->keeper_trace.count ? "GameMaker merchant order imported." : "");
		break;
	}
	case SCR_GAME_OVER: {
		static const char *const choices[DEATH_COUNT] = { "New Game", "Quit to Title", "Quit Game" };
		menu_list(choices, DEATH_COUNT, u->cursor, NULL, 78);
		break;
	}
	case SCR_TENT: {
		static const char *const items[TENT_COUNT] = { "No", "Yes" };
		text(40, 40, 0.8f, WHITE, "Take a break?");
		text(40, 64, 0.7f, GREY, "Save and quit?");
		for (int i = 0; i < TENT_COUNT; i++) text(60 + i * 90, 120, 0.8f, i == u->cursor ? GOLD : WHITE, "%s%s", i == u->cursor ? "> " : "  ", items[i]);
		text(16, 196, 0.5f, GOLD, "%s", notice);
		text(16, 212, 0.45f, GREY, "Left/Right: choose   A: confirm   B: cancel");
		break;
	}
	case SCR_OPTIONS: {
		text(60, 10, 0.9f, WHITE, "Options");
		static const char *const names[OPT_COUNT] = { "Effects volume", "Music volume", "Retro frame", "Display", "Camera", "800px 2D", "3D depth", "Back" };
		for (int i = 0; i < OPT_COUNT; i++) {
			u32 c = i == u->cursor ? GOLD : WHITE;
			const int y = 36 + i * 22;
			text(40, y, 0.6f, c, "%s%s", i == u->cursor ? "> " : "  ", names[i]);
			if (i == OPT_BACK) continue;
			if (i == OPT_CRT) { text(60, y + 11, 0.43f, u->crt ? GOLD : GREY, "%s (top screen)", u->crt ? "On" : "Off"); continue; }
			if (i == OPT_DISPLAY) { text(60, y + 11, 0.43f, GOLD, "%s", u->widescreen ? "16:9 (natural proportions)" : "Native (square pixels)"); continue; }
			if (i == OPT_CAMERA) { text(60, y + 11, 0.43f, GOLD, "%s", u->fixed_camera ? "Fixed screens (full cell)" : "Follow large rooms"); continue; }
			if (i == OPT_HIRES) { text(60,y+11,.43f,GOLD,"%s", !g_hires_supported?"Unavailable on this console":u->hires_2d?"On (800 x 240 in 2D)":"Off (400 x 240 in 2D)"); continue; }
			if (i == OPT_DEPTH) { text(60,y+11,.43f,GOLD,"%s", u->strong_3d?"Strong (slider controls strength)":"Normal (previous depth)"); continue; }
			int v = i == OPT_SFX ? u->sfx_vol : u->music_vol;
			for (int k = 0; k < VOLUME_MAX; k++)
				C2D_DrawRectSolid(60 + k * 20, y + 13, 0, 16, 4, k < v ? c : C2D_Color32(60, 60, 80, 255));
		}
		if(u->hires_2d && g_display.hires_failed)text(16,213,.4f,GOLD,"800px unavailable: using 400px to save memory.");
		text(16, 228, 0.45f, GREY, "Left/Right: change   B: back");
		break;
	}
	case SCR_ARCADE: {
		static const char *const items[ARC_COUNT] = { "Mothula's Money (slots)", "Claw machine", "Back" };
		text(60, 20, 0.9f, WHITE, "Arcade");
		menu_list(items, ARC_COUNT, u->cursor, NULL, 54);
		text(16, 160, 0.5f, GOLD, "Rupees %d", g->p.rupees);
		text(16, 180, 0.45f, GREY, "The village machines, played with your rupees.");
		break;
	}
	case SCR_POKER:
		text(16, 20, 0.8f, WHITE, "Video Poker");
		text(16, 55, 0.5f, GOLD, "Rupees %d   Bet %d", g->p.rupees, u->arc.poker.bet + 1);
		if (!u->arc.poker.paid) text(16, 85, 0.48f, WHITE, "Left/Right: bet   A: deal");
		else { text(16, 85, 0.48f, WHITE, "Left/Right: card   A: hold"); text(16, 105, 0.48f, WHITE, "X: draw remaining cards"); }
		text(16, 205, 0.43f, GREY, "B: leave; a dealt hand is settled");
		break;
	case SCR_SLOT:
		text(16, 20, 0.8f, WHITE, "Mothula's Money");
		text(16, 60, 0.5f, GOLD, "Rupees %d   Bet %d", g->p.rupees, u->arc.slot.bet + 1);
		text(16, 90, 0.5f, WHITE, "A: spin   Left/Right: change the bet");
		text(16, 108, 0.5f, GREY, "Three alike pays your bet times 1 to 100.");
		text(16, 210, 0.45f, GREY, "B: leave (a spin in progress is paid out)");
		break;
	case SCR_CLAW:
		text(16, 20, 0.8f, WHITE, "Claw machine");
		text(16, 60, 0.5f, GOLD, "Rupees %d", g->p.rupees);
		if (u->arc.claw.prizes <= 0) text(16, 90, 0.5f, GREY, "No more prizes left.");
		else if (!u->arc.claw.paid) text(16, 90, 0.5f, WHITE, "A: play for %d rupees (%d prizes left)", CLAW_FEE, u->arc.claw.prizes);
		else text(16, 90, 0.5f, WHITE, "Left/Right: move the claw   A: grab");
		text(16, 108, 0.5f, GREY, "Grab when the claw is over the pile.");
		text(16, 210, 0.45f, GREY, "B: leave (an unfinished play is refunded)");
		break;
	case SCR_INVENTORY: {
		InventorySlot cells[INVENTORY_SLOT_COUNT]; ui_inventory_cells(g, cells);
		const int cols = inventory_columns(g->p.bag, g->p.extra_start_slots), cap = inventory_capacity(g->p.bag, g->p.extra_start_slots), rows = cap / cols;
		const bool panel = (g->p.items & ITEM_GEM_BAG) && (u->cursor == cols - 1 || u->cursor >= 32);
		const int pitch = (cols + (panel ? 2 : 0)) > 8 ? 30 : 37;
		const int w = pitch * (cols + (panel ? 2 : 0)), x0 = (320 - w) / 2;
		const int displayed_rows = panel && rows < 3 ? 3 : rows;
		const int y0 = 39 + (4 - displayed_rows) * 9;
		const int equipped = game_inventory_equipped(&g->p);
		hud_fill(0, 0, 320, 240, HUD_BG);
		hud_panel((HudRect){8, 6, 304, 29}, HUD_EDGE, HUD_PANEL);
		image(SPR_inventory_bag_0 + (g->p.bag < 2 ? g->p.bag : 2), 23, 20, 1, false);
		text(39, 9, 0.66f, WHITE, "Inventory");
		text(180, 7, 0.40f, HUD_MUTED, "Bag %d   Slots %d/%d",
		     g->p.bag < 2 ? g->p.bag + 1 : 3, game_slots_used(&g->p), game_slot_cap(g));
		image(SPR_rupee_icon, 185, 25, 0.8f, false);
		text(194, 19, 0.38f, GOLD, "%d", g->p.rupees);
		image(SPR_icon_keys, 237, 25, 0.8f, false);
		text(246, 19, 0.38f, WHITE, "%d", g->p.keys);
		hud_panel((HudRect){8, 36, 304, 151}, HUD_EDGE, HUD_PANEL);
		for (int i = 0; i < (panel ? INVENTORY_SLOT_COUNT : cap); i++) {
			if (i >= cap && i < 32) continue;
			const int x = x0 + (i >= 32 ? cols + (i - 32) % 2 : i % cols) * pitch;
			const int y = y0 + (i >= 32 ? (i - 32) / 2 : i / cols) * 35;
			const InventorySlot *slot = &cells[i];
			const bool focused = i == u->cursor, active = ui_inventory_enabled(g, cells, i);
			hud_panel((HudRect){x + 1, y, pitch - 3, 32},
			          focused ? HUD_TEAL : i + 1 == equipped ? GOLD : HUD_EDGE,
			          focused ? HUD_TOUCH : active ? HUD_BG : HUD_PANEL);
			const int id = inventory_icon(slot->item_class, slot->item_index);
			if (id >= 0 && slot->enabled) image(id, x + pitch / 2 - 1, y + 14, 1.35f, false);
			else if (i == cols - 3 && i < cols) image(SPR_inventory_top_arrow, x + pitch / 2 - 1, y + 15, 1.2f, false);
			else if (i == cols - 1) image(SPR_inventory_top_gem, x + pitch / 2 - 1, y + 15, 1.2f, false);
			if (slot->enabled && (slot->amount > 1 || slot->item_class == 39 || slot->item_class == 4 || slot->item_class == 5)) {
				hud_fill(x + pitch - 19, y + 19, 16, 12, HUD_BG);
				text(x + pitch - 18, y + 18, 0.38f, WHITE, "%d", slot->amount);
			}
			if (i + 1 == equipped) hud_fill(x + 4, y + 27, 8, 2, GOLD);
		}
		const InventorySlot *focus = &cells[u->cursor >= 0 && u->cursor < INVENTORY_SLOT_COUNT ? u->cursor : 0];
		const int selected = ui_inventory_use(focus);
		const char *name = selected >= 0 ? item_name(selected) : focus->item_class == 0 ? "Arrow quiver" : "Empty";
		if (focus->item_class == 7 && focus->item_index == 1) name = "Spread Bow";
		if (focus->item_class == 13) name = game_food_name(focus->item_index);
		if (focus->item_class == 14 && focus->item_index >= 0 && focus->item_index < GEM_TYPES) name = gem_name(focus->item_index);
		if (focus->item_class == 15) name = "Treasure Bag";
		if (focus->item_class == 35) name = game_soda_name(focus->item_index);
		if (focus->item_class == 48) name = game_coupon_name(focus->item_index);
		if (focus->item_class == 23) name = focus->item_index >= 0 && focus->item_index < KINSTONE_TYPES
		    ? (const char *const[]){ "Green Kinstone", "Blue Kinstone", "Red Kinstone", "Gold Kinstone" }[focus->item_index] : "Unidentified Kinstone";
		if (focus->item_class == 39 && focus->item_index >= 0 && focus->item_index < 6) name = (const char *const[]){ "Stone rod", "Ice rod", "Fire rod", "Bomb rod", "Heart rod", "Wealth rod" }[focus->item_index];
		if (focus->item_class == 33 && focus->item_index >= 0 && focus->item_index < 3) name = (const char *const[]){ "Fire orb", "Ice orb", "Fairy orb" }[focus->item_index];
		if (focus->item_class == 38 && focus->item_index >= 0 && focus->item_index < 4) name = (const char *const[]){ "Heart ring", "Rupee ring", "Bomb ring", "Arrow ring" }[focus->item_index];
		if (focus->item_class == 36 && focus->item_index >= 0 && focus->item_index < 5) name = (const char *const[]){ "Health potion", "Magic potion", "Combined potion", "Antidote", "Milk" }[focus->item_index];
		hud_panel((HudRect){8, 190, 304, 44}, HUD_EDGE, HUD_PANEL);
		hud_label(15, 191, 206, 0.55f, WHITE, false, name);
		if (!u->inventory_menu && equipped && u->cursor + 1 == equipped) text(235, 194, 0.41f, GOLD, "Equipped");
		if (u->inventory_info) {
			hud_label(15, 207, 290, 0.43f, HUD_MUTED, false, ui_inventory_info(focus));
			text(15, 220, 0.37f, HUD_TEAL, "A / B: back");
		} else if (u->inventory_menu) {
			static const char *const labels[] = { "Equip", "Use", "Drop", "Info" };
			for (int i = 0; i < 4; i++) {
				const int x = 14 + i * 73;
				const bool enabled = ui_inventory_action_enabled(g, focus, u->cursor, i);
				const bool active = u->inventory_action == i;
				hud_panel((HudRect){x, 208, 69, 21}, active ? HUD_TEAL : HUD_EDGE, active ? HUD_TOUCH : HUD_BG);
				hud_label(x, 210, 69, 0.47f, enabled ? WHITE : GREY, true, labels[i]);
			}
			text(242, 194, 0.34f, HUD_TEAL, "A / B");
		} else {
			char equip[16];
			controls_label(&u->keys, CV_ITEM, equip);
			if (ui_inventory_action_enabled(g, focus, u->cursor, 0))
				text(15, 207, 0.40f, HUD_TEAL, "A: actions    %s: equip", equip);
			else if (focus->enabled && focus->item_class >= 0)
				text(15, 207, 0.40f, HUD_TEAL, "A: actions");
			text(15, 220, 0.38f, HUD_MUTED, "L: Quest   R: Collection   B: Close");
		}
		break;
	}
	case SCR_COLLECTIONS:
		text(12, 6, 0.65f, WHITE, "Gems & pendants");
		for (int i = 0; i < GEM_TYPES; i++) {
			image(SPR_collect_gem_0 + i, 20, 34 + i * 18, 1.0f, false);
			text(32, 28 + i * 18, 0.38f, WHITE, "%s x%d", gem_name(i), g->p.gems[i]);
		}
		for (int i = 0; i < PENDANT_TYPES; i++) {
			const bool owned = (g->p.pendants & (1u << i)) != 0;
			if (owned) image(SPR_collect_pendant_0 + i, 172, 34 + i * 18, 1.0f, false);
			text(186, 28 + i * 18, 0.38f, owned ? WHITE : GREY, "%s", pendant_name(i));
		}
		if (g->p.loot[LOOT_GEM]) text(12, 198, 0.38f, GREY, "Old untyped gems: %d", g->p.loot[LOOT_GEM]);
		text(12, 219, 0.4f, GREY, "L/R or B: inventory");
		break;
	case SCR_EXTRA:
		text(16, 10, 0.7f, WHITE, "Extra items");
		for (int i = 0; i < 3; i++) {
			int sel = i == 0 ? USE_RING : i == 1 ? USE_CAPE : USE_ORB; bool owned = game_item_owned(&g->p, sel);
			C2D_DrawRectSolid(16, 34 + i * 53, 0, 288, 48, i == u->cursor ? C2D_Color32(90, 80, 30, 255) : C2D_Color32(40, 40, 64, 255));
			if (owned) image(item_sprite(&g->p, sel), 36, 57 + i * 53, 1.5f, false);
			bool stolen = (g->p.stolen_items & (1u << sel)) != 0;
			if (stolen) text(62, 48 + i * 53, 0.5f, GREY, "%s: stolen", i == 0 ? "Ring" : i == 1 ? "Magic cape" : "Orb");
			else if (!i) text(62, 48, 0.5f, owned ? WHITE : GREY, "Ring: %s", owned ? (const char *const[]){ "Health", "Rupees", "Bombs", "Arrows" }[g->p.ring_kind] : "not found");
			else if (i == 1) text(62, 101, 0.5f, owned ? WHITE : GREY, "Magic cape: %s", owned ? "owned" : "not found");
			else text(62, 154, 0.5f, owned ? WHITE : GREY, "Orb: %s x%d", (const char *const[]){ "Fire", "Ice", "Fairy" }[g->p.orb_kind], g->p.orbs[g->p.orb_kind]);
			if (g->p.sel == sel) text(250, 48 + i * 53, 0.5f, GOLD, "(X)");
		}
		text(16, 201, 0.4f, GREY, "A: equip   X: variant   L/R: page   B: close");
		break;
	case SCR_QUEST: {
		static const char *const names[] = { "Book", "Mirror", "Mushroom", "Magic powder", "Bombos Medallion", "Treasure key", "Pezo's letter" };
		text(16, 10, 0.7f, WHITE, "Quest items");
		for (int i = 0; i < 7; i++) {
			bool owned = (g->p.quest.items & (1u << i)) != 0;
			text(32, 40 + i * 24, 0.55f, i == u->cursor ? GOLD : owned ? WHITE : GREY, "%s%s: %s", i == u->cursor ? "> " : "  ", names[i], owned ? "owned" : "--");
		}
		if (g->outside) text(32, 205, 0.43f, u->cursor == 7 ? GOLD : WHITE, "%s%s",
		    u->cursor == 7 ? "> " : "  ", g->sword_left ? "A: take back the sword" : "A: leave sword outside");

		text(16, 222, 0.4f, GREY, "A: use powder / Bombos   L/R: page   B: close");
		break;
	}
	case SCR_SHOP_CONFIRM: {
		ShopItem it[SHOP_ITEMS];
		const int i = g->shop_pending - 1;
		if (i < 0 || i >= SHOP_ITEMS || !game_shop(g, it) || it[i].sold) break;
		image(shop_icon(g, it[i]), 160, 54, 2, false);
		text(20, 83, 0.6f, WHITE, "%s", shop_name(it[i]));
		const Reward r = it[i].item;
		if (r.cls == 2 || r.cls == 41 || r.cls == 44 || r.cls == 46)
			text(20, 104, 0.48f, GOLD, "Lv %d  /  %d rupees", r.variant + 1, it[i].price);
		else if (r.amount > 1 && r.cls != 39) text(20, 104, 0.48f, GOLD, "x%d  /  %d rupees", r.amount, it[i].price);
		else text(20, 104, 0.48f, GOLD, "%d rupees", it[i].price);
		if (r.cls == 21) text(20, 126, 0.43f, WHITE, "Unlocks regular locked doors.");
		if (r.cls == 31) text(20, 126, 0.43f, WHITE, "Lowers colored gates when you approach.");
		text(52, 158, 0.58f, u->cursor == 0 ? GOLD : WHITE, "No");
		text(172, 158, 0.58f, u->cursor == 1 ? GOLD : WHITE, "Buy");
		text(20, 208, 0.42f, GREY, "D-pad: choose   A: confirm   B: cancel");
		break;
	}
	case SCR_SODA_CONFIRM:
		text(16, 34, 0.6f, WHITE, "Can of Pop: 15 rupees");
		text(16, 64, 0.45f, WHITE, "Restores three hearts.");
		text(16, 104, 0.55f, u->cursor == 0 ? GOLD : WHITE, "No");
		text(16, 132, 0.55f, u->cursor == 1 ? GOLD : WHITE, "Yes");
		break;
	case SCR_KINSTONE_CONFIRM: {
		static const char *const names[] = { "Green", "Blue", "Red", "Gold" };
		image(SPR_kinstone_fragment_0 + g->kinstone_color, 160, 72, 2, false);
		text(40, 105, 0.65f, WHITE, "Fuse the %s Kinstone?", names[g->kinstone_color]);
		text(48, 145, 0.6f, u->cursor == 0 ? GOLD : WHITE, "%sNo", u->cursor == 0 ? "> " : "  ");
		text(165, 145, 0.6f, u->cursor == 1 ? GOLD : WHITE, "%sYes", u->cursor == 1 ? "> " : "  ");
		text(16, 210, 0.45f, GREY, "D-pad: choose   A: confirm   B: cancel");
		break;
	}
	case SCR_QUEST_CONFIRM: {
		text(40, 48, 0.7f, WHITE, g->quest_actor == VQ_PEZO + 1 ? "Help Pezo?" : "Trade this item?");
		text(40, 95, 0.6f, u->cursor == 0 ? GOLD : WHITE, "%sNo", u->cursor == 0 ? "> " : "  ");
		text(150, 95, 0.6f, u->cursor == 1 ? GOLD : WHITE, "%sYes", u->cursor == 1 ? "> " : "  ");
		text(16, 210, 0.45f, GREY, "D-pad: choose   A: confirm   B: cancel");
		break;
	}
	case SCR_ENDING:
		text(20, 60, 0.8f, GOLD, "You defeated Aghanim!");
		if (u->cursor == ENDING_HOLD_TICKS) text(20, 100, 0.5f, WHITE, "Press A to return to the title.");
		break;
	default: break;
	}
}

/* Draws part (sx, sy, sw, sh) of sprite `id` into the rectangle (dx, dy, dw, dh), on screen. */
static void image_part(int id, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh)
{
	sheet_part(g_sheet, id, sx, sy, sw, sh, dx, dy, dw, dh);
}

/* The arcade canvas of the original is 200x150; it is drawn at 1.5x in the middle of the top screen. */
#define ARC_K 1.5f
#define ARC_X ((TOP_W - 200 * ARC_K) / 2)
#define ARC_Y ((TOP_H - 150 * ARC_K) / 2)
static void arc_stretch(int id, float x, float y, float w, float h)
{
	if (!g_sheet || id < 0 || id >= (int)C2D_SpriteSheetCount(g_sheet)) return;
	C2D_Image img = C2D_SpriteSheetGetImage(g_sheet, id);
	C2D_DrawImageAt(img, floorf(ARC_X + x * ARC_K), floorf(ARC_Y + y * ARC_K), 0, NULL, w * ARC_K / img.subtex->width, h * ARC_K / img.subtex->height);
}
static void arc_text(float x, float y, u32 c, const char *fmt, int v) { text(ARC_X + x * ARC_K, ARC_Y + y * ARC_K, 0.5f, c, fmt, v); }
static void arc_rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(ARC_X + x * ARC_K, ARC_Y + y * ARC_K, 0, w * ARC_K, h * ARC_K, c); }

static void draw_slot(const Arcade *a, const Player *p)
{
	const Slot *s = &a->slot;
	const u32 blue = C2D_Color32(6, 106, 181, 255);
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, C2D_Color32(0, 0, 0, 255));
	arc_rect(0, 0, 200, 150, blue);
	for (int i = 0; i < 3; i++) {
		float px = 12 + i * 60;
		for (int j = 0; j < 26; j++) {
			float y = ((j + 1) % 26) * 32 - s->pos[i];
			if (y < -32) y += SLOT_PX;
			if (y > 64 || y <= -32) continue;
			arc_stretch(SPR_slot_sym_0 + slot_symbol(j * 2 + 1) - 1, px + 4, 60 + y, 48, 32);
		}
		arc_rect(px, 0, 56, 56, blue);
		arc_rect(px, 128, 56, 22, blue);
		/* the frame is a 9-slice with 4 px borders; its middle stays open for the reel */
		const int f = SPR_slot_reel;
		image_part(f, 0, 0, 4, 4, ARC_X + px * ARC_K, ARC_Y + 56 * ARC_K, 4 * ARC_K, 4 * ARC_K);
		image_part(f, 8, 0, 4, 4, ARC_X + (px + 52) * ARC_K, ARC_Y + 56 * ARC_K, 4 * ARC_K, 4 * ARC_K);
		image_part(f, 0, 8, 4, 4, ARC_X + px * ARC_K, ARC_Y + 124 * ARC_K, 4 * ARC_K, 4 * ARC_K);
		image_part(f, 8, 8, 4, 4, ARC_X + (px + 52) * ARC_K, ARC_Y + 124 * ARC_K, 4 * ARC_K, 4 * ARC_K);
		image_part(f, 4, 0, 4, 4, ARC_X + (px + 4) * ARC_K, ARC_Y + 56 * ARC_K, 48 * ARC_K, 4 * ARC_K);
		image_part(f, 4, 8, 4, 4, ARC_X + (px + 4) * ARC_K, ARC_Y + 124 * ARC_K, 48 * ARC_K, 4 * ARC_K);
		image_part(f, 0, 4, 4, 4, ARC_X + px * ARC_K, ARC_Y + 60 * ARC_K, 4 * ARC_K, 64 * ARC_K);
		image_part(f, 8, 4, 4, 4, ARC_X + (px + 52) * ARC_K, ARC_Y + 60 * ARC_K, 4 * ARC_K, 64 * ARC_K);
		arc_stretch(SPR_slot_shade, px + 4, 60, 48, 12);
		arc_stretch(SPR_slot_shade_flip, px + 4, 112, 48, 12);
	}
	static const int icons[6] = { SPR_slot_icon_cherry, SPR_slot_icon_plum, SPR_slot_icon_orange, SPR_slot_icon_bell, SPR_slot_icon_7, SPR_slot_icon_jackpot };
	static const int iw[6] = { 11, 11, 10, 11, 11, 13 }, ih[6] = { 9, 9, 9, 9, 9, 11 };
	static const float pos[6][2] = { { 16, 7 }, { 16, 20 }, { 75, 7 }, { 74, 20 }, { 134, 7 }, { 131, 19 } };
	static const float tx[6] = { 50, 50, 107, 107, 170, 170 };
	for (int i = 0; i < 6; i++) {
		arc_stretch(icons[i], pos[i][0], pos[i][1], iw[i] * 3, ih[i]);
		arc_text(tx[i], i % 2 == 0 ? 8 : 21, WHITE, "%dx", slot_multiplier(i + 1));
	}
	arc_stretch(SPR_slot_reelline, 68, 88, 4, 6);
	arc_stretch(SPR_slot_reelline, 128, 88, 4, 6);
	arc_text(5, 137, WHITE, "BALANCE:%d", p->rupees);
	arc_stretch(SPR_slot_btn_bet, 132, 135, 26, 11);
	arc_text(151, 138, C2D_Color32(0, 0, 0, 255), "%d", s->bet + 1);
	arc_stretch(SPR_slot_btn_spin, 162, 135, 26, 11);
	switch (s->status) {
	case SLOT_WELCOME: text_centered(ARC_X + 100 * ARC_K, ARC_Y + 36 * ARC_K, 0.55f, WHITE, "MOTHULA'S MONEY"); break;
	case SLOT_POOR: text_centered(ARC_X + 100 * ARC_K, ARC_Y + 40 * ARC_K, 0.5f, WHITE, "NOT ENOUGH RUPEES"); break;
	case SLOT_LUCK: text_centered(ARC_X + 100 * ARC_K, ARC_Y + 40 * ARC_K, 0.5f, WHITE, "GOOD LUCK"); break;
	case SLOT_WON: text_centered(ARC_X + 100 * ARC_K, ARC_Y + 40 * ARC_K, 0.5f, GOLD, "YOU WIN %d!", s->win_amount); break;
	case SLOT_LOST: text_centered(ARC_X + 100 * ARC_K, ARC_Y + 40 * ARC_K, 0.5f, WHITE, "GAME OVER"); break;
	}
}

static void draw_poker(const Arcade *a, const Player *p)
{
	const Poker *v = &a->poker;
	static const char *const names[] = { "", "Jacks or Better", "Two Pair", "Three of a Kind", "Straight", "Flush", "Full House", "Four of a Kind", "Straight Flush", "Royal Flush" };
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, C2D_Color32(15, 66, 55, 255));
	text_centered(200, 18, 0.75f, WHITE, "VIDEO POKER");
	text(28, 52, 0.48f, GOLD, "BALANCE %d     BET %d", p->rupees, v->bet + 1);
	if (v->paid || v->finished) for (int i = 0; i < 5; i++) {
		int card = v->hand[i]; float x = 28 + i * 70;
		if (v->paid && i == v->cursor) C2D_DrawRectSolid(x - 3, 87, 0, 56, 74, GOLD);
		image(SPR_poker_card_0 + card, x + 25, 124, 1.5f, false);
		if (v->held[i]) text(x + 4, 163, 0.4f, WHITE, "HELD");
	}
	if (v->poor) text_centered(200, 185, 0.5f, WHITE, "NOT ENOUGH RUPEES");
	else if (v->finished) text_centered(200, 185, 0.5f, GOLD, "%s  WIN %d", v->result ? names[v->result] : "NO WIN", v->win_amount);
	else if (!v->paid) text_centered(200, 185, 0.5f, WHITE, "JACKS OR BETTER");
}

static void draw_claw(const Arcade *a, const Player *p)
{
	const Claw *c = &a->claw;
	const float k = 5, mx = 140, my = 20;
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, C2D_Color32(40, 28, 60, 255));
	if (!g_sheet) return;
	C2D_Image body = C2D_SpriteSheetGetImage(g_sheet, SPR_claw_body);
	int win = CLAW_PRIZES - c->prizes;
	if (win < 0) win = 0;
	if (win > 5) win = 5;
	#define CLAW_DRAW(id, x, y, w, h) do { C2D_Image im_ = C2D_SpriteSheetGetImage(g_sheet, (id)); \
		C2D_DrawImageAt(im_, floorf(mx + (x) * k), floorf(my + (y) * k), 0, NULL, (w) * k / im_.subtex->width, (h) * k / im_.subtex->height); } while (0)
	CLAW_DRAW(SPR_claw_win_0 + win, 3, 14, 18, 13);
	float cx = 2 + c->x;
	CLAW_DRAW(SPR_claw_claw_0 + c->img, cx, 14, 9, 8 + c->y);
	if (c->win && (c->state == CLAW_RAISE || c->state == CLAW_SHOW)) CLAW_DRAW(SPR_claw_item, cx + 1.5f, 14 + c->y + 5 + c->drop_y, 6, 6);
	#undef CLAW_DRAW
	C2D_DrawImageAt(body, mx, my, 0, NULL, k, k);
	text(16, 20, 0.7f, WHITE, "Rupees %d", p->rupees);
	if (c->state == CLAW_PRIZE) {
		static const char *const PRIZE_TEXT[] = { "", "Food: 2 hearts restored", "A coupon", "A gemstone", "A kinstone", "Large magic: +32", "An orb", "A wish stone", "A heart container!" };
		text_centered(TOP_W / 2, 214, 0.6f, GOLD, "%s", PRIZE_TEXT[c->prize]);
	}
	if (c->win && c->state == CLAW_SHOW && !c->drop) text_centered(TOP_W / 2, 214, 0.6f, WHITE, "Got it!");
	if (!c->win && c->paid && c->state == CLAW_SHOW) text_centered(TOP_W / 2, 214, 0.6f, GREY, "Missed...");
}

static bool file_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

#ifdef DOI_SHOWCASE
/* Emulator check: start inside the first room of kind DOI_SHOWCASE with every tool, holding the item DOI_SELECT. */
static void showcase(Game *g)
{
	static Dungeon d;
	for (int level = 2; level <= DUN_LEVELS; level++) {
		if (level == 6) continue;
		for (uint32_t seed = 1; seed <= 200; seed++) {
			if (!dungeon_generate(&d, level, seed)) continue;
			for (int i = 0; i < d.nrooms; i++) {
				uint32_t seen[2] = { 0, 0 };
				if (d.rooms[i].kind != DOI_SHOWCASE || !game_restore(g, level, seed, d.rooms[i].gx, d.rooms[i].gy, seen)) continue;
				g->p.items = ITEM_ALL; g->p.quiver = 20; g->p.magic = 40; g->p.potions = 2; g->p.food[1] = 2; g->p.antidotes = 1; g->p.rupees = 80; g->p.sel = DOI_SELECT;
				g->p.maxhp = 3 * HP_HEART; g->p.hp = 5 * HP_HEART / 4; g->p.x = ROOM_W / 2; g->p.y = 150; g->p.dir = 0;
				return;
			}
		}
	}
}
#endif

#ifdef DOI_DARK
/* Emulator check of the dark rooms: the first room with a torch, All dark, the first torch lit; DOI_DARK 1 adds the Lamp, 2 looks for a lit room. */
static void dark_probe(Game *g)
{
	g->opt[GO_DARKNESS] = DOI_DARK == 2 ? 0 : 2;
	for (int level = 2; level <= DUN_LEVELS; level++) {
		if (level == 6) continue;
		for (uint32_t seed = 1; seed <= 60; seed++) {
			if (!game_start_level(g, level, seed)) continue;
			for (int cy = 0; cy < DUN_GRID; cy++)
				for (int cx = 0; cx < DUN_GRID; cx++) {
					uint32_t seen[2] = { 0, 0 };
					if (g->dun.map[cy][cx] < 0 || !game_restore(g, level, seed, cx, cy, seen)) continue;
					for (int y = 1; y < ROWS - 1; y++)
						for (int x = 1; x < COLS - 1; x++) {
							if (g->tiles[y][x] != 6 || (DOI_DARK == 2 && game_room_dark(g))) continue;
							g->intro = 0; g->fade = 0; g->name_show = false;
							g->torch[y][x] = TORCH_LIT;
							g->p.x = (float)(x * TILE + 8); g->p.y = (float)(y * TILE + 40);
							g->p.dir = 0;
							if (DOI_DARK == 1) g->p.items |= ITEM_LAMP;
							return;
						}
				}
		}
	}
}
#endif

/* A new adventure for the player in `slot`: outside the castle, with the character, bonus item and challenges of their last Start Game menu. */
static const char *start_new(Game *g, const Users *users, int slot)
{
	Setup setup;
	users_setup(&users->u[slot], &setup);
	game_begin_setup(g, &setup, (uint32_t)time(NULL));
	g->prisoner_fortunes = users->u[slot].prisoner_fortunes;
	const char *trace = DATA_DIR "/merchant-order.txt";
	const bool bad_trace = file_exists(trace) && (!keepers_load(&g->keeper_trace, trace) || !g->keeper_trace.count);
	load_character(g->character, g->p.tunic);
#ifdef DOI_SHOWCASE
	showcase(g);
#endif
	return bad_trace ? "No GameMaker merchant order could be imported." : "";
}

static void slot_path(int slot, char out[64]) { snprintf(out, 64, SAVE_PATH_FORMAT, slot); }

static uint8_t saved_slots(void)
{
	uint8_t mask = 0;
	char path[64];
	for (int i = 0; i < USER_COUNT; i++) {
		slot_path(i, path);
		if (file_exists(path)) mask |= (uint8_t)(1u << i);
	}
	return mask;
}

/* The run's counters go to the player's stats: when the adventure is saved, won or left. */
static void flush_stats(Ui *u, Game *g)
{
	if (u->slot < 0 || u->slot >= USER_COUNT || !u->users.u[u->slot].used) return;
	users_add_stats(&u->users, u->slot, g);
	users_save(&u->users, USERS_PATH);
}

#include "perf_probe.inc"

/* The fallback uses the system console, independent of GPU allocations. */
static int startup_error(const char *message)
{
	consoleInit(GFX_BOTTOM, NULL);
	printf("Dungeons of Infinity\n\n%s\n\nPress START to close.\n", message);
	while (aptMainLoop()) {
		hidScanInput(); if (hidKeysDown() & KEY_START) break;
		gfxFlushBuffers(); gfxSwapBuffers(); gspWaitForVBlank();
	}
	gfxExit(); return 1;
}

int main(void)
{
	gfxInitDefault();
	/* Multiple visible source cells, their light grids and the HUD share a frame. */
	if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2)) return startup_error("Not enough memory for graphics.");
	if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 3)) {
		C3D_Fini(); return startup_error("Not enough memory for drawing.");
	}
	C2D_Prepare();
	u8 model=255;
	if(R_SUCCEEDED(cfguInit())){
		if(R_SUCCEEDED(CFGU_GetSystemModel(&model))){
			g_hires_supported=model!=CFG_MODEL_2DS;
			g_stereo_supported=model!=CFG_MODEL_2DS && model!=CFG_MODEL_N2DSXL;
		}
		cfguExit();
	}
	if(!display_prepare(&g_display,false,false,g_hires_supported)){
		C2D_Fini();C3D_Fini();return startup_error("Not enough memory for the top screen.");
	}
	bool display_failed=false;
	C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	g_text = C2D_TextBufNew(2048);
	if (!bot || !g_text) {
		if (g_text) C2D_TextBufDelete(g_text);
		C2D_Fini(); C3D_Fini();
		return startup_error("Not enough memory for the screens.");
	}

	if (R_FAILED(romfsInit()) || !dungeon_load("romfs:/dungeons.bin") || !roomtpl_load("romfs:/roomtpl.bin")) {
		roomtpl_unload(); dungeon_unload(); romfsExit();
		C2D_TextBufDelete(g_text); C2D_Fini(); C3D_Fini();
		return startup_error("Cannot load the dungeon data.");
	}
	rooms_load("romfs:/rooms.bin"); /* optional legacy/demo rooms */
	audio_init();
	g_sheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
	g_front = C2D_SpriteSheetLoad("romfs:/gfx/front.t3x");
	g_outside = C2D_SpriteSheetLoad("romfs:/gfx/outside.t3x");
	g_drinks = C2D_SpriteSheetLoad("romfs:/gfx/drinks.t3x");
	g_dungeon_art = C2D_SpriteSheetLoad("romfs:/gfx/dungeon_art.t3x");
	if (!g_sheet || !g_front || !g_outside || !g_drinks || !g_dungeon_art) {
		if (g_sheet) C2D_SpriteSheetFree(g_sheet);
		if (g_front) C2D_SpriteSheetFree(g_front);
		if (g_outside) C2D_SpriteSheetFree(g_outside);
		if (g_drinks) C2D_SpriteSheetFree(g_drinks);
		if (g_dungeon_art) C2D_SpriteSheetFree(g_dungeon_art);
		audio_exit(); rooms_free(); roomtpl_unload(); dungeon_unload(); romfsExit();
		C2D_TextBufDelete(g_text); C2D_Fini(); C3D_Fini();
		return startup_error("Cannot load the game graphics.");
	}

	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	mkdir(DATA_DIR, 0777);
	memory_probe_begin(DATA_DIR "/memory-v60.log");
	static Game game;
	static Ui ui;
	Users users;
	users_load(&users, USERS_PATH);
	char slot0[64];
	slot_path(0, slot0);
	if (users_migrate_legacy(&users, LEGACY_SAVE_PATH, slot0)) users_save(&users, USERS_PATH);
#ifdef DOI_AUTOPLAY
	if (!users.u[0].used) users_register(&users, 0, "Link");
#endif
	ui_init(&ui, saved_slots());
#ifdef DOI_CREDITS
	ui.credits_timer = 2; /* debug: the credits roll straight away */
#endif
	ui.users = users;
	ui_settings_load(&ui, SETTINGS_PATH);
#ifdef DOI_DISPLAY_PROBE
	ui.widescreen = DOI_DISPLAY_PROBE;
#endif
	game_init(&game);
	weather_reset(&game, false);
	arcade_init(&ui.arc, (uint32_t)time(NULL));
	audio_set_volume(ui.sfx_vol, ui.music_vol);

	const char *notice = "";
	int jingle = 0; /* frames left of the boss-defeated fanfare before the level music returns */
	bool title_music = false; /* the title song starts partway through the intro */
	bool was_outside = false;
	Screen last = ui.screen;
#ifdef DOI_DIALOGUE
	start_new(&game, &ui.users, 0);
	if (DOI_DIALOGUE) for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) game.bush_alive[i] = false;
	ui.screen = SCR_PLAY; last = ui.screen;
#endif
#ifdef DOI_WALLMASTER
	start_new(&game, &ui.users, 0);
	game.opt[GO_WALLMASTER] = 1;
	game_start_level(&game, DOI_WALLMASTER, 7);
	game.intro = 0; game.fade = 0; game.name_show = false;
	game.p.maxhp = game.p.hp = 16 * HP_HEART;
	{ Input none = { 0, 0 }; game_step(&game, &none); }
	game.p.x = ROOM_W / 2; game.p.y = ROOM_H / 2;
	game.wm.spawn_wait = 40; /* debug: the hand comes at once */
	ui.screen = SCR_PLAY; last = ui.screen;
#endif
#ifdef DOI_MAP
	start_new(&game, &ui.users, 0);
	game_start_level(&game, 4, 11);
	game.intro = 0; game.fade = 0; game.name_show = false; game.dlg.active = false;
	game.has_map = true; game.has_compass = DOI_MAP >= 2;
	{
		int n = 0;
		for (int cy = 0; cy < DUN_GRID; cy++)
			for (int cx = 0; cx < DUN_GRID; cx++)
				if (game.dun.map[cy][cx] >= 0 && ++n % 3 == 0) game.seen[(cy * DUN_GRID + cx) / 32] |= 1u << ((cy * DUN_GRID + cx) % 32);
	}
	game.p.maxhp = game.p.hp = 8 * HP_HEART;
	{ Input none = { 0, 0 }; game_step(&game, &none); }
	if (DOI_MAP == 1) game.has_compass = false;
	ui.screen = SCR_PLAY; last = ui.screen;
#endif
#ifdef DOI_TUNIC
	start_new(&game, &ui.users, 0);
	for (uint32_t seed = 7; seed < 80; seed++)
		if (game_start_level(&game, 1, seed) && !game_room_dark(&game)) break;
	game.intro = 0; game.fade = 0; game.name_show = false; game.dlg.active = false;
	game.character = DOI_TCHAR; game.p.tunic = DOI_TUNIC;
	game.p.maxhp = game.p.hp = 8 * HP_HEART;
	ui.screen = SCR_PLAY; last = ui.screen;
#endif
#ifdef DOI_BEAM
	start_new(&game, &ui.users, 0);
	for (uint32_t seed = 7; seed < 80; seed++)
		if (game_start_level(&game, 1, seed) && !game_room_dark(&game)) break;
	game.intro = 0; game.fade = 0; game.name_show = false; game.dlg.active = false;
	game.p.maxhp = game.p.hp = 8 * HP_HEART; game.p.sword = BEAM_SWORD;
	ui.screen = SCR_PLAY; last = ui.screen;
#endif
#ifdef DOI_DARK
	start_new(&game, &ui.users, 0);
	dark_probe(&game);
	game.p.maxhp = game.p.hp = 8 * HP_HEART;
	ui.screen = SCR_PLAY; last = ui.screen;
#endif
#ifdef DOI_PRISON_PROBE
	start_new(&game,&ui.users,0);
	game_start_level(&game,3,1);
	for(int n=0;n<game.njails;n++){
		PrisonJail *j=&game.jails[n];
		if(j->type || j->id)continue;
		game.cx=j->cell%DUN_GRID;game.cy=j->cell/DUN_GRID;game_rebuild(&game);
		game.p.x=j->rect.x+j->walk_x;game.p.y=j->rect.y+50;
		game.p.dir=DIR_UP;game.p.lower_floor=j->lower;
		break;
	}
	for(int n=0;n<MAX_ENEMIES;n++)game.enemies[n].alive=false;
	game.p.items|=ITEM_LAMP;game.p.keys=3;
	game.intro=game.fade=game.auto_t=0;game.name_show=false;game.dlg.active=false;
	ui.screen=SCR_PLAY;last=ui.screen;
#endif
#ifdef DOI_NAV_PROBE
	start_new(&game,&ui.users,0);
	game_start_level(&game,5,96);game.cx=5;game.cy=5;game_rebuild(&game);
	game.p.x=144;game.p.y=130;game.p.lower_floor=true;
	game.intro=game.fade=game.auto_t=0;game.name_show=false;game.dlg.active=false;
	ui.screen=SCR_PLAY;last=ui.screen;
#endif
#ifdef DOI_CAMERA_PROBE
	start_new(&game,&ui.users,0);
	game_start_level(&game,10,123);game.cx=3;game.cy=2;game_rebuild(&game);
	game.p.x=232;game.p.y=248;game.p.lower_floor=false;
	game.intro=game.fade=game.auto_t=0;game.name_show=false;game.dlg.active=false;
	ui.widescreen=true;ui.screen=SCR_PLAY;last=ui.screen;
#endif
#ifdef DOI_MEMORY_PROBE
	start_new(&game,&ui.users,0);
#ifndef DOI_DISPLAY_PLAYBACK
	game_start_level(&game,1,1);
#else
	game.p.x=128;game.p.y=168; /* settled outside intro position for visual checks */
#endif
	game.intro=game.fade=game.auto_t=0;game.name_show=false;game.dlg.active=false;
	ui.screen=SCR_PLAY;last=ui.screen;
#endif

#ifdef DOI_ARCADE
	start_new(&game, &ui.users, 0);
	game.p.rupees = 500; ui.screen = DOI_ARCADE; last = ui.screen;
#endif

	while (aptMainLoop()) {
#ifdef DOI_PERF_PROBE
		perf_setup(&game,&ui);
#ifdef DOI_DISPLAY_PROBE
		if(perf_frame>=PERF_LIMIT)break;
#endif
#endif
#ifdef DOI_SEAM_PROBE
		seam_setup(&game,&ui);
#endif
		hidScanInput();
		ui.held = menu_held();
		uint32_t buttons = menu_buttons(&ui);
		HudTarget tapped = HUD_NONE;
		if ((buttons & UI_TOUCH) && (ui.screen == SCR_PLAY || ui.screen == SCR_MAP)) {
			touchPosition touch;
			hidTouchRead(&touch);
			tapped = ui_hud_touch(&ui, &game, touch.px, touch.py);
			if (tapped == HUD_INVENTORY) buttons |= UI_SELECT;
			else if (tapped == HUD_MAP) buttons |= UI_MAP;
			else if (tapped == HUD_PAUSE) buttons |= UI_START;
		}
		UiAction act = ui_step(&ui, &game, buttons);
		for (int i = 0; i < ui.arc.nsfx; i++) audio_play(ui.arc.sfx[i]);
		ui.arc.nsfx = 0;
		if (ui.title_events & TITLE_EV_RUPEE) audio_play(SFX_RUPEE);
		if (ui.title_events & TITLE_EV_KINSTONE) audio_play(SFX_KINSTONE);
		if (ui.title_events & TITLE_EV_MUSIC) title_music = true;
		if (ui.screen != SCR_TITLE) title_music = false;
		if (ui.front.sfx >= 0) { audio_play(ui.front.sfx); ui.front.sfx = -1; }
		if (ui.front.out & FRONT_USERS_DIRTY) users_save(&ui.users, USERS_PATH);
		if (ui.front.out & FRONT_DELETE_SAVE) {
			char path[64];
			slot_path(ui.front.delete_slot, path);
			remove(path);
			ui.saves &= (uint8_t)~(1u << ui.front.delete_slot);
		}
		ui.front.out = 0;
		switch (act) {
		case ACT_RESTART_AFTER_DEATH:
			flush_stats(&ui, &game);
			/* fall through */
		case ACT_NEW_GAME:
			jingle = 0;
			notice = start_new(&game, &ui.users, ui.slot);
			weather_reset(&game, true);
			audio_play(SFX_TEXT_DONE);
			audio_music(MUS_NONE);
			break;
		case ACT_CONTINUE: {
			char path[64];
			slot_path(ui.slot, path);
			game_begin(&game, 0, 0, (uint32_t)time(NULL));
			const bool loaded = save_read(&game, path);
			/* The original consumes the tent save on Continue. Do not let
			   a failed deletion turn a finished run into a repeatable retry. */
			if (loaded && remove(path) == 0) {
				game.prisoner_fortunes = ui.users.u[ui.slot].prisoner_fortunes;
				ui.saves &= (uint8_t)~(1u << ui.slot);
				jingle = 0;
				load_character(game.character, game.p.tunic);
				weather_reset(&game, false);
				audio_play(SFX_TEXT_DONE);
				audio_music(MUS_NONE);
				notice = "";
			} else {
				ui_to_title(&ui);
				notice = loaded ? "Could not consume the tent save." : "That save could not be read.";
			}
			break;
		}
		case ACT_TENT_SAVE: {
			char path[64];
			slot_path(ui.slot, path);
			flush_stats(&ui, &game);
			if (!save_write(&game, path)) {
				ui.saves &= (uint8_t)~(1u << ui.slot);
				ui.screen = SCR_TENT; ui.cursor = TENT_NO; notice = "Save failed.";
			} else {
				notice = "";
			}
			break;
		}
		case ACT_TO_TITLE: flush_stats(&ui, &game); notice = ""; break;
		case ACT_VOLUME: audio_set_volume(ui.sfx_vol, ui.music_vol); ui_settings_save(&ui, SETTINGS_PATH); break;
		case ACT_NEW_CYCLE: game_new_cycle(&game, (uint32_t)time(NULL)); break;
		case ACT_HUD: users_save(&ui.users, USERS_PATH); break;
		case ACT_MAP_OPEN: audio_play(SFX_PICKUP); break;
		case ACT_MAP_CLOSE: audio_play(SFX_THROW); break;
		case ACT_INVENTORY_USE: case ACT_SHOP_ANSWER: play_events(&game); break;
		case ACT_QUIT: flush_stats(&ui, &game); break;
		default: break;
		}
		if (act == ACT_QUIT) break;

		/* The frame a menu closes, its button press must not reach the game (B would swing the sword). */
		if (ui.screen == SCR_PLAY && last == SCR_PLAY) {
			Input in = read_input(&ui.keys);
#ifdef DOI_MEMORY_PROBE
			/* Exercise source cells and private neighbour builds deterministically. */
			static unsigned memory_frames;
			memory_frames++;
			ui.widescreen=(memory_frames/300)%2==0;
#ifdef DOI_DISPLAY_PLAYBACK
			if(memory_frames<1800)ui.widescreen=true;
#endif
#ifdef DOI_DISPLAY_PLAYBACK
			if(memory_frames==600){game_start_level(&game,1,1);game.intro=game.fade=game.auto_t=0;game.name_show=false;game.dlg.active=false;}
#endif
			if(memory_frames%1800==0){
				static const int levels[]={1,3,5,10,12};
				game_start_level(&game,levels[(memory_frames/1800)%5],1);
				game.intro=game.fade=game.auto_t=0;game.name_show=false;game.dlg.active=false;
			}
			if(!game.outside && game.play_ticks%90==0){
				static int visit;
				for(int k=0;k<CELLS;k++){
					int cell=visit++%CELLS;
					if(game.dun.map[cell/DUN_GRID][cell%DUN_GRID]<0)continue;
					game.cx=cell%DUN_GRID;game.cy=cell/DUN_GRID;game_rebuild(&game);break;
				}
			}
			in=(Input){0,0};
#ifdef DOI_DISPLAY_PLAYBACK
			if(game.outside)in.down=game.p.y>180?IN_UP:memory_frames%300<150?IN_UP:IN_DOWN;
#endif
			for(int i=0;i<MAX_ENEMIES;i++)game.enemies[i].alive=false;
			game.p.hurt=999;game.p.hp=game.p.maxhp;
#endif
#ifdef DOI_CAMERA_PROBE
			static bool camera_right=true;
			ui.widescreen=(game.play_ticks/360)%2==0;
			const float world_x=(game.cx-3)*256+game.p.x;
			if(world_x>400)camera_right=false;
			if(world_x<208)camera_right=true;
			in=(Input){camera_right?IN_RIGHT:IN_LEFT,0};
			for(int i=0;i<MAX_ENEMIES;i++)game.enemies[i].alive=false;
			game.p.hurt=999;game.p.hp=game.p.maxhp;
#endif
#ifdef DOI_NAV_PROBE
			static int nav_phase=-1;static bool nav_done,nav_walking;
			const int phase=game.play_ticks/180;
			if(phase!=nav_phase){nav_phase=phase;nav_done=false;nav_walking=false;}
			if(game.stair_dir)nav_walking=true;
			else if(nav_walking)nav_done=true;
			in=(Input){nav_done?0:phase%2?IN_UP:IN_DOWN,0};
			for(int n=0;n<MAX_ENEMIES;n++)game.enemies[n].alive=false;
			game.p.hurt=999;game.p.hp=game.p.maxhp;
#endif
#ifdef DOI_PRISON_PROBE
			static bool prison_probe_talk;
			if(!prison_probe_talk && game.play_ticks>=120)for(int i=0;i<game.njails;i++)if(prison_can_talk(&game,i)){
				in.pressed|=IN_ACTION;prison_probe_talk=true;break;
			}
#endif
			if (game.gem_trade_active) {
				in.pressed &= IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT;
				if (buttons & UI_OK) in.pressed |= IN_ACTION;
				if (buttons & (UI_BACK | UI_START)) in.pressed |= IN_PAUSE;
			}
			if (tapped == HUD_ITEM) in.pressed |= IN_CYCLE;
#ifdef DOI_DIALOGUE
			static unsigned slow;
			if (DOI_DIALOGUE == 0 && slow++ % 12) in = (Input){ 0, 0 }; /* one step in 12 draws, to see the intro walk */
			if (DOI_DIALOGUE != 0 || slow % 12 == 1)
#endif
#ifdef DOI_PERF_PROBE
			in=(Input){0};u64 step_start=svcGetSystemTick();
#endif
#ifndef DOI_SEAM_PROBE
			game_step(&game, &in);
#endif
#ifdef DOI_PERF_PROBE
			perf_step_ms=(svcGetSystemTick()-step_start)*1000.0/SYSCLOCK_ARM11;
#endif
			if (ui.slot >= 0 && ui.slot < USER_COUNT && ui.users.u[ui.slot].used &&
			    ui.users.u[ui.slot].prisoner_fortunes != game.prisoner_fortunes) {
				ui.users.u[ui.slot].prisoner_fortunes = game.prisoner_fortunes;
				users_save(&ui.users, USERS_PATH);
			}
#ifdef DOI_BEAM
			if (!game.beam.alive) game.beam = (Beam){ 128, 100, 0, 0, DIR_RIGHT, 6, -1, true, game.p.lower_floor }; /* debug: a beam hangs mid-room */
			if (game.beam.t % 40 == 39) game.beam.alive = false; /* and ends, to show the hit effect */
#endif
			weather_step(&game);
			if (game.death_tick == DEATH_RED_TICK) audio_play(SFX_DIE);
			if (game.reviving) {
				const int t = game.death_tick;
				if (t == REVIVE_RISE) audio_play(SFX_REVIVAL_PENDANT);
				if (t >= REVIVE_ORBIT && t < REVIVE_ORBIT + 90 && (t - REVIVE_ORBIT) % 14 == 1) audio_play(SFX_SWORD_BEAM);
				if (t == REVIVE_SHATTER) audio_play(SFX_BREAK);
				if (t == REVIVE_WHITE) audio_play(SFX_REVIVE);
			}
			if ((game.events & EV_BOSS_DIE) && game.level != DUN_LEVELS) jingle = 360;
			play_events(&game);
			if (game.won) { flush_stats(&ui, &game); ui.screen = SCR_ENDING; ui.cursor = 0; }
		} else if (ui.screen == SCR_PLAY) {
			read_input(&ui.keys);
		}
		last = ui.screen;
		if (game.outside && !was_outside) weather_reset(&game, false);
		was_outside = game.outside;

		const bool in_game = ui.screen != SCR_TITLE && ui.screen != SCR_FRONT && ui.screen != SCR_ENDING;
		int track;
		float gain = 1;
		if (ui.screen == SCR_TITLE && ui.credits_on) {
			const CreditsTrack ct = credits_track(&ui.credits, &gain);
			track = ct == CT_THEME ? MUS_CREDITS : ct == CT_TITLE && title_music ? MUS_TITLE : MUS_NONE;
		} else if (ui.screen == SCR_TITLE) track = title_music ? MUS_TITLE : MUS_NONE;
		else if (ui.screen == SCR_FRONT || ui.screen == SCR_GAME_OVER) track = MUS_MENU;
		else if (game.death_tick && ui.screen == SCR_PLAY) track = MUS_NONE;
		else if (ui.screen == SCR_ENDING) {
			track = MUS_ENDING;
			if (ui.cursor > ENDING_HOLD_TICKS) gain = 1 - (ui.cursor - ENDING_HOLD_TICKS) / (float)ENDING_FADE_TICKS;
		}
		else if (game.final_gate_tick) {
			track = game.final_gate_tick < 60 ? MUS_HALLWAY : MUS_CRYSTALS;
			if (game.final_gate_tick < 60) gain = 1 - game.final_gate_tick / 60.0f;
		} else if (game.win_timer) {
			const int age = FINAL_WIN_TICKS - game.win_timer;
			track = age >= 30 && age < 350 ? MUS_BOSS_DEFEATED : MUS_NONE;
		}
		else if (ui.screen == SCR_CLAW && ui.arc.claw.paid) track = MUS_CLAW;
		else if (game.boss.alive && game.boss.kind == BOSS_AGHANIM && game.boss.intro_phase == AG_INTRO_WAIT) track = MUS_HALLWAY;
		else if (game.boss.alive) track = game.boss.kind == BOSS_AGHANIM ? MUS_FINAL : MUS_BOSS;
		else if (jingle > 0) { track = MUS_BOSS_DEFEATED; jingle--; }
		else track = level_music(game.level);
		audio_music(track);
		audio_music_gain(game.chest.tick && game.chest.cursed ? 0 : gain);
		if (ui.screen == SCR_CLAW) { audio_loop_gain(1); audio_loop(ui.arc.claw.motor ? MUS_CLAW_MOTOR : MUS_NONE); }
		else if (in_game && !game.death_tick && game.rain > 0) { audio_loop_gain(game.rain); audio_loop(MUS_RAIN); }
		else if (ui.screen == SCR_PLAY && !game.death_tick && game_waterfall_gain(&game) > 0) { audio_loop_gain(game_waterfall_gain(&game)); audio_loop(MUS_WATERFALL); }
		else audio_loop_release();

		g_death_tick = ui.screen == SCR_PLAY && (!game.reviving || game.death_tick < REVIVE_HEAL) ? game.death_tick : 0;
		g_death_sprite = drinks_dead_0_0_0_idx + 3 * (game.character * (MAX_TUNIC + 1) + game.p.tunic);
		if (in_game) sync_character(&game);
#ifdef DOI_PERF_PROBE
		u64 prepare_start=svcGetSystemTick();
#endif
		camera_prepare(&game,&ui);
#ifdef DOI_SEAM_PROBE
		seam_cells(&game);
#endif
#ifdef DOI_PERF_PROBE
		perf_prepare_ms=(svcGetSystemTick()-prepare_start)*1000.0/SYSCLOCK_ARM11;
#endif
		g_stereo_scale = scene_camera.view.scale;
		g_stereo_strength = osGet3DSliderState();
#ifdef DOI_STEREO_PROBE
		g_stereo_strength = 1;
#endif
#ifdef DOI_PERF_PROBE
		g_stereo_strength=perf_stereo;
#endif
#ifdef DOI_SEAM_PROBE
		g_stereo_strength=(seam_frame/480)%2;
#endif
		const bool stereo_world = ui.screen != SCR_TITLE && ui.screen != SCR_FRONT && ui.screen != SCR_GAME_OVER &&
		    ui.screen != SCR_SLOT && ui.screen != SCR_POKER && ui.screen != SCR_CLAW && ui.screen != SCR_ENDING;
		/* Target deletion waits for the previous GPU work. Never change mode
		   or free a framebuffer inside an active C3D frame. */
		if(!display_prepare(&g_display,ui.hires_2d,
		    stereo_world && g_stereo_supported && g_stereo_strength>.01f,g_hires_supported)){
			display_failed=true;break;
		}
		const bool stereo=g_display.mode==DISPLAY_STEREO;
		g_screen_columns=g_display.mode==DISPLAY_HIRES?800:400;
		pixel_columns=g_screen_columns;g_strong_3d=ui.strong_3d;
		g_tick++; /* Animation time advances once, irrespective of eye count. */
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
#ifdef DOI_PERF_PROBE
		u64 draw_start=svcGetSystemTick();perf_flushes=0;
#endif
		C2D_TextBufClear(g_text);
		for (int eye = 0; eye < (stereo ? 2 : 1); eye++) {
		g_eye = stereo ? (eye ? 1 : -1) : 0; g_parallax = 0;
		C3D_RenderTarget *target = eye ? g_display.right : g_display.top;
		C2D_TargetClear(target, C2D_Color32(0, 0, 0, 255));
		C2D_SceneBegin(target);
#ifdef DOI_LINKSHEET
		draw_link_sheet(DOI_LINKSHEET);
#else
		if (ui.screen == SCR_TITLE) draw_title(&ui);
		else if (ui.screen == SCR_FRONT) draw_front(&ui);
		else if (ui.screen == SCR_GAME_OVER || (ui.screen == SCR_PLAY && !game.reviving && game.death_tick >= DEATH_TITLE_TICK))
			draw_game_over(game.death_tick - DEATH_TITLE_TICK);
		else if (ui.screen == SCR_SLOT) draw_slot(&ui.arc, &game.p);
		else if (ui.screen == SCR_POKER) draw_poker(&ui.arc, &game.p);
		else if (ui.screen == SCR_CLAW) draw_claw(&ui.arc, &game.p);
		else if (ui.screen == SCR_ENDING) {
			const LinkAnim *a = &LINK_ANIMS[LA_CARRYING][DIR_DOWN];
			if (!(g_chars && sheet_xf(g_chars, a->first, a->ox, a->oy, 128, 116, 1, 1, 0)))
				sprite_xf(SPR_COUNT + LINK_FRAMES[a->first], a->ox, a->oy, 128, 116, 1, 1, 0);
			sheet_xf(g_dungeon_art, ART_FINAL_START + 7, 13, 12, 128, 90, 1, 1, 0);
			text(107, 30, 0.68f, WHITE, "Thanks Link, you're");
			text(99, 48, 0.68f, WHITE, "the hero of Hyrule.");
			text(170, 132, 0.62f, WHITE, "Finally,");
			text(94, 150, 0.62f, WHITE, "peace returns to Hyrule.");
			text(167, 170, 0.62f, GOLD, "The End.");
			const unsigned seconds = game.win_ticks / 60;
			text(121, 205, 0.55f, WHITE, "Total time: %u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
			if (ui.cursor < 20) dim_top(255 - ui.cursor * 255 / 20);
			else if (ui.cursor > ENDING_HOLD_TICKS) dim_top((ui.cursor - ENDING_HOLD_TICKS) * 255 / ENDING_FADE_TICKS);
		} else {
			/* Uniform scaling preserves sprite proportions; the camera widens
			   the field of view. The physical top screen is 5:3. */
			if (ui.widescreen || scene_camera.fixed_camera) {
				C3D_Mtx view;
				Mtx_Identity(&view);
				view.r[0].x = view.r[1].y = scene_camera.view.scale;
				view.r[0].w = TOP_W * .5f * (1 - view.r[0].x);
				view.r[1].w = TOP_H * .5f * (1 - view.r[1].y);
				C2D_ViewRestore(&view);
			}
			draw_camera_world(&game);
#ifdef DOI_CAMERA_PROBE
			C2D_DrawRectSolid(4,4,0,8,8,WHITE);
			text(2,16,.35f,WHITE,"%s %.0f %.0f cell%d,%d",ui.widescreen?"Wide":"Native",scene_camera.view.x,scene_camera.view.y,game.cx,game.cy);
#endif
#ifdef DOI_NAV_PROBE
			text(2,2,.35f,WHITE,"Stairs %.1f %.1f floor%d flight%d",game.p.x,game.p.y+LINK_ORIGIN_Y,game.p.lower_floor,game.stair_dir);
#endif
#ifdef DOI_PRISON_PROBE
			text(2,2,.35f,WHITE,"Link %.1f %.1f dir%d lower%d",game.p.x,game.p.y,game.p.dir,game.p.lower_floor);
			for(int i=0;i<game.njails;i++)if(!game.jails[i].type && !game.jails[i].id){
				RtRect q;prison_rect(&game,i,&q);
				text(2,12,.35f,WHITE,"Pezo %.1f %d floor%d talk%d",q.x+game.jails[i].walk_x,q.y+8,game.jails[i].lower,prison_can_talk(&game,i));break;
			}
#endif
			const float viewport_x=BASE_OX+(VIEW_W-scene_camera.view.w)*.5f;
			const float viewport_y=BASE_OY+(VIEW_H-scene_camera.view.h)*.5f;
			g_camx=game.cx*ROOM_W-scene_camera.view.x+(VIEW_W-scene_camera.view.w)*.5f;
			g_camy=game.cy*ROOM_H-scene_camera.view.y+(VIEW_H-scene_camera.view.h)*.5f;
			if(scene_camera.fixed_camera || game.outside || game.level<=0){
				g_camx=(VIEW_W-scene_camera.view.w)*.5f-scene_camera.view.x;
				g_camy=(VIEW_H-scene_camera.view.h)*.5f-scene_camera.view.y;
			}
			if (ui.screen == SCR_PLAY && game.death_tick > DEATH_WAIT_TICKS) {
				const int age = game.death_tick;
				if (age >= DEATH_RED_TICK && age < DEATH_BLACK_TICK + 29) {
					const int alpha = age > DEATH_BLACK_TICK ? (age - DEATH_BLACK_TICK) * 255 / 29 : 0;
					C2D_DrawRectSolid(viewport_x, viewport_y, 0, scene_camera.view.w, scene_camera.view.h, C2D_Color32(198, 0, 0, 255));
					depth_set(stereo_link_plane(&game));
					draw_link(&game.p, game.p.x, game.p.y + LINK_ORIGIN_Y, 1);
					depth_set(0);
					if (alpha) dim_top(alpha);
				} else if (age < DEATH_RED_TICK) dim_top((age - DEATH_WAIT_TICKS) * 255 / 29);
			}
			if (ui.screen == SCR_PLAY && game.reviving && game.death_tick >= DEATH_TITLE_TICK) {
				const int t = game.death_tick;
				const float x = game.p.x + 4, y = game.p.y - 5;
				if (t < REVIVE_HEAL) {
					dim_top(255);
					g_revival_glow = t >= REVIVE_ORBIT && t < REVIVE_ORBIT + 90;
					depth_set(stereo_link_plane(&game));
					draw_link(&game.p, game.p.x, game.p.y + LINK_ORIGIN_Y, 1);
					g_revival_glow = false;
					if (t >= REVIVE_RISE && t < REVIVE_SHATTER) {
						const float height = fminf(16, (t - REVIVE_RISE) * 0.15f);
						sprite(SPR_collect_pendant_3, x, y - height);
						for (int i = 0; i < 3; i++) {
							const int age = (t - REVIVE_RISE) - i * 15;
							if (age < 0) continue;
							const int phase = age % 45, serial = age / 45 * 3 + i;
							if (phase < 20) sprite(SPR_COUNT + drinks_sSparkle_0_idx + phase / 5,
							    x + (serial * 7 % 11) - 6, y - height - 3 - (serial * 5 % 9));
						}
					}
					if (t >= REVIVE_ORBIT && t < REVIVE_ORBIT + 90)
						for (int i = 0; i < 4; i++) {
							const float a = ((t - REVIVE_ORBIT) * 45 + i * 15) * 0.0174532925f;
							const int beam = ((t - REVIVE_ORBIT) / 8 & 1) ? SPR_beam_b_0 : SPR_beam_a_0;
							sprite(beam + i, x + 16 * cosf(a), y - 16 * sinf(a));
						}
					if (t >= REVIVE_SHATTER && t < REVIVE_SHATTER + 32)
						sprite(SPR_COUNT + drinks_sPotExplosion_0_idx + (t - REVIVE_SHATTER) / 4, x - 1, y - 23);
				}
				depth_set(0);
				if (t >= REVIVE_WHITE) {
					const int white = t < REVIVE_HEAL ? t - REVIVE_WHITE : REVIVE_END - t;
					C2D_DrawRectSolid(viewport_x, viewport_y, 0, scene_camera.view.w, scene_camera.view.h,
					    C2D_Color32(255, 255, 255, white * 255 / 125));
				}
			}
			g_camx=g_camy=0;
			C2D_ViewReset(); /* Interface keeps its physical size while the world zooms. */
#ifdef DOI_SEAM_PROBE
			text(2,2,.4f,WHITE,"%s %s",ui.widescreen?"Wide":"Native",stereo?"3D":"2D");
#endif
			const float screen_w=scene_camera.fixed_camera?scene_camera.view.w*scene_camera.view.scale:(ui.widescreen?400:VIEW_W);
			const float screen_h=scene_camera.fixed_camera?scene_camera.view.h*scene_camera.view.scale:(ui.widescreen?225:VIEW_H);
			if(ui.crt)crt_overlay(screen_w,screen_h);
			draw_level_name(&game);
			draw_dialogue(&game.dlg);
			if (ui.screen == SCR_MAP) draw_map(&game, &ui);
			else if (ui.screen != SCR_PLAY) dim_top(90);
			if (game.win_timer > 0 && FINAL_WIN_TICKS - game.win_timer > 350) {
				const int fade = FINAL_WIN_TICKS - game.win_timer - 350;
				dim_top(fade < 223 ? fade * 255 / 223 : 255);
			}
			if (game.final_gate_tick) for (int i = 0; i < 3; i++) {
				const int hit = game.final_gate_tick - FINAL_GATE_FIRST_ATTACK - i * FINAL_GATE_ATTACK_GAP - FINAL_GATE_FLIGHT;
				if (hit >= 0 && hit < 40)
					C2D_DrawRectSolid((TOP_W-screen_w)*.5f,(TOP_H-screen_h)*.5f,0,screen_w,screen_h,C2D_Color32(255,255,255,(20-abs(hit-20))*9));
			}
			C2D_ViewReset();
			if(scene_camera.fixed_camera){
				const float left=(TOP_W-screen_w)*.5f,top=(TOP_H-screen_h)*.5f;
				C2D_DrawRectSolid(0,0,0,left,TOP_H,C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(TOP_W-left,0,0,left,TOP_H,C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(0,0,0,TOP_W,top,C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(0,TOP_H-top,0,TOP_W,top,C2D_Color32(0,0,0,255));
			}else if (ui.widescreen) {
				const float bar = (TOP_H - TOP_W * 9.0f / 16) * .5f;
				C2D_DrawRectSolid(0, 0, 0, TOP_W, bar, C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(0, TOP_H - bar, 0, TOP_W, bar, C2D_Color32(0,0,0,255));
			} else {
				C2D_DrawRectSolid(0,0,0,BASE_OX,TOP_H,C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(TOP_W-BASE_OX,0,0,BASE_OX,TOP_H,C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(0,0,0,TOP_W,BASE_OY,C2D_Color32(0,0,0,255));
				C2D_DrawRectSolid(0,TOP_H-BASE_OY,0,TOP_W,BASE_OY,C2D_Color32(0,0,0,255));
			}
		}
#endif
		depth_set(0);
		} /* top eyes */
		g_eye = 0; g_parallax = 0;
		C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
		C2D_SceneBegin(bot);
		if (ui.screen == SCR_PLAY || ui.screen == SCR_MAP) draw_hud(&game, &ui);
		else draw_menu(&ui, &game, notice);
#ifdef DOI_PERF_PROBE
		perf_draw_ms=(svcGetSystemTick()-draw_start)*1000.0/SYSCLOCK_ARM11;
#endif
		C3D_FrameEnd(0);
#ifdef DOI_PERF_PROBE
		perf_record(&game);
#endif
		memory_probe_frame(&game,C3D_GetCmdBufUsage());
	}

	/* Deleting a linked target waits for the last asynchronous GPU frame.
	   Only then may character sheets and the other referenced atlases go. */
	display_release(&g_display);
	load_character(0, 0);
	if (g_sheet) C2D_SpriteSheetFree(g_sheet);
	if (g_front) C2D_SpriteSheetFree(g_front);
	if (g_outside) C2D_SpriteSheetFree(g_outside);
	if (g_drinks) C2D_SpriteSheetFree(g_drinks);
	if (g_dungeon_art) C2D_SpriteSheetFree(g_dungeon_art);
	audio_exit();
	rooms_free();
	dungeon_unload();
	roomtpl_unload();
	romfsExit();
	C2D_TextBufDelete(g_text);
	C2D_Fini();
	C3D_Fini();
	if(display_failed)return startup_error("Not enough memory to restore the display.");
	gfxExit();
	return 0;
}
