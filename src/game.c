#include "pb_game.h"
#include "pb_render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- tuning ------------------------------------------------------------ */

#define SCORE_SLING 110u
#define SCORE_RUBBER 10u
#define SCORE_BUMPER 1000u
#define SCORE_SPIN 250u
#define SCORE_LANE 2500u
#define SCORE_LANE_SET 25000u
#define SCORE_INLANE 1000u
#define SCORE_OUTLANE 10000u
#define SCORE_DROP 3000u
#define SCORE_DROP_SET 20000u
#define SCORE_STANDUP 2500u
#define SCORE_KILIX_SET 50000u
#define SCORE_RAMP 25000u
#define SCORE_ORBIT 20000u
#define SCORE_SCOOP 15000u
#define SCORE_CORE 30000u
#define SCORE_LOCK 50000u
#define SCORE_SKILL 100000u
#define SCORE_COMBO 50000u
#define SCORE_JACKPOT 250000u
#define SCORE_SUPER 1000000u
#define SCORE_MISSION 500000u
#define SCORE_WIZARD_SHOT 500000u
#define SCORE_OVERLOAD 5000000u
#define SCORE_EXTRA_BALL 100000u

#define SCOOP_HOLD 1.1
#define SCOOP_HOLD_LONG 2.6
#define COMBO_WINDOW 3.5
#define INLANE_WINDOW 4.0
#define SKILL_WINDOW 4.0
#define LANTERN_PERIOD 4.0
#define BALL_SEARCH_SECONDS 6.0
#define MULTIBALL_SAVE 15.0

static const char *const mission_names[PB_MISSION_COUNT] = {
    "BOILER BLAST", "GEAR GRINDER", "RAMP RUN", "ORBIT EXPRESS", "TARGET PRACTICE", "LANTERN HUNT"
};
static const unsigned mission_goals[PB_MISSION_COUNT] = {10, 20, 3, 3, 6, 2};
static const unsigned mission_step_score[PB_MISSION_COUNT] = {10000, 5000, 100000, 80000, 30000, 150000};
static const pb_lamp shot_lamp[PB_SHOT_COUNT] = {
    PB_LAMP_ORBIT_L, PB_LAMP_RAMP, PB_LAMP_CORE, PB_LAMP_SCOOP, PB_LAMP_ORBIT_R
};
static const pb_lamp shot_jackpot_lamp[PB_SHOT_COUNT] = {
    PB_LAMP_ORBIT_L_JACKPOT, PB_LAMP_RAMP_JACKPOT, PB_LAMP_CORE, PB_LAMP_SCOOP, PB_LAMP_ORBIT_R_JACKPOT
};
static const char *const shot_names[PB_SHOT_COUNT] = {"LEFT ORBIT", "RAMP", "CORE", "SCOOP", "RIGHT ORBIT"};

const char *pb_mission_name(unsigned mission)
{
    return mission < PB_MISSION_COUNT ? mission_names[mission] : "";
}

void pb_game_config_default(pb_game_config *c)
{
    c->balls_per_game = 3;
    c->difficulty = PB_DIFF_NORMAL;
    c->tilt_sensitivity = 1;
}

/* ---- small helpers ----------------------------------------------------- */

static uint32_t rng_next(pb_game *g)
{
    uint32_t x = g->rng ? g->rng : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

static pb_player *player(pb_game *g)
{
    return &g->players[g->current];
}

const pb_player *pb_game_player(const pb_game *g)
{
    return &g->players[g->current];
}

static void cue(pb_game *g, pb_cue c, double gain, double x)
{
    pb_cue_event *e;
    if (g->cue_count >= PB_CUE_MAX) return;
    e = &g->cues[g->cue_count++];
    e->cue = (uint8_t)c;
    e->gain = (float)(gain < 0.0 ? 0.0 : gain > 1.0 ? 1.0 : gain);
    e->pan = (float)((x - PB_TABLE_CENTER_X) / 300.0);
}

bool pb_game_pop_cue(pb_game *g, pb_cue_event *out)
{
    if (g->cue_count == 0) return false;
    *out = g->cues[0];
    memmove(g->cues, g->cues + 1, (g->cue_count - 1u) * sizeof(g->cues[0]));
    --g->cue_count;
    return true;
}

static void message(pb_game *g, pb_msg_style style, double duration, const char *top, const char *bottom)
{
    pb_message *m;
    if (g->message_count >= PB_MSG_MAX) {
        /* Keep the one on screen, drop the oldest waiting. */
        memmove(g->messages + 1, g->messages + 2, (PB_MSG_MAX - 2u) * sizeof(g->messages[0]));
        g->message_count = PB_MSG_MAX - 1u;
    }
    m = &g->messages[g->message_count++];
    memset(m, 0, sizeof(*m));
    snprintf(m->top, sizeof(m->top), "%.23s", top ? top : "");
    snprintf(m->bottom, sizeof(m->bottom), "%.23s", bottom ? bottom : "");
    m->style = (uint8_t)style;
    m->duration = (float)duration;
}

/* Urgent messages replace whatever is queued. */
static void message_now(pb_game *g, pb_msg_style style, double duration, const char *top, const char *bottom)
{
    g->message_count = 0;
    message(g, style, duration, top, bottom);
}

const pb_message *pb_game_message(const pb_game *g)
{
    return g->message_count ? &g->messages[0] : NULL;
}

static void format_score(uint64_t v, char *out, size_t size)
{
    char digits[32], tmp[48];
    int n = snprintf(digits, sizeof(digits), "%llu", (unsigned long long)v), i, j = 0;
    for (i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % 3 == 0) tmp[j++] = ',';
        tmp[j++] = digits[i];
    }
    tmp[j] = '\0';
    if (size == 0) return;
    if ((size_t)j >= size) j = (int)size - 1;
    memcpy(out, tmp, (size_t)j);
    out[j] = '\0';
}

static void add_score(pb_game *g, uint64_t points)
{
    if (g->tilted || g->phase != PB_PHASE_PLAY) return;
    player(g)->score += points;
}

static void effect(pb_game *g, double shake, double flash, uint32_t color)
{
    if (shake > g->shake) g->shake = shake;
    if (flash > g->flash) {
        g->flash = flash;
        g->flash_color = color;
    }
}

static void light_show(pb_game *g, unsigned show, double seconds)
{
    g->show = show;
    g->show_timer = seconds;
}

static void pulse(pb_game *g, pb_lamp lamp)
{
    g->lamp_pulse[lamp] = 0.45;
}

unsigned pb_game_ball_save_seconds(const pb_game *g)
{
    static const unsigned seconds[PB_DIFF_COUNT] = {15, 10, 6};
    return seconds[g->config.difficulty < PB_DIFF_COUNT ? g->config.difficulty : 1];
}

static double mission_seconds(const pb_game *g)
{
    static const double seconds[PB_DIFF_COUNT] = {55.0, 45.0, 35.0};
    return seconds[g->config.difficulty < PB_DIFF_COUNT ? g->config.difficulty : 1];
}

double pb_plunger_pull(double seconds)
{
    double p = seconds / 0.9;
    return p < 0.0 ? 0.0 : p > 1.0 ? 1.0 : p;
}

double pb_plunger_speed(double pull)
{
    if (pull < 0.0) pull = 0.0;
    if (pull > 1.0) pull = 1.0;
    return 1250.0 + 700.0 * pull;
}

/* ---- drops and holes --------------------------------------------------- */

static bool ball_near_core(const pb_game *g)
{
    unsigned i;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &g->world.balls[i];
        if (b->active && b->p.x > 190.0 && b->p.x < 292.0 && b->p.y > 450.0 && b->p.y < 580.0) return true;
    }
    return false;
}

static void set_drops(pb_game *g, bool up)
{
    unsigned i;
    for (i = 0; i < 3; ++i) {
        pb_world_set_drop(&g->world, i, up);
        g->drops_down[i] = !up;
    }
}

static void request_drop_reset(pb_game *g, double seconds)
{
    g->drop_reset_timer = seconds;
}

static bool core_open_wanted(const pb_game *g)
{
    const pb_player *p = &g->players[g->current];
    if (g->mode == PB_MODE_MULTIBALL) return g->super_lit;
    if (g->mode == PB_MODE_WIZARD) return g->super_lit;
    return p->lock_lit;
}

static void serve_ball(pb_game *g, bool auto_launch)
{
    int b = pb_world_add_ball(&g->world, g->world.shooter_rest, kilix_v2(0.0, 0.0));
    if (b < 0) return;
    ++g->balls_in_play;
    g->ball_in_shooter = true;
    if (auto_launch) {
        ++g->serve_pending;
        if (g->serve_timer < 0.6) g->serve_timer = 0.6;
    }
}

