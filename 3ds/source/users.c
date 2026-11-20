#include "users.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAGIC 0x55494F44u /* "DOIU" */
#define VERSION 4

/* Version 1 had neither the character nor the graded challenges: they start at Link and Hero's Path. */
typedef struct {
	bool used;
	char name[USER_NAME_MAX + 1];
	uint32_t stats[GS_COUNT];
	uint32_t best_ms;
	uint8_t bonus, challenges;
} UserV1;
typedef struct { uint32_t magic, version; UserV1 users[USER_COUNT]; uint32_t sum; } FileV1;
/* Version 2 had no HUD preference: it starts shown. */
typedef struct {
	bool used;
	char name[USER_NAME_MAX + 1];
	uint32_t stats[GS_COUNT];
	uint32_t best_ms;
	uint8_t bonus, challenges, character, opt[GO_COUNT];
} UserV2;
typedef struct { uint32_t magic, version; UserV2 users[USER_COUNT]; uint32_t sum; } FileV2;
typedef struct {
	bool used;
	char name[USER_NAME_MAX + 1];
	uint32_t stats[GS_COUNT], best_ms;
	uint8_t bonus, challenges, character, opt[GO_COUNT], hud_off;
} UserV3;
typedef struct { uint32_t magic, version; UserV3 users[USER_COUNT]; uint32_t sum; } FileV3;
typedef struct { uint32_t magic, version; Users users; uint32_t sum; } File;
#define MAX_FILE (sizeof(File) > sizeof(FileV2) ? sizeof(File) : sizeof(FileV2))

static uint32_t checksum(const void *data, size_t length)
{
	const uint8_t *b = data;
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < length; i++) h = (h ^ b[i]) * 16777619u;
	return h;
}

bool users_name_char(char c) { return c >= ' ' && c <= '~'; }

void users_init(Users *s) { memset(s, 0, sizeof *s); }

static bool valid(const User *u)
{
	if (!u->used) return true;
	size_t n = strnlen(u->name, sizeof u->name);
	if (n == 0 || n > USER_NAME_MAX) return false;
	for (size_t i = 0; i < n; i++) if (!users_name_char(u->name[i])) return false;
	return u->hud_off <= 1 && !(u->prisoner_fortunes & ~PRISONER_FORTUNE_MASK) &&
	    u->bonus < BONUS_COUNT && u->challenges <= CH_ALL && u->character < CHARACTER_COUNT && setup_valid(u->opt);
}

bool users_load(Users *s, const char *path)
{
	users_init(s);
	File f;
	FILE *in = fopen(path, "rb");
	if (!in) return false;
	uint8_t raw[MAX_FILE + 1];
	const size_t n = fread(raw, 1, sizeof raw, in);
	fclose(in);
	memset(&f, 0, sizeof f);
	uint32_t magic = 0, version = 0;
	if (n >= 8) { memcpy(&magic, raw, 4); memcpy(&version, raw + 4, 4); }
	if (magic != MAGIC) return false;
	if (version == 1 && n == sizeof(FileV1)) {
		FileV1 old;
		memcpy(&old, raw, sizeof old);
		if (old.sum != checksum(&old, offsetof(FileV1, sum))) return false;
		f.magic = MAGIC; f.version = VERSION;
		for (int i = 0; i < USER_COUNT; i++) {
			User *u = &f.users.u[i];
			u->used = old.users[i].used;
			memcpy(u->name, old.users[i].name, sizeof u->name);
			memcpy(u->stats, old.users[i].stats, sizeof u->stats);
			u->best_ms = old.users[i].best_ms; u->bonus = old.users[i].bonus; u->challenges = old.users[i].challenges;
		}
	} else if (version == 2 && n == sizeof(FileV2)) {
		FileV2 old;
		memcpy(&old, raw, sizeof old);
		if (old.sum != checksum(&old, offsetof(FileV2, sum))) return false;
		f.magic = MAGIC; f.version = VERSION;
		for (int i = 0; i < USER_COUNT; i++) {
			User *u = &f.users.u[i];
			u->used = old.users[i].used;
			memcpy(u->name, old.users[i].name, sizeof u->name);
			memcpy(u->stats, old.users[i].stats, sizeof u->stats);
			u->best_ms = old.users[i].best_ms; u->bonus = old.users[i].bonus; u->challenges = old.users[i].challenges;
			u->character = old.users[i].character;
			memcpy(u->opt, old.users[i].opt, GO_COUNT);
		}
	} else if (version == 3 && n == sizeof(FileV3)) {
		FileV3 old;
		memcpy(&old, raw, sizeof old);
		if (old.sum != checksum(&old, offsetof(FileV3, sum))) return false;
		f.magic = MAGIC; f.version = VERSION;
		for (int i = 0; i < USER_COUNT; i++) {
			const UserV3 *v = &old.users[i];
			User *u = &f.users.u[i];
			u->used = v->used;
			memcpy(u->name, v->name, sizeof u->name);
			memcpy(u->stats, v->stats, sizeof u->stats);
			u->best_ms = v->best_ms; u->bonus = v->bonus; u->challenges = v->challenges;
			u->character = v->character; u->hud_off = v->hud_off;
			memcpy(u->opt, v->opt, GO_COUNT);
		}
	} else if (version == VERSION && n == sizeof f) {
		memcpy(&f, raw, sizeof f);
		if (f.sum != checksum(&f, offsetof(File, sum))) return false;
	} else return false;
	for (int i = 0; i < USER_COUNT; i++) {
		if (!valid(&f.users.u[i])) return false;
		for (int k = 0; k < GS_COUNT; k++) if (f.users.u[i].stats[k] > 999999999u) return false;
	}
	*s = f.users;
	return true;
}

