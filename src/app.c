#include "pb_app.h"
#include "pb_ui.h"

#include <stdio.h>
#include <string.h>

#define SETTINGS_MAGIC "KXPS"
#define SETTINGS_VERSION 1u
#define SETTINGS_SIZE 16u
#define ATTRACT_PAGE_SECONDS 5.0

/* ---- settings ----------------------------------------------------------- */

void pb_settings_default(pb_settings *s)
{
    memset(s, 0, sizeof(*s));
    s->balls = 3;
    s->difficulty = PB_DIFF_NORMAL;
    s->tilt = 1;
    s->master = 8;
    s->music = 6;
    s->sfx = 8;
    s->renderer = PB_RENDERER_AUTO;
    s->reduced_flash = 0;
}

static void settings_clamp(pb_settings *s)
{
    if (s->balls != 5u) s->balls = 3u;
    if (s->difficulty >= PB_DIFF_COUNT) s->difficulty = PB_DIFF_NORMAL;
    if (s->tilt > 2u) s->tilt = 1u;
    if (s->master > 10u) s->master = 10u;
    if (s->music > 10u) s->music = 10u;
    if (s->sfx > 10u) s->sfx = 10u;
    if (s->renderer > PB_RENDERER_SCALAR) s->renderer = PB_RENDERER_AUTO;
    s->reduced_flash = s->reduced_flash ? 1u : 0u;
}

bool pb_settings_encode(const pb_settings *s, uint8_t *out, size_t capacity, size_t *size)
{
    if (!s || !out || capacity < SETTINGS_SIZE) return false;
    memset(out, 0, SETTINGS_SIZE);
    memcpy(out, SETTINGS_MAGIC, 4);
    out[4] = SETTINGS_VERSION;
    out[5] = s->balls;
    out[6] = s->difficulty;
    out[7] = s->tilt;
    out[8] = s->master;
    out[9] = s->music;
    out[10] = s->sfx;
    out[11] = s->renderer;
    out[12] = s->reduced_flash;
    if (size) *size = SETTINGS_SIZE;
    return true;
}

bool pb_settings_decode(const uint8_t *in, size_t size, pb_settings *s)
{
    pb_settings t;
    if (!in || !s || size != SETTINGS_SIZE || memcmp(in, SETTINGS_MAGIC, 4) != 0 ||
        in[4] != SETTINGS_VERSION)
        return false;
    t.balls = in[5];
    t.difficulty = in[6];
    t.tilt = in[7];
    t.master = in[8];
    t.music = in[9];
    t.sfx = in[10];
    t.renderer = in[11];
    t.reduced_flash = in[12];
    if ((t.balls != 3u && t.balls != 5u) || t.difficulty >= PB_DIFF_COUNT || t.tilt > 2u ||
        t.master > 10u || t.music > 10u || t.sfx > 10u || t.renderer > PB_RENDERER_SCALAR ||
        t.reduced_flash > 1u)
        return false;
    *s = t;
    return true;
}

void pb_scores_default(kilix_score_table *scores)
{
    static const char *const names[] = {"KLX", "PAW", "MEW", "GRR", "FUR", "WHK", "PUR", "NAP"};
    kilix_score_table_init(scores, 8);
    kilix_score_table_seed(scores, names, 8, 12000000ull, 1400000ull);
}

/* ---- helpers ------------------------------------------------------------ */

static void game_config(const pb_app *app, pb_game_config *c)
{
    pb_game_config_default(c);
    c->balls_per_game = app->settings.balls;
    c->difficulty = app->settings.difficulty;
    c->tilt_sensitivity = app->settings.tilt;
}

static uint32_t next_seed(pb_app *app)
{
    uint32_t x = app->seed ? app->seed : 0x2545f491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    app->seed = x;
    return x;
}

static void start_demo(pb_app *app)
{
    pb_game_config c;
    pb_game_config_default(&c);
    pb_game_init(&app->game, &c, next_seed(app));
    pb_game_start(&app->game);
    pb_autoplayer_init(&app->demo_bot, next_seed(app), 0.8);
    app->demo_running = true;
}

static void enter_attract(pb_app *app)
{
    app->screen = PB_SCREEN_ATTRACT;
    app->overlay = PB_OVERLAY_NONE;
    app->menu_row = 0;
    app->attract_time = 0.0;
    app->attract_page = app->last_game.player_count ? PB_ATTRACT_LAST : PB_ATTRACT_TITLE;
    app->screen_time = 0.0;
    start_demo(app);
}

