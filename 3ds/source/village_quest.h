#ifndef VILLAGE_QUEST_H
#define VILLAGE_QUEST_H

#include <stdbool.h>
#include <stdint.h>

/* Unique items named by __Items.gml. */
enum { VQ_BOOK = 1u << 0, VQ_MIRROR = 1u << 1, VQ_MUSHROOM = 1u << 2,
       VQ_POWDER = 1u << 3, VQ_MEDALLION = 1u << 4, VQ_TREASURE_KEY = 1u << 5, VQ_LETTER = 1u << 6 };
#define VQ_ITEMS_MASK ((1u << 7) - 1u)
#define VQ_COMPLETED_MASK ((1u << 5) - 1u)
#define VQ_LETTER_DELIVERED (1u << 5)
#define VQ_SAVED_COMPLETED_MASK (VQ_COMPLETED_MASK | VQ_LETTER_DELIVERED)
enum { VQ_LIBRARIAN, VQ_MIRROR_LADY, VQ_POTION_KEEPER, VQ_TREEMAN, VQ_KING, VQ_ACTORS };
enum { VQ_PEZO = VQ_ACTORS };
enum { VQ_UNAVAILABLE, VQ_OFFER, VQ_DECLINED, VQ_EXCHANGED, VQ_ALREADY_DONE, VQ_NO_CAPACITY };
typedef struct { uint32_t items, completed; bool treeman_transformed; } VillageQuest;

/* Checks an exchange without changing state. The tree must first be transformed by powder. */
int village_quest_status(const VillageQuest *q, int actor);
/* Commit only after a yes answer (librarian is automatic); never consumes the offered item if
   the reward cannot be retained. Returns the outcome, and leaves state untouched on failure. */
int village_quest_exchange(VillageQuest *q, int actor, bool accept, bool reward_fits);
#endif
