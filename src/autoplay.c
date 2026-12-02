#include "pb_autoplay.h"

#include <math.h>
#include <string.h>

static uint32_t bot_rng(pb_autoplayer *b)
{
    uint32_t x = b->rng ? b->rng : 0x1234567u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    b->rng = x;
    return x;
}

static double bot_uniform(pb_autoplayer *b)
{
    return (double)(bot_rng(b) >> 8) / (double)(1u << 24);
}

void pb_autoplayer_init(pb_autoplayer *b, uint32_t seed, double skill)
{
    memset(b, 0, sizeof(*b));
    b->rng = seed ? seed : 77u;
    b->skill = skill < 0.0 ? 0.0 : skill > 1.0 ? 1.0 : skill;
}

/* Gap between the ball surface and the flipper's resting surface, and the
 * ball's approach speed toward it, in the flipper frame. */
static bool flipper_threat(const pb_flipper *f, const pb_ball *ball, double *gap, double *approach, double *along)
{
    kilix_vec2 dir = kilix_v2(cos(f->rest_angle), sin(f->rest_angle));
    kilix_vec2 normal = kilix_v2(dir.y, -dir.x);   /* points up-table for both flippers */
    kilix_vec2 rel = kilix_v2_sub(ball->p, f->pivot);
    double s = kilix_v2_dot(rel, dir), h;
    if (normal.y > 0.0) normal = kilix_v2_scale(normal, -1.0);
    h = kilix_v2_dot(rel, normal);
    *along = s / f->length;
    if (s < -10.0 || s > f->length + 10.0) return false;
    *gap = h - PB_BALL_R - f->r_tip;
    *approach = -kilix_v2_dot(ball->v, normal);
    return h > -4.0;
}

/* Flip delays (ticks after a cradle release) measured on this table. */
enum { AIM_DROPS = 0, AIM_SCOOP, AIM_ORBIT_R, AIM_RAMP, AIM_ORBIT_L };

static int choose_shot(pb_autoplayer *b, const pb_game *g, unsigned side)
{
    const pb_player *p = &g->players[g->current];
    int want_target = -1, delay;
    double jitter = (bot_uniform(b) - 0.5) * 2.0 * (1.0 + 3.0 * (1.0 - b->skill));
    bool scoop_lit = (p->mission_lit && g->mission < 0) || p->wizard_lit || p->extra_ball_lit;
    if (g->mode != PB_MODE_NONE) {
        if (g->super_lit) want_target = AIM_DROPS;
        else want_target = side ? (bot_uniform(b) < 0.5 ? AIM_RAMP : AIM_ORBIT_L) : AIM_ORBIT_R;
    } else if (g->mission >= 0) {
        switch (g->mission) {
        case PB_MISSION_BOILER: want_target = side ? AIM_ORBIT_L : AIM_ORBIT_R; break;
        case PB_MISSION_GEARS: want_target = side ? AIM_ORBIT_L : AIM_ORBIT_R; break;
        case PB_MISSION_RAMPS: want_target = side ? AIM_RAMP : AIM_DROPS; break;
        case PB_MISSION_ORBITS: want_target = side ? AIM_ORBIT_L : AIM_ORBIT_R; break;
        case PB_MISSION_TARGETS: want_target = AIM_DROPS; break;
        default:
            want_target = g->lantern_shot == PB_SHOT_SCOOP && !side ? AIM_SCOOP
                : g->lantern_shot == PB_SHOT_RAMP && side ? AIM_RAMP
                : side ? AIM_ORBIT_L : AIM_ORBIT_R;
            break;
        }
    } else if (scoop_lit && !side) {
        want_target = AIM_SCOOP;
    } else if (p->lock_lit) {
        want_target = AIM_DROPS;
    } else {
        double r = bot_uniform(b);
        want_target = r < 0.4 ? AIM_DROPS : side ? (r < 0.7 ? AIM_RAMP : AIM_ORBIT_L) : (r < 0.7 ? AIM_SCOOP : AIM_ORBIT_R);
    }
    switch (want_target) {
    case AIM_DROPS: delay = 52 + (int)(bot_uniform(b) * 16.0); break;
    case AIM_SCOOP: delay = side ? 72 : 75; break;
    case AIM_RAMP: delay = side ? 80 : 60; break;
    case AIM_ORBIT_L: delay = side ? 97 : 60; break;
    default: delay = side ? 97 : 96; break;
    }
    return delay + (int)lround(jitter);
}

