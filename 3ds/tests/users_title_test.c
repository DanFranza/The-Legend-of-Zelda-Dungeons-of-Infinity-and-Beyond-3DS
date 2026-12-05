#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "raw_file_fixture.h"
#include "front_sprites.h"
#include "title.h"
#include "users.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void touch(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (f) { fputs("x", f); fclose(f); }
}

static bool exists(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f) fclose(f);
	return f != NULL;
}

static void users_tests(void)
{
	static Users s, back;
	static Game g;
	char text[16];
	users_init(&s);

	/* names: 1 to 8 printable characters, nothing else */
	CHECK(!users_register(&s, 0, "") && !users_register(&s, 0, "ABCDEFGHI") && !users_register(&s, 5, "Link") && !users_register(&s, -1, "Link"));
	CHECK(!users_register(&s, 0, "Li\nk") && !s.u[0].used);
	CHECK(users_register(&s, 0, "Link") && s.u[0].used && !strcmp(s.u[0].name, "Link"));
	CHECK(users_register(&s, 2, "A-b.,9 z") && !strcmp(s.u[2].name, "A-b.,9 z") && !s.u[1].used);
	CHECK(users_name_char('A') && users_name_char(' ') && users_name_char('~') && !users_name_char('\t') && !users_name_char(127));

	/* stats gathered by a run are added and cleared; a win sets the best time and only a faster one replaces it */
	s.u[0].bonus = BONUS_ORBS; s.u[0].challenges = CH_TOUGH | CH_DARK;
	g.stats[GS_PLAYED] = 1; g.stats[GS_KILLS] = 12; g.stats[GS_RUPEES] = 300; g.stats[GS_DEATHS] = 2; g.stats[GS_TREASURES] = 5;
	users_add_stats(&s, 0, &g);
	CHECK(s.u[0].stats[GS_PLAYED] == 1 && s.u[0].stats[GS_KILLS] == 12 && s.u[0].stats[GS_RUPEES] == 300 && s.u[0].stats[GS_DEATHS] == 2);
	CHECK(g.stats[GS_KILLS] == 0 && g.win_ticks == 0 && s.u[0].best_ms == 0);
	g.stats[GS_WON] = 1; g.stats[GS_KILLS] = 8; g.win_ticks = 60 * 125;
	users_add_stats(&s, 0, &g);
	CHECK(s.u[0].stats[GS_WON] == 1 && s.u[0].stats[GS_KILLS] == 20 && s.u[0].best_ms == 125000);
	g.win_ticks = 60 * 200;
	users_add_stats(&s, 0, &g);
	CHECK(s.u[0].best_ms == 125000);
	g.win_ticks = 60 * 100 + 30;
	users_add_stats(&s, 0, &g);
	CHECK(s.u[0].best_ms == 100500);
	g.stats[GS_KILLS] = 5;
	users_add_stats(&s, 1, &g); /* nobody in slot 1: nothing is added, the run's counters are still cleared */
	CHECK(g.stats[GS_KILLS] == 0 && s.u[1].stats[GS_KILLS] == 0);
	s.u[0].stats[GS_RUPEES] = 999999990u;
	g.stats[GS_RUPEES] = 500;
	users_add_stats(&s, 0, &g);
	CHECK(s.u[0].stats[GS_RUPEES] == 999999999u);

	/* the best time as the Stats window writes it */
	users_time_str(0, text); CHECK(!strcmp(text, "0.00"));
	users_time_str(3040, text); CHECK(!strcmp(text, "3.04"));
	users_time_str(123450, text); CHECK(!strcmp(text, "2:03.45"));
	users_time_str(3723040, text); CHECK(!strcmp(text, "1:02:03.04"));

	/* rename keeps the counters; delete wipes the slot */
	CHECK(users_rename(&s, 0, "Zelda") && !strcmp(s.u[0].name, "Zelda") && s.u[0].stats[GS_KILLS] == 20 && s.u[0].bonus == BONUS_ORBS);
	CHECK(!users_rename(&s, 1, "Nobody") && !users_rename(&s, 0, ""));
	/* registering over a used slot starts it afresh */
	CHECK(users_register(&s, 2, "New") && s.u[2].stats[GS_KILLS] == 0 && s.u[2].bonus == 0 && s.u[2].challenges == 0);

	/* the file round trip, and every kind of damage is refused */
	const char *path = "/tmp/doi_users_test.bin";
	remove(path);
	CHECK(!users_load(&back, path) && !back.u[0].used);
	CHECK(users_save(&s, path) && users_load(&back, path));
	CHECK(back.u[0].used && !strcmp(back.u[0].name, "Zelda") && back.u[0].stats[GS_KILLS] == 20 && back.u[0].best_ms == 100500);
	CHECK(back.u[0].bonus == BONUS_ORBS && back.u[0].challenges == (CH_TOUGH | CH_DARK) && !back.u[1].used && !strcmp(back.u[2].name, "New"));
	fixture_damage_mirror(path);
	CHECK(users_load(&back,path) && durable_last_recovered() && !strcmp(back.u[0].name,"Zelda"));
	CHECK(users_save(&s,path));
	FILE *f = fopen(path, "r+b");
	fseek(f, 20, SEEK_SET); fputc(0x55, f); fclose(f);
	CHECK(!users_load(&back, path) && !back.u[0].used && !back.u[2].used);
	CHECK(users_save(&s, path));
	f = fopen(path, "ab"); fputc(0, f); fclose(f);
	CHECK(!users_load(&back, path));
	f = fopen(path, "wb"); fputs("short", f); fclose(f);
	CHECK(!users_load(&back, path));
	CHECK(users_save(&s, path) && users_load(&back, path));
	/* the character and the graded challenges are kept, and what is out of range is refused */
	s.u[0].character = 6; s.u[0].opt[GO_ENEMIES] = 3; s.u[0].opt[GO_WALLMASTER] = 1;
	CHECK(users_save(&s, path) && users_load(&back, path) && back.u[0].character == 6 && back.u[0].opt[GO_ENEMIES] == 3 && back.u[0].opt[GO_WALLMASTER] == 1);
	Setup setup;
	users_setup(&back.u[0], &setup);
	CHECK(setup.character == 6 && setup.opt[GO_ENEMIES] == 3 && setup.challenges == (CH_TOUGH | CH_DARK) && setup.bonus == BONUS_ORBS);
	s.u[0].opt[GO_NO_MAP] = 2;
	CHECK(!users_save(&s, path));
	s.u[0].opt[GO_NO_MAP] = 0; s.u[0].character = CHARACTER_COUNT;
	CHECK(!users_save(&s, path));
	s.u[0].character = 6;

	/* a version 1 file, from before the character and the graded challenges, loads with Link and Hero's Path */
	typedef struct { bool used; char name[USER_NAME_MAX + 1]; uint32_t stats[GS_COUNT]; uint32_t best_ms; uint8_t bonus, challenges; } UserV1;
	typedef struct { uint32_t magic, version; UserV1 users[USER_COUNT]; uint32_t sum; } FileV1;
	static FileV1 old;
	memset(&old, 0, sizeof old);
	old.magic = 0x55494F44u; old.version = 1;
	old.users[1].used = true; strcpy(old.users[1].name, "Zelda"); old.users[1].stats[GS_KILLS] = 41; old.users[1].best_ms = 61000;
	old.users[1].bonus = BONUS_SHIELD; old.users[1].challenges = CH_NO_SHOPS;
	{
		const uint8_t *b = (const uint8_t *)&old;
		uint32_t h = 2166136261u;
		for (size_t i = 0; i < offsetof(FileV1, sum); i++) h = (h ^ b[i]) * 16777619u;
		old.sum = h;
	}
	f = fopen(path, "wb"); fwrite(&old, sizeof old, 1, f); fclose(f);
	CHECK(users_load(&back, path) && !back.u[0].used && !strcmp(back.u[1].name, "Zelda") && back.u[1].stats[GS_KILLS] == 41 && back.u[1].best_ms == 61000);
	CHECK(back.u[1].bonus == BONUS_SHIELD && back.u[1].challenges == CH_NO_SHOPS && back.u[1].character == 0 && setup_level(back.u[1].opt) == 0);
	old.users[1].bonus = 99;
	f = fopen(path, "wb"); fwrite(&old, sizeof old, 1, f); fclose(f);
	CHECK(!users_load(&back, path));

	/* a version 2 file, from before the HUD preference, keeps the character and the graded challenges and shows the HUD */
	typedef struct { bool used; char name[USER_NAME_MAX + 1]; uint32_t stats[GS_COUNT]; uint32_t best_ms; uint8_t bonus, challenges, character, opt[GO_COUNT]; } UserV2;
	typedef struct { uint32_t magic, version; UserV2 users[USER_COUNT]; uint32_t sum; } FileV2;
	static FileV2 old2;
	memset(&old2, 0, sizeof old2);
	old2.magic = 0x55494F44u; old2.version = 2;
	old2.users[0].used = true; strcpy(old2.users[0].name, "Mia"); old2.users[0].stats[GS_KILLS] = 7; old2.users[0].character = 4;
	old2.users[0].opt[GO_ENEMIES] = 2; old2.users[0].challenges = CH_TOUGH; old2.users[0].best_ms = 5000;
	{
		const uint8_t *b = (const uint8_t *)&old2;
		uint32_t h = 2166136261u;
		for (size_t i = 0; i < offsetof(FileV2, sum); i++) h = (h ^ b[i]) * 16777619u;
		old2.sum = h;
	}
	f = fopen(path, "wb"); fwrite(&old2, sizeof old2, 1, f); fclose(f);
	CHECK(users_load(&back, path) && !strcmp(back.u[0].name, "Mia") && back.u[0].character == 4 && back.u[0].opt[GO_ENEMIES] == 2);
	CHECK(back.u[0].challenges == CH_TOUGH && back.u[0].best_ms == 5000 && back.u[0].hud_off == 0 && back.u[0].stats[GS_KILLS] == 7);
	/* the HUD preference is saved with the player, and only 0 and 1 are accepted */
	s.u[0].hud_off = 1;
	s.u[0].prisoner_fortunes = (1u << 1) | (1u << 18);
	CHECK(users_save(&s, path) && users_load(&back, path) && back.u[0].hud_off == 1 && back.u[2].hud_off == 0);
	CHECK(back.u[0].prisoner_fortunes == s.u[0].prisoner_fortunes && back.u[2].prisoner_fortunes == 0);
	s.u[0].hud_off = 2;
	CHECK(!users_save(&s, path));
	s.u[0].hud_off = 0;
	CHECK(users_register(&s, 0, "Fresh") && s.u[0].hud_off == 0 && s.u[0].prisoner_fortunes == 0);

	users_delete(&s, 0);
	CHECK(!s.u[0].used && s.u[0].stats[GS_KILLS] == 0 && s.u[0].name[0] == 0 && s.u[2].used);
	users_delete(&s, 9);
	remove(path);

	/* a save.bin from before the user menus becomes the save of a user named Link in slot 0, once */
	const char *legacy = "/tmp/doi_legacy_save.bin", *slot0 = "/tmp/doi_legacy_save0.bin";
	remove(legacy); remove(slot0);
	users_init(&s);
	CHECK(!users_migrate_legacy(&s, legacy, slot0) && !s.u[0].used);
	touch(legacy);
	CHECK(users_migrate_legacy(&s, legacy, slot0) && s.u[0].used && !strcmp(s.u[0].name, "Link") && !exists(legacy) && exists(slot0));
	touch(legacy);
	CHECK(!users_migrate_legacy(&s, legacy, slot0) && exists(legacy)); /* someone is already registered */
	users_init(&s);
	CHECK(!users_migrate_legacy(&s, legacy, slot0) && exists(legacy) && !s.u[0].used); /* never over an existing save */
	remove(legacy); remove(slot0);
}

