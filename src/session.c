#include "pb_session.h"
#include "pb_gpu.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define SETTINGS_FILE "settings.kxps"
#define SCORES_FILE "scores.kxhs"

kilixstate_result pb_persist_open(kilixstate_store *store, const char *base, const char *filename, size_t max)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = "kilix-pinball";
    options.filename = filename;
    options.base_directory = base;
    options.max_payload = max;
    options.format = KILIXSTATE_FORMAT_CRC32;
    return kilixstate_store_init(store, &options);
}

bool pb_persist_load_settings(kilixstate_store *store, pb_settings *settings)
{
    uint8_t bytes[64];
    size_t size = 0;
    if (kilixstate_load(store, bytes, sizeof(bytes), &size) != KILIXSTATE_OK) return false;
    return pb_settings_decode(bytes, size, settings);
}

bool pb_persist_save_settings(kilixstate_store *store, const pb_settings *settings)
{
    uint8_t bytes[64];
    size_t size = 0;
    return pb_settings_encode(settings, bytes, sizeof(bytes), &size) &&
           kilixstate_save(store, bytes, size) == KILIXSTATE_OK;
}

static bool save_settings_cb(void *user, const pb_settings *settings)
{
    pb_session *s = user;
    pb_audio_set_volumes(&s->audio, settings);
    return s->settings_ready && pb_persist_save_settings(&s->settings_store, settings);
}

static bool save_scores_cb(void *user, const kilix_score_table *scores)
{
    pb_session *s = user;
    return s->scores_ready && kilix_score_table_save(&s->scores_store, scores) == KILIXSTATE_OK;
}

bool pb_session_open(pb_session *s, const pb_launch *launch)
{
    pb_settings settings;
    kilix_score_table scores;
    pb_app_storage storage;
    uint32_t seed = (uint32_t)time(NULL) ^ 0x9e3779b9u;
    memset(s, 0, sizeof(*s));
    pb_settings_default(&settings);
    pb_scores_default(&scores);
    s->settings_ready = pb_persist_open(&s->settings_store, NULL, SETTINGS_FILE, 64) == KILIXSTATE_OK;
    s->scores_ready = pb_persist_open(&s->scores_store, NULL, SCORES_FILE, 4096) == KILIXSTATE_OK;
    if (s->settings_ready) (void)pb_persist_load_settings(&s->settings_store, &settings);
    if (s->scores_ready) {
        kilix_score_table loaded;
        if (kilix_score_table_load(&s->scores_store, &loaded) == KILIXSTATE_OK && loaded.capacity) scores = loaded;
    }
    if (launch && launch->balls) settings.balls = (uint8_t)launch->balls;
    (void)pb_art_load(&s->art);
    pb_renderer_init(&s->renderer, &s->art);
    storage.user = s;
    storage.save_settings = save_settings_cb;
    storage.save_scores = save_scores_cb;
    pb_app_init(&s->app, &settings, &scores, &s->art, &storage, seed);
    s->audio_ready = pb_audio_init(&s->audio, &s->app.settings);
    return true;
}

void pb_session_close(pb_session *s)
{
    if (s->settings_ready) {
        (void)pb_persist_save_settings(&s->settings_store, &s->app.settings);
        kilixstate_store_close(&s->settings_store);
    }
    if (s->scores_ready) kilixstate_store_close(&s->scores_store);
    if (s->audio_ready) pb_audio_shutdown(&s->audio);
    sr_canvas_free(&s->canvas);
    pb_renderer_free(&s->renderer);
    pb_art_free(&s->art);
}

bool pb_session_resize(pb_session *s, int width, int height)
{
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (s->canvas.px && s->canvas.w == width && s->canvas.h == height) return true;
    sr_canvas_free(&s->canvas);
    return sr_canvas_init(&s->canvas, width, height);
}

void pb_session_render(pb_session *s)
{
    if (s->canvas.px) pb_app_render(&s->app, &s->renderer, &s->canvas);
}

void pb_session_audio(pb_session *s, double seconds)
{
    if (s->audio_ready) pb_audio_frame(&s->audio, &s->app, seconds);
    else {
        pb_cue_event e;
        while (pb_game_pop_cue(&s->app.game, &e)) {
        }
    }
}

int pb_run(const pb_launch *launch)
{
    static pb_session session;
    unsigned renderer;
    int rc = 2;
    if (!pb_session_open(&session, launch)) return 1;
    renderer = launch && launch->renderer_forced ? launch->renderer : session.app.settings.renderer;
    if (renderer != PB_RENDERER_SCALAR) {
        rc = pb_gpu_run(&session);
        if (rc == 2 && renderer == PB_RENDERER_GL) {
            fputs("kilix-pinball: the GPU window is unavailable here (needs a Wayland session with EGL"
                  " and GLES2); try --renderer=scalar\n", stderr);
            pb_session_close(&session);
            return 1;
        }
    }
    if (rc == 2) rc = pb_terminal_run(&session);
    pb_session_close(&session);
    return rc;
}
