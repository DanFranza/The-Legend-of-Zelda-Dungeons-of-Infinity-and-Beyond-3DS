#ifndef CURSE_H
#define CURSE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The original's curses (global.Cursed and friends, __Cursed.gml): one effect and one task at a time. Pure rules, shared by the
   game and its tests; the game applies the effects where the original's Curse_Check calls stand. */

enum {
	CE_RUPEES, CE_MAGIC, CE_HEALTH, CE_HEARTS, CE_MAGIC_COST, CE_DRAIN, CE_NO_SALE, CE_PRICES,
	CE_PENDANT, CE_ATTACK, CE_DEFENSE, CE_MAP, CE_TOUGH, CE_COUNT
};
enum { CT_KILL, CT_TREASURE, CT_BUY, CT_COLLECT, CT_COUNT };
enum { CI_RUPEES, CI_HEARTS, CI_CONTAINER }; /* what a "collect" task asks for (the original's item classes 40, 17 and 18) */

#define CURSE_DRAIN_DELAY 420 /* CurseHealthDrainDelay */
#define CURSE_PENALTY 3 /* attack and defense points the matching effects take away */
#define CURSE_TEXT_LEN 160

typedef struct {
	bool on;
	int effect, task, item, count; /* CE_*, CT_*, CI_* for a collect task, and what is left to do */
	int last_effect, last_task, last_item; /* the previous roll plus one, which the next one avoids; 0 for none, so a zeroed Curse is a fresh one */
	int drain; /* ticks until the CE_DRAIN effect takes a quarter heart (oLink.alarm[3]) */
} Curse;

/* What rules effects and tasks out (the conditions of GenerateCurse). Pendant curses only roll when a pendant is owned. */
typedef struct {
	bool no_shops, no_map, tough; /* the original's No shops, No map and Tough enemies toggles */
	bool magic; /* Link owns something that spends magic */
	bool attack_over_3, defense_at_least_3, has_pendant;
	bool container_ok; /* a heart container could still be collected */
	int treasures; /* chests standing in the room, which rule out the treasure task when more than one */
} CurseWorld;

void curse_init(Curse *c);
bool curse_check(const Curse *c, int effect);
const char *curse_effect_text(int effect); /* "\\" marks the line break */
/* GenerateCurse: draws an effect and a task from the lists the world leaves, avoiding the last ones; `rng` is a xorshift state. */
void curse_generate(Curse *c, const CurseWorld *w, uint32_t *rng);
void curse_task_text(const Curse *c, char *out, size_t size); /* "Kill 20 enemies." */
/* The announcement: "Oh No! You have been cursed!\Effect: ...\Task: ... to\remove the curse." */
void curse_message(const Curse *c, char *out, size_t size);
/* Curse_CheckTask: counts `amount` towards the task when it matches (`item` is -1 for tasks without one); true once it is done,
   which lifts the curse. */
bool curse_progress(Curse *c, int task, int item, int amount);
/* The chance a chest opens into a curse: the toggle gives 0.2 + level * 0.01 everywhere; otherwise (0.055 + level * 0.005) times the
   Curses option's factor (1, 2, 4 or 6), never on levels 1, 6 and 10. */
float curse_chest_chance(int level, bool more_curses, int option);

#endif
