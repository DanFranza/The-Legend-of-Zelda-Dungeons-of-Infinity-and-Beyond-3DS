#include "curse.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static CurseWorld open_world(void)
{
	return (CurseWorld){ .magic = true, .attack_over_3 = true, .defense_at_least_3 = true, .container_ok = true };
}

static void generation_cases(void)
{
	bool saw_pendant = false;
	for (uint32_t seed = 1; seed < 300 && !saw_pendant; seed++) {
		Curse c; curse_init(&c); CurseWorld w = open_world(); w.has_pendant = true;
		uint32_t rng = seed * 2654435761u | 1; curse_generate(&c, &w, &rng); saw_pendant = c.effect == CE_PENDANT;
	}
	CHECK(saw_pendant);

	/* the original's pruning: whatever the world rules out never rolls, over many draws */
	for (uint32_t seed = 1; seed < 4000; seed++) {
		Curse c;
		uint32_t rng = seed * 2654435761u | 1;
		curse_init(&c);
		CurseWorld w = open_world();
		curse_generate(&c, &w, &rng);
		CHECK(c.on && c.effect != CE_PENDANT && c.effect >= 0 && c.effect < CE_COUNT && c.task >= 0 && c.task < CT_COUNT);
		CHECK(c.drain == CURSE_DRAIN_DELAY && c.last_effect == c.effect + 1 && c.last_task == c.task + 1);
		CHECK((c.task == CT_COLLECT) == (c.item >= 0));
		CHECK(c.count >= 1);
		if (c.task == CT_KILL) CHECK(c.count >= 15 && c.count <= 50 && c.count % 5 == 0);
		if (c.task == CT_TREASURE) CHECK(c.count >= 2 && c.count <= 5);
		if (c.task == CT_BUY) CHECK(c.count >= 1 && c.count <= 3 && c.effect != CE_NO_SALE && c.effect != CE_PRICES && c.effect != CE_RUPEES);
		if (c.item == CI_RUPEES) CHECK(c.count % 20 == 0 && c.count >= 40 && c.count <= 100 && c.effect != CE_RUPEES);
		if (c.item == CI_HEARTS) CHECK(c.count >= 5 && c.count <= 10 && c.effect != CE_HEARTS);

		curse_init(&c);
		w = open_world();
		w.no_shops = true; w.no_map = true; w.tough = true; w.magic = false; w.attack_over_3 = false; w.defense_at_least_3 = false;
		w.container_ok = false; w.treasures = 2;
		rng = seed * 2246822519u | 1;
		curse_generate(&c, &w, &rng);
		CHECK(c.effect != CE_NO_SALE && c.effect != CE_PRICES && c.effect != CE_RUPEES && c.effect != CE_MAP && c.effect != CE_TOUGH);
		CHECK(c.effect != CE_MAGIC && c.effect != CE_MAGIC_COST && c.effect != CE_ATTACK && c.effect != CE_DEFENSE && c.effect != CE_PENDANT);
		CHECK(c.task != CT_BUY && c.task != CT_TREASURE && c.item != CI_CONTAINER);
	}

	/* the next curse avoids the last effect, the last task and the last item */
	Curse c;
	uint32_t rng = 12345;
	curse_init(&c);
	CurseWorld w = open_world();
	curse_generate(&c, &w, &rng);
	for (int i = 0; i < 300; i++) {
		int effect = c.effect, task = c.task, item = c.item;
		c.on = false;
		curse_generate(&c, &w, &rng);
		CHECK(c.effect != effect && c.task != task);
		if (task == CT_COLLECT && c.task == CT_COLLECT && item >= 0) CHECK(c.item != item);
	}

	/* the same state always draws the same curse */
	Curse a, b;
	uint32_t ra = 99, rb = 99;
	curse_init(&a); curse_init(&b);
	curse_generate(&a, &w, &ra); curse_generate(&b, &w, &rb);
	CHECK(memcmp(&a, &b, sizeof a) == 0);

	/* a collect task under the rupee curse never asks for rupees or a container (they could not be gained) */
	for (uint32_t seed = 1; seed < 4000; seed++) {
		curse_init(&c);
		rng = seed | 1;
		curse_generate(&c, &w, &rng);
		if (c.effect == CE_RUPEES && c.task == CT_COLLECT) CHECK(c.item == CI_HEARTS);
		if (c.effect == CE_HEARTS && c.task == CT_COLLECT) CHECK(c.item != CI_HEARTS);
	}
}

