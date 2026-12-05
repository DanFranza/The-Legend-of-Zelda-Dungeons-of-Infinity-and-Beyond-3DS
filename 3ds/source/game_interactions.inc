/* Shops, chests and location interactions; included by game.c. */
static bool shop_action(Game *g, bool chests_only)
{
	ShopItem it[SHOP_ITEMS];
	if (!game_shop(g, it)) return false;
	Player *p = &g->p;
	if (p->dir != DIR_UP) return false;
	const float x = p->x, y = p->y - 10;
	int best = -1;
	float distance = 32 * 32;
	for (int i = 0; i < SHOP_ITEMS; i++) {
		if (it[i].sold || it[i].lower != p->lower_floor) continue;
		const float dx = x - it[i].x, dy = y - it[i].y;
		const float d = dx * dx + dy * dy;
		if (d < distance && fabsf(dx) <= 12 && p->y >= it[i].y && p->y <= it[i].y + 40) {
			best = i; distance = d;
		}
	}
	if (best < 0 || (chests_only && it[best].item.cls != 45)) return false;
	if (shop_check(g, it[best])) g->shop_pending = best + 1;
	return true;
}

static bool fixed_chest_action(Game *g)
{
	if (g->outside || !g->nfixed_chests || g->p.dir != DIR_UP) return false;
	const int cell = g->cy * DUN_GRID + g->cx;
	const float x = g->p.x, y = g->p.y - 14;
	for (int i = 0; i < g->nfixed_chests; i++) {
		const FixedChest *s = &g->fixed_chests[i];
		const RtRect *q = &s->rect;
		if (s->lower != g->p.lower_floor || x < q->x || x >= q->x + q->w || y < q->y || y >= q->y + q->h) continue;
		if (g->fixed_chest_open[cell] & (1u << i)) return true;
		const uint32_t salt = 481u + (unsigned)i;
		const bool random = q->kind == RT_CHEST_FIXED_RANDOM || q->kind == RT_CHEST_FIXED_LARGE;
		const bool cursed = q->kind == RT_CHEST_FIXED_RANDOM && chest_cursed(g, salt);
		const uint32_t roll = cell_hash(g, salt);
		Reward r = {0};
		if (!cursed) {
			if (random) r = chest_reward(g, q->kind == RT_CHEST_FIXED_LARGE, salt);
			else if (q->kind == RT_CHEST_FIXED_RUPEES) r = reward_make(g, 40, REWARD_CHEST, roll, NULL);
			else if (q->kind == RT_CHEST_FIXED_GEM) r = reward_make(g, 14, REWARD_CHEST, roll, NULL);
			else r = reward_make(g, 5, REWARD_CHEST, roll, NULL);
		}
		if (chest_can_start(g, r, cursed)) {
			g->fixed_chest_open[cell] |= (uint8_t)(1u << i);
			const bool large = q->kind == RT_CHEST_FIXED_LARGE;
			chest_start(g, r, salt, cursed, false, q->x + q->w / 2.0f,
			    large ? q->y + 6 : q->y + q->h / 2.0f + 2);
		}
		return true;
	}
	return false;
}

/* Zora trades the two selected identified gems. Until an original prize's item class is
   implemented, leave both gems untouched; legacy untyped gems are never guessed. */
