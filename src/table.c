/* Clockwork Cavern: the table layout. All coordinates in millimetres, origin
 * at the top-left of the playfield, y toward the player. The lower playfield
 * is symmetric about x = 241 (between the left wall and the shooter divider). */
#include "pb_physics.h"
#include "pb_table.h"

#include <math.h>
#include <string.h>

#define DEG (3.14159265358979323846 / 180.0)

static pb_collider *add_collider(pb_world *w, pb_shape shape, pb_collider_kind kind,
                                 unsigned layers, unsigned id)
{
    pb_collider *c;
    if (w->collider_count >= PB_MAX_COLLIDERS) return NULL;
    c = &w->colliders[w->collider_count++];
    memset(c, 0, sizeof(*c));
    c->shape = (uint8_t)shape;
    c->kind = (uint8_t)kind;
    c->layers = (uint8_t)layers;
    c->id = (uint8_t)id;
    c->enabled = true;
    c->visible = true;
    switch (kind) {
    case PB_COL_RUBBER: c->restitution = 0.78; c->friction = 0.12; break;
    case PB_COL_SLING: c->restitution = 0.7; c->friction = 0.1;
        c->kick = 1000.0; c->kick_threshold = 160.0; break;
    case PB_COL_BUMPER: c->restitution = 0.7; c->friction = 0.05;
        c->kick = 1250.0; c->kick_threshold = 40.0; break;
    case PB_COL_DROP: case PB_COL_STANDUP: c->restitution = 0.45; c->friction = 0.1; break;
    case PB_COL_GATE: c->restitution = 0.3; c->friction = 0.05; break;
    case PB_COL_PLUNGER: c->restitution = 0.15; c->friction = 0.3; break;
    case PB_COL_RAMP_RAIL: c->restitution = 0.35; c->friction = 0.06; break;
    default: c->restitution = 0.5; c->friction = 0.07; break;
    }
    return c;
}

static pb_collider *wall(pb_world *w, double ax, double ay, double bx, double by,
                         double r, pb_collider_kind kind, unsigned layers)
{
    pb_collider *c = add_collider(w, PB_SHAPE_CAPSULE, kind, layers, 0);
    if (c) c->capsule = (kilix_capsule2d){{ax, ay}, {bx, by}, r};
    return c;
}

static void chain(pb_world *w, const double *xy, unsigned points, double r,
                  pb_collider_kind kind, unsigned layers)
{
    unsigned i;
    for (i = 0; i + 1u < points; ++i)
        (void)wall(w, xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], r, kind, layers);
}

static pb_collider *arc(pb_world *w, double cx, double cy, double radius,
                        double start_deg, double sweep_deg, double thick,
                        pb_collider_kind kind, unsigned layers)
{
    pb_collider *c = add_collider(w, PB_SHAPE_ARC, kind, layers, 0);
    if (c) c->arc = (kilix_arc2d){{cx, cy}, radius, start_deg * DEG, sweep_deg * DEG, thick};
    return c;
}

static pb_collider *circle(pb_world *w, double cx, double cy, double radius,
                           pb_collider_kind kind, unsigned layers, unsigned id)
{
    pb_collider *c = add_collider(w, PB_SHAPE_CIRCLE, kind, layers, id);
    if (c) { c->center = kilix_v2(cx, cy); c->radius = radius; }
    return c;
}

static pb_trigger *line_trigger(pb_world *w, pb_switch sw, unsigned id, double ax,
                                double ay, double bx, double by, double dx, double dy,
                                unsigned layers)
{
    pb_trigger *t;
    if (w->trigger_count >= PB_MAX_TRIGGERS) return NULL;
    t = &w->triggers[w->trigger_count++];
    memset(t, 0, sizeof(*t));
    t->shape = PB_TRIG_LINE;
    t->sw = (uint8_t)sw;
    t->id = (uint8_t)id;
    t->layers = (uint8_t)layers;
    t->enabled = true;
    t->a = kilix_v2(ax, ay);
    t->b = kilix_v2(bx, by);
    t->dir = kilix_v2(dx, dy);
    return t;
}

