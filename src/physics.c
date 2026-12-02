#include "pb_physics.h"
#include "pb_table.h"

#include <math.h>
#include <string.h>

#define PB_PI 3.14159265358979323846

void pb_physics_default_params(pb_physics_params *p)
{
    if (p == NULL) return;
    p->gravity = 1350.0;
    p->rolling_decel = 22.0;
    p->linear_drag = 0.035;
    p->flip_accel = 16000.0;
    p->flip_max_omega = 46.0;
    p->return_accel = 8000.0;
    p->return_max_omega = 30.0;
    p->flipper_restitution = 0.55;
    p->flipper_friction = 0.08;
    p->ramp_climb = 900.0;
}

void pb_world_init(pb_world *w, const pb_physics_params *params)
{
    if (w == NULL) return;
    memset(w, 0, sizeof(*w));
    if (params) w->params = *params;
    else pb_physics_default_params(&w->params);
    w->bumpers_live = true;
    pb_table_build(w);
}

static void push_event(pb_world *w, pb_event_kind kind, unsigned ball, unsigned id,
                       double strength, kilix_vec2 where)
{
    pb_event *e;
    if (w->event_count >= PB_MAX_EVENTS) return;
    e = &w->events[w->event_count++];
    e->kind = (uint8_t)kind;
    e->ball = (uint8_t)ball;
    e->id = (uint16_t)id;
    e->strength = (float)strength;
    e->where = where;
}

kilix_taper2d pb_flipper_shape(const pb_flipper *f)
{
    kilix_taper2d t;
    t.a = f->pivot;
    t.b = kilix_v2(f->pivot.x + cos(f->angle) * f->length,
                   f->pivot.y + sin(f->angle) * f->length);
    t.radius_a = f->r_base;
    t.radius_b = f->r_tip;
    return t;
}

int pb_world_add_ball(pb_world *w, kilix_vec2 position, kilix_vec2 velocity)
{
    unsigned i;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        pb_ball *b = &w->balls[i];
        if (b->active) continue;
        memset(b, 0, sizeof(*b));
        b->active = true;
        b->state = PB_BALL_FREE;
        b->layer = PB_LAYER_FIELD;
        b->p = position;
        b->prev = position;
        b->v = velocity;
        return (int)i;
    }
    return -1;
}

void pb_world_remove_ball(pb_world *w, unsigned index)
{
    if (index < PB_MAX_BALLS) {
        w->balls[index].active = false;
        w->balls[index].state = PB_BALL_GONE;
    }
}

unsigned pb_world_active_balls(const pb_world *w)
{
    unsigned i, n = 0;
    for (i = 0; i < PB_MAX_BALLS; ++i) n += w->balls[i].active ? 1u : 0u;
    return n;
}

unsigned pb_world_free_balls(const pb_world *w)
{
    unsigned i, n = 0;
    for (i = 0; i < PB_MAX_BALLS; ++i)
        n += w->balls[i].active && w->balls[i].state == PB_BALL_FREE ? 1u : 0u;
    return n;
}

void pb_flipper_set(pb_world *w, unsigned side, bool energized)
{
    if (side < PB_FLIPPER_COUNT) w->flippers[side].energized = energized;
}

void pb_world_nudge(pb_world *w, double dx, double dy)
{
    unsigned i;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        pb_ball *b = &w->balls[i];
        if (!b->active || b->state != PB_BALL_FREE || pb_ball_in_shooter_lane(b)) continue;
        b->v.x += dx;
        b->v.y += dy;
    }
    w->nudge_x += dx * 0.004;
    w->nudge_y += dy * 0.004;
}

int pb_world_find(const pb_world *w, pb_collider_kind kind, unsigned id)
{
    uint32_t i;
    for (i = 0; i < w->collider_count; ++i)
        if (w->colliders[i].kind == kind && w->colliders[i].id == id) return (int)i;
    return -1;
}

int pb_world_find_trigger(const pb_world *w, pb_switch sw, unsigned id)
{
    uint32_t i;
    for (i = 0; i < w->trigger_count; ++i)
        if (w->triggers[i].sw == sw && w->triggers[i].id == id) return (int)i;
    return -1;
}