static void zora_exchange(Game *g, int first, int second)
{
	Player *p = &g->p; int counts[GEM_TYPES];
	if (first < 0 || first >= GEM_TYPES || second < 0 || second >= GEM_TYPES) return;
	memcpy(counts, p->gems, sizeof counts);
	if (counts[first] <= 0 || --counts[first] < 0 || counts[second] <= 0) return;
	counts[second]--;
	const int hi = first > second ? first : second, lo = first > second ? second : first;
	GemReward reward; if (!gem_reward(hi, lo, &reward)) return;
	if (reward.item_class == 35) reward.item_index = game_irand(g, 0, SODA_FLAVORS - 1);
	if (reward.item_class == 13) reward.item_index = game_food_pick(reward.item_index, game_rnd(g));
	bool fallback = false, supported = true;
	switch (reward.item_class) {
	case 0: fallback = (p->items & ITEM_ARROW_QUIVER) != 0; break;
	case 2: fallback = p->bag >= MAX_INVENTORY_BAG_LEVEL || (g->challenges & CH_TINY_INVENTORY); break;
	case 4: fallback = (p->items & ITEM_BOMB_BAG) != 0; break;
	case 15: fallback = (p->items & ITEM_GEM_BAG) != 0; break;
	case 7: fallback = (p->items & ITEM_BOW) != 0; break;
	case 9: fallback = (p->items & ITEM_CAPE) != 0; break;
	case 39: fallback = (rod_mask(p) & (1u << reward.item_index)) != 0; break;
	case 38: fallback = (p->rings & (1u << reward.item_index)) != 0; break;
	case 24: fallback = (p->items & ITEM_LAMP) != 0 || game_no_lights(g); break;
	case 33: if (reward.item_index < 0 || reward.item_index >= 3) supported = false; break;
	case 34: fallback = (p->pendants & (1u << reward.item_index)) || (reward.item_index == PEND_DIRECTION && ((g->challenges & CH_NO_MAP) || g->opt[GO_NO_MAP])); break;
	case 44: fallback = g->swordless || p->sword >= MAX_SWORD; break;
	case 41: fallback = p->shield >= MAX_SHIELD; break;
	case 46: fallback = p->tunic >= MAX_TUNIC; break;
	case 16: fallback = p->glove >= MAX_GLOVE; break;
	case 18: fallback = p->maxhp >= game_max_hp(g); break;
	case 1: case 5: case 13: case 27: case 35: break;
	case 36: if (reward.item_index < 0 || reward.item_index > 4) supported = false; break;
	default: supported = false; break;
	}
	if (!supported && !fallback) { dialogue_open(&g->dlg, "That gem prize is not available yet.\\Your gems are safe."); return; }
	/* Do not consume gems when the whole ammunition prize would not fit. */
	if (!fallback && ((reward.item_class == 1 && reward.amount > arrow_room(g) - p->quiver) ||
	    (reward.item_class == 5 && reward.amount > bomb_room(g) - p->bombs) ||
	    (reward.item_class == 27 && (p->magic >= MAX_MAGIC || game_cursed(g, CE_MAGIC))))) { refuse_full(g); return; }
	if (!fallback && reward.item_class == 33 && (p->orbs[reward.item_index] + held_consumable(g, 33, reward.item_index) + reward.amount > MAX_LOOT)) { refuse_full(g); return; }
	if (!fallback && reward.item_class == 13 && (reward.item_index < 0 || reward.item_index >= FOOD_COUNT ||
	    p->food[reward.item_index] + held_consumable(g, 13, reward.item_index) + reward.amount > MAX_FOOD)) { refuse_full(g); return; }
	if (!fallback && reward.item_class == 36) {
		const int n = reward.item_index == 0 ? p->potions : reward.item_index == 3 ? p->antidotes : p->potion_extra[reward.item_index == 4 ? 2 : reward.item_index - 1];
		if (n + held_consumable(g, 36, reward.item_index) >= MAX_POTIONS) { refuse_full(g); return; }
	}
	/* A pair may free the very cell its reward needs; check before committing. */
	Player paid = *p;
	memcpy(paid.gems, counts, sizeof counts);
	inventory_update_gem_counts(&paid);
	const int cap = game_slot_cap(g);
	if (!fallback && reward.item_class == 35) {
		if (soda_slot(g, &paid, cap, reward.item_index, reward.amount) < 0) { refuse_full(g); return; }
	}
	const bool stock_reward = !fallback && (reward.item_class == 13 || reward.item_class == 33 || reward.item_class == 35 || reward.item_class == 36);
	if (stock_reward && !game_inventory_add_stock(&paid, cap, reward.item_class, reward.item_index,
	    reward.item_class == 36 ? 1 : reward.amount)) { refuse_full(g); return; }
	int item_cell = -1;
	if (!fallback && (reward.item_class == 7 || reward.item_class == 9 || reward.item_class == 38 || reward.item_class == 39)) {
		const int type = reward.item_class == 7 ? 2 : reward.item_class == 39 ? 4 : 1;
		item_cell = inventory_find_slot(paid.inventory, paid.bag, paid.extra_start_slots, false, reward.item_class, reward.item_index, type);
		if (!inventory_cell_fits_in(&paid, cap, item_cell)) { refuse_full(g); return; }
	}
	*p = paid;
	if (fallback) {
		const int min = (hi + 1) * (lo + 1) > 25 ? (hi + 1) * (lo + 1) : 25;
		const int amount = (game_irand(g, min, min * 3) + 2) / 5 * 5;
		add_rupees(g, amount); g->got = GOT_RUPEES;
		reward = (GemReward){40, 0, amount};
	} else switch (reward.item_class) {
	case 0: p->items |= ITEM_ARROW_QUIVER; g->got = GOT_ARROW_QUIVER; break;
	case 2: p->bag++; game_inventory_compact(g); g->got = GOT_BAG; break;
	case 4: p->items |= ITEM_BOMB_BAG; g->got = GOT_BOMB_BAG; break;
	case 15: give_treasure_bag(p); g->got = GOT_GEM_BAG; break;
	case 35: g->got_index = reward.item_index; g->got = GOT_SODA; break;
	case 7: p->items |= ITEM_BOW; g->got = GOT_BOW; break;
	case 9: p->items |= ITEM_CAPE; g->got = GOT_CAPE; break;
	case 39: p->rod_owned |= 1u << reward.item_index; p->rod_kind = reward.item_index; p->rod_charges[reward.item_index] = reward.amount; g->got = GOT_ROD_VARIANT; break;
	case 38: p->rings |= 1u << reward.item_index; p->ring_kind = reward.item_index; g->got = GOT_RING; break;
	case 24: p->items |= ITEM_LAMP; g->got = GOT_LAMP; break;
	case 33: p->orb_kind = reward.item_index; g->got = GOT_ORB; break;
	case 34: p->pendants |= 1u << reward.item_index; g->got_index = reward.item_index; g->got = GOT_PENDANT; break;
	case 44: p->sword++; g->got = GOT_SWORD; break;
	case 41: p->shield++; g->got = GOT_SHIELD; break;
	case 46: p->tunic++; g->got = GOT_TUNIC; break;
	case 16: p->glove++; g->got = GOT_GLOVE; break;
	case 18: take_container(g); g->got = GOT_CONTAINER; break;
	case 1: p->quiver = add_stock(p->quiver, reward.amount, arrow_room(g)); g->got = GOT_ARROWS; break;
	case 5: p->bombs = add_stock(p->bombs, reward.amount, bomb_room(g)); g->got = GOT_BOMBS; break;
	case 13: g->got_index = reward.item_index; g->got = GOT_FOOD; break;
	case 27: add_magic(g, reward.amount * 32); g->got = GOT_MAGIC; break;
	case 36:
		if (reward.item_index == 3) g->got = GOT_ANTIDOTE;
		else { p->potion_kind = reward.item_index == 4 ? 3 : reward.item_index; g->got = GOT_POTION; }
		break;
	}
	if (stock_reward) inventory_refresh_use(p, reward.item_class == 13 ? USE_FOOD : reward.item_class == 33 ? USE_ORB :
	    reward.item_class == 35 ? USE_SODA : reward.item_index == 3 ? USE_ANTIDOTE : USE_POTION);
	if (item_cell >= 0) {
		InventorySlot *s = &p->inventory[item_cell];
		*s = (InventorySlot){ reward.item_class, reward.item_index, reward.item_class == 39 ? reward.amount : 0, 1 };
		if (reward.item_class == 38 || reward.item_class == 39)
			inventory_refresh_use(p, reward.item_class == 38 ? USE_RING : USE_ROD);
	}
	g->got_timer = 150; g->events |= EV_ITEM;
	g->zora_reward = (Reward){ reward.item_class, reward.item_index, reward.amount };
	if (p->items & ITEM_GEM_BAG) game_inventory_sync_gems(p);
}