static pb_trigger *circle_trigger(pb_world *w, pb_switch sw, unsigned id, double cx,
                                  double cy, double radius, unsigned layers)
{
    pb_trigger *t;
    if (w->trigger_count >= PB_MAX_TRIGGERS) return NULL;
    t = &w->triggers[w->trigger_count++];
    memset(t, 0, sizeof(*t));
    t->shape = PB_TRIG_CIRCLE;
    t->sw = (uint8_t)sw;
    t->id = (uint8_t)id;
    t->layers = (uint8_t)layers;
    t->enabled = true;
    t->center = kilix_v2(cx, cy);
    t->radius = radius;
    return t;
}

/* Mirror an x coordinate about the lower playfield centre line. */
static double mx(double x) { return 2.0 * PB_TABLE_CENTER_X - x; }

static void build_ramp(pb_world *w)
{
    /* Centreline of the Forge Ramp: up from the mouth, a U-turn at the top
     * left, then a wireform down the left flank into the left inlane. */
    static const double path[][2] = {
        {128, 528}, {128, 430}, {126, 360}, {118, 312}, {102, 284}, {80, 270},
        {58, 276}, {42, 298}, {33, 340}, {31, 420}, {31, 520}, {31, 610},
        {35, 670}, {48, 724}, {66, 768}, {77, 800}
    };
    const unsigned n = (unsigned)(sizeof(path) / sizeof(path[0]));
    const double half = PB_RAMP_HALF_WIDTH;
    double left[16][2], right[16][2], length = 0.0;
    unsigned i;
    for (i = 0; i < n; ++i) {
        kilix_vec2 tangent;
        if (i == 0) tangent = kilix_v2(path[1][0] - path[0][0], path[1][1] - path[0][1]);
        else if (i + 1u == n) tangent = kilix_v2(path[i][0] - path[i - 1][0], path[i][1] - path[i - 1][1]);
        else tangent = kilix_v2(path[i + 1][0] - path[i - 1][0], path[i + 1][1] - path[i - 1][1]);
        double h = i == 0 ? half + 10.0 : half;   /* funnel at the mouth */
        tangent = kilix_v2_normalize(tangent);
        left[i][0] = path[i][0] - tangent.y * h;   /* left of travel */
        left[i][1] = path[i][1] + tangent.x * h;
        right[i][0] = path[i][0] + tangent.y * h;
        right[i][1] = path[i][1] - tangent.x * h;
        if (i == 0) {
            /* The west lip ("right" of upward travel) flares down toward the
             * flippers so shots arriving on the diagonal from the right
             * flipper are steered up the ramp instead of bouncing off a post. */
            right[0][0] = 90.0;
            right[0][1] = 556.0;
            /* East post sits back so diagonal shots clear it; the gap to the
             * core wall stays wider than a ball so nothing can wedge there. */
            left[0][0] = 166.0;
            left[0][1] = 534.0;
        }
        w->ramp_left[i] = kilix_v2(left[i][0], left[i][1]);
        w->ramp_right[i] = kilix_v2(right[i][0], right[i][1]);
        w->ramp_path[i] = kilix_v2(path[i][0], path[i][1]);
        if (i > 0) {
            length += hypot(path[i][0] - path[i - 1][0], path[i][1] - path[i - 1][1]);
            if (i == 5u) w->ramp_apex = length;
        }
    }
    w->ramp_points = n;
    chain(w, &left[0][0], n, 3.0, PB_COL_RAMP_RAIL, PB_LAYER_RAMP);
    chain(w, &right[0][0], n, 3.0, PB_COL_RAMP_RAIL, PB_LAYER_RAMP);
    /* The flared left lip is solid for playfield balls too. */
    (void)wall(w, right[0][0], right[0][1], right[0][0] + (right[1][0] - right[0][0]) * 0.35,
               right[0][1] + (right[1][1] - right[0][1]) * 0.35, 3.0, PB_COL_WALL, PB_LAYER_FIELD);
    /* Mouth posts collide on both layers so the flap edges are solid. */
    (void)circle(w, left[0][0], left[0][1], 5.0, PB_COL_RUBBER,
                 PB_LAYER_FIELD | PB_LAYER_RAMP, 0);
    (void)circle(w, right[0][0], right[0][1], 5.0, PB_COL_RUBBER,
                 PB_LAYER_FIELD | PB_LAYER_RAMP, 0);
    /* Entering: crossing the lip going up lifts the ball onto the ramp. */
    (void)line_trigger(w, PB_SW_RAMP_ENTER, 0, 100.0, 520.0,
                       left[0][0] - 4.0, 520.0, 0.0, -1.0, PB_LAYER_FIELD);
    /* Rolling back out of the mouth drops it to the playfield. */
    (void)line_trigger(w, PB_SW_RAMP_ENTER, 1, 100.0, 522.0,
                       left[0][0] - 4.0, 522.0, 0.0, 1.0, PB_LAYER_RAMP);
    /* Over the crest. */
    (void)line_trigger(w, PB_SW_RAMP_MADE, 0, 80.0, 270.0 - half, 80.0, 270.0 + half,
                       -1.0, 0.0, PB_LAYER_RAMP);
    /* Leaving the wireform into the inlane. */
    (void)line_trigger(w, PB_SW_RAMP_EXIT, 0, 77.0 - half, 790.0, 77.0 + half, 790.0,
                       0.0, 1.0, PB_LAYER_RAMP);
}

