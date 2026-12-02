#include "pb_dmd.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- primitives --------------------------------------------------------- */

void pb_dmd_clear(pb_dmd *d)
{
    memset(d, 0, sizeof(*d));
}

void pb_dmd_set(pb_dmd *d, int x, int y, uint8_t level)
{
    if (x < 0 || y < 0 || x >= PB_DMD_W || y >= PB_DMD_H) return;
    if (level > 15u) level = 15u;
    if (level > d->px[y][x]) d->px[y][x] = level;
}

void pb_dmd_rect(pb_dmd *d, int x, int y, int w, int h, uint8_t level)
{
    int i, j;
    for (j = y; j < y + h; ++j)
        for (i = x; i < x + w; ++i) pb_dmd_set(d, i, j, level);
}

static void clear_rect(pb_dmd *d, int x, int y, int w, int h)
{
    int i, j;
    for (j = y; j < y + h; ++j)
        for (i = x; i < x + w; ++i)
            if (i >= 0 && j >= 0 && i < PB_DMD_W && j < PB_DMD_H) d->px[j][i] = 0;
}

void pb_dmd_frame(pb_dmd *d, int x, int y, int w, int h, uint8_t level)
{
    pb_dmd_rect(d, x, y, w, 1, level);
    pb_dmd_rect(d, x, y + h - 1, w, 1, level);
    pb_dmd_rect(d, x, y, 1, h, level);
    pb_dmd_rect(d, x + w - 1, y, 1, h, level);
}

/* 3x5 glyphs, rows of 3 bits (MSB left), for the characters the game prints. */
static const char tiny_chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.,-:/!?+'<>=_()%#";
static const uint8_t tiny_glyphs[][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7}, {5, 5, 7, 1, 1},
    {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7},
    {2, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {3, 4, 4, 4, 3}, {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7},
    {7, 4, 6, 4, 4}, {3, 4, 5, 5, 3}, {5, 5, 7, 5, 5}, {7, 2, 2, 2, 7}, {1, 1, 1, 5, 2},
    {5, 5, 6, 5, 5}, {4, 4, 4, 4, 7}, {5, 7, 7, 5, 5}, {6, 5, 5, 5, 5}, {2, 5, 5, 5, 2},
    {6, 5, 6, 4, 4}, {2, 5, 5, 6, 3}, {6, 5, 6, 5, 5}, {3, 4, 2, 1, 6}, {7, 2, 2, 2, 2},
    {5, 5, 5, 5, 7}, {5, 5, 5, 5, 2}, {5, 5, 7, 7, 5}, {5, 5, 2, 5, 5}, {5, 5, 2, 2, 2},
    {7, 1, 2, 4, 7},
    {0, 0, 0, 0, 2}, {0, 0, 0, 2, 4}, {0, 0, 7, 0, 0}, {0, 2, 0, 2, 0}, {1, 1, 2, 4, 4},
    {2, 2, 2, 0, 2}, {6, 1, 2, 0, 2}, {0, 2, 7, 2, 0}, {2, 2, 0, 0, 0}, {1, 2, 4, 2, 1},
    {4, 2, 1, 2, 4}, {0, 7, 0, 7, 0}, {0, 0, 0, 0, 7}, {2, 4, 4, 4, 2}, {2, 1, 1, 1, 2},
    {5, 1, 2, 4, 5}, {5, 7, 5, 7, 5},
};

static const uint8_t *tiny_glyph(char ch)
{
    const char *p;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch == ' ' || ch == '\0') return NULL;
    p = strchr(tiny_chars, ch);
    return p ? tiny_glyphs[p - tiny_chars] : tiny_glyphs[sizeof(tiny_chars) - 13]; /* '?' */
}

int pb_dmd_tiny_width(const char *s)
{
    int n = (int)strlen(s);
    return n ? n * 4 - 1 : 0;
}

