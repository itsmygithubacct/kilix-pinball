#ifndef PB_GAME_H
#define PB_GAME_H

/*
 * Game rules for Clockwork Cavern. pb_game owns the physics world and runs
 * one deterministic 240 Hz tick at a time: inputs in, physics, then rules
 * react to the switch events. Everything the presentation needs (lamps,
 * DMD messages, sound cues, screen effects) is exposed as plain state so
 * the same core drives the terminal, GPU, headless selftest and tests.
 */

#include "pb_physics.h"
#include "pb_table.h"

#include <stdbool.h>
#include <stdint.h>

#define PB_MAX_PLAYERS 4u
#define PB_MISSION_COUNT 6u
#define PB_MSG_MAX 8u
#define PB_CUE_MAX 64u
#define PB_TEXT_MAX 24u

typedef enum pb_difficulty { PB_DIFF_EASY = 0, PB_DIFF_NORMAL, PB_DIFF_HARD, PB_DIFF_COUNT } pb_difficulty;

typedef struct pb_game_config {
    unsigned balls_per_game;  /* 3 or 5 */
    unsigned difficulty;      /* pb_difficulty */
    unsigned tilt_sensitivity; /* 0 forgiving, 1 normal, 2 strict */
} pb_game_config;

void pb_game_config_default(pb_game_config *config);

typedef enum pb_mission {
    PB_MISSION_BOILER = 0,   /* pop bumpers */
    PB_MISSION_GEARS,        /* spinner */
    PB_MISSION_RAMPS,        /* ramp */
    PB_MISSION_ORBITS,       /* either orbit */
    PB_MISSION_TARGETS,      /* drops and standups */
    PB_MISSION_LANTERNS      /* roving lit shot */
} pb_mission;

typedef enum pb_shot {
    PB_SHOT_ORBIT_L = 0, PB_SHOT_RAMP, PB_SHOT_CORE, PB_SHOT_SCOOP, PB_SHOT_ORBIT_R, PB_SHOT_COUNT
} pb_shot;

typedef enum pb_phase {
    PB_PHASE_IDLE = 0,     /* no game: attract */
    PB_PHASE_PLAY,         /* ball(s) in play or waiting in the shooter lane */
    PB_PHASE_BONUS,        /* end-of-ball bonus count */
    PB_PHASE_OVER          /* game finished */
} pb_phase;

typedef enum pb_mode {
    PB_MODE_NONE = 0,
    PB_MODE_MULTIBALL,     /* forge multiball */
    PB_MODE_WIZARD         /* core overload */
} pb_mode;

typedef enum pb_cue {
    PB_CUE_FLIPPER = 0, PB_CUE_FLIPPER_RELEASE, PB_CUE_SLING, PB_CUE_BUMPER, PB_CUE_RUBBER,
    PB_CUE_WALL, PB_CUE_DROP, PB_CUE_STANDUP, PB_CUE_SPINNER, PB_CUE_ROLLOVER,
    PB_CUE_RAMP, PB_CUE_ORBIT, PB_CUE_SCOOP, PB_CUE_EJECT, PB_CUE_LOCK, PB_CUE_MULTIBALL,
    PB_CUE_JACKPOT, PB_CUE_SUPER_JACKPOT, PB_CUE_MISSION_START, PB_CUE_MISSION_DONE,
    PB_CUE_MISSION_FAIL, PB_CUE_SKILL_SHOT, PB_CUE_EXTRA_BALL, PB_CUE_BALL_SAVE, PB_CUE_DRAIN,
    PB_CUE_TILT_WARN, PB_CUE_TILT, PB_CUE_KICKBACK, PB_CUE_PLUNGE, PB_CUE_BONUS_TICK,
    PB_CUE_COMBO, PB_CUE_WIZARD, PB_CUE_GAME_OVER, PB_CUE_START, PB_CUE_MENU_MOVE,
    PB_CUE_MENU_SELECT, PB_CUE_LANE_COMPLETE, PB_CUE_BALL_CLICK, PB_CUE_NUDGE,
    PB_CUE_COUNT
} pb_cue;

typedef struct pb_cue_event {
    uint8_t cue;
    float gain;   /* 0..1 */
    float pan;    /* -1 left .. 1 right */
} pb_cue_event;

typedef enum pb_msg_style {
    PB_MSG_PLAIN = 0,   /* two lines */
    PB_MSG_BIG,         /* one large line, second small */
    PB_MSG_JACKPOT,     /* flashing banner with burst */
    PB_MSG_MULTIBALL,   /* gears + running cat */
    PB_MSG_MISSION,     /* mission intro with portrait */
    PB_MSG_SCROLL       /* top line scrolls */
} pb_msg_style;

typedef struct pb_message {
    char top[PB_TEXT_MAX];
    char bottom[PB_TEXT_MAX];
    uint8_t style;
    float time, duration;
} pb_message;

typedef struct pb_input {
    bool flip_left, flip_right;
    bool plunger;          /* held: pulls the plunger */
    bool launch;           /* edge: auto-launch at the skill-shot strength */
    int8_t nudge;          /* edge: 1 left, 2 right, 3 up */
    bool start;            /* edge: start game / add player */
} pb_input;

typedef struct pb_mission_state {
    uint8_t done[PB_MISSION_COUNT];
    unsigned completed_count;
} pb_mission_state;

