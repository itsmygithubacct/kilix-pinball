/* Physics tests: no tunneling at the speed cap, flipper shot accuracy
 * (repeatable cradle shots reach the intended targets), live catches, post
 * passes, energy sanity and determinism. */
#include "pb_physics.h"
#include "test_util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

kilix_taper2d pb_flipper_shape(const pb_flipper *f);

static pb_world world;

static uint32_t rng_state = 12345u;
static double rnd(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return (double)(rng_state >> 8) / 16777216.0;
}

/* Proper intersection of segments p0-p1 and q0-q1. */
static bool segments_cross(kilix_vec2 p0, kilix_vec2 p1, kilix_vec2 q0, kilix_vec2 q1)
{
    kilix_vec2 r = kilix_v2_sub(p1, p0), s = kilix_v2_sub(q1, q0), qp = kilix_v2_sub(q0, p0);
    double den = kilix_v2_cross(r, s), t, u;
    if (fabs(den) < 1e-12) return false;
    t = kilix_v2_cross(qp, s) / den;
    u = kilix_v2_cross(qp, r) / den;
    return t > 0.0 && t < 1.0 && u > 0.0 && u < 1.0;
}

/* Does the chord p0-p1 cross the centre line of an arc collider? */
static bool chord_crosses_arc(kilix_vec2 p0, kilix_vec2 p1, const kilix_arc2d *arc)
{
    kilix_vec2 d = kilix_v2_sub(p1, p0), f = kilix_v2_sub(p0, arc->center);
    double a = kilix_v2_dot(d, d), b = 2.0 * kilix_v2_dot(f, d), c = kilix_v2_dot(f, f) - arc->radius * arc->radius;
    double disc = b * b - 4.0 * a * c, root;
    int k;
    if (a < 1e-12 || disc <= 0.0) return false;
    root = sqrt(disc);
    for (k = -1; k <= 1; k += 2) {
        double t = (-b + k * root) / (2.0 * a);
        if (t > 1e-6 && t < 1.0 - 1e-6) {
            kilix_vec2 q = kilix_v2_add(p0, kilix_v2_scale(d, t));
            if (kilix_angle_in_sweep(atan2(q.y - arc->center.y, q.x - arc->center.x), arc->start, arc->sweep))
                return true;
        }
    }
    return false;
}

static bool solid(const pb_collider *c, const pb_ball *b)
{
    return c->enabled && !c->one_way && (c->layers & b->layer) && c->kind != PB_COL_PLUNGER;
}

/* Checks one tick's motion of every ball against every solid collider and
 * the flippers. Returns the number of violations. */
static unsigned check_tick(const kilix_vec2 *before, double tolerance, double *worst)
{
    unsigned i, k, bad = 0;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &world.balls[i];
        if (!b->active || b->state != PB_BALL_FREE) continue;
        for (k = 0; k < world.collider_count; ++k) {
            const pb_collider *c = &world.colliders[k];
            double depth = 0.0;
            kilix_vec2 n;
            bool pen = false, cross = false;
            if (!solid(c, b)) continue;
            if (c->shape == PB_SHAPE_CAPSULE) {
                pen = kilix_penetration_capsule(b->p, PB_BALL_R, &c->capsule, &depth, &n);
                cross = segments_cross(before[i], b->p, c->capsule.a, c->capsule.b);
            } else if (c->shape == PB_SHAPE_CIRCLE) {
                kilix_vec2 q = kilix_closest_on_segment(c->center, before[i], b->p);
                pen = kilix_penetration_circle(b->p, PB_BALL_R, c->center, c->radius, &depth, &n);
                cross = kilix_v2_length(kilix_v2_sub(q, c->center)) < c->radius * 0.5;
            } else {
                pen = kilix_penetration_arc(b->p, PB_BALL_R, &c->arc, &depth, &n);
                cross = chord_crosses_arc(before[i], b->p, &c->arc);
            }
            if (pen && depth > *worst) *worst = depth;
            if ((pen && depth > tolerance) || cross) {
                ++bad;
                if (getenv("PB_TEST_DEBUG"))
                    printf("    collider %u kind %u shape %u: ball %u (%.2f,%.2f)->(%.2f,%.2f) v(%.0f,%.0f) depth %.2f cross %d\n",
                           k, c->kind, c->shape, i, before[i].x, before[i].y, b->p.x, b->p.y, b->v.x, b->v.y,
                           pen ? depth : 0.0, cross);
            }
        }
        if (b->layer & PB_LAYER_FIELD) {
            for (k = 0; k < PB_FLIPPER_COUNT; ++k) {
                kilix_taper2d t = pb_flipper_shape(&world.flippers[k]);
                double d = kilix_taper_distance(b->p, &t, NULL) - PB_BALL_R;
                if (-d > *worst) *worst = -d;
                if (d < -tolerance * 2.0) {
                    ++bad;
                    if (getenv("PB_TEST_DEBUG"))
                        printf("    flipper %u: ball (%.2f,%.2f) v(%.0f,%.0f) inside by %.2f\n", k, b->p.x, b->p.y,
                               b->v.x, b->v.y, -d);
                }
            }
        }
        if (b->p.x < -5.0 || b->p.x > PB_TABLE_W + 5.0 || b->p.y < -5.0) ++bad;
    }
    return bad;
}

