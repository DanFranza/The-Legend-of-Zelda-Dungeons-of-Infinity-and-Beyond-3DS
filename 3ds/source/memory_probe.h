#ifndef DOI_MEMORY_PROBE_H
#define DOI_MEMORY_PROBE_H
#ifdef __3DS__
#include "game.h"
void memory_probe_begin(const char *path);
void memory_probe_stack(void);
void memory_probe_frame(const Game *g,float commands);
#else
#define memory_probe_begin(path) ((void)0)
#define memory_probe_stack() ((void)0)
#define memory_probe_frame(g,commands) ((void)0)
#endif
#endif
