#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>
#include "dungeon.h"
#include "roomtpl.h"
#include "combat.h"
#include "outside.h"
#include "dialogue.h"
#include "setup.h"
#include "wallmaster.h"
#include "curse.h"
#include "light.h"
#include "gem_rewards.h"
#include "masks.h"
#include "village_quest.h"
#include "keepers.h"

#define ROOM_W 256
#define ROOM_H 256
#define VIEW_W 256
#define VIEW_H 224
#define OUTSIDE_VIEW_H 224
#define FINAL_GATE_FIRST_ATTACK 640
#define FINAL_GATE_FLIGHT 42
#define FINAL_GATE_ATTACK_GAP 102
#define FINAL_GATE_TICKS (FINAL_GATE_FIRST_ATTACK + 2 * FINAL_GATE_ATTACK_GAP + FINAL_GATE_FLIGHT + 40)
#define FINAL_WIN_TICKS 613
#define DEATH_WAIT_TICKS 40
#define DEATH_RED_TICK (DEATH_WAIT_TICKS + 29)
#define DEATH_BLACK_TICK (DEATH_RED_TICK + 72 + 9 + 60)
#define DEATH_TITLE_TICK (DEATH_BLACK_TICK + 29)
#define REVIVE_RISE (DEATH_TITLE_TICK + 40)
#define REVIVE_ORBIT (REVIVE_RISE + 107 + 60)
#define REVIVE_SHATTER (REVIVE_ORBIT + 90 + 60)
#define REVIVE_WHITE (REVIVE_SHATTER + 80)
#define REVIVE_HEAL (REVIVE_WHITE + 125)
#define REVIVE_END (REVIVE_HEAL + 125)
#define DEATH_MENU_TICK (DEATH_TITLE_TICK + 125)
#define TILE 16
/* Runtime terrain cells (the other values are listed at Game.tiles). */
enum { TILE_WATER = 12, TILE_SPIKES = 13, TILE_HOLE = 14, TILE_SWITCH = 15, TILE_CARPET = 16, TILE_MONUMENT = 17, TILE_CRYSTAL = 18, TILE_RED_UP = 19, TILE_RED_DOWN = 20, TILE_BLUE_UP = 21, TILE_BLUE_DOWN = 22, TILE_MOVE_LEFT = 23, TILE_MOVE_RIGHT = 24, TILE_MOVE_UP = 25, TILE_MOVE_DOWN = 26, TILE_WATERFALL = 27, TILE_VILLAGE_HOUSE = 28, TILE_FURNITURE_FIRST = 29, TILE_FURNITURE_LAST = 41, TILE_QUEST_BUSH = 42, TILE_BRIDGE_H_TOP = 43, TILE_BRIDGE_H_BOTTOM = 44, TILE_BRIDGE_V_LEFT = 45, TILE_BRIDGE_V_RIGHT = 46, TILE_BRIDGE_H_SEAM = 47, TILE_ROD_CHARGER = 48, TILE_KINSTONE = 49, TILE_KINSTONE_CHEST_0 = 53, TILE_KINSTONE_CHEST_1 = 54, TILE_KEY_CHEST = 55, TILE_WARP_LANDING = 56, TILE_LARGE_CHEST = 57, TILE_RAIL = 58, TILE_ALTAR_CHEST = 59, TILE_CHEST_OPEN, TILE_KEY_CHEST_OPEN, TILE_LARGE_CHEST_OPEN };
#define OPENED_KEY_ALTAR (5u << 4)
enum { LOOTED_KINSTONE_FUSED = 4, LOOTED_KINSTONE_LEFT = 8, LOOTED_KINSTONE_RIGHT = 16, LOOTED_OBJECTIVE_KEY = 32, LOOTED_FINAL_GATE = 64, LOOTED_KEY_RELEASED = 128 };
#define COLS (ROOM_W / TILE)
#define ROWS (ROOM_H / TILE)
#define ENEMIES_BASE 8 /* the most enemies a room holds; the Enemies option allows up to four times as many */
#define MAX_ENEMIES (ENEMIES_BASE * 4)
#define MAX_ACTORS (MAX_ENEMIES * 4) /* four cells share one live room population */
#define MAX_PICKUPS 32
#define SECRET_ROOM_SLOTS 25 /* the full 5 by 5 rupee pattern */
#define SECRET_KINSTONE_SITES 4
#define MAX_BOMBS 3
#define MAX_SHOTS 16
#define MAX_ARROWS 9 /* enough space for three simultaneous Spread Bow volleys */
#define MAX_QUIVER 80 /* with the arrow quiver; 40 without it */
#define MAX_MAGIC 64 /* the original's magic bar: a small refill gives 4, a large one 32 */
#define MAX_POTIONS 3
#define ROD_COST 4 /* oRodCharger.MagicCost */
#define HOOK_RANGE 80
#define SHOP_ITEMS 12 /* one screen can have several counters */
#define MAX_SHOP_SITES 4
#define MAX_FIXED_CHESTS 8
#define MINE_STORE_COUNT 3
#define VILLAGE_ELDER_GIFT (1u << 15) /* saved separately from the shop slots in this cell */
#define MAX_HP (16 * HP_HEART)
#define START_HP (4 * HP_HEART)
#define HURT_TICKS 80 /* HitFlashingLength: Link cannot be hurt again for this long */
#define MAX_RUPEES 9999
#define MAX_KEYS 9
#define MAX_BOMB_STOCK 20
#define CHEST_RUPEES 20
#define CELLS (DUN_GRID * DUN_GRID)
#define PRISONER_FORTUNE_COUNT 19
#define PRISONER_FORTUNE_MASK ((1u << PRISONER_FORTUNE_COUNT) - 1u)

/* The seven challenges of the original's "Enable Challenges" menu, bits of Game.challenges (global.Challenges). */
enum {
	CH_LOW_HEALTH = 1, /* at most 5 heart containers */
	CH_TINY_INVENTORY = 2, /* bags no longer turn up: the chests, shops and claw prizes that held one give rupees or nothing */
	CH_TOUGH = 4, /* enemies hit 1.5 times harder and are one energy index tougher */
	CH_NO_MAP = 8, /* the map is never shown */
	CH_DARK = 16, /* no lights, no lamps */
	CH_NO_SHOPS = 32, /* no shop sells anything */
	CH_CURSES = 64, /* curses strike far more often (curse_chest_chance) */
	CH_ALL = 127
};
/* The bonus item of "Start Game" (global.StartingGear). */
enum { BONUS_NONE, BONUS_RUPEES, BONUS_BAG, BONUS_HEALTH, BONUS_SHIELD, BONUS_ROD, BONUS_ORBS, BONUS_POTION, BONUS_COUNT };
/* The counters of the Stats window (global.StatsToAdd), gathered per run and added to the player's record. */
enum { GS_PLAYED, GS_WON, GS_DEATHS, GS_KILLS, GS_RUPEES, GS_TREASURES, GS_COUNT };
#define LOW_HEALTH_HEARTS 5

