/* Inventory cells, stock mirrors and stolen items; included by game.c. */
/* Unrepresented items still use the legacy fields during the transition. */
static bool variant_available(const Player *p, int cls, int variant, bool needs_amount)
{
	bool represented = false;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		const InventorySlot *s = &p->inventory[i];
		if (s->item_class != cls || s->item_index != variant) continue;
		represented = true;
		if (s->enabled && (!needs_amount || s->amount > 0)) return true;
	}
	return !represented;
}
int game_potion_selected_count(const Player *p)
{
	if (p->potion_kind < 0 || p->potion_kind > 3 || !variant_available(p, 36, p->potion_kind == 3 ? 4 : p->potion_kind, true)) return 0;
	return p->potion_kind == 0 ? p->potions : p->potion_kind >= 1 && p->potion_kind <= 3 ? p->potion_extra[p->potion_kind - 1] : 0;
}
void game_potion_next(Player *p)
{
	for (int i = 0; i < 4; i++) {
		p->potion_kind = (p->potion_kind + 1) % 4;
		if (game_potion_selected_count(p)) return;
	}
}

void game_ring_next(Player *p)
{
	for (int i = 0; i < 4; i++) { p->ring_kind = (p->ring_kind + 1) % 4; if ((p->rings & (1u << p->ring_kind)) && variant_available(p, 38, p->ring_kind, false)) return; }
}

static int orb_total(const Player *p) { return p->orbs[0] + p->orbs[1] + p->orbs[2]; }
void game_orb_next(Player *p)
{
	for (int i = 0; i < 3; i++) { p->orb_kind = (p->orb_kind + 1) % 3; if (p->orbs[p->orb_kind] && variant_available(p, 33, p->orb_kind, true)) return; }
}

static uint32_t rod_mask(const Player *p) { return p->rod_owned | ((p->items & ITEM_ROD) ? (1u << 2) : 0); }
static bool food_available(const Player *p)
{
	for (int i = 0; i < FOOD_COUNT; i++) if (p->food[i] > 0 && variant_available(p, 13, i, true)) return true;
	return false;
}
void game_rod_next(Player *p)
{
	for (int i = 0; i < 6; i++) { p->rod_kind = (p->rod_kind + 1) % 6; if ((rod_mask(p) & (1u << p->rod_kind)) && variant_available(p, 39, p->rod_kind, false)) return; }
}

static int available_consumable(const Player *p, int cls);
static int available_soda(const Player *p);

bool game_select_available_variant(Player *p, int use)
{
	switch (use) {
	case USE_ROD:
		for (int i = 0; i < 6; i++) { if ((rod_mask(p) & (1u << p->rod_kind)) && variant_available(p, 39, p->rod_kind, false)) return true; p->rod_kind = (p->rod_kind + 1) % 6; } return false;
	case USE_RING:
		for (int i = 0; i < 4; i++) { if ((p->rings & (1u << p->ring_kind)) && variant_available(p, 38, p->ring_kind, false)) return true; p->ring_kind = (p->ring_kind + 1) % 4; } return false;
	case USE_POTION:
		for (int i = 0; i < 4; i++) { if (game_potion_selected_count(p) > 0) return true; p->potion_kind = (p->potion_kind + 1) % 4; } return false;
	case USE_ORB:
		for (int i = 0; i < 3; i++) { if (p->orbs[p->orb_kind] > 0 && variant_available(p, 33, p->orb_kind, true)) return true; p->orb_kind = (p->orb_kind + 1) % 3; } return false;
	case USE_FOOD: return food_available(p);
	case USE_ANTIDOTE: return p->antidotes > 0 && variant_available(p, 36, 3, true);
	case USE_SODA: return available_soda(p) >= 0;
	case USE_COUPON: return available_consumable(p, 48) >= 0;
	default: return false;
	}
}

static void inventory_refresh_use(Player *p, int use)
{
	if (game_select_available_variant(p, use)) p->stolen_items &= ~(1u << use);
}

/* Inventory_MaxSlots_Useable counts the item types Link carries; the port's usable kinds are the four tools, potions, food and the antidote. */
int inventory_columns(int bag_level, bool extra_start)
{
	return bag_level <= 0 ? (extra_start ? 8 : 7) : 6;
}