void pb_app_start_game(pb_app *app)
{
    pb_game_config c;
    game_config(app, &c);
    pb_game_init(&app->game, &c, next_seed(app));
    pb_game_start(&app->game);
    app->demo_running = false;
    app->screen = PB_SCREEN_GAME;
    app->overlay = PB_OVERLAY_NONE;
    app->screen_time = 0.0;
    memset(app->held, 0, sizeof(app->held));
}

void pb_app_init(pb_app *app, const pb_settings *settings, const kilix_score_table *scores,
                 const pb_art *art, const pb_app_storage *storage, uint32_t seed)
{
    memset(app, 0, sizeof(*app));
    if (settings) app->settings = *settings;
    else pb_settings_default(&app->settings);
    settings_clamp(&app->settings);
    if (scores && scores->capacity) app->scores = *scores;
    else pb_scores_default(&app->scores);
    if (storage) app->storage = *storage;
    app->art = art;
    app->seed = seed ? seed : 0x51f15eedu;
    enter_attract(app);
}

const pb_settings *pb_app_settings(const pb_app *app)
{
    return &app->settings;
}

bool pb_app_should_quit(const pb_app *app)
{
    return app->quit;
}

static void save_settings(pb_app *app)
{
    if (app->storage.save_settings) (void)app->storage.save_settings(app->storage.user, &app->settings);
}

static void save_scores(pb_app *app)
{
    if (app->storage.save_scores) (void)app->storage.save_scores(app->storage.user, &app->scores);
}

static void menu_cue(pb_app *app, pb_cue cue)
{
    pb_cue_event *e;
    if (app->game.cue_count >= PB_CUE_MAX) return;
    e = &app->game.cues[app->game.cue_count++];
    e->cue = (uint8_t)cue;
    e->gain = 0.8f;
    e->pan = 0.0f;
}

/* ---- menus -------------------------------------------------------------- */

static int menu_rows(const pb_app *app)
{
    switch (app->overlay) {
    case PB_OVERLAY_PAUSE: return PB_PAUSE_ROWS;
    case PB_OVERLAY_SETTINGS: return PB_SETTINGS_ROWS;
    case PB_OVERLAY_CONFIRM_QUIT: return 2;
    case PB_OVERLAY_NONE: return app->screen == PB_SCREEN_ATTRACT ? PB_TITLE_ROWS : 0;
    default: return 0;
    }
}

static void open_overlay(pb_app *app, pb_overlay overlay)
{
    app->overlay_return = app->overlay;
    app->overlay = overlay;
    app->menu_row = 0;
    app->help_page = 0;
    menu_cue(app, PB_CUE_MENU_SELECT);
}

static void close_overlay(pb_app *app)
{
    if (app->overlay == PB_OVERLAY_SETTINGS) save_settings(app);
    if ((app->overlay == PB_OVERLAY_HELP || app->overlay == PB_OVERLAY_SETTINGS ||
         app->overlay == PB_OVERLAY_SCORES || app->overlay == PB_OVERLAY_CONFIRM_QUIT) &&
        app->overlay_return == PB_OVERLAY_PAUSE) {
        app->overlay = PB_OVERLAY_PAUSE;
        app->overlay_return = PB_OVERLAY_NONE;
    } else {
        app->overlay = PB_OVERLAY_NONE;
    }
    app->menu_row = 0;
    menu_cue(app, PB_CUE_MENU_MOVE);
}

static void adjust_setting(pb_app *app, int row, int dir)
{
    pb_settings *s = &app->settings;
    switch (row) {
    case PB_SET_BALLS: s->balls = (uint8_t)(s->balls == 3u ? 5u : 3u); break;
    case PB_SET_DIFFICULTY: s->difficulty = (uint8_t)((s->difficulty + PB_DIFF_COUNT + (unsigned)(dir > 0 ? 1 : PB_DIFF_COUNT - 1)) % PB_DIFF_COUNT); break;
    case PB_SET_TILT: s->tilt = (uint8_t)((s->tilt + (dir > 0 ? 1u : 2u)) % 3u); break;
    case PB_SET_MASTER: if (dir > 0 && s->master < 10u) ++s->master; else if (dir < 0 && s->master > 0u) --s->master; break;
    case PB_SET_MUSIC: if (dir > 0 && s->music < 10u) ++s->music; else if (dir < 0 && s->music > 0u) --s->music; break;
    case PB_SET_SFX: if (dir > 0 && s->sfx < 10u) ++s->sfx; else if (dir < 0 && s->sfx > 0u) --s->sfx; break;
    case PB_SET_RENDERER: s->renderer = (uint8_t)((s->renderer + (dir > 0 ? 1u : 2u)) % 3u); break;
    case PB_SET_FLASH: s->reduced_flash = (uint8_t)(s->reduced_flash ? 0u : 1u); break;
    default: return;
    }
    menu_cue(app, PB_CUE_MENU_MOVE);
}

