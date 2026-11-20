#include "arcade.h"
#include "sfx.h"
#include "ui.h"

static const int SYMBOLS[SLOT_STRIP] = { 0,1,0,4,0,2,0,5,0,6,0,1,0,3,0,2,0,6,0,4,0,1,0,5,0,3,0,6,0,2,0,1,0,4,0,5,0,2,0,6,0,3,0,4,0,5,0,1,0,2,0,6 };
static const int MULTIPLIERS[7] = { 0, 1, 2, 5, 10, 25, 100 };

static uint32_t rnd(Arcade *a)
{
	a->rng ^= a->rng << 13; a->rng ^= a->rng >> 17; a->rng ^= a->rng << 5;
	return a->rng;
}

/* irandom(n): 0..n inclusive */
static int irandom(Arcade *a, int n) { return (int)(rnd(a) % (uint32_t)(n + 1)); }
static float frandom(Arcade *a) { return (rnd(a) >> 8) / 16777216.0f; }
static void sfx(Arcade *a, int id) { if (a->nsfx < 8) a->sfx[a->nsfx++] = id; }

void arcade_init(Arcade *a, uint32_t seed)
{
	*a = (Arcade){ .rng = seed ? seed : 0x9E3779B9u, .max_hp = MAX_HP, .rupee_cap = MAX_RUPEES };
	for (int i = 0; i < 3; i++) a->slot.pos[i] = (float)(irandom(a, 52) * 16);
	a->slot.stop_delay = 45;
	a->slot.symbols[0] = 1; a->slot.symbols[1] = 2; a->slot.symbols[2] = 3;
	claw_restock(a);
}

void claw_restock(Arcade *a)
{
	a->claw = (Claw){ .prizes = CLAW_PRIZES, .container_left = true, .wish_left = true, .drop_speed = 0.25f };
}

int slot_symbol(int index) { return SYMBOLS[((index % SLOT_STRIP) + SLOT_STRIP) % SLOT_STRIP]; }
int slot_multiplier(int tier) { return tier >= 0 && tier <= 6 ? MULTIPLIERS[tier] : 0; }

int slot_result(int roll)
{
	if (roll <= 15) return 6;
	if (roll <= 100) return 5;
	if (roll <= 275) return 4;
	if (roll <= 625) return 3;
	if (roll <= 1125) return 2;
	if (roll <= 2725) return 1;
	return 0;
}

static void losing_symbols(Arcade *a, int *out)
{
	static const int pool[12] = { 0, 0, 0, 0, 1, 2, 3, 4, 5, 5, 6, 6 };
	for (int i = 0; i < 3; i++) out[i] = pool[irandom(a, 11)];
	if (out[0] == out[1] && out[1] == out[2]) {
		static const int pick[4] = { 0, 1, 2, 2 };
		out[pick[irandom(a, 3)]] = 0;
	}
}

static int clamp_rupees(int v) { return v > MAX_RUPEES ? MAX_RUPEES : v; }

static bool slot_start(Arcade *a, Player *p)
{
	Slot *s = &a->slot;
	if (s->paid || s->cooldown > 0) return false;
	if (p->rupees < s->bet + 1) { s->status = SLOT_POOR; sfx(a, SFX_ERROR); return false; }
	p->rupees -= s->bet + 1;
	s->paid = true;
	s->win_amount = 0;
	s->result = slot_result(irandom(a, 10000));
	if (s->result == 0) losing_symbols(a, s->symbols);
	else s->symbols[0] = s->symbols[1] = s->symbols[2] = s->result;
	for (int i = 0; i < 3; i++) {
		s->spinning[i] = true; s->target[i] = -1;
		s->speed[i] = 8.0f * (0.75f + 0.25f * frandom(a));
	}
	s->stop_reel = 0; s->stop_delay = 45;
	s->status = SLOT_LUCK;
	sfx(a, SFX_SLOT_SPIN);
	return true;
}

static void slot_settle(Arcade *a, Player *p)
{
	Slot *s = &a->slot;
	if (!s->paid) return;
	s->paid = false;
	s->win_amount = MULTIPLIERS[s->result] * (s->bet + 1);
	/* Never discard an existing over-limit balance from an older save. */
	if (p->rupees < a->rupee_cap) {
		p->rupees += s->win_amount;
		if (p->rupees > a->rupee_cap) p->rupees = a->rupee_cap;
	}
	if (s->result > 0) sfx(a, s->result <= 3 ? SFX_SLOT_WIN1 : SFX_SLOT_WIN1 + s->result - 3);
	s->status = s->win_amount > 0 ? SLOT_WON : SLOT_LOST;
	s->cooldown = 10;
}

