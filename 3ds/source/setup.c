#include "setup.h"
#include <string.h>

/* Labels, values and help come from the patch's challenge_menu.gml and setup.gml. */
static const char *const NAMES[GO_COUNT] = {
	"Start hearts", "Max hearts", "Max defense", "Darkness", "Start slots", "Max rupees",
	"Shop prices", "Enemies", "Curses", "No map", "No food", "Wall Master",
};

static const char *const VALUES[GO_COUNT][4] = {
	{ "4", "3", "2", "1" }, { "16", "8", "6", "5" }, { "Normal", "4", "3", "2" }, { "Normal", "More", "All dark", "No lights" },
	{ "5", "4", "3", "2" }, { "No limit", "400", "300", "200" }, { "Normal", "1.5x", "2x", "2.5x" }, { "Normal", "More", "Many", "Most" },
	{ "Normal", "2x", "4x", "6x" }, { "Off", "On", "", "" }, { "Off", "On", "", "" }, { "Off", "On", "", "" },
};

static const char *const HELP[GO_COUNT] = {
	"Hearts at the start of the run. Standard: 4.",
	"The most heart containers you can hold. Standard: 16.",
	"Caps how much armor protects you. Standard: no cap.",
	"More dark rooms. Higher settings force darkness and limit lights.",
	"Inventory slots at the start. Standard: 5.",
	"The most rupees your wallet holds. Standard: no limit.",
	"Multiplies shop prices. Standard: normal prices.",
	"More enemies in each room. Standard: normal.",
	"Multiplies the chance of curses. Standard: normal.",
	"Dungeon maps are unavailable.",
	"No food appears, and food shops stay empty.",
	"A Wall Master follows you through the dungeon and attacks.",
};

static const char *const PAGE_NAMES[SETUP_PAGES] = { "Survival", "Dungeon", "Restrictions" };
static const signed char PAGES[SETUP_PAGES][5] = { { 0, 1, 2, 4, 5 }, { 3, 6, 7, 8, -1 }, { 9, 10, 11, -1, -1 } };

static const char *const PRESET_NAMES[PRESET_COUNT] = { "Hero's Path", "Second Quest", "Master Quest", "Custom" };
static const uint8_t PRESETS[3][GO_COUNT] = {
	{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 1, 1, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0 },
	{ 2, 2, 1, 2, 1, 1, 2, 2, 2, 0, 0, 1 },
};

static const char *const CHARACTERS[CHARACTER_COUNT] = { "Link", "Girl", "Monkey", "Frog", "Fox", "Penguin", "Rabbit", "Wolf", "Mouse" };

static const int HEARTS[4] = { 16, 8, 6, 5 };
static const int DEFENSE[4] = { 8, 4, 3, 2 };
static const int RUPEES[4] = { 9999, 400, 300, 200 };
static const int PRICE_TENTHS[4] = { 10, 15, 20, 25 }; /* tenths of the price */

#define LOW_HEALTH_HEARTS 5

void setup_defaults(Setup *s) { memset(s, 0, sizeof *s); }

int setup_values(int option) { return option >= GO_NO_MAP ? 2 : 4; }

bool setup_valid(const uint8_t opt[GO_COUNT])
{
	for (int i = 0; i < GO_COUNT; i++)
		if (opt[i] >= setup_values(i)) return false;
	return true;
}

const char *setup_name(int option) { return option >= 0 && option < GO_COUNT ? NAMES[option] : ""; }

const char *setup_value_name(int option, int value)
{
	if (option < 0 || option >= GO_COUNT || value < 0 || value >= setup_values(option)) return "";
	return VALUES[option][value];
}

const char *setup_help(int option) { return option >= 0 && option < GO_COUNT ? HELP[option] : ""; }

const char *setup_page_name(int page) { return page >= 0 && page < SETUP_PAGES ? PAGE_NAMES[page] : ""; }

int setup_page_size(int page)
{
	int n = 0;
	if (page < 0 || page >= SETUP_PAGES) return 0;
	while (n < 5 && PAGES[page][n] >= 0) n++;
	return n;
}

int setup_page_option(int page, int row) { return row >= 0 && row < setup_page_size(page) ? PAGES[page][row] : 0; }

const char *setup_preset_name(int preset) { return preset >= 0 && preset < PRESET_COUNT ? PRESET_NAMES[preset] : ""; }

void setup_preset(uint8_t opt[GO_COUNT], int preset)
{
	if (preset >= 0 && preset < PRESET_CUSTOM) memcpy(opt, PRESETS[preset], GO_COUNT);
}

int setup_preset_of(const uint8_t opt[GO_COUNT])
{
	for (int p = 0; p < PRESET_CUSTOM; p++)
		if (memcmp(opt, PRESETS[p], GO_COUNT) == 0) return p;
	return PRESET_CUSTOM;
}

int setup_level(const uint8_t opt[GO_COUNT])
{
	int sum = 0;
	for (int i = 0; i < GO_COUNT; i++) sum += opt[i];
	return sum;
}

const char *setup_character_name(int character) { return character >= 0 && character < CHARACTER_COUNT ? CHARACTERS[character] : ""; }

int setup_max_hearts(const uint8_t opt[GO_COUNT], bool low_health)
{
	const int graded = HEARTS[opt[GO_MAX_HEARTS] & 3];
	return low_health && graded > LOW_HEALTH_HEARTS ? LOW_HEALTH_HEARTS : graded;
}

int setup_start_hearts(const uint8_t opt[GO_COUNT], bool low_health)
{
	const int start = 4 - (opt[GO_START_HEARTS] & 3), most = setup_max_hearts(opt, low_health);
	return start < most ? start : most;
}

int setup_defense_cap(const uint8_t opt[GO_COUNT]) { return DEFENSE[opt[GO_MAX_DEFENSE] & 3]; }

int setup_rupee_cap(const uint8_t opt[GO_COUNT]) { return RUPEES[opt[GO_MAX_RUPEES] & 3]; }

int setup_shop_price(const uint8_t opt[GO_COUNT], int price)
{
	return (price * PRICE_TENTHS[opt[GO_SHOP_PRICES] & 3] + 5) / 10;
}

int setup_slot_cap(const uint8_t opt[GO_COUNT], int bags)
{
	const int n = 5 - (opt[GO_START_SLOTS] & 3) + bags;
	return n < 2 ? 2 : n > 10 ? 10 : n;
}

int setup_enemy_scale(const uint8_t opt[GO_COUNT]) { return 1 + (opt[GO_ENEMIES] & 3); }