static void menu_confirm(pb_app *app)
{
    int row = app->menu_row;
    menu_cue(app, PB_CUE_MENU_SELECT);
    switch (app->overlay) {
    case PB_OVERLAY_NONE:
        if (app->screen != PB_SCREEN_ATTRACT) return;
        switch (row) {
        case PB_TITLE_START: pb_app_start_game(app); break;
        case PB_TITLE_BALLS: adjust_setting(app, PB_SET_BALLS, 1); save_settings(app); break;
        case PB_TITLE_SETTINGS: open_overlay(app, PB_OVERLAY_SETTINGS); break;
        case PB_TITLE_HELP: open_overlay(app, PB_OVERLAY_HELP); break;
        case PB_TITLE_SCORES: open_overlay(app, PB_OVERLAY_SCORES); break;
        default: app->quit = true; break;
        }
        break;
    case PB_OVERLAY_PAUSE:
        switch (row) {
        case PB_PAUSE_RESUME: app->overlay = PB_OVERLAY_NONE; break;
        case PB_PAUSE_SETTINGS: open_overlay(app, PB_OVERLAY_SETTINGS); break;
        case PB_PAUSE_HELP: open_overlay(app, PB_OVERLAY_HELP); break;
        case PB_PAUSE_END: enter_attract(app); break;
        default: open_overlay(app, PB_OVERLAY_CONFIRM_QUIT); break;
        }
        break;
    case PB_OVERLAY_SETTINGS:
        if (row == PB_SET_BACK) close_overlay(app);
        else adjust_setting(app, row, 1);
        break;
    case PB_OVERLAY_CONFIRM_QUIT:
        if (row == 1) app->quit = true;
        else close_overlay(app);
        break;
    default:
        close_overlay(app);
        break;
    }
}

static void menu_input(pb_app *app, pb_action a)
{
    int rows = menu_rows(app);
    switch (a) {
    case PB_ACT_UP:
    case PB_ACT_FLIP_LEFT:
        if (app->overlay == PB_OVERLAY_HELP) {
            if (a == PB_ACT_FLIP_LEFT && app->help_page > 0) --app->help_page;
        } else if (rows) {
            app->menu_row = (app->menu_row + rows - 1) % rows;
        }
        menu_cue(app, PB_CUE_MENU_MOVE);
        break;
    case PB_ACT_DOWN:
    case PB_ACT_FLIP_RIGHT:
        if (app->overlay == PB_OVERLAY_HELP) {
            if (a == PB_ACT_FLIP_RIGHT && app->help_page + 1 < PB_HELP_PAGES) ++app->help_page;
        } else if (rows) {
            app->menu_row = (app->menu_row + 1) % rows;
        }
        menu_cue(app, PB_CUE_MENU_MOVE);
        break;
    case PB_ACT_LEFT:
    case PB_ACT_RIGHT:
        if (app->overlay == PB_OVERLAY_HELP) {
            int dir = a == PB_ACT_LEFT ? -1 : 1;
            app->help_page = (app->help_page + PB_HELP_PAGES + dir) % PB_HELP_PAGES;
            menu_cue(app, PB_CUE_MENU_MOVE);
        } else if (app->overlay == PB_OVERLAY_SETTINGS) {
            adjust_setting(app, app->menu_row, a == PB_ACT_LEFT ? -1 : 1);
        } else if (app->overlay == PB_OVERLAY_NONE && app->screen == PB_SCREEN_ATTRACT &&
                   app->menu_row == PB_TITLE_BALLS) {
            adjust_setting(app, PB_SET_BALLS, 1);
            save_settings(app);
        }
        break;
    case PB_ACT_CONFIRM:
    case PB_ACT_LAUNCH:
    case PB_ACT_START:
        if (a == PB_ACT_START && app->overlay == PB_OVERLAY_NONE && app->screen == PB_SCREEN_ATTRACT) {
            pb_app_start_game(app);
            menu_cue(app, PB_CUE_START);
            break;
        }
        menu_confirm(app);
        break;
    case PB_ACT_BACK:
    case PB_ACT_PAUSE:
        if (app->overlay != PB_OVERLAY_NONE) close_overlay(app);
        break;
    case PB_ACT_HELP:
        if (app->overlay == PB_OVERLAY_HELP) close_overlay(app);
        else open_overlay(app, PB_OVERLAY_HELP);
        break;
    case PB_ACT_SETTINGS:
        if (app->overlay == PB_OVERLAY_SETTINGS) close_overlay(app);
        else open_overlay(app, PB_OVERLAY_SETTINGS);
        break;
    case PB_ACT_SCORES:
        if (app->overlay == PB_OVERLAY_SCORES) close_overlay(app);
        else open_overlay(app, PB_OVERLAY_SCORES);
        break;
    case PB_ACT_QUIT:
        if (app->screen == PB_SCREEN_ATTRACT && app->overlay == PB_OVERLAY_NONE) app->quit = true;
        else if (app->overlay != PB_OVERLAY_CONFIRM_QUIT) open_overlay(app, PB_OVERLAY_CONFIRM_QUIT);
        else app->quit = true;
        break;
    default:
        break;
    }
}

