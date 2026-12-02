#ifndef PB_AUDIO_H
#define PB_AUDIO_H

/* Sound for the front ends: cue WAVs through kilix_game_audio, plus a live
 * procedural soundtrack generated on the mixer thread. */

#include "kilix_game_audio.h"
#include "pb_game.h"

#include <stdatomic.h>

struct pb_app;
struct pb_settings;

typedef enum pb_music_scene {
    PB_MUSIC_SILENT = 0,
    PB_MUSIC_ATTRACT,
    PB_MUSIC_PLAY,
    PB_MUSIC_MISSION,
    PB_MUSIC_MULTIBALL,
    PB_MUSIC_WIZARD,
    PB_MUSIC_SCENES
} pb_music_scene;

/* Music generator state; touched only by the mixer thread except the
 * atomics, which the game thread writes. */
typedef struct pb_music {
    _Atomic unsigned requested;     /* pb_music_scene */
    _Atomic unsigned gain_milli;    /* 0..1000 */
    _Atomic unsigned duck_milli;    /* 0..1000, pause/menus */
    unsigned scene;
    double gain, sample;            /* current gain, sample counter */
    double phase[6];
    double lp;
    uint32_t noise;
    double fade;                    /* 0..1 scene fade */
} pb_music;

void pb_music_init(pb_music *music);
void pb_music_request(pb_music *music, pb_music_scene scene);
/* Fills frames mono samples (adds to dst). Deterministic for tests. */
void pb_music_render(pb_music *music, float *dst, size_t frames, unsigned rate);

typedef struct pb_audio {
    kilix_game_audio audio;
    pb_music music;
    bool ready;
    double last_play[PB_CUE_COUNT];
    double clock;
} pb_audio;

bool pb_audio_init(pb_audio *audio, const struct pb_settings *settings);
void pb_audio_shutdown(pb_audio *audio);
void pb_audio_set_volumes(pb_audio *audio, const struct pb_settings *settings);
/* Drains the game's cue queue, picks the music scene and advances fades. */
void pb_audio_frame(pb_audio *audio, struct pb_app *app, double seconds);
/* Counts cue WAVs present under the data root. */
void pb_audio_asset_check(unsigned *found, unsigned *total);
/* Chooses the soundtrack for the app's current state. */
pb_music_scene pb_audio_scene_for(const struct pb_app *app);

#endif