static void zora_pay(Game *g)
{
	g->zora_reward = (Reward){0};
	g->zora_tick = 150;
	int total = 0;
	for (int i = 0; i < GEM_TYPES; i++) total += g->p.gems[i];
	if (total < 2) {
		dialogue_open(&g->dlg, g->p.loot[LOOT_GEM] ? "Bring two identified gems.\\Old gems have no recorded color." : "Bring me two gems."); return;
	}
	g->gem_trade_active = true; g->gem_trade_first = -1; g->gem_trade_cursor = 0;
	while (g->gem_trade_cursor < GEM_TYPES - 1 && g->p.gems[g->gem_trade_cursor] == 0) g->gem_trade_cursor++;
}

static void zora_input(Game *g, const Input *in)
{
	if (in->pressed & (IN_SWORD | IN_PAUSE)) { g->gem_trade_active = false; return; }
	const int delta = (in->pressed & IN_RIGHT) ? 1 : (in->pressed & IN_LEFT) ? -1 :
	    (in->pressed & IN_DOWN) ? 3 : (in->pressed & IN_UP) ? -3 : 0;
	if (delta) g->gem_trade_cursor = (g->gem_trade_cursor + GEM_TYPES + delta) % GEM_TYPES;
	if (!(in->pressed & IN_ACTION)) return;
	const int selected = g->gem_trade_cursor, available = g->p.gems[selected] - (g->gem_trade_first == selected ? 1 : 0);
	if (available <= 0) { g->events |= EV_ERROR; return; }
	if (g->gem_trade_first < 0) {
		g->gem_trade_first = selected;
		if (available < 2)
			for (int i = 1; i < GEM_TYPES; i++) {
				const int next = (selected + i) % GEM_TYPES;
				if (g->p.gems[next]) { g->gem_trade_cursor = next; break; }
			}
		return;
	}
	const int first = g->gem_trade_first; g->gem_trade_active = false;
	g->zora_tick = 150;
	zora_exchange(g, first, selected);
}

