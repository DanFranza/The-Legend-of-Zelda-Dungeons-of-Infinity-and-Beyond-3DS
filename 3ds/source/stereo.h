#ifndef DOI_STEREO_H
#define DOI_STEREO_H
#include "game.h"
/* Positive depth is behind the glass. UI stays at depth zero. */
float stereo_plane(bool lower, float height);
float stereo_offset(int eye, float strength, float depth, float scale);
/* Strong applies 1.7x separation, capped at 5 logical screen pixels per eye.
   Divide by the uniform view scale so zoom does not amplify the relief. */
float stereo_offset_profile(int eye, float strength, float depth, float scale, bool strong);
float stereo_link_plane(const Game *g);
#endif