void pb_world_set_drop(pb_world *w, unsigned id, bool up)
{
    int index = pb_world_find(w, PB_COL_DROP, id);
    if (index >= 0) w->colliders[index].enabled = up;
}

bool pb_ball_in_shooter_lane(const pb_ball *b)
{
    return b->p.x > 472.0 && b->p.y > 360.0;
}

static void update_flipper(pb_flipper *f, const pb_physics_params *p, double dt)
{
    double sgn = f->up_angle > f->rest_angle ? 1.0 : -1.0;
    bool up = f->energized && f->enabled;
    if (up) {
        f->hold_time += dt;
        f->omega += sgn * p->flip_accel * dt;
        if (fabs(f->omega) > p->flip_max_omega) f->omega = sgn * p->flip_max_omega;
        f->angle += f->omega * dt;
        if (sgn * (f->angle - f->up_angle) >= 0.0) {
            f->angle = f->up_angle;
            f->omega = 0.0;
        }
    } else {
        f->hold_time = 0.0;
        f->omega -= sgn * p->return_accel * dt;
        if (fabs(f->omega) > p->return_max_omega) f->omega = -sgn * p->return_max_omega;
        f->angle += f->omega * dt;
        if (sgn * (f->angle - f->rest_angle) <= 0.0) {
            f->angle = f->rest_angle;
            f->omega = 0.0;
        }
    }
}

static bool collider_sweep(const pb_collider *c, kilix_vec2 p, kilix_vec2 d, kilix_hit2d *hit)
{
    switch (c->shape) {
    case PB_SHAPE_CAPSULE: return kilix_sweep_circle_capsule(p, d, PB_BALL_R, &c->capsule, hit);
    case PB_SHAPE_CIRCLE: return kilix_sweep_circle_circle(p, d, PB_BALL_R, c->center, c->radius, hit);
    case PB_SHAPE_ARC: return kilix_sweep_circle_arc(p, d, PB_BALL_R, &c->arc, hit);
    default: return false;
    }
}

static bool collider_penetration(const pb_collider *c, kilix_vec2 p, double *depth, kilix_vec2 *n)
{
    switch (c->shape) {
    case PB_SHAPE_CAPSULE: return kilix_penetration_capsule(p, PB_BALL_R, &c->capsule, depth, n);
    case PB_SHAPE_CIRCLE: return kilix_penetration_circle(p, PB_BALL_R, c->center, c->radius, depth, n);
    case PB_SHAPE_ARC: return kilix_penetration_arc(p, PB_BALL_R, &c->arc, depth, n);
    default: return false;
    }
}

static bool collider_active(const pb_world *w, const pb_collider *c, const pb_ball *b)
{
    (void)w;
    return c->enabled && (c->layers & b->layer) != 0u;
}

/* Restitution falls toward zero for slow contacts so resting balls settle
 * instead of chattering, and drops a little for very hard hits (rubber). */
static double effective_restitution(double base, double approach)
{
    if (approach < 40.0) return 0.0;
    if (approach < 160.0) return base * (approach - 40.0) / 120.0;
    if (approach > 2500.0) return base * 0.85;
    return base;
}

