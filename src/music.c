#include "pb_audio.h"
#include "pb_sfx.h"

#include <string.h>

/* A four-chord loop per scene, 16 steps per bar: bass, arpeggio, lead
 * motif, hats and kick, all from simple oscillators. Chords are semitone
 * offsets from A (minor key, cave-workshop mood). */

typedef struct scene_def {
    double bpm;
    int root;                 /* semitones from A2 */
    int chords[4];            /* chord roots relative to root */
    uint8_t minor[4];
    double bass, arp, lead, drums, pad;
    uint16_t kick, hat;       /* 16-step patterns */
    const int8_t *motif;      /* 16 steps, -128 rest, else chord-relative */
} scene_def;

static const int8_t motif_a[16] = {12, -128, 15, -128, 19, -128, 15, 12, -128, -128, 10, -128, 12, -128, -128, -128};
static const int8_t motif_b[16] = {19, 19, -128, 22, -128, 19, 17, -128, 15, -128, 17, 19, -128, 15, 12, -128};
static const int8_t motif_c[16] = {24, -128, 22, 24, 27, -128, 24, -128, 22, -128, 19, 22, 24, -128, 31, -128};
static const int8_t motif_r[16] = {-128, -128, -128, -128, -128, -128, -128, -128,
                                   -128, -128, -128, -128, -128, -128, -128, -128};

static const scene_def scenes[PB_MUSIC_SCENES] = {
    {100, 0, {0, 0, 0, 0}, {1, 1, 1, 1}, 0, 0, 0, 0, 0, 0, 0, motif_r},
    /* attract: slow, warm */
    {92, 0, {0, -4, 3, -2}, {1, 0, 0, 0}, 0.20, 0.10, 0.07, 0.05, 0.08, 0x0101, 0x2222, motif_a},
    /* play: steady groove */
    {118, 0, {0, -4, -2, -5}, {1, 0, 0, 1}, 0.24, 0.09, 0.0, 0.11, 0.05, 0x0909, 0x5555, motif_r},
    /* mission: tense, higher root */
    {132, 2, {0, 1, 0, -2}, {1, 0, 1, 0}, 0.24, 0.11, 0.07, 0.12, 0.04, 0x0909, 0x7777, motif_b},
    /* multiball: bright, fast */
    {148, 3, {0, 5, -2, 3}, {0, 0, 0, 0}, 0.22, 0.12, 0.09, 0.13, 0.04, 0x8989, 0xffff, motif_c},
    /* wizard: driving */
    {160, 5, {0, -4, -2, 1}, {1, 0, 0, 0}, 0.25, 0.12, 0.10, 0.14, 0.05, 0x9999, 0xffff, motif_c},
};

static double freq(int semis_from_a2)
{
    double f = 110.0;
    static const double r[12] = {1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
                                 1.2599210498948732, 1.3348398541700344, 1.4142135623730951,
                                 1.4983070768766815, 1.5874010519681994, 1.6817928305074290,
                                 1.7817974362806785, 1.8877486253633868};
    while (semis_from_a2 < 0) { semis_from_a2 += 12; f *= 0.5; }
    while (semis_from_a2 >= 12) { semis_from_a2 -= 12; f *= 2.0; }
    return f * r[semis_from_a2];
}

void pb_music_init(pb_music *m)
{
    memset(m, 0, sizeof(*m));
    atomic_store(&m->requested, PB_MUSIC_SILENT);
    atomic_store(&m->gain_milli, 600u);
    atomic_store(&m->duck_milli, 1000u);
    m->noise = 0x2545f491u;
}

void pb_music_request(pb_music *m, pb_music_scene scene)
{
    atomic_store_explicit(&m->requested, (unsigned)scene, memory_order_relaxed);
}

static double osc_square(double p, double duty) { return p < duty ? 0.6 : -0.6; }
static double osc_tri(double p) { return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }
static double wrap(double p) { return p - (double)(long long)p; }