enum { ITEM_BOOMERANG = 1, ITEM_BOW = 2, ITEM_HOOKSHOT = 4, ITEM_ROD = 8, ITEM_LAMP = 16, ITEM_ARROW_QUIVER = 32, ITEM_BOMB_BAG = 64, ITEM_CAPE = 128, ITEM_GEM_BAG = 256, ITEM_MASTER_KEY = 512, ITEM_MOON_PEARL = 1024, ITEM_ALL = 127, ITEM_VALID_MASK = 2047 }; /* bits of Player.items; the Lamp is passive */
#define SODA_FLAVORS 27
#define COUPON_TYPES 6
const char *game_coupon_name(int variant);
const char *game_soda_name(int flavor);
enum { USE_BOMB, USE_BOOMERANG, USE_BOW, USE_HOOKSHOT, USE_ROD, USE_POTION, USE_FOOD, USE_ANTIDOTE, USE_RING, USE_CAPE, USE_ORB, USE_SODA, USE_COUPON, USE_COUNT };
/* The original's 52 individually stackable foods (including the Golden Egg). */
#define FOOD_COUNT 52
#define FOOD_GOLDEN_EGG 51
#define MAX_FOOD 99
const char *game_food_name(int variant);
int game_food_hearts(int variant);
int game_food_pick(int group, uint32_t roll);
#define MAX_SWORD 5
#define MAX_SHIELD 4
#define MAX_GLOVE 3
#define MAX_TUNIC 3 /* the original's tunic indexes 0 green .. 3 yellow (Index_Max of class 46); each is one defense point */
#define MAX_BAG 5 /* accepted in existing saves */
#define MAX_INVENTORY_BAG_LEVEL 2
#define FOOD_BASE_HEARTS 2
/* Legacy untyped gem stock and other claw prize classes without a use. */
enum { LOOT_COUPON, LOOT_GEM, LOOT_KINSTONE, LOOT_ORB, LOOT_WISH, LOOT_COUNT };
#define MAX_LOOT 99
/* What the last chest, pickup or locked door told the player; shown for `got_timer` frames. */
enum {
	GOT_NONE, GOT_RUPEES, GOT_BOMBS, GOT_KEY, GOT_MAP, GOT_BOOMERANG, GOT_HEALTH, GOT_CONTAINER, GOT_NEED_KEY,
	GOT_ARROWS, GOT_BOW, GOT_HOOKSHOT, GOT_ROD, GOT_POTION, GOT_COMPASS,
	GOT_POOR, GOT_OWNED, GOT_FULL, GOT_SECRET, GOT_FAIRY, GOT_ZORA, GOT_FOOD, GOT_BAG, GOT_ANTIDOTE, GOT_LAMP, GOT_TUNIC, GOT_SWORD, GOT_SHIELD, GOT_GLOVE, GOT_STOPWATCH, GOT_GEM, GOT_PENDANT, GOT_MAGIC, GOT_ARROW_QUIVER, GOT_BOMB_BAG, GOT_RING, GOT_CAPE, GOT_ORB, GOT_ROD_VARIANT, GOT_GEM_BAG, GOT_KINSTONE, GOT_MASTER_KEY, GOT_SODA, GOT_COUPON, GOT_MOON_PEARL, GOT_ROYAL_KEY, GOT_SWITCH_DOOR, GOT_SEALED_DOOR, GOT_COUNT
};

#define INVENTORY_SLOT_COUNT 38
#define KINSTONE_TYPES 4
#define KINSTONE_UNTYPED KINSTONE_TYPES
typedef struct { int32_t item_class, item_index, amount, enabled; } InventorySlot;

/* Original inventory layout and slot selection; item types are the source game's 1..5 values. */
int inventory_columns(int bag_level, bool extra_start);
int inventory_capacity(int bag_level, bool extra_start);
int inventory_find_slot(const InventorySlot *slots, int bag_level, bool extra_start, bool gem_bag, int item_class, int item_index, int item_type);

