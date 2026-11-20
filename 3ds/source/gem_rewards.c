#include "gem_rewards.h"

/* InitGemPrizes from gml_GlobalScript___Gems.gml: indices and classes are the original
   game data, not yet a claim that every resulting item is supported by the 3DS inventory. */
static const GemReward REWARDS[GEM_TYPES][GEM_TYPES] = {
	[0][0] = { 35, 0, 2 },
	[1][0] = { 13, 2, 2 },
	[1][1] = { 33, 2, 1 },
	[2][0] = { 35, 0, 3 },
	[2][1] = { 1, 0, 60 },
	[2][2] = { 33, 0, 4 },
	[3][0] = { 13, 4, 2 },
	[3][1] = { 5, 0, 10 },
	[3][2] = { 27, 0, 2 },
	[3][3] = { 33, 1, 5 },
	[4][0] = { 36, 1, 1 },
	[4][1] = { 36, 3, 1 },
	[4][2] = { 39, 0, 16 },
	[4][3] = { 39, 3, 16 },
	[4][4] = { 39, 5, 16 },
	[5][0] = { 36, 4, 1 },
	[5][1] = { 38, 0, 1 },
	[5][2] = { 38, 3, 1 },
	[5][3] = { 38, 2, 1 },
	[5][4] = { 38, 1, 1 },
	[5][5] = { 7, 0, 1 },
	[6][0] = { 36, 0, 1 },
	[6][1] = { 39, 4, 16 },
	[6][2] = { 39, 2, 16 },
	[6][3] = { 0, 0, 1 },
	[6][4] = { 15, 0, 1 },
	[6][5] = { 16, 0, 1 },
	[6][6] = { 18, 0, 1 },
	[7][0] = { 36, 2, 1 },
	[7][1] = { 39, 1, 16 },
	[7][2] = { 24, 0, 1 },
	[7][3] = { 4, 0, 1 },
	[7][4] = { 46, 0, 1 },
	[7][5] = { 41, 0, 1 },
	[7][6] = { 9, 0, 1 },
	[7][7] = { 2, 0, 1 },
	[8][0] = { 34, 1, 1 },
	[8][1] = { 34, 4, 1 },
	[8][2] = { 34, 6, 1 },
	[8][3] = { 34, 2, 1 },
	[8][4] = { 34, 7, 1 },
	[8][5] = { 34, 3, 1 },
	[8][6] = { 34, 0, 1 },
	[8][7] = { 34, 5, 1 },
	[8][8] = { 44, 0, 1 },
};

const char *gem_name(int index)
{
	static const char *const names[GEM_TYPES] = { "Quartz", "Amethyst", "Citrine", "Turquoise", "Jade", "Diamond", "Ruby", "Sapphire", "Opal" };
	return index >= 0 && index < GEM_TYPES ? names[index] : "";
}
const char *pendant_name(int index)
{
	static const char *const names[PENDANT_TYPES] = { "Health", "Magic", "Protection", "Revival", "Direction", "Secrets", "Immunity", "Wealth" };
	return index >= 0 && index < PENDANT_TYPES ? names[index] : "";
}
int gem_pick_index(uint32_t r)
{
	int v = (int)(r % 72);
	for (int i = 0; i < GEM_TYPES; i++) { v -= 12 - i; if (v < 0) return i; }
	return GEM_TYPES - 1;
}
bool gem_reward(int first, int second, GemReward *out)
{
	if (!out || first < 0 || first >= GEM_TYPES || second < 0 || second >= GEM_TYPES) return false;
	const int high = first > second ? first : second, low = first > second ? second : first;
	*out = REWARDS[high][low];
	return true;
}
bool gem_take_pair(int counts[GEM_TYPES], int *high, int *low)
{
	if (!counts || !high || !low) return false;
	for (int i = 0; i < GEM_TYPES; i++) if (counts[i] < 0) return false;
	int a = -1, b = -1;
	for (int i = 0; i < GEM_TYPES; i++) {
		if (a < 0 && counts[i] > 0) a = i;
		if (a >= 0 && counts[i] > (i == a ? 1 : 0)) { b = i; break; }
	}
	if (b < 0) return false;
	counts[a]--; counts[b]--; *high = b; *low = a;
	return true;
}
