#include "controls.h"
#include <string.h>

#define BIT(b) (1u << (b))

/* The Nintendo layout the original uses: B swings the sword, A interacts, X uses the item, Y opens the map, L holds the facing, R toggles the HUD. */
static const uint16_t DEFAULTS[CV_COUNT] = {
	[CV_SWORD] = BIT(PAD_B), [CV_ACTION] = BIT(PAD_A), [CV_ITEM] = BIT(PAD_X), [CV_MAP] = BIT(PAD_Y), [CV_STRAFE] = BIT(PAD_L),
	[CV_INVENTORY] = BIT(PAD_SELECT), [CV_HUD] = BIT(PAD_R), [CV_CYCLE] = BIT(PAD_ZL) | BIT(PAD_ZR),
};

static const char *const VERBS[CV_COUNT] = { "Sword", "Action", "Item", "Map", "Strafe", "Inventory", "HUD", "Cycle" };
static const char *const BUTTONS[PAD_COUNT] = { "A", "B", "X", "Y", "L", "R", "Select", "ZL", "ZR" };

void controls_defaults(Bindings *b) { memcpy(b->mask, DEFAULTS, sizeof DEFAULTS); }

bool controls_valid(const Bindings *b)
{
	unsigned seen = 0;
	for (int v = 0; v < CV_COUNT; v++) {
		const unsigned m = b->mask[v];
		if (!m || m >= BIT(PAD_COUNT) || (seen & m)) return false;
		seen |= m;
	}
	return true;
}

void controls_bind(Bindings *b, int verb, int button)
{
	if (verb < 0 || verb >= CV_COUNT || button < 0 || button >= PAD_COUNT) return;
	const uint16_t before = b->mask[verb];
	if (before == BIT(button)) return;
	b->mask[verb] = (uint16_t)BIT(button);
	for (int v = 0; v < CV_COUNT; v++) {
		if (v == verb || !(b->mask[v] & BIT(button))) continue;
		b->mask[v] = (uint16_t)(b->mask[v] & ~BIT(button));
		if (!b->mask[v]) b->mask[v] = (uint16_t)(before & ~BIT(button));
	}
}

bool controls_differs(const Bindings *b, int verb) { return verb >= 0 && verb < CV_COUNT && b->mask[verb] != DEFAULTS[verb]; }

bool controls_is_default(const Bindings *b) { return memcmp(b->mask, DEFAULTS, sizeof DEFAULTS) == 0; }

const char *controls_verb_name(int verb) { return verb >= 0 && verb < CV_COUNT ? VERBS[verb] : ""; }

const char *controls_button_name(int button) { return button >= 0 && button < PAD_COUNT ? BUTTONS[button] : ""; }

void controls_label(const Bindings *b, int verb, char out[16])
{
	out[0] = 0;
	if (verb < 0 || verb >= CV_COUNT) return;
	size_t n = 0;
	for (int k = 0; k < PAD_COUNT; k++) {
		if (!(b->mask[verb] & BIT(k))) continue;
		const char *name = BUTTONS[k];
		const size_t len = strlen(name);
		if (n && n + 3 < 16) { memcpy(out + n, " / ", 3); n += 3; }
		if (n + len < 16) { memcpy(out + n, name, len); n += len; }
	}
	out[n] = 0;
}

bool controls_migrate(Bindings *b, const uint8_t old[5])
{
	/* The old order: sword, action, item, cycle, inventory. */
	static const uint8_t OLD_DEFAULTS[5] = { BIT(PAD_B), BIT(PAD_A), BIT(PAD_X), BIT(PAD_L) | BIT(PAD_R), BIT(PAD_SELECT) };
	controls_defaults(b);
	if (memcmp(old, OLD_DEFAULTS, 5) == 0) return true;
	Bindings out = { { 0 } };
	unsigned used = 0;
	out.mask[CV_SWORD] = old[0]; out.mask[CV_ACTION] = old[1]; out.mask[CV_ITEM] = old[2]; out.mask[CV_INVENTORY] = old[4];
	out.mask[CV_CYCLE] = old[3] == (BIT(PAD_L) | BIT(PAD_R)) ? (BIT(PAD_ZL) | BIT(PAD_ZR)) : old[3];
	for (int v = 0; v < CV_COUNT; v++) {
		if (out.mask[v] >= BIT(PAD_COUNT) || (out.mask[v] & used)) return false;
		used |= out.mask[v];
	}
	static const int NEW_VERBS[3] = { CV_MAP, CV_STRAFE, CV_HUD };
	static const int ORDER[PAD_COUNT] = { PAD_Y, PAD_L, PAD_R, PAD_ZL, PAD_ZR, PAD_X, PAD_A, PAD_B, PAD_SELECT };
	for (int i = 0; i < 3; i++) {
		const int v = NEW_VERBS[i];
		const unsigned want = DEFAULTS[v];
		if (!(want & used)) { out.mask[v] = (uint16_t)want; used |= want; continue; }
		for (int k = 0; k < PAD_COUNT; k++) {
			if (used & BIT(ORDER[k])) continue;
			out.mask[v] = (uint16_t)BIT(ORDER[k]);
			used |= BIT(ORDER[k]);
			break;
		}
		if (!out.mask[v]) return false;
	}
	if (!controls_valid(&out)) return false;
	*b = out;
	return true;
}

bool controls_active(const Bindings *b, int verb, unsigned pad) { return verb >= 0 && verb < CV_COUNT && (b->mask[verb] & pad) != 0; }