void slot_leave(Arcade *a, Player *p)
{
	slot_settle(a, p);
	a->slot.status = SLOT_WELCOME;
}

bool slot_step(Arcade *a, Player *p, uint32_t pressed)
{
	Slot *s = &a->slot;
	if (pressed & UI_BACK) { slot_leave(a, p); return true; }
	if (s->cooldown > 0) s->cooldown--;
	if (!s->paid) {
		if (pressed & UI_LEFT) s->bet = (s->bet + 4) % 5;
		if (pressed & UI_RIGHT) s->bet = (s->bet + 1) % 5;
		if (pressed & UI_OK) slot_start(a, p);
		return false;
	}
	s->stop_delay--;
	for (int i = 0; i < 3; i++) {
		if (!s->spinning[i]) continue;
		s->pos[i] = s->pos[i] - s->speed[i];
		if (s->pos[i] < 0) s->pos[i] += SLOT_PX;
		if (i != s->stop_reel || s->stop_delay > 0) continue;
		int index = (int)(s->pos[i] / 16);
		if (s->target[i] < 0 && SYMBOLS[index] == s->symbols[i]) s->target[i] = index * 16;
		if (s->target[i] >= 0 && (s->pos[i] <= s->target[i] || s->pos[i] - s->speed[i] < 0)) {
			s->pos[i] = (float)s->target[i];
			s->spinning[i] = false;
			sfx(a, SFX_SLOT_STOP1 + i);
			s->stop_reel++;
			s->stop_delay = 45;
		}
	}
	if (s->stop_reel == 3) slot_settle(a, p);
	return false;
}

/* NovaClawPrizePool, in the original's order. */
int claw_pool_size(bool food, bool heart, bool wish) { return (food ? 75 : 0) + 5 * (food ? 4 : 19) + (wish ? 1 : 0) + (heart ? 1 : 0); }

int claw_pool_class(int index, bool food, bool heart, bool wish)
{
	static const int ordinary[5] = { CLASS_COUPON, CLASS_GEM, CLASS_KINSTONE, CLASS_LARGE_MAGIC, CLASS_ORB };
	const int each = food ? 4 : 19;
	if (food) {
		if (index < 75) return CLASS_FOOD;
		index -= 75;
	}
	if (index < 5 * each) return ordinary[index / each];
	index -= 5 * each;
	if (wish && index == 0) return CLASS_WISH;
	if (wish) index--;
	return heart && index == 0 ? CLASS_CONTAINER : CLASS_FOOD;
}

PrizeKind claw_award(Player *p, int item_class, const Arcade *a)
{
	switch (item_class) {
	case CLASS_FOOD: {
		/* NovaClawPrizeIndex gives candy or a lollypop. A full inventory eats it on the spot. */
		const int variant = 4 + (a->rng & 1);
		if (p->food[variant] < MAX_FOOD && (p->food[variant] > 0 || game_slots_used(p) < a->slot_cap)) p->food[variant]++;
		else if (!a->no_heal) { p->hp += 2 * HP_HEART; if (p->hp > p->maxhp) p->hp = p->maxhp; }
		return PRIZE_FOOD;
	}
	case CLASS_LARGE_MAGIC: if (!a->no_magic) { p->magic += 32; if (p->magic > MAX_MAGIC) p->magic = MAX_MAGIC; } return PRIZE_MAGIC;
	case CLASS_CONTAINER:
		if (p->maxhp < a->max_hp) p->maxhp += HP_HEART;
		if (!a->no_heal) p->hp = p->maxhp;
		return PRIZE_CONTAINER;
	case CLASS_COUPON: {
		static const uint8_t variants[] = {0,0,0,0,0,0,0,0,1,1,1,1,3,4,5,2};
		return game_inventory_add_coupon(p, a->slot_cap, variants[a->rng % sizeof variants]) ? PRIZE_COUPON : PRIZE_NONE;
	}
	case CLASS_GEM:
		return game_inventory_add_treasure(p, a->slot_cap, 14, gem_pick_index(a->rng), 1) ? PRIZE_GEM : PRIZE_NONE;
	case CLASS_KINSTONE: {
		static const uint8_t colors[] = { 0, 0, 0, 0, 1, 1, 1, 2, 2, 3 };
		int variant = colors[(a->rng >> 8) % (sizeof colors / sizeof colors[0])];
		return game_inventory_add_treasure(p, a->slot_cap, 23, variant, 1) ? PRIZE_KINSTONE : PRIZE_NONE;
	}
	case CLASS_ORB:
		if (p->orbs[2] >= MAX_LOOT || (!p->orbs[2] && game_slots_used(p) >= a->slot_cap)) return PRIZE_NONE;
		p->orbs[2]++; p->orb_kind = 2; return PRIZE_ORB;
	case CLASS_WISH: if (p->loot[LOOT_WISH] < MAX_LOOT) p->loot[LOOT_WISH]++; return PRIZE_WISH;
	}
	return PRIZE_NONE;
}