int inventory_capacity(int bag_level, bool extra_start)
{
	return bag_level <= 0 ? (extra_start ? 16 : 14) : bag_level == 1 ? 18 : 24;
}

int inventory_find_slot(const InventorySlot *slots, int bag_level, bool extra_start, bool gem_bag, int item_class, int item_index, int item_type)
{
	if (!slots || item_class < 0 || item_class >= 49 || item_index < 0 || item_type < 1 || item_type > 5) return -1;
	/* An existing item wins over any empty slot, even if the grid is full. */
	if (item_type != 5) for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		if (slots[i].enabled && slots[i].item_class == item_class && (item_type == 2 || slots[i].item_index == item_index)) return i;
	if (gem_bag && (item_class == 14 || item_class == 23))
		for (int i = 32; i < INVENTORY_SLOT_COUNT; i++) if (slots[i].item_class == -1) return i;
	for (int i = inventory_columns(bag_level, extra_start); i < inventory_capacity(bag_level, extra_start); i++)
		if (slots[i].item_class == -1) return i;
	return -1;
}

/* Food stacks by variant; each potion has its own case in the original. */
static int consumable_slot(const Player *p, int cls, int variant)
{
	return inventory_find_slot(p->inventory, p->bag, p->extra_start_slots, false, cls, variant, cls == 36 ? 5 : 3);
}

static void consumable_add(Player *p, int slot, int cls, int variant, int amount)
{
	InventorySlot *s = &p->inventory[slot];
	if (s->item_class == -1) *s = (InventorySlot){ cls, variant, 0, 1 };
	s->amount += amount;
}

static bool consumable_remove_at(Game *g, int i, int cls, int variant)
{
	Player *p = &g->p;
	if (i < 0 || i >= INVENTORY_SLOT_COUNT) return false;
	InventorySlot *s = &p->inventory[i];
	if (s->item_class != cls || s->item_index != variant || !s->enabled || s->amount <= 0) return false;
	if (--s->amount == 0) {
		bool reserved = false;
		for (int j = 0; j < MAX_ACTORS; j++) {
			const Enemy *e = &g->enemies[j];
			if (e->stolen && e->stolen_unit && e->stolen_kind == STOLEN_ITEM && e->stolen_slot == i + 1) { reserved = true; break; }
		}
		if (p->equipped_cell == i + 1) p->equipped_cell = 0;
		if (reserved) s->enabled = 0;
		else *s = (InventorySlot){ -1, -1, 0, 1 };
	}
	return true;
}

static void consumable_remove(Game *g, int cls, int variant)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) if (consumable_remove_at(g, i, cls, variant)) return;
}

static int held_consumable(const Game *g, int cls, int variant)
{
	int held = 0;
	for (int i = 0; i < MAX_ACTORS; i++) {
		const Enemy *e = &g->enemies[i];
		if (!e->stolen || !e->stolen_unit || e->stolen_kind != STOLEN_ITEM || e->stolen_slot <= 0 || e->stolen_slot > INVENTORY_SLOT_COUNT) continue;
		const InventorySlot *s = &g->p.inventory[e->stolen_slot - 1];
		if (s->item_class == cls && s->item_index == variant) held++;
	}
	return held;
}

/* Classes and variants used by the existing chest and shop rewards. */
static int reward_cell(const Player *p, int what)
{
	int cls, variant = 0, type;
	switch (what) {
	case GOT_BOOMERANG: cls = 6; type = 1; break;
	case GOT_BOW: cls = 7; type = 2; break;
	case GOT_HOOKSHOT: cls = 19; type = 1; break;
	case GOT_ROD: cls = 39; variant = 2; type = 4; break;
	default: return -2;
	}
	return inventory_find_slot(p->inventory, p->bag, p->extra_start_slots, false, cls, variant, type);
}

static void reward_store(Player *p, int cell, int what)
{
	if (cell < 0) return;
	int cls = what == GOT_BOOMERANG ? 6 : what == GOT_BOW ? 7 : what == GOT_HOOKSHOT ? 19 : 39;
	p->inventory[cell] = (InventorySlot){ cls, what == GOT_ROD ? 2 : 0, what == GOT_ROD ? 16 : 0, 1 };
}

