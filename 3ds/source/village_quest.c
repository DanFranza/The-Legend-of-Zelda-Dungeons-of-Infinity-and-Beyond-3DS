#include "village_quest.h"

/* __Items.gml and each villager's Step_0: book -> mirror -> mushroom -> powder ->
   medallion -> the special treasure key. The librarian does not ask for confirmation. */
static const uint32_t give[VQ_ACTORS] = { VQ_BOOK, VQ_MIRROR, VQ_MUSHROOM, VQ_POWDER, VQ_MEDALLION };
static const uint32_t receive[VQ_ACTORS] = { VQ_MIRROR, VQ_MUSHROOM, VQ_POWDER, VQ_MEDALLION, VQ_TREASURE_KEY };

int village_quest_status(const VillageQuest *q, int actor)
{
	if (!q || actor < 0 || actor >= VQ_ACTORS) return VQ_UNAVAILABLE;
	if (q->completed & (1u << actor)) return VQ_ALREADY_DONE;
	if (actor == VQ_TREEMAN && !q->treeman_transformed) return VQ_UNAVAILABLE;
	return (q->items & give[actor]) ? VQ_OFFER : VQ_UNAVAILABLE;
}

int village_quest_exchange(VillageQuest *q, int actor, bool accept, bool reward_fits)
{
	int status = village_quest_status(q, actor);
	if (status != VQ_OFFER) return status;
	if (actor != VQ_LIBRARIAN && !accept) return VQ_DECLINED;
	if (!reward_fits || (q->items & receive[actor])) return VQ_NO_CAPACITY;
	q->items = (q->items & ~give[actor]) | receive[actor];
	q->completed |= 1u << actor;
	return VQ_EXCHANGED;
}
