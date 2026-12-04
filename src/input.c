#include "pb_input.h"

#include <string.h>

#define LEGACY_FLIP_PULSE 0.20
#define LEGACY_PLUNGER_HOLD 0.40

static bool in_menu(const pb_app *app)
{
    return app->overlay != PB_OVERLAY_NONE || app->screen != PB_SCREEN_GAME;
}

pb_action pb_input_map_key(const pb_app *app, uint32_t key)
{
    bool menu = in_menu(app);
    if (key >= 'A' && key <= 'Z') key = key - 'A' + 'a';
    switch (key) {
    case KITTYKB_KEY_LEFT_SHIFT:
    case 'z':
        return PB_ACT_FLIP_LEFT;
    case KITTYKB_KEY_RIGHT_SHIFT:
    case '/':
    case 'm':
        return PB_ACT_FLIP_RIGHT;
    case KITTYKB_KEY_LEFT: return menu ? PB_ACT_LEFT : PB_ACT_FLIP_LEFT;
    case KITTYKB_KEY_RIGHT: return menu ? PB_ACT_RIGHT : PB_ACT_FLIP_RIGHT;
    case KITTYKB_KEY_UP: return menu ? PB_ACT_UP : PB_ACT_NUDGE_UP;
    case KITTYKB_KEY_DOWN: return menu ? PB_ACT_DOWN : PB_ACT_PLUNGER;
    case ' ': return menu ? PB_ACT_CONFIRM : PB_ACT_PLUNGER;
    case KITTYKB_KEY_ENTER: return menu ? PB_ACT_CONFIRM : PB_ACT_LAUNCH;
    case '1': return PB_ACT_START;
    case 'a': return menu ? PB_ACT_COUNT : PB_ACT_NUDGE_LEFT;
    case 'd': return menu ? PB_ACT_COUNT : PB_ACT_NUDGE_RIGHT;
    case 'w': return menu ? PB_ACT_UP : PB_ACT_NUDGE_UP;
    case 's': return menu ? PB_ACT_SCORES : PB_ACT_COUNT;
    case KITTYKB_KEY_ESCAPE:
    case 'p':
        return menu ? PB_ACT_BACK : PB_ACT_PAUSE;
    case KITTYKB_KEY_BACKSPACE: return PB_ACT_BACK;
    case 'h':
    case KITTYKB_KEY_F1:
        return PB_ACT_HELP;
    case 'o': return PB_ACT_SETTINGS;
    case 'q': return PB_ACT_QUIT;
    default: return PB_ACT_COUNT;
    }
}

static void hold(pb_input_router *r, pb_app *app, pb_action a, bool down)
{
    if (a >= PB_ACT_COUNT) return;
    if (down) {
        if (r->holders[a]++ == 0) pb_app_action(app, a, true);
    } else if (r->holders[a] > 0) {
        if (--r->holders[a] == 0) pb_app_action(app, a, false);
    }
}

static bool is_hold_action(pb_action a)
{
    return a == PB_ACT_FLIP_LEFT || a == PB_ACT_FLIP_RIGHT || a == PB_ACT_PLUNGER;
}

void pb_input_router_init(pb_input_router *r, bool legacy)
{
    memset(r, 0, sizeof(*r));
    r->legacy = legacy;
    kittyin_gamepads_init(&r->pads);
    r->pads_ready = true;
}

void pb_input_router_close(pb_input_router *r)
{
    if (r->pads_ready) kittyin_gamepads_close(&r->pads);
    r->pads_ready = false;
}

void pb_input_release_all(pb_input_router *r, pb_app *app)
{
    unsigned a;
    for (a = 0; a < PB_ACT_COUNT; ++a) {
        if (r->holders[a] > 0) pb_app_action(app, (pb_action)a, false);
        r->holders[a] = 0;
        r->legacy_timer[a] = 0.0;
    }
    memset(r->key_down, 0, sizeof(r->key_down));
}