static void inventory_set_amount(Player *p, int cls, int variant, int amount)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		InventorySlot *s = &p->inventory[i];
		if (s->item_class == cls && s->item_index == variant) { s->amount = amount; return; }
	}
}

const char *game_soda_name(int flavor)
{
	static const char *const names[SODA_FLAVORS] = {
		"Popsi", "Kitty Cola", "Gator Gush", "Grape Rush", "Alien NRG", "Mangoba", "Pinky Drinky", "Blue Goo", "Power Thirst",
		"Crantastic", "Omega Juice", "Berry Blast", "Brute Beer", "Orange Burst", "Tropic Sip", "Creamy Crush", "Dr.Drank", "Island Fizz",
		"Melon Slurp", "Bug Chug", "Kwench", "Burple", "Brite", "Quick Buzz", "Buzz Ale", "Korok Delight", "Minish Mix"
	};
	return flavor >= 0 && flavor < SODA_FLAVORS ? names[flavor] : "Soda";
}

const char *game_coupon_name(int variant)
{
	static const char *const names[COUPON_TYPES] = {
		"15% off coupon", "30% off coupon", "50% off coupon",
		"Magic coupon", "Food coupon", "Treasure coupon"
	};
	return variant >= 0 && variant < COUPON_TYPES ? names[variant] : "Coupon";
}

static int available_consumable(const Player *p, int cls)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		const InventorySlot *s = &p->inventory[i];
		if (s->item_class == cls && s->enabled && s->amount > 0) return i;
	}
	return -1;
}

static int available_soda(const Player *p) { return available_consumable(p, 35); }

static int stock_slot(const Player *p, int cap, int cls, int v, int amount, int held)
{
	if (v < 0 || v >= (cls == 35 ? SODA_FLAVORS : COUPON_TYPES) || amount <= 0 || amount > 99) return -1;
	const int slot = consumable_slot(p, cls, v);
	if (slot < 0 || slot >= inventory_capacity(p->bag, p->extra_start_slots)) return -1;
	const InventorySlot *s = &p->inventory[slot];
	if (!s->enabled || s->amount + held + amount > 99) return -1;
	if (s->item_class == -1 && game_slots_used(p) >= cap) return -1;
	return slot;
}

static int soda_slot(const Game *g, const Player *p, int cap, int flavor, int amount)
{
	return stock_slot(p, cap, 35, flavor, amount, held_consumable(g, 35, flavor));
}

bool game_inventory_add_coupon(Player *p, int cap, int variant)
{
	return game_inventory_add_stock(p, cap, 48, variant, 1);
}

static bool give_treasure_bag(Player *p)
{
	if (p->items & ITEM_GEM_BAG) return false;
	p->items |= ITEM_GEM_BAG;
	game_inventory_sync_gems(p);
	return true;
}

int game_inventory_item_use(const InventorySlot *s)
{
	if (!s || s->item_class < 0) return -1;
	switch (s->item_class) {
	case 4: case 5: return USE_BOMB;
	case 6: return USE_BOOMERANG;
	case 7: return USE_BOW;
	case 19: return USE_HOOKSHOT;
	case 39: return USE_ROD;
	case 36: return s->item_index == 3 ? USE_ANTIDOTE : USE_POTION;
	case 13: return USE_FOOD;
	case 35: return USE_SODA;
	case 48: return USE_COUPON;
	case 38: return USE_RING;
	case 9: return USE_CAPE;
	case 33: return USE_ORB;
	default: return -1;
	}
}

int game_inventory_equipped(const Player *p)
{
	const int i = p->equipped_cell - 1;
	if (i < 0 || i >= INVENTORY_SLOT_COUNT) return 0;
	const InventorySlot *s = &p->inventory[i];
	if (!s->enabled || game_inventory_item_use(s) != p->sel || !game_item_owned(p, p->sel)) return 0;
	int variant = s->item_index;
	if ((p->sel == USE_ROD && variant != p->rod_kind) || (p->sel == USE_RING && variant != p->ring_kind) ||
	    (p->sel == USE_ORB && variant != p->orb_kind) || (p->sel == USE_POTION && variant != (p->potion_kind == 3 ? 4 : p->potion_kind))) return 0;
	return i + 1;
}

