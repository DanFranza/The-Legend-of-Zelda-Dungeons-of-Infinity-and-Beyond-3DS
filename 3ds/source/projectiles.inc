/* Player projectiles and inventory use; included by game.c. */
static int free_bomb_slot(const Game *g)
{
	for (int i = 0; i < MAX_BOMBS; i++) if (!g->bombs[i].alive) return i;
	return -1;
}

static void place_bomb(Game *g)
{
	Player *p = &g->p;
	int i = free_bomb_slot(g);
	Bomb *slot = i >= 0 ? &g->bombs[i] : NULL;
	if (!slot || p->bombs <= 0) { g->events |= EV_ERROR; return; }
	float x = p->x + DX[p->dir] * 12, y = p->y + DY[p->dir] * 12;
	if (game_wall(g, x, y)) { x = p->x; y = p->y; }
	*slot = (Bomb){ .x = x, .y = y, .fuse = 80, .alive = true, .lower = p->lower_floor };
	p->bombs--;
	g->events |= EV_BOMB_DROP;
}

static void lift_inventory_bomb(Game *g)
{
	Player *p = &g->p;
	const int i = free_bomb_slot(g);
	g->bombs[i] = (Bomb){ .x = p->x, .y = p->y, .fuse = 80, .alive = true, .lower = p->lower_floor };
	p->bombs--;
	g->carry_bomb = i + 1;
	p->state = PS_LIFT; p->st = LIFT_TICKS;
	g->events |= EV_ITEM;
}

static bool lift_placed_bomb(Game *g)
{
	const Player *p = &g->p;
	const float x = p->x + DX[p->dir] * 10, y = p->y + DY[p->dir] * 10;
	for (int i = 0; i < MAX_BOMBS; i++) {
		Bomb *b = &g->bombs[i];
		if (!b->alive || b->fuse <= 0 || b->z > 2 || b->lower != p->lower_floor ||
		    dist(x, y, b->x, b->y) > 12) continue;
		g->carry_bomb = i + 1;
		g->p.state = PS_LIFT; g->p.st = LIFT_TICKS;
		return true;
	}
	return false;
}

static bool throw_inventory_bomb(Game *g)
{
	if (!g->carry_bomb) return false;
	Bomb *b = &g->bombs[g->carry_bomb - 1];
	Player *p = &g->p;
	g->carry_bomb = 0;
	if (!b->alive) return false;
	b->x = p->x; b->y = p->y; b->lower = p->lower_floor; b->z = 18; b->vz = 0.5f;
	b->vx = DX[p->dir] * 4; b->vy = DY[p->dir] * 4;
	b->fuse = 100; /* GameMaker: 40 ticks before flashing, then 60 before the blast. */
	p->carry = false; p->state = PS_THROW; p->st = THROW_TICKS;
	g->hinox_throw_anim = true; /* same carried-bomb sprite during the throw */
	g->events |= EV_BOMB_DROP;
	return true;
}

#define BOMB_RADIUS 24 /* Bomb_CheckLinkDamage and the blast that hurts enemies */

/* Cracked walls and pots feel a wider blast than the 24-pixel one that hurts. */
static void explode_room_props(Game *g,const Bomb *bomb)
{
	const float radius = 30;
	if (g->outside) outside_blast(g, bomb->x, bomb->y);
	for (int y = 1; y < ROWS - 1; y++)
		for (int x = 1; x < COLS - 1; x++)
			if (g->tiles[y][x] == 5 && prop_floor(g, x, y) == bomb->lower && dist(x * TILE + 8, y * TILE + 8, bomb->x, bomb->y) < radius) {
				const bool is_switch = remove_pot(g, x, y, false);
				g->events |= EV_BREAK;
				if (!is_switch) drop_pot_floor(g, x * TILE + 8, y * TILE + 8, bomb->lower);
			}
	for (int s = 0; s < 4 && g->level > 0; s++) {
		int pos;
		bool lower;
		if (!dungeon_secret_door_info(&g->dun, g->cx, g->cy, s, &pos, &lower) || bomb->lower != lower) continue;
		float wx = s == SIDE_LEFT ? 8 : s == SIDE_RIGHT ? ROOM_W - 8 : (float)pos, wy = s == SIDE_TOP ? 8 : s == SIDE_BOTTOM ? ROOM_H - 8 : (float)pos;
		if (dist(wx, wy, bomb->x, bomb->y) > radius + 16 || !dungeon_open_secret(&g->dun, g->cx, g->cy, s)) continue;
		g->opened[g->cy * DUN_GRID + g->cx] |= (uint8_t)(1 << s);
		int nx = g->cx + SDX[s], ny = g->cy + SDY[s];
		if (nx >= 0 && ny >= 0 && nx < DUN_GRID && ny < DUN_GRID && g->dun.map[ny][nx] >= 0)
			g->opened[ny * DUN_GRID + nx] |= (uint8_t)(1 << ((s + 2) % 4));
		read_edges(g, true);
		replace_door_tiles(g, s, pos, lower, 1, 0);
		clear_door_pots(g);
		say(g, GOT_SECRET, 120);
		g->events |= EV_SECRET;
	}
}

static void explode(Game *g,const Bomb *bomb,int enemy_radius)
{
 const Bomb original=*bomb;const int cx=g->cx,cy=g->cy;
 enemies_hit_circle(g,WC_BOMB,original.x,original.y,enemy_radius,original.lower);
 if(original.lower==game_floor_at(g,ROOM_W/2,ROOM_H/2))boss_hit_circle(g,WC_BOMB,original.x,original.y,BOMB_RADIUS);
 if(!room_live(g)){explode_room_props(g,&original);return;}
 const int count=g->room_runtime.count;
 for(int n=0;n<count;n++){
  const RoomGeometry *q=&g->room_runtime.cells[n];
  const float dx=(q->cx-cx)*ROOM_W,dy=(q->cy-cy)*ROOM_H;
  if(original.x<dx-48 || original.x>dx+ROOM_W+48 || original.y<dy-48 || original.y>dy+ROOM_H+48)continue;
  const int prior=room_context_enter(g,dx+128,dy+128);
  Bomb local=original;local.x+=(cx-g->cx)*ROOM_W;local.y+=(cy-g->cy)*ROOM_H;
  explode_room_props(g,&local);room_context_leave(g,prior);
 }
}

static bool update_bombs(Game *g)
{
	for (int i = 0; i < MAX_BOMBS; i++) {
		Bomb *b = &g->bombs[i];
		if (!b->alive) continue;
		if (g->carry_bomb == i + 1) {
			if (g->p.carry || g->p.state == PS_LIFT) { b->x = g->p.x; b->y = g->p.y; b->lower = g->p.lower_floor; continue; }
			g->carry_bomb = 0;
		}
		if (b->z > 0) {
			if (!game_wall_floor(g, b->x + b->vx, b->y, b->lower)) b->x += b->vx; else b->vx = 0;
			if (!game_wall_floor(g, b->x, b->y + b->vy, b->lower)) b->y += b->vy; else b->vy = 0;
			b->z += b->vz; b->vz -= 0.175f;
			if (b->z < 0) b->z = 0;
		}
		if (b->fuse > 0) {
			if (--b->fuse > 0) continue;
			b->blast = 20;
			g->events |= EV_BOMB_BLOW;
			explode(g, b, BOMB_RADIUS);
			float speed;
			int ticks;
			const float hearts = combat_bomb_damage(dist(g->p.x, g->p.y, b->x, b->y), &speed, &ticks);
			if (b->lower == g->p.lower_floor && hearts > 0 && !game_pendant_active(g, PEND_PROTECTION) && game_link_hit(g, b->x, b->y, speed, ticks, hearts)) return true;
		} else if (--b->blast <= 0) b->alive = false;
	}
	return false;
}

