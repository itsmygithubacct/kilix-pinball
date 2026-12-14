#include "pb_scenes.h"
#include "pb_app.h"
#include "pb_png.h"
#include "pb_ui.h"

#include <stdlib.h>
#include <string.h>

typedef struct scene {
    const char *name;
    const char *description;
    int width, height;
} scene;

static const scene scenes[] = {
    {"title", "attract mode: title menu over the demo table", 1600, 1000},
    {"play", "a ball in play mid-game", 1600, 1000},
    {"plunge", "ball waiting in the shooter lane, skill shot lit", 1600, 1000},
    {"ramp", "a ball climbing the lit Forge Ramp", 1600, 1000},
    {"mission", "RAMP RUN mission running", 1600, 1000},
    {"multiball", "forge multiball with jackpots lit", 1600, 1000},
    {"jackpot", "jackpot DMD animation and light show", 1600, 1000},
    {"wizard", "CORE OVERLOAD wizard mode", 1600, 1000},
    {"bonus", "end-of-ball bonus count", 1600, 1000},
    {"tilt", "tilted game", 1600, 1000},
    {"pause", "pause menu", 1600, 1000},
    {"help", "help: rules page", 1600, 1000},
    {"settings", "settings menu", 1600, 1000},
    {"scores", "high score table", 1600, 1000},
    {"initials", "entering initials for a new high score", 1600, 1000},
    {"portrait", "ball in play on a tall narrow window", 720, 1280},
    {"small", "ball in play on a small terminal", 800, 500},
    {"wide", "ball in play on a very wide window", 2560, 1080},
};

unsigned pb_scene_count(void)
{
    return (unsigned)(sizeof(scenes) / sizeof(scenes[0]));
}

const char *pb_scene_name(unsigned i)
{
    return i < pb_scene_count() ? scenes[i].name : NULL;
}

const char *pb_scene_description(unsigned i)
{
    return i < pb_scene_count() ? scenes[i].description : NULL;
}

static void run_ticks(pb_app *app, pb_autoplayer *bot, unsigned ticks)
{
    unsigned t;
    for (t = 0; t < ticks; ++t) {
        pb_input in;
        if (bot && app->screen == PB_SCREEN_GAME && app->overlay == PB_OVERLAY_NONE) {
            pb_autoplayer_input(bot, &app->game, &in);
            pb_app_action(app, PB_ACT_FLIP_LEFT, in.flip_left);
            pb_app_action(app, PB_ACT_FLIP_RIGHT, in.flip_right);
            pb_app_action(app, PB_ACT_PLUNGER, in.plunger);
        }
        pb_app_tick(app);
    }
}

/* Plays until a ball is free on the upper playfield, for a lively frame. */
static void play_until_busy(pb_app *app, pb_autoplayer *bot, unsigned min_ticks)
{
    unsigned t;
    run_ticks(app, bot, min_ticks);
    for (t = 0; t < 240u * 30u; ++t) {
        unsigned i;
        bool busy = false;
        for (i = 0; i < PB_MAX_BALLS; ++i) {
            const pb_ball *b = &app->game.world.balls[i];
            if (b->active && b->state == PB_BALL_FREE && b->p.y < 700.0 && b->p.x < 470.0) busy = true;
        }
        if (busy && pb_game_message(&app->game) == NULL) break;
        run_ticks(app, bot, 1);
    }
}