void pb_table_build(pb_world *w)
{
    pb_collider *c;
    unsigned i;
    const double cxl = PB_TABLE_CENTER_X;
    (void)cxl;

    /* ---- Cabinet walls and the top arc ---- */
    (void)wall(w, 8, 262, 8, 1075, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)arc(w, 260, 262, 252, 180, 180, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)wall(w, 512, 262, 512, 1075, 4, PB_COL_WALL, PB_LAYER_FIELD);
    /* Shooter lane divider and plunger tip. */
    (void)wall(w, 470, 340, 470, 1075, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)wall(w, 474, 1044, 508, 1044, 0.5, PB_COL_PLUNGER, PB_LAYER_FIELD);
    w->shooter_rest = kilix_v2(491.0, 1044.0 - PB_BALL_R - 0.6);
    /* One-way gate: the plunged ball passes up; balls returning around the
     * arc are turned into the right orbit lane. */
    c = wall(w, 508, 296, 472, 334, 2, PB_COL_GATE, PB_LAYER_FIELD);
    if (c) {
        kilix_vec2 d = kilix_v2_normalize(kilix_v2(-36.0, 38.0));
        c->one_way = true;
        c->block = kilix_v2(-d.y, d.x);
        if (kilix_v2_dot(c->block, kilix_v2(0.0, -1.0)) < 0.0)
            c->block = kilix_v2_scale(c->block, -1.0);
    }
    (void)line_trigger(w, PB_SW_SHOOTER_EXIT, 0, 474, 360, 508, 360, 0, -1, PB_LAYER_FIELD);
    (void)circle_trigger(w, PB_SW_SHOOTER_LANE, 0, w->shooter_rest.x, w->shooter_rest.y,
                         8.0, PB_LAYER_FIELD);

    /* ---- Orbit lanes ---- */
    /* Orbit guides flare toward the opposite flipper at the bottom. */
    (void)wall(w, 56, 300, 56, 515, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)wall(w, 56, 515, 84, 588, 4, PB_COL_WALL, PB_LAYER_FIELD);
    /* Roof over the gap between the left guide and the ramp mouth post, so
     * a ball cannot wedge there; it rolls off toward the playfield. */
    c = wall(w, 56, 468, 96, 498, 3, PB_COL_WALL, PB_LAYER_FIELD);
    if (c) c->restitution = 0.3;
    (void)wall(w, 426, 300, 426, 515, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)wall(w, 426, 515, 398, 588, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)circle(w, 84, 588, 6, PB_COL_RUBBER, PB_LAYER_FIELD, 0);
    (void)circle(w, 398, 588, 6, PB_COL_RUBBER, PB_LAYER_FIELD, 0);
    (void)line_trigger(w, PB_SW_SPINNER, 0, 12, 540, 52, 540, 0, 0, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_ORBIT_LEFT, 0, 12, 420, 52, 420, 0, -1, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_ORBIT_RIGHT, 0, 430, 420, 466, 420, 0, -1, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_ORBIT_TOP, 0, 250, 8, 250, 70, 1, 0, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_ORBIT_TOP, 1, 250, 8, 250, 70, -1, 0, PB_LAYER_FIELD);
    /* Kinks above the outlanes steer wall-huggers into the inlanes. */
    (void)wall(w, 12, 640, 40, 690, 5, PB_COL_RUBBER, PB_LAYER_FIELD);
    (void)wall(w, mx(12), 640, mx(40), 690, 5, PB_COL_RUBBER, PB_LAYER_FIELD);

    /* ---- Top rollover lanes ---- */
    for (i = 0; i < 4u; ++i) {
        double x = 172.0 + 45.0 * (double)i;
        c = wall(w, x, 104, x, 150, 2.5, PB_COL_WALL, PB_LAYER_FIELD);
        if (c) c->restitution = 0.2;
    }
    /* Boiler diverter: a pin that rises out of the top arc during missions
     * and drops orbit shots into the pop bumpers. Down by default. */
    c = wall(w, 366.5, 33.6, 346.6, 76.2, 4, PB_COL_GATE, PB_LAYER_FIELD);
    if (c) {
        c->enabled = false;
        c->restitution = 0.25;
        c->id = 1;
        w->diverter = (int)(c - w->colliders);
    }
    /* Feed deflector: soft plunges that leave the arc roll back into the lanes. */
    c = wall(w, 330, 86, 309, 104, 2.5, PB_COL_WALL, PB_LAYER_FIELD);
    if (c) c->restitution = 0.2;
    for (i = 0; i < 3u; ++i) {
        double x0 = 176.0 + 45.0 * (double)i;
        (void)line_trigger(w, PB_SW_TOP_LANE, i, x0, 132, x0 + 37, 132, 0, 1, PB_LAYER_FIELD);
    }

    /* ---- Pop bumpers ---- */
    (void)circle(w, 196, 230, 24, PB_COL_BUMPER, PB_LAYER_FIELD, 0);
    (void)circle(w, 290, 230, 24, PB_COL_BUMPER, PB_LAYER_FIELD, 1);
    (void)circle(w, 243, 308, 24, PB_COL_BUMPER, PB_LAYER_FIELD, 2);

    /* ---- Forge core: drop-target gate guarding a sink hole ---- */
    (void)wall(w, 205, 470, 205, 556, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)wall(w, 277, 470, 277, 556, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)arc(w, 241, 470, 36, 180, 180, 4, PB_COL_WALL, PB_LAYER_FIELD);
    for (i = 0; i < 3u; ++i) {
        double x0 = 210.0 + 21.5 * (double)i;
        c = wall(w, x0, 560, x0 + 19.0, 560, 3.5, PB_COL_DROP, PB_LAYER_FIELD);
        if (c) c->id = (uint8_t)i;
    }
    w->core_center = kilix_v2(241, 500);
    (void)circle_trigger(w, PB_SW_CORE, 0, 241, 500, 15, PB_LAYER_FIELD);

    /* ---- Forge scoop (mission start / eject) ---- */
    w->scoop_center = kilix_v2(350, 468);
    (void)arc(w, 350, 468, 31, 174, 230, 4, PB_COL_WALL, PB_LAYER_FIELD);
    (void)circle_trigger(w, PB_SW_SCOOP, 0, 350, 468, 15, PB_LAYER_FIELD);

    /* ---- K-I-L-I-X standups on the orbit guides ---- */
    c = wall(w, 63, 382, 63, 404, 3, PB_COL_STANDUP, PB_LAYER_FIELD); if (c) c->id = 0;
    c = wall(w, 63, 432, 63, 454, 3, PB_COL_STANDUP, PB_LAYER_FIELD); if (c) c->id = 1;
    c = wall(w, 419, 360, 419, 382, 3, PB_COL_STANDUP, PB_LAYER_FIELD); if (c) c->id = 2;
    c = wall(w, 419, 410, 419, 432, 3, PB_COL_STANDUP, PB_LAYER_FIELD); if (c) c->id = 3;
    c = wall(w, 419, 460, 419, 482, 3, PB_COL_STANDUP, PB_LAYER_FIELD); if (c) c->id = 4;

    /* ---- Lower playfield: inlanes, outlanes, slings ---- */
    {
        static const double sep[] = {50, 760, 50, 880, 146, 937};
        double sep_r[6];
        for (i = 0; i < 3u; ++i) { sep_r[2 * i] = mx(sep[2 * i]); sep_r[2 * i + 1] = sep[2 * i + 1]; }
        uint32_t first = w->collider_count, k;
        chain(w, sep, 3, 4, PB_COL_WALL, PB_LAYER_FIELD);
        chain(w, sep_r, 3, 4, PB_COL_WALL, PB_LAYER_FIELD);
        /* Inlane guides are dead metal so the ball feeds smoothly to the flipper. */
        for (k = first; k < w->collider_count; ++k) w->colliders[k].restitution = 0.12;
        (void)circle(w, 50, 760, 6, PB_COL_RUBBER, PB_LAYER_FIELD, 0);
        (void)circle(w, mx(50), 760, 6, PB_COL_RUBBER, PB_LAYER_FIELD, 0);
    }
    /* Slingshots: rubber back edges and a kicking hypotenuse. */
    (void)wall(w, 98, 770, 98, 860, 4, PB_COL_RUBBER, PB_LAYER_FIELD);
    (void)wall(w, 98, 860, 146, 890, 4, PB_COL_RUBBER, PB_LAYER_FIELD);
    c = wall(w, 98, 770, 146, 890, 4, PB_COL_SLING, PB_LAYER_FIELD); if (c) c->id = 0;
    (void)wall(w, mx(98), 770, mx(98), 860, 4, PB_COL_RUBBER, PB_LAYER_FIELD);
    (void)wall(w, mx(98), 860, mx(146), 890, 4, PB_COL_RUBBER, PB_LAYER_FIELD);
    c = wall(w, mx(98), 770, mx(146), 890, 4, PB_COL_SLING, PB_LAYER_FIELD); if (c) c->id = 1;

    (void)line_trigger(w, PB_SW_INLANE, 0, 54, 820, 94, 820, 0, 1, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_INLANE, 1, mx(94), 820, mx(54), 820, 0, 1, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_OUTLANE, 0, 12, 830, 46, 830, 0, 1, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_OUTLANE, 1, mx(46), 830, mx(12), 830, 0, 1, PB_LAYER_FIELD);
    w->kickback_pos = kilix_v2(29, 1000);
    (void)line_trigger(w, PB_SW_KICKBACK, 0, 12, 985, 46, 985, 0, 1, PB_LAYER_FIELD);
    (void)line_trigger(w, PB_SW_DRAIN, 0, 0, 1062, 470, 1062, 0, 1, PB_LAYER_FIELD);

    build_ramp(w);

    /* ---- Flippers ---- */
    w->flippers[0] = (pb_flipper){.pivot = {150, 955}, .length = 74, .r_base = 11,
        .r_tip = 5.5, .rest_angle = 30 * DEG, .up_angle = -32 * DEG, .enabled = true};
    w->flippers[1] = (pb_flipper){.pivot = {mx(150), 955}, .length = 74, .r_base = 11,
        .r_tip = 5.5, .rest_angle = 150 * DEG, .up_angle = 212 * DEG, .enabled = true};
    w->flippers[0].angle = w->flippers[0].rest_angle;
    w->flippers[1].angle = w->flippers[1].rest_angle;
}

