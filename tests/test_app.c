/* App-level tests: settings and high-score persistence, menus, the
 * game-over to initials flow, input routing (including terminals without
 * key releases), sound synthesis determinism, music generator sanity,
 * rendering every screen, and the selftest's replay determinism. */
#define _POSIX_C_SOURCE 200809L
#include "pb_app.h"
#include "pb_audio.h"
#include "pb_input.h"
#include "pb_selftest.h"
#include "pb_session.h"
#include "pb_sfx.h"
#include "pb_ui.h"
#include "test_util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/joystick.h>
#endif

static pb_app app;

static void press(pb_action a)
{
    pb_app_action(&app, a, true);
    pb_app_action(&app, a, false);
}

static void ticks(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) {
        pb_cue_event c;
        pb_app_tick(&app);
        while (pb_game_pop_cue(&app.game, &c)) {
        }
    }
}

static void test_settings_roundtrip(void)
{
    pb_settings s, d;
    uint8_t buf[64];
    size_t n = 0;
    pb_settings_default(&s);
    s.balls = 5;
    s.difficulty = PB_DIFF_HARD;
    s.tilt = 2;
    s.master = 3;
    s.music = 0;
    s.sfx = 10;
    s.renderer = PB_RENDERER_SCALAR;
    s.reduced_flash = 1;
    CHECK(pb_settings_encode(&s, buf, sizeof(buf), &n));
    CHECK(pb_settings_decode(buf, n, &d));
    CHECK(memcmp(&s, &d, sizeof(s)) == 0);
    /* corrupt or truncated data is refused */
    buf[0] ^= 0xffu;
    CHECK(!pb_settings_decode(buf, n, &d));
    buf[0] ^= 0xffu;
    CHECK(!pb_settings_decode(buf, n - 1u, &d));
    /* out-of-range fields are refused or clamped, never trusted */
    buf[n - 1u] = 200;
    if (pb_settings_decode(buf, n, &d)) CHECK(d.reduced_flash <= 1u);
}

static char tmpdir[256];

static void cleanup_dir(const char *dir)
{
    static const char *const names[] = {"settings.kxps", "scores.kxhs", "settings.kxps.tmp", "scores.kxhs.tmp"};
    char path[512];
    unsigned i;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        (void)unlink(path);
    }
    (void)rmdir(dir);
}