static void queue_serves(pb_game *g, unsigned count)
{
    /* One ball sits in the lane at a time; the rest wait in the trough. */
    g->auto_launch = true;
    g->serve_pending += count;
    if (g->serve_timer < 0.8) g->serve_timer = 0.8;
}

static bool shooter_occupied(const pb_game *g)
{
    unsigned i;
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        const pb_ball *b = &g->world.balls[i];
        if (b->active && pb_ball_in_shooter_lane(b) && b->p.y > 900.0) return true;
    }
    return false;
}

static void hold_in_scoop(pb_game *g, int ball, double seconds)
{
    pb_ball *b;
    if (ball < 0) {
        ball = pb_world_add_ball(&g->world, g->world.scoop_center, kilix_v2(0.0, 0.0));
        if (ball < 0) return;
        ++g->balls_in_play;
    }
    b = &g->world.balls[ball];
    b->state = PB_BALL_HELD;
    b->p = g->world.scoop_center;
    b->prev = b->p;
    b->v = kilix_v2(0.0, 0.0);
    b->layer = PB_LAYER_FIELD;
    if (g->scoop_ball >= 0 && g->scoop_ball != ball) {
        /* A second ball while one is held: eject the first now. */
        pb_ball *old = &g->world.balls[g->scoop_ball];
        old->state = PB_BALL_FREE;
        old->v = kilix_v2(-60.0, 300.0);
    }
    g->scoop_ball = ball;
    if (seconds > g->scoop_timer) g->scoop_timer = seconds;
}

static void eject_scoop(pb_game *g)
{
    pb_ball *b;
    if (g->scoop_ball < 0) return;
    b = &g->world.balls[g->scoop_ball];
    if (b->active) {
        b->state = PB_BALL_FREE;
        b->p = kilix_v2(g->world.scoop_center.x, g->world.scoop_center.y + 2.0);
        b->v = kilix_v2((double)(int)(rng_next(g) % 21u) - 10.0, 300.0);
        b->still_ticks = 0;
        cue(g, PB_CUE_EJECT, 0.9, b->p.x);
        effect(g, 1.2, 0.0, 0);
    }
    g->scoop_ball = -1;
    g->scoop_timer = 0.0;
}

/* ---- modes -------------------------------------------------------------- */

static void end_mission(pb_game *g, bool success)
{
    pb_player *p = player(g);
    char line[PB_TEXT_MAX];
    if (g->mission < 0) return;
    if (success) {
        uint64_t award = SCORE_MISSION + 250000u * p->missions.completed_count;
        p->missions.done[g->mission] = 1;
        ++p->missions.completed_count;
        ++p->missions_ball;
        ++g->stats.missions_completed;
        add_score(g, award);
        format_score(award, line, sizeof(line));
        message_now(g, PB_MSG_JACKPOT, 2.6, "MISSION COMPLETE", line);
        cue(g, PB_CUE_MISSION_DONE, 1.0, PB_TABLE_CENTER_X);
        light_show(g, 3, 2.0);
        effect(g, 3.0, 0.5, 0xffd34au);
        if (p->missions.completed_count == 3u || p->missions.completed_count == 5u) {
            p->extra_ball_lit = true;
            message(g, PB_MSG_BIG, 2.0, "EXTRA BALL", "IS LIT AT SCOOP");
        }
        if (p->missions.completed_count >= PB_MISSION_COUNT) {
            p->wizard_lit = true;
            message(g, PB_MSG_BIG, 3.0, "CORE OVERLOAD", "SHOOT THE SCOOP");
        }
    } else {
        message_now(g, PB_MSG_PLAIN, 2.0, mission_names[g->mission], "TIME EXPIRED");
        cue(g, PB_CUE_MISSION_FAIL, 0.9, PB_TABLE_CENTER_X);
    }
    g->mission = -1;
    g->mission_timer = 0.0;
    /* Point the selector at the next unfinished mission (a failed one
     * comes round again after the others). */
    {
        unsigned k;
        for (k = 1; k <= PB_MISSION_COUNT; ++k) {
            unsigned m = (p->mission_select + k) % PB_MISSION_COUNT;
            if (!p->missions.done[m]) {
                p->mission_select = m;
                break;
            }
        }
    }
}

static void start_mission(pb_game *g)
{
    pb_player *p = player(g);
    unsigned m = p->mission_select % PB_MISSION_COUNT, k;
    for (k = 0; k < PB_MISSION_COUNT && p->missions.done[m]; ++k) m = (m + 1u) % PB_MISSION_COUNT;
    if (p->missions.done[m]) return;
    g->mission = (int)m;
    g->mission_progress = 0;
    g->mission_goal = mission_goals[m];
    g->mission_timer = mission_seconds(g);
    g->lantern_shot = PB_SHOT_RAMP;
    p->mission_lit = false;
    ++g->stats.missions_started;
    {
        static const char *const hints[PB_MISSION_COUNT] = {
            "BUMPERS AND ORBITS", "SPIN 20 GEARS", "MAKE 3 RAMPS",
            "SHOOT 3 ORBITS", "HIT 6 TARGETS", "SHOOT 2 LANTERNS"
        };
        message_now(g, PB_MSG_MISSION, SCOOP_HOLD_LONG, mission_names[m], hints[m]);
    }
    cue(g, PB_CUE_MISSION_START, 1.0, PB_TABLE_CENTER_X);
    light_show(g, 5, 1.2);
}

static void mission_step(pb_game *g, pb_mission m, unsigned amount)
{
    if (g->mission != (int)m) return;
    add_score(g, (uint64_t)mission_step_score[m] * amount);
    g->mission_progress += amount;
    if (g->mission_progress >= g->mission_goal) end_mission(g, true);
}

static void start_multiball(pb_game *g)
{
    pb_player *p = player(g);
    g->mode = PB_MODE_MULTIBALL;
    g->jackpots_lit = (1u << PB_SHOT_ORBIT_L) | (1u << PB_SHOT_RAMP) | (1u << PB_SHOT_ORBIT_R);
    g->super_lit = false;
    g->jackpot_value = SCORE_JACKPOT + 50000u * p->multiballs_played;
    ++p->multiballs_played;
    p->locks = 0;
    p->lock_lit = false;
    ++g->stats.multiballs;
    message_now(g, PB_MSG_MULTIBALL, 3.0, "FORGE MULTIBALL", "JACKPOTS ARE LIT");
    cue(g, PB_CUE_MULTIBALL, 1.0, PB_TABLE_CENTER_X);
    light_show(g, 2, 3.0);
    effect(g, 4.0, 0.7, 0xff8a2au);
    g->ball_save_timer = MULTIBALL_SAVE;
    request_drop_reset(g, 0.5);
}

static void start_wizard(pb_game *g)
{
    pb_player *p = player(g);
    if (g->mission >= 0) g->mission = -1;
    g->mode = PB_MODE_WIZARD;
    p->wizard_lit = false;
    g->jackpots_lit = (1u << PB_SHOT_ORBIT_L) | (1u << PB_SHOT_RAMP) | (1u << PB_SHOT_SCOOP) |
                      (1u << PB_SHOT_ORBIT_R);
    g->super_lit = false;
    g->wizard_shots = 0;
    ++g->stats.wizards;
    message_now(g, PB_MSG_MULTIBALL, 3.5, "CORE OVERLOAD", "EVERY SHOT IS LIT");
    cue(g, PB_CUE_WIZARD, 1.0, PB_TABLE_CENTER_X);
    light_show(g, 4, 4.0);
    effect(g, 5.0, 0.9, 0xffffffu);
    g->ball_save_timer = MULTIBALL_SAVE + 5.0;
    queue_serves(g, 3);
}

static void end_mode(pb_game *g)
{
    pb_player *p = player(g);
    if (g->mode == PB_MODE_WIZARD) {
        memset(&p->missions.done, 0, sizeof(p->missions.done));
        p->mission_lit = true;
        message_now(g, PB_MSG_BIG, 2.5, "OVERLOAD TOTAL", "MISSIONS RESET");
    } else if (g->mode == PB_MODE_MULTIBALL) {
        message_now(g, PB_MSG_PLAIN, 2.0, "MULTIBALL OVER", "RELOCK THE FORGE");
    }
    g->mode = PB_MODE_NONE;
    g->jackpots_lit = 0;
    g->super_lit = false;
    request_drop_reset(g, 0.5);
}

