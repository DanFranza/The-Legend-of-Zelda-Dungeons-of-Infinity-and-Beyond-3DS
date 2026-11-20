#ifndef SETUP_H
#define SETUP_H

#include <stdbool.h>
#include <stdint.h>

/* What a new adventure is built from: the patch's twelve graded challenges (NovaOption), the original's seven toggles, the bonus
   item and the character. Pure data and tables, shared by the menus, the player records, the save file and the game. */

#define CHARACTER_COUNT 9 /* global.LinkCharacterSpr: Link, Girl, Monkey, Frog, Fox, Penguin, Rabbit, Wolf, Mouse */

/* The graded options, in the order of the patch's NovaOptionValues. Options 0 to 8 take four values, 9 to 11 two. */
enum {
	GO_START_HEARTS, GO_MAX_HEARTS, GO_MAX_DEFENSE, GO_DARKNESS, GO_START_SLOTS, GO_MAX_RUPEES,
	GO_SHOP_PRICES, GO_ENEMIES, GO_CURSES, GO_NO_MAP, GO_NO_FOOD, GO_WALLMASTER,
	GO_COUNT
};

enum { PRESET_HERO, PRESET_SECOND, PRESET_MASTER, PRESET_CUSTOM, PRESET_COUNT };

#define SETUP_PAGES 3 /* the patch's tabs: Survival, Dungeon, Restrictions */

typedef struct {
	uint8_t opt[GO_COUNT];
	uint8_t character; /* 0 to CHARACTER_COUNT - 1 */
	uint8_t challenges; /* the original's seven toggles, CH_* */
	uint8_t bonus; /* BONUS_* */
} Setup;

/* Every graded option at its first value, the seven toggles off. */
void setup_defaults(Setup *s);
int setup_values(int option); /* how many values the option has: 4, or 2 for the last three */
bool setup_valid(const uint8_t opt[GO_COUNT]);
const char *setup_name(int option);
const char *setup_value_name(int option, int value);
const char *setup_help(int option);
const char *setup_page_name(int page);
int setup_page_size(int page);
int setup_page_option(int page, int row);

const char *setup_preset_name(int preset);
void setup_preset(uint8_t opt[GO_COUNT], int preset); /* PRESET_HERO to PRESET_MASTER */
int setup_preset_of(const uint8_t opt[GO_COUNT]); /* the preset the options equal, else PRESET_CUSTOM */
int setup_level(const uint8_t opt[GO_COUNT]); /* NovaChallengeLevel: the sum of the values */
const char *setup_character_name(int character);

/* What the options do. `low_health` is the original's Low Health toggle. */
int setup_start_hearts(const uint8_t opt[GO_COUNT], bool low_health); /* heart containers a run begins with */
int setup_max_hearts(const uint8_t opt[GO_COUNT], bool low_health);
int setup_defense_cap(const uint8_t opt[GO_COUNT]);
int setup_rupee_cap(const uint8_t opt[GO_COUNT]); /* never below 200, at most 9999 */
int setup_shop_price(const uint8_t opt[GO_COUNT], int price);
int setup_slot_cap(const uint8_t opt[GO_COUNT], int bags); /* Inventory_MaxSlots_Useable: 5 less the Start slots step plus the bags, kept between 2 and 10 */
int setup_enemy_scale(const uint8_t opt[GO_COUNT]); /* 1 to 4: how many times the room's enemy points */

#endif