static void resolve_static(pb_world *w, unsigned bi, pb_ball *b, double dt)
{
    double remaining = 1.0;
    unsigned iteration;
    for (iteration = 0; iteration < 8u && remaining > 1e-9; ++iteration) {
        kilix_vec2 d = kilix_v2_scale(b->v, dt * remaining);
        kilix_hit2d best = {0}, hit;
        int best_index = -1;
        uint32_t i;
        best.t = 2.0;
        for (i = 0; i < w->collider_count; ++i) {
            const pb_collider *c = &w->colliders[i];
            if (!collider_active(w, c, b)) continue;
            if (!collider_sweep(c, b->p, d, &hit)) continue;
            if (c->one_way && kilix_v2_dot(hit.normal, c->block) <= 0.0) continue;
            if (hit.t < best.t) {
                best = hit;
                best_index = (int)i;
            }
        }
        if (best_index < 0) {
            b->p = kilix_v2_add(b->p, d);
            return;
        }
        {
            pb_collider *c = &w->colliders[best_index];
            double approach = -kilix_v2_dot(b->v, best.normal);
            double e = effective_restitution(c->restitution, approach);
            b->p = kilix_v2_add(best.point, kilix_v2_scale(best.normal, 1e-4));
            if (best.overlapping) {
                double depth;
                kilix_vec2 n;
                if (collider_penetration(c, b->p, &depth, &n))
                    b->p = kilix_v2_add(b->p, kilix_v2_scale(n, depth + 1e-4));
            }
            /* A rolling ball does not grip: tangential friction only acts on impacts,
             * so balls never perch on post tops or shallow rails. */
            b->v = kilix_collide2d_respond(b->v, best.normal, kilix_v2(0.0, 0.0), e,
                                           approach > 200.0 ? c->friction : 0.0);
            if ((c->kind == PB_COL_SLING || c->kind == PB_COL_BUMPER) && w->bumpers_live &&
                approach >= c->kick_threshold) {
                double out = kilix_v2_dot(b->v, best.normal);
                double kick = c->kick;
                if (c->kind == PB_COL_SLING) kick += approach * 0.25;
                if (out < kick) b->v = kilix_v2_add(b->v, kilix_v2_scale(best.normal, kick - out));
                c->flash = 0.12f;
                push_event(w, PB_EV_HIT, bi, (unsigned)best_index, approach, best.point);
            } else if (approach > 60.0) {
                if (c->kind == PB_COL_DROP || c->kind == PB_COL_STANDUP) c->flash = 0.15f;
                push_event(w, PB_EV_HIT, bi, (unsigned)best_index, approach, best.point);
            }
            remaining *= 1.0 - best.t;
        }
    }
}

static void resolve_flippers(pb_world *w, unsigned bi, pb_ball *b)
{
    unsigned side;
    if (b->layer != PB_LAYER_FIELD) return;
    for (side = 0; side < PB_FLIPPER_COUNT; ++side) {
        pb_flipper *f = &w->flippers[side];
        kilix_taper2d shape = pb_flipper_shape(f);
        double depth;
        kilix_vec2 n, contact, surface;
        double approach;
        if (!kilix_penetration_taper(b->p, PB_BALL_R, &shape, &depth, &n, &contact)) continue;
        b->p = kilix_v2_add(b->p, kilix_v2_scale(n, depth + 1e-4));
        surface = kilix_rotating_point_velocity(f->pivot, f->omega, contact);
        approach = -kilix_v2_dot(kilix_v2_sub(b->v, surface), n);
        if (approach <= 0.0) continue;
        b->v = kilix_collide2d_respond(b->v, n, surface,
                                       effective_restitution(w->params.flipper_restitution, approach),
                                       w->params.flipper_friction);
        if (approach > 80.0) push_event(w, PB_EV_FLIPPER, bi, side, approach, contact);
    }
}

static void resolve_ball_pairs(pb_world *w)
{
    unsigned i, j;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        pb_ball *a = &w->balls[i];
        if (!a->active || a->state != PB_BALL_FREE) continue;
        for (j = i + 1u; j < PB_MAX_BALLS; ++j) {
            pb_ball *b = &w->balls[j];
            kilix_vec2 delta, n;
            double dist, vn;
            if (!b->active || b->state != PB_BALL_FREE || a->layer != b->layer) continue;
            delta = kilix_v2_sub(b->p, a->p);
            dist = kilix_v2_length(delta);
            if (dist >= 2.0 * PB_BALL_R) continue;
            n = dist > 1e-9 ? kilix_v2_scale(delta, 1.0 / dist) : kilix_v2(1.0, 0.0);
            a->p = kilix_v2_sub(a->p, kilix_v2_scale(n, (2.0 * PB_BALL_R - dist) * 0.5));
            b->p = kilix_v2_add(b->p, kilix_v2_scale(n, (2.0 * PB_BALL_R - dist) * 0.5));
            vn = kilix_v2_dot(kilix_v2_sub(b->v, a->v), n);
            if (vn < 0.0) {
                double impulse = -(1.0 + 0.9) * vn * 0.5;
                a->v = kilix_v2_sub(a->v, kilix_v2_scale(n, impulse));
                b->v = kilix_v2_add(b->v, kilix_v2_scale(n, impulse));
                if (-vn > 80.0) push_event(w, PB_EV_BALL_BALL, i, j, -vn, kilix_v2_add(a->p, kilix_v2_scale(n, PB_BALL_R)));
            }
        }
    }
}