static void test_no_tunneling_at_max_speed(void)
{
    unsigned shots, bad = 0, ticks = 0;
    double worst = 0.0;
    unsigned count = getenv("PB_TUNNEL_SHOTS") ? (unsigned)atoi(getenv("PB_TUNNEL_SHOTS")) : 400u;
    for (shots = 0; shots < count; ++shots) {
        int idx;
        unsigned t;
        kilix_vec2 p, v;
        double ang = rnd() * 6.283185307179586;
        pb_world_init(&world, NULL);
        /* random start on the open playfield, away from geometry */
        do {
            unsigned k;
            bool clear = true;
            double rx = rnd(), ry = rnd();   /* sequenced: same shots on every compiler */
            p = kilix_v2(70.0 + rx * 340.0, 120.0 + ry * 780.0);
            for (k = 0; k < world.collider_count && clear; ++k) {
                const pb_collider *c = &world.colliders[k];
                double depth;
                kilix_vec2 n;
                if (!(c->layers & PB_LAYER_FIELD) || !c->enabled) continue;
                if (c->shape == PB_SHAPE_CAPSULE)
                    clear = !kilix_penetration_capsule(p, PB_BALL_R + 2.0, &c->capsule, &depth, &n);
                else if (c->shape == PB_SHAPE_CIRCLE)
                    clear = !kilix_penetration_circle(p, PB_BALL_R + 2.0, c->center, c->radius, &depth, &n);
                else
                    clear = !kilix_penetration_arc(p, PB_BALL_R + 2.0, &c->arc, &depth, &n);
            }
            if (clear) break;
        } while (1);
        v = kilix_v2(cos(ang) * PB_MAX_SPEED, sin(ang) * PB_MAX_SPEED);
        idx = pb_world_add_ball(&world, p, v);
        CHECK(idx >= 0);
        if (shots % 3u == 0) {  /* flippers flailing too */
            pb_flipper_set(&world, 0, true);
            pb_flipper_set(&world, 1, true);
        }
        for (t = 0; t < 240u; ++t) {
            kilix_vec2 before[PB_MAX_BALLS];
            unsigned i;
            for (i = 0; i < PB_MAX_BALLS; ++i) before[i] = world.balls[i].p;
            if (t % 20u == 10u) {
                pb_flipper_set(&world, 0, (t / 20u) % 2u == 0u);
                pb_flipper_set(&world, 1, (t / 20u) % 2u == 1u);
            }
            pb_world_step(&world);
            for (i = 0; i < PB_MAX_BALLS; ++i)
                if (world.balls[i].layer != (world.balls[i].layer & 3u)) ++bad;
            {
                unsigned nb = check_tick(before, 2.0, &worst);
                if (nb && getenv("PB_TEST_DEBUG"))
                    printf("  shot %u tick %u start (%.2f,%.2f) angle %.4f flippers %s\n", shots, t,
                           world.balls[idx].p.x, world.balls[idx].p.y, ang, shots % 3u == 0 ? "flailing" : "rest");
                bad += nb;
            }
            CHECK(pb_world_valid(&world));
            ++ticks;
            if (!world.balls[idx].active) break;
        }
    }
    printf("  %u max-speed shots, %u ticks, deepest contact %.2f mm, max substeps %u\n", shots, ticks,
           worst, world.substeps_max);
    CHECK_EQ_U(bad, 0u);
}