int game_bow_variant(const Player *p)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		if (p->inventory[i].item_class == 7 && p->inventory[i].item_index == 1) return 1;
	return 0;
}

void game_inventory_compact(Game *g)
{
	Player *p = &g->p;
	const int first = inventory_columns(p->bag, p->extra_start_slots);
	InventorySlot ordered[32];
	int remap[32] = {0};
	for (int i = 0; i < 32; i++) ordered[i] = (InventorySlot){ -1, -1, 0, 1 };
	/* Keep any excess from older saves rather than discarding it. */
	int to = first;
	for (int from = 0; from < 32; from++) {
		if (p->inventory[from].item_class < 0) continue;
		if (to >= 32) return;
		ordered[to] = p->inventory[from];
		remap[from] = ++to;
	}
	memcpy(p->inventory, ordered, sizeof ordered);
	if (p->equipped_cell > 0 && p->equipped_cell <= 32) p->equipped_cell = remap[p->equipped_cell - 1];
	for (int i = 0; i < MAX_ACTORS; i++) {
		int cell = g->enemies[i].stolen_slot;
		if (cell > 0 && cell <= 32) g->enemies[i].stolen_slot = remap[cell - 1];
	}
}

static bool gem_bag_item(int cls) { return cls == 14 || cls == 23; }

static int treasure_cell(const Player *p, int cls, int variant)
{
	return inventory_find_slot(p->inventory, p->bag, p->extra_start_slots,
	    (p->items & ITEM_GEM_BAG) != 0, cls, variant, 3);
}

bool game_inventory_add_treasure(Player *p, int cap, int cls, int variant, int amount)
{
	const bool gem = cls == 14 && variant >= 0 && variant < GEM_TYPES;
	const bool fragment = cls == 23 && variant >= 0 && variant <= KINSTONE_UNTYPED;
	if ((!gem && !fragment) || amount <= 0) return false;
	int cell = treasure_cell(p, cls, variant);
	if (cell < 0) return false;
	InventorySlot *s = &p->inventory[cell];
	if (cell < 32 && s->item_class < 0 && game_slots_used(p) >= cap) return false;
	int *stock = gem ? &p->gems[variant] : variant == KINSTONE_UNTYPED ? &p->loot[LOOT_KINSTONE] : NULL;
	int existing = stock ? *stock : s->item_class == cls ? s->amount : 0;
	if (amount > MAX_LOOT - existing) return false;
	if (stock) *stock += amount;
	*s = (InventorySlot){ cls, variant, existing + amount, 1 };
	return true;
}

static void inventory_update_gem_counts(Player *p)
{
	/* Reconcile the legacy gem counters without discarding typed fragments. */
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		InventorySlot *s = &p->inventory[i];
		if (s->item_class == 14 && s->item_index >= 0 && s->item_index < GEM_TYPES)
			s->amount = p->gems[s->item_index];
		else if (s->item_class == 23 && s->item_index == KINSTONE_UNTYPED)
			s->amount = p->loot[LOOT_KINSTONE];
		if (gem_bag_item(s->item_class) && s->amount <= 0) *s = (InventorySlot){ -1, -1, 0, 1 };
	}
}

void game_inventory_sync_gems(Player *p)
{
	inventory_update_gem_counts(p);
	if (p->items & ITEM_GEM_BAG) {
		int to = 32;
		for (int from = 0; from < 32 && to < INVENTORY_SLOT_COUNT; from++) {
			if (!gem_bag_item(p->inventory[from].item_class)) continue;
			while (to < INVENTORY_SLOT_COUNT && p->inventory[to].item_class != -1) to++;
			if (to == INVENTORY_SLOT_COUNT) break;
			p->inventory[to++] = p->inventory[from];
			p->inventory[from] = (InventorySlot){ -1, -1, 0, 1 };
		}
	}
	for (int v = 0; v <= GEM_TYPES; v++) {
		const bool legacy = v == GEM_TYPES;
		const int cls = legacy ? 23 : 14, variant = legacy ? KINSTONE_UNTYPED : v;
		const int amount = legacy ? p->loot[LOOT_KINSTONE] : p->gems[v];
		if (!amount) continue;
		int cell = treasure_cell(p, cls, variant);
		if (cell >= 0 && p->inventory[cell].item_class == -1)
			p->inventory[cell] = (InventorySlot){ cls, variant, amount, 1 };
	}
}

