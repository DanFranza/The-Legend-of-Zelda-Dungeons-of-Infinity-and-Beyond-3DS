#include "arcade.h"
#include "game.h"
#include "game_int.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void empty(Player *p)
{
	memset(p, 0, sizeof *p);
	p->hp = 8; p->maxhp = 64;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) p->inventory[i] = (InventorySlot){ -1, -1, 0, 1 };
}

static int find(const Player *p, int cls, int v)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		if (p->inventory[i].item_class == cls && p->inventory[i].item_index == v) return i;
	return -1;
}

static int count(const Player *p, int cls, int v)
{
	int n = 0;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		if (p->inventory[i].item_class == cls && p->inventory[i].item_index == v) n++;
	return n;
}

static void migration_and_capacity(void)
{
	Player p, before;
	empty(&p);
	p.food[4] = 3; p.orbs[2] = 2; p.potions = 2;
	p.inventory[7] = (InventorySlot){ 13, 4, 1, 1 };
	p.inventory[8] = (InventorySlot){ 36, 0, 1, 1 };
	assert(game_inventory_import_legacy(&p, 4));
	assert(game_slots_used(&p) == 4 && p.inventory[7].amount == 3 && count(&p, 36, 0) == 2);
	before = p;
	assert(game_inventory_import_legacy(&p, 4) && !memcmp(&p, &before, sizeof p));
	assert(game_inventory_add_stock(&p, 4, 13, 4, 1) && p.food[4] == 4 && p.inventory[7].amount == 4);
	before = p;
	assert(!game_inventory_add_stock(&p, 4, 13, 5, 1) && !memcmp(&p, &before, sizeof p));
	assert(!game_inventory_add_stock(&p, 4, 36, 0, 1) && !memcmp(&p, &before, sizeof p));
	empty(&p); before = p;
	assert(!game_inventory_add_stock(&p, 2, 36, 2, 3) && !memcmp(&p, &before, sizeof p));
	assert(game_inventory_add_stock(&p, 2, 36, 2, 2) && p.potion_extra[1] == 2 && count(&p, 36, 2) == 2);
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) if (p.inventory[i].item_class == 36) assert(p.inventory[i].amount == 1);
	before = p;
	assert(!game_inventory_add_stock(&p, 2, 48, 0, 1) && !memcmp(&p, &before, sizeof p));
	empty(&p);
	assert(game_inventory_add_stock(&p, 1, 35, 26, 99));
	before = p;
	assert(!game_inventory_add_stock(&p, 1, 35, 26, 1) && !memcmp(&p, &before, sizeof p));
	assert(!game_inventory_add_stock(&p, 1, 13, FOOD_COUNT, 1) && !memcmp(&p, &before, sizeof p));
	assert(!game_inventory_add_stock(&p, 1, 36, 5, 1) && !memcmp(&p, &before, sizeof p));
	empty(&p); p.items = ITEM_BOOMERANG; p.inventory[7] = (InventorySlot){ 6, 0, 0, 0 };
	assert(game_inventory_import_legacy(&p, 1) && !p.inventory[7].enabled && count(&p, 6, 0) == 1);
	empty(&p); p.inventory[7] = (InventorySlot){ 14, 8, 3, 1 };
	p.inventory[8] = (InventorySlot){ 13, 4, 2, 1 };
	assert(game_inventory_import_legacy(&p, 2) && p.gems[8] == 3 && p.food[4] == 2);
	assert(p.inventory[7].amount == 3 && p.inventory[8].amount == 2);
	empty(&p);
	assert(game_inventory_add_stock(&p, 1, 48, 5, 1));
	assert(game_inventory_add_stock(&p, 1, 48, 5, 1) && p.inventory[7].amount == 2);
	before = p;
	assert(!game_inventory_add_stock(&p, 1, 14, 1, 1) && !memcmp(&p, &before, sizeof p));
	p.items |= ITEM_GEM_BAG;
	assert(game_inventory_add_stock(&p, 1, 14, 1, 1) && find(&p, 14, 1) >= 32 && p.gems[1] == 1);
}

static void claw_to_pikit_to_use(bool orb)
{
	static Game g;
	game_init(&g);
	memset(g.enemies, 0, sizeof g.enemies);
	memset(&g.relief, 0, sizeof g.relief);
	memset(g.tiles, 0, sizeof g.tiles);
	empty(&g.p); g.p.x = 124; g.p.y = 95;
	Arcade a; arcade_init(&a, 1); a.slot_cap = 1;
	const int cls = orb ? 33 : 13, variant = orb ? 2 : 4 + (a.rng & 1);
	assert(claw_award(&g.p, orb ? CLASS_ORB : CLASS_FOOD, &a) == (orb ? PRIZE_ORB : PRIZE_FOOD));
	const int cell = find(&g.p, cls, variant);
	assert(cell >= 7 && g.p.inventory[cell].enabled && g.p.inventory[cell].amount == 1 && game_slots_used(&g.p) == 1);
	Enemy *e = &g.enemies[0];
	enemy_spawn(&g, e, EN_PIKIT, 100, 100, DROP_NONE);
	e->state = ES_SHOOT; e->angle = 0; e->reach = 24; e->alarm[0] = 2;
	enemy_update(&g, e);
	assert(e->stolen == 1 && e->stolen_unit && e->stolen_slot == cell + 1);
	assert(!g.p.inventory[cell].enabled && g.p.inventory[cell].amount == 0);
	assert((orb ? g.p.orbs[variant] : g.p.food[variant]) == 0);
	assert(game_inventory_import_legacy(&g.p, 1) && !g.p.inventory[cell].enabled);
	Player before = g.p;
	assert(!game_inventory_add_stock(&g.p, 1, cls, variant, 1) && !memcmp(&before, &g.p, sizeof before));
	enemy_restore_stolen(&g, e);
	assert(g.p.inventory[cell].enabled && g.p.inventory[cell].amount == 1 && game_slots_used(&g.p) == 1);
	assert((orb ? g.p.orbs[variant] : g.p.food[variant]) == 1);
	assert(game_inventory_use(&g, cell, &g.p.inventory[cell]));
	assert((orb ? g.p.orbs[variant] : g.p.food[variant]) == 0);
	assert(g.p.inventory[cell].item_class == -1 && game_slots_used(&g.p) == 0);
}

int main(void)
{
	migration_and_capacity();
	claw_to_pikit_to_use(false);
	claw_to_pikit_to_use(true);
	puts("Inventory transactions: migration, exact capacity, atomic refusal, claw/Pikit/recovery/use OK");
	return 0;
}
