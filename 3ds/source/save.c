#include "save.h"
#include "durable_file.h"
#include "prison_data.h"
#include <stddef.h>
#include "rooms.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MAGIC 0x56534F44u /* "DOSV" */
#define VERSION 38
#define FLAG_SWORDLESS (1u << 16)
#define FLAG_SWORD_LEFT (1u << 17)
#define FLAG_MAP 1u
#define FLAG_BOSS_DEAD 2u
#define FLAG_CONTAINER 4u
#define FLAG_COMPASS 8u
#define FLAG_TENT 16u
#define FLAG_OUTSIDE 32u
#define FLAG_CRYSTAL_BLUE 64u
#define FLAG_EQUIPPED_SHIFT 8
#define FLAG_LOWER_FLOOR (1u << 15)
#define FLAG_EQUIPPED_MASK 63u
#define FLAG_TYPED_KINSTONES (1u << 14)

/* Current game record. Earlier generations are rejected before loading. */
typedef struct {
	uint32_t magic, version;
	int32_t room, x, y, hp, maxhp, rupees, level, cx, cy;
	uint32_t seed, seen0, seen1;
	int32_t keys, bombs, sel;
	uint32_t items, flags;
	uint8_t opened[CELLS], looted[CELLS];
	int32_t quiver, mp, potions;
	uint16_t sold[CELLS];
	uint8_t fixed_chest_open[CELLS];
	uint32_t key_chest_open[2];
	int32_t sword, shield, tunic, glove;
	int32_t loot[LOOT_COUNT];
	int32_t tmpl;
	uint32_t seq_seed;
	int32_t seq_pos[6];
	int32_t challenges, bonus;
	uint32_t play_ticks;
	uint8_t opt[16], character, pad[3];
	int32_t bag, antidotes, food[FOOD_COUNT];
	int32_t curse_on, curse_effect, curse_task, curse_item, curse_count, curse_last_effect, curse_last_task, curse_last_item, curse_drain;
	int32_t gems[GEM_TYPES];
	uint32_t pendants;
	int32_t potion_extra[3], potion_kind;
	uint32_t rings; int32_t ring_kind; int32_t orbs[3], orb_kind; uint32_t rod_owned; int32_t rod_kind, rod_charges[6];
	InventorySlot inventory[INVENTORY_SLOT_COUNT];
	uint8_t altar_looted[CELLS];
	uint32_t secret_room_taken[CELLS];
	uint8_t guru_cleared[CELLS], prisoner_lines[CELLS];
	uint8_t chicken_eggs[CELLS];
	uint16_t kinstone_taken[CELLS];
	ShopOffer stock[CELLS][SHOP_ITEMS];
	uint8_t reward_limit[REWARD_CLASSES];
	GroundReward ground_rewards[MAX_GROUND_REWARDS];
	uint8_t keeper[CELLS][MAX_SHOP_SITES], keeper_round[DUN_LEVELS + 1], keeper_justin_used;
	KeeperTrace keeper_trace;
	EnemyRoster enemy_roster[CELLS];
	uint16_t unlocked_doors[CELLS][4];
	uint16_t njails;
	PrisonJail jails[MAX_PRISON_JAILS];
	uint32_t sum;
} Record;

static uint32_t checksum(const void *record, size_t length)
{
	const uint8_t *b = record;
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < length; i++) h = (h ^ b[i]) * 16777619u;
	return h;
}

static bool backup_old_save(const char *path)
{
	char backup[256], tmp[256];
	FILE *old = fopen(path, "rb"); if (!old) return true;
	static uint8_t raw[sizeof(Record) + 1]; const size_t n = fread(raw, 1, sizeof raw, old);
	const bool read_ok = !ferror(old); fclose(old); if (!read_ok) return false;
	uint32_t magic = 0, version = 0;
	if (n >= 8) { memcpy(&magic, raw, 4); memcpy(&version, raw + 4, 4); }
	if (magic != MAGIC || version >= VERSION) return true;
	const char *suffix = "pre-v38";
	if (snprintf(backup, sizeof backup, "%s.%s.bak", path, suffix) >= (int)sizeof backup ||
	    snprintf(tmp, sizeof tmp, "%s.%s.tmp", path, suffix) >= (int)sizeof tmp) return false;
	FILE *present = fopen(backup, "rb"); if (present) { fclose(present); return true; }
	if (n > sizeof(Record)) return false;
	FILE *f = fopen(tmp, "wb"); if (!f) return false;
	bool ok = fwrite(raw, 1, n, f) == n; ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, backup) != 0) { remove(tmp); return false; }
	return true;
}

