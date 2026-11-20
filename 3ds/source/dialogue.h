#ifndef DIALOGUE_H
#define DIALOGUE_H

#include <stdbool.h>

/* The original's oDialogueBox: a 200 x 62 window whose text surface is 186 x 48 pixels (three lines of 16), opened one line at a time,
   scrolled three lines at a time with A or B, and closed with A or B once at most three lines are left. */
#define DLG_W 200
#define DLG_H 62
#define DLG_X 28 /* (256 - 200) / 2 */
#define DLG_Y 144
#define DLG_TEXT_W 186
#define DLG_SURFACE_H 48
#define DLG_LINE_H 16
#define DLG_MAX_LINES 32
#define DLG_LINE_LEN 64

enum { DLG_OPENING, DLG_WAIT, DLG_SCROLL, DLG_DELAY, DLG_CLOSING };
enum { DLG_EV_TEXT = 1, DLG_EV_DONE = 2 }; /* Sound_Text and Sound_TextDone, for the caller to play */

typedef struct {
	bool active;
	int status, last, delay;
	int count, left; /* lines in all, and lines not yet scrolled past */
	int height, y; /* the open height of the surface, and the scroll offset of the first line (0 or negative) */
	int events;
	char lines[DLG_MAX_LINES][DLG_LINE_LEN];
} Dialogue;

/* SplitSentenceToArray: the width of `s` in sHUD_Font, pixels. */
int dialogue_text_width(const char *s);
/* Opens a box on `text`: "\\" starts a new line by hand, anything else is wrapped to the 186-pixel surface. */
void dialogue_open(Dialogue *d, const char *text);
/* One game step. `key` is a press of the sword or action button. Clears and fills `events`; `active` turns false once the box has closed. */
void dialogue_step(Dialogue *d, bool key);

#endif