bool pb_scene_render(const char *name, const char *output, int width, int height, FILE *log)
{
    static pb_app app;
    pb_art art;
    pb_renderer renderer;
    pb_autoplayer bot;
    sr_canvas canvas = {0};
    const scene *sc = NULL;
    unsigned i;
    bool ok;
    size_t len;
    for (i = 0; i < pb_scene_count(); ++i)
        if (strcmp(scenes[i].name, name) == 0) sc = &scenes[i];
    if (!sc) {
        if (log) fprintf(log, "unknown scene '%s' (try --list-scenes)\n", name);
        return false;
    }
    if (width <= 0) width = sc->width;
    if (height <= 0) height = sc->height;
    (void)pb_art_load(&art);
    pb_app_init(&app, NULL, NULL, &art, NULL, 20261201u);
    pb_autoplayer_init(&bot, 99u, 0.85);

    if (strcmp(name, "title") == 0) {
        run_ticks(&app, NULL, 240u * 7u);
    } else if (strcmp(name, "scores") == 0) {
        pb_app_action(&app, PB_ACT_SCORES, true);
        pb_app_action(&app, PB_ACT_SCORES, false);
        run_ticks(&app, NULL, 240u);
    } else if (strcmp(name, "initials") == 0) {
        pb_app_start_game(&app);
        app.game.players[0].score = 15500000u;
        app.last_game = app.game;
        app.last_game.player_count = 1;
        app.screen = PB_SCREEN_INITIALS;
        kilix_initials_init(&app.initials, 3);
        (void)kilix_initials_type(&app.initials, 'K');
        (void)kilix_initials_type(&app.initials, 'I');
        app.initials_rank = kilix_score_table_rank(&app.scores, 15500000u);
        run_ticks(&app, NULL, 30u);
    } else {
        pb_app_start_game(&app);
        if (strcmp(name, "plunge") == 0) {
            run_ticks(&app, NULL, 240u * 3u);
        } else if (strcmp(name, "mission") == 0) {
            play_until_busy(&app, &bot, 240u * 6u);
            pb_game_debug(&app.game, PB_DEBUG_MISSION, PB_MISSION_RAMPS);
            app.game.message_count = 0;
            app.game.mission_progress = 1;
            play_until_busy(&app, &bot, 240u * 2u);
        } else if (strcmp(name, "multiball") == 0) {
            play_until_busy(&app, &bot, 240u * 6u);
            pb_game_debug(&app.game, PB_DEBUG_MULTIBALL, 0);
            run_ticks(&app, &bot, 240u * 5u);
            app.game.message_count = 0;
        } else if (strcmp(name, "jackpot") == 0) {
            play_until_busy(&app, &bot, 240u * 6u);
            pb_game_debug(&app.game, PB_DEBUG_MULTIBALL, 0);
            run_ticks(&app, &bot, 240u * 4u);
            app.game.message_count = 0;
            app.game.players[0].score += app.game.jackpot_value;
            {
                pb_message *m = &app.game.messages[0];
                memset(m, 0, sizeof(*m));
                strcpy(m->top, "JACKPOT");
                strcpy(m->bottom, "250,000");
                m->style = PB_MSG_JACKPOT;
                m->duration = 2.0f;
                m->time = 1.3f;
                app.game.message_count = 1;
            }
            app.game.show = 1;
            app.game.show_timer = 1.0;
            app.game.flash = 0.25;
            app.game.flash_color = 0xffd34au;
        } else if (strcmp(name, "wizard") == 0) {
            play_until_busy(&app, &bot, 240u * 6u);
            pb_game_debug(&app.game, PB_DEBUG_WIZARD, 0);
            run_ticks(&app, &bot, 240u * 5u);
            app.game.message_count = 0;
        } else if (strcmp(name, "bonus") == 0) {
            unsigned t;
            for (t = 0; t < 240u * 600u && app.game.phase != PB_PHASE_BONUS; ++t) run_ticks(&app, &bot, 1);
            run_ticks(&app, NULL, 240u * 3u);
        } else if (strcmp(name, "tilt") == 0) {
            play_until_busy(&app, &bot, 240u * 6u);
            pb_game_debug(&app.game, PB_DEBUG_TILT, 0);
            pb_app_action(&app, PB_ACT_NUDGE_LEFT, true);
            run_ticks(&app, NULL, 120u);
        } else {
            play_until_busy(&app, &bot, 240u * 8u);
        }
        if (strcmp(name, "pause") == 0) {
            pb_app_action(&app, PB_ACT_PAUSE, true);
        } else if (strcmp(name, "help") == 0) {
            pb_app_action(&app, PB_ACT_HELP, true);
            pb_app_action(&app, PB_ACT_RIGHT, true);
        } else if (strcmp(name, "settings") == 0) {
            pb_app_action(&app, PB_ACT_SETTINGS, true);
            pb_app_action(&app, PB_ACT_DOWN, true);
        }
        run_ticks(&app, NULL, 2u);
        if (strcmp(name, "ramp") == 0) {
            pb_world *world = &app.game.world;
            pb_game_debug(&app.game, PB_DEBUG_MISSION, PB_MISSION_RAMPS);
            app.game.message_count = 0;
            app.time = 12.05;  /* Lit phase of the mission arrows. */
            for (i = 0; i < PB_MAX_BALLS; ++i) {
                pb_ball *ball = &world->balls[i];
                if (!ball->active) continue;
                ball->p = world->ramp_path[2];
                ball->layer = PB_LAYER_RAMP;
                ball->v = kilix_v2(0, -450);
                break;
            }
        }
    }

    pb_renderer_init(&renderer, &art);
    ok = sr_canvas_init(&canvas, width, height);
    if (ok) {
        pb_app_render(&app, &renderer, &canvas);
        len = strlen(output);
        if (len > 4 && strcmp(output + len - 4, ".ppm") == 0) ok = sr_write_ppm(&canvas, output);
        else ok = pb_png_write(&canvas, output);
        if (!ok && log) fprintf(log, "could not write %s\n", output);
    }
    sr_canvas_free(&canvas);
    pb_renderer_free(&renderer);
    pb_art_free(&art);
    return ok;
}
