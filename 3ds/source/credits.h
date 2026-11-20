#ifndef CREDITS_H
#define CREDITS_H

#include <stdbool.h>

/* oCredits: the rolling credits of the original title screen. A window fades in over the greyed title, the text scrolls up from below it
   and A closes it. Pure logic: main.c draws it and picks the music from credits_track(). */

#define CREDITS_BOX_W 256
#define CREDITS_BOX_H 176
#define CREDITS_BOX_Y 24
#define CREDITS_TEXT_W (CREDITS_BOX_W - 10) /* the text surface, inset 5 pixels from the box */
#define CREDITS_TEXT_H (CREDITS_BOX_H - 10)
#define CREDITS_LINE_H 16
#define CREDITS_START 1500 /* steps of title screen before they roll; after they close, 200 fewer */
#define CREDITS_RESTART (CREDITS_START - 200)

typedef struct {
	enum { CR_IN, CR_ROLL, CR_OUT, CR_GAP } phase;
	float alpha; /* the window's opacity, 0 to 1 (0.02 a step) */
	float scroll; /* y of the first line inside the text surface, in view pixels */
	int theme_wait; /* steps until the theme starts once the window is open; 0 once started */
	bool theme; /* the credits theme is playing */
	int gap; /* steps left before the title music comes back */
	bool done; /* the object is destroyed */
} Credits;

typedef enum { CT_TITLE, CT_NONE, CT_THEME } CreditsTrack;

void credits_init(Credits *c);
/* One step: `close` is Confirm pressed, `fast` is Down held (twice the scroll speed). */
void credits_step(Credits *c, bool close, bool fast);
/* Which track should play and how loud (1 is the Options volume): the title music fades out, the theme fades with the window. */
CreditsTrack credits_track(const Credits *c, float *gain);

int credits_line_count(void);
const char *credits_line(int i);
/* Where the first line stops (TextYMax): the last line then starts 104 pixels down the text surface. */
float credits_scroll_min(void);

#endif