#define AMBER 0xffa632u
#define TEAL 0x3ee8e0u
#define RED 0xff4a3au
#define WHITE 0xfff1d8u
#define GREEN 0x6aff7au
#define VIOLET 0xc58bffu
#define GOLD 0xffd34au
#define UP (-90.0 * DEG)

const pb_lamp_def pb_lamp_defs[PB_LAMP_COUNT] = {
    [PB_LAMP_LANE_0] = {194.5, 170, 7, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_LANE_1] = {239.5, 170, 7, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_LANE_2] = {284.5, 170, 7, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_KILIX_0] = {82, 393, 8, 0, TEAL, PB_LAMP_SHAPE_LETTER, "K"},
    [PB_LAMP_KILIX_1] = {82, 443, 8, 0, TEAL, PB_LAMP_SHAPE_LETTER, "I"},
    [PB_LAMP_KILIX_2] = {400, 371, 8, 0, TEAL, PB_LAMP_SHAPE_LETTER, "L"},
    [PB_LAMP_KILIX_3] = {400, 421, 8, 0, TEAL, PB_LAMP_SHAPE_LETTER, "I"},
    [PB_LAMP_KILIX_4] = {400, 471, 8, 0, TEAL, PB_LAMP_SHAPE_LETTER, "X"},
    [PB_LAMP_LOCK_0] = {219, 588, 6, 0, VIOLET, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_LOCK_1] = {241, 588, 6, 0, VIOLET, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_LOCK_2] = {263, 588, 6, 0, VIOLET, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_CORE] = {241, 622, 13, UP, RED, PB_LAMP_SHAPE_ARROW, ""},
    [PB_LAMP_RAMP] = {128, 566, 13, UP, AMBER, PB_LAMP_SHAPE_ARROW, ""},
    [PB_LAMP_RAMP_JACKPOT] = {128, 600, 8, 0, GOLD, PB_LAMP_SHAPE_STAR, ""},
    [PB_LAMP_ORBIT_L] = {46, 628, 12, UP, TEAL, PB_LAMP_SHAPE_ARROW, ""},
    [PB_LAMP_ORBIT_L_JACKPOT] = {34, 600, 7, 0, GOLD, PB_LAMP_SHAPE_STAR, ""},
    [PB_LAMP_ORBIT_R] = {436, 628, 12, UP, TEAL, PB_LAMP_SHAPE_ARROW, ""},
    [PB_LAMP_ORBIT_R_JACKPOT] = {448, 600, 7, 0, GOLD, PB_LAMP_SHAPE_STAR, ""},
    [PB_LAMP_SCOOP] = {318, 534, 13, -72.0 * DEG, RED, PB_LAMP_SHAPE_ARROW, ""},
    [PB_LAMP_EXTRA_BALL] = {300, 570, 8, 0, GREEN, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_MISSION_0] = {241, 668, 7, 0, AMBER, PB_LAMP_SHAPE_TRIANGLE, ""},
    [PB_LAMP_MISSION_1] = {269, 684, 7, 0, AMBER, PB_LAMP_SHAPE_TRIANGLE, ""},
    [PB_LAMP_MISSION_2] = {269, 716, 7, 0, AMBER, PB_LAMP_SHAPE_TRIANGLE, ""},
    [PB_LAMP_MISSION_3] = {241, 732, 7, 0, AMBER, PB_LAMP_SHAPE_TRIANGLE, ""},
    [PB_LAMP_MISSION_4] = {213, 716, 7, 0, AMBER, PB_LAMP_SHAPE_TRIANGLE, ""},
    [PB_LAMP_MISSION_5] = {213, 684, 7, 0, AMBER, PB_LAMP_SHAPE_TRIANGLE, ""},
    [PB_LAMP_WIZARD] = {241, 700, 11, 0, WHITE, PB_LAMP_SHAPE_STAR, ""},
    [PB_LAMP_SHOOT_AGAIN] = {241, 1022, 9, 0, RED, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_KICKBACK] = {29, 950, 8, UP, GREEN, PB_LAMP_SHAPE_ARROW, ""},
    [PB_LAMP_MULT_2] = {201, 820, 6, 0, WHITE, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_MULT_4] = {221, 828, 6, 0, WHITE, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_MULT_6] = {241, 831, 6, 0, WHITE, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_MULT_8] = {261, 828, 6, 0, WHITE, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_MULT_10] = {281, 820, 6, 0, WHITE, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_INLANE_L] = {74, 845, 6, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_INLANE_R] = {408, 845, 6, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_OUTLANE_L] = {29, 870, 6, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_OUTLANE_R] = {453, 870, 6, 0, AMBER, PB_LAMP_SHAPE_ROUND, ""},
    [PB_LAMP_SPINNER] = {32, 575, 6, 0, TEAL, PB_LAMP_SHAPE_ROUND, ""},
};
