#ifndef OUTSIDE_H
#define OUTSIDE_H

/* Level 0, the way to the castle: four 256 x 224 screens, one above the other, from the original's two start rooms (tools/export_front.py).
   Cells 0 and 1 are the "North" room, the castle and its bushes; cells 2 and 3 the "South" room, where Link comes in. Link crosses the
   seams between the screens on foot, and the walls are the original's oWall boxes in pixels. */

#define OUTSIDE_CELLS 4
#define OUTSIDE_START_CELL 3
#define OUTSIDE_BUSH_MAX 16

typedef struct { short cell, x, y, w, h, castle; } OutsideWall;
typedef struct { short cell, x, y, bombs; } OutsideBush;
typedef struct { short cell, x, y; } OutsideFrog;

extern const int OUTSIDE_WALL_TOTAL;
extern const OutsideWall OUTSIDE_WALLS[];
extern const int OUTSIDE_BUSH_TOTAL;
extern const OutsideBush OUTSIDE_BUSHES[OUTSIDE_BUSH_MAX];
extern const short OUTSIDE_DOOR[5]; /* cell, x, y, width, height */
extern const OutsideFrog OUTSIDE_FROG;
extern const int OUTSIDE_FROG_LINE_TOTAL;
extern const char *const OUTSIDE_FROG_LINES[];

#endif
