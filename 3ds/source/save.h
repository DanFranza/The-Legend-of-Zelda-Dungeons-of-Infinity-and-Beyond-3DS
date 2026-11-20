#ifndef SAVE_H
#define SAVE_H

#include <stdbool.h>
#include "game.h"

/* Stores position, health in eighths of a heart, rupees, keys, bombs, tools, arrows, magic, potions, equipment, claw loot, the shuffled template order and the level's door, chest, shop and boss progress (version 7: also the run's challenges, bonus item and play time; versions 2 to 6 still load). A save made in a Save Tent resumes there, as the original's Continue does. One made before the castle approach existed (level 0) restarts it. Writes through a temporary file so a failed save keeps the old one. */
bool save_write(const Game *g, const char *path);
/* Restores a save into an initialised game. Returns false when the file is missing or invalid; the caller starts a fresh game in that case. */
bool save_read(Game *g, const char *path);

#endif
