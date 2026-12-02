#ifndef PB_PHYSICS_H
#define PB_PHYSICS_H

/*
 * Pinball physics: a fixed 240 Hz tick split into adaptive substeps. Balls
 * move by exact swept collision (kilix_game_collide2d) against the static
 * table, so nothing tunnels; flippers are tapered capsules driven by a
 * coil model and resolved by conservative advancement (substeps keep the
 * relative motion under a third of the ball radius).
 *
 * Units: millimetres and seconds, y grows toward the player (down screen).
 */

#include "kilix_game_collide2d.h"

#include <stdbool.h>
#include <stdint.h>

#define PB_TICK_HZ 240u
#define PB_TICK_DT (1.0 / 240.0)
#define PB_TABLE_W 520.0
#define PB_TABLE_H 1060.0
#define PB_BALL_R 13.5
#define PB_MAX_BALLS 6u
#define PB_MAX_COLLIDERS 192u
#define PB_MAX_TRIGGERS 64u
#define PB_MAX_EVENTS 96u
#define PB_MAX_SPEED 7000.0
#define PB_FLIPPER_COUNT 2u

enum { PB_LAYER_FIELD = 1u, PB_LAYER_RAMP = 2u };

typedef enum pb_shape { PB_SHAPE_CAPSULE = 1, PB_SHAPE_CIRCLE, PB_SHAPE_ARC } pb_shape;

typedef enum pb_collider_kind {
    PB_COL_WALL = 0,   /* metal/wood rail */
    PB_COL_RUBBER,     /* rubber-ringed post or band */
    PB_COL_SLING,      /* slingshot kicker face */
    PB_COL_BUMPER,     /* pop bumper */
    PB_COL_DROP,       /* drop target (id = index in bank) */
    PB_COL_STANDUP,    /* standup target (id = letter) */
    PB_COL_GATE,       /* one-way gate */
    PB_COL_RAMP_RAIL,  /* ramp side rail (ramp layer) */
    PB_COL_PLUNGER,    /* plunger tip */
    PB_COL_KIND_COUNT
} pb_collider_kind;

typedef struct pb_collider {
    uint8_t shape;
    uint8_t kind;
    uint8_t layers;
    uint8_t id;
    bool enabled;
    bool visible;
    bool one_way;          /* collide only when hit.normal . block > 0 */
    kilix_vec2 block;      /* one-way blocking normal */
    kilix_capsule2d capsule;
    kilix_arc2d arc;
    kilix_vec2 center;     /* circle */
    double radius;         /* circle */
    double restitution;
    double friction;
    double kick;           /* active kick speed (slings, bumpers) */
    double kick_threshold; /* minimum approach speed that fires the kick */
    float flash;           /* render: seconds of hit flash left */
} pb_collider;

typedef enum pb_trigger_kind {
    PB_TRIG_LINE = 1,   /* fires when the centre crosses a-b in direction dir */
    PB_TRIG_CIRCLE      /* fires when the centre enters the circle */
} pb_trigger_shape;

typedef enum pb_switch {
    PB_SW_TOP_LANE = 1,    /* id 0..2 */
    PB_SW_INLANE,          /* id 0 left, 1 right */
    PB_SW_OUTLANE,         /* id 0 left, 1 right */
    PB_SW_SPINNER,
    PB_SW_RAMP_ENTER,
    PB_SW_RAMP_MADE,
    PB_SW_RAMP_EXIT,
    PB_SW_ORBIT_LEFT,      /* entering the left orbit going up */
    PB_SW_ORBIT_RIGHT,     /* entering the right orbit going up */
    PB_SW_ORBIT_TOP,       /* passing the top of the arc (dir id 0 L->R, 1 R->L) */
    PB_SW_SCOOP,
    PB_SW_CORE,
    PB_SW_SHOOTER_EXIT,    /* ball left the shooter lane */
    PB_SW_SHOOTER_LANE,    /* ball resting in the shooter lane */
    PB_SW_KICKBACK,        /* left outlane kicker */
    PB_SW_DRAIN,
    PB_SW_COUNT
} pb_switch;

typedef struct pb_trigger {
    uint8_t shape;
    uint8_t sw;
    uint8_t id;
    uint8_t layers;
    bool enabled;
    kilix_vec2 a, b;   /* line */
    kilix_vec2 dir;    /* line: required crossing direction (0,0 = any) */
    kilix_vec2 center; /* circle */
    double radius;
    float flash;
} pb_trigger;