void pb_input_key(pb_input_router *r, pb_app *app, uint32_t key, uint32_t text, uint32_t mods,
                  pb_key_action phase)
{
    pb_action a;
    unsigned i, slot = PB_INPUT_TRACKED;
    /* Ctrl+C ends the game at once, like the interrupt it replaces in raw
     * mode: a legacy terminal sends the C0 byte 0x03, the Kitty keyboard
     * protocol sends 'c' with the Ctrl modifier. */
    if (phase == PB_KEY_PRESS &&
        (key == 0x03u || ((key == 'c' || key == 'C') && (mods & KITTYKB_MOD_CTRL)))) {
        pb_input_release_all(r, app);
        app->quit = true;
        return;
    }
    /* Initials take typed letters directly. */
    if (app->screen == PB_SCREEN_INITIALS && phase == PB_KEY_PRESS && text &&
        ((text >= 'a' && text <= 'z') || (text >= 'A' && text <= 'Z') || (text >= '0' && text <= '9'))) {
        pb_app_text(app, text);
        return;
    }
    /* A key already down keeps the action it started with, even if the
     * screen changed (a flipper held into a pause releases cleanly). */
    for (i = 0; i < PB_INPUT_TRACKED; ++i)
        if (r->key_down[i] == key + 1u) slot = i;
    if (slot < PB_INPUT_TRACKED) {
        a = (pb_action)r->key_action[slot];
        if (phase == PB_KEY_RELEASE) {
            r->key_down[slot] = 0;
            if (is_hold_action(a)) hold(r, app, a, false);
            return;
        }
        if (r->legacy && is_hold_action(a))
            r->legacy_timer[a] = a == PB_ACT_PLUNGER ? LEGACY_PLUNGER_HOLD : LEGACY_FLIP_PULSE;
        return;   /* repeat of a held key */
    }
    if (phase == PB_KEY_RELEASE) return;
    a = pb_input_map_key(app, key);
    if (a >= PB_ACT_COUNT) return;
    if (!is_hold_action(a)) {
        pb_app_action(app, a, true);
        pb_app_action(app, a, false);
        if (r->legacy) return;
    }
    for (i = 0; i < PB_INPUT_TRACKED; ++i) {
        if (r->key_down[i] == 0) {
            r->key_down[i] = key + 1u;
            r->key_action[i] = (uint8_t)a;
            break;
        }
    }
    if (is_hold_action(a)) {
        hold(r, app, a, true);
        if (r->legacy) r->legacy_timer[a] = a == PB_ACT_PLUNGER ? LEGACY_PLUNGER_HOLD : LEGACY_FLIP_PULSE;
    }
}

void pb_input_mouse(pb_input_router *r, pb_app *app, unsigned button, bool down)
{
    pb_action a;
    if (in_menu(app)) {
        if (down && button == 1u) {
            pb_app_action(app, PB_ACT_CONFIRM, true);
            pb_app_action(app, PB_ACT_CONFIRM, false);
        } else if (down && button == 3u) {
            pb_app_action(app, PB_ACT_BACK, true);
            pb_app_action(app, PB_ACT_BACK, false);
        }
        return;
    }
    a = button == 1u ? PB_ACT_FLIP_LEFT : button == 3u ? PB_ACT_FLIP_RIGHT : button == 2u ? PB_ACT_PLUNGER : PB_ACT_COUNT;
    hold(r, app, a, down);
}

