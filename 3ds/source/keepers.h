#ifndef KEEPERS_H
#define KEEPERS_H

#include <stdbool.h>
#include <stdint.h>
#include "dungeon.h"

enum { KEEPER_COUNT = 23, KEEPER_MINES = 23, KEEPER_JUSTIN = 24 };
enum { KEEPER_ROUNDS = 48, KEEPER_PER_ROUND = 32 };

typedef struct {
	uint8_t level, round, count;
	uint8_t deck[KEEPER_COUNT];
	uint8_t portraits[KEEPER_PER_ROUND];
} KeeperRound;

typedef struct {
	uint8_t count;
	KeeperRound rows[KEEPER_ROUNDS];
} KeeperTrace;

bool keepers_load(KeeperTrace *trace, const char *path);
bool keepers_valid(const KeeperTrace *trace);
const KeeperRound *keepers_find(const KeeperTrace *trace, int level, int round);

#endif