static void update_boomerang(Game *g)
{
	Boomerang *b = &g->boomerang;
	if (!b->alive) return;
	const float speed = 3.5f;
	if (!b->back) {
		float nx = b->x + DX[b->dir] * speed, ny = b->y + DY[b->dir] * speed;
		cut_bushes_in(g, nx - 4, ny - 4, nx + 4, ny + 4);
		if (projectile_wall_floor(g, nx, ny, b->lower) || b->travelled >= 80) b->back = true;
		else { b->x = nx; b->y = ny; b->travelled += (int)speed; }
	} else {
		if (b->lower != g->p.lower_floor) { b->alive = false; return; }
		float len = dist(g->p.x, g->p.y, b->x, b->y);
		if (len < 8) { b->alive = false; return; }
		b->x += (g->p.x - b->x) / len * speed * 1.3f;
		b->y += (g->p.y - b->y) / len * speed * 1.3f;
		cut_bushes_in(g, b->x - 4, b->y - 4, b->x + 4, b->y + 4);
	}
	enemies_hit_circle(g, WC_BOOMERANG, b->x, b->y, 8, b->lower);
	for (int i = 0; i < MAX_PICKUPS; i++) {
		Pickup *k = &g->pickups[i];
		if (k->alive && k->lower == b->lower && k->kind != PICK_CONTAINER && dist(k->x, k->y, b->x, b->y) < 12) { k->x = b->x; k->y = b->y; }
	}
}

void shot_fire_ex(Game *g, float x, float y, float vx, float vy, int kind, float damage, float knock, int ticks, int style, bool lower)
{
	for (int i = 0; i < MAX_SHOTS; i++) {
		if (g->shots[i].alive) continue;
		g->shots[i] = (Shot){ .x = x, .y = y, .vx = vx, .vy = vy, .alive = true, .kind = kind, .dmg = damage, .knock = knock, .ticks = ticks, .style = style, .lower = lower };
		return;
	}
}

void enemy_bomb_fire(Game *g, float x, float y, float vx, float vy, float z, bool lower)
{
	for (int i = 0; i < MAX_SHOTS; i++) {
		if (g->shots[i].alive) continue;
		g->shots[i] = (Shot){ .x = x, .y = y, .vx = vx, .vy = vy, .alive = true, .style = 4, .z = z, .lower = lower };
		return;
	}
}

void hinox_bomb_fire(Game *g, float x, float y, float vx, float vy, bool lower)
{
	for (int i = 0; i < MAX_SHOTS; i++) {
		if (g->shots[i].alive) continue;
		/* GameMaker waits 30 ticks before it starts flashing, then 60 more before it explodes. */
		g->shots[i] = (Shot){ .x = x, .y = y, .vx = vx, .vy = vy, .alive = true, .style = 6, .z = 18, .vz = 1.5f, .life = 90, .lower = lower };
		return;
	}
}

void shot_fire(Game *g, float x, float y, float vx, float vy, int kind, float damage, bool lower)
{
	shot_fire_ex(g, x, y, vx, vy, kind, damage, 1.25f, 12, 0, lower);
}

/* Hinox uses oBomb, so its lit bomb can be picked up before the fuse ends. */
static bool hinox_lift_bomb(Game *g)
{
	Player *p = &g->p;
	float x = p->x + DIR_DX[p->dir] * 10, y = p->y + LINK_ORIGIN_Y + DIR_DY[p->dir] * 10;
	for (int i = 0; i < MAX_SHOTS; i++) {
		Shot *s = &g->shots[i];
		if (!s->alive || s->lower != p->lower_floor || s->style != 6 || s->z > 8 || dist(x, y, s->x, s->y) > 14) continue;
		s->style = 7; s->vx = s->vy = s->vz = 0;
		g->carry_shot = i + 1; p->state = PS_LIFT; p->st = LIFT_TICKS;
		return true;
	}
	return false;
}
static bool hinox_throw_bomb(Game *g)
{
	Player *p = &g->p; int i = g->carry_shot - 1;
	if (i < 0 || i >= MAX_SHOTS) return false;
	Shot *s = &g->shots[i];
	g->carry_shot = 0;
	if (!s->alive || s->style != 7) return false;
	s->style = 6; s->lower = p->lower_floor; s->x = p->x; s->y = p->y + LINK_ORIGIN_Y - 1;
	s->z = 18; s->vz = 0.5f; s->vx = DIR_DX[p->dir] * 4; s->vy = DIR_DY[p->dir] * 4;
	p->carry = false; p->state = PS_THROW; p->st = THROW_TICKS; g->hinox_throw_anim = true;
	return true;
}

static bool update_shots(Game *g)
{
	const Player *p = &g->p;
	for (int i = 0; i < MAX_SHOTS; i++) {
		Shot *s = &g->shots[i];
		if (!s->alive) continue;
		if (s->style == 5 || s->style == SHOT_RED_BOMB_BLAST) { if (--s->life <= 0) s->alive = false; continue; }
		if (s->style == 7) {
			if (g->carry_shot != i + 1 || (!p->carry && p->state != PS_LIFT)) {
				g->carry_shot = 0; s->style = 6; s->z = 0; s->vx = s->vy = s->vz = 0;
			} else { s->lower = p->lower_floor; s->x = p->x; s->y = p->y + LINK_ORIGIN_Y; s->z = 18; }
		}
		if (s->style == 4 || s->style == 6 || s->style == 7) {
			const bool carried = s->style == 7, thrown = s->style != 4;
			if (!carried && (!thrown || !game_wall_floor(g, s->x + s->vx, s->y, s->lower))) s->x += s->vx; else if (!carried) s->vx = 0;
			if (!carried && (!thrown || !game_wall_floor(g, s->x, s->y + s->vy, s->lower))) s->y += s->vy; else if (!carried) s->vy = 0;
			if (!carried) { s->vz -= thrown ? 0.175f : 0.05f; s->z += s->vz; }
			if (thrown && s->z <= 0) { s->z = 0; s->vz = 0; s->vx *= 0.8f; s->vy *= 0.8f; }
			if (!game_room_contains(g,s->x,s->y,0)) { s->alive = false; continue; }
			if ((!thrown && s->z <= 0) || (thrown && --s->life <= 0)) {
				if (carried) { g->carry_shot = 0; g->p.carry = false; if (g->p.state == PS_LIFT) g->p.state = PS_FREE; }
				s->z = 0; s->style = thrown ? SHOT_RED_BOMB_BLAST : 5; s->life = 20; g->events |= EV_BOMB_BLOW;
				if (thrown) explode(g, &(Bomb){ .x = s->x, .y = s->y, .lower = s->lower }, 32);
				if (s->lower == p->lower_floor && mask_overlap_circle(&MASK_LINK_HIT[0], p->x, p->y + LINK_ORIGIN_Y, s->x, s->y, thrown ? 24 : 12)) {
					float speed; int ticks; const float d = dist(s->x, s->y, p->x, p->y + LINK_ORIGIN_Y - 6);
					const float damage = combat_bomb_damage_max(d, thrown ? 4 : 2, &speed, &ticks);
					if (damage > 0 && !game_pendant_active(g, PEND_PROTECTION) && game_link_hit(g, s->x, s->y, speed, ticks, damage)) return true;
				}
			}
			continue;
		}
		s->x += s->vx; s->y += s->vy;
		if (!game_room_contains(g,s->x,s->y,4) || projectile_wall_floor(g, s->x, s->y, s->lower)) { s->alive = false; continue; }
		if (s->lower != p->lower_floor) continue;
		if (game_shield_blocks(g, s->x, s->y, s->kind) || (s->style == 0 && game_sword_hits(p, &SHOT_MASK, s->x, s->y, false))) {
			s->alive = false;
			g->events |= EV_CLINK;
			continue;
		}
		if (game_link_touches(p, &SHOT_MASK, s->x, s->y)) {
			s->alive = false;
			if (game_link_hit(g, s->x, s->y, s->knock, s->ticks, s->dmg)) return true;
		}
	}
	return false;
}

/* Ground items encode class, variant and amount in the pickup payload. */
static uint32_t inventory_tool_flag(int cls)
{
	switch (cls) {
	case 6: return ITEM_BOOMERANG;
	case 7: return ITEM_BOW;
	case 9: return ITEM_CAPE;
	case 19: return ITEM_HOOKSHOT;
	default: return 0;
	}
}