/* ---- shot handling ------------------------------------------------------ */

static void award_combo(pb_game *g, pb_shot shot)
{
    if (g->combo_timer > 0.0 && shot != g->last_shot) {
        char line[PB_TEXT_MAX];
        ++g->combo_count;
        add_score(g, (uint64_t)SCORE_COMBO * g->combo_count);
        snprintf(line, sizeof(line), "%u WAY COMBO", g->combo_count + 1u);
        message_now(g, PB_MSG_BIG, 1.2, line, shot_names[shot]);
        cue(g, PB_CUE_COMBO, 0.9, PB_TABLE_CENTER_X);
        ++g->stats.combos;
    } else if (g->combo_timer <= 0.0) {
        g->combo_count = 0;
    }
    g->last_shot = shot;
    g->combo_timer = COMBO_WINDOW;
}

static void collect_jackpot(pb_game *g, pb_shot shot)
{
    char line[PB_TEXT_MAX];
    if (g->mode == PB_MODE_MULTIBALL) {
        add_score(g, g->jackpot_value);
        format_score(g->jackpot_value, line, sizeof(line));
        message_now(g, PB_MSG_JACKPOT, 1.8, "JACKPOT", line);
        g->jackpot_value += 50000u;
        ++g->stats.jackpots;
    } else {
        ++g->wizard_shots;
        add_score(g, SCORE_WIZARD_SHOT * g->wizard_shots);
        format_score(SCORE_WIZARD_SHOT * g->wizard_shots, line, sizeof(line));
        message_now(g, PB_MSG_JACKPOT, 1.6, "OVERLOAD SHOT", line);
    }
    g->jackpots_lit &= (uint8_t)~(1u << shot);
    pulse(g, shot_jackpot_lamp[shot]);
    cue(g, PB_CUE_JACKPOT, 1.0, PB_TABLE_CENTER_X);
    light_show(g, 1, 1.4);
    effect(g, 3.5, 0.6, 0xffd34au);
    if (g->jackpots_lit == 0) {
        g->super_lit = true;
        set_drops(g, false);
        message(g, PB_MSG_BIG, 2.0, g->mode == PB_MODE_WIZARD ? "OVERLOAD READY" : "SUPER JACKPOT",
                "SHOOT THE CORE");
    }
}

static void shot_made(pb_game *g, pb_shot shot)
{
    pb_player *p = player(g);
    if (g->jackpots_lit & (1u << shot)) collect_jackpot(g, shot);
    if (shot != PB_SHOT_CORE) award_combo(g, shot);
    if (g->mission == PB_MISSION_LANTERNS && (int)shot == g->lantern_shot) {
        cue(g, PB_CUE_JACKPOT, 0.7, PB_TABLE_CENTER_X);
        mission_step(g, PB_MISSION_LANTERNS, 1);
        g->lantern_shot = (int)((unsigned)(g->lantern_shot + 2) % PB_SHOT_COUNT);
        if (g->lantern_shot == PB_SHOT_CORE) g->lantern_shot = PB_SHOT_SCOOP;
    }
    pulse(g, shot_lamp[shot]);
    (void)p;
}

static void inlane_double(pb_game *g, pb_shot shot, uint64_t *points)
{
    if ((shot == PB_SHOT_ORBIT_R && g->inlane_timer[0] > 0.0) ||
        (shot == PB_SHOT_RAMP && g->inlane_timer[1] > 0.0)) {
        *points *= 2u;
        message(g, PB_MSG_PLAIN, 0.9, "DOUBLE VALUE", shot_names[shot]);
    }
}

static void on_ramp(pb_game *g)
{
    pb_player *p = player(g);
    uint64_t points = SCORE_RAMP;
    ++p->ramps;
    ++p->ramps_toward_xb;
    ++g->stats.ramps;
    inlane_double(g, PB_SHOT_RAMP, &points);
    add_score(g, points);
    cue(g, PB_CUE_RAMP, 1.0, 120.0);
    mission_step(g, PB_MISSION_RAMPS, 1);
    if (p->ramps_toward_xb >= 15u && p->extra_balls_earned < 2u && !p->extra_ball_lit) {
        p->ramps_toward_xb = 0;
        p->extra_ball_lit = true;
        message(g, PB_MSG_BIG, 2.0, "EXTRA BALL", "IS LIT AT SCOOP");
    }
    shot_made(g, PB_SHOT_RAMP);
}

static void on_orbit(pb_game *g, pb_shot shot)
{
    pb_player *p = player(g);
    uint64_t points = SCORE_ORBIT;
    ++p->orbits;
    ++g->stats.orbits;
    inlane_double(g, shot, &points);
    add_score(g, points);
    cue(g, PB_CUE_ORBIT, 0.9, shot == PB_SHOT_ORBIT_L ? 30.0 : 450.0);
    mission_step(g, PB_MISSION_ORBITS, 1);
    mission_step(g, PB_MISSION_BOILER, 2);   /* orbits stoke the boiler */
    shot_made(g, shot);
}

static void spot_kilix(pb_game *g);
static void check_kilix(pb_game *g);

static void on_scoop(pb_game *g, int ball)
{
    pb_player *p = player(g);
    double hold = SCOOP_HOLD;
    add_score(g, SCORE_SCOOP);
    cue(g, PB_CUE_SCOOP, 1.0, g->world.scoop_center.x);
    ++g->stats.scoops;
    shot_made(g, PB_SHOT_SCOOP);
    if (!g->tilted) {
        if (p->wizard_lit && g->mode == PB_MODE_NONE) {
            start_wizard(g);
            hold = SCOOP_HOLD_LONG + 0.8;
        } else if (p->extra_ball_lit) {
            p->extra_ball_lit = false;
            ++p->extra_balls;
            ++p->extra_balls_earned;
            ++g->stats.extra_balls;
            add_score(g, SCORE_EXTRA_BALL);
            message_now(g, PB_MSG_JACKPOT, 2.4, "EXTRA BALL", "SHOOT AGAIN");
            cue(g, PB_CUE_EXTRA_BALL, 1.0, PB_TABLE_CENTER_X);
            light_show(g, 3, 2.0);
            hold = SCOOP_HOLD_LONG;
        } else if (p->mission_lit && g->mission < 0 && g->mode != PB_MODE_WIZARD) {
            start_mission(g);
            hold = SCOOP_HOLD_LONG;
        } else if (g->mission < 0 && !p->mission_lit) {
            /* An unlit scoop spots a K-I-L-I-X letter toward the next mission. */
            spot_kilix(g);
            check_kilix(g);
            if (!p->mission_lit) message(g, PB_MSG_PLAIN, 1.2, "FORGE SCOOP", "LETTER SPOTTED");
        }
    }
    hold_in_scoop(g, ball, hold);
}

static void on_core(pb_game *g, int ball)
{
    pb_player *p = player(g);
    char line[PB_TEXT_MAX];
    pb_world_remove_ball(&g->world, (unsigned)ball);
    --g->balls_in_play;
    add_score(g, SCORE_CORE);
    cue(g, PB_CUE_SCOOP, 1.0, PB_TABLE_CENTER_X);
    shot_made(g, PB_SHOT_CORE);
    if (g->tilted) {
        hold_in_scoop(g, -1, SCOOP_HOLD);
        return;
    }
    if (g->mode != PB_MODE_NONE && g->super_lit) {
        uint64_t award = g->mode == PB_MODE_WIZARD ? SCORE_OVERLOAD : SCORE_SUPER + g->jackpot_value;
        add_score(g, award);
        format_score(award, line, sizeof(line));
        message_now(g, PB_MSG_JACKPOT, 2.8, g->mode == PB_MODE_WIZARD ? "OVERLOAD" : "SUPER JACKPOT", line);
        cue(g, PB_CUE_SUPER_JACKPOT, 1.0, PB_TABLE_CENTER_X);
        light_show(g, 4, 2.5);
        effect(g, 6.0, 1.0, 0xffffffu);
        ++g->stats.super_jackpots;
        g->super_lit = false;
        g->jackpots_lit = g->mode == PB_MODE_WIZARD
            ? (uint8_t)((1u << PB_SHOT_ORBIT_L) | (1u << PB_SHOT_RAMP) | (1u << PB_SHOT_SCOOP) | (1u << PB_SHOT_ORBIT_R))
            : (uint8_t)((1u << PB_SHOT_ORBIT_L) | (1u << PB_SHOT_RAMP) | (1u << PB_SHOT_ORBIT_R));
        request_drop_reset(g, 0.8);
        hold_in_scoop(g, -1, SCOOP_HOLD_LONG);
        return;
    }
    if (g->mode == PB_MODE_NONE && p->lock_lit) {
        ++p->locks;
        ++g->stats.locks;
        add_score(g, SCORE_LOCK);
        p->lock_lit = false;
        request_drop_reset(g, 0.8);
        if (p->locks >= 3u) {
            start_multiball(g);
            hold_in_scoop(g, -1, SCOOP_HOLD_LONG);
            queue_serves(g, 2);
        } else {
            snprintf(line, sizeof(line), "BALL %u LOCKED", p->locks);
            message_now(g, PB_MSG_BIG, 2.0, line, p->locks == 2u ? "ONE MORE FOR MULTIBALL" : "FORGE IS HEATING");
            cue(g, PB_CUE_LOCK, 1.0, PB_TABLE_CENTER_X);
            effect(g, 2.0, 0.3, 0xc58bffu);
            /* Virtual lock: the locked ball stays in the forge, a new one is served. */
            serve_ball(g, false);
        }
        return;
    }
    hold_in_scoop(g, -1, SCOOP_HOLD);
}

