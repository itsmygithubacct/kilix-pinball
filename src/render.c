/* Playfield rendering into a soft-raster canvas (0xAARRGGBB). */
#include "pb_render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PB_PI 3.14159265358979323846

/* ------------------------------------------------------------------ */
/* Pixel helpers                                                        */

static inline uint32_t px_add(uint32_t dst, double r, double g, double b)
{
    double dr = (double)((dst >> 16) & 255u) + r, dg = (double)((dst >> 8) & 255u) + g,
           db = (double)(dst & 255u) + b;
    if (dr > 255.0) dr = 255.0;
    if (dg > 255.0) dg = 255.0;
    if (db > 255.0) db = 255.0;
    return 0xff000000u | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
}

void pb_glow(sr_canvas *c, double x, double y, double radius, uint32_t rgb, double intensity)
{
    int x0, y0, x1, y1, ix, iy;
    double cr = (double)((rgb >> 16) & 255u), cg = (double)((rgb >> 8) & 255u),
           cb = (double)(rgb & 255u), inv;
    if (c == NULL || c->px == NULL || radius < 0.5 || intensity <= 0.0) return;
    x0 = (int)floor(x - radius); y0 = (int)floor(y - radius);
    x1 = (int)ceil(x + radius); y1 = (int)ceil(y + radius);
    if (x0 < c->clip_x0) x0 = c->clip_x0;
    if (y0 < c->clip_y0) y0 = c->clip_y0;
    if (x1 > c->clip_x1) x1 = c->clip_x1;
    if (y1 > c->clip_y1) y1 = c->clip_y1;
    inv = 1.0 / (radius * radius);
    for (iy = y0; iy < y1; ++iy) {
        double dy = (double)iy + 0.5 - y;
        uint32_t *row = c->px + (size_t)iy * (size_t)c->w;
        for (ix = x0; ix < x1; ++ix) {
            double dx = (double)ix + 0.5 - x, d2 = (dx * dx + dy * dy) * inv, k;
            if (d2 >= 1.0) continue;
            k = (1.0 - d2);
            k = k * k * intensity;
            row[ix] = px_add(row[ix], cr * k, cg * k, cb * k);
        }
    }
}

void pb_add_rect(sr_canvas *c, int x, int y, int w, int h, uint32_t rgb, double intensity)
{
    int ix, iy;
    double r = (double)((rgb >> 16) & 255u) * intensity, g = (double)((rgb >> 8) & 255u) * intensity,
           b = (double)(rgb & 255u) * intensity;
    if (c == NULL || c->px == NULL) return;
    for (iy = y < c->clip_y0 ? c->clip_y0 : y; iy < y + h && iy < c->clip_y1; ++iy)
        for (ix = x < c->clip_x0 ? c->clip_x0 : x; ix < x + w && ix < c->clip_x1; ++ix)
            c->px[(size_t)iy * (size_t)c->w + (size_t)ix] =
                px_add(c->px[(size_t)iy * (size_t)c->w + (size_t)ix], r, g, b);
}

void pb_darken(sr_canvas *c, int x, int y, int w, int h, double keep)
{
    int ix, iy;
    if (c == NULL || c->px == NULL) return;
    for (iy = y < 0 ? 0 : y; iy < y + h && iy < c->h; ++iy)
        for (ix = x < 0 ? 0 : x; ix < x + w && ix < c->w; ++ix) {
            uint32_t p = c->px[(size_t)iy * (size_t)c->w + (size_t)ix];
            c->px[(size_t)iy * (size_t)c->w + (size_t)ix] = 0xff000000u | (sr_scale_rgb(p, (float)keep) & 0xffffffu);
        }
}