bool game_zora_reachable(const Game *g)
{
	const Player *p = &g->p;
	if (g->outside || g->tent || game_room_kind(g) != ROOM_SECRET_ZORA) return false;
	const float x = p->x + DX[p->dir] * 18, y = p->y + DY[p->dir] * 18;
	return x >= 6 * TILE && x < 10 * TILE && y >= 4 * TILE && y < 6 * TILE &&
	    p->lower_floor == prop_floor(g, (int)x / TILE, (int)y / TILE);
}

/* A bush the sword or a blast cuts: the marked ones hold bombs, which are the way into the castle; the others drop what a pot does. */
static void cut_bush(Game *g, int i)
{
	const OutsideBush *b = &OUTSIDE_BUSHES[i];
	g->bush_alive[i] = false;
	g->events |= EV_BREAK;
	if (b->bombs > 0) game_spawn_pickup(g, b->x + 8, b->y + 8, PICK_BOMBS, combat_bomb_amount(0, game_rnd(g)));
	else game_drop_pot(g, b->x + 8, b->y + 8);
}

static bool cut_bush_ahead(Game *g)
{
	static const float SPREAD[3] = { 0, -6, 6 };
	const Player *p = &g->p;
	for (int k = 0; k < 3; k++) {
		const float x = p->x + DX[p->dir] * 14 + (DX[p->dir] ? 0 : SPREAD[k]);
		const float y = p->y - 2 + DY[p->dir] * 14 + (DY[p->dir] ? 0 : SPREAD[k]);
		for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) {
			const OutsideBush *b = &OUTSIDE_BUSHES[i];
			if (!g->bush_alive[i] || b->cell != g->room || x < b->x || x >= b->x + 16 || y < b->y || y >= b->y + 16) continue;
			cut_bush(g, i);
			return true;
		}
	}
	return false;
}

/* Whatever a player's projectile passes over: an arrow, the boomerang or the hookshot cut the bush and fly on (CheckProjectileCollision). */
static void cut_bushes_in(Game *g, float x0, float y0, float x1, float y1)
{
	if (!g->outside) return;
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) {
		const OutsideBush *b = &OUTSIDE_BUSHES[i];
		if (g->bush_alive[i] && b->cell == g->room && x1 > b->x && x0 < b->x + 16 && y1 > b->y && y0 < b->y + 16) cut_bush(g, i);
	}
}

static float rect_dist(float x, float y, float l, float t, float r, float b)
{
	return dist(x, y, x < l ? l : x > r ? r : x, y < t ? t : y > b ? b : y);
}

/* A blast cuts the bushes within BlastRadius_PickupObjs (32) and bursts the castle gate if its 16-pixel circle (BlastRadius_Doors) reaches it. */
static void outside_blast(Game *g, float x, float y)
{
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) {
		const OutsideBush *b = &OUTSIDE_BUSHES[i];
		if (g->bush_alive[i] && b->cell == g->room && rect_dist(x, y, b->x, b->y, b->x + 16, b->y + 16) < 32) cut_bush(g, i);
	}
	if (!g->door_open && g->room == OUTSIDE_DOOR[0] &&
	    rect_dist(x, y, OUTSIDE_DOOR[1], OUTSIDE_DOOR[2], OUTSIDE_DOOR[1] + OUTSIDE_DOOR[3], OUTSIDE_DOOR[2] + OUTSIDE_DOOR[4]) < 16) {
		g->door_open = true;
		g->door_time = 0;
		g->events |= EV_SECRET;
	}
}

static bool frog_talk(Game *g);
static void break_pot_floor(Game *g, int tx, int ty, bool lower);
static void break_pot(Game *g, int tx, int ty);