static bool recover_inventory_pickup(Game *g, int payload)
{
	const int cls = payload >> 16, v = (payload >> 8) & 255, amount = payload & 255;
	Player *p = &g->p;
	if (cls == 35 || cls == 48) {
		const int cell = stock_slot(p, game_slot_cap(g), cls, v, amount, held_consumable(g, cls, v));
		if (cell < 0 || !game_inventory_add_stock(p, game_slot_cap(g), cls, v, amount)) return false;
		g->events |= EV_ITEM;
		return true;
	}
	if (gem_bag_item(cls)) {
		if (!game_inventory_add_stock(p, game_slot_cap(g), cls, v, amount)) return false;
		g->events |= EV_ITEM;
		return true;
	}
	int *stock = inventory_stock(p, cls, v);
	uint32_t flag = inventory_tool_flag(cls);
	if (stock) {
		const int max = cls == 13 ? MAX_FOOD : cls == 36 ? MAX_POTIONS : MAX_LOOT;
		if (amount <= 0 || *stock + held_consumable(g, cls, v) + amount > max) return false;
		if (!game_inventory_add_stock(p, game_slot_cap(g), cls, v, amount)) return false;
		g->events |= EV_ITEM;
		return true;
	} else if (flag) {
		if ((p->items & flag) || (cls == 7 && v > 1)) return false;
	} else if (cls == 38) {
		if (v >= 4 || (p->rings & (1u << v))) return false;
	} else if (cls == 39) {
		if (v >= 6 || amount > 16 || (rod_mask(p) & (1u << v))) return false;
	} else return false;

	const int type = cls == 39 ? 4 : cls == 7 ? 2 : 1;
	const int cell = inventory_find_slot(p->inventory, p->bag, p->extra_start_slots, (p->items & ITEM_GEM_BAG) != 0, cls, v, type);
	if (cell < 32 && !inventory_cell_fits(g, cell)) return false;
	p->inventory[cell] = (InventorySlot){ cls, v, amount, 1 };
	if (flag) p->items |= flag;
	else if (cls == 38) p->rings |= 1u << v;
	else { p->rod_owned |= 1u << v; p->rod_charges[v] = amount; }
	g->events |= EV_ITEM;
	return true;
}

static int inventory_drop_spot(const Game *g, float *x, float *y)
{
	const Player *p = &g->p;
	int cell = -1;
	for (int i = 0; i < normal_pickup_limit(g); i++) if (!g->pickups[i].alive) { cell = i; break; }
	if (cell < 0 || p->carry || p->state != PS_FREE) return -1;
	for (int i = 0; i < 4; i++) {
		const int d = (p->dir + i) % 4;
		const float px = p->x + 20 * DX[d], py = p->y + 20 * DY[d];
		if (px < 16 || px >= ROOM_W - 16 || py < 16 || py >= ROOM_H - 16 || game_wall(g, px, py)) continue;
		int tile = g->tiles[(int)py / TILE][(int)px / TILE];
		if (tile == TILE_HOLE || tile == TILE_WATER) continue;
		*x = px; *y = py;
		return cell;
	}
	return -1;
}

bool game_inventory_can_drop(const Game *g, int index)
{
	const Player *p = &g->p;
	const bool gem_cell = index >= 32 && index < INVENTORY_SLOT_COUNT && (p->items & ITEM_GEM_BAG);
	if (!gem_cell && (index < inventory_columns(p->bag, p->extra_start_slots) || index >= inventory_capacity(p->bag, p->extra_start_slots))) return false;
	const InventorySlot *s = &p->inventory[index];
	const int use = game_inventory_item_use(s);
	if (!s->enabled || (!(s->item_class == 14 || s->item_class == 23) && (use <= USE_BOMB || !game_item_owned(p, use)))) return false;
	for (int i = 0; i < MAX_ACTORS; i++)
		if (g->enemies[i].stolen && g->enemies[i].stolen_slot == index + 1) return false;
	float x, y;
	return inventory_drop_spot(g, &x, &y) >= 0;
}

bool game_inventory_drop(Game *g, int index)
{
	if (!game_inventory_can_drop(g, index)) return false;
	float x, y;
	const int pickup = inventory_drop_spot(g, &x, &y);
	if (pickup < 0) return false;
	Player *p = &g->p;
	InventorySlot *s = &p->inventory[index];
	const int cls = s->item_class, v = s->item_index, amount = s->amount, use = game_inventory_item_use(s);
	const bool equipped = game_inventory_equipped(p) == index + 1;
	int *stock = inventory_stock(p, cls, v);
	if (stock) {
		if (amount <= 0 || *stock < amount) return false;
		*stock -= amount;
	} else if ((cls == 23 && v >= 0 && v < KINSTONE_TYPES && amount > 0) || cls == 35 || cls == 48) {
		/* These amounts already live in the physical cell. */
	} else if (cls == 38 && v >= 0 && v < 4) p->rings &= ~(1u << v);
	else if (cls == 39 && v >= 0 && v < 6) {
		p->rod_owned &= ~(1u << v); p->rod_charges[v] = 0;
		if (v == 2) p->items &= ~ITEM_ROD;
	} else {
		const uint32_t flag = inventory_tool_flag(cls);
		if (!flag) return false;
		p->items &= ~flag;
		if (cls == 9) p->cape_on = false;
	}
	*s = (InventorySlot){ -1, -1, 0, 1 };
	if (equipped || p->equipped_cell == index + 1) p->equipped_cell = 0;
	if (use >= 0 && p->sel == use && (equipped || (!game_select_available_variant(p, use) && !game_item_owned(p, use)))) p->sel = USE_BOMB;
	g->pickups[pickup] = (Pickup){ x, y, PICK_INVENTORY, 16, true, (cls << 16) | (v << 8) | amount, p->lower_floor };
	return true;
}

/* Takes the pickup; true when it killed Link (a heart under the hearts curse). A pickup the inventory has no room for stays where it lies. */
static bool collect(Game *g, Pickup *k)
{
	Player *p = &g->p;
	switch (k->kind) {
	case PICK_INVENTORY: if (!recover_inventory_pickup(g, k->amount)) return false; break;
	case PICK_REWARD:
		if (!reward_try_silent(g, (Reward){ k->amount >> 16, (k->amount >> 8) & 255, k->amount & 255 })) return false;
		break;
	case PICK_RUPEE: add_rupees(g, k->amount > 0 ? k->amount : 1); g->events |= EV_RUPEE; break;
	case PICK_HEART:
		game_curse_task(g, CT_COLLECT, CI_HEARTS, 1);
		if (game_cursed(g, CE_HEARTS)) {
			/* Item_Consume: the heart hurts for half a heart, and does nothing at all to a Link who is flashing */
			k->alive = false;
			if (p->hurt > 0) return false;
			p->hp -= HP_HEART / 2;
			g->events |= EV_HURT;
			if (p->hp <= 0) { kill_link(g); return true; }
			game_link_bounce(g, p->x, p->y, 0, 10);
			return false;
		}
		heal(g, k->amount > 0 ? k->amount : HP_HEART, false);
		g->events |= EV_HEART;
		break;
	case PICK_FAIRY: if (p->hp >= p->maxhp || game_cursed(g, CE_HEALTH)) return false; heal(g, 8 * HP_HEART, false); g->events |= EV_HEART; break;
	case PICK_OBJECTIVE_KEY: {
  if(p->lower_floor!=k->lower)return false;
  if(p->keys>=MAX_KEYS){refuse_full(g);return false;}
  const int origin=g->pickup_origin[k-g->pickups];
  const int cell=origin>0 && origin<=CELLS?origin-1:g->cy*DUN_GRID+g->cx;
  g->looted[cell]&=(uint8_t)~LOOTED_KEY_RELEASED;
  g->looted[cell]|=LOOTED_OBJECTIVE_KEY;
  p->keys++;say(g,GOT_KEY,90);g->events|=EV_KEY;
  break;
 }
	case PICK_KEY: if (p->keys < MAX_KEYS) p->keys++; g->got = GOT_KEY; g->got_timer = 90; g->events |= EV_KEY; break;
	case PICK_BOMBS: if (p->bombs >= bomb_room(g)) return false; p->bombs = clampi(p->bombs + (k->amount > 0 ? k->amount : 3), bomb_room(g)); g->events |= EV_RUPEE; break;
	case PICK_ARROWS: if (p->quiver >= arrow_room(g)) return false; p->quiver = clampi(p->quiver + (k->amount > 0 ? k->amount : 5), arrow_room(g)); g->events |= EV_RUPEE; break;
	case PICK_MAGIC: add_magic(g, k->amount > 0 ? k->amount : 4); g->events |= EV_RUPEE; break;
	case PICK_GEM:
		if (!game_inventory_add_treasure(p, game_slot_cap(g), 14, k->amount, 1)) return false;
		g->got_index = k->amount; g->got = GOT_GEM; g->got_timer = 90; g->events |= EV_ITEM; break;
	case PICK_KINSTONE:
		if (!game_inventory_add_treasure(p, game_slot_cap(g), 23, k->amount, 1)) return false;
		g->got_index = k->amount; say(g, GOT_KINSTONE, 90); g->events |= EV_ITEM; break;
	case PICK_STOPWATCH:
		for (int i = 0; i < MAX_ACTORS; i++) {
			Enemy *e = &g->enemies[i];
			if (!e->alive || e->energy <= 0.05f || e->state == ES_BURN || e->state == ES_FROZEN) continue;
			if (e->type == EN_PIKIT) enemy_restore_stolen(g, e);
			e->stopwatch = true; e->state = ES_FROZEN; e->vx = e->vy = e->vz = 0; e->hit_allowed = true;
		}
		g->got = GOT_STOPWATCH; g->got_timer = 90; g->events |= EV_ITEM;
		break;
	case PICK_FOOD:
		if (!give_ex(g, GOT_FOOD, k->amount >= 0 && k->amount < FOOD_COUNT ? k->amount : 0)) return false;
		if (g->level == 6 && g->egg_drop[k - g->pickups]) {
			g->chicken_eggs[g->cy * DUN_GRID + g->cx] |= 1u << (g->egg_drop[k - g->pickups] - 1);
			g->egg_drop[k - g->pickups] = 0;
		}
		break;
	case PICK_CONTAINER:
		take_container(g);
		g->container_taken = true;
		g->got = GOT_CONTAINER; g->got_timer = 180;
		break;
	}
	k->alive = false;
	return false;
}