void pb_dmd_tiny(pb_dmd *d, int x, int y, const char *s, uint8_t level)
{
    for (; *s; ++s, x += 4) {
        const uint8_t *g = tiny_glyph(*s);
        int r, c;
        if (!g) continue;
        for (r = 0; r < 5; ++r)
            for (c = 0; c < 3; ++c)
                if (g[r] & (4u >> c)) pb_dmd_set(d, x + c, y + r, level);
    }
}

void pb_dmd_tiny_center(pb_dmd *d, int cx, int y, const char *s, uint8_t level)
{
    pb_dmd_tiny(d, cx - pb_dmd_tiny_width(s) / 2, y, s, level);
}

int pb_dmd_text_width(const char *s, int scale)
{
    return (int)strlen(s) * 8 * scale;
}

void pb_dmd_text(pb_dmd *d, int x, int y, const char *s, uint8_t level, int scale)
{
    int h = sr_font_height(SR_FONT_COMPACT_7X14);
    if (scale < 1) scale = 1;
    for (; *s; ++s, x += 8 * scale) {
        const uint8_t *g = sr_font_glyph_in(SR_FONT_COMPACT_7X14, (unsigned char)*s);
        int r, c;
        if (!g || *s == ' ') continue;
        for (r = 0; r < h; ++r)
            for (c = 0; c < 8; ++c)
                if (g[r] & (0x80u >> c)) pb_dmd_rect(d, x + c * scale, y + r * scale, scale, scale, level);
    }
}

void pb_dmd_text_center(pb_dmd *d, int cx, int y, const char *s, uint8_t level, int scale)
{
    pb_dmd_text(d, cx - pb_dmd_text_width(s, scale) / 2, y, s, level, scale);
}

