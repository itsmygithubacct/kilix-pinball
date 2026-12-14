#ifndef PB_INPUT_H
#define PB_INPUT_H

/* Keyboard, mouse and gamepad to pb_action routing, shared by the terminal
 * and GPU front ends. Keys use kitty keyboard codes (the GPU window
 * translates its keysyms). Terminals that never report key releases get
 * timed flipper pulses and a repeat-driven plunger instead. */

#include "pb_app.h"
#include "kitty_input_posix.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum pb_key_action { PB_KEY_PRESS = 1, PB_KEY_REPEAT, PB_KEY_RELEASE } pb_key_action;

#define PB_INPUT_TRACKED 24u

typedef struct pb_input_router {
    bool legacy;                        /* no release events */
    uint32_t key_down[PB_INPUT_TRACKED];/* keys held, by slot */
    uint8_t key_action[PB_INPUT_TRACKED];
    double legacy_timer[PB_ACT_COUNT];  /* auto-release countdowns */
    int holders[PB_ACT_COUNT];          /* sources holding each action */
    kittyin_gamepads pads;
    bool pads_ready;
    /* Slots 0..15 are buttons, 16 and 17 are analog triggers. Record the
     * action at press time so a release still works after changing menus. */
    uint8_t pad_action[KITTYIN_GAMEPAD_CAPACITY][18]; /* action + 1, or zero */
    int16_t pad_axis[KITTYIN_GAMEPAD_CAPACITY][8];
    uint8_t mouse_action[3];
} pb_input_router;

void pb_input_router_init(pb_input_router *r, bool legacy);
void pb_input_router_close(pb_input_router *r);
void pb_input_key(pb_input_router *r, pb_app *app, uint32_t key, uint32_t text, uint32_t mods,
                  pb_key_action phase);
/* button: 1 left, 2 middle, 3 right. */
void pb_input_mouse(pb_input_router *r, pb_app *app, unsigned button, bool down);
void pb_input_release_all(pb_input_router *r, pb_app *app);
/* Advances legacy timers and polls gamepads; call every tick. */
void pb_input_step(pb_input_router *r, pb_app *app, double seconds, int64_t now_ms);
/* Maps a key to the action it drives in the current screen (or PB_ACT_COUNT). */
pb_action pb_input_map_key(const pb_app *app, uint32_t key);

#endif