static void spot_kilix(pb_game *g)
{
    pb_player *p = player(g);
    unsigned i;
    for (i = 0; i < 5; ++i) {
        if (!(p->kilix & (1u << i))) {
            p->kilix |= (uint8_t)(1u << i);
            pulse(g, (pb_lamp)(PB_LAMP_KILIX_0 + i));
            break;
        }
    }
}

static void check_kilix(pb_game *g)
{
    pb_player *p = player(g);
    if (p->kilix != 0x1fu) return;
    p->kilix = 0;
    ++p->kilix_sets;
    add_score(g, SCORE_KILIX_SET * p->kilix_sets);
    if (!p->mission_lit && g->mission < 0) {
        p->mission_lit = true;
        message_now(g, PB_MSG_BIG, 2.0, "K I L I X", "MISSION IS LIT");
    } else {
        message_now(g, PB_MSG_BIG, 1.6, "K I L I X", "BIG POINTS");
    }
    cue(g, PB_CUE_LANE_COMPLETE, 1.0, PB_TABLE_CENTER_X);
    light_show(g, 6, 1.0);
}

static void on_top_lane(pb_game *g, unsigned lane, double x)
{
    pb_player *p = player(g);
    add_score(g, SCORE_LANE);
    cue(g, PB_CUE_ROLLOVER, 0.8, x);
    mission_step(g, PB_MISSION_BOILER, 1);
    if (g->skill_timer > 0.0 && (int)lane == g->skill_lane) {
        uint64_t award = SCORE_SKILL + 50000u * g->stats.skill_shots;
        char line[PB_TEXT_MAX];
        add_score(g, award);
        format_score(award, line, sizeof(line));
        message_now(g, PB_MSG_JACKPOT, 1.8, "SKILL SHOT", line);
        cue(g, PB_CUE_SKILL_SHOT, 1.0, x);
        effect(g, 2.0, 0.4, 0xffb347u);
        ++g->stats.skill_shots;
    }
    g->skill_timer = 0.0;
    g->skill_lane = -1;
    p->lanes |= (uint8_t)(1u << lane);
    pulse(g, (pb_lamp)(PB_LAMP_LANE_0 + lane));
    if (p->lanes == 0x7u) {
        char line[PB_TEXT_MAX];
        p->lanes = 0;
        if (p->bonus_mult < 10u) ++p->bonus_mult;
        add_score(g, SCORE_LANE_SET);
        spot_kilix(g);
        check_kilix(g);
        snprintf(line, sizeof(line), "BONUS %uX", p->bonus_mult);
        message(g, PB_MSG_BIG, 1.4, line, "PAW LANES COMPLETE");
        cue(g, PB_CUE_LANE_COMPLETE, 0.9, x);
        light_show(g, 6, 0.8);
    }
}

static void on_drop(pb_game *g, unsigned id, double x)
{
    pb_player *p = player(g);
    if (id >= 3 || g->drops_down[id]) return;
    pb_world_set_drop(&g->world, id, false);
    g->drops_down[id] = true;
    add_score(g, SCORE_DROP);
    ++p->targets;
    cue(g, PB_CUE_DROP, 1.0, x);
    mission_step(g, PB_MISSION_TARGETS, 1);
    if (g->drops_down[0] && g->drops_down[1] && g->drops_down[2]) {
        add_score(g, SCORE_DROP_SET);
        if (g->mode == PB_MODE_NONE) {
            if (!p->lock_lit) {
                p->lock_lit = true;
                message_now(g, PB_MSG_BIG, 1.8, "LOCK IS LIT", "SHOOT THE FORGE CORE");
                cue(g, PB_CUE_LANE_COMPLETE, 1.0, x);
            }
        } else if (!g->super_lit) {
            request_drop_reset(g, 1.5);
        }
    }
}

static void on_drain(pb_game *g, unsigned ball)
{
    pb_player *p = player(g);
    (void)ball;
    if (g->balls_in_play) --g->balls_in_play;
    if (g->tilted) {
        if (g->balls_in_play == 0 && g->serve_pending == 0) g->ball_end_event = true;
        return;
    }
    if (g->ball_save_timer > 0.0 || g->ball_save_grace > 0.0) {
        ++g->stats.saves;
        message_now(g, PB_MSG_BIG, 1.6, "BALL SAVED", "");
        cue(g, PB_CUE_BALL_SAVE, 1.0, PB_TABLE_CENTER_X);
        queue_serves(g, 1);
        return;
    }
    cue(g, PB_CUE_DRAIN, 0.8, PB_TABLE_CENTER_X);
    if (g->mode != PB_MODE_NONE && g->balls_in_play + g->serve_pending <= 1u) end_mode(g);
    if (g->balls_in_play == 0 && g->serve_pending == 0) g->ball_end_event = true;
    (void)p;
}

/* ---- ball lifecycle ----------------------------------------------------- */

static void begin_ball(pb_game *g)
{
    pb_player *p = player(g);
    g->tilted = false;
    g->tilt_warnings = 0;
    g->tilt_meter = 0.0;
    g->ball_launched = false;
    g->ball_save_timer = 0.0;
    g->ball_save_grace = 0.0;
    g->combo_timer = 0.0;
    g->combo_count = 0;
    g->inlane_timer[0] = g->inlane_timer[1] = 0.0;
    g->mission = -1;
    g->mode = PB_MODE_NONE;
    g->jackpots_lit = 0;
    g->super_lit = false;
    g->idle_timer = 0.0;
    g->serve_pending = 0;
    g->auto_launch = false;
    g->skill_lane = (int)(rng_next(g) % 3u);
    g->skill_timer = 0.0;
    g->skill_rotate = 0.0;
    g->plunger_hold = 0.0;
    p->bonus_mult = 1;
    p->ramps = p->orbits = p->targets = p->spins = p->bumpers = p->missions_ball = 0;
    g->world.bumpers_live = true;
    g->world.flippers[0].enabled = g->world.flippers[1].enabled = true;
    set_drops(g, !p->lock_lit);
    g->drop_reset_timer = 0.0;
    serve_ball(g, false);
    {
        char line[PB_TEXT_MAX], score[PB_TEXT_MAX];
        format_score(p->score, score, sizeof(score));
        if (g->player_count > 1) snprintf(line, sizeof(line), "PLAYER %u  BALL %u", g->current + 1u, p->ball);
        else snprintf(line, sizeof(line), "BALL %u", p->ball);
        message_now(g, PB_MSG_BIG, 2.0, line, p->ball == 1 && p->score == 0 ? "HOLD PLUNGER TO AIM" : score);
    }
}

static uint64_t bonus_item(const pb_player *p, unsigned step, char *label, size_t size)
{
    switch (step) {
    case 0: snprintf(label, size, "MISSIONS %u", p->missions_ball); return 50000ull * p->missions_ball;
    case 1: snprintf(label, size, "RAMPS %u", p->ramps); return 10000ull * p->ramps;
    case 2: snprintf(label, size, "ORBITS %u", p->orbits); return 8000ull * p->orbits;
    case 3: snprintf(label, size, "TARGETS %u", p->targets); return 3000ull * p->targets;
    case 4: snprintf(label, size, "BUMPERS %u", p->bumpers); return 1000ull * p->bumpers;
    case 5: snprintf(label, size, "GEAR SPINS %u", p->spins); return 500ull * p->spins;
    default: return 0;
    }
}

