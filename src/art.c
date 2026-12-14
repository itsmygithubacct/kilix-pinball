#include "pb_render.h"
#include "pb_paths.h"

#include "kilix_assets.h"

#include <string.h>

static bool load_png(const char *relative, kilix_asset_image *image)
{
    char path[4096];
    kilix_asset_limits limits;
    kilix_asset_limits_init(&limits);
    if (!pb_data_path(relative, path, sizeof(path))) return false;
    return kilix_asset_image_load_png(image, path, &limits) == KILIX_ASSET_OK;
}

/* Straight-alpha RGBA8 -> premultiplied 0xAARRGGBB canvas. */
static bool load_canvas(sr_canvas *canvas, const char *relative)
{
    kilix_asset_image image = {0};
    uint32_t x, y;
    if (!load_png(relative, &image)) return false;
    if (!sr_canvas_init(canvas, (int)image.width, (int)image.height)) {
        kilix_asset_image_clear(&image);
        return false;
    }
    for (y = 0; y < image.height; ++y) {
        const uint8_t *row = image.pixels + (size_t)y * image.stride;
        for (x = 0; x < image.width; ++x) {
            uint32_t r = row[4 * x], g = row[4 * x + 1], b = row[4 * x + 2], a = row[4 * x + 3];
            r = (r * a + 127u) / 255u;
            g = (g * a + 127u) / 255u;
            b = (b * a + 127u) / 255u;
            canvas->px[(size_t)y * image.width + x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    kilix_asset_image_clear(&image);
    return true;
}

static bool load_gray(uint8_t *out, uint32_t w, uint32_t h, const char *relative)
{
    kilix_asset_image image = {0};
    uint32_t x, y;
    if (!load_png(relative, &image)) return false;
    if (image.width != w || image.height != h) {
        kilix_asset_image_clear(&image);
        return false;
    }
    for (y = 0; y < h; ++y)
        for (x = 0; x < w; ++x) {
            const uint8_t *p = image.pixels + (size_t)y * image.stride + 4u * x;
            out[y * w + x] = (uint8_t)(((unsigned)p[0] + p[1] + p[2]) / 3u * p[3] / 255u);
        }
    kilix_asset_image_clear(&image);
    return true;
}

bool pb_art_load(pb_art *art)
{
    struct { sr_canvas *canvas; const char *path; } items[] = {
        {&art->cabinet, "assets/art/cabinet.png"},
        {&art->playfield, "assets/art/playfield.png"},
        {&art->backglass, "assets/art/backglass.png"},
        {&art->bumper_cap, "assets/art/bumper_cap.png"},
        {&art->scoop, "assets/art/scoop_forge.png"},
        {&art->face, "assets/art/kilix_face.png"},
    };
    size_t i;
    memset(art, 0, sizeof(*art));
    for (i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        if (load_canvas(items[i].canvas, items[i].path)) ++art->loaded;
        else ++art->missing;
    }
    art->dmd_kilix_ok = load_gray(art->dmd_kilix, 32, 32, "assets/dmd/kilix.png");
    art->dmd_run_ok = load_gray(art->dmd_run, 96, 24, "assets/dmd/kilix_run.png");
    art->dmd_gear_ok = load_gray(art->dmd_gear, 24, 24, "assets/dmd/gear.png");
    art->loaded += (art->dmd_kilix_ok ? 1u : 0u) + (art->dmd_run_ok ? 1u : 0u) + (art->dmd_gear_ok ? 1u : 0u);
    art->missing += (art->dmd_kilix_ok ? 0u : 1u) + (art->dmd_run_ok ? 0u : 1u) + (art->dmd_gear_ok ? 0u : 1u);
    return art->missing == 0u;
}

void pb_art_free(pb_art *art)
{
    sr_canvas_free(&art->cabinet);
    sr_canvas_free(&art->playfield);
    sr_canvas_free(&art->backglass);
    sr_canvas_free(&art->bumper_cap);
    sr_canvas_free(&art->scoop);
    sr_canvas_free(&art->face);
}