static bool prop_floor(const Game *g, int tx, int ty)
{
 if(tx<0 || ty<0 || tx>=COLS || ty>=ROWS){
  float x=tx*TILE+8,y=ty*TILE+8;const Game *q=room_query(g,&x,&y);
  return q?prop_floor(q,(int)x/TILE,(int)y/TILE):false;
 }
	if (altar_slot(g, tx, ty) >= 0) return g->relief.altar_lower;
	if (tx == g->key_x && ty == g->key_y) return g->key_lower;
	const int tile = g->tiles[ty][tx];
	if (tile >= TILE_KINSTONE && tile <= TILE_KINSTONE_CHEST_1) return g->kinstone_lower;
	if (tile == TILE_CHEST_OPEN) {
		for (int i = 0; i < g->nkinstone_sites; i++)
			if (ty == g->kinstone_sites[i].y + 1 && (tx == g->kinstone_sites[i].x || tx == g->kinstone_sites[i].x - 1))
				return g->kinstone_lower;
		if (!g->nkinstone_sites && g->kinstone_x >= 0 && ty == g->kinstone_y + 1 &&
		    (tx == g->kinstone_x || tx == g->kinstone_x - 1)) return g->kinstone_lower;
	}
	if (tx == g->key_pot_x && ty == g->key_pot_y) return g->key_lower;
	return game_floor_at(g, tx * TILE + 8, ty * TILE + 8);
}

/* A lifts pots and opens a chest from its south side. */
/* Remove a pot, exposing its switch when it hides one. */
static int altar_pot_drop(const Game *g, int slot)
{
	const int group = g->relief.altar_row[slot] == 'P';
	return combat_pick_drop(false, true, true, false, false, false, false, cell_hash(g, 150u + (uint32_t)group));
}

static bool remove_pot(Game *g, int x, int y, bool lift)
{
	const bool has_switch = x == g->switch_x && y == g->switch_y;
	g->tiles[y][x] = has_switch ? TILE_SWITCH : 0;
	const bool key = !g->outside && g->level > 0 && x == g->key_pot_x && y == g->key_pot_y;
	if (key) {
		g->key_pot_x = g->key_pot_y = -1;
		release_objective_key(g, x * TILE + 8, y * TILE + 8);
	}
	const int slot = altar_slot(g, x, y);
	if (slot >= 0) {
		const int drop = altar_pot_drop(g, slot);
		g->altar_looted[g->cy * DUN_GRID + g->cx] |= (uint8_t)(1u << slot);
		if (lift) g->p.carry_pot_drop = drop;
		else game_drop_item_floor(g, x * TILE + 8, y * TILE + 8, drop, 0, g->relief.altar_lower);
	}
	return has_switch || key || slot >= 0;
}

static void crystal_toggle(Game *g)
{
	if (g->crystal_cooldown) return;
	/* Do not raise a block on Link. */
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++)
		if ((g->tiles[y][x] == TILE_RED_DOWN || g->tiles[y][x] == TILE_BLUE_DOWN) &&
		    mask_overlap_rect(&MASK_LINK_WALL, g->p.x, g->p.y + LINK_ORIGIN_Y, x * TILE, y * TILE, (x + 1) * TILE, (y + 1) * TILE)) return;
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) {
		uint8_t *t = &g->tiles[y][x];
		if (*t == TILE_RED_UP || *t == TILE_BLUE_UP) (*t)++;
		else if (*t == TILE_RED_DOWN || *t == TILE_BLUE_DOWN) (*t)--;
	}
	g->crystal_blue = !g->crystal_blue; g->crystal_cooldown = 25; g->events |= EV_ITEM;
}

static void moon_pearl_step(Game *g)
{
	if (!(g->p.items & ITEM_MOON_PEARL) || g->outside || g->crystal_cooldown) return;
	const Player *p = &g->p;
	if (g->pearl_gate) {
		const int i = g->pearl_gate - 1;
		if (dist(p->x, p->y, (i % COLS) * TILE + 8, (i / COLS) * TILE + 8) <= 44) return;
		g->pearl_gate = 0;
	}
	for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) {
		if ((g->tiles[y][x] != TILE_RED_UP && g->tiles[y][x] != TILE_BLUE_UP) ||
		    game_floor_at(g, x * TILE + 8, y * TILE + 8) != p->lower_floor) continue;
		const float dx = p->x - fminf(fmaxf(p->x, x * TILE), (x + 1) * TILE);
		const float dy = p->y - fminf(fmaxf(p->y, y * TILE), (y + 1) * TILE);
		if (dx * dx + dy * dy <= 32 * 32) {
			const bool color = g->crystal_blue;
			crystal_toggle(g);
			if (g->crystal_blue != color) g->pearl_gate = y * COLS + x + 1;
			return;
		}
	}
}