/* Head-on at the speed cap into the thinnest walls: the ball must bounce. */
static void test_thin_wall_head_on(void)
{
    static const struct { double x, y, vx, vy; } cases[] = {
        {130, 127, 1, 0},     /* top lane guide (r 2.5) from the side */
        {214, 127, -1, 0},
        {74, 700, 0, -1},     /* inlane separator end from below */
        {241, 600, 0, -1},    /* drop targets from below */
        {30, 400, 1, 0},      /* orbit guide from inside the orbit */
    };
    unsigned i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        unsigned t, bad = 0;
        double worst = 0.0;
        int idx;
        pb_world_init(&world, NULL);
        idx = pb_world_add_ball(&world, kilix_v2(cases[i].x, cases[i].y),
                                kilix_v2(cases[i].vx * PB_MAX_SPEED, cases[i].vy * PB_MAX_SPEED));
        for (t = 0; t < 60u && world.balls[idx].active; ++t) {
            kilix_vec2 before[PB_MAX_BALLS];
            unsigned k;
            for (k = 0; k < PB_MAX_BALLS; ++k) before[k] = world.balls[k].p;
            pb_world_step(&world);
            bad += check_tick(before, 2.0, &worst);
        }
        CHECK_EQ_U(bad, 0u);
    }
}

typedef struct shot_result {
    unsigned switches[PB_SW_COUNT];
    unsigned targets;
    bool drained;
} shot_result;

/* Cradles a ball on one flipper, drops the flipper, re-flips after
 * delay ticks and records what the shot hits within one second. */
static void cradle_shot(unsigned side, unsigned delay, shot_result *out)
{
    unsigned t;
    int idx;
    double x = side ? 482.0 - 75.0 : 75.0;   /* inlane, mirrored */
    memset(out, 0, sizeof(*out));
    pb_world_init(&world, NULL);
    idx = pb_world_add_ball(&world, kilix_v2(x, 790), kilix_v2(0, 150));
    pb_flipper_set(&world, side, true);
    for (t = 0; t < 300u + delay + 240u; ++t) {
        unsigned e;
        if (t == 300u) pb_flipper_set(&world, side, false);
        if (t == 300u + delay) pb_flipper_set(&world, side, true);
        if (t == 300u + delay + 60u) pb_flipper_set(&world, side, false);
        pb_world_step(&world);
        if (t < 300u + delay) continue;
        for (e = 0; e < world.event_count; ++e) {
            const pb_event *ev = &world.events[e];
            if (ev->kind == PB_EV_SWITCH) ++out->switches[world.triggers[ev->id].sw];
            if (ev->kind == PB_EV_HIT && (world.colliders[ev->id].kind == PB_COL_DROP ||
                                          world.colliders[ev->id].kind == PB_COL_STANDUP))
                ++out->targets;
            if (ev->kind == PB_EV_DRAIN) out->drained = true;
        }
    }
    (void)idx;
}

static void test_cradle_rests(void)
{
    unsigned side;
    for (side = 0; side < 2u; ++side) {
        int idx;
        unsigned t;
        pb_world_init(&world, NULL);
        idx = pb_world_add_ball(&world, kilix_v2(side ? 407.0 : 75.0, 790), kilix_v2(0, 150));
        pb_flipper_set(&world, side, true);
        for (t = 0; t < 480u; ++t) pb_world_step(&world);
        CHECK(world.balls[idx].active);
        CHECK(kilix_v2_length(world.balls[idx].v) < 5.0);
        CHECK(world.balls[idx].p.y > 900.0 && world.balls[idx].p.y < 960.0);
    }
}

