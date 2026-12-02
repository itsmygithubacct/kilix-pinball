#ifndef PB_SESSION_H
#define PB_SESSION_H

/* Everything a front end needs: app, artwork, renderer, saved settings and
 * scores, and audio. Shared by the Kitty terminal and the GPU window. */

#include "pb_app.h"
#include "pb_audio.h"
#include "kilix_state.h"

typedef struct pb_launch {
    unsigned renderer;      /* pb_renderer_choice */
    bool renderer_forced;   /* chosen on the command line */
    unsigned balls;         /* 0: use settings */
} pb_launch;

typedef struct pb_session {
    pb_app app;
    pb_art art;
    pb_renderer renderer;
    sr_canvas canvas;
    kilixstate_store settings_store, scores_store;
    bool settings_ready, scores_ready;
    pb_audio audio;
    bool audio_ready;
    double audio_clock;
} pb_session;

bool pb_session_open(pb_session *session, const pb_launch *launch);
void pb_session_close(pb_session *session);
/* Resizes the frame canvas; false on allocation failure. */
bool pb_session_resize(pb_session *session, int width, int height);
/* Renders the current app state into session->canvas. */
void pb_session_render(pb_session *session);
/* Feeds sound cues and music state to the mixer (call once per frame). */
void pb_session_audio(pb_session *session, double seconds);

/* Settings and score storage, usable on their own (tests). */
bool pb_persist_load_settings(kilixstate_store *store, pb_settings *settings);
bool pb_persist_save_settings(kilixstate_store *store, const pb_settings *settings);
kilixstate_result pb_persist_open(kilixstate_store *store, const char *base, const char *filename, size_t max);

int pb_run(const pb_launch *launch);
int pb_terminal_run(pb_session *session);

#endif
