#include "dungeon.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* Flood-fills over dungeon_cross from the entrance and reports whether the exit door is reached. */
static bool reaches_exit(const Dungeon *d)
{
	bool seen[DUN_GRID][DUN_GRID] = { { false } };
	int stack[DUN_GRID * DUN_GRID][2], n = 0, cx, cy, px, py;
	dungeon_start(d, &cx, &cy, &px, &py);
	seen[cy][cx] = true;
	stack[n][0] = cx; stack[n][1] = cy; n++;
	while (n) {
		n--;
		int x = stack[n][0], y = stack[n][1];
		DunSide sides[4];
		dungeon_openings(d, x, y, sides);
		for (int s = 0; s < 4; s++) {
			int count = sides[s].kind == DUN_DOORS ? sides[s].n : sides[s].kind == DUN_OPEN ? 1 : 0;
			for (int i = 0; i < count; i++) {
				int pos = sides[s].kind == DUN_OPEN ? 128 : sides[s].pos[i], nx, ny;
				int r = dungeon_cross(d, x, y, s, pos, &nx, &ny);
				if (r == DUN_EXIT) return true;
				if (r == DUN_MOVE && !seen[ny][nx]) { seen[ny][nx] = true; stack[n][0] = nx; stack[n][1] = ny; n++; }
			}
		}
		int wx, wy;
		if (dungeon_warp(d, x, y, &wx, &wy) && !seen[wy][wx]) { seen[wy][wx] = true; stack[n][0] = wx; stack[n][1] = wy; n++; }
	}
	return false;
}

/* Follow door links using only the source objectives, without lucky pot or enemy drops. */
static bool reaches_exit_with_keys(const Dungeon *d)
{
	bool seen[DUN_GRID][DUN_GRID] = { { false } }, claimed[DUN_MAX_ROOMS] = { false };
	int cx, cy, px, py, keys = 0;
	dungeon_start(d, &cx, &cy, &px, &py);
	seen[cy][cx] = true;
	for (;;) {
		bool changed = false;
		int locked_x = -1, locked_y = -1;
		for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) {
			if (!seen[y][x]) continue;
			const int ri = d->map[y][x];
			if (!claimed[ri] && dungeon_key_room(&d->rooms[ri])) { claimed[ri] = true; keys++; }
			DunSide sides[4]; dungeon_openings(d, x, y, sides);
			for (int side = 0; side < 4; side++) {
				const DunSide *edge = &sides[side];
				for (int i = 0; i < (edge->kind == DUN_OPEN ? 1 : edge->n); i++) {
					int nx, ny;
					const int pos = edge->kind == DUN_OPEN ? 128 : edge->pos[i];
					const int cross = dungeon_cross(d, x, y, side, pos, &nx, &ny);
					if (cross == DUN_EXIT) return true;
					if (cross != DUN_MOVE || seen[ny][nx]) continue;
					if (edge->kind != DUN_OPEN && edge->status[i] == DOOR_LOCKED) {
						locked_x = nx; locked_y = ny;
						continue;
					}
					seen[ny][nx] = changed = true;
				}
			}
			int wx, wy;
			if (dungeon_warp(d, x, y, &wx, &wy) && !seen[wy][wx]) seen[wy][wx] = changed = true;
		}
		if (changed) continue;
		if (!keys || locked_x < 0) return false;
		seen[locked_y][locked_x] = true;
		keys--;
	}
}

