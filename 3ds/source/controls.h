#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdbool.h>
#include <stdint.h>

/* The remappable gameplay controls (oInputRemap's verbs, on the 3DS buttons). Each verb holds the set of pad buttons that trigger it.
   Menus keep A to confirm, B to go back and Start for the pause menu, whatever the bindings say. ZL and ZR exist on a New 3DS only.
   The original lists sword, action, item, map, strafe, inventory and hud; Cycle is the port's own (a pad has no item wheel on the original's gamepad). */
typedef enum { PAD_A, PAD_B, PAD_X, PAD_Y, PAD_L, PAD_R, PAD_SELECT, PAD_ZL, PAD_ZR, PAD_COUNT } PadButton;
typedef enum { CV_SWORD, CV_ACTION, CV_ITEM, CV_MAP, CV_STRAFE, CV_INVENTORY, CV_HUD, CV_CYCLE, CV_COUNT } ControlVerb;

typedef struct { uint16_t mask[CV_COUNT]; } Bindings; /* bit PAD_* of mask[verb]: that button triggers the verb */

void controls_defaults(Bindings *b);
/* Every verb has a button, no button serves two verbs, and nothing is outside the pad. */
bool controls_valid(const Bindings *b);
/* Binds `button` to `verb` alone. A verb that held the button loses it; one left without any takes over the buttons `verb` held. */
void controls_bind(Bindings *b, int verb, int button);
bool controls_differs(const Bindings *b, int verb); /* as the remapper marks a binding that is not the default */
bool controls_is_default(const Bindings *b);
const char *controls_verb_name(int verb);
const char *controls_button_name(int button);
/* "B", "L / R": the buttons of a verb. */
void controls_label(const Bindings *b, int verb, char out[16]);
/* Settings written when the verbs were sword, action, item, cycle, inventory (five bytes, one pad bit each): the old five keep their buttons, the new three take
   their default button when it is free and the first free one otherwise. Returns false (and leaves the defaults) when no valid layout comes out. */
bool controls_migrate(Bindings *b, const uint8_t old[5]);
/* True when one of the buttons of `verb` is in `pad` (a mask with bit PAD_* per button). */
bool controls_active(const Bindings *b, int verb, unsigned pad);

#endif
