#ifndef MASKS_H
#define MASKS_H

#include <stdbool.h>

/* A GameMaker collision mask. l, t, r and b are an inclusive pixel box relative to the anchor the port draws the
   sprite from (its origin or its centre); (ax, ay) is the instance origin relative to that anchor. `bits` is NULL for a
   plain rectangle, otherwise one bit per pixel of the box, most significant bit first, `stride` bytes per row. */
typedef struct { short l, t, r, b, stride, ax, ay; const unsigned char *bits; } Mask;

extern const Mask MASK_SWORD_UPGRADES[20];
extern const Mask MASK_SWORD[4];     /* sSword0 frames 0 to 3, precise, anchored on the hilt */
extern const Mask MASK_FINAL5[5];
extern const Mask MASK_ADVANCED[4];
extern const Mask MASK_MACE[4];
extern const Mask MASK_THREE[3];
extern const Mask MASK_ZAZAK[4];
extern const Mask MASK_BATCH10B[4];
extern const Mask MASK_ZIRRO[4];
extern const Mask MASK_BATCH10A[5];
extern const Mask MASK_BATCH5[5];
extern const Mask MASK_FLOATING_HEAD[1];
extern const Mask MASK_BLOB_SHOCK[1];
extern const Mask MASK_NEW_ENEMIES[5]; /* Gibdo, Buzz, Ropa, Tektite, Hardhat Beetle */
extern const Mask MASK_HOARDER[1];
extern const Mask MASK_POPO[1];
extern const Mask MASK_CRAB[1];
extern const Mask MASK_SOLDIER[4]; /* simple soldier, direction order up/down/left/right */
extern const Mask MASK_ENEMY[5];     /* EN_OCTOROK, EN_KEESE, EN_ROPE, EN_ZOL, EN_RAT, centred */
extern const Mask MASK_ARMOS[1];
extern const Mask MASK_AGHANIM[2];   /* facing down, left and right; facing up */
extern const Mask MASK_LANMOLA[3];   /* head, body, tail */
extern const Mask MASK_MOLDORM[3];   /* head (precise), body, tail (precise) */
extern const Mask MASK_LINK_HIT[1];  /* sLink_HitBox, the box enemies test against, anchored on Link's feet */
extern const Mask MASK_LINK_WALL;    /* Link's own mask, the box walls test against, anchored on his feet */
extern const Mask MASK_POT[1];
extern const Mask MASK_BEAM[1];    /* sSwordBeam, the master sword's beam: a precise disc, centred */

/* True when pixel (x, y), relative to the anchor, belongs to the mask. */
bool mask_pixel(const Mask *m, int x, int y);

/* Mask `a` placed at (ax, ay) against mask `b` placed at (bx, by); positions round to whole pixels like GameMaker's. */
bool mask_overlap(const Mask *a, float ax, float ay, const Mask *b, float bx, float by);

/* Same, with `a` scaled by (xs, ys) about its anchor then rotated counter-clockwise by deg degrees (image_xscale,
   image_yscale and image_angle). Each pixel of `a` is tested by its centre, so quarter turns and mirrors are exact. */
bool mask_overlap_xf(const Mask *a, float ax, float ay, float xs, float ys, float deg, const Mask *b, float bx, float by);

/* Mask placed at (ax, ay) against the pixels covered by the rectangle [l, r) x [t, b). */
bool mask_overlap_rect(const Mask *a, float ax, float ay, float l, float t, float r, float b);

/* Mask placed at (ax, ay) against a circle (GameMaker's collision_circle): any mask pixel centre within r of (cx, cy). */
bool mask_overlap_circle(const Mask *a, float ax, float ay, float cx, float cy, float r);

/* The mask's box as a rectangle [l, r) x [t, b) placed at (x, y). */
void mask_rect(const Mask *m, float x, float y, float *l, float *t, float *r, float *b);

#endif
