#ifndef TITLE_SEQ_H
#define TITLE_SEQ_H

#include <stdbool.h>

/* The original title screen (Room_Title, 400 x 225, 60 steps a second): the Nintendo logo, the triforce that assembles and the
   sword that falls through the title, played by the 25 frame a second sequence seqTitle. Pure logic: main.c draws the layers. */

#define TITLE_W 400
#define TITLE_H 225

/* Things the caller should start this step. */
enum { TITLE_EV_RUPEE = 1, TITLE_EV_MUSIC = 2, TITLE_EV_KINSTONE = 4 };

typedef struct {
	int step; /* steps since the room started */
	float contrast, brightness; /* the colour grading that reveals the landscape */
	bool show_bg, allow_start;
} Title;

/* One sprite of the sequence, back to front. The position is where the sprite's origin goes, as in GameMaker. */
typedef struct {
	short sprite, frame; /* FA_* of front_sprites.h, frame within the sprite */
	float x, y, xs, ys;
	unsigned char shade; /* multiplied into the colour: 255 draws it as is */
} TitleItem;
#define TITLE_ITEMS 16

void title_init(Title *t);
/* Advances one step and returns the TITLE_EV_* flags that fall on it. */
unsigned title_step(Title *t);
/* The sequence frame (25 a second from step 45), or -1 before it starts. It holds the last frame once finished. */
int title_seq_frame(const Title *t);
/* The sprites of the sequence at `frame`, back to front; returns how many. */
int title_sequence(int frame, TitleItem out[TITLE_ITEMS]);
/* How much of the landscape shows: 0 is black, 1 is fully visible. */
float title_reveal(const Title *t);
/* The sparkle on the sword's edge, when one is showing: its position and frame. */
bool title_sparkle(const Title *t, int *x, int *y, int *frame);
/* Opacity of the version string. */
float title_version_alpha(const Title *t);

#endif
