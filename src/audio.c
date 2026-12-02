#include "pb_audio.h"
#include "pb_app.h"
#include "pb_paths.h"
#include "pb_sfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static kilix_game_audio_cue_spec cue_specs[PB_CUE_COUNT];
static char cue_paths[PB_CUE_COUNT][48];

static void build_specs(void)
{
    unsigned i;
    for (i = 0; i < PB_CUE_COUNT; ++i) {
        snprintf(cue_paths[i], sizeof(cue_paths[i]), "assets/audio/%s.wav", pb_sfx_name(i));
        cue_specs[i].cue = i;
        cue_specs[i].variant = 0;
        cue_specs[i].relative_path = cue_paths[i];
        cue_specs[i].gain = 1.0f;
        cue_specs[i].pitch = 1.0f;
        cue_specs[i].required = false;
    }
}

/* Minimum seconds between two plays of the same cue. */
static double min_gap(unsigned cue)
{
    switch (cue) {
    case PB_CUE_WALL: case PB_CUE_BALL_CLICK: return 0.05;
    case PB_CUE_RUBBER: return 0.05;
    case PB_CUE_SPINNER: return 0.035;
    case PB_CUE_BUMPER: case PB_CUE_SLING: return 0.04;
    case PB_CUE_FLIPPER: case PB_CUE_FLIPPER_RELEASE: return 0.03;
    case PB_CUE_BONUS_TICK: return 0.06;
    default: return 0.08;
    }
}

static bool is_ui(unsigned cue)
{
    return cue == PB_CUE_MENU_MOVE || cue == PB_CUE_MENU_SELECT;
}

static void generator(float *dst, size_t frames, void *user)
{
    pb_music_render(user, dst, frames, PB_SFX_RATE);
}

bool pb_audio_init(pb_audio *a, const pb_settings *settings)
{
    kilix_game_audio_options o;
    char root[4096], error[256];
    memset(a, 0, sizeof(*a));
    pb_music_init(&a->music);
    if (getenv("KILIX_PINBALL_MUTE")) return false;
    build_specs();
    if (!pb_data_root(root, sizeof(root))) return false;
    kilix_game_audio_options_init(&o);
    o.cue_count = PB_CUE_COUNT;
    o.random_seed = 7u;
    o.data.local_root = root;
    o.cues = cue_specs;
    o.cue_spec_count = PB_CUE_COUNT;
    o.mixer.sample_rate = PB_SFX_RATE;
    o.mixer.max_voices = 24;
    o.mixer.output_channels = 2;
    o.start_mixer = true;
    o.require_mixer = true;
    if (!kilix_game_audio_init(&a->audio, &o, error, sizeof(error))) return false;
    a->ready = true;
    pcmmix_set_generator(&a->audio.mixer, generator, &a->music);
    pb_audio_set_volumes(a, settings);
    return true;
}

void pb_audio_shutdown(pb_audio *a)
{
    if (!a->ready) return;
    pcmmix_set_generator(&a->audio.mixer, NULL, NULL);
    kilix_game_audio_shutdown(&a->audio);
    a->ready = false;
}

void pb_audio_set_volumes(pb_audio *a, const pb_settings *s)
{
    float master = (float)s->master / 10.0f;
    if (!a->ready) return;
    kilix_game_audio_set_bus(&a->audio, KILIX_GAME_AUDIO_BUS_MASTER, master);
    kilix_game_audio_set_bus(&a->audio, KILIX_GAME_AUDIO_BUS_SFX, (float)s->sfx / 10.0f);
    kilix_game_audio_set_bus(&a->audio, KILIX_GAME_AUDIO_BUS_UI, (float)s->sfx / 10.0f);
    /* The generator mixes after the buses, so it carries master itself. */
    atomic_store(&a->music.gain_milli, (unsigned)(master * (float)s->music / 10.0f * 0.55f * 1000.0f));
}

pb_music_scene pb_audio_scene_for(const pb_app *app)
{
    const pb_game *g = &app->game;
    if (app->screen != PB_SCREEN_GAME) return PB_MUSIC_ATTRACT;
    if (g->phase != PB_PHASE_PLAY || g->tilted) return PB_MUSIC_SILENT;
    if (g->mode == PB_MODE_WIZARD) return PB_MUSIC_WIZARD;
    if (g->mode == PB_MODE_MULTIBALL) return PB_MUSIC_MULTIBALL;
    if (g->mission >= 0) return PB_MUSIC_MISSION;
    if (g->ball_in_shooter && !g->ball_launched) return PB_MUSIC_ATTRACT;
    return PB_MUSIC_PLAY;
}

void pb_audio_frame(pb_audio *a, pb_app *app, double seconds)
{
    pb_cue_event e;
    unsigned played = 0;
    a->clock += seconds;
    while (pb_game_pop_cue(&app->game, &e)) {
        if (!a->ready || e.cue >= PB_CUE_COUNT || played >= 8u) continue;
        if (a->clock - a->last_play[e.cue] < min_gap(e.cue) && a->last_play[e.cue] > 0.0) continue;
        a->last_play[e.cue] = a->clock;
        (void)kilix_game_audio_play_pan(&a->audio, e.cue, is_ui(e.cue) ? KILIX_GAME_AUDIO_BUS_UI
                                                                       : KILIX_GAME_AUDIO_BUS_SFX,
                                        e.gain, 1.0f, e.pan * 0.6f);
        ++played;
    }
    if (!a->ready) return;
    pb_music_request(&a->music, pb_audio_scene_for(app));
    atomic_store(&a->music.duck_milli, app->overlay != PB_OVERLAY_NONE ? 350u : 1000u);
    kilix_game_audio_update(&a->audio, (float)seconds);
}

void pb_audio_asset_check(unsigned *found, unsigned *total)
{
    unsigned i;
    *found = 0;
    *total = PB_CUE_COUNT;
    for (i = 0; i < PB_CUE_COUNT; ++i) {
        char rel[64], path[4096];
        FILE *f;
        snprintf(rel, sizeof(rel), "assets/audio/%s.wav", pb_sfx_name(i));
        if (!pb_data_path(rel, path, sizeof(path))) continue;
        f = fopen(path, "rb");
        if (f) {
            ++*found;
            fclose(f);
        }
    }
}