/* ---- initials ----------------------------------------------------------- */

static bool next_initials(pb_app *app)
{
    unsigned i;
    for (i = 0; i < app->last_game.player_count; ++i) {
        int rank;
        if (!app->initials_pending[i]) continue;
        app->initials_pending[i] = false;
        rank = kilix_score_table_rank(&app->scores, app->last_game.players[i].score);
        if (rank < 0) continue;
        app->initials_player = i;
        app->initials_rank = rank;
        kilix_initials_init(&app->initials, 3);
        app->screen = PB_SCREEN_INITIALS;
        app->screen_time = 0.0;
        return true;
    }
    return false;
}

static void finish_initials(pb_app *app)
{
    const char *name = kilix_initials_name(&app->initials);
    (void)kilix_score_table_insert(&app->scores, name && *name ? name : "KLX",
                                   app->last_game.players[app->initials_player].score,
                                   app->last_game.config.balls_per_game, 0);
    save_scores(app);
    menu_cue(app, PB_CUE_EXTRA_BALL);
    if (!next_initials(app)) enter_attract(app);
}

static void initials_input(pb_app *app, pb_action a)
{
    kilix_initials *in = &app->initials;
    switch (a) {
    case PB_ACT_FLIP_LEFT:
    case PB_ACT_UP:
    case PB_ACT_LEFT:
        kilix_initials_cycle(in, a == PB_ACT_UP ? 1 : -1);
        menu_cue(app, PB_CUE_MENU_MOVE);
        break;
    case PB_ACT_FLIP_RIGHT:
    case PB_ACT_DOWN:
    case PB_ACT_RIGHT:
        kilix_initials_cycle(in, a == PB_ACT_DOWN ? -1 : 1);
        menu_cue(app, PB_CUE_MENU_MOVE);
        break;
    case PB_ACT_CONFIRM:
    case PB_ACT_START:
    case PB_ACT_LAUNCH:
    case PB_ACT_PLUNGER:
        kilix_initials_next(in);
        menu_cue(app, PB_CUE_MENU_SELECT);
        if (in->done) finish_initials(app);
        break;
    case PB_ACT_BACK:
        kilix_initials_back(in);
        menu_cue(app, PB_CUE_MENU_MOVE);
        break;
    default:
        break;
    }
}

void pb_app_text(pb_app *app, uint32_t codepoint)
{
    if (app->screen != PB_SCREEN_INITIALS) return;
    if (kilix_initials_type(&app->initials, codepoint)) {
        menu_cue(app, PB_CUE_MENU_SELECT);
        if (app->initials.done) finish_initials(app);
    }
}

/* ---- actions ------------------------------------------------------------ */