static void test_persistence_files(void)
{
    kilixstate_store store;
    pb_settings s, d;
    kilix_score_table t, u;
    snprintf(tmpdir, sizeof(tmpdir), "%s/pbtest-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    CHECK(mkdtemp(tmpdir) != NULL);

    pb_settings_default(&s);
    s.music = 2;
    CHECK(pb_persist_open(&store, tmpdir, "settings.kxps", 64) == KILIXSTATE_OK);
    CHECK(pb_persist_save_settings(&store, &s));
    kilixstate_store_close(&store);
    CHECK(pb_persist_open(&store, tmpdir, "settings.kxps", 64) == KILIXSTATE_OK);
    CHECK(pb_persist_load_settings(&store, &d));
    CHECK_EQ_U(d.music, 2u);
    kilixstate_store_close(&store);

    pb_scores_default(&t);
    CHECK(kilix_score_table_insert(&t, "ZED", 99000000u, 3, 0) == 0);
    CHECK(pb_persist_open(&store, tmpdir, "scores.kxhs", 4096) == KILIXSTATE_OK);
    CHECK(kilix_score_table_save(&store, &t) == KILIXSTATE_OK);
    kilixstate_store_close(&store);
    CHECK(pb_persist_open(&store, tmpdir, "scores.kxhs", 4096) == KILIXSTATE_OK);
    CHECK(kilix_score_table_load(&store, &u) == KILIXSTATE_OK);
    CHECK_EQ_U(u.count, t.count);
    CHECK(strcmp(u.entries[0].name, "ZED") == 0);
    CHECK(u.entries[0].score == 99000000u);
    kilixstate_store_close(&store);
    cleanup_dir(tmpdir);
}

static void test_default_scores(void)
{
    kilix_score_table t;
    unsigned i;
    pb_scores_default(&t);
    CHECK_EQ_U(t.count, 8u);
    for (i = 1; i < t.count; ++i) CHECK(t.entries[i - 1].score >= t.entries[i].score);
}

static void test_menus(void)
{
    pb_app_init(&app, NULL, NULL, NULL, NULL, 1u);
    CHECK_EQ_U(app.screen, PB_SCREEN_ATTRACT);
    ticks(240);
    /* title: down to BALLS, toggle to 5 */
    press(PB_ACT_DOWN);
    CHECK_EQ_U(app.menu_row, PB_TITLE_BALLS);
    press(PB_ACT_RIGHT);
    CHECK_EQ_U(app.settings.balls, 5u);
    press(PB_ACT_RIGHT);
    CHECK_EQ_U(app.settings.balls, 3u);
    /* open settings, change music volume, back out */
    press(PB_ACT_SETTINGS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_SETTINGS);
    while (app.menu_row != PB_SET_MUSIC) press(PB_ACT_DOWN);
    {
        unsigned before = app.settings.music;
        press(PB_ACT_LEFT);
        CHECK_EQ_U(app.settings.music, before - 1u);
    }
    press(PB_ACT_BACK);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_NONE);
    /* help pages wrap */
    press(PB_ACT_HELP);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_HELP);
    press(PB_ACT_RIGHT);
    press(PB_ACT_RIGHT);
    press(PB_ACT_RIGHT);
    CHECK_EQ_U(app.help_page, 0u);
    press(PB_ACT_BACK);
    /* start a game */
    press(PB_ACT_START);
    ticks(2);
    CHECK_EQ_U(app.screen, PB_SCREEN_GAME);
    CHECK_EQ_U(app.game.phase, PB_PHASE_PLAY);
    /* pause freezes the world */
    press(PB_ACT_PAUSE);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    {
        uint64_t h = pb_game_hash(&app.game);
        ticks(240);
        CHECK(h == pb_game_hash(&app.game));
    }
    press(PB_ACT_CONFIRM);   /* RESUME */
    CHECK_EQ_U(app.overlay, PB_OVERLAY_NONE);
    /* quit asks first */
    press(PB_ACT_QUIT);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_CONFIRM_QUIT);
    CHECK(!pb_app_should_quit(&app));
    press(PB_ACT_BACK);
    CHECK(!pb_app_should_quit(&app));
}

static unsigned saved_scores;
static bool save_scores_hook(void *user, const kilix_score_table *t)
{
    (void)user;
    (void)t;
    ++saved_scores;
    return true;
}

static void test_game_over_initials(void)
{
    pb_app_storage storage = {NULL, NULL, save_scores_hook};
    unsigned t;
    pb_app_init(&app, NULL, NULL, NULL, &storage, 2u);
    pb_app_start_game(&app);
    app.game.players[0].score = 50000000u;   /* a table-topping score */
    for (t = 0; t < 240u * 60u * 10u && app.screen == PB_SCREEN_GAME; ++t) {
        if (app.game.ball_in_shooter && !app.game.ball_launched && t % 240u == 100u) press(PB_ACT_LAUNCH);
        app.game.ball_save_timer = 0.0;
        ticks(1);
    }
    CHECK_EQ_U(app.screen, PB_SCREEN_INITIALS);
    CHECK_EQ_U(app.initials_rank, 0u);
    {
        pb_input_router keys;
        pb_input_router_init(&keys, false);
        pb_input_key(&keys, &app, 'c', 'c', KITTYKB_MOD_CTRL, PB_KEY_PRESS);
        CHECK(!pb_app_should_quit(&app));
        pb_input_key(&keys, &app, 'c', 'c', 0, PB_KEY_PRESS);
        pb_input_router_close(&keys);
    }
    pb_app_text(&app, 'E');
    press(PB_ACT_FLIP_LEFT);       /* cycle the third letter */
    press(PB_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, PB_SCREEN_ATTRACT);
    CHECK_EQ_U(saved_scores, 1u);
    CHECK(strncmp(app.scores.entries[0].name, "CE", 2) == 0);
    CHECK(app.scores.entries[0].score >= 50000000u);
}

#ifdef __linux__
/* Feed the same connection snapshots and input changes as a Linux joystick. */
static void pad_report(int fd, uint8_t type, uint8_t control, int16_t value)
{
    const struct js_event report = {0, value, type, control};
    CHECK(write(fd, &report, sizeof report) == (ssize_t)sizeof report);
}