/* Everything that belongs to one player and survives player changes. */
typedef struct pb_player {
    uint64_t score;
    unsigned ball;               /* 1-based ball number */
    unsigned extra_balls;        /* earned, not yet played */
    unsigned extra_balls_earned; /* this game */
    bool extra_ball_lit;
    unsigned bonus_mult;         /* 1..10 */
    uint8_t lanes;               /* bitmask of lit top lanes */
    uint8_t kilix;               /* bitmask of KILIX standups */
    unsigned kilix_sets;
    bool mission_lit;
    unsigned mission_select;
    pb_mission_state missions;
    unsigned locks;              /* balls locked toward forge multiball */
    bool lock_lit;
    unsigned multiballs_played;
    bool wizard_lit;
    bool kickback_lit;
    unsigned spinner_toward_kickback;
    /* bonus counters (per ball) */
    unsigned ramps, orbits, targets, spins, bumpers, missions_ball;
    unsigned ramps_toward_xb;
} pb_player;

typedef struct pb_stats {
    unsigned balls_played;
    unsigned drains_left_outlane, drains_right_outlane, drains_center;
    unsigned saves, tilts, multiballs, wizards, missions_started, missions_completed;
    unsigned jackpots, super_jackpots, skill_shots, combos, extra_balls;
    unsigned ramps, orbits, scoops, locks, kickbacks;
    double ball_time_total, ball_time_min, ball_time_max;
} pb_stats;

typedef struct pb_game {
    pb_world world;
    pb_game_config config;
    pb_phase phase;
    uint32_t rng;
    uint64_t tick;
    double time;                 /* seconds since pb_game_init */

    unsigned player_count;
    unsigned current;
    pb_player players[PB_MAX_PLAYERS];

    /* ball-in-play state */
    bool ball_in_shooter;        /* waiting for a plunge */
    bool ball_launched;          /* left the shooter lane this ball */
    double ball_start_time;      /* time of first launch */
    double ball_save_timer;
    double ball_save_grace;      /* keeps the save alive briefly after the timer */
    unsigned balls_in_play;      /* on the table, including held */
    unsigned serve_pending;      /* balls waiting to be auto-launched */
    double serve_timer;
    bool auto_launch;            /* next served ball launches itself */
    double plunger_hold;         /* seconds the plunger has been pulled */
    int skill_lane;              /* -1 none, else lit lane */
    double skill_timer;          /* window after plunge */
    double skill_rotate;

    /* holes */
    int scoop_ball;              /* ball index held in scoop, -1 none */
    double scoop_timer;
    bool scoop_via_core;         /* subway from the core */
    double core_reset_timer;     /* drop bank reset countdown */
    bool drops_down[3];
    double drop_reset_timer;

    /* modes */
    pb_mode mode;
    int mission;                 /* running mission or -1 */
    double mission_timer;
    unsigned mission_progress, mission_goal;
    int lantern_shot;            /* pb_shot lit in lantern hunt */
    uint8_t jackpots_lit;        /* bitmask of pb_shot */
    bool super_lit;
    uint64_t jackpot_value;
    unsigned wizard_shots;
    double mode_intro;           /* seconds of ball-held intro */

    /* combos and hurry-ups */
    pb_shot last_shot;
    double combo_timer;
    unsigned combo_count;
    double inlane_timer[2];      /* opposite-shot double value */

    /* tilt */
    double tilt_meter;
    unsigned tilt_warnings;
    bool tilted;
    double nudge_cooldown;

    /* end-of-ball bonus */
    double bonus_timer;
    unsigned bonus_step;
    uint64_t bonus_total, bonus_shown;

    /* ball search */
    double idle_timer;

    /* presentation */
    pb_message messages[PB_MSG_MAX];
    unsigned message_count;
    pb_cue_event cues[PB_CUE_MAX];
    unsigned cue_count;
    double shake, flash;
    uint32_t flash_color;
    unsigned show;               /* light show id (0 none) */
    double show_timer;
    double lamp_pulse[PB_LAMP_COUNT];
    bool prev_flip[2];

    /* replay and analysis */
    pb_stats stats;
    bool game_over_event;        /* set for one tick when a game ends */
    bool ball_end_event;
} pb_game;

void pb_game_init(pb_game *game, const pb_game_config *config, uint32_t seed);
/* Starts a fresh game with one player. */
void pb_game_start(pb_game *game);
bool pb_game_add_player(pb_game *game);
void pb_game_tick(pb_game *game, const pb_input *input);
/* Lamp states for the renderer. */
struct pb_lamp_view;
void pb_game_lamps(const pb_game *game, struct pb_lamp_view *view);
/* Plunger strength for a pull held for seconds (0..1 normalised). */
double pb_plunger_speed(double pull);
double pb_plunger_pull(double seconds);
/* Pops the next sound cue; false when the queue is empty. */
bool pb_game_pop_cue(pb_game *game, pb_cue_event *cue);
const pb_message *pb_game_message(const pb_game *game);
const char *pb_mission_name(unsigned mission);
const char *pb_mission_goal_text(const pb_game *game, char *buffer, unsigned size);
uint64_t pb_game_hash(const pb_game *game);

/* Jumps straight into a state, for render-test scenes and rule tests. */
typedef enum pb_debug {
    PB_DEBUG_LIGHT_LOCK = 0,
    PB_DEBUG_MULTIBALL,
    PB_DEBUG_MISSION,      /* arg: mission index */
    PB_DEBUG_WIZARD,
    PB_DEBUG_TILT,
    PB_DEBUG_LIGHT_MISSION_ALL_BUT_ONE
} pb_debug;
void pb_game_debug(pb_game *game, pb_debug what, unsigned arg);
const pb_player *pb_game_player(const pb_game *game);
unsigned pb_game_ball_save_seconds(const pb_game *game);

#endif