bool game_item_owned(const Player *p, int use)
{
	if (use > USE_BOMB && use < USE_COUNT && (p->stolen_items & (1u << use))) return false;
	switch (use) {
	case USE_BOMB: return true;
	case USE_BOOMERANG: return p->items & ITEM_BOOMERANG;
	case USE_BOW: return p->items & ITEM_BOW;
	case USE_HOOKSHOT: return p->items & ITEM_HOOKSHOT;
	case USE_ROD: return rod_mask(p) != 0;
	case USE_POTION: return game_potion_count(p) > 0;
	case USE_FOOD: return food_available(p);
	case USE_ANTIDOTE: return p->antidotes > 0 && variant_available(p, 36, 3, true);
	case USE_SODA: return available_soda(p) >= 0;
	case USE_COUPON: return available_consumable(p, 48) >= 0;
	case USE_RING: return p->rings != 0;
	case USE_CAPE: return (p->items & ITEM_CAPE) != 0;
	case USE_ORB: return orb_total(p) > 0;
	}
	return false;
}

static void cycle_item(Game *g)
{
	Player *p = &g->p;
	for (int i = 1; i <= USE_COUNT; i++) {
		int n = (p->sel + i) % USE_COUNT;
		if (game_item_owned(p, n)) {
			p->sel = n;
			p->equipped_cell = n == USE_COUPON ? available_consumable(p, 48) + 1 : 0;
			return;
		}
	}
}

static bool shoot(Game *g, bool fire)
{
	Player *p = &g->p;
	const int count = !fire && game_bow_variant(p) == 1 ? 3 : 1;
	Arrow *slots[3]; int free_slots = 0;
	for (int i = 0; i < MAX_ARROWS && free_slots < count; i++)
		if (!g->arrows[i].alive) slots[free_slots++] = &g->arrows[i];
	if (fire && (!(rod_mask(p) & (1u << p->rod_kind)) || !variant_available(p, 39, p->rod_kind, false))) game_rod_next(p);
	const int kind = p->rod_kind;
	const int discounted = game_pendant_active(g, PEND_MAGIC) ? ROD_COST * 3 / 4 : ROD_COST;
	const int cost = game_cursed(g, CE_MAGIC_COST) ? 2 * discounted : discounted;
	const bool charged = fire && (p->rod_owned & (1u << kind));
	if (free_slots != count || (!fire && p->quiver <= 0) || (fire && (charged ? p->rod_charges[kind] <= 0 : p->magic < cost))) { g->events |= EV_ERROR; return false; }
	const float speed = fire ? 3.0f : 7.0f;
	for (int i = 0; i < count; i++) {
		const float side = i == 0 ? 0 : i == 1 ? -1.25f : 1.25f;
		*slots[i] = (Arrow){ p->x + DX[p->dir] * 10, p->y + DY[p->dir] * 10,
		    DX[p->dir] * speed + (DY[p->dir] ? side : 0), DY[p->dir] * speed + (DX[p->dir] ? side : 0),
		    fire ? 45 : 60, true, fire, kind, p->lower_floor };
	}
	if (fire) { if (charged) { p->rod_charges[kind]--; inventory_set_amount(p, 39, kind, p->rod_charges[kind]); } else p->magic -= cost; g->events |= EV_FIRE; }
	else { p->quiver--; g->events |= EV_ARROW; }
	return true;
}

/* Item_CanConsume: a health item needs missing health and no health curse. */
static bool can_heal(const Game *g) { return g->p.hp < g->p.maxhp && !game_cursed(g, CE_HEALTH); }

static void drink(Game *g)
{
	Player *p = &g->p;
	if (!game_potion_selected_count(p)) game_potion_next(p);
	const int kind = p->potion_kind;
	const bool can_magic = p->magic < MAX_MAGIC && !game_cursed(g, CE_MAGIC);
	if (!game_potion_selected_count(p) || (kind == 1 && !can_magic) ||
	    ((kind == 0 || kind == 3) && !can_heal(g)) || (kind == 2 && !can_heal(g) && !can_magic)) { g->events |= EV_ERROR; return; }
	if (!kind) p->potions--; else p->potion_extra[kind - 1]--;
	consumable_remove(g, 36, kind == 3 ? 4 : kind);
	if (kind != 1) heal(g, kind == 3 ? 8 * HP_HEART : p->maxhp, false);
	if (kind == 1 || kind == 2) add_magic(g, MAX_MAGIC);
	if (!game_potion_count(p)) p->sel = USE_BOMB;
	else if (!game_potion_selected_count(p)) game_potion_next(p);
	g->events |= EV_HEART;
}

/* The port eats for Link: the weakest meal that covers the hearts he is missing, else the strongest he has. */
static int meal_class(const Player *p, int missing)
{
	for (int hearts = 2; hearts <= 6; hearts++)
		for (int c = 0; c < FOOD_GOLDEN_EGG; c++)
			if (game_food_hearts(c) == hearts && hearts * HP_HEART >= missing &&
			    p->food[c] > 0 && variant_available(p, 13, c, true)) return c;
	for (int hearts = 6; hearts >= 2; hearts--)
		for (int c = 0; c < FOOD_GOLDEN_EGG; c++)
			if (game_food_hearts(c) == hearts && p->food[c] > 0 && variant_available(p, 13, c, true)) return c;
	if (p->food[FOOD_GOLDEN_EGG] > 0 && variant_available(p, 13, FOOD_GOLDEN_EGG, true)) return FOOD_GOLDEN_EGG;
	return -1;
}

static void consume_food(Game *g, int variant)
{
	const int hearts = variant == FOOD_GOLDEN_EGG && (g->challenges & CH_LOW_HEALTH) ? 5 : game_food_hearts(variant);
	heal(g, hearts * HP_HEART, false);
	if (variant == FOOD_GOLDEN_EGG) add_rupees(g, 200);
}

static void eat(Game *g)
{
	Player *p = &g->p;
	const int c = meal_class(p, p->maxhp - p->hp);
	if (c < 0 || (c != FOOD_GOLDEN_EGG && !can_heal(g))) { g->events |= EV_ERROR; return; }
	p->food[c]--;
	consumable_remove(g, 13, c);
	consume_food(g, c);
	if (!food_available(p)) p->sel = USE_BOMB;
	g->events |= EV_HEART;
}

/* Item_CanConsume: the antidote works while Link is cursed. */
static void take_antidote(Game *g)
{
	Player *p = &g->p;
	if (p->antidotes <= 0 || !g->curse.on) { g->events |= EV_ERROR; return; }
	p->antidotes--;
	consumable_remove(g, 36, 3);
	if (p->antidotes == 0) p->sel = USE_BOMB;
	curse_lift(g);
	dialogue_open(&g->dlg, "Oof, tastes awful!\\You are now uncursed!");
	g->events |= EV_ITEM;
}