void pb_app_action(pb_app *app, pb_action a, bool down)
{
    if (a >= PB_ACT_COUNT) return;
    if (down && !app->held[a]) app->pressed[a] = true;
    app->held[a] = down;
    if (!down) return;

    if (app->screen == PB_SCREEN_INITIALS) {
        initials_input(app, a);
        return;
    }
    if (app->overlay != PB_OVERLAY_NONE || app->screen == PB_SCREEN_ATTRACT) {
        menu_input(app, a);
        return;
    }
    /* In play. */
    switch (a) {
    case PB_ACT_PAUSE:
    case PB_ACT_BACK:
        open_overlay(app, PB_OVERLAY_PAUSE);
        app->overlay_return = PB_OVERLAY_NONE;
        memset(app->held, 0, sizeof(app->held));
        break;
    case PB_ACT_HELP:
        open_overlay(app, PB_OVERLAY_PAUSE);
        app->overlay_return = PB_OVERLAY_NONE;
        open_overlay(app, PB_OVERLAY_HELP);
        memset(app->held, 0, sizeof(app->held));
        break;
    case PB_ACT_SETTINGS:
        open_overlay(app, PB_OVERLAY_PAUSE);
        app->overlay_return = PB_OVERLAY_NONE;
        open_overlay(app, PB_OVERLAY_SETTINGS);
        memset(app->held, 0, sizeof(app->held));
        break;
    case PB_ACT_QUIT:
        open_overlay(app, PB_OVERLAY_PAUSE);
        app->overlay_return = PB_OVERLAY_NONE;
        open_overlay(app, PB_OVERLAY_CONFIRM_QUIT);
        memset(app->held, 0, sizeof(app->held));
        break;
    default:
        break;
    }
}

/* ---- tick --------------------------------------------------------------- */

static void game_over(pb_app *app)
{
    unsigned i;
    app->last_game = app->game;
    for (i = 0; i < PB_MAX_PLAYERS; ++i) app->initials_pending[i] = i < app->game.player_count;
    if (!next_initials(app)) enter_attract(app);
}

void pb_app_tick(pb_app *app)
{
    pb_input in;
    double dt = PB_TICK_DT;
    memset(&in, 0, sizeof(in));
    app->time += dt;
    app->screen_time += dt;

    if (app->screen == PB_SCREEN_ATTRACT) {
        app->attract_time += dt;
        if (app->attract_time >= ATTRACT_PAGE_SECONDS) {
            app->attract_time = 0.0;
            app->attract_page = (app->attract_page + 1u) % PB_ATTRACT_PAGE_COUNT;
        }
        if (app->demo_running) {
            if (app->game.phase == PB_PHASE_OVER || app->game.phase == PB_PHASE_IDLE) start_demo(app);
            pb_autoplayer_input(&app->demo_bot, &app->game, &in);
            pb_game_tick(&app->game, &in);
            app->game.cue_count = 0;     /* the demo plays silently */
            app->game.message_count = 0;
        }
        memset(app->pressed, 0, sizeof(app->pressed));
        return;
    }
    if (app->screen == PB_SCREEN_INITIALS) {
        memset(app->pressed, 0, sizeof(app->pressed));
        return;
    }
    /* PB_SCREEN_GAME */
    if (app->overlay != PB_OVERLAY_NONE) {
        memset(app->pressed, 0, sizeof(app->pressed));
        return;   /* paused: the world stands still */
    }
    in.flip_left = app->held[PB_ACT_FLIP_LEFT];
    in.flip_right = app->held[PB_ACT_FLIP_RIGHT];
    in.plunger = app->held[PB_ACT_PLUNGER];
    in.launch = app->pressed[PB_ACT_LAUNCH] || app->pressed[PB_ACT_CONFIRM];
    in.start = app->pressed[PB_ACT_START] && app->game.phase == PB_PHASE_PLAY;
    if (app->pressed[PB_ACT_NUDGE_LEFT]) in.nudge = 1;
    else if (app->pressed[PB_ACT_NUDGE_RIGHT]) in.nudge = 2;
    else if (app->pressed[PB_ACT_NUDGE_UP]) in.nudge = 3;
    memset(app->pressed, 0, sizeof(app->pressed));
    pb_game_tick(&app->game, &in);
    if (app->game.phase == PB_PHASE_OVER && app->game.message_count == 0) game_over(app);
}

void pb_app_render(pb_app *app, pb_renderer *renderer, sr_canvas *canvas)
{
    pb_ui_render(app, renderer, canvas);
}
