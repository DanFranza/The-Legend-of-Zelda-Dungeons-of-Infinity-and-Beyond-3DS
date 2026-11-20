#include "gem_rewards.h"
#include <assert.h>
#include <string.h>

int main(void)
{
	int frequencies[GEM_TYPES] = { 0 };
	for (unsigned i = 0; i < 72; i++) frequencies[gem_pick_index(i)]++;
	for (int i = 0; i < GEM_TYPES; i++) assert(frequencies[i] == 12 - i);
	assert(strcmp(gem_name(0), "Quartz") == 0 && strcmp(gem_name(8), "Opal") == 0);
	assert(strcmp(pendant_name(6), "Immunity") == 0 && strcmp(pendant_name(-1), "") == 0);
	for (int a = 0; a < GEM_TYPES; a++) for (int b = 0; b <= a; b++) {
		GemReward one, two;
		assert(gem_reward(a, b, &one) && gem_reward(b, a, &two));
		assert(one.item_class == two.item_class && one.item_index == two.item_index && one.amount == two.amount);
		assert(one.amount > 0);
	}
	GemReward reward; assert(gem_reward(8, 0, &reward) && reward.item_class == 34 && reward.item_index == 1);
	assert(gem_reward(8, 8, &reward) && reward.item_class == 44);
	assert(!gem_reward(-1, 8, &reward) && !gem_reward(0, 9, &reward));
	int c[GEM_TYPES] = { 0 }; int high = -1, low = -1; c[1] = 1;
	assert(!gem_take_pair(c, &high, &low) && c[1] == 1 && high == -1 && low == -1);
	c[1] = 2; c[8] = 1; assert(gem_take_pair(c, &high, &low) && high == 1 && low == 1 && c[1] == 0 && c[8] == 1);
	c[2] = 1; assert(gem_take_pair(c, &high, &low) && high == 8 && low == 2 && c[2] == 0 && c[8] == 0);
	c[0] = 2; c[8] = -1; assert(!gem_take_pair(c, &high, &low) && c[0] == 2);
	return 0;
}
