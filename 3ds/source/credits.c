#include "credits.h"

#define ALPHA_STEP 0.02f
#define SCROLL_STEP 0.3125f /* TextSpeed 1.25 on a surface four times as big */
#define THEME_DELAY 35
#define GAP_STEPS 25

static const char *const LINES[] = {
	"Credits", "", "",
	"Original Game:", "The Legend of Zelda: A Link to the Past", "Created by Nintendo 1991", "Hiroshi Yamauchi, Shigeru Miyamoto,",
	"Takashi Tezuka, Koji Kondo, and more...", "", "",
	"The Legend of Zelda: Dungeons of Infinity", "Design, Programming, Dialogue:", "Justin Bohemier", "", "",
	"Original Art and Sounds:", "Nintendo", "",
	"Additional Assets:", "ALTTP Randomizer Community", "Justin Bohemier", "Riley O'Neail", "Errors", "Triston Tracy", "Glasus", "Castle",
	"Void42", "DJvenom", "ChaosMiles07", "IvyIvee", "Jamie Brownhill", "MalibuDarby", "Sascha Naderer", "Valenberg",
	"Havi Averilla Xavier", "Cheyenne Lysohirka", "Kyrise", "Deon", "Derekfcc", "",
	"Created Using:", "Gamemaker Studio 2", "Tiled Editor by Thorbjorn Lindeijer", "",
	"Additional Libraries:", "Input by Juju Adams & Alynne Keith", "Xzip by XGASoft", "", "",
	"Special Thanks to:", "Discord Staff & Community", "Riley O'Neail", "Shallow", "Triston Tracy", "Castle", "Errors", "Void42",
	"Brody Nekwinda", "Cheyenne Lysohirka", "Stephane Normandeau", "Dan Joseph", "", "", "",
	"This has been an incredible journey,", "thank you very much for playing!", "",
	"Justin Bohemier 2024", "discord.gg/doi",
};
#define LINE_COUNT ((int)(sizeof LINES / sizeof LINES[0]))

int credits_line_count(void) { return LINE_COUNT; }
const char *credits_line(int i) { return i >= 0 && i < LINE_COUNT ? LINES[i] : ""; }
float credits_scroll_min(void) { return (float)(-LINE_COUNT * CREDITS_LINE_H + 120); }

void credits_init(Credits *c)
{
	*c = (Credits){ .phase = CR_IN, .scroll = CREDITS_TEXT_H };
}

void credits_step(Credits *c, bool close, bool fast)
{
	if (c->done) return;
	if (c->theme_wait > 0 && --c->theme_wait == 0) c->theme = true;
	switch (c->phase) {
	case CR_IN:
		c->alpha += ALPHA_STEP;
		if (c->alpha >= 1) { c->alpha = 1; c->phase = CR_ROLL; c->theme_wait = THEME_DELAY; }
		return;
	case CR_ROLL:
	case CR_OUT:
		c->scroll -= SCROLL_STEP * (fast ? 2 : 1);
		if (c->scroll < credits_scroll_min()) c->scroll = credits_scroll_min();
		if (c->phase == CR_ROLL && close) c->phase = CR_OUT;
		if (c->phase == CR_OUT) {
			c->alpha -= ALPHA_STEP;
			if (c->alpha <= 0) { c->alpha = 0; c->theme = false; c->theme_wait = 0; c->phase = CR_GAP; c->gap = GAP_STEPS; }
		}
		return;
	case CR_GAP:
		if (--c->gap <= 0) c->done = true;
		return;
	}
}

CreditsTrack credits_track(const Credits *c, float *gain)
{
	*gain = 1;
	if (c->phase == CR_IN) { *gain = 1 - c->alpha; return CT_TITLE; }
	if (c->phase == CR_GAP) return CT_NONE;
	if (c->theme) { *gain = c->phase == CR_OUT ? c->alpha : 1; return CT_THEME; }
	return CT_NONE;
}