static void end_ball(pb_game *g)
{
    double length = g->time - g->ball_start_time;
    ++g->stats.balls_played;
    if (g->ball_launched) {
        g->stats.ball_time_total += length;
        if (g->stats.ball_time_min == 0.0 || length < g->stats.ball_time_min) g->stats.ball_time_min = length;
        if (length > g->stats.ball_time_max) g->stats.ball_time_max = length;
    }
    if (g->mission >= 0) {
        g->mission = -1;
    }
    g->mode = PB_MODE_NONE;
    g->phase = PB_PHASE_BONUS;
    g->bonus_step = 0;
    g->bonus_timer = 1.2;
    g->bonus_total = 0;
    g->bonus_shown = 0;
    if (g->tilted) {
        g->bonus_step = 99;
        g->bonus_timer = 1.5;
        message_now(g, PB_MSG_BIG, 1.5, "TILT", "NO BONUS");
    } else {
        message_now(g, PB_MSG_BIG, 1.2, "END OF BALL", "BONUS");
    }
    light_show(g, 0, 0.0);
}

static void next_ball(pb_game *g)
{
    pb_player *p = player(g);
    g->world.flippers[0].energized = g->world.flippers[1].energized = false;
    if (p->extra_balls > 0) {
        --p->extra_balls;
        message_now(g, PB_MSG_BIG, 1.6, "SHOOT AGAIN", "SAME PLAYER");
        begin_ball(g);
        return;
    }
    if (g->current + 1u < g->player_count) {
        ++g->current;
    } else {
        g->current = 0;
        if (g->players[0].ball >= g->config.balls_per_game) {
            g->phase = PB_PHASE_OVER;
            g->game_over_event = true;
            message_now(g, PB_MSG_BIG, 3.0, "GAME OVER", "");
            cue(g, PB_CUE_GAME_OVER, 1.0, PB_TABLE_CENTER_X);
            return;
        }
    }
    ++player(g)->ball;
    begin_ball(g);
}

static void tick_bonus(pb_game *g)
{
    pb_player *p = player(g);
    char label[PB_TEXT_MAX], value[PB_TEXT_MAX];
    g->bonus_timer -= PB_TICK_DT;
    if (g->bonus_timer > 0.0) return;
    if (g->bonus_step < 6) {
        uint64_t v = bonus_item(p, g->bonus_step, label, sizeof(label));
        ++g->bonus_step;
        if (v == 0) {
            g->bonus_timer = 0.0;
            return;
        }
        g->bonus_total += v;
        format_score(v, value, sizeof(value));
        message_now(g, PB_MSG_PLAIN, 0.7, label, value);
        cue(g, PB_CUE_BONUS_TICK, 0.8, PB_TABLE_CENTER_X);
        g->bonus_timer = 0.7;
    } else if (g->bonus_step == 6) {
        uint64_t total = g->bonus_total * p->bonus_mult;
        snprintf(label, sizeof(label), "BONUS X%u", p->bonus_mult);
        format_score(total, value, sizeof(value));
        message_now(g, PB_MSG_BIG, 1.4, label, value);
        cue(g, PB_CUE_BONUS_TICK, 1.0, PB_TABLE_CENTER_X);
        p->score += total;
        g->bonus_shown = total;
        g->bonus_step = 7;
        g->bonus_timer = 1.4;
    } else {
        g->phase = PB_PHASE_PLAY;
        next_ball(g);
    }
}

/* ---- public ------------------------------------------------------------- */

void pb_game_init(pb_game *g, const pb_game_config *config, uint32_t seed)
{
    memset(g, 0, sizeof(*g));
    if (config) g->config = *config;
    else pb_game_config_default(&g->config);
    if (g->config.balls_per_game != 5u) g->config.balls_per_game = 3u;
    if (g->config.difficulty >= PB_DIFF_COUNT) g->config.difficulty = PB_DIFF_NORMAL;
    if (g->config.tilt_sensitivity > 2u) g->config.tilt_sensitivity = 1u;
    g->rng = seed ? seed : 0x5eed1234u;
    pb_world_init(&g->world, NULL);
    g->phase = PB_PHASE_IDLE;
    g->scoop_ball = -1;
    g->mission = -1;
    g->skill_lane = -1;
    g->world.bumpers_live = true;
}

void pb_game_start(pb_game *g)
{
    unsigned i;
    pb_game_config config = g->config;
    uint32_t seed = g->rng;
    pb_game_init(g, &config, seed);
    g->phase = PB_PHASE_PLAY;
    g->player_count = 1;
    g->current = 0;
    for (i = 0; i < PB_MAX_PLAYERS; ++i) {
        pb_player *p = &g->players[i];
        memset(p, 0, sizeof(*p));
        p->ball = 1;
        p->bonus_mult = 1;
        p->mission_lit = true;
        p->kickback_lit = true;
        p->mission_select = 0;
    }
    cue(g, PB_CUE_START, 1.0, PB_TABLE_CENTER_X);
    begin_ball(g);
}

bool pb_game_add_player(pb_game *g)
{
    if (g->phase != PB_PHASE_PLAY || g->player_count >= PB_MAX_PLAYERS) return false;
    if (g->players[0].ball != 1u || g->current != 0u) return false;
    ++g->player_count;
    {
        char line[PB_TEXT_MAX];
        snprintf(line, sizeof(line), "PLAYER %u ADDED", g->player_count);
        message(g, PB_MSG_BIG, 1.2, line, "");
    }
    cue(g, PB_CUE_START, 0.8, PB_TABLE_CENTER_X);
    return true;
}

static void handle_input(pb_game *g, const pb_input *in)
{
    pb_player *p = player(g);
    bool shooter = shooter_occupied(g);
    unsigned side;
    bool flips[2];
    flips[0] = in->flip_left;
    flips[1] = in->flip_right;
    for (side = 0; side < 2; ++side) {
        bool on = flips[side] && !g->tilted;
        if (on && !g->prev_flip[side]) {
            cue(g, PB_CUE_FLIPPER, 0.9, side ? 330.0 : 150.0);
            /* Lane change while the ball is in play. */
            if (!shooter || g->ball_launched) {
                uint8_t l = p->lanes;
                p->lanes = side ? (uint8_t)(((l << 1) | (l >> 2)) & 7u) : (uint8_t)(((l >> 1) | (l << 2)) & 7u);
            }
            /* In the shooter lane before launch: right flipper picks the mission. */
            if (shooter && !g->ball_launched && side == 1 && p->mission_lit && g->mission < 0) {
                unsigned k;
                for (k = 1; k <= PB_MISSION_COUNT; ++k) {
                    unsigned m = (p->mission_select + k) % PB_MISSION_COUNT;
                    if (!p->missions.done[m]) {
                        p->mission_select = m;
                        break;
                    }
                }
                message_now(g, PB_MSG_PLAIN, 1.5, "SELECT MISSION", mission_names[p->mission_select]);
            }
            if (shooter && !g->ball_launched && side == 0 && g->skill_lane >= 0)
                g->skill_lane = (g->skill_lane + 1) % 3;
        } else if (!on && g->prev_flip[side]) {
            cue(g, PB_CUE_FLIPPER_RELEASE, 0.5, side ? 330.0 : 150.0);
        }
        g->prev_flip[side] = on;
        pb_flipper_set(&g->world, side, on);
    }

    /* Plunger. */
    if (in->plunger && shooter && g->serve_pending == 0) {
        g->plunger_hold += PB_TICK_DT;
        g->world.plunger_pull = pb_plunger_pull(g->plunger_hold);
    } else if (g->plunger_hold > 0.0) {
        if (shooter && g->plunger_hold >= 0.06) {
            g->world.plunger_release = pb_plunger_speed(g->world.plunger_pull);
            cue(g, PB_CUE_PLUNGE, 0.5 + 0.5 * g->world.plunger_pull, 490.0);
        }
        g->plunger_hold = 0.0;
        g->world.plunger_pull = 0.0;
    }
    if (in->launch && shooter && g->plunger_hold == 0.0) {
        g->world.plunger_release = pb_plunger_speed(0.67);
        cue(g, PB_CUE_PLUNGE, 0.8, 490.0);
    }

    /* Nudge and tilt. */
    if (in->nudge && !g->tilted) {
        static const double sensitivity[3] = {0.7, 1.0, 1.45};
        double dx = in->nudge == 1 ? -120.0 : in->nudge == 2 ? 120.0 : 0.0;
        double dy = in->nudge == 3 ? -170.0 : -40.0;
        pb_world_nudge(&g->world, dx, dy);
        cue(g, PB_CUE_NUDGE, 0.7, PB_TABLE_CENTER_X + dx);
        effect(g, 2.0, 0.0, 0);
        g->tilt_meter += sensitivity[g->config.tilt_sensitivity] * (g->nudge_cooldown > 0.0 ? 1.6 : 1.0);
        g->nudge_cooldown = 0.5;
        if (g->tilt_meter >= 3.0) {
            ++g->tilt_warnings;
            g->tilt_meter = 1.4;
            if (g->tilt_warnings >= 3u) {
                g->tilted = true;
                ++g->stats.tilts;
                g->world.bumpers_live = false;
                g->world.flippers[0].enabled = g->world.flippers[1].enabled = false;
                g->world.kickback_fire = false;
                if (g->mission >= 0) g->mission = -1;
                message_now(g, PB_MSG_BIG, 4.0, "TILT", "");
                cue(g, PB_CUE_TILT, 1.0, PB_TABLE_CENTER_X);
                effect(g, 4.0, 0.6, 0xff2a2au);
            } else {
                message_now(g, PB_MSG_BIG, 1.4, "DANGER", g->tilt_warnings == 1 ? "WARNING 1" : "LAST WARNING");
                cue(g, PB_CUE_TILT_WARN, 1.0, PB_TABLE_CENTER_X);
            }
        }
    }
}