void pb_music_render(pb_music *m, float *dst, size_t frames, unsigned rate)
{
    unsigned want = atomic_load_explicit(&m->requested, memory_order_relaxed);
    double target = (double)atomic_load_explicit(&m->gain_milli, memory_order_relaxed) / 1000.0 *
                    (double)atomic_load_explicit(&m->duck_milli, memory_order_relaxed) / 1000.0;
    size_t i;
    if (want >= PB_MUSIC_SCENES) want = PB_MUSIC_SILENT;
    for (i = 0; i < frames; ++i) {
        const scene_def *s;
        double spb, step_len, pos, step_pos, bar_step, v = 0.0;
        int step, bar, chord, third;
        /* crossfade: fade out, switch at silence, fade in */
        if (want != m->scene) {
            m->fade -= 1.0 / (0.35 * rate);
            if (m->fade <= 0.0) {
                m->fade = 0.0;
                m->scene = want;
                m->sample = 0.0;
            }
        } else if (m->fade < 1.0) {
            m->fade += 1.0 / (0.25 * rate);
            if (m->fade > 1.0) m->fade = 1.0;
        }
        m->gain += (target - m->gain) * (8.0 / rate);
        s = &scenes[m->scene];
        if (m->scene == PB_MUSIC_SILENT || m->fade <= 0.0) {
            m->sample += 1.0;
            continue;
        }
        spb = 60.0 / s->bpm * rate;              /* samples per beat */
        step_len = spb / 4.0;
        pos = m->sample / step_len;
        step = (int)pos;
        step_pos = (pos - step) * step_len / rate; /* seconds into the step */
        bar = (step / 16) % 4;
        bar_step = step % 16;
        chord = s->root + s->chords[bar];
        third = s->minor[bar] ? 3 : 4;
        /* bass: root/fifth eighths */
        if (s->bass > 0.0) {
            int b = chord + (((int)bar_step / 2) % 4 == 3 ? 7 : 0) - 12;
            double env = 1.0 - step_pos * 2.5;
            if (env < 0.0) env = 0.0;
            m->phase[0] = wrap(m->phase[0] + freq(b) / rate);
            v += s->bass * (osc_tri(m->phase[0]) * 0.7 + osc_square(m->phase[0], 0.5) * 0.3) * (0.35 + 0.65 * env);
        }
        /* arpeggio: chord tones climbing */
        if (s->arp > 0.0) {
            static const int pat[8] = {0, 1, 2, 3, 2, 1, 0, 2};
            int idx = pat[(int)bar_step % 8], semis;
            double env = 1.0 - step_pos * 6.0;
            semis = idx == 0 ? 0 : idx == 1 ? third : idx == 2 ? 7 : 12;
            if (env < 0.0) env = 0.0;
            m->phase[1] = wrap(m->phase[1] + freq(chord + semis + 12) / rate);
            v += s->arp * osc_square(m->phase[1], 0.25) * env;
        }
        /* pad: soft triad */
        if (s->pad > 0.0) {
            m->phase[3] = wrap(m->phase[3] + freq(chord + 12) / rate);
            m->phase[4] = wrap(m->phase[4] + freq(chord + 12 + third) / rate);
            m->phase[5] = wrap(m->phase[5] + freq(chord + 19) / rate);
            v += s->pad * (pb_sin01(m->phase[3]) + pb_sin01(m->phase[4]) + pb_sin01(m->phase[5])) / 3.0;
        }
        /* lead motif, played on alternate bars */
        if (s->lead > 0.0 && (bar & 1) == 1) {
            int n = s->motif[(int)bar_step];
            if (n != -128) {
                double env = 1.0 - step_pos * 3.0;
                if (env < 0.0) env = 0.0;
                m->phase[2] = wrap(m->phase[2] + freq(s->root + n + 12) / rate);
                v += s->lead * osc_square(m->phase[2], 0.5) * env;
            }
        }
        /* drums */
        if (s->drums > 0.0) {
            if ((s->kick >> (int)bar_step) & 1u) {
                double t = step_pos, f = 120.0 - 70.0 * (t * 12.0 > 1.0 ? 1.0 : t * 12.0);
                double env = 1.0 - t * 7.0;
                if (env > 0.0) v += s->drums * 1.6 * pb_sin01(f * t) * env;
            }
            if ((s->hat >> (int)bar_step) & 1u) {
                double env = 1.0 - step_pos * 30.0, n;
                m->noise ^= m->noise << 13;
                m->noise ^= m->noise >> 17;
                m->noise ^= m->noise << 5;
                n = (double)(m->noise >> 8) / 8388608.0 - 1.0;
                m->lp += (n - m->lp) * 0.5;
                if (env > 0.0) v += s->drums * 0.5 * (n - m->lp) * env;
            }
            if ((int)bar_step == 4 || (int)bar_step == 12) {   /* snare */
                double env = 1.0 - step_pos * 9.0, n;
                m->noise ^= m->noise << 13;
                m->noise ^= m->noise >> 17;
                m->noise ^= m->noise << 5;
                n = (double)(m->noise >> 8) / 8388608.0 - 1.0;
                if (env > 0.0) v += s->drums * 0.7 * n * env;
            }
        }
        dst[i] += (float)(v * m->gain * m->fade);
        m->sample += 1.0;
        if (m->sample > spb * 4.0 * 64.0) m->sample -= spb * 4.0 * 64.0;
    }
}