static bool valid_record(const Record *r)
{
	if (r->njails>MAX_PRISON_JAILS ||
	    (r->njails && (r->level!=3 || (r->flags&(FLAG_TENT|FLAG_OUTSIDE))))) return false;
	for(int i=0;i<r->njails;i++){
		const PrisonJail *j=&r->jails[i];
		if(j->cell>=CELLS || j->type>2 || j->opened>1 || j->lower>1 || j->frame>2 || j->unlock_ticks>6 ||
		    (!j->type && (j->id>=14 || j->frame>=PRISON_SPRITE[j->id].frames)) || (j->type && j->id!=255) || j->timer<0 || j->timer>160 ||
		    (j->dir!=-1 && j->dir!=1) || !j->rng ||
		    !(j->walk_x>=32 && j->walk_x<=j->rect.w-32) || !(j->image>=0 && j->image<3))return false;
	}
	for (int i = 0; i < MAX_GROUND_REWARDS; i++)
		if (!game_ground_reward_valid(r->ground_rewards[i]) ||
		    (r->ground_rewards[i].item.amount && (r->level < 1 || (r->flags & FLAG_TENT)))) return false;
	for (int i = 0; i < REWARD_CLASSES; i++) if (r->reward_limit[i] > 24) return false;
	for (int i = 0; i < CELLS; i++)
		for (int j = 0; j < SHOP_ITEMS; j++)
			if (!game_shop_offer_valid(r->stock[i][j])) return false;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) {
		const InventorySlot *s = &r->inventory[i];
		if (s->item_class < -1 || s->item_class >= 49 || s->item_index < -1 || s->item_index > 255 || s->amount < 0 || s->amount > 99 || (s->enabled != 0 && s->enabled != 1)) return false;
		if (s->item_class == 35 && (s->item_index < 0 || s->item_index >= SODA_FLAVORS || !s->amount)) return false;
		if (s->item_class == 48 && (s->item_index < 0 || s->item_index >= COUPON_TYPES || !s->amount)) return false;
		if (s->item_class == 7 && (s->item_index < 0 || s->item_index > 1)) return false;
		if (s->item_class == 13 && (s->item_index < 0 || s->item_index >= FOOD_COUNT)) return false;
		if ((s->item_class == -1) != (s->item_index == -1) || (s->item_class == -1 && s->amount != 0)) return false;
	}
	if ((r->pad[0] & ~VQ_ITEMS_MASK) || (r->pad[1] & ~VQ_SAVED_COMPLETED_MASK) || r->pad[2] > 1 ||
	    ((r->pad[0] & VQ_LETTER) && (r->pad[1] & VQ_LETTER_DELIVERED))) return false;
	if (r->challenges < 0 || r->challenges > CH_ALL || r->bonus < 0 || r->bonus >= BONUS_COUNT) return false;
	if (!setup_valid(r->opt) || r->character >= CHARACTER_COUNT) return false;
	const int max_hearts = setup_max_hearts(r->opt, (r->challenges & CH_LOW_HEALTH) != 0);
	if (r->maxhp < HP_HEART || r->maxhp > max_hearts * HP_HEART || r->hp < 1 || r->hp > r->maxhp || r->rupees < 0 || r->rupees > MAX_RUPEES) return false;
	if (r->sword < -1 || r->sword > 5 || (r->sword == -1) != ((r->flags & FLAG_SWORD_LEFT) != 0) ||
	    ((r->flags & FLAG_SWORDLESS) && r->sword != -1) ||
	    r->shield < 0 || r->shield > 4 || r->tunic < 0 || r->tunic > MAX_TUNIC || r->glove < 0 || r->glove > 3) return false;
	if (r->x < 0 || r->x >= ROOM_W || r->y < 0 || r->y >= ROOM_H) return false;
	if (r->level < 0 || r->level > DUN_LEVELS) return false;
	for (int i = 0; i < CELLS; i++) {
		const EnemyRoster *roster = &r->enemy_roster[i];
		if (roster->count > MAX_ENEMIES || roster->initialized > 1 || roster->wall_defeated > 1 || (!roster->initialized && (roster->count || roster->defeated)) ||
		    (roster->count < 32 && (roster->defeated >> roster->count)) ||
		    (roster->initialized && (r->level < 1 || (r->flags & FLAG_TENT)))) return false;
		const int wall = roster->wall.type_floor & 127;
		if (roster->wall.rng && (wall < EN_CANNON || wall > EN_BEAMOS)) return false;
		if (roster->wall_defeated && !roster->wall.rng) return false;
		for (int j = 0; j < roster->count; j++)
			if ((roster->start[j].type_floor & 127) >= EN_COUNT) return false;
	}
	if (r->keeper_justin_used > 1 || r->keeper_round[0] || !keepers_valid(&r->keeper_trace)) return false;
	for (int i = 0; i < CELLS; i++) for (int j = 0; j < MAX_SHOP_SITES; j++)
		if (r->keeper[i][j] > KEEPER_JUSTIN) return false;
	if (r->tmpl < -1 || r->tmpl >= 64) return false;
	for (int i = 0; i < 6; i++) if (r->seq_pos[i] < 0 || r->seq_pos[i] > 1000000) return false;
	if (r->keys < 0 || r->keys > MAX_KEYS || r->bombs < 0 || r->bombs > MAX_BOMB_STOCK || r->sel < 0 || r->sel >= USE_COUNT) return false;
	if (r->items & ~(uint32_t)ITEM_VALID_MASK) return false;
	if (r->quiver < 0 || r->quiver > MAX_QUIVER || r->mp < 0 || r->mp > MAX_MAGIC || r->potions < 0 || r->potions > MAX_POTIONS) return false;
	for (int i = 0; i < LOOT_COUNT; i++) if (r->loot[i] < 0 || r->loot[i] > MAX_LOOT) return false;
	if ((r->rod_owned & ~63u) || r->rod_kind < 0 || r->rod_kind > 5) return false;
	for (int i = 0; i < 6; i++) if (r->rod_charges[i] < 0 || r->rod_charges[i] > 16) return false;
	if (r->orb_kind < 0 || r->orb_kind > 2) return false;
	for (int i = 0; i < 3; i++) if (r->orbs[i] < 0 || r->orbs[i] > MAX_LOOT) return false;
	if ((r->rings & ~15u) || r->ring_kind < 0 || r->ring_kind > 3) return false;
	if (r->potion_kind < 0 || r->potion_kind > 3) return false;
	for (int i = 0; i < 3; i++) if (r->potion_extra[i] < 0 || r->potion_extra[i] > MAX_POTIONS) return false;
	if (r->pendants & ~((1u << PENDANT_TYPES) - 1u)) return false;
	for (int i = 0; i < GEM_TYPES; i++) if (r->gems[i] < 0 || r->gems[i] > MAX_LOOT) return false;
	if (r->bag < 0 || r->bag > MAX_BAG || r->antidotes < 0 || r->antidotes > MAX_POTIONS) return false;
	for (int i = 0; i < FOOD_COUNT; i++) if (r->food[i] < 0 || r->food[i] > MAX_FOOD) return false;
	if (r->curse_on) {
		if (r->curse_effect < 0 || r->curse_effect >= CE_COUNT || r->curse_task < 0 || r->curse_task >= CT_COUNT) return false;
		if (r->curse_item < -1 || r->curse_item > CI_CONTAINER || (r->curse_task == CT_COLLECT) != (r->curse_item >= 0) || r->curse_count < 1 || r->curse_count > 1000 || r->curse_drain < 0 || r->curse_drain > CURSE_DRAIN_DELAY) return false;
		if (r->curse_last_effect < 0 || r->curse_last_effect > CE_COUNT || r->curse_last_task < 0 || r->curse_last_task > CT_COUNT || r->curse_last_item < 0 || r->curse_last_item > CI_CONTAINER + 1) return false;
	}
	Player owner = { .items = r->items, .potions = r->potions, .antidotes = r->antidotes };
	memcpy(owner.potion_extra, r->potion_extra, sizeof owner.potion_extra); owner.rings = r->rings; owner.rod_owned = r->rod_owned; memcpy(owner.orbs, r->orbs, sizeof owner.orbs);
	for (int i = 0; i < FOOD_COUNT; i++) owner.food[i] = r->food[i];
	if (r->sel == USE_SODA || r->sel == USE_COUPON) memcpy(owner.inventory, r->inventory, sizeof owner.inventory);

	if (!game_item_owned(&owner, r->sel)) return false;
	for (int i = 0; i < CELLS; i++) if ((r->opened[i] >> 4) > 5 || ((r->opened[i] >> 4) && (r->opened[i] >> 4) < 5 && !(r->looted[i] & 2)) || ((r->looted[i] & LOOTED_KEY_RELEASED) && (r->looted[i] & LOOTED_OBJECTIVE_KEY)) || ((r->looted[i] & (LOOTED_KINSTONE_LEFT | LOOTED_KINSTONE_RIGHT)) && !(r->looted[i] & LOOTED_KINSTONE_FUSED)) || (r->sold[i] & ~(((1u << SHOP_ITEMS) - 1u) | VILLAGE_ELDER_GIFT)) || r->altar_looted[i] >= 16 || (r->secret_room_taken[i] >> SECRET_ROOM_SLOTS) ||
	    (r->altar_looted[i] && (r->opened[i] & 0xf0) != OPENED_KEY_ALTAR)) return false;
	for (int i = 0; i < CELLS; i++) {
		if (r->guru_cleared[i] > 1 || ((r->key_chest_open[i / 32] & (1u << (i % 32))) && !(r->looted[i] & LOOTED_OBJECTIVE_KEY))) return false;
		unsigned state = r->kinstone_taken[i];
		for (int j = 0; j < SECRET_KINSTONE_SITES; j++, state >>= 3)
			if ((state & 6u) && !(state & 1u)) return false;
		if (state) return false;
	}
	return true;
}
static bool record_blob(const void *data,size_t size,void *context)
{
	(void)context;
	if(size!=sizeof(Record))return false;
	const Record *r=data;
	return r->magic==MAGIC && r->version==VERSION &&
	    r->sum==checksum(r,offsetof(Record,sum)) && valid_record(r);
}