static bool segments_cross(kilix_vec2 p0, kilix_vec2 p1, kilix_vec2 a, kilix_vec2 b)
{
    kilix_vec2 r = kilix_v2_sub(p1, p0), s = kilix_v2_sub(b, a);
    double denom = kilix_v2_cross(r, s), t, u;
    if (fabs(denom) < 1e-12) return false;
    t = kilix_v2_cross(kilix_v2_sub(a, p0), s) / denom;
    u = kilix_v2_cross(kilix_v2_sub(a, p0), r) / denom;
    return t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0;
}

/* After a layer change, colliders of the new layer may already overlap the
 * ball (the ramp lip funnels balls that enter off-centre). Push the ball out
 * along each contact normal and drop any velocity into the surface, the way
 * the lip guides it in, so it never starts embedded in a rail. */
static void settle_layer(pb_world *w, pb_ball *b)
{
    unsigned pass, i;
    for (pass = 0; pass < 3u; ++pass) {
        bool moved = false;
        for (i = 0; i < w->collider_count; ++i) {
            const pb_collider *c = &w->colliders[i];
            double depth, into;
            kilix_vec2 n;
            if (!collider_active(w, c, b) || !collider_penetration(c, b->p, &depth, &n)) continue;
            b->p = kilix_v2_add(b->p, kilix_v2_scale(n, depth + 1e-4));
            into = kilix_v2_dot(b->v, n);
            if (into < 0.0) b->v = kilix_v2_sub(b->v, kilix_v2_scale(n, into));
            moved = true;
        }
        if (!moved) break;
    }
}

static void check_triggers(pb_world *w, unsigned bi, pb_ball *b, kilix_vec2 from)
{
    uint32_t i;
    kilix_vec2 travel = kilix_v2_sub(b->p, from);
    for (i = 0; i < w->trigger_count; ++i) {
        pb_trigger *t = &w->triggers[i];
        bool fired = false;
        if (!t->enabled || (t->layers & b->layer) == 0u) continue;
        if (t->shape == PB_TRIG_LINE) {
            if ((t->dir.x != 0.0 || t->dir.y != 0.0) && kilix_v2_dot(travel, t->dir) <= 0.0) continue;
            fired = segments_cross(from, b->p, t->a, t->b);
        } else {
            double before = kilix_v2_length(kilix_v2_sub(from, t->center));
            double after = kilix_v2_length(kilix_v2_sub(b->p, t->center));
            fired = before > t->radius && after <= t->radius;
        }
        if (!fired) continue;
        t->flash = 0.25f;
        switch (t->sw) {
        case PB_SW_RAMP_ENTER: {
            uint8_t layer = t->id == 0 ? PB_LAYER_RAMP : PB_LAYER_FIELD;
            if (b->layer != layer) {
                b->layer = layer;
                settle_layer(w, b);
            }
            break;
        }
        case PB_SW_RAMP_EXIT:
            if (b->layer != PB_LAYER_FIELD) {
                b->layer = PB_LAYER_FIELD;
                settle_layer(w, b);
            }
            break;
        case PB_SW_SPINNER: {
            double speed = fabs(b->v.y);
            double spin = speed * 0.045;
            if (spin > w->spinner_omega) w->spinner_omega = spin;
            break;
        }
        case PB_SW_KICKBACK:
            if (w->kickback_fire) {
                b->v = kilix_v2(18.0, -2650.0);
                w->kickback_fire = false;
                w->kickback_anim = 0.3;
            }
            break;
        default: break;
        }
        push_event(w, PB_EV_SWITCH, bi, i, kilix_v2_length(b->v), b->p);
    }
}