int main(int argc, char **argv)
{
	CHECK(argc == 2 && dungeon_load(argv[1]));
	if (fails) return 1;
	CHECK(!dungeon_load("/tmp/doi_missing.bin"));
	CHECK(dungeon_load(argv[1]));

	CHECK(dungeon_class(1) == 0 && dungeon_class(5) == 3 && dungeon_class(12) == 5 && dungeon_class(13) == 6);
	CHECK(dungeon_start_dir(1) == 1 && dungeon_start_dir(2) == 2 && dungeon_is_boss_level(7) && !dungeon_is_boss_level(8));

	int built = 0, reachable = 0, total = 0;
	static Dungeon d;
	for (int cls = 0; cls < 6; cls++) {
		for (int t = 0; t < dungeon_template_count(cls); t++) {
			for (int tr = 0; tr < 8; tr++) {
				total++;
				bool ok = dungeon_build(&d, 1, cls, t, tr);
				int cells = 0, area = 0;
				for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) cells += d.map[y][x] >= 0;
				for (int i = 0; i < d.nrooms; i++) area += d.rooms[i].gw * d.rooms[i].gh;
				CHECK(cells == area); /* rooms never overlap and stay on the grid */
				if (!ok) continue;
				built++;
				if (reaches_exit(&d)) reachable++;
			}
		}
	}
	printf("built %d of %d, exit reachable in %d\n", built, total, reachable);
	CHECK(built > total / 4 && reachable == built);

	/* Generation is deterministic and always produces a playable level for every real level. */
	static Dungeon a, b;
	for (int level = 0; level <= DUN_LEVELS; level++) {
		int good = 0, unsolved = 0, key_blocked = 0;
		for (uint32_t seed = 1; seed <= 400; seed++) {
			if (!dungeon_generate(&a, level, seed)) continue;
			CHECK(dungeon_generate(&b, level, seed) && memcmp(&a, &b, sizeof a) == 0);
			good++;
			/* boss levels carry one arena that is a real room (the exit leads out of it); the others have none */
			CHECK(dungeon_is_boss_level(level) ? (a.boss_room >= 0 && a.boss_room < a.nrooms && (level == DUN_LEVELS || a.boss_room == a.exit_room)) : a.boss_room < 0);
			if (a.exit_room >= 0 && !reaches_exit(&a)) unsolved++;
			if (level != 6 && a.exit_room >= 0 && !reaches_exit_with_keys(&a)) key_blocked++;
		}
		printf("level %2d: %d/400 seeds generate, %d without a route to the exit\n", level, good, unsolved);
		CHECK(unsolved == 0);
		if (key_blocked) printf("level %d: %d layouts lack a key route\n", level, key_blocked);
		CHECK(key_blocked == 0);
		CHECK(good == 400);
	}
	/* Secret rooms are one-door dead ends hidden behind a bomb wall; shops follow the original room-count cap and are never on the first level. */
	int open_kinds[ROOM_KIND_COUNT] = {0};
	int secrets = 0, shops = 0, opened = 0, multi_shop_levels = 0, open_fairies = 0, open_ponds = 0;
	for (int level = 1; level < DUN_LEVELS; level++) {
		for (uint32_t seed = 1; seed <= 400; seed++) {
			if (!dungeon_generate(&a, level, seed)) continue;
			int nshop = 0, nsecret = 0, fairy = 0, pond = 0, large = 0;
			for (int i = 0; i < a.nrooms; i++) {
				const DunRoom *r = &a.rooms[i];
				if (r->kind == ROOM_SHOP) {
					nshop++;
					CHECK(level >= 2 && (r->special == 0 || (r->special == 5 && r->ndoors == 1 && r->doors[0].status == DOOR_OPEN)) && r->gw == 1 && r->gh == 1 && i != a.entrance && i != a.exit_room && i != a.boss_room);
				}
				if (r->kind == ROOM_OPEN_FAIRY || r->kind == ROOM_OPEN_ZORA) {
					fairy += r->kind == ROOM_OPEN_FAIRY;
					pond += r->kind == ROOM_OPEN_ZORA;
					CHECK(level != 1 && r->special == 5 && r->ndoors == 1 && r->doors[0].status == DOOR_OPEN);
					if (level == 6 || level == 10)
						CHECK(r->kind == ROOM_OPEN_ZORA && r->gx == (level == 6 ? 6 : 7) && r->gy == 1);
					CHECK(!dungeon_secret_door(&a, r->gx, r->gy, r->doors[0].side, NULL));
				}
				if (r->kind >= ROOM_OPEN_TREASURE && r->kind <= ROOM_OPEN_KINSTONE) {
					CHECK(r->special == 5 && r->ndoors == 1 && r->doors[0].status == DOOR_OPEN);
					CHECK(!dungeon_secret_door(&a, r->gx, r->gy, r->doors[0].side, NULL));
					CHECK(dungeon_room_secret(dungeon_cell_kind(&a, r->gx, r->gy)));
					open_kinds[r->kind]++;
				}
				large += r->kind == ROOM_OPEN_LARGE_TREASURE || r->kind == ROOM_SECRET_LARGE_TREASURE;
				if (dungeon_room_secret(r->kind)) {
					nsecret++;
					CHECK(r->special == 5 && r->gw == 1 && r->gh == 1 && r->ndoors == 1 && r->doors[0].status == DOOR_SECRET && r->warp < 0);
					CHECK(i != a.entrance && i != a.exit_room && i != a.boss_room);
					int cx = r->gx, cy = r->gy, pos;
					CHECK(dungeon_secret_door(&a, cx, cy, r->doors[0].side, &pos) && pos >= 24 && pos <= 232);
					DunSide sides[4];
					dungeon_openings(&a, cx, cy, sides);
					CHECK(sides[r->doors[0].side].kind == DUN_WALL);
					CHECK(dungeon_cell_kind(&a, cx, cy) == r->kind);
				}
			}
			CHECK(nshop <= (a.nrooms + 13) / 14 && fairy <= 1 && pond <= 1 && large <= 1);
			open_fairies += fairy; open_ponds += pond;
			shops += nshop;
			multi_shop_levels += nshop > 1;
			secrets += nsecret;
			if (level != 6 && a.exit_room >= 0) CHECK(reaches_exit(&a));
			/* bombing the wall joins the dead end to its neighbour in both directions */
			for (int i = 0; i < a.nrooms; i++) {
				const DunRoom *r = &a.rooms[i];
				if (!dungeon_room_secret(r->kind)) continue;
				int cx = r->gx, cy = r->gy, side = r->doors[0].side, nx, ny;
				CHECK(dungeon_cross(&a, cx, cy, side, 128, &nx, &ny) == DUN_BLOCKED);
				CHECK(dungeon_open_secret(&a, cx, cy, side));
				CHECK(!dungeon_open_secret(&a, cx, cy, side));
				DunSide sides[4];
				dungeon_openings(&a, cx, cy, sides);
				CHECK(sides[side].kind == DUN_DOORS);
				CHECK(dungeon_cross(&a, cx, cy, side, sides[side].pos[0], &nx, &ny) == DUN_MOVE);
				DunSide back[4];
				dungeon_openings(&a, nx, ny, back);
				CHECK(back[(side + 2) % 4].kind == DUN_DOORS);
				int returns = 0, bx, by;
				for (int k = 0; k < back[(side + 2) % 4].n; k++)
					if (dungeon_cross(&a, nx, ny, (side + 2) % 4, back[(side + 2) % 4].pos[k], &bx, &by) == DUN_MOVE && bx == cx && by == cy) returns = 1;
				CHECK(returns);
				opened++;
				break;
			}
		}
	}
	for (int k = ROOM_OPEN_TREASURE; k <= ROOM_OPEN_KINSTONE; k++) CHECK(open_kinds[k] > 0);
	printf("%d secret rooms, %d shops, %d opened\n", secrets, shops, opened);
	CHECK(secrets > 200 && shops > 1000 && opened > 100 && multi_shop_levels > 0 && open_fairies > 0 && open_ponds > 0);
	CHECK(dungeon_cell_kind(&a, -1, 0) == ROOM_NORMAL);

	/* Corrupt or truncated files are rejected, never read out of bounds. */
	FILE *f = fopen(argv[1], "rb");
	static uint8_t raw[1 << 20];
	long size = (long)fread(raw, 1, sizeof raw, f);
	fclose(f);
	CHECK(size > 1000 && dungeon_load_memory(raw, size));
	for (long cut = 0; cut < size; cut += size / 97 + 1) CHECK(!dungeon_load_memory(raw, cut));
	raw[4] = 9;
	CHECK(!dungeon_load_memory(raw, size));
	raw[4] = 1;
	raw[7 + 2] = 0xFF; /* room count of the first template */
	CHECK(!dungeon_load_memory(raw, size));

	dungeon_unload();
	printf(fails ? "%d failure(s)\n" : "ok\n", fails);
	return fails != 0;
}
