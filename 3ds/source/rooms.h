#ifndef ROOMS_H
#define ROOMS_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

#define MAX_INST 64
#define INST_ENEMY 1

typedef struct { uint16_t type; int16_t x, y; } Inst;

typedef struct {
	int16_t nbr[4]; /* up, down, left, right; -1 when closed */
	uint8_t solid[ROWS][COLS];
	uint16_t tiles[ROWS][COLS];
	uint16_t ninst;
	Inst inst[MAX_INST];
} RoomData;

/* Loads the rooms.bin written by 3ds/tools/build_assets.py. Returns false and keeps procedural rooms on any error. */
bool rooms_load(const char *path);
void rooms_free(void);
int rooms_count(void);
const RoomData *rooms_get(int index);

#endif
