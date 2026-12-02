#ifndef SAVE_H
#define SAVE_H

#include <stdbool.h>
#include "game.h"

/* Format 38 stores the current generation, inventory, quests and per-room
   progress. Earlier generations are rejected; an old file is backed up before
   replacement. A Save Tent resumes there. Writes through a temporary file so
   a failed save keeps the old one. Player profiles and display settings are
   independent of this format. */
bool save_write(const Game *g, const char *path);
/* Restores a save into an initialised game. Returns false when the file is missing or invalid; the caller starts a fresh game in that case. */
bool save_read(Game *g, const char *path);

#endif