static void test_flipper_shot_accuracy(void)
{
    /* Each window was mapped from the table geometry; every delay in it
     * must make the shot, so a player's timing has a few ticks of slack. */
    static const struct { unsigned side, from, to, sw; const char *name; } windows[] = {
        {0, 74, 76, PB_SW_SCOOP, "left flipper -> forge scoop"},
        {0, 94, 100, PB_SW_ORBIT_RIGHT, "left flipper -> right orbit"},
        {1, 78, 82, PB_SW_RAMP_MADE, "right flipper -> forge ramp"},
        {1, 92, 102, PB_SW_ORBIT_LEFT, "right flipper -> left orbit"},
        {1, 92, 102, PB_SW_SPINNER, "right flipper -> spinner"},
    };
    unsigned i, d;
    for (i = 0; i < sizeof(windows) / sizeof(windows[0]); ++i) {
        unsigned made = 0, total = 0;
        for (d = windows[i].from; d <= windows[i].to; d += 2u) {
            shot_result r;
            cradle_shot(windows[i].side, d, &r);
            ++total;
            if (r.switches[windows[i].sw] > 0u) ++made;
        }
        printf("  %-30s %u/%u\n", windows[i].name, made, total);
        CHECK_EQ_U(made, total);
    }
    /* Early flips go to the drop/standup targets, from both flippers. */
    for (i = 0; i < 2u; ++i) {
        unsigned hits = 0;
        for (d = 48; d <= 62; d += 2u) {
            shot_result r;
            cradle_shot(i, d, &r);
            if (r.targets > 0u) ++hits;
        }
        CHECK(hits >= 6u);
    }
}

static void test_repeatable_shots(void)
{
    shot_result a, b;
    uint64_t h1, h2;
    cradle_shot(1, 80, &a);
    h1 = pb_world_hash(&world);
    cradle_shot(1, 80, &b);
    h2 = pb_world_hash(&world);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    CHECK(h1 == h2);
}

static void test_live_catch(void)
{
    unsigned speed;
    for (speed = 200; speed <= 1100; speed += 300) {
        int idx;
        unsigned t;
        pb_world_init(&world, NULL);
        idx = pb_world_add_ball(&world, kilix_v2(74, 770), kilix_v2(0, speed));
        pb_flipper_set(&world, 0, true);
        for (t = 0; t < 720u; ++t) pb_world_step(&world);
        CHECK(world.balls[idx].active);
        CHECK(kilix_v2_length(world.balls[idx].v) < 5.0);
        CHECK(world.balls[idx].p.x < 241.0);
    }
}

static void test_post_pass(void)
{
    /* From a left cradle: drop the flipper, then a short tap knocks the
     * ball across to the raised right flipper. */
    unsigned tap, ok = 0;
    for (tap = 11; tap <= 14; ++tap) {
        int idx;
        unsigned t;
        pb_world_init(&world, NULL);
        idx = pb_world_add_ball(&world, kilix_v2(75, 790), kilix_v2(0, 150));
        pb_flipper_set(&world, 0, true);
        pb_flipper_set(&world, 1, true);
        for (t = 0; t < 240u * 6u; ++t) {
            if (t == 300u) pb_flipper_set(&world, 0, false);
            if (t == 320u) pb_flipper_set(&world, 0, true);
            if (t == 320u + tap) pb_flipper_set(&world, 0, false);
            pb_world_step(&world);
        }
        if (world.balls[idx].active && world.balls[idx].p.x > 241.0 && kilix_v2_length(world.balls[idx].v) < 5.0)
            ++ok;
    }
    CHECK_EQ_U(ok, 4u);
}