static void rule_cases(void)
{
	Curse c;
	curse_init(&c);
	CHECK(!c.on && !curse_check(&c, CE_RUPEES) && c.item == -1);
	/* a zeroed curse is a fresh one */
	Curse z;
	memset(&z, 0, sizeof z);
	CHECK(!curse_check(&z, CE_RUPEES));

	c = (Curse){ .on = true, .effect = CE_MAP, .task = CT_KILL, .item = -1, .count = 3 };
	CHECK(curse_check(&c, CE_MAP) && !curse_check(&c, CE_TOUGH));
	CHECK(!curse_progress(&c, CT_TREASURE, -1, 5) && c.count == 3); /* another task does not count */
	CHECK(!curse_progress(&c, CT_KILL, -1, 1) && c.count == 2);
	CHECK(!curse_progress(&c, CT_KILL, -1, 1) && c.count == 1);
	CHECK(curse_progress(&c, CT_KILL, -1, 1) && c.count == 0);
	c.on = false;
	CHECK(!curse_progress(&c, CT_KILL, -1, 1)); /* nothing counts without a curse */

	/* an item task counts only its own item; an item-less call counts for any */
	c = (Curse){ .on = true, .effect = CE_HEARTS, .task = CT_COLLECT, .item = CI_RUPEES, .count = 40 };
	CHECK(!curse_progress(&c, CT_COLLECT, CI_HEARTS, 1) && c.count == 40);
	CHECK(!curse_progress(&c, CT_COLLECT, CI_RUPEES, 15) && c.count == 25);
	CHECK(curse_progress(&c, CT_COLLECT, CI_RUPEES, 100) && c.count == 0);

	CHECK(curse_chest_chance(5, true, 0) > 0.24f && curse_chest_chance(5, true, 0) < 0.26f);
	CHECK(curse_chest_chance(1, true, 0) > 0.20f); /* the toggle ignores the quiet levels */
	CHECK(curse_chest_chance(1, false, 3) == 0 && curse_chest_chance(6, false, 3) == 0 && curse_chest_chance(10, false, 3) == 0);
	CHECK(curse_chest_chance(4, false, 0) > 0.074f && curse_chest_chance(4, false, 0) < 0.076f);
	CHECK(curse_chest_chance(4, false, 1) > 0.149f && curse_chest_chance(4, false, 1) < 0.151f);
	CHECK(curse_chest_chance(4, false, 2) > 0.299f && curse_chest_chance(4, false, 2) < 0.301f);
	CHECK(curse_chest_chance(4, false, 3) > 0.449f && curse_chest_chance(4, false, 3) < 0.451f);
}

static void text_cases(void)
{
	char t[CURSE_TEXT_LEN];
	Curse c = { .on = true, .effect = CE_RUPEES, .task = CT_KILL, .item = -1, .count = 20 };
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Kill 20 enemies.") == 0);
	c.task = CT_TREASURE; c.count = 3;
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Open 3 treasures.") == 0);
	c.task = CT_BUY; c.count = 1;
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Buy 1 shop item.") == 0);
	c.count = 2;
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Buy 2 shop items.") == 0);
	c.task = CT_COLLECT; c.item = CI_HEARTS; c.count = 7;
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Collect 7 hearts.") == 0);
	c.item = CI_RUPEES; c.count = 60;
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Collect 60 rupees.") == 0);
	c.item = CI_CONTAINER; c.count = 1;
	curse_task_text(&c, t, sizeof t);
	CHECK(strcmp(t, "Collect 1 heart container.") == 0);

	char m[320];
	c = (Curse){ .on = true, .effect = CE_MAP, .task = CT_KILL, .item = -1, .count = 25 };
	curse_message(&c, m, sizeof m);
	CHECK(strcmp(m, "Oh No! You have been cursed!\\Effect: The map is hidden.\\Task: Kill 25 enemies to\\remove the curse.") == 0);
	for (int e = 0; e < CE_COUNT; e++) CHECK(curse_effect_text(e)[0] != 0);
	CHECK(curse_effect_text(-1)[0] == 0 && curse_effect_text(CE_COUNT)[0] == 0);
}

int main(void)
{
	generation_cases();
	rule_cases();
	text_cases();
	if (fails) { printf("%d failure(s)\n", fails); return 1; }
	printf("ok\n");
	return 0;
}