void pb_autoplayer_input(pb_autoplayer *b, const pb_game *g, pb_input *in)
{
    const pb_world *w = &g->world;
    unsigned side, i;
    double dt = PB_TICK_DT;
    memset(in, 0, sizeof(*in));
    if (g->phase != PB_PHASE_PLAY) return;

    /* Plunge: aim for the skill-shot pull with some spread. */
    {
        bool in_lane = false;
        for (i = 0; i < PB_MAX_BALLS; ++i) {
            const pb_ball *ball = &w->balls[i];
            if (ball->active && ball->state == PB_BALL_FREE && pb_ball_in_shooter_lane(ball) &&
                ball->p.y > 1000.0 && fabs(ball->v.y) < 40.0)
                in_lane = true;
        }
        if (b->plunging) {
            bool still_there = false;
            for (i = 0; i < PB_MAX_BALLS; ++i) {
                const pb_ball *ball = &w->balls[i];
                if (ball->active && pb_ball_in_shooter_lane(ball) && ball->p.y > 980.0) still_there = true;
            }
            if (still_there) in_lane = true;
        }
        if (in_lane && g->serve_pending == 0) {
            if (!b->plunging) {
                b->plunging = true;
                b->plunge_held = 0.0;
                b->plunge_target = 0.6 + (bot_uniform(b) - 0.5) * (0.3 - 0.2 * b->skill);
            }
            b->plunge_held += dt;
            in->plunger = b->plunge_held < b->plunge_target;
            if (!in->plunger) b->plunging = false;
        } else {
            b->plunging = false;
        }
    }

    for (side = 0; side < 2; ++side) {
        const pb_flipper *f = &w->flippers[side];
        bool want = false;
        if (b->cooldown[side] > 0.0) b->cooldown[side] -= dt;
        if (b->hold[side] > 0.0) {
            b->hold[side] -= dt;
            want = true;
        }
        if (b->cradle[side] > 0.0) {
            b->cradle[side] -= dt;
            want = true;
            if (b->cradle[side] <= 0.0) {
                b->cooldown[side] = 0.15 + 0.35 * bot_uniform(b);
                want = false;
            }
        }
        /* Aimed shot from a cradle: release, count, flip. */
        if (b->aim_phase[side] == 1) {
            const pb_ball *rest = NULL;
            for (i = 0; i < PB_MAX_BALLS; ++i) {
                const pb_ball *ball = &w->balls[i];
                if (ball->active && ball->state == PB_BALL_FREE && ball->layer == PB_LAYER_FIELD &&
                    kilix_v2_length(kilix_v2_sub(ball->p, f->pivot)) < f->length + 30.0)
                    rest = ball;
            }
            b->aim_ticks[side] = rest ? 0 : b->aim_ticks[side] + 1;
            if (!rest && b->aim_ticks[side] > 150) {
                b->aim_phase[side] = 0;
            } else if (!rest) {
                want = true;   /* ball still rolling down the inlane */
            } else {
                want = true;
                b->cradle[side] = 0.0;
                if (kilix_v2_length(rest->v) < 15.0) b->still_time[side] += dt;
                else b->still_time[side] = 0.0;
                if (b->still_time[side] > 0.25 + 0.3 * bot_uniform(b)) {
                    b->aim_delay[side] = choose_shot(b, g, side);
                    b->aim_phase[side] = 2;
                    b->aim_ticks[side] = 0;
                    want = false;
                }
            }
        } else if (b->aim_phase[side] == 2) {
            ++b->aim_ticks[side];
            if (b->aim_ticks[side] >= b->aim_delay[side]) {
                b->aim_phase[side] = 0;
                b->hold[side] = 0.15;
                b->cooldown[side] = 0.0;
                want = true;
            } else {
                want = false;
                b->cooldown[side] = 0.05;
            }
        }
        for (i = 0; i < PB_MAX_BALLS && !want && b->aim_phase[side] == 0; ++i) {
            const pb_ball *ball = &w->balls[i];
            double gap, approach, along, lead;
            if (!ball->active || ball->state != PB_BALL_FREE || ball->layer != PB_LAYER_FIELD) continue;
            if (!flipper_threat(f, ball, &gap, &approach, &along)) continue;
            if (b->cooldown[side] > 0.0) continue;
            /* A slow ball rolling down the flipper: catch it some of the time. */
            if (approach < 120.0 && along > 0.1 && along < 0.75 && gap < 8.0) {
                if (bot_uniform(b) < 0.02 + 0.05 * b->skill) {
                    b->aim_phase[side] = 1;
                    b->still_time[side] = 0.0;
                    want = true;
                }
                continue;
            }
            /* Soft ball dropping onto the flipper: trap it (live catch). */
            if (approach < 450.0 && approach > 60.0 && along > 0.2 && along < 0.9 && gap < 20.0 &&
                bot_uniform(b) < 0.03 * b->skill) {
                b->aim_phase[side] = 1;
                b->still_time[side] = 0.0;
                b->hold[side] = 0.0;
                want = true;
                continue;
            }
            if (approach < 60.0) continue;
            /* Flip when the ball is a lead time away; jitter aims the shot. */
            lead = 0.012 + bot_uniform(b) * (0.05 - 0.02 * b->skill);
            if (gap < approach * lead + 4.0) {
                if (bot_uniform(b) < 0.82 + 0.17 * b->skill) {
                    b->hold[side] = 0.12 + 0.12 * bot_uniform(b);
                    want = true;
                } else {
                    b->cooldown[side] = 0.25;   /* missed reaction */
                }
            }
        }
        if (side == 0) in->flip_left = want;
        else in->flip_right = want;
    }

    /* Nudge away from outlanes now and then, carefully. */
    if (b->nudge_cooldown > 0.0) b->nudge_cooldown -= dt;
    for (i = 0; i < PB_MAX_BALLS && b->nudge_cooldown <= 0.0; ++i) {
        const pb_ball *ball = &w->balls[i];
        if (!ball->active || ball->state != PB_BALL_FREE) continue;
        if (ball->p.y > 760.0 && ball->p.y < 830.0 && ball->v.y > 0.0 &&
            (ball->p.x < 48.0 || (ball->p.x > 434.0 && ball->p.x < 472.0))) {
            if (g->tilt_warnings < 2u && g->tilt_meter < 1.2 && bot_uniform(b) < 0.5 * b->skill)
                in->nudge = ball->p.x < 200.0 ? 2 : 1;
            b->nudge_cooldown = 1.5;
        }
    }
}