/* Seven-segment style digits drawn with rounded strokes. */
static void seg_digit(pb_dmd *d, int x, int y, int w, int h, int digit, uint8_t level)
{
    static const uint8_t segs[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    int t = h >= 16 ? 2 : 1, mid = y + h / 2 - t / 2;
    uint8_t s = digit >= 0 && digit <= 9 ? segs[digit] : 0;
    if (s & 0x01) pb_dmd_rect(d, x + 1, y, w - 2, t, level);
    if (s & 0x02) pb_dmd_rect(d, x + w - t, y + 1, t, h / 2 - 1, level);
    if (s & 0x04) pb_dmd_rect(d, x + w - t, mid + 1, t, h - h / 2 - 1, level);
    if (s & 0x08) pb_dmd_rect(d, x + 1, y + h - t, w - 2, t, level);
    if (s & 0x10) pb_dmd_rect(d, x, mid + 1, t, h - h / 2 - 1, level);
    if (s & 0x20) pb_dmd_rect(d, x, y + 1, t, h / 2 - 1, level);
    if (s & 0x40) pb_dmd_rect(d, x + 1, mid, w - 2, t, level);
}

void pb_dmd_score(pb_dmd *d, int cx, int y, int height, uint64_t score, uint8_t level)
{
    char digits[24];
    int n = snprintf(digits, sizeof(digits), "%llu", (unsigned long long)score), i;
    int w = height * 9 / 16 + 1, gap = height >= 16 ? 2 : 1, comma = height >= 16 ? 4 : 3;
    int total = n * (w + gap) + ((n - 1) / 3) * comma - gap, x;
    if (total > PB_DMD_W - 2 && height > 10) {
        pb_dmd_score(d, cx, y + 2, height - 4, score, level);
        return;
    }
    x = cx - total / 2;
    for (i = 0; i < n; ++i) {
        seg_digit(d, x, y, w, height, digits[i] - '0', level);
        x += w + gap;
        if ((n - i - 1) % 3 == 0 && i != n - 1) {
            pb_dmd_rect(d, x - gap + 1, y + height - 2, 1, 2 + (height >= 16), level);
            x += comma;
        }
    }
}

void pb_dmd_sprite(pb_dmd *d, const uint8_t *gray, int stride, int sx, int sy, int w, int h,
                   int x, int y, bool flip, uint8_t level)
{
    int i, j;
    for (j = 0; j < h; ++j)
        for (i = 0; i < w; ++i) {
            int src = gray[(sy + j) * stride + sx + (flip ? w - 1 - i : i)];
            uint8_t v = (uint8_t)((src * level + 127) / 255);
            if (v) pb_dmd_set(d, x + i, y + j, v);
        }
}

/* ---- effects ------------------------------------------------------------ */

static void burst(pb_dmd *d, double t, uint8_t level)
{
    int k;
    for (k = 0; k < 24; ++k) {
        double a = k * (2.0 * 3.14159265 / 24.0) + t * 0.6, r0 = fmod(t * 90.0 + k * 7.0, 70.0);
        int s;
        for (s = 0; s < 6; ++s) {
            double r = r0 + s * 2.0;
            pb_dmd_set(d, (int)(64.0 + cos(a) * r * 1.6), (int)(16.0 + sin(a) * r * 0.6),
                       (uint8_t)(level - (s > level ? level : s)));
        }
    }
}

static void sparkle(pb_dmd *d, double t, unsigned count, uint8_t level)
{
    unsigned k;
    for (k = 0; k < count; ++k) {
        unsigned seed = (unsigned)(k * 2654435761u + (unsigned)(t * 12.0) * 40503u);
        pb_dmd_set(d, (int)(seed % 128u), (int)((seed >> 8) % 32u), level);
    }
}

static void run_cat(pb_dmd *d, const pb_art *art, double t, int y, bool flip)
{
    int frame = (int)(t * 12.0) & 3;
    int x = (int)fmod(t * 70.0, 128.0 + 48.0) - 24;
    if (!art || !art->dmd_run_ok) return;
    if (flip) x = 128 - x - 24;
    pb_dmd_sprite(d, art->dmd_run, 96, frame * 24, 0, 24, 24, x, y, flip, 15);
}

static void gear(pb_dmd *d, const pb_art *art, int cx, int cy, double angle, uint8_t level)
{
    int i, j;
    double c = cos(angle), s = sin(angle);
    if (!art || !art->dmd_gear_ok) return;
    for (j = -12; j < 12; ++j)
        for (i = -12; i < 12; ++i) {
            double u = c * i + s * j + 12.0, v = -s * i + c * j + 12.0;
            int ui = (int)u, vi = (int)v;
            if (ui < 0 || vi < 0 || ui >= 24 || vi >= 24) continue;
            if (art->dmd_gear[vi * 24 + ui] > 60)
                pb_dmd_set(d, cx + i, cy + j, (uint8_t)(art->dmd_gear[vi * 24 + ui] * level / 255));
        }
}

/* Thin progress bar along the bottom edge. */
static void progress(pb_dmd *d, double fraction, uint8_t level)
{
    int w = (int)(fraction * 124.0);
    if (w < 0) w = 0;
    if (w > 124) w = 124;
    pb_dmd_rect(d, 2, 31, w, 1, level);
}

/* ---- in-game screens ---------------------------------------------------- */

static void format_commas(uint64_t v, char *out, size_t size)
{
    char digits[32];
    int n = snprintf(digits, sizeof(digits), "%llu", (unsigned long long)v), i;
    size_t j = 0;
    for (i = 0; i < n && j + 2 < size; ++i) {
        if (i > 0 && (n - i) % 3 == 0) out[j++] = ',';
        out[j++] = digits[i];
    }
    out[j] = '\0';
}

static void draw_message(pb_dmd *d, const pb_message *m, const pb_art *art, double time)
{
    double t = m->time;
    bool blink = fmod(t, 0.24) < 0.16;
    switch (m->style) {
    case PB_MSG_JACKPOT:
        burst(d, t, 5);
        if (t < 1.0) {
            /* big flashing banner first */
            int scale = pb_dmd_text_width(m->top, 2) <= 128 ? 2 : 1;
            if (blink || t < 0.25) pb_dmd_text_center(d, 64, scale == 2 ? 2 : 9, m->top, 15, scale);
        } else {
            clear_rect(d, 0, 0, 128, 15);
            clear_rect(d, 0, 16, 128, 16);
            pb_dmd_text_center(d, 64, 0, m->top, blink ? 15 : 11, 1);
            pb_dmd_text_center(d, 64, 17, m->bottom, 15, 1);
        }
        break;
    case PB_MSG_MULTIBALL:
        gear(d, art, 14, 16, time * 3.0, 9);
        gear(d, art, 114, 16, -time * 3.0, 9);
        run_cat(d, art, t, 8, false);
        pb_dmd_text_center(d, 64, 1, m->top, 15, 1);
        pb_dmd_tiny_center(d, 64, 24, m->bottom, blink ? 14 : 8);
        break;
    case PB_MSG_MISSION:
        if (art && art->dmd_kilix_ok) pb_dmd_sprite(d, art->dmd_kilix, 32, 0, 0, 32, 32, 0, 0, false, 13);
        pb_dmd_tiny(d, 38, 2, "MISSION", 9);
        pb_dmd_text(d, 36, 8, m->top, 15, 1);
        if (36 + pb_dmd_text_width(m->top, 1) > 128) {
            clear_rect(d, 36, 8, 92, 15);
            pb_dmd_tiny(d, 38, 12, m->top, 15);
        }
        pb_dmd_tiny(d, 38, 25, m->bottom, blink ? 13 : 9);
        break;
    case PB_MSG_BIG:
        if (pb_dmd_text_width(m->top, 2) <= 128 && m->bottom[0] == '\0') {
            pb_dmd_text_center(d, 64, 2, m->top, 15, 2);
        } else {
            pb_dmd_text_center(d, 64, 2, m->top, 15, 1);
            pb_dmd_text_center(d, 64, 17, m->bottom, 11, 1);
            if (pb_dmd_text_width(m->bottom, 1) > 128) {
                clear_rect(d, 0, 17, 128, 15);
                pb_dmd_tiny_center(d, 64, 22, m->bottom, 12);
            }
        }
        break;
    default:
        pb_dmd_text_center(d, 64, 2, m->top, 14, 1);
        if (pb_dmd_text_width(m->bottom, 1) <= 128) pb_dmd_text_center(d, 64, 17, m->bottom, 11, 1);
        else pb_dmd_tiny_center(d, 64, 22, m->bottom, 12);
        break;
    }
}

void pb_dmd_game(pb_dmd *d, const pb_game *g, const pb_art *art, double time)
{
    const pb_message *m = pb_game_message(g);
    const pb_player *p = &g->players[g->current];
    char line[48], goal[48];
    pb_dmd_clear(d);
    if (g->tilted && (!m || strcmp(m->top, "TILT") != 0)) {
        pb_dmd_text_center(d, 64, 2, "TILT", fmod(time, 0.5) < 0.3 ? 15 : 6, 2);
        return;
    }
    if (m) {
        draw_message(d, m, art, time);
        return;
    }
    /* Score screen: big digits, players along the top, status line below. */
    if (g->player_count > 1) {
        unsigned i;
        for (i = 0; i < g->player_count; ++i) {
            char s[24];
            format_commas(g->players[i].score, s, sizeof(s));
            snprintf(line, sizeof(line), "%u:%s", i + 1u, s);
            if (i != g->current) pb_dmd_tiny(d, (int)(i % 2u) * 66 + 1, i < 2 ? 0 : 26, line, 6);
        }
        pb_dmd_score(d, 64, 7, 16, p->score, 15);
    } else {
        pb_dmd_score(d, 64, 2, 18, p->score, 15);
    }
    pb_mission_goal_text(g, goal, sizeof(goal));
    if (g->mission >= 0) {
        progress(d, g->mission_timer / 40.0, 8);
    }
    if (g->player_count > 1) {
        snprintf(line, sizeof(line), "P%u BALL %u", g->current + 1u, p->ball);
        pb_dmd_tiny(d, 66, 26, line, 10);
    } else {
        /* Alternate the ball number and the current goal. */
        if (fmod(time, 6.0) < 1.8) {
            snprintf(line, sizeof(line), "BALL %u%s", p->ball, p->extra_balls ? "  SHOOT AGAIN" : "");
            pb_dmd_tiny_center(d, 64, 24, line, 10);
        } else {
            int w = pb_dmd_tiny_width(goal);
            if (w <= 124) pb_dmd_tiny_center(d, 64, 24, goal, 11);
            else {
                int off = (int)fmod(time * 24.0, (double)(w + 128));
                pb_dmd_tiny(d, 128 - off, 24, goal, 11);
            }
        }
    }
    if (g->ball_save_timer > 0.0 && fmod(time, 0.6) < 0.35) pb_dmd_tiny(d, 1, 24, "SAVE", 7);
    if (g->mode != PB_MODE_NONE) sparkle(d, time, 10, 5);
}

/* ---- attract ------------------------------------------------------------ */

void pb_dmd_attract(pb_dmd *d, unsigned page, double t, const pb_art *art,
                    const kilix_score_table *scores, const pb_game *last)
{
    char line[48];
    pb_dmd_clear(d);
    switch (page % PB_ATTRACT_PAGE_COUNT) {
    case PB_ATTRACT_TITLE: {
        int reveal = (int)(t * 160.0);
        pb_dmd_text_center(d, 64, 1, "KILIX", 15, 2);
        pb_dmd_tiny_center(d, 64, 27, "P I N B A L L", 12);
        if (reveal < 128) clear_rect(d, reveal, 0, 128 - reveal, 32);   /* wipe-in */
        sparkle(d, t, 6, 6);
        break;
    }
    case PB_ATTRACT_PRESENTS:
        if (art && art->dmd_kilix_ok) pb_dmd_sprite(d, art->dmd_kilix, 32, 0, 0, 32, 32, 96, 0, false, 14);
        pb_dmd_tiny(d, 2, 3, "WELCOME TO THE", 9);
        pb_dmd_text(d, 0, 10, "CLOCKWORK", 15, 1);
        pb_dmd_tiny(d, 2, 26, "CAVERN", 12);
        gear(d, art, 80, 26, t * 2.0, 6);
        break;
    case PB_ATTRACT_SCORES: {
        unsigned i, n = scores ? scores->count : 0u, shown = n > 4u ? 4u : n;
        int scroll = t > 2.5 && n > 4u ? (int)((t - 2.5) * 6.0) : 0;
        pb_dmd_tiny_center(d, 64, 0, "HIGH SCORES", 15);
        for (i = 0; i < n && i < 8u; ++i) {
            char s[24];
            int y = 7 + (int)i * 6 - scroll;
            if (y < 7 || y > 27) continue;
            format_commas(scores->entries[i].score, s, sizeof(s));
            snprintf(line, sizeof(line), "%u %s", i + 1u, scores->entries[i].name);
            pb_dmd_tiny(d, 4, y, line, i == 0 ? 15 : 11);
            pb_dmd_tiny(d, 124 - pb_dmd_tiny_width(s), y, s, i == 0 ? 15 : 11);
        }
        (void)shown;
        break;
    }
    case PB_ATTRACT_LAST:
        if (last && last->player_count > 0) {
            unsigned i;
            pb_dmd_tiny_center(d, 64, 0, "LAST GAME", 12);
            for (i = 0; i < last->player_count; ++i) {
                char s[24];
                format_commas(last->players[i].score, s, sizeof(s));
                snprintf(line, sizeof(line), "P%u", i + 1u);
                pb_dmd_tiny(d, 4, 8 + (int)i * 6, line, 9);
                pb_dmd_tiny(d, 124 - pb_dmd_tiny_width(s), 8 + (int)i * 6, s, 14);
            }
        } else {
            run_cat(d, art, t, 4, false);
            pb_dmd_tiny_center(d, 64, 27, "THE FORGE AWAITS", 12);
        }
        break;
    default: {
        static const char *const tips[] = {
            "DROP 3 TARGETS: LOCK", "LOCK 3: MULTIBALL", "K-I-L-I-X: MISSION",
            "6 MISSIONS: OVERLOAD", "PAW LANES: BONUS X",
        };
        unsigned k = (unsigned)(t / 1.6) % 5u;
        pb_dmd_tiny_center(d, 64, 2, "HOW TO PLAY", 15);
        pb_dmd_tiny_center(d, 64, 14, tips[k], 12);
        pb_dmd_tiny_center(d, 64, 25, fmod(t, 1.0) < 0.6 ? "PRESS START" : "", 9);
        break;
    }
    }
}

void pb_dmd_initials(pb_dmd *d, const kilix_initials *in, uint64_t score, unsigned rank,
                     unsigned player, double t)
{
    char line[48], s[24];
    unsigned i;
    pb_dmd_clear(d);
    format_commas(score, s, sizeof(s));
    snprintf(line, sizeof(line), "P%u  HIGH SCORE #%u", player + 1u, rank + 1u);
    pb_dmd_tiny_center(d, 64, 0, line, 12);
    for (i = 0; i < in->length; ++i) {
        char ch[2] = {in->text[i] ? in->text[i] : ' ', 0};
        int x = 64 - (int)in->length * 9 + (int)i * 18;
        if (ch[0] == ' ') ch[0] = '_';
        if (i == in->cursor && fmod(t, 0.5) < 0.25 && !in->done) {
            pb_dmd_rect(d, x - 1, 22, 16, 1, 15);
        } else {
            pb_dmd_text(d, x, 7, ch, i == in->cursor ? 15 : 10, 1);
        }
        if (i == in->cursor) pb_dmd_rect(d, x - 1, 22, 16, 1, 12);
    }
    pb_dmd_tiny_center(d, 64, 26, s, 9);
}

/* ---- screen drawing ----------------------------------------------------- */

void pb_dmd_draw(sr_canvas *c, const pb_dmd *d, int x0, int y0, int w, int h, uint32_t rgb)
{
    double pitch = fmin((double)w / PB_DMD_W, (double)h / PB_DMD_H);
    double ox = x0 + ((double)w - pitch * PB_DMD_W) * 0.5, oy = y0 + ((double)h - pitch * PB_DMD_H) * 0.5;
    double r = pitch * 0.42;
    double rr = (rgb >> 16) & 255, gg = (rgb >> 8) & 255, bb = rgb & 255;
    int x, y;
    if (pitch <= 0.0) return;
    sr_fill_rect(c, (float)(ox - pitch), (float)(oy - pitch), (float)(pitch * (PB_DMD_W + 2)),
                 (float)(pitch * (PB_DMD_H + 2)), 0x0b0604u, 1.0f);
    sr_stroke_round_rect(c, (float)(ox - pitch * 1.5), (float)(oy - pitch * 1.5), (float)(pitch * (PB_DMD_W + 3)),
                         (float)(pitch * (PB_DMD_H + 3)), (float)(pitch * 1.2), (float)fmax(1.0, pitch * 0.5),
                         0x5a3a1eu, 1.0f);
    for (y = 0; y < PB_DMD_H; ++y)
        for (x = 0; x < PB_DMD_W; ++x) {
            unsigned lv = d->px[y][x];
            double k = lv ? 0.14 + 0.86 * (lv / 15.0) : 0.085;
            uint32_t col = ((uint32_t)(rr * k) << 16) | ((uint32_t)(gg * k) << 8) | (uint32_t)(bb * k);
            double cx = ox + (x + 0.5) * pitch, cy = oy + (y + 0.5) * pitch;
            if (pitch < 2.5) {
                sr_fill_rect(c, (float)(cx - pitch * 0.5), (float)(cy - pitch * 0.5), (float)pitch,
                             (float)pitch, col, lv ? 1.0f : 0.5f);
            } else {
                sr_fill_circle(c, (float)cx, (float)cy, (float)r, col, 1.0f);
            }
        }
    /* soft glow over lit areas */
    if (pitch >= 3.0) {
        for (y = 0; y < PB_DMD_H; y += 2)
            for (x = 0; x < PB_DMD_W; x += 2) {
                unsigned lv = d->px[y][x];
                if (lv >= 10) pb_glow(c, ox + (x + 0.5) * pitch, oy + (y + 0.5) * pitch, pitch * 2.2, rgb, 0.05);
            }
    }
}
