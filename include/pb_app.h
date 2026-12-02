#ifndef PB_APP_H
#define PB_APP_H

/*
 * Platform-neutral application: screens, menus, settings, high scores,
 * attract mode and the running game. Front ends (Kitty terminal, Wayland
 * GPU window, headless tests) translate their input into pb_action
 * presses/releases, call pb_app_tick at 240 Hz and pb_app_render per frame.
 */

#include "pb_autoplay.h"
#include "pb_dmd.h"
#include "pb_game.h"
#include "pb_render.h"
#include "kilix_game_scores.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum pb_action {
    PB_ACT_FLIP_LEFT = 0,
    PB_ACT_FLIP_RIGHT,
    PB_ACT_PLUNGER,
    PB_ACT_LAUNCH,
    PB_ACT_NUDGE_LEFT,
    PB_ACT_NUDGE_RIGHT,
    PB_ACT_NUDGE_UP,
    PB_ACT_START,
    PB_ACT_PAUSE,
    PB_ACT_HELP,
    PB_ACT_SETTINGS,
    PB_ACT_SCORES,
    PB_ACT_UP,
    PB_ACT_DOWN,
    PB_ACT_LEFT,
    PB_ACT_RIGHT,
    PB_ACT_CONFIRM,
    PB_ACT_BACK,
    PB_ACT_QUIT,
    PB_ACT_COUNT
} pb_action;

typedef enum pb_renderer_choice { PB_RENDERER_AUTO = 0, PB_RENDERER_GL, PB_RENDERER_SCALAR } pb_renderer_choice;

typedef struct pb_settings {
    uint8_t balls;            /* 3 or 5 */
    uint8_t difficulty;       /* pb_difficulty */
    uint8_t tilt;             /* 0 forgiving, 1 normal, 2 strict */
    uint8_t master;           /* 0..10 */
    uint8_t music;            /* 0..10 */
    uint8_t sfx;              /* 0..10 */
    uint8_t renderer;         /* pb_renderer_choice, applies next launch */
    uint8_t reduced_flash;    /* 1: gentler flashes and shake */
} pb_settings;

void pb_settings_default(pb_settings *s);
bool pb_settings_encode(const pb_settings *s, uint8_t *out, size_t capacity, size_t *size);
bool pb_settings_decode(const uint8_t *in, size_t size, pb_settings *s);

typedef enum pb_screen {
    PB_SCREEN_ATTRACT = 0,   /* title menu over the demo table */
    PB_SCREEN_GAME,
    PB_SCREEN_INITIALS
} pb_screen;

typedef enum pb_overlay {
    PB_OVERLAY_NONE = 0,
    PB_OVERLAY_PAUSE,
    PB_OVERLAY_HELP,
    PB_OVERLAY_SETTINGS,
    PB_OVERLAY_SCORES,
    PB_OVERLAY_CONFIRM_QUIT
} pb_overlay;

/* Persistence hooks so the app stays free of file I/O policy. */
typedef struct pb_app_storage {
    void *user;
    bool (*save_settings)(void *user, const pb_settings *settings);
    bool (*save_scores)(void *user, const kilix_score_table *scores);
} pb_app_storage;

typedef struct pb_app {
    pb_game game;
    pb_game last_game;         /* scores shown in attract */
    pb_autoplayer demo_bot;
    pb_settings settings;
    kilix_score_table scores;
    pb_app_storage storage;
    const pb_art *art;
    pb_dmd dmd;

    pb_screen screen;
    pb_overlay overlay;
    pb_overlay overlay_return;   /* where Back goes from help/settings */
    int menu_row;
    int help_page;
    double screen_time;
    double attract_time;
    unsigned attract_page;
    bool demo_running;
    bool quit;

    /* held inputs */
    bool held[PB_ACT_COUNT];
    bool pressed[PB_ACT_COUNT];  /* edges since last tick */

    /* initials entry */
    kilix_initials initials;
    unsigned initials_player;
    int initials_rank;
    bool initials_pending[4];

    double time;
    uint32_t seed;
    char status[96];
} pb_app;

void pb_app_init(pb_app *app, const pb_settings *settings, const kilix_score_table *scores,
                 const pb_art *art, const pb_app_storage *storage, uint32_t seed);
/* Seeds a fresh default high-score table. */
void pb_scores_default(kilix_score_table *scores);
void pb_app_action(pb_app *app, pb_action action, bool down);
/* Typed letter while entering initials (A-Z, 0-9). */
void pb_app_text(pb_app *app, uint32_t codepoint);
void pb_app_tick(pb_app *app);
void pb_app_render(pb_app *app, pb_renderer *renderer, sr_canvas *canvas);
bool pb_app_should_quit(const pb_app *app);
/* Starts a game immediately (used by tests and the render-test scenes). */
void pb_app_start_game(pb_app *app);
const pb_settings *pb_app_settings(const pb_app *app);

#endif