bool save_write(const Game *g, const char *path)
{
	if (g->chest.tick || g->death_tick) return false;
	static Record r;
	memset(&r, 0, sizeof r);
	r.magic = MAGIC; r.version = VERSION;
	r.njails=g->njails;memcpy(r.jails,g->jails,sizeof r.jails);
	r.room = g->room; r.x = (int32_t)g->p.x; r.y = (int32_t)g->p.y;
	r.hp = g->p.hp; r.maxhp = g->p.maxhp; r.rupees = g->p.rupees + game_stolen_rupees(g);
	r.level = g->level; r.cx = g->cx; r.cy = g->cy;
	r.seed = g->seed; r.seen0 = g->seen[0]; r.seen1 = g->seen[1];
	r.keys = g->p.keys; r.bombs = g->p.bombs + game_stolen_ammo(g, STOLEN_BOMBS); r.sel = g->p.sel; r.items = g->p.items;
	r.flags = (g->has_map ? FLAG_MAP : 0) | (g->boss_dead ? FLAG_BOSS_DEAD : 0) | (g->container_taken ? FLAG_CONTAINER : 0) | (g->has_compass ? FLAG_COMPASS : 0) | (g->tent ? FLAG_TENT : 0) | (g->outside ? FLAG_OUTSIDE : 0) | (g->crystal_blue ? FLAG_CRYSTAL_BLUE : 0);
	memcpy(r.prisoner_lines, g->prisoner_lines, sizeof r.prisoner_lines);
	r.flags |= FLAG_TYPED_KINSTONES;
	if (g->swordless) r.flags |= FLAG_SWORDLESS;
	if (g->sword_left) r.flags |= FLAG_SWORD_LEFT;
	if (g->p.lower_floor && !g->outside) r.flags |= FLAG_LOWER_FLOOR;
	r.flags |= (uint32_t)game_inventory_equipped(&g->p) << FLAG_EQUIPPED_SHIFT;
	memcpy(r.opened, g->opened, sizeof r.opened);
	memcpy(r.unlocked_doors, g->unlocked_doors, sizeof r.unlocked_doors);
	memcpy(r.looted, g->looted, sizeof r.looted);
	memcpy(r.sold, g->sold, sizeof r.sold);
	memcpy(r.fixed_chest_open, g->fixed_chest_open, sizeof r.fixed_chest_open);
	memcpy(r.key_chest_open, g->key_chest_open, sizeof r.key_chest_open);
	memcpy(r.altar_looted, g->altar_looted, sizeof r.altar_looted);
	memcpy(r.secret_room_taken, g->secret_room_taken, sizeof r.secret_room_taken);
	memcpy(r.guru_cleared, g->guru_cleared, sizeof r.guru_cleared);
	memcpy(r.chicken_eggs, g->chicken_eggs, sizeof r.chicken_eggs);
	memcpy(r.stock, g->stock, sizeof r.stock);
	memcpy(r.keeper, g->keeper, sizeof r.keeper);
	memcpy(r.keeper_round, g->keeper_round, sizeof r.keeper_round);
	r.keeper_justin_used = g->keeper_justin_used;
	r.keeper_trace = g->keeper_trace;
	memcpy(r.enemy_roster, g->enemy_roster, sizeof r.enemy_roster);
	memcpy(r.reward_limit, g->reward_limit, sizeof r.reward_limit);
	memcpy(r.ground_rewards, g->ground_rewards, sizeof r.ground_rewards);
	memcpy(r.kinstone_taken, g->kinstone_taken, sizeof r.kinstone_taken);
	r.quiver = g->p.quiver + game_stolen_ammo(g, STOLEN_ARROWS); r.mp = g->p.magic; r.potions = g->p.potions;
	r.sword = g->p.sword; r.shield = g->p.shield; r.tunic = g->p.tunic; r.glove = g->p.glove;
	for (int i = 0; i < LOOT_COUNT; i++) r.loot[i] = g->p.loot[i];
	r.tmpl = g->tmpl; r.seq_seed = g->seq_seed;
	for (int i = 0; i < 6; i++) r.seq_pos[i] = g->seq_pos[i];
	r.challenges = g->challenges; r.bonus = g->bonus; r.play_ticks = g->play_ticks;
	memcpy(r.opt, g->opt, GO_COUNT); r.character = g->character;
	/* v15 uses the three formerly zero padding bytes for unique quest state. */
	r.pad[0] = (uint8_t)g->p.quest.items; r.pad[1] = (uint8_t)g->p.quest.completed; r.pad[2] = g->p.quest.treeman_transformed ? 1 : 0;
	r.bag = g->p.bag; r.antidotes = g->p.antidotes;
	for (int i = 0; i < FOOD_COUNT; i++) r.food[i] = g->p.food[i];
	r.curse_on = g->curse.on; r.curse_effect = g->curse.effect; r.curse_task = g->curse.task; r.curse_item = g->curse.item; r.curse_count = g->curse.count;
	for (int i = 0; i < GEM_TYPES; i++) r.gems[i] = g->p.gems[i];
	r.pendants = g->p.pendants;
	memcpy(r.potion_extra, g->p.potion_extra, sizeof r.potion_extra); r.potion_kind = g->p.potion_kind; r.rings = g->p.rings; r.ring_kind = g->p.ring_kind; memcpy(r.orbs, g->p.orbs, sizeof r.orbs); r.orb_kind = g->p.orb_kind; r.rod_owned = g->p.rod_owned; r.rod_kind = g->p.rod_kind; memcpy(r.rod_charges, g->p.rod_charges, sizeof r.rod_charges);
	r.curse_last_effect = g->curse.last_effect; r.curse_last_task = g->curse.last_task; r.curse_last_item = g->curse.last_item; r.curse_drain = g->curse.drain;
	memcpy(r.inventory, g->p.inventory, sizeof r.inventory);
	/* A save restores items held by enemies, as it already does for ammo. */
	for (int i = 0; i < MAX_ACTORS; i++) {
		const Enemy *e = &g->enemies[i];
		if (e->stolen > 0 && e->stolen_kind == STOLEN_ITEM && e->stolen_slot > 0 && e->stolen_slot <= INVENTORY_SLOT_COUNT) {
			InventorySlot *s = &r.inventory[e->stolen_slot - 1];
			if (e->stolen_unit) {
				int v = s->item_index;
				if (s->item_class == 13 && v >= 0 && v < FOOD_COUNT) r.food[v]++;
				else if (s->item_class == 33 && v >= 0 && v < 3) r.orbs[v]++;
				else if (s->item_class == 36 && v == 0) r.potions++;
				else if (s->item_class == 36 && v == 3) r.antidotes++;
				else if (s->item_class == 36 && (v == 1 || v == 2 || v == 4)) r.potion_extra[v == 4 ? 2 : v - 1]++;
				s->amount++;
			}
			s->enabled = 1;
		}
	}
	r.sum = checksum(&r, offsetof(Record, sum));
	if(!backup_old_save(path))return false;
	return durable_write(path,&r,sizeof r,record_blob,NULL);
}

