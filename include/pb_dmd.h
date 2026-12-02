#ifndef PB_DMD_H_INCLUDED
#define PB_DMD_H_INCLUDED

/* 128x32 dot-matrix display: 16 brightness levels per dot, composed by
 * the game and drawn onto the screen as glowing round dots. */

#include "pb_game.h"
#include "pb_render.h"
#include "kilix_game_scores.h"

#include <stdint.h>

typedef struct pb_dmd {
    uint8_t px[PB_DMD_H][PB_DMD_W];   /* 0..15 */
} pb_dmd;

void pb_dmd_clear(pb_dmd *d);
void pb_dmd_set(pb_dmd *d, int x, int y, uint8_t level);
void pb_dmd_rect(pb_dmd *d, int x, int y, int w, int h, uint8_t level);
void pb_dmd_frame(pb_dmd *d, int x, int y, int w, int h, uint8_t level);
/* 3x5 font, 4 px advance. */
int pb_dmd_tiny_width(const char *s);
void pb_dmd_tiny(pb_dmd *d, int x, int y, const char *s, uint8_t level);
void pb_dmd_tiny_center(pb_dmd *d, int cx, int y, const char *s, uint8_t level);
/* 7x14 font, 8 px advance per scale. */
int pb_dmd_text_width(const char *s, int scale);
void pb_dmd_text(pb_dmd *d, int x, int y, const char *s, uint8_t level, int scale);
void pb_dmd_text_center(pb_dmd *d, int cx, int y, const char *s, uint8_t level, int scale);
/* Segmented score digits with thousands separators, centred at cx. */
void pb_dmd_score(pb_dmd *d, int cx, int y, int height, uint64_t score, uint8_t level);
/* Gray sprite blit (0..255 source), optional horizontal flip. */
void pb_dmd_sprite(pb_dmd *d, const uint8_t *gray, int stride, int sx, int sy, int w, int h,
                   int x, int y, bool flip, uint8_t level);

/* What the DMD shows during play: score screen, mode status or messages. */
void pb_dmd_game(pb_dmd *d, const pb_game *game, const pb_art *art, double time);

typedef enum pb_attract_page {
    PB_ATTRACT_TITLE = 0,
    PB_ATTRACT_PRESENTS,
    PB_ATTRACT_SCORES,
    PB_ATTRACT_LAST,
    PB_ATTRACT_RULES,
    PB_ATTRACT_PAGE_COUNT
} pb_attract_page;

void pb_dmd_attract(pb_dmd *d, unsigned page, double page_time, const pb_art *art,
                    const kilix_score_table *scores, const pb_game *last_game);
/* Initials entry screen. */
void pb_dmd_initials(pb_dmd *d, const kilix_initials *in, uint64_t score, unsigned rank,
                     unsigned player, double time);

/* Draws the DMD as glowing dots into a screen rectangle. */
void pb_dmd_draw(sr_canvas *c, const pb_dmd *d, int x, int y, int w, int h, uint32_t rgb);

#endif
