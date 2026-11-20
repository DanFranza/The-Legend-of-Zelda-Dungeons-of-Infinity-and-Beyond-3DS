#include <math.h>
#include "masks.h"

bool mask_pixel(const Mask *m, int x, int y)
{
	if (x < m->l || x > m->r || y < m->t || y > m->b) return false;
	if (!m->bits) return true;
	const int i = x - m->l, j = y - m->t;
	return (m->bits[j * m->stride + (i >> 3)] >> (7 - (i & 7))) & 1;
}

static int px(float v) { return (int)floorf(v + 0.5f); }

bool mask_overlap(const Mask *a, float ax, float ay, const Mask *b, float bx, float by)
{
	const int x0 = px(ax), y0 = px(ay), x1 = px(bx), y1 = px(by);
	for (int y = a->t; y <= a->b; y++)
		for (int x = a->l; x <= a->r; x++)
			if (mask_pixel(a, x, y) && mask_pixel(b, x0 + x - x1, y0 + y - y1)) return true;
	return false;
}

bool mask_overlap_xf(const Mask *a, float ax, float ay, float xs, float ys, float deg, const Mask *b, float bx, float by)
{
	const float rad = deg * 3.14159265f / 180.0f, c = cosf(rad), s = sinf(rad);
	const int x1 = px(bx), y1 = px(by);
	for (int y = a->t; y <= a->b; y++)
		for (int x = a->l; x <= a->r; x++) {
			if (!mask_pixel(a, x, y)) continue;
			const float dx = ((float)x + 0.5f) * xs, dy = ((float)y + 0.5f) * ys;
			const int wx = (int)floorf(px(ax) + dx * c + dy * s), wy = (int)floorf(px(ay) - dx * s + dy * c);
			if (mask_pixel(b, wx - x1, wy - y1)) return true;
		}
	return false;
}

bool mask_overlap_rect(const Mask *a, float ax, float ay, float l, float t, float r, float b)
{
	const int x0 = px(ax), y0 = px(ay);
	for (int y = a->t; y <= a->b; y++)
		for (int x = a->l; x <= a->r; x++)
			if (mask_pixel(a, x, y) && x0 + x + 1 > l && x0 + x < r && y0 + y + 1 > t && y0 + y < b) return true;
	return false;
}

bool mask_overlap_circle(const Mask *a, float ax, float ay, float cx, float cy, float r)
{
	const int x0 = px(ax), y0 = px(ay);
	for (int y = a->t; y <= a->b; y++)
		for (int x = a->l; x <= a->r; x++) {
			if (!mask_pixel(a, x, y)) continue;
			const float dx = (float)(x0 + x) + 0.5f - cx, dy = (float)(y0 + y) + 0.5f - cy;
			if (dx * dx + dy * dy <= r * r) return true;
		}
	return false;
}

void mask_rect(const Mask *m, float x, float y, float *l, float *t, float *r, float *b)
{
	*l = px(x) + m->l; *t = px(y) + m->t; *r = px(x) + m->r + 1; *b = px(y) + m->b + 1;
}