static void test_pad_connection(void)
{
    static pb_input_router r;
    int fd[2];
    if (pipe(fd) != 0) {
        CHECK(false);
        return;
    }
    pb_app_init(&app, NULL, NULL, NULL, NULL, 17u);
    pb_app_start_game(&app);
    pb_input_router_init(&r, false);
    CHECK(kittyin_gamepads_set_directory(&r.pads, "/nonexistent-test-pads"));
    CHECK(kittyin_gamepads_attach_fd(&r.pads, 0, fd[0], "test controller", 8, 12));
    pad_report(fd[1], JS_EVENT_BUTTON | JS_EVENT_INIT, 0, 1);
    pad_report(fd[1], JS_EVENT_AXIS | JS_EVENT_INIT, 2, -32767);
    pb_input_step(&r, &app, 0.01, 0);
    CHECK(!app.held[PB_ACT_PLUNGER] && !app.held[PB_ACT_FLIP_LEFT]);
    pad_report(fd[1], JS_EVENT_AXIS, 2, 32767);
    pad_report(fd[1], JS_EVENT_BUTTON, 4, 1);
    pb_input_step(&r, &app, 0.01, 10);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);
    pad_report(fd[1], JS_EVENT_AXIS, 2, -32767);
    pb_input_step(&r, &app, 0.01, 20);
    CHECK(app.held[PB_ACT_FLIP_LEFT]); /* bumper still down */
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pad_report(fd[1], JS_EVENT_BUTTON, 4, 0);
    pb_input_step(&r, &app, 0.01, 30);
    CHECK_EQ_U(r.holders[PB_ACT_FLIP_LEFT], 0);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_RELEASE);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    pad_report(fd[1], JS_EVENT_BUTTON, 5, 1);
    pad_report(fd[1], JS_EVENT_BUTTON, 0, 1);
    pb_input_step(&r, &app, 0.01, 40);
    CHECK(app.held[PB_ACT_FLIP_RIGHT] && app.held[PB_ACT_PLUNGER]);
    pb_input_key(&r, &app, '/', '/', 0, PB_KEY_PRESS);
    close(fd[1]);
    pb_input_step(&r, &app, 0.01, 50);
    CHECK(app.held[PB_ACT_FLIP_RIGHT] && !app.held[PB_ACT_PLUNGER]);
    pb_input_key(&r, &app, '/', '/', 0, PB_KEY_RELEASE);
    CHECK(!app.held[PB_ACT_FLIP_RIGHT]);
    pb_input_router_close(&r);
}
#endif