static int magic_cost(const Game *g, int amount)
{
	int cost = game_pendant_active(g, PEND_MAGIC) ? (amount * 3 + 3) / 4 : amount;
	return game_cursed(g, CE_MAGIC_COST) ? cost * 2 : cost;
}
static bool cape_can_use(const Game *g)
{
	return g->p.cape_on || g->p.magic >= magic_cost(g, 1);
}

static void use_cape(Game *g)
{
	Player *p = &g->p;
	if (!cape_can_use(g)) { g->events |= EV_ERROR; return; }
	if (p->cape_on) { p->cape_on = false; return; }
	p->magic -= magic_cost(g, 1); p->cape_on = true; p->cape_tick = 30;
}

static bool orb_can_lift(const Player *p, int kind)
{
	return kind >= 0 && kind < 3 && p->orbs[kind] > 0 && variant_available(p, 33, kind, true);
}

static void lift_orb(Game *g, int kind, int index)
{
	Player *p = &g->p;
	p->orbs[kind]--;
	if (index < 0) consumable_remove(g, 33, kind);
	else consumable_remove_at(g, index, 33, kind);
	p->carry_orb = kind + 1; p->state = PS_LIFT; p->st = LIFT_TICKS;
	if (p->sel == USE_ORB && !game_select_available_variant(p, USE_ORB)) p->sel = USE_BOMB;
	g->events |= EV_ITEM;
}

static bool ring_drops_ammo(const Game *g, int kind)
{
	return (kind == 2 && g->p.bombs >= bomb_room(g)) || (kind == 3 && g->p.quiver >= arrow_room(g));
}

static bool ring_can_use(const Game *g, int kind)
{
	const Player *p = &g->p;
	if (kind < 0 || kind >= 4 || p->magic < magic_cost(g, 8) || (kind == 0 && !can_heal(g)) ||
	    (kind == 1 && (game_cursed(g, CE_RUPEES) || p->rupees >= game_rupee_cap(g) - game_stolen_rupees(g)))) return false;
	if (!ring_drops_ammo(g, kind)) return true;
	for (int i = 0; i < normal_pickup_limit(g); i++) if (!g->pickups[i].alive) return true;
	return false;
}

/* When its bag is full, the ring drops ammunition on the floor. */
static void use_ring(Game *g, int kind)
{
	Player *p = &g->p;
	if (!ring_can_use(g, kind)) { g->events |= EV_ERROR; return; }
	const int cost = magic_cost(g, 8);
	const bool drop = ring_drops_ammo(g, kind);
	p->magic -= cost;
	if (kind == 0) heal(g, HP_HEART, false);
	if (kind == 1) add_rupees(g, 10);
	if (kind == 2 && !drop) p->bombs++;
	if (kind == 3 && !drop) p->quiver = clampi(p->quiver + 5, arrow_room(g));
	if (drop) game_spawn_pickup(g, p->x + DX[p->dir] * 16, p->y + DY[p->dir] * 16, kind == 2 ? PICK_BOMBS : PICK_ARROWS, kind == 2 ? 1 : 5);
	g->events |= EV_ITEM;
}

bool game_inventory_can_use(const Game *g, const InventorySlot *s)
{
	if (!g || !s || !s->enabled) return false;
	const Player *p = &g->p;
	int v = s->item_index;
	switch (s->item_class) {
	case 4: case 5:
		return p->state == PS_FREE && !p->carry && p->bombs > 0 && free_bomb_slot(g) >= 0;
	case 9:
		return game_item_owned(p, USE_CAPE) && cape_can_use(g);
	case 33:
		return p->state == PS_FREE && !p->carry && s->amount > 0 && game_item_owned(p, USE_ORB) && orb_can_lift(p, v);
	case 38:
		return game_item_owned(p, USE_RING) && v >= 0 && v < 4 && (p->rings & (1u << v))
		    && variant_available(p, 38, v, false) && !ring_drops_ammo(g, v) && ring_can_use(g, v);
	}
	if (s->amount <= 0) return false;
	if (s->item_class == 13)
		return v >= 0 && v < FOOD_COUNT && p->food[v] > 0 && game_item_owned(p, USE_FOOD) && (v == FOOD_GOLDEN_EGG || can_heal(g));
	if (s->item_class == 35) return v >= 0 && v < SODA_FLAVORS && can_heal(g);
	if (s->item_class != 36 || v < 0 || v > 4) return false;
	if (v == 3) return p->antidotes > 0 && game_item_owned(p, USE_ANTIDOTE) && g->curse.on;
	if (!game_item_owned(p, USE_POTION)) return false;
	int amount = v == 0 ? p->potions : p->potion_extra[v == 4 ? 2 : v - 1];
	bool magic = p->magic < MAX_MAGIC && !game_cursed(g, CE_MAGIC);
	return amount > 0 && (v == 1 ? magic : v == 2 ? (can_heal(g) || magic) : can_heal(g));
}

bool game_inventory_use(Game *g, int index, const InventorySlot *s)
{
	if (!game_inventory_can_use(g, s)) return false;
	Player *p = &g->p;
	const int cls = s->item_class, v = s->item_index;
	switch (cls) {
	case 4: case 5: lift_inventory_bomb(g); return true;
	case 9: use_cape(g); p->sel = USE_CAPE; p->equipped_cell = index >= 0 && index < INVENTORY_SLOT_COUNT && p->inventory[index].item_class == 9 ? index + 1 : 0; return true;
	case 33: lift_orb(g, v, index); return true;
	case 38: use_ring(g, v); return true;
	}
	if (cls == 35) {
		if (!consumable_remove_at(g, index, cls, v)) return false;
		heal(g, 3 * HP_HEART, false);
		if (p->sel == USE_SODA && available_soda(p) < 0) p->sel = USE_BOMB;
		g->events |= EV_HEART;
		return true;
	}
	/* A projected legacy item has no physical cell to remove yet. */
	consumable_remove_at(g, index, cls, v);
	if (cls == 13) {
		p->food[v]--;
		consume_food(g, v);
		if (p->sel == USE_FOOD && !food_available(p)) p->sel = USE_BOMB;
		g->events |= EV_HEART;
		return true;
	}
	if (v == 3) {
		p->antidotes--;
		if (p->sel == USE_ANTIDOTE && p->antidotes == 0) p->sel = USE_BOMB;
		curse_lift(g);
		dialogue_open(&g->dlg, "Oof, tastes awful!\\You are now uncursed!");
		g->events |= EV_ITEM;
		return true;
	}
	if (v == 0) p->potions--; else p->potion_extra[v == 4 ? 2 : v - 1]--;
	if (v != 1) heal(g, v == 4 ? 8 * HP_HEART : p->maxhp, false);
	if (v == 1 || v == 2) add_magic(g, MAX_MAGIC);
	if (p->sel == USE_POTION && !game_select_available_variant(p, USE_POTION)) p->sel = USE_BOMB;
	g->events |= EV_HEART;
	return true;
}

bool game_rod_recharge(Game *g)
{
	Player *p = &g->p; const int kind = p->rod_kind, cost = magic_cost(g, ROD_COST);
	if ((p->stolen_items & (1u << USE_ROD)) || kind < 0 || kind >= 6 || !(p->rod_owned & (1u << kind)) || p->rod_charges[kind] >= 16 || p->magic < cost) return false;
	p->magic -= cost; p->rod_charges[kind]++; inventory_set_amount(p, 39, kind, p->rod_charges[kind]); return true;
}
/* Hold A facing a charger: one shot per 13 ticks for four magic. */
static bool rod_charger_action(Game *g, const Input *in)
{
	Player *p = &g->p;
	if (g->outside || p->dir != DIR_DOWN || p->sel != USE_ROD || p->carry || p->state != PS_FREE) { g->charger_delay = 0; return false; }
	int x = (int)floorf(p->x / TILE), y = (int)floorf((p->y + 14) / TILE);
	if (x < 0 || y < 0 || x >= COLS || y >= ROWS || g->tiles[y][x] != TILE_ROD_CHARGER ||
	    game_floor_at(g, x * TILE + 8, y * TILE + 8) != p->lower_floor) { g->charger_delay = 0; return false; }
	if (!(in->down & IN_ACTION) && !(in->pressed & IN_ACTION)) { g->charger_delay = 0; return false; }
	if (g->charger_delay > 0) g->charger_delay--;
	if (!g->charger_delay) {
		if (game_rod_recharge(g)) g->events |= EV_ITEM;
		else if (in->pressed & IN_ACTION) g->events |= EV_ERROR;
		g->charger_delay = 13;
	}
	return true;
}

