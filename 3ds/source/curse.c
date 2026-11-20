#include "curse.h"
#include <stdio.h>
#include <string.h>

static const char *const EFFECTS[CE_COUNT] = {
	"Collected rupees are\\worth nothing.", "Items that replenish\\magic won't work.", "Items that replenish\\health won't work.",
	"Picking up hearts reduce\\your health.", "Items that use magic use\\twice as much.", "Your health keeps draining\\down to 2 hearts.",
	"Shops refuse to sell you\\anything.", "Shops will only sell at\\the highest prices.", "Pendants no longer\\work.",
	"Attack points are\\reduced by 3.", "Defense points are\\reduced by 3.", "The map is hidden.", "Enemies are tougher.",
};

static uint32_t rnd(uint32_t *s)
{
	uint32_t x = *s ? *s : 1;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *s = x;
}

static int irand(uint32_t *s, int lo, int hi) { return lo + (int)(rnd(s) % (uint32_t)(hi - lo + 1)); }

/* A ds_list: a handful of ints with the finddelete and finddelete_all of GML. */
typedef struct { int v[16], n; } List;

static void list_delete(List *l, int value)
{
	for (int i = 0; i < l->n; i++)
		if (l->v[i] == value) { memmove(&l->v[i], &l->v[i + 1], (size_t)(l->n - i - 1) * sizeof l->v[0]); l->n--; return; }
}

static void list_delete_all(List *l, int value)
{
	int k = 0;
	for (int i = 0; i < l->n; i++) if (l->v[i] != value) l->v[k++] = l->v[i];
	l->n = k;
}

static int list_pick(const List *l, uint32_t *s) { return l->v[rnd(s) % (uint32_t)l->n]; }

void curse_init(Curse *c)
{
	memset(c, 0, sizeof *c);
	c->item = -1;
}

bool curse_check(const Curse *c, int effect) { return c->on && c->effect == effect; }

const char *curse_effect_text(int effect) { return effect >= 0 && effect < CE_COUNT ? EFFECTS[effect] : ""; }

void curse_generate(Curse *c, const CurseWorld *w, uint32_t *rng)
{
	List effects = { .n = 0 }, tasks = { .n = 0 };
	for (int i = 0; i < CE_COUNT; i++) effects.v[effects.n++] = i;
	for (int i = 0; i < CT_COUNT; i++) tasks.v[tasks.n++] = i;
	if (w->no_shops) { list_delete(&effects, CE_NO_SALE); list_delete(&effects, CE_PRICES); list_delete(&effects, CE_RUPEES); list_delete(&tasks, CT_BUY); }
	if (w->no_map) list_delete(&effects, CE_MAP);
	if (w->tough) list_delete(&effects, CE_TOUGH);
	if (!w->has_pendant) list_delete(&effects, CE_PENDANT);
	if (!w->magic) { list_delete(&effects, CE_MAGIC_COST); list_delete(&effects, CE_MAGIC); }
	if (!w->attack_over_3) list_delete(&effects, CE_ATTACK);
	if (!w->defense_at_least_3) list_delete(&effects, CE_DEFENSE);
	if (effects.n > 1 && c->last_effect) list_delete(&effects, c->last_effect - 1);
	c->effect = list_pick(&effects, rng);
	c->last_effect = c->effect + 1;
	if (c->effect == CE_NO_SALE || c->effect == CE_PRICES || c->effect == CE_RUPEES) list_delete(&tasks, CT_BUY);
	if (w->treasures > 1) list_delete(&tasks, CT_TREASURE);
	if (tasks.n > 1 && c->last_task) list_delete(&tasks, c->last_task - 1);
	c->task = list_pick(&tasks, rng);
	c->last_task = c->task + 1;
	c->item = -1;
	switch (c->task) {
	case CT_KILL: c->count = 15 + 5 * irand(rng, 0, 7); break;
	case CT_TREASURE: { static const int N[7] = { 2, 3, 3, 3, 4, 4, 5 }; c->count = N[rnd(rng) % 7]; break; }
	case CT_BUY: { static const int N[7] = { 1, 1, 1, 1, 2, 2, 3 }; c->count = N[rnd(rng) % 7]; break; }
	default: {
		List items = { .n = 7, .v = { CI_RUPEES, CI_RUPEES, CI_RUPEES, CI_HEARTS, CI_HEARTS, CI_HEARTS, CI_CONTAINER } };
		if (c->effect == CE_RUPEES) { list_delete_all(&items, CI_RUPEES); list_delete_all(&items, CI_CONTAINER); }
		if (c->effect == CE_HEARTS) list_delete_all(&items, CI_HEARTS);
		if (!w->container_ok) list_delete_all(&items, CI_CONTAINER);
		if (items.n > 1 && c->last_item) list_delete(&items, c->last_item - 1);
		if (items.n == 0) items.v[items.n++] = CI_RUPEES;
		c->item = list_pick(&items, rng);
		c->last_item = c->item + 1;
		c->count = c->item == CI_RUPEES ? irand(rng, 2, 5) * 20 : c->item == CI_HEARTS ? irand(rng, 5, 10) : 1;
		break;
	}
	}
	c->on = true;
	c->drain = CURSE_DRAIN_DELAY;
}

void curse_task_text(const Curse *c, char *out, size_t size)
{
	switch (c->task) {
	case CT_KILL: snprintf(out, size, "Kill %d enemies.", c->count); break;
	case CT_TREASURE: snprintf(out, size, "Open %d treasures.", c->count); break;
	case CT_BUY: snprintf(out, size, "Buy %d shop %s", c->count, c->count == 1 ? "item." : "items."); break;
	default: snprintf(out, size, "Collect %d %s", c->count, c->item == CI_RUPEES ? "rupees." : c->item == CI_HEARTS ? "hearts." : "heart container."); break;
	}
}

void curse_message(const Curse *c, char *out, size_t size)
{
	char task[CURSE_TEXT_LEN];
	curse_task_text(c, task, sizeof task);
	char *dot = strchr(task, '.');
	if (dot) memmove(dot, dot + 1, strlen(dot));
	snprintf(out, size, "Oh No! You have been cursed!\\Effect: %s\\Task: %s to\\remove the curse.", curse_effect_text(c->effect), task);
}

bool curse_progress(Curse *c, int task, int item, int amount)
{
	if (!c->on || c->task != task || (item != -1 && item != c->item)) return false;
	c->count -= amount;
	if (c->count > 0) return false;
	c->count = 0;
	return true;
}

float curse_chest_chance(int level, bool more_curses, int option)
{
	static const float FACTOR[4] = { 1, 2, 4, 6 };
	if (more_curses) return 0.2f + (float)level * 0.01f;
	if (level == 1 || level == 6 || level == 10) return 0;
	return (0.055f + (float)level * 0.005f) * FACTOR[option & 3];
}
