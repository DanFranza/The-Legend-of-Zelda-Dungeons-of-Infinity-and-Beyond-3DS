#ifndef REWARD_DATA_H
#define REWARD_DATA_H

/* GameMaker __Items.gml: PossibleItemLists and ItemDataInit. Entries are
   original inventory class numbers, independent of the port's GOT_* codes. */
enum { REWARD_CHEST, REWARD_LARGE, REWARD_SHOP, REWARD_KIN_GREEN, REWARD_KIN_BLUE,
       REWARD_KIN_RED, REWARD_KIN_GOLD, REWARD_WEAPONS, REWARD_TREASURES, REWARD_MAGIC,
       REWARD_FOODS, REWARD_POTIONS, REWARD_BOMBS, REWARD_POOL_COUNT };
typedef struct { uint8_t cls, weight; } RewardWeight;
enum { REWARD_POOL_CAP = 27 };
static const RewardWeight REWARD_POOLS[REWARD_POOL_COUNT][REWARD_POOL_CAP] = {
	[REWARD_CHEST] = {
		{40,39},{28,4},{10,4},{14,3},{23,3},{27,3},{13,3},{35,3},{33,3},{36,3},{1,3},{5,3},{18,2},
		{48,2},{7,1},{38,1},{39,1},{41,1},{44,1},{46,1},{16,1},{2,1},{0,1},{4,1},{15,1},{24,1},{9,1}
	},
	[REWARD_LARGE] = {{2,1},{0,1},{4,1},{15,1},{7,1},{9,1},{16,1},{24,1},{34,1},{38,1},{39,1},{41,1},{44,1},{46,1}},
	[REWARD_SHOP] = {
		{2,2},{0,2},{4,2},{15,2},{1,1},{5,1},{7,3},{9,1},{13,3},{16,3},{18,3},{20,1},{24,2},{27,2},
		{33,2},{34,3},{36,3},{35,2},{38,3},{39,3},{41,3},{44,3},{45,3},{46,3}
	},
	[REWARD_KIN_GREEN] = {{1,1},{5,1},{13,1},{14,1},{27,1},{33,1},{35,1},{40,2}},
	[REWARD_KIN_BLUE] = {{13,1},{18,1},{36,1},{40,2}},
	[REWARD_KIN_RED] = {{0,1},{4,1},{7,1},{24,1},{38,1},{39,1},{40,2}},
	[REWARD_KIN_GOLD] = {{2,1},{9,1},{15,1},{16,1},{34,1},{40,2},{41,1},{44,1},{46,1}},
	[REWARD_WEAPONS] = {{1,1},{0,1},{4,1},{5,1},{6,1},{7,4},{16,3},{19,1},{41,3},{44,4},{46,3}},
	[REWARD_TREASURES] = {{2,5},{15,3},{18,2},{21,1},{31,1},{24,4},{33,1},{23,2},{45,3}},
	[REWARD_MAGIC] = {{9,2},{33,1},{34,4},{38,3},{39,4}},
	[REWARD_FOODS] = {{13,95},{36,5}},
	[REWARD_POTIONS] = {{36,85},{27,15}}
};
static const uint8_t REWARD_START[REWARD_CLASSES] = {
	[0]=7,[2]=7,[4]=7,[7]=5,[8]=6,[9]=8,[15]=7,[16]=5,[18]=3,[24]=8,[34]=6,
	[36]=2,[38]=6,[39]=6,[41]=4,[44]=4,[46]=4,[48]=4
};
static const uint8_t REWARD_DELAY[REWARD_CLASSES] = {
	[1]=5,[2]=10,[5]=5,[7]=8,[8]=8,[10]=4,[13]=4,[14]=4,[16]=7,[18]=6,[23]=4,[24]=8,[27]=6,
	[28]=4,[33]=5,[34]=7,[35]=6,[36]=6,[38]=7,[39]=7,[40]=1,[41]=7,[44]=7,[46]=7,[48]=7
};

#endif