static int kinstone_match(const Game *g)
{
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		const InventorySlot *s = &g->p.inventory[i];
		if (s->enabled && s->item_class == 23 && s->item_index == g->kinstone_color && s->amount > 0) return i;
	}
	return -1;
}

void game_kinstone_answer(Game *g, bool accept)
{
	if (!g->kinstone_offer) return;
	g->kinstone_offer = false;
	const int x = g->kinstone_x, y = g->kinstone_y;
	if (!accept || x < 0 || x >= COLS || y < 0 || y >= ROWS ||
	    g->tiles[y][x] != TILE_KINSTONE + g->kinstone_color) return;
	if (kinstone_state(g) & LOOTED_KINSTONE_FUSED) return;
	int cell = kinstone_match(g);
	if (cell < 0 || !consumable_remove_at(g, cell, 23, g->kinstone_color)) return;
	mark_kinstone(g, LOOTED_KINSTONE_FUSED);
	g->kinstone_timer = KINSTONE_FUSE_TICKS;
}

static bool recover_inventory_pickup(Game *g, int payload);

static Reward kinstone_reward(Game *g, int side)
{
	const unsigned salt = 113u + (unsigned)side + (unsigned)(g->kinstone_active + 1) * 29u;
	uint32_t rng = cell_hash(g, salt) | 1u;
	const RewardPresence present = reward_presence(g);
	Reward r = reward_roll(g, REWARD_KIN_GREEN + g->kinstone_color, &rng, &present, NULL);
	if (!r.amount) r = g->opt[GO_NO_FOOD] ? (Reward){40,0,5} : reward_make(g, 13, REWARD_CHEST, xs(&rng), NULL);
	return r;
}

