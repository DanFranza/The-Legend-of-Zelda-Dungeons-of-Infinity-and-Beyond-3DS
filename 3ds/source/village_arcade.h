#ifndef VILLAGE_ARCADE_H
#define VILLAGE_ARCADE_H

/* Arcade: object 28362, moved by NovaArcadeTemplates; pub: the four
   Poker cabinets converted to Mothula by the same source patch. Positions
   are cabinet centres and bottom edges in the original room templates. */
#define VILLAGE_SODA_MODEL 6
#define VILLAGE_SODA_X 116
#define VILLAGE_SODA_Y 16

enum { VAM_SLOT = 1, VAM_CLAW = 2, VAM_POKER = 3 };
typedef struct { int template_index, x, y, kind; } VillageMachine;
static const VillageMachine VILLAGE_MACHINES[] = {
	{ 6, 103, 64, VAM_CLAW },
	{ 9, 83, 64, VAM_SLOT }, { 9, 139, 64, VAM_SLOT },
	{ 9, 91, 128, VAM_SLOT }, { 9, 115, 128, VAM_SLOT },
	{ 9, 59, 64, VAM_POKER }, { 9, 115, 64, VAM_POKER }, { 9, 139, 128, VAM_POKER },
};
#define VILLAGE_MACHINE_COUNT (sizeof VILLAGE_MACHINES / sizeof VILLAGE_MACHINES[0])
#endif