typedef struct {
	float x, y; int dir; int hp, maxhp; int swing; int hurt; int rupees; float kx, ky;
	bool lower_floor;
	InventorySlot inventory[INVENTORY_SLOT_COUNT]; /* physical inventory cells */
	int equipped_cell; /* physical inventory index + 1, or zero for a legacy selection */
	bool extra_start_slots;
	int bounce; /* ticks left of LinkBounceBack: the hurt state, in which Link keeps the velocity (kx, ky) and cannot be steered */
	int sword; /* -1 absent, 0 basic .. 5 master */
	int shield, tunic, glove; /* shield and glove count from 0 for "none": 1 wooden .. 4 golden, 1 leather .. 3 super-duper */
	int keys, bombs, sel; uint32_t items; int quiver, magic, potions;
	uint32_t stolen_items; /* temporary unusable inventory categories, never saved */
	uint32_t rings; int ring_kind; int orbs[3], orb_kind; uint32_t rod_owned; int rod_kind, rod_charges[6]; bool cape_on; int cape_tick;
	int potion_extra[3], potion_kind; /* magic, combined, milk; kind 0 health, 1 magic, 2 combined, 3 milk */
	int loot[LOOT_COUNT]; /* legacy untyped gems remain in LOOT_GEM */
	VillageQuest quest; /* unique village quest items and completed trades */
	int gems[GEM_TYPES]; /* identified gems; no assumptions about legacy stock */
	uint32_t pendants; /* bitset, the eight original pendant identities */
	int antidotes; /* the original's antidote (potion class, index 3): drunk only while cursed, it lifts the curse */
	int bag; /* bags found: each opens one more slot for usable items (Inventory_MaxSlots_Useable) */
	int food[FOOD_COUNT]; /* meals in stock by original sprite/item index */
	int curse_atk, curse_def; /* points the curse takes off ATTACK() and DEFENSE() */
	int anim; /* ticks spent walking, drives the walk cycle */
	int push; /* ticks spent walking into an obstacle; the push pose starts after PUSH_DELAY */
	int state, st; /* PS_*, and the ticks left in it */
	bool carry; /* holding an object overhead */
	int carry_pot_drop; /* forced contents of a lifted altar pot */
	int carry_orb; /* 0: pot or bomb; 1..3: orb variant */
	int shock; /* ticks left of ShockLink: Link is frozen, then hit from (shock_x, shock_y) */
	float shock_x, shock_y, shock_hearts;
	int sword_mode, sword_t, sword_dir; /* SM_*: the ready sword and the charged spin of src/gml/gameplay/sword.gml, its ticks and the facing it keeps */
	float sword_vx, sword_vy; /* the velocity the last charging tick set; the spin keeps drifting with it */
	int use; /* ticks left of the item animation (the original's states 13, 14 and 16); only the Wall Master reads it: the shot itself is not delayed and Link is not held */
} Player;
enum { PS_FREE, PS_LIFT, PS_THROW };
enum { SM_NONE, SM_CHARGE, SM_SPIN };
#define CHARGE_TICKS 48 /* NovaSwordCharge: ticks the button is held, after the swing, before a release spins */
#define SPIN_TICKS 16 /* NovaSwordSpinTicks: the spin lasts this long and turns Link every 4 ticks */
#define SPIN_LEVEL 2 /* SwordLevel(2): the Long sword is the first that charges */
#define PUSH_DELAY 24
#define LIFT_TICKS 22 /* the pick-up animation: 6 frames at 16 per second */
#define THROW_TICKS 15 /* the throw animation: 3 frames at 12 per second */
#define BOW_TICKS 11 /* the bow animation: 6 frames at 32 per second */
#define BOOMERANG_TICKS 22 /* the boomerang animation: 3 frames at 8 per second */
#define ROD_TICKS 18 /* the rod animation: 5 frames at 16 per second */
#define SWING_TICKS 14 /* the sword animation has 14 frames at one per tick */
#define LINK_ORIGIN_Y 4 /* Link's sprite origin (his feet) sits this far below the position */
/* The swing frame (0..13), or -1 when not swinging; the blade only hurts during frames 2 to 9. */
#define SWING_FRAME(p) ((p)->swing > 0 ? SWING_TICKS - (p)->swing : (p)->sword_mode != SM_NONE ? 6 : -1)
#define SWING_HITTING(p) (((p)->swing >= 5 && (p)->swing <= 12) || (p)->sword_mode != SM_NONE)
typedef struct { float x, y, z, vz; int dir; bool alive; int orb, pot_drop; bool lower; } Thrown;
#define MAX_ORB_WAVES 4
typedef struct { float x, y; int age, kind; bool alive; bool lower; } OrbWave;
#define MAX_ROOM_EFFECTS 32
enum { FX_KYAMERON_SPARK, FX_KYAMERON_BURST, FX_MEDALLION_FIRE, FX_MEDALLION_BLAST, FX_GURU_POOF };
typedef struct { float x, y; uint8_t age, life, kind; bool lower; } RoomEffect;
typedef struct { float x, y; int target, wait, dir; bool initialized; } VillageWalker;
enum { EN_OCTOROK, EN_KEESE, EN_ROPE, EN_ZOL, EN_RAT, EN_SOLDIER, EN_CRAB, EN_HOARDER, EN_POPO, EN_GIBDO, EN_BUZZ, EN_ROPA, EN_TEKTITE, EN_HARDHAT, EN_SNAP, EN_POE, EN_MINIMOLDORM, EN_BLOB, EN_BARI, EN_ARMOS, EN_LEEVER, EN_WIZZROBE, EN_KODONGO, EN_HELMASAUR, EN_EYEGORE, EN_GELDMAN, EN_GORIYA, EN_ZAZAK, EN_ZIRRO, EN_BUBBLE, EN_SKELETON, EN_HINOX, EN_ADVANCED, EN_MACE, EN_PIKIT, EN_CANNON, EN_MEDUSA, EN_BEAMOS, EN_SPIKEBLOCK, EN_HOVER, EN_KYAMERON_EMITTER, EN_KYAMERON_MOVING, EN_ROLLING_SPIKE, EN_GURU_BAR, EN_GURU, EN_COUNT };
enum { EN_CHICKEN = EN_COUNT }; /* village animal; no spawn weight or pack cost */
/* The original's enemy states (oEnemy.State), kept under their own numbers. */
enum { ES_SLEEP = 0, ES_WAKE = 1, ES_STOP = 2, ES_WALK = 3, ES_RUN = 4, ES_JUMP = 5, ES_SHOOT = 7, ES_HIDE = 8, ES_ALERT = 9, ES_KNOCK = 10, ES_PUSH = 11, ES_STUN = 13, ES_SHOCK = 14, ES_FROZEN = 15, ES_BURN = 16 };
enum { ES_CHICKEN_THROW = 18 };
/* An enemy's x and y are the centre of its mask (the masks are centred); `z` lifts it (keese in flight, a jumping zol) and its mask and sprite follow. */
typedef struct {
	float x, y, vx, vy, z, vz, energy, hx, hy, angle, attack;
	float target_angle, speed; /* steering */
	float body_x, body_y, tail_x, tail_y; /* small Moldorm segments */
	float mx, my; /* Zol: the direction it hops in */
	bool alive, hit, hit_allowed, stun_after, land, slarok, can_fly, wall_x, wall_y, variant, electric, stopwatch;
	int type, state, dir, base_index; /* dir: 0 up, 1 down, 2 left, 3 right */
	int look; /* Zol: 1 or -1, the way its sprite is mirrored */
	int hit_class; /* WC_* of the hit waiting to be resolved */
	int alarm[5]; /* ticks until Alarm 0..4 fires, 0 when it is off; frozen while the enemy is knocked back or stunned */
	int count, angdir, mouth, frame, age; /* shots or hops left, keese turn direction, octorok mouth frame, zol sprite frame, ticks lived */
	int ktime, stun, burn, lock; /* knockback ticks, stun ticks, burn ticks, hit lockout ticks */
	int weapon, head, color; /* advanced soldier equipment */
	float reach; /* mace orbit radius / Pikit tongue */
	Mask dynamic_mask; /* rolling spikes: dimensions from the room template */
	float track_min, track_max; /* moving spike block's permitted centres along its axis */
	int stolen, stolen_kind, stolen_item, stolen_slot; /* Pikit: slot index + 1, or 0 when no slot is represented yet */
	bool stolen_unit; /* a single unit was removed from the reserved slot and stock */
	int held; /* DROP_* or HELD_KEY the enemy carries, or DROP_NONE */
	bool lower;
	uint8_t origin_cell; /* source cell + 1 for persistent defeat state */
	uint8_t spawn_id; /* 1-based slot in the original population of this screen */
} Enemy;
/* EnemyDataInit: how tough an enemy is, how hard it hits, whether it can carry the level's key (SpecialItem) or a drop (Item),
   what each weapon class does to it, and where its drops come from. */
typedef struct { int energy_index; float attack; int pack, from; bool special, item; float effects[WC_COUNT]; } EnemyDef;
const EnemyDef *game_enemy_def(int type);
int enemy_base_energy_index(const Enemy *e);
enum { STOLEN_RUPEES, STOLEN_BOMBS, STOLEN_ARROWS, STOLEN_ITEM };
#define HELD_OBJECTIVE_KEY 101
#define HELD_KEY 100 /* Enemy.held: the key the original hangs on one enemy as the level's special item */
#define ENEMY_HIT_TICKS 20 /* KnockBackTimeLen */
#define ENEMY_DEATH_TICKS 8 /* the poof after the knockback ends */
#define ENEMY_STUN_TICKS 240 /* StunTime */
#define ENEMY_BURN_TICKS 80 /* the fire counter */
enum { PICK_RUPEE, PICK_HEART, PICK_KEY, PICK_BOMBS, PICK_CONTAINER, PICK_ARROWS, PICK_MAGIC, PICK_FOOD, PICK_STOPWATCH, PICK_GEM, PICK_FAIRY, PICK_INVENTORY, PICK_KINSTONE, PICK_OBJECTIVE_KEY, PICK_REWARD }; /* a food pickup's `amount` is its class */
typedef struct { float x, y; int kind, life; bool alive; int amount; bool lower; } Pickup; /* amount: rupees, hearts (eighths), bombs, arrows or magic it gives */
typedef struct { float x, y; int fuse, blast; bool alive; float z, vz, vx, vy; bool lower; } Bomb; /* blast counts down once the fuse is out */
typedef struct { float x, y; int dir, travelled; bool alive, back; bool lower; } Boomerang;
/* kind is PROJ_*, dmg in hearts; `knock` and `ticks` are LinkHit's speed and time. `style` 0 is an enemy's own shot, the others a boss's
   (1 Lanmola's rock, 2 Aghanim's energy ball, 3 his blue ball); those are not cut by the sword, which does not cut projectiles in the original. */
