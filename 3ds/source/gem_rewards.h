#ifndef GEM_REWARDS_H
#define GEM_REWARDS_H
#include <stdbool.h>
#include <stdint.h>

/* The nine gem indices and eight passive pendant indices in the original. */
#define GEM_TYPES 9
#define PENDANT_TYPES 8
enum { PEND_HEALTH, PEND_MAGIC, PEND_PROTECTION, PEND_REVIVAL, PEND_DIRECTION, PEND_SECRETS, PEND_IMMUNITY, PEND_WEALTH };
typedef struct { int item_class, item_index, amount; } GemReward;
const char *gem_name(int index);
const char *pendant_name(int index);
int gem_pick_index(uint32_t r);
bool gem_reward(int first, int second, GemReward *out);
/* GetGemCombo: consume the two lowest available indices, preserving counts on failure. */
bool gem_take_pair(int counts[GEM_TYPES], int *high, int *low);
#endif