/* Ramp layer gravity: the climb pulls back toward the mouth until the crest. */
static kilix_vec2 ramp_accel(const pb_world *w, kilix_vec2 p)
{
    double best = INFINITY, along = 0.0, s = 0.0;
    kilix_vec2 tangent = kilix_v2(0.0, 0.0);
    uint32_t i;
    for (i = 0; i + 1u < w->ramp_points; ++i) {
        kilix_vec2 a = w->ramp_path[i], b = w->ramp_path[i + 1u];
        kilix_vec2 q = kilix_closest_on_segment(p, a, b);
        double dist = kilix_v2_length(kilix_v2_sub(p, q));
        double seg = kilix_v2_length(kilix_v2_sub(b, a));
        if (dist < best) {
            best = dist;
            along = s + kilix_v2_length(kilix_v2_sub(q, a));
            tangent = kilix_v2_normalize(kilix_v2_sub(b, a));
        }
        s += seg;
    }
    if (along < w->ramp_apex) return kilix_v2_scale(tangent, -w->params.ramp_climb);
    return kilix_v2_scale(tangent, 250.0);
}

static void integrate_ball(pb_world *w, pb_ball *b, double dt)
{
    double speed;
    b->v.y += w->params.gravity * dt;
    if (b->layer == PB_LAYER_RAMP) {
        kilix_vec2 a = ramp_accel(w, b->p);
        b->v = kilix_v2_add(b->v, kilix_v2_scale(a, dt));
    }
    speed = kilix_v2_length(b->v);
    if (speed > 1e-9) {
        double reduce = (w->params.rolling_decel + speed * w->params.linear_drag) * dt;
        double keep = speed > reduce ? (speed - reduce) / speed : 0.0;
        if (speed * keep > PB_MAX_SPEED) keep = PB_MAX_SPEED / speed;
        b->v = kilix_v2_scale(b->v, keep);
    }
}

static unsigned substep_count(const pb_world *w)
{
    double fastest = 0.0, tip = 0.0, travel;
    unsigned i, n;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &w->balls[i];
        double speed;
        if (!b->active || b->state != PB_BALL_FREE) continue;
        speed = kilix_v2_length(b->v) + w->params.gravity * PB_TICK_DT;
        if (speed > fastest) fastest = speed;
    }
    for (i = 0; i < PB_FLIPPER_COUNT; ++i) {
        const pb_flipper *f = &w->flippers[i];
        double omega = fabs(f->omega);
        bool resting = f->angle == f->rest_angle && !(f->energized && f->enabled);
        bool held = f->angle == f->up_angle && f->energized && f->enabled;
        if (!resting && !held) omega = fmax(omega, w->params.flip_max_omega);
        if (omega * f->length > tip) tip = omega * (f->length + f->r_tip);
    }
    travel = (fastest + tip) * PB_TICK_DT;
    n = (unsigned)ceil(travel / (0.3 * PB_BALL_R));
    if (n < 2u) n = 2u;
    if (n > 48u) n = 48u;
    return n;
}