void users_setup(const User *u, Setup *out)
{
	setup_defaults(out);
	memcpy(out->opt, u->opt, GO_COUNT);
	out->character = u->character; out->challenges = u->challenges; out->bonus = u->bonus;
}

bool users_save(const Users *s, const char *path)
{
	File f;
	memset(&f, 0, sizeof f);
	f.magic = MAGIC; f.version = VERSION; f.users = *s;
	f.sum = checksum(&f, offsetof(File, sum));
	char tmp[256];
	if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return false;
	FILE *out = fopen(tmp, "wb");
	if (!out) return false;
	bool ok = fwrite(&f, sizeof f, 1, out) == 1;
	ok = fclose(out) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) { remove(tmp); return false; }
	return true;
}

static bool set_name(User *u, const char *name)
{
	size_t n = strlen(name);
	if (n == 0 || n > USER_NAME_MAX) return false;
	for (size_t i = 0; i < n; i++) if (!users_name_char(name[i])) return false;
	memset(u->name, 0, sizeof u->name);
	memcpy(u->name, name, n);
	u->used = true;
	return true;
}

bool users_register(Users *s, int i, const char *name)
{
	if (i < 0 || i >= USER_COUNT) return false;
	User fresh;
	memset(&fresh, 0, sizeof fresh);
	if (!set_name(&fresh, name)) return false;
	s->u[i] = fresh;
	return true;
}

bool users_rename(Users *s, int i, const char *name)
{
	if (i < 0 || i >= USER_COUNT || !s->u[i].used) return false;
	return set_name(&s->u[i], name);
}

void users_delete(Users *s, int i)
{
	if (i >= 0 && i < USER_COUNT) memset(&s->u[i], 0, sizeof s->u[i]);
}

void users_add_stats(Users *s, int i, Game *g)
{
	if (i >= 0 && i < USER_COUNT && s->u[i].used) {
		User *u = &s->u[i];
		for (int k = 0; k < GS_COUNT; k++) {
			uint64_t sum = (uint64_t)u->stats[k] + g->stats[k];
			u->stats[k] = sum > 999999999u ? 999999999u : (uint32_t)sum;
		}
		if (g->win_ticks) {
			uint32_t ms = (uint32_t)((uint64_t)g->win_ticks * 1000 / 60);
			if (!u->best_ms || ms < u->best_ms) u->best_ms = ms ? ms : 1;
		}
	}
	memset(g->stats, 0, sizeof g->stats);
	g->win_ticks = 0;
}

bool users_migrate_legacy(Users *s, const char *legacy, const char *slot0)
{
	for (int i = 0; i < USER_COUNT; i++) if (s->u[i].used) return false;
	FILE *old = fopen(legacy, "rb");
	if (!old) return false;
	fclose(old);
	FILE *dest = fopen(slot0, "rb");
	if (dest) { fclose(dest); return false; }
	if (rename(legacy, slot0) != 0) return false;
	return users_register(s, 0, "Link");
}

void users_time_str(uint32_t ms, char out[16])
{
	const uint32_t secs = ms / 1000, cs = (ms % 1000) / 10;
	const uint32_t h = secs / 3600, m = secs / 60 % 60, sec = secs % 60;
	if (h) snprintf(out, 16, "%u:%02u:%02u.%02u", (unsigned)h, (unsigned)m, (unsigned)sec, (unsigned)cs);
	else if (m) snprintf(out, 16, "%u:%02u.%02u", (unsigned)m, (unsigned)sec, (unsigned)cs);
	else snprintf(out, 16, "%u.%02u", (unsigned)sec, (unsigned)cs);
}