static bool read_record(const char *path,Record *out)
{
	size_t n;
	return durable_read(path,out,sizeof *out,&n,record_blob,NULL);
}

static void restore_extras(Game *g, const Record *r)
{
	memcpy(g->p.inventory, r->inventory, sizeof g->p.inventory);
	if (!(r->flags & FLAG_TYPED_KINSTONES)) {
		for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
			if (g->p.inventory[i].item_class == 23) g->p.inventory[i].item_index = KINSTONE_UNTYPED;
	}
	g->p.equipped_cell = (r->flags >> FLAG_EQUIPPED_SHIFT) & FLAG_EQUIPPED_MASK;
	g->p.extra_start_slots = r->bonus == BONUS_BAG && !(r->challenges & CH_TINY_INVENTORY);
	g->p.bag = r->bag; g->p.antidotes = r->antidotes;
	g->p.quest = (VillageQuest){ .items = r->pad[0], .completed = r->pad[1], .treeman_transformed = r->pad[2] != 0 };
	g->p.pendants = r->pendants;
	memcpy(g->p.potion_extra, r->potion_extra, sizeof r->potion_extra); g->p.potion_kind = r->potion_kind; g->p.rings = r->rings; g->p.ring_kind = r->ring_kind; memcpy(g->p.orbs, r->orbs, sizeof r->orbs); g->p.orb_kind = r->orb_kind; g->p.rod_owned = r->rod_owned; g->p.rod_kind = r->rod_kind; memcpy(g->p.rod_charges, r->rod_charges, sizeof r->rod_charges);
	if (!(g->p.rod_owned & (1u << g->p.rod_kind)) && (g->p.items & ITEM_ROD)) g->p.rod_kind = 2;
	for (int i = 0; i < GEM_TYPES; i++) g->p.gems[i] = r->gems[i];
	for (int i = 0; i < FOOD_COUNT; i++) g->p.food[i] = r->food[i];
	game_inventory_import_legacy(&g->p, game_slot_cap(g));
	memset(&g->curse, 0, sizeof g->curse);
	g->p.curse_atk = g->p.curse_def = 0;
	if (!r->curse_on) return;
	g->curse = (Curse){ .on = true, .effect = r->curse_effect, .task = r->curse_task, .item = r->curse_item, .count = r->curse_count,
		.last_effect = r->curse_last_effect, .last_task = r->curse_last_task, .last_item = r->curse_last_item, .drain = r->curse_drain };
	if (g->curse.effect == CE_ATTACK) g->p.curse_atk = CURSE_PENALTY;
	if (g->curse.effect == CE_DEFENSE) g->p.curse_def = CURSE_PENALTY;
}

