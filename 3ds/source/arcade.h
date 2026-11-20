#ifndef ARCADE_H
#define ARCADE_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* The village arcade: Mothula's slot machine and the claw machine, ported from src/gml/arcade/. Pure logic
   (main.c draws it). The port has no village, so the pause menu opens them; they spend the player's rupees. */
#define SLOT_STRIP 52 /* entries of the reel strip, 16 px each */
#define SLOT_PX (SLOT_STRIP * 16)
#define CLAW_FEE 10
#define CLAW_PRIZES 5

typedef enum { SLOT_WELCOME, SLOT_POOR, SLOT_LUCK, SLOT_WON, SLOT_LOST } SlotStatus;
typedef enum { PRIZE_NONE, PRIZE_FOOD, PRIZE_COUPON, PRIZE_GEM, PRIZE_KINSTONE, PRIZE_MAGIC, PRIZE_ORB, PRIZE_WISH, PRIZE_CONTAINER } PrizeKind;
/* The original's item classes in the claw's prize pool. */
enum { CLASS_FOOD = 13, CLASS_GEM = 14, CLASS_CONTAINER = 18, CLASS_KINSTONE = 23, CLASS_LARGE_MAGIC = 27, CLASS_ORB = 33, CLASS_WISH = 47, CLASS_COUPON = 48 };
/* Claw states, same numbers as the original State variable. */
enum { CLAW_IDLE = 0, CLAW_MOVE = 2, CLAW_DROP = 3, CLAW_LAND = 4, CLAW_RAISE = 5, CLAW_SHOW = 6, CLAW_PRIZE = 7, CLAW_OPEN = 9 };

typedef struct {
	int bet; /* 0..4, the stake is bet + 1 */
	bool paid;
	int result, symbols[3], win_amount, cooldown;
	SlotStatus status;
	float pos[3], speed[3];
	bool spinning[3];
	int target[3], stop_reel, stop_delay;
} Slot;

typedef struct {
	int state, timer, prizes;
	float x, y;
	int img;
	bool paid, grabbed, win, drop;
	bool motor; /* the claw is being steered: main.c loops the motor sound while it is set */
	float drop_y, drop_speed;
	bool container_left, wish_left;
	PrizeKind prize; /* what the last round won, until the screen is left */
	int prize_class; /* its original item class */
} Claw;

typedef struct {
	int bet, cursor, hand[5], deck[52], next, result, win_amount;
	bool held[5], paid, finished, poor;
} Poker;

typedef struct {
	uint32_t rng;
	Poker poker;
	Slot slot;
	Claw claw;
	/* What the run allows, which ui.c sets on entering a machine: the most health the player may own (16 hearts unless the Low Health challenge
	   lowers it), the No food option, the health and magic curses, and how many kinds the inventory holds. */
	int max_hp, slot_cap, rupee_cap;
	bool no_food, no_heal, no_magic;
	int sfx[8], nsfx; /* effects queued by the last step, SFX_* ids; main.c plays and clears them */
} Arcade;

void arcade_init(Arcade *a, uint32_t seed);
/* Original Jacks-or-Better ranking and 1..5 rupee stakes. */
int poker_hand_value(const int hand[5]);
int poker_multiplier(int rank);
bool poker_step(Arcade *a, Player *p, int rupee_cap, uint32_t pressed);
/* The reel strip: 0 is a blank, 1..6 a symbol (cherry, plum, orange, bell, seven, jackpot). */
int slot_symbol(int index);
/* Maps a roll of 0..10000 to a prize tier 0..6 (0 loses). */
int slot_result(int roll);
int slot_multiplier(int tier);
/* Machine entry points: each returns true when the player leaves the machine. B always leaves. */
bool slot_step(Arcade *a, Player *p, uint32_t pressed);
bool claw_step(Arcade *a, Player *p, uint32_t pressed, uint32_t held);
/* Leaves a machine: settles a round in progress (a started slot round is paid out, an unfinished claw round refunded). */
void slot_leave(Arcade *a, Player *p);
void claw_leave(Arcade *a, Player *p);
/* Resets the claw machine's prize stock, as a new village visit does. */
void claw_restock(Arcade *a);
/* NovaClawPrizePool: 75 food (only when food is allowed), 4 of each of coupon, gem, kinstone, large magic and orb (19 without food), then the wish
   stone and the heart container once each while on offer. Returns the item class at `index` (0 .. claw_pool_size - 1). */
int claw_pool_size(bool food, bool heart, bool wish);
int claw_pool_class(int index, bool food, bool heart, bool wish);
/* Hands over a prize: food goes into the inventory (a full one eats it, two hearts), large magic adds 32, a heart container adds a heart and heals
   fully; a curse on health or magic spoils the refill. The other classes are kept in Player.loot. */
PrizeKind claw_award(Player *p, int item_class, const Arcade *a);

#endif