static void pad_button(pb_input_router *r, pb_app *app, unsigned control, bool down)
{
    bool menu = in_menu(app);
    pb_action a = PB_ACT_COUNT;
    if (control < 16u) {
        if (r->pad_button[control] == down) return;
        r->pad_button[control] = down;
    }
    switch (control) {
    case 4: a = menu ? PB_ACT_UP : PB_ACT_FLIP_LEFT; break;
    case 5: a = menu ? PB_ACT_DOWN : PB_ACT_FLIP_RIGHT; break;
    case 0: a = menu ? PB_ACT_CONFIRM : PB_ACT_PLUNGER; break;
    case 1: a = menu ? PB_ACT_BACK : PB_ACT_LAUNCH; break;
    case 2: a = menu ? PB_ACT_COUNT : PB_ACT_NUDGE_LEFT; break;
    case 3: a = menu ? PB_ACT_COUNT : PB_ACT_NUDGE_RIGHT; break;
    case 6: a = PB_ACT_HELP; break;
    case 7: a = app->screen == PB_SCREEN_ATTRACT && !menu ? PB_ACT_START : menu ? PB_ACT_CONFIRM : PB_ACT_PAUSE; break;
    default: break;
    }
    if (app->screen == PB_SCREEN_ATTRACT && app->overlay == PB_OVERLAY_NONE && control == 7u) a = PB_ACT_START;
    if (a >= PB_ACT_COUNT) return;
    if (is_hold_action(a)) hold(r, app, a, down);
    else if (down) {
        pb_app_action(app, a, true);
        pb_app_action(app, a, false);
    }
}

static void pad_axis(pb_input_router *r, pb_app *app, unsigned axis, int16_t value)
{
    int16_t before;
    bool was_neg, was_pos, neg, pos;
    if (axis >= 8u) return;
    before = r->pad_axis[axis];
    r->pad_axis[axis] = value;
    /* Analog triggers (2 and 5) act as flippers past a third of travel. */
    if (axis == 2u || axis == 5u) {
        bool was = before > -10000, now = value > -10000;
        if (was != now) pad_button(r, app, axis == 2u ? 4u : 5u, now);
        return;
    }
    was_neg = before < -16000;
    was_pos = before > 16000;
    neg = value < -16000;
    pos = value > 16000;
    if (neg && !was_neg) {
        pb_action a = (axis == 1u || axis == 7u) ? PB_ACT_UP : PB_ACT_LEFT;
        if (!in_menu(app) && (axis == 0u || axis == 6u)) a = PB_ACT_NUDGE_LEFT;
        else if (!in_menu(app)) a = PB_ACT_NUDGE_UP;
        pb_app_action(app, a, true);
        pb_app_action(app, a, false);
    }
    if (pos && !was_pos) {
        pb_action a = (axis == 1u || axis == 7u) ? PB_ACT_DOWN : PB_ACT_RIGHT;
        if (!in_menu(app) && (axis == 0u || axis == 6u)) a = PB_ACT_NUDGE_RIGHT;
        else if (!in_menu(app)) a = PB_ACT_COUNT;
        if (a < PB_ACT_COUNT) {
            pb_app_action(app, a, true);
            pb_app_action(app, a, false);
        }
    }
}

void pb_input_step(pb_input_router *r, pb_app *app, double seconds, int64_t now_ms)
{
    unsigned a;
    if (r->legacy) {
        for (a = 0; a < PB_ACT_COUNT; ++a) {
            if (r->legacy_timer[a] <= 0.0) continue;
            r->legacy_timer[a] -= seconds;
            if (r->legacy_timer[a] <= 0.0) {
                unsigned i;
                r->legacy_timer[a] = 0.0;
                for (i = 0; i < PB_INPUT_TRACKED; ++i)
                    if (r->key_down[i] && r->key_action[i] == a) r->key_down[i] = 0;
                if (r->holders[a] > 0) {
                    r->holders[a] = 0;
                    pb_app_action(app, (pb_action)a, false);
                }
            }
        }
    }
    if (r->pads_ready) {
        kittyin_gamepad_event e;
        kittyin_gamepads_poll(&r->pads, now_ms);
        while (kittyin_gamepads_next(&r->pads, &e)) {
            if (e.kind == KITTYIN_GAMEPAD_BUTTON) pad_button(r, app, e.control, e.value != 0);
            else if (e.kind == KITTYIN_GAMEPAD_AXIS) pad_axis(r, app, e.control, e.value);
        }
    }
}