void pb_world_step(pb_world *w)
{
    unsigned steps, s, i;
    double dt;
    w->event_count = 0;
    steps = substep_count(w);
    dt = PB_TICK_DT / (double)steps;
    w->substeps_last = steps;
    if (steps > w->substeps_max) w->substeps_max = steps;

    /* Plunger: animate toward the pull, launch on release. */
    if (w->plunger_release > 0.0) {
        for (i = 0; i < PB_MAX_BALLS; ++i) {
            pb_ball *b = &w->balls[i];
            if (b->active && b->state == PB_BALL_FREE && pb_ball_in_shooter_lane(b) && b->p.y > 990.0 &&
                b->v.y > -150.0) {
                b->v = kilix_v2(0.0, -w->plunger_release);
                b->p.y = w->shooter_rest.y;
            }
        }
        w->plunger_release = 0.0;
        w->plunger_pos = 0.0;
    } else {
        w->plunger_pos += (w->plunger_pull - w->plunger_pos) * 0.25;
    }

    for (s = 0; s < steps; ++s) {
        for (i = 0; i < PB_FLIPPER_COUNT; ++i) update_flipper(&w->flippers[i], &w->params, dt);
        for (i = 0; i < PB_MAX_BALLS; ++i) {
            pb_ball *b = &w->balls[i];
            kilix_vec2 from;
            if (!b->active || b->state != PB_BALL_FREE) continue;
            from = b->p;
            integrate_ball(w, b, dt);
            resolve_static(w, i, b, dt);
            resolve_flippers(w, i, b);
            check_triggers(w, i, b, from);
            b->roll += kilix_v2_length(kilix_v2_sub(b->p, from)) / PB_BALL_R;
        }
        resolve_ball_pairs(w);
    }

    for (i = 0; i < PB_MAX_BALLS; ++i) {
        pb_ball *b = &w->balls[i];
        if (!b->active || b->state != PB_BALL_FREE) continue;
        if (b->p.y > PB_TABLE_H + 15.0 || b->p.x < -20.0 || b->p.x > PB_TABLE_W + 20.0 ||
            b->p.y < -40.0 || !isfinite(b->p.x) || !isfinite(b->p.y)) {
            push_event(w, PB_EV_DRAIN, i, 0, 0.0, b->p);
            pb_world_remove_ball(w, i);
            continue;
        }
        if (kilix_v2_length(b->v) < 6.0) ++b->still_ticks;
        else b->still_ticks = 0;
        b->prev = b->p;
    }

    /* Spinner. */
    if (w->spinner_omega > 0.0) {
        double before = w->spinner_angle;
        w->spinner_angle += w->spinner_omega * PB_TICK_DT;
        w->spinner_omega -= (3.0 + w->spinner_omega * 0.9) * PB_TICK_DT;
        if (w->spinner_omega < 0.0) w->spinner_omega = 0.0;
        if (floor(w->spinner_angle / (2.0 * PB_PI)) > floor(before / (2.0 * PB_PI)))
            push_event(w, PB_EV_SPIN, 0, 0, w->spinner_omega, kilix_v2(32.0, 540.0));
        if (w->spinner_angle > 2000.0 * PB_PI) w->spinner_angle = fmod(w->spinner_angle, 2.0 * PB_PI);
    }
    for (i = 0; i < w->collider_count; ++i)
        if (w->colliders[i].flash > 0.0f) w->colliders[i].flash -= (float)PB_TICK_DT;
    for (i = 0; i < w->trigger_count; ++i)
        if (w->triggers[i].flash > 0.0f) w->triggers[i].flash -= (float)PB_TICK_DT;
    if (w->kickback_anim > 0.0) w->kickback_anim -= PB_TICK_DT;
    w->nudge_x *= 0.86;
    w->nudge_y *= 0.86;
    ++w->tick;
}

double pb_world_energy(const pb_world *w, unsigned i)
{
    const pb_ball *b = &w->balls[i];
    if (i >= PB_MAX_BALLS || !b->active) return 0.0;
    return 0.5 * kilix_v2_dot(b->v, b->v) + w->params.gravity * (PB_TABLE_H - b->p.y);
}

static uint64_t mix(uint64_t h, uint64_t v)
{
    h ^= v;
    return h * UINT64_C(1099511628211);
}

uint64_t pb_world_hash(const pb_world *w)
{
    uint64_t h = UINT64_C(1469598103934665603);
    unsigned i;
    h = mix(h, w->tick);
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &w->balls[i];
        h = mix(h, b->active ? 1u : 0u);
        if (!b->active) continue;
        h = mix(h, (uint64_t)(int64_t)llround(b->p.x * 1000.0));
        h = mix(h, (uint64_t)(int64_t)llround(b->p.y * 1000.0));
        h = mix(h, (uint64_t)(int64_t)llround(b->v.x * 100.0));
        h = mix(h, (uint64_t)(int64_t)llround(b->v.y * 100.0));
        h = mix(h, b->layer);
        h = mix(h, b->state);
    }
    for (i = 0; i < PB_FLIPPER_COUNT; ++i)
        h = mix(h, (uint64_t)(int64_t)llround(w->flippers[i].angle * 1e6));
    return h;
}

bool pb_world_valid(const pb_world *w)
{
    unsigned i;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &w->balls[i];
        if (!b->active) continue;
        if (!isfinite(b->p.x) || !isfinite(b->p.y) || !isfinite(b->v.x) || !isfinite(b->v.y))
            return false;
        if (kilix_v2_length(b->v) > PB_MAX_SPEED * 1.5) return false;
    }
    return true;
}