static int inventory_unrepresented(const Player *p, int cls, int v, int amount, bool separate)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		const InventorySlot *s = &p->inventory[i];
		if (s->item_class != cls || (cls != 7 && s->item_index != v)) continue;
		if (!separate) return 0;
		if (s->enabled) amount -= s->amount;
	}
	return amount > 0 ? amount : 0;
}

int game_slots_used(const Player *p)
{
	int n = (p->quest.items & VQ_POWDER) != 0;
	for (int i = 0; i < 32; i++) if (p->inventory[i].item_class > 0) n++;
	if (p->items & ITEM_BOOMERANG) n += inventory_unrepresented(p, 6, 0, 1, false);
	if (p->items & ITEM_BOW) n += inventory_unrepresented(p, 7, 0, 1, false);
	if (p->items & ITEM_HOOKSHOT) n += inventory_unrepresented(p, 19, 0, 1, false);
	if (p->items & ITEM_CAPE) n += inventory_unrepresented(p, 9, 0, 1, false);
	for (int i = 0; i < 6; i++) if (rod_mask(p) & (1u << i)) n += inventory_unrepresented(p, 39, i, 1, false);
	for (int i = 0; i < 4; i++) if (p->rings & (1u << i)) n += inventory_unrepresented(p, 38, i, 1, false);
	for (int i = 0; i < 3; i++) if (p->orbs[i]) n += inventory_unrepresented(p, 33, i, 1, false);
	for (int i = 0; i < FOOD_COUNT; i++) if (p->food[i]) n += inventory_unrepresented(p, 13, i, 1, false);
	n += inventory_unrepresented(p, 36, 0, p->potions, true);
	n += inventory_unrepresented(p, 36, 1, p->potion_extra[0], true);
	n += inventory_unrepresented(p, 36, 2, p->potion_extra[1], true);
	n += inventory_unrepresented(p, 36, 3, p->antidotes, true);
	n += inventory_unrepresented(p, 36, 4, p->potion_extra[2], true);
	return n;
}

static int *inventory_stock(Player *p, int cls, int v)
{
	if (cls == 14 && v >= 0 && v < GEM_TYPES) return &p->gems[v];
	if (cls == 23 && v == KINSTONE_UNTYPED) return &p->loot[LOOT_KINSTONE];
	if (cls == 13 && v >= 0 && v < FOOD_COUNT) return &p->food[v];
	if (cls == 33 && v >= 0 && v < 3) return &p->orbs[v];
	if (cls != 36) return NULL;
	switch (v) {
	case 0: return &p->potions;
	case 1: case 2: return &p->potion_extra[v - 1];
	case 3: return &p->antidotes;
	case 4: return &p->potion_extra[2];
	default: return NULL;
	}
}

static int inventory_cell_amount(const Player *p, int cls, int v)
{
	int n = 0;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		const InventorySlot *s = &p->inventory[i];
		if (s->enabled && s->item_class == cls && s->item_index == v) n += s->amount;
	}
	return n;
}

static bool inventory_import_item(Player *p, int cls, int v, int amount, int type)
{
	if (type != 3 && type != 5) {
		/* Disabled cells still belong to Link: a Pikit must keep their identity. */
		if (!inventory_unrepresented(p, cls, v, 1, false)) return true;
	} else {
		amount -= inventory_cell_amount(p, cls, v);
		if (amount <= 0) return true;
	}
	do {
		const int cell = inventory_find_slot(p->inventory, p->bag, p->extra_start_slots, false, cls, v, type);
		if (cell < 0) return false;
		if (type == 3 || type == 5) consumable_add(p, cell, cls, v, type == 5 ? 1 : amount);
		else p->inventory[cell] = (InventorySlot){ cls, v, amount, 1 };
		if (type != 5) return true;
	} while (--amount > 0);
	return true;
}

