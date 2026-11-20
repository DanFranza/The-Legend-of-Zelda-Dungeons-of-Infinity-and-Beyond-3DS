#include "wallmaster.h"
#include <math.h>

#define DEG 0.0174532925f

bool wallmaster_hunts(int level, bool challenge) { return challenge && level > 0 && level < 13 && level != 6 && level != 10; }

void wallmaster_spawn(Wallmaster *w, int level, int room, float x, float y)
{
	const float l = (float)level;
	*w = (Wallmaster){ .on = true, .level = level, .room = room, .x = x, .y = y, .spawn_wait = WM_SPAWN_FIRST, .hover = WM_HOVER };
	w->attack = (l + 1) * 0.25f;
	w->chase = fminf(0.475f + l * 0.025f, 0.75f);
	w->idle = level < 40 ? 41 - level : 1;
	w->wait = w->idle;
}

bool wallmaster_step(Wallmaster *w, float lx, float ly, int dir, int room, bool frozen, bool can_attack)
{
	if (frozen) {
		w->visible = false;
		w->lunge = 0;
		w->hover = WM_HOVER;
		w->wait = w->idle;
		return false;
	}
	if (room != w->room) { /* a new room: it comes back from behind Link */
		static const int BX[4] = { 0, 0, 1, -1 }, BY[4] = { 1, -1, 0, 0 };
		w->room = room;
		w->x = lx + BX[dir] * WM_BEHIND;
		w->y = ly + BY[dir] * WM_BEHIND;
		w->spawn_wait = WM_SPAWN_ROOM;
		w->lunge = 0;
		w->hover = WM_HOVER;
	}
	if (w->spawn_wait > 0) {
		w->spawn_wait--;
		w->visible = false;
		return false;
	}
	w->visible = true;
	w->bob = (w->bob + 4) % 360;
	const float cy = ly - 6; /* the centre of Link */
	bool hit = false;
	if (w->lunge > 0) {
		w->x += w->ux * WM_LUNGE_SPEED;
		w->y += w->uy * WM_LUNGE_SPEED;
		w->hover = w->hover > 3 ? w->hover - 3 : 0;
		w->lunge--;
		if (w->hover <= 3 && can_attack && hypotf(w->x - lx, w->y - cy) < WM_HIT_DIST) {
			hit = true;
			w->lunge = 0;
		}
		if (w->lunge == 0) w->wait = w->idle;
		return hit;
	}
	if (w->hover < WM_HOVER) w->hover++;
	if (w->wait > 0) w->wait--;
	const float dx = lx - w->x, dy = cy - w->y, dist = hypotf(dx, dy);
	if (dist > 0) {
		const float step = fminf(w->chase, dist);
		w->x += dx / dist * step;
		w->y += dy / dist * step;
		if (w->wait == 0 && dist <= WM_REACH && can_attack) {
			w->ux = dx / dist;
			w->uy = dy / dist;
			w->lunge = WM_LUNGE_TICKS;
		}
	} else if (w->wait == 0 && can_attack) {
		w->ux = 1; /* point_direction of two equal points is 0 */
		w->uy = 0;
		w->lunge = WM_LUNGE_TICKS;
	}
	return false;
}

float wallmaster_draw_y(const Wallmaster *w) { return w->y - (float)w->hover - sinf((float)w->bob * DEG) * 2; }

int wallmaster_frame(const Wallmaster *w) { return w->lunge > 0 ? 1 : 0; }
