#ifndef PB_RENDER_H
#define PB_RENDER_H

#include "pb_physics.h"
#include "pb_table.h"
#include "soft_raster.h"

#include <stdbool.h>
#include <stdint.h>

#define PB_DMD_W 128
#define PB_DMD_H 32

/* Decoded artwork. Missing files leave a canvas empty; the renderer then
 * falls back to procedural drawing, so the game always runs. */
typedef struct pb_art {
    sr_canvas playfield;
    sr_canvas backglass;
    sr_canvas cabinet;
    sr_canvas bumper_cap;
    sr_canvas scoop;
    sr_canvas face;
    uint8_t dmd_kilix[32 * 32];
    uint8_t dmd_run[96 * 24];
    uint8_t dmd_gear[24 * 24];
    bool dmd_kilix_ok, dmd_run_ok, dmd_gear_ok;
    unsigned loaded, missing;
} pb_art;

bool pb_art_load(pb_art *art);
void pb_art_free(pb_art *art);

/* Screen layout derived from the canvas size. */
typedef struct pb_layout {
    int width, height;
    double scale;              /* pixels per millimetre */
    double table_x, table_y;   /* screen position of table (0,0) */
    int table_w, table_h;      /* pixels */
    int left_x, left_y, left_w, left_h;     /* backglass / score panel */
    int right_x, right_y, right_w, right_h; /* DMD / goals panel */
    int dmd_x, dmd_y, dmd_w, dmd_h;         /* DMD on screen */
    bool portrait;             /* DMD stacked above the table */
    bool compact;              /* tiny window: minimal panels */
} pb_layout;

void pb_layout_compute(pb_layout *layout, int width, int height);

/* Lamp states and light-show overlays supplied by the rules. */
typedef struct pb_lamp_view {
    uint8_t state[PB_LAMP_COUNT];   /* pb_lamp_state */
    float boost[PB_LAMP_COUNT];     /* 0..1 extra brightness from light shows */
} pb_lamp_view;

typedef struct pb_playfield_view {
    const pb_world *world;
    const pb_lamp_view *lamps;
    double time;          /* seconds, for blinking and animation */
    double shake_x, shake_y;
    float flash;          /* 0..1 white flash */
    uint32_t flash_color;
    bool gi_on;           /* general illumination (off when tilted) */
    bool attract;
} pb_playfield_view;

typedef struct pb_renderer {
    pb_layout layout;
    sr_canvas static_layer;   /* table art + fixed parts at layout scale */
    sr_canvas art_scaled;     /* backglass at panel size */
    sr_canvas bumper_scaled;
    sr_canvas scoop_scaled;
    sr_canvas face_scaled;
    int art_scaled_w, art_scaled_h;
    bool static_valid;
    const pb_art *art;
} pb_renderer;

void pb_renderer_init(pb_renderer *renderer, const pb_art *art);
void pb_renderer_free(pb_renderer *renderer);
/* Recomputes layout and caches when the size changes. */
bool pb_renderer_resize(pb_renderer *renderer, int width, int height);
void pb_render_playfield(pb_renderer *renderer, sr_canvas *canvas,
                         const pb_playfield_view *view);

/* Helpers shared with the UI renderer. */
void pb_glow(sr_canvas *c, double x, double y, double radius, uint32_t rgb, double intensity);
void pb_add_rect(sr_canvas *c, int x, int y, int w, int h, uint32_t rgb, double intensity);
void pb_scale_canvas_area(const sr_canvas *src, sr_canvas *dst, int w, int h);
void pb_darken(sr_canvas *c, int x, int y, int w, int h, double keep);

#endif