static void use_item(Game *g)
{
	Player *p = &g->p;
	if (!game_item_owned(p, p->sel)) { g->events |= EV_ERROR; return; }
	const int equipped = game_inventory_equipped(p);
	if (equipped && (p->sel == USE_FOOD || p->sel == USE_POTION || p->sel == USE_ANTIDOTE || p->sel == USE_ORB)) {
		if (!game_inventory_use(g, equipped - 1, &p->inventory[equipped - 1])) g->events |= EV_ERROR;
		return;
	}
	switch (p->sel) {
	case USE_COUPON: return; /* Redeemed automatically at the shop. */
	case USE_SODA: {
		const int cell = equipped ? equipped - 1 : available_soda(p);
		if (cell < 0 || !game_inventory_use(g, cell, &p->inventory[cell])) g->events |= EV_ERROR;
		return;
	}
	case USE_BOMB: place_bomb(g); return;
	case USE_BOW: if (shoot(g, false)) p->use = BOW_TICKS; return;
	case USE_ROD: if (shoot(g, true)) p->use = ROD_TICKS; return;
	case USE_POTION: drink(g); return;
	case USE_FOOD: eat(g); return;
	case USE_ANTIDOTE: take_antidote(g); return;
	case USE_RING: use_ring(g, p->ring_kind); return;
	case USE_ORB:
		if (!orb_can_lift(p, p->orb_kind)) game_orb_next(p);
		if (!orb_can_lift(p, p->orb_kind)) { g->events |= EV_ERROR; return; }
		lift_orb(g, p->orb_kind, -1);
		return;
	case USE_CAPE: use_cape(g); return;
	case USE_HOOKSHOT:
		if (g->hook.mode != HOOK_IDLE) { g->events |= EV_ERROR; return; }
		g->hook = (Hook){ p->x, p->y, p->dir, 0, HOOK_OUT, p->lower_floor };
		g->events |= EV_HOOK;
		return;
	}
	if (g->boomerang.alive) { g->events |= EV_ERROR; return; }
	g->boomerang = (Boomerang){ p->x, p->y, p->dir, 0, true, false, p->lower_floor };
	g->events |= EV_BOOMERANG;
	p->use = BOOMERANG_TICKS;
}

static void break_pot_floor(Game *g, int tx, int ty, bool lower)
{
 if(tx<0 || ty<0 || tx>=COLS || ty>=ROWS){
  int prior=room_context_enter(g,tx*TILE+8,ty*TILE+8);
  if(prior>=0){float x=tx*TILE+8,y=ty*TILE+8;const RoomGeometry *q=&g->room_runtime.cells[prior];
   x+=(q->cx-g->cx)*ROOM_W;y+=(q->cy-g->cy)*ROOM_H;
   break_pot_floor(g,(int)x/TILE,(int)y/TILE,lower);room_context_leave(g,prior);
  }return;
 }
	const bool is_switch = remove_pot(g, tx, ty, false);
	g->events |= EV_BREAK;
	if (!is_switch) drop_pot_floor(g, tx * TILE + 8, ty * TILE + 8, lower);
}

static void break_pot(Game *g, int tx, int ty) { break_pot_floor(g, tx, ty, g->p.lower_floor); }

static bool rod_transform(Game *g, const Arrow *a)
{
	for (int i = 0; i < MAX_ACTORS; i++) {
		Enemy *e = &g->enemies[i];
		if (!e->alive || e->lower != a->lower || e->energy <= 0.05f || ((e->type >= EN_CANNON && e->type <= EN_SPIKEBLOCK) || e->type == EN_ROLLING_SPIKE || e->type == EN_KYAMERON_EMITTER) || !mask_overlap_rect(enemy_mask(e), e->x, e->y - e->z, a->x - 2, a->y - 2, a->x + 2, a->y + 2)) continue;
		int free_pickups = 0; for (int j = 0; j < normal_pickup_limit(g); j++) free_pickups += !g->pickups[j].alive;
		if (free_pickups < (e->held != DROP_NONE && e->held != HELD_OBJECTIVE_KEY ? 1 : 0) + (a->rod_index == 3 ? 0 : 1)) return false;
		Bomb *bomb = NULL;
		if (a->rod_index == 3) { for (int j = 0; j < MAX_BOMBS && !bomb; j++) if (!g->bombs[j].alive) bomb = &g->bombs[j]; if (!bomb) return false; }
		const float x = e->x, y = e->y; const int held = e->held;
		enemy_restore_stolen(g, e); game_enemy_defeated(g, e); e->alive = false;
		if (held != DROP_NONE) game_drop_item_floor(g, x, y, held, game_enemy_def(e->type)->from, a->lower);
		if (bomb) *bomb = (Bomb){ .x = x, .y = y, .z = 8, .vz = 1.25f, .fuse = 90, .alive = true, .lower = a->lower };
		else spawn_pickup_floor(g, x, y, a->rod_index == 4 ? PICK_HEART : PICK_RUPEE, a->rod_index == 4 ? HP_HEART : game_irand(g, 1, 5), a->lower);
		return true;
	}
	return false;
}

static void update_arrow(Game *g,Arrow *a)
{
		a->x += a->vx; a->y += a->vy;
		cut_bushes_in(g, a->x - 2, a->y - 2, a->x + 2, a->y + 2);
		int tx = (int)floorf(a->x / TILE), ty = (int)floorf(a->y / TILE);
		if (--a->life <= 0 || !game_room_contains(g,a->x,a->y,16)) { a->alive = false; return; }
		const bool local=tx>=0 && ty>=0 && tx<COLS && ty<ROWS;
		float qx=a->x,qy=a->y;const Game *query=local?g:room_query(g,&qx,&qy);
		uint8_t t=query?query->tiles[(int)qy/TILE][(int)qx/TILE]:1;
		const bool aims_at_target = !g->outside && g->relief.target && a->lower == g->relief.target_lower && !a->fire && a->vx == 0 && a->vy < 0 &&
		    a->x >= g->relief.target_x && a->x < g->relief.target_x + 10;
		if (aims_at_target && a->y - 2 < g->relief.target_y + 10 && a->y - a->vy - 2 >= g->relief.target_y) {
			g->relief.target = false;
			reveal_switch_chest(g);
			a->alive = false;
			return;
		}
		if (local && t == TILE_CRYSTAL && prop_floor(g, tx, ty) == a->lower) { crystal_toggle(g); a->alive = false; return; }
		if (t == 5 && prop_floor(g, tx, ty) == a->lower) break_pot_floor(g, tx, ty, a->lower);
		if (local && t == 6 && a->fire && a->rod_index == 2 && prop_floor(g, tx, ty) == a->lower) torch_light_up(g, tx, ty); /* oRodBeam lights an oTorch */
		/* The monument's bottom row does not block shots in the original. */
		const bool through_base = aims_at_target && t == TILE_MONUMENT && a->y >= g->relief.target_y + 10 && a->y < g->relief.target_y + 24;
		if (!through_base && projectile_wall_floor(g, a->x, a->y, a->lower)) { a->alive = false; return; }
		if (a->fire && a->rod_index >= 3) { if (rod_transform(g, a)) a->alive = false; return; }
		const int wclass = !a->fire ? WC_ARROW : a->rod_index == 0 ? WC_STONE : a->rod_index == 1 ? WC_ICE : WC_FIRE;
		if (enemies_hit_rect(g, wclass, a->x - a->vx, a->y - a->vy, a->x - 2, a->y - 2, a->x + 2, a->y + 2, a->lower)) a->alive = false;
		else if (g->boss.alive && a->lower == game_floor_at(g, ROOM_W / 2, ROOM_H / 2) && boss_hit_rect(g, wclass, a->x - 2, a->y - 2, a->x + 2, a->y + 2)) a->alive = false;
}
static void update_arrows(Game *g)
{
 for(int i=0;i<MAX_ARROWS;i++)if(g->arrows[i].alive){
  Arrow *a=&g->arrows[i];int prior=room_context_enter(g,a->x+a->vx,a->y+a->vy);
  update_arrow(g,a);room_context_leave(g,prior);
 }
}