/* Area-averaging downscale / bilinear upscale into a freshly allocated dst. */
void pb_scale_canvas_area(const sr_canvas *src, sr_canvas *dst, int w, int h)
{
    int x, y;
    double fx, fy;
    sr_canvas_free(dst);
    if (src == NULL || src->px == NULL || w <= 0 || h <= 0 || !sr_canvas_init(dst, w, h)) return;
    fx = (double)src->w / (double)w;
    fy = (double)src->h / (double)h;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            double a = 0, r = 0, g = 0, b = 0, n = 0;
            if (fx > 1.0 || fy > 1.0) {
                int sx0 = (int)floor(x * fx), sx1 = (int)ceil((x + 1) * fx);
                int sy0 = (int)floor(y * fy), sy1 = (int)ceil((y + 1) * fy), sx, sy;
                if (sx1 > src->w) sx1 = src->w;
                if (sy1 > src->h) sy1 = src->h;
                for (sy = sy0; sy < sy1; ++sy)
                    for (sx = sx0; sx < sx1; ++sx) {
                        uint32_t p = src->px[(size_t)sy * (size_t)src->w + (size_t)sx];
                        a += (double)(p >> 24); r += (double)((p >> 16) & 255u);
                        g += (double)((p >> 8) & 255u); b += (double)(p & 255u); n += 1.0;
                    }
            } else {
                double sx = (x + 0.5) * fx - 0.5, sy = (y + 0.5) * fy - 0.5;
                int x0 = (int)floor(sx), y0 = (int)floor(sy), i, j;
                double tx = sx - x0, ty = sy - y0;
                for (j = 0; j < 2; ++j)
                    for (i = 0; i < 2; ++i) {
                        int px = x0 + i, py = y0 + j;
                        double wgt = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
                        uint32_t p;
                        if (px < 0) px = 0;
                        if (py < 0) py = 0;
                        if (px >= src->w) px = src->w - 1;
                        if (py >= src->h) py = src->h - 1;
                        p = src->px[(size_t)py * (size_t)src->w + (size_t)px];
                        a += wgt * (double)(p >> 24); r += wgt * (double)((p >> 16) & 255u);
                        g += wgt * (double)((p >> 8) & 255u); b += wgt * (double)(p & 255u); n += wgt;
                    }
            }
            if (n <= 0) n = 1;
            dst->px[(size_t)y * (size_t)w + (size_t)x] =
                ((uint32_t)(a / n + 0.5) << 24) | ((uint32_t)(r / n + 0.5) << 16) |
                ((uint32_t)(g / n + 0.5) << 8) | (uint32_t)(b / n + 0.5);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Layout                                                               */

void pb_layout_compute(pb_layout *L, int width, int height)
{
    double margin, avail_h, avail_w, scale_h, scale_w;
    memset(L, 0, sizeof(*L));
    L->width = width;
    L->height = height;
    margin = fmax(4.0, (double)height * 0.012);
    avail_h = (double)height - 2.0 * margin;
    scale_h = avail_h / (PB_TABLE_H + 68.0);
    /* Landscape: table centred between a backglass panel and a DMD panel. */
    if ((double)width >= (PB_TABLE_W * scale_h) + 2.0 * fmax(150.0, (double)height * 0.28)) {
        double panel;
        L->scale = scale_h;
        L->table_w = (int)lround(PB_TABLE_W * L->scale);
        L->table_h = (int)lround(PB_TABLE_H * L->scale);
        L->table_x = floor(((double)width - (double)L->table_w) * 0.5);
        L->table_y = floor(margin + 8.0 * L->scale);
        panel = floor((double)L->table_x - 2.0 * margin);
        L->left_x = (int)margin;
        L->left_y = (int)margin;
        L->left_w = (int)panel;
        L->left_h = (int)avail_h;
        L->right_x = (int)(L->table_x + L->table_w + margin);
        L->right_y = (int)margin;
        L->right_w = (int)panel;
        L->right_h = (int)avail_h;
        /* The display and glass share one framed backbox in the left wing. */
        L->dmd_w = (int)fmin(panel - 12, avail_h * 0.54);
        L->dmd_h = L->dmd_w / 4;
        L->dmd_x = L->left_x + (L->left_w - L->dmd_w) / 2;
        L->dmd_y = L->left_y + 6 + L->dmd_w * 3 / 4;
        return;
    }
    /* Portrait / narrow: DMD strip above the table. */
    L->portrait = true;
    avail_w = (double)width - 2.0 * margin;
    {
        double dmd_h = fmin(avail_w / 4.0, (double)height * 0.16);
        L->dmd_h = (int)dmd_h;
        L->dmd_w = L->dmd_h * 4;
        L->dmd_x = (width - L->dmd_w) / 2;
        L->dmd_y = (int)margin;
        avail_h = (double)height - dmd_h - 3.0 * margin;
        scale_h = avail_h / (PB_TABLE_H + 68.0);
        scale_w = avail_w / (PB_TABLE_W + 20.0);
        L->scale = fmin(scale_h, scale_w);
        L->table_w = (int)lround(PB_TABLE_W * L->scale);
        L->table_h = (int)lround(PB_TABLE_H * L->scale);
        L->table_x = floor(((double)width - (double)L->table_w) * 0.5);
        L->table_y = floor(dmd_h + 2.0 * margin + 8.0 * L->scale);
        L->compact = L->table_w < 220;
        /* Side gutters (if any) host compact status text. */
        L->left_x = 0; L->left_y = (int)L->table_y;
        L->left_w = (int)L->table_x - (int)margin; L->left_h = L->table_h;
        L->right_x = (int)(L->table_x + L->table_w + margin); L->right_y = (int)L->table_y;
        L->right_w = width - L->right_x; L->right_h = L->table_h;
    }
}

/* ------------------------------------------------------------------ */
/* Coordinate helpers                                                   */

typedef struct xf {
    double ox, oy, s;
} xf;

static inline double X(const xf *t, double x) { return t->ox + x * t->s; }
static inline double Y(const xf *t, double y) { return t->oy + y * t->s; }

static void rail(sr_canvas *c, const xf *t, kilix_vec2 a, kilix_vec2 b, double r,
                 uint32_t base, uint32_t hi)
{
    float w = (float)fmax(1.4, 2.0 * r * t->s);
    sr_line(c, (float)X(t, a.x) + 1.0f, (float)Y(t, a.y) + 1.5f, (float)X(t, b.x) + 1.0f,
            (float)Y(t, b.y) + 1.5f, w, 0x000000u, 0.45f, 0, 0);
    sr_line(c, (float)X(t, a.x), (float)Y(t, a.y), (float)X(t, b.x), (float)Y(t, b.y), w, base, 1.0f, 0, 0);
    sr_line(c, (float)X(t, a.x) - 0.3f * w * 0.3f, (float)Y(t, a.y) - 0.3f * w * 0.3f,
            (float)X(t, b.x) - 0.3f * w * 0.3f, (float)Y(t, b.y) - 0.3f * w * 0.3f,
            (float)fmax(1.0, w * 0.35), hi, 0.85f, 0, 0);
}

static void arc_rail(sr_canvas *c, const xf *t, const kilix_arc2d *a, uint32_t base, uint32_t hi)
{
    unsigned i, n = 48u;
    for (i = 0; i < n; ++i) {
        double t0 = a->start + a->sweep * (double)i / (double)n;
        double t1 = a->start + a->sweep * (double)(i + 1u) / (double)n;
        kilix_vec2 p0 = kilix_v2(a->center.x + cos(t0) * a->radius, a->center.y + sin(t0) * a->radius);
        kilix_vec2 p1 = kilix_v2(a->center.x + cos(t1) * a->radius, a->center.y + sin(t1) * a->radius);
        rail(c, t, p0, p1, a->thickness, base, hi);
    }
}

static void fill_poly_mm(sr_canvas *c, const xf *t, const double *xy, unsigned n, uint32_t rgb, float alpha)
{
    float xs[64], ys[64];
    unsigned i;
    if (n > 64u) n = 64u;
    for (i = 0; i < n; ++i) {
        xs[i] = (float)X(t, xy[2 * i]);
        ys[i] = (float)Y(t, xy[2 * i + 1]);
    }
    sr_fill_polygon_aa(c, xs, ys, n, rgb, alpha);
}

static double mxr(double x) { return 2.0 * PB_TABLE_CENTER_X - x; }

/* ------------------------------------------------------------------ */
/* Static layer                                                         */

static void draw_static(pb_renderer *R, const pb_world *w)
{
    sr_canvas *c = &R->static_layer;
    const pb_layout *L = &R->layout;
    xf t = {L->table_x, L->table_y, L->scale};
    xf *tp = &t;
    uint32_t i;
    sr_clear(c, 0x06070au);
    /* Cabinet surround: dark wood/metal frame around the playfield. */
    sr_fill_round_rect(c, (float)(L->table_x - 10.0 * L->scale), (float)(L->table_y - 10.0 * L->scale),
                       (float)(L->table_w + 20.0 * L->scale), (float)(L->table_h + 14.0 * L->scale),
                       (float)(14.0 * L->scale), 0x1b1410u, 1.0f);
    sr_stroke_round_rect(c, (float)(L->table_x - 10.0 * L->scale), (float)(L->table_y - 10.0 * L->scale),
                         (float)(L->table_w + 20.0 * L->scale), (float)(L->table_h + 14.0 * L->scale),
                         (float)(14.0 * L->scale), (float)fmax(1.0, 2.0 * L->scale), 0x8a5a2eu, 0.9f);
    /* Playfield art. */
    if (R->art && R->art->playfield.px) {
        sr_canvas scaled = {0};
        pb_scale_canvas_area(&R->art->playfield, &scaled, L->table_w, L->table_h);
        if (scaled.px) {
            sr_blit(c, &scaled, (int)L->table_x, (int)L->table_y);
            sr_canvas_free(&scaled);
        }
        pb_darken(c, (int)L->table_x, (int)L->table_y, L->table_w, L->table_h, 0.78);
    } else {
        sr_fill_rect(c, (float)L->table_x, (float)L->table_y, (float)L->table_w, (float)L->table_h, 0x141820u, 1.0f);
    }
    /* Mask outside the top arch. */
    {
        int y, x;
        for (y = 0; y < L->table_h && y < (int)(262.0 * L->scale); ++y) {
            double my = (double)y / L->scale;
            for (x = 0; x < L->table_w; ++x) {
                double mxv = (double)x / L->scale, dx = mxv - 260.0, dy = my - 262.0;
                if (dx * dx + dy * dy > 256.0 * 256.0) {
                    int sx = (int)L->table_x + x, sy = (int)L->table_y + y;
                    if (sx >= 0 && sy >= 0 && sx < c->w && sy < c->h)
                        c->px[(size_t)sy * (size_t)c->w + (size_t)sx] = 0xff19272du;
                }
            }
        }
    }
    /* Shooter lane channel. */
    sr_fill_rect(c, (float)X(tp, 474), (float)Y(tp, 300), (float)(34 * t.s), (float)(760 * t.s), 0x15171bu, 0.85f);
    /* Outlane troughs and apron plates. */
    {
        static const double apron_l[] = {54, 886, 136, 948, 150, 970, 196, 1068, 54, 1068};
        double apron_r[10];
        unsigned k;
        for (k = 0; k < 5u; ++k) { apron_r[2 * k] = mxr(apron_l[2 * k]); apron_r[2 * k + 1] = apron_l[2 * k + 1]; }
        fill_poly_mm(c, tp, apron_l, 5, 0x20303au, 0.96f);
        fill_poly_mm(c, tp, apron_r, 5, 0x20303au, 0.96f);
        sr_fill_rect(c, (float)X(tp, 196), (float)Y(tp, 1040), (float)(90 * t.s), (float)(30 * t.s), 0x0c0a08u, 0.9f);
        sr_fill_rect(c, (float)X(tp, 12), (float)Y(tp, 900), (float)(34 * t.s), (float)(170 * t.s), 0x0e0c0bu, 0.6f);
        sr_fill_rect(c, (float)X(tp, mxr(46)), (float)Y(tp, 900), (float)(34 * t.s), (float)(170 * t.s), 0x0e0c0bu, 0.6f);
    }
    /* The active edge and adjoining rubber locate each triangular plastic. */
    for (i = 0; i < w->collider_count; ++i) {
        const pb_collider *sling = &w->colliders[i];
        if (sling->kind != PB_COL_SLING) continue;
        kilix_vec2 a = sling->capsule.a, b = sling->capsule.b;
        for (unsigned j = 0; j < w->collider_count; ++j) {
            const pb_collider *edge = &w->colliders[j];
            if (edge->kind != PB_COL_RUBBER || edge->shape != PB_SHAPE_CAPSULE ||
                kilix_v2_length(kilix_v2_sub(edge->capsule.a, a)) > 0.01) continue;
            kilix_vec2 corner = edge->capsule.b;
            double plate[] = {a.x, a.y, corner.x, corner.y, b.x, b.y};
            fill_poly_mm(c, tp, plate, 3, 0xb45127u, 1.0f);
            for (int stripe = 1; stripe <= 3; ++stripe) {
                double u = stripe * 0.18;
                kilix_vec2 start = kilix_v2_add(corner, kilix_v2_scale(kilix_v2_sub(a, corner), u));
                kilix_vec2 end = kilix_v2_add(corner, kilix_v2_scale(kilix_v2_sub(b, corner), u));
                rail(c, tp, start, end, 1.5, 0x93361du, 0xffda87u);
            }
            break;
        }
    }
    /* Core pit and scoop hole. */
    sr_fill_circle(c, (float)X(tp, w->core_center.x), (float)Y(tp, 486), (float)(34 * t.s), 0x120806u, 0.95f);
    sr_fill_rect(c, (float)X(tp, 209), (float)Y(tp, 486), (float)(64 * t.s), (float)(70 * t.s), 0x120806u, 0.95f);
    sr_fill_circle(c, (float)X(tp, w->scoop_center.x), (float)Y(tp, w->scoop_center.y), (float)(22 * t.s), 0x0b0605u, 1.0f);
    /* Screenprinted mission dial and bonus strip under their lamp lenses. */
    const pb_lamp_def *dial = &pb_lamp_defs[PB_LAMP_WIZARD];
    const pb_lamp_def *top = &pb_lamp_defs[PB_LAMP_MISSION_0];
    float dial_r = (float)((dial->y - top->y + top->size + 4) * t.s);
    float dcx = (float)X(tp, dial->x), dcy = (float)Y(tp, dial->y);
    sr_fill_circle(c, dcx, dcy, dial_r, 0x15282bu, 0.91f);
    sr_ring(c, dcx, dcy, dial_r, (float)(2*t.s), 0xe1af66u, 1);
    sr_ring(c, dcx, dcy, dial_r * 0.51f, (float)(2*t.s), 0xad8754u, 1);
    const pb_lamp_def *first = &pb_lamp_defs[PB_LAMP_MULT_2], *last = &pb_lamp_defs[PB_LAMP_MULT_10];
    sr_fill_round_rect(c, (float)X(tp, first->x-12), (float)Y(tp, first->y-12),
                       (float)((last->x-first->x+24)*t.s), (float)(36*t.s),
                       (float)(12*t.s), 0x142528u, 0.89f);
    /* Lane guides, rails, posts. */
    for (i = 0; i < w->collider_count; ++i) {
        const pb_collider *k = &w->colliders[i];
        if (!(k->layers & PB_LAYER_FIELD) || !k->visible) continue;
        if (k->kind == PB_COL_WALL) {
            if (k->shape == PB_SHAPE_CAPSULE) rail(c, tp, k->capsule.a, k->capsule.b, k->capsule.radius, 0x5c636eu, 0xc7ced6u);
            else if (k->shape == PB_SHAPE_ARC) arc_rail(c, tp, &k->arc, 0x5c636eu, 0xc7ced6u);
        } else if (k->kind == PB_COL_RUBBER) {
            if (k->shape == PB_SHAPE_CIRCLE) {
                sr_fill_circle(c, (float)X(tp, k->center.x) + 1.0f, (float)Y(tp, k->center.y) + 1.5f,
                               (float)(k->radius * t.s), 0x000000u, 0.4f);
                sr_fill_circle(c, (float)X(tp, k->center.x), (float)Y(tp, k->center.y),
                               (float)(k->radius * t.s), 0xe9e2d2u, 1.0f);
                sr_fill_circle(c, (float)X(tp, k->center.x), (float)Y(tp, k->center.y),
                               (float)(k->radius * t.s * 0.55), 0xb8862eu, 1.0f);
            } else if (k->shape == PB_SHAPE_CAPSULE) {
                rail(c, tp, k->capsule.a, k->capsule.b, k->capsule.radius, 0xd9d1c0u, 0xffffffu);
            }
        }
    }
    /* Polished side rails continue into a full-width lockdown plate. */
    for (int side = 0; side < 2; ++side) {
        double x = side ? PB_TABLE_W + 5 : -5;
        rail(c, tp, kilix_v2(x, 0), kilix_v2(x, PB_TABLE_H + 5),
             4.5, 0x586369u, 0xe5dcc8u);
    }
    int bar_x = (int)X(tp, -9), bar_y = (int)Y(tp, PB_TABLE_H + 4);
    int bar_w = (int)lround((PB_TABLE_W + 18) * t.s), bar_h = (int)lround(48 * t.s);
    sr_fill_rect(c, (float)bar_x, (float)bar_y, (float)bar_w, (float)bar_h, 0x273441u, 1);
    if (R->art && R->art->cabinet.px) {
        sr_canvas plate = {0};
        pb_scale_canvas_area(&R->art->cabinet, &plate, bar_w, bar_h);
        if (plate.px) sr_blit(c, &plate, bar_x, bar_y);
        sr_canvas_free(&plate);
    }
    if (bar_w >= 115) {
        int font_scale = bar_w >= 400 ? 2 : 1;
        sr_text_center_in(SR_FONT_COMPACT_7X14, c, (float)(bar_x + bar_w / 2),
                          (float)(bar_y + bar_h / 2 - 7 * font_scale), "CLOCKWORK CAVERN",
                          0xffdb94u, 1, font_scale);
    }
}

bool pb_renderer_resize(pb_renderer *R, int width, int height)
{
    if (width < 32 || height < 32) return false;
    if (R->static_valid && R->layout.width == width && R->layout.height == height) return true;
    pb_layout_compute(&R->layout, width, height);
    sr_canvas_free(&R->static_layer);
    if (!sr_canvas_init(&R->static_layer, width, height)) return false;
    R->static_valid = false;
    if (R->art) {
        int bump = (int)lround(40.0 * R->layout.scale), scoop = (int)lround(56.0 * R->layout.scale);
        if (R->art->bumper_cap.px) pb_scale_canvas_area(&R->art->bumper_cap, &R->bumper_scaled, bump, bump);
        if (R->art->scoop.px) pb_scale_canvas_area(&R->art->scoop, &R->scoop_scaled, scoop, scoop);
    }
    return true;
}

void pb_renderer_init(pb_renderer *R, const pb_art *art)
{
    memset(R, 0, sizeof(*R));
    R->art = art;
}

void pb_renderer_free(pb_renderer *R)
{
    sr_canvas_free(&R->static_layer);
    sr_canvas_free(&R->art_scaled);
    sr_canvas_free(&R->bumper_scaled);
    sr_canvas_free(&R->scoop_scaled);
    sr_canvas_free(&R->face_scaled);
    memset(R, 0, sizeof(*R));
}

/* ------------------------------------------------------------------ */
/* Dynamic elements                                                     */

static double lamp_level(const pb_playfield_view *v, unsigned lamp)
{
    double level = 0.0, boost;
    uint8_t s = v->lamps ? v->lamps->state[lamp] : PB_LAMP_OFF;
    switch (s) {
    case PB_LAMP_ON: level = 1.0; break;
    case PB_LAMP_BLINK: level = fmod(v->time, 0.6) < 0.32 ? 1.0 : 0.0; break;
    case PB_LAMP_FAST: level = fmod(v->time, 0.18) < 0.09 ? 1.0 : 0.0; break;
    default: level = 0.0; break;
    }
    boost = v->lamps ? (double)v->lamps->boost[lamp] : 0.0;
    return fmin(1.0, level + boost);
}

static void star_points(double cx, double cy, double r, float *xs, float *ys)
{
    unsigned i;
    for (i = 0; i < 10u; ++i) {
        double a = -PB_PI / 2.0 + (double)i * PB_PI / 5.0;
        double rr = (i & 1u) ? r * 0.45 : r;
        xs[i] = (float)(cx + cos(a) * rr);
        ys[i] = (float)(cy + sin(a) * rr);
    }
}

static void draw_lamp(sr_canvas *c, const xf *t, const pb_lamp_def *d, double level)
{
    double cx = X(t, d->x), cy = Y(t, d->y), r = d->size * t->s;
    uint32_t off = sr_scale_rgb(d->color, 0.24f);
    uint32_t col = sr_mix(off, d->color, (float)level);
    uint32_t core = sr_mix(col, 0xffffffu, (float)(level * 0.45));
    float xs[12], ys[12];
    switch (d->shape) {
    case PB_LAMP_SHAPE_ARROW: {
        double ca = cos(d->angle), sa = sin(d->angle);
        double tipx = cx + ca * r, tipy = cy + sa * r;
        double bx = cx - ca * r * 0.7, by = cy - sa * r * 0.7;
        xs[0] = (float)tipx; ys[0] = (float)tipy;
        xs[1] = (float)(bx - sa * r * 0.75); ys[1] = (float)(by + ca * r * 0.75);
        xs[2] = (float)(bx + sa * r * 0.75); ys[2] = (float)(by - ca * r * 0.75);
        sr_fill_polygon_aa(c, xs, ys, 3, 0x000000u, 0.55f);
        for (int k = 0; k < 3; ++k) { xs[k] = (float)(cx + (xs[k] - cx) * 0.82); ys[k] = (float)(cy + (ys[k] - cy) * 0.82); }
        sr_fill_polygon_aa(c, xs, ys, 3, core, 1.0f);
        break;
    }
    case PB_LAMP_SHAPE_TRIANGLE:
        xs[0] = (float)cx; ys[0] = (float)(cy - r);
        xs[1] = (float)(cx + r * 0.9); ys[1] = (float)(cy + r * 0.7);
        xs[2] = (float)(cx - r * 0.9); ys[2] = (float)(cy + r * 0.7);
        sr_fill_polygon_aa(c, xs, ys, 3, core, 1.0f);
        break;
    case PB_LAMP_SHAPE_STAR:
        star_points(cx, cy, r * 1.1, xs, ys);
        sr_fill_polygon_aa(c, xs, ys, 10, 0x000000u, 0.5f);
        star_points(cx, cy, r * 0.95, xs, ys);
        sr_fill_polygon_aa(c, xs, ys, 10, core, 1.0f);
        break;
    default:
        sr_fill_circle(c, (float)cx, (float)cy, (float)(r + fmax(1.0, t->s)), 0x000000u, 0.55f);
        sr_fill_circle(c, (float)cx, (float)cy, (float)r, core, 1.0f);
        sr_fill_circle(c, (float)(cx - r * 0.3), (float)(cy - r * 0.35), (float)(r * 0.35), 0xffffffu,
                       (float)(0.12 + level * 0.3));
        break;
    }
    if (d->shape == PB_LAMP_SHAPE_LETTER) {
        if (r >= 6.0) {
            sr_font_id font = r >= 9.0 ? SR_FONT_FIXED_8X16 : SR_FONT_COMPACT_7X14;
            float fh = (float)sr_font_height(font);
            sr_text_center_in(font, c, (float)cx, (float)cy - fh * 0.5f, d->label,
                              level > 0.5 ? 0x102020u : sr_scale_rgb(d->color, 0.7f), 1.0f, 1);
        }
    }
    if (level > 0.01) pb_glow(c, cx, cy, r * 3.2, d->color, 0.55 * level);
}

static void draw_flipper(sr_canvas *c, const xf *t, const pb_flipper *f, bool lit)
{
    kilix_taper2d s = pb_flipper_shape(f);
    kilix_vec2 u = kilix_v2_normalize(kilix_v2_sub(s.b, s.a)), n = kilix_v2_perp(u);
    double L = kilix_v2_length(kilix_v2_sub(s.b, s.a));
    double slope = (s.radius_a - s.radius_b) / L, cosine = sqrt(1.0 - slope * slope);
    double alpha = atan2(cosine, slope);
    float xs[40], ys[40];
    unsigned i, k = 0;
    double shrink;
    for (int pass = 0; pass < 3; ++pass) {
        double ra = s.radius_a, rb = s.radius_b, ox = 0, oy = 0;
        uint32_t color;
        if (pass == 0) { ox = 1.2; oy = 2.0; color = 0x000000u; }
        else if (pass == 1) color = lit ? 0xff6a3au : 0xc8401eu;
        else { shrink = 2.0; ra -= shrink; rb -= shrink * 0.7; color = lit ? 0xfffaf0u : 0xe8e0d0u; }
        k = 0;
        for (i = 0; i <= 16u; ++i) {
            double phi = alpha - 2.0 * alpha * (double)i / 16.0;
            kilix_vec2 d = kilix_v2_add(kilix_v2_scale(u, cos(phi)), kilix_v2_scale(n, sin(phi)));
            xs[k] = (float)(X(t, s.b.x + d.x * rb) + ox);
            ys[k] = (float)(Y(t, s.b.y + d.y * rb) + oy);
            ++k;
        }
        for (i = 0; i <= 16u; ++i) {
            double phi = -alpha - (2.0 * PB_PI - 2.0 * alpha) * (double)i / 16.0;
            kilix_vec2 d = kilix_v2_add(kilix_v2_scale(u, cos(phi)), kilix_v2_scale(n, sin(phi)));
            xs[k] = (float)(X(t, s.a.x + d.x * ra) + ox);
            ys[k] = (float)(Y(t, s.a.y + d.y * ra) + oy);
            ++k;
        }
        sr_fill_polygon_aa(c, xs, ys, k, color, pass == 0 ? 0.45f : 1.0f);
    }
    /* Kilix paw-print badge and the pivot screw. */
    sr_fill_circle(c, (float)X(t, s.a.x), (float)Y(t, s.a.y), (float)(4.0 * t->s), 0x6b6f76u, 1.0f);
    sr_fill_circle(c, (float)X(t, s.a.x), (float)Y(t, s.a.y), (float)(2.2 * t->s), 0xb9c0c8u, 1.0f);
    {
        kilix_vec2 m = kilix_v2_add(s.a, kilix_v2_scale(u, L * 0.55));
        sr_fill_circle(c, (float)X(t, m.x), (float)Y(t, m.y), (float)(2.4 * t->s), 0xd76a2au, 0.9f);
    }
}

static void draw_ball(sr_canvas *c, const xf *t, const pb_ball *b, bool raised, double time)
{
    double cx = X(t, b->p.x), cy = Y(t, b->p.y), r = PB_BALL_R * t->s * (raised ? 1.08 : 1.0);
    double speed = kilix_v2_length(b->v);
    int x0, y0, x1, y1, ix, iy;
    (void)time;
    /* Shadow (offset grows when the ball is up on the ramp). */
    sr_fill_ellipse(c, (float)(cx + r * (raised ? 0.75 : 0.3)), (float)(cy + r * (raised ? 0.9 : 0.4)),
                    (float)(r * 1.05), (float)(r * 0.9), 0x000000u, raised ? 0.35f : 0.5f);
    /* Motion streak. */
    if (speed > 1200.0) {
        kilix_vec2 dir = kilix_v2_scale(b->v, 1.0 / speed);
        double len = fmin(3.0, speed / 1500.0);
        for (int k = 3; k >= 1; --k) {
            double off = r * len * (double)k * 0.5;
            sr_fill_circle(c, (float)(cx - dir.x * off), (float)(cy - dir.y * off), (float)(r * (1.0 - 0.12 * k)),
                           0xc8d2dcu, (float)(0.10 * (4 - k)));
        }
    }
    x0 = (int)floor(cx - r); x1 = (int)ceil(cx + r);
    y0 = (int)floor(cy - r); y1 = (int)ceil(cy + r);
    for (iy = y0; iy < y1; ++iy) {
        if (iy < c->clip_y0 || iy >= c->clip_y1) continue;
        for (ix = x0; ix < x1; ++ix) {
            double dx, dy, d2, nz, shade, edge, rr, gg, bb, env, spec;
            uint32_t *p;
            if (ix < c->clip_x0 || ix >= c->clip_x1) continue;
            dx = ((double)ix + 0.5 - cx) / r;
            dy = ((double)iy + 0.5 - cy) / r;
            d2 = dx * dx + dy * dy;
            if (d2 >= 1.0) continue;
            nz = sqrt(1.0 - d2);
            /* Chrome: reflect a warm sky above and dark floor below. */
            env = -dy * 0.65 + nz * 0.35;
            shade = 0.25 + 0.75 * nz;
            rr = 70 + 150 * fmax(0.0, env) + 40 * shade;
            gg = 74 + 132 * fmax(0.0, env) + 40 * shade;
            bb = 82 + 110 * fmax(0.0, env) + 46 * shade;
            /* Horizon band and amber / teal environment bounce. */
            if (dy > 0.05 && dy < 0.35) { rr *= 0.62; gg *= 0.62; bb *= 0.66; }
            if (dy > 0.35) { rr += 60 * (dy - 0.35); gg += 36 * (dy - 0.35); bb += 10 * (dy - 0.35); }
            if (dx > 0.3) { gg += 30 * (dx - 0.3); bb += 34 * (dx - 0.3); }
            spec = exp(-((dx + 0.38) * (dx + 0.38) + (dy + 0.42) * (dy + 0.42)) * 22.0);
            rr += 255 * spec; gg += 255 * spec; bb += 255 * spec;
            edge = d2 > 0.82 ? (d2 - 0.82) / 0.18 : 0.0;
            rr *= 1.0 - 0.55 * edge; gg *= 1.0 - 0.55 * edge; bb *= 1.0 - 0.5 * edge;
            if (rr > 255) rr = 255;
            if (gg > 255) gg = 255;
            if (bb > 255) bb = 255;
            p = &c->px[(size_t)iy * (size_t)c->w + (size_t)ix];
            {
                double cover = d2 > 0.9 ? fmin(1.0, (1.0 - sqrt(d2)) * r * 1.0 + 0.0) : 1.0;
                uint32_t col = 0xff000000u | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
                if (cover < 1.0) *p = 0xff000000u | (sr_mix(*p, col, (float)fmax(0.0, cover)) & 0xffffffu);
                else *p = col;
            }
        }
    }
}

static void draw_bumper(pb_renderer *R, sr_canvas *c, const xf *t, const pb_collider *k, double lit, double time)
{
    double cx = X(t, k->center.x), cy = Y(t, k->center.y), r = k->radius * t->s;
    (void)time;
    /* The skirt is visible below the elevated cap, even at terminal scale. */
    sr_fill_ellipse(c, (float)(cx + r*0.19), (float)(cy + r*0.31),
                    (float)(r*1.12), (float)r, 0x090b10u, 0.7f);
    sr_fill_circle(c, (float)cx, (float)cy, (float)r, 0x38332cu, 1);
    sr_ring(c, (float)cx, (float)cy, (float)(r*0.94), (float)(r*0.14),
            sr_mix(0xe4c58du, 0xfff4c2u, (float)lit), 1);
    cy -= r * 0.17;
    if (R->bumper_scaled.px) {
        int bw = R->bumper_scaled.w;
        sr_blit_alpha(c, &R->bumper_scaled, (int)lround(cx - bw * 0.5), (int)lround(cy - bw * 0.5), 1.0f);
    } else {
        sr_fill_circle(c, (float)cx, (float)cy, (float)(r * 0.92), 0x9a5a28u, 1.0f);
        sr_fill_circle(c, (float)cx, (float)cy, (float)(r * 0.55), 0xd89a3au, 1.0f);
    }
    pb_glow(c, cx, cy, r * 0.75, 0xffb24au, 0.25 + 0.75 * lit);
    if (lit > 0.01) pb_glow(c, cx, cy, r * 2.6, 0xff9a3au, 0.6 * lit);
}

static kilix_vec2 between(kilix_vec2 a, kilix_vec2 b, double fraction)
{
    return kilix_v2_add(a, kilix_v2_scale(kilix_v2_sub(b, a), fraction));
}

static void draw_ramp(sr_canvas *c, const xf *t, const pb_playfield_view *v)
{
    const pb_world *w = v->world;
    double along = 0.0;
    double lit = fmax(lamp_level(v, PB_LAMP_RAMP), lamp_level(v, PB_LAMP_RAMP_JACKPOT));
    xf shadow = {t->ox + 7 * t->s, t->oy + 11 * t->s, t->s};
    if (w->ramp_points < 2) return;
    for (unsigned i = 1; i < w->ramp_points; ++i) {
        kilix_vec2 l = w->ramp_left[i-1], r = w->ramp_right[i-1];
        kilix_vec2 ln = w->ramp_left[i], rn = w->ramp_right[i];
        double length = kilix_v2_length(kilix_v2_sub(w->ramp_path[i], w->ramp_path[i-1]));
        if (along < w->ramp_apex - 0.01) {
            double quad[] = {l.x,l.y, ln.x,ln.y, rn.x,rn.y, r.x,r.y};
            fill_poly_mm(c, &shadow, quad, 4, 0x080f17u, 0.6f);
            fill_poly_mm(c, t, quad, 4, 0x146366u, 0.90f);
            /* Paired luminous chevrons point along each section of the climb. */
            kilix_vec2 mid = between(l, r, 0.5);
            kilix_vec2 tip = between(mid, between(ln, rn, 0.5), 0.62);
            kilix_vec2 a = between(between(l, ln, 0.34), between(r, rn, 0.34), 0.20);
            kilix_vec2 b = between(between(l, ln, 0.34), between(r, rn, 0.34), 0.80);
            uint32_t ink = sr_mix(0x74b9aau, 0xffe799u, (float)lit);
            rail(c, t, a, tip, 2.3, ink, ink);
            rail(c, t, tip, b, 2.3, ink, ink);
            if (lit > 0) pb_glow(c, X(t, tip.x), Y(t, tip.y), 23*t->s, 0xffac41u, lit*0.55);
        } else {
            /* Two narrow carrying wires leave the orbit visible underneath. */
            for (int wire = 1; wire <= 2; ++wire) {
                double u = wire / 3.0;
                rail(c, t, between(l, r, u), between(ln, rn, u), 1.4, 0x49535eu, 0xaebfc6u);
            }
            rail(c, t, ln, rn, 1.7, 0x605752u, 0xe3b988u);
        }
        rail(c, &shadow, l, ln, 3, 0x18222au, 0x293038u);
        rail(c, &shadow, r, rn, 3, 0x18222au, 0x293038u);
        rail(c, t, l, ln, 3, 0x676267u, 0xffecd1u);
        rail(c, t, r, rn, 3, 0x526573u, 0xe9ffffu);
        along += length;
    }
    kilix_vec2 mouth = between(w->ramp_left[0], w->ramp_right[0], 0.5);
    rail(c, t, w->ramp_left[0], w->ramp_right[0], 2.6, 0xa76523u, 0xffe49au);
    if (t->s >= 0.58)
        sr_text_center_in(SR_FONT_COMPACT_7X14, c, (float)X(t, mouth.x),
                          (float)Y(t, mouth.y - 28), "RAMP", 0xffe7aeu, 1, 1);
    unsigned last = w->ramp_points - 1;
    rail(c, t, w->ramp_left[last], w->ramp_right[last], 2.5, 0x86512du, 0xffcd85u);
}

void pb_render_playfield(pb_renderer *R, sr_canvas *c, const pb_playfield_view *v)
{
    const pb_world *w = v->world;
    const pb_layout *L = &R->layout;
    xf t;
    uint32_t i;
    int sx, sy;
    if (!R->static_valid) {
        draw_static(R, w);
        R->static_valid = true;
    }
    sx = (int)lround(v->shake_x * L->scale + w->nudge_x * L->scale);
    sy = (int)lround(v->shake_y * L->scale + w->nudge_y * L->scale);
    if (sx == 0 && sy == 0) memcpy(c->px, R->static_layer.px, (size_t)c->w * (size_t)c->h * 4u);
    else {
        sr_clear(c, 0x06070au);
        sr_blit(c, &R->static_layer, sx, sy);
    }
    t.ox = L->table_x + sx;
    t.oy = L->table_y + sy;
    t.s = L->scale;
    if (!v->gi_on) pb_darken(c, (int)t.ox, (int)t.oy, L->table_w, L->table_h, 0.55);

    /* Core glow and scoop embers. */
    {
        double core = lamp_level(v, PB_LAMP_CORE);
        double pulse = 0.5 + 0.5 * sin(v->time * 3.0);
        pb_glow(c, X(&t, w->core_center.x), Y(&t, w->core_center.y), 30.0 * t.s, 0xff4020u, 0.35 + 0.5 * core * pulse);
        if (R->scoop_scaled.px)
            sr_blit_alpha(c, &R->scoop_scaled, (int)lround(X(&t, w->scoop_center.x) - R->scoop_scaled.w * 0.5),
                          (int)lround(Y(&t, w->scoop_center.y) - R->scoop_scaled.h * 0.5), 1.0f);
        pb_glow(c, X(&t, w->scoop_center.x), Y(&t, w->scoop_center.y), 22.0 * t.s, 0xff7a2au,
                0.35 + 0.5 * lamp_level(v, PB_LAMP_SCOOP));
    }

    /* Inserts. */
    for (i = 0; i < PB_LAMP_COUNT; ++i) draw_lamp(c, &t, &pb_lamp_defs[i], lamp_level(v, i));

    /* Targets, slings, gate, spinner, plunger, kickback. */
    for (i = 0; i < w->collider_count; ++i) {
        const pb_collider *k = &w->colliders[i];
        double flash = k->flash > 0.0f ? fmin(1.0, (double)k->flash * 8.0) : 0.0;
        switch (k->kind) {
        case PB_COL_DROP:
            if (k->enabled) {
                rail(c, &t, k->capsule.a, k->capsule.b, 4.5, flash > 0 ? 0xffffffu : 0xd9822bu, 0xffd59au);
                pb_glow(c, X(&t, (k->capsule.a.x + k->capsule.b.x) * 0.5), Y(&t, k->capsule.a.y), 9.0 * t.s,
                        0xffa040u, 0.25 + flash);
            } else {
                sr_line(c, (float)X(&t, k->capsule.a.x), (float)Y(&t, k->capsule.a.y), (float)X(&t, k->capsule.b.x),
                        (float)Y(&t, k->capsule.b.y), (float)fmax(1.0, 2.0 * t.s), 0x050505u, 1.0f, 0, 0);
            }
            break;
        case PB_COL_STANDUP:
            rail(c, &t, k->capsule.a, k->capsule.b, 4.0, flash > 0 ? 0xffffffu : 0x2fc4c0u, 0xbffaf6u);
            break;
        case PB_COL_SLING:
            rail(c, &t, k->capsule.a, k->capsule.b, 4.0, flash > 0 ? 0xffffffu : 0xe4dccau, 0xffffffu);
            if (flash > 0) pb_glow(c, X(&t, (k->capsule.a.x + k->capsule.b.x) * 0.5),
                                   Y(&t, (k->capsule.a.y + k->capsule.b.y) * 0.5), 40.0 * t.s, 0xffb060u, flash);
            break;
        case PB_COL_GATE:
            if (!k->enabled) break;
            sr_line(c, (float)X(&t, k->capsule.a.x), (float)Y(&t, k->capsule.a.y), (float)X(&t, k->capsule.b.x),
                    (float)Y(&t, k->capsule.b.y), (float)fmax(1.0, 2.0 * t.s), 0xc9d0d8u, 1.0f, 0, 0);
            break;
        case PB_COL_BUMPER:
            draw_bumper(R, c, &t, k, flash +
                        (v->attract ? 0.25 + 0.25 * sin(v->time * 4.0 + k->id * 2.0) : 0.0), v->time);
            break;
        default: break;
        }
    }
    {
        /* Spinner plate. */
        double h = fabs(cos(w->spinner_angle)) * 7.0 * t.s + 1.0;
        sr_fill_rect(c, (float)X(&t, 14), (float)(Y(&t, 540) - h * 0.5), (float)(36 * t.s), (float)h, 0xc9d0d8u, 1.0f);
        sr_fill_rect(c, (float)X(&t, 14), (float)(Y(&t, 540) - 0.5), (float)(36 * t.s), 1.0f, 0x404850u, 1.0f);
        /* Plunger. */
        {
            double py = 1046.0 + w->plunger_pos * 46.0;
            sr_fill_rect(c, (float)X(&t, 485), (float)Y(&t, py), (float)(12 * t.s), (float)((1075 - py) * t.s), 0x8e959eu, 1.0f);
            sr_fill_rect(c, (float)X(&t, 478), (float)Y(&t, py - 2), (float)(26 * t.s), (float)(5 * t.s), 0xd8452au, 1.0f);
        }
        /* Kickback. */
        {
            double ky = 1012.0 - (w->kickback_anim > 0 ? 14.0 : 0.0);
            sr_fill_rect(c, (float)X(&t, 20), (float)Y(&t, ky), (float)(18 * t.s), (float)(6 * t.s), 0x9aa2abu, 1.0f);
        }
    }

    /* Field balls, then flippers, then the ramp, then ramp balls. */
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &w->balls[i];
        if (b->active && b->layer == PB_LAYER_FIELD && b->state != PB_BALL_GONE) draw_ball(c, &t, b, false, v->time);
    }
    for (i = 0; i < PB_FLIPPER_COUNT; ++i)
        draw_flipper(c, &t, &w->flippers[i], w->flippers[i].energized && w->flippers[i].enabled);
    draw_ramp(c, &t, v);
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &w->balls[i];
        if (b->active && b->layer == PB_LAYER_RAMP && b->state != PB_BALL_GONE) draw_ball(c, &t, b, true, v->time);
    }
    if (v->flash > 0.01f)
        pb_add_rect(c, (int)t.ox, (int)t.oy, L->table_w, L->table_h, v->flash_color, (double)v->flash * 0.6);
}