static void test_input_router(void)
{
    static pb_input_router r;
    pb_app_init(&app, NULL, NULL, NULL, NULL, 3u);
    pb_app_start_game(&app);
    /* modern terminal: press holds, release lets go */
    pb_input_router_init(&r, false);
    pb_input_key(&r, &app, KITTYKB_KEY_LEFT_SHIFT, 0, 0, PB_KEY_PRESS);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);
    pb_input_key(&r, &app, 'z', 'z', 0, PB_KEY_PRESS);   /* second key, same flipper */
    pb_input_key(&r, &app, KITTYKB_KEY_LEFT_SHIFT, 0, 0, PB_KEY_RELEASE);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);                   /* z still down */
    pb_input_key(&r, &app, 'z', 'z', 0, PB_KEY_RELEASE);
    CHECK(!app.held[PB_ACT_FLIP_LEFT]);
    pb_input_key(&r, &app, ' ', ' ', 0, PB_KEY_PRESS);
    CHECK(app.held[PB_ACT_PLUNGER]);
    pb_input_key(&r, &app, ' ', ' ', 0, PB_KEY_RELEASE);
    CHECK(!app.held[PB_ACT_PLUNGER]);
    /* a flipper held into the pause menu releases cleanly */
    pb_input_key(&r, &app, '/', '/', 0, PB_KEY_PRESS);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pb_input_key(&r, &app, '/', '/', 0, PB_KEY_RELEASE);
    CHECK(!app.held[PB_ACT_FLIP_RIGHT]);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_RELEASE);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);   /* back out */
    CHECK_EQ_U(app.overlay, PB_OVERLAY_NONE);
    pb_input_router_close(&r);

    /* legacy terminal: no releases, flips become timed pulses */
    pb_input_router_init(&r, true);
    pb_input_key(&r, &app, 'z', 'z', 0, PB_KEY_PRESS);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);
    pb_input_step(&r, &app, 0.1, 0);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);
    pb_input_key(&r, &app, 'z', 'z', 0, PB_KEY_REPEAT);   /* auto-repeat extends */
    pb_input_step(&r, &app, 0.15, 0);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);
    pb_input_step(&r, &app, 0.2, 0);
    CHECK(!app.held[PB_ACT_FLIP_LEFT]);
    pb_input_router_close(&r);

    /* Expiring a timed key cannot release a held mouse button. */
    pb_input_router_init(&r, true);
    CHECK(kittyin_gamepads_set_directory(&r.pads, "/nonexistent-test-pads"));
    pb_input_mouse(&r, &app, 1, true);
    pb_input_mouse(&r, &app, 1, true);
    pb_input_key(&r, &app, 'z', 'z', 0, PB_KEY_PRESS);
    pb_input_step(&r, &app, 1.0, 1000);
    CHECK(app.held[PB_ACT_FLIP_LEFT]);
    CHECK_EQ_U(r.holders[PB_ACT_FLIP_LEFT], 1);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_REPEAT);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pb_input_key(&r, &app, KITTYKB_KEY_ENTER, 0, 0, PB_KEY_REPEAT);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pb_input_mouse(&r, &app, 1, false);
    CHECK_EQ_U(r.holders[PB_ACT_FLIP_LEFT], 0);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_NONE);
    pb_input_router_close(&r);

    /* A repeat left over from a previous screen must not confirm Quit. */
    pb_input_router_init(&r, true);
    pb_input_key(&r, &app, 'q', 0, 0, PB_KEY_PRESS);
    pb_input_key(&r, &app, 'q', 0, 0, PB_KEY_REPEAT);
    CHECK(!pb_app_should_quit(&app));
    CHECK_EQ_U(app.overlay, PB_OVERLAY_CONFIRM_QUIT);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_NONE);
    pb_input_router_close(&r);

    /* mouse buttons flip in play */
    pb_input_router_init(&r, false);
    pb_input_mouse(&r, &app, 3, true);
    CHECK(app.held[PB_ACT_FLIP_RIGHT]);
    pb_input_mouse(&r, &app, 3, false);
    CHECK(!app.held[PB_ACT_FLIP_RIGHT]);
    pb_input_router_close(&r);

    /* Ctrl+C leaves a held flipper and the active game alone. */
    pb_input_router_init(&r, false);
    pb_input_key(&r, &app, 'c', 'c', 0, PB_KEY_PRESS);
    CHECK(!pb_app_should_quit(&app));
    pb_input_key(&r, &app, 'z', 'z', 0, PB_KEY_PRESS);
    pb_input_key(&r, &app, 'c', 0, KITTYKB_MOD_CTRL, PB_KEY_PRESS);
    CHECK(!pb_app_should_quit(&app) && app.held[PB_ACT_FLIP_LEFT]);
    pb_input_key(&r, &app, 'z', 0, 0, PB_KEY_RELEASE);
    CHECK(!app.held[PB_ACT_FLIP_LEFT]);
    pb_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0, PB_KEY_PRESS);
    CHECK_EQ_U(app.overlay, PB_OVERLAY_PAUSE);
    pb_input_key(&r, &app, 'C', 0, KITTYKB_MOD_CTRL, PB_KEY_PRESS);
    CHECK(!pb_app_should_quit(&app) && app.overlay == PB_OVERLAY_PAUSE);
    pb_input_router_close(&r);
    pb_app_init(&app, NULL, NULL, NULL, NULL, 3u);
    pb_input_router_init(&r, true);
    pb_input_key(&r, &app, 0x03u, 0, 0, PB_KEY_PRESS);   /* legacy C0 byte */
    CHECK(!pb_app_should_quit(&app));
    pb_input_router_close(&r);
}