typedef struct { float x, y, vx, vy; bool alive; int kind; float dmg, knock; int ticks, style; float z, vz; int life; bool lower; } Shot;
enum { SHOT_RED_BOMB_BLAST = 9 };
typedef struct { float x, y, vx, vy; int life; bool alive, fire; int rod_index; bool lower; } Arrow; /* bow arrows and fire rod flames */
/* oSwordBeam: the master sword's beam, one at a time. `t` counts the ticks since it left the blade (it hits from tick BEAM_ARM_TICKS),
   `wall` the ticks left once it touched a wall (-1 before), as oProjectile's alarm 10 waits two before it is destroyed. */
typedef struct { float x, y, vx, vy; int dir, t, wall; bool alive; bool lower; } Beam;
typedef struct { float x, y; int t; bool alive; bool lower; } BeamHit; /* oSwordBeamHit, where a beam ended */
#define BEAM_HITS 2
#define BEAM_SPEED 4.5f
#define BEAM_SWORD 5 /* SwordLevel(5): only the master sword sends one, and only with every heart full */
#define BEAM_ARM_TICKS 5 /* the first tick it hurts or is stopped: alarm 0 grants AllowCollision four ticks after it is made */
#define BEAM_WALL_TICKS 2 /* oProjectile's alarm 10: the beam flies on this long after it touches a wall */
#define BEAM_SOUND_TICKS 14 /* BeamSoundDelay */
#define BEAM_COLOUR_TICKS 8 /* BeamColorDelay */
#define BEAM_HIT_TICKS 10 /* sSwordBeamHit: four frames at 24 a second */
enum { HOOK_IDLE, HOOK_OUT, HOOK_BACK, HOOK_PULL };
typedef struct { float x, y; int dir, len, mode; bool lower; } Hook;
typedef struct { uint8_t cls, variant; uint16_t amount; } Reward;
#define MAX_GROUND_REWARDS 128
typedef struct { Reward item; uint8_t x, y, cell, lower; } GroundReward;
typedef struct { Reward item; uint16_t price, cursed_price; } ShopOffer;
#define REWARD_CLASSES 49
typedef struct { RtRect rect; uint8_t first, count; bool lower; } ShopSite;
#define CHEST_RISE_TICKS 32
#define CHEST_HOLD_TICKS 60
#define CHEST_CURSE_TICKS 120 /* 28 source frames at 14 fps */
typedef struct { Reward item; float x, y; uint32_t salt; uint8_t tick; bool lower, cursed, bought; } ChestReveal;
typedef struct { RtRect rect; bool lower; } FixedChest;
typedef struct { int what, price; bool sold, lower; float x, y; Reward item; } ShopItem;

enum { BOSS_NONE, BOSS_ARMOS, BOSS_LANMOLA, BOSS_MOLDORM, BOSS_AGHANIM };
enum { AG_INTRO_NONE, AG_INTRO_WAIT, AG_INTRO_FIRST_LINE, AG_INTRO_REACH, AG_INTRO_BAG, AG_INTRO_SHIELD, AG_INTRO_BLAST, AG_INTRO_LAST_LINE };
#define BOSS_PIECES 24 /* Lanmola: three worms of eight sections */
#define BOSS_ALARMS 8
#define BOSS_HISTORY 49 /* Moldorm's trail of head positions, one per tick */
#define BOSS_BOMBS 6
#define ARMOS_AY 13 /* the mask's distance above the instance origin, from the sprite's origin */
#define AGHANIM_AY 14
/* One knight of Armos, one section of a Lanmola worm, or a part of Moldorm. Armos and Aghanim keep the original's instance origin in
   (x, y) and draw their masks AY pixels above it; the others are centred. z lifts the piece. */
typedef struct {
	float x, y, vx, vy, z, vz, wx, wy, angle, energy, time, hx, hy;
	int state, ktime, lock, boom, role, worm;
	bool alive;
} BossPiece;
enum { RB_FALL, RB_LAND, RB_CARRIED, RB_THROWN };
typedef struct { float x, y, z, vz; int dir, fuse, blast, state; bool alive; } RedBomb; /* Aghanim's bomb: it can be lifted and thrown back */
enum { WORM_WAIT, WORM_DIRT1, WORM_DIRT2, WORM_LIVE, WORM_DYING, WORM_GONE };
typedef struct {
	float energy, x, y, vx, vy, angle;
	int phase, timer, flash, path, spawned, delay;
} Worm;
typedef struct {
	int kind, state;
	bool alive;
	int alarm[BOSS_ALARMS]; /* ticks until Alarm 0..7 fires, 0 when it is off */
	BossPiece pc[BOSS_PIECES];
	int count; /* pieces in use */
	float z, vz, energy, max_energy; /* Armos controller height; Moldorm's and Aghanim's Energy */
	/* Armos */
	int pattern, shake, shake_dir, left, last;
	float radius, lx, ly;
	bool shrink, expand, jump, stomp;
	/* Lanmola */
	Worm worm[3];
	int worms_left;
	float hx, hy;
	/* Moldorm */
	float hist[BOSS_HISTORY][2], dir;
	int dirv, speed_index, death, finals;
	bool hunt;
	/* Aghanim */
	float x, y, mx, my; /* the origin; mx, my the knock's velocity */
	int script, bomb_script, dir_code, charge_hand, blackball, cell, target, bomb_index, bomb_pos[6], flash;
	int charge_len, charge_t; /* the charge takes charge_len ticks; charge_t of them are done */
	int intro_phase, intro_timer;
	float bag_x, bag_y, bag_v;
	bool disarmed; /* Link has no sword during this encounter */
	bool grav, next; /* next: the script runs its next step this tick (ScriptNext) */
	RedBomb bombs[BOSS_BOMBS];
	int carry; /* 1 + the red bomb Link holds, 0 for none */
} Boss;

/* The Save Tent covers 2x2 tiles at the middle of its room. */
enum { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };
#define TORCH_LIT 255
#define LIGHT_FLICKERS 4
enum { WL_NONE, WL_OFF, WL_LIT };
#define TENT_X 10
#define TENT_Y 2