static void use_tile(Game *g, bool sword)
{
	if (sword && g->outside && cut_bush_ahead(g)) return;
	int tx = (int)floorf((g->p.x + DX[g->p.dir] * 14) / TILE), ty = (int)floorf((g->p.y + DY[g->p.dir] * 14) / TILE);
	if (!sword && fixed_chest_action(g)) return;
	if (!sword && g->outside && frog_talk(g)) return;
	if (!sword && game_zora_reachable(g)) { zora_pay(g); return; }
	if (tx < 1 || ty < 1 || tx >= COLS - 1 || ty >= ROWS - 1) return;
	uint8_t *t = &g->tiles[ty][tx];
	const int row_slot = altar_slot(g, tx, ty);
	if (row_slot >= 0 && g->p.lower_floor != g->relief.altar_lower) return;
	if (g->nkinstone_sites > 0 && (*t >= TILE_KINSTONE && *t <= TILE_KINSTONE_CHEST_1)) {
		if (g->p.lower_floor != g->kinstone_lower) return;
		int i = 0;
		for (; i < g->nkinstone_sites; i++) {
			const bool chest = *t >= TILE_KINSTONE_CHEST_0;
			const int x = g->kinstone_sites[i].x - (*t == TILE_KINSTONE_CHEST_0);
			const int y = g->kinstone_sites[i].y + chest;
			if (tx == x && ty == y) break;
		}
		if (i == g->nkinstone_sites) return;
		select_kinstone_site(g, i);
	}
	if (*t >= TILE_KINSTONE && *t < TILE_KINSTONE + KINSTONE_TYPES) {
		if(g->p.lower_floor!=g->kinstone_lower)return;
		if (!sword && tx == g->kinstone_x && ty == g->kinstone_y) {
			if (kinstone_match(g) >= 0) g->kinstone_offer = true;
			else dialogue_open(&g->dlg, "No matching kinstones found.");
		}
		return;
	}
	if (*t == TILE_KINSTONE_CHEST_0 || *t == TILE_KINSTONE_CHEST_1) {
		if (sword || g->p.dir != DIR_UP || g->p.lower_floor != g->kinstone_lower) return;
		const int side = *t - TILE_KINSTONE_CHEST_0;
		const Reward r = kinstone_reward(g, side);
		if (!chest_can_start(g, r, false)) return;
		mark_kinstone(g, side ? LOOTED_KINSTONE_RIGHT : LOOTED_KINSTONE_LEFT);
		*t = TILE_CHEST_OPEN;
		chest_start(g, r, 0, false, false, tx * TILE + 8, ty * TILE + 10);
		return;
	}
	if (*t == TILE_KEY_CHEST) {
		if (sword || g->p.dir != DIR_UP || g->p.lower_floor != g->key_lower) return;
		if (g->p.keys >= MAX_KEYS) { refuse_full(g); return; }
		const int cell = g->cy * DUN_GRID + g->cx;
		g->looted[cell] |= LOOTED_OBJECTIVE_KEY;
		g->key_chest_open[cell / 32] |= 1u << (cell % 32);
		*t = TILE_KEY_CHEST_OPEN;
		chest_start(g, (Reward){20,0,1}, 0, false, false, tx * TILE + 8, ty * TILE + 10);
		return;
	}
	if (*t == TILE_QUEST_BUSH && sword) {
		if (game_quest_receive(g, VQ_BOOK)) { *t = 0; g->events |= EV_BREAK | EV_ITEM; dialogue_open(&g->dlg, "You found a book!"); }
		return;
	}
	if ((*t == TILE_CRYSTAL || *t == 5 || *t == 6) &&
	    prop_floor(g, tx, ty) != g->p.lower_floor) return;
	if (*t == TILE_CRYSTAL && sword) { crystal_toggle(g); return; }
	if (*t == 5) {
		/* The blade cuts pots when its collision becomes active; A lifts them. */
		if (sword || g->p.carry || g->p.state != PS_FREE) return;
		g->p.carry_pot_drop = DROP_NONE;
		remove_pot(g, tx, ty, true);
		g->p.carry_orb = 0;
		g->p.state = PS_LIFT;
		g->p.st = LIFT_TICKS;
	} else if (*t == 6 && !sword) {
		torch_light_up(g, tx, ty); /* Interact: A against an unlit torch */
	} else if (*t == 11 && !sword && g->p.dir == DIR_RIGHT) {
		/* The original only offers the save to a Link facing the tent from its left. */
		g->tent_ask = true;
	} else if (*t == 7 || *t == TILE_LARGE_CHEST || *t == TILE_ALTAR_CHEST) {
		if (sword || g->p.dir != DIR_UP || prop_floor(g, tx, ty) != g->p.lower_floor ||
		    (*t == TILE_ALTAR_CHEST && row_slot < 0)) return;
		const uint32_t salt = *t == TILE_ALTAR_CHEST ? 160u + 20u * (unsigned)row_slot : 0;
		const bool large = *t == TILE_LARGE_CHEST;
		const bool cursed = !large && chest_cursed(g, salt);
		const Reward reward = cursed ? (Reward){0} : chest_reward(g, large, salt);
		if (!chest_can_start(g, reward, cursed)) return;
		if (g->level > 0) {
			const int cell = g->cy * DUN_GRID + g->cx;
			if (*t == TILE_ALTAR_CHEST) g->altar_looted[cell] |= (uint8_t)(1u << row_slot);
			else g->looted[cell] |= 1;
		}
		*t = large ? TILE_LARGE_CHEST_OPEN : TILE_CHEST_OPEN;
		chest_start(g, reward, salt, cursed, false, tx * TILE + 8, ty * TILE + (large ? 2 : 10));
	}
}

/* oLink_Step calls Interact before Facing_Check and before applying vx/vy.
   A small held Circle Pad direction must not turn Link away or move him out
   of an already valid chest interaction before the button is processed. */
static bool chest_before_move(Game *g)
{
 if(g->outside || g->p.dir!=DIR_UP)return false;
 const int cell=g->cy*DUN_GRID+g->cx;
 const float x=g->p.x,y=g->p.y-14;
 for(int i=0;i<g->nfixed_chests;i++){
  const FixedChest *s=&g->fixed_chests[i];const RtRect *q=&s->rect;
  if(s->lower==g->p.lower_floor && !(g->fixed_chest_open[cell]&(1u<<i)) &&
     x>=q->x && x<q->x+q->w && y>=q->y && y<q->y+q->h){
   fixed_chest_action(g);return g->chest.tick || g->dlg.active;
  }
 }
 const int tx=(int)floorf(x/TILE),ty=(int)floorf(y/TILE);
 if(tx>=1 && tx<COLS-1 && ty>=1 && ty<ROWS-1){
  const int t=g->tiles[ty][tx];
  if(t==7 || t==TILE_LARGE_CHEST || t==TILE_ALTAR_CHEST || t==TILE_KEY_CHEST ||
     t==TILE_KINSTONE_CHEST_0 || t==TILE_KINSTONE_CHEST_1){
   use_tile(g,false);
   if(g->chest.tick || g->dlg.active)return true;
  }
 }
 /* Shop chests use the normal offer/confirmation path. The filter keeps
    other purchases and activities in their existing input order. */
 return shop_action(g, true);
}