static void handle_events(pb_game *g)
{
    pb_world *w = &g->world;
    pb_player *p = player(g);
    uint32_t e;
    for (e = 0; e < w->event_count; ++e) {
        const pb_event *ev = &w->events[e];
        if (ev->kind == PB_EV_HIT) {
            const pb_collider *c = &w->colliders[ev->id];
            double gain = ev->strength / 1500.0;
            g->idle_timer = 0.0;
            switch (c->kind) {
            case PB_COL_SLING:
                add_score(g, SCORE_SLING);
                cue(g, PB_CUE_SLING, 0.7 + gain * 0.3, ev->where.x);
                effect(g, 0.8, 0.0, 0);
                break;
            case PB_COL_BUMPER:
                ++p->bumpers;
                add_score(g, g->mission == PB_MISSION_BOILER ? SCORE_BUMPER * 3u : SCORE_BUMPER);
                cue(g, PB_CUE_BUMPER, 0.7 + gain * 0.3, ev->where.x);
                effect(g, 1.0, 0.0, 0);
                mission_step(g, PB_MISSION_BOILER, 1);
                break;
            case PB_COL_RUBBER:
                add_score(g, SCORE_RUBBER);
                if (ev->strength > 250.0) cue(g, PB_CUE_RUBBER, gain, ev->where.x);
                break;
            case PB_COL_DROP:
                on_drop(g, c->id, ev->where.x);
                break;
            case PB_COL_STANDUP:
                add_score(g, SCORE_STANDUP);
                ++p->targets;
                cue(g, PB_CUE_STANDUP, 0.6 + gain * 0.4, ev->where.x);
                if (c->id < 5u && !(p->kilix & (1u << c->id))) {
                    p->kilix |= (uint8_t)(1u << c->id);
                    pulse(g, (pb_lamp)(PB_LAMP_KILIX_0 + c->id));
                }
                mission_step(g, PB_MISSION_TARGETS, 1);
                check_kilix(g);
                break;
            case PB_COL_WALL:
            case PB_COL_RAMP_RAIL:
            case PB_COL_GATE:
                if (ev->strength > 450.0) cue(g, PB_CUE_WALL, gain * 0.6, ev->where.x);
                break;
            default: break;
            }
        } else if (ev->kind == PB_EV_SWITCH) {
            const pb_trigger *t = &w->triggers[ev->id];
            g->idle_timer = 0.0;
            switch (t->sw) {
            case PB_SW_TOP_LANE: on_top_lane(g, t->id, ev->where.x); break;
            case PB_SW_INLANE:
                add_score(g, SCORE_INLANE);
                cue(g, PB_CUE_ROLLOVER, 0.6, ev->where.x);
                g->inlane_timer[t->id & 1u] = INLANE_WINDOW;
                break;
            case PB_SW_OUTLANE:
                add_score(g, SCORE_OUTLANE);
                cue(g, PB_CUE_ROLLOVER, 0.6, ev->where.x);
                if (t->id == 0 && !(p->kickback_lit && !g->tilted)) ++g->stats.drains_left_outlane;
                if (t->id == 1) ++g->stats.drains_right_outlane;
                break;
            case PB_SW_KICKBACK:
                if (p->kickback_lit && !g->tilted) {
                    p->kickback_lit = false;
                    ++g->stats.kickbacks;
                    cue(g, PB_CUE_KICKBACK, 1.0, 20.0);
                    effect(g, 2.0, 0.2, 0x7dffb0u);
                    message_now(g, PB_MSG_PLAIN, 1.2, "KICKBACK", "SPINNER RELIGHTS");
                }
                break;
            case PB_SW_RAMP_MADE: on_ramp(g); break;
            case PB_SW_ORBIT_LEFT: on_orbit(g, PB_SHOT_ORBIT_L); break;
            case PB_SW_ORBIT_RIGHT: on_orbit(g, PB_SHOT_ORBIT_R); break;
            case PB_SW_SCOOP:
                if (w->balls[ev->ball].state == PB_BALL_FREE && (int)ev->ball != g->scoop_ball)
                    on_scoop(g, ev->ball);
                break;
            case PB_SW_CORE:
                if (w->balls[ev->ball].active) on_core(g, ev->ball);
                break;
            case PB_SW_SHOOTER_EXIT:
                if (!g->ball_launched) {
                    g->ball_launched = true;
                    g->ball_start_time = g->time;
                    g->ball_save_timer = g->tilted ? 0.0 : (double)pb_game_ball_save_seconds(g);
                    g->skill_timer = SKILL_WINDOW;
                } else if (g->ball_save_timer > 0.0 && g->ball_save_timer < 4.0 && g->mode == PB_MODE_NONE) {
                    /* Served replacement balls get a short save of their own. */
                    g->ball_save_timer = 4.0;
                }
                break;
            default: break;
            }
        } else if (ev->kind == PB_EV_SPIN) {
            ++p->spins;
            add_score(g, g->mission == PB_MISSION_GEARS ? SCORE_SPIN * 4u : SCORE_SPIN);
            cue(g, PB_CUE_SPINNER, 0.7, 30.0);
            mission_step(g, PB_MISSION_GEARS, 1);
            if (!p->kickback_lit && ++p->spinner_toward_kickback >= 25u) {
                p->spinner_toward_kickback = 0;
                p->kickback_lit = true;
                message(g, PB_MSG_PLAIN, 1.2, "KICKBACK", "IS LIT");
            }
        } else if (ev->kind == PB_EV_DRAIN) {
            double x = ev->where.x;
            if (x > 60.0 && x < 420.0) ++g->stats.drains_center;
            if ((int)ev->ball == g->scoop_ball) g->scoop_ball = -1;
            on_drain(g, ev->ball);
        } else if (ev->kind == PB_EV_BALL_BALL) {
            if (ev->strength > 200.0) cue(g, PB_CUE_BALL_CLICK, ev->strength / 1200.0, ev->where.x);
        }
    }
}

