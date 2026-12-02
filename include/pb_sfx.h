#ifndef PB_SFX_H
#define PB_SFX_H

/* Procedural sound design. Every cue is rendered from a small recipe of
 * tones, sweeps and filtered noise with integer-free but libm-free maths,
 * so tools/gen_audio reproduces the shipped WAVs bit for bit. */

#include "pb_game.h"

#include <stddef.h>
#include <stdint.h>

#define PB_SFX_RATE 44100u
#define PB_SFX_MAX_FRAMES (PB_SFX_RATE * 4u)

const char *pb_sfx_name(unsigned cue);
/* Renders cue into out (mono s16); returns frames written, 0 on error. */
size_t pb_sfx_render(unsigned cue, int16_t *out, size_t capacity);
/* Writes a mono 16-bit PCM WAV. */
bool pb_wav_write(const char *path, const int16_t *frames, size_t count, unsigned rate);

/* Deterministic helpers shared with the music generator. */
double pb_sin01(double phase);   /* sin(2*pi*phase) */

#endif