void game_beam_parts(const Beam *b, float xs[4], float ys[4])
{
	static const int START[4] = { 0, 180, 90, 90 }; /* RotAngle of oSwordBeam_Effect for up, down, left and right; right turns the other way */
	const int angle = (((START[b->dir] + b->t * 45 * (b->dir == DIR_RIGHT ? -1 : 1)) % 360) + 360) % 360;
	for (int i = 0; i < 4; i++) {
		const float a = (float)(angle + 15 * i) * 3.14159265f / 180.0f;
		xs[i] = b->x + 16 * cosf(a);
		ys[i] = b->y - 16 * sinf(a);
	}
}

int game_beam_colour(const Beam *b) { return (b->t / BEAM_COLOUR_TICKS) & 1; }

int game_beam_hit_frame(const BeamHit *h) { return h->t * 24 / 60; }

/* Link.gml UpdateState(12): a swing with the master sword and every heart full sends a beam, one at a time. */
static void beam_launch(Game *g)
{
	const Player *p = &g->p;
	if (g->beam.alive || p->sword < BEAM_SWORD || p->hp < p->maxhp) return;
	g->beam = (Beam){ p->x, p->y + LINK_ORIGIN_Y - 6, (float)DX[p->dir] * BEAM_SPEED, (float)DY[p->dir] * BEAM_SPEED, p->dir, 0, -1, true, p->lower_floor };
}

/* The beam is destroyed: oSwordBeam_Effect leaves an oSwordBeamHit where it was. */
static void beam_end(Game *g)
{
	Beam *b = &g->beam;
	if (!b->alive) return;
	for (int i = 0; i < BEAM_HITS; i++)
		if (!g->beam_hit[i].alive) { g->beam_hit[i] = (BeamHit){ b->x, b->y, 0, true, b->lower }; break; }
	b->alive = false;
}

/* The tiles of the room the beam's mask can reach. */
static void beam_tiles(const Beam *b, int *tx0, int *ty0, int *tx1, int *ty1)
{
	const Mask *m = &MASK_BEAM[0];
	*tx0 = (int)floorf((b->x + (float)m->l) / TILE); *tx1 = (int)floorf((b->x + (float)m->r + 1) / TILE);
	*ty0 = (int)floorf((b->y + (float)m->t) / TILE); *ty1 = (int)floorf((b->y + (float)m->b + 1) / TILE);
	if (*tx0 < 0) *tx0 = 0;
	if (*ty0 < 0) *ty0 = 0;
	if (*tx1 >= COLS) *tx1 = COLS - 1;
	if (*ty1 >= ROWS) *ty1 = ROWS - 1;
}

static bool beam_meets_tile(const Beam *b, int tx, int ty)
{
	return mask_overlap_rect(&MASK_BEAM[0], b->x, b->y, (float)(tx * TILE), (float)(ty * TILE), (float)(tx * TILE + TILE), (float)(ty * TILE + TILE));
}

/* CheckProjectileCollision for the beam: pots and bushes break and it flies on, an oTorch lights. */
static void beam_touch_local(Game *g, const Beam *b)
{
	if (g->outside) {
		for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) {
			const OutsideBush *k = &OUTSIDE_BUSHES[i];
			if (g->bush_alive[i] && k->cell == g->room && mask_overlap_rect(&MASK_BEAM[0], b->x, b->y, k->x, k->y, k->x + 16, k->y + 16)) cut_bush(g, i);
		}
		return;
	}
	int tx0, ty0, tx1, ty1;
	beam_tiles(b, &tx0, &ty0, &tx1, &ty1);
	for (int ty = ty0; ty <= ty1; ty++)
		for (int tx = tx0; tx <= tx1; tx++) {
			const uint8_t t = g->tiles[ty][tx];
			if ((t != 5 && t != 6) || prop_floor(g, tx, ty) != b->lower || !beam_meets_tile(b, tx, ty)) continue;
			if (t == 5) break_pot_floor(g, tx, ty, b->lower);
			else torch_light_up(g, tx, ty);
		}
}

/* The beam's mask against the walls that block a projectile; a pot has none and a hole does not block. */
static bool beam_blocked_local(const Game *g, const Beam *b)
{
	if (g->outside) {
		const Box a = { 0, 0, 0, 0, &MASK_BEAM[0], b->x, b->y };
		return outside_solid(g, g->room, &a, false);
	}
	int tx0, ty0, tx1, ty1;
	beam_tiles(b, &tx0, &ty0, &tx1, &ty1);
	for (int ty = ty0; ty <= ty1; ty++)
		for (int tx = tx0; tx <= tx1; tx++)
			if (beam_meets_tile(b, tx, ty)) {
				for (int dy = 4; dy < TILE; dy += 8) for (int dx = 4; dx < TILE; dx += 8) {
					const float x = tx * TILE + dx, y = ty * TILE + dy;
					if (g->tiles[ty][tx] == 5 && prop_floor(g, tx, ty) == b->lower) continue;
					if (mask_overlap_rect(&MASK_BEAM[0], b->x, b->y, x - 4, y - 4, x + 4, y + 4) &&
					    projectile_wall_floor(g, x, y, b->lower)) return true;
				}
			}
	return false;
}

/* A mask may overlap a cell boundary while the projectile belongs to the
   same room. Visit geometry views without rebuilding the actor population. */
static bool beam_geometry(Game *g,const Beam *beam,bool collide)
{
 if(!room_live(g))return collide?beam_blocked_local(g,beam):(beam_touch_local(g,beam),false);
 const Beam world=*beam;const int cx=g->cx,cy=g->cy;
 for(int i=0;i<g->room_runtime.count;i++){
  const RoomGeometry *q=&g->room_runtime.cells[i];
  const float dx=(q->cx-cx)*ROOM_W,dy=(q->cy-cy)*ROOM_H;
  Beam local=world;local.x-=dx;local.y-=dy;
  if(local.x+32<0 || local.x-32>=ROOM_W || local.y+32<0 || local.y-32>=ROOM_H)continue;
  const int old=room_context_enter(g,dx+128,dy+128);
  bool hit=false;if(collide)hit=beam_blocked_local(g,&local);else beam_touch_local(g,&local);
  room_context_leave(g,old);if(hit)return true;
 }
 return false;
}

/* oSwordBeam: 4.5 pixels a tick. From its fifth tick it hurts what its mask touches (weapon class 8) and the first wall stops it two ticks later. */
static void update_beam(Game *g)
{
	for (int i = 0; i < BEAM_HITS; i++)
		if (g->beam_hit[i].alive && ++g->beam_hit[i].t >= BEAM_HIT_TICKS) g->beam_hit[i].alive = false;
	Beam *b = &g->beam;
	if (!b->alive) return;
	b->t++;
	if (b->t % BEAM_SOUND_TICKS == 1) g->events |= EV_BEAM;
	const bool collided = b->wall > 0 && --b->wall == 0;
	b->x += b->vx; b->y += b->vy;
	/* OutsideRoomDestroy keeps 20 pixels in the room; outside, where a screen is a window on a larger room, OutsideCameraDestroy's 16 beyond the screen */
	if (g->outside ? (b->x < 20 || b->x > ROOM_W - 21 || b->y < -16 || b->y > ROOM_H + 16) : !game_room_contains(g,b->x,b->y,20)) { beam_end(g); return; }
	if (b->t >= BEAM_ARM_TICKS) {
		beam_geometry(g,b,false);
		const bool struck = enemies_hit_mask(g, WC_SPIN, &MASK_BEAM[0], b->x, b->y, b->lower);
		if ((b->lower == game_floor_at(g, ROOM_W / 2, ROOM_H / 2) && boss_hit_mask(g, WC_SPIN, &MASK_BEAM[0], b->x, b->y)) || struck) { beam_end(g); return; }
		if (b->wall < 0 && beam_geometry(g,b,true)) b->wall = BEAM_WALL_TICKS;
	}
	if (collided) beam_end(g);
}