#define MAX_INTERIOR_STAIRS 12
#define MAX_BRIDGES 8
typedef struct {
	float x, y, moved;
	int dir;
	bool present, moving, done;
} PushSwitch;

#define WALL_STEP 8
#define WALL_COLS (ROOM_W / WALL_STEP)
#define WALL_ROWS (ROOM_H / WALL_STEP)
#define WALL_ART_PIECES 96

typedef struct {
	PushSwitch push;
	RtRect altar; /* optional source platform with a south stair opening */
	bool altar_lower;
	uint8_t altar_row_x, altar_row_y, altar_row_count;
	char altar_row[5];
	uint8_t outline[2][WALL_ROWS][WALL_COLS]; /* source art tile + 1; zero is empty */
	uint8_t exterior[WALL_ROWS][WALL_COLS];
	bool exact_outline, exact_lower;
	int target_x, target_y; /* the arrow switch's 10px hit box */
	bool has_target, target, target_lower;
	uint8_t beneath[ROWS][COLS]; /* terrain covered by a bridge, preserved on the lower floor */
	RtRect bridges[MAX_BRIDGES];
	int nbridges;
	uint8_t solid[2][WALL_ROWS][WALL_COLS]; /* precise, floor-specific invisible source walls */
	uint8_t rail_floor[2][ROWS][COLS]; /* quadrant presence on each floor */
	uint8_t rails[ROWS][COLS]; /* 2-bit art for each 8-pixel quadrant */
	uint8_t lower[ROWS][COLS]; /* four 8-pixel quadrants in each 16-pixel cell */
	RtRect stairs[MAX_INTERIOR_STAIRS];
	int nstairs;
	bool has_rails, has_solids, split_floor;
} RoomRelief;

/* Cam_InitTransitionRoom: the camera scrolls to the next cell while Link walks on by himself. `side` is the edge he left through;
   the cell is already the new one, and (p->x, p->y) follow the walk in the new cell's own coordinates. */
typedef struct {
	bool active;
	int side, t, dur;
	int shutter_pos; /* the receiving switch door, temporarily open until Link is inside */
	float dist, speed; /* the span of a rendered cell and Link's pace in pixels a tick */
	float sx, sy; /* Link's position in the old cell when the scroll began */
	float camera_from_x, camera_from_y, camera_to_x, camera_to_y;
	uint8_t old[ROWS][COLS]; /* the cell being left, which the scroll still shows */
	DunSide old_edges[4];
	int old_secret[4];
	RoomRelief old_relief;
	bool old_lower;
	uint8_t old_torches[ROWS][COLS];
	bool old_chest_lower[ROWS][COLS];
	int from; /* its `room` outside the dungeon, where the screens are drawn rather than tiled */
} Transition;

typedef struct { uint8_t x, y, type_floor, held; uint32_t rng; } EnemyStart;
typedef struct {
	uint32_t defeated, placement_rng, after_wall_rng;
	uint8_t count, initialized, wall_defeated;
	EnemyStart start[MAX_ENEMIES], wall;
} EnemyRoster;

/* The source models contain at most five jail candidates per grid cell. */
#define MAX_PRISON_JAILS (CELLS * 5)
typedef struct {
	RtRect rect;
	uint8_t cell, room, type, id, line, opened, lower, frame, unlock_ticks;
	int16_t timer;
	int8_t dir;
	float walk_x, image;
	uint32_t rng;
} PrisonJail;

typedef struct {int8_t x,y,color;} KinstoneSite;
#include "room_state.h"

