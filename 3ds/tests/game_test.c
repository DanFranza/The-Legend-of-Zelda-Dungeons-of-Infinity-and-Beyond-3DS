#include "audio.h"
#include "arcade.h"
#include "audiopack.h"
#include "game.h"
#include "camera.h"
#include "boss_int.h"
#include "combat.h"
#include "dialogue.h"
#include "map.h"
#include "masks.h"
#include "rooms.h"
#include "roomtpl.h"
#include "village_data.h"
#include "village_arcade.h"
#include "village_npcs.h"
#include "ui.h"
#include "save.h"
#include "sfx.h"
#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "raw_file_fixture.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* A new adventure with the intro over, for the cases that are about something else than Link's walk in. */
static void begin_ready(Game *g, int bonus, uint8_t challenges, uint32_t seed)
{
	game_begin(g, bonus, challenges, seed);
	g->intro = 0; g->fade = 0; g->p.x = 88; g->p.y = 190;
	g->name_show = false;
}

static void finish_chest(Game *g);

static void step(Game *g, uint32_t down, uint32_t pressed) { Input in = { down, pressed }; game_step(g, &in); }
static Enemy *put(Game *g, int i, int type, float x, float y)
{
	enemy_spawn(g, &g->enemies[i], type, x, y, 0);
	return &g->enemies[i];
}
static void quiet(Game *g)
{
	for (int i = 0; i < MAX_ENEMIES; i++) g->enemies[i].alive = false;
	for (int y = 1; y < ROWS - 1; y++)
		for (int x = 1; x < COLS - 1; x++) g->tiles[y][x] = 0;
	/* Invisible WallsCommon used to be in tiles; clearing the test arena
	   must also clear their new precise, floor-specific representation. */
	memset(g->relief.solid,0,sizeof g->relief.solid);g->relief.has_solids=false;
	g->p.hurt = 0;
}

/* Same, standing still: an octorok that waits instead of walking. */
static Enemy *put_still(Game *g, int i, int type, float x, float y)
{
	Enemy *e = put(g, i, type, x, y);
	e->state = ES_STOP; e->vx = e->vy = 0;
	for (int n = 0; n < 5; n++) e->alarm[n] = 0;
	return e;
}
/* Presses the sword button and runs on to the first frame where the blade hurts (frame 2). */
static void swing(Game *g) { step(g, 0, IN_SWORD); step(g, 0, 0); step(g, 0, 0); }

static void sfx_cases(void)
{
	static int16_t buf[SFX_MAX_SAMPLES];
	for (int id = 0; id <= SFX_STAIRS; id++) {
		int n = sfx_synth(id, buf), peak = 0;
		CHECK(n > 0 && n <= SFX_MAX_SAMPLES);
		for (int i = 0; i < n; i++) peak = abs(buf[i]) > peak ? abs(buf[i]) : peak;
		CHECK(peak > 1000 && peak < 32000);
	}
	CHECK(sfx_synth(-1, buf) == 0 && sfx_synth(SFX_RUPEE, buf) == 0 && sfx_synth(SFX_COUNT, buf) == 0);
}

static void audiopack_cases(const char *path)
{
	static AudioPack p;
	CHECK(audiopack_open(&p, path));
	CHECK(p.sfx == SFX_COUNT && p.music == MUS_COUNT);
	for (int i = 0; i < audiopack_count(&p); i++) {
		int16_t *pcm = malloc(p.e[i].samples * 2);
		int peak = 0;
		CHECK(pcm && audiopack_read(&p, i, pcm));
		for (uint32_t k = 0; pcm && k < p.e[i].samples; k++) peak = abs(pcm[k]) > peak ? abs(pcm[k]) : peak;
		CHECK(peak > 500);
		CHECK(p.e[i].rate == (i < p.sfx ? 22050u : 16000u));
		free(pcm);
	}
	CHECK(!audiopack_read(&p, audiopack_count(&p), NULL) && !audiopack_read(&p, -1, NULL));
	audiopack_close(&p);
	CHECK(!audiopack_open(&p, "/tmp/does_not_exist.bin"));
	FILE *f = fopen("/tmp/doi_bad_audio.bin", "wb");
	CHECK(f);
	fwrite("DOIA\x01\x00\x01\x00\x00\x00\x00\x00\x22\x56\x00\x00\xff\xff\x00\x00\x18\x00\x00\x00", 1, 24, f);
	fclose(f);
	CHECK(!audiopack_open(&p, "/tmp/doi_bad_audio.bin"));
}

static void enemy_cases(void)
{
	static Game g;
	/* EnemyDataInit's Levels[]: the rat shows up on dungeons 2-5 and 8 only, the octorok on 7 and 11, the zol on 5 and 9 */
	CHECK(game_enemy_weight(2, EN_RAT) == 2 && game_enemy_weight(3, EN_RAT) == 1 && game_enemy_weight(5, EN_RAT) == 2 && game_enemy_weight(8, EN_RAT) == 1);
	CHECK(game_enemy_weight(1, EN_RAT) == 0 && game_enemy_weight(6, EN_RAT) == 0 && game_enemy_weight(9, EN_RAT) == 0);
	CHECK(game_enemy_weight(7, EN_OCTOROK) == 2 && game_enemy_weight(11, EN_OCTOROK) == 2 && game_enemy_weight(1, EN_OCTOROK) == 0);
	CHECK(game_enemy_weight(5, EN_ZOL) == 2 && game_enemy_weight(9, EN_ZOL) == 1 && game_enemy_weight(4, EN_ZOL) == 0);
	CHECK(game_enemy_weight(4, EN_KEESE) == 2 && game_enemy_weight(2, EN_ROPE) == 1 && game_enemy_weight(6, EN_ROPE) == 0);
	CHECK(game_enemy_weight(0, EN_RAT) == 0 && game_enemy_weight(13, EN_RAT) == 0 && game_enemy_weight(2, EN_COUNT) == 0);
	CHECK(game_enemy_pack(2, EN_RAT) == 2.0f && game_enemy_pack(5, EN_RAT) == 1.0f && game_enemy_pack(2, EN_ROPE) == 3.0f);

	/* The simple soldier replaces the fallback on level 1 and uses the original level weights and health. */
	CHECK(game_enemy_weight(1, EN_SOLDIER) == 3 && game_enemy_weight(2, EN_SOLDIER) == 3 && game_enemy_weight(3, EN_SOLDIER) == 2 && game_enemy_weight(4, EN_SOLDIER) == 0);
	game_init(&g); quiet(&g); g.level = 1; g.p.x = 180; g.p.y = 112; g.p.hurt = 1000;
	Enemy *soldier = put(&g, 0, EN_SOLDIER, 80, 112);
	CHECK(soldier->energy == combat_energy(1) && soldier->attack == 0.5f);
	soldier->dir = soldier->look = DIR_RIGHT; soldier->vx = 0.5f; soldier->vy = 0; soldier->alarm[1] = 150;
	enemy_update(&g, soldier);
	CHECK(soldier->state == ES_ALERT && soldier->vx == 0 && soldier->alarm[2] == 30);
	for (int i = 0; i < 29; i++) enemy_update(&g, soldier);
	CHECK(soldier->state == ES_ALERT);
	enemy_update(&g, soldier);
	CHECK(soldier->state == ES_RUN && soldier->vx == 1.0f);
	g.level = 3;
	CHECK(put(&g, 1, EN_SOLDIER, 80, 80)->energy == combat_energy(2));
	g.challenges = CH_TOUGH;
	CHECK(put(&g, 2, EN_SOLDIER, 100, 80)->energy == combat_energy(3));

	/* Crabs use their original level pool, energy, movement speeds and wall bounce. */
	CHECK(game_enemy_weight(5, EN_CRAB) == 2 && game_enemy_weight(7, EN_CRAB) == 1 && game_enemy_weight(1, EN_CRAB) == 0);
	game_init(&g); quiet(&g); g.level = 5; g.p.x = 200; g.p.y = 180;
	Enemy *crab = put(&g, 0, EN_CRAB, 100, 100);
	CHECK(crab->energy == combat_energy(4) && crab->attack == 1.25f);
	CHECK((fabsf(crab->vx) == 1.5f && crab->vy == 0) || (fabsf(crab->vy) == 0.5f && crab->vx == 0));
	crab->vx = 1.5f; crab->vy = 0; crab->wall_x = true; crab->alarm[0] = 100;
	enemy_update(&g, crab);
	CHECK(crab->vx == -1.5f);

	/* Hoarder: the original level pool and one-point pack cost, then a close target and faster recovery after a hit. */
	CHECK(game_enemy_weight(7, EN_HOARDER) == 1 && game_enemy_weight(8, EN_HOARDER) == 2 && game_enemy_weight(11, EN_HOARDER) == 3);
	CHECK(game_enemy_weight(5, EN_HOARDER) == 0 && game_enemy_pack(7, EN_HOARDER) == 1.0f);
	game_init(&g); quiet(&g); g.level = 7; g.p.x = 130; g.p.y = 100;
	Enemy *hoarder = put(&g, 0, EN_HOARDER, 80, 100);
	CHECK(hoarder->energy == combat_energy(0) && hoarder->attack == 1.25f && hoarder->speed == 0.8f);
	hoarder->alarm[0] = 1; hoarder->angle = 0;
	enemy_update(&g, hoarder);
	CHECK(fabsf(hoarder->target_angle) < 10 && hypotf(hoarder->vx, hoarder->vy) > 0.79f);
	hoarder->state = ES_KNOCK; hoarder->energy = 1; hoarder->ktime = 1;
	enemy_update(&g, hoarder);
	CHECK(hoarder->state == ES_WALK && fabsf(hoarder->speed - 1.05f) < 0.001f);
	g.p.x = 220; g.p.y = 190; hoarder->alarm[0] = 1;
	enemy_update(&g, hoarder);
	CHECK(fabsf(hoarder->speed - 0.8f) < 0.001f);

	/* Popo: dungeon 5 pool, a moving pulse for 10 ticks followed by a 10-tick pause. */
	CHECK(game_enemy_weight(5, EN_POPO) == 3 && game_enemy_weight(7, EN_POPO) == 0 && game_enemy_pack(5, EN_POPO) == 3.0f);
	game_init(&g); quiet(&g); g.level = 5; g.p.x = 200; g.p.y = 180;
	Enemy *popo = put(&g, 0, EN_POPO, 100, 100);
	CHECK(popo->energy == combat_energy(3) && popo->attack == 1.25f);
	popo->state = ES_WALK; popo->vx = 0.4f; popo->vy = 0; popo->alarm[0] = 100; popo->alarm[1] = 100; popo->alarm[2] = 1;
	enemy_update(&g, popo);
	CHECK(popo->vx == 0 && popo->vy == 0 && popo->alarm[2] == 10);
	for (int i = 0; i < 10; i++) enemy_update(&g, popo);
	CHECK(fabsf(popo->vx - 0.4f) < 0.001f && popo->vy == 0);
	popo->wall_x = true; popo->alarm[2] = 10;
	enemy_update(&g, popo);
	CHECK(fabsf(popo->vx + 0.4f) < 0.001f);
	CHECK(enemy_weapon_hit(&g, popo, WC_SWORD, 80, 100));
	enemy_update(&g, popo);
	CHECK(popo->state == ES_KNOCK && popo->energy < combat_energy(3));
	popo->state = ES_STOP; popo->vx = popo->vy = 0; popo->alarm[0] = 100; popo->alarm[1] = 1; popo->alarm[2] = 0;
	enemy_update(&g, popo);
	CHECK(popo->state == ES_WALK && fabsf(hypotf(popo->vx, popo->vy) - 0.4f) < 0.001f);

	/* Level pools and pack costs for the five additional types. */
	CHECK(game_enemy_weight(4, EN_GIBDO) == 2 && game_enemy_weight(7, EN_GIBDO) == 3 && game_enemy_pack(4, EN_GIBDO) == 4);
	CHECK(game_enemy_weight(5, EN_BUZZ) == 1 && game_enemy_weight(7, EN_BUZZ) == 2 && game_enemy_pack(5, EN_BUZZ) == 1);
	CHECK(game_enemy_weight(7, EN_ROPA) == 2 && game_enemy_weight(11, EN_ROPA) == 3 && game_enemy_weight(12, EN_ROPA) == 1);
	CHECK(game_enemy_weight(11, EN_TEKTITE) == 2 && game_enemy_weight(12, EN_TEKTITE) == 2 && game_enemy_pack(11, EN_TEKTITE) == 5);
	CHECK(game_enemy_weight(9, EN_HARDHAT) == 3 && game_enemy_weight(8, EN_HARDHAT) == 0);

	game_init(&g); quiet(&g); g.level = 4; g.p.x = 180; g.p.y = 100; g.p.hurt = 1000;
	Enemy *gibdo = put(&g, 0, EN_GIBDO, 80, 100);
	CHECK(gibdo->energy == combat_energy(4) && gibdo->attack == 1.25f && fabsf(gibdo->vx) == 0.75f);
	gibdo->alarm[0] = 1; enemy_update(&g, gibdo);
	CHECK(gibdo->vx == 0 && gibdo->vy == 0 && gibdo->alarm[1] > 0);
	for (int i = 0; i < 30; i++) enemy_update(&g, gibdo);
	CHECK(fabsf(gibdo->vx) + fabsf(gibdo->vy) == 0.75f);
	g.level = 7;
	CHECK(put(&g, 1, EN_GIBDO, 80, 80)->energy == combat_energy(6) && g.enemies[1].attack == 2.25f);

	game_init(&g); quiet(&g); g.level = 5; g.p.x = 200; g.p.y = 180; g.p.hurt = 1000;
	Enemy *buzz = put(&g, 0, EN_BUZZ, 100, 100);
	CHECK(buzz->energy == combat_energy(0) && buzz->attack == 0.75f);
	buzz->state = ES_STOP; buzz->z = buzz->vz = 0; buzz->alarm[0] = 1; enemy_update(&g, buzz);
	CHECK(buzz->state == ES_WALK && buzz->z > 0 && (buzz->speed == 1.5f || buzz->speed == 2.25f));
	bool buzz_landed = false;
	for (int i = 0; i < 200 && !buzz_landed; i++) { enemy_update(&g, buzz); buzz_landed = buzz->state == ES_STOP; }
	CHECK(buzz_landed && buzz->z == 0);

	game_init(&g); quiet(&g); g.level = 7; g.p.x = 170; g.p.y = 100; g.p.hurt = 1000;
	Enemy *ropa = put(&g, 0, EN_ROPA, 80, 100);
	CHECK(ropa->energy == combat_energy(4) && ropa->attack == 1.75f && ropa->alarm[0] == 60);
	ropa->alarm[0] = 1; enemy_update(&g, ropa);
	CHECK(ropa->state == ES_JUMP && ropa->z > 0 && ropa->vx > 0);
	bool ropa_landed = false;
	for (int i = 0; i < 100 && !ropa_landed; i++) { enemy_update(&g, ropa); ropa_landed = ropa->state == ES_STOP; }
	CHECK(ropa_landed && ropa->alarm[0] == 60);
	g.level = 11;
	CHECK(put(&g, 1, EN_ROPA, 80, 80)->energy == combat_energy(6) && g.enemies[1].attack == 2.5f && g.enemies[1].alarm[0] == 40);

	game_init(&g); quiet(&g); g.level = 11; g.p.x = 200; g.p.y = 180; g.p.hurt = 1000;
	Enemy *tektite = put(&g, 0, EN_TEKTITE, 100, 100);
	CHECK(tektite->energy == combat_energy(8) && tektite->attack == 3.0f);
	tektite->state = ES_STOP; tektite->z = tektite->vz = 0; tektite->alarm[0] = 1; enemy_update(&g, tektite);
	CHECK(tektite->state == ES_JUMP && tektite->z > 0 && fabsf(tektite->vx) == 1.2f && fabsf(tektite->vy) == 1.2f);
	bool tektite_landed = false;
	for (int i = 0; i < 100 && !tektite_landed; i++) { enemy_update(&g, tektite); tektite_landed = tektite->state == ES_STOP; }
	CHECK(tektite_landed && tektite->z == 0);

	game_init(&g); quiet(&g); g.level = 9; g.p.x = 80; g.p.y = 100; g.p.hp = 48;
	Enemy *beetle = put(&g, 0, EN_HARDHAT, 110, 100);
	CHECK(beetle->energy == combat_energy(5) && beetle->attack == 2.25f);
	enemy_update(&g, beetle);
	CHECK(beetle->vx < 0 && fabsf(hypotf(beetle->vx, beetle->vy) - 0.5f) < 0.001f);
	const int hp_before = g.p.hp;
	CHECK(enemy_weapon_hit(&g, beetle, WC_SWORD, 80, 100)); enemy_update(&g, beetle);
	CHECK(g.p.bounce == 8 && g.p.hp == hp_before && beetle->state == ES_KNOCK);
	g.p.bounce = 0; g.p.sword = 5; beetle = put(&g, 1, EN_HARDHAT, 110, 100);
	CHECK(enemy_weapon_hit(&g, beetle, WC_SWORD, 80, 100)); enemy_update(&g, beetle);
	CHECK(g.p.bounce == 0);

	/* Snap Dragon, Poe, small Moldorm, Buzz Blob and Bari: pools, variants and behavior. */
	CHECK(game_enemy_weight(7, EN_SNAP) == 1 && game_enemy_weight(12, EN_SNAP) == 2 && game_enemy_pack(7, EN_SNAP) == 4);
	CHECK(game_enemy_weight(4, EN_POE) == 2 && game_enemy_weight(8, EN_POE) == 2 && game_enemy_weight(12, EN_POE) == 2);
	CHECK(game_enemy_weight(11, EN_MINIMOLDORM) == 4 && game_enemy_weight(5, EN_BLOB) == 1 && game_enemy_weight(12, EN_BARI) == 2);

	game_init(&g); quiet(&g); g.level = 7; g.p.x = 200; g.p.y = 180; g.p.hurt = 1000;
	Enemy *snap = put(&g, 0, EN_SNAP, 100, 100);
	CHECK(snap->energy == combat_energy(5) && snap->attack == 2 && !snap->variant && snap->count >= 2);
	snap->count = 1; bool snap_stopped = false;
	for (int i = 0; i < 40 && !snap_stopped; i++) { enemy_update(&g, snap); snap_stopped = snap->state == ES_STOP; }
	CHECK(snap_stopped && snap->alarm[0] == 60 && snap->z == 0);
	g.level = 12; snap = put(&g, 1, EN_SNAP, 100, 80);
	CHECK(snap->variant && snap->energy == combat_energy(7) && snap->attack == 2.75f && snap->speed == 1.0f);

	game_init(&g); quiet(&g); g.level = 4; g.p.x = 200; g.p.y = 180; g.p.hurt = 1000;
	Enemy *poe = put(&g, 0, EN_POE, 100, 100);
	CHECK(poe->energy == combat_energy(0) && poe->attack == 1 && !poe->variant && poe->z == 12);
	for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) g.tiles[y][x] = 4;
	poe->angle = 0; poe->angdir = 1; enemy_update(&g, poe);
	CHECK(poe->x > 101 && poe->z == 12);
	g.level = 12; poe = put(&g, 1, EN_POE, 120, 100);
	CHECK(poe->variant && poe->energy == combat_energy(6) && poe->attack == 2);

	game_init(&g); quiet(&g); g.level = 11; g.p.x = 200; g.p.y = 180; g.p.hurt = 1000;
	Enemy *worm = put(&g, 0, EN_MINIMOLDORM, 100, 100);
	CHECK(worm->energy == combat_energy(4) && worm->attack == 2);
	worm->body_x = 50; worm->body_y = 100; worm->tail_x = 40; worm->tail_y = 100; worm->alarm[0] = 100;
	enemy_update(&g, worm);
	CHECK(dist(worm->body_x, worm->body_y, worm->x, worm->y) <= 10.6f && dist(worm->tail_x, worm->tail_y, worm->body_x, worm->body_y) <= 7.01f);

	game_init(&g); quiet(&g); g.level = 5; g.p.x = 70; g.p.y = 100; g.p.sword = 0;
	Enemy *blob = put(&g, 0, EN_BLOB, 100, 100); const float blob_energy = blob->energy;
	CHECK(enemy_weapon_hit(&g, blob, WC_SWORD, 70, 100)); enemy_update(&g, blob);
	CHECK(blob->state == ES_SHOCK && blob->energy == blob_energy && g.p.shock == 30 && blob->stun == 90);
	g.p.shock = 0;
	for (int i = 0; i < 90; i++) enemy_update(&g, blob);
	CHECK(blob->state == ES_WALK && blob->hit_allowed);
	g.p.sword = 3; blob = put(&g, 1, EN_BLOB, 100, 100);
	CHECK(enemy_weapon_hit(&g, blob, WC_SWORD, 70, 100)); enemy_update(&g, blob);
	CHECK(blob->state == ES_KNOCK && blob->energy < blob_energy && g.p.shock == 0);

	game_init(&g); quiet(&g); g.level = 12; g.p.x = 70; g.p.y = 100; g.p.sword = 0;
	Enemy *bari = put(&g, 0, EN_BARI, 100, 100);
	CHECK(bari->variant && bari->energy == combat_energy(5) && bari->attack == 2.25f && bari->z == 8);
	bari->electric = true; const float bari_energy = bari->energy;
	CHECK(enemy_weapon_hit(&g, bari, WC_SWORD, 70, 100)); enemy_update(&g, bari);
	CHECK(bari->state == ES_SHOCK && bari->energy == bari_energy && g.p.shock == 30);
	g.p.shock = 0;
	for (int i = 0; i < 90; i++) enemy_update(&g, bari);
	CHECK(bari->state == ES_WALK && !bari->electric);
	bari = put(&g, 1, EN_BARI, 100, 100); bari->electric = false;
	CHECK(enemy_weapon_hit(&g, bari, WC_SWORD, 70, 100)); enemy_update(&g, bari);
	CHECK(bari->state == ES_KNOCK && bari->energy < bari_energy && g.p.shock == 0);
	g.p.sword = 3; bari = put(&g, 2, EN_BARI, 100, 100); bari->electric = true;
	CHECK(enemy_weapon_hit(&g, bari, WC_SWORD, 70, 100)); enemy_update(&g, bari);
	CHECK(bari->state == ES_KNOCK && bari->energy < bari_energy && g.p.shock == 0);

	/* The normal game step holds Link for 30 ticks, then applies the shock damage once. */
	game_init(&g); quiet(&g); g.level = 5; g.p.x = 70; g.p.y = 100; g.p.sword = 0; g.p.hp = g.p.maxhp = 6 * HP_HEART;
	blob = put(&g, 0, EN_BLOB, 100, 100);
	CHECK(enemy_weapon_hit(&g, blob, WC_SWORD, 70, 100)); enemy_update(&g, blob);
	const int shock_hp = g.p.hp;
	for (int i = 0; i < 29; i++) step(&g, 0, 0);
	CHECK(g.p.shock == 1 && g.p.hp == shock_hp);
	step(&g, 0, 0);
	CHECK(g.p.shock == 0 && g.p.hp < shock_hp);

	/* Slarok (level 8+) uses energy index 5, including Tough and sword damage. */
	game_init(&g); quiet(&g);
	g.level = 7;
	Enemy *oct = put(&g, 0, EN_OCTOROK, 80, 80);
	CHECK(!oct->slarok && oct->energy == combat_energy(4));
	g.level = 8;
	Enemy *slarok = put(&g, 1, EN_OCTOROK, 140, 100);
	CHECK(slarok->slarok && slarok->energy == combat_energy(5));
	g.p.sword = 2; g.p.glove = 0;
	const float before = slarok->energy;
	CHECK(enemy_weapon_hit(&g, slarok, WC_SWORD, 120, 100));
	enemy_update(&g, slarok);
	CHECK(fabsf(slarok->energy - (before - combat_sword_damage(game_attack(&g.p), 5))) < 0.001f);
	g.challenges = CH_TOUGH;
	CHECK(put(&g, 2, EN_OCTOROK, 160, 100)->energy == combat_energy(6));

	/* A sleeping Zol wakes exactly at the original 24-pixel boundary. */
	game_init(&g); quiet(&g);
	g.p.x = 124; g.p.y = 100;
	Enemy *zol = put(&g, 3, EN_ZOL, 100, 100);
	enemy_update(&g, zol);
	CHECK(zol->state == ES_WAKE);

	/* a keese rests until Link comes within 44 pixels, then flies over obstacles and stays inside the room */
	game_init(&g);
	quiet(&g);
	for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) g.tiles[y][x] = 4;
	g.p.x = 30; g.p.y = 30;
	put(&g, 0, EN_KEESE, 128, 112);
	for (int i = 0; i < 120; i++) { g.p.hurt = 100; step(&g, 0, 0); }
	CHECK(g.enemies[0].state == ES_STOP && g.enemies[0].x == 128 && g.enemies[0].y == 112);
	g.p.x = 150; g.p.y = 112;
	float far = 0, flew = 0;
	for (int i = 0; i < 600; i++) {
		g.p.hurt = 100; g.p.x = 150; g.p.y = 112;
		step(&g, 0, 0);
		const Enemy *e = &g.enemies[0];
		CHECK(e->x >= 0 && e->x <= ROOM_W && e->y >= 0 && e->y <= ROOM_H);
		far = fmaxf(far, dist(e->x, e->y, 128, 112));
		flew = fmaxf(flew, e->z);
	}
	CHECK(far > 20 && flew > 10);

	/* a rope walks or runs, turns at walls and never leaves the room */
	game_init(&g);
	quiet(&g);
	g.p.x = 150; g.p.y = 112; g.p.hurt = 10000;
	put(&g, 0, EN_ROPE, 60, 112);
	bool moved = false;
	float travelled = 0;
	for (int i = 0; i < 400; i++) {
		const float px = g.enemies[0].x, py = g.enemies[0].y;
		g.p.hurt = 10000; g.p.x = 150; g.p.y = 112;
		step(&g, 0, 0);
		const Enemy *e = &g.enemies[0];
		moved |= e->state == ES_RUN || e->state == ES_WALK;
		travelled += dist(px, py, e->x, e->y);
		CHECK(e->x >= 16 && e->x <= ROOM_W - 16 && e->y >= 16 && e->y <= ROOM_H - 16);
	}
	CHECK(moved && travelled > 200);

	/* a rat walks at 1.5 pixels a tick, stands for a while between walks and turns away from walls */
	game_init(&g);
	quiet(&g);
	g.p.x = 150; g.p.y = 112; g.p.hurt = 10000;
	put(&g, 0, EN_RAT, 60, 112);
	bool stood = false, walked = false, fastest_ok = true;
	float rat_trip = 0;
	for (int i = 0; i < 1200; i++) {
		const float px = g.enemies[0].x, py = g.enemies[0].y;
		g.p.hurt = 10000; g.p.x = 150; g.p.y = 112;
		step(&g, 0, 0);
		const Enemy *e = &g.enemies[0];
		const float d = dist(px, py, e->x, e->y);
		stood |= e->state == ES_STOP;
		walked |= e->state == ES_WALK;
		if (e->state == ES_STOP) fastest_ok &= d < 0.01f;
		if (e->state == ES_WALK) fastest_ok &= d <= 1.51f;
		rat_trip += d;
		CHECK(e->x >= 16 && e->x <= ROOM_W - 16 && e->y >= 16 && e->y <= ROOM_H - 16);
	}
	CHECK(stood && walked && fastest_ok && rat_trip > 200);
	CHECK(MASK_ENEMY[EN_RAT].r > MASK_ENEMY[EN_RAT].l && MASK_ENEMY[EN_RAT].b > MASK_ENEMY[EN_RAT].t);

	/* a zol sleeps until Link is within 24 pixels, then wakes and hops */
	game_init(&g);
	quiet(&g);
	g.p.x = 200; g.p.y = 160; g.p.hurt = 10000;
	put(&g, 0, EN_ZOL, 60, 60);
	for (int i = 0; i < 100; i++) { g.p.hurt = 10000; step(&g, 0, 0); }
	CHECK(g.enemies[0].state == ES_SLEEP);
	g.p.x = 60; g.p.y = 80;
	bool woke = false, hopped = false;
	for (int i = 0; i < 300; i++) {
		g.p.hurt = 10000; g.p.x = 60; g.p.y = 80;
		step(&g, 0, 0);
		woke |= g.enemies[0].state != ES_SLEEP;
		hopped |= g.enemies[0].z > 0;
	}
	CHECK(woke && hopped);

	/* A lifts the pot in front of the player; the sword only sparks off it (sword level 1) */
	game_init(&g);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = 100; g.p.y = 100; g.p.dir = 3;
	g.events = 0;
	g.tiles[6][7] = 5; /* tile centre (120, 104): 14 px in front */
	CHECK(game_wall(&g, 120, 104));
	for (int i = 0; i < 4; i++) step(&g, 0, i == 0 ? IN_SWORD : 0);
	CHECK(g.tiles[6][7] == 5 && !g.p.carry);
	g.p.swing = 0;
	step(&g, 0, IN_ACTION);
	CHECK(g.tiles[6][7] == 0 && g.p.state == PS_LIFT && !g.p.carry);
	for (int i = 0; i < LIFT_TICKS; i++) step(&g, 0, 0);
	CHECK(g.p.carry && g.p.state == PS_FREE);
	for (int ty = 5; ty <= 6; ty++) for (int tx = 3; tx <= 6; tx++) g.tiles[ty][tx] = 0;
	float cx = g.p.x;
	step(&g, IN_LEFT, 0);
	CHECK(fabsf((cx - g.p.x) - 1.25f) < 0.01f); /* carrying slows to 1.25 */
	g.p.dir = 3; g.events = 0;
	step(&g, 0, IN_ACTION);
	CHECK(!g.p.carry && g.p.state == PS_THROW && g.thrown.alive);
	for (int i = 0; i < 40 && g.thrown.alive; i++) step(&g, 0, 0);
	CHECK(!g.thrown.alive && (g.events & EV_BREAK));
	CHECK(g.thrown.x > g.p.x + 40 && g.thrown.x < g.p.x + 130); /* about 24 ticks at 4 px */
	g.tiles[6][7] = 7;
	g.p.x = 120; g.p.y = 120; g.p.dir = DIR_UP;
	g.p.lower_floor = game_floor_at(&g, 120, 104);
	step(&g, 0, IN_ACTION); finish_chest(&g);
	CHECK(g.tiles[6][7] == TILE_CHEST_OPEN && g.got != GOT_NONE && (g.events & EV_CHEST));
	g.tiles[6][7] = 5;
	g.p.x = 100; g.p.y = 100; g.p.dir = 3; g.p.state = PS_FREE; g.p.carry = false; g.p.swing = 0;
	step(&g, 0, IN_SWORD);
	CHECK(g.tiles[6][7] == 5); /* the sword leaves pots alone */
}

static void template_cases(const char *bin)
{
	static Game g;
	CHECK(roomtpl_load(bin) && roomtpl_count(0) > 0);
	RoomShapes sh;
	CHECK(roomtpl_pick(0, 1, 1, 7, 0, 0, &sh));
	for (int i = 0; i < sh.nblocks; i++) {
		const RtRect *q = &sh.blocks[i];
		CHECK(q->w > 0 && q->h > 0);
		if (q->kind < RT_WALL_UP_FIRST) CHECK(q->x >= 0 && q->x + q->w <= ROOM_W && q->y + q->h <= ROOM_H);
		else CHECK(q->x % 8 == 0 && q->y % 8 == 0 && q->y < ROOM_H && q->y + q->h > 0);
	}
	CHECK(!roomtpl_pick(0, 3, 3, 7, 0, 0, &sh) && !roomtpl_pick(0, 1, 1, 7, 1, 0, &sh));
	RtDeck deck = {0};
	RtChoice a, b;
	CHECK(roomtpl_plan(0, 1, 1, 7, -1, 0, &deck, &a));
	CHECK(roomtpl_plan(0, 1, 1, 7, -1, 0, &deck, &b) && a.index != b.index);
	int fairy_model_water = 0, special_rooms[ROOM_KIND_COUNT] = {0};
	int with_obstacles = 0, carpets = 0, moving = 0, waterfalls = 0, village_houses = 0, village_furniture = 0, props[3] = { 0, 0, 0 }, terrain[3] = { 0, 0, 0 }, types[EN_COUNT] = { 0 };
	for (int l = 1; l <= 12; l++)
		for (uint32_t seed = 1; seed <= 40; seed++) {
			CHECK(game_start_level(&g, l, seed));
			RtChoice plan[DUN_MAX_ROOMS];
			memcpy(plan, g.room_models, sizeof plan);
			int rolling = 0, guru = 0;
			for (int cy = 0; cy < DUN_GRID; cy++)
				for (int cx = 0; cx < DUN_GRID; cx++) {
					if (g.dun.map[cy][cx] < 0) continue;
					g.cx = cx; g.cy = cy;
					CHECK(game_restore(&g, l, seed, cx, cy, g.seen));
					const int room = g.dun.map[cy][cx];
					const RtChoice expected = plan[room], actual = g.room_models[room];
					CHECK(expected.valid == actual.valid && expected.index == actual.index && expected.cls == actual.cls &&
					    expected.transform == actual.transform && expected.section == actual.section);
					int kind = game_room_kind(&g);
					if (kind != ROOM_NORMAL) special_rooms[kind]++;
					if (kind == ROOM_SHOP) { ShopItem items[SHOP_ITEMS]; CHECK(game_shop(&g, items)); }
					for (int y = 0; y < ROWS; y++)
						for (int x = 0; x < COLS; x++) {
							if (kind == ROOM_SECRET_FAIRY && g.tiles[y][x] == TILE_WATER) fairy_model_water++;
							with_obstacles += g.tiles[y][x] == 4 || (g.tiles[y][x] >= TILE_WATER && g.tiles[y][x] <= TILE_HOLE);
							if (g.tiles[y][x] >= TILE_WATER && g.tiles[y][x] <= TILE_HOLE) terrain[g.tiles[y][x] - TILE_WATER]++;
							if (g.tiles[y][x] >= TILE_FURNITURE_FIRST && g.tiles[y][x] <= TILE_FURNITURE_LAST) { village_furniture++; CHECK(l == 6 && game_wall(&g, x * TILE + 8, y * TILE + 8)); }
							if (g.tiles[y][x] == TILE_VILLAGE_HOUSE) { village_houses++; CHECK(l == 6 && game_wall(&g, x * TILE + 8, y * TILE + 8)); }
							if (g.tiles[y][x] == TILE_CARPET) carpets++;
							if (g.tiles[y][x] >= TILE_MOVE_LEFT && g.tiles[y][x] <= TILE_MOVE_DOWN) moving++;
							if (g.tiles[y][x] == TILE_WATERFALL) waterfalls++;
							if (g.tiles[y][x] >= 5 && g.tiles[y][x] <= 7) props[g.tiles[y][x] - 5]++;
						}
					for (int i = 0; i < MAX_ENEMIES; i++)
						if (g.enemies[i].alive) {
							const int t = g.enemies[i].type;
							if (t == EN_CHICKEN) { CHECK(l == 6); continue; }
							types[t]++;
							rolling += t == EN_ROLLING_SPIKE;
							guru += t == EN_GURU_BAR;
							if (t == EN_ROLLING_SPIKE) CHECK(g.enemies[i].track_max - g.enemies[i].track_min >= 16);
							/* The original Guru flames orbit through scenery on the upper layer. */
							if (t != EN_KEESE && t != EN_GURU) CHECK(!game_wall_floor(&g, g.enemies[i].x, g.enemies[i].y, g.enemies[i].lower));
							/* a room only holds what the level's pool lists, bar the plain mix on levels the port has no enemy for */
							int any = 0;
							for (int k = 0; k < EN_COUNT; k++) any += game_enemy_weight(l, k);
							CHECK(any == 0 || game_enemy_weight(l, t) > 0 || game_hazard_weight(l, t) > 0);
						}
				}
			CHECK(rolling <= 2 + l / 4 && guru <= 2 + l / 4);
		}
	for (int k = ROOM_SHOP; k <= ROOM_SECRET_ZORA; k++) CHECK(special_rooms[k] > 0);
	CHECK(special_rooms[ROOM_SECRET_RUPEE] > 0 && special_rooms[ROOM_SECRET_KINSTONE] > 0);
	CHECK(fairy_model_water > 0);
	CHECK(with_obstacles > 0 && props[0] > 0 && props[1] > 0 && props[2] > 0);
	for (int k = 0; k < 3; k++) CHECK(terrain[k] > 0);
	CHECK(carpets > 0 && moving > 0 && waterfalls > 0 && village_houses > 0 && village_furniture > 0);
	for (int t = 0; t < EN_COUNT; t++) if (t != EN_KYAMERON_MOVING) CHECK(types[t] > 0);
	{ /* every spawn leaves the player free to move */
		CHECK(game_start_level(&g, 3, 5));
		CHECK(!game_wall(&g, g.p.x, g.p.y));
	}
	roomtpl_unload();
}

static void dungeon_cases(const char *bin)
{
	static Game g, h;
	CHECK(dungeon_load(bin));
	game_init(&g);
	CHECK(game_start_level(&g, 1, 42) && g.level == 1 && game_cell_seen(&g, g.cx, g.cy));
	int moved = 0, start_x = g.cx, start_y = g.cy;
	for (int s = 0; s < 4; s++) {
		DunSide sides[4];
		dungeon_openings(&g.dun, g.cx, g.cy, sides);
		int nx, ny, pos = sides[s].kind == DUN_DOORS ? sides[s].pos[0] : 112;
		if (sides[s].kind == DUN_WALL || dungeon_cross(&g.dun, g.cx, g.cy, s, pos, &nx, &ny) != DUN_MOVE) continue;
		if (g.edges[s].kind == DUN_DOORS && tile_solid(g.edges[s].tile[0])) continue;
		g.p.x = s == SIDE_LEFT ? 2 : s == SIDE_RIGHT ? ROOM_W - 2 : pos;
		g.p.y = s == SIDE_TOP ? 2 : s == SIDE_BOTTOM ? ROOM_H - 2 : pos + 2;
		g.p.lower_floor = sides[s].kind == DUN_DOORS && sides[s].lower[0];
		for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
		step(&g, 0, 0);
		CHECK(g.cx == nx && g.cy == ny && game_cell_seen(&g, nx, ny));
		moved++;
		break;
	}
	CHECK(moved == 1);
	/* an enclosed wall side pushes the player back instead of moving */
	CHECK(game_cell_seen(&g, start_x, start_y));
	g.p.x = 100; g.p.y = 60; g.p.hp = 3; g.p.rupees = 9;
	CHECK(save_write(&g, "/tmp/doi_save_dun.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_dun.bin"));
	CHECK(h.level == 1 && h.cx == g.cx && h.cy == g.cy && h.p.x == 100 && h.p.hp == 3 &&
	      h.seen[0] == g.seen[0] && h.seen[1] == g.seen[1]);
	FILE *f = fopen("/tmp/doi_save_dun.bin", "r+b");
	fseek(f, 36, SEEK_SET); fputc(77, f); fclose(f);
	CHECK(!save_read(&h, "/tmp/doi_save_dun.bin"));
	/* Dying inside a dungeon freezes this level until a menu decision. */
	game_start_level(&g, 3, 77);
	g.p.hp = 1; g.p.rupees = 55;
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	put(&g, 0, EN_OCTOROK, g.p.x, g.p.y);
	g.p.hurt = 0;
	step(&g, 0, 0);
	CHECK(g.level == 3 && g.death_tick && g.p.hp == 0 && g.p.rupees == 55);
	/* levels advance through every generated dungeon without producing invalid state */
	for (int l = 1; l <= DUN_LEVELS; l++) {
		CHECK(game_start_level(&g, l, 1000 + l) && g.dun.map[g.cy][g.cx] >= 0);
		step(&g, 0, 0);
	}
	dungeon_unload();
}

static void combat_cases(void)
{
	static Game g;
	CHECK(game_next_level(5) == 6 && game_next_level(13) == 1 && game_next_level(1) == 2);
	game_init(&g);
	quiet(&g);
	g.p.x = 100; g.p.y = 100; g.p.dir = 3;
	Enemy *e = put_still(&g, 0, EN_OCTOROK, 114, 100);
	e->energy = 99; /* tough enough to survive */
	g.p.hurt = 1000;
	swing(&g);
	CHECK(e->energy < 99 && e->state == ES_KNOCK && e->stun_after == false);
	float x0 = e->x;
	for (int i = 0; i < 5; i++) step(&g, 0, 0);
	CHECK(e->x > x0); /* knocked away from Link */

	/* pickups: a heart heals one heart up to the maximum, a rupee adds one, expired ones vanish */
	g.p.hp = 5; g.p.rupees = 9999; g.p.swing = 0; g.p.hurt = 1000;
	g.enemies[0].alive = false;
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, 0 };
	g.pickups[1] = (Pickup){ g.p.x, g.p.y, PICK_RUPEE, 100, true, 1 };
	g.pickups[2] = (Pickup){ 10, 10, PICK_RUPEE, 1, true, 1 };
	step(&g, 0, 0);
	CHECK(g.p.hp == 5 + HP_HEART && g.p.rupees == 9999 && !g.pickups[0].alive && !g.pickups[1].alive && !g.pickups[2].alive);

	/* what an enemy carries drops where it dies; one that carries nothing leaves nothing (the original's drop lists) */
	int carried = 0, dropped = 0;
	for (uint32_t s = 1; s < 400; s++) {
		game_init(&g);
		g.rng = s;
		quiet(&g);
		g.p.x = 100; g.p.y = 100; g.p.dir = 3;
		e = put_still(&g, 0, EN_OCTOROK, 114, 100);
		e->energy = 0.1f;
		e->held = combat_pick_drop(true, false, false, false, false, false, false, s * 2654435761u);
		g.p.hurt = 1000;
		swing(&g);
		for (int i = 0; i < 40; i++) { g.p.hurt = 1000; step(&g, 0, 0); }
		CHECK(!g.enemies[0].alive);
		int here = 0;
		for (int i = 0; i < MAX_PICKUPS; i++) here += g.pickups[i].alive;
		carried += e->held != DROP_NONE || here > 0;
		dropped += here > 0;
	}
	printf("%d of 399 octoroks dropped something\n", dropped);
	CHECK(dropped > 100 && dropped <= 399 && carried == dropped);
}


static void item_cases(void)
{
	static Game g;
	/* bombs: placed in front, spend stock, blast enemies and pots, refuse when empty */
	game_init(&g);
	quiet(&g);
	g.p.x = 60; g.p.y = 100; g.p.dir = 3; g.p.bombs = 1; g.p.sel = USE_BOMB;
	g.tiles[6][5] = 5; /* pot at (88, 104) */
	put_still(&g, 0, EN_OCTOROK, 100, 100);
	step(&g, 0, IN_ITEM);
	CHECK(g.bombs[0].alive && g.p.bombs == 0 && (g.events & EV_BOMB_DROP));
	g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK(g.events & EV_ERROR);
	int blown = 0;
	for (int i = 0; i < 120 && g.bombs[0].alive; i++) { g.p.hp = g.p.maxhp; step(&g, 0, 0); blown |= !!(g.events & EV_BOMB_BLOW); }
	for (int i = 0; i < 60; i++) { g.p.hp = g.p.maxhp; step(&g, 0, 0); }
	CHECK(blown && !g.bombs[0].alive && g.enemies[0].alive && g.enemies[0].energy == 1 && g.tiles[6][5] == 0); /* a bomb takes 4 of an octorok's 5 */

	/* boomerang: needs the item, flies out, stuns and comes back */
	game_init(&g);
	quiet(&g);
	g.p.x = 40; g.p.y = 100; g.p.dir = 3; g.p.sel = USE_BOOMERANG;
	step(&g, 0, IN_ITEM);
	CHECK(!g.boomerang.alive && (g.events & EV_ERROR));
	g.p.items = ITEM_BOOMERANG;
	g.events = 0;
	put_still(&g, 0, EN_OCTOROK, 90, 100)->energy = 99;
	step(&g, 0, IN_ITEM);
	CHECK(g.boomerang.alive && (g.events & EV_BOOMERANG));
	int stunned = 0;
	for (int i = 0; i < 300 && g.boomerang.alive; i++) { stunned |= g.enemies[0].state == ES_STUN; g.p.hp = g.p.maxhp; step(&g, 0, 0); }
	CHECK(stunned && !g.boomerang.alive);
	/* L/R skips the boomerang until it is owned */
	g.p.items = 0; g.p.sel = USE_BOMB;
	step(&g, 0, IN_CYCLE);
	CHECK(g.p.sel == USE_BOMB);
	g.p.items = ITEM_BOOMERANG;
	step(&g, 0, IN_CYCLE);
	CHECK(g.p.sel == USE_BOOMERANG);

	/* pickups: key, bombs (capped) */
	game_init(&g);
	quiet(&g);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_KEY, 100, true };
	g.pickups[1] = (Pickup){ g.p.x, g.p.y, PICK_BOMBS, 100, true };
	g.p.items |= ITEM_BOMB_BAG; g.p.bombs = game_bomb_capacity(&g.p) - 1;
	step(&g, 0, 0);
	CHECK(g.p.keys == 1 && g.p.bombs == game_bomb_capacity(&g.p) && g.got == GOT_KEY);
	/* Legacy saves may already carry 20 bombs: keep the stock and the pickup. */
	g.p.items &= ~ITEM_BOMB_BAG; g.p.bombs = 20;
	g.pickups[1] = (Pickup){ g.p.x, g.p.y, PICK_BOMBS, 100, true };
	step(&g, 0, 0); CHECK(g.p.bombs == 20 && g.pickups[1].alive);
}

static bool find_lock(Game *g, int *tx, int *ty)
{
	game_init(g);
	for (int level = 2; level <= DUN_LEVELS; level++)
		for (uint32_t seed = 1; seed < 40; seed++) {
			if (!game_start_level(g, level, seed)) continue;
			for (int cy = 0; cy < DUN_GRID; cy++)
				for (int cx = 0; cx < DUN_GRID; cx++) {
					if (g->dun.map[cy][cx] < 0) continue;
					uint32_t seen[2] = { 0, 0 };
					if (!game_restore(g, level, seed, cx, cy, seen)) continue;
					for (int side = 0; side < 4; side++) for (int k = 0; k < g->edges[side].n; k++) {
						const DunSide *edge = &g->edges[side];
						if (edge->tile[k] != 8 || edge->lower[k] || edge->pos[k] % TILE != 8) continue;
						*tx = side == SIDE_LEFT ? 0 : side == SIDE_RIGHT ? COLS - 1 : edge->pos[k] / TILE;
						*ty = side == SIDE_TOP ? 0 : side == SIDE_BOTTOM ? ROWS - 1 : edge->pos[k] / TILE;
						return true;
					}
				}
		}
	return false;
}

static void lock_cases(void)
{
	static Game g, h;
	int tx, ty;
	CHECK(find_lock(&g, &tx, &ty));
	int level = g.level, cx = g.cx, cy = g.cy;
	CHECK(game_locks_left(&g));
	quiet(&g);
	int side = ty == 0 ? SIDE_TOP : ty == ROWS - 1 ? SIDE_BOTTOM : tx == 0 ? SIDE_LEFT : SIDE_RIGHT;
	static const int dir_of_side[4] = { 0, 3, 1, 2 };
	static const uint32_t bit_of_dir[4] = { IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT };
	g.p.dir = dir_of_side[side];
	g.p.x = side == SIDE_LEFT ? 24 : side == SIDE_RIGHT ? ROOM_W - 24 : tx * TILE + 8;
	g.p.y = side == SIDE_TOP ? 24 : side == SIDE_BOTTOM ? ROOM_H - 24 : ty * TILE + 8;
	g.p.keys = 0;
	step(&g, bit_of_dir[g.p.dir], 0);
	CHECK(g.tiles[ty][tx] == 8 && (g.events & EV_LOCKED) && g.got == GOT_NEED_KEY && g.p.keys == 0);
	g.events = 0; g.got_timer = 0;
	g.p.keys = 1;
	step(&g, bit_of_dir[g.p.dir], 0);
	CHECK(g.tiles[ty][tx] == 0 && g.p.keys == 0 && (g.events & EV_UNLOCK) && g.opened[cy * DUN_GRID + cx] == (1 << side));
	/* the opened door stays open when the screen is rebuilt, and survives a save */
	game_rebuild(&g);
	CHECK(g.tiles[ty][tx] == 0);
	g.p.keys = 2; g.p.bombs = 7; g.p.items = ITEM_BOOMERANG; g.p.sel = USE_BOOMERANG; g.has_map = true; g.looted[cy * DUN_GRID + cx] = 1;
	CHECK(save_write(&g, "/tmp/doi_save_v3.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_v3.bin"));
	CHECK(h.level == level && h.p.keys == 2 && h.p.bombs == 7 && h.p.items == ITEM_BOOMERANG && h.p.sel == USE_BOOMERANG &&
	      h.has_map && h.opened[cy * DUN_GRID + cx] == (1 << side) && h.looted[cy * DUN_GRID + cx] && h.tiles[ty][tx] == 0);
	FILE *f = fopen("/tmp/doi_save_v3.bin", "r+b");
	fseek(f, -8, SEEK_END); int byte = fgetc(f); fseek(f, -8, SEEK_END); fputc(byte ^ 1, f); fclose(f);
	CHECK(!save_read(&h, "/tmp/doi_save_v3.bin"));
}

static uint32_t fnv(const void *data, size_t n)
{
	const uint8_t *b = data;
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
	return h;
}

/* A save from the previous generation is refused, and backed up before replacement. */
static void migration_cases(void)
{
	Game g; game_init(&g); const char *path = "/tmp/doi_old_generation.bin";
	CHECK(save_write(&g, path));
	FILE *f = fopen(path, "rb"); CHECK(f != NULL); uint8_t raw[65536];
	size_t n = f ? fread(raw, 1, sizeof raw, f) : 0; if (f) fclose(f);
	CHECK(n > 8); if (n > 8) {
		raw[4] = 37; uint32_t sum = fnv(raw, n - 4); memcpy(raw + n - 4, &sum, 4);
		f = fopen(path, "wb"); CHECK(f != NULL); if (f) { fwrite(raw, 1, n, f); fclose(f); }
	}
	CHECK(!save_read(&g, path));
	remove("/tmp/doi_old_generation.bin.pre-v38.bak");
	CHECK(save_write(&g, path));
	uint8_t backup[65536]; f = fopen("/tmp/doi_old_generation.bin.pre-v38.bak", "rb"); CHECK(f != NULL);
	size_t bn = f ? fread(backup, 1, sizeof backup, f) : 0; if (f) fclose(f);
	CHECK(bn == n && memcmp(raw, backup, n) == 0 && save_read(&g, path));
	remove(path); remove("/tmp/doi_old_generation.bin.pre-v38.bak");
}


static const int T_SDX[4] = { 0, 1, 0, -1 }, T_SDY[4] = { -1, 0, 1, 0 };

/* Starts the first level and seed in which a room of `kind` exists, standing in its first cell. */
static bool enter_kind(Game *g, int kind, int *side)
{
	static Dungeon d;
	game_init(g);
	for (int level = 2; level <= DUN_LEVELS; level++) {
		if (level == 6) continue;
		for (uint32_t seed = 1; seed <= 200; seed++) {
			if (!dungeon_generate(&d, level, seed)) continue;
			for (int i = 0; i < d.nrooms; i++) {
				if (dungeon_cell_kind(&d, d.rooms[i].gx, d.rooms[i].gy) != kind) continue;
				uint32_t seen[2] = { 0, 0 };
				if (!game_restore(g, level, seed, d.rooms[i].gx, d.rooms[i].gy, seen)) continue;
				if (side) *side = d.rooms[i].ndoors ? d.rooms[i].doors[0].side : 0;
				g->p.x = ROOM_W / 2; g->p.y = 108; g->p.dir = 0; g->p.hurt = 0;
				if (kind == ROOM_SECRET_ZORA) g->p.lower_floor = game_floor_at(g, ROOM_W / 2, 90);
				return true;
			}
		}
	}
	return false;
}

static void secret_cases(void)
{
	static Game g, h;
	int side;
	CHECK(enter_kind(&g, ROOM_SECRET_TREASURE, &side));
	int level = g.level, sx = g.cx, sy = g.cy;
	uint32_t seed = g.seed;
	int opp = (side + 2) % 4, nx = sx + T_SDX[side], ny = sy + T_SDY[side], pos;
	uint32_t seen[2] = { 0, 0 };
	CHECK(game_restore(&g, level, seed, nx, ny, seen));
	bool lower = false;
	CHECK(dungeon_secret_door_info(&g.dun, nx, ny, opp, &pos, &lower));
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	bool horiz = opp == SIDE_TOP || opp == SIDE_BOTTOM;
	int dx = horiz ? pos / TILE : (opp == SIDE_LEFT ? 0 : COLS - 1), dy = horiz ? (opp == SIDE_TOP ? 0 : ROWS - 1) : pos / TILE;
	float wx = opp == SIDE_LEFT ? 8 : opp == SIDE_RIGHT ? ROOM_W - 8 : (float)pos, wy = opp == SIDE_TOP ? 8 : opp == SIDE_BOTTOM ? ROOM_H - 8 : (float)pos;
	CHECK(g.tiles[dy][dx] == 1);
	/* a bomb away from that wall changes nothing */
	g.p.x = wx < 128 ? 200 : 40; g.p.y = wy < 112 ? 200 : 30; g.p.hurt = 0;
	g.bombs[0] = (Bomb){ .x = ROOM_W / 2, .y = ROOM_H / 2, .fuse = 1, .alive = true };
	g.events = 0;
	step(&g, 0, 0);
	CHECK((g.events & EV_BOMB_BLOW) && !(g.events & EV_SECRET) && g.tiles[dy][dx] == 1);
	/* A bomb on the opposite floor can't open the wall even in the right spot. */
	g.bombs[1] = (Bomb){ .x = wx, .y = wy, .fuse = 1, .alive = true, .lower = !lower };
	step(&g, 0, 0);
	CHECK(!(g.events & EV_SECRET) && g.tiles[dy][dx] == 1);
	/* One on the wall's floor opens it for both rooms. */
	g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2; g.p.hurt = 0;
	g.bombs[1] = (Bomb){ .x = wx, .y = wy, .fuse = 1, .alive = true, .lower = lower };
	g.events = 0;
	step(&g, 0, 0);
	CHECK((g.events & EV_SECRET) && g.got == GOT_SECRET && g.tiles[dy][dx] == 0);
	CHECK(!dungeon_secret_door(&g.dun, nx, ny, opp, NULL));
	int cx, cy;
	CHECK(dungeon_cross(&g.dun, nx, ny, opp, pos, &cx, &cy) == DUN_MOVE && cx == sx && cy == sy);
	/* it stays open after saving and loading, from either side */
	CHECK(save_write(&g, "/tmp/doi_save_secret.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_secret.bin") && h.tiles[dy][dx] == 0);
	CHECK(dungeon_cross(&h.dun, nx, ny, opp, pos, &cx, &cy) == DUN_MOVE);
	CHECK(game_restore(&h, level, seed, sx, sy, seen));
	memcpy(h.opened, g.opened, sizeof h.opened);
	game_rebuild(&h);
	DunSide sides[4];
	dungeon_openings(&h.dun, sx, sy, sides);
	CHECK(sides[side].kind == DUN_DOORS && sides[side].n == 1);
	int ex = side == SIDE_LEFT ? 0 : side == SIDE_RIGHT ? COLS - 1 : sides[side].pos[0] / TILE;
	int ey = side == SIDE_TOP ? 0 : side == SIDE_BOTTOM ? ROWS - 1 : sides[side].pos[0] / TILE;
	CHECK(h.tiles[ey][ex] == 0);
	CHECK(game_room_kind(&h) == ROOM_SECRET_TREASURE);
	for (int i = 0; i < MAX_ENEMIES; i++) CHECK(!h.enemies[i].alive);

	/* The ordinary secret chest uses the small-chest pool and can only be opened once. */
	CHECK(enter_kind(&g, ROOM_SECRET_TREASURE, NULL));
	CHECK(g.tiles[5][COLS / 2] == 7);
	g.p.x = COLS / 2 * TILE + 8; g.p.y = 103; g.p.dir = DIR_UP;
	g.p.lower_floor = game_floor_at(&g, g.p.x, 88);
	step(&g, 0, IN_ACTION); finish_chest(&g);
	CHECK((g.events & EV_CHEST) && g.tiles[5][COLS / 2] == TILE_CHEST_OPEN && g.looted[g.cy * DUN_GRID + g.cx]);
	CHECK(g.got != GOT_NONE && g.got != GOT_MASTER_KEY);
	game_rebuild(&g);
	CHECK(g.tiles[5][COLS / 2] == TILE_CHEST_OPEN);
	/* Map restrictions apply to the secret chest too. */
	CHECK(enter_kind(&g, ROOM_SECRET_TREASURE, NULL));
	g.p.items = ITEM_ALL;
	g.challenges |= CH_NO_MAP;
	g.p.x = COLS / 2 * TILE + 8; g.p.y = 103;
	g.p.lower_floor = game_floor_at(&g, g.p.x, 88);
	step(&g, 0, IN_ACTION); finish_chest(&g);
	CHECK(!g.has_map && !g.has_compass);

	/* fairy room: standing in the light restores hearts and magic, and only there */
	CHECK(enter_kind(&g, ROOM_SECRET_FAIRY, NULL));
	g.p.hp = 1; g.p.maxhp = 3 * HP_HEART; g.p.items = ITEM_ROD; g.p.magic = 0;
	g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
	uint32_t healed = 0;
	for (int i = 0; i < 300; i++) { step(&g, 0, 0); healed |= g.events; }
	CHECK(g.p.hp == 3 * HP_HEART && g.p.magic == MAX_MAGIC && (healed & EV_HEART));
	g.p.hp = 1; g.p.x = 40; g.p.y = 40;
	for (int i = 0; i < 100; i++) step(&g, 0, 0);
	CHECK(g.p.hp == 1);

	/* Zora keeps unidentified old gems untouched and trades a selected pair. */
	CHECK(enter_kind(&g, ROOM_SECRET_ZORA, NULL));
	CHECK(g.tiles[4][6] == 10 && game_wall(&g, 100, 70));
	g.p.rupees = 40; g.p.loot[LOOT_GEM] = 3; g.p.x = 128; g.p.y = 108; g.p.dir = 0;
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active && !g.gem_trade_active && g.p.loot[LOOT_GEM] == 3);
	g.dlg = (Dialogue){ 0 }; g.p.gems[0] = 1; g.p.gems[8] = 1; g.events = 0;
	step(&g, 0, IN_ACTION); CHECK(g.gem_trade_active && g.gem_trade_cursor == 0 && g.gem_trade_first == -1);
	step(&g, 0, IN_ACTION); CHECK(g.gem_trade_first == 0 && g.p.gems[0] == 1 && g.gem_trade_cursor == 8);
	step(&g, 0, IN_ACTION); CHECK(!g.gem_trade_active && g.p.gems[0] == 0 && g.p.gems[8] == 0 && (g.p.pendants & (1u << PEND_MAGIC)));
	CHECK(g.zora_reward.cls == 34 && g.zora_reward.variant == PEND_MAGIC && g.zora_tick > 0);
	CHECK(g.p.rupees == 40 && g.p.loot[LOOT_GEM] == 3 && g.got == GOT_PENDANT);
	/* Already-owned unique prizes become rupees, as Zora does in the original. */
	g.p.gems[0] = g.p.gems[8] = 1; step(&g, 0, IN_ACTION); step(&g, 0, IN_ACTION);
	step(&g, 0, IN_ACTION);
	CHECK(g.p.gems[0] == 0 && g.p.gems[8] == 0 && g.p.rupees >= 65 && g.p.rupees <= 115 && g.got == GOT_RUPEES);
	/* The original gem pair awards the gem bag and transfers the remaining gems. */
	g.p.gems[4] = 1; g.p.gems[6] = 1; g.p.gems[8] = 3;
	step(&g, 0, IN_ACTION); g.gem_trade_cursor = 4; step(&g, 0, IN_ACTION);
	g.gem_trade_cursor = 6; step(&g, 0, IN_ACTION);
	CHECK(g.got == GOT_GEM_BAG && (g.p.items & ITEM_GEM_BAG) && g.p.gems[4] == 0 && g.p.gems[6] == 0);
	CHECK(g.p.inventory[32].item_class == 14 && g.p.inventory[32].item_index == 8 && g.p.inventory[32].amount == 3);
	g.p.gems[8] = 0; game_inventory_sync_gems(&g.p);

	/* Two Quartz grant two cans of the same source flavor. */
	g.p.gems[0] = 2; step(&g, 0, IN_ACTION); CHECK(g.gem_trade_active);
	step(&g, 0, IN_ACTION); step(&g, 0, IN_ACTION);
	CHECK(!g.gem_trade_active && g.got == GOT_SODA && g.p.gems[0] == 0);
	int soda = -1;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) if (g.p.inventory[i].item_class == 35) soda = i;
	CHECK(soda >= 0);
	if (soda >= 0) {
		InventorySlot *can = &g.p.inventory[soda];
		CHECK(can->amount == 2 && can->item_index >= 0 && can->item_index < SODA_FLAVORS);
		g.p.maxhp = 6 * HP_HEART; g.p.hp = g.p.maxhp;
		CHECK(!game_inventory_use(&g, soda, can) && can->amount == 2);
		g.p.hp = HP_HEART;
		CHECK(game_inventory_use(&g, soda, can) && can->amount == 1 && g.p.hp == 4 * HP_HEART);
		CHECK(save_write(&g, "/tmp/doi-soda-test.bin"));
		static Game soda_saved; game_init(&soda_saved);
		CHECK(save_read(&soda_saved, "/tmp/doi-soda-test.bin") && soda_saved.p.inventory[soda].item_class == 35 &&
		    soda_saved.p.inventory[soda].item_index == can->item_index && soda_saved.p.inventory[soda].amount == 1);
		remove("/tmp/doi-soda-test.bin");
	}
	g.p.gems[0] = 2; step(&g, 0, IN_ACTION); step(&g, 0, IN_SWORD);
	CHECK(!g.gem_trade_active && g.p.gems[0] == 2);
	/* The original 60-arrow prize exceeds capacity without the quiver: keep both gems. */
	g.p.gems[0] = 0; g.p.gems[1] = g.p.gems[2] = 1; g.p.quiver = 0;
	step(&g, 0, IN_ACTION); g.gem_trade_cursor = 1; step(&g, 0, IN_ACTION);
	g.gem_trade_cursor = 2; step(&g, 0, IN_ACTION);
	CHECK(!g.gem_trade_active && g.p.gems[1] == 1 && g.p.gems[2] == 1 && g.p.quiver == 0);
	/* Collect both capacity upgrades, then the two large ammunition prizes. */
	memset(g.p.gems, 0, sizeof g.p.gems); g.p.items = 0; g.p.bombs = g.p.quiver = 0;
	const int pairs[][2] = { { 3, 6 }, { 3, 7 }, { 1, 2 }, { 1, 3 }, { 5, 5 }, { 2, 7 }, { 7, 7 } };
	for (int j = 0; j < 7; j++) {
		int a = pairs[j][0], b = pairs[j][1]; g.p.gems[a]++; g.p.gems[b]++;
		step(&g, 0, IN_ACTION); CHECK(g.gem_trade_active); g.gem_trade_cursor = a;
		step(&g, 0, IN_ACTION); g.gem_trade_cursor = b; step(&g, 0, IN_ACTION);
		CHECK(!g.gem_trade_active && g.p.gems[a] == 0 && g.p.gems[b] == 0);
		if (j == 0) CHECK((g.p.items & ITEM_ARROW_QUIVER) && game_arrow_capacity(&g.p) == 80);
		if (j == 1) CHECK((g.p.items & ITEM_BOMB_BAG) && game_bomb_capacity(&g.p) == 16);
		if (j == 2) CHECK(g.p.quiver == 60);
		if (j == 3) CHECK(g.p.bombs == 10);
		if (j == 4) CHECK(g.p.items & ITEM_BOW);
		if (j == 5) CHECK(g.p.items & ITEM_LAMP);
		if (j == 6) CHECK(g.p.bag == 1);
	}



}

static void shop_cases(void)
{
	static Game g, h;
	ShopItem a[SHOP_ITEMS], b[SHOP_ITEMS];
	CHECK(enter_kind(&g, ROOM_SHOP, NULL) && game_shop(&g, a));
	const int cell = g.cy * DUN_GRID + g.cx;
	for (int i = 0; i < MAX_ENEMIES; i++) CHECK(!g.enemies[i].alive);
	int stocked = 0;
	for (int i = 0; i < SHOP_ITEMS; i++) {
		if (a[i].sold) continue;
		stocked++;
		CHECK(a[i].price >= 5 && a[i].price % 5 == 0 && !a[i].sold);
		CHECK(game_shop_offer_valid(g.stock[cell][i]));
	}
	CHECK(stocked > 0);
	/* Buying and equipping do not change the identities, prices or quantities. */
	g.p.items = ITEM_ALL; g.p.sword = MAX_SWORD; g.p.tunic = MAX_TUNIC;
	CHECK(game_shop(&g, b));
	for (int i = 0; i < SHOP_ITEMS; i++)
		CHECK(a[i].price == b[i].price && a[i].item.cls == b[i].item.cls &&
		    a[i].item.variant == b[i].item.variant && a[i].item.amount == b[i].item.amount);

	/* Exercise an explicit stock fixture, independent of the generated seed. */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	memset(g.stock[cell], 0, sizeof g.stock[cell]);
	g.stock[cell][0] = (ShopOffer){ {7,0,1}, 80, 120 };
	g.stock[cell][1] = (ShopOffer){ {35,9,3}, 25, 50 };
	g.stock[cell][2] = (ShopOffer){ {36,2,1}, 65, 120 };
	CHECK(game_shop(&g, a));
	g.p.x = a[0].x; g.p.y = a[0].y; g.p.rupees = 79;
	step(&g, 0, IN_ACTION);
	CHECK(g.got == GOT_POOR && g.p.rupees == 79 && !g.sold[cell]);
	g.p.rupees = 200; step(&g, 0, IN_ACTION);
	CHECK(g.shop_pending == 1 && g.p.rupees == 200 && !g.sold[cell]);
	Ui ui = { .screen = SCR_PLAY };
	ui_step(&ui, &g, 0);
	CHECK(ui.screen == SCR_SHOP_CONFIRM && ui.cursor == 0);
	ui_step(&ui, &g, UI_BACK);
	CHECK(ui.screen == SCR_PLAY && !g.shop_pending && g.p.rupees == 200 && !(g.p.items & ITEM_BOW));
	step(&g, 0, IN_ACTION); ui_step(&ui, &g, 0);
	ui_step(&ui, &g, UI_RIGHT); ui_step(&ui, &g, UI_OK);
	CHECK(ui.screen == SCR_PLAY && !g.shop_pending);
	CHECK(g.got == GOT_BOW && g.p.rupees == 120 && (g.p.items & ITEM_BOW) &&
	    game_bow_variant(&g.p) == 0 && g.p.quiver == 0 && g.sold[cell] == 1);
	CHECK(game_shop(&g, b) && b[0].sold && b[0].item.variant == 0 && b[0].price == 80);
	g.p.x = a[1].x; g.p.y = a[1].y; step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
	CHECK(g.got == GOT_SODA && g.p.rupees == 95 && g.got_index == 9 && g.sold[cell] == 3);
	int soda = 0;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) if (g.p.inventory[i].item_class == 35 && g.p.inventory[i].item_index == 9) soda += g.p.inventory[i].amount;
	CHECK(soda == 3);
	g.p.x = a[2].x; g.p.y = a[2].y; step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
	CHECK(g.got == GOT_POTION && g.p.potion_extra[1] == 1 && g.p.rupees == 30 && g.sold[cell] == 7);
	CHECK(save_write(&g, "/tmp/doi_save_shop.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_shop.bin") && game_shop(&h, b));
	for (int i = 0; i < 3; i++)
		CHECK(b[i].sold && b[i].price == a[i].price && b[i].item.cls == a[i].item.cls && b[i].item.variant == a[i].item.variant);
	CHECK(h.p.potion_extra[1] == 1 && h.p.rupees == 30);

	/* Equip a coupon in its actual cell: ineligible and failed purchases keep it.
	   A matching purchase uses it and can place the prize in the freed cell. */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	memset(g.stock[cell], 0, sizeof g.stock[cell]);
	g.stock[cell][0] = (ShopOffer){ {7,0,1}, 80, 120 };
	g.stock[cell][1] = (ShopOffer){ {36,2,1}, 65, 120 };
	g.stock[cell][2] = (ShopOffer){ {27,0,1}, 35, 50 };
	CHECK(game_inventory_add_coupon(&g.p, game_slot_cap(&g), 3));
	int coupon = inventory_find_slot(g.p.inventory, g.p.bag, g.p.extra_start_slots, false, 48, 3, 3);
	CHECK(coupon >= 0);
	if (coupon >= 0) {
		g.p.sel = USE_COUPON; g.p.equipped_cell = coupon + 1;
		CHECK(game_shop(&g, a) && a[0].price == 80 && a[1].price == 0 && a[2].price == 0);
		CHECK(save_write(&g, "/tmp/doi_save_shop.bin"));
		game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_save_shop.bin") && game_inventory_equipped(&h.p) == coupon + 1);
		CHECK(game_shop(&h, b) && b[1].price == 0 && b[0].price == 80);
		g.p.x = a[2].x; g.p.y = a[2].y; g.p.rupees = 10; g.p.magic = MAX_MAGIC;
		step(&g, 0, IN_ACTION);
		CHECK(g.got == GOT_FULL && g.p.inventory[coupon].amount == 1 && !g.sold[cell] && g.p.rupees == 10);
		g.p.x = a[1].x; g.p.y = a[1].y;
		step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
		CHECK(g.got == GOT_POTION && g.p.rupees == 10 && g.p.potion_extra[1] == 1 &&
		    g.p.inventory[coupon].item_class == 36 && g.p.sel != USE_COUPON && g.sold[cell] == 2);
	}
	remove("/tmp/doi_save_shop.bin");
	game_init(&g);
	CHECK(!game_shop(&g, a) && game_room_kind(&g) == ROOM_NORMAL);
	CHECK(game_start_level(&g, 1, 3) && !game_shop(&g, a));
}

static void clear_dialogue(Game *g);
static void open_chest(Game *g);

/* Equipment progression uses the existing save fields, depth gates and repeatable shop stock. */
static void equipment_progression_cases(void)
{
	static Game g, h; static Dungeon d;
	game_init(&g); CHECK(game_start_level(&g, 1, 7));
	CHECK(!game_equipment_blocked(&g, GOT_SWORD) && !game_equipment_blocked(&g, GOT_SHIELD) && !game_equipment_blocked(&g, GOT_GLOVE));
	g.p.sword = 2; CHECK(game_equipment_blocked(&g, GOT_SWORD));
	g.p.sword = 0; g.p.shield = 2; g.p.tunic = 1;
	CHECK(game_equipment_blocked(&g, GOT_SHIELD) && game_equipment_blocked(&g, GOT_TUNIC) && game_equipment_blocked(&g, GOT_GLOVE));
	g.p.tunic = g.p.shield = 0; g.p.glove = 1; g.p.sword = 2;
	CHECK(game_equipment_blocked(&g, GOT_GLOVE)); /* later gloves use attack */
	CHECK(game_start_level(&g, 6, 7)); g.p.sword = 4; g.p.shield = 3; g.p.glove = 2; g.p.tunic = 2;
	CHECK(!game_equipment_blocked(&g, GOT_SWORD) && !game_equipment_blocked(&g, GOT_SHIELD) && !game_equipment_blocked(&g, GOT_GLOVE));
	g.p.sword = MAX_SWORD; g.p.shield = MAX_SHIELD; g.p.glove = MAX_GLOVE;
	CHECK(game_equipment_blocked(&g, GOT_SWORD) && game_equipment_blocked(&g, GOT_SHIELD) && game_equipment_blocked(&g, GOT_GLOVE));

	int chest_found = 0;
	for (uint32_t seed = 1; seed <= 40 && chest_found != 7; seed++) {
		if (!game_start_level(&g, 3, seed)) continue;
		for (int cell = 0; cell < DUN_GRID * DUN_GRID && chest_found != 7; cell++) {
			uint32_t seen[2] = { 0, 0 };
			if (!game_restore(&g, 3, seed, cell % DUN_GRID, cell / DUN_GRID, seen)) continue;
			curse_init(&g.curse); clear_dialogue(&g); g.p.keys = 1; g.p.sword = g.p.shield = g.p.glove = g.p.tunic = 0;
			memset(g.reward_limit, 0, sizeof g.reward_limit);
			g.looted[g.cy * DUN_GRID + g.cx] = 0; g.got = GOT_NONE; g.events = 0;
			open_chest(&g);
			if (g.got == GOT_SWORD) { CHECK(g.p.sword == 1); chest_found |= 1; }
			if (g.got == GOT_SHIELD) { CHECK(g.p.shield == 1); chest_found |= 2; }
			if (g.got == GOT_GLOVE) { CHECK(g.p.glove == 1); chest_found |= 4; }
		}
	}
	CHECK(chest_found == 7);

	int found = 0;
	for (uint32_t seed = 1; seed <= 120 && found != 7; seed++) {
		if (!dungeon_generate(&d, 3, seed)) continue;
		for (int i = 0; i < d.nrooms && found != 7; i++) {
			if (d.rooms[i].kind != ROOM_SHOP) continue;
			uint32_t seen[2] = { 0, 0 }; ShopItem a[SHOP_ITEMS], b[SHOP_ITEMS];
			game_init(&g); if (!game_restore(&g, 3, seed, d.rooms[i].gx, d.rooms[i].gy, seen) || !game_shop(&g, a)) continue;
			for (int slot = 0; slot < SHOP_ITEMS; slot++) {
				const int what = a[slot].what, bit = what == GOT_SWORD ? 1 : what == GOT_SHIELD ? 2 : what == GOT_GLOVE ? 4 : 0;
				if (a[slot].sold || !bit || (found & bit)) continue;
				g.p.x = a[slot].x; g.p.y = a[slot].y; g.p.dir = DIR_UP; g.p.rupees = 500; g.events = 0;
				step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
				CHECK(g.got == what && g.p.rupees == 500 - a[slot].price && (g.events & EV_ITEM));
				CHECK((what == GOT_SWORD && g.p.sword == 1) || (what == GOT_SHIELD && g.p.shield == 1) || (what == GOT_GLOVE && g.p.glove == 1));
				CHECK(game_shop(&g, b) && b[slot].what == what && b[slot].sold);
				CHECK(save_write(&g, "/tmp/doi_gear.bin")); game_init(&h);
				CHECK(save_read(&h, "/tmp/doi_gear.bin") && h.p.sword == g.p.sword && h.p.shield == g.p.shield && h.p.glove == g.p.glove);
				CHECK(game_shop(&h, b) && b[slot].what == what && b[slot].sold);
				found |= bit; break;
			}
		}
	}
	CHECK(found == 7); remove("/tmp/doi_gear.bin");

	/* Different sword assets have their original distinct, pixel-precise masks. */
	CHECK(MASK_SWORD_UPGRADES[0].l != MASK_SWORD[0].l && MASK_SWORD_UPGRADES[16].t < MASK_SWORD[0].t);
	game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.dir = DIR_RIGHT; g.p.sword = 2; g.tiles[6][7] = 5;
	step(&g, 0, IN_SWORD); CHECK(g.tiles[6][7] == 5); /* not before the active frame */
	for (int i = 0; i < 12 && g.tiles[6][7] == 5; i++) step(&g, 0, 0);
	CHECK(g.tiles[6][7] == 0 && (g.events & EV_BREAK));

	/* A stopwatch freezes enemies immediately and they remain frozen after a nonlethal hit. */
	CHECK(game_start_level(&g, 3, 7)); quiet(&g); g.p.x = 160; g.p.y = 160; g.p.hurt = 0; g.p.sword = 0;
	Enemy *e = put(&g, 0, EN_GIBDO, 60, 60); put(&g, 1, EN_ROPE, 80, 60);
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_STOPWATCH, 0); step(&g, 0, 0);
	CHECK(e->stopwatch && e->state == ES_FROZEN && g.enemies[1].state == ES_FROZEN && g.got == GOT_STOPWATCH);
	const float x = e->x, y = e->y; const int age = e->age;
	for (int i = 0; i < 10; i++) enemy_update(&g, e);
	CHECK(e->x == x && e->y == y && e->age == age);
	CHECK(enemy_weapon_hit(&g, e, WC_SWORD, 40, 60)); enemy_update(&g, e);
	CHECK(e->state == ES_KNOCK);
	for (int i = 0; i < ENEMY_HIT_TICKS; i++) enemy_update(&g, e);
	CHECK(e->alive && e->energy > 0 && e->state == ES_FROZEN);
}

/* The tunic: Item_Check's cap rule, the chest and the shop that hand it out, its price and its defense. */
static void tunic_cases(void)
{
	static Game g;
	game_init(&g);
	CHECK(game_start_level(&g, 1, 7));
	CHECK(!game_tunic_blocked(&g));
	g.p.tunic = 2; CHECK(!game_tunic_blocked(&g));
	g.p.shield = 1; CHECK(game_tunic_blocked(&g)); /* 3 points of defense on level 1 or 3: AttackOrDefenseTooHigh */
	g.p.glove = 1; g.p.shield = 0; CHECK(game_tunic_blocked(&g));
	g.p.glove = 0; g.p.tunic = MAX_TUNIC; g.p.shield = 0; CHECK(game_tunic_blocked(&g)); /* all four owned */
	CHECK(game_start_level(&g, 4, 7));
	g.p.tunic = 2; g.p.shield = 1; CHECK(!game_tunic_blocked(&g)); /* 3 points are fine from level 4 on, 4 are not before level 6 */
	g.p.shield = 2; CHECK(game_tunic_blocked(&g));
	CHECK(game_start_level(&g, 6, 7));
	g.p.shield = 4; g.p.glove = 3; CHECK(!game_tunic_blocked(&g)); /* level 6 holds nothing back */
	g.p.tunic = MAX_TUNIC; CHECK(game_tunic_blocked(&g));

	/* chests: one hands the next tunic over, +1 defense and the item flag; none does once it is out of reach */
	int given = 0, refused = 0;
	for (int level = 1; level <= 5 && given < 6; level++) {
		for (uint32_t seed = 1; seed <= 12 && given < 6; seed++) {
			if (!game_start_level(&g, level, seed)) continue;
			for (int cell = 0; cell < DUN_GRID * DUN_GRID; cell++) {
				uint32_t seen[2] = { 0, 0 };
				if (!game_restore(&g, level, seed, cell % DUN_GRID, cell / DUN_GRID, seen)) continue;
				for (int blocked = 0; blocked < 2; blocked++) {
					curse_init(&g.curse);
					clear_dialogue(&g);
					g.p.curse_atk = g.p.curse_def = 0;
					g.p.tunic = blocked ? MAX_TUNIC : 0; g.p.shield = g.p.glove = 0; g.p.keys = 1; g.p.maxhp = 4 * HP_HEART; g.p.hp = g.p.maxhp;
					g.looted[g.cy * DUN_GRID + g.cx] = 0;
					g.events = 0; g.got = GOT_NONE;
					const int def = game_defense(&g.p);
					open_chest(&g);
					if (g.curse.on || g.dlg.active) continue;
					if (blocked) { CHECK(g.got != GOT_TUNIC && g.p.tunic == MAX_TUNIC); refused += g.got != GOT_TUNIC; continue; }
					if (g.got != GOT_TUNIC) continue;
					CHECK(g.p.tunic == 1 && game_defense(&g.p) == def + 1 && (g.events & EV_ITEM) && g.got_timer > 0);
					given++;
				}
			}
		}
	}
	CHECK(given >= 3 && refused > 0);

	/* A displayed tunic keeps its tier and price and cannot downgrade the player. */
	static Dungeon d;
	bool found = false;
	for (int level = 2; level <= 5 && !found; level++) {
		for (uint32_t seed = 1; seed <= 120 && !found; seed++) {
			if (!dungeon_generate(&d, level, seed)) continue;
			for (int i = 0; i < d.nrooms && !found; i++) {
				if (d.rooms[i].kind != ROOM_SHOP) continue;
				uint32_t seen[2] = { 0, 0 };
				ShopItem a[SHOP_ITEMS], b[SHOP_ITEMS];
				game_init(&g);
				if (!game_restore(&g, level, seed, d.rooms[i].gx, d.rooms[i].gy, seen) || !game_shop(&g, a)) continue;
				int slot = -1;
				for (int k = 0; k < SHOP_ITEMS; k++) if (a[k].what == GOT_TUNIC) slot = k;
				if (slot < 0) continue;
				found = true;
				CHECK(a[slot].item.variant == 1 && a[slot].price >= 50 && a[slot].price <= 140);
				g.p.tunic = 2; g.p.shield = 1; g.p.glove = 1; /* 4 points: out of reach on every level the scan visits */
				CHECK(game_shop(&g, b) && b[slot].what == GOT_TUNIC && b[slot].price == a[slot].price && b[slot].item.variant == 1);
				g.p.rupees = 500; g.p.x = a[slot].x; g.p.y = a[slot].y; g.p.dir = 0; g.p.hurt = 0;
				step(&g, 0, IN_ACTION);
				CHECK(g.got == GOT_OWNED && g.p.rupees == 500 && g.p.tunic == 2 && (g.events & EV_ERROR));
				g.p.tunic = MAX_TUNIC; g.got = GOT_NONE; g.events = 0;
				step(&g, 0, IN_ACTION);
				CHECK(g.got == GOT_OWNED && g.p.rupees == 500 && g.p.tunic == MAX_TUNIC);
				g.p.tunic = 0; g.p.shield = 0; g.p.glove = 0; g.got = GOT_NONE; g.events = 0;
				step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
				CHECK(g.p.tunic == 1 && g.p.rupees == 500 - a[slot].price && g.got == GOT_TUNIC);
			}
		}
	}
	CHECK(found);

	/* the fourth tunic survives a save; it did not when the port stopped at three */
	game_init(&g);
	CHECK(game_start_level(&g, 1, 7));
	g.p.tunic = MAX_TUNIC;
	CHECK(save_write(&g, "/tmp/doi_save_tunic.bin"));
	static Game h;
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_tunic.bin") && h.p.tunic == MAX_TUNIC);
}

static void tool_cases(void)
{
	static Game g;
	/* bow: spends arrows, kills a 2 hp enemy, stops at obstacles, refuses without arrows */
	game_init(&g);
	quiet(&g);
	g.p.x = 40; g.p.y = 104; g.p.dir = 3; g.p.sel = USE_BOW; g.p.items = ITEM_BOW; g.p.quiver = 1;
	put_still(&g, 0, EN_OCTOROK, 100, 104)->energy = 0.1f;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.quiver == 0 && (g.events & EV_ARROW) && g.arrows[0].alive);
	for (int i = 0; i < 40; i++) { g.p.hp = g.p.maxhp; step(&g, 0, 0); }
	CHECK(!g.enemies[0].alive && !g.arrows[0].alive);
	g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && !g.arrows[0].alive);
	g.p.quiver = 2; g.tiles[6][6] = 4;
	put_still(&g, 1, EN_OCTOROK, 160, 104)->energy = 99;
	step(&g, 0, IN_ITEM);
	for (int i = 0; i < 60; i++) step(&g, 0, 0);
	CHECK(g.enemies[1].alive && !g.arrows[0].alive);

	/* fire rod: costs magic, burns pots, refuses when the meter is low */
	game_init(&g);
	quiet(&g);
	g.p.x = 50; g.p.y = 104; g.p.dir = 3; g.p.sel = USE_ROD; g.p.items = ITEM_ROD; g.p.magic = MAX_MAGIC;
	g.tiles[6][6] = 5;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.magic == MAX_MAGIC - ROD_COST && (g.events & EV_FIRE));
	for (int i = 0; i < 40; i++) step(&g, 0, 0);
	CHECK(g.tiles[6][6] == 0 && (g.events & EV_BREAK));
	g.p.magic = ROD_COST - 1; g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && g.p.magic == ROD_COST - 1);
	g.p.magic = 4; g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_MAGIC, 100, true };
	g.pickups[1] = (Pickup){ g.p.x, g.p.y, PICK_ARROWS, 100, true };
	g.p.quiver = game_arrow_capacity(&g.p) - 2;
	step(&g, 0, 0);
	CHECK(g.p.magic == 8 && g.p.quiver == game_arrow_capacity(&g.p));

	/* hookshot: drags the player to an obstacle, stuns an enemy, brings back a pickup */
	game_init(&g);
	quiet(&g);
	g.p.x = 60; g.p.y = 104; g.p.dir = 3; g.p.sel = USE_HOOKSHOT; g.p.items = ITEM_HOOKSHOT;
	g.tiles[6][8] = 4;
	step(&g, 0, IN_ITEM);
	CHECK(g.hook.mode == HOOK_OUT && (g.events & EV_HOOK));
	step(&g, IN_LEFT, IN_SWORD); /* held still while the chain is out */
	CHECK(g.p.x == 60 && g.p.swing == 0);
	for (int i = 0; i < 60 && g.hook.mode != HOOK_IDLE; i++) step(&g, 0, 0);
	CHECK(g.hook.mode == HOOK_IDLE && g.p.x > 100 && g.p.x < 125);
	game_init(&g);
	quiet(&g);
	g.p.x = 40; g.p.y = 104; g.p.dir = 3; g.p.sel = USE_HOOKSHOT; g.p.items = ITEM_HOOKSHOT;
	put_still(&g, 0, EN_OCTOROK, 90, 104)->energy = 99;
	g.pickups[0] = (Pickup){ 70, 104, PICK_RUPEE, 1000, true, 1 };
	step(&g, 0, IN_ITEM);
	bool stunned_by_hook = false;
	for (int i = 0; i < 60 && g.hook.mode != HOOK_IDLE; i++) { g.p.hp = g.p.maxhp; step(&g, 0, 0); stunned_by_hook |= g.enemies[0].state == ES_KNOCK || g.enemies[0].state == ES_STUN; }
	CHECK(!stunned_by_hook && g.hook.mode == HOOK_IDLE && g.p.rupees == 1); /* the rupee was snagged first and carried home */
	g.p.x = 40; g.pickups[0].alive = false;
	step(&g, 0, IN_ITEM);
	for (int i = 0; i < 60 && g.hook.mode != HOOK_IDLE; i++) { g.p.hp = g.p.maxhp; step(&g, 0, 0); stunned_by_hook |= g.enemies[0].state == ES_KNOCK || g.enemies[0].state == ES_STUN; }
	CHECK(stunned_by_hook && g.hook.mode == HOOK_IDLE);
	/* the chain never leaves the screen through a doorway */
	game_init(&g);
	quiet(&g);
	g.p.x = 200; g.p.y = 104; g.p.dir = 3; g.p.sel = USE_HOOKSHOT; g.p.items = ITEM_HOOKSHOT;
	g.tiles[6][COLS - 1] = 0;
	step(&g, 0, IN_ITEM);
	for (int i = 0; i < 80 && g.hook.mode != HOOK_IDLE; i++) step(&g, 0, 0);
	CHECK(g.hook.mode == HOOK_IDLE && g.room == 0);

	/* potion: refills hearts, is spent, is not wasted at full health, and the slot clears when empty */
	game_init(&g);
	quiet(&g);
	g.p.hp = 2; g.p.maxhp = 6; g.p.potions = 2; g.p.sel = USE_POTION;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.hp == 6 && g.p.potions == 1 && (g.events & EV_HEART));
	g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.potions == 1 && (g.events & EV_ERROR));
	g.p.hp = 1;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.potions == 0 && g.p.hp == 6 && g.p.sel == USE_BOMB);

	/* L/R skips tools the player does not have */
	g.p.items = ITEM_BOW | ITEM_HOOKSHOT; g.p.sel = USE_BOMB;
	step(&g, 0, IN_CYCLE);
	CHECK(g.p.sel == USE_BOW);
	step(&g, 0, IN_CYCLE);
	CHECK(g.p.sel == USE_HOOKSHOT);
	step(&g, 0, IN_CYCLE);
	CHECK(g.p.sel == USE_BOMB);
	CHECK(game_item_owned(&g.p, USE_BOMB) && !game_item_owned(&g.p, USE_ROD) && !game_item_owned(&g.p, USE_POTION));

	/* Death freezes the run; a victory cycle has its own equipment carry-over. */
	CHECK(game_start_level(&g, 2, 5));
	g.p.items = ITEM_ALL; g.p.quiver = 7; g.p.magic = 9; g.p.potions = 2; g.p.hp = 1;
	put(&g, 0, EN_OCTOROK, g.p.x, g.p.y);
	g.p.hurt = 0;
	step(&g, 0, 0);
	CHECK((g.events & EV_DIE) && g.death_tick == 1 && g.p.hp == 0 && g.level == 2);
	CHECK(game_new_cycle(&g, 9) && g.p.items == ITEM_ALL && g.p.quiver == 7 && g.p.magic == 9 && g.p.potions == 2 && !g.has_compass);
}

static void save_v4_cases(void)
{
	static Game g, h;
	game_init(&g);
	CHECK(game_start_level(&g, 3, 77));
	g.p.items = ITEM_ALL; g.p.quiver = 12; g.p.magic = 7; g.p.potions = 3; g.p.sel = USE_POTION; g.has_compass = true; g.has_map = true;
	g.sold[5] = 5;
	CHECK(save_write(&g, "/tmp/doi_save_v4.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_v4.bin"));
	CHECK(h.p.items == ITEM_ALL && h.p.quiver == 12 && h.p.magic == 7 && h.p.potions == 3 && h.p.sel == USE_POTION &&
	      h.has_compass && h.has_map && h.sold[5] == 5 && h.level == 3);

	/* bad values are refused */
	Game bad;
	struct { const char *what; } dummy = { 0 };
	(void)dummy;
	for (int variant = 0; variant < 6; variant++) {
		g.p.items = ITEM_ALL; g.p.quiver = 12; g.p.magic = 7; g.p.potions = 3; g.p.sel = USE_POTION; g.sold[5] = 5;
		switch (variant) {
		case 0: g.p.items = ITEM_ALL | (ITEM_VALID_MASK + 1); break;
		case 1: g.p.quiver = MAX_QUIVER + 1; break;
		case 2: g.p.magic = MAX_MAGIC + 1; break;
		case 3: g.p.potions = 0; break; /* potion slot selected with none left */
		case 4: g.sold[5] = 1u << SHOP_ITEMS; break;
		default: g.p.potions = MAX_POTIONS + 1; break;
		}
		remove("/tmp/doi_save_bad.bin");
			CHECK(!save_write(&g, "/tmp/doi_save_bad.bin"));
		game_init(&bad);
		CHECK(!save_read(&bad, "/tmp/doi_save_bad.bin"));
	}

}

static void run(Game *g, uint32_t down, int steps) { for (int i = 0; i < steps; i++) step(g, down, 0); }

/* Link's box fits at (x, y) of `cell`; the Game keeps the screen he stands on in `room`. */
static bool fits(Game *g, int cell, float x, float y)
{
	const int room = g->room;
	g->room = cell;
	const bool free = game_player_free(g, x, y);
	g->room = room;
	return free;
}

/* Every position on a 4-pixel grid that Link can reach from (x, y) of `cell` without a seam, marked in `seen`. */
#define SCAN_W (ROOM_W / 4)
#define SCAN_H (ROOM_H / 4)
static int flood(Game *g, int cell, float x, float y, unsigned char seen[SCAN_H][SCAN_W])
{
	static short queue[SCAN_W * SCAN_H][2];
	int head = 0, tail = 0, n = 0;
	const int sx = (int)x / 4, sy = (int)y / 4;
	if (!fits(g, cell, (float)(sx * 4), (float)(sy * 4)) || seen[sy][sx]) return 0;
	seen[sy][sx] = 1; queue[tail][0] = (short)sx; queue[tail++][1] = (short)sy;
	while (head < tail) {
		const int cx = queue[head][0], cy = queue[head++][1];
		n++;
		for (int d = 0; d < 4; d++) {
			const int nx = cx + (d == 2) - (d == 3), ny = cy + (d == 1) - (d == 0);
			if (nx < 0 || ny < 0 || nx >= SCAN_W || ny >= SCAN_H || seen[ny][nx] || !fits(g, cell, (float)(nx * 4), (float)(ny * 4))) continue;
			seen[ny][nx] = 1; queue[tail][0] = (short)nx; queue[tail++][1] = (short)ny;
		}
	}
	return n;
}

/* Walks a copy of the game across a seam from (x, y) of `cell` towards `dir` and says which screen Link ends on (-1 when he stays). */
static int cross(const Game *g, int cell, float x, float y, int dir)
{
	static Game w;
	w = *g;
	w.room = cell; w.p.x = x; w.p.y = y; w.p.dir = dir;
	for (int i = 0; i < 150 && !w.trans.active && w.room == cell; i++) step(&w, dir == DIR_UP ? IN_UP : IN_DOWN, 0);
	for (int i = 0; i < 200 && w.trans.active; i++) step(&w, 0, 0);
	return w.room == cell ? -1 : w.room;
}

/* Walks a new game from the start screen up, through the seams, to the castle's screen: the way Link can really go. */
static bool go_north(Game *g)
{
	static unsigned char seen[SCAN_H][SCAN_W];
	for (int cell = OUTSIDE_START_CELL; cell > 0; cell--) {
		memset(seen, 0, sizeof seen);
		float tx = -1, ty = -1;
		flood(g, cell, cell == OUTSIDE_START_CELL ? (float)OUTSIDE_START_X : g->p.x, cell == OUTSIDE_START_CELL ? (float)OUTSIDE_START_Y : g->p.y, seen);
		for (int y = 0; y < SCAN_H && tx < 0; y++)
			for (int x = 0; x < SCAN_W && tx < 0; x++)
				if (seen[y][x] && y * 4 <= 24 && y * 4 >= 12 && cross(g, cell, (float)(x * 4), (float)(y * 4), DIR_UP) == cell - 1) { tx = (float)(x * 4); ty = (float)(y * 4); }
		if (tx < 0) return false;
		g->room = cell; g->p.x = tx; g->p.y = ty; g->p.dir = DIR_UP;
		run(g, IN_UP, 40);
		for (int i = 0; i < 200 && g->trans.active; i++) step(g, 0, 0);
		if (g->room != cell - 1) return false;
	}
	run(g, 0, 60); /* the walk out of the seam ends */
	return !g->trans.active;
}

static int bomb_pickups(const Game *g)
{
	int n = 0;
	for (int i = 0; i < MAX_PICKUPS; i++) n += g->pickups[i].alive && g->pickups[i].kind == PICK_BOMBS;
	return n;
}

static void outside_start_cases(void)
{
	static Game g;
	static unsigned char seen[SCAN_H][SCAN_W];
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(g.outside && g.level == 0 && g.room == OUTSIDE_START_CELL && g.p.hp == START_HP && g.p.maxhp == START_HP && g.stats[GS_PLAYED] == 1);
	CHECK(game_player_free(&g, g.p.x, g.p.y) && !g.door_open && !g.won && !g.tent);
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) CHECK(g.bush_alive[i]);
	for (int i = 0; i < MAX_ENEMIES; i++) CHECK(!g.enemies[i].alive);
	/* the start is the original's: the walk ends at the South room's (128, 468), on a screen of open ground, and nothing traps Link there */
	CHECK(OUTSIDE_START_X == 128 && OUTSIDE_START_Y + LINK_ORIGIN_Y + 264 == 468 && OUTSIDE_START_CELL == 3);
	CHECK(flood(&g, OUTSIDE_START_CELL, OUTSIDE_START_X, OUTSIDE_START_Y, seen) > 1000);
	/* oIntro's wall: the original lets Link walk down only to where the camera's 212th line is, and tells him so once the point under
	   his feet is inside it, which is two pixels before his box stops */
	g.p.x = OUTSIDE_START_X; g.p.y = OUTSIDE_START_Y; g.p.dir = DIR_DOWN;
	run(&g, IN_DOWN, 80);
	CHECK(g.outside && g.room == OUTSIDE_START_CELL && g.p.y > OUTSIDE_START_Y + 8 && g.p.y + 8 >= 220 && g.p.y + 6 <= 220);
	CHECK(g.dlg.active && g.entrance_told && strncmp(g.dlg.lines[0], "Where are you going?", 20) == 0);
	g.dlg.active = false;
	run(&g, IN_DOWN, 20);
	CHECK(!g.dlg.active && g.p.y + 6 <= 220 && g.p.y + 6 > 218);
	/* it does not repeat while Link leans on the wall, and speaks again after he has stepped away from it */
	run(&g, IN_UP, 12);
	CHECK(!g.entrance_told && !g.dlg.active);
	run(&g, IN_DOWN, 40);
	CHECK(g.dlg.active && g.entrance_told);
	/* the screens meet along the seams, and only where Link's box fits on both sides of one */
	begin_ready(&g, BONUS_NONE, 0, 123);
	for (int seam = 1; seam < OUTSIDE_CELLS; seam++) {
		const int below = seam, above = seam - 1;
		int up = 0, down = 0, shut = 0;
		for (int x = 8; x <= ROOM_W - 8; x += 2) {
			if (fits(&g, below, (float)x, 20) && cross(&g, below, (float)x, 20, DIR_UP) == above) up++;
			if (fits(&g, above, (float)x, OUTSIDE_VIEW_H - 20) && cross(&g, above, (float)x, OUTSIDE_VIEW_H - 20, DIR_DOWN) == below) down++;
			if (fits(&g, below, (float)x, 112) && cross(&g, below, (float)x, 112, DIR_UP) == -1) shut++;
		}
		CHECK(up >= 1 && down >= 1 && shut >= 1);
	}
	/* and the way north: from the start, through the three seams, on to the castle's screen */
	begin_ready(&g, BONUS_NONE, 0, 123);
	g.bush_alive[0] = true;
	CHECK(go_north(&g) && g.outside && g.level == 0 && g.room == 0);
	/* the 16-pixel Frog wall at (112, 204) blocks the way, and the castle wall is shut to Link until the gate bursts */
	CHECK(fits(&g, 0, 100, 218) && !fits(&g, 0, 120, 212) && !fits(&g, 0, 168, 20));
	memset(seen, 0, sizeof seen);
	flood(&g, 0, g.p.x, g.p.y, seen);
	CHECK(!seen[20 / 4][168 / 4] && !seen[100 / 4][168 / 4]);
	/* once the bushes are cut and the gate is open, Link can reach the opening in the castle wall, 16 pixels wide, and no other point of the wall (Link's box is 16 wide, so only one x fits) */
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	g.door_open = true;
	memset(seen, 0, sizeof seen);
	flood(&g, 0, g.p.x, g.p.y, seen);
	CHECK(seen[20 / 4][168 / 4] && seen[12 / 4][168 / 4] && !seen[12 / 4][164 / 4] && !seen[12 / 4][172 / 4] && !seen[12 / 4][24 / 4]);
	/* with something in his hands the gate's own wall still blocks him */
	g.p.carry = true;
	CHECK(!fits(&g, 0, 168, 52) && fits(&g, 0, 168, 76));
	g.p.carry = false;
}

/* oFrog: the Frog stands at the foot of the castle's screen, answers an A press from beside it and reads its six lines in turn. */
static void frog_cases(void)
{
	static Game g;
	static const char *const TEXT[] = { "Ribbit, ribbit", "You can light up", "You can run", "Lighting certain", "Some walls", "What, you want more?" };
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(go_north(&g) && g.room == OUTSIDE_FROG.cell && g.frog_line == 0);
	/* too far away, or facing another way: nothing to answer */
	g.p.x = 60; g.p.y = 206; g.p.dir = DIR_RIGHT;
	step(&g, 0, IN_ACTION); step(&g, 0, 0);
	CHECK(!g.dlg.active);
	g.p.x = 104; g.p.y = 206;
	for (int d = 0; d < 4; d++) {
		if (d == DIR_RIGHT) continue;
		g.p.dir = d;
		step(&g, 0, IN_ACTION); step(&g, 0, 0);
		CHECK(!g.dlg.active);
	}
	/* from his left, with the Frog's wall against his box, the probe 5 pixels past Link's mask lands on it. The canopy above and the screen's
	   edge below shut the other sides; the original also reaches it from the strip under the screen, which the port's cell leaves out. */
	CHECK(game_player_free(&g, 104, 206) && !game_player_free(&g, 106, 206));
	g.p.dir = DIR_RIGHT;
	for (int i = 0; i < 7; i++) {
		g.dlg.active = false;
		step(&g, 0, IN_ACTION); step(&g, 0, 0);
		const char *want = TEXT[i % 6];
		CHECK(g.dlg.active && strncmp(g.dlg.lines[0], want, strlen(want)) == 0 && g.frog_line == (i + 1) % 6);
	}
	/* a new run starts the sentences over */
	g.dlg.active = false;
	game_restart_outside(&g);
	CHECK(g.frog_line == 0 && !g.entrance_told);
}

/* Lighting_GetRoomStatus: the way to the castle is lit by day and, under Pitch Black, dark but for Link's own light. */
static void outside_dark_cases(void)
{
	static Game g;
	static LightSet ls;
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(!game_room_dark(&g) && game_lights(&g, &ls) == 0);
	begin_ready(&g, BONUS_NONE, CH_DARK, 123);
	CHECK(g.outside && game_room_dark(&g) && game_cell_dark(&g, 0, 0));
	const int n = game_lights(&g, &ls);
	CHECK(n == 1 && fabsf(ls.l[0].x - g.p.x) < 0.01f && fabsf(ls.l[0].y - (g.p.y + LINK_ORIGIN_Y - 6)) < 0.01f && ls.l[0].radius > 1.39f && ls.l[0].radius < 1.6f);
	/* the Lamp widens it */
	g.p.items |= ITEM_LAMP;
	game_lights(&g, &ls);
	CHECK(ls.l[0].radius > 2.19f);
	g.p.items &= ~ITEM_LAMP;
	/* across a seam the old screen keeps a light where Link's falls on it */
	CHECK(go_north(&g) && game_room_dark(&g));
	/* with the intro still running the light is already there, unlike in a dungeon where Link walks out of the black */
	game_begin(&g, BONUS_NONE, CH_DARK, 123);
	CHECK(g.intro > 0 && game_lights(&g, &ls) == 1);
}

/* oIntro: Link starts 40 pixels low, walks up for 40 ticks with the controls taken away, and the black fades out in 14. */
static void intro_cases(void)
{
	static Game g;
	game_begin(&g, BONUS_NONE, 0, 123);
	CHECK(g.intro == INTRO_WALK && g.fade == 1.0f && g.p.x == OUTSIDE_START_X && g.p.y == OUTSIDE_START_Y + INTRO_DIST && g.name_show && g.name_alpha == -3);
	step(&g, IN_DOWN | IN_LEFT, IN_SWORD);
	CHECK(g.p.x == OUTSIDE_START_X && g.p.y == OUTSIDE_START_Y + INTRO_DIST - 1.5f && g.p.dir == DIR_UP && g.p.swing == 0);
	int fade_end = 0;
	for (int i = 2; i <= INTRO_WALK; i++) {
		step(&g, 0, 0);
		if (!fade_end && g.fade == 0) fade_end = i;
	}
	CHECK(fade_end == 14 && g.intro == 0 && g.p.x == OUTSIDE_START_X && g.p.y == OUTSIDE_START_Y);
	/* the name is hidden until the alpha has climbed from -3 to 0, is fully shown at 80 ticks, holds 120, then fades out */
	int shown = 0, full = 0, hidden = 0;
	for (int i = INTRO_WALK + 1; i < 400; i++) {
		step(&g, 0, 0);
		if (!shown && g.name_alpha > 0) shown = i;
		if (!full && g.name_alpha >= 1) full = i;
		if (full && !hidden && !g.name_show) hidden = i;
	}
	CHECK(shown >= 60 && shown <= 62 && full >= 80 && full <= 82 && hidden > full + 130 && hidden < full + 150);
	CHECK(!strcmp(game_level_name(0), "Destroy Agahnim") && !strcmp(game_level_name(6), "Rebel Village") && !strcmp(game_level_name(13), "Agahnim"));
	CHECK(!game_level_name(14)[0]);
}

/* The rain of oIntro: 0.3 outside; the castle's first level brings it back after the stairs, and deeper stairs fade it out in a second. */
static void rain_cases(void)
{
	static Game g;
	game_begin(&g, BONUS_NONE, 0, 123);
	CHECK(g.rain == RAIN_GAIN && g.rain_goal == RAIN_GAIN);
	for (int i = 0; i < 50; i++) step(&g, 0, 0);
	CHECK(g.rain == RAIN_GAIN);
	CHECK(game_start_level(&g, 1, 7) && g.rain == RAIN_GAIN && g.rain_goal == RAIN_GAIN);
	g.rain = g.rain_goal = 0; /* a run that never passed oIntro, a new cycle for one: no rain to bring back */
	CHECK(game_start_level(&g, 1, 7) && g.rain == 0 && g.rain_goal == 0);
	g.rain = 0.1f;
	CHECK(game_start_level(&g, 1, 7) && g.rain_goal == RAIN_GAIN);
	int ticks = 0;
	while (g.rain < RAIN_GAIN && ++ticks < 100) step(&g, 0, 0);
	CHECK(ticks >= RAIN_RETURN && ticks <= RAIN_RETURN + 1);
	g.rain = RAIN_GAIN;
	CHECK(game_start_level(&g, 2, 9) && g.rain_goal == 0);
	for (ticks = 0; g.rain > 0 && ticks < 200; ticks++) step(&g, 0, 0);
	CHECK(ticks >= RAIN_FADE && ticks <= RAIN_FADE + 1);
	CHECK(game_start_level(&g, 3, 9) && g.rain == 0 && g.rain_goal == 0);
	/* a saved game has not passed oIntro: no rain */
	g.rain = g.rain_goal = RAIN_GAIN;
	game_restore(&g, 2, 5, 0, 0, g.seen);
	CHECK(g.rain == 0 && g.rain_goal == 0);
}

/* oDialogueBox: wraps to 186 pixels, opens a line at a time, scrolls three lines per press, closes on the last page. */
static void dialogue_cases(void)
{
	static Dialogue d;
	dialogue_open(&d, NO_MORE_BOMBS_TEXT);
	char joined[512] = "";
	for (int i = 0; i < d.count; i++) {
		CHECK(dialogue_text_width(d.lines[i]) < DLG_TEXT_W);
		strcat(joined, i ? " " : ""); strcat(joined, d.lines[i]);
	}
	CHECK(!strcmp(joined, NO_MORE_BOMBS_TEXT) && d.count > 3);
	CHECK(d.active && d.height == 0 && d.left == d.count);
	/* three lines open one at a time with Sound_Text, 5 ticks apart, then Sound_TextDone */
	dialogue_step(&d, false);
	CHECK(d.height == 16 && d.events == DLG_EV_TEXT);
	int ticks = 0;
	while (d.height < DLG_SURFACE_H && ++ticks < 40) dialogue_step(&d, false);
	CHECK(d.height == 48 && d.events == (DLG_EV_TEXT | DLG_EV_DONE) && ticks == 10 && d.status == DLG_WAIT);
	/* with more than three lines left a press scrolls 48 pixels in six steps of 8, then waits for the next */
	dialogue_step(&d, false);
	CHECK(d.status == DLG_WAIT && d.y == 0 && d.events == 0);
	const int count = d.count;
	int pages = 0;
	while (d.left > 3 && pages < 8) {
		dialogue_step(&d, true);
		CHECK(d.status == DLG_SCROLL);
		int guard = 0;
		while (d.status != DLG_WAIT && guard++ < 100) dialogue_step(&d, false);
		CHECK(guard == 26 && d.y == -48 * (pages + 1) && d.events == (DLG_EV_TEXT | DLG_EV_DONE) + 0);
		pages++;
	}
	CHECK(pages >= 1 && d.left == count - 3 * pages && d.left <= 3);
	/* the last page closes on the press, a step later; the world is frozen until then */
	dialogue_step(&d, false);
	CHECK(d.active);
	dialogue_step(&d, true);
	CHECK(d.active && d.status == DLG_CLOSING);
	dialogue_step(&d, false);
	CHECK(!d.active);
	/* explicit line breaks and a title */
	dialogue_open(&d, "One\\Two\\Three");
	CHECK(d.count == 3 && !strcmp(d.lines[1], "Two"));
	dialogue_open(&d, "Title^A short line.");
	CHECK(d.count == 2 && !strcmp(d.lines[0], "Title") && !strcmp(d.lines[1], "A short line."));
	/* the game stops while a box is open and shows it once the gate cannot be opened any more */
	static Game g;
	begin_ready(&g, BONUS_NONE, 0, 123);
	g.intro = 0;
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	step(&g, 0, 0);
	CHECK(g.dlg.active);
	const float x = g.p.x;
	for (int i = 0; i < 20; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.p.x == x && (g.events & EV_TEXT));
	for (int i = 0; i < 400 && g.dlg.active; i++) step(&g, 0, (i % 60 == 0) ? IN_SWORD : 0);
	CHECK(!g.dlg.active);
	step(&g, IN_RIGHT, 0);
	CHECK(g.p.x > x);
}

static void outside_bush_cases(void)
{
	static Game g;
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(go_north(&g));
	for (int i = 0; i < MAX_ENEMIES; i++) CHECK(!g.enemies[i].alive);
	/* the sword cuts the bush in front of Link; the marked ones hold bombs */
	g.p.x = 88; g.p.y = 108; g.p.dir = DIR_UP; g.events = 0;
	CHECK(game_player_free(&g, g.p.x, g.p.y) && game_wall(&g, 90, 90));
	CHECK(OUTSIDE_BUSHES[9].bombs == 1 && g.bush_alive[9]);
	step(&g, 0, IN_SWORD);
	CHECK(!g.bush_alive[9] && (g.events & EV_BREAK) && !game_wall(&g, 90, 90) && bomb_pickups(&g) == 1);
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) CHECK(g.bush_alive[i] == (i != 9));
	for (int i = 0; i < MAX_PICKUPS; i++)
		if (g.pickups[i].alive && g.pickups[i].kind == PICK_BOMBS) { g.p.x = g.pickups[i].x; g.p.y = g.pickups[i].y; }
	step(&g, 0, 0);
	CHECK(g.p.bombs > 0 && bomb_pickups(&g) == 0);
	/* an unmarked bush is cut as well */
	g.p.x = 120; g.p.y = 108; g.p.dir = DIR_UP;
	CHECK(g.bush_alive[11] && OUTSIDE_BUSHES[11].bombs == 0);
	run(&g, 0, 30);
	step(&g, 0, IN_SWORD);
	CHECK(!g.bush_alive[11]);
	/* a blast cuts the bushes it touches, and only on its own screen */
	g.bombs[0] = (Bomb){ .x = 80, .y = 72, .fuse = 1, .alive = true };
	g.p.x = 40; g.p.y = 150;
	step(&g, 0, 0);
	CHECK(!g.bush_alive[0] && !g.bush_alive[8] && g.bush_alive[7] && !g.door_open);
	/* BlastRadius_PickupObjs is 32 pixels from the bush's box: 31 cuts it, 33 leaves it */
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = true;
	g.bombs[0] = (Bomb){ .x = 184 + 8, .y = 64 - 31, .fuse = 1, .alive = true };
	step(&g, 0, 0);
	CHECK(!g.bush_alive[7]);
	g.bush_alive[7] = true;
	g.bombs[0] = (Bomb){ .x = 184 + 8, .y = 64 - 33, .fuse = 1, .alive = true };
	step(&g, 0, 0);
	CHECK(g.bush_alive[7]);
	/* an arrow, the boomerang and the hookshot cut a bush and carry on; none of them is stopped by it */
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = true;
	g.p.x = 40; g.p.y = 150; g.p.hurt = 1000;
	g.arrows[0] = (Arrow){ 90, 60, 0, 4, 60, true, false };
	for (int i = 0; i < 4; i++) step(&g, 0, 0);
	CHECK(!g.bush_alive[1] && g.arrows[0].alive && g.arrows[0].y > 70);
	g.boomerang = (Boomerang){ 150, 90, DIR_UP, 0, true, false };
	for (int i = 0; i < 6; i++) step(&g, 0, 0);
	CHECK(!g.bush_alive[13] && !g.boomerang.back && g.boomerang.alive && g.boomerang.y < 80);
	g.boomerang.alive = false;
	g.hook = (Hook){ 184, 92, DIR_UP, 0, HOOK_OUT };
	for (int i = 0; i < 2; i++) step(&g, 0, 0);
	/* the bush opens under the hook, which keeps flying (it only turns back on the drop it grabs) */
	CHECK(!g.bush_alive[7] && g.hook.mode == HOOK_OUT);
}

static void outside_gate_cases(void)
{
	static Game g;
	begin_ready(&g, BONUS_RUPEES, CH_TOUGH, 123);
	CHECK(go_north(&g));
	/* the gate is shut: nothing walks through the castle wall */
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	g.no_bombs_told = true;
	g.p.x = 168; g.p.y = 100; g.p.dir = DIR_UP;
	run(&g, IN_UP, 120);
	CHECK(g.outside && g.room == 0 && g.p.y >= 40);
	/* a bomb beside the castle does nothing to it */
	g.bombs[0] = (Bomb){ .x = 40, .y = 150, .fuse = 1, .alive = true };
	g.p.x = 168; g.p.y = 130;
	step(&g, 0, 0);
	CHECK(!g.door_open);
	/* one on the gate bursts it, and cuts the bushes in front */
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = true;
	g.bombs[1] = (Bomb){ .x = 168, .y = 52, .fuse = 1, .alive = true };
	g.p.x = 168; g.p.y = 150; g.events = 0;
	step(&g, 0, 0);
	CHECK(g.door_open && (g.events & EV_SECRET) && g.door_time >= 0);
	CHECK(!g.bush_alive[5] && !g.bush_alive[6] && !g.bush_alive[13] && !g.bush_alive[14]);
	run(&g, 0, 30);
	CHECK(g.door_time >= 30);
	/* through it, Link enters the first dungeon with what he carried */
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	const int hp = g.p.hp = g.p.maxhp;
	g.p.x = 168; g.p.y = 100; g.p.dir = DIR_UP; g.events = 0;
	run(&g, IN_UP, 120);
	CHECK(!g.outside && g.level == 1 && g.p.hp == hp && g.p.rupees >= 100 && (g.events & EV_STAIRS));
	CHECK(g.challenges == CH_TOUGH && g.bonus == BONUS_RUPEES && g.stats[GS_PLAYED] == 1 && game_player_free(&g, g.p.x, g.p.y));

	/* with no bombs left anywhere, the original tells Link he is stuck, once */
	begin_ready(&g, BONUS_NONE, 0, 123);
	g.intro = 0;
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	step(&g, 0, 0);
	CHECK(g.dlg.active && g.no_bombs_told);
	g.dlg.active = false;
	step(&g, 0, 0);
	CHECK(!g.dlg.active);
	/* a bush still standing, a bomb on the ground, a bomb in the bag or a lit fuse each keep him from it */
	for (int k = 0; k < 4; k++) {
		begin_ready(&g, BONUS_NONE, 0, 123);
		g.intro = 0;
		for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = k == 0 && i == 4;
		if (k == 1) game_spawn_pickup(&g, 40, 150, PICK_BOMBS, 3);
		if (k == 2) g.p.bombs = 1;
		if (k == 3) g.bombs[0] = (Bomb){ .x = 40, .y = 150, .fuse = 500, .alive = true };
		step(&g, 0, 0);
		CHECK(!g.dlg.active && !g.no_bombs_told);
	}
	/* a bomb placed with the item button counts down, goes off and spends the stock */
	begin_ready(&g, BONUS_NONE, 0, 123);
	g.p.bombs = 2; g.p.sel = USE_BOMB;
	g.p.x = 88; g.p.y = 190; g.p.dir = DIR_UP;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.bombs == 1 && (g.events & EV_BOMB_DROP) && g.bombs[0].alive);
}

/* The gate's own numbers: the circle that bursts it, and the 16-pixel opening Link slides into. */
static void outside_gate_width_cases(void)
{
	static Game g;
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(go_north(&g));
	g.p.x = 40; g.p.y = 150; g.p.hurt = 1000;
	/* BlastRadius_Doors is 16 pixels from the box (152, 40, 32 x 24): 17 below it misses, 15 bursts it */
	g.bombs[0] = (Bomb){ .x = 168, .y = 64 + 17, .fuse = 1, .alive = true };
	step(&g, 0, 0);
	CHECK(!g.door_open);
	g.bombs[0] = (Bomb){ .x = 168, .y = 64 + 15, .fuse = 1, .alive = true };
	step(&g, 0, 0);
	CHECK(g.door_open);
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	CHECK(!game_wall(&g, 160, 40) && !game_wall(&g, 175, 40) && game_wall(&g, 159, 40) && game_wall(&g, 176, 40));
	/* as wide as Link himself: he slides into it from either side and goes through */
	for (int k = 0; k < 2; k++) {
		begin_ready(&g, BONUS_NONE, 0, 123);
		CHECK(go_north(&g));
		for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
		g.door_open = true;
		g.p.x = k ? 163 : 173; g.p.y = 110; g.p.dir = DIR_UP;
		run(&g, IN_UP, 160);
		CHECK(!g.outside && g.level == 1);
	}
}

static void swordless_cases(void)
{
	static Game g, restored;
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(go_north(&g));
	Ui ui; ui_init(&ui, 0); ui.screen = SCR_QUEST; ui.cursor = 7;
	ui_step(&ui, &g, UI_OK);
	CHECK(g.sword_left && !g.swordless && g.p.sword == -1 && game_attack(&g.p) == 0);
	ui_step(&ui, &g, UI_OK); CHECK(!g.sword_left && g.p.sword == 0 && game_attack(&g.p) == 1);
	ui_step(&ui, &g, UI_OK);
	g.door_open = true;
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) g.bush_alive[i] = false;
	g.p.x = 168; g.p.y = 110;
	for (int i = 0; i < 160 && !g.dlg.active; i++) step(&g, IN_UP, 0);
	CHECK(g.swordless && g.outside && g.dlg.active);
	g.dlg.active = false;
	for (int i = 0; i < 160 && g.outside; i++) step(&g, IN_UP, 0);
	CHECK(g.level == 1 && g.swordless && game_equipment_blocked(&g, GOT_SWORD));
	quiet(&g); g.auto_t = 0;
	step(&g, 0, IN_SWORD);
	CHECK(!g.p.swing);
	const char *path = "/tmp/doi43-swordless.bin";
	CHECK(save_write(&g, path));
	game_init(&restored);
	CHECK(save_read(&restored, path) && restored.swordless && restored.sword_left && restored.p.sword == -1);
	remove(path);
}

/* Stand opposite the actual character, which may roam inside its cell. */
static void face_prisoner(Game *g,int n)
{
	const PrisonJail *j=&g->jails[n];
	g->cx=j->cell%DUN_GRID;g->cy=j->cell/DUN_GRID;game_rebuild(g);
	g->p.x=j->rect.x+j->walk_x;g->p.y=j->rect.y+50;
	g->p.dir=DIR_UP;g->p.lower_floor=j->lower;g->auto_t=0;
	g->p.state=PS_FREE;g->p.carry=false;g->p.swing=0;g->p.bounce=g->p.hurt=0;g->p.kx=g->p.ky=0;
	for(int i=0;i<MAX_ENEMIES;i++)g->enemies[i].alive=false;
	g->stair_dir=g->fall_timer=0;g->trans.active=false;
	g->dlg.active=g->quest_offer=false;g->quest_phase=0;
}

static void prisoner_variants_cases(void)
{
	static Game g,h;
	unsigned found=0,types=0;int max_cells=0,multi=0;
	for(unsigned seed=1;seed<=240;seed++){
		game_init(&g);CHECK(game_start_level(&g,3,seed));
		CHECK(g.njails<MAX_PRISON_JAILS);
		if(g.njails>max_cells)max_cells=g.njails;
		unsigned ids=0;
		for(int n=0;n<g.njails;n++){
			PrisonJail *j=&g.jails[n];types|=1u<<j->type;
			for(int k=0;k<n;k++)if(g.jails[k].cell==j->cell)multi++;
			if(j->type)continue;
			const int id=j->id;
			if(id<11){CHECK(!(ids&(1u<<id)));ids|=1u<<id;}
			if(found&(1u<<id))continue;
			face_prisoner(&g,n);
			if(g.p.x<0 || g.p.x>=ROOM_W || g.p.y<0 || g.p.y>=ROOM_H || !game_player_free(&g,g.p.x,g.p.y))continue;
			if(id==9)g.prisoner_fortunes=PRISONER_FORTUNE_MASK^(1u<<5);
			step(&g,0,IN_ACTION);
			if(!(g.dlg.active && g.prison_talking>0 && prison_can_talk(&g,g.prison_talking-1)))
				printf("Talk diagnostic seed=%u n=%d id=%d chosen=%u dlg=%d p=(%.2f,%.2f) dir=%d floor=%d/%d can=%d state=%d stair=%d\\n",seed,n,id,g.prison_talking,g.dlg.active,g.p.x,g.p.y,g.p.dir,g.p.lower_floor,j->lower,prison_can_talk(&g,n),g.p.state,g.stair_dir);
			CHECK(g.dlg.active && g.prison_talking>0 && prison_can_talk(&g,g.prison_talking-1));
			if(g.prison_talking!=n+1){g.dlg.active=false;g.quest_phase=0;continue;}
			found|=1u<<id;
			g.dlg.active=false;g.quest_phase=0;
			if(id==9){
				const char *path="/tmp/doi48-prisoner.bin";
				CHECK(g.prisoner_fortunes==PRISONER_FORTUNE_MASK);
				CHECK(j->line==1 && save_write(&g,path));
				game_init(&h);CHECK(save_read(&h,path) && h.jails[n].id==9 && h.jails[n].line==1);
				CHECK(h.jails[n].walk_x==j->walk_x && h.jails[n].rng==j->rng);
				remove(path);j->line=0;
				step(&g,0,IN_ACTION);
				CHECK(g.prisoner_fortunes && !(g.prisoner_fortunes&(g.prisoner_fortunes-1u)));
				g.dlg.active=false;
			}
		}
	}
	printf("Prison: ids=%04x types=%x maximum=%d multiple-cells=%d (240 seeds)\n",found,types,max_cells,multi);
	CHECK(found==0x3fff && types==7 && multi>0);
}

static void prison_mechanics_cases(void)
{
	static Game g;
	game_init(&g);g.outside=false;g.tent=false;g.level=3;g.cx=g.cy=0;g.dun.map[0][0]=0;quiet(&g);
	g.njails=1;
	PrisonJail *j=&g.jails[0];
	*j=(PrisonJail){.rect={32,64,192,64,RT_JAIL_EMPTY},.cell=0,.room=0,.type=2,.id=255,.dir=1,.rng=1,.timer=100,.walk_x=80};
	CHECK(prison_wall(&g,128,92,false) && !prison_wall(&g,128,92,true));
	CHECK(prison_wall(&g,100,92,false) && prison_wall(&g,156,92,false));
	g.p.x=128;g.p.y=106;g.p.dir=DIR_UP;g.p.keys=0;
	CHECK(prison_unlock(&g) && !j->opened && !j->unlock_ticks);
	g.p.keys=2;CHECK(prison_unlock(&g) && g.p.keys==1 && j->unlock_ticks==6);
	CHECK(!prison_unlock(&g) && g.p.keys==1);
	for(int i=0;i<5;i++){prison_step(&g);CHECK(!j->opened && prison_wall(&g,128,92,false));}
	prison_step(&g);CHECK(j->opened && !prison_wall(&g,128,92,false));
	CHECK(prison_wall(&g,100,92,false) && prison_wall(&g,156,92,false));
	j->opened=0;g.p.items|=ITEM_MASTER_KEY;CHECK(prison_unlock(&g) && g.p.keys==1);
	j->type=1;j->unlock_ticks=0;CHECK(!prison_wall(&g,128,92,false) && !prison_unlock(&g));
	j->type=0;j->id=2;
	const float x=j->walk_x;
	prison_step(&g);CHECK(j->walk_x==x+.25f);
	g.dlg.active=true;g.prison_talking=1;
	prison_step(&g);CHECK(j->walk_x==x+.25f && !j->frame);
	g.dlg.active=false;j->walk_x=160;j->dir=1;
	prison_step(&g);CHECK(j->dir==-1 && j->walk_x==160);
	j->id=3;j->timer=1;j->frame=0;j->image=0;
	prison_step(&g);CHECK(j->frame>=1 && j->frame<=2 && j->walk_x==160);
	g.cx=1;g.dun.map[0][1]=0;j->rect.w=320;
	RtRect projected;CHECK(prison_rect(&g,0,&projected) && projected.x==-224 && projected.w==320);
	g.cx=0;j->rect.w=192;j->id=1;j->line=0;j->walk_x=80;j->image=0;j->dir=1;j->timer=100;
	g.p.x=112;g.p.y=114;g.p.dir=DIR_UP;g.p.rupees=0;
	for(int k=0;k<3;k++){step(&g,0,IN_ACTION);CHECK(g.dlg.active);g.dlg.status=DLG_CLOSING;step(&g,0,0);}
	CHECK((j->line&128) && (g.p.rupees==60 || g.p.rupees==75 || g.p.rupees==80));
	const int rupees=g.p.rupees;
	for(int k=0;k<5;k++){step(&g,0,IN_ACTION);g.dlg.status=DLG_CLOSING;step(&g,0,0);}
	CHECK(g.p.rupees==rupees);
}

static void death_cases(void)
{
	static Game g;
	begin_ready(&g, BONUS_SHIELD, CH_TOUGH, 5);
	CHECK(go_north(&g));
	g.p.x = 88; g.p.y = 108; g.p.dir = DIR_UP;
	step(&g, 0, IN_SWORD);
	CHECK(!g.bush_alive[9]);
	g.p.rupees = 40; g.p.bombs = 2; g.door_open = true; g.events = 0;
	g.p.hp = 1;
	CHECK(game_link_hit(&g, 0, 0, 1.0f, 10, 1.0f));
	CHECK(g.outside && g.level == 0 && g.room != OUTSIDE_START_CELL && g.p.hp == 0 && !g.bush_alive[9] && g.door_open);
	CHECK(g.stats[GS_DEATHS] == 1 && (g.events & EV_DIE) && !g.won);
	const uint32_t ticks = g.play_ticks;
	const float x = g.p.x, y = g.p.y;
	Ui u; ui_init(&u, 0); u.screen = SCR_PLAY;
	while (g.death_tick < DEATH_MENU_TICK) {
		CHECK(ui_step(&u, &g, UI_START | UI_SELECT) == ACT_NONE && u.screen == SCR_PLAY);
		step(&g, IN_DOWN | IN_LEFT, IN_ACTION | IN_SWORD);
	}
	CHECK(g.play_ticks == ticks && g.p.x == x && g.p.y == y && g.stats[GS_DEATHS] == 1);
	CHECK(ui_step(&u, &g, 0) == ACT_NONE && u.screen == SCR_GAME_OVER);
	CHECK(ui_step(&u, &g, UI_DOWN) == ACT_NONE && u.cursor == DEATH_TITLE);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_TO_TITLE && u.screen == SCR_TITLE);
	u.screen = SCR_PLAY; ui_step(&u, &g, 0);
	CHECK(ui_step(&u, &g, UI_UP) == ACT_NONE && u.cursor == DEATH_QUIT);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_QUIT);
	CHECK(ui_step(&u, &g, UI_DOWN) == ACT_NONE && u.cursor == DEATH_NEW);
	CHECK(ui_step(&u, &g, UI_OK) == ACT_RESTART_AFTER_DEATH && u.screen == SCR_PLAY);
	game_begin(&g, BONUS_SHIELD, CH_TOUGH, 11);
	CHECK(g.outside && !g.death_tick && g.p.hp == g.p.maxhp && g.p.rupees == 0 && g.p.bombs == 0 &&
	      g.p.shield == 1 && g.challenges == CH_TOUGH);
}

static void bonus_cases(void)
{
	static Game g;
	for (int b = 0; b < BONUS_COUNT; b++) {
		begin_ready(&g, b, 0, 9);
		CHECK(g.bonus == b);
		CHECK(g.p.rupees == (b == BONUS_RUPEES ? 100 : 0));
		CHECK(g.p.maxhp == START_HP + (b == BONUS_HEALTH ? HP_HEART : 0) && g.p.hp == g.p.maxhp);
		CHECK(g.p.shield == (b == BONUS_SHIELD ? 1 : 0));
		CHECK((g.p.rod_owned == 1 && g.p.rod_charges[0] == 16) == (b == BONUS_ROD) && g.p.magic == 0);
		CHECK(g.p.orbs[0] == (b == BONUS_ORBS ? 10 : 0));
		CHECK(g.p.antidotes == (b == BONUS_POTION ? 1 : 0) && g.p.potions == 0);
		CHECK(g.p.bag == 0 && g.p.extra_start_slots == (b == BONUS_BAG));
		CHECK(g.p.bombs == 0 && g.p.keys == 0 && g.p.items == 0);
	}
	/* what the menu cannot name falls back to nothing, and stray challenge bits are dropped */
	begin_ready(&g, BONUS_COUNT, 255, 9);
	CHECK(g.bonus == BONUS_NONE && g.challenges == CH_ALL);
	begin_ready(&g, -3, 0, 9);
	CHECK(g.bonus == BONUS_NONE);
	/* a heart container is a bonus only when the challenge leaves room for it */
	begin_ready(&g, BONUS_HEALTH, CH_LOW_HEALTH, 9);
	CHECK(g.p.maxhp == START_HP + HP_HEART && game_max_hp(&g) == 5 * HP_HEART);
}

static void challenge_cases(void)
{
	static Game g, h;
	begin_ready(&g, BONUS_NONE, 0, 1);
	CHECK(game_max_hp(&g) == 16 * HP_HEART);
	for (int i = 0; i < 16; i++) CHECK(game_energy_index(&g, i) == i);
	begin_ready(&g, BONUS_NONE, CH_LOW_HEALTH, 1);
	CHECK(game_max_hp(&g) == 5 * HP_HEART);
	/* a container beyond the fifth is refused, even when a pickup offers it */
	g.p.maxhp = g.p.hp = 5 * HP_HEART;
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_CONTAINER, 1);
	step(&g, 0, 0);
	CHECK(g.p.maxhp == 5 * HP_HEART);
	/* Tough Enemies: one index tougher up to 13, and every hit 1.5 times as heavy */
	begin_ready(&g, BONUS_NONE, CH_TOUGH, 1);
	for (int i = 0; i < 13; i++) CHECK(game_energy_index(&g, i) == i + 1);
	CHECK(game_energy_index(&g, 13) == 13 && game_energy_index(&g, 14) == 14);
	begin_ready(&h, BONUS_NONE, 0, 1);
	g.p.hp = g.p.maxhp = h.p.hp = h.p.maxhp = 12 * HP_HEART;
	CHECK(!game_link_hit(&g, 0, 0, 1.0f, 10, 2.0f) && !game_link_hit(&h, 0, 0, 1.0f, 10, 2.0f));
	const int loss_tough = 12 * HP_HEART - g.p.hp, loss_plain = 12 * HP_HEART - h.p.hp;
	CHECK(loss_plain == combat_link_damage(2.0f, game_defense(&h.p)) && loss_tough == combat_link_damage(3.0f, game_defense(&g.p)) && loss_tough > loss_plain);
	/* the other challenges only mark the run */
	begin_ready(&g, BONUS_NONE, CH_NO_MAP | CH_DARK | CH_TINY_INVENTORY | CH_CURSES, 1);
	CHECK(game_max_hp(&g) == 16 * HP_HEART && game_energy_index(&g, 3) == 3);
	/* a low-health save that holds more than five hearts is refused, and the same file without the challenge loads */
	begin_ready(&g, BONUS_NONE, CH_LOW_HEALTH, 1);
	g.p.maxhp = g.p.hp = 6 * HP_HEART;
	remove("/tmp/doi_save_low.bin");
		CHECK(!save_write(&g, "/tmp/doi_save_low.bin"));
	CHECK(!save_read(&h, "/tmp/doi_save_low.bin"));
	g.challenges = 0;
	CHECK(save_write(&g, "/tmp/doi_save_low.bin") && save_read(&h, "/tmp/doi_save_low.bin") && h.p.maxhp == 6 * HP_HEART);
	remove("/tmp/doi_save_low.bin");
}

static int enemies_alive(const Game *g)
{
	int n = 0;
	for (int i = 0; i < MAX_ENEMIES; i++) n += g->enemies[i].alive;
	return n;
}

/* A setup in which every graded option has the given value (the last three at most 1). */
static void flat_setup(Setup *s, int value)
{
	setup_defaults(s);
	for (int i = 0; i < GO_COUNT; i++) s->opt[i] = (uint8_t)(value < setup_values(i) ? value : setup_values(i) - 1);
}

static void begin_setup_ready(Game *g, const Setup *s, uint32_t seed)
{
	game_begin_setup(g, s, seed);
	g->intro = 0; g->fade = 0; g->p.x = 88; g->p.y = 190;
	g->name_show = false;
}

/* The patch's twelve graded challenges: the tables, and what each does to a run. */
/* Use an actual non-start room when exercising generation through game_rebuild. */
static bool select_normal_room(Game *g)
{
	const int sx = g->cx, sy = g->cy;
	for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) {
		if ((x == sx && y == sy) || g->dun.map[y][x] < 0 || dungeon_cell_kind(&g->dun, x, y) != ROOM_NORMAL) continue;
		g->cx = x; g->cy = y; return true;
	}
	return false;
}

static void graded_cases(void)
{
	static Game g, h;
	Setup s;
	uint8_t opt[GO_COUNT];

	/* the tables recovered from NovaOptionValues */
	setup_defaults(&s);
	CHECK(setup_valid(s.opt) && setup_level(s.opt) == 0 && setup_preset_of(s.opt) == PRESET_HERO);
	CHECK(setup_start_hearts(s.opt, false) == 4 && setup_max_hearts(s.opt, false) == 16 && setup_defense_cap(s.opt) == 8);
	CHECK(setup_rupee_cap(s.opt) == 9999 && setup_shop_price(s.opt, 37) == 37 && setup_enemy_scale(s.opt) == 1 && s.opt[GO_DARKNESS] == 0);
	flat_setup(&s, 3);
	CHECK(setup_valid(s.opt) && setup_start_hearts(s.opt, false) == 1 && setup_max_hearts(s.opt, false) == 5 && setup_defense_cap(s.opt) == 2);
	CHECK(setup_rupee_cap(s.opt) == 200 && setup_shop_price(s.opt, 37) == 93 && setup_enemy_scale(s.opt) == 4 && s.opt[GO_DARKNESS] == 3);
	CHECK(setup_level(s.opt) == 9 * 3 + 3);
	s.opt[GO_NO_MAP] = 2;
	CHECK(!setup_valid(s.opt));
	flat_setup(&s, 1);
	CHECK(setup_shop_price(s.opt, 25) == 38 && setup_start_hearts(s.opt, false) == 3 && setup_max_hearts(s.opt, false) == 8 && s.opt[GO_DARKNESS] == 1);
	/* the presets, the level as the sum of the values, and a preset recognised again */
	for (int p = PRESET_HERO; p <= PRESET_MASTER; p++) { setup_preset(opt, p); CHECK(setup_valid(opt) && setup_preset_of(opt) == p); }
	setup_preset(opt, PRESET_SECOND);
	CHECK(setup_level(opt) == 6);
	opt[GO_ENEMIES] = 0;
	CHECK(setup_preset_of(opt) == PRESET_CUSTOM);
	setup_preset(opt, PRESET_MASTER);
	CHECK(setup_level(opt) == 16 && opt[GO_WALLMASTER] == 1);
	/* every option appears on exactly one page */
	int seen[GO_COUNT] = { 0 };
	for (int p = 0; p < SETUP_PAGES; p++) for (int r = 0; r < setup_page_size(p); r++) seen[setup_page_option(p, r)]++;
	for (int i = 0; i < GO_COUNT; i++) CHECK(seen[i] == 1 && setup_name(i)[0] && setup_help(i)[0] && setup_value_name(i, 0)[0] && setup_value_name(i, setup_values(i) - 1)[0]);
	/* Low Health still caps the hearts a run may hold and begin with */
	setup_defaults(&s);
	s.opt[GO_START_HEARTS] = 0;
	CHECK(setup_start_hearts(s.opt, true) == 4 && setup_max_hearts(s.opt, true) == 5);
	s.opt[GO_START_HEARTS] = 3;
	CHECK(setup_start_hearts(s.opt, true) == 1);

	/* Start hearts and Max hearts: a run begins with what the options say, and containers stop at the cap */
	setup_defaults(&s);
	s.opt[GO_START_HEARTS] = 2; s.opt[GO_MAX_HEARTS] = 2; s.character = 5;
	begin_setup_ready(&g, &s, 7);
	CHECK(g.p.hp == 2 * HP_HEART && g.p.maxhp == 2 * HP_HEART && game_max_hp(&g) == 6 * HP_HEART && g.character == 5);
	g.p.maxhp = g.p.hp = 6 * HP_HEART;
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_CONTAINER, 1);
	step(&g, 0, 0);
	CHECK(g.p.maxhp == 6 * HP_HEART);
	/* the old entry point is the default setup, and an invalid option or character is ignored */
	game_begin(&g, BONUS_NONE, 0, 7);
	CHECK(g.p.maxhp == START_HP && g.character == 0 && setup_level(g.opt) == 0);
	setup_defaults(&s);
	s.opt[GO_MAX_RUPEES] = 9; s.character = 99;
	game_begin_setup(&g, &s, 7);
	CHECK(setup_level(g.opt) == 0 && g.character == 0);

	/* Max rupees: pickups, chests and the bonus stop at the cap */
	setup_defaults(&s);
	s.opt[GO_MAX_RUPEES] = 2; s.bonus = BONUS_RUPEES;
	begin_setup_ready(&g, &s, 7);
	CHECK(g.p.rupees == 100 && game_rupee_cap(&g) == 300);
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_RUPEE, 500);
	step(&g, 0, 0);
	CHECK(g.p.rupees == 300);

	/* Max defense: a hit is reduced by at most the cap */
	setup_defaults(&s);
	s.opt[GO_MAX_DEFENSE] = 3;
	begin_setup_ready(&g, &s, 7);
	begin_ready(&h, BONUS_NONE, 0, 7);
	g.p.tunic = h.p.tunic = 3; g.p.shield = h.p.shield = 3; g.p.glove = h.p.glove = 2;
	g.p.hp = g.p.maxhp = h.p.hp = h.p.maxhp = 16 * HP_HEART;
	CHECK(game_defense(&g.p) > 2 && !game_link_hit(&g, 0, 0, 1.0f, 10, 4.0f) && !game_link_hit(&h, 0, 0, 1.0f, 10, 4.0f));
	CHECK(16 * HP_HEART - g.p.hp == combat_link_damage(4.0f, 2) && g.p.hp < h.p.hp);

	/* No map: the toggle and the option both hide it */
	begin_ready(&g, BONUS_NONE, 0, 1);
	CHECK(!game_no_map(&g));
	g.opt[GO_NO_MAP] = 1;
	CHECK(game_no_map(&g));
	begin_ready(&g, BONUS_NONE, CH_NO_MAP, 1);
	CHECK(game_no_map(&g));

	/* Darkness: none in the open air; below ground All dark darkens every room, More some of them, Normal none */
	setup_defaults(&s);
	s.opt[GO_DARKNESS] = 2;
	begin_setup_ready(&g, &s, 5);
	CHECK(!game_room_dark(&g));
	CHECK(game_start_level(&g, 3, 5) && game_room_dark(&g));
	setup_defaults(&s);
	begin_setup_ready(&g, &s, 5);
	CHECK(game_start_level(&g, 3, 5) && !game_room_dark(&g));
	s.opt[GO_DARKNESS] = 1;
	begin_setup_ready(&g, &s, 5);
	int dark = 0;
	for (int seed = 1; seed <= 40; seed++) {
		begin_setup_ready(&g, &s, (uint32_t)seed);
		CHECK(game_start_level(&g, 3, (uint32_t)seed));
		dark += game_room_dark(&g);
	}
	CHECK(dark > 0 && dark < 40);
	begin_ready(&g, BONUS_NONE, CH_DARK, 5);
	CHECK(game_room_dark(&g) && game_start_level(&g, 3, 5) && game_room_dark(&g));

	/* Challenge prices scale the base before rounding and also affect cursed prices. */
	ShopItem a[SHOP_ITEMS], b[SHOP_ITEMS];
	CHECK(enter_kind(&h, ROOM_SHOP, NULL) && game_shop(&h, a));
	game_init(&g); g.opt[GO_SHOP_PRICES] = 3;
	CHECK(game_restore(&g, h.level, h.seed, h.cx, h.cy, h.seen) && game_shop(&g, b));
	const int cell = h.cy * DUN_GRID + h.cx;
	for (int i = 0; i < SHOP_ITEMS; i++) {
		if (a[i].sold) { CHECK(b[i].sold); continue; }
		CHECK(a[i].what == b[i].what && b[i].price % 5 == 0 &&
		    abs(b[i].price * 2 - a[i].price * 5) <= 17 && b[i].price > a[i].price);
		CHECK(g.stock[cell][i].cursed_price >= b[i].price &&
		    abs(g.stock[cell][i].cursed_price * 2 - h.stock[cell][i].cursed_price * 5) <= 17);
	}

	/* Enemies: more of them, up to four times the points; the plain count never passes the usual eight */
	int plain = 0, most = 0, plain_max = 0, most_max = 0;
	for (int seed = 1; seed <= 30; seed++) {
		setup_defaults(&s);
		begin_setup_ready(&g, &s, (uint32_t)seed);
		CHECK(game_start_level(&g, 4, (uint32_t)seed));
		CHECK(select_normal_room(&g));
		game_rebuild(&g);
		plain += enemies_alive(&g); plain_max = enemies_alive(&g) > plain_max ? enemies_alive(&g) : plain_max;
		s.opt[GO_ENEMIES] = 3;
		begin_setup_ready(&g, &s, (uint32_t)seed);
		CHECK(game_start_level(&g, 4, (uint32_t)seed));
		CHECK(select_normal_room(&g));
		game_rebuild(&g);
		most += enemies_alive(&g); most_max = enemies_alive(&g) > most_max ? enemies_alive(&g) : most_max;
	}
	CHECK(plain_max <= ENEMIES_BASE && most_max <= MAX_ENEMIES && most > plain);

	/* The setup survives a save and a load; a save made before the graded challenges loads with them off */
	setup_preset(s.opt, PRESET_MASTER);
	s.character = 4; s.challenges = CH_TOUGH; s.bonus = BONUS_NONE;
	begin_setup_ready(&g, &s, 11);
	CHECK(game_start_level(&g, 2, 11));
	const char *path = "/tmp/doi_save_v8.bin";
	CHECK(save_write(&g, path));
	game_init(&h);
	CHECK(save_read(&h, path) && h.character == 4 && h.challenges == CH_TOUGH && memcmp(h.opt, g.opt, GO_COUNT) == 0 && h.level == 2);
	/* the same file made into a version 8 one (the bag, meals and curse are cut), then a version 7 one (the option block too) */
	g.p.bag = 1; g.p.food[1] = 2; g.p.antidotes = 1;
	g.curse = (Curse){ .on = true, .effect = CE_MAP, .task = CT_KILL, .item = -1, .count = 3, .drain = CURSE_DRAIN_DELAY };
	CHECK(save_write(&g, path));
	game_init(&h);
	CHECK(save_read(&h, path) && h.p.bag == 1 && h.p.food[1] == 2 && h.p.antidotes == 1 && h.curse.on && h.curse.count == 3);
	curse_init(&g.curse);
	g.p.bag = 0; g.p.food[1] = 0; g.p.antidotes = 0; g.p.loot[LOOT_GEM] = 7; g.p.gems[8] = 2; g.p.bombs = 20; g.p.items &= ~(ITEM_ARROW_QUIVER | ITEM_BOMB_BAG);
	CHECK(save_write(&g, path));
	FILE *f = fopen(path, "rb");
	if (f) fclose(f);
	/* an option that is out of range, or a hit-point total above what the options allow, is refused */
	CHECK(save_write(&g, path));
	f = fopen(path, "r+b");
	fseek(f, -(long)(4 + 20 + 4 * (GEM_TYPES + 1)) + 5, SEEK_END);
	fputc(9, f);
	fclose(f);
	CHECK(!save_read(&h, path));
	setup_defaults(&s);
	s.opt[GO_MAX_HEARTS] = 3;
	begin_setup_ready(&g, &s, 11);
	g.p.maxhp = g.p.hp = 6 * HP_HEART;
	CHECK(!save_write(&g, path));
	remove(path);
}

/* The Wall Master challenge: the recovered numbers, the hand's own steps, and what it does to a run. */
/* A rested hand next to Link: true when one tick of `down` (and whatever the caller put on Link) makes it start its lunge. */
static bool wm_lunges(Game *g, uint32_t down, uint32_t pressed)
{
	Wallmaster *w = &g->wm;
	wallmaster_spawn(w, g->level, g->cy * 256 + g->cx, g->p.x - 20, g->p.y - 6);
	w->spawn_wait = 0; w->wait = 0; w->visible = true;
	step(g, down, pressed);
	return w->lunge > 0;
}

/* NovaCanAttack: only a Link in state 1 (standing), 12 (the sword out) or 6 (lifting) can be lunged at. */
static void wallmaster_gate_cases(void)
{
	static Game g;
	Setup s;
	setup_defaults(&s);
	s.opt[GO_WALLMASTER] = 1;
	begin_setup_ready(&g, &s, 5);
	CHECK(game_start_level(&g, 3, 5));
	quiet(&g);
	g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
	const Player base = g.p;
	/* standing: it lunges; walking, running and pushing (a direction held) are refused; opposite directions cancel as in the original's Action pairs */
	CHECK(wm_lunges(&g, 0, 0));
	g.p = base;
	CHECK(!wm_lunges(&g, IN_UP, 0));
	g.p = base;
	CHECK(!wm_lunges(&g, IN_RIGHT | IN_ACTION, 0));
	g.p = base;
	CHECK(!wm_lunges(&g, IN_LEFT | IN_RIGHT | IN_DOWN, 0));
	g.p = base;
	CHECK(wm_lunges(&g, IN_LEFT | IN_RIGHT, 0));
	g.p = base;
	CHECK(wm_lunges(&g, IN_UP | IN_DOWN, 0));
	/* carrying a pot while standing is state 1; walking with it is state 2 */
	g.p = base; g.p.carry = true;
	CHECK(wm_lunges(&g, 0, 0));
	g.p = base; g.p.carry = true;
	CHECK(!wm_lunges(&g, IN_LEFT, 0));
	/* the sword out (state 12) allows it, with or without a direction held; the charge and the spin are state 12 as well */
	g.p = base; g.p.swing = 8;
	CHECK(wm_lunges(&g, IN_RIGHT, 0));
	g.p = base; g.p.sword_mode = SM_CHARGE; g.p.sword_t = 3; g.p.sword = 2;
	CHECK(wm_lunges(&g, IN_SWORD | IN_RIGHT, 0));
	g.p = base; g.p.sword_mode = SM_SPIN; g.p.sword_t = 3; g.p.sword = 2;
	CHECK(wm_lunges(&g, 0, 0));
	/* lifting (state 6) allows it, throwing (state 7) does not */
	g.p = base; g.p.state = PS_LIFT; g.p.st = 10;
	CHECK(wm_lunges(&g, IN_UP, 0));
	g.p = base; g.p.state = PS_THROW; g.p.st = 10;
	CHECK(!wm_lunges(&g, 0, 0));
	g.p = base; g.p.items |= ITEM_CAPE; g.p.sel = USE_CAPE; g.p.magic = 20; g.p.cape_on = true; g.p.cape_tick = 20;
	CHECK(!wm_lunges(&g, 0, 0));
	/* hurt, bounced, shocked, walking in by itself and the hookshot are all refused */
	g.p = base; g.p.hurt = 20;
	CHECK(!wm_lunges(&g, 0, 0));
	g.p = base; g.p.bounce = 5;
	CHECK(!wm_lunges(&g, 0, 0));
	g.p = base; g.p.shock = 5;
	CHECK(!wm_lunges(&g, 0, 0));
	g.p = base; g.auto_t = 5;
	CHECK(!wm_lunges(&g, 0, 0));
	g.p = base; g.auto_t = 0;
	g.hook = (Hook){ g.p.x, g.p.y, DIR_UP, 0, HOOK_OUT };
	CHECK(!wm_lunges(&g, 0, 0));
	g.hook = (Hook){ 0 };
	/* the items hold Link in states 13, 14 and 16 for their animation; the shot itself is not delayed */
	static const struct { int item, ticks; uint32_t own; } use[3] = { { USE_BOOMERANG, BOOMERANG_TICKS, ITEM_BOOMERANG }, { USE_BOW, BOW_TICKS, ITEM_BOW }, { USE_ROD, ROD_TICKS, ITEM_ROD } };
	for (int i = 0; i < 3; i++) {
		g.p = base; g.p.items = use[i].own; g.p.sel = use[i].item; g.p.quiver = 10; g.p.magic = MAX_MAGIC;
		g.boomerang.alive = false;
		CHECK(!wm_lunges(&g, 0, IN_ITEM) && g.p.use == use[i].ticks);
		for (int t = 1; t < use[i].ticks; t++) CHECK(!wm_lunges(&g, 0, 0));
		CHECK(wm_lunges(&g, 0, 0) && g.p.use == 0);
	}
	/* a bow with no arrows is no state 13: the hand may strike at once */
	g.p = base; g.p.items = ITEM_BOW; g.p.sel = USE_BOW; g.p.quiver = 0;
	CHECK(wm_lunges(&g, 0, IN_ITEM) && g.p.use == 0);
	/* the hit itself needs the same state: a walking Link takes nothing from a hand at his chest, a standing one does */
	g.p = base; g.p.hurt = 0;
	const int full = g.p.hp;
	g.wm.lunge = 20; g.wm.hover = 0; g.wm.x = g.p.x; g.wm.y = g.p.y - 6;
	step(&g, IN_DOWN, 0);
	CHECK(g.p.hp == full && g.wm.lunge == 19);
	g.wm.x = g.p.x; g.wm.y = g.p.y - 6;
	step(&g, 0, 0);
	CHECK(g.p.hp < full && g.wm.lunge == 0);
}

static void wallmaster_cases(void)
{
	static Game g;
	Wallmaster w;
	/* NovaCanHunt: levels 1 to 12 but 6 and 10, with the option on */
	for (int l = 0; l <= 14; l++) CHECK(wallmaster_hunts(l, true) == (l >= 1 && l <= 12 && l != 6 && l != 10) && !wallmaster_hunts(l, false));
	/* Create_0 */
	wallmaster_spawn(&w, 3, 7, 100, 100);
	CHECK(w.on && !w.visible && w.spawn_wait == 200 && w.hover == 24 && w.idle == 38 && w.wait == 38);
	CHECK(fabsf(w.attack - 1.0f) < 1e-6f && fabsf(w.chase - 0.55f) < 1e-6f);
	wallmaster_spawn(&w, 12, 0, 0, 0);
	CHECK(fabsf(w.attack - 3.25f) < 1e-6f && fabsf(w.chase - 0.75f) < 1e-6f && w.idle == 29);
	/* it stays away for SpawnWait ticks, then chases at ChaseSpeed */
	wallmaster_spawn(&w, 3, 7, 100, 100);
	for (int i = 0; i < 200; i++) { CHECK(!wallmaster_step(&w, 40, 40, 1, 7, false, true) && !w.visible); }
	CHECK(!wallmaster_step(&w, 40, 40, 1, 7, false, true) && w.visible);
	CHECK(fabsf(hypotf(w.x - 100, w.y - 100) - 0.55f) < 1e-3f && w.x < 100 && w.y < 100);
	/* Link out of reach never draws a lunge; a hand that is close, rested and allowed lunges for 36 ticks */
	wallmaster_spawn(&w, 3, 7, 100, 100);
	w.spawn_wait = 0; w.wait = 0;
	wallmaster_step(&w, 100 + 100, 106, 1, 7, false, true);
	CHECK(w.lunge == 0);
	w.x = 100; w.y = 100;
	wallmaster_step(&w, 120, 106, 1, 7, false, false);
	CHECK(w.lunge == 0);
	wallmaster_step(&w, 120, 106, 1, 7, false, true);
	CHECK(w.lunge == 36 && wallmaster_frame(&w) == 1 && w.ux > 0.99f);
	/* the lunge flies 1.5 a tick with the height dropping 3 a tick, and hits at the end of the dive */
	bool hit = false;
	int ticks = 0;
	for (; ticks < 36 && !hit; ticks++) hit = wallmaster_step(&w, 130, 106, 1, 7, false, true);
	CHECK(hit && w.lunge == 0 && w.hover <= 3 && w.wait == 38 && wallmaster_frame(&w) == 0);
	/* a scroll hides it and resets it */
	wallmaster_step(&w, 130, 106, 1, 7, true, true);
	CHECK(!w.visible && w.hover == 24 && w.lunge == 0);
	/* a new room brings it back 80 pixels behind Link, hidden for 60 ticks: up, down, left, right */
	static const int bx[4] = { 0, 0, 1, -1 }, by[4] = { 1, -1, 0, 0 };
	for (int d = 0; d < 4; d++) {
		wallmaster_spawn(&w, 3, 7, 0, 0);
		w.spawn_wait = 0;
		wallmaster_step(&w, 128, 112, d, 8, false, true);
		CHECK(w.room == 8 && w.spawn_wait == 59 && fabsf(w.x - (128 + bx[d] * 80)) < 1e-3f && fabsf(w.y - (112 + by[d] * 80)) < 1e-3f);
	}

	/* in a run: absent without the option and on the dungeons that are spared, present on the others */
	Setup s;
	setup_defaults(&s);
	begin_setup_ready(&g, &s, 5);
	CHECK(game_start_level(&g, 3, 5));
	quiet(&g);
	step(&g, 0, 0);
	CHECK(!g.wm.on);
	s.opt[GO_WALLMASTER] = 1;
	begin_setup_ready(&g, &s, 5);
	for (int l = 1; l <= 13; l++) {
		CHECK(game_start_level(&g, l, 5));
		quiet(&g);
		step(&g, 0, 0);
		CHECK(g.wm.on == wallmaster_hunts(l, true) && (!g.wm.on || g.wm.level == l));
	}
	/* it appears 200 ticks in, lunges at Link standing in the room, and hurts him for (level + 1) / 4 hearts less his defence */
	CHECK(game_start_level(&g, 3, 5));
	quiet(&g);
	g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
	const int full = g.p.hp;
	bool seen = false, hurt = false;
	for (int i = 0; i < 1200 && !hurt; i++) {
		step(&g, 0, 0);
		seen |= g.wm.visible;
		hurt = g.p.hp < full;
	}
	CHECK(seen && hurt && g.p.hp == full - combat_link_damage(1.0f, game_defense(&g.p)) && g.p.hurt > 0 && g.p.bounce > 0);
	/* the hit is cancelled while Link is invincible, and the hand stays on its own level after a restart */
	g.wm.lunge = 20; g.wm.hover = 0; g.wm.x = g.p.x; g.wm.y = g.p.y - 6;
	const int before = g.p.hp;
	step(&g, 0, 0);
	CHECK(g.p.hp == before);
	CHECK(game_start_level(&g, 4, 5));
	quiet(&g);
	step(&g, 0, 0);
	CHECK(g.wm.on && g.wm.level == 4 && g.wm.spawn_wait > 190);
	wallmaster_gate_cases();
}

static int shops_in(const Game *g)
{
	int n = 0;
	for (int i = 0; i < g->dun.nrooms; i++) n += g->dun.rooms[i].kind == ROOM_SHOP;
	return n;
}

static void no_shops_cases(void)
{
	static Game a, b, h;
	for (int level = 2; level <= DUN_LEVELS; level++)
		for (uint32_t seed = 1; seed < 80; seed++) {
			begin_ready(&a, BONUS_NONE, 0, seed);
			if (!game_start_level(&a, level, seed) || !shops_in(&a)) continue;
			begin_ready(&b, BONUS_NONE, CH_NO_SHOPS, seed);
			CHECK(game_start_level(&b, level, seed));
			/* the same level, the same rooms, and not one of them sells anything */
			CHECK(shops_in(&b) == 0 && b.dun.nrooms == a.dun.nrooms && b.tmpl == a.tmpl);
			int gx = -1, gy = -1;
			for (int i = 0; i < a.dun.nrooms; i++)
				if (a.dun.rooms[i].kind == ROOM_SHOP) { gx = a.dun.rooms[i].gx; gy = a.dun.rooms[i].gy; break; }
			ShopItem items[SHOP_ITEMS];
			uint32_t seen[2] = { 0, 0 };
			CHECK(game_restore(&a, level, seed, gx, gy, seen) && game_room_kind(&a) == ROOM_SHOP && game_shop(&a, items));
			CHECK(game_restore(&b, level, seed, gx, gy, seen) && game_room_kind(&b) == ROOM_NORMAL && !game_shop(&b, items));
			/* a save keeps the challenge, and loading rebuilds the level without the shops */
			CHECK(save_write(&b, "/tmp/doi_save_shops.bin"));
			game_init(&h);
			CHECK(save_read(&h, "/tmp/doi_save_shops.bin") && h.challenges == CH_NO_SHOPS && shops_in(&h) == 0 && h.level == level);
			CHECK(save_write(&a, "/tmp/doi_save_shops.bin"));
			game_init(&h);
			CHECK(save_read(&h, "/tmp/doi_save_shops.bin") && h.challenges == 0 && shops_in(&h) > 0);
			remove("/tmp/doi_save_shops.bin");
			return;
		}
	CHECK(0); /* no level with a shop was found */
}

static void stat_cases(void)
{
	static Game g;
	begin_ready(&g, BONUS_NONE, 0, 3);
	CHECK(g.play_ticks == 0);
	run(&g, 0, 10);
	CHECK(g.play_ticks == 10);
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_RUPEE, 5);
	step(&g, 0, 0);
	CHECK(g.p.rupees == 5 && g.stats[GS_RUPEES] == 5 && g.play_ticks == 11);
	g.p.dir = DIR_RIGHT;
	put_still(&g, 0, EN_OCTOROK, g.p.x + 14, g.p.y)->energy = 0.1f;
	swing(&g);
	for (int i = 0; i < 60; i++) { g.p.hurt = 1000; step(&g, 0, 0); }
	CHECK(!g.enemies[0].alive && g.stats[GS_KILLS] == 1);
	/* a stat the run has gathered survives the climb into the dungeon and is only cleared by the caller */
	CHECK(g.stats[GS_PLAYED] == 1 && g.stats[GS_DEATHS] == 0 && g.stats[GS_WON] == 0);
}

static void save_v7_cases(void)
{
	static Game g, h;
	begin_ready(&g, BONUS_ORBS, CH_TOUGH | CH_DARK | CH_NO_MAP, 77);
	run(&g, 0, 25);
	g.p.rupees = 12; g.p.bombs = 3;
	CHECK(save_write(&g, "/tmp/doi_save_out.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_out.bin"));
	CHECK(h.outside && h.level == 0 && h.room == OUTSIDE_START_CELL && h.challenges == (CH_TOUGH | CH_DARK | CH_NO_MAP) && h.bonus == BONUS_ORBS);
	CHECK(h.play_ticks == g.play_ticks && h.p.rupees == 12 && h.p.bombs == 3 && h.p.orbs[0] == 10 && h.seed == g.seed && h.p.hp == h.p.maxhp);
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) CHECK(h.bush_alive[i]);
	CHECK(!h.door_open && h.intro == INTRO_WALK);
	while (h.intro > 0) step(&h, 0, 0);
	CHECK(game_player_free(&h, h.p.x, h.p.y));
	/* loading a dungeon save into a game that stands outside leaves the castle approach behind */
	begin_ready(&h, BONUS_NONE, 0, 1);
	CHECK(game_start_level(&g, 3, 77) && save_write(&g, "/tmp/doi_save_out.bin"));
	CHECK(h.outside && save_read(&h, "/tmp/doi_save_out.bin") && !h.outside && h.level == 3);

	remove("/tmp/doi_save_out.bin");
}

static void clear_dialogue(Game *g) { g->dlg = (Dialogue){ 0 }; }

static void with_curse(Game *g, int effect, int task, int item, int count)
{
	g->curse = (Curse){ .on = true, .effect = effect, .task = task, .item = item, .count = count, .drain = CURSE_DRAIN_DELAY };
	g->p.curse_atk = effect == CE_ATTACK ? CURSE_PENALTY : 0;
	g->p.curse_def = effect == CE_DEFENSE ? CURSE_PENALTY : 0;
}

/* A chest in front of Link in the room he stands in, opened with A. */
static void finish_chest(Game *g)
{
	for (int i = 0; g->chest.tick && i < CHEST_CURSE_TICKS; i++) step(g, 0, 0);
	CHECK(!g->chest.tick);
}

static void setup_chest(Game *g)
{
	quiet(g);
	g->p.x = 120; g->p.y = 120; g->p.dir = DIR_UP; g->p.state = PS_FREE; g->p.swing = 0; g->p.carry = false;
	g->tiles[6][7] = 7;
	g->nshops = g->nfixed_chests = 0;
	g->key_x = g->key_y = g->key_pot_x = g->key_pot_y = -1;
	g->relief.altar = (RtRect){0};
	g->relief.altar_row_count = 0;
	g->p.lower_floor = game_floor_at(g, 120, 104);
}

static void open_chest(Game *g)
{
	setup_chest(g);
	step(g, 0, IN_ACTION);
	finish_chest(g);
}

static void chest_reveal_and_stock_cases(void)
{
	static Game g, h;
	const char *path = "/tmp/doi_chest_reveal.bin";
	game_init(&g);
	CHECK(game_start_level(&g, 3, 5));
	with_curse(&g, CE_MAP, CT_TREASURE, -1, 2);
	memset(g.stock, 0, sizeof g.stock);
	memset(g.reward_limit, 20, sizeof g.reward_limit);
	g.reward_limit[40] = 0; g.p.sword = MAX_SWORD; g.p.rupees = 0;
	setup_chest(&g); g.p.dir = DIR_RIGHT;
	step(&g, 0, IN_ACTION);
	CHECK(!g.chest.tick && g.tiles[6][7] == 7);
	g.p.dir = DIR_UP;
	step(&g, 0, IN_SWORD);
	CHECK(!g.chest.tick && g.tiles[6][7] == 7);
	setup_chest(&g); g.events = 0;
	step(&g, 0, IN_ACTION);
	CHECK(g.chest.tick == 1 && !game_chest_holding(&g) && g.tiles[6][7] == TILE_CHEST_OPEN && (g.events & EV_CHEST));
	CHECK(g.chest.item.cls == 40 && g.curse.count == 2 && g.reward_limit[13] == 20 && !g.p.rupees);
	CHECK(!game_can_open_menu(&g) && !save_write(&g, path));
	const float x = g.p.x, y = g.p.y;
	for (int i = 0; i < CHEST_RISE_TICKS + CHEST_HOLD_TICKS - 1; i++) step(&g, IN_RIGHT, IN_ACTION);
	CHECK(g.chest.tick == 92 && g.p.x == x && g.p.y == y && !g.p.rupees);
	const unsigned n = g.chest.item.amount;
	step(&g, IN_RIGHT, IN_ACTION);
	CHECK(!g.chest.tick && g.p.rupees == (int)n && g.curse.count == 1 && g.reward_limit[13] == 19);
	CHECK(g.stats[GS_TREASURES] == 1 && game_can_open_menu(&g));
	step(&g, 0, IN_ACTION);
	CHECK(g.stats[GS_TREASURES] == 1 && g.p.rupees == (int)n);

	/* A sword sold on another screen blocks the same tier, including the
	   ordinary chest's sword override. Once sold, the empty offer cannot reserve it. */
	game_init(&g); CHECK(game_start_level(&g, 3, 5));
	memset(g.stock, 0, sizeof g.stock);
	with_curse(&g, CE_MAP, CT_KILL, -1, 5);
	const int remote = (g.cy * DUN_GRID + g.cx + 1) % CELLS;
	for (int sold = 0; sold <= 1; sold++) {
		memset(g.reward_limit, 20, sizeof g.reward_limit); g.reward_limit[44] = 0;
		g.stock[remote][0] = (ShopOffer){ {44,1,1}, 50, 100 };
		g.sold[remote] = sold;
		g.p.sword = 0;
		setup_chest(&g);
		step(&g, 0, IN_ACTION);
		CHECK(g.chest.tick && (g.chest.item.cls == 44) == sold);
		finish_chest(&g);
	}
	/* Highest defense includes an unbought shield and an unclaimed tunic
	   on other screens. Together they put the first glove above the cap. */
	g.p.shield = g.p.tunic = g.p.glove = 0; g.p.sword = MAX_SWORD;
	g.stock[remote][0] = (ShopOffer){ {41,1,1}, 50, 100 }; g.sold[remote] = 0;
	g.ground_rewards[0] = (GroundReward){ {46,1,1}, 80, 80, remote, false };
	memset(g.reward_limit, 20, sizeof g.reward_limit); g.reward_limit[16] = 0;
	open_chest(&g);
	CHECK(g.got != GOT_GLOVE && !g.p.glove);
	g.sold[remote] = 1;
	memset(g.reward_limit, 20, sizeof g.reward_limit); g.reward_limit[16] = 0;
	open_chest(&g);
	CHECK(g.got == GOT_GLOVE && g.p.glove == 1);

	/* The merchant portrait depends on the level's seed and site, not visits, purchases or load. */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	const int cx = g.cx, cy = g.cy, cell = cy * DUN_GRID + cx;
	const int keeper = g.keeper[cell][0];
	CHECK(keeper < KEEPER_COUNT && save_write(&g, path));
	game_init(&h); CHECK(save_read(&h, path));
	CHECK(h.nshops && h.keeper[cell][0] == keeper);
	remove(path);
	for (int level = 3; level <= 12; level += 9) {
		int sites = 0, justin = 0;
		for (unsigned seed = 1; seed <= 12 && !sites; seed++) {
			game_init(&g); CHECK(game_start_level(&g, level, seed));
			unsigned seen = 0;
			for (int j = 0; j < CELLS; j++) {
				if (dungeon_cell_kind(&g.dun, j % DUN_GRID, j / DUN_GRID) != ROOM_SHOP) continue;
				g.cx = j % DUN_GRID; g.cy = j / DUN_GRID;
				game_rebuild(&g);
				for (int k = 0; k < g.nshops; k++) if (g.shops[k].rect.kind == RT_SHOP_GENERAL) {
					const unsigned portrait = g.keeper[j][k];
					CHECK(portrait <= KEEPER_JUSTIN && !(seen & (1u << portrait)));
					seen |= 1u << portrait;
					sites++; justin += portrait == KEEPER_JUSTIN;
				}
			}
		}
		CHECK(sites > 0 && justin == (level == 12));
	}
}

static int planned_keepers(Game *g, uint8_t out[CELLS * MAX_SHOP_SITES])
{
	int count = 0;
	for (int i = 0; i < g->dun.nrooms; i++) {
		const DunRoom *r = &g->dun.rooms[i];
		for (int y = r->gy; y < r->gy + r->gh; y++) for (int x = r->gx; x < r->gx + r->gw; x++) {
			g->cx = x; g->cy = y; game_rebuild(g);
			for (int j = 0; j < g->nshops; j++) if (g->shops[j].rect.kind == RT_SHOP_GENERAL)
				out[count++] = g->keeper[y * DUN_GRID + x][j];
		}
	}
	return count;
}

static void record_keeper_row(FILE *f, int level, int round, int first, int special)
{
	fprintf(f, "D %d %d", level, round);
	for (int j = 0; j < KEEPER_COUNT; j++) fprintf(f, " %d", (first + j) % KEEPER_COUNT);
	fprintf(f, "\r\n%d %d 1 %d\r\n", level, round, special >= 0 ? special : first);
}

static void keeper_replay_cases(void)
{
	static Game g, h, ordinary;
	const char *trace = "/tmp/doi_merchant_order.txt", *save = "/tmp/doi_merchant_order.bin";
	uint8_t order[CELLS * MAX_SHOP_SITES];
	FILE *f = fopen(trace, "wb"); CHECK(f != NULL); if (!f) return;
	fputs("DOI_KEEPERS_V1\r\n", f);
	record_keeper_row(f, 3, 1, 22, -1);
	fputs("3 1 2 0\r\n", f);
	record_keeper_row(f, 3, 2, 13, -1);
	record_keeper_row(f, 12, 1, 17, KEEPER_JUSTIN);
	fclose(f);

	game_init(&g); game_init(&ordinary);
	CHECK(keepers_load(&g.keeper_trace, trace));
	CHECK(g.keeper_trace.count == 3);
	unsigned seed;
	int n = 0;
	for (seed = 1; seed <= 50 && n < 2; seed++) {
		game_init(&ordinary); CHECK(game_start_level(&ordinary, 3, seed));
		n = planned_keepers(&ordinary, order);
	}
	CHECK(n >= 2); if (n < 2) { remove(trace); return; }
	--seed;
	CHECK(game_start_level(&g, 3, seed));
	CHECK(g.keeper_round[3] == 1 && !memcmp(g.stock, ordinary.stock, sizeof g.stock));
	CHECK(planned_keepers(&g, order) == n && order[0] == 22 && order[1] == 0);

	g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
	CHECK(save_write(&g, save));
	remove(trace);
	game_init(&h); CHECK(save_read(&h, save) && h.keeper_round[3] == 1);
	CHECK(planned_keepers(&h, order) == n && order[0] == 22 && order[1] == 0);
	h.p.hp = 1; h.p.hurt = 0;
	CHECK(game_link_hit(&h, h.p.x - 10, h.p.y, 1, 1, 2));
	CHECK(h.keeper_round[3] == 1 && planned_keepers(&h, order) == n && order[0] == 22 && order[1] == 0);
	/* A new generation consumes the next row; restoring or dying in the current one did not. */
	CHECK(game_start_level(&h, 3, seed));
	CHECK(h.keeper_round[3] == 2 && planned_keepers(&h, order) > 0 && order[0] == 13);
	CHECK(game_start_level(&h, 12, 1));
	CHECK(planned_keepers(&h, order) > 0 && order[0] == KEEPER_JUSTIN);
	if (planned_keepers(&h, order) > 1) CHECK(order[1] == 17);
	CHECK(h.keeper_justin_used);

	/* A row with an inconsistent draw or a missing draw position cannot replace a valid trace. */
	f = fopen(trace, "wb"); CHECK(f != NULL); if (!f) return;
	fputs("DOI_KEEPERS_V1\n", f);
	record_keeper_row(f, 3, 1, 5, 12);
	fclose(f);
	CHECK(!keepers_load(&h.keeper_trace, trace) && h.keeper_trace.count == 3);
	f = fopen(trace, "wb"); CHECK(f != NULL); if (!f) return;
	fputs("DOI_KEEPERS_V1\n", f);
	record_keeper_row(f, 3, 1, 5, -1);
	fputs("3 1 3 6\n", f); fclose(f);
	CHECK(!keepers_load(&h.keeper_trace, trace) && h.keeper_trace.count == 3);
	remove(trace); remove(save);
}

static void defeated_roster_cases(void)
{
	static Game g, h;
	game_init(&g);
	CHECK(game_start_level(&g, 1, 1));
	int x = -1, y = -1;
	for (int cy = 0; cy < DUN_GRID && x < 0; cy++) for (int cx = 0; cx < DUN_GRID; cx++) {
		if (g.dun.map[cy][cx] < 0) continue;
		g.cx = cx; g.cy = cy; g.p.x = 128; g.p.y = 112;
		game_rebuild(&g);
		if (g.enemy_roster[cy * DUN_GRID + cx].count) { x = cx; y = cy; break; }
	}
	CHECK(x >= 0);
	if (x < 0) return;
	const int cell = y * DUN_GRID + x;
	EnemyRoster *roster = &g.enemy_roster[cell];
	Enemy *e = &g.enemies[0];
	CHECK(e->alive && e->spawn_id == 1);
	e->state = ES_KNOCK; e->energy = 0; e->ktime = 1; e->vx = e->vy = 0;
	for (int i = 0; i <= ENEMY_DEATH_TICKS; i++) enemy_update(&g, e);
	CHECK(!e->alive && (roster->defeated & 1));
	int px, py;
	dungeon_start(&g.dun, &g.cx, &g.cy, &px, &py);
	game_rebuild(&g);
	g.cx = x; g.cy = y; g.p.x = 55; g.p.y = 180;
	game_rebuild(&g);
	CHECK(!g.enemies[0].alive && (roster->defeated & 1));
	if (roster->count > 1)
		CHECK(g.enemies[1].alive && g.enemies[1].x == roster->start[1].x && g.enemies[1].y == roster->start[1].y);
	const char *path = "/tmp/doi_enemy_roster_v33.bin";
	CHECK(save_write(&g, path)); game_init(&h);
	CHECK(save_read(&h, path) && (h.enemy_roster[cell].defeated & 1) && !h.enemies[0].alive);
	remove(path);
	CHECK(game_start_level(&g, 1, 1));
	CHECK(!g.enemy_roster[cell].defeated);
}

static void reward_cooldown_cases(void)
{
	static Game g, h;
	game_init(&g);
	CHECK(game_start_level(&g, 3, 5));
	with_curse(&g, CE_MAP, CT_KILL, -1, 7); /* keep the chest from rolling another curse */
	memset(g.reward_limit, 20, sizeof g.reward_limit);
	g.reward_limit[40] = 0; /* only the rupee entry is currently available */
	g.p.rupees = 0; g.p.sword = MAX_SWORD;
	open_chest(&g);
	CHECK(g.got == GOT_RUPEES && g.p.rupees > 0 && g.reward_limit[40] >= 1 &&
	    g.reward_limit[7] == 19 && g.reward_limit[44] == 19);
	CHECK(save_write(&g, "/tmp/doi_rewards.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_rewards.bin") &&
	    memcmp(h.reward_limit, g.reward_limit, sizeof g.reward_limit) == 0);
	CHECK(game_start_tent(&h) && memcmp(h.reward_limit, g.reward_limit, sizeof g.reward_limit) == 0);
	CHECK(game_start_level(&h, 4, 1) && memcmp(h.reward_limit, g.reward_limit, sizeof g.reward_limit) == 0);
	remove("/tmp/doi_rewards.bin");
}

static void curse_chest_cases(void)
{
	static Game g;
	game_init(&g);
	int cursed = 0, plain = 0;
	CHECK(game_start_level(&g, 5, 31));
	g.challenges |= CH_CURSES;
	for (int cell = 0; cell < DUN_GRID * DUN_GRID; cell++) {
		uint32_t seen[2] = { 0, 0 };
		if (!game_restore(&g, 5, 31, cell % DUN_GRID, cell / DUN_GRID, seen)) continue;
		curse_init(&g.curse);
		clear_dialogue(&g);
		g.p.curse_atk = g.p.curse_def = 0;
		g.p.rupees = 0; g.p.hp = g.p.maxhp;
		const uint32_t treasures = g.stats[GS_TREASURES];
		g.events = 0;
		open_chest(&g);
		CHECK(g.tiles[6][7] == TILE_CHEST_OPEN && g.stats[GS_TREASURES] == treasures + 1);
		if (g.curse.on) {
			cursed++;
			CHECK(g.dlg.active && strncmp(g.dlg.lines[0], "Oh No!", 6) == 0 && (g.events & EV_ERROR));
			CHECK(g.curse.effect != CE_PENDANT && g.curse.drain == CURSE_DRAIN_DELAY && g.p.rupees == 0);
			CHECK((g.curse.effect == CE_ATTACK) == (g.p.curse_atk == CURSE_PENALTY) && (g.curse.effect == CE_DEFENSE) == (g.p.curse_def == CURSE_PENALTY));
			/* a second chest does not curse again while the first holds */
			const Curse first = g.curse;
			clear_dialogue(&g);
			g.looted[g.cy * DUN_GRID + g.cx] = 0;
			open_chest(&g);
			CHECK(g.curse.effect == first.effect && g.curse.task == first.task);
		} else {
			plain++;
			CHECK(!g.dlg.active);
		}
		if (cursed >= 2 && plain >= 2) break;
	}
	CHECK(cursed >= 2 && plain >= 2);

	/* the quiet levels and the Curses toggle: no curse chests on level 6 without it, plenty with it */
	CHECK(game_start_level(&g, 6, 31));
	g.challenges = 0;
	int bad = 0;
	for (int cell = 0; cell < DUN_GRID * DUN_GRID; cell++) {
		uint32_t seen[2] = { 0, 0 };
		if (!game_restore(&g, 6, 31, cell % DUN_GRID, cell / DUN_GRID, seen)) continue;
		curse_init(&g.curse);
		clear_dialogue(&g);
		g.looted[g.cy * DUN_GRID + g.cx] = 0;
		open_chest(&g);
		bad += g.curse.on;
	}
	CHECK(bad == 0);
}

static void pendant_and_gem_cases(void)
{
	static Game g; game_init(&g); quiet(&g);
	g.p.gems[2] = 4; g.p.loot[LOOT_GEM] = 3;
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_GEM, 2); step(&g, 0, 0);
	CHECK(g.p.gems[2] == 5 && g.p.loot[LOOT_GEM] == 3 && g.got == GOT_GEM);
	CHECK(g.p.inventory[7].item_class == 14 && g.p.inventory[7].item_index == 2 && g.p.inventory[7].amount == 5);
	g.p.gems[2] = MAX_LOOT; game_spawn_pickup(&g, g.p.x, g.p.y, PICK_GEM, 2); step(&g, 0, 0);
	CHECK(g.p.gems[2] == MAX_LOOT && g.pickups[0].alive); g.pickups[0].alive = false;
	g.p.pendants = (1u << PEND_HEALTH) | (1u << PEND_WEALTH) | (1u << PEND_MAGIC);
	g.p.maxhp = 6 * HP_HEART; g.p.hp = HP_HEART;
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_HEART, HP_HEART); step(&g, 0, 0);
	CHECK(g.p.hp == HP_HEART + 10);
	g.p.rupees = 0; game_spawn_pickup(&g, g.p.x, g.p.y, PICK_RUPEE, 5); step(&g, 0, 0); CHECK(g.p.rupees == 6);
	g.p.items |= ITEM_ROD; g.p.sel = USE_ROD; g.p.magic = 20; step(&g, 0, IN_ITEM); CHECK(g.p.magic == 17);
	with_curse(&g, CE_PENDANT, CT_KILL, -1, 5); CHECK(!game_pendant_active(&g, PEND_WEALTH));
	g.p.rupees = 0; game_spawn_pickup(&g, g.p.x, g.p.y, PICK_RUPEE, 5); step(&g, 0, 0); CHECK(g.p.rupees == 5);
	curse_init(&g.curse); quiet(&g); g.p.pendants = 1u << PEND_PROTECTION; g.p.hp = g.p.maxhp; g.p.hurt = g.p.bounce = 0;
	g.bombs[0] = (Bomb){ .x = g.p.x, .y = g.p.y, .fuse = 1, .alive = true };
	step(&g, 0, 0); CHECK(g.p.hp == g.p.maxhp);
	g.p.pendants = 1u << PEND_REVIVAL; g.p.hp = 1; g.p.hurt = g.p.bounce = 0;
	const uint32_t deaths = g.stats[GS_DEATHS]; CHECK(game_link_hit(&g, g.p.x - 10, g.p.y, 1, 1, 2));
	CHECK(g.reviving && g.death_tick == 1 && !g.p.hp && (g.p.pendants & (1u << PEND_REVIVAL)));
	Ui revive_ui; ui_init(&revive_ui, 0); revive_ui.screen = SCR_PLAY;
	for (int i = 1; i < REVIVE_END; i++) {
		ui_step(&revive_ui, &g, UI_START);
		step(&g, IN_RIGHT, IN_SWORD);
		if (i + 1 == REVIVE_SHATTER) CHECK(!(g.p.pendants & (1u << PEND_REVIVAL)) && !g.p.hp);
		if (i + 1 == REVIVE_HEAL) CHECK(g.p.hp == g.p.maxhp && g.reviving);
	}
	CHECK(!g.reviving && !g.death_tick && g.p.hurt > 0 && g.stats[GS_DEATHS] == deaths && revive_ui.screen == SCR_PLAY);
	/* Direction grants the map and compass until the pendant curse disables it. */
	CHECK(game_start_level(&g, 3, 7)); g.has_map = g.has_compass = false; g.p.pendants = 1u << PEND_DIRECTION;
	MapPlan plan; map_plan(&g, &plan); CHECK(!plan.empty && plan.nmarks > 0);
	int shown = 0; for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) if (plan.shown[y][x]) shown++;
	CHECK(shown > 1); with_curse(&g, CE_PENDANT, CT_KILL, -1, 3); map_plan(&g, &plan);
	int cursed_shown = 0; for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) if (plan.shown[y][x]) cursed_shown++;
	CHECK(cursed_shown < shown); curse_init(&g.curse);
	/* Each Opal pairing awards its original pendant, with selection before spending. */
	static const int pendant_by_gem[8] = { PEND_MAGIC, PEND_DIRECTION, PEND_IMMUNITY, PEND_PROTECTION, PEND_WEALTH, PEND_REVIVAL, PEND_HEALTH, PEND_SECRETS };
	for (int i = 0; i < 8; i++) {
		CHECK(enter_kind(&g, ROOM_SECRET_ZORA, NULL)); quiet(&g); g.p.x = 128; g.p.y = 108; g.p.dir = DIR_UP; g.tiles[5][8] = 10;
		g.p.gems[i] = 1; g.p.gems[8] = 1; g.p.pendants = 0; g.dlg = (Dialogue){ 0 };
		step(&g, 0, IN_ACTION); CHECK(g.gem_trade_active); g.gem_trade_cursor = i;
		step(&g, 0, IN_ACTION); g.gem_trade_cursor = 8; step(&g, 0, IN_ACTION);
		CHECK(!g.gem_trade_active && (g.p.pendants & (1u << pendant_by_gem[i])) && g.p.gems[i] == 0 && g.p.gems[8] == 0);
	}

	/* At full capacity, Zora can reuse a cell vacated by payment, but cannot spend a partial stack if no reward cell opens. */
	game_init(&g);
	CHECK(enter_kind(&g, ROOM_SECRET_ZORA, NULL)); quiet(&g);
	g.p.x = 128; g.p.y = 108; g.p.dir = DIR_UP; g.tiles[5][8] = 10;
	for (int v = 0; v < KINSTONE_TYPES; v++) CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, v, 1));
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 14, 0, 1));
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 14, 1, 1));
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 14, 5, 3));
	CHECK(game_slots_used(&g.p) == game_slot_cap(&g));
	step(&g, 0, IN_ACTION); g.gem_trade_cursor = 5; step(&g, 0, IN_ACTION); step(&g, 0, IN_ACTION);
	CHECK(!(g.p.items & ITEM_BOW) && g.p.gems[5] == 3 && g.got == GOT_FULL);
	g.p.gems[5] = 2; game_inventory_sync_gems(&g.p);
	step(&g, 0, IN_ACTION); g.gem_trade_cursor = 5; step(&g, 0, IN_ACTION); step(&g, 0, IN_ACTION);
	CHECK((g.p.items & ITEM_BOW) && g.p.gems[5] == 0 && game_slots_used(&g.p) == game_slot_cap(&g));
}

static void curse_effect_cases(void)
{
	static Game g, h;
	ShopItem a[SHOP_ITEMS], b[SHOP_ITEMS];

	/* collected rupees are worth nothing, but still count towards a collect task */
	game_init(&g); quiet(&g);
	g.p.rupees = 10;
	with_curse(&g, CE_RUPEES, CT_KILL, -1, 5);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_RUPEE, 100, true, 5 };
	step(&g, 0, 0);
	CHECK(g.p.rupees == 10 && !g.pickups[0].alive);
	game_init(&g); quiet(&g);
	g.p.rupees = 10;
	with_curse(&g, CE_HEARTS, CT_COLLECT, CI_RUPEES, 40);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_RUPEE, 100, true, 5 };
	step(&g, 0, 0);
	CHECK(g.p.rupees == 15 && g.curse.on && g.curse.count == 35);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_RUPEE, 100, true, 35 };
	step(&g, 0, 0);
	CHECK(!g.curse.on && g.p.rupees == 50 && g.dlg.active && strncmp(g.dlg.lines[0], "Task completed!", 15) == 0);

	/* magic and health refills fail; the pickups are still used up */
	game_init(&g); quiet(&g);
	g.p.magic = 4; g.p.hp = 5;
	with_curse(&g, CE_MAGIC, CT_KILL, -1, 5);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_MAGIC, 100, true, 4 };
	step(&g, 0, 0);
	CHECK(g.p.magic == 4 && !g.pickups[0].alive);
	with_curse(&g, CE_HEALTH, CT_KILL, -1, 5);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(g.p.hp == 5 && !g.pickups[0].alive);
	g.p.potions = 1; g.p.food[7] = 1; g.p.sel = USE_POTION; g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && g.p.potions == 1 && g.p.hp == 5);
	g.p.sel = USE_FOOD; g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && g.p.food[7] == 1 && g.p.hp == 5);
	curse_init(&g.curse);
	step(&g, 0, IN_ITEM);
	CHECK(g.p.food[7] == 0 && g.p.hp == 5 + 3 * HP_HEART);

	/* picking up a heart hurts half a heart, once per hit, and can kill */
	game_init(&g); quiet(&g);
	with_curse(&g, CE_HEARTS, CT_KILL, -1, 5);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(g.p.hp == g.p.maxhp - HP_HEART / 2 && g.p.bounce > 0 && g.p.hurt == 0);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(g.p.hp == g.p.maxhp - HP_HEART); /* the curse gives no flashing of its own */
	g.p.hurt = 30;
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(g.p.hp == g.p.maxhp - HP_HEART && !g.pickups[0].alive); /* a flashing Link takes nothing */
	CHECK(game_start_level(&g, 3, 5));
	quiet(&g);
	with_curse(&g, CE_HEARTS, CT_KILL, -1, 5);
	g.p.hp = HP_HEART / 2; g.p.hurt = 0; g.p.bounce = 0;
	const uint32_t deaths = g.stats[GS_DEATHS];
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(g.stats[GS_DEATHS] == deaths + 1 && g.death_tick && g.p.hp == 0);

	/* items that use magic use twice as much */
	game_init(&g); quiet(&g);
	g.p.x = 50; g.p.y = 104; g.p.dir = 3; g.p.sel = USE_ROD; g.p.items = ITEM_ROD; g.p.magic = MAX_MAGIC;
	with_curse(&g, CE_MAGIC_COST, CT_KILL, -1, 5);
	step(&g, 0, IN_ITEM);
	CHECK(g.p.magic == MAX_MAGIC - 2 * ROD_COST);
	g.p.magic = 2 * ROD_COST - 1; g.events = 0;
	g.p.swing = 0;
	for (int i = 0; i < 30; i++) step(&g, 0, 0);
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && g.p.magic == 2 * ROD_COST - 1);

	/* the drain takes a quarter heart every 420 ticks and stops at two hearts; a heal starts the count over */
	game_init(&g); quiet(&g);
	g.p.hp = g.p.maxhp = 6 * HP_HEART;
	with_curse(&g, CE_DRAIN, CT_KILL, -1, 5);
	for (int i = 0; i < CURSE_DRAIN_DELAY - 1; i++) step(&g, 0, 0);
	CHECK(g.p.hp == 6 * HP_HEART);
	step(&g, 0, 0);
	CHECK(g.p.hp == 6 * HP_HEART - HP_HEART / 4);
	g.p.hp = 2 * HP_HEART + 1;
	for (int i = 0; i < CURSE_DRAIN_DELAY; i++) step(&g, 0, 0);
	CHECK(g.p.hp == 2 * HP_HEART);
	for (int i = 0; i < CURSE_DRAIN_DELAY; i++) step(&g, 0, 0);
	CHECK(g.p.hp == 2 * HP_HEART);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	for (int i = 0; i < 100; i++) step(&g, 0, 0);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(g.curse.drain == CURSE_DRAIN_DELAY - 1);

	/* attack and defense lose three points but never go below nothing */
	Player p = { .sword = 2, .shield = 2, .tunic = 1 };
	const int atk = game_attack(&p), def = game_defense(&p);
	p.curse_atk = CURSE_PENALTY; p.curse_def = CURSE_PENALTY;
	CHECK(game_attack(&p) == (atk > CURSE_PENALTY ? atk - CURSE_PENALTY : 0) && game_defense(&p) == (def > CURSE_PENALTY ? def - CURSE_PENALTY : 0));
	p.sword = 0; p.shield = 0; p.tunic = 0;
	CHECK(game_attack(&p) >= 0 && game_defense(&p) >= 0);

	/* the map is hidden */
	game_init(&g);
	CHECK(!game_no_map(&g));
	with_curse(&g, CE_MAP, CT_KILL, -1, 5);
	CHECK(game_no_map(&g));

	/* Tough enemies: one more energy index, applied once even with the challenge, and undone when the curse lifts */
	game_init(&g); quiet(&g);
	const float base = put(&g, 0, EN_OCTOROK, 100, 100)->energy;
	CHECK(!game_tough(&g));
	with_curse(&g, CE_TOUGH, CT_KILL, -1, 1);
	CHECK(game_tough(&g));
	const float tough = put(&g, 1, EN_OCTOROK, 100, 100)->energy;
	CHECK(tough > base);
	g.challenges = CH_TOUGH;
	CHECK(put(&g, 2, EN_OCTOROK, 100, 100)->energy == tough);
	g.challenges = 0;
	g.enemies[1].energy = tough;
	game_curse_task(&g, CT_KILL, -1, 1);
	CHECK(!g.curse.on && !game_tough(&g) && g.enemies[1].energy <= base);

	/* Lifting Tough clamps a Slarok to its own maximum, not the weaker Octorok maximum. */
	quiet(&g); g.level = 8;
	with_curse(&g, CE_TOUGH, CT_KILL, -1, 1);
	Enemy *strong = put(&g, 0, EN_OCTOROK, 100, 100);
	CHECK(strong->energy == combat_energy(6));
	game_curse_task(&g, CT_KILL, -1, 1);
	CHECK(strong->energy == combat_energy(5));
	clear_dialogue(&g);

	/* shops: the no-sale curse turns the pedestals down, the price curse doubles every price (at most 999) */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	CHECK(game_shop(&g, a));
	with_curse(&g, CE_PRICES, CT_KILL, -1, 5);
	CHECK(game_shop(&g, b));
	for (int i = 0; i < SHOP_ITEMS; i++) CHECK(b[i].what == a[i].what && b[i].price == g.stock[g.cy * DUN_GRID + g.cx][i].cursed_price && b[i].price >= a[i].price);
	with_curse(&g, CE_NO_SALE, CT_KILL, -1, 5);
	g.p.x = a[0].x; g.p.y = a[0].y; g.p.rupees = 500; g.events = 0;
	step(&g, 0, IN_ACTION);
	CHECK(g.dlg.active && strncmp(g.dlg.lines[0], "Beat it kid!", 12) == 0 && g.p.rupees == 500 && !((g.sold[g.cy * DUN_GRID + g.cx]) & 1));
	clear_dialogue(&g);
	curse_init(&g.curse);
	step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
	CHECK(g.p.rupees == 500 - a[0].price && (g.sold[g.cy * DUN_GRID + g.cx] & 1));

	/* a curse on attack or defense, saved with the run, comes back with its penalty */
	begin_ready(&g, BONUS_NONE, 0, 12);
	with_curse(&g, CE_DEFENSE, CT_COLLECT, CI_HEARTS, 7);
	g.curse.last_effect = CE_DEFENSE + 1; g.curse.last_task = CT_COLLECT + 1; g.curse.last_item = CI_HEARTS + 1; g.curse.drain = 77;
	g.p.bag = 2; g.p.antidotes = 2; g.p.food[0] = 1; g.p.food[2] = 3; g.p.food[4] = MAX_FOOD;
	CHECK(save_write(&g, "/tmp/doi_save_curse.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_curse.bin"));
	CHECK(h.curse.on && h.curse.effect == CE_DEFENSE && h.curse.task == CT_COLLECT && h.curse.item == CI_HEARTS && h.curse.count == 7 && h.curse.drain == 77);
	CHECK(h.curse.last_effect == CE_DEFENSE + 1 && h.curse.last_task == CT_COLLECT + 1 && h.curse.last_item == CI_HEARTS + 1);
	CHECK(h.p.curse_def == CURSE_PENALTY && h.p.curse_atk == 0 && h.p.bag == 2 && h.p.antidotes == 2);
	CHECK(h.p.food[0] == 1 && h.p.food[1] == 0 && h.p.food[2] == 3 && h.p.food[4] == MAX_FOOD);
	curse_init(&g.curse); g.p.curse_def = 0;
	CHECK(save_write(&g, "/tmp/doi_save_curse.bin"));
	with_curse(&h, CE_ATTACK, CT_KILL, -1, 5);
	CHECK(save_read(&h, "/tmp/doi_save_curse.bin") && !h.curse.on && h.p.curse_atk == 0 && h.p.curse_def == 0);
	remove("/tmp/doi_save_curse.bin");
}

static void curse_task_cases(void)
{
	static Game g;
	ShopItem a[SHOP_ITEMS];

	/* kills count towards the task and the last one lifts the curse with a message */
	game_init(&g); quiet(&g);
	with_curse(&g, CE_MAP, CT_KILL, -1, 2);
	g.p.x = 100; g.p.y = 100; g.p.dir = 3;
	put_still(&g, 0, EN_OCTOROK, 114, 100)->energy = 0.1f;
	swing(&g);
	for (int i = 0; i < 60; i++) { g.p.hurt = 1000; step(&g, 0, 0); }
	CHECK(!g.enemies[0].alive && g.curse.on && g.curse.count == 1);
	g.p.swing = 0;
	put_still(&g, 1, EN_OCTOROK, 114, 100)->energy = 0.1f;
	swing(&g);
	for (int i = 0; i < 60 && g.curse.on; i++) { g.p.hurt = 1000; step(&g, 0, 0); }
	CHECK(!g.curse.on && g.dlg.active && strncmp(g.dlg.lines[0], "Task completed!", 15) == 0);
	clear_dialogue(&g);
	game_curse_task(&g, CT_KILL, -1, 1);
	CHECK(!g.curse.on && !g.dlg.active); /* nothing to count once the curse is gone */

	/* another task does not count; a heart collect counts hearts and the container the container */
	game_init(&g); quiet(&g);
	with_curse(&g, CE_MAP, CT_COLLECT, CI_HEARTS, 2);
	game_curse_task(&g, CT_KILL, -1, 1);
	game_curse_task(&g, CT_COLLECT, CI_RUPEES, 40);
	CHECK(g.curse.on && g.curse.count == 2);
	g.p.hp = g.p.maxhp - 4 * HP_HEART;
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	g.pickups[1] = (Pickup){ g.p.x, g.p.y, PICK_HEART, 100, true, HP_HEART };
	step(&g, 0, 0);
	CHECK(!g.curse.on);
	with_curse(&g, CE_MAP, CT_COLLECT, CI_CONTAINER, 1);
	clear_dialogue(&g);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_CONTAINER, 100, true, 0 };
	step(&g, 0, 0);
	CHECK(!g.curse.on && g.p.maxhp == START_HP + HP_HEART);

	/* treasure: the chest that follows the curse counts, and the last chest still gives its heart or rupees */
	CHECK(game_start_level(&g, 3, 5));
	clear_dialogue(&g);
	with_curse(&g, CE_MAP, CT_TREASURE, -1, 1);
	open_chest(&g);
	CHECK(!g.curse.on && g.dlg.active);
	game_init(&g);
	CHECK(game_start_level(&g, 3, 5));
	clear_dialogue(&g);
	g.p.rupees = 0;
	with_curse(&g, CE_RUPEES, CT_TREASURE, -1, 1);
	g.looted[g.cy * DUN_GRID + g.cx] = 0;
	open_chest(&g);
	CHECK(!g.curse.on);

	/* buying counts */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	CHECK(game_shop(&g, a));
	with_curse(&g, CE_MAP, CT_BUY, -1, 1);
	g.p.x = a[0].x; g.p.y = a[0].y; g.p.rupees = 500;
	step(&g, 0, IN_ACTION); game_shop_answer(&g, true); finish_chest(&g);
	CHECK(!g.curse.on && g.p.rupees == 500 - a[0].price);

	/* the antidote lifts the curse and its penalty; without a curse it stays in the bag */
	game_init(&g); quiet(&g);
	g.p.antidotes = 1; g.p.sel = USE_ANTIDOTE; g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && g.p.antidotes == 1 && !g.dlg.active);
	with_curse(&g, CE_ATTACK, CT_KILL, -1, 9);
	g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK(!g.curse.on && g.p.antidotes == 0 && g.p.curse_atk == 0 && g.dlg.active && strncmp(g.dlg.lines[0], "Oof, tastes awful!", 18) == 0);
	CHECK(g.p.sel != USE_ANTIDOTE);
}

static void food_slot_cases(void)
{
	static Game g;

	/* the weakest meal that covers what is missing, else the strongest the player has */
	game_init(&g); quiet(&g);
	g.p.food[0] = 1; g.p.food[44] = 1; g.p.sel = USE_FOOD;
	g.p.hp = g.p.maxhp - 5;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.food[0] == 0 && g.p.food[44] == 1 && g.p.hp == g.p.maxhp);
	g.p.food[0] = 1; g.p.hp = g.p.maxhp - 20; g.events = 0;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.food[0] == 1 && g.p.food[44] == 0 && g.p.hp == g.p.maxhp);
	g.events = 0; g.p.sel = USE_FOOD; g.p.hp = g.p.maxhp;
	step(&g, 0, IN_ITEM);
	CHECK((g.events & EV_ERROR) && g.p.food[0] == 1); /* full health: nothing to eat for */
	g.p.hp = g.p.maxhp - 40;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.food[0] == 0 && g.p.hp == g.p.maxhp - 40 + FOOD_BASE_HEARTS * HP_HEART && g.p.sel == USE_BOMB);

	/* Distinct variants and bottles count as individual cases; an existing stack can grow at capacity. */
	game_init(&g); quiet(&g);
	g.p.items = ITEM_ALL; g.p.potions = 2;
	g.p.food[0] = 1; g.p.inventory[7] = (InventorySlot){ 13, 0, 1, 1 };
	CHECK(game_slots_used(&g.p) == 7 && game_slot_cap(&g) == 7);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_FOOD, 100, true, 2 };
	step(&g, 0, 0);
	CHECK(g.pickups[0].alive && g.p.food[2] == 0 && g.got == GOT_FULL);
	g.pickups[0].amount = 0;
	step(&g, 0, 0);
	CHECK(!g.pickups[0].alive && g.p.food[0] == 2 && game_slots_used(&g.p) == 7);
	g.p.bag = 1;
	CHECK(game_slot_cap(&g) == 12);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_FOOD, 100, true, 2 };
	step(&g, 0, 0);
	CHECK(!g.pickups[0].alive && g.p.food[2] == 1 && game_slots_used(&g.p) == 8);
	g.opt[GO_START_SLOTS] = 3; g.p.bag = 0;
	CHECK(game_slot_cap(&g) == 4);
	g.p.bag = MAX_BAG; g.opt[GO_START_SLOTS] = 0;
	CHECK(game_slot_cap(&g) == 18);
	memset(g.p.inventory, 0, sizeof g.p.inventory);
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) g.p.inventory[i] = (InventorySlot){ -1, -1, 0, 1 };

	/* A full bag opens the chest and leaves its exact food roll on the floor. */
	game_init(&g);
	CHECK(game_start_level(&g, 3, 5));
	with_curse(&g, CE_MAP, CT_TREASURE, -1, 2);
	memset(g.reward_limit, 20, sizeof g.reward_limit);
	g.reward_limit[13] = 0;
	g.p.items = ITEM_ALL; g.p.potions = 1; g.p.antidotes = 1; g.opt[GO_START_SLOTS] = 2;
	g.p.sword = MAX_SWORD; g.got = GOT_NONE; g.events = 0;
	const int cell = g.cy * DUN_GRID + g.cx;
	open_chest(&g);
	const GroundReward drop = g.ground_rewards[0];
	CHECK(g.tiles[6][7] == TILE_CHEST_OPEN && (g.looted[cell] & 1) &&
	    g.stats[GS_TREASURES] == 1 && g.reward_limit[40] == 19 && g.curse.count == 1);
	CHECK(drop.item.cls == 13 && drop.item.amount == 1 && drop.cell == cell &&
	    game_ground_reward_valid(drop) && !g.p.food[drop.item.variant]);
	const char *path = "/tmp/doi_ground_reward.bin";
	CHECK(save_write(&g, path));
	game_init(&g);
	CHECK(save_read(&g, path));
	remove(path);
	CHECK(!memcmp(&drop, &g.ground_rewards[0], sizeof drop) && (g.looted[cell] & 1));
	/* Returning to the room does not reroll the drop; walking across it on the wrong floor has no effect. */
	const int cx = g.cx, cy = g.cy;
	for (int j = 0; j < CELLS; j++) if (j != cell && g.dun.map[j / DUN_GRID][j % DUN_GRID] >= 0) {
		g.cx = j % DUN_GRID; g.cy = j / DUN_GRID; game_rebuild(&g); break;
	}
	g.cx = cx; g.cy = cy; game_rebuild(&g); quiet(&g);
	CHECK(!memcmp(&drop, &g.ground_rewards[0], sizeof drop));
	g.p.x = drop.x; g.p.y = drop.y; g.got = GOT_NONE;
	step(&g, 0, 0);
	CHECK(g.ground_rewards[0].item.amount == 1 && !g.p.food[drop.item.variant] && !(g.events & EV_ERROR));
	g.p.bag = 1;
	g.p.lower_floor = !drop.lower; step(&g, 0, 0);
	CHECK(g.ground_rewards[0].item.amount == 1 && !g.p.food[drop.item.variant]);
	g.p.lower_floor = drop.lower; step(&g, 0, 0);
	CHECK(g.ground_rewards[0].item.amount == 0 && g.got == GOT_FOOD &&
	    g.p.food[drop.item.variant] == 1 && g.reward_limit[40] == 19 && g.curse.count == 1);
	step(&g, 0, 0);
	CHECK(g.p.food[drop.item.variant] == 1);

	/* A shop chest is paid once even if its food cannot go straight into the bag. */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	const int shop_cell = g.cy * DUN_GRID + g.cx;
	g.stock[shop_cell][0] = (ShopOffer){ {45,0,1}, 50, 100 };
	ShopItem shop[SHOP_ITEMS];
	CHECK(game_shop(&g, shop) && !shop[0].sold);
	g.p.x = shop[0].x; g.p.y = shop[0].y; g.p.lower_floor = shop[0].lower; g.p.rupees = 100;
	with_curse(&g, CE_MAP, CT_TREASURE, -1, 2);
	memset(g.reward_limit, 20, sizeof g.reward_limit); g.reward_limit[13] = 0;
	g.p.items = ITEM_ALL; g.p.potions = 1; g.p.antidotes = 1; g.opt[GO_START_SLOTS] = 2; g.p.sword = MAX_SWORD;
	g.shop_pending = 1; game_shop_answer(&g, false);
	CHECK(!game_chest_holding(&g) && g.p.rupees == 100 && !g.sold[shop_cell]);
	g.shop_pending = 1; game_shop_answer(&g, true);
	CHECK(game_chest_holding(&g) && g.chest.x == g.p.x + 6 && g.chest.y == g.p.y + LINK_ORIGIN_Y - 19);
	CHECK(g.p.rupees == 50 && !g.ground_rewards[0].item.amount);
	for (int i = 0; i < CHEST_RISE_TICKS + CHEST_HOLD_TICKS - 1; i++) step(&g, 0, 0);
	CHECK(game_chest_holding(&g));
	finish_chest(&g);
	CHECK(!game_chest_holding(&g));
	CHECK(g.p.rupees == 50 && (g.sold[shop_cell] & 1) && g.curse.count == 1 &&
	    g.ground_rewards[0].item.cls == 13 && g.ground_rewards[0].item.amount == 1);
	g.shop_pending = 1; game_shop_answer(&g, true); finish_chest(&g);
	CHECK(g.p.rupees == 50 && g.curse.count == 1 && !g.ground_rewards[1].item.amount);
}

static void enemy_reward_cases(void)
{
	static Game g;
	game_init(&g); quiet(&g);
	const int types[] = { DROP_ORB, DROP_SODA, DROP_COUPON }, classes[] = {33,35,48};
	for (int i = 0; i < 3; i++) {
		game_drop_item_floor(&g, g.p.x, g.p.y, types[i], 18, g.p.lower_floor);
		const Pickup *k = &g.pickups[0];
		CHECK(k->alive && k->kind == PICK_REWARD && k->amount >> 16 == classes[i]);
		const int v = (k->amount >> 8) & 255, n = k->amount & 255;
		step(&g, 0, 0);
		int count = 0;
		for (int j = 0; j < INVENTORY_SLOT_COUNT; j++)
			if (g.p.inventory[j].item_class == classes[i] && g.p.inventory[j].item_index == v) count += g.p.inventory[j].amount;
		CHECK(!k->alive && count == n);
		CHECK(n >= 1 && n <= (i == 0 && v != 2 ? 2 : 1));
	}
	const int tiny_rerolls[] = { DROP_ORB, DROP_SODA, DROP_GEM, DROP_KINSTONE, DROP_LARGE_MAGIC };
	for (unsigned i = 0; i < sizeof tiny_rerolls / sizeof *tiny_rerolls; i++) {
		game_drop_item(&g, g.p.x, g.p.y, tiny_rerolls[i], 15);
		CHECK(g.pickups[0].alive && (g.pickups[0].kind == PICK_RUPEE ||
		    g.pickups[0].kind == PICK_HEART || g.pickups[0].kind == PICK_BOMBS));
		g.pickups[0].alive = false;
	}
	game_drop_item(&g, g.p.x, g.p.y, DROP_STOPWATCH, 18);
	CHECK(g.pickups[0].alive && g.pickups[0].kind != PICK_STOPWATCH);
	g.pickups[0].alive = false;
	g.challenges |= CH_NO_SHOPS;
	game_drop_item(&g, g.p.x, g.p.y, DROP_COUPON, 18);
	CHECK(!g.pickups[0].alive);
}

static void claw_food_cases(void)
{
	/* NovaClawPrizePool: food only when allowed, 19 of each other class without it */
	for (int food = 0; food < 2; food++)
		for (int heart = 0; heart < 2; heart++)
			for (int wish = 0; wish < 2; wish++) {
				const int n = claw_pool_size(food, heart, wish);
				CHECK(n == 95 + heart + wish);
				int foods = 0, classes[64] = { 0 };
				for (int i = 0; i < n; i++) {
					const int c = claw_pool_class(i, food, heart, wish);
					foods += c == CLASS_FOOD;
					classes[c % 64]++;
				}
				CHECK(foods == (food ? 75 : 0));
				CHECK(classes[CLASS_COUPON] == (food ? 4 : 19) && classes[CLASS_ORB] == (food ? 4 : 19) && classes[CLASS_WISH] == wish && classes[CLASS_CONTAINER] == heart);
			}
	/* a prize meal goes into the inventory when there is room, else it is eaten on the spot (unless health is cursed) */
	Arcade a;
	arcade_init(&a, 1);
	a.slot_cap = 5;
	Player p = { .hp = 8, .maxhp = 64 };
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) p.inventory[i] = (InventorySlot){ -1, -1, 0, 1 };
	CHECK(claw_award(&p, CLASS_FOOD, &a) == PRIZE_FOOD && p.food[4] + p.food[5] == 1 && p.hp == 8);
	p.items = ITEM_ALL; p.potions = 1; p.food[4] = p.food[5] = 0;
	/* Replacing the carried meal must clear its physical case as well. */
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) p.inventory[i] = (InventorySlot){ -1, -1, 0, 1 };
	CHECK(claw_award(&p, CLASS_FOOD, &a) == PRIZE_FOOD && p.food[4] + p.food[5] == 0 && p.hp == 8 + 2 * HP_HEART);
	a.no_heal = true; p.hp = 8;
	claw_award(&p, CLASS_FOOD, &a);
	CHECK(p.hp == 8);
	p.magic = 0; a.no_magic = true;
	claw_award(&p, CLASS_LARGE_MAGIC, &a);
	CHECK(p.magic == 0);
	a.no_magic = false;
	claw_award(&p, CLASS_LARGE_MAGIC, &a);
	CHECK(p.magic == 32);
	p.bag = 1; p.loot[LOOT_GEM] = 3; a.slot_cap = 8; const int gem = gem_pick_index(a.rng);
	CHECK(claw_award(&p, CLASS_GEM, &a) == PRIZE_GEM && p.gems[gem] == 1 && p.loot[LOOT_GEM] == 3);
	p.orbs[0] = 1; a.slot_cap = 8; CHECK(claw_award(&p, CLASS_ORB, &a) == PRIZE_ORB && p.orbs[2] == 1 && p.orb_kind == 2);
	a.rng = 14; a.slot_cap = 10;
	CHECK(claw_award(&p, CLASS_COUPON, &a) == PRIZE_COUPON && game_item_owned(&p, USE_COUPON));
	const int coupon = inventory_find_slot(p.inventory, p.bag, p.extra_start_slots, false, 48, 5, 3);
	CHECK(coupon >= 0 && p.inventory[coupon].item_class == 48 && p.inventory[coupon].amount == 1);
}

static bool enter_arena(Game *g, int level, uint32_t seed)
{
	game_init(g);
	if (!game_start_level(g, level, seed)) return false;
	for (int cy = 0; cy < DUN_GRID; cy++)
		for (int cx = 0; cx < DUN_GRID; cx++) {
			if (g->dun.map[cy][cx] != g->dun.boss_room || g->dun.boss_room < 0) continue;
			uint32_t seen[2] = { 0, 0 };
			return game_restore(g, level, seed, cx, cy, seen);
		}
	return false;
}

/* Plays the boss's own fight with Link kept alive and every blow that would count forced to land, until the boss falls. Returns the
   ticks it took, or -1 when it never did. */
static int slay(Game *g)
{
	Boss *b = &g->boss;
	for (int t = 0; t < 6000; t++) {
		g->p.hp = g->p.maxhp;
		g->p.x = 30; g->p.y = 190;
		if (b->alive) switch (b->kind) {
		case BOSS_ARMOS:
			for (int i = 0; i < 6; i++)
				if (b->pc[i].alive) { b->pc[i].energy = fminf(b->pc[i].energy, 0.1f); boss_hit_circle(g, WC_BOMB, b->pc[i].x, b->pc[i].y - 10, 30); }
			break;
		case BOSS_LANMOLA:
			for (int w = 0; w < 3; w++) {
				if (b->worm[w].phase == WORM_LIVE && b->worm[w].energy > 0.1f) b->worm[w].energy = 0.1f;
				b->worm[w].flash = 0; b->pc[w * 8].lock = 0;
				lanmola_hit(g, w * 8, WC_SWORD, b->pc[w * 8].x, b->pc[w * 8].y);
			}
			break;
		case BOSS_MOLDORM:
			if (b->energy > 0.1f) b->energy = 0.1f;
			g->p.bounce = 0;
			b->pc[4].lock = 0;
			moldorm_hit(g, 4, WC_SWORD, b->pc[4].x, b->pc[4].y); /* the tail ignores bombs */
			break;
		default:
			if (b->energy > 0.1f) b->energy = 0.1f;
			boss_hit_circle(g, WC_BOMB, b->x, b->y - AGHANIM_AY, 30);
			break;
		}
		step(g, 0, g->dlg.active ? IN_ACTION : 0);
		if (!b->alive && g->boss_dead) return t;
	}
	return -1;
}

static void interior_stair_cases(void)
{
	static Game g;
	game_init(&g); CHECK(game_start_level(&g, 3, 17)); quiet(&g);
	g.relief.nstairs = 1; g.relief.stairs[0] = (RtRect){ 96, 80, 32, 32, RT_STAIR_LOW_BOTTOM };
	g.p.x = 110; g.p.y = 76; g.p.state = PS_FREE;
	step(&g, IN_DOWN, 0);
	CHECK(g.stair_dir == DIR_DOWN + 1 && g.p.x == 112 && g.p.y == 76.5f && !game_can_open_menu(&g));
	for (int i = 0; i < 10; i++) step(&g, IN_LEFT, 0);
	CHECK(g.stair_dir == DIR_DOWN + 1 && g.p.x == 112 && g.p.y == 81.5f);
	for (int i = 0; i < 80 && g.stair_dir; i++) step(&g, 0, 0);
	CHECK(!g.stair_dir && g.p.y == 108 && g.p.x == 112 && g.p.lower_floor);
	g.p.y = 104; /* stand at the other end of the same flight */
	step(&g, IN_UP, 0);
	for (int i = 0; i < 80 && g.stair_dir; i++) step(&g, 0, 0);
	CHECK(!g.stair_dir && !g.p.lower_floor);
	/* Every orientation and both lengths work in both directions. A failed
	   landing must leave Link at the entry, on his original floor. */
	for (int side = 0; side < 4; side++) for (int length = 24; length <= 32; length += 8)
		for (int reverse = 0; reverse < 2; reverse++) {
			game_init(&g); CHECK(game_start_level(&g, 3, 17)); quiet(&g);
			const bool vertical = side % 2 == 0;
			g.relief = (RoomRelief){0};
			g.relief.nstairs = 1;
			g.relief.stairs[0] = (RtRect){96,80,vertical ? 32 : length,vertical ? length : 32,RT_STAIR_LOW_TOP+side};
			const bool low_start = side == 0 || side == 3;
			g.relief.split_floor = true;
			for(int yy=0;yy<ROWS*2;yy++)for(int xx=0;xx<COLS*2;xx++) {
				const int a=vertical?yy*8:xx*8, start=vertical?80:96;
				if(low_start?a<start+length:a>=start)
					g.relief.lower[yy/2][xx/2]|=1u<<((yy%2)*2+xx%2);
			}
			g.p.lower_floor = reverse ? !low_start : low_start;
			const bool origin = g.p.lower_floor;
			g.p.x = vertical ? 112 : reverse ? 96+length-1 : 96;
			g.p.y = (vertical ? reverse ? 80+length-1 : 80 : 96) - LINK_ORIGIN_Y;
			const unsigned key = vertical ? reverse ? IN_UP : IN_DOWN : reverse ? IN_LEFT : IN_RIGHT;
			step(&g, key, 0);
			CHECK(g.stair_dir);
			CHECK(!g.p.lower_floor); /* Upper collision and draw plane during the flight. */
			for (int i = 0; i < 80 && g.stair_dir; i++) step(&g, 0, 0);
			CHECK(!g.stair_dir && g.p.lower_floor != origin);
		}
	game_init(&g); CHECK(game_start_level(&g, 3, 17)); quiet(&g);
	g.relief = (RoomRelief){0}; g.relief.nstairs = 1;
	g.relief.stairs[0] = (RtRect){96,80,32,32,RT_STAIR_LOW_BOTTOM};
	g.p.x = 112; g.p.y = 76; g.p.lower_floor = false;
	g.tiles[7][7] = TILE_HOLE;
	step(&g, IN_DOWN, 0);
	CHECK(!g.stair_dir && !g.p.lower_floor); /* no forced plunge at the exit */
	g.tiles[7][7] = 0;
	g.p.x = 112; g.p.y = 76;
	step(&g, IN_DOWN, 0); CHECK(g.stair_dir);
	g.tiles[6][7] = 5; /* an obstacle appears after the flight was checked */
	for (int i = 0; i < 80 && g.stair_dir; i++) step(&g, 0, 0);
	CHECK(!g.stair_dir && !g.p.lower_floor && g.p.x == 112 && g.p.y == 76);
}

static void final_gate_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	CHECK(game_start_level(&g, DUN_LEVELS, 11));
	const DunRoom *hall = &g.dun.rooms[g.dun.entrance];
	const int cx = hall->gx, cy = hall->gy, cell = cy * DUN_GRID + cx;
	CHECK(game_restore(&g, DUN_LEVELS, 11, cx, cy, g.seen));
	const int door = g.edges[SIDE_TOP].pos[0] / TILE;
	CHECK(g.relief.exact_outline && g.tiles[0][door] == 9 && !g.boss.alive);
	g.p.x = ROOM_W / 2; g.p.y = 121; g.p.state = PS_FREE; g.p.dir = DIR_UP;
	for (int i = 0; i < 4 && !g.final_gate_tick; i++) step(&g, IN_UP, 0);
	CHECK(g.final_gate_tick > 0 && !game_can_open_menu(&g));
	const float y = g.p.y;
	int impacts = 0;
	for (int n = 0; n <= FINAL_GATE_TICKS && g.final_gate_tick; n++) {
		g.events = 0;
		step(&g, IN_UP, 0);
		if (g.events & EV_BOMB_BLOW) impacts++;
	}
	CHECK(impacts == 3 && g.p.y == y && !g.final_gate_tick && (g.looted[cell] & LOOTED_FINAL_GATE) && g.tiles[0][door] == 0);
	CHECK(save_write(&g, "/tmp/doi_final_gate.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_final_gate.bin") && h.tiles[0][door] == 0 && (h.looted[cell] & LOOTED_FINAL_GATE));
	for (int n = 0; n < 150 && !h.boss.alive; n++) step(&h, IN_UP, 0);
	CHECK(h.relief.exact_outline && h.boss.alive && h.boss.kind == BOSS_AGHANIM && h.cy == cy - 1);
	for (int n = 0; n < 90 && (h.trans.active || h.auto_t); n++) step(&h, 0, 0);
	CHECK(h.tiles[ROWS - 1][door] == 9 && game_player_free(&h, h.p.x, h.p.y));
	h.p.items = ITEM_BOW | ITEM_LAMP | ITEM_MASTER_KEY;
	h.p.sword = 3; h.p.shield = 2; h.p.bombs = 5; h.p.quiver = 12; h.p.bag = 2;
	h.p.rupees = 71; h.p.hp = h.p.maxhp;
	h.p.inventory[12] = (InventorySlot){ 38, 0, 1, 1 };
	for (int n = 0; n < 40 && !h.dlg.active; n++) step(&h, IN_DOWN, IN_ITEM);
	CHECK(h.dlg.active && h.boss.intro_phase == AG_INTRO_FIRST_LINE && h.p.bombs == 5 && !game_can_open_menu(&h));
	const float arena_y = h.p.y;
	for (int n = 0; n < 900 && h.boss.intro_phase; n++) step(&h, IN_DOWN, IN_ACTION);
	CHECK(h.p.y == arena_y && !h.boss.intro_phase && h.boss.disarmed);
	CHECK(!h.p.items && !h.p.sword && !h.p.shield && !h.p.bombs && !h.p.quiver && !h.p.bag && h.p.inventory[12].item_class == -1);
	CHECK(h.p.rupees == 71 && h.p.hp == h.p.maxhp);
	step(&h, 0, IN_SWORD);
	CHECK(!h.p.swing);
	h.boss.bombs[0] = (RedBomb){ .x = h.p.x, .y = h.p.y + LINK_ORIGIN_Y - 10, .alive = true, .fuse = 80, .state = RB_LAND };
	step(&h, 0, IN_ACTION);
	CHECK(h.boss.carry == 1 && h.p.state == PS_LIFT);
	for (int n = 0; n < LIFT_TICKS; n++) step(&h, 0, 0);
	CHECK(h.p.carry);
	step(&h, 0, IN_ACTION);
	CHECK(!h.boss.carry && !h.p.carry && h.boss.bombs[0].state == RB_THROWN);
	remove("/tmp/doi_final_gate.bin");
	roomtpl_unload();
}

static bool walk_out(Game *g);

static void boss_cases(void)
{
	static Game g, h;
	static const int levels[4] = { 3, 7, 11, 13 }, kinds[4] = { BOSS_ARMOS, BOSS_LANMOLA, BOSS_MOLDORM, BOSS_AGHANIM };
	for (int i = 0; i < 4; i++) {
		CHECK(enter_arena(&g, levels[i], 5 + i));
		CHECK(g.boss.alive && g.boss.kind == kinds[i] && game_boss_health(&g) == 1);
		int enemies = 0, sealed = 0;
		for (int k = 0; k < MAX_ENEMIES; k++) enemies += g.enemies[k].alive;
		for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) sealed += g.tiles[y][x] == 9;
		CHECK(enemies == 0 && (i == 3 || sealed > 0));
		g.p.maxhp = 40 * HP_HEART / 8; g.p.hp = g.p.maxhp;
		g.events = 0;
		const int ticks = slay(&g);
		printf("boss %d falls after %d ticks\n", kinds[i], ticks);
		CHECK(ticks > 0 && !g.boss.alive && g.boss_dead);
		int left = 0;
		for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) left += g.tiles[y][x] == 9;
		CHECK(left == 0 && (i == 3 ? !g.pickups[0].alive : g.pickups[0].alive && g.pickups[0].kind == PICK_CONTAINER));
		if (i == 3) {
			for (int k = 0; k < FINAL_WIN_TICKS && !g.won; k++) { g.p.hp = g.p.maxhp; step(&g, 0, 0); }
			CHECK(g.won);
			CHECK(game_new_cycle(&g, 9) && g.level == 1 && !g.won && g.p.maxhp == 40 * HP_HEART / 8);
			continue;
		}
		/* the heart container adds a heart once, and a rebuilt screen does not offer a second one */
		g.p.x = g.pickups[0].x; g.p.y = g.pickups[0].y; g.p.maxhp = 10 * HP_HEART; g.p.hp = 4 * HP_HEART;
		step(&g, 0, 0);
		CHECK(g.p.maxhp == 11 * HP_HEART && g.p.hp == g.p.maxhp && g.container_taken && (g.events & EV_CONTAINER));
		game_rebuild(&g);
		CHECK(!g.pickups[0].alive && !g.boss.alive);
		CHECK(save_write(&g, "/tmp/doi_save_boss.bin"));
		game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_save_boss.bin") && h.boss_dead && h.container_taken && !h.boss.alive);
		CHECK(walk_out(&h) && h.tent && h.level == levels[i]);
		CHECK(save_write(&h, "/tmp/doi_save_boss.bin"));
		game_init(&g);
		CHECK(save_read(&g, "/tmp/doi_save_boss.bin") && g.tent &&
		      g.p.hp == 11 * HP_HEART && g.p.maxhp == 11 * HP_HEART);
		CHECK(walk_out(&g) && !g.tent && g.level == levels[i] + 1);
	}
}

static int mask_pixels(const Mask *m)
{
	int n = 0;
	for (int y = m->t; y <= m->b; y++) for (int x = m->l; x <= m->r; x++) n += mask_pixel(m, x, y);
	return n;
}

static int box_area(const Mask *m) { return (m->r - m->l + 1) * (m->b - m->t + 1); }

/* Link lands on (100, 100) with an octorok `dx` pixels to the right, one frame later: true if the contact hurt him. */
static bool touch_hurts(int dx)
{
	static Game g;
	game_init(&g);
	quiet(&g);
	g.p.x = 100; g.p.y = 100; g.p.hurt = 0;
	put_still(&g, 0, EN_OCTOROK, 100 + dx, 100);
	step(&g, 0, 0);
	return g.p.hp < START_HP;
}

/* Swings facing `dir` with an octorok at (x, y); true if the blade hurt it at any frame of the swing. */
static bool swing_hits(int dir, float x, float y)
{
	static Game g;
	game_init(&g);
	quiet(&g);
	g.p.x = 100; g.p.y = 100; g.p.dir = dir; g.p.hurt = 1000;
	put_still(&g, 0, EN_OCTOROK, x, y)->energy = 99;
	step(&g, 0, IN_SWORD);
	for (int f = 0; f < 16; f++) {
		if (g.enemies[0].energy < 99) return true;
		step(&g, 0, 0);
	}
	return false;
}

/* Armos stands at (bx, by) walking, with every other knight far away, and Link at (px, py); true if one frame of contact hurt him. */
static bool boss_touch_hurts(float bx, float by, float px, float py)
{
	static Game g;
	game_init(&g);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.level = 3;
	boss_spawn(&g);
	for (int i = 0; i < 6; i++) { g.boss.pc[i].x = 1000; g.boss.pc[i].y = 1000; g.boss.pc[i].state = 5; }
	g.boss.state = 5;
	for (int i = 0; i < 8; i++) g.boss.alarm[i] = 0;
	g.boss.pc[0].x = bx; g.boss.pc[0].y = by;
	g.p.x = px; g.p.y = py; g.p.hurt = 0; g.p.maxhp = 40 * HP_HEART; g.p.hp = g.p.maxhp;
	step(&g, 0, 0);
	return g.p.hp < g.p.maxhp;
}

/* The pixel masks recovered from the original sprites decide every collision. */
static void mask_cases(void)
{
	static const Mask DOT = { 0, 0, 0, 0, 0, 0, 0, NULL };

	/* Link: his own mask is the 16x16 wall box; enemies test against the 12x12 sLink_HitBox */
	CHECK(MASK_LINK_WALL.l == -8 && MASK_LINK_WALL.r == 7 && MASK_LINK_WALL.t == -14 && MASK_LINK_WALL.b == 1);
	CHECK(mask_pixels(&MASK_LINK_WALL) == 256 && mask_pixels(&MASK_LINK_HIT[0]) == 144);
	CHECK(box_area(&MASK_LINK_HIT[0]) == 144 && MASK_LINK_HIT[0].l == -5 && MASK_LINK_HIT[0].b == 1);

	/* precise masks have holes, rectangular ones do not */
	for (int i = 0; i < 4; i++) { const int n = mask_pixels(&MASK_SWORD[i]); CHECK(n > 8 && n < box_area(&MASK_SWORD[i])); }
	CHECK(mask_pixels(&MASK_MOLDORM[0]) < box_area(&MASK_MOLDORM[0]));
	CHECK(mask_pixels(&MASK_MOLDORM[2]) < box_area(&MASK_MOLDORM[2]));
	CHECK(mask_pixels(&MASK_MOLDORM[1]) == box_area(&MASK_MOLDORM[1]));
	for (int i = 0; i < 4; i++) CHECK(mask_pixels(&MASK_ENEMY[i]) == box_area(&MASK_ENEMY[i]));
	CHECK(!mask_pixel(&MASK_SWORD[0], 100, 100) && !mask_pixel(&MASK_LINK_HIT[0], -6, 0));

	/* two 12x12 boxes touch when one pixel overlaps, and no sooner */
	CHECK(mask_overlap(&MASK_LINK_HIT[0], 50, 50, &MASK_LINK_HIT[0], 61, 50));
	CHECK(!mask_overlap(&MASK_LINK_HIT[0], 50, 50, &MASK_LINK_HIT[0], 62, 50));
	CHECK(!mask_overlap(&MASK_LINK_HIT[0], 50, 50, &MASK_LINK_HIT[0], 50, 62));

	/* the blade pixels follow image_xscale and image_angle: mirror and quarter turn move a single pixel exactly */
	int x0 = 0, y0 = 0;
	for (int y = MASK_SWORD[0].t; y <= MASK_SWORD[0].b && !x0; y++)
		for (int x = MASK_SWORD[0].l; x <= MASK_SWORD[0].r; x++)
			if (mask_pixel(&MASK_SWORD[0], x, y)) { x0 = x; y0 = y; break; }
	CHECK(x0 != 0);
	CHECK(mask_overlap_xf(&MASK_SWORD[0], 100, 100, 1, 1, 0, &DOT, 100 + x0, 100 + y0));
	CHECK(!mask_overlap_xf(&MASK_SWORD[0], 100, 100, 1, 1, 0, &DOT, 100 - x0 - 1, 100 + y0) || mask_pixel(&MASK_SWORD[0], -x0 - 1, y0));
	CHECK(mask_overlap_xf(&MASK_SWORD[0], 100, 100, -1, 1, 0, &DOT, 100 - x0 - 1, 100 + y0));
	CHECK(mask_overlap_xf(&MASK_SWORD[0], 100, 100, 1, 1, 90, &DOT, 100 + y0, 100 - x0 - 1));

	/* a bomb blast is a circle over the mask's pixels */
	CHECK(mask_overlap_circle(&MASK_ENEMY[EN_ZOL], 60, 60, 60, 60, 1));
	CHECK(mask_overlap_circle(&MASK_ENEMY[EN_ZOL], 60, 60, 76, 60, 11));
	CHECK(!mask_overlap_circle(&MASK_ENEMY[EN_ZOL], 60, 60, 76, 60, 9));

	/* enemies hurt Link through the 12x12 hit box: octorok pixels -6..5 against Link's -5..6 */
	CHECK(touch_hurts(0) && touch_hurts(12) && touch_hurts(-10));
	CHECK(!touch_hurts(13) && !touch_hurts(-11));

	/* Armos hurts Link through its own 23x23 sprite mask */
	CHECK(!boss_touch_hurts(128, 100, 90, 100) && boss_touch_hurts(128, 100, 120, 100));

	/* the blade hurts only what its pixels cover and only in front of Link */
	CHECK(swing_hits(3, 108, 100) && swing_hits(3, 100, 100));
	CHECK(!swing_hits(3, 96, 100) && swing_hits(3, 130, 100) && !swing_hits(3, 140, 100));
	CHECK(swing_hits(0, 100, 90));
	CHECK(!swing_hits(0, 100, 112));

	/* a wall box of 16 pixels cannot enter a 15-pixel gap but fits a 16-pixel one */
	static Game g;
	game_init(&g);
	memset(g.tiles, 0, sizeof g.tiles);
	for (int x = 0; x < COLS; x++) { g.tiles[5][x] = 1; g.tiles[7][x] = 1; }
	CHECK(game_player_free(&g, 100, 6 * TILE + 10) && !game_player_free(&g, 100, 6 * TILE + 9) && !game_player_free(&g, 100, 6 * TILE + 11));
}

/* Flood-fills the positions Link's 16x16 wall box can reach, one pixel at a time and without the move assist, from the free
   spot nearest the room centre. Every open edge tile must lead to a position that triggers the room change. Returns the number
   of open edges that cannot be reached. */
static int unreachable_exits(const Game *g)
{
	enum { PAD = 14, W = ROOM_W + 2 * PAD, H = ROOM_H + 2 * PAD };
	static uint8_t seen[H][W];
	static int queue[W * H];
	memset(seen, 0, sizeof seen);
	int sx = -1, sy = -1;
	for (int d = 0; d < 120 && sx < 0; d++)
		for (int oy = -d; oy <= d && sx < 0; oy++)
			for (int ox = -d; ox <= d; ox++)
				if ((abs(ox) == d || abs(oy) == d) && game_player_free(g, ROOM_W / 2 + ox, ROOM_H / 2 + oy)) { sx = ROOM_W / 2 + ox; sy = ROOM_H / 2 + oy; break; }
	if (sx < 0) return 99;
	int head = 0, tail = 0;
	queue[tail++] = (sy + PAD) * W + sx + PAD;
	seen[sy + PAD][sx + PAD] = 1;
	bool exit_side[4] = { false, false, false, false };
	while (head < tail) {
		const int x = queue[head] % W - PAD, y = queue[head] / W - PAD;
		head++;
		if (y < 4) exit_side[SIDE_TOP] = true;
		if (y > ROOM_H - 4) exit_side[SIDE_BOTTOM] = true;
		if (x < 4) exit_side[SIDE_LEFT] = true;
		if (x > ROOM_W - 4) exit_side[SIDE_RIGHT] = true;
		if (y < 4 || y > ROOM_H - 4 || x < 4 || x > ROOM_W - 4) continue; /* the game leaves the room here */
		static const int STEP[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (int k = 0; k < 4; k++) {
			const int nx = x + STEP[k][0], ny = y + STEP[k][1];
			if (nx < -PAD || ny < -PAD || nx >= ROOM_W + PAD || ny >= ROOM_H + PAD || seen[ny + PAD][nx + PAD]) continue;
			if (!game_player_free(g, nx, ny)) continue;
			seen[ny + PAD][nx + PAD] = 1;
			queue[tail++] = (ny + PAD) * W + nx + PAD;
		}
	}
	int missed = 0;
	for (int i = 0; i < COLS; i++) {
		const float cx = i * TILE + TILE / 2, cy = ROOM_H - TILE / 2;
		if (!game_wall(g, cx, TILE / 2) && !exit_side[SIDE_TOP]) missed++;
		if (!game_wall(g, cx, cy) && !exit_side[SIDE_BOTTOM]) missed++;
	}
	for (int j = 0; j < ROWS; j++) {
		const float cy = j * TILE + TILE / 2;
		if (!game_wall(g, TILE / 2, cy) && !exit_side[SIDE_LEFT]) missed++;
		if (!game_wall(g, ROOM_W - TILE / 2, cy) && !exit_side[SIDE_RIGHT]) missed++;
	}
	return missed;
}

/* The 16x16 wall mask must not trap Link: every opening in a village room and in generated dungeon rooms stays reachable. */
/* Dark rooms: which screens are dark, what lights them, and the torches and wall fixtures of oTorch and oWallLight. */
static bool goto_torch(Game *g)
{
	for (int cy = 0; cy < DUN_GRID; cy++)
		for (int cx = 0; cx < DUN_GRID; cx++) {
			if (g->dun.map[cy][cx] < 0 || dungeon_cell_kind(&g->dun, cx, cy) != ROOM_NORMAL) continue;
			const uint32_t seen[2] = { 0, 0 };
			if (!game_restore(g, g->level, g->seed, cx, cy, seen)) continue;
			for (int y = 0; y < ROWS; y++)
				for (int x = 0; x < COLS; x++)
					if (g->tiles[y][x] == 6) return true;
		}
	return false;
}

static void dark_cases(const char *tpl)
{
	static Game g;
	static LightSet ls;
	CHECK(roomtpl_load(tpl)); /* the torches come with the room templates */
	Setup s;
	setup_defaults(&s);
	s.opt[GO_DARKNESS] = 2;
	begin_setup_ready(&g, &s, 5);
	CHECK(game_start_level(&g, 3, 5) && game_room_dark(&g) && !game_no_lights(&g));
	clear_dialogue(&g);
	/* Link's light comes first, at his chest, 1.4 wide and a flicker more; the Lamp makes it 2.2 */
	int n = game_lights(&g, &ls);
	CHECK(n >= 1 && ls.n == n && ls.n <= LIGHT_MAX);
	CHECK(fabsf(ls.l[0].x - g.p.x) < 0.01f && fabsf(ls.l[0].y - (g.p.y + LINK_ORIGIN_Y - 6)) < 0.01f);
	float lo = 9, hi = 0;
	for (int i = 0; i < 400; i++) {
		step(&g, 0, 0);
		game_lights(&g, &ls);
		if (ls.l[0].radius < lo) lo = ls.l[0].radius;
		if (ls.l[0].radius > hi) hi = ls.l[0].radius;
	}
	CHECK(lo >= 1.4f - 0.001f && hi <= 1.4f + 0.18f + 0.001f && hi > lo + 0.01f);
	g.p.items |= ITEM_LAMP;
	game_lights(&g, &ls);
	CHECK(ls.l[0].radius >= 2.2f - 0.001f && ls.l[0].radius <= 2.2f + 0.181f);
	g.p.items &= ~ITEM_LAMP;

	/* a lit screen has no pass at all, and the outside is never dark */
	setup_defaults(&s);
	begin_setup_ready(&g, &s, 5);
	CHECK(game_start_level(&g, 1, 5) && !game_room_dark(&g) && game_lights(&g, &ls) == 0);
	game_init(&g);
	CHECK(!game_room_dark(&g) && game_lights(&g, &ls) == 0);

	/* the Save Tent is always dark, lit by its own fire */
	setup_defaults(&s);
	begin_setup_ready(&g, &s, 5);
	CHECK(game_start_level(&g, 3, 5));
	g.tent = true;
	CHECK(game_room_dark(&g));
	g.tent = false;

	/* torches: lit in a lit room; in a dark one 45% of them are, and A against another one lights it, ramping up to full */
	s.opt[GO_DARKNESS] = 2;
	begin_setup_ready(&g, &s, 7);
	CHECK(game_start_level(&g, 3, 7) && goto_torch(&g) && game_room_dark(&g));
	clear_dialogue(&g);
	int tx = -1, ty = -1, lit = 0, unlit = 0;
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) {
			if (g.tiles[y][x] != 6) continue;
			CHECK(g.torch[y][x] == 0 || g.torch[y][x] == TORCH_LIT);
			if (g.torch[y][x]) lit++; else { unlit++; tx = x; ty = y; }
		}
	/* some cell of this level holds a dark torch to light: look for one if this cell has none */
	for (uint32_t seed = 1; tx < 0 && seed < 60; seed++) {
		begin_setup_ready(&g, &s, seed);
		if (!game_start_level(&g, 3, seed) || !goto_torch(&g)) continue;
		clear_dialogue(&g);
		for (int y = 0; y < ROWS; y++)
			for (int x = 0; x < COLS; x++)
				if (g.tiles[y][x] == 6 && !g.torch[y][x]) { tx = x; ty = y; }
	}
	CHECK(tx >= 0 && lit + unlit > 0);
	int before = game_lights(&g, &ls);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = (float)(tx * TILE + 8); g.p.y = (float)(ty * TILE + 8 + 14 + 6); g.p.dir = DIR_UP;
	if (game_wall(&g, g.p.x, g.p.y)) { g.p.y = (float)(ty * TILE + 8 - 14 - 6); g.p.dir = DIR_DOWN; }
	/* the sword does not light a torch */
	step(&g, 0, IN_SWORD);
	CHECK(g.torch[ty][tx] == 0);
	for (int i = 0; i < 40; i++) step(&g, 0, 0);
	g.p.state = PS_FREE;
	step(&g, 0, IN_ACTION);
	CHECK((g.events & EV_FIRE) && g.torch[ty][tx] >= 1);
	const int first = g.torch[ty][tx];
	step(&g, 0, 0);
	CHECK(g.torch[ty][tx] > first || g.torch[ty][tx] == TORCH_LIT);
	game_lights(&g, &ls);
	for (int i = 0; i < TORCH_RAMP + 2; i++) step(&g, 0, 0);
	CHECK(g.torch[ty][tx] == TORCH_LIT && game_lights(&g, &ls) > before);
	/* the torch stays lit when Link leaves and returns */
	{
		const int cx = g.cx, cy = g.cy;
		g.p.x = tx < COLS / 2 ? 216 : 40; g.p.y = 100; /* a rebuild clears the tiles round Link */
		game_rebuild(&g);
		CHECK(g.cx == cx && g.cy == cy && g.torch[ty][tx] == TORCH_LIT);
	}

	/* No lights: every screen is dark, no torch stands, every fixture is dead and the Lamp is not on offer */
	setup_defaults(&s);
	s.opt[GO_DARKNESS] = 3;
	begin_setup_ready(&g, &s, 9);
	CHECK(game_start_level(&g, 2, 9) && game_no_lights(&g) && game_room_dark(&g));
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) CHECK(g.tiles[y][x] != 6);
	for (int sd = 0; sd < 4; sd++) CHECK(g.wlight[sd] != WL_LIT);
	begin_ready(&g, BONUS_NONE, CH_DARK, 9);
	CHECK(game_start_level(&g, 2, 9) && game_no_lights(&g));
	for (int sd = 0; sd < 4; sd++) CHECK(g.wlight[sd] != WL_LIT);

	/* wall fixtures burn in a lit room, and only some of them in a dark one */
	setup_defaults(&s);
	int fixtures = 0;
	for (uint32_t seed = 1; seed <= 30 && !fixtures; seed++) {
		begin_setup_ready(&g, &s, seed);
		CHECK(game_start_level(&g, 1, seed) && !game_room_dark(&g));
		for (int sd = 0; sd < 4; sd++) {
			CHECK(g.wlight[sd] != WL_OFF);
			fixtures += g.wlight[sd] == WL_LIT;
		}
	}
	CHECK(fixtures > 0);
	s.opt[GO_DARKNESS] = 2;
	int burning = 0;
	for (uint32_t seed = 1; seed <= 30; seed++) {
		begin_setup_ready(&g, &s, seed);
		if (!game_start_level(&g, 3, seed)) continue;
		int k = 0;
		for (int sd = 0; sd < 4; sd++) k += g.wlight[sd] == WL_LIT;
		CHECK(k <= 3);
		burning += k;
	}
	CHECK(burning > 0);

	/* An acquired lamp takes no slot. Use an explicit saved stock fixture. */
	CHECK(enter_kind(&g, ROOM_SHOP, NULL));
	g.p.items = ITEM_ALL & ~ITEM_LAMP;
	g.stock[g.cy * DUN_GRID + g.cx][0] = (ShopOffer){ {24,0,1}, 60, 120 };
	ShopItem lamp[SHOP_ITEMS];
	CHECK(game_shop(&g, lamp));
	g.p.x = lamp[0].x; g.p.y = lamp[0].y; g.p.dir = 0; g.p.rupees = 100;
	const int slots = game_slots_used(&g.p);
	step(&g, 0, IN_ACTION); game_shop_answer(&g, true);
	CHECK(g.got == GOT_LAMP && (g.p.items & ITEM_LAMP) && game_slots_used(&g.p) == slots);
	{
		static LightSet ls2;
		g.opt[GO_DARKNESS] = 2; /* exercise the Lamp in a dark room regardless of the room seed */
		game_lights(&g, &ls2);
		bool wide = false;
		for (int i = 0; i < ls2.n; i++) wide |= ls2.l[i].radius > 2.0f && ls2.l[i].r == 0.6f;
		CHECK(wide); /* Link's light grows from 1.4 to 2.2 with the Lamp */
	}
	CHECK(enter_kind(&g, ROOM_SECRET_TREASURE, NULL));
	g.p.items = ITEM_ALL;
	setup_defaults(&s);
	s.opt[GO_DARKNESS] = 3;
	begin_setup_ready(&g, &s, 5);
	for (int tries = 0; tries < 6; tries++) {
		if (!game_start_level(&g, 2 + tries % 3, (uint32_t)(5 + tries))) continue;
		CHECK(game_no_lights(&g));
	}
	roomtpl_unload();
}

static void reach_cases(void)
{
	static Game g;
	int rooms = 0, bad = 0;
	game_init(&g);
	/* the check itself must notice a wall in front of an opening */
	game_enter_room(&g, 0);
	CHECK(unreachable_exits(&g) == 0);
	for (int y = 1; y < ROWS - 1; y++) g.tiles[y][COLS - 2] = 1;
	CHECK(unreachable_exits(&g) > 0);
	for (int r = 0; r < rooms_count(); r++) {
		game_enter_room(&g, r);
		rooms++;
		if (unreachable_exits(&g)) { bad++; printf("unreachable exit in village room %d\n", r); }
	}
	for (int level = 1; level <= 13; level++)
		for (uint32_t seed = 1; seed <= 3; seed++) {
			if (!game_start_level(&g, level, seed)) continue;
			for (int cy = 0; cy < DUN_GRID; cy++)
				for (int cx = 0; cx < DUN_GRID; cx++) {
					if (g.dun.map[cy][cx] < 0) continue;
					uint32_t cells[2] = { 0, 0 };
					if (!game_restore(&g, level, seed, cx, cy, cells)) continue;
					rooms++;
					if (unreachable_exits(&g)) { bad++; printf("unreachable exit in level %d seed %u cell %d,%d\n", level, seed, cx, cy); }
				}
		}
	CHECK(rooms > 50 && bad == 0);
}

/* A swing with the button kept down, run to the tick where the blade stays out (NovaSwordFinishSwing). */
static void ready_sword(Game *g, int sword)
{
	game_init(g);
	quiet(g);
	g->p.x = 100; g->p.y = 100; g->p.dir = 3; g->p.sword = sword;
	step(g, IN_SWORD, IN_SWORD);
	for (int i = 0; i < SWING_TICKS; i++) step(g, IN_SWORD, 0);
}

static void spin_cases(void)
{
	static Game g;

	/* the blade stays out after a swing while the button is held: slow walking, a locked facing, hurt by contact */
	ready_sword(&g, 2);
	CHECK(g.p.swing == 0 && g.p.sword_mode == SM_CHARGE && g.p.sword_t == 0 && SWING_FRAME(&g.p) == 6 && SWING_HITTING(&g.p));
	float x0 = g.p.x, y0 = g.p.y;
	step(&g, IN_SWORD | IN_LEFT, 0);
	CHECK(g.p.dir == 3 && fabsf((x0 - g.p.x) - 1.25f) < 0.01f); /* 20/16 straight, not the 1.5 of walking */
	step(&g, IN_SWORD | IN_LEFT | IN_UP, 0);
	CHECK(g.p.dir == 3 && fabsf((y0 - g.p.y) - 0.8125f) < 0.01f); /* 13/16 on each axis of a diagonal */
	step(&g, 0, 0);
	CHECK(g.p.sword_mode == SM_NONE && g.p.sword_t == 0 && g.p.dir == 3); /* letting go early puts it away */

	/* a hold of 47 ticks is one short, and a basic sword never charges at all */
	for (int level = 0; level < 3; level += 2) {
		ready_sword(&g, level);
		for (int i = 0; i < (level ? CHARGE_TICKS - 1 : 3 * CHARGE_TICKS); i++) step(&g, IN_SWORD, 0);
		step(&g, 0, 0);
		CHECK(g.p.sword_mode == SM_NONE); /* no spin */
	}

	/* the enemy behind Link is safe from the blade and from the charge, but not from the spin */
	ready_sword(&g, 2);
	Enemy *e = put_still(&g, 0, EN_OCTOROK, 86, 100);
	e->energy = 99;
	for (int i = 0; i < CHARGE_TICKS; i++) { g.p.hurt = 10000; step(&g, IN_SWORD, 0); }
	CHECK(g.p.sword_mode == SM_CHARGE && g.p.sword_t == CHARGE_TICKS && e->energy == 99);
	g.events = 0;
	g.p.hurt = 10000;
	step(&g, 0, 0);
	CHECK(g.p.sword_mode == SM_SPIN && (g.events & EV_SWORD));
	CHECK(e->energy < 99);
	/* Link turns down, left, up and right, a quarter every 4 ticks, and faces as before when it ends */
	static const int turn[16] = { 3, 1, 1, 1, 2, 2, 2, 2, 0, 0, 0, 0, 3, 3, 3, 3 };
	for (int t = 1; t < SPIN_TICKS; t++) {
		g.p.hurt = 10000;
		step(&g, IN_LEFT | IN_UP, 0); /* the controls do not steer a spin */
		CHECK(g.p.sword_mode == SM_SPIN && g.p.sword_t == t && g.p.dir == turn[t]);
	}
	step(&g, 0, 0);
	CHECK(g.p.sword_mode == SM_NONE && g.p.dir == 3 && g.p.swing == 0);

	/* the spin carries the last velocity of the charge, and the circle grows with the sword */
	ready_sword(&g, 2);
	g.p.sword = 5;
	for (int i = 0; i < CHARGE_TICKS; i++) step(&g, IN_SWORD | IN_LEFT, 0);
	const float before = g.p.x;
	step(&g, 0, 0);
	step(&g, 0, 0);
	CHECK(g.p.sword_mode == SM_SPIN && g.p.x < before - 1.5f);
	quiet(&g);
	g.p.x = 60; g.p.y = 100;
	put_still(&g, 0, EN_OCTOROK, g.p.x + 26, g.p.y)->energy = 99; /* its near edge is 20 px off: beyond 16 + 2, inside 16 + 5 */
	CHECK(game_sword_hits(&g.p, enemy_mask(&g.enemies[0]), g.enemies[0].x, g.enemies[0].y, true));
	g.p.sword = 2;
	CHECK(!game_sword_hits(&g.p, enemy_mask(&g.enemies[0]), g.enemies[0].x, g.enemies[0].y, true));

	/* a hit on Link ends the spin on the spot */
	g.p.hurt = 0; g.p.bounce = 0;
	CHECK(g.p.sword_mode == SM_SPIN);
	game_link_hit(&g, g.p.x + 10, g.p.y, 1.0f, 10, 0.5f);
	CHECK(g.p.sword_mode == SM_NONE && g.p.dir == 3 && g.p.bounce > 0);
}

/* A master sword and a full heart row, Link on the open floor facing right with nothing around. */
static void beam_ready(Game *g)
{
	game_init(g);
	quiet(g);
	g->p.x = 100; g->p.y = 100; g->p.dir = DIR_RIGHT; g->p.sword = BEAM_SWORD;
	g->p.hp = g->p.maxhp; g->p.hurt = 100000;
}

/* oSwordBeam: sent by a master sword swing at full health, one at a time, 4.5 pixels a tick, armed from its fifth tick. */
static void beam_cases(void)
{
	static Game g;

	/* only the master sword, and only with every heart full, and not at a charge or a spin */
	for (int sword = 0; sword < BEAM_SWORD; sword++) {
		beam_ready(&g);
		g.p.sword = sword;
		step(&g, 0, IN_SWORD);
		CHECK(!g.beam.alive && !(g.events & EV_BEAM));
	}
	beam_ready(&g);
	g.p.hp = g.p.maxhp - 1;
	step(&g, 0, IN_SWORD);
	CHECK(!g.beam.alive);
	beam_ready(&g);
	step(&g, 0, IN_SWORD);
	CHECK(g.beam.alive && (g.events & EV_BEAM) && g.beam.t == 1 && g.beam.dir == DIR_RIGHT);
	CHECK(fabsf(g.beam.x - 104.5f) < 0.01f && fabsf(g.beam.y - 98) < 0.01f); /* oLink.y - 6, one step on */
	g.events = 0;
	step(&g, 0, 0);
	CHECK(fabsf(g.beam.x - 109) < 0.01f && !(g.events & EV_BEAM));
	for (int d = 0; d < 4; d++) {
		beam_ready(&g);
		g.p.dir = d;
		step(&g, 0, IN_SWORD);
		CHECK(fabsf(g.beam.vx - (float)DIR_DX[d] * 4.5f) < 0.01f && fabsf(g.beam.vy - (float)DIR_DY[d] * 4.5f) < 0.01f);
	}

	/* one beam at a time: a second swing sends none while the first flies, and the sound comes back every 14 ticks */
	beam_ready(&g);
	step(&g, 0, IN_SWORD);
	int sounds = 0, last = 0;
	for (int i = 0; i < 28; i++) {
		g.events = 0;
		step(&g, 0, i == SWING_TICKS ? IN_SWORD : 0);
		if (g.events & EV_BEAM) { sounds++; last = g.beam.t; }
	}
	CHECK(g.beam.alive && g.beam.t == 29 && sounds == 2 && last == 29 && fabsf(g.beam.x - (100 + 4.5f * 29)) < 0.01f);

	/* a wall counts from the fifth tick; it stops the beam two ticks after the first touch and a hit effect marks the place */
	beam_ready(&g);
	g.tiles[6][8] = 1; /* x 128..144, beside the beam's row */
	step(&g, 0, IN_SWORD);
	for (int i = 0; i < 3; i++) step(&g, 0, 0);
	CHECK(g.beam.t == 4 && g.beam.x == 118 && g.beam.wall < 0); /* its disc already reaches the tile (118 + 12 > 128), unarmed */
	step(&g, 0, 0);
	CHECK(g.beam.t == 5 && g.beam.wall == BEAM_WALL_TICKS);
	step(&g, 0, 0);
	CHECK(g.beam.alive && g.beam.t == 6 && fabsf(g.beam.x - 127) < 0.01f);
	step(&g, 0, 0);
	CHECK(!g.beam.alive && g.beam_hit[0].alive && fabsf(g.beam_hit[0].x - 131.5f) < 0.01f && g.beam_hit[0].t == 0);
	for (int i = 0; i < BEAM_HIT_TICKS - 1; i++) step(&g, 0, 0);
	CHECK(g.beam_hit[0].alive && game_beam_hit_frame(&g.beam_hit[0]) == 3);
	step(&g, 0, 0);
	CHECK(!g.beam_hit[0].alive);

	/* a hole does not block it, a pot breaks and lets it through, a torch lights and stops it */
	beam_ready(&g);
	g.tiles[6][8] = 2;
	g.tiles[6][10] = 5;
	step(&g, 0, IN_SWORD);
	g.events = 0;
	for (int i = 0; i < 12; i++) step(&g, 0, 0);
	CHECK(g.beam.alive && g.beam.wall < 0 && g.tiles[6][10] == 0 && g.tiles[6][8] == 2);
	beam_ready(&g);
	g.tiles[6][9] = 6;
	step(&g, 0, IN_SWORD);
	for (int i = 0; i < 12; i++) step(&g, 0, 0);
	CHECK(!g.beam.alive && g.torch[6][9] != 0);

	/* the disc of its mask, not a 24 x 24 box: a tile that meets only the box's corner leaves it alone */
	beam_ready(&g);
	g.tiles[5][8] = 1;
	g.beam = (Beam){ 119, 104, 0, 0, DIR_RIGHT, 5, -1, true };
	step(&g, 0, 0);
	CHECK(g.beam.alive && g.beam.wall < 0);
	g.beam = (Beam){ 121, 104, 0, 0, DIR_RIGHT, 5, -1, true };
	step(&g, 0, 0);
	CHECK(g.beam.wall == BEAM_WALL_TICKS);

	/* the walls of the room: 20 pixels in, the beam is gone even where nothing blocks it */
	beam_ready(&g);
	g.p.x = 30; g.p.dir = DIR_LEFT;
	step(&g, 0, IN_SWORD);
	CHECK(g.beam.alive && g.beam.x < 30);
	step(&g, 0, 0);
	CHECK(g.beam.alive);
	step(&g, 0, 0);
	CHECK(!g.beam.alive && g.beam_hit[0].alive);

	/* an enemy takes it as the spin's blow: damaged, the beam gone at once; one that is dying lets it pass */
	beam_ready(&g);
	Enemy *e = put_still(&g, 0, EN_OCTOROK, 170, 98);
	e->energy = 99;
	step(&g, 0, IN_SWORD);
	for (int i = 0; i < 4; i++) { CHECK(g.beam.alive && e->energy == 99); step(&g, 0, 0); }
	for (int i = 0; i < 30 && g.beam.alive; i++) step(&g, 0, 0);
	CHECK(!g.beam.alive && g.beam_hit[0].alive && g.beam_hit[0].x < 170);
	step(&g, 0, 0);
	CHECK(e->energy < 99 && e->energy > 99 - 10); /* the blow is taken on the enemy's next update */
	beam_ready(&g);
	e = put_still(&g, 0, EN_OCTOROK, 170, 98);
	e->energy = 0.01f;
	step(&g, 0, IN_SWORD);
	for (int i = 0; i < 20; i++) step(&g, 0, 0);
	CHECK(g.beam.alive && g.beam.x > 190);

	/* a blow of Link's sword that lands destroys it too */
	beam_ready(&g);
	e = put_still(&g, 0, EN_OCTOROK, 114, 100);
	e->energy = 99;
	swing(&g);
	CHECK(e->energy < 99 && !g.beam.alive && g.beam_hit[0].alive);

	/* a new screen leaves no beam behind */
	beam_ready(&g);
	step(&g, 0, IN_SWORD);
	game_rebuild(&g);
	CHECK(!g.beam.alive);
}

/* The beam outside: bushes fall to it, the entrance wall stops it, and its disc is measured against the oWall boxes. */
static void outside_beam_cases(void)
{
	static Game g;
	begin_ready(&g, BONUS_NONE, 0, 123);
	CHECK(go_north(&g));
	g.p.sword = BEAM_SWORD; g.p.hp = g.p.maxhp; g.p.hurt = 100000;
	g.beam = (Beam){ 196, 76, -4.5f, 0, DIR_LEFT, 4, -1, true }; /* below the castle wall, over both rows of bushes */
	step(&g, 0, 0);
	CHECK(!g.bush_alive[7] && !g.bush_alive[6] && g.bush_alive[5] && g.beam.alive && g.beam.wall < 0); /* cut, and it flies on */
	for (int i = 0; i < 30 && g.beam.alive; i++) step(&g, 0, 0);
	for (int i = 0; i < OUTSIDE_BUSH_TOTAL; i++) CHECK(!g.bush_alive[i]);
	CHECK(!g.beam.alive && g.beam_hit[0].alive && g.beam_hit[0].x < 84); /* the wall of the wood at x < 72 */
	/* the screen's edge in the camera's margin: 16 pixels beyond it */
	g.beam = (Beam){ 128, -12, 0, -4.5f, DIR_UP, 1, -1, true };
	step(&g, 0, 0);
	CHECK(!g.beam.alive);
	/* the entrance wall of the start screen */
	begin_ready(&g, BONUS_NONE, 0, 123);
	g.p.hurt = 100000;
	g.beam = (Beam){ 88, 190, 0, 4.5f, DIR_DOWN, 4, -1, true };
	for (int i = 0; i < 4; i++) step(&g, 0, 0);
	CHECK(g.beam.alive && g.beam.wall < 0 && g.beam.y == 208);
	step(&g, 0, 0);
	CHECK(g.beam.wall == BEAM_WALL_TICKS);
}

/* F10: the templates of a class come in a shuffled order and none repeats until all were drawn. */
static void sequence_cases(void)
{
	static Game g, h;
	for (int cls = 0; cls < 6; cls++) {
		int n = dungeon_template_count(cls);
		for (int round = 0; round < 3; round++) {
			bool seen[64] = { false };
			for (int i = 0; i < n; i++) {
				int t = dungeon_sequence(77, cls, round * n + i);
				CHECK(t >= 0 && t < n && !seen[t]);
				seen[t] = true;
			}
		}
	}
	bool differs = false;
	for (int i = 0; i < 20; i++) differs |= dungeon_sequence(1, 0, i) != dungeon_sequence(2, 0, i);
	CHECK(differs && dungeon_sequence(1, 0, 5) == dungeon_sequence(1, 0, 5) && dungeon_sequence(1, 0, -1) == -1);
	/* the second round is another order, and the last template of one round does not open the next */
	int n0 = dungeon_template_count(0), same = 0;
	for (int i = 0; i < n0; i++) same += dungeon_sequence(9, 0, i) == dungeon_sequence(9, 0, n0 + i);
	CHECK(same < n0 / 2);
	/* starting level 1 over and over walks the whole class without a repeat */
	game_init(&g);
	bool used[64] = { false };
	for (int i = 0; i < n0; i++) {
		CHECK(game_start_level(&g, 1, 100 + (uint32_t)i));
		CHECK(g.tmpl >= 0 && !used[g.tmpl] && g.dun.template_index == g.tmpl);
		used[g.tmpl] = true;
	}
	CHECK(g.seq_pos[0] == n0);
	/* levels 4 and 5 share a class, so they take consecutive templates */
	game_init(&g);
	CHECK(game_start_level(&g, 4, 5));
	int first = g.tmpl;
	CHECK(game_start_level(&g, 5, 6) && g.tmpl != first && g.seq_pos[3] == 2);
	/* An active save keeps the template and order. A finished run cannot be saved. */
	CHECK(save_write(&g, "/tmp/doi_save_seq.bin"));
	int t = g.tmpl, pos = g.seq_pos[3];
	g.p.hp = 1;
	game_link_hit(&g, g.p.x + 5, g.p.y, 1, 4, 8);
	CHECK(g.death_tick && g.tmpl == t && g.seq_pos[3] == pos && !save_write(&g, "/tmp/doi_save_seq.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_seq.bin"));
	CHECK(h.tmpl == g.tmpl && h.seq_seed == g.seq_seed && h.seq_pos[3] == g.seq_pos[3] && h.dun.template_index == g.dun.template_index);
	CHECK(game_start_level(&g, 7, 9) && game_start_level(&h, 7, 9) && g.tmpl == h.tmpl);
	remove("/tmp/doi_save_seq.bin");
}

/* Puts Link on the level's stairs and walks him through them; true when the level or the tent changed. */
static bool walk_out(Game *g)
{
	static const uint32_t go[4] = { IN_UP, IN_RIGHT, IN_DOWN, IN_LEFT };
	g->boss_dead = true;
	for (int cy = 0; cy < DUN_GRID; cy++)
		for (int cx = 0; cx < DUN_GRID; cx++) {
			if (g->dun.map[cy][cx] < 0) continue;
			g->cx = cx; g->cy = cy;
			game_rebuild(g);
			for (int side = 0; side < 4; side++) for (int k = 0; k < g->edges[side].n; k++) {
				if (g->edges[side].status[k] != DOOR_EXIT) continue;
				const int pos = g->edges[side].pos[k];
				for (int i = 0; i < MAX_ENEMIES; i++) g->enemies[i].alive = false;
				g->p.x = side == SIDE_LEFT ? 28 : side == SIDE_RIGHT ? ROOM_W - 28 : (float)pos;
				g->p.y = side == SIDE_TOP ? 28 : side == SIDE_BOTTOM ? ROOM_H - 28 : (float)pos + 2;
				g->p.lower_floor = g->edges[side].lower[k] != 0;
				int level = g->level;
				bool tent = g->tent;
				for (int n = 0; n < 80 && g->level == level && g->tent == tent; n++) step(g, go[side], 0);
				return g->level != level || g->tent != tent;
			}
		}
	return false;
}

static void tent_cases(void)
{
	static Game g, h;
	static const bool tents[14] = { 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0 };
	for (int l = 0; l < 14; l++) CHECK(game_tent_after(l) == tents[l]);
	/* one screen, the entrance on top and a way out; nothing hostile, and no boss even after the level of a boss */
	Dungeon d;
	CHECK(dungeon_build_tent(&d, 3) && d.level == 3 && d.nrooms == 1 && d.entrance == 0 && d.exit_room == 0);
	CHECK(d.rooms[0].ndoors == 2 && d.rooms[0].gw == 1 && d.rooms[0].gh == 1);
	game_init(&g);
	CHECK(game_start_level(&g, 3, 11));
	g.p.hp = 5;
	CHECK(walk_out(&g));
	CHECK(g.tent && g.level == 3 && g.p.hp == 5 && !g.boss.alive && g.tiles[TENT_Y][TENT_X] == 11 && g.tiles[TENT_Y + 1][TENT_X + 1] == 11);
	for (int i = 0; i < MAX_ENEMIES; i++) CHECK(!g.enemies[i].alive);
	/* the entrance does not lead out */
	step(&g, IN_UP, 0);
	for (int t = 0; t < 40; t++) step(&g, IN_UP, 0);
	CHECK(g.tent && g.level == 3);
	/* the tent is solid, and A offers the save only to a Link facing it from the left */
	g.p.x = TENT_X * TILE - 14; g.p.y = TENT_Y * TILE + 12; g.p.dir = DIR_RIGHT; g.tent_ask = false;
	for (int t = 0; t < 30; t++) step(&g, IN_RIGHT, 0);
	CHECK(g.p.x < TENT_X * TILE);
	g.p.dir = DIR_RIGHT;
	step(&g, 0, IN_ACTION);
	CHECK(g.tent_ask);
	g.tent_ask = false;
	g.p.x = TENT_X * TILE + 8; g.p.y = (TENT_Y + 2) * TILE + 12; g.p.dir = DIR_UP;
	step(&g, 0, IN_ACTION);
	CHECK(!g.tent_ask);
	g.p.x = TENT_X * TILE - 14; g.p.y = TENT_Y * TILE + 12; g.p.dir = DIR_RIGHT;
	step(&g, 0, IN_SWORD);
	CHECK(!g.tent_ask);
	/* a save made here resumes in the tent */
	g.p.rupees = 77;
	CHECK(save_write(&g, "/tmp/doi_save_tent.bin"));
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save_tent.bin"));
	CHECK(h.tent && h.level == 3 && h.p.hp == 5 && h.p.rupees == 77 && h.tiles[TENT_Y][TENT_X] == 11 && h.tmpl == g.tmpl && h.seq_pos[2] == g.seq_pos[2]);
	for (int i = 0; i < MAX_ENEMIES; i++) CHECK(!h.enemies[i].alive);
	CHECK(h.p.y < ROOM_H / 2 && game_player_free(&h, h.p.x, h.p.y));
	/* the way out leads to the next level, with the health the player had */
	CHECK(walk_out(&h));
	CHECK(!h.tent && h.level == 4 && h.p.hp == 5 && h.p.rupees == 77);
	/* level 4 has no tent behind it; level 5 has one and then leads to 6; 11 has one, 12 has none */
	CHECK(walk_out(&h) && !h.tent && h.level == 5);
	CHECK(walk_out(&h) && h.tent && h.level == 5);
	CHECK(walk_out(&h) && !h.tent && h.level == 6);
	CHECK(save_write(&h, "/tmp/doi_village_test.bin")); game_init(&g);
	CHECK(save_read(&g, "/tmp/doi_village_test.bin") && g.level == 6);
	CHECK(walk_out(&h) && !h.tent && h.level == 7);
	remove("/tmp/doi_village_test.bin");
	CHECK(game_start_level(&h, 12, 5) && walk_out(&h) && !h.tent && h.level == 13);
	CHECK(game_start_level(&h, 11, 5) && walk_out(&h) && h.tent && h.level == 11 && walk_out(&h) && !h.tent && h.level == 12);
	/* The complete staircase sequence keeps every playable level in order. */
	game_init(&h); CHECK(game_start_level(&h, 1, 103));
	h.p.keys = 2;
	for (int level = 1; level < DUN_LEVELS; level++) {
		CHECK(h.level == level && !h.tent);
		CHECK(walk_out(&h));
		if (tents[level]) {
			CHECK(h.level == level && h.tent);
			CHECK(walk_out(&h));
		}
		CHECK(h.level == level + 1 && !h.tent && h.p.keys == 2);
	}
	/* a save taken inside a level is no tent save */
	CHECK(game_start_level(&g, 4, 9));
	CHECK(save_write(&g, "/tmp/doi_save_tent.bin"));
	CHECK(save_read(&h, "/tmp/doi_save_tent.bin") && !h.tent && h.level == 4);
	remove("/tmp/doi_save_tent.bin");
}

/* A cell and a side Link can walk out of: through a door, or (open) into the next cell of the same big room. The game is left in
   that cell with the interior cleared, and `pos` is a place along the edge where the opening is. */
static bool find_crossing(Game *g, int side, bool open, int *pos)
{
	const bool h = side == SIDE_LEFT || side == SIDE_RIGHT;
	game_init(g);
	for (int level = 1; level <= DUN_LEVELS; level++)
		for (uint32_t seed = 1; seed < 30; seed++) {
			if (!game_start_level(g, level, seed)) continue;
			for (int cy = 0; cy < DUN_GRID; cy++)
				for (int cx = 0; cx < DUN_GRID; cx++) {
					if (g->dun.map[cy][cx] < 0 || dungeon_same_room(&g->dun, cx, cy, side) != open) continue;
					uint32_t seen[2] = { 0, 0 };
					if (!game_restore(g, level, seed, cx, cy, seen)) continue;
					quiet(g);
					for (int q = 48; q < (h ? ROOM_H : ROOM_W) - 48; q++) { /* clear of the walls along the way */
						float x = side == SIDE_LEFT ? 4 : side == SIDE_RIGHT ? ROOM_W - 4 : (float)q;
						float y = side == SIDE_TOP ? 4 : side == SIDE_BOTTOM ? ROOM_H - 4 : (float)q;
						int nx, ny;
						if (game_player_free(g, x, y) && dungeon_cross(&g->dun, cx, cy, side, q, &nx, &ny) == DUN_MOVE) { *pos = q; return true; }
					}
				}
		}
	return false;
}

/* CheckRoomTransition and the camera scroll: where Link is taken over, how long the scroll takes, and the walk out of the door. */
static void scroll_case(int side, bool open)
{
	static Game g;
	static const uint32_t go[4] = { IN_UP, IN_RIGHT, IN_DOWN, IN_LEFT };
	const bool h = side == SIDE_LEFT || side == SIDE_RIGHT;
	int pos;
	if (!find_crossing(&g, side, open, &pos)) { printf("FAIL scroll: no crossing for side %d open %d\n", side, open); fails++; return; }
	if (!open) {
		const DunSide *edge = &g.edges[side];
		int centre = -1;
		for (int k = 0; k < edge->n; k++)
			if (abs(edge->pos[k] - pos) < DUN_DOOR_HALF) centre = edge->pos[k];
		CHECK(centre >= 0);
		if (centre >= 0) {
			const float x = side == SIDE_LEFT ? 8 : ROOM_W - 8;
			const float y = side == SIDE_TOP ? 8 : ROOM_H - 8;
			CHECK(!game_wall(&g, h ? x : centre - 8, h ? centre - 8 : y));
			CHECK(!game_wall(&g, h ? x : centre + 7, h ? centre + 7 : y));
			CHECK(game_wall(&g, h ? x : centre - 9, h ? centre - 9 : y));
			CHECK(game_wall(&g, h ? x : centre + 8, h ? centre + 8 : y));
		}
	} else {
		/* An internal seam must leave the adjacent exterior wall intact. */
		int before = (side + 3) % 4, after = (side + 1) % 4;
		for (int n = 0; n < 2; n++) {
			int other = n ? after : before;
			if (g.edges[other].kind == DUN_OPEN) continue;
			float x = side == SIDE_LEFT || other == SIDE_LEFT ? 0 : ROOM_W - 1;
			float y = side == SIDE_TOP || other == SIDE_TOP ? 0 : ROOM_H - 1;
			CHECK(game_wall(&g, x, y));
		}
	}
	const int cx = g.cx, cy = g.cy;
	g.p.dir = side == SIDE_TOP ? 0 : side == SIDE_RIGHT ? 3 : side == SIDE_BOTTOM ? 1 : 2;
	g.p.x = side == SIDE_LEFT ? 80 : side == SIDE_RIGHT ? ROOM_W - 80 : (float)pos;
	g.p.y = side == SIDE_TOP ? 90 : side == SIDE_BOTTOM ? ROOM_H - 90 : (float)pos;
	g.p.hurt = 0;
	CHECK(!g.trans.active && g.auto_t == 0);
	int n = 0;
	if(open){
		/* Inside one room there is no camera transition or automatic walk.
		   World-space Link moves continuously across the storage boundary. */
		while(g.cx==cx && g.cy==cy && n++<200){
			const float wx=g.cx*ROOM_W+g.p.x,wy=g.cy*ROOM_H+g.p.y;
			step(&g,go[side],0);
			CHECK(!g.trans.active && !g.auto_t);
			CHECK(fabsf(g.cx*ROOM_W+g.p.x-wx)<=1.51f && fabsf(g.cy*ROOM_H+g.p.y-wy)<=1.51f);
		}
		CHECK(g.cx==cx+T_SDX[side] && g.cy==cy+T_SDY[side]);
		return;
	}
	while (!g.trans.active && n++ < 200) step(&g, go[side], 0);
	CHECK(g.trans.active && g.trans.side == side && g.cx == cx + T_SDX[side] && g.cy == cy + T_SDY[side]);
	if (!g.trans.active) return;
	const float speed = open ? (h ? 0.8f : 1.4f) : side == SIDE_TOP ? 1.32f : 1.25f;
	const int dur = (h ? 64 : 60) / (open ? 2 : 1);
	const float dist = h ? ROOM_W : ROOM_H;
	CHECK(g.trans.dur == dur && g.trans.speed == speed && g.trans.dist == dist);
	/* Link was taken over just past the threshold: 16/16/28/28 between cells, 40/40/52/30 through a door (feet 4 below his position) */
	const float ex = side == SIDE_LEFT ? g.trans.sx : side == SIDE_RIGHT ? ROOM_W - g.trans.sx : side == SIDE_TOP ? g.trans.sy + 4 : ROOM_H - (g.trans.sy + 4);
	const float zone = open ? (h ? 16.0f : 28.0f) : (h ? 40.0f : side == SIDE_TOP ? 52.0f : 30.0f);
	CHECK(ex < zone && ex >= zone - 1.51f);
	/* he stays outside the new cell's frame at first and walks on at the transition's pace while the camera moves */
	const float before = h ? g.p.x : g.p.y;
	CHECK(fabsf(before - ((h ? g.trans.sx : g.trans.sy) - (h ? T_SDX[side] : T_SDY[side]) * dist)) < 0.01f);
	quiet(&g);
	int ticks = 0;
	while (g.trans.active && ticks < dur + 5) { step(&g, h ? IN_UP : IN_LEFT, 0); ticks++; }
	CHECK(ticks == dur && !g.trans.active && g.auto_t == 12 - (side == SIDE_TOP ? 1 : 0));
	const float after = h ? g.p.x : g.p.y;
	const float want = (h ? g.trans.sx : g.trans.sy) - (h ? T_SDX[side] : T_SDY[side]) * (dist - speed * (float)dur);
	CHECK(fabsf(after - want) < 1.5f);
	/* the walk out of the door ignores the controls, then they come back */
	const int auto_t = g.auto_t;
	const float lat = h ? g.p.y : g.p.x;
	for (int i = 0; i < auto_t; i++) step(&g, h ? IN_DOWN : IN_RIGHT, 0);
	CHECK(g.auto_t == 0);
	const float lat_after = h ? g.p.y : g.p.x;
	CHECK(fabsf(lat_after - lat) < 0.01f);
	const float walked = ((h ? g.p.x : g.p.y) - after) * (h ? T_SDX[side] : T_SDY[side]);
	CHECK(walked > 0 && walked <= auto_t * 1.5f + 0.01f);
	step(&g, h ? IN_DOWN : IN_RIGHT, 0);
	CHECK((h ? g.p.y : g.p.x) > lat_after);
}

static void room_camera_cases(void)
{
	static Game g, original, view;
	game_init(&g);
	g.level = 1; g.outside = g.tent = false; g.dun.nrooms = 1;
	memset(g.dun.map, -1, sizeof g.dun.map);
	g.dun.rooms[0] = (DunRoom){.gx=1,.gy=2,.gw=2,.gh=2};
	for (int y = 2; y < 4; y++) for (int x = 1; x < 3; x++) g.dun.map[y][x] = 0;
	g.cx = 1; g.cy = 2; g.p.x = 240; g.p.y = 210;
	RoomCamera c = camera_room(&g);
	CHECK(c.x == 112 && c.y == 80);
	CHECK(camera_cell_visible(c, 0, 0) && camera_cell_visible(c, 1, 0) &&
	    camera_cell_visible(c, 0, 1) && camera_cell_visible(c, 1, 1));
	CHECK(!camera_cell_visible(c, -1, 0) && !camera_cell_visible(c, 0, -1));
	g.cx = 2; g.cy = 3; g.p.x = 240; g.p.y = 210;
	c = camera_room(&g); CHECK(c.x == 0 && c.y == 16);
	g.cx = 1; g.cy = 2; g.p.x = 16; g.p.y = 16;
	c = camera_room(&g); CHECK(c.x == 0 && c.y == 0);
	g.tent = true; g.p.x = 240; g.p.y = 210;
	c = camera_room(&g); CHECK(c.x == 0 && c.y == 0);
	g.tent = false;
	for (int side = 0; side < 4; side++) {
		DoorFramePart p[3]; camera_door_frame(side, p);
		const int w = side % 2 ? 24 : 32, h = side % 2 ? 32 : 24;
		int area = 0;
		for (int i = 0; i < 3; i++) {
			CHECK(p[i].x >= 0 && p[i].y >= 0 && p[i].x + p[i].w <= w && p[i].y + p[i].h <= h);
			CHECK(!(w/2 >= p[i].x && w/2 < p[i].x+p[i].w && h/2 >= p[i].y && h/2 < p[i].y+p[i].h));
			area += p[i].w * p[i].h;
		}
		CHECK(area == w * h - 16 * 16);
	}
	int pos;
	CHECK(find_crossing(&g, SIDE_RIGHT, true, &pos));
	original = g;
	int count = 0;
	for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
		if (!dx && !dy) continue;
		if (game_view_cell(&g, g.cx+dx, g.cy+dy, &view)) {
			CHECK(view.cx == g.cx+dx && view.cy == g.cy+dy && !view.trans.active);
			CHECK(view.p.x + dx * ROOM_W == g.p.x && view.p.y + dy * ROOM_H == g.p.y);
			count++;
		}
		CHECK(!memcmp(&g, &original, sizeof g));
	}
	CHECK(!game_view_cell(&g, -1, -1, &view) && !game_view_cell(&g, g.cx, g.cy, &g));
	CHECK(count > 0);
}

static void scroll_cases(void)
{
	for (int side = 0; side < 4; side++) {
		for (int open = 0; open < 2; open++) {
			const int before = fails;
			scroll_case(side, open);
			if (fails != before) printf("  (scroll side %d, open %d)\n", side, open);
		}
	}
	/* walking along a wall near the edge does not start a scroll, even inside the 40 pixels */
	static Game g;
	int pos;
	CHECK(find_crossing(&g, SIDE_LEFT, false, &pos));
	int row = -1;
	for (int y = 2; y < ROWS - 2 && row < 0; y++) if (g.tiles[y][0] == 1) row = y;
	CHECK(row > 0);
	const int cx = g.cx, cy = g.cy;
	g.p.x = 32; g.p.y = (float)(row * TILE + 8);
	for (int i = 0; i < 12; i++) step(&g, IN_LEFT, 0);
	CHECK(!g.trans.active && g.cx == cx && g.cy == cy);
	/* nor does standing in the doorway without walking towards it */
	g.p.x = 30; g.p.y = (float)pos;
	for (int i = 0; i < 12; i++) step(&g, IN_DOWN, 0);
	CHECK(!g.trans.active && g.cx == cx && g.cy == cy);
}

/* The large map (oMap): what shows with no map, with the map and with the compass, and the places it stays empty. */
static void map_cases(void)
{
	static Game g;
	static MapPlan p;
	Setup s;
	setup_defaults(&s);
	begin_setup_ready(&g, &s, 7);
	map_plan(&g, &p);
	CHECK(g.outside && p.empty && p.nmarks == 0);
	CHECK(game_start_level(&g, 3, 7));
	clear_dialogue(&g);
	map_plan(&g, &p);
	int visited = 0, unvisited = 0;
	for (int y = 0; y < DUN_GRID; y++)
		for (int x = 0; x < DUN_GRID; x++) {
			visited += p.shown[y][x] == MAP_VISITED;
			unvisited += p.shown[y][x] == MAP_UNVISITED;
		}
	/* Explored shows the rooms Link has been in, whole: the cells of a bigger room go together */
	CHECK(!p.empty && visited >= 1 && unvisited == 0 && p.shown[g.cy][g.cx] == MAP_VISITED && p.nmarks == 0 && p.ndoors == 0);
	for (int y = 0; y < DUN_GRID; y++)
		for (int x = 0; x < DUN_GRID; x++) {
			const int room = g.dun.map[y][x];
			if (room < 0 || g.dun.map[g.cy][g.cx] != room) continue;
			CHECK(p.shown[y][x] == MAP_VISITED);
		}
	for (int sd = 0; sd < 4; sd++) CHECK(((p.wall[g.cy][g.cx] >> sd) & 1) == !dungeon_same_room(&g.dun, g.cx, g.cy, sd));
	/* Link's mark sits in his cell, in proportion to where he stands */
	g.p.x = 0; g.p.y = 0;
	map_plan(&g, &p);
	CHECK(p.link_x == g.cx * MAP_CELL && p.link_y == g.cy * MAP_CELL);
	g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
	map_plan(&g, &p);
	CHECK(p.link_x == g.cx * MAP_CELL + MAP_CELL / 2 && p.link_y == g.cy * MAP_CELL + MAP_CELL / 2);
	g.p.x = 5000; g.p.y = -40;
	map_plan(&g, &p);
	CHECK(p.link_x >= g.cx * MAP_CELL && p.link_x <= (g.cx + 1) * MAP_CELL && p.link_y == g.cy * MAP_CELL);
	/* the map adds the other rooms, in the dim floor, but not the secret rooms, a shop or the boss arena */
	g.has_map = true;
	map_plan(&g, &p);
	unvisited = 0;
	for (int y = 0; y < DUN_GRID; y++)
		for (int x = 0; x < DUN_GRID; x++) {
			const int room = g.dun.map[y][x];
			if (p.shown[y][x] != MAP_UNVISITED) continue;
			unvisited++;
			CHECK(room >= 0 && !dungeon_room_secret(g.dun.rooms[room].kind) && g.dun.rooms[room].kind != ROOM_SHOP && room != g.dun.boss_room);
		}
	CHECK(unvisited > 0 && p.nmarks == 0 && p.ndoors == 0); /* the compass draws the doors and the markers */
	/* the compass: the doors, and the boss */
	g.has_compass = true;
	map_plan(&g, &p);
	int bosses = 0;
	for (int i = 0; i < p.nmarks; i++) bosses += p.marks[i].kind == MK_BOSS;
	CHECK(p.ndoors > 0 && g.dun.boss_room >= 0 && bosses == 1);
	for (int i = 0; i < p.ndoors; i++) CHECK(p.doors[i].x >= 0 && p.doors[i].x <= DUN_GRID * MAP_CELL && p.doors[i].y >= 0 && p.doors[i].y <= DUN_GRID * MAP_CELL);
	for (int i = 0; i < p.nmarks; i++) CHECK(p.marks[i].kind <= MK_POND && p.marks[i].x >= 0 && p.marks[i].x <= DUN_GRID * MAP_CELL);
	/* No Map (the challenge, the option or the Map curse) draws the frame alone, and so do the tent and the boss level without a plan */
	g.challenges |= CH_NO_MAP;
	map_plan(&g, &p);
	CHECK(p.empty && p.nmarks == 0 && p.ndoors == 0);
	g.challenges &= (uint8_t)~CH_NO_MAP;
	g.opt[GO_NO_MAP] = 1;
	map_plan(&g, &p);
	CHECK(p.empty);
	g.opt[GO_NO_MAP] = 0;
	map_plan(&g, &p);
	CHECK(!p.empty);
	g.tent = true;
	map_plan(&g, &p);
	CHECK(p.empty);
	g.tent = false;
	/* the fade: 0.18 a step up to 1, then down to 0 */
	float a = 0;
	int steps = 0;
	while (a < 1 && steps < 20) { CHECK(!map_fade_step(&a, false)); steps++; }
	CHECK(steps == 6 && a == 1);
	steps = 0;
	bool gone = false;
	while (!gone && steps < 20) { gone = map_fade_step(&a, true); steps++; }
	CHECK(gone && steps == 6 && a == 0);
}

/* The Map and Inventory presses need Link free: the original's NormalLinkState and no dialogue, transition or boss fight with the last boss. */
static void menu_gate_cases(void)
{
	static Game g;
	Setup s;
	setup_defaults(&s);
	begin_setup_ready(&g, &s, 9);
	CHECK(game_start_level(&g, 2, 9));
	clear_dialogue(&g);
	quiet(&g);
	CHECK(game_can_open_menu(&g));
	g.dlg.active = true; CHECK(!game_can_open_menu(&g)); g.dlg.active = false;
	g.intro = 5; CHECK(!game_can_open_menu(&g)); g.intro = 0;
	g.p.state = PS_LIFT; CHECK(!game_can_open_menu(&g)); g.p.state = PS_FREE;
	g.p.swing = 3; CHECK(!game_can_open_menu(&g)); g.p.swing = 0;
	g.p.shock = 2; CHECK(!game_can_open_menu(&g)); g.p.shock = 0;
	g.tent_ask = true; CHECK(!game_can_open_menu(&g)); g.tent_ask = false;
	g.won = true; CHECK(!game_can_open_menu(&g)); g.won = false;
	CHECK(game_can_open_menu(&g));

	/* Strafe (Facing_Check stops while it is held): Link walks and keeps the way he faces; a sword in hand already did */
	quiet(&g);
	g.p.x = 100; g.p.y = 120; g.p.dir = DIR_DOWN;
	const float x0 = g.p.x;
	for (int i = 0; i < 5; i++) step(&g, IN_RIGHT | IN_STRAFE, 0);
	CHECK(g.p.x > x0 && g.p.dir == DIR_DOWN);
	for (int i = 0; i < 3; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.p.dir == DIR_RIGHT);
	for (int i = 0; i < 3; i++) step(&g, IN_UP | IN_STRAFE, 0);
	CHECK(g.p.dir == DIR_RIGHT);
}

/* Ten new enemies: dungeon weights, vulnerable states, attacks, and recovery. */
static void pikit_items_cases(void)
{
	static Game g, h;
	for (int use = USE_BOOMERANG; use < USE_COUNT; use++) {
		game_init(&g); CHECK(game_start_level(&g, 5, 1123)); quiet(&g);
		g.p.x = 124; g.p.y = 95; g.p.rupees = g.p.bombs = g.p.quiver = 0; g.p.items = 0; g.p.sel = use;
		switch (use) {
		case USE_BOOMERANG: g.p.items = ITEM_BOOMERANG; break;
		case USE_BOW: g.p.items = ITEM_BOW; break;
		case USE_HOOKSHOT: g.p.items = ITEM_HOOKSHOT; break;
		case USE_ROD: g.p.rod_owned = 2; g.p.rod_kind = 1; g.p.rod_charges[1] = 7; break;
		case USE_POTION: g.p.potion_extra[0] = 2; g.p.potion_kind = 1; break;
		case USE_FOOD: g.p.food[2] = 2; break;
		case USE_ANTIDOTE: g.p.antidotes = 2; break;
		case USE_RING: g.p.rings = 4; g.p.ring_kind = 2; break;
		case USE_CAPE: g.p.items = ITEM_CAPE; break;
		case USE_ORB: g.p.orbs[1] = 2; g.p.orb_kind = 1; break;
		}
		static const int classes[USE_COUNT] = { 5, 6, 7, 19, 39, 36, 13, 36, 38, 9, 33, 35, 48 };
		static const int variants[USE_COUNT] = { 0, 0, 0, 0, 1, 1, 2, 3, 2, 0, 1, 26, 4 };
		g.p.inventory[7] = (InventorySlot){ classes[use], variants[use], 2, 1 };
		CHECK(game_item_owned(&g.p, use));
		Enemy *e = put(&g, 0, EN_PIKIT, 100, 100); e->state = ES_SHOOT; e->angle = 0; e->reach = 24; e->alarm[0] = 2;
		enemy_update(&g, e);
		bool stack_available = use == USE_FOOD || use == USE_ORB || use == USE_SODA || use == USE_COUPON;
		CHECK(e->stolen_kind == STOLEN_ITEM && e->stolen_item == use);
		CHECK(game_item_owned(&g.p, use) == stack_available && g.p.sel == (stack_available ? use : USE_BOMB));
		CHECK(e->stolen_slot == 8 && g.p.inventory[7].enabled == stack_available);
		if (use == USE_FOOD || use == USE_POTION || use == USE_ANTIDOTE || use == USE_ORB || use == USE_SODA || use == USE_COUPON) {
			CHECK(e->stolen_unit && g.p.inventory[7].amount == 1);
			if (use == USE_FOOD) CHECK(g.p.food[2] == 1);
			if (use == USE_POTION) CHECK(g.p.potion_extra[0] == 1);
			if (use == USE_ANTIDOTE) CHECK(g.p.antidotes == 1);
			if (use == USE_ORB) CHECK(g.p.orbs[1] == 1);
		}
		CHECK((inventory_find_slot(g.p.inventory, 0, false, false, classes[use], variants[use], 3) == 7) == stack_available);
		CHECK(save_write(&g, "/tmp/doi_pikit_item.bin")); game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_pikit_item.bin") && game_item_owned(&h.p, use));
		CHECK(h.p.inventory[7].enabled == 1 && h.p.inventory[7].item_class == classes[use]);
		CHECK(h.p.inventory[7].amount == 2);
		if (use == USE_ROD) CHECK(h.p.rod_kind == 1 && h.p.rod_charges[1] == 7);
		if (use == USE_POTION) CHECK(h.p.potion_extra[0] == 2 && h.p.potion_kind == 1);
		if (use == USE_ORB) CHECK(h.p.orbs[1] == 2 && h.p.orb_kind == 1);
		if (use == USE_BOOMERANG) {
			CHECK(enemy_weapon_hit(&g, e, WC_SWORD, 80, 100)); enemy_update(&g, e);
			CHECK(game_item_owned(&g.p, use) && e->stolen == 0);
		} else if (use == USE_BOW) {
			game_rebuild(&g); CHECK(game_item_owned(&g.p, use) && g.p.stolen_items == 0);
		} else { enemy_restore_stolen(&g, e); CHECK(game_item_owned(&g.p, use) && e->stolen == 0); }
		CHECK(g.p.inventory[7].enabled == 1);
		CHECK(g.p.inventory[7].amount == 2);
	}
	game_init(&g); CHECK(game_start_level(&g, 5, 1123)); quiet(&g);
	g.p.x = 124; g.p.y = 95; g.p.rupees = g.p.bombs = g.p.quiver = 0;
	g.p.items = 0; g.p.food[0] = 2; g.p.sel = USE_FOOD;
	g.p.inventory[7] = (InventorySlot){ 13, 0, 2, 1 };
	Enemy *meal_thief = put(&g, 0, EN_PIKIT, 100, 100); meal_thief->state = ES_SHOOT; meal_thief->angle = 0; meal_thief->reach = 24; meal_thief->alarm[0] = 2;
	enemy_update(&g, meal_thief);
	CHECK(g.p.food[0] == 1 && g.p.inventory[7].amount == 1 && game_item_owned(&g.p, USE_FOOD));
	g.p.hp = g.p.maxhp - HP_HEART;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.food[0] == 0 && g.p.inventory[7].item_class == 13 && g.p.inventory[7].amount == 0 && !g.p.inventory[7].enabled);
	CHECK(inventory_find_slot(g.p.inventory, 0, false, false, 13, 0, 3) != 7);
	CHECK(save_write(&g, "/tmp/doi_pikit_item.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_pikit_item.bin") && h.p.food[0] == 1 && h.p.inventory[7].amount == 1 && h.p.inventory[7].enabled);
	enemy_restore_stolen(&g, meal_thief);
	CHECK(g.p.food[0] == 1 && g.p.inventory[7].amount == 1 && g.p.inventory[7].enabled);
	game_init(&g); CHECK(game_start_level(&g, 5, 1123)); quiet(&g);
	g.p.x = 124; g.p.y = 95; g.p.rupees = g.p.bombs = g.p.quiver = 0;
	g.p.items = 0; g.p.rod_owned = 3; g.p.rod_kind = 0; g.p.rod_charges[0] = 7; g.p.rod_charges[1] = 9; g.p.sel = USE_ROD;
	g.p.inventory[7] = (InventorySlot){ 39, 0, 7, 1 }; g.p.inventory[8] = (InventorySlot){ 39, 1, 9, 1 };
	Enemy *first = put(&g, 0, EN_PIKIT, 100, 100); first->state = ES_SHOOT; first->angle = 0; first->reach = 24; first->alarm[0] = 2;
	enemy_update(&g, first);
	const int stolen = first->stolen_slot - 1;
	CHECK(stolen == 7 || stolen == 8);
	if (stolen == 7 || stolen == 8) {
		const int other = 15 - stolen;
		CHECK(!g.p.inventory[stolen].enabled && g.p.rod_kind == other - 7 && g.p.sel == USE_ROD && game_item_owned(&g.p, USE_ROD));
		Enemy *second = put(&g, 1, EN_PIKIT, 100, 100); second->state = ES_SHOOT; second->angle = 0; second->reach = 24; second->alarm[0] = 2;
		enemy_update(&g, second);
		CHECK(second->stolen_slot == other + 1 && !game_item_owned(&g.p, USE_ROD));
		enemy_restore_stolen(&g, first);
		CHECK(g.p.inventory[stolen].enabled && !g.p.inventory[other].enabled && g.p.rod_kind == stolen - 7 && game_item_owned(&g.p, USE_ROD));
		enemy_restore_stolen(&g, second);
		CHECK(g.p.inventory[other].enabled && game_item_owned(&g.p, USE_ROD));
	}
	game_init(&g);
	g.p.rings = 3; g.p.ring_kind = 0;
	g.p.inventory[7] = (InventorySlot){ 38, 0, 0, 0 }; g.p.inventory[8] = (InventorySlot){ 38, 1, 0, 1 };
	CHECK(game_select_available_variant(&g.p, USE_RING) && g.p.ring_kind == 1);
	g.p.potions = 1; g.p.potion_extra[0] = 1; g.p.potion_kind = 0;
	g.p.inventory[9] = (InventorySlot){ 36, 0, 1, 0 }; g.p.inventory[10] = (InventorySlot){ 36, 1, 1, 1 };
	CHECK(game_select_available_variant(&g.p, USE_POTION) && g.p.potion_kind == 1);
	g.p.orbs[0] = 1; g.p.orbs[1] = 1; g.p.orb_kind = 0;
	g.p.inventory[11] = (InventorySlot){ 33, 0, 1, 0 }; g.p.inventory[12] = (InventorySlot){ 33, 1, 1, 1 };
	CHECK(game_select_available_variant(&g.p, USE_ORB) && g.p.orb_kind == 1);
	remove("/tmp/doi_pikit_item.bin");
}

static void hinox_lift_cases(void)
{
	static Game g; game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.dir = DIR_UP; g.p.hp = g.p.maxhp = 10 * HP_HEART;
	hinox_bomb_fire(&g, 100, 94, 0, 0, false);
	for (int i = 0; i < 60 && g.shots[0].z > 0; i++) step(&g, 0, 0);
	CHECK(g.shots[0].z == 0 && g.shots[0].life > LIFT_TICKS + 10);
	const int fuse = g.shots[0].life - 1;
	step(&g, 0, IN_ACTION); CHECK(g.carry_shot == 1 && g.p.state == PS_LIFT && g.shots[0].style == 7 && g.shots[0].life == fuse);
	for (int i = 0; i < LIFT_TICKS; i++) step(&g, 0, 0);
	CHECK(g.p.carry && g.carry_shot == 1 && g.shots[0].life == fuse - LIFT_TICKS);
	step(&g, 0, IN_ACTION); CHECK(!g.p.carry && !g.carry_shot && g.shots[0].style == 6 && g.shots[0].vy < 0);
	for (int i = 0; i < fuse && g.shots[0].style != SHOT_RED_BOMB_BLAST; i++) step(&g, 0, 0);
	CHECK(g.shots[0].style == SHOT_RED_BOMB_BLAST && (g.events & EV_BOMB_BLOW));
	/* The fuse keeps running during the lifting animation. */
	game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.dir = DIR_UP; g.p.hp = g.p.maxhp = 10 * HP_HEART;
	hinox_bomb_fire(&g, 100, 94, 0, 0, false); g.shots[0].z = 0; g.shots[0].life = 3;
	step(&g, 0, IN_ACTION); step(&g, 0, 0); step(&g, 0, 0);
	CHECK(!g.carry_shot && !g.p.carry && g.shots[0].style == SHOT_RED_BOMB_BLAST && (g.events & EV_BOMB_BLOW));
	/* Being hit while lifting drops the lit bomb instead of creating a pot. */
	game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.dir = DIR_UP; g.p.hp = g.p.maxhp = 10 * HP_HEART;
	hinox_bomb_fire(&g, 100, 94, 0, 0, false); g.shots[0].z = 0;
	step(&g, 0, IN_ACTION); CHECK(g.carry_shot == 1);
	game_link_hit(&g, 80, 100, 1, 1, 1); step(&g, 0, 0);
	CHECK(!g.carry_shot && !g.p.carry && g.shots[0].style == 6 && !g.thrown.alive);
	/* Zirro's falling projectile is not an oBomb pickup in the original. */
	game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.dir = DIR_UP;
	enemy_bomb_fire(&g, 100, 94, 0, 0, 5, false);
	step(&g, 0, IN_ACTION);
	CHECK(!g.carry_shot && g.p.state != PS_LIFT && g.shots[0].style == 4);
	/* A fire orb is drawn from the inventory, thrown and breaks into a wave. */
	game_init(&g); quiet(&g); g.p.x = 96; g.p.y = 100; g.p.dir = DIR_RIGHT;
	g.p.orbs[0] = 1; g.p.sel = USE_ORB;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.state == PS_LIFT && g.p.carry_orb == 1 && !g.p.orbs[0]);
	for (int i = 0; i < LIFT_TICKS; i++) step(&g, 0, 0);
	step(&g, 0, IN_ACTION);
	CHECK(!g.p.carry && g.thrown.alive && g.thrown.orb == 1);
	for (int i = 0; i < 60 && g.thrown.alive; i++) step(&g, 0, 0);
	CHECK(g.orb_waves[0].alive && g.orb_waves[0].kind == 1);
}

static void final_five_enemy_cases(void)
{
	Game g, h; begin_ready(&g, 0, 0, 1123); CHECK(game_start_level(&g, 5, 1123)); quiet(&g);
	CHECK(game_enemy_weight(5, EN_PIKIT) == 2 && game_enemy_weight(7, EN_PIKIT) == 1);
	CHECK(game_hazard_weight(5, EN_CANNON) == 1 && game_hazard_weight(7, EN_MEDUSA) == 2);
	CHECK(game_hazard_weight(9, EN_BEAMOS) == 3 && game_hazard_weight(12, EN_SPIKEBLOCK) == 1);
	g.level = 5; g.p.x = 124; g.p.y = 95; g.p.rupees = 20; g.p.bombs = g.p.quiver = 0; g.p.items = 0;
	Enemy *e = put(&g, 0, EN_PIKIT, 100, 100); e->state = ES_SHOOT; e->angle = 0; e->reach = 24; e->angdir = -1; e->alarm[0] = 2;
	enemy_update(&g, e); CHECK(e->stolen > 0 && g.p.rupees + e->stolen == 20);
	CHECK(save_write(&g, "/tmp/doi_pikit_save.bin")); game_init(&h); CHECK(save_read(&h, "/tmp/doi_pikit_save.bin") && h.p.rupees == 20);
	game_restore_stolen(&g); CHECK(g.p.rupees == 20 && e->stolen == 0); remove("/tmp/doi_pikit_save.bin");
	/* A Pikit also takes bombs or arrows; reserved capacity and saves keep the full stock. */
	for (int kind = STOLEN_BOMBS; kind <= STOLEN_ARROWS; kind++) {
		quiet(&g); g.p.x = 124; g.p.y = 95; g.p.rupees = 0; g.p.hurt = 0;
		g.p.bombs = kind == STOLEN_BOMBS ? 8 : 0; g.p.quiver = kind == STOLEN_ARROWS ? 40 : 0;
		if (kind == STOLEN_ARROWS) g.p.items |= ITEM_BOW;
		e = put(&g, 0, EN_PIKIT, 100, 100); e->state = ES_SHOOT; e->angle = 0; e->reach = 24; e->angdir = -1; e->alarm[0] = 2;
		enemy_update(&g, e); CHECK(e->stolen > 0 && e->stolen_kind == kind);
		int held = e->stolen, remaining = kind == STOLEN_BOMBS ? g.p.bombs : g.p.quiver;
		CHECK(remaining + held == (kind == STOLEN_BOMBS ? 8 : 40));
		CHECK(save_write(&g, "/tmp/doi_pikit_save.bin")); game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_pikit_save.bin") && (kind == STOLEN_BOMBS ? h.p.bombs == 8 : h.p.quiver == 40));
		game_spawn_pickup(&g, g.p.x, g.p.y, kind == STOLEN_BOMBS ? PICK_BOMBS : PICK_ARROWS, 5);
		step(&g, 0, 0); CHECK((kind == STOLEN_BOMBS ? g.p.bombs : g.p.quiver) == remaining);
		game_restore_stolen(&g); CHECK((kind == STOLEN_BOMBS ? g.p.bombs : g.p.quiver) == remaining + held);
	}
	remove("/tmp/doi_pikit_save.bin"); g.p.bombs = g.p.quiver = 0;
	quiet(&g); e = put(&g, 0, EN_PIKIT, 70, 70); e->stolen = 5; g.p.rupees = game_rupee_cap(&g) - 5; g.p.x = 150; g.p.y = 150;
	game_spawn_pickup(&g, g.p.x, g.p.y, PICK_RUPEE, 10); step(&g, 0, 0);
	CHECK(g.p.rupees == game_rupee_cap(&g) - 5); game_restore_stolen(&g); CHECK(g.p.rupees == game_rupee_cap(&g));
	quiet(&g); e = put(&g, 0, EN_PIKIT, 70, 70); e->stolen = 5; g.p.rupees = 15; g.p.hp = 1; g.p.hurt = g.p.bounce = 0;
	CHECK(game_link_hit(&g, 60, 60, 1, 1, 2)); CHECK(g.p.rupees == 20 && game_stolen_rupees(&g) == 0);
	quiet(&g); e = put(&g, 0, EN_PIKIT, 100, 100);
	g.p.rupees = 20; e->stolen = 5; g.p.rupees -= 5; game_rebuild(&g); CHECK(g.p.rupees == 20 && game_stolen_rupees(&g) == 0);
	quiet(&g); memset(g.shots, 0, sizeof g.shots); g.p.x = 160; g.p.y = 100; e = put(&g, 0, EN_MEDUSA, 100, 100); e->alarm[0] = 1;
	enemy_update(&g, e); CHECK(g.shots[0].alive && g.shots[0].kind == PROJ_REDBALL);
	CHECK(!game_player_free(&g, 100, 100)); g.p.sword = 3; CHECK(!enemy_weapon_hit(&g, e, WC_SWORD, 80, 100));
	g.p.sword = 4; CHECK(enemy_weapon_hit(&g, e, WC_SWORD, 80, 100));
	quiet(&g); memset(g.shots, 0, sizeof g.shots); e = put(&g, 0, EN_CANNON, 100, 100); g.p.swing = 10;
	enemy_update(&g, e); CHECK(g.shots[0].alive && e->electric); g.shots[0].alive = false; enemy_update(&g, e); CHECK(!g.shots[0].alive);
	g.p.swing = 0; enemy_update(&g, e); CHECK(!e->electric);
	quiet(&g); memset(g.shots, 0, sizeof g.shots); g.p.x = 160; g.p.y = 103; g.p.swing = 0; e = put(&g, 0, EN_BEAMOS, 100, 100);
	e->angle = 0; e->alarm[0] = 5; e->alarm[1] = 0; enemy_update(&g, e); CHECK(e->state == ES_ALERT && e->alarm[2] == 14);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->state == ES_SHOOT && e->reach > 0);
	for (int i = 0; i < 15 && !g.shots[0].alive; i++) enemy_update(&g, e);
	CHECK(g.shots[0].alive && g.shots[0].style == 8 && g.shots[0].kind == PROJ_LASER && g.shots[0].dmg == e->attack);
	quiet(&g); e = put(&g, 0, EN_SPIKEBLOCK, 100, 100); e->vx = 2.5f; e->vy = 0; e->wall_x = true;
	enemy_update(&g, e); CHECK(e->vx == -2.5f);
}

static void five_more_enemy_cases(void)
{
	Game g; begin_ready(&g, 0, 0, 883); quiet(&g);
	CHECK(game_enemy_weight(7, EN_BUBBLE) == 2 && game_enemy_weight(12, EN_BUBBLE) == 1);
	CHECK(game_enemy_weight(4, EN_SKELETON) == 2 && game_enemy_weight(12, EN_HINOX) == 5);
	CHECK(game_enemy_weight(1, EN_ADVANCED) == 2 && game_enemy_weight(12, EN_ADVANCED) == 5 && game_enemy_weight(3, EN_MACE) == 1);
	g.level = 11; Enemy *e = put(&g, 0, EN_BUBBLE, 100, 100);
	CHECK(e->attack == 2.25f && fabsf(e->vx) == 1.25f && fabsf(e->vy) == 1.25f);
	g.p.sword = 3; CHECK(!enemy_weapon_hit(&g, e, WC_SWORD, 80, 100)); CHECK(!enemy_weapon_hit(&g, e, WC_BOMB, 80, 100));
	g.p.sword = 4; CHECK(enemy_weapon_hit(&g, e, WC_SWORD, 80, 100));
	quiet(&g); g.level = 4; e = put(&g, 0, EN_SKELETON, 100, 100); e->variant = true; e->state = ES_SHOOT; e->alarm[0] = 1; e->alarm[1] = 0; g.p.x = 150; g.p.y = 100;
	enemy_update(&g, e); CHECK(g.shots[0].alive && g.shots[0].kind == PROJ_BONE);
	quiet(&g); memset(g.shots, 0, sizeof g.shots); g.level = 12; e = put(&g, 0, EN_HINOX, 100, 100); e->state = ES_SHOOT; e->alarm[2] = 1; g.p.x = 160; g.p.y = 100;
	enemy_update(&g, e); CHECK(g.shots[0].alive && g.shots[0].style == 6 && g.shots[0].life == 90);
	quiet(&g); memset(g.shots, 0, sizeof g.shots); g.level = 3; e = put(&g, 0, EN_ADVANCED, 100, 100);
	CHECK(e->base_index == 3 && e->attack == 0.75f && e->weapon == 1 && e->head == 1);
	e = put(&g, 1, EN_MACE, 120, 100); CHECK(e->base_index == 4 && e->attack == 1.0f);
	g.p.x = 120; g.p.y = 160; enemy_update(&g, e); CHECK(e->state == ES_WALK);
	g.p.y = 120; enemy_update(&g, e); CHECK(e->state == ES_SHOOT && e->reach == 16);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->angdir == 1 && e->reach > 16);
	for (int i = 0; i < 100; i++) enemy_update(&g, e);
	CHECK(e->reach == 0 && e->alarm[3] > 0);
}

static void ten_enemy_cases(void)
{
	static Game g;
	CHECK(game_enemy_weight(12, EN_ARMOS) == 3 && game_enemy_pack(12, EN_ARMOS) == 6);
	CHECK(game_enemy_weight(7, EN_LEEVER) == 2 && game_enemy_weight(9, EN_WIZZROBE) == 3 && game_enemy_weight(12, EN_WIZZROBE) == 2);
	CHECK(game_enemy_weight(8, EN_KODONGO) == 2 && game_enemy_weight(11, EN_KODONGO) == 3 && game_enemy_weight(8, EN_HELMASAUR) == 2);
	CHECK(game_enemy_weight(9, EN_EYEGORE) == 3 && game_enemy_weight(7, EN_GELDMAN) == 2 && game_enemy_weight(8, EN_GORIYA) == 3);
	CHECK(game_enemy_weight(9, EN_ZAZAK) == 2 && game_enemy_weight(8, EN_ZIRRO) == 2 && game_enemy_weight(12, EN_ZIRRO) == 1);

	game_init(&g); quiet(&g); g.level = 12; g.p.x = 120; g.p.y = 100; g.p.hurt = 1000;
	Enemy *e = put(&g, 0, EN_ARMOS, 100, 100);
	CHECK(e->state == ES_SLEEP && e->energy == combat_energy(9));
	enemy_update(&g, e); CHECK(e->state == ES_WAKE && e->alarm[0] == 60);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_WALK && e->vz > 0);

	game_init(&g); quiet(&g); g.level = 7; g.p.x = 180; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_LEEVER, 100, 100);
	CHECK(e->state == ES_SLEEP && !enemy_weapon_hit(&g, e, WC_SWORD, 80, 100));
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_WAKE);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->state == ES_WALK && e->alarm[1] > 0);
	e->alarm[1] = 1; enemy_update(&g, e); CHECK(e->state == ES_HIDE);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->state == ES_SLEEP && e->alarm[0] > 0);

	game_init(&g); quiet(&g); g.level = 12; g.p.x = 180; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_WIZZROBE, 100, 100);
	CHECK(e->variant && e->energy == combat_energy(5) && e->attack == 3 && !enemy_weapon_hit(&g, e, WC_SWORD, 80, 100));
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_WAKE);
	e->alarm[1] = 1; enemy_update(&g, e); CHECK(e->state == ES_SHOOT);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->frame == 1);
	e->alarm[3] = 1; enemy_update(&g, e); CHECK(e->state == ES_HIDE && g.shots[0].alive && g.shots[0].kind == PROJ_BEAM);
	e->alarm[1] = 1; enemy_update(&g, e); CHECK(e->state == ES_SLEEP && e->alarm[0] == 60);

	game_init(&g); quiet(&g); g.level = 11; g.p.x = 180; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_KODONGO, 100, 100); CHECK(e->variant && e->energy == combat_energy(6) && e->attack == 2.5f);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_STOP && e->frame == 0);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_SHOOT && e->count == 1 && g.shots[0].kind == PROJ_FIREBALL);
	for (int i = 0; i < 3; i++) { e->alarm[1] = 1; enemy_update(&g, e); }
	CHECK(e->state == ES_STOP && e->frame == 1 && e->count == 4);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_WALK);

	game_init(&g); quiet(&g); g.level = 8; g.p.x = 70; g.p.y = 100; g.p.dir = DIR_RIGHT; g.p.sword = 0; g.p.hurt = 1000;
	e = put(&g, 0, EN_HELMASAUR, 100, 100); e->state = ES_WALK; e->dir = DIR_LEFT; e->alarm[2] = 0;
	const float energy = e->energy;
	CHECK(enemy_weapon_hit(&g, e, WC_SWORD, 70, 100)); enemy_update(&g, e);
	CHECK(e->state == ES_PUSH && e->energy == energy && e->ktime == 15);
	for (int i = 0; i < 15; i++) enemy_update(&g, e);
	CHECK(e->state == ES_WALK && e->hit_allowed);
	g.p.sword = 5; e->dir = DIR_LEFT; CHECK(enemy_weapon_hit(&g, e, WC_SWORD, 70, 100)); enemy_update(&g, e);
	CHECK(e->state == ES_KNOCK && e->energy < energy);

	game_init(&g); quiet(&g); g.level = 9; g.p.x = 120; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_EYEGORE, 100, 100); CHECK(e->state == ES_SLEEP && !e->can_fly);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->state == ES_WAKE);
	e->alarm[3] = 1; enemy_update(&g, e); CHECK(e->state == ES_WALK && e->alarm[1] == 200);
	e->alarm[1] = 1; enemy_update(&g, e); CHECK(e->state == ES_HIDE);
	e->alarm[3] = 1; enemy_update(&g, e); CHECK(e->state == ES_SLEEP && !e->can_fly);

	game_init(&g); quiet(&g); g.level = 7; g.p.x = 120; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_GELDMAN, 100, 100); CHECK(e->state == ES_SLEEP && !e->can_fly);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(e->state == ES_WAKE && e->alarm[0] == 40);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_JUMP);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_WALK && e->alarm[1] > 0);
	e->alarm[1] = 1; enemy_update(&g, e); CHECK(e->state == ES_HIDE);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_SLEEP && !e->can_fly);

	game_init(&g); quiet(&g); g.level = 8; g.p.x = 150; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_GORIYA, 100, 100); e->variant = true; e->state = ES_WALK; e->dir = DIR_RIGHT; e->can_fly = true; e->electric = false;
	enemy_update(&g, e); CHECK(e->state == ES_STOP && e->electric && e->alarm[1] > 0);
	e->alarm[1] = 1; enemy_update(&g, e); CHECK(g.shots[0].alive && g.shots[0].kind == PROJ_FIREBALL2 && !e->can_fly);

	game_init(&g); quiet(&g); g.level = 9; g.p.x = 150; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_ZAZAK, 100, 100); e->state = ES_WALK; e->dir = e->look = DIR_RIGHT; e->can_fly = true;
	enemy_update(&g, e); CHECK(e->state == ES_SHOOT && e->alarm[2] == 30);
	e->alarm[2] = 1; enemy_update(&g, e); CHECK(g.shots[0].alive && g.shots[0].kind == PROJ_FIREBALL2);
	e->alarm[3] = 1; enemy_update(&g, e); CHECK(e->state == ES_STOP && e->can_fly);

	game_init(&g); quiet(&g); g.level = 8; g.p.x = 180; g.p.y = 100; g.p.hurt = 1000;
	e = put(&g, 0, EN_ZIRRO, 100, 100); CHECK(e->z == 16);
	e->alarm[0] = 1; enemy_update(&g, e); CHECK(e->state == ES_SHOOT && g.shots[0].alive && g.shots[0].style == 4);
	for (int i = 0; i < 28; i++) step(&g, 0, 0);
	CHECK(g.shots[0].alive && g.shots[0].style == 5 && g.shots[0].z == 0);
	game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.hp = g.p.maxhp = 6 * HP_HEART; g.p.hurt = 0;
	enemy_bomb_fire(&g, 100, 98, 0, 0, 0.01f, false); const int hp = g.p.hp; step(&g, 0, 0);
	CHECK(g.p.hp < hp && g.shots[0].style == 5 && (g.events & EV_BOMB_BLOW));
}

static void special_item_cases(void)
{
	static Game g, h;
	game_init(&g); quiet(&g); g.p.maxhp = 12 * HP_HEART; g.p.hp = HP_HEART; g.p.magic = 3;
	g.p.potions = 1; g.p.potion_extra[0] = g.p.potion_extra[1] = g.p.potion_extra[2] = 1; g.p.sel = USE_POTION;
	step(&g, 0, IN_ITEM); CHECK(g.p.hp == g.p.maxhp && g.p.magic == 3 && g.p.potions == 0);
	g.p.potion_kind = 1; g.p.hp = HP_HEART; step(&g, 0, IN_ITEM);
	CHECK(g.p.hp == HP_HEART && g.p.magic == MAX_MAGIC && g.p.potion_extra[0] == 0);
	g.p.potion_kind = 2; g.p.magic = 1; step(&g, 0, IN_ITEM);
	CHECK(g.p.hp == g.p.maxhp && g.p.magic == MAX_MAGIC && g.p.potion_extra[1] == 0);
	g.p.potion_kind = 3; g.p.hp = HP_HEART; g.p.magic = 2; step(&g, 0, IN_ITEM);
	CHECK(g.p.hp == 9 * HP_HEART && g.p.magic == 2 && g.p.potion_extra[2] == 0 && g.p.sel == USE_BOMB);

	g.p.rings = 15; g.p.sel = USE_RING; g.p.ring_kind = 0; g.p.magic = 64; g.p.hp = 2 * HP_HEART;
	step(&g, 0, IN_ITEM); CHECK(g.p.hp == 3 * HP_HEART && g.p.magic == 56);
	g.p.ring_kind = 1; g.p.rupees = 0; step(&g, 0, IN_ITEM); CHECK(g.p.rupees == 10 && g.p.magic == 48);
	g.p.ring_kind = 2; g.p.bombs = 0; step(&g, 0, IN_ITEM); CHECK(g.p.bombs == 1 && g.p.magic == 40);
	g.p.ring_kind = 3; g.p.quiver = 0; step(&g, 0, IN_ITEM); CHECK(g.p.quiver == 5 && g.p.magic == 32);
	g.p.items |= ITEM_CAPE; g.p.sel = USE_CAPE; step(&g, 0, IN_ITEM); CHECK(g.p.cape_on && g.p.magic == 31);
	const int hp = g.p.hp; CHECK(!game_link_hit(&g, g.p.x - 1, g.p.y, 1, 10, 2) && g.p.hp == hp);
	for (int k = 0; k < 30; k++) step(&g, 0, 0);
	CHECK(g.p.cape_on && g.p.magic == 30);
	g.p.sel = USE_BOMB; step(&g, 0, 0); CHECK(!g.p.cape_on);

	/* Zora gives the correct identity and amount for every requested variant. */
	CHECK(enter_kind(&g, ROOM_SECRET_ZORA, NULL));
	g.p.x = 128; g.p.y = 108; g.p.dir = 0; g.p.bag = MAX_BAG; g.p.items = 0;
	const int pairs[][2] = { {0,4}, {0,7}, {0,5}, {1,5}, {2,5}, {3,5}, {4,5}, {1,1}, {2,2}, {3,3}, {6,7}, {2,4}, {3,4}, {4,4}, {1,6}, {2,6}, {1,7} };
	for (int i = 0; i < (int)(sizeof pairs / sizeof pairs[0]); i++) {
		int a = pairs[i][0], b = pairs[i][1]; g.p.gems[a]++; g.p.gems[b]++;
		step(&g, 0, IN_ACTION); CHECK(g.gem_trade_active); g.gem_trade_cursor = a;
		step(&g, 0, IN_ACTION); g.gem_trade_cursor = b; step(&g, 0, IN_ACTION);
		CHECK(!g.gem_trade_active && g.p.gems[a] == 0 && g.p.gems[b] == 0);
	}
	CHECK(g.p.potion_extra[0] == 1 && g.p.potion_extra[1] == 1 && g.p.potion_extra[2] == 1);
	CHECK(g.p.rings == 15 && (g.p.items & ITEM_CAPE));
	CHECK(g.p.orbs[0] == 4 && g.p.orbs[1] == 5 && g.p.orbs[2] == 1);
	CHECK(g.p.rod_owned == 63); for (int k = 0; k < 6; k++) CHECK(g.p.rod_charges[k] == 16);
	g.p.sel = USE_ROD; g.p.rod_kind = 1; g.p.magic = 20; step(&g, 0, IN_ITEM);
	CHECK(g.p.rod_charges[1] == 15 && g.p.magic == 20);
	CHECK(game_rod_recharge(&g) && g.p.rod_charges[1] == 16 && g.p.magic == 16);
	g.p.sel = USE_ORB; g.p.orb_kind = 2; g.p.hp = HP_HEART; step(&g, 0, IN_ITEM);
	CHECK(g.p.orbs[2] == 0 && g.p.hp == HP_HEART && g.p.state == PS_LIFT);
	for (int i = 0; i < LIFT_TICKS; i++) step(&g, 0, 0);
	CHECK(g.p.carry && g.p.carry_orb == 3); step(&g, 0, IN_ACTION);
	CHECK(g.thrown.alive && g.thrown.orb == 3);
	for (int i = 0; i < 50 && g.thrown.alive; i++) step(&g, 0, 0);
	int fairies = 0; for (int i = 0; i < MAX_PICKUPS; i++) if (g.pickups[i].alive && g.pickups[i].kind == PICK_FAIRY) fairies++;
	CHECK(fairies == 2 && g.p.hp == HP_HEART);
	g.p.sel = USE_RING; g.p.ring_kind = 2; g.p.potion_kind = 3; g.p.orb_kind = 1; g.p.rod_kind = 4;
	CHECK(save_write(&g, "/tmp/doi_special_v12.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_special_v12.bin") && h.p.rings == 15 && h.p.ring_kind == 2 && h.p.potion_extra[2] == 1 && h.p.potion_kind == 3 && h.p.orbs[1] == 5 && h.p.orb_kind == 1 && h.p.rod_owned == 63 && h.p.rod_charges[1] == 16 && h.p.rod_kind == 4 && (h.p.items & ITEM_CAPE));
	remove("/tmp/doi_special_v12.bin");
	/* Ice and stone beams stop susceptible enemies; transformation beams preserve a carried key. */
	for (int kind = 0; kind < 2; kind++) {
		game_init(&h); quiet(&h); h.p.x = 100; h.p.y = 100; h.p.dir = DIR_RIGHT; h.p.sel = USE_ROD;
		h.p.rod_owned = 1u << kind; h.p.rod_kind = kind; h.p.rod_charges[kind] = 1;
		put_still(&h, 0, EN_OCTOROK, 126, 100);
		step(&h, 0, IN_ITEM); for (int k = 0; k < 10; k++) step(&h, 0, 0);
		CHECK(h.enemies[0].alive && h.enemies[0].state == ES_FROZEN && h.p.rod_charges[kind] == 0);
	}
	game_init(&h); quiet(&h); h.p.x = 100; h.p.y = 100; h.p.dir = DIR_RIGHT; h.p.sel = USE_ROD;
	h.p.rod_owned = 1u << 4; h.p.rod_kind = 4; h.p.rod_charges[4] = 1;
	put_still(&h, 0, EN_OCTOROK, 126, 100)->held = HELD_KEY;
	step(&h, 0, IN_ITEM); for (int k = 0; k < 10; k++) step(&h, 0, 0);
	int hearts = 0, keys = 0; for (int i = 0; i < MAX_PICKUPS; i++) if (h.pickups[i].alive) { hearts += h.pickups[i].kind == PICK_HEART; keys += h.pickups[i].kind == PICK_KEY; }
	CHECK(!h.enemies[0].alive && hearts == 1 && keys == 1);

	/* The bomb rod creates an actual liftable bomb, not a fireball. */
	game_init(&h); quiet(&h); h.p.x = 100; h.p.y = 100; h.p.dir = DIR_RIGHT; h.p.sel = USE_ROD;
	h.p.rod_owned = 1u << 3; h.p.rod_kind = 3; h.p.rod_charges[3] = 1;
	put_still(&h, 0, EN_OCTOROK, 126, 100);
	step(&h, 0, IN_ITEM);
	for (int k = 0; k < 40 && (!h.bombs[0].alive || h.bombs[0].z > 0); k++) step(&h, 0, 0);
	CHECK(!h.enemies[0].alive && h.bombs[0].alive && h.bombs[0].fuse > LIFT_TICKS);
	h.p.x = h.bombs[0].x - 12; h.p.y = h.bombs[0].y;
	step(&h, 0, IN_ACTION);
	CHECK(h.carry_bomb == 1 && h.p.state == PS_LIFT);
	for (int k = 0; k < LIFT_TICKS; k++) step(&h, 0, 0);
	step(&h, 0, IN_ACTION);
	CHECK(!h.carry_bomb && h.bombs[0].vx > 0);
}

static void terrain_cases(void)
{
	static Game g;
	game_init(&g); quiet(&g); g.p.x = 120; g.p.y = 104; g.tiles[6][8] = TILE_WATER;
	CHECK(!game_wall(&g, 136, 104));
	for (int i = 0; i < 12; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.p.x > 128 && g.p.hp == START_HP);
	game_init(&g); quiet(&g); g.p.x = 136; g.p.y = 104; g.tiles[6][8] = TILE_SPIKES;
	const int oldhp = g.p.hp; step(&g, 0, 0);
	CHECK(g.p.hp == oldhp - combat_link_damage(1.5f, 0) && g.p.hurt > 0);
	step(&g, 0, 0); CHECK(g.p.hp == oldhp - combat_link_damage(1.5f, 0));
	game_init(&g); quiet(&g); g.p.x = 136; g.p.y = 104; g.tiles[6][8] = TILE_SPIKES;
	g.p.pendants = 1u << PEND_PROTECTION; step(&g, 0, 0); CHECK(g.p.hp == START_HP);
	game_init(&g); quiet(&g); g.p.x = 120; g.p.y = 104; g.tiles[6][8] = TILE_HOLE;
	for (int i = 0; i < 12 && !g.fall_timer; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.fall_timer > 0 && !game_can_open_menu(&g));
	for (int i = 0; i < 30; i++) step(&g, 0, 0);
	CHECK(!g.fall_timer && g.p.hp == START_HP - HP_HEART && g.p.x < 128 && g.p.hurt > 0);
	/* Starting in a hole still finds a nearby safe respawn. */
	game_init(&g); quiet(&g); g.p.x = 136; g.p.y = 104; g.tiles[6][8] = TILE_HOLE;
	step(&g, 0, 0); CHECK(g.fall_timer > 0); for (int i = 0; i < 30; i++) step(&g, 0, 0);
	CHECK(g.tiles[(int)g.p.y / TILE][(int)g.p.x / TILE] != TILE_HOLE);
	game_init(&g); quiet(&g); CHECK(game_waterfall_gain(&g) == 0);
	g.p.x = 136; g.p.y = 104; g.tiles[6][8] = TILE_WATERFALL;
	CHECK(fabsf(game_waterfall_gain(&g) - 0.5f) < 0.001f);
	g.p.x = 200; CHECK(game_waterfall_gain(&g) > 0 && game_waterfall_gain(&g) < 0.5f);
	g.outside = true; CHECK(game_waterfall_gain(&g) == 0);
	for (int d = 0; d < 4; d++) {
		game_init(&g); quiet(&g); g.p.x = 136; g.p.y = 104; g.tiles[6][8] = TILE_MOVE_LEFT + d;
		step(&g, 0, 0);
		CHECK(g.p.x == 136 + (d == 0 ? -0.5f : d == 1 ? 0.5f : 0));
		CHECK(g.p.y == 104 + (d == 2 ? -0.5f : d == 3 ? 0.5f : 0));
	}
}

/* Replay the reported arrivals with the actual room templates and normal movement. */
static void fall_respawn_cases(const char *path)
{
	static Game g;
	static const struct { int level, seed, tmpl, x, y, side; } cases[] = {
		{ 2, 3, 11, 3, 3, SIDE_RIGHT }, /* the conveyor pushes Link into a pit */
		{ 8, 20, 21, 5, 2, SIDE_LEFT }, /* Link falls during the automatic walk */
	};
	CHECK(roomtpl_load(path));
	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		const int level = cases[i].level, seed = cases[i].seed, side = cases[i].side;
		const int x = cases[i].x, y = cases[i].y;
		game_init(&g);
		CHECK(game_start_level(&g, level, seed));
		g.tmpl = cases[i].tmpl;
		CHECK(game_restore(&g, level, seed, x, y, g.seen));
		g.p.x = side == SIDE_RIGHT ? ROOM_W - 50 : 50;
		g.p.y = 122;
		g.p.hp = game_max_hp(&g);
		g.intro = 0;
		const int hp = g.p.hp;
		int falls = 0;
		for (int tick = 0; tick < 300; tick++) {
			for (int j = 0; j < MAX_ENEMIES; j++) g.enemies[j].alive = false;
			const int before = g.fall_timer;
			step(&g, g.cx == x ? (side == SIDE_RIGHT ? IN_RIGHT : IN_LEFT) : 0, 0);
			if (before == 0 && g.fall_timer > 0) falls++;
		}
		CHECK(g.cx == x + T_SDX[side] && g.cy == y);
		CHECK(falls == 1 && !g.fall_timer && !g.auto_t && g.p.hp == hp - HP_HEART);
		CHECK(game_player_free(&g, g.p.x, g.p.y));
		const float rx = g.p.x, ry = g.p.y;
		CHECK(game_move_link(&g, -1.5f, 0) || game_move_link(&g, 1.5f, 0) ||
		    game_move_link(&g, 0, -1.5f) || game_move_link(&g, 0, 1.5f));
		CHECK(g.p.x != rx || g.p.y != ry);
	}
	roomtpl_unload();
}

static void door_switch_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	/* In this layout a source chest occupies the old fallback pot position. */
	CHECK(game_start_level(&g, 2, 1));
	g.tmpl = 6;
	CHECK(game_restore(&g, 2, 1, 4, 2, g.seen));
	CHECK(g.switch_door && !g.nswitch_torches && g.switch_x >= 0 && g.switch_y >= 0);
	if (!g.switch_door || g.switch_x < 0 || g.switch_y < 0) { roomtpl_unload(); return; }
	int sx = g.switch_x, sy = g.switch_y, cell = g.cy * DUN_GRID + g.cx, keys = g.p.keys;
	CHECK(sx != COLS / 2 || sy != ROWS / 2);
	CHECK(g.tiles[sy][sx] == 5 && !(g.looted[cell] & 2));
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = sx * TILE + 8; g.p.y = sy * TILE + 22; g.p.dir = DIR_UP; g.p.hurt = 0; g.p.state = PS_FREE;
	g.p.lower_floor = game_floor_at(&g, sx * TILE + 8, sy * TILE + 8);
	step(&g, 0, IN_ACTION); CHECK(g.tiles[sy][sx] == TILE_SWITCH);
	g.p.state = PS_FREE; g.p.carry = false; g.p.x = sx * TILE + 8; g.p.y = sy * TILE + 8;
	step(&g, 0, 0); CHECK((g.looted[cell] & 2) && g.p.keys == keys);
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) CHECK(g.tiles[y][x] != 9);
	/* Taking a chest in the same cell must not erase the switch flag. */
	g.tiles[5][5] = 7; g.p.x = 5 * TILE + 8; g.p.y = 5 * TILE + 22; g.p.dir = DIR_UP; g.p.state = PS_FREE;
	g.p.lower_floor = game_floor_at(&g, g.p.x, 88);
	step(&g, 0, IN_ACTION); finish_chest(&g); CHECK((g.looted[cell] & 3) == 3);
	CHECK(save_write(&g, "/tmp/doi_door_switch.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_door_switch.bin") && (h.looted[cell] & 2) && h.p.keys == g.p.keys);
	for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) CHECK(h.tiles[y][x] != 9);
	remove("/tmp/doi_door_switch.bin");
	/* A switch in one cell must also open a door in another cell of the same room. */
	bool multi = false; int door_cx = -1, door_cy = -1;
	for (int level = 1; level <= 12 && !multi; level++) for (uint32_t seed = 1; seed <= 100 && !multi; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int i = 0; i < g.dun.nrooms && !multi; i++) {
			const DunRoom *r = &g.dun.rooms[i];
			if (r->special != 3 || r->kind != ROOM_NORMAL || (r->gw == 1 && r->gh == 1)) continue;
			for (int k = 0; k < r->ndoors; k++) {
				const DunDoor *d = &r->doors[k]; if (d->status != DOOR_SWITCH) continue;
				int ox = d->x / DUN_CELL, oy = d->y / DUN_CELL;
				if (ox >= r->gw) ox = r->gw - 1;
				if (oy >= r->gh) oy = r->gh - 1;
				if (!ox && !oy) continue;
				door_cx = r->gx + ox; door_cy = r->gy + oy;
				multi = game_restore(&g, level, seed, r->gx, r->gy, g.seen) && g.switch_door; break;
			}
		}
	}
	CHECK(multi);
	if (multi) {
		int root = g.cy * DUN_GRID + g.cx; g.cx = door_cx; g.cy = door_cy; game_rebuild(&g);
		bool closed = false; for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) closed |= g.tiles[y][x] == 9;
		CHECK(closed); g.looted[root] |= 2; game_rebuild(&g);
		bool closed_after = false; for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) closed_after |= g.tiles[y][x] == 9;
		CHECK(!closed_after);
	}
	roomtpl_unload();
}

static bool village_target_reachable(const Game *g, float target_x, float target_y, float rx, float ry);

/* Reach every general-shop offer by walking onto the customer part of
   the rug, then exercise the same confirmation and payment as the UI. */
static void merchant_rug_cases(const char *path)
{
	static Game g;
	CHECK(roomtpl_load(path));
	int rugs = 0, purchases = 0;
	for (uint32_t seed = 1; seed <= 8; seed++) {
		game_init(&g); CHECK(game_start_level(&g, 2, seed));
		for (int cy = 0; cy < DUN_GRID; cy++) for (int cx = 0; cx < DUN_GRID; cx++) {
			if (dungeon_cell_kind(&g.dun, cx, cy) != ROOM_SHOP) continue;
			g.cx = cx; g.cy = cy; game_rebuild(&g);
			memset(g.enemies, 0, sizeof g.enemies);
			for (int j = 0; j < g.nshops; j++) {
				const ShopSite *site = &g.shops[j];
				const RtRect q = site->rect;
				if (!q.w || q.kind != RT_SHOP_GENERAL) continue;
				rugs++;
				g.p.lower_floor = site->lower;
				CHECK(game_wall_floor(&g, q.x + q.w/2, q.y + 20, site->lower));
				CHECK(!game_wall_floor(&g, q.x + q.w/2, q.y + q.h - 12, site->lower));
				for (int k = 0; k < site->count; k++) {
					const int slot = site->first+k, cell = cy * DUN_GRID + cx;
					g.stock[cell][slot] = (ShopOffer){{5,0,1},10,10};
					ShopItem items[SHOP_ITEMS]; CHECK(game_shop(&g, items));
					g.p.x = items[slot].x; g.p.y = items[slot].y + 24;
					g.p.dir = DIR_UP; g.p.rupees = 100; g.p.bombs = 0;
					CHECK(game_player_free(&g, g.p.x, g.p.y));
					/* Step up from the rug's foot to the buying position. */
					const float target = g.p.y;
					g.p.y = q.y + q.h + 14;
					int ticks = 0;
					while (g.p.y > target && ticks++ < 120) step(&g, IN_UP, 0);
					CHECK(g.p.y <= target && !g.trans.active);
					step(&g, 0, IN_ACTION);
					CHECK(g.shop_pending == slot+1);
					game_shop_answer(&g, true);
					CHECK(!g.shop_pending && (g.sold[cell] & (1u << slot)) && g.p.rupees == 90 && g.p.bombs == 1);
					purchases++;
				}
			}
		}
	}
	CHECK(rugs > 0 && purchases >= 3);
	roomtpl_unload();
}

static void source_merchants_and_chests(const char *path)
{
	static Game g, h;
	CHECK(roomtpl_load(path));
	ShopItem offers[SHOP_ITEMS];
	const uint32_t seen[2] = {0,0};
	unsigned types = 0;
	for (int level = 6; level <= 10; level += 4) {
		game_init(&g); CHECK(game_start_level(&g, level, 54));
		int stores = 0, fixed[5] = {0};
		for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) {
			if (g.dun.map[y][x] < 0) continue;
			g.cx = x; g.cy = y; game_rebuild(&g);
			for (int j = 0; j < g.nfixed_chests; j++) fixed[g.fixed_chests[j].rect.kind - RT_CHEST_FIXED_RANDOM]++;
			if (!game_shop(&g, offers)) continue;
			stores++;
			g.p.x = 128; g.p.y = 183;
			g.p.lower_floor = g.shops[0].lower;
			if (!game_player_free(&g, g.p.x, g.p.y)) {
				bool entry = false;
				for (int side = 0; side < 4 && !entry; side++)
					for (int k = 0; k < g.edges[side].n && !entry; k++) {
						int pos = g.edges[side].pos[k];
						g.p.x = side == SIDE_LEFT ? 24 : side == SIDE_RIGHT ? ROOM_W - 24 : pos;
						g.p.y = side == SIDE_TOP ? 24 : side == SIDE_BOTTOM ? ROOM_H - 24 : pos;
						entry = g.edges[side].lower[k] == g.p.lower_floor && game_player_free(&g, g.p.x, g.p.y);
					}
				CHECK(entry);
			}
			for (int j = 0; j < g.nshops; j++) {
				const ShopSite *site = &g.shops[j];
				const RtRect *q = &site->rect;
				types |= 1u << (q->kind - RT_SHOP_GENERAL);
				CHECK(site->count == q->w / 26 && game_wall_floor(&g, q->x + 4, q->y + 4, site->lower));
				for (int i = site->first; i < site->first + site->count; i++) {
					CHECK(offers[i].item.amount && !offers[i].sold && offers[i].lower == site->lower);
					CHECK(game_shop_offer_valid(g.stock[y * DUN_GRID + x][i]));
					const bool reachable = village_target_reachable(&g, offers[i].x, offers[i].y + 34, 10, 5);
					if (!reachable)
						printf("unreachable counter at level %d cell %d,%d slot %d (%g,%g) from %g,%g\n", level, x, y, i, offers[i].x, offers[i].y, g.p.x, g.p.y);
					CHECK(reachable);
					const int cls = offers[i].item.cls;
					if (q->kind == RT_SHOP_FOODS) CHECK(cls == 13 || (cls == 36 && offers[i].item.variant == 4));
					if (q->kind == RT_SHOP_POTIONS) CHECK(cls == 27 || (cls == 36 && offers[i].item.variant < 4));
					if (q->kind == RT_SHOP_BOMBS) CHECK(cls == 4 || cls == 5 || (cls == 38 && offers[i].item.variant == 2));
				}
			}
		}
		CHECK(stores == (level == 6 ? 5 : 3));
		if (level == 10) CHECK(fixed[1] == 2 && fixed[2] == 2 && fixed[3] == 5 && fixed[4] == 2);
	}
	game_init(&g); g.challenges = CH_NO_SHOPS;
	CHECK(game_start_level(&g, 6, 54));
	for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) {
		if (g.dun.map[y][x] < 0) continue;
		g.cx = x; g.cy = y; game_rebuild(&g);
		if (game_shop(&g, offers)) for (int j = 0; j < SHOP_ITEMS; j++) CHECK(offers[j].sold && !offers[j].item.amount);
	}
	CHECK((types & 0x7e) == 0x7e);

	/* The source house links are the only access to the three mine stores. */
	for (int i = 0; i < MINE_STORE_COUNT; i++) {
		const int cx = i == 1 ? 4 : 3, cy = i == 0 ? 3 : 2;
		game_init(&g); CHECK(game_restore(&g, 10, 54, cx, cy, seen));
		memset(g.enemies, 0, sizeof g.enemies);
		const RtRect door = g.mine_store[i];
		CHECK(door.w == 96 && door.h == 88);
		g.p.x=128;g.p.y=144; /* source-space point, formerly cropped by 8px */
		g.p.lower_floor = g.mine_store_lower[i]; g.p.dir = DIR_UP;
		CHECK(g.p.lower_floor);
		CHECK(village_target_reachable(&g, door.x + door.w / 2 - 8, door.y + door.h + 12, 10, 6));
		g.p.x = door.x + door.w / 2 - 8; g.p.y = door.y + door.h + 12;
		CHECK(game_player_free(&g, g.p.x, g.p.y));
		step(&g, 0, IN_ACTION);
		CHECK(g.cx == i && g.cy == 0 && g.nshops && game_player_free(&g, g.p.x, g.p.y));
		CHECK(save_write(&g, "/tmp/doi_mine_store_v28.bin")); game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_mine_store_v28.bin"));
		h.p.dir = DIR_DOWN;
		step(&h, 0, IN_ACTION);
		CHECK(h.cx == cx && h.cy == cy && h.p.x == door.x + door.w / 2 - 8 &&
		    h.p.y == door.y + door.h + 12 && h.p.lower_floor && game_player_free(&h, h.p.x, h.p.y));
	}
	remove("/tmp/doi_mine_store_v28.bin");

	/* All five chests in the treasury have separate state. No random class or curse. */
	game_init(&g); CHECK(game_restore(&g, 6, 54, 3, 0, seen));
	CHECK(g.nfixed_chests == 5);
	g.p.x = 128; g.p.y = 208;
	for (int j = 0; j < g.nfixed_chests; j++) {
		const RtRect *q = &g.fixed_chests[j].rect;
		CHECK(village_target_reachable(&g, q->x + q->w / 2, q->y + q->h + 7, 5, 5));
	}
	for (int j = 0; j < g.nfixed_chests; j++) {
		const FixedChest *c = &g.fixed_chests[j];
		CHECK(c->rect.kind == RT_CHEST_FIXED_RUPEES);
		const int before = g.p.rupees;
		g.p.x = c->rect.x + 8; g.p.y = c->rect.y + c->rect.h + 6;
		g.p.dir = DIR_UP; g.p.lower_floor = c->lower;
		step(&g, 0, IN_ACTION); finish_chest(&g);
		CHECK(g.p.rupees > before && g.got == GOT_RUPEES && !g.curse.on &&
		    g.fixed_chest_open[3] == (1u << (j + 1)) - 1);
	}
	CHECK(save_write(&g, "/tmp/doi_treasury_v28.bin"));
	game_init(&h); CHECK(save_read(&h, "/tmp/doi_treasury_v28.bin"));
	CHECK(h.nfixed_chests == 5 && h.fixed_chest_open[3] == 31 && h.p.rupees == g.p.rupees);
	step(&h, 0, IN_ACTION); CHECK(h.p.rupees == g.p.rupees);
	remove("/tmp/doi_treasury_v28.bin");

	/* Find a generated treasure-counter Master Key, then buy and use it on a regular door. */
	bool found = false;
	for (uint32_t seed = 1; seed < 160 && !found; seed++) {
		game_init(&g); CHECK(game_start_level(&g, 6, seed));
		for (int y = 0; y < DUN_GRID && !found; y++) for (int x = 0; x < DUN_GRID && !found; x++) {
			if (g.dun.map[y][x] < 0) continue;
			g.cx = x; g.cy = y; game_rebuild(&g);
			if (!game_shop(&g, offers)) continue;
			for (int i = 0; i < SHOP_ITEMS; i++) if (offers[i].what == GOT_MASTER_KEY && !offers[i].sold) {
				g.p.x = offers[i].x; g.p.y = offers[i].y + 24;
				g.p.dir = DIR_UP; g.p.lower_floor = offers[i].lower; g.p.rupees = 999;
				step(&g, 0, IN_ACTION);
				CHECK(g.shop_pending == i + 1);
				game_shop_answer(&g, true);
				CHECK(g.sold[y * DUN_GRID + x] & (1u << i));
				found = true;
				break;
			}
		}
	}
	CHECK(found && (g.p.items & ITEM_MASTER_KEY));
	CHECK(save_write(&g, "/tmp/doi_master_key.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_master_key.bin") && (h.p.items & ITEM_MASTER_KEY));
	remove("/tmp/doi_master_key.bin");
	const uint32_t key_items = h.p.items;
	int tx = -1, ty = -1;
	CHECK(find_lock(&h, &tx, &ty));
	if (tx >= 0 && ty >= 0) {
		quiet(&h); h.p.keys = 0; h.p.items = key_items;
		h.p.dir = ty == 0 ? DIR_UP : ty == ROWS - 1 ? DIR_DOWN : tx == 0 ? DIR_LEFT : DIR_RIGHT;
		h.p.x = tx == 0 ? 24 : tx == COLS - 1 ? ROOM_W - 24 : tx * TILE + 8;
		h.p.y = ty == 0 ? 24 : ty == ROWS - 1 ? ROOM_H - 24 : ty * TILE + 8;
		static const uint32_t go[] = { IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT };
		step(&h, go[h.p.dir], 0);
		CHECK(h.tiles[ty][tx] == 0 && h.p.keys == 0 && (h.p.items & ITEM_MASTER_KEY) && (h.events & EV_UNLOCK));
	}
	game_init(&h); quiet(&h);
	h.p.items |= ITEM_MOON_PEARL; h.p.x = 100; h.p.y = 104;
	h.tiles[6][8] = TILE_RED_UP; h.tiles[8][8] = TILE_BLUE_DOWN;
	step(&h, 0, 0);
	CHECK(h.tiles[6][8] == TILE_RED_DOWN && h.tiles[8][8] == TILE_BLUE_UP && h.crystal_blue);
	for (int i = 0; i < 50; i++) step(&h, 0, 0);
	CHECK(h.crystal_blue);
	roomtpl_unload();
}

static void warp_landing_cases(const char *path)
{
	static Game g; game_init(&g); CHECK(roomtpl_load(path));
	bool found = false;
	int wx = -1, wy = -1;
	for (int level = 3; level <= 12 && !found; level++) for (uint32_t seed = 1; seed <= 70 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int i = 0; i < g.dun.nrooms && !found; i++) {
			const DunRoom *r = &g.dun.rooms[i];
			if (!dungeon_warp(&g.dun, r->gx, r->gy, &wx, &wy)) continue;
			const DunRoom *to = &g.dun.rooms[r->warp];
			if (wx == to->gx && wy == to->gy) continue;
			found = game_restore(&g, level, seed, r->gx, r->gy, g.seen);
		}
	}
	CHECK(found);
	if (!found) { roomtpl_unload(); return; }
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	CHECK(g.tiles[ROWS / 2][COLS / 2] == 3);
	g.p.x = (COLS / 2) * TILE + 8; g.p.y = (ROWS / 2) * TILE + 8; g.warp_lock = false;
	const bool pad_lower = game_floor_at(&g, g.p.x, g.p.y);
	g.p.lower_floor = !pad_lower;
	step(&g, 0, 0);
	CHECK(!(g.events & EV_WARP));
	g.p.lower_floor = pad_lower;
	step(&g, 0, 0);
	CHECK((g.events & EV_WARP) && g.cx == wx && g.cy == wy);
	CHECK(g.tiles[ROWS / 2][COLS / 2] == TILE_WARP_LANDING && game_player_free(&g, g.p.x, g.p.y));
	roomtpl_unload();
}

static void key_chest_approaches(const char *path)
{
	static Game g;
	CHECK(roomtpl_load(path));
	int checked = 0;
	for (int level = 1; level <= 12; level++) {
		if (level == 6 || level == 10) continue;
		for (uint32_t seed = 1; seed <= 24; seed++) {
			game_init(&g);
			if (!game_start_level(&g, level, seed)) continue;
			for (int r = 0; r < g.dun.nrooms; r++) {
				if (!dungeon_key_room(&g.dun.rooms[r])) continue;
				g.cx = g.dun.rooms[r].gx; g.cy = g.dun.rooms[r].gy; game_rebuild(&g);
				const int x = g.key_x, y = g.key_y;
				if (x < 0 || g.tiles[y][x] != TILE_KEY_CHEST) continue;
				for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
				g.p.lower_floor = g.key_lower;
				CHECK(game_player_free(&g, x * TILE + 8, y * TILE + 22) ||
				    game_player_free(&g, x * TILE + 8, y * TILE + 26));
				checked++;
			}
		}
	}
	CHECK(checked >= 150);
	roomtpl_unload();
}

static void objective_key_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	unsigned seen = 0;
	for (int level = 1; level <= 5 && seen != 15; level++) for (uint32_t seed = 1; seed <= 70 && seen != 15; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int i = 0; i < g.dun.nrooms && seen != 15; i++) {
			const DunRoom *r = &g.dun.rooms[i];
			if (!dungeon_key_room(r)) continue;
			CHECK(r->kind == ROOM_NORMAL);
			if (!game_restore(&g, level, seed, r->gx, r->gy, g.seen)) continue;
			const int x = g.key_x, y = g.key_y, cell = g.cy * DUN_GRID + g.cx;
			CHECK(x >= 0 && y >= 0);
			if (x < 0 || y < 0) continue;
			int carrier = -1;
			for (int j = 0; j < MAX_ENEMIES; j++) if (g.enemies[j].held == HELD_OBJECTIVE_KEY) {
				CHECK(carrier < 0 && g.enemies[j].alive); carrier = j;
			}
			const RtRect altar = g.relief.altar;
			const unsigned method = altar.w ? 8u : g.key_pot_x >= 0 ? 2u : carrier >= 0 ? 4u : 1u;
			CHECK((g.tiles[y][x] == TILE_KEY_CHEST) == ((method & 9) != 0));
			if (seen & method) continue;
			seen |= method;
			for (int j = 0; j < MAX_ENEMIES; j++) if (j != carrier) g.enemies[j].alive = false;
			g.p.state = PS_FREE; g.p.keys = MAX_KEYS; g.p.lower_floor = g.key_lower;
			const char *save = "/tmp/doi_objective_key.bin";
			if (method & 9) {
				g.p.x = x * TILE + 8; g.p.y = y * TILE + 22; g.p.dir = DIR_UP;
				if (altar.w) {
					CHECK((g.opened[cell] & 0xf0) == OPENED_KEY_ALTAR);
					CHECK(game_wall(&g, altar.x + 4, altar.y + altar.h - 4));
					CHECK(!game_wall(&g, altar.x + altar.w / 2, altar.y + altar.h - 4));
					g.p.x = altar.x + altar.w / 2; g.p.y = altar.y + altar.h + 10;
					for (int n = 0; n < 90 && g.p.y > y * TILE + 26; n++) step(&g, IN_UP, 0);
					CHECK(g.p.y >= y * TILE + TILE && g.p.y - 14 < (y + 1) * TILE);
					for (int n = 0; n < 40 && fabsf(g.p.x - (x * TILE + 8)) > 1.5f; n++)
						step(&g, g.p.x < x * TILE + 8 ? IN_RIGHT : IN_LEFT, 0);
					CHECK((int)g.p.x / TILE == x);
					g.p.dir = DIR_UP;
				}
				g.p.lower_floor = !g.key_lower;
				g.p.keys = 0;
				step(&g, 0, IN_ACTION);
				CHECK(g.p.keys == 0 && g.tiles[y][x] == TILE_KEY_CHEST);
				g.p.lower_floor = g.key_lower;
				g.p.keys = MAX_KEYS;
				step(&g, 0, IN_ACTION);
				CHECK(g.p.keys == MAX_KEYS && g.tiles[y][x] == TILE_KEY_CHEST && !(g.looted[cell] & LOOTED_OBJECTIVE_KEY));
				g.p.keys = 0; step(&g, 0, IN_ACTION); finish_chest(&g);
			} else {
				if (method == 2) {
					const int px = g.key_pot_x, py = g.key_pot_y;
					g.p.x = px * TILE + 8; g.p.y = py * TILE + 22; g.p.dir = DIR_UP;
					step(&g, 0, IN_ACTION);
					CHECK(g.tiles[py][px] == 0);
				} else {
					Enemy *e = &g.enemies[carrier];
					e->energy = 0.1f;
					g.p.sword = 0;
					CHECK(enemy_weapon_hit(&g, e, WC_SWORD, e->x - 10, e->y));
					for (int j = 0; j < 80 && !(g.looted[cell] & LOOTED_KEY_RELEASED); j++) enemy_update(&g, e);
				}
				Pickup *key = &g.pickups[MAX_PICKUPS - 1];
				CHECK(key->alive && key->kind == PICK_OBJECTIVE_KEY && (g.looted[cell] & LOOTED_KEY_RELEASED));
				g.p.x = key->x; g.p.y = key->y;
				step(&g, 0, 0);
				CHECK(key->alive && !(g.looted[cell] & LOOTED_OBJECTIVE_KEY) && g.p.keys == MAX_KEYS);
				CHECK(save_write(&g, save)); game_init(&h);
				CHECK(save_read(&h, save) && (h.looted[cell] & LOOTED_KEY_RELEASED));
				game_rebuild(&h); /* leaving the screen before pickup must not restore the carrier */
				key = &h.pickups[MAX_PICKUPS - 1];
				CHECK(key->alive && key->kind == PICK_OBJECTIVE_KEY);
				for (int j = 0; j < MAX_ENEMIES; j++) {
					CHECK(h.enemies[j].held != HELD_OBJECTIVE_KEY); h.enemies[j].alive = false;
				}
				h.p.x = key->x; h.p.y = key->y; h.p.keys = 0;
				step(&h, 0, 0);
				CHECK(h.p.keys == 1 && (h.looted[cell] & LOOTED_OBJECTIVE_KEY) && !key->alive);
				g = h;
			}
			CHECK(g.p.keys == 1 && (g.looted[cell] & LOOTED_OBJECTIVE_KEY));
			CHECK(save_write(&g, save)); game_init(&h);
			CHECK(save_read(&h, save) && h.p.keys == 1 && (h.looted[cell] & LOOTED_OBJECTIVE_KEY));
			CHECK(h.tiles[y][x] != TILE_KEY_CHEST && !h.pickups[MAX_PICKUPS - 1].alive);
			if (altar.w) CHECK(h.relief.altar.w == altar.w && h.relief.altar.x == altar.x && h.relief.altar.y == altar.y);
			remove(save);
		}
	}
	CHECK(seen == 15);
	roomtpl_unload();
}

static void altar_rows_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	unsigned seen = 0;
	for (int level = 1; level <= 5 && seen != 3; level++) for (uint32_t seed = 1; seed <= 100 && seen != 3; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int i = 0; i < g.dun.nrooms && seen != 3; i++) {
			const DunRoom *r = &g.dun.rooms[i];
			if (!dungeon_key_room(r) || !game_restore(&g, level, seed, r->gx, r->gy, g.seen)) continue;
			const RoomRelief *a = &g.relief;
			if (a->altar_row_count < 2) continue;
			const int cell = g.cy * DUN_GRID + g.cx, y = a->altar_row_y;
			for (int j = 0; j < MAX_ENEMIES; j++) g.enemies[j].alive = false;
			for (int j = 0; j < a->altar_row_count && seen != 3; j++) {
				const int x = a->altar_row_x + j, t = g.tiles[y][x];
				const unsigned type = t == 5 ? 1u : t == TILE_ALTAR_CHEST ? 2u : 0u;
				if (!type || (seen & type)) continue;
				g.p.x = x * TILE + 8; g.p.y = y * TILE + 26; g.p.dir = DIR_UP;
				g.p.lower_floor = g.key_lower; g.p.state = PS_FREE;
				g.p.maxhp = START_HP; g.p.hp = 2 * HP_HEART; g.opt[GO_CURSES] = 0;
				step(&g, 0, IN_ACTION);
				finish_chest(&g);
				CHECK(g.tiles[y][x] == (type == 1 ? 0 : TILE_CHEST_OPEN) && (g.altar_looted[cell] & (1u << j)) && g.tiles[g.key_y][g.key_x] == TILE_KEY_CHEST);
				if (type == 1) {
					CHECK(g.p.carry_pot_drop != DROP_NONE);
					for (int n = 0; n < LIFT_TICKS; n++) step(&g, 0, 0);
					CHECK(g.p.carry);
					const int drop = g.p.carry_pot_drop;
					step(&g, 0, IN_ACTION);
					CHECK(!g.p.carry && g.thrown.pot_drop == drop && !g.p.carry_pot_drop);
				}
				const char *path = "/tmp/doi_altar_row.bin";
				CHECK(save_write(&g, path)); game_init(&h);
				CHECK(save_read(&h, path) && h.altar_looted[cell] == g.altar_looted[cell]);
				CHECK(h.relief.altar_row_x == a->altar_row_x && h.relief.altar_row_y == a->altar_row_y);
				CHECK(h.tiles[y][x] != t && h.tiles[h.key_y][h.key_x] == TILE_KEY_CHEST);
				remove(path);
				seen |= type;
				break;
			}
		}
	}
	CHECK(seen == 3);
	roomtpl_unload();
}

static void gem_room_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	CHECK(game_start_level(&g, 10, 123));
	bool found = false;
	for (int i = 0; i < g.dun.nrooms && !found; i++) {
		const DunRoom *r = &g.dun.rooms[i];
		if (r->kind != ROOM_SECRET_GEM || !game_restore(&g, 10, 123, r->gx, r->gy, g.seen)) continue;
		const unsigned live = g.secret_room_live;
		if (!(live & (live - 1))) continue;
		unsigned colors = 0;
		for (int j = 0; j < MAX_PICKUPS; j++) if (live & (1u << j)) {
			const Pickup *k = &g.pickups[j];
			CHECK(k->alive && k->kind == PICK_GEM && !(colors & (1u << k->amount)));
			colors |= 1u << k->amount;
		}
		int j = 0;
		while (!(live & (1u << j))) j++;
		const int color = g.pickups[j].amount, cell = g.cy * DUN_GRID + g.cx;
		g.p.lower_floor = g.pickups[j].lower;
		g.p.x = g.pickups[j].x; g.p.y = g.pickups[j].y;
		g.pickups[j].life = 1; /* room prizes do not expire */
		step(&g, 0, 0);
		CHECK(g.p.gems[color] == 1 && (g.secret_room_taken[cell] & (1u << j)));
		const char *save = "/tmp/doi_gem_room.bin";
		CHECK(save_write(&g, save)); game_init(&h);
		CHECK(save_read(&h, save) && h.p.gems[color] == 1);
		CHECK(h.secret_room_live == (live & ~(1u << j)) && !h.pickups[j].alive);
		remove(save);
		found = true;
	}
	CHECK(found);
	roomtpl_unload();
}

static void rupee_room_cases(const char *path)
{
	static Game g, h;
	CHECK(roomtpl_load(path));
	CHECK(enter_kind(&g, ROOM_SECRET_RUPEE, NULL));
	if (game_room_kind(&g) != ROOM_SECRET_RUPEE) { roomtpl_unload(); return; }
	const int cell = g.cy * DUN_GRID + g.cx;
	const uint32_t live = g.secret_room_live;
	int j = SECRET_ROOM_SLOTS - 1, count = 0;
	for (int i = 0; i < SECRET_ROOM_SLOTS; i++) if (live & (1u << i)) {
		const Pickup *k = &g.pickups[i];
		CHECK(k->alive && k->kind == PICK_RUPEE && k->amount == 5);
		count++;
	}
	while (j >= 0 && !(live & (1u << j))) j--;
	CHECK(count >= 7 && j >= 8);
	if (j >= 8) {
		g.p.x = g.pickups[j].x; g.p.y = g.pickups[j].y;
		g.p.lower_floor = !g.pickups[j].lower;
		g.pickups[j].life = 1;
		step(&g, 0, 0);
		CHECK(g.p.rupees == 0 && g.secret_room_live == live);
		g.p.lower_floor = g.pickups[j].lower;
		step(&g, 0, 0);
		CHECK(g.p.rupees == 5 && g.secret_room_taken[cell] == (1u << j));
		CHECK(g.secret_room_live == (live & ~(1u << j)));
		const char *save = "/tmp/doi_rupee_room.bin";
		CHECK(save_write(&g, save));
		game_init(&h);
		CHECK(save_read(&h, save) && h.p.rupees == 5);
		CHECK(h.secret_room_live == (live & ~(1u << j)) && !h.pickups[j].alive);
		remove(save);
	}
	roomtpl_unload();
}

static void dedicated_kinstone_room_cases(const char *path)
{
	static Game g, h;
	CHECK(roomtpl_load(path));
	bool found = false;
	for (uint32_t seed = 1; seed <= 180 && !found; seed++) {
		game_init(&g);
		CHECK(game_start_level(&g, 2, seed));
		for (int i = 0; i < g.dun.nrooms && !found; i++) {
			const DunRoom room = g.dun.rooms[i];
			if (room.kind != ROOM_SECRET_KINSTONE && room.kind != ROOM_OPEN_KINSTONE) continue;
			CHECK(game_restore(&g, 2, seed, room.gx, room.gy, g.seen));
			found = g.nkinstone_sites == 4;
		}
	}
	CHECK(found);
	if (!found) { roomtpl_unload(); return; }
	unsigned colors = 0;
	for (int i = 0; i < 4; i++) colors |= 1u << g.kinstone_sites[i].color;
	CHECK(colors == 15);
	const int site = 3, x = g.kinstone_sites[site].x, y = g.kinstone_sites[site].y;
	const int color = g.kinstone_sites[site].color, cell = g.cy * DUN_GRID + g.cx;
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, color, 1));
	g.p.x = x * TILE + 8; g.p.y = y * TILE + 22; g.p.dir = DIR_UP;
	g.p.lower_floor = !g.kinstone_lower;
	step(&g, 0, IN_ACTION);
	CHECK(!g.kinstone_offer && g.tiles[y][x] == TILE_KINSTONE + color);
	g.p.lower_floor = g.kinstone_lower;
	step(&g, 0, IN_ACTION);
	CHECK(g.kinstone_offer && g.kinstone_active == site);
	game_kinstone_answer(&g, true);
	for (int t = 0; t < 85 && g.kinstone_timer; t++) step(&g, 0, 0);
	CHECK(g.kinstone_taken[cell] == (1u << 9) && g.tiles[y + 1][x - 1] == TILE_KINSTONE_CHEST_0 && g.tiles[y + 1][x] == TILE_KINSTONE_CHEST_1);
	g.p.x = (x - 1) * TILE + 8; g.p.y = (y + 1) * TILE + 22; g.p.dir = DIR_UP;
	step(&g, 0, IN_ACTION);
	finish_chest(&g);
	CHECK(g.kinstone_taken[cell] == (3u << 9) && g.tiles[y + 1][x - 1] == TILE_CHEST_OPEN);
	const char *save = "/tmp/doi_kinstone_room.bin";
	CHECK(save_write(&g, save)); game_init(&h);
	CHECK(save_read(&h, save) && h.nkinstone_sites == 4 && h.kinstone_taken[cell] == (3u << 9));
	CHECK(h.tiles[y + 1][x] == TILE_KINSTONE_CHEST_1 && h.tiles[y + 1][x - 1] == TILE_CHEST_OPEN);
	for (int i = 0; i < site; i++)
		CHECK(h.tiles[h.kinstone_sites[i].y][h.kinstone_sites[i].x] == TILE_KINSTONE + h.kinstone_sites[i].color);
	remove(save);
	roomtpl_unload();
}

static void torch_shutter_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	bool found = false;
	for (int level = 2; level <= 12 && !found; level++) for (uint32_t seed = 1; seed <= 70 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int i = 0; i < g.dun.nrooms && !found; i++) {
			const DunRoom *r = &g.dun.rooms[i];
			if (r->special == 3 && game_restore(&g, level, seed, r->gx, r->gy, g.seen) && g.nswitch_torches >= 2)
				for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) found |= g.tiles[y][x] == 9;
		}
	}
	CHECK(found);
	if (!found) { roomtpl_unload(); return; }
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	const int cell = g.cy * DUN_GRID + g.cx;
	for (int i = 0; i < g.nswitch_torches; i++) {
		const int q = g.switch_torches[i], x = q % COLS, y = q / COLS;
		CHECK(g.tiles[y][x] == 6 && !g.torch[y][x]);
		g.p.x = x * TILE + 8; g.p.y = y * TILE + 22; g.p.dir = DIR_UP; g.p.state = PS_FREE;
		step(&g, 0, IN_ACTION);
		CHECK(g.torch[y][x] > 0 && !(g.looted[cell] & 2));
		for (int n = 0; n < 25; n++) step(&g, 0, 0);
		CHECK(g.torch[y][x] == TORCH_LIT);
		CHECK(((g.looted[cell] & 2) != 0) == (i == g.nswitch_torches - 1));
	}
	CHECK(save_write(&g, "/tmp/doi_torch_gate.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_torch_gate.bin") && (h.looted[cell] & 2));
	CHECK(h.nswitch_torches == g.nswitch_torches);
	for (int i = 0; i < h.nswitch_torches; i++) {
		const int q = h.switch_torches[i];
		CHECK(h.torch[q / COLS][q % COLS] == TORCH_LIT);
	}
	remove("/tmp/doi_torch_gate.bin");
	roomtpl_unload();
}

static void floor_switch_cases(const char *path)
{
	CHECK(roomtpl_load(path));
	static Game g, h; bool found = false; game_init(&g);
	for (int level = 2; level <= 12 && !found; level++) for (uint32_t seed = 1; seed <= 40 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int y = 0; y < DUN_GRID && !found; y++) for (int x = 0; x < DUN_GRID && !found; x++) {
			if (g.dun.map[y][x] < 0) continue;
			if (game_restore(&g, level, seed, x, y, g.seen) && g.switch_x >= 0) found = true;
		}
	}
	CHECK(found); if (!found) { roomtpl_unload(); return; }
	const int sx = g.switch_x, sy = g.switch_y, cx = g.switch_chest_x, cy = g.switch_chest_y;
	const int cell = g.cy * DUN_GRID + g.cx;
	CHECK(g.tiles[sy][sx] == 5 && g.tiles[cy][cx] == 0 && !(g.looted[cell] & 2));
	g.p.x = sx * TILE + 8; g.p.y = sy * TILE + 22; g.p.dir = DIR_UP; g.p.hurt = 0;
	g.p.lower_floor = game_floor_at(&g, sx * TILE + 8, sy * TILE + 8);
	step(&g, 0, IN_ACTION); CHECK(g.tiles[sy][sx] == TILE_SWITCH);
	g.p.state = PS_FREE; g.p.carry = false; g.p.x = sx * TILE + 8; g.p.y = sy * TILE + 8;
	step(&g, 0, 0); CHECK((g.looted[cell] & 2) && g.tiles[cy][cx] == 7);
	/* Saving next to the revealed chest must not erase it on load. */
	g.p.x = cx * TILE + 8; g.p.y = cy * TILE + 20;
	CHECK(save_write(&g, "/tmp/doi_floor_switch.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_floor_switch.bin") && (h.looted[cell] & 2));
	bool chest = false; for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) chest |= h.tiles[y][x] == 7;
	CHECK(chest); remove("/tmp/doi_floor_switch.bin"); roomtpl_unload();
}

static void ring_full_ammo_cases(void)
{
	Game g; game_init(&g); quiet(&g); g.outside = false;
	g.p.x = 100; g.p.y = 100; g.p.dir = DIR_RIGHT; g.p.sel = USE_RING;
	g.p.rings = 12; g.p.ring_kind = 2; g.p.magic = 32; g.p.bombs = 8;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.magic == 24 && g.p.bombs == 8);
	bool bomb = false; for (int i = 0; i < MAX_PICKUPS; i++) bomb |= g.pickups[i].alive && g.pickups[i].kind == PICK_BOMBS && g.pickups[i].amount == 1;
	CHECK(bomb);
	g.p.ring_kind = 3; g.p.quiver = 40;
	step(&g, 0, IN_ITEM);
	bool arrows = false; for (int i = 0; i < MAX_PICKUPS; i++) arrows |= g.pickups[i].alive && g.pickups[i].kind == PICK_ARROWS && g.pickups[i].amount == 5;
	CHECK(arrows && g.p.magic == 16);
}

static void orb_wave_cases(void)
{
	Game g; game_init(&g); quiet(&g); g.outside = false; g.level = 1;
	g.p.x = 32; g.p.y = 32; g.tiles[7][9] = 6; g.torch[7][9] = 0;
	g.orb_waves[0] = (OrbWave){ .x = 136, .y = 120, .kind = 1, .alive = true };
	step(&g, 0, 0); CHECK(g.orb_waves[0].age == 1 && g.torch[7][9] == 0);
	for (int i = 0; i < 5; i++) step(&g, 0, 0);
	CHECK(g.torch[7][9] != 0);
	for (int i = 0; i < 67; i++) step(&g, 0, 0);
	CHECK(!g.orb_waves[0].alive);
	/* Phase 6 begins on tick 30. Its collision ends after its own tick 29,
	   while its animation continues through tick 41, for both elements. */
	for (int kind = 1; kind <= 2; kind++) {
		game_init(&g); quiet(&g); g.outside = false; g.level = 1;
		g.p.x = 32; g.p.y = 32;
		g.orb_waves[0] = (OrbWave){ .x = 136, .y = 120, .age = 59, .kind = kind, .alive = true };
		g.tiles[4][8] = 5; /* pot adjacent to the tower at (136,72) */
		step(&g, 0, 0); CHECK(g.tiles[4][8] == 0 && g.orb_waves[0].age == 60);
		g.tiles[4][8] = 5;
		step(&g, 0, 0); CHECK(g.tiles[4][8] == 5 && g.orb_waves[0].alive);
		for (int i = 0; i < 12; i++) step(&g, 0, 0);
		CHECK(!g.orb_waves[0].alive);
	}
}

static void inventory_drop_cases(void)
{
	static Game g, h;
	game_init(&g); quiet(&g);
	g.p.x = 100; g.p.y = 100; g.p.dir = DIR_RIGHT;
	g.p.rod_owned = 2; g.p.rod_kind = 1; g.p.rod_charges[1] = 9; g.p.sel = USE_ROD;
	g.p.inventory[12] = (InventorySlot){ 39, 1, 9, 1 }; g.p.equipped_cell = 13;
	game_inventory_compact(&g);
	CHECK(game_inventory_equipped(&g.p) == 8);
	const char *path = "/tmp/doi_inventory_equipped.bin";
	CHECK(save_write(&g, path)); game_init(&h);
	CHECK(save_read(&h, path) && game_inventory_equipped(&h.p) == 8); remove(path);

	for (int i = 0; i < MAX_PICKUPS; i++) g.pickups[i].alive = true;
	CHECK(!game_inventory_drop(&g, 7) && g.p.rod_charges[1] == 9 && game_inventory_equipped(&g.p) == 8);
	for (int i = 0; i < MAX_PICKUPS; i++) g.pickups[i].alive = false;
	CHECK(game_inventory_drop(&g, 7) && g.p.rod_owned == 0 && g.p.sel == USE_BOMB && g.p.inventory[7].item_class == -1);
	CHECK(g.pickups[0].alive && g.pickups[0].kind == PICK_INVENTORY);
	g.p.x = g.pickups[0].x; g.p.y = g.pickups[0].y;
	for (int i = 0; i < 20; i++) step(&g, 0, 0);
	CHECK(!g.pickups[0].alive && g.p.rod_owned == 2 && g.p.rod_charges[1] == 9 && g.p.inventory[7].item_index == 1);
	/* Gem colors consume distinct ordinary cases before the bag. */
	game_init(&h);
	for (int v = 0; v < 7; v++) CHECK(game_inventory_add_treasure(&h.p, game_slot_cap(&h), 14, v, 1));
	CHECK(game_slots_used(&h.p) == 7 && h.p.inventory[7].item_class == 14);
	CHECK(!game_inventory_add_treasure(&h.p, game_slot_cap(&h), 14, 7, 1) && h.p.gems[7] == 0);
	CHECK(game_inventory_add_treasure(&h.p, game_slot_cap(&h), 14, 0, 1) && h.p.inventory[7].amount == 2);
	h.p.items |= ITEM_GEM_BAG;
	game_inventory_sync_gems(&h.p);
	CHECK(h.p.inventory[32].item_class == 14 && h.p.inventory[32].amount == 2 && game_slots_used(&h.p) == 1);

	/* Colored fragments occupy different cases and survive a save and a drop. */
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, 0, 1));
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, 3, 2));
	CHECK(g.p.inventory[8].item_index == 0 && g.p.inventory[9].item_index == 3 && g.p.inventory[9].amount == 2);
	CHECK(save_write(&g, path)); game_init(&h);
	CHECK(save_read(&h, path) && h.p.inventory[8].item_index == 0 && h.p.inventory[9].item_index == 3);
	remove(path);
	CHECK(game_inventory_drop(&g, 9) && g.p.inventory[9].item_class == -1);
	g.p.x = g.pickups[0].x; g.p.y = g.pickups[0].y;
	for (int i = 0; i < 20; i++) step(&g, 0, 0);
	CHECK(g.p.inventory[9].item_class == 23 && g.p.inventory[9].item_index == 3 && g.p.inventory[9].amount == 2);

	/* The inventory raises a bomb; the equipped shortcut still places one directly. */
	g.p.bombs = 1; g.p.dir = DIR_RIGHT;
	const InventorySlot bomb = { 5, 0, 1, 1 };
	CHECK(game_inventory_use(&g, 5, &bomb) && g.carry_bomb == 1 && g.p.bombs == 0);
	for (int i = 0; i < LIFT_TICKS + 1; i++) step(&g, 0, 0);
	CHECK(g.p.carry && g.bombs[0].fuse == 80);
	const float launch = g.p.x;
	step(&g, 0, IN_ACTION);
	CHECK(!g.carry_bomb && g.p.state == PS_THROW && g.bombs[0].x > launch && g.bombs[0].fuse == 99);
	game_init(&g); quiet(&g); g.p.x = 96; g.p.y = 96; g.p.dir = DIR_RIGHT; g.p.bombs = 1;
	step(&g, 0, IN_ITEM); step(&g, 0, IN_ACTION);
	CHECK(g.carry_bomb && g.p.state == PS_LIFT && !g.p.bombs);
	for (int i = 0; i < LIFT_TICKS; i++) step(&g, 0, 0);
	step(&g, 0, IN_ACTION);
	CHECK(!g.carry_bomb && g.p.state == PS_THROW && g.bombs[0].x > 96 && !g.p.bombs);

}

static void inventory_storage_cases(void)
{
	Game g, h; game_init(&g); game_init(&h);
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		CHECK(g.p.inventory[i].item_class == -1 && g.p.inventory[i].item_index == -1 && g.p.inventory[i].amount == 0 && g.p.inventory[i].enabled == 1);
	CHECK(inventory_columns(0, false) == 7 && inventory_capacity(0, false) == 14);
	CHECK(inventory_columns(0, true) == 8 && inventory_capacity(0, true) == 16);
	CHECK(inventory_columns(1, false) == 6 && inventory_capacity(1, false) == 18 && inventory_capacity(2, false) == 24);
	CHECK(inventory_find_slot(g.p.inventory, 0, false, false, 33, 0, 3) == 7);
	CHECK(inventory_find_slot(g.p.inventory, 0, false, true, 14, 0, 3) == 32);
	g.p.inventory[7] = (InventorySlot){ 33, 0, 4, 1 };
	g.p.inventory[8] = (InventorySlot){ 33, 1, 2, 1 };
	g.p.inventory[37] = (InventorySlot){ 14, 8, 3, 1 };
	CHECK(inventory_find_slot(g.p.inventory, 0, false, false, 33, 1, 3) == 8);
	CHECK(inventory_find_slot(g.p.inventory, 0, false, false, 33, 2, 3) == 9);
	for (int i = 9; i < 14; i++) g.p.inventory[i] = (InventorySlot){ 6, 0, 0, 1 };
	CHECK(inventory_find_slot(g.p.inventory, 0, false, false, 33, 2, 3) == -1);
	CHECK(inventory_find_slot(g.p.inventory, 0, false, false, 33, 1, 3) == 8);
	CHECK(save_write(&g, "/tmp/doi_inventory_slots.bin"));
	CHECK(save_read(&h, "/tmp/doi_inventory_slots.bin"));
	CHECK(memcmp(g.p.inventory, h.p.inventory, sizeof g.p.inventory) == 0);
	remove("/tmp/doi_inventory_slots.bin");
	game_init(&g); quiet(&g);
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_FOOD, 100, true, 2 };
	step(&g, 0, 0);
	CHECK(g.p.food[2] == 1 && g.p.inventory[7].item_class == 13 && g.p.inventory[7].item_index == 2 && g.p.inventory[7].amount == 1);
	g.p.sel = USE_FOOD; g.p.hp -= HP_HEART;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.food[2] == 0 && g.p.inventory[7].item_class == -1);
	for (int i = 7; i < 14; i++) g.p.inventory[i] = (InventorySlot){ 13, i - 7, 1, 1 };
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_FOOD, 100, true, 0 };
	/* An existing stack can still be increased in a full inventory. */
	step(&g, 0, 0); CHECK(!g.pickups[0].alive && g.p.inventory[7].amount == 2);
	g.p.inventory[7] = (InventorySlot){ 6, 0, 0, 1 };
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_FOOD, 100, true, 0 };
	step(&g, 0, 0); CHECK(g.pickups[0].alive && g.p.food[0] == 2);
	game_init(&g); begin_ready(&g, BONUS_ROD, 0, 42); quiet(&g);
	int rod_slot = inventory_find_slot(g.p.inventory, g.p.bag, false, false, 39, 0, 4);
	CHECK(rod_slot >= 0 && g.p.inventory[rod_slot].item_class == 39 && g.p.inventory[rod_slot].amount == 16);
	g.p.sel = USE_ROD; g.p.rod_kind = 0;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.rod_charges[0] == 15 && g.p.inventory[rod_slot].amount == 15);
	g.p.magic = MAX_MAGIC;
	CHECK(game_rod_recharge(&g) && g.p.inventory[rod_slot].amount == 16);
	game_init(&g); begin_ready(&g, BONUS_ORBS, 0, 42); quiet(&g);
	int orb_slot = inventory_find_slot(g.p.inventory, g.p.bag, false, false, 33, 0, 3);
	CHECK(orb_slot >= 0 && g.p.inventory[orb_slot].item_class == 33 && g.p.inventory[orb_slot].amount == 10);
	g.p.sel = USE_ORB; step(&g, 0, IN_ITEM);
	CHECK(g.p.orbs[0] == 9 && g.p.inventory[orb_slot].amount == 9);
}

static void rod_charger_cases(const char *path)
{
	static Game g; game_init(&g); CHECK(roomtpl_load(path));
	CHECK(game_start_level(&g, 10, 123)); CHECK(game_restore(&g, 10, 123, 4, 2, g.seen));
	int x = -1, y = -1;
	for (int j = 1; j < ROWS - 2; j++) for (int i = 1; i < COLS - 1; i++)
		if (g.tiles[j][i] == TILE_ROD_CHARGER) { x = i; y = j; }
	CHECK(x >= 0); if (x < 0) { roomtpl_unload(); return; }
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.rod_owned |= 2; g.p.rod_kind = 1; g.p.rod_charges[1] = 0; g.p.sel = USE_ROD; g.p.magic = 40;
	g.p.x = x * TILE + 8; g.p.y = y * TILE - 10; g.p.dir = DIR_DOWN; g.p.state = PS_FREE;
	g.p.lower_floor = game_floor_at(&g, x * TILE + 8, y * TILE + 8);
	step(&g, IN_ACTION, IN_ACTION); CHECK(g.p.rod_charges[1] == 1 && g.p.magic == 36);
	for (int i = 0; i < 13; i++) step(&g, IN_ACTION, 0);
	CHECK(g.p.rod_charges[1] == 2 && g.p.magic == 32);
	g.p.dir = DIR_UP; step(&g, IN_ACTION, 0); CHECK(g.p.rod_charges[1] == 2);
	roomtpl_unload();
}

static int kinstone_stock(const Player *p, int color)
{
	int amount = 0;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		if (p->inventory[i].item_class == 23 && p->inventory[i].item_index == color) amount += p->inventory[i].amount;
	return amount;
}

static void one_way_shutter_cases(const char *path)
{
	static Game g;
	static const uint32_t go[4] = { IN_UP, IN_RIGHT, IN_DOWN, IN_LEFT };
	game_init(&g); CHECK(roomtpl_load(path));
	bool found = false, lower = false;
	int pos = 0, from = 0, tx = 0, ty = 0, dx = 0, dy = 0;
	for (int level = 2; level <= 5 && !found; level++) for (uint32_t seed = 1; seed <= 20 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int y = 0; y < DUN_GRID && !found; y++) for (int x = 0; x < DUN_GRID && !found; x++) {
			int ri = g.dun.map[y][x];
			if (ri < 0 || g.dun.rooms[ri].special != 3 || g.dun.rooms[ri].kind != ROOM_NORMAL) continue;
			if (!game_restore(&g, level, seed, x, y, g.seen)) continue;
			DunSide here[4]; memcpy(here, g.edges, sizeof here);
			for (int s = 0; s < 4 && !found; s++) for (int k = 0; k < here[s].n && !found; k++) {
				if (here[s].status[k] != DOOR_SWITCH) continue;
				pos = here[s].pos[k];
				tx = s == SIDE_LEFT ? 0 : s == SIDE_RIGHT ? COLS - 1 : pos / TILE;
				ty = s == SIDE_TOP ? 0 : s == SIDE_BOTTOM ? ROWS - 1 : pos / TILE;
				int nx, ny;
				if (g.tiles[ty][tx] != 9 || dungeon_cross(&g.dun, x, y, s, pos, &nx, &ny) != DUN_MOVE) continue;
				DunSide other[4]; dungeon_openings(&g.dun, nx, ny, other);
				from = (s + 2) % 4;
				for (int j = 0; j < other[from].n; j++) {
					if (other[from].status[j] != DOOR_OPEN || other[from].pos[j] != pos) continue;
					found = game_restore(&g, level, seed, nx, ny, g.seen);
					lower = other[from].lower[j] != 0;
					dx = x; dy = y;
					break;
				}
			}
		}
	}
	CHECK(found);
	if (!found) { roomtpl_unload(); return; }
	quiet(&g);
	g.p.lower_floor = lower;
	g.p.x = from == SIDE_LEFT ? 42 : from == SIDE_RIGHT ? ROOM_W - 42 : (float)pos;
	g.p.y = from == SIDE_TOP ? 50 : from == SIDE_BOTTOM ? ROOM_H - 32 : (float)pos + 2;
	for (int i = 0; i < 30 && !g.trans.active; i++) step(&g, go[from], 0);
	CHECK(g.trans.active && g.cx == dx && g.cy == dy && g.tiles[ty][tx] == 0 && g.trans.shutter_pos == pos);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	for (int i = 0; i < 90 && (g.trans.active || g.auto_t); i++) step(&g, 0, 0);
	CHECK(!g.trans.active && g.auto_t == 0 && g.tiles[ty][tx] == 9 && g.trans.shutter_pos == -1);
	CHECK(!(g.looted[dy * DUN_GRID + dx] & 2) && game_player_free(&g, g.p.x, g.p.y));
	roomtpl_unload();
}

static void kinstone_cases(const char *path)
{
	static Game g, h;
	game_init(&g); CHECK(roomtpl_load(path));
	bool found = false;
	for (int level = 2; level <= 5 && !found; level++) for (uint32_t seed = 1; seed <= 32 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int cy = 0; cy < DUN_GRID && !found; cy++) for (int cx = 0; cx < DUN_GRID && !found; cx++)
			if (g.dun.map[cy][cx] >= 0 && game_restore(&g, level, seed, cx, cy, g.seen))
				found = g.kinstone_x >= 0;
	}
	CHECK(found);
	if (!found) { roomtpl_unload(); return; }

	const int x = g.kinstone_x, y = g.kinstone_y, color = g.kinstone_color;
	const int wrong = (color + 1) % KINSTONE_TYPES, idx = g.cy * DUN_GRID + g.cx;
	const char *save = "/tmp/doi_kinstone_fusion.bin";
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.intro = 0; clear_dialogue(&g);
	g.p.x = x * TILE + 8; g.p.y = (y + 1) * TILE + 10; g.p.dir = DIR_UP; g.p.state = PS_FREE;
	CHECK(g.tiles[y][x] == TILE_KINSTONE + color);
	/* Teleporting the fixture must set its physical floor too. The site
	   must not offer a fusion to Link standing on the other layer. */
	g.p.lower_floor=!g.kinstone_lower;
	step(&g,IN_ACTION,IN_ACTION);CHECK(!g.dlg.active && !g.kinstone_offer);
	g.p.lower_floor=g.kinstone_lower;

	/* Enemy fragments keep their color when picked up. */
	game_drop_item(&g, g.p.x, g.p.y, DROP_KINSTONE, 16);
	CHECK(g.pickups[0].alive && g.pickups[0].kind == PICK_KINSTONE);
	int drop_color = g.pickups[0].amount;
	step(&g, 0, 0);
	CHECK(!g.pickups[0].alive && kinstone_stock(&g.p, drop_color) == 1);
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++)
		if (g.p.inventory[i].item_class == 23) CHECK(game_inventory_drop(&g, i));
	for (int i = 0; i < MAX_PICKUPS; i++) g.pickups[i].alive = false;

	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, wrong, 1));
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, KINSTONE_UNTYPED, 1));
	step(&g, IN_ACTION, IN_ACTION);
	CHECK(g.dlg.active && !g.kinstone_offer && kinstone_stock(&g.p, wrong) == 1);
	clear_dialogue(&g);
	CHECK(game_inventory_add_treasure(&g.p, game_slot_cap(&g), 23, color, 2));

	Ui ui; ui_init(&ui, 0); ui.screen = SCR_PLAY;
	step(&g, IN_ACTION, IN_ACTION); CHECK(g.kinstone_offer);
	ui_step(&ui, &g, 0); CHECK(ui.screen == SCR_KINSTONE_CONFIRM && ui.cursor == 0);
	ui_step(&ui, &g, UI_BACK); CHECK(ui.screen == SCR_PLAY);
	CHECK(!g.kinstone_offer && !g.kinstone_timer && kinstone_stock(&g.p, color) == 2);

	step(&g, IN_ACTION, IN_ACTION); CHECK(g.kinstone_offer);
	ui_step(&ui, &g, 0); ui_step(&ui, &g, UI_RIGHT); ui_step(&ui, &g, UI_OK);
	CHECK(ui.screen == SCR_PLAY);
	CHECK(g.kinstone_timer > 0 && (g.looted[idx] & LOOTED_KINSTONE_FUSED));
	CHECK(kinstone_stock(&g.p, color) == 1 && kinstone_stock(&g.p, wrong) == 1 &&
	      kinstone_stock(&g.p, KINSTONE_UNTYPED) == 1);
	for (int i = 0; i < 100 && g.kinstone_timer; i++) step(&g, 0, 0);
	CHECK(!g.kinstone_timer && !g.tiles[y][x] && game_player_free(&g, g.p.x, g.p.y));
	CHECK(g.tiles[y + 1][x - 1] == TILE_KINSTONE_CHEST_0 && g.tiles[y + 1][x] == TILE_KINSTONE_CHEST_1);

	g.p.x = (x - 1) * TILE + 8; g.p.y = (y + 2) * TILE + 10;
	g.p.lower_floor=!g.kinstone_lower;
	step(&g,IN_ACTION,IN_ACTION);
	CHECK(g.tiles[y+1][x-1]==TILE_KINSTONE_CHEST_0 && !g.stats[GS_TREASURES]);
	g.p.lower_floor=g.kinstone_lower;
	step(&g, IN_ACTION, IN_ACTION); finish_chest(&g);
	CHECK(g.tiles[y + 1][x - 1] == TILE_CHEST_OPEN && g.tiles[y + 1][x] == TILE_KINSTONE_CHEST_1 && g.stats[GS_TREASURES] == 1);
	CHECK(save_write(&g, save)); game_init(&h); CHECK(save_read(&h, save));
	CHECK(!h.tiles[y][x] && h.tiles[y + 1][x - 1] == TILE_CHEST_OPEN && h.tiles[y + 1][x] == TILE_KINSTONE_CHEST_1);
	CHECK(kinstone_stock(&h.p, color) == 1);

	for (int i = 0; i < MAX_ENEMIES; i++) h.enemies[i].alive = false;
	h.p.x = x * TILE + 8; h.p.y = (y + 2) * TILE + 10; h.p.dir = DIR_UP;
	uint32_t previous = h.stats[GS_TREASURES];
	step(&h, IN_ACTION, IN_ACTION); finish_chest(&h);
	CHECK(h.tiles[y + 1][x] == TILE_CHEST_OPEN && (h.looted[idx] & LOOTED_KINSTONE_RIGHT));
	CHECK(h.stats[GS_TREASURES] == previous + 1);
	remove(save);
	roomtpl_unload();
}

static void fixed_outline_cases(const char *path)
{
	static Game g;
	game_init(&g); CHECK(roomtpl_load(path));
	CHECK(game_start_level(&g, 3, 1) && game_start_tent(&g));
	CHECK(g.relief.exact_outline && game_player_free(&g, g.p.x, g.p.y));
	/* Walk from the original entrance to the left of the tent without leaving the enclosure. */
	for (int i = 0; i < 80 && g.p.x < TENT_X * TILE - 14; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.p.x >= TENT_X * TILE - 14 && g.p.x < TENT_X * TILE);
	step(&g, 0, IN_ACTION);
	CHECK(g.tent_ask);
	g.tent_ask = false;
	CHECK(game_start_level(&g, 10, 1));
	CHECK(game_restore(&g, 10, 1, 3, 2, g.seen));
	CHECK(g.relief.exact_outline && g.relief.exact_lower && g.relief.nbridges);
	roomtpl_unload();
}

/* Objects at identical coordinates on both floors must not interact. */
static void floor_actor_cases(void)
{
	static Game g;
	game_init(&g); CHECK(game_start_level(&g, 1, 123));
	quiet(&g); g.relief = (RoomRelief){0}; g.fade = g.auto_t = 0;
	g.p.x = 80; g.p.y = 100; g.p.state = PS_FREE; g.p.dir = DIR_RIGHT;
	Enemy *e = put_still(&g, 0, EN_OCTOROK, 80, 100);
	e->lower = true;
	const int hp = g.p.hp, rupees = g.p.rupees;
	g.pickups[0] = (Pickup){ .x = 80, .y = 100, .kind = PICK_RUPEE, .life = 600, .alive = true, .amount = 5, .lower = true };
	shot_fire(&g, 80, 100, 0, 0, PROJ_ROCK, 1, true);
	step(&g, 0, 0);
	CHECK(g.p.hp == hp && g.p.rupees == rupees && g.pickups[0].alive && g.shots[0].alive);
	g.shots[0].alive = false;
	g.p.lower_floor = true;
	step(&g, 0, 0);
	CHECK(g.p.hp < hp);
	e->x = 112; e->y = 100; g.p.x = 80; g.p.y = 100; g.p.hurt = 0; g.p.state = PS_FREE; g.p.kx = g.p.ky = 0;
	step(&g, 0, 0);
	CHECK(g.p.rupees == rupees + 5 && !g.pickups[0].alive);

	/* An arrow already on the upper floor stays there when Link moves below it. */
	const float energy = e->energy;
	g.arrows[0] = (Arrow){ .x = 105, .y = 100, .vx = 5, .life = 20, .alive = true };
	step(&g, 0, 0);
	CHECK(e->energy == energy && g.arrows[0].alive);
	g.arrows[0] = (Arrow){ .x = 105, .y = 100, .vx = 5, .life = 20, .alive = true, .lower = true };
	g.p.lower_floor = false;
	step(&g, 0, 0);
	CHECK(e->hit || e->energy < energy);
	CHECK(!g.arrows[0].alive);
	/* Killing a lower-floor enemy leaves its loot downstairs, even with Link upstairs. */
	e->state = ES_KNOCK; e->energy = 0; e->ktime = 1; e->held = DROP_RUPEE;
	step(&g, 0, 0);
	CHECK(g.pickups[0].alive && g.pickups[0].lower && g.pickups[0].kind == PICK_RUPEE);
}

/* Link can stand directly above a mechanism without triggering it. */
static void floor_mechanism_cases(void)
{
	static Game g;
	game_init(&g); CHECK(game_start_level(&g, 1, 123));
	quiet(&g); g.relief = (RoomRelief){0}; g.relief.split_floor = true;
	g.fade = g.auto_t = 0;
	const int x = 8, y = 6;
	g.relief.lower[y][x] = 15;
	g.p.x = x * TILE + 8; g.p.y = y * TILE + 22; g.p.dir = DIR_UP;
	g.tiles[y][x] = 5;
	step(&g, 0, IN_ACTION);
	CHECK(g.tiles[y][x] == 5 && g.p.state == PS_FREE);
	g.p.state = PS_FREE; g.p.st = 0; g.tiles[y][x] = 6;
	step(&g, 0, IN_ACTION);
	CHECK(!g.torch[y][x]);
	g.tiles[y][x] = TILE_CRYSTAL;
	step(&g, 0, IN_SWORD);
	CHECK(!g.crystal_blue);
	g.p.swing = 0; g.crystal_blue = false; g.crystal_cooldown = 0;
	g.p.lower_floor = true;
	step(&g, 0, IN_SWORD);
	CHECK(g.crystal_blue);

	/* A lower-floor plate opens its chest only when Link is on that floor. */
	g.p.swing = 0;
	g.switch_x = x; g.switch_y = y; g.switch_chest_x = x + 2; g.switch_chest_y = y;
	g.tiles[y][x] = TILE_SWITCH;
	g.p.x = x * TILE + 8; g.p.y = y * TILE + 8;
	g.p.lower_floor = false;
	step(&g, 0, 0);
	CHECK(g.tiles[y][x + 2] == 0);
	g.p.lower_floor = true;
	step(&g, 0, 0);
	CHECK(g.tiles[y][x + 2] == 7);
}

/* An upper and lower door can occupy the very same projected pixels.
   Unlocking one must neither unlock nor block the other one. */
static void stacked_door_cases(void)
{
	static Game g;
	game_init(&g);
	g.level = 2; g.cx = 1; g.cy = 1;
	memset(g.dun.map, -1, sizeof g.dun.map);
	g.dun.nrooms = 2; g.dun.entrance = g.dun.exit_room = g.dun.boss_room = -1;
	g.dun.map[1][1] = 0; g.dun.map[0][1] = 1;
	g.dun.rooms[0] = (DunRoom){ .gx = 1, .gy = 1, .gw = 1, .gh = 1, .ndoors = 2, .warp = -1 };
	g.dun.rooms[1] = (DunRoom){ .gx = 1, .gy = 0, .gw = 1, .gh = 1, .ndoors = 2, .warp = -1 };
	for (int k = 0; k < 2; k++) {
		g.dun.rooms[0].doors[k] = (DunDoor){ .x = 128, .y = 16, .side = SIDE_TOP, .status = DOOR_LOCKED, .lower = k, .link = 1 };
		g.dun.rooms[1].doors[k] = (DunDoor){ .x = 128, .y = 240, .side = SIDE_BOTTOM, .status = DOOR_LOCKED, .lower = k, .link = 0 };
	}
	game_rebuild(&g);
	g.p.x = 128; g.p.y = 24; g.p.dir = DIR_UP; g.p.keys = 1;
	CHECK(game_wall_floor(&g, 128, 8, false) && game_wall_floor(&g, 128, 8, true));
	/* The edge fallback must still reject a locked door after knockback or a forced move. */
	g.p.lower_floor = true; g.p.y = 3;
	step(&g, 0, 0);
	CHECK(g.cy == 1 && !g.trans.active && g.p.keys == 1);
	g.cx = 1; g.cy = 1; game_rebuild(&g);
	g.p.x = 138.25f; g.p.y = 26; g.p.lower_floor = false;
	step(&g, IN_UP, 0);
	CHECK(g.p.x == 136.75f && g.p.keys == 0 && !game_wall_floor(&g, 128, 8, false) && game_wall_floor(&g, 128, 8, true));
	CHECK(g.unlocked_doors[1 * DUN_GRID + 1][SIDE_TOP] == 1 && g.unlocked_doors[1][SIDE_BOTTOM] == 1);
	game_rebuild(&g);
	CHECK(!game_wall_floor(&g, 128, 8, false) && game_wall_floor(&g, 128, 8, true));
	g.p.lower_floor = true; g.p.x = 128; g.p.y = 24;
	for (int i = 0; i < 22; i++) step(&g, IN_UP, 0);
	CHECK(g.cy == 1 && !g.trans.active && g.p.lower_floor);
	/* An open doorway catches a slightly off-centre approach. It must
	   neither catch a player farther along the wall nor use the other floor. */
	g.p.lower_floor = false; g.p.x = 154.25f; g.p.y = 38;
	for (int i = 0; i < 22; i++) step(&g, IN_UP, 0);
	CHECK(g.cy == 1 && !g.trans.active);
	g.p.x = 138.25f; g.p.y = 38;
	for (int i = 0; i < 90 && g.cy == 1; i++) step(&g, IN_UP, 0);
	CHECK(g.cy == 0 && !g.p.lower_floor);
	CHECK(!game_wall_floor(&g, 128, ROOM_H - 8, false) && game_wall_floor(&g, 128, ROOM_H - 8, true));
}

static void offset_lock_cases(void)
{
	static Game g;
	static const int dx[] = {0,1,0,-1}, dy[] = {-1,0,1,0};
	static const int dir[] = {DIR_UP, DIR_RIGHT, DIR_DOWN, DIR_LEFT};
	static const unsigned input[] = {IN_UP, IN_RIGHT, IN_DOWN, IN_LEFT};
	for (int side = 0; side < 4; side++) for (int floor = 0; floor < 2; floor++)
		for (int off = -12; off <= 12; off += 3) {
			game_init(&g); quiet(&g);
			g.level = 2; g.cx = g.cy = 2;
			memset(g.dun.map, -1, sizeof g.dun.map);
			g.dun.nrooms = 2; g.dun.map[2][2] = 0;
			g.dun.map[2 + dy[side]][2 + dx[side]] = 1;
			g.dun.rooms[0] = (DunRoom){ .gx=2, .gy=2, .gw=1, .gh=1, .warp=-1 };
			g.dun.rooms[1] = (DunRoom){ .gx=2+dx[side], .gy=2+dy[side], .gw=1, .gh=1, .warp=-1 };
			g.edges[side] = (DunSide){ .kind=DUN_DOORS, .n=1, .pos={128}, .lower={floor},
			    .status={DOOR_LOCKED}, .tile={8} };
			g.p.lower_floor = floor; g.p.dir = dir[side]; g.p.keys = 1;
			g.p.x = side == SIDE_LEFT ? 24 : side == SIDE_RIGHT ? ROOM_W - 24 : 128 + off;
			g.p.y = side == SIDE_TOP ? 26 : side == SIDE_BOTTOM ? ROOM_H - 24 : 130 + off;
			for (int t = 0; t < 16 && g.p.keys; t++) step(&g, input[side], 0);
			CHECK(!g.p.keys && g.edges[side].tile[0] == 0);
		}
}

static void doorway_pot_cases(const char *path)
{
	static Game g;
	CHECK(roomtpl_load(path));
	unsigned doors = 0, pots = 0;
	for (int level = 1; level < DUN_LEVELS; level++) for (uint32_t seed = 1; seed <= 3; seed++) {
		game_init(&g);
		CHECK(game_start_level(&g, level, seed));
		for (int cy = 0; cy < DUN_GRID; cy++) for (int cx = 0; cx < DUN_GRID; cx++) {
			if (g.dun.map[cy][cx] < 0) continue;
			g.cx = cx; g.cy = cy; game_rebuild(&g);
			for (int s = 0; s < 4; s++) {
				const DunSide *d = &g.edges[s];
				if (d->kind != DUN_DOORS) continue;
				for (int k = 0; k < d->n; k++) {
					doors++;
					for(int i=0;i<MAX_ENEMIES;i++) {
						const Enemy *e=&g.enemies[i];
						if(!e->alive || !e->spawn_id || e->spawn_id>MAX_ENEMIES ||
						    e->lower!=(d->lower[k]!=0)) continue;
						const float depth=s==SIDE_TOP?e->y:s==SIDE_BOTTOM?ROOM_H-e->y:
						    s==SIDE_LEFT?e->x:ROOM_W-e->x;
						CHECK(depth>=96 || fabsf((s%2?e->y:e->x)-d->pos[k])>=40);
					}
					for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) {
						const int px = x * TILE + 8, py = y * TILE + 8;
						const int depth = s == SIDE_TOP ? py : s == SIDE_BOTTOM ? ROOM_H - py :
						    s == SIDE_LEFT ? px : ROOM_W - px;
						const bool pot = g.tiles[y][x] == 5;
						const bool chest = game_chest_tile(g.tiles[y][x]) && g.tiles[y][x] != TILE_ALTAR_CHEST;
						pots += pot;
						if ((pot || chest) && depth <= 64 && abs((s % 2 ? py : px) - d->pos[k]) < TILE)
							CHECK(game_chest_floor(&g, x, y) != (d->lower[k] != 0));
					}
				}
			}
		}
	}
	CHECK(doors > 100 && pots > 100);
	roomtpl_unload();
}

static void arrival_enemy_cases(void)
{
	static Game g;
	game_init(&g); quiet(&g); g.level=2; g.p.x=100;g.p.y=100;
	g.auto_t=10;g.trans.side=SIDE_RIGHT;
	Enemy *e=put_still(&g,0,EN_OCTOROK,100,100);
	const float x=e->x,y=e->y;
	const int hp=g.p.hp;
	for(int i=0;i<10;i++) step(&g,IN_LEFT,IN_SWORD);
	CHECK(!g.auto_t && g.p.hp==hp && e->x==x && e->y==y);
}

static void mine_bridge_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	CHECK(game_start_level(&g, 10, 123));
	int htop = 0, hbottom = 0, vertical = 0, bx = -1, by = -1;
	for (int cy = 2; cy <= 3; cy++) for (int cx = 3; cx <= 4; cx++) {
		CHECK(game_restore(&g, 10, 123, cx, cy, g.seen));
		for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++) {
			int t = g.tiles[y][x];
			if (t == TILE_BRIDGE_H_TOP || t == TILE_BRIDGE_H_BOTTOM || t == TILE_BRIDGE_H_SEAM) { if (cy == 2) htop++; else hbottom++; }
			if (t == TILE_BRIDGE_V_LEFT || t == TILE_BRIDGE_V_RIGHT) { vertical++; if (cx == 3 && cy == 2 && y > 4 && y < 10) { bx = x; by = y; } }
		}
	}
	CHECK(htop > 0 && hbottom > 0 && vertical > 0 && bx >= 0);
	/* Walk the horizontal bridge through the seam between two screens. */
	CHECK(game_restore(&g, 10, 123, 3, 2, g.seen));
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = 232; g.p.y = 248; g.p.state = PS_FREE; g.p.hurt = 0;
	int bridge_hp = g.p.hp;
	for (int i = 0; i < 65; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.cx == 4 && g.cy == 2 && g.p.hp == bridge_hp && !g.fall_timer);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	for (int i = 0; i < 130 && (g.cx == 4 || g.trans.active || g.auto_t); i++) step(&g, IN_LEFT, 0);
	CHECK(g.cx == 3 && g.cy == 2 && !g.p.lower_floor && g.p.hp == bridge_hp && !g.fall_timer);
	if (bx >= 0) {
		CHECK(game_restore(&g, 10, 123, 3, 2, g.seen));
		for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
		g.p.x = 8 * TILE; g.p.y = by * TILE + 8; g.p.state = PS_FREE; g.p.hurt = 0;
		int hp = g.p.hp; CHECK(game_player_free(&g, g.p.x, g.p.y));
		CHECK(game_wall(&g, 108, g.p.y) && game_wall(&g, 149, g.p.y));
		for (int i = 0; i < 20; i++) step(&g, 0, 0);
		CHECK(g.p.hp == hp && g.fall_timer == 0);
		/* The same rails block an upper crossing but do not block the lower route. */
		g.p.x = 93; g.p.y = 174;
		for (int i = 0; i < 50; i++) step(&g, IN_RIGHT, 0);
		CHECK(g.p.x < 107 && !g.fall_timer);
		/* Enter the lower path through the mine's original stairs. */
		g.p.x = 88; g.p.y = 218;
		step(&g, IN_UP, 0);
		CHECK(g.stair_dir);
		for (int i = 0; i < 80 && g.stair_dir; i++) step(&g, 0, 0);
		CHECK(g.p.lower_floor && g.p.y < 192);
		while (g.p.y > 174) if (!game_move_link(&g, 0, fmaxf(174 - g.p.y, -1))) break;
		for (int i = 0; i < 50; i++) step(&g, IN_RIGHT, 0);
		CHECK(g.p.x >= 160 && g.p.lower_floor && !g.fall_timer);
		for (int i = 0; i < 100 && g.p.x > 90; i++) step(&g, IN_LEFT, 0);
		CHECK(g.p.x <= 90 && g.p.lower_floor && g.p.hp == hp && !g.fall_timer);
		CHECK(save_write(&g, "/tmp/doi_mine_bridge.bin")); game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_mine_bridge.bin") && h.p.lower_floor && h.tiles[by][bx] == g.tiles[by][bx]);
		for (int i = 0; i < MAX_ENEMIES; i++) h.enemies[i].alive = false;
		h.p.x = 128; h.p.y = 118; h.fall_valid = false;
		step(&h, 0, 0);
		CHECK(h.fall_timer > 0); /* the deck does not fill a hole for someone underneath */
		remove("/tmp/doi_mine_bridge.bin");
	}
	/* This mine screen has a lower basin, a bridge and an upper exit. */
	CHECK(game_restore(&g, 10, 123, 3, 2, g.seen));
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	CHECK(g.relief.split_floor && g.edges[SIDE_TOP].n == 1 && !g.edges[SIDE_TOP].lower[0]);
	bool ledge = false;
	for (int y = 24; y < ROOM_H - 24 && !ledge; y++) for (int x = 24; x < ROOM_W - 24 && !ledge; x++) {
		if (!game_player_free(&g, x, y) || game_player_free(&g, x + 1, y)) continue;
		g.relief.split_floor = false;
		const bool was_free = game_player_free(&g, x + 1, y);
		g.relief.split_floor = true;
		if (!was_free) continue;
		g.p.x = x; g.p.y = y;
		ledge = true;
		CHECK(!game_move_link(&g, 1, 0) && g.p.x == x && !g.p.lower_floor);
	}
	CHECK(ledge);
	g.p.x = g.edges[SIDE_TOP].pos[0]; g.p.y = 40; g.p.lower_floor = true; g.p.state = PS_FREE;
	for (int i = 0; i < 24; i++) step(&g, IN_UP, 0);
	CHECK(g.cx == 3 && g.cy == 2 && !g.trans.active && g.p.lower_floor);
	g.p.x = g.edges[SIDE_TOP].pos[0]; g.p.y = 40; g.p.lower_floor = false;
	for (int i = 0; i < 110 && g.cy == 2; i++) step(&g, IN_UP, 0);
	CHECK(g.cx == 3 && g.cy == 1 && !g.p.lower_floor);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	for (int i = 0; i < 160 && (g.cy == 1 || g.trans.active || g.auto_t); i++) step(&g, IN_DOWN, 0);
	CHECK(g.cx == 3 && g.cy == 2 && !g.p.lower_floor && !g.fall_timer);

	roomtpl_unload();
}

static void treasure_switch_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path));
	bool block = false, target = false;
	for (int level = 2; level <= 12 && !(block && target); level++) for (uint32_t seed = 1; seed <= 24 && !(block && target); seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int y = 0; y < DUN_GRID && !(block && target); y++) for (int x = 0; x < DUN_GRID && !(block && target); x++) {
			if (g.dun.map[y][x] < 0 || !game_restore(&g, level, seed, x, y, g.seen)) continue;
			const bool do_block = !block && g.relief.push.present;
			const bool do_target = !target && g.relief.target;
			if (!do_block && !do_target) continue;
			const int cell = y * DUN_GRID + x, cx = g.switch_chest_x, cy = g.switch_chest_y;
			CHECK(cx >= 0 && cy >= 0 && g.tiles[cy][cx] == 0);
			if (cx < 0 || cy < 0) continue;
			for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
			g.p.state = PS_FREE; g.p.hurt = 0;
			if (do_block) {
				const float bx = g.relief.push.x, by = g.relief.push.y;
				const int dx[] = {0,0,-1,1}, dy[] = {-1,1,0,0};
				const uint32_t move[] = {IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT};
				for (int d = 0; d < 4 && !block; d++) {
					g.p.x = bx + 8 - 16 * dx[d]; g.p.y = by + 10 - 16 * dy[d];
					g.p.push = 0;
					if (!game_player_free(&g, g.p.x, g.p.y)) continue;
					for (int n = 0; n < PUSH_DELAY; n++) step(&g, move[d], 0);
					if (!g.relief.push.moving) continue;
					CHECK(!(g.looted[cell] & 2));
					step(&g, 0, 0);
					CHECK(fabsf(g.relief.push.moved - 0.75f) < 0.01f);
					for (int n = 1; n < 22; n++) step(&g, 0, 0);
					CHECK(g.relief.push.done && g.relief.push.x == bx + 16 * dx[d] && g.relief.push.y == by + 16 * dy[d]);
					block = true;
				}
				if (!block) continue;
			} else {
				const float tx = g.relief.target_x + 5, ty = g.relief.target_y;
				g.p.lower_floor = g.relief.target_lower;
				g.p.x = tx; g.p.y = ty + 46;
				g.arrows[0] = (Arrow){ .x = tx, .y = ty - 6, .vy = 4, .life = 30, .alive = true, .lower = g.p.lower_floor };
				step(&g, 0, 0); CHECK(g.relief.target);
				g.arrows[0] = (Arrow){ .x = tx, .y = ty + 16, .vy = -4, .life = 30, .alive = true, .fire = true, .lower = g.p.lower_floor };
				for (int i = 0; i < 8; i++) step(&g, 0, 0);
				CHECK(g.relief.target && !(g.looted[cell] & 2));
				g.p.dir = DIR_UP; g.p.sel = USE_BOW; g.p.items |= ITEM_BOW; g.p.quiver = 1;
				step(&g, 0, IN_ITEM);
				for (int i = 0; i < 15; i++) step(&g, 0, 0);
				CHECK(!g.relief.target && g.p.quiver == 0);
				target = true;
			}
			CHECK((g.looted[cell] & 2) && g.tiles[cy][cx] == 7);
			const char *save = "/tmp/doi_treasure_mechanism.bin";
			CHECK(save_write(&g, save)); game_init(&h);
			CHECK(save_read(&h, save) && h.tiles[cy][cx] == 7 && (h.looted[cell] & 2));
			if (do_block) CHECK(h.relief.push.done && h.relief.push.x == g.relief.push.x && h.relief.push.y == g.relief.push.y);
			else CHECK(!h.relief.target);
			remove(save);
		}
	}
	CHECK(block && target);
	roomtpl_unload();
}

static void layered_wall_cases(const char *path)
{
	static Game g; game_init(&g); CHECK(roomtpl_load(path));
	bool mixed = false;
	for (uint32_t seed = 1; seed <= 24 && !mixed; seed++) {
		CHECK(game_start_level(&g, 2, seed));
		for (int y = 0; y < DUN_GRID && !mixed; y++) for (int x = 0; x < DUN_GRID && !mixed; x++) {
			if (g.dun.map[y][x] < 0 || !game_restore(&g, 2, seed, x, y, g.seen)) continue;
			if (!g.relief.exact_outline || !g.relief.exact_lower || !g.relief.nstairs) continue;
			for (int py = 4; py < WALL_ROWS - 4 && !mixed; py++) for (int px = 4; px < WALL_COLS - 4; px++) {
				if (!g.relief.outline[1][py][px] || g.relief.outline[0][py][px] || g.tiles[py / 2][px / 2]) continue;
				g.p.lower_floor = true;
				const bool low_wall = game_wall(&g, px * 8 + 4, py * 8 + 4);
				g.p.lower_floor = false;
				if (low_wall && !game_wall(&g, px * 8 + 4, py * 8 + 4)) { mixed = true; break; }
			}
		}
	}
	CHECK(mixed);
	roomtpl_unload();
}

static void source_outline_cases(const char *path)
{
	static Game g; game_init(&g); CHECK(roomtpl_load(path));
	bool found = false, found_seam = false;
	for (uint32_t seed = 1; seed <= 30 && !(found && found_seam); seed++) {
		CHECK(game_start_level(&g, 1, seed));
		for (int y = 0; y < DUN_GRID; y++) for (int x = 0; x < DUN_GRID; x++) {
			if (g.dun.map[y][x] < 0 || !game_restore(&g, 1, seed, x, y, g.seen) || !g.relief.exact_outline) continue;
			for (int py = 2; py < WALL_ROWS - 2; py++) for (int px = 2; px < WALL_COLS - 2; px++) {
				if (!g.relief.outline[0][py][px] || g.tiles[py / 2][px / 2] == 1 ||
				    game_outline_gap(&g.relief, g.edges, px * 8 + 4, py * 8 + 4, false)) continue;
				CHECK(game_wall(&g, px * 8 + 4, py * 8 + 4));
				found = true;
			}
			for (int side = 0; side < 4; side++) if (g.edges[side].kind == DUN_OPEN) found_seam = true;
		}
	}
	CHECK(found && found_seam);
	roomtpl_unload();
}

static void section_switch_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path)); bool found = false;
	int crystal_x = -1, crystal_y = -1, block_x = -1, block_y = -1;
	for (int level = 1; level <= 12 && !found; level++) for (uint32_t seed = 1; seed <= 100 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int cy = 0; cy < DUN_GRID && !found; cy++) for (int cx = 0; cx < DUN_GRID && !found; cx++) {
			int ri = g.dun.map[cy][cx]; if (ri < 0 || !g.dun.rooms[ri].section_wall) continue;
			if (!game_restore(&g, level, seed, cx, cy, g.seen)) continue;
			int blocks = 0; crystal_x = crystal_y = block_x = block_y = -1;
			for (int y = 1; y < ROWS - 1; y++) for (int x = 1; x < COLS - 1; x++) {
				int t = g.tiles[y][x];
				if (t == TILE_CRYSTAL && g.tiles[y + 1][x] == 0) { crystal_x = x; crystal_y = y; }
				if (t >= TILE_RED_UP && t <= TILE_BLUE_DOWN) { blocks++; block_x = x; block_y = y; }
			}
			/* The old compact approximation has only two blocks. */
			found = blocks > 2 && crystal_x >= 0;
		}
	}
	CHECK(found); if (!found) { roomtpl_unload(); return; }
	int initial = g.tiles[block_y][block_x], color = g.dun.rooms[g.dun.map[g.cy][g.cx]].section_color;
	CHECK(color <= 1 && ((color == 0 && initial == TILE_RED_DOWN) || (color == 1 && initial == TILE_BLUE_UP)));
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = crystal_x * TILE + 8; g.p.y = crystal_y * TILE + 22; g.p.dir = DIR_UP; g.p.state = PS_FREE; g.p.hurt = 0;
	step(&g, 0, IN_SWORD);
	CHECK(g.crystal_blue && g.tiles[block_y][block_x] == (initial == TILE_RED_DOWN ? TILE_RED_UP : TILE_BLUE_DOWN));
	CHECK(save_write(&g, "/tmp/doi_section_switch.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_section_switch.bin") && h.crystal_blue && h.tiles[block_y][block_x] == g.tiles[block_y][block_x]);
	remove("/tmp/doi_section_switch.bin"); roomtpl_unload();
}

static void crystal_cases(const char *path)
{
	static Game g, h; game_init(&g); CHECK(roomtpl_load(path)); bool found = false;
	int tx = -1, ty = -1;
	for (int level = 3; level <= 12 && !found; level++) for (uint32_t seed = 1; seed <= 40 && !found; seed++) {
		if (!game_start_level(&g, level, seed)) continue;
		for (int ri = 0; ri < g.dun.nrooms && !found; ri++) {
			const DunRoom *r = &g.dun.rooms[ri];
			if (r->special != 2 || !game_restore(&g, level, seed, r->gx, r->gy, g.seen)) continue;
			for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++)
				if (g.tiles[y][x] == TILE_CRYSTAL) { tx = x; ty = y; found = true; }
		}
	}
	CHECK(found); if (!found) { roomtpl_unload(); return; }
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = tx * TILE + 8; g.p.y = ty * TILE + 22; g.p.dir = DIR_UP;
	step(&g, 0, IN_SWORD); CHECK(g.crystal_blue);
	CHECK(save_write(&g, "/tmp/doi_crystal.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_crystal.bin") && h.crystal_blue && h.tiles[ty][tx] == TILE_CRYSTAL);
	remove("/tmp/doi_crystal.bin"); roomtpl_unload();
}

/* Can Link walk from the cell centre to an interaction area?
   This uses the actual wall mask rather than placing Link at the door. */
static bool village_target_reachable(const Game *g, float target_x, float target_y, float rx, float ry)
{
	static unsigned char seen[ROOM_H][ROOM_W];
	static int queue[ROOM_W * ROOM_H];
	memset(seen, 0, sizeof seen);
	int sx = (int)g->p.x, sy = (int)g->p.y;
	if (sx < 0 || sx >= ROOM_W || sy < 0 || sy >= ROOM_H || !game_player_free(g, sx, sy)) return false;
	int head = 0, tail = 0; queue[tail++] = sy * ROOM_W + sx; seen[sy][sx] = 1;
	while (head < tail) {
		int pos = queue[head++], x = pos % ROOM_W, y = pos / ROOM_W;
		if (fabsf(x - target_x) <= rx && fabsf(y - target_y) <= ry) return true;
		static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
		for (int i = 0; i < 4; i++) {
			int nx = x + dx[i], ny = y + dy[i];
			if (nx < 4 || nx >= ROOM_W - 4 || ny < 4 || ny >= ROOM_H - 4 || seen[ny][nx] || !game_player_free(g, nx, ny)) continue;
			seen[ny][nx] = 1; queue[tail++] = ny * ROOM_W + nx;
		}
	}
	return false;
}

static void village_door_cases(const char *dungeon_path, const char *path)
{
	static Game g, h; game_init(&g); CHECK(VILLAGE_NPC_COUNT == 31); CHECK(VILLAGE_NPCS[20].count == 1 && strchr(VILLAGE_DIALOGUE[VILLAGE_NPCS[20].first], '\\') != NULL); CHECK(dungeon_load(dungeon_path)); CHECK(roomtpl_load(path));
	CHECK(game_start_level(&g, 6, 5));
	step(&g, 0, 0);
	for (int j = 0; j < 4; j++) CHECK(g.village_walkers[j].wait >= 45 && g.village_walkers[j].wait <= 75);
	const int moving_indices[4] = { 3, 4, 7, 8 };
	for (int j = 0; j < 4; j++) {
		int i = moving_indices[j], dir; float x, y; bool moving;
		for (int t = 0; t < 1200; t++) {
			CHECK(game_village_npc_pose(&g, i, &x, &y, &dir, &moving) == j);
			if (x != VILLAGE_NPCS[i].x || y != VILLAGE_NPCS[i].y) break;
			step(&g, 0, 0);
		}
		CHECK(fabsf(x - VILLAGE_NPCS[i].x) + fabsf(y - VILLAGE_NPCS[i].y) > 0);
	}
	float frozen_x, frozen_y, after_x, after_y; int frozen_dir; bool frozen_walking;
	game_village_npc_pose(&g, 3, &frozen_x, &frozen_y, &frozen_dir, &frozen_walking);
	dialogue_open(&g.dlg, "Test"); for (int j = 0; j < 10; j++) step(&g, 0, 0);
	game_village_npc_pose(&g, 3, &after_x, &after_y, &frozen_dir, &frozen_walking);
	CHECK(frozen_x == after_x && frozen_y == after_y); g.dlg.active = false;
	CHECK(game_restore(&g, 6, 5, 6, 5, g.seen));
	game_village_npc_pose(&g, 3, &after_x, &after_y, &frozen_dir, &frozen_walking);
	g.p.x = after_x - 256 + 8; g.p.y = after_y - 256; g.p.dir = DIR_UP;
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active); g.dlg.active = false;
	CHECK(game_restore(&g, 6, 5, 4, 2, g.seen));
	g.p.x = 136; g.p.y = 153; g.p.dir = DIR_UP; step(&g, 0, IN_ACTION);
	CHECK(g.cx == 1 && g.cy == 6 && g.level == 6);
	g.p.x = 48; g.p.y = 168; g.p.dir = DIR_UP; step(&g, 0, IN_ACTION);
	CHECK(g.dlg.active && strncmp(g.dlg.lines[0], "No Loitering!", 13) == 0); g.dlg.active = false;
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active && strncmp(g.dlg.lines[0], "Hyrule Arcade", 13) == 0); g.dlg.active = false;
	for (int j = 0; j < 4; j++) { step(&g, 0, IN_ACTION); CHECK(g.dlg.active); g.dlg.active = false; }
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active && strncmp(g.dlg.lines[0], "No Loitering!", 13) == 0); g.dlg.active = false;
	CHECK(g.village_dialogue[9] == 1 && g.village_dialogue[10] == 0);
	CHECK(save_write(&g, "/tmp/doi_village_door.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_village_door.bin") && h.cx == 1 && h.cy == 6);
	h.p.x = 128; h.p.y = 175; h.p.dir = DIR_DOWN; step(&h, 0, IN_ACTION);
	CHECK(h.cx == 4 && h.cy == 2 && h.level == 6);
	for (unsigned i = 0; i < VILLAGE_DOOR_COUNT; i++) {
		const VillageDoor *door = &VILLAGE_DOORS[i]; const DunRoom *outer = &g.dun.rooms[door->area];
		int cx = outer->gx + door->x / 256, cy = outer->gy + door->y / 256;
		float x = fmaxf(24, fminf(232, door->x % 256)), y = fmaxf(24, fminf(175, door->y % 256 - 8));
		g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
		CHECK(game_restore(&g, 6, 5, cx, cy, g.seen));
		if (!village_target_reachable(&g, x, y, 20, 38)) printf("unreachable village door %u at cell %d,%d\n", i, cx, cy);
		CHECK(village_target_reachable(&g, x, y, 20, 38));
		g.p.x = x; g.p.y = y + 25; g.p.dir = DIR_UP; step(&g, 0, IN_ACTION);
		int ri = g.dun.map[door->dest_y][door->dest_x];
		int inside_y = door->dest_y + g.dun.rooms[ri].gh - 1;
		CHECK(g.cx == door->dest_x && g.cy == inside_y && game_player_free(&g, g.p.x, g.p.y));
		g.p.x = 128; g.p.y = 183; g.p.dir = DIR_DOWN; step(&g, 0, IN_ACTION);
		CHECK(g.cx == cx && g.cy == cy && game_player_free(&g, g.p.x, g.p.y));
		g.p.dir = DIR_UP; step(&g, 0, IN_ACTION);
		CHECK(g.cx == door->dest_x && g.cy == inside_y);
	}
	/* The Arcade vending machine confirms the purchase before charging. */
	CHECK(game_restore(&g, 6, 5, 1, 6, g.seen));
	g.p.x = 127; g.p.y = 63; g.p.dir = DIR_UP; g.p.rupees = 30;
	step(&g, 0, IN_ACTION); CHECK(g.soda_offer);
	game_soda_answer(&g, false); CHECK(g.p.rupees == 30);
	step(&g, 0, IN_ACTION); CHECK(g.soda_offer);
	game_soda_answer(&g, true); CHECK(g.p.rupees == 15 && g.got == GOT_SODA);
	int soda = -1;
	for (int i = 0; i < INVENTORY_SLOT_COUNT; i++) if (g.p.inventory[i].item_class == 35) soda = i;
	CHECK(soda >= 0);
	if (soda >= 0) {
		const int flavor = g.p.inventory[soda].item_index;
		CHECK(game_inventory_drop(&g, soda));
		for (int i = 0; i < MAX_PICKUPS; i++) if (g.pickups[i].alive && g.pickups[i].kind == PICK_INVENTORY) {
			g.p.x = g.pickups[i].x; g.p.y = g.pickups[i].y;
			for (int j = 0; j < 16; j++) step(&g, 0, 0);
			break;
		}
		CHECK(g.p.inventory[soda].item_class == 35 && g.p.inventory[soda].item_index == flavor && g.p.inventory[soda].amount == 1);
	}
	/* A full bag never charges the player for a soda it cannot hold. */
	const int cols = inventory_columns(g.p.bag, g.p.extra_start_slots);
	const int capacity = inventory_capacity(g.p.bag, g.p.extra_start_slots);
	for (int i = cols; i < capacity; i++) g.p.inventory[i] = (InventorySlot){ 35, i - cols, 99, 1 };
	g.soda_offer = true;
	game_soda_answer(&g, true);
	CHECK(g.p.rupees == 15 && g.got == GOT_FULL);
	/* Original video poker ranks, including ace-low and a royal flush. */
	const int poker_hands[][5] = {
		{9,22,1,5,8}, {0,13,1,14,8}, {0,13,26,2,4},
		{12,13,1,15,3}, {0,2,4,6,8}, {0,13,26,1,14},
		{0,13,26,39,1}, {1,2,3,4,5}, {8,9,10,11,12}
	};
	for (int rank = 1; rank <= 9; rank++) CHECK(poker_hand_value(poker_hands[rank - 1]) == rank);
	CHECK(poker_multiplier(9) == 500 && poker_multiplier(0) == 0);
	Arcade poker_test; Player poker_player = { 0 }; arcade_init(&poker_test, 5);
	poker_step(&poker_test, &poker_player, 9999, UI_OK);
	CHECK(poker_test.poker.poor && !poker_test.poker.paid && poker_player.rupees == 0);
	poker_player.rupees = 100; poker_step(&poker_test, &poker_player, 9999, UI_OK);
	CHECK(poker_test.poker.paid && poker_player.rupees == 99);
	for (int i = 0; i < 5; i++) for (int j = i + 1; j < 5; j++) CHECK(poker_test.poker.hand[i] != poker_test.poker.hand[j]);
	const int winning[] = {0, 13, 26, 39, 1};
	for (int i = 0; i < 5; i++) { poker_test.poker.hand[i] = winning[i]; poker_test.poker.held[i] = true; }
	poker_step(&poker_test, &poker_player, 9999, UI_X);
	CHECK(!poker_test.poker.paid && poker_test.poker.finished && poker_test.poker.result == 7 && poker_player.rupees == 129);
	/* The cabinets are used from the village, and B returns to the same room. */
	static Ui machine_ui; ui_init(&machine_ui, 0); machine_ui.screen = SCR_PLAY;
	for (unsigned i = 0; i < VILLAGE_MACHINE_COUNT; i++) {
		const VillageMachine *m = &VILLAGE_MACHINES[i];
		int cx = m->template_index == 6 ? 1 : 0;
		/* The pub's upper arcade has a wall across y=152..200. Start
		   within this section rather than inside that source wall. */
		g.p.x = 48; g.p.y = 136;
		CHECK(game_restore(&g, 6, 5, cx, 6, g.seen));
		CHECK(game_wall(&g, m->x, m->y - 16));
		CHECK(!game_wall(&g, m->x, m->y + 1));
		CHECK(village_target_reachable(&g, m->x, m->y + 8, 6, 6));
		g.p.x = m->x; g.p.y = m->y + 8; g.p.dir = DIR_DOWN; CHECK(game_player_free(&g, g.p.x, g.p.y));
		step(&g, 0, IN_ACTION); CHECK(g.village_machine == 0);
		/* Facing away may legitimately address the nearby pub NPC. */
		g.dlg.active=false;g.quest_phase=0;g.quest_offer=false;
		g.p.dir = DIR_UP; step(&g, 0, IN_ACTION); CHECK(g.village_machine == m->kind);
		ui_step(&machine_ui, &g, 0);
		CHECK(machine_ui.screen == (m->kind == VAM_CLAW ? SCR_CLAW : m->kind == VAM_POKER ? SCR_POKER : SCR_SLOT));
		CHECK(!g.village_machine && machine_ui.arcade_from_village);
		for (int tick = 0; tick < 10; tick++) ui_step(&machine_ui, &g, 0);
		g.p.rupees = 50; ui_step(&machine_ui, &g, UI_OK);
		CHECK(g.p.rupees == (m->kind == VAM_CLAW ? 40 : 49));
		int before = g.p.rupees; ui_step(&machine_ui, &g, UI_BACK);
		CHECK(machine_ui.screen == SCR_PLAY && g.cx == cx && g.cy == 6 && g.p.rupees >= before);
	}
	CHECK(game_restore(&g, 6, 5, 7, 7, g.seen));
	g.p.x = 56; g.p.y = 48; g.p.dir = DIR_UP; step(&g, 0, IN_ACTION); CHECK(g.dlg.active);
	CHECK(VILLAGE_NPCS[20].response_count == 1 && VILLAGE_NPCS[27].response_count == 2);
	/* A full inventory must not consume the one-time reward. */
	g.dlg.active = false; CHECK(game_restore(&g, 6, 5, 6, 7, g.seen));
	g.p.loot[LOOT_WISH] = MAX_LOOT; g.p.x = 128; g.p.y = 104; g.p.dir = DIR_UP;
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active); g.dlg.status = DLG_CLOSING; step(&g, 0, 0);
	CHECK(g.p.loot[LOOT_WISH] == MAX_LOOT && !(g.sold[7 * DUN_GRID + 6] & VILLAGE_ELDER_GIFT) && g.dlg.active);
	/* Elder's reward is granted once and remains claimed across a save. */
	g.dlg.active = false; CHECK(game_restore(&g, 6, 5, 6, 7, g.seen));
	g.p.loot[LOOT_WISH] = 0; g.p.x = 128; g.p.y = 104; g.p.dir = DIR_UP; step(&g, 0, IN_ACTION);
	CHECK(g.dlg.active && g.p.loot[LOOT_WISH] == 0); g.dlg.status = DLG_CLOSING; step(&g, 0, 0);
	CHECK(g.p.loot[LOOT_WISH] == 1 && (g.sold[7 * DUN_GRID + 6] & VILLAGE_ELDER_GIFT));
	CHECK(save_write(&g, "/tmp/doi_village_door.bin")); game_init(&h); CHECK(save_read(&h, "/tmp/doi_village_door.bin"));
	CHECK(h.p.loot[LOOT_WISH] == 1 && (h.sold[7 * DUN_GRID + 6] & VILLAGE_ELDER_GIFT));
	h.p.x = 128; h.p.y = 104; h.p.dir = DIR_UP; step(&h, 0, IN_ACTION);
	CHECK(h.dlg.active && strncmp(h.dlg.lines[0], "Find a wishing pond", 19) == 0); h.dlg.status = DLG_CLOSING; step(&h, 0, 0);
	CHECK(h.p.loot[LOOT_WISH] == 1);
	/* Zelda changes response once the first conversation closes. */
	CHECK(game_restore(&g, 6, 5, 0, 7, g.seen)); g.p.x = 108; g.p.y = 32; g.p.dir = DIR_UP;
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active); g.dlg.status = DLG_CLOSING; step(&g, 0, 0);
	step(&g, 0, IN_ACTION); CHECK(g.dlg.active && strncmp(g.dlg.lines[0], "I told you Link", 15) == 0);
	remove("/tmp/doi_village_door.bin"); roomtpl_unload(); dungeon_unload();
}

static void quest_talk(Game *g, int cx, int cy, float x, float y)
{
	CHECK(game_restore(g, 6, 5, cx, cy, g->seen));
	g->dlg.active = false; g->p.swing = 0; g->p.state = PS_FREE; g->p.x = x; g->p.y = y; g->p.dir = DIR_UP;
	step(g, 0, IN_ACTION); CHECK(g->dlg.active);
}
static void quest_close(Game *g) { g->dlg.status = DLG_CLOSING; step(g, 0, 0); }

static void pezo_letter_cases(const char *dungeon_path, const char *room_path)
{
	static Game g, h; game_init(&g); CHECK(dungeon_load(dungeon_path) && roomtpl_load(room_path));
	int playable = 0;
	for (uint32_t seed = 1; seed <= 40; seed++) {
		CHECK(game_start_level(&g, 3, seed));
		if (!g.pezo_cell) continue;
		const int cell = g.pezo_cell - 1;
		CHECK(game_restore(&g, 3, seed, cell % DUN_GRID, cell / DUN_GRID, g.seen));
		const RtRect jail = g.pezo_jail;
		g.p.lower_floor = g.pezo_lower;
		for(int n=0;n<g.njails;n++)if(!g.jails[n].type && g.jails[n].id==0){face_prisoner(&g,n);break;}
		if (!game_player_free(&g, g.p.x, g.p.y)) {
			bool found=false;
			for(int dx=-12;dx<=12 && !found;dx++)if(game_player_free(&g,g.p.x+dx,g.p.y)){g.p.x+=dx;found=true;}
			if(!found)continue;
		}
		playable++;
		if (playable > 1) continue;
		CHECK(game_wall_floor(&g, g.p.x, jail.y + 28, g.pezo_lower));
		step(&g, 0, IN_ACTION); CHECK(g.dlg.active); quest_close(&g); CHECK(g.quest_offer);
		game_quest_answer(&g, false); CHECK(!(g.p.quest.items & VQ_LETTER)); quest_close(&g);
		step(&g, 0, IN_ACTION); quest_close(&g); CHECK(g.quest_offer);
		game_quest_answer(&g, true); quest_close(&g); CHECK(g.quest_offer && !(g.p.quest.items & VQ_LETTER));
		game_quest_answer(&g, true); quest_close(&g); CHECK(g.p.quest.items & VQ_LETTER);
		CHECK(save_write(&g, "/tmp/doi_pezo_letter.bin")); game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_pezo_letter.bin") && (h.p.quest.items & VQ_LETTER) && h.pezo_cell == g.pezo_cell);
	}
	CHECK(playable >= 20);
	if (playable) {
		CHECK(game_start_level(&h, 6, 5));
		quest_talk(&h, 0, 7, 200, 82); quest_close(&h);
		CHECK(h.dlg.active && h.dlg.count > 24 && !(h.p.quest.items & VQ_LETTER) && (h.p.quest.completed & VQ_LETTER_DELIVERED));
		int rupees = h.p.rupees; CHECK(rupees >= 125 && rupees <= 250);
		quest_close(&h); CHECK(h.dlg.active); quest_close(&h);
		quest_talk(&h, 0, 7, 200, 82); quest_close(&h);
		CHECK(h.p.rupees == rupees && save_write(&h, "/tmp/doi_pezo_letter.bin"));
		game_init(&g);
		CHECK(save_read(&g, "/tmp/doi_pezo_letter.bin") && g.p.rupees == rupees &&
		    (g.p.quest.completed & VQ_LETTER_DELIVERED) && !(g.p.quest.items & VQ_LETTER));
	}
	remove("/tmp/doi_pezo_letter.bin");
	roomtpl_unload();
	dungeon_unload();
}

static void village_chicken_cases(const char *dungeon_path, const char *room_path)
{
	static Game g, h; game_init(&g);
	CHECK(dungeon_load(dungeon_path) && roomtpl_load(room_path));
	Enemy *bird = NULL;
	int slot = -1, cx = -1, cy = -1;
	uint32_t seed;
	for (seed = 1; seed <= 256 && !bird; seed++) {
		CHECK(game_start_level(&g, 6, seed));
		for (int y = 0; y < DUN_GRID && !bird; y++) for (int x = 0; x < DUN_GRID && !bird; x++) {
			const int room = g.dun.map[y][x];
			if (room < 0 || !roomtpl_has_kind(g.room_models[room], RT_CHICKEN)) continue;
			g.cx = x; g.cy = y; game_rebuild(&g);
			for (int i = 0; i < MAX_ENEMIES; i++) {
				Enemy *e = &g.enemies[i];
				if (!e->alive || e->type != EN_CHICKEN || e->held != 2) continue;
				const float px = e->x - 14, py = e->y - LINK_ORIGIN_Y - 6;
				if (!game_player_free(&g, px, py)) continue;
				bird = e; slot = i; cx = x; cy = y; g.p.x = px; g.p.y = py; break;
			}
		}
	}
	CHECK(bird);
	if (bird) {
		const unsigned bit = 1u << bird->head;
		bird->state = ES_STOP; bird->alarm[0] = 60; bird->z = 0;
		g.p.lower_floor = bird->lower; g.p.swing = 0; g.p.state = PS_FREE;
		g.p.dir = DIR_RIGHT; step(&g, 0, IN_ACTION);
		if (g.carry_chicken != slot + 1)
			printf("village egg fixture: seed %u cell %d,%d Link %.1f,%.1f chicken %.1f,%.1f expected %d held %d state %d dialogue %d\n",
			    seed - 1, cx, cy, g.p.x, g.p.y, bird->x, bird->y, slot + 1, g.carry_chicken, g.p.state, g.dlg.active);
		CHECK(g.carry_chicken == slot + 1 && g.p.state == PS_LIFT &&
		    (g.p.food[FOOD_GOLDEN_EGG] == 1 || g.pickups[0].amount == FOOD_GOLDEN_EGG));
		for (int i = 0; i <= LIFT_TICKS; i++) step(&g, 0, 0);
		CHECK(g.p.carry && g.p.food[FOOD_GOLDEN_EGG] == 1 && (g.chicken_eggs[cy * DUN_GRID + cx] & bit));
		step(&g, 0, IN_ACTION);
		CHECK(!g.carry_chicken && !g.p.carry && bird->alive && bird->state == ES_CHICKEN_THROW);
		CHECK(save_write(&g, "/tmp/doi_chicken.bin")); game_init(&h);
		CHECK(save_read(&h, "/tmp/doi_chicken.bin") && h.p.food[FOOD_GOLDEN_EGG] == 1 &&
		    (h.chicken_eggs[cy * DUN_GRID + cx] & bit));
		for (int i = 0; i < MAX_ENEMIES; i++) {
			const Enemy *e = &h.enemies[i];
			if (e->alive && e->type == EN_CHICKEN && (1u << e->head) == bit) CHECK(e->held == 0);
		}
	}
	remove("/tmp/doi_chicken.bin");
	roomtpl_unload(); dungeon_unload();
}
static void quest_locations_cases(const char *dungeon_path, const char *room_path)
{
	static Game g, h; static Ui ui; game_init(&g); CHECK(dungeon_load(dungeon_path) && roomtpl_load(room_path));
	CHECK(game_start_level(&g, 6, 5));
	/* Every fixed quest target can be approached from the centre of its cell. */
	static const struct { int cx, cy; float x, y, rx, ry; } targets[] = {
		{3, 5, 232, 188, 4, 2}, /* book bush: sword position */
		{5, 7, 56, 56, 22, 22}, {5, 6, 136, 80, 22, 22},
		{3, 7, 184, 160, 22, 22}, {2, 4, 176, 40, 22, 22},
		{3, 5, 120, 72, 22, 22}
	};
	for (unsigned i = 0; i < sizeof targets / sizeof targets[0]; i++) {
		g.p.x = ROOM_W / 2; g.p.y = ROOM_H / 2;
		CHECK(game_restore(&g, 6, 5, targets[i].cx, targets[i].cy, g.seen));
		if (!village_target_reachable(&g, targets[i].x, targets[i].y, targets[i].rx, targets[i].ry)) printf("unreachable quest target %u\n", i);
		CHECK(village_target_reachable(&g, targets[i].x, targets[i].y, targets[i].rx, targets[i].ry));
	}
	CHECK(game_restore(&g, 6, 5, 3, 5, g.seen));
	CHECK(g.tiles[10][14] == TILE_QUEST_BUSH); g.p.x = 232; g.p.y = 188; g.p.dir = DIR_UP; CHECK(game_player_free(&g, g.p.x, g.p.y));
	step(&g, 0, IN_SWORD); CHECK((g.p.quest.items & VQ_BOOK) && g.dlg.active); quest_close(&g);
	quest_talk(&g, 5, 7, 56, 56); quest_close(&g);
	CHECK(g.p.quest.items == VQ_MIRROR && (g.p.quest.completed & (1u << VQ_LIBRARIAN)));
	quest_talk(&g, 5, 6, 136, 80); quest_close(&g); CHECK(g.quest_offer);
	ui_init(&ui, 0); ui.screen = SCR_PLAY; ui_step(&ui, &g, 0); CHECK(ui.screen == SCR_QUEST_CONFIRM && ui.cursor == 0);
	ui_step(&ui, &g, UI_BACK); CHECK(g.p.quest.items == VQ_MIRROR && g.dlg.active); quest_close(&g);
	quest_talk(&g, 5, 6, 136, 80); quest_close(&g); ui_step(&ui, &g, 0); ui_step(&ui, &g, UI_RIGHT); ui_step(&ui, &g, UI_OK);
	CHECK(g.p.quest.items == VQ_MUSHROOM && g.dlg.active); quest_close(&g);
	quest_talk(&g, 3, 7, 184, 160); quest_close(&g); ui_step(&ui, &g, 0); ui_step(&ui, &g, UI_RIGHT); ui_step(&ui, &g, UI_OK);
	CHECK(g.p.quest.items == VQ_POWDER && g.dlg.active); quest_close(&g);
	CHECK(save_write(&g, "/tmp/doi_quest_locations.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_quest_locations.bin") && (h.p.quest.items & VQ_POWDER));
	CHECK(game_restore(&g, 6, 5, 2, 4, g.seen)); g.p.x = 176; g.p.y = 62; g.p.dir = DIR_UP;
	g.p.magic = 2;
	CHECK(game_quest_use_powder(&g) && g.p.magic == 2 && !g.p.quest.treeman_transformed); quest_close(&g);
	g.p.magic = 3;
	ui.screen = SCR_QUEST; ui.cursor = 3; ui_step(&ui, &g, UI_OK);
	CHECK(ui.screen == SCR_PLAY && g.powder_tick && g.p.magic == 0 && (g.p.quest.items & VQ_POWDER));
	for (int i = 0; i < 48; i++) step(&g, 0, 0);
	CHECK(g.p.quest.treeman_transformed && !g.powder_tick);
	quest_talk(&g, 2, 4, 176, 40); quest_close(&g); CHECK(g.dlg.active); quest_close(&g);
	ui_step(&ui, &g, 0); ui_step(&ui, &g, UI_RIGHT); ui_step(&ui, &g, UI_OK);
	CHECK(g.p.quest.items == VQ_MEDALLION); quest_close(&g);
	quest_talk(&g, 3, 5, 120, 72); quest_close(&g); ui_step(&ui, &g, 0); ui_step(&ui, &g, UI_RIGHT); ui_step(&ui, &g, UI_OK);
	CHECK(g.p.quest.items == VQ_TREASURE_KEY && g.dlg.active); quest_close(&g);
	CHECK(game_restore(&g, 6, 5, 3, 2, g.seen));
	g.p.keys = 3; g.p.y = 24; g.p.dir = DIR_UP; g.p.state = PS_FREE;
	for (int k = 0; k < g.edges[SIDE_TOP].n; k++) if (g.edges[SIDE_TOP].status[k] == DOOR_LOCKED) {
		g.p.x = g.edges[SIDE_TOP].pos[k];
		g.p.lower_floor = !g.edges[SIDE_TOP].lower[k];
		break;
	}
	step(&g, IN_UP, 0);
	CHECK((g.p.quest.items & VQ_TREASURE_KEY) && g.p.keys == 3 && !(g.opened[2 * DUN_GRID + 3] & (1u << SIDE_TOP)));
	g.p.lower_floor = !g.p.lower_floor;
	step(&g, IN_UP, 0);
	CHECK(!(g.p.quest.items & VQ_TREASURE_KEY) && g.p.keys == 3 && (g.opened[2 * DUN_GRID + 3] & (1u << SIDE_TOP)));
	CHECK(save_write(&g, "/tmp/doi_quest_locations.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_quest_locations.bin") && h.p.quest.completed == VQ_COMPLETED_MASK && h.p.quest.treeman_transformed && (h.opened[2 * DUN_GRID + 3] & (1u << SIDE_TOP)));
	/* A jackpot must respect a challenge wallet cap and remain loadable, even
	   while a Pikit holds money that save_write restores into the balance. */
	game_init(&g); g.opt[GO_MAX_RUPEES] = 3; CHECK(game_start_level(&g, 2, 5));
	quiet(&g); g.p.rupees = 175; Enemy *thief = put(&g, 0, EN_PIKIT, 40, 40); thief->stolen = 20;
	ui_init(&ui, 0); ui.screen = SCR_SLOT; ui.arc.slot.paid = true; ui.arc.slot.result = 6; ui.arc.slot.bet = 4;
	ui_step(&ui, &g, UI_BACK); CHECK(g.p.rupees == 180);
	CHECK(save_write(&g, "/tmp/doi_quest_locations.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_quest_locations.bin") && h.p.rupees == 200);
	/* Previously written over-cap saves remain readable and their balance is
	   retained when another rupee is collected, until the player spends it. */
	quiet(&g); thief->stolen = 0; g.p.rupees = 275; CHECK(save_write(&g, "/tmp/doi_quest_locations.bin")); game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_quest_locations.bin") && h.p.rupees == 275);
	quiet(&h); game_spawn_pickup(&h, h.p.x, h.p.y, PICK_RUPEE, 5); step(&h, 0, 0); CHECK(h.p.rupees == 275);
	remove("/tmp/doi_quest_locations.bin"); roomtpl_unload(); dungeon_unload();
}

static void quest_inventory_cases(void)
{
	static Game g, h; game_init(&g);
	CHECK(game_quest_receive(&g, VQ_BOOK) && !game_quest_receive(&g, VQ_BOOK));
	CHECK(!game_quest_receive(&g, VQ_MIRROR | VQ_MUSHROOM));
	CHECK(game_quest_exchange(&g, VQ_LIBRARIAN, true) == VQ_EXCHANGED && g.p.quest.items == VQ_MIRROR);
	CHECK(game_quest_exchange(&g, VQ_MIRROR_LADY, false) == VQ_DECLINED && g.p.quest.items == VQ_MIRROR);
	CHECK(game_quest_exchange(&g, VQ_MIRROR_LADY, true) == VQ_EXCHANGED && g.p.quest.items == VQ_MUSHROOM);
	g.p.items = ITEM_BOOMERANG | ITEM_BOW | ITEM_HOOKSHOT | ITEM_ROD | ITEM_CAPE;
	g.opt[GO_START_SLOTS] = 2;
	CHECK(game_slots_used(&g.p) >= game_slot_cap(&g));
	CHECK(game_quest_exchange(&g, VQ_POTION_KEEPER, true) == VQ_NO_CAPACITY && g.p.quest.items == VQ_MUSHROOM);
	g.p.items = 0;
	CHECK(game_quest_exchange(&g, VQ_POTION_KEEPER, true) == VQ_EXCHANGED && g.p.quest.items == VQ_POWDER && game_slots_used(&g.p) == 1);
	CHECK(game_quest_exchange(&g, VQ_TREEMAN, true) == VQ_UNAVAILABLE);
	g.p.quest.treeman_transformed = true;
	CHECK(game_quest_exchange(&g, VQ_TREEMAN, true) == VQ_EXCHANGED && g.p.quest.items == VQ_MEDALLION);
	const char *path = "/tmp/doi_quest_inventory.bin"; remove(path); remove("/tmp/doi_quest_inventory.bin.pre-v15.bak");
	CHECK(save_write(&g, path)); game_init(&h);
	CHECK(save_read(&h, path) && h.p.quest.items == VQ_MEDALLION && h.p.quest.treeman_transformed && h.p.quest.completed == g.p.quest.completed);
	CHECK(game_quest_exchange(&h, VQ_KING, true) == VQ_EXCHANGED && h.p.quest.items == VQ_TREASURE_KEY);
	/* A v15 record is refused; existing files are left untouched. */
	FILE *f = fopen(path, "r+b"); CHECK(f != NULL);
	if (f) { fseek(f, 4, SEEK_SET); fputc(15, f); fclose(f); }
	game_init(&h); CHECK(!save_read(&h, path)); remove(path);
}

/* Cape reactions from Enemy_LinkInSight and individual enemy scripts. */
static void enemy_water_cases(void)
{
	static Game g; game_init(&g); quiet(&g); g.outside = false;
	g.tiles[5][5] = TILE_WATER;
	Enemy *e = put(&g, 0, EN_ARMOS, 88, 88);
	CHECK(game_enemy_in_water(&g, e));
	e->z = 4; CHECK(!game_enemy_in_water(&g, e)); e->z = 3; CHECK(game_enemy_in_water(&g, e));
	e->x = 120; CHECK(!game_enemy_in_water(&g, e)); e->x = 88;
	e->type = EN_OCTOROK; CHECK(!game_enemy_in_water(&g, e));
	e->type = EN_PIKIT; CHECK(game_enemy_in_water(&g, e));
	g.outside = true; CHECK(!game_enemy_in_water(&g, e));
}

static void cape_enemy_cases(void)
{
	static Game g; game_init(&g); quiet(&g); g.p.x = 100; g.p.y = 100; g.p.cape_on = true;
	static const int asleep[] = { EN_ZOL, EN_ARMOS, EN_EYEGORE, EN_GELDMAN, EN_KEESE, EN_PIKIT };
	for (unsigned i = 0; i < sizeof asleep / sizeof asleep[0]; i++) {
		quiet(&g); Enemy *e = put(&g, 0, asleep[i], 108, 100);
		e->state = asleep[i] == EN_KEESE || asleep[i] == EN_PIKIT ? ES_STOP : ES_SLEEP;
		e->can_fly = true; for (int j = 0; j < 5; j++) e->alarm[j] = 0;
		int state = e->state; enemy_update(&g, e); CHECK(e->state == state);
		g.p.cape_on = false; enemy_update(&g, e); CHECK(e->state != state); g.p.cape_on = true;
	}
	static const int pursuers[] = { EN_ARMOS, EN_HARDHAT, EN_HELMASAUR };
	for (unsigned i = 0; i < sizeof pursuers / sizeof pursuers[0]; i++) {
		quiet(&g); Enemy *e = put(&g, 0, pursuers[i], 140, 100); e->state = ES_WALK;
		for (int j = 0; j < 5; j++) e->alarm[j] = 0;
		e->vx = 1; e->vy = 1; enemy_update(&g, e); CHECK(e->vx == 0 && e->vy == 0);
		g.p.cape_on = false; enemy_update(&g, e); CHECK(e->vx != 0 || e->vy != 0); g.p.cape_on = true;
	}
	quiet(&g); Enemy *m = put(&g, 0, EN_MEDUSA, 160, 100); m->alarm[0] = 1;
	enemy_update(&g, m); int shots = 0;
	for (int i = 0; i < MAX_SHOTS; i++) { shots += g.shots[i].alive; }
	CHECK(shots == 0);
	g.p.cape_on = false; m->alarm[0] = 1; enemy_update(&g, m);
	for (int i = 0; i < MAX_SHOTS; i++) { shots += g.shots[i].alive; }
	CHECK(shots == 1);
	quiet(&g); g.p.cape_on = true; Enemy *w = put(&g, 0, EN_WIZZROBE, 140, 100); w->state = ES_SLEEP; w->alarm[0] = 1;
	enemy_update(&g, w); CHECK(w->state == ES_SLEEP && w->alarm[0] > 0);
	g.p.cape_on = false; w->alarm[0] = 1; enemy_update(&g, w); CHECK(w->state == ES_WAKE);
	quiet(&g); g.p.x = 124; g.p.y = 95; g.p.cape_on = true; g.p.rupees = 20; g.p.bombs = g.p.quiver = 0;
	Enemy *pikit = put(&g, 0, EN_PIKIT, 100, 100); pikit->state = ES_SHOOT; pikit->angle = 0; pikit->reach = 24; pikit->alarm[0] = 2;
	enemy_update(&g, pikit); CHECK(g.p.rupees == 20 && pikit->stolen == 0);
	g.p.cape_on = false; pikit->reach = 24; pikit->alarm[0] = 2; enemy_update(&g, pikit);
	CHECK(pikit->stolen > 0 && g.p.rupees + pikit->stolen == 20);
}

static void hover_cases(void)
{
	static Game g; game_init(&g); quiet(&g);
	for (int y = 2; y < ROWS - 2; y++) for (int x = 2; x < COLS - 2; x++) g.tiles[y][x] = TILE_WATER;
	g.p.x = 190; g.p.y = 100; Enemy *e = put(&g, 0, EN_HOVER, 80, 100);
	CHECK(game_enemy_weight(5, EN_HOVER) == 2 && game_enemy_weight(9, EN_HOVER) == 1);
	CHECK(e->attack == 1 && e->state == ES_STOP && e->alarm[0] >= 45 && e->alarm[0] <= 90);
	e->alarm[0] = 1; step(&g, 0, 0); CHECK(e->state == ES_WALK && e->vx > 0 && e->speed > 0);
	for (int i = 0; i < 100; i++) step(&g, 0, 0);
	CHECK(g.tiles[(int)e->y / TILE][(int)e->x / TILE] == TILE_WATER);
}

static void kyameron_and_rolling_cases(void)
{
	static Game g; game_init(&g); quiet(&g);
	for (int y = 2; y < ROWS - 2; y++) for (int x = 2; x < COLS - 2; x++) g.tiles[y][x] = TILE_WATER;
	g.p.x = 200; g.p.y = 180;
	Enemy *emitter = put(&g, 0, EN_KYAMERON_EMITTER, 80, 80);
	CHECK(game_enemy_weight(5, EN_KYAMERON_EMITTER) == 2 && game_enemy_weight(9, EN_KYAMERON_EMITTER) == 2);
	CHECK(emitter->alarm[0] >= 150 && emitter->alarm[0] <= 350);
	emitter->alarm[0] = 1; enemy_update(&g, emitter);
	CHECK(emitter->state == ES_JUMP); emitter->alarm[0] = 1; enemy_update(&g, emitter);
	Enemy *moving = &g.enemies[1]; CHECK(moving->alive && moving->type == EN_KYAMERON_MOVING && moving->head == 0 && moving->attack == 0.75f);
	CHECK(moving->alarm[0] == 200); moving->x = 32.5f; moving->vx = -1.5f; enemy_update(&g, moving); enemy_update(&g, moving); CHECK(moving->vx > 0);
	moving->electric = true; moving->wall_x = true; enemy_update(&g, moving); CHECK(!moving->alive && emitter->alarm[0] == 150);
	quiet(&g); Enemy *spike = put(&g, 0, EN_ROLLING_SPIKE, 64, 64);
	spike->dynamic_mask = (Mask){ -6, -16, 5, 15, 0, 0, 0, NULL }; spike->vx = 1; spike->vy = 0;
	CHECK(game_hazard_weight(7, EN_ROLLING_SPIKE) && !game_hazard_weight(6, EN_ROLLING_SPIKE));
	CHECK(enemy_mask(spike)->t == -16 && enemy_mask(spike)->b == 15 && spike->attack == 2);
	g.tiles[4][5] = 4; for (int i = 0; i < 20; i++) enemy_update(&g, spike); CHECK(spike->vx < 0);
}

static void fidelity_gameplay_cases(void)
{
	static Game g, loaded;
	game_init(&g); quiet(&g);
	g.level = 10; g.outside = false;
	g.p.x = 190; g.p.y = 180;
	g.relief.split_floor = true; g.relief.lower[5][6] = 15;
	Enemy *e = put(&g, 0, EN_CRAB, 95, 88);
	e->vx = 1.5f; e->vy = 0; e->alarm[0] = 0;
	enemy_update(&g, e); CHECK(e->x < 96 && e->wall_x && !e->lower);
	g.relief.bridges[0] = (RtRect){ 96, 80, 16, 32, RT_BRIDGE_V };
	g.relief.nbridges = 1;
	g.tiles[5][6] = TILE_BRIDGE_V_LEFT; g.relief.beneath[5][6] = TILE_WATER;
	CHECK(game_water_at(&g, 100, 88, true) && !game_water_at(&g, 100, 88, false));
	e = put(&g, 0, EN_KYAMERON_MOVING, 100, 88);
	e->lower = true; e->vx = 1.5f; e->vy = 0; e->alarm[1] = 1;
	enemy_update(&g, e);
	CHECK(e->x > 100 && g.effects[0].kind == FX_KYAMERON_SPARK && g.effects[0].lower && g.effects[0].life);
	g.relief.nbridges = 0; g.tiles[5][6] = 5;
	CHECK(game_wall_floor(&g, 104, 88, true) && !game_wall_floor(&g, 104, 88, false));

	game_init(&g); quiet(&g);
	g.p.items = ITEM_BOW; g.p.sel = USE_BOW; g.p.quiver = 2;
	g.p.inventory[7] = (InventorySlot){ 7, 1, 0, 1 };
	g.p.x = 104; g.p.y = 104; g.p.dir = DIR_UP;
	step(&g, 0, IN_ITEM);
	CHECK(g.p.quiver == 1 && g.arrows[0].alive && g.arrows[1].alive && g.arrows[2].alive);
	CHECK(g.arrows[0].vx == 0 && g.arrows[1].vx == -1.25f && g.arrows[2].vx == 1.25f && g.arrows[0].vy == -7);
	for (int i = 3; i < MAX_ARROWS - 2; i++) g.arrows[i] = g.arrows[0];
	step(&g, 0, IN_ITEM); CHECK(g.p.quiver == 1 && (g.events & EV_ERROR));
	g.pickups[0] = (Pickup){ g.p.x, g.p.y, PICK_FOOD, 100, true, FOOD_GOLDEN_EGG };
	step(&g, 0, 0); CHECK(!g.pickups[0].alive && g.p.food[FOOD_GOLDEN_EGG] == 1);
	g.p.sel = USE_FOOD; g.p.hp = g.p.maxhp; g.p.rupees = 0;
	step(&g, 0, IN_ITEM); CHECK(g.p.food[FOOD_GOLDEN_EGG] == 0 && g.p.rupees == 200);
	CHECK(save_write(&g, "/tmp/doi_fidelity.bin")); game_init(&loaded);
	CHECK(save_read(&loaded, "/tmp/doi_fidelity.bin") && game_bow_variant(&loaded.p) == 1);
	remove("/tmp/doi_fidelity.bin");

	game_init(&g); quiet(&g);
	g.p.quest.items = VQ_MEDALLION; g.p.magic = 15;
	CHECK(game_quest_use_medallion(&g) && g.dlg.active && !g.medallion_tick && g.p.magic == 15);
	g.dlg.active = false; g.p.magic = 16;
	e = put_still(&g, 0, EN_OCTOROK, 40, 40);
	const float x = g.p.x, y = g.p.y;
	CHECK(game_quest_use_medallion(&g) && g.medallion_tick && g.p.magic == 0 && !game_can_open_menu(&g));
	for (int i = 0; i < 303; i++) step(&g, IN_UP, 0);
	CHECK(!g.medallion_tick && g.p.x == x && g.p.y == y && e->hit && e->hit_class == WC_FIRE);
	CHECK(g.p.quest.items & VQ_MEDALLION);

	game_init(&g); quiet(&g);
	g.p.quest.items = VQ_POWDER; g.p.magic = 6; g.p.x = 80; g.p.y = 104; g.p.dir = DIR_RIGHT;
	e = put_still(&g, 0, EN_BUBBLE, 100, 104);
	e->lower = true;
	Enemy *guard = put_still(&g, 1, EN_SOLDIER, 101, 105); guard->held = HELD_KEY;
	CHECK(game_quest_use_powder(&g) && !game_can_open_menu(&g) && g.p.magic == 3);
	for (int i = 0; i < 48; i++) step(&g, IN_RIGHT, 0);
	CHECK(e->alive && e->type == EN_BUBBLE && guard->alive && guard->type == EN_RAT && guard->held == HELD_KEY && g.p.x == 80);
	guard->alive = false; e->lower = false;
	CHECK(game_quest_use_powder(&g));
	for (int i = 0; i < 48; i++) step(&g, 0, 0);
	CHECK(!e->alive && g.pickups[0].alive && g.pickups[0].kind == PICK_FAIRY);

	game_init(&g); quiet(&g); g.level = 9;
	Enemy *bar = put(&g, 0, EN_GURU_BAR, 104, 104);
	e = put(&g, 1, EN_GURU, 120, 104); e->head = 0;
	enemy_update(&g, bar); enemy_update(&g, e);
	CHECK(fabsf(bar->angle - 2.2f) < 0.01f && fabsf(hypotf(e->x - bar->x, e->y - bar->y) - 16) < 0.01f);
	CHECK(!enemy_weapon_hit(&g, e, WC_ICE, 120, 104) && e->alive);
	CHECK(enemy_weapon_hit(&g, e, WC_FIRE, 120, 104) && !e->alive && bar->alive && g.guru_cleared[g.cy * DUN_GRID + g.cx]);
}

static void rail_geometry_cases(void)
{
	Game g; game_init(&g); quiet(&g);
	g.tiles[6][6] = TILE_RAIL;
	g.relief.has_rails = true;
	g.relief.rails[6][6] = 1 | (1 << 4); /* source 8px vertical rail in the left half */
	CHECK(game_wall(&g, 96, 96) && game_wall(&g, 103, 111));
	CHECK(!game_wall(&g, 104, 104) && !game_wall(&g, 111, 111));
	const Mask wide = { -10, -2, 10, 2, 0, 0, 0, NULL };
	CHECK(!box_free(&g, 101, 103, &wide));
	g.p.x = 40; g.p.y = 104; g.p.dir = DIR_RIGHT; g.p.sel = USE_BOW; g.p.items = ITEM_BOW; g.p.quiver = 1;
	step(&g, 0, IN_ITEM);
	for (int i = 0; i < 16; i++) step(&g, 0, 0);
	CHECK(g.p.quiver == 0 && g.arrows[0].alive && g.arrows[0].x > 112);
}

static void narrow_passage_and_guard_cases(void)
{
	Game g; game_init(&g); begin_ready(&g, 0, 0, 42); g.outside = false; g.level = 1;
	for (int side = 0; side < 2; side++) {
		quiet(&g); g.tiles[3][7] = 1; g.tiles[5][7] = 5;
		g.p.x = 102; g.p.y = side ? 74.5f : 73.5f;
		for (int i = 0; i < 50; i++) game_move_link(&g, 1, 0);
		CHECK(g.p.x > 128 && fabsf(g.p.y - 74) < 0.1f);
	}
	quiet(&g);
	g.tiles[3][7] = 1;
	g.tiles[5][7] = TILE_RAIL;
	g.relief.has_rails = true;
	g.relief.rails[5][7] = 1 | (1 << 2);
	g.p.x = 102; g.p.y = 73.37f;
	for (int i = 0; i < 50; i++) game_move_link(&g, 1, 0);
	CHECK(g.p.x > 128 && fabsf(g.p.y - 74) < 0.1f);
	g.p.x = 138; g.p.y = 74.38f;
	for (int i = 0; i < 50; i++) game_move_link(&g, -1, 0);
	CHECK(g.p.x < 102 && fabsf(g.p.y - 74) < 0.1f);
	for (int floor = 0; floor <= 1; floor++) {
		quiet(&g);
		for (int y = 2; y < 12; y++) g.tiles[y][8] = TILE_HOLE;
		Enemy *e = put(&g, 0, floor ? EN_ADVANCED : EN_SOLDIER, 124, 100);
		e->lower = floor; e->state = ES_WALK; e->dir = e->look = DIR_RIGHT;
		e->vx = 0.5f; e->alarm[1] = 1000;
		bool crossed = false;
		for (int t = 0; t < 60; t++) {
			enemy_update(&g, e);
			crossed |= e->x >= 128;
		}
		CHECK(!crossed);
	}
	for (int type = EN_SOLDIER; type <= EN_ADVANCED; type += EN_ADVANCED - EN_SOLDIER) {
		quiet(&g); g.p.cape_on = true;
		for (int y = 2; y < 10; y++) g.tiles[y][8] = 1;
		Enemy *e = put(&g, 0, type, 119, 100);
		e->state = ES_WALK; e->dir = e->look = DIR_RIGHT; e->vx = 0.5f; e->vy = 0; e->alarm[1] = 1000;
		int turns = 0, last = e->dir;
		for (int i = 0; i < 60; i++) { enemy_update(&g, e); if (e->dir != last) { turns++; last = e->dir; } }
		CHECK(turns < 8 && (fabsf(e->y - 100) > 2 || e->x < 115));
	}
}

/* A source key chest without a separate section suppresses the ordinary
   treasure candidate, including on revisits after taking the key. */
static void key_treasure_route_case(const char *dungeon_path,const char *path)
{
	static Game g;game_init(&g);CHECK(dungeon_load(dungeon_path) && roomtpl_load(path));
	CHECK(game_start_level(&g,9,7));g.cx=2;g.cy=6;game_rebuild(&g);
	CHECK(g.key_x>=0 && g.tiles[g.key_y][g.key_x]==TILE_KEY_CHEST);
	CHECK(game_routes_valid(&g));
	for(int pass=0;pass<2;pass++){
		for(int y=0;y<ROWS;y++)for(int x=0;x<COLS;x++)CHECK(g.tiles[y][x]!=7);
		const int cell=g.cy*DUN_GRID+g.cx;
		g.looted[cell]|=LOOTED_OBJECTIVE_KEY;
		g.key_chest_open[cell/32]|=1u<<(cell%32);
		game_rebuild(&g);
		CHECK(g.tiles[g.key_y][g.key_x]==TILE_KEY_CHEST_OPEN);
	}
	roomtpl_unload();
}

int main(int argc, char **argv)
{
	fidelity_gameplay_cases();
	narrow_passage_and_guard_cases();
	rail_geometry_cases();
	orb_wave_cases();
	inventory_storage_cases();
	ring_full_ammo_cases();
	inventory_drop_cases();
	quest_inventory_cases();
	enemy_water_cases();
	cape_enemy_cases();
	kyameron_and_rolling_cases();
	hover_cases();
	combat_cases();
	enemy_cases();
	five_more_enemy_cases();
	ten_enemy_cases();
	mask_cases();
	spin_cases();
	beam_cases();
	outside_beam_cases();
	sfx_cases();
	if (argc > 3) audiopack_cases(argv[3]);
	if (argc > 1) dungeon_cases(argv[1]);
	if (argc > 2) {
		key_treasure_route_case(argv[1],argv[2]);
		village_door_cases(argv[1], argv[2]);
		quest_locations_cases(argv[1], argv[2]);
		pezo_letter_cases(argv[1], argv[2]);
		village_chicken_cases(argv[1], argv[2]);
		CHECK(dungeon_load(argv[1]));
		final_five_enemy_cases();
		pikit_items_cases();
		hinox_lift_cases();
		template_cases(argv[2]);
		sequence_cases();
		tent_cases();
		scroll_cases();
		room_camera_cases();
		item_cases();
		lock_cases();
		migration_cases();
		secret_cases();
		shop_cases();
		tunic_cases();
		equipment_progression_cases();
		tool_cases();
		save_v4_cases();
		outside_start_cases();
		frog_cases();
		outside_dark_cases();
		intro_cases();
		rain_cases();
		dialogue_cases();
		outside_bush_cases();
		outside_gate_cases();
		outside_gate_width_cases();
		death_cases();
		swordless_cases();
		if (argc > 2 && roomtpl_load(argv[2])) { prisoner_variants_cases(); prison_mechanics_cases(); roomtpl_unload(); }
		bonus_cases();
		challenge_cases();
		no_shops_cases();
		graded_cases();
		wallmaster_cases();
		stat_cases();
		save_v7_cases();
		curse_chest_cases();
		reward_cooldown_cases();
		chest_reveal_and_stock_cases();
		keeper_replay_cases();
		defeated_roster_cases();
		curse_effect_cases();
		pendant_and_gem_cases();
		special_item_cases();
		terrain_cases();
		fall_respawn_cases(argv[2]);
		rod_charger_cases(argv[2]);
		kinstone_cases(argv[2]);
		fixed_outline_cases(argv[2]);
		floor_actor_cases();
		floor_mechanism_cases();
		stacked_door_cases();
		offset_lock_cases();
		doorway_pot_cases(argv[2]);
		arrival_enemy_cases();
		mine_bridge_cases(argv[2]);
		treasure_switch_cases(argv[2]);
		source_outline_cases(argv[2]);
		layered_wall_cases(argv[2]);
		section_switch_cases(argv[2]);
		door_switch_cases(argv[2]);
		objective_key_cases(argv[2]);
		key_chest_approaches(argv[2]);
		altar_rows_cases(argv[2]);
		gem_room_cases(argv[2]);
		rupee_room_cases(argv[2]);
		dedicated_kinstone_room_cases(argv[2]);
		warp_landing_cases(argv[2]);
		merchant_rug_cases(argv[2]);
		source_merchants_and_chests(argv[2]);
		torch_shutter_cases(argv[2]);
		one_way_shutter_cases(argv[2]);
		floor_switch_cases(argv[2]);
		crystal_cases(argv[2]);
		curse_task_cases();
		food_slot_cases(); enemy_reward_cases();
		claw_food_cases();
		boss_cases();
		final_gate_cases(argv[2]);
		interior_stair_cases();
		dark_cases(argv[2]);
		map_cases();
		menu_gate_cases();
		reach_cases();
		dungeon_unload();
	}
	Game g;
	game_init(&g);
	CHECK(g.p.hp == START_HP && g.room == 0);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;

	float x = g.p.x;
	for (int i = 0; i < 10; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.p.x > x);

	/* walls block movement: walk left forever and stay inside the room or leave through the door only */
	game_init(&g);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = 24; g.p.y = 40;
	for (int i = 0; i < 100; i++) step(&g, IN_LEFT, 0);
	CHECK(g.room == 0 && g.p.x >= TILE);

	/* walking through the east door changes rooms and enters on the west side */
	game_init(&g);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = ROOM_W - 40; g.p.y = (ROWS / 2) * TILE + 8;
	for (int i = 0; i < 60 && g.room == 0; i++) step(&g, IN_RIGHT, 0);
	CHECK(g.room == 1 && g.p.x < 32);

	/* sword kills an adjacent enemy and awards a rupee */
	game_init(&g);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	g.p.x = 100; g.p.y = 100; g.p.dir = 3;
	put_still(&g, 0, EN_OCTOROK, 114, 100)->energy = 0.1f;
	swing(&g);
	for (int i = 0; i < 60; i++) { g.p.hurt = 1000; step(&g, 0, 0); }
	CHECK(!g.enemies[0].alive);

	/* contact damage has invulnerability frames */
	game_init(&g);
	for (int i = 0; i < MAX_ENEMIES; i++) g.enemies[i].alive = false;
	put_still(&g, 0, EN_OCTOROK, g.p.x, g.p.y);
	step(&g, 0, 0); step(&g, 0, 0);
	CHECK(g.p.hp == START_HP - combat_link_damage(1.5f, 0));

	/* save round trip, corruption and missing file */
	game_init(&g);
	g.room = 3; g.p.x = 50; g.p.y = 60; g.p.hp = 4; g.p.rupees = 77;
	CHECK(save_write(&g, "/tmp/doi_save.bin"));
	Game h;
	game_init(&h);
	CHECK(save_read(&h, "/tmp/doi_save.bin"));
	CHECK(h.room == 3 && h.p.x == 50 && h.p.y == 60 && h.p.hp == 4 && h.p.rupees == 77);
	fixture_damage_mirror("/tmp/doi_save.bin");
	game_init(&h);
	CHECK(save_read(&h,"/tmp/doi_save.bin") && durable_last_recovered() && h.p.rupees==77 && h.p.x==50);
	CHECK(save_write(&g,"/tmp/doi_save.bin"));
	FILE *f = fopen("/tmp/doi_save.bin", "r+b");
	fseek(f, 12, SEEK_SET); fputc(99, f); fclose(f);
	game_init(&h);
	CHECK(!save_read(&h, "/tmp/doi_save.bin") && h.p.rupees == 0);
	CHECK(!save_read(&h, "/tmp/does_not_exist.bin"));

	printf(fails ? "%d failure(s)\n" : "ok\n", fails);
	return fails != 0;
}
