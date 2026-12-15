#include "pb_terminal.h"
#include "pb_input.h"

#include "kilix_game_runtime.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct term_state {
    pb_session *session;
    pb_input_router router;
    uint8_t *rgba;
    size_t rgba_size;
    double clock;
    bool started;
} term_state;

static bool term_start(kilix_game_host *host, void *user)
{
    term_state *t = user;
    kittyts_session *ts = kilix_game_host_terminal(host);
    pb_input_router_init(&t->router, !kittyts_has_release_events(ts));
    t->started = true;
    return pb_session_resize(t->session, kittyts_width(ts), kittyts_height(ts));
}

static void term_event(kilix_game_host *host, void *user, const kittyin_event *e)
{
    term_state *t = user;
    (void)host;
    if (e->kind == KITTYIN_EVENT_KEY) {
        const kittykb_event *k = &e->data.key;
        pb_key_action phase = k->action == KITTYKB_ACTION_RELEASE ? PB_KEY_RELEASE
                            : k->action == KITTYKB_ACTION_REPEAT ? PB_KEY_REPEAT : PB_KEY_PRESS;
        uint32_t text = k->text_length ? k->text[0] : 0u;
        uint32_t key = kittyts_is_interrupt(k) ? 3u : k->key;
        pb_input_key(&t->router, &t->session->app, key, text, k->modifiers, phase);
    } else if (e->kind == KITTYIN_EVENT_MOUSE) {
        const kittyin_mouse_event *m = &e->data.mouse;
        if (m->action == KITTYIN_MOUSE_PRESS || m->action == KITTYIN_MOUSE_RELEASE)
            pb_input_mouse(&t->router, &t->session->app, m->button, m->action == KITTYIN_MOUSE_PRESS);
    } else if (e->kind == KITTYIN_EVENT_FOCUS && !e->data.focus.focused) {
        pb_input_release_all(&t->router, &t->session->app);
    }
}

static bool term_step(kilix_game_host *host, void *user, double seconds)
{
    term_state *t = user;
    t->clock += seconds;
    pb_input_step(&t->router, &t->session->app, seconds, (int64_t)(t->clock * 1000.0));
    pb_app_tick(&t->session->app);
    if (pb_app_should_quit(&t->session->app)) kilix_game_host_request_stop(host);
    return true;
}

static bool term_render(kilix_game_host *host, void *user, double alpha)
{
    term_state *t = user;
    kittyts_session *ts = kilix_game_host_terminal(host);
    int w = 0, h = 0;
    size_t need;
    (void)alpha;
    if (kittyts_check_resize(ts, &w, &h)) {
        if (!pb_session_resize(t->session, w, h)) return false;
    }
    pb_session_render(t->session);
    pb_session_audio(t->session, 1.0 / 60.0);
    need = (size_t)t->session->canvas.w * (size_t)t->session->canvas.h * 4u;
    if (need > t->rgba_size) {
        uint8_t *p = realloc(t->rgba, need);
        if (!p) return false;
        t->rgba = p;
        t->rgba_size = need;
    }
    if (!sr_pack_rgba(&t->session->canvas, t->rgba, need)) return false;
    return kittyts_present(ts, t->rgba, t->session->canvas.w, t->session->canvas.h);
}

static void term_stop(kilix_game_host *host, void *user)
{
    term_state *t = user;
    (void)host;
    pb_input_router_close(&t->router);
    free(t->rgba);
    t->rgba = NULL;
}

int pb_terminal_run(pb_session *session)
{
    static term_state state;
    kilix_game_host host;
    kilix_game_host_options options;
    kilix_game_host_callbacks callbacks = {term_start, term_event, term_step, term_render, term_stop};
    int rc;
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fputs("kilix-pinball: needs an interactive terminal with Kitty graphics (kitty, Ghostty, WezTerm,\n"
              "Konsole), or a Wayland session for the GPU window. Try --render-test for a screenshot.\n",
              stderr);
        return 1;
    }
    memset(&state, 0, sizeof(state));
    state.session = session;
    kilix_game_host_options_init(&options);
    options.clock.step_ns = INT64_C(1000000000) / PB_TICK_HZ;
    options.clock.max_steps_per_frame = 24;
    options.terminal.framebuffer.min_width = 64;
    options.terminal.framebuffer.min_height = 64;
    options.terminal.framebuffer.max_width = 4096;
    options.terminal.framebuffer.max_height = 2400;
    options.terminal.mouse_tracking = KITTYIN_MOUSE_TRACKING_BUTTON;
    options.terminal.pixel_mouse = true;
    options.terminal.focus_events = true;
    /* A terminal that is still opening its tab can answer the graphics
     * probe late: wait longer, then start once more, so a late reply
     * still counts instead of ending the game before it starts. */
    options.terminal.framebuffer.probe_timeout_ms = 3000;
    rc = kilix_game_host_run(&host, &options, &callbacks, &state);
    if (rc != EXIT_SUCCESS && host.terminal_errno == ENOTSUP &&
        host.suspension_count == 0)
        rc = kilix_game_host_run(&host, &options, &callbacks, &state);
    if (rc != 0 && !state.started)
        fputs("kilix-pinball: this terminal did not accept Kitty graphics and keyboard modes.\n"
              "Use a Kitty-graphics terminal, or --renderer=gl in a Wayland session.\n", stderr);
    return rc;
}