static void tick_timers(pb_game *g)
{
    pb_player *p = player(g);
    bool paused = g->scoop_ball >= 0 || (shooter_occupied(g) && g->balls_in_play <= 1u);
    unsigned i;
    double dt = PB_TICK_DT;

    if (g->ball_save_timer > 0.0 && !paused) {
        g->ball_save_timer -= dt;
        if (g->ball_save_timer <= 0.0) g->ball_save_grace = 1.0;
    } else if (g->ball_save_grace > 0.0) {
        g->ball_save_grace -= dt;
    }
    if (g->combo_timer > 0.0) g->combo_timer -= dt;
    for (i = 0; i < 2; ++i)
        if (g->inlane_timer[i] > 0.0) g->inlane_timer[i] -= dt;
    if (g->skill_timer > 0.0) {
        g->skill_timer -= dt;
        if (g->skill_timer <= 0.0) g->skill_lane = -1;
    }
    if (g->nudge_cooldown > 0.0) g->nudge_cooldown -= dt;
    g->tilt_meter -= dt * 0.55;
    if (g->tilt_meter < 0.0) g->tilt_meter = 0.0;

    if (g->mission >= 0 && !paused && g->mode != PB_MODE_WIZARD) {
        g->mission_timer -= dt;
        if (g->mission == PB_MISSION_LANTERNS) {
            double before = g->mission_timer + dt;
            if (floor(before / LANTERN_PERIOD) != floor(g->mission_timer / LANTERN_PERIOD)) {
                static const int order[4] = {PB_SHOT_ORBIT_L, PB_SHOT_RAMP, PB_SHOT_SCOOP, PB_SHOT_ORBIT_R};
                g->lantern_shot = order[rng_next(g) % 4u];
            }
        }
        if (g->mission_timer <= 0.0) end_mission(g, false);
    }

    /* Scoop. */
    if (g->scoop_ball >= 0) {
        g->scoop_timer -= dt;
        if (g->scoop_timer <= 0.0) eject_scoop(g);
    }

    /* Drop bank. */
    if (g->drop_reset_timer > 0.0) {
        g->drop_reset_timer -= dt;
        if (g->drop_reset_timer <= 0.0) {
            if (ball_near_core(g)) {
                g->drop_reset_timer = 0.3;
            } else {
                bool open = core_open_wanted(g);
                set_drops(g, !open);
                if (!open) cue(g, PB_CUE_DROP, 0.5, PB_TABLE_CENTER_X);
            }
        }
    }

    /* Serve queued balls one at a time. */
    if (g->serve_pending > 0) {
        if (g->serve_timer > 0.0) g->serve_timer -= dt;
        if (g->serve_timer <= 0.0) {
            if (!shooter_occupied(g)) {
                int b = pb_world_add_ball(&g->world, g->world.shooter_rest, kilix_v2(0.0, 0.0));
                if (b >= 0) ++g->balls_in_play;
                g->serve_timer = 0.5;
            } else {
                g->world.plunger_release = pb_plunger_speed(0.95);
                cue(g, PB_CUE_PLUNGE, 0.8, 490.0);
                --g->serve_pending;
                g->serve_timer = 1.0;
            }
        }
    }

    /* Skill lane rotates while waiting in the shooter lane. */
    if (shooter_occupied(g) && !g->ball_launched) {
        g->skill_rotate += dt;
        if (g->skill_rotate >= 1.0) {
            g->skill_rotate = 0.0;
            if (g->skill_lane >= 0) g->skill_lane = (g->skill_lane + 1) % 3;
        }
    }

    /* Ball search: a free ball stuck somewhere gets a shake. */
    for (i = 0; i < PB_MAX_BALLS; ++i) {
        pb_ball *b = &g->world.balls[i];
        if (!b->active || b->state != PB_BALL_FREE || pb_ball_in_shooter_lane(b)) continue;
        if (b->still_ticks > (uint32_t)(BALL_SEARCH_SECONDS * PB_TICK_HZ) && !(g->world.flippers[0].energized || g->world.flippers[1].energized)) {
            b->v = kilix_v2((double)(int)(rng_next(g) % 401u) - 200.0, -350.0);
            b->still_ticks = 0;
            cue(g, PB_CUE_EJECT, 0.5, b->p.x);
        }
    }

    g->world.kickback_fire = p->kickback_lit && !g->tilted;

    /* Boiler diverter rises only while BOILER BLAST runs and the pin is clear. */
    if (g->world.diverter > 0) {
        pb_collider *pin = &g->world.colliders[g->world.diverter];
        bool want = g->mission == PB_MISSION_BOILER && !g->tilted;
        if (pin->enabled != want) {
            bool clear = true;
            for (i = 0; i < PB_MAX_BALLS; ++i) {
                const pb_ball *b = &g->world.balls[i];
                kilix_vec2 q;
                if (!b->active) continue;
                q = kilix_closest_on_segment(b->p, pin->capsule.a, pin->capsule.b);
                if (kilix_v2_length(kilix_v2_sub(b->p, q)) < PB_BALL_R + pin->capsule.radius + 6.0) clear = false;
            }
            if (clear) pin->enabled = want;
        }
    }

    /* Presentation decay. */
    g->shake *= 0.88;
    if (g->shake < 0.05) g->shake = 0.0;
    g->flash -= dt * 2.5;
    if (g->flash < 0.0) g->flash = 0.0;
    if (g->show_timer > 0.0) {
        g->show_timer -= dt;
        if (g->show_timer <= 0.0) g->show = 0;
    }
    for (i = 0; i < PB_LAMP_COUNT; ++i)
        if (g->lamp_pulse[i] > 0.0) g->lamp_pulse[i] -= dt;
    if (g->message_count) {
        pb_message *m = &g->messages[0];
        m->time += (float)dt;
        if (m->time >= m->duration) {
            memmove(g->messages, g->messages + 1, (g->message_count - 1u) * sizeof(g->messages[0]));
            --g->message_count;
        }
    }
}

void pb_game_tick(pb_game *g, const pb_input *input)
{
    static const pb_input none;
    if (!input) input = &none;
    g->game_over_event = false;
    g->ball_end_event = false;

    if (input->start) {
        if (g->phase == PB_PHASE_IDLE || g->phase == PB_PHASE_OVER) pb_game_start(g);
        else (void)pb_game_add_player(g);
    }

    if (g->phase == PB_PHASE_PLAY) handle_input(g, input);
    else {
        pb_flipper_set(&g->world, 0, false);
        pb_flipper_set(&g->world, 1, false);
    }

    pb_world_step(&g->world);
    if (g->phase == PB_PHASE_PLAY) {
        handle_events(g);
        if (g->ball_end_event) end_ball(g);
    }
    if (g->phase == PB_PHASE_BONUS) tick_bonus(g);
    tick_timers(g);
    g->time += PB_TICK_DT;
    ++g->tick;
}

/* ---- lamps -------------------------------------------------------------- */

static void attract_lamps(const pb_game *g, pb_lamp_view *v)
{
    unsigned i;
    double t = g->time;
    for (i = 0; i < PB_LAMP_COUNT; ++i) {
        const pb_lamp_def *d = &pb_lamp_defs[i];
        double wave = sin(d->y * 0.02 - t * 4.0) + 0.6 * sin(d->x * 0.03 + t * 2.3);
        v->state[i] = wave > 0.4 ? PB_LAMP_ON : PB_LAMP_OFF;
        v->boost[i] = wave > 1.0 ? 0.6f : 0.0f;
    }
}