typedef enum pb_event_kind {
    PB_EV_HIT = 1,     /* collider hit: id = collider index */
    PB_EV_SWITCH,      /* trigger: id = trigger index */
    PB_EV_FLIPPER,     /* ball struck a flipper: id = side */
    PB_EV_BALL_BALL,
    PB_EV_SPIN,        /* spinner completed a revolution */
    PB_EV_DRAIN        /* ball fell out of play */
} pb_event_kind;

typedef struct pb_event {
    uint8_t kind;
    uint8_t ball;
    uint16_t id;
    float strength;    /* impact speed, mm/s */
    kilix_vec2 where;
} pb_event;

typedef enum pb_ball_state {
    PB_BALL_FREE = 0,
    PB_BALL_HELD,      /* parked by rules (scoop, lock, trough) */
    PB_BALL_GONE
} pb_ball_state;

typedef struct pb_ball {
    kilix_vec2 p, v;
    kilix_vec2 prev;
    double roll;       /* visual rotation, radians */
    uint8_t layer;
    uint8_t state;
    bool active;
    uint32_t still_ticks;
} pb_ball;

typedef struct pb_flipper {
    kilix_vec2 pivot;
    double length, r_base, r_tip;
    double rest_angle, up_angle;
    double angle, omega;
    bool energized;
    bool enabled;
    double hold_time;  /* seconds energized (coil heat / hold power) */
} pb_flipper;

typedef struct pb_physics_params {
    double gravity;        /* along-table acceleration, mm/s^2 */
    double rolling_decel;  /* mm/s^2 */
    double linear_drag;    /* 1/s */
    double flip_accel;     /* rad/s^2 */
    double flip_max_omega; /* rad/s */
    double return_accel;
    double return_max_omega;
    double flipper_restitution;
    double flipper_friction;
    double ramp_climb;     /* extra deceleration climbing the ramp */
} pb_physics_params;

typedef struct pb_world {
    pb_physics_params params;
    pb_collider colliders[PB_MAX_COLLIDERS];
    uint32_t collider_count;
    pb_trigger triggers[PB_MAX_TRIGGERS];
    uint32_t trigger_count;
    pb_ball balls[PB_MAX_BALLS];
    pb_flipper flippers[PB_FLIPPER_COUNT];
    pb_event events[PB_MAX_EVENTS];
    uint32_t event_count;
    uint64_t tick;
    uint32_t substeps_last;
    uint32_t substeps_max;
    double spinner_angle, spinner_omega;
    double plunger_pull;       /* 0..1, set by input */
    double plunger_pos;        /* animated 0..1 */
    double plunger_release;    /* pending launch speed */
    bool kickback_fire;
    double kickback_anim;
    bool bumpers_live;         /* off when tilted */
    double nudge_x, nudge_y;   /* visual cabinet offset, mm */
    /* table geometry anchors used by rules and render */
    kilix_vec2 shooter_rest;   /* ball centre resting on the plunger */
    kilix_vec2 scoop_center;
    kilix_vec2 core_center;
    kilix_vec2 kickback_pos;
    int diverter;              /* collider index of the top-arc diverter pin */
    /* ramp centreline (ramp layer) */
    kilix_vec2 ramp_path[24];
    kilix_vec2 ramp_left[24], ramp_right[24];
    uint32_t ramp_points;
    double ramp_apex;          /* path length of the crest */
} pb_world;

void pb_physics_default_params(pb_physics_params *params);
/* Builds the Clockwork Cavern table into world (clears everything). */
void pb_world_init(pb_world *world, const pb_physics_params *params);
/* One 1/240 s tick. Events from the tick are left in world->events. */
void pb_world_step(pb_world *world);

int pb_world_add_ball(pb_world *world, kilix_vec2 position, kilix_vec2 velocity);
void pb_world_remove_ball(pb_world *world, unsigned index);
unsigned pb_world_active_balls(const pb_world *world);
unsigned pb_world_free_balls(const pb_world *world);
void pb_flipper_set(pb_world *world, unsigned side, bool energized);
void pb_world_nudge(pb_world *world, double dx, double dy);
kilix_taper2d pb_flipper_shape(const pb_flipper *flipper);
/* Index of the first collider of a kind/id, or -1. */
int pb_world_find(const pb_world *world, pb_collider_kind kind, unsigned id);
int pb_world_find_trigger(const pb_world *world, pb_switch sw, unsigned id);
void pb_world_set_drop(pb_world *world, unsigned id, bool up);
bool pb_ball_in_shooter_lane(const pb_ball *ball);
double pb_world_energy(const pb_world *world, unsigned ball);
uint64_t pb_world_hash(const pb_world *world);
bool pb_world_valid(const pb_world *world);

#endif