bool game_inventory_import_legacy(Player *p, int cap)
{
	if (!p || cap < 0) return false;
	bool complete = true;
	static const struct { uint32_t flag; int cls, type; } tools[] = {
		{ ITEM_BOOMERANG, 6, 1 }, { ITEM_BOW, 7, 2 }, { ITEM_HOOKSHOT, 19, 1 }, { ITEM_CAPE, 9, 1 }
	};
	for (unsigned i = 0; i < sizeof tools / sizeof tools[0]; i++)
		if ((p->items & tools[i].flag) && !inventory_import_item(p, tools[i].cls, 0, 0, tools[i].type)) complete = false;
	for (int v = 0; v < 6; v++)
		if ((rod_mask(p) & (1u << v)) && !inventory_import_item(p, 39, v, p->rod_charges[v], 4)) complete = false;
	for (int v = 0; v < 4; v++)
		if ((p->rings & (1u << v)) && !inventory_import_item(p, 38, v, 0, 1)) complete = false;
	const int classes[] = {13, 33, 36};
	for (unsigned c = 0; c < sizeof classes / sizeof classes[0]; c++) {
		const int cls = classes[c], variants = cls == 13 ? FOOD_COUNT : cls == 33 ? 3 : 5;
		for (int v = 0; v < variants; v++) {
			int *stock = inventory_stock(p, cls, v);
			if (*stock > 0 && !inventory_import_item(p, cls, v, *stock, cls == 36 ? 5 : 3)) complete = false;
			const int represented = inventory_cell_amount(p, cls, v);
			if (represented >= *stock) *stock = represented;
		}
	}
	/* Cells already present in an old save must survive a stale zero mirror. */
	for (int v = 0; v <= GEM_TYPES; v++) {
		const int cls = v == GEM_TYPES ? 23 : 14, variant = v == GEM_TYPES ? KINSTONE_UNTYPED : v;
		int *stock = inventory_stock(p, cls, variant);
		const int represented = inventory_cell_amount(p, cls, variant);
		if (represented > *stock) *stock = represented;
	}
	game_inventory_sync_gems(p);
	/* Older saves may own more than today's challenge allows. Keep them all. */
	return complete && game_slots_used(p) <= cap;
}

bool game_inventory_add_stock(Player *p, int cap, int cls, int v, int amount)
{
	if (!p || cap < 0 || amount <= 0 || amount > MAX_LOOT) return false;
	if (cls != 13 && cls != 33 && cls != 36 && cls != 35 && cls != 48 && !gem_bag_item(cls)) return false;
	Player next = *p;
	/* Existing legacy quantities are imported before adding anything new. */
	game_inventory_import_legacy(&next, cap);
	if (gem_bag_item(cls)) {
		if (!game_inventory_add_treasure(&next, cap, cls, v, amount)) return false;
	} else {
		int *stock = inventory_stock(&next, cls, v);
		if (cls == 35 || cls == 48) {
			const int cell = stock_slot(&next, cap, cls, v, amount, 0);
			if (cell < 0) return false;
			consumable_add(&next, cell, cls, v, amount);
		} else {
			if (!stock) return false;
			const int existing = inventory_cell_amount(&next, cls, v);
			/* A partial migration cannot hide an old quantity and award it twice. */
			if (existing < *stock) return false;
			const int limit = cls == 13 ? MAX_FOOD : cls == 36 ? MAX_POTIONS : MAX_LOOT;
			if (existing > limit - amount) return false;
			int left = amount;
			do {
				const int cell = consumable_slot(&next, cls, v);
				if (cell < 0 || (next.inventory[cell].item_class < 0 && game_slots_used(&next) >= cap)) return false;
				consumable_add(&next, cell, cls, v, cls == 36 ? 1 : amount);
				/* Potions occupy individual cells; update the mirror for admission. */
				*stock = existing + amount - (cls == 36 ? --left : 0);
				if (cls != 36) break;
			} while (left > 0);
		}
	}
	const InventorySlot awarded = { cls, v, amount, 1 };
	const int use = game_inventory_item_use(&awarded);
	if (use > USE_BOMB) inventory_refresh_use(&next, use);
	*p = next;
	return true;
}