static void test_energy_sanity(void)
{
    /* With bumpers off and flippers at rest, nothing passive may add
     * energy. Two checks per throw:
     *  - per tick, no gain beyond the integrator's bounded wobble
     *    (semi-implicit Euler moves energy by about g * |v| * dt);
     *  - no drift: energy never climbs more than 1% above its value right
     *    after the last active kick (slingshot or flipper contact). */
    unsigned throws, gains = 0, drifts = 0, checks = 0;
    double worst = 0.0;
    for (throws = 0; throws < 200u; ++throws) {
        int idx;
        unsigned t, on_ramp = 0;
        double e0, ref, px = 120.0 + rnd() * 240.0, py = 620.0 + rnd() * 80.0;
        double vx = (rnd() - 0.5) * 3000.0, vy = (rnd() - 0.8) * 3000.0;
        pb_world_init(&world, NULL);
        world.bumpers_live = false;
        idx = pb_world_add_ball(&world, kilix_v2(px, py), kilix_v2(vx, vy));
        e0 = ref = pb_world_energy(&world, (unsigned)idx);
        for (t = 0; t < 480u && world.balls[idx].active; ++t) {
            unsigned e;
            bool active_kick = false;
            double e1, wobble;
            pb_world_step(&world);
            for (e = 0; e < world.event_count; ++e) {
                const pb_event *ev = &world.events[e];
                if (ev->kind == PB_EV_HIT && (world.colliders[ev->id].kind == PB_COL_SLING ||
                                              world.colliders[ev->id].kind == PB_COL_BUMPER))
                    active_kick = true;
                if (ev->kind == PB_EV_FLIPPER) active_kick = true;
            }
            if (!world.balls[idx].active) break;
            e1 = pb_world_energy(&world, (unsigned)idx);
            /* The ramp is elevated: its height is not in the 2D energy. */
            if (world.balls[idx].layer != PB_LAYER_FIELD) on_ramp = 2u;
            else if (on_ramp) --on_ramp;
            if (active_kick || on_ramp) {
                ref = e1;
            } else {
                ++checks;
                wobble = world.params.gravity * kilix_v2_length(world.balls[idx].v) * PB_TICK_DT + 50.0;
                if (e1 - e0 > wobble) ++gains;
                if (e1 > ref * 1.01 + 500.0) ++drifts;
                if ((e1 - ref) / ref > worst) worst = (e1 - ref) / ref;
            }
            e0 = e1;
        }
    }
    printf("  %u passive ticks checked, %u tick gains, %u drifts, worst drift %+.3f%%\n", checks, gains,
           drifts, worst * 100.0);
    CHECK_EQ_U(gains, 0u);
    CHECK_EQ_U(drifts, 0u);
}

static void test_flipper_speed_bounds(void)
{
    /* A cradled ball flipped at the sweet spot leaves fast but under the cap. */
    double top = 0.0;
    unsigned t;
    pb_world_init(&world, NULL);
    (void)pb_world_add_ball(&world, kilix_v2(75, 790), kilix_v2(0, 150));
    pb_flipper_set(&world, 0, true);
    for (t = 0; t < 420u; ++t) {
        if (t == 300u) pb_flipper_set(&world, 0, false);
        if (t == 375u) pb_flipper_set(&world, 0, true);
        pb_world_step(&world);
        if (t > 375u) top = fmax(top, kilix_v2_length(world.balls[0].v));
    }
    printf("  sweet-spot flip exit speed %.0f mm/s\n", top);
    CHECK(top > 2500.0 && top < PB_MAX_SPEED);
}

static void test_ramp_layers(void)
{
    /* A made ramp ends back on the playfield layer in the left inlane. */
    shot_result r;
    cradle_shot(1, 80, &r);
    CHECK(r.switches[PB_SW_RAMP_ENTER] > 0u);
    CHECK(r.switches[PB_SW_RAMP_MADE] > 0u);
    CHECK(r.switches[PB_SW_RAMP_EXIT] > 0u);
    CHECK(r.switches[PB_SW_INLANE] > 0u);
}

int main(void)
{
    RUN(test_no_tunneling_at_max_speed);
    RUN(test_thin_wall_head_on);
    RUN(test_cradle_rests);
    RUN(test_flipper_shot_accuracy);
    RUN(test_repeatable_shots);
    RUN(test_live_catch);
    RUN(test_post_pass);
    RUN(test_energy_sanity);
    RUN(test_flipper_speed_bounds);
    RUN(test_ramp_layers);
    return test_summary("physics");
}
