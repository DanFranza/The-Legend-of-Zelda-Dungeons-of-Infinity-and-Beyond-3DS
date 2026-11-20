#ifndef USERS_H
#define USERS_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* The five player slots of the original's "Select User" menu (global.Users). A slot holds the name, the seven counters of the Stats
   window and the last setup chosen in "Start Game". Each slot keeps its own save beside this file. */
#define USER_COUNT 5
#define USER_NAME_MAX 8

typedef struct {
	bool used;
	char name[USER_NAME_MAX + 1];
	uint32_t stats[GS_COUNT]; /* games played, won, deaths, monsters killed, rupees collected, treasures opened */
	uint32_t best_ms; /* the fastest win in milliseconds, 0 when there is none */
	uint8_t bonus; /* the bonus item last picked, BONUS_* */
	uint8_t challenges; /* the challenges last switched on, CH_* */
	uint8_t character; /* the character last picked, 0 to CHARACTER_COUNT - 1 */
	uint8_t opt[GO_COUNT]; /* the graded challenges last set, GO_* */
	uint8_t hud_off; /* 1 when the player hid the HUD (Prefs[2] of the original, which the HUD control toggles) */
	uint32_t prisoner_fortunes;
} User;

typedef struct { User u[USER_COUNT]; } Users;

void users_init(Users *s);
/* Reads the slots from `path`; false (and empty slots) when the file is missing or damaged. */
bool users_load(Users *s, const char *path);
bool users_save(const Users *s, const char *path);
/* Registers `name` in slot `i`, wiping what the slot held before, as a new User_Create does. Only the characters of the name grid are kept. */
bool users_register(Users *s, int i, const char *name);
bool users_rename(Users *s, int i, const char *name);
void users_delete(Users *s, int i);
/* User_UpdateStats: adds the counters a run gathered and the time of a win, if any. Clears them in `g`. */
void users_add_stats(Users *s, int i, Game *g);
/* Time_Str: "1:02:03.04", "2:03.04" or "3.04" for a time in milliseconds. */
void users_time_str(uint32_t ms, char out[16]);
/* True for the printable ASCII characters a name may hold; the grid offers letters, digits, - . , and the space. */
bool users_name_char(char c);
/* The setup the Start Game menu remembers for a user. */
void users_setup(const User *u, Setup *out);

/* A save.bin from before the user menus belongs to a user named Link in slot 0: if no user exists yet and `legacy` is there, it moves to
   `slot0` (unless that exists) and the user is registered. True when it did. The caller writes the users afterwards. */
bool users_migrate_legacy(Users *s, const char *legacy, const char *slot0);

#endif
