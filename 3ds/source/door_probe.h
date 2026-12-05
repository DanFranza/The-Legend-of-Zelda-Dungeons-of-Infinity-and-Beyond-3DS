#ifndef DOI_DOOR_PROBE_H
#define DOI_DOOR_PROBE_H
#include "game.h"

/* Read-only diagnostics for a blocked approach; never opens or moves a door. */
typedef enum {
	DOOR_PROBE_READY, DOOR_PROBE_NOT_NEAR, DOOR_PROBE_NO_OPENING,
	DOOR_PROBE_OTHER_FLOOR, DOOR_PROBE_LOCKED, DOOR_PROBE_SEALED,
	DOOR_PROBE_GEOMETRY, DOOR_PROBE_NO_DESTINATION, DOOR_PROBE_CARRYING,
	DOOR_PROBE_ALIGNMENT, DOOR_PROBE_COUNT
} DoorProbe;
DoorProbe game_door_probe(const Game *g,int *side);
const char *game_door_probe_name(DoorProbe reason);
#endif