typedef struct {
	uint8_t tiles[ROWS][COLS]; /* 0 floor, 1 wall, 2 stairs, 3 warp pad, 4 obstacle, 5 pot, 6 torch, 7 chest, 8 locked door, 9 sealed stairs, 10 Zora pond, 11 Save Tent, 12 water, 13 spikes, 14 hole */
	Transition trans;
	DunSide edges[4];
	int secret_edge[4];
	RoomRelief relief;
	int stair_dir; /* local staircase auto-walk direction + 1, or 0 */
	float stair_start_x, stair_start_y; /* restore the entry if a flight becomes blocked */
	int stair_arrival; /* fade-in after descending to another level */
	bool stair_lower; /* destination floor */
	bool stair_origin; /* restore this floor if the flight becomes blocked */
	float stair_end;
	int auto_t; /* ticks Link still walks on by himself after a scroll */
	Enemy enemies[MAX_ACTORS];
	EnemyRoster enemy_roster[CELLS];
	uint16_t death_tick;
	bool reviving, swordless, sword_left;
	uint32_t prisoner_fortunes; /* profile-wide set of fortunes already read */
	Pickup pickups[MAX_PICKUPS];
 uint8_t pickup_origin[MAX_PICKUPS]; /* progression source cell + 1, independent of world position */
	Bomb bombs[MAX_BOMBS];
	Boomerang boomerang;
	Shot shots[MAX_SHOTS];
	int carry_shot; /* Hinox bomb held or being lifted, index + 1 */
	int carry_bomb; /* player bomb held or being lifted, index + 1 */
	int carry_chicken; /* village animal held or being lifted, index + 1 */
	bool chicken_throw_anim;
	bool hinox_throw_anim;
	Arrow arrows[MAX_ARROWS];
	Beam beam;
	BeamHit beam_hit[BEAM_HITS];
	Hook hook;
	Thrown thrown; /* the pot or orb Link threw */
	OrbWave orb_waves[MAX_ORB_WAVES];
	RoomEffect effects[MAX_ROOM_EFFECTS];
	int medallion_tick, shake_ticks;
	int powder_tick, powder_dir;
	float powder_x, powder_y;
	bool powder_lower, powder_hit;
	float shake_amount;
	uint32_t medallion_rng;
	Boss boss;
	uint32_t rng;
	Player p;
	int room;
	/* Dungeon mode (level > 0): one screen per grid cell of `dun`. Level 0 is the castle approach: `room` 0 is its north screen, 1 the south one. */
	Dungeon dun;
	RtChoice room_models[DUN_MAX_ROOMS];
	uint8_t rolling_cell[DUN_MAX_ROOMS], guru_cell[DUN_MAX_ROOMS]; /* grid cell + 1, or 0 */
	RtRect pezo_jail;
	RtRect prisoner_jails[CELLS];
	uint8_t prisoner_id[CELLS], prisoner_lines[CELLS];
	uint8_t pezo_cell; /* grid cell + 1, or 0 */
	bool pezo_lower;
	PrisonJail jails[MAX_PRISON_JAILS];
	uint16_t njails, prison_talking;
	uint8_t jail_view_cell;
	uint16_t njails_visible, jail_visible[MAX_PRISON_JAILS];
	uint8_t chicken_eggs[CELLS]; /* one bit per template chicken that has laid its egg */
	uint8_t egg_drop[MAX_PICKUPS]; /* source chicken + 1 until the egg is collected */
	int level, cx, cy;
	uint32_t seed;
	int tmpl; /* template of the current level, -1 when it follows from the seed */
	uint32_t seq_seed; /* per-player shuffle of every template class (the original's DungeonSeq) */
	int32_t seq_pos[6]; /* dungeons already drawn from each class */
	uint32_t seen[2]; /* bit (y * 8 + x) set once a cell has been visited */
	/* Per-level progress: reset when a level starts, stored in the save. */
	uint16_t unlocked_doors[CELLS][4]; /* source room-door index, independent of height */
	uint8_t opened[CELLS]; /* low bits: doors; high nibble: push direction + 1 or the key altar marker */
	uint8_t looted[CELLS]; /* bit 0: chest looted; bit 1: its floor switch or room door switch was activated */
	uint16_t sold[CELLS]; /* bit per shop slot already bought */
	uint8_t fixed_chest_open[CELLS];
	uint32_t key_chest_open[2]; /* unlike a key dropped by a pot or enemy */
	uint8_t keeper[CELLS][MAX_SHOP_SITES];
	KeeperTrace keeper_trace;
	uint8_t keeper_round[DUN_LEVELS + 1];
	bool keeper_justin_used;
	ChestReveal chest;
	ShopOffer stock[CELLS][SHOP_ITEMS];
	ShopSite shops[MAX_SHOP_SITES];
	FixedChest fixed_chests[MAX_FIXED_CHESTS];
	RtRect mine_store[MINE_STORE_COUNT];
	bool mine_store_lower[MINE_STORE_COUNT];
	RtRect miner_keeper;
	bool miner_keeper_lower;
	uint8_t nshops, nfixed_chests, shop_pending; /* pending offer index + 1 */
	uint8_t reward_limit[REWARD_CLASSES];
	GroundReward ground_rewards[MAX_GROUND_REWARDS]; /* unclaimed chest contents for this level */
	uint8_t ground_delay[MAX_GROUND_REWARDS]; /* pickup grace period in the active room */
	uint32_t secret_room_taken[CELLS]; /* collected template rewards, by position */
	uint8_t guru_cleared[CELLS]; /* the extinguished orbit stays gone on re-entry */
	uint32_t secret_room_live;
	uint8_t altar_looted[CELLS]; /* one bit per secondary pot or chest in the altar row */
	bool has_map, has_compass, boss_dead, container_taken;
	bool tent; /* the player is in the Save Tent that follows `level`, the only place the game can be saved */
	bool tent_ask; /* raised when A is pressed against the tent; the menu clears it and asks whether to save */
	int fairy_timer;
	int charger_delay;
	bool warp_lock;
	int got, got_timer, got_index;
	bool gem_trade_active; int gem_trade_cursor, gem_trade_first;
	Reward zora_reward;
	int zora_tick;
	int kinstone_x, kinstone_y, kinstone_color, kinstone_timer;
	bool kinstone_offer, soda_offer;
	uint16_t kinstone_taken[CELLS]; /* three bits per source site: fused, left chest, right chest */
	KinstoneSite kinstone_sites[SECRET_KINSTONE_SITES];
	int nkinstone_sites, kinstone_active;
	bool kinstone_lower;
	float fall_x, fall_y; int fall_timer; bool fall_valid, fall_lower;
	int key_x, key_y, key_safe_x, key_safe_y, key_pot_x, key_pot_y;
	bool key_lower;
	int switch_x, switch_y, switch_chest_x, switch_chest_y; bool switch_door; uint8_t nswitch_torches, switch_torches[4]; bool crystal_blue; int crystal_cooldown, pearl_gate;
	int win_timer, final_gate_tick;
	bool won; /* the final boss is down; the caller shows the ending and starts a new cycle */
	uint32_t events; /* EV_* bits raised by game_step; the caller reads and clears them */
	uint8_t challenges; /* CH_* */
	uint8_t opt[GO_COUNT]; /* the graded challenges (GO_*), see setup.h */
	uint8_t character; /* which of the nine Link sprites the run plays */
	uint8_t bonus; /* BONUS_*: the item the run began with, kept so a death outside starts over with it */
	uint32_t play_ticks; /* steps of play since the run began, for the best time */
	uint32_t win_ticks; /* play_ticks at the win, until the player's record has taken it */
	uint32_t stats[GS_COUNT]; /* what the run gathered since the record last took it */
	/* The castle approach, which a new adventure begins in (level 0 with `outside` set): the bushes still standing and the gate. */
	bool outside;
	bool bush_alive[OUTSIDE_BUSH_MAX];
	bool door_open, no_bombs_told;
	bool entrance_told; /* the entrance wall's message is out, and stays so until Link steps back from it (AllowCastleEntranceWallCollide, inverted) */
	int frog_line; /* DialogueIndex of the Frog: the line it says next */
	int door_time; /* ticks since the blast, for the gate's animation */
	/* oIntro and the HUD's level name: Link walks up out of the dark for INTRO_WALK ticks while `fade` (DarkScreenAlpha) drops to 0. */
	int intro;
	float fade;
	/* The rain's gain: oIntro starts the loop at RAIN_GAIN, the first stairs down fade it out over a second and level 1 brings it back, deeper stairs end it. */
	float rain, rain_goal, rain_rate;
	/* ShowLevelName: the alpha climbs from -3 by 0.05 a tick, holds for NAME_HOLD ticks at 1, then falls back and hides. */
	bool name_show, name_hold;
	float name_alpha;
	int name_dir, name_timer;
	VillageWalker village_walkers[4]; /* transient village path state; no save format change */
	uint8_t village_dialogue[64]; /* per-NPC conversation index, reset on entering a level */
	uint8_t village_machine; /* cabinet requested by an interaction, not saved */
	uint8_t village_pending; /* response transition after the dialogue closes */
	uint8_t quest_actor, quest_npc, quest_phase; /* transient conversation state, actor + 1 */
	bool quest_offer;
	Dialogue dlg; /* the open message box, which freezes the game */
	Curse curse; /* the curse Link carries, if any */
	Wallmaster wm; /* the Wall Master challenge's hand, which game_step creates and removes by itself */
	/* The room's lights. torch: 0 unlit, 1..TORCH_RAMP while Link's fire spreads, TORCH_LIT once lit. torch_on: the torches Link lit, kept per cell. */
	uint8_t torch[ROWS][COLS];
	uint8_t torch_on[DUN_GRID * DUN_GRID][ROWS * COLS / 8];
	uint8_t wlight[4]; /* the wall light on each side: WL_NONE, WL_OFF or WL_LIT */
	Flicker flick[1 + LIGHT_FLICKERS]; /* 0 is Link's lamp, the others the torches' */
	bool room_invalid; /* failed final geometry validation: never enter silently */
	RoomRuntime room_runtime; /* transient; never serialized */
} Game;

/* Build a neighbouring cell of the same room for display/collision queries.
   All mutations, including RNG and exploration, stay in the supplied copy. */