bool save_read(Game *g, const char *path)
{
	static Record r;
	if(!read_record(path,&r))return false;
	g->quest_actor = g->quest_npc = g->quest_phase = 0; g->quest_offer = false;
	memcpy(g->reward_limit, r.reward_limit, sizeof g->reward_limit);
	g->p.stolen_items = 0; /* temporary theft is resolved in the saved inventory */
	g->tmpl = r.tmpl; g->seq_seed = r.seq_seed;
	g->keeper_trace = r.keeper_trace;
	memcpy(g->keeper_round, r.keeper_round, sizeof g->keeper_round);
	g->keeper_justin_used = r.keeper_justin_used;
	g->challenges = (uint8_t)r.challenges; g->bonus = (uint8_t)r.bonus; g->play_ticks = r.play_ticks;
	memcpy(g->opt, r.opt, GO_COUNT); g->character = r.character;
	g->swordless = (r.flags & FLAG_SWORDLESS) != 0;
	g->sword_left = (r.flags & FLAG_SWORD_LEFT) != 0;
	g->tent = (r.flags & FLAG_TENT) != 0 && r.level > 0;
	for (int i = 0; i < 6; i++) g->seq_pos[i] = r.seq_pos[i];
	if (r.level > 0) {
		uint32_t seen[2] = { r.seen0, r.seen1 };
		if (!game_restore(g, r.level, r.seed, r.cx, r.cy, seen)) return false;
		if(g->njails!=r.njails)return false;
		for(int i=0;i<g->njails;i++){
			PrisonJail *j=&g->jails[i];const PrisonJail *v=&r.jails[i];
			if(j->rect.x!=v->rect.x || j->rect.y!=v->rect.y || j->rect.w!=v->rect.w || j->rect.h!=v->rect.h || j->rect.kind!=v->rect.kind || j->cell!=v->cell || j->room!=v->room || j->id!=v->id || j->type!=v->type)return false;
			j->line=v->line;j->opened=v->opened;j->unlock_ticks=v->unlock_ticks;j->frame=v->frame;j->timer=v->timer;j->walk_x=v->walk_x;j->image=v->image;j->dir=v->dir;j->rng=v->rng;
		}
		memcpy(g->prisoner_lines, r.prisoner_lines, sizeof r.prisoner_lines);
		g->p.keys = r.keys; g->p.bombs = r.bombs; g->p.sel = r.sel; g->p.items = r.items;
		g->p.quiver = r.quiver; g->p.magic = r.mp; g->p.potions = r.potions;
		g->p.sword = r.sword; g->p.shield = r.shield; g->p.tunic = r.tunic; g->p.glove = r.glove;
		for (int i = 0; i < LOOT_COUNT; i++) g->p.loot[i] = r.loot[i];
		restore_extras(g, &r);
		memcpy(g->opened, r.opened, sizeof g->opened);
		memcpy(g->unlocked_doors, r.unlocked_doors, sizeof g->unlocked_doors);
		memcpy(g->looted, r.looted, sizeof g->looted);
		memcpy(g->sold, r.sold, sizeof g->sold);
		memcpy(g->fixed_chest_open, r.fixed_chest_open, sizeof g->fixed_chest_open);
		memcpy(g->key_chest_open, r.key_chest_open, sizeof g->key_chest_open);
		memcpy(g->stock, r.stock, sizeof g->stock);
		memcpy(g->enemy_roster, r.enemy_roster, sizeof g->enemy_roster);
		memcpy(g->keeper, r.keeper, sizeof g->keeper);
		memcpy(g->ground_rewards, r.ground_rewards, sizeof g->ground_rewards);
		memcpy(g->altar_looted, r.altar_looted, sizeof g->altar_looted);
		memcpy(g->secret_room_taken, r.secret_room_taken, sizeof g->secret_room_taken);
		memcpy(g->guru_cleared, r.guru_cleared, sizeof g->guru_cleared);
		memcpy(g->chicken_eggs, r.chicken_eggs, sizeof g->chicken_eggs);
		memcpy(g->kinstone_taken, r.kinstone_taken, sizeof g->kinstone_taken);
		g->crystal_blue = (r.flags & FLAG_CRYSTAL_BLUE) != 0;
		g->has_compass = r.flags & FLAG_COMPASS;
		g->has_map = r.flags & FLAG_MAP; g->boss_dead = r.flags & FLAG_BOSS_DEAD; g->container_taken = r.flags & FLAG_CONTAINER;
		if (!g->tent) { g->p.x = r.x; g->p.y = r.y; g->p.lower_floor = (r.flags & FLAG_LOWER_FLOOR) != 0; }
		g->p.hp = r.hp; g->p.maxhp = r.maxhp; g->p.rupees = r.rupees;
		game_rebuild(g);
		return true;
	}
	const bool outside = (r.flags & FLAG_OUTSIDE) != 0;
	if (!outside && (rooms_count() ? rooms_get(r.room) == NULL : r.room < 0)) return false;
	memset(g->ground_rewards, 0, sizeof g->ground_rewards);
	g->room = r.room;
	g->p.keys = r.keys; g->p.bombs = r.bombs; g->p.sel = r.sel; g->p.items = r.items;
	g->p.quiver = r.quiver; g->p.magic = r.mp; g->p.potions = r.potions;
	g->p.sword = r.sword; g->p.shield = r.shield; g->p.tunic = r.tunic; g->p.glove = r.glove;
	for (int i = 0; i < LOOT_COUNT; i++) g->p.loot[i] = r.loot[i];
	restore_extras(g, &r);
	g->p.x = r.x; g->p.y = r.y;
	g->p.hp = r.hp; g->p.maxhp = r.maxhp; g->p.rupees = r.rupees;
	if (outside) {
		g->seed = r.seed | 1; g->rng = g->seed; /* the gate leads to the dungeon this run began with */
		game_restart_outside(g);
	} else game_enter_room(g, r.room);
	return true;
}