/* The hookshot flies out, then either drags the player to a wall or reels back with whatever it caught. */
static void update_hook(Game *g)
{
	Hook *h = &g->hook;
	Player *p = &g->p;
	if (h->mode == HOOK_IDLE) return;
	if (h->lower != p->lower_floor) { h->mode = HOOK_IDLE; return; }
	const float speed = 5;
	if (h->mode == HOOK_OUT) {
		h->x += DX[h->dir] * speed; h->y += DY[h->dir] * speed;
		h->len += (int)speed;
		cut_bushes_in(g, h->x - 3, h->y - 3, h->x + 3, h->y + 3);
		int tx = (int)floorf(h->x / TILE), ty = (int)floorf(h->y / TILE);
		if (!game_room_contains(g,h->x,h->y,16)) h->mode = h->len > 16 ? HOOK_BACK : HOOK_IDLE;
		else if (projectile_wall_floor(g, h->x, h->y, h->lower)) {
   float qx=h->x,qy=h->y;const Game *q=g;
   if(tx<0 || ty<0 || tx>=COLS || ty>=ROWS)q=room_query(g,&qx,&qy);
   h->mode=q && q->tiles[(int)qy/TILE][(int)qx/TILE]==5?HOOK_BACK:HOOK_PULL;
  }
		else if (h->len >= HOOK_RANGE) h->mode = HOOK_BACK;
		if (enemies_hit_circle(g, WC_HOOKSHOT, h->x, h->y, 8, h->lower)) h->mode = HOOK_BACK;
	} else if (h->mode == HOOK_BACK) {
		float len = dist(p->x, p->y, h->x, h->y);
		if (len < 9) { h->mode = HOOK_IDLE; return; }
		h->x += (p->x - h->x) / len * 6; h->y += (p->y - h->y) / len * 6;
		cut_bushes_in(g, h->x - 3, h->y - 3, h->x + 3, h->y + 3);
	} else {
		float ox = p->x, oy = p->y;
		move_player(g, p, DX[h->dir] * 4.0f, DY[h->dir] * 4.0f);
		if (dist(p->x, p->y, h->x, h->y) < 14 || (p->x == ox && p->y == oy)) h->mode = HOOK_IDLE;
	}
	if (h->mode == HOOK_OUT || h->mode == HOOK_BACK)
		for (int i = 0; i < MAX_PICKUPS; i++) {
			Pickup *k = &g->pickups[i];
			if (!k->alive || k->lower != h->lower || k->kind == PICK_CONTAINER || dist(k->x, k->y, h->x, h->y) > 11) continue;
			k->x = h->x; k->y = h->y;
			h->mode = HOOK_BACK;
		}
}

/* Standing in a fairy room's light restores hearts and magic. */
static void update_fairy(Game *g)
{
	Player *p = &g->p;
	if (game_room_kind(g) != ROOM_SECRET_FAIRY || p->lower_floor != game_floor_at(g, ROOM_W / 2, ROOM_H / 2) || dist(p->x, p->y, ROOM_W / 2, ROOM_H / 2) > 40) { g->fairy_timer = 0; return; }
	if (g->fairy_timer++ % 15 != 0) return;
	const bool hearts = can_heal(g), magic = (rod_mask(p) || (p->quest.items & (VQ_POWDER | VQ_MEDALLION))) &&
	    p->magic < MAX_MAGIC && !game_cursed(g, CE_MAGIC);
	if (!hearts && !magic) return;
	if (hearts) heal(g, HP_HEART / 2, false);
	if (magic) add_magic(g, 4);
	say(g, GOT_FAIRY, 40);
	g->events |= EV_HEART;
}

static void orb_touch_local(Game *g,float px,float py,int kind,bool lower)
{
	int left = (int)floorf((px - 32) / TILE), right = (int)floorf((px + 32) / TILE);
	int top = (int)floorf((py - 48) / TILE), bottom = (int)floorf((py + 32) / TILE);
	if (left < 0) left = 0;
	if (right >= COLS) right = COLS - 1;
	if (top < 0) top = 0;
	if (bottom >= ROWS) bottom = ROWS - 1;
	for (int ty = top; ty <= bottom; ty++) for (int tx = left; tx <= right; tx++) {
		int tile = g->tiles[ty][tx];
		if ((tile == 5 || tile == 6) && prop_floor(g, tx, ty) != lower) continue;
		if (kind == 1 && tile == 6 && px - 8 < (tx + 1) * TILE && px + 8 > tx * TILE && py - 48 < (ty + 1) * TILE && py > ty * TILE) torch_light_up(g, tx, ty);
		if (tile == 5 && mask_overlap_circle(&MASK_POT[0], tx * TILE + 8, ty * TILE + 12, px, py, 16)) break_pot_floor(g, tx, ty, lower);
	}
}
static void orb_touch(Game *g,float px,float py,int kind,bool lower)
{
 if(!room_live(g)){orb_touch_local(g,px,py,kind,lower);return;}
 const int cx=g->cx,cy=g->cy;
 for(int i=0;i<g->room_runtime.count;i++){
  const RoomGeometry *q=&g->room_runtime.cells[i];
  const float dx=(q->cx-cx)*ROOM_W,dy=(q->cy-cy)*ROOM_H;
  if(px+32<dx || px-32>=dx+ROOM_W || py+32<dy || py-48>=dy+ROOM_H)continue;
  int old=room_context_enter(g,dx+128,dy+128);
  orb_touch_local(g,px-dx,py-dy,kind,lower);room_context_leave(g,old);
 }
}

/* oFireIceTower emits the original seven 9x9 patterns five ticks apart. */
static void update_orb_waves(Game *g)
{
	for (int i = 0; i < MAX_ORB_WAVES; i++) {
		OrbWave *w = &g->orb_waves[i]; if (!w->alive) continue;
		if (w->age < 0) { w->age++; continue; } /* the source controller has alarm[0] = 1 */
		for (int phase = 0; phase < 7; phase++) {
			const int age = w->age - phase * 5;
			if (age < 0 || age >= 30) continue; /* 10 frames at 20 fps, at 60 ticks/s */
			for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) {
				if (!(ORB_PATTERN[phase][y] & (1u << x))) continue;
				float px = w->x + (x - 4) * 16, py = w->y + (y - 4) * 16;
				/* sFireTower: origin (8,48), axis-aligned 16x48 mask. */
				enemies_hit_rect(g, w->kind == 1 ? WC_FIRE : WC_ICE, px, py, px - 8, py - 48, px + 8, py, w->lower);
				if (g->outside) continue;
				orb_touch(g,px,py,w->kind,w->lower);
			}
		}
		if (++w->age >= 73) w->alive = false;
	}
}

/* The thrown pot flies at 4 pixels a tick on a short arc (oPickupObj: z 18, vz 0.5, g -0.1) and breaks on a wall, an enemy or the floor. */
static void update_thrown(Game *g)
{
	Thrown *t = &g->thrown;
	if (!t->alive) return;
	t->x += DX[t->dir] * 4.0f; t->y += DY[t->dir] * 4.0f;
	t->z += t->vz; t->vz -= 0.1f;
	bool broke = t->z <= 0 || projectile_wall_floor(g, t->x, t->y, t->lower);
	if (!broke && t->orb) {
		for (int i = 0; i < MAX_ACTORS && !broke; i++) {
			const Enemy *e = &g->enemies[i];
			if (e->alive && e->lower == t->lower && e->energy > 0.05f && mask_overlap_rect(enemy_mask(e), e->x, e->y - e->z, t->x - 4, t->y - 4, t->x + 4, t->y + 4)) broke = true;
		}
	} else if (!broke && (enemies_hit_rect(g, WC_POT, t->x - DX[t->dir] * 4.0f, t->y - DY[t->dir] * 4.0f, t->x - 4, t->y - 4, t->x + 4, t->y + 4, t->lower) ||
	                         (t->lower == game_floor_at(g, ROOM_W / 2, ROOM_H / 2) && boss_hit_rect(g, WC_POT, t->x - 4, t->y - 4, t->x + 4, t->y + 4)))) broke = true;
	if (!broke) return;
	t->alive = false;
	g->events |= EV_BREAK;
	if (t->orb == 3) {
		spawn_pickup_floor(g, t->x - 4, t->y, PICK_FAIRY, 0, t->lower);
		spawn_pickup_floor(g, t->x + 4, t->y, PICK_FAIRY, 0, t->lower);
	} else if (t->orb) {
		for (int i = 0; i < MAX_ORB_WAVES; i++) if (!g->orb_waves[i].alive) {
			g->orb_waves[i] = (OrbWave){ .x = t->x, .y = t->y - 5, .age = -1, .kind = t->orb, .alive = true, .lower = t->lower }; break;
		}
	} else if (t->pot_drop != DROP_NONE) game_drop_item_floor(g, t->x, t->y, t->pot_drop, 0, t->lower);
	else drop_pot_floor(g, t->x, t->y, t->lower);
}