bool game_view_cell(const Game *g, int cx, int cy, Game *view);
void game_scene_copy(Game *dst,const Game *src);
void game_scene_actors(const Game *g,Game *view);
void game_scene_shift(Game *g,float dx,float dy,bool player);
void game_room_bounds(const Game *g,float *l,float *t,float *r,float *b);
bool game_room_contains(const Game *g,float x,float y,float inset);
bool game_finalize_routes(Game *g);

enum {
	EV_SWORD = 1 << 0, EV_HIT = 1 << 1, EV_KILL = 1 << 2, EV_HURT = 1 << 3, EV_RUPEE = 1 << 4, EV_BREAK = 1 << 5,
	EV_CHEST = 1 << 6, EV_DIE = 1 << 7, EV_STAIRS = 1 << 8, EV_HEART = 1 << 9, EV_KEY = 1 << 10, EV_UNLOCK = 1 << 11,
	EV_LOCKED = 1 << 12, EV_BOMB_DROP = 1 << 13, EV_BOMB_BLOW = 1 << 14, EV_BOOMERANG = 1 << 15, EV_BOSS_HIT = 1 << 16,
	EV_BOSS_DIE = 1 << 17, EV_ITEM = 1 << 18, EV_CONTAINER = 1 << 19, EV_ERROR = 1 << 20, EV_WARP = 1 << 21,
	EV_SECRET = 1 << 22, EV_ARROW = 1 << 23, EV_FIRE = 1 << 24, EV_HOOK = 1 << 25, EV_CLINK = 1 << 26, EV_TEXT = 1 << 27, EV_TEXT_DONE = 1 << 28, EV_BEAM = 1 << 29, EV_KINSTONE = 1 << 30,
};
#define EV_POWDER (UINT32_C(1) << 31)

typedef struct { uint32_t down, pressed; } Input;
enum { IN_UP = 1, IN_DOWN = 2, IN_LEFT = 4, IN_RIGHT = 8, IN_SWORD = 16, IN_ACTION = 32, IN_PAUSE = 64, IN_ITEM = 128, IN_CYCLE = 256, IN_STRAFE = 512 };

int game_village_npc_pose(const Game *g, int index, float *x, float *y, int *dir, bool *walking);
void game_init(Game *g);
#define INTRO_WALK 40 /* Link_SetAutoMove(0, -1, WalkSpeed, 40): ticks of walking, at 1.5 pixels, up from below the screen */
#define INTRO_DIST (1.5f * INTRO_WALK)
#define INTRO_FADE 0.075f
#define RAIN_GAIN 0.3f /* Sound_Rain's gain: Intro_ShowLink's 0.7 runs before the sound exists, on the handle of the last run, so it never applies */
#define RAIN_FADE 60 /* the 1000 ms audio_sound_gain ramp of Link's stairs down */
#define RAIN_RETURN 12 /* the 200 ms ramp of Dungeon_InitLevel's level 1 */
#define OUTSIDE_START_X 128 /* the South room's template (128, 468) is where oIntro's walk ends */
#define OUTSIDE_START_Y 200 /* Link's feet, 4 below the position, rest at 468 less the 264 the last screen starts at */
#define NAME_HOLD 120
#define NO_MORE_BOMBS_TEXT \
	"What!? You ran out of bombs? Your one job was to get into the castle using all these free bombs. If you couldn't figure that out, " \
	"how will you defeat Agahnim? Well I guess you're stuck now, start a new game and try again Einstein."
/* DungeonNames[level] of the original, "" for a level it does not name. */
const char *game_level_name(int level);

/* Starts a new adventure outside the castle with the bonus item (BONUS_*) and challenges (CH_*) picked in the Start Game menu.
   `seed` drives the level generator and the drops. game_init, by contrast, leaves the blank placeholder room the tests build on. */
void game_begin(Game *g, int bonus, uint8_t challenges, uint32_t seed);
/* The same with the whole setup: the graded challenges (start hearts, caps, prices, darkness...) and the character too. */
void game_begin_setup(Game *g, const Setup *setup, uint32_t seed);
/* Heart containers a run begins with, in eighths of a heart. */
int game_start_hp(const Game *g);
/* Maximum of rupees the wallet holds. */
int game_rupee_cap(const Game *g);
/* The Max defense option's cap on the armor points that reduce a hit. */
int game_defense_cap(const Game *g);
/* Whether the next tunic is out of reach: all four are owned, or AttackOrDefenseTooHigh holds the defense back at this depth. */
bool game_tunic_blocked(const Game *g);
bool game_equipment_blocked(const Game *g, int what);
/* Challenges[2] or Curse_Check(12): enemies hit 1.5 times harder and sit one energy index higher, once even when both are on. */
bool game_tough(const Game *g);
/* The No Map toggle or option: the dungeon map stays unavailable. */
bool game_no_map(const Game *g);
/* NormalLinkState of oGame_Step_1, with the checks that go beside it (no message box, no room transition, not the final boss): whether the Map and the Inventory may open. */
bool game_can_open_menu(const Game *g);
/* Lighting_GetRoomStatus for the screen Link stands in, and for any cell of the level. */
bool game_room_dark(const Game *g);
bool game_cell_dark(const Game *g, int cx, int cy);
/* Challenges[4]: the Pitch Black toggle or the Darkness option's No lights. No wall light, torch or lamp then. */
bool game_no_lights(const Game *g);
/* Every light of the current screen in room pixels, Link's own first; the count. In a lit room the shader does nothing, so none. */
int game_lights(const Game *g, LightSet *out);
/* The same for the cell Link left while the camera scrolls: its torches and wall lights, in that cell's own pixels. */
int game_old_lights(const Game *g, LightSet *out);
/* What to draw on a screen's torches and wall fixtures: the torch at (x, y) is 0 unlit, TORCH_LIT or a number while it catches; the wall
   lights are WL_* for top, right, bottom, left. `old` asks for the cell a scroll is leaving. */