static void title_tests(void)
{
	Title t;
	title_init(&t);
	CHECK(t.step == 0 && !t.allow_start && title_seq_frame(&t) == -1 && title_reveal(&t) == 0 && title_version_alpha(&t) == 0);
	int rupee = 0, music = 0, kinstone = 0;
	for (int i = 1; i <= 800; i++) {
		unsigned ev = title_step(&t);
		if (ev & TITLE_EV_RUPEE) { rupee = i; CHECK(!music && !kinstone); }
		if (ev & TITLE_EV_MUSIC) music = i;
		if (ev & TITLE_EV_KINSTONE) kinstone = i;
		if (i == 44) CHECK(title_seq_frame(&t) == -1);
		if (i == 45) CHECK(title_seq_frame(&t) == 0);
		if (i < 600) CHECK(!t.allow_start && title_reveal(&t) == 0);
	}
	CHECK(rupee == 45 && music == 195 && kinstone == 673);
	CHECK(t.allow_start && title_reveal(&t) == 1 && title_version_alpha(&t) > 0.6f);
	/* the player is let in about 640 steps after the room starts, about 10.7 seconds */
	title_init(&t);
	int allow = 0;
	for (int i = 1; i <= 800 && !allow; i++) { title_step(&t); if (t.allow_start) allow = i; }
	CHECK(allow >= 630 && allow <= 650);

	/* the sequence runs at 25 frames a second and holds its last frame */
	title_init(&t);
	t.step = 45 + 60;
	CHECK(title_seq_frame(&t) == 25);
	t.step = 100000;
	CHECK(title_seq_frame(&t) == 400);

	/* the layers: logo first, the triforce, the title and the sword; nothing past the array */
	TitleItem items[TITLE_ITEMS];
	CHECK(title_sequence(-1, items) == 0);
	int n = title_sequence(0, items);
	CHECK(n == 1 && items[0].sprite == FA_nintendo && items[0].x == 172 && items[0].y == 104);
	CHECK(title_sequence(70, items) == 3);
	CHECK(title_sequence(100, items) == 3 && items[0].sprite == FA_triforce && items[0].xs < 0 && items[1].xs > 0);
	CHECK(title_sequence(227, items) >= 5);
	n = title_sequence(300, items);
	bool sword = false;
	for (int i = 0; i < n; i++) sword |= items[i].sprite == FA_sword && items[i].y == 120 - 104;
	CHECK(sword && n >= 5);
	for (int frame = 0; frame <= 400; frame++) {
		n = title_sequence(frame, items);
		CHECK(n >= 0 && n <= TITLE_ITEMS);
		for (int i = 0; i < n; i++) CHECK(items[i].sprite >= 0 && items[i].sprite < FA_COUNT && items[i].frame >= 0);
	}
	/* the multiply tint climbs from black to white as the title appears */
	title_sequence(221, items);
	int low = items[0].shade;
	title_sequence(234, items);
	int mid = items[0].shade;
	n = title_sequence(260, items);
	CHECK(low < mid && mid < 255 && n > 0);
	bool full = false;
	n = title_sequence(260, items);
	for (int i = 0; i < n; i++) full |= items[i].shade == 255;
	CHECK(full);

	/* the sparkle on the sword's edge starts at step 635, then moves round four spots */
	int x, y, frame;
	title_init(&t);
	t.step = 634;
	CHECK(!title_sparkle(&t, &x, &y, &frame));
	t.step = 635;
	CHECK(title_sparkle(&t, &x, &y, &frame) && x == 126 && y == 67 && frame == 0);
	t.step = 635 + 30;
	CHECK(title_sparkle(&t, &x, &y, &frame) && x == 265 && y == 104);
	t.step = 635 + 4 * 30 + 12;
	CHECK(title_sparkle(&t, &x, &y, &frame) && x == 126 && frame == 2);
}

int main(void)
{
	users_tests();
	title_tests();
	printf(fails ? "%d failure(s)\n" : "ok\n", fails);
	return fails != 0;
}