static void claw_settle(Arcade *a, Player *p)
{
	Claw *c = &a->claw;
	if (!c->paid) return;
	c->paid = false;
	c->state = CLAW_IDLE;
	if (!c->grabbed) {
		p->rupees = clamp_rupees(p->rupees + CLAW_FEE);
	} else if (c->win) {
		c->prizes--;
		const bool heart = c->container_left && p->maxhp < a->max_hp;
		const bool food = !a->no_food;
		c->prize_class = claw_pool_class(irandom(a, claw_pool_size(food, heart, c->wish_left) - 1), food, heart, c->wish_left);
		if (c->prize_class == CLASS_CONTAINER) c->container_left = false;
		if (c->prize_class == CLASS_WISH) c->wish_left = false;
		c->prize = claw_award(p, c->prize_class, a);
		if (c->prize == PRIZE_NONE) { c->prizes++; p->rupees = clamp_rupees(p->rupees + CLAW_FEE); }
	}
}

void claw_leave(Arcade *a, Player *p)
{
	claw_settle(a, p);
	a->claw.motor = false;
	a->claw.prize = PRIZE_NONE;
}

static bool claw_start(Arcade *a, Player *p)
{
	Claw *c = &a->claw;
	if (c->paid || c->prizes <= 0) return false;
	if (p->rupees < CLAW_FEE) { sfx(a, SFX_ERROR); return false; }
	p->rupees -= CLAW_FEE;
	c->paid = true; c->grabbed = false;
	c->win = frandom(a) < 0.65f;
	c->state = CLAW_MOVE;
	c->x = c->y = 0; c->img = 0;
	c->drop = false; c->drop_y = 0; c->drop_speed = 0.25f;
	c->prize = PRIZE_NONE; c->prize_class = 0;
	return true;
}

bool claw_step(Arcade *a, Player *p, uint32_t pressed, uint32_t held)
{
	Claw *c = &a->claw;
	c->motor = false;
	if (pressed & UI_BACK) { claw_leave(a, p); return true; }
	if (!c->paid) {
		if (pressed & UI_OK) claw_start(a, p);
		return false;
	}
	switch (c->state) {
	case CLAW_MOVE: {
		int move = ((held & UI_RIGHT) ? 1 : 0) - ((held & UI_LEFT) ? 1 : 0);
		c->x += move * 0.1f;
		if (c->x < 0) c->x = 0;
		if (c->x > 11) c->x = 11;
		c->motor = move != 0;
		if ((pressed & UI_OK) && c->x > 6) {
			c->motor = false;
			c->grabbed = true; c->img = 1; c->state = CLAW_DROP;
			sfx(a, SFX_CLAW_DROP);
		}
		break;
	}
	case CLAW_DROP:
		c->y += 0.08f;
		if (c->y >= 4) { c->y = 4; c->state = CLAW_LAND; c->timer = 45; sfx(a, SFX_CLAW_LAND); }
		break;
	case CLAW_LAND:
		if (--c->timer == 0) { c->img = 0; c->state = CLAW_OPEN; c->timer = 45; }
		break;
	case CLAW_OPEN:
		if (--c->timer == 0) { c->state = CLAW_RAISE; sfx(a, SFX_CLAW_RAISE); }
		break;
	case CLAW_RAISE:
		c->x -= 0.1f; if (c->x < 0) c->x = 0;
		c->y -= 0.08f; if (c->y < 0) c->y = 0;
		if (c->x == 0 && c->y == 0) {
			c->state = CLAW_SHOW;
			c->timer = c->win ? 60 : 100;
			sfx(a, c->win ? SFX_CLAW_GOT : SFX_CLAW_LOSE);
		}
		break;
	case CLAW_SHOW:
		if (--c->timer == 0) {
			if (!c->win) { claw_settle(a, p); break; }
			c->drop = true; c->img = 1;
		}
		if (c->drop) {
			c->drop_y += c->drop_speed; c->drop_speed += 0.02f;
			if (c->drop_y >= 12) { c->state = CLAW_PRIZE; c->timer = 45; }
		}
		break;
	case CLAW_PRIZE:
		if (--c->timer == 0) claw_settle(a, p);
		break;
	}
	return false;
}