/* Pushing against a locked door spends a key and opens it from both sides; true when it just opened. */
static bool push_door(Game *g)
{
	Player *p = &g->p;
	const int side = DIR_SIDE[p->dir];
	DunSide *e = &g->edges[side];
	const bool lateral = horizontal(side);
	const float along = lateral ? p->y : p->x;
	const float front = side == SIDE_TOP ? p->y + WT : side == SIDE_BOTTOM ? ROOM_H - p->y - WB :
	    side == SIDE_LEFT ? p->x + WL : ROOM_W - p->x - WR;
	if (front > TILE + 10) return false;
	int slot = -1, tile = 0;
	float nearest = DUN_DOOR_HALF + 16;
	for (int k = 0; k < e->n; k++) {
		const int t = e->tile[k];
		if ((e->lower[k] != 0) != p->lower_floor || (t != 8 && t != 9)) continue;
		const float centre = e->pos[k] + (lateral ? -(WT + WB) / 2 : 0);
		const float delta = fabsf(centre - along);
		if (delta > nearest) continue;
		/* Test the approach with this panel temporarily open. The real lock,
		   walls, props and other floor stay intact until the key is spent. */
		e->tile[k] = 0;
		const float depth = fmaxf(0, front - TILE);
		const float x = lateral ? p->x : centre, y = lateral ? centre : p->y;
		const bool clear = player_free(g, x, y) &&
		    door_walk_segment(g, p->x, p->y, x, y) &&
		    door_walk_segment(g, x, y, x + depth * SDX[side], y + depth * SDY[side]);
		e->tile[k] = t;
		if (clear) { nearest = delta; slot = k; tile = t; }
	}
	if (slot < 0) return false;
	if (tile == 9) {
		const int hint = in_boss_arena(g) || final_gate_cell(g) ? GOT_SEALED_DOOR : GOT_SWITCH_DOOR;
		if (g->got != hint || !g->got_timer) { say(g, hint, 90); g->events |= EV_LOCKED; }
		return false;
	}
	bool royal = g->level == 6 && g->dun.map[g->cy][g->cx] == 1 && side == SIDE_TOP;
	const bool master = (p->items & ITEM_MASTER_KEY) != 0;
	if (royal ? !(p->quest.items & VQ_TREASURE_KEY) : !master && p->keys <= 0) {
		const int hint = royal ? GOT_ROYAL_KEY : GOT_NEED_KEY;
		if (g->got == hint && g->got_timer > 0) return false;
		say(g, hint, 90);
		g->events |= EV_LOCKED;
		return false;
	}
	if (royal) p->quest.items &= ~VQ_TREASURE_KEY; else if (!master) p->keys--;
	const int cell = g->cy * DUN_GRID + g->cx, pos = e->pos[slot];
	g->unlocked_doors[cell][side] |= 1u << e->id[slot];
	/* Keep the existing map/quest flag, without treating every door on
	   this side as opened or revealing a nearby bomb passage. */
	if (g->secret_edge[side] < 0) g->opened[cell] |= (uint8_t)(1 << side);
	const int nx = g->cx + SDX[side], ny = g->cy + SDY[side], back = (side + 2) % 4;
	if (nx >= 0 && ny >= 0 && nx < DUN_GRID && ny < DUN_GRID && g->dun.map[ny][nx] >= 0) {
		DunSide linked[4]; dungeon_openings(&g->dun, nx, ny, linked);
		int best = -1, distance = 16;
		for (int i = 0; i < linked[back].n; i++) {
			const int d = abs(linked[back].pos[i] - pos);
			if (linked[back].status[i] == DOOR_LOCKED && linked[back].lower[i] == e->lower[slot] && d < distance) {
				best = i; distance = d;
			}
		}
		if (best >= 0) g->unlocked_doors[ny * DUN_GRID + nx][back] |= 1u << linked[back].id[best];
	}
	replace_door_tiles(g, side, pos, p->lower_floor, 8, 0);
	/* Opening the lock does not teleport Link onto the centre line.
	   The next movement uses the same bounded guidance as an open door. */
	g->events |= EV_UNLOCK;
	return true;
}
