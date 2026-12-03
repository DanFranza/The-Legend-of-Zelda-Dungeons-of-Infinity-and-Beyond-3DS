#ifndef DOI_STEREO_H
#define DOI_STEREO_H
#include "game.h"
/* Positive depth is behind the glass. UI stays at depth zero. */
float stereo_plane(bool lower, float height);
float stereo_offset(int eye, float strength, float depth, float scale);
float stereo_link_plane(const Game *g);
#endif
