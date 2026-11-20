#include "dialogue.h"

#include <stdio.h>
#include <string.h>

#include "hud_font.h"

int dialogue_text_width(const char *s)
{
	int w = 0;
	for (; *s; s++)
		if (*s >= 32 && *s <= 126) w += HUD_FONT_ADVANCE[*s - 32];
	return w;
}

static void add_line(Dialogue *d, const char *s, int n)
{
	if (d->count >= DLG_MAX_LINES) return;
	if (n >= DLG_LINE_LEN) n = DLG_LINE_LEN - 1;
	memcpy(d->lines[d->count], s, (size_t)n);
	d->lines[d->count++][n] = '\0';
}

/* SplitSentenceToArray: a line takes words while it stays narrower than the surface; the word that does not fit starts the next one. */
static void wrap(Dialogue *d, const char *text)
{
	char buf[512];
	snprintf(buf, sizeof buf, "%s ", text);
	const int len = (int)strlen(buf);
	int line_start = 0, word_start;
	do {
		bool done = false;
		int line_len = 0;
		word_start = line_start;
		do {
			int next = word_start;
			while (next < len - 1 && buf[next] != ' ') next++;
			char trial[DLG_LINE_LEN * 4];
			int n = next - line_start;
			if (n < 0) n = 0;
			if (n > (int)sizeof trial - 1) n = (int)sizeof trial - 1;
			memcpy(trial, buf + line_start, (size_t)n);
			trial[n] = '\0';
			if (dialogue_text_width(trial) >= DLG_TEXT_W) {
				done = true;
			} else {
				line_len = n;
				word_start = line_start + line_len + 1;
			}
		} while (!done && word_start < len);
		add_line(d, buf + line_start, line_len);
		line_start += line_len + 1;
		if (line_len == 0 && line_start >= len) break;
	} while (line_start < len);
}

void dialogue_open(Dialogue *d, const char *text)
{
	memset(d, 0, sizeof *d);
	d->active = true;
	d->status = DLG_OPENING;
	if (strchr(text, '\\')) {
		for (const char *s = text;;) {
			const char *e = strchr(s, '\\');
			add_line(d, s, (int)(e ? e - s : (int)strlen(s)));
			if (!e) break;
			s = e + 1;
		}
	} else if (strchr(text, '^')) {
		const char *e = strchr(text, '^');
		add_line(d, text, (int)(e - text));
		wrap(d, e + 1);
	} else {
		wrap(d, text);
	}
	d->left = d->count;
}

void dialogue_step(Dialogue *d, bool key)
{
	d->events = 0;
	if (!d->active) return;
	switch (d->status) {
	case DLG_OPENING:
		if (d->height < DLG_SURFACE_H) {
			d->height += DLG_LINE_H;
			d->events |= DLG_EV_TEXT;
			if (d->height >= DLG_SURFACE_H) {
				d->height = DLG_SURFACE_H;
				d->status = DLG_WAIT;
				d->events |= DLG_EV_DONE;
			} else {
				d->delay = 4;
				d->status = DLG_DELAY;
				d->last = DLG_OPENING;
			}
		}
		break;
	case DLG_WAIT:
		if (d->left <= 3) {
			if (key) d->status = DLG_CLOSING;
		} else if (key) {
			d->status = DLG_SCROLL;
		}
		break;
	case DLG_SCROLL: {
		d->y -= 8;
		d->events |= DLG_EV_TEXT;
		const int lines = d->left < 1 ? 1 : d->left > 3 ? 3 : d->left;
		if (d->y % (lines * DLG_LINE_H) == 0) {
			d->left = d->left > 3 ? d->left - 3 : 0;
			d->status = DLG_WAIT;
			d->events |= DLG_EV_DONE;
		} else {
			d->delay = 4;
			d->status = DLG_DELAY;
			d->last = DLG_SCROLL;
		}
		break;
	}
	case DLG_DELAY:
		if (--d->delay == 0) d->status = d->last;
		break;
	case DLG_CLOSING:
		d->active = false;
		break;
	}
}
