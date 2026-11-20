#include "title.h"
#include "front_sprites.h"

/* Alarms of oTitle, in steps. */
#define STEP_SEQUENCE 45
#define STEP_MUSIC 195 /* the intro; the main loop follows by itself */
#define STEP_SHOW_BG 605
#define STEP_KINSTONE 673
#define STEP_SPARKLE 635
#define SPARKLE_DELAY 30
#define SPARKLE_STEPS_PER_FRAME 5
#define SEQUENCE_LENGTH 400

#define CENTRE_X 200
#define CENTRE_Y 120

typedef struct { int frame; float x, y; } Key;

static const Key TRI_CENTRE[] = { { 65, -11.996f, -147.853f }, { 120, -14.9f, -127.078f }, { 140, -24.137f, -115.489f }, { 171, -25, -100 }, { 185, -25, -93 } };
static const Key TRI_LEFT[] = { { 65, -183.75f, 104.875f }, { 120, -116.28f, 29.974f }, { 171, -54, -44 }, { 185, -45, -53 } };
static const Key TRI_RIGHT[] = { { 65, 182.584f, 104.875f }, { 120, 113.640f, 29.974f }, { 171, 50, -44 }, { 185, 41, -53 } };
static const Key TRI_SCALE[] = { { 65, 0.25f, 0 }, { 85, 0.5f, 0 }, { 105, 0.5f, 0 }, { 145, 1, 0 } };

void title_init(Title *t)
{
	t->step = 0;
	t->contrast = 1.5f; t->brightness = 0;
	t->show_bg = false; t->allow_start = false;
}

unsigned title_step(Title *t)
{
	unsigned ev = 0;
	t->step++;
	if (t->step == STEP_SEQUENCE) ev |= TITLE_EV_RUPEE;
	if (t->step == STEP_MUSIC) ev |= TITLE_EV_MUSIC;
	if (t->step == STEP_KINSTONE) ev |= TITLE_EV_KINSTONE;
	if (t->step == STEP_SHOW_BG) t->show_bg = true;
	if (t->show_bg) {
		t->contrast -= 0.03f;
		if (t->contrast <= 1) t->contrast = 1;
		t->brightness += 0.03f;
		if (t->brightness >= 1) t->brightness = 1;
		if (t->contrast == 1 && t->brightness == 1) { t->show_bg = false; t->allow_start = true; }
	}
	return ev;
}

int title_seq_frame(const Title *t)
{
	if (t->step < STEP_SEQUENCE) return -1;
	int f = (t->step - STEP_SEQUENCE) * 25 / 60;
	return f > SEQUENCE_LENGTH ? SEQUENCE_LENGTH : f;
}

float title_reveal(const Title *t) { return t->brightness; }

float title_version_alpha(const Title *t) { return 0.65f * t->brightness; }

bool title_sparkle(const Title *t, int *x, int *y, int *frame)
{
	static const short at[4][2] = { { 126, 67 }, { 265, 104 }, { 225, 65 }, { 184, 104 } };
	int n = t->step - STEP_SPARKLE;
	if (n < 0) return false;
	int k = (n / SPARKLE_DELAY) % 4;
	*x = at[k][0]; *y = at[k][1];
	*frame = n % SPARKLE_DELAY / SPARKLE_STEPS_PER_FRAME;
	return true;
}

/* Linear interpolation between the keys; the first and last values hold outside them. */
static Key lerp_keys(const Key *keys, int n, int frame)
{
	if (frame <= keys[0].frame) return keys[0];
	for (int i = 1; i < n; i++) {
		if (frame <= keys[i].frame) {
			float k = (float)(frame - keys[i - 1].frame) / (float)(keys[i].frame - keys[i - 1].frame);
			Key r = { frame, keys[i - 1].x + (keys[i].x - keys[i - 1].x) * k, keys[i - 1].y + (keys[i].y - keys[i - 1].y) * k };
			return r;
		}
	}
	return keys[n - 1];
}

static void put(TitleItem *out, int *n, int sprite, int frame, float x, float y, float xs, float ys, int shade)
{
	TitleItem *it = &out[(*n)++];
	it->sprite = (short)sprite; it->frame = (short)frame;
	it->x = x + CENTRE_X; it->y = y + CENTRE_Y;
	it->xs = xs; it->ys = ys;
	it->shade = (unsigned char)shade;
}

/* The title and its cover fade in from black to half brightness, then to full: the multiply blend of the sequence. */
static int text_shade(int frame)
{
	if (frame < 235) return 127 * (frame - 220) / 14;
	if (frame < 252) return 127 + 128 * (frame - 235) / 17;
	return 255;
}

static void triforce(TitleItem *out, int *n, const Key *pos, int nk, int frame, bool mirrored)
{
	if (frame < 65) return;
	Key p = lerp_keys(pos, nk, frame);
	float s = lerp_keys(TRI_SCALE, 4, frame).x;
	int image = frame < 172 ? (frame - 65) % 53 : 1;
	put(out, n, FA_triforce, image, p.x, p.y, mirrored ? -s : s, s, 255);
}

int title_sequence(int frame, TitleItem out[TITLE_ITEMS])
{
	int n = 0;
	if (frame < 0) return 0;
	if (frame >= 220 && frame <= 234) {
		put(out, &n, FA_text, 0, -81, -79, 1, 1, text_shade(frame));
		put(out, &n, FA_cover, 0, -64, -52, 1, 1, text_shade(frame));
	}
	triforce(out, &n, TRI_RIGHT, 4, frame, true);
	triforce(out, &n, TRI_LEFT, 4, frame, false);
	triforce(out, &n, TRI_CENTRE, 5, frame, false);
	if (frame >= 235) put(out, &n, FA_text, 0, -81, -79, 1, 1, text_shade(frame));
	if (frame >= 259) {
		float y = frame >= 263 ? -104.0f : -240.0f + (-104.0f + 240.0f) * (float)(frame - 259) / 4.0f;
		put(out, &n, FA_sword, 0, -75, y, 1, 1, 255);
	}
	if (frame == 281 || frame == 282) put(out, &n, FA_shimmer4, 0, -62, frame == 281 ? 13 : 15, 1, 1, 255);
	if (frame == 280) put(out, &n, FA_shimmer3, 0, -63, 9, 1, 1, 255);
	if (frame >= 271 && frame <= 279) put(out, &n, FA_shimmer2, 0, -62.0f - (float)(frame - 271) / 8.0f, -59.0f + 65.0f * (float)(frame - 271) / 8.0f, 1, 1, 255);
	if (frame == 270) put(out, &n, FA_shimmer1, 0, -62, -63, 1, 1, 255);
	if (frame >= 235) put(out, &n, FA_cover, 0, -64, -52, 1, 1, text_shade(frame));
	if (frame <= 36) put(out, &n, FA_nintendo, 0, -28, -16, 1, 1, 255);
	return n;
}