/* Poker_HandValue uses ranks 2..A (0..12), with an ace-low straight. */
int poker_hand_value(const int hand[5])
{
	int values[13] = {0}, suits[4] = {0};
	for (int i = 0; i < 5; i++) {
		if (hand[i] < 0 || hand[i] >= 52) return 0;
		values[hand[i] % 13]++; suits[hand[i] / 13]++;
	}
	bool flush = false, straight = false;
	for (int i = 0; i < 4; i++) if (suits[i] == 5) flush = true;
	for (int i = 0; i <= 8; i++) if (values[i] && values[i+1] && values[i+2] && values[i+3] && values[i+4]) straight = true;
	if (values[12] && values[0] && values[1] && values[2] && values[3]) straight = true;
	if (straight && flush) return values[8] && values[9] && values[10] && values[11] && values[12] ? 9 : 8;
	int pairs = 0, high_pair = 0, three = 0, four = 0;
	for (int i = 0; i < 13; i++) {
		if (values[i] == 2) { pairs++; if (i >= 9) high_pair++; }
		else if (values[i] == 3) three++;
		else if (values[i] == 4) four++;
	}
	if (four) return 7;
	if (three && pairs) return 6;
	if (flush) return 5;
	if (straight) return 4;
	if (three) return 3;
	if (pairs == 2) return 2;
	return high_pair ? 1 : 0;
}
int poker_multiplier(int rank)
{
	static const int mul[] = {0, 1, 2, 3, 5, 8, 15, 30, 80, 500};
	return rank >= 0 && rank < 10 ? mul[rank] : 0;
}
static void poker_finish(Arcade *a, Player *p, int cap)
{
	Poker *v = &a->poker;
	if (!v->paid) return;
	for (int i = 0; i < 5; i++) if (!v->held[i]) v->hand[i] = v->deck[v->next++];
	v->result = poker_hand_value(v->hand);
	v->win_amount = poker_multiplier(v->result) * (v->bet + 1);
	if (v->win_amount > 0 && p->rupees < cap) {
		p->rupees += v->win_amount;
		if (p->rupees > cap) p->rupees = cap;
	}
	v->paid = false; v->finished = true;
}
bool poker_step(Arcade *a, Player *p, int cap, uint32_t pressed)
{
	Poker *v = &a->poker;
	if (pressed & UI_BACK) { poker_finish(a, p, cap); return true; }
	if (!v->paid) {
		if (pressed & UI_LEFT) v->bet = (v->bet + 4) % 5;
		if (pressed & UI_RIGHT) v->bet = (v->bet + 1) % 5;
		if (!(pressed & UI_OK)) return false;
		if (p->rupees < v->bet + 1) { v->poor = true; sfx(a, SFX_ERROR); return false; }
		p->rupees -= v->bet + 1;
		for (int i = 0; i < 52; i++) v->deck[i] = i;
		for (int i = 51; i > 0; i--) { int j = irandom(a, i), tmp = v->deck[i]; v->deck[i] = v->deck[j]; v->deck[j] = tmp; }
		for (int i = 0; i < 5; i++) { v->hand[i] = v->deck[i]; v->held[i] = false; }
		v->next = 5; v->cursor = 0; v->result = v->win_amount = 0;
		v->paid = true; v->finished = v->poor = false;
		return false;
	}
	if (pressed & UI_LEFT) v->cursor = (v->cursor + 4) % 5;
	if (pressed & UI_RIGHT) v->cursor = (v->cursor + 1) % 5;
	if (pressed & UI_OK) v->held[v->cursor] = !v->held[v->cursor];
	if (pressed & UI_X) poker_finish(a, p, cap);
	return false;
}