int game_arrow_capacity(const Player *p) { return p->items & ITEM_ARROW_QUIVER ? 80 : 40; }
int game_bomb_capacity(const Player *p) { return p->items & ITEM_BOMB_BAG ? 16 : 8; }
/* Reserve space for anything currently held by a Pikit, including when rewards arrive. */
static int arrow_room(const Game *g) { int n = game_arrow_capacity(&g->p) - game_stolen_ammo(g, STOLEN_ARROWS); return n > 0 ? n : 0; }
static int bomb_room(const Game *g) { int n = game_bomb_capacity(&g->p) - game_stolen_ammo(g, STOLEN_BOMBS); return n > 0 ? n : 0; }
static int add_stock(int current, int amount, int cap) { return current >= cap ? current : current + amount > cap ? cap : current + amount; }

int game_slot_cap(const Game *g) { return inventory_capacity(g->p.bag, g->p.extra_start_slots) - inventory_columns(g->p.bag, g->p.extra_start_slots) - (g->opt[GO_START_SLOTS] & 3); }

bool game_quest_receive(Game *g, uint32_t item)
{
	if (!g || !item || (item & (item - 1)) || (item & ~VQ_ITEMS_MASK) || (g->p.quest.items & item)) return false;
	if (item == VQ_POWDER && game_slots_used(&g->p) >= game_slot_cap(g)) return false;
	g->p.quest.items |= item; return true;
}

int game_quest_exchange(Game *g, int actor, bool accept)
{
	if (!g) return VQ_UNAVAILABLE;
	bool fits = actor != VQ_POTION_KEEPER || (g->p.quest.items & VQ_POWDER) || game_slots_used(&g->p) < game_slot_cap(g);
	return village_quest_exchange(&g->p.quest, actor, accept, fits);
}

static bool inventory_cell_fits_in(const Player *p, int cap, int i)
{
	return i >= 0 && (i >= 32 || p->inventory[i].item_class >= 0 || game_slots_used(p) < cap);
}

static bool inventory_cell_fits(const Game *g, int i)
{
	return inventory_cell_fits_in(&g->p, game_slot_cap(g), i);
}

static bool slot_free(const Game *g, int what)
{
	const Player *p = &g->p;
	int i = reward_cell(p, what);
	if (i != -2) return inventory_cell_fits(g, i);
	if (what == GOT_POTION || what == GOT_ANTIDOTE)
		return inventory_cell_fits(g, consumable_slot(p, 36, what == GOT_POTION ? 0 : 3));
	if (what == GOT_FOOD) {
		for (int v = 0; v < FOOD_COUNT; v++) if (inventory_cell_fits(g, consumable_slot(p, 13, v))) return true;
		return false;
	}
	return true;
}

const Mask SHOT_MASK = { -3, -3, 2, 2, 0, 0, 0, 0 };

/* Sample every tile or rail quadrant touched by the box, including its far edges. */
bool box_clear_floor(const Game *g, float x, float y, const Mask *m, int margin, bool lower)
{
	if (g->outside) {
		const Box a = { .l = x + (float)m->l - margin, .t = y + (float)m->t - margin, .r = x + (float)m->r + 1 + margin, .b = y + (float)m->b + 1 + margin };
		return !outside_hit(g, g->room, &a);
	}
	const float l = x + (float)m->l - margin, t = y + (float)m->t - margin;
	const float r = x + (float)m->r + 1 + margin - 0.01f, b = y + (float)m->b + 1 + margin - 0.01f;
	const int stride = g->relief.nbridges ? 4 : g->relief.has_rails || g->relief.has_solids || g->relief.push.present || g->relief.altar.w || pezo_here(g) || (g->relief.exact_outline || g->relief.exact_lower) ? WALL_STEP : TILE;
	for (float py = t; py <= b + stride; py += stride) {
		float cy = py > b ? b : py;
		for (float px = l; px <= r + stride; px += stride)
			if (game_wall_floor(g, px > r ? r : px, cy, lower)) return false;
	}
	return true;
}

bool box_clear(const Game *g, float x, float y, const Mask *m, int margin)
{
	return box_clear_floor(g, x, y, m, margin, g->p.lower_floor);
}

bool box_free(const Game *g, float x, float y, const Mask *m) { return box_clear(g, x, y, m, 0); }


