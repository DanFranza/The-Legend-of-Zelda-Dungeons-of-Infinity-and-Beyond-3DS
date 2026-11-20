#include "keepers.h"
#include <stdio.h>
#include <string.h>

const KeeperRound *keepers_find(const KeeperTrace *trace, int level, int round)
{
	for (int i = 0; i < trace->count; i++) {
		const KeeperRound *row = &trace->rows[i];
		if (row->level == level && row->round == round) return row;
	}
	return NULL;
}

bool keepers_valid(const KeeperTrace *trace)
{
	if (trace->count > KEEPER_ROUNDS) return false;
	uint8_t rounds[DUN_LEVELS + 1] = {0};
	bool justin = false;
	for (int i = 0; i < trace->count; i++) {
		const KeeperRound *row = &trace->rows[i];
		if (!row->level || row->level > DUN_LEVELS || row->round != ++rounds[row->level] ||
		    !row->count || row->count > KEEPER_PER_ROUND) return false;
		unsigned used = 0;
		for (int j = 0; j < KEEPER_COUNT; j++) {
			const unsigned k = row->deck[j];
			if (k >= KEEPER_COUNT || (used & (1u << k))) return false;
			used |= 1u << k;
		}
		int consumed = 0;
		for (int j = 0; j < row->count; j++) {
			const unsigned k = row->portraits[j];
			if (k > KEEPER_JUSTIN || (k == KEEPER_MINES) != (row->level == 10)) return false;
			if (k == KEEPER_JUSTIN) {
				if (row->level != 12 || justin || j != 0) return false;
				justin = true;
			}
			if (k < KEEPER_COUNT) {
				if (consumed < KEEPER_COUNT ? k != row->deck[consumed] : k >= KEEPER_COUNT - 1) return false;
				consumed++;
			}
		}
	}
	return true;
}

static bool number(const char **line, unsigned *result)
{
	const char *s = *line;
	if (*s < '0' || *s > '9') return false;
	unsigned n = 0;
	do {
		n = n * 10 + (unsigned)(*s++ - '0');
		if (n > 255) return false;
	} while (*s >= '0' && *s <= '9');
	*result = n;
	*line = s;
	return true;
}

static bool field(const char **s, unsigned *out)
{
	if (**s != ' ' && **s != '\t') return false;
	do { ++*s; } while (**s == ' ' || **s == '\t');
	return number(s, out);
}

/* A partial or malformed row is never consumed as a different portrait. */
bool keepers_load(KeeperTrace *trace, const char *path)
{
	FILE *f = fopen(path, "r");
	if (!f) return false;
	KeeperTrace parsed = {0};
	KeeperRound *row = NULL;
	char line[128];
	bool ok = fgets(line, sizeof line, f) &&
	          (!strcmp(line, "DOI_KEEPERS_V1\n") || !strcmp(line, "DOI_KEEPERS_V1\r\n"));
	while (ok && fgets(line, sizeof line, f)) {
		const char *s = line;
		unsigned level, round;
		if (s[0] == 'D' && s[1] == ' ') {
			s += 2;
			if (parsed.count == KEEPER_ROUNDS || !number(&s, &level) || !field(&s, &round)) { ok = false; break; }
			row = &parsed.rows[parsed.count++];
			row->level = level; row->round = round;
			for (int j = 0; j < KEEPER_COUNT; j++) {
				unsigned k;
				if (!field(&s, &k)) { ok = false; break; }
				row->deck[j] = k;
			}
		} else {
			unsigned position, k;
			if (!row || !number(&s, &level) || !field(&s, &round) ||
			    !field(&s, &position) || !field(&s, &k) || row->level != level || row->round != round ||
			    row->count == KEEPER_PER_ROUND || position != row->count + 1u) { ok = false; break; }
			row->portraits[row->count++] = k;
		}
		while (*s == ' ' || *s == '\t') s++;
		if (*s == '\r') s++;
		if (*s != '\n' || s[1]) ok = false;
	}
	ok = ok && !ferror(f) && keepers_valid(&parsed);
	fclose(f);
	if (ok) *trace = parsed;
	return ok;
}