int game_torch_state(const Game *g, bool old, int x, int y);
void game_wall_lights(const Game *g, bool old, uint8_t out[4]);
/* Puts a game that was saved before the outside existed (level 0) back at its start, with what it carried. */
void game_restart_outside(Game *g);
/* Health containers the player may own (16, the Max hearts option, 5 with the Low Health challenge at most), in eighths of a heart. */
int game_max_hp(const Game *g);
/* Enemy_CheckEnergyIndex: the Tough Enemies challenge moves an enemy one index up the table, never past 13. */
int game_energy_index(const Game *g, int index);
void game_enter_room(Game *g, int room);
/* Generates `level` from `seed` and places the player at its entrance. */
bool game_start_level(Game *g, int level, uint32_t seed);
/* True when a Save Tent stands between `level` and the next one (before the original's levels 4, 6, 8, 10 and 12). */
bool game_tent_after(int level);
/* Moves the player into the Save Tent that follows the current level. */
bool game_start_tent(Game *g);
/* Rebuilds a saved dungeon position; false when the values do not describe a valid cell. */
bool game_restore(Game *g, int level, uint32_t seed, int cx, int cy, const uint32_t seen[2]);
bool game_cell_seen(const Game *g, int cx, int cy);
/* Rebuilds the current screen from the stored level state; call after editing it (the save loader does). */
void game_rebuild(Game *g);
/* True while a locked door that nothing has opened yet remains in the level. */
bool game_locks_left(const Game *g);
/* First level of a new cycle after the ending; keeps hearts, rupees and items. */
bool game_new_cycle(Game *g, uint32_t seed);
void game_step(Game *g, const Input *in);
/* True when the player owns the item of inventory slot USE_*; potions need a bottle's worth in stock. */
bool game_item_owned(const Player *p, int use);
/* Stock of the shop in the current cell (SHOP_ITEMS entries); false when the cell is not a shop. */
bool game_shop(const Game *g, ShopItem out[SHOP_ITEMS]);
int game_reward_kind(Reward item);
bool game_chest_tile(int tile);
bool game_chest_holding(const Game *g);
bool game_chest_floor(const Game *g, int x, int y);
bool game_ground_reward_valid(GroundReward drop);
bool game_shop_offer_valid(ShopOffer offer);
void game_shop_answer(Game *g, bool accept);
/* ROOM_* of the current cell, ROOM_NORMAL outside the dungeon. */
int game_room_kind(const Game *g);
void prison_plan(Game *g);
bool game_routes_valid(Game *g);
bool game_repair_routes(Game *g);
bool prison_rect(const Game *g, int index, RtRect *rect);
bool prison_rect_at(const Game *g, int index, int cx, int cy, RtRect *rect);
bool prison_can_talk(const Game *g, int index);
bool prison_reserved(const Game *g, float x, float y, bool lower);
bool prison_wall(const Game *g, float x, float y, bool lower);
void prison_enter(Game *g);
void prison_step(Game *g);
bool prison_unlock(Game *g);
bool game_zora_reachable(const Game *g);
/* Level that follows `level` in the dungeon cycle; skips layouts that cannot be completed yet. */
int game_next_level(int level);
/* The Levels[] entry of EnemyDataInit: how many copies of `type` the original puts in the pool of a room on `level`
   (0 when it never appears there; dungeons 1, 6, 10 and 12 hold only enemies the port does not have). */
int game_enemy_weight(int level, int type);
int game_hazard_weight(int level, int type);
int game_stolen_rupees(const Game *g);
void game_restore_stolen(Game *g);
/* PackPoints of `type` on `level`: what one of them costs out of a room's budget. */
float game_enemy_pack(int level, int type);
bool game_wall(const Game *g, float x, float y);
/* oSwordBeam_Effect: where the four blades of a beam are, circling it at 16 pixels and 45 degrees a tick, and which colour (0 orange, 1 blue)
   they have; the frame of a BeamHit and the light radius it casts. */
void game_beam_parts(const Beam *b, float x[4], float y[4]);
int game_beam_colour(const Beam *b);
int game_beam_hit_frame(const BeamHit *h);
/* True when Link's 16x16 wall mask, placed with his position at (x, y), touches no solid tile. */
bool game_player_free(const Game *g, float x, float y);
int game_outline_inset(const RoomRelief *r, int side, int pos, bool lower);
bool game_outline_gap(const RoomRelief *r, const DunSide edges[4], float x, float y, bool lower);
/* How much of the boss is left, 1 down to 0 (for the health bar). */
float game_boss_health(const Game *g);
/* Where Aghanim looks: 0 up, 1 down, 2 left, 3 right (the original also has two down diagonals the port draws as down). */
int game_boss_facing(const Game *g);
/* The glowing balls Aghanim holds while he charges: 0, 1 or 2 centres in xy and their radius. */
int game_boss_charge(const Game *g, float xy[2][2], float *radius);
/* Moves Link by (dx, dy) as walking would, walls included; true when he moved. */
bool game_move_link(Game *g, float dx, float dy);

/* Inventory_MaxSlots_Useable: how many kinds of usable item (boomerang, bow, hookshot, rod, potion, food, antidote) Link may carry at once. The
   Start slots option lowers it from 5 and each bag adds one, between 2 and 10. */
int game_potion_count(const Player *p);
int game_potion_selected_count(const Player *p);
void game_potion_next(Player *p);
void game_ring_next(Player *p);
void game_orb_next(Player *p);
void game_rod_next(Player *p);
bool game_select_available_variant(Player *p, int use);
bool game_rod_recharge(Game *g);
bool game_inventory_can_use(const Game *g, const InventorySlot *slot);
bool game_inventory_use(Game *g, int index, const InventorySlot *slot);
bool game_inventory_can_drop(const Game *g, int index);
bool game_inventory_drop(Game *g, int index);
int game_stolen_ammo(const Game *g, int kind);
int game_arrow_capacity(const Player *p);
int game_bomb_capacity(const Player *p);
int game_slot_cap(const Game *g);
int game_slots_used(const Player *p);
int game_inventory_equipped(const Player *p);
int game_bow_variant(const Player *p);
int game_inventory_item_use(const InventorySlot *s);
void game_inventory_compact(Game *g);
void game_inventory_sync_gems(Player *p);
bool game_inventory_add_coupon(Player *p, int cap, int variant);
bool game_inventory_add_treasure(Player *p, int cap, int cls, int variant, int amount);
/* Award stock atomically: a failed award changes neither cells nor counters. */
bool game_inventory_add_stock(Player *p, int cap, int cls, int variant, int amount);
/* Materialize legacy possessions without duplicating enabled or stolen cells. */
bool game_inventory_import_legacy(Player *p, int cap);
/* Accepts one unique quest item; powder requires a free usable slot. */
bool game_quest_receive(Game *g, uint32_t item);
/* Trades against the player inventory, preserving the offered item on cancellation or lack of space. */
int game_quest_exchange(Game *g, int actor, bool accept);
void game_quest_answer(Game *g, bool accept);
void game_soda_answer(Game *g, bool accept);
void game_kinstone_answer(Game *g, bool accept);
bool game_quest_use_powder(Game *g);
bool game_quest_use_medallion(Game *g);
/* Curse_Check: the curse Link carries has this effect (CE_*). */
bool game_cursed(const Game *g, int effect);
bool game_pendant_active(const Game *g, int pendant);
bool game_pendant_secret(const Game *g);
float game_waterfall_gain(const Game *g);
bool game_floor_at(const Game *g, float x, float y);
bool game_enemy_in_water(const Game *g, const Enemy *e);
/* Curse_CheckTask: counts progress (a kill, a treasure, a purchase, rupees or hearts collected) towards the curse's task; lifts the curse when it is done. */
void game_curse_task(Game *g, int task, int item, int amount);
/* ATTACK() and DEFENSE() of the original for the equipment Link carries. */
int game_attack(const Player *p);
int game_defense(const Player *p);

/* Where the blade is and which way it points for swing frame `f` (0..13): origin, sprite frame, scales and angle in degrees (GameMaker's: counter-clockwise).
   Recovered from oSword's Step event. */
typedef struct { float x, y; int image; float xscale, yscale, angle; } SwordPose;
SwordPose game_sword_pose(const Player *p, int f);

#endif