static const uint8_t ENEMY_WEIGHT[EN_COUNT][13] = {
	[EN_OCTOROK] = { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0 },
	[EN_KEESE] = { 0, 0, 1, 1, 2, 1, 0, 0, 2, 2, 0, 0, 0 },
	[EN_ROPE] = { 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0 },
	[EN_ZOL] = { 0, 0, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0 },
	[EN_RAT] = { 0, 0, 2, 1, 1, 2, 0, 0, 1, 0, 0, 0, 0 },
	[EN_SOLDIER] = { 0, 3, 3, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	[EN_CRAB] = { 0, 0, 0, 0, 0, 2, 0, 1, 0, 0, 0, 0, 0 },
	[EN_HOARDER] = { 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 0, 3, 0 },
	[EN_POPO] = { 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0 },
	[EN_GIBDO] = { 0, 0, 0, 0, 2, 0, 0, 3, 0, 0, 0, 0, 0 },
	[EN_BUZZ] = { 0, 0, 0, 0, 0, 1, 0, 2, 1, 0, 0, 0, 0 },
	[EN_ROPA] = { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 3, 1 },
	[EN_TEKTITE] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2 },
	[EN_HARDHAT] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0 },
	[EN_SNAP] = { 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2 },
	[EN_POE] = { 0, 0, 0, 0, 2, 0, 0, 0, 2, 1, 0, 0, 2 },
	[EN_MINIMOLDORM] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0 },
	[EN_BLOB] = { 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 1, 0 },
	[EN_BARI] = { 0, 0, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 2 },
	[EN_ARMOS] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3 },
	[EN_LEEVER] = { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0 },
	[EN_WIZZROBE] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 2 },
	[EN_KODONGO] = { 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 3, 1 },
	[EN_HELMASAUR] = { 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0 },
	[EN_EYEGORE] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0 },
	[EN_GELDMAN] = { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0 },
	[EN_GORIYA] = { 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0 },
	[EN_ZAZAK] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0 },
	[EN_ZIRRO] = { 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 1 },
	[EN_BUBBLE] = { 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 0, 1, 1 },
	[EN_SKELETON] = { 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0 },
	[EN_HINOX] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5 },
	[EN_ADVANCED] = { 0, 2, 3, 3, 2, 0, 0, 0, 0, 2, 0, 0, 5 },
	[EN_MACE] = { 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2 },
	[EN_PIKIT] = { 0, 0, 0, 0, 0, 2, 0, 1, 0, 0, 0, 0, 0 },
	[EN_HOVER] = { 0, 0, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0 },
	[EN_KYAMERON_EMITTER] = { 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0 },
};

int game_hazard_weight(int level, int type)
{
	static const uint8_t weights[4][13] = {
		{0,0,0,0,0,1,0,1,1,1,0,1,1},
		{0,0,0,0,0,0,0,2,1,1,0,1,1},
		{0,0,0,0,0,0,0,3,3,3,0,0,4},
		{0,0,0,0,0,0,0,1,1,1,0,1,1},
	};
	if (type == EN_ROLLING_SPIKE) return level >= 7 && level <= 12 && level != 10 ? 1 : 0;
	if (type == EN_GURU || type == EN_GURU_BAR) return level == 4 || level == 7 || level == 8 || level == 11 || level == 12 ? 1 : level == 9 ? 2 : 0;
	return level >= 1 && level <= 12 && type >= EN_CANNON && type <= EN_SPIKEBLOCK ? weights[type - EN_CANNON][level] : 0;
}

int game_stolen_rupees(const Game *g)
{
	int n = 0;
	for (int i = 0; i < MAX_ACTORS; i++) if (g->enemies[i].stolen_kind == STOLEN_RUPEES) n += g->enemies[i].stolen;
	return n;
}
int game_stolen_ammo(const Game *g, int kind)
{
	int n = 0;
	for (int i = 0; i < MAX_ACTORS; i++) if (g->enemies[i].stolen_kind == kind) n += g->enemies[i].stolen;
	return n;
}
void game_restore_stolen(Game *g)
{
	for (int i = 0; i < MAX_ACTORS; i++) enemy_restore_stolen(g, &g->enemies[i]);
}