static void test_sfx(void)
{
    static int16_t a[PB_SFX_MAX_FRAMES], b[PB_SFX_MAX_FRAMES];
    unsigned cue;
    for (cue = 0; cue < PB_CUE_COUNT; ++cue) {
        size_t n = pb_sfx_render(cue, a, PB_SFX_MAX_FRAMES), m, i;
        int peak = 0;
        CHECK(pb_sfx_name(cue) != NULL);
        CHECK(n > 0u);
        m = pb_sfx_render(cue, b, PB_SFX_MAX_FRAMES);
        CHECK(n == m && memcmp(a, b, n * sizeof(a[0])) == 0);
        for (i = 0; i < n; ++i) peak = abs(a[i]) > peak ? abs(a[i]) : peak;
        if (peak <= 1500) printf("  quiet cue %s peak %d\n", pb_sfx_name(cue), peak);
        CHECK(peak > 1500);          /* audible */
        CHECK(abs(a[n - 1u]) < 600);  /* no click at the end */
    }
    CHECK(fabs(pb_sin01(0.25) - 1.0) < 1e-9);
    CHECK(fabs(pb_sin01(0.125) - sqrt(0.5)) < 1e-9);
}

static void test_music(void)
{
    static float buf[44100];
    static pb_music m;
    unsigned scene;
    for (scene = PB_MUSIC_ATTRACT; scene < PB_MUSIC_SCENES; ++scene) {
        size_t i;
        double energy = 0.0, peak = 0.0;
        pb_music_init(&m);
        atomic_store(&m.gain_milli, 1000u);
        pb_music_request(&m, (pb_music_scene)scene);
        memset(buf, 0, sizeof(buf));
        pb_music_render(&m, buf, 44100, 44100);   /* fade in */
        memset(buf, 0, sizeof(buf));
        pb_music_render(&m, buf, 44100, 44100);
        for (i = 0; i < 44100u; ++i) {
            CHECK(isfinite(buf[i]) ? 1 : 0);
            energy += (double)buf[i] * buf[i];
            if (fabs(buf[i]) > peak) peak = fabs(buf[i]);
        }
        CHECK(energy / 44100.0 > 1e-4);
        CHECK(peak < 1.0);
    }
    /* silence really is silent */
    pb_music_init(&m);
    memset(buf, 0, sizeof(buf));
    pb_music_render(&m, buf, 4410, 44100);
    CHECK(buf[100] == 0.0f && buf[4000] == 0.0f);
}

static void test_render_all_screens(void)
{
    static const int sizes[][2] = {{1600, 1000}, {720, 1280}, {640, 400}, {2560, 1080}, {320, 200}};
    pb_renderer renderer;
    unsigned s, k;
    pb_app_init(&app, NULL, NULL, NULL, NULL, 4u);
    pb_renderer_init(&renderer, NULL);
    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
        sr_canvas c = {0};
        CHECK(sr_canvas_init(&c, sizes[s][0], sizes[s][1]));
        for (k = 0; k < 7u; ++k) {
            size_t i, lit = 0;
            pb_app_init(&app, NULL, NULL, NULL, NULL, 4u);
            if (k >= 1u) pb_app_start_game(&app);
            ticks(240);
            if (k == 2u) press(PB_ACT_PAUSE);
            if (k == 3u) press(PB_ACT_HELP);
            if (k == 4u) press(PB_ACT_SETTINGS);
            if (k == 5u) press(PB_ACT_QUIT);
            if (k == 6u) pb_game_debug(&app.game, PB_DEBUG_MULTIBALL, 0);
            ticks(2);
            pb_app_render(&app, &renderer, &c);
            for (i = 0; i < (size_t)c.w * (size_t)c.h; i += 97u)
                if ((c.px[i] & 0xffffffu) > 0x101010u) ++lit;
            if (lit <= (size_t)c.w * (size_t)c.h / 97u / 20u) printf("  dark frame %dx%d screen %u: %zu\n", c.w, c.h, k, lit);
            CHECK(lit > (size_t)c.w * (size_t)c.h / 97u / 20u);
        }
        sr_canvas_free(&c);
    }
    pb_renderer_free(&renderer);
}

static void test_selftest_determinism(void)
{
    pb_selftest_report r;
    CHECK(pb_selftest_run(3, 7u, 3, &r, NULL));
    CHECK(r.deterministic);
    CHECK_EQ_U(r.failures, 0u);
    CHECK(r.score_median > 0.0);
}

int main(void)
{
    RUN(test_settings_roundtrip);
    RUN(test_persistence_files);
    RUN(test_default_scores);
    RUN(test_menus);
    RUN(test_game_over_initials);
#ifdef __linux__
    RUN(test_pad_connection);
#endif
    RUN(test_input_router);
    RUN(test_sfx);
    RUN(test_music);
    RUN(test_render_all_screens);
    RUN(test_selftest_determinism);
    return test_summary("app");
}