void pb_game_lamps(const pb_game *g, pb_lamp_view *v)
{
    const pb_player *p = &g->players[g->current];
    unsigned i;
    memset(v, 0, sizeof(*v));
    if (g->phase == PB_PHASE_IDLE || g->phase == PB_PHASE_OVER) {
        attract_lamps(g, v);
        return;
    }
    if (g->tilted) return;
    for (i = 0; i < 3; ++i) {
        v->state[PB_LAMP_LANE_0 + i] = (p->lanes & (1u << i)) ? PB_LAMP_ON : PB_LAMP_OFF;
        if ((int)i == g->skill_lane && (!g->ball_launched || g->skill_timer > 0.0))
            v->state[PB_LAMP_LANE_0 + i] = PB_LAMP_FAST;
    }
    for (i = 0; i < 5; ++i)
        v->state[PB_LAMP_KILIX_0 + i] = (p->kilix & (1u << i)) ? PB_LAMP_ON : PB_LAMP_OFF;
    for (i = 0; i < 3; ++i) {
        v->state[PB_LAMP_LOCK_0 + i] = i < p->locks ? PB_LAMP_ON
            : (i == p->locks && p->lock_lit && g->mode == PB_MODE_NONE) ? PB_LAMP_BLINK : PB_LAMP_OFF;
        if (g->mode == PB_MODE_MULTIBALL) v->state[PB_LAMP_LOCK_0 + i] = PB_LAMP_FAST;
    }
    if ((g->mode == PB_MODE_NONE && p->lock_lit) || g->super_lit) v->state[PB_LAMP_CORE] = g->super_lit ? PB_LAMP_FAST : PB_LAMP_BLINK;
    for (i = 0; i < PB_SHOT_COUNT; ++i) {
        if (g->jackpots_lit & (1u << i)) {
            v->state[shot_jackpot_lamp[i]] = PB_LAMP_FAST;
            v->state[shot_lamp[i]] = PB_LAMP_BLINK;
        }
    }
    if (g->mission == PB_MISSION_RAMPS) v->state[PB_LAMP_RAMP] = PB_LAMP_BLINK;
    if (g->mission == PB_MISSION_ORBITS) v->state[PB_LAMP_ORBIT_L] = v->state[PB_LAMP_ORBIT_R] = PB_LAMP_BLINK;
    if (g->mission == PB_MISSION_LANTERNS && g->lantern_shot >= 0) v->state[shot_lamp[g->lantern_shot]] = PB_LAMP_FAST;
    if (g->inlane_timer[0] > 0.0) {
        v->state[PB_LAMP_INLANE_L] = PB_LAMP_ON;
        if (!v->state[PB_LAMP_ORBIT_R]) v->state[PB_LAMP_ORBIT_R] = PB_LAMP_BLINK;
    }
    if (g->inlane_timer[1] > 0.0) {
        v->state[PB_LAMP_INLANE_R] = PB_LAMP_ON;
        if (!v->state[PB_LAMP_RAMP]) v->state[PB_LAMP_RAMP] = PB_LAMP_BLINK;
    }
    if (g->combo_timer > 0.0) {
        for (i = 0; i < PB_SHOT_COUNT; ++i)
            if (i != PB_SHOT_CORE && (int)i != (int)g->last_shot && !v->state[shot_lamp[i]])
                v->state[shot_lamp[i]] = PB_LAMP_ON;
    }
    if ((p->mission_lit && g->mission < 0) || p->wizard_lit || p->extra_ball_lit)
        v->state[PB_LAMP_SCOOP] = p->wizard_lit ? PB_LAMP_FAST : PB_LAMP_BLINK;
    v->state[PB_LAMP_EXTRA_BALL] = p->extra_ball_lit ? PB_LAMP_BLINK : PB_LAMP_OFF;
    for (i = 0; i < PB_MISSION_COUNT; ++i) {
        uint8_t s = p->missions.done[i] ? PB_LAMP_ON : PB_LAMP_OFF;
        if ((int)i == g->mission) s = PB_LAMP_FAST;
        else if (!p->missions.done[i] && i == p->mission_select && p->mission_lit) s = PB_LAMP_BLINK;
        v->state[PB_LAMP_MISSION_0 + i] = s;
    }
    v->state[PB_LAMP_WIZARD] = g->mode == PB_MODE_WIZARD ? PB_LAMP_FAST : p->wizard_lit ? PB_LAMP_BLINK : PB_LAMP_OFF;
    v->state[PB_LAMP_SHOOT_AGAIN] = (g->ball_save_timer > 0.0) ? PB_LAMP_BLINK
        : p->extra_balls ? PB_LAMP_ON : PB_LAMP_OFF;
    v->state[PB_LAMP_KICKBACK] = p->kickback_lit ? PB_LAMP_ON : PB_LAMP_OFF;
    v->state[PB_LAMP_MULT_2] = p->bonus_mult >= 2u ? PB_LAMP_ON : PB_LAMP_OFF;
    v->state[PB_LAMP_MULT_4] = p->bonus_mult >= 4u ? PB_LAMP_ON : PB_LAMP_OFF;
    v->state[PB_LAMP_MULT_6] = p->bonus_mult >= 6u ? PB_LAMP_ON : PB_LAMP_OFF;
    v->state[PB_LAMP_MULT_8] = p->bonus_mult >= 8u ? PB_LAMP_ON : PB_LAMP_OFF;
    v->state[PB_LAMP_MULT_10] = p->bonus_mult >= 10u ? PB_LAMP_ON : PB_LAMP_OFF;
    if (g->ball_save_timer > 0.0) v->state[PB_LAMP_OUTLANE_L] = v->state[PB_LAMP_OUTLANE_R] = PB_LAMP_BLINK;
    v->state[PB_LAMP_SPINNER] = g->mission == PB_MISSION_GEARS ? PB_LAMP_FAST
        : !p->kickback_lit ? PB_LAMP_BLINK : PB_LAMP_OFF;

    for (i = 0; i < PB_LAMP_COUNT; ++i)
        if (g->lamp_pulse[i] > 0.0) v->boost[i] = (float)(g->lamp_pulse[i] / 0.45);

    /* Light shows layer boosts on top of rule lamps. */
    if (g->show) {
        double t = g->time;
        for (i = 0; i < PB_LAMP_COUNT; ++i) {
            const pb_lamp_def *d = &pb_lamp_defs[i];
            double phase = 0.0;
            switch (g->show) {
            case 1: phase = sin(d->y * 0.03 + t * 18.0); break;             /* jackpot sweep up */
            case 2: phase = sin(atan2(d->y - 600.0, d->x - 241.0) * 3.0 - t * 10.0); break; /* pinwheel */
            case 3: phase = sin(t * 20.0) * (d->y > 600.0 ? 1.0 : -1.0); break; /* alternating */
            case 4: phase = sin(hypot(d->x - 241.0, d->y - 500.0) * 0.04 - t * 14.0); break; /* ripple */
            case 5: phase = sin(-d->y * 0.025 + t * 12.0); break;
            default: phase = sin(d->x * 0.05 + t * 16.0); break;
            }
            if (phase > 0.3) {
                if (v->state[i] == PB_LAMP_OFF) v->state[i] = PB_LAMP_ON;
                v->boost[i] = (float)(phase > v->boost[i] ? phase : v->boost[i]);
            } else if (phase < -0.5 && v->boost[i] < 0.01f) {
                v->state[i] = PB_LAMP_OFF;
            }
        }
    }
}

/* ---- text and hashing --------------------------------------------------- */

const char *pb_mission_goal_text(const pb_game *g, char *buf, unsigned size)
{
    const pb_player *p = &g->players[g->current];
    if (size == 0) return buf;
    buf[0] = '\0';
    if (g->mode == PB_MODE_WIZARD) {
        snprintf(buf, size, g->super_lit ? "SHOOT CORE: OVERLOAD" : "SHOOT LIT SHOTS");
    } else if (g->mode == PB_MODE_MULTIBALL) {
        snprintf(buf, size, g->super_lit ? "SUPER JACKPOT: CORE" : "JACKPOTS: RAMP ORBITS");
    } else if (g->mission >= 0) {
        snprintf(buf, size, "%s %u/%u %.0fS", mission_names[g->mission], g->mission_progress,
                 g->mission_goal, ceil(g->mission_timer));
    } else if (p->wizard_lit) {
        snprintf(buf, size, "SCOOP: CORE OVERLOAD");
    } else if (p->extra_ball_lit) {
        snprintf(buf, size, "SCOOP: EXTRA BALL");
    } else if (p->mission_lit) {
        snprintf(buf, size, "SCOOP: %s", mission_names[p->mission_select]);
    } else if (p->lock_lit) {
        snprintf(buf, size, "CORE: LOCK BALL %u", p->locks + 1u);
    } else {
        unsigned k = 0, i;
        for (i = 0; i < 5; ++i) k += (p->kilix >> i) & 1u;
        snprintf(buf, size, "KILIX %u/5 DROPS LIGHT LOCK", k);
    }
    return buf;
}

uint64_t pb_game_hash(const pb_game *g)
{
    uint64_t h = pb_world_hash(&g->world);
    unsigned i;
    for (i = 0; i < g->player_count; ++i) {
        h ^= g->players[i].score + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
        h ^= (uint64_t)g->players[i].ball * 1315423911u;
    }
    h ^= (uint64_t)g->phase << 40;
    h ^= (uint64_t)g->rng * 2654435761u;
    return h;
}

void pb_game_debug(pb_game *g, pb_debug what, unsigned arg)
{
    pb_player *p = player(g);
    unsigned i;
    if (g->phase != PB_PHASE_PLAY) return;
    switch (what) {
    case PB_DEBUG_LIGHT_LOCK:
        p->lock_lit = true;
        set_drops(g, false);
        break;
    case PB_DEBUG_MULTIBALL:
        start_multiball(g);
        queue_serves(g, 2);
        break;
    case PB_DEBUG_MISSION:
        p->mission_select = arg % PB_MISSION_COUNT;
        start_mission(g);
        break;
    case PB_DEBUG_WIZARD:
        for (i = 0; i < PB_MISSION_COUNT; ++i) p->missions.done[i] = 1;
        p->missions.completed_count = PB_MISSION_COUNT;
        start_wizard(g);
        break;
    case PB_DEBUG_TILT:
        g->tilt_warnings = 2;
        g->tilt_meter = 2.9;
        break;
    case PB_DEBUG_LIGHT_MISSION_ALL_BUT_ONE:
        for (i = 0; i + 1u < PB_MISSION_COUNT; ++i) p->missions.done[i] = 1;
        p->missions.completed_count = PB_MISSION_COUNT - 1u;
        p->mission_select = PB_MISSION_COUNT - 1u;
        p->mission_lit = true;
        break;
    }
}
