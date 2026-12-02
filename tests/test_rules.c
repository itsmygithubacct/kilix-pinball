/* Rules tests. Shots are scripted the way a player makes them: the ball is
 * cradled on a flipper through the game's own input, then flipped with a
 * known delay (the same shot windows the physics tests verify). Simple
 * switch hits use a ball placed just before the switch. */
#include "pb_game.h"
#include "pb_table.h"
#include "test_util.h"

#include <string.h>

static pb_game game;
static pb_input in;

static void drain_cues(void)
{
    pb_cue_event c;
    while (pb_game_pop_cue(&game, &c)) {
    }
}

static void tick(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) {
        pb_game_tick(&game, &in);
        in.launch = false;
        in.start = false;
        in.nudge = 0;
        drain_cues();
    }
}

static int first_free_ball(void)
{
    unsigned i;
    for (i = 0; i < PB_MAX_BALLS; ++i)
        if (game.world.balls[i].active && game.world.balls[i].state == PB_BALL_FREE) return (int)i;
    return -1;
}

static void new_game(uint32_t seed, unsigned balls)
{
    pb_game_config cfg;
    pb_game_config_default(&cfg);
    cfg.balls_per_game = balls;
    memset(&in, 0, sizeof(in));
    pb_game_init(&game, &cfg, seed);
    in.start = true;
    tick(1);
}

/* Auto-launches the ball in the shooter lane and waits until it is out. */
static void launch(void)
{
    unsigned t;
    tick(240);   /* let the serve settle */
    in.launch = true;
    for (t = 0; t < 240u * 4u && !game.ball_launched; ++t) tick(1);
}

static void place(int b, double x, double y, double vx, double vy)
{
    pb_ball *ball = &game.world.balls[b];
    ball->p = kilix_v2(x, y);
    ball->prev = ball->p;
    ball->v = kilix_v2(vx, vy);
    ball->layer = PB_LAYER_FIELD;
    ball->state = PB_BALL_FREE;
    ball->still_ticks = 0;
}

/* Cradle on a flipper, release, re-flip after delay ticks, then let the
 * shot play out for settle ticks. */
static void cradle_shot(unsigned side, unsigned delay, unsigned settle)
{
    int b = first_free_ball();
    unsigned t;
    if (b < 0) return;
    place(b, side ? 407.0 : 75.0, 790.0, 0.0, 150.0);
    for (t = 0; t < 300u + delay + settle; ++t) {
        bool hold = t < 300u || (t >= 300u + delay && t < 300u + delay + 60u);
        if (side) in.flip_right = hold;
        else in.flip_left = hold;
        tick(1);
    }
    in.flip_left = in.flip_right = false;
}

#define SHOT_RAMP 1u, 80u
#define SHOT_ORBIT_LEFT 1u, 96u
#define SHOT_ORBIT_RIGHT 0u, 96u
#define SHOT_SCOOP 0u, 75u

static void hit_standups(void)
{
    static const double pos[5][2] = {{63, 393}, {63, 443}, {419, 371}, {419, 421}, {419, 471}};
    unsigned i;
    for (i = 0; i < 5u; ++i) {
        int b = first_free_ball();
        double dir = pos[i][0] < 241.0 ? -1.0 : 1.0;
        if (i == 4u) place(b, 400, 440, 150, 600);   /* X sits by the scoop rim: come down the gap */
        else place(b, pos[i][0] - dir * 40.0, pos[i][1], dir * 900.0, 0.0);
        tick(40);
    }
}

static void test_start_and_serve(void)
{
    new_game(1, 3);
    CHECK_EQ_U(game.phase, PB_PHASE_PLAY);
    CHECK_EQ_U(game.player_count, 1u);
    CHECK_EQ_U(game.players[0].ball, 1u);
    tick(120);
    CHECK(game.ball_in_shooter || game.serve_pending == 0u);
    CHECK(pb_world_active_balls(&game.world) == 1u);
    CHECK(pb_game_add_player(&game));   /* allowed on ball 1 */
    CHECK_EQ_U(game.player_count, 2u);
}

static void test_skill_shot(void)
{
    /* An auto-launch reaches the middle paw lane. */
    unsigned t;
    new_game(2, 3);
    tick(240);
    game.skill_lane = 1;   /* the lit lane rotates while waiting: set it last */
    in.launch = true;
    for (t = 0; t < 240u * 3u; ++t) tick(1);
    CHECK_EQ_U(game.stats.skill_shots, 1u);
}

static void test_ball_save(void)
{
    int b;
    new_game(3, 3);
    launch();
    tick(240);
    CHECK(game.ball_save_timer > 0.0);
    b = first_free_ball();
    place(b, 241, 1000, 0, 800);   /* straight down the middle */
    tick(240 * 2);
    CHECK_EQ_U(game.stats.saves, 1u);
    CHECK_EQ_U(game.players[0].ball, 1u);
    CHECK(game.phase == PB_PHASE_PLAY);
}

static void test_drain_bonus_next_ball(void)
{
    int b;
    unsigned t;
    uint64_t before;
    new_game(4, 3);
    launch();
    tick(60);
    game.ball_save_timer = 0.0;
    game.ball_save_grace = 0.0;
    game.players[0].ramps = 2;   /* something to count */
    before = game.players[0].score;
    b = first_free_ball();
    place(b, 241, 1000, 0, 800);
    for (t = 0; t < 240u * 2u && game.phase != PB_PHASE_BONUS; ++t) tick(1);
    CHECK_EQ_U(game.phase, PB_PHASE_BONUS);
    for (t = 0; t < 240u * 20u && game.phase == PB_PHASE_BONUS; ++t) tick(1);
    CHECK_EQ_U(game.phase, PB_PHASE_PLAY);
    CHECK_EQ_U(game.players[0].ball, 2u);
    CHECK(game.players[0].score > before);   /* bonus paid */
}

static void test_ramp_mission_completes(void)
{
    unsigned i;
    new_game(5, 3);
    launch();
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_RAMPS);
    CHECK_EQ_U((unsigned)game.mission, PB_MISSION_RAMPS);
    for (i = 0; i < 3u && game.mission == PB_MISSION_RAMPS; ++i) cradle_shot(SHOT_RAMP, 240);
    CHECK(game.stats.ramps >= 3u);
    CHECK_EQ_U(game.players[0].missions.done[PB_MISSION_RAMPS], 1u);
    CHECK_EQ_U(game.stats.missions_completed, 1u);
    CHECK(game.mission < 0);
}

static void test_orbit_mission_and_combo(void)
{
    unsigned i;
    new_game(6, 3);
    launch();
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_ORBITS);
    for (i = 0; i < 4u && game.mission == PB_MISSION_ORBITS; ++i)
        if (i % 2u) cradle_shot(SHOT_ORBIT_RIGHT, 200);
        else cradle_shot(SHOT_ORBIT_LEFT, 200);
    CHECK(game.stats.orbits >= 3u);
    CHECK_EQ_U(game.players[0].missions.done[PB_MISSION_ORBITS], 1u);
}

static void test_spinner_mission(void)
{
    unsigned i;
    new_game(7, 3);
    launch();
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_GEARS);
    for (i = 0; i < 8u && game.mission == PB_MISSION_GEARS; ++i) cradle_shot(SHOT_ORBIT_LEFT, 200);
    CHECK_EQ_U(game.players[0].missions.done[PB_MISSION_GEARS], 1u);
}

static void test_boiler_mission(void)
{
    unsigned i;
    new_game(22, 3);
    launch();
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_BOILER);
    for (i = 0; i < 8u && game.mission == PB_MISSION_BOILER; ++i) cradle_shot(SHOT_ORBIT_LEFT, 200);
    CHECK_EQ_U(game.players[0].missions.done[PB_MISSION_BOILER], 1u);
}

static void test_unlit_scoop_spots_letter(void)
{
    new_game(23, 3);
    launch();
    game.players[0].mission_lit = false;
    game.players[0].kilix = 0x0fu;   /* one letter short */
    cradle_shot(SHOT_SCOOP, 240 * 3);
    CHECK(game.players[0].mission_lit);
}

static void test_mission_times_out(void)
{
    unsigned t;
    new_game(8, 3);
    launch();
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_LANTERNS);
    CHECK(game.mission >= 0);
    /* Hold the ball on a flipper until the clock runs out. */
    place(first_free_ball(), 75, 790, 0, 150);
    in.flip_left = true;
    for (t = 0; t < 240u * 70u && game.mission >= 0; ++t) tick(1);
    in.flip_left = false;
    CHECK(game.mission < 0);
    CHECK_EQ_U(game.players[0].missions.done[PB_MISSION_LANTERNS], 0u);
    /* the selector moves on so the next start is a different mission */
    CHECK(game.players[0].mission_select != PB_MISSION_LANTERNS);
}

static void test_kilix_lights_mission_and_scoop_starts_it(void)
{
    new_game(9, 3);
    launch();
    CHECK(game.players[0].mission_lit);   /* the first mission starts lit */
    game.players[0].mission_lit = false;
    hit_standups();
    CHECK(game.players[0].mission_lit);
    CHECK(game.mission < 0);
    cradle_shot(SHOT_SCOOP, 60);
    CHECK(game.mission >= 0);
    CHECK_EQ_U(game.stats.missions_started, 1u);
    CHECK_EQ_U(game.stats.scoops, 1u);
}

static void test_locks_start_multiball_and_jackpot(void)
{
    unsigned lock, t;
    new_game(10, 3);
    launch();
    for (lock = 0; lock < 3u; ++lock) {
        int b;
        /* knock the drops down, then shoot the core */
        for (t = 0; t < 6u && !game.players[0].lock_lit; ++t) cradle_shot(0, 52u + 2u * t, 120);
        CHECK(game.players[0].lock_lit);
        b = first_free_ball();
        place(b, 241, 610, 0, -900);
        tick(240 * 4);   /* lock, subway to the scoop, eject */
    }
    CHECK_EQ_U(game.stats.locks, 3u);
    CHECK_EQ_U(game.mode, PB_MODE_MULTIBALL);
    CHECK_EQ_U(game.stats.multiballs, 1u);
    tick(240 * 4);
    CHECK(pb_world_active_balls(&game.world) >= 2u);
    {
        unsigned before = game.stats.jackpots, i;
        for (i = 0; i < 3u && game.stats.jackpots == before; ++i) cradle_shot(SHOT_RAMP, 200);
        CHECK(game.stats.jackpots > before);
    }
}

static void test_top_lanes_bonus_multiplier(void)
{
    unsigned lane, round;
    new_game(11, 3);
    launch();
    for (round = 0; round < 2u; ++round)
        for (lane = 0; lane < 3u; ++lane) {
            place(first_free_ball(), 194.5 + 45.0 * lane, 110, 0, 150);
            tick(30);
        }
    CHECK_EQ_U(game.players[0].bonus_mult, 3u);
}

static void test_bumpers_score(void)
{
    uint64_t before;
    new_game(12, 3);
    launch();
    before = game.players[0].score;
    place(first_free_ball(), 196, 180, 0, 400);
    tick(30);
    CHECK(game.players[0].bumpers >= 1u);
    CHECK(game.players[0].score > before);
}

static void test_kickback(void)
{
    int b;
    unsigned t;
    new_game(13, 3);
    launch();
    tick(60);
    game.ball_save_timer = game.ball_save_grace = 0.0;
    game.players[0].kickback_lit = true;
    b = first_free_ball();
    place(b, 29, 900, 0, 500);
    for (t = 0; t < 240u * 2u; ++t) tick(1);
    CHECK_EQ_U(game.stats.kickbacks, 1u);
    CHECK(!game.players[0].kickback_lit);
    CHECK(game.world.balls[b].active);
    CHECK_EQ_U(game.players[0].ball, 1u);
}

static void test_tilt(void)
{
    unsigned i, t;
    new_game(14, 3);
    launch();
    for (i = 0; i < 12u && !game.tilted; ++i) {
        in.nudge = 1;
        tick(10);
    }
    CHECK(game.tilted);
    CHECK_EQ_U(game.stats.tilts, 1u);
    CHECK(!game.world.flippers[0].enabled);
    /* The ball drains with no bonus and the next ball starts untilted. */
    for (t = 0; t < 240u * 60u && game.players[0].ball == 1u; ++t) tick(1);
    CHECK_EQ_U(game.players[0].ball, 2u);
    CHECK(!game.tilted);
}

static void test_gentle_nudges_do_not_tilt(void)
{
    unsigned i;
    new_game(15, 3);
    launch();
    for (i = 0; i < 10u; ++i) {
        in.nudge = (int8_t)(1 + (int)(i % 2u));
        tick(240 * 2);   /* spaced out: the meter decays */
    }
    CHECK(!game.tilted);
}

static void test_wizard_mode(void)
{
    new_game(16, 3);
    launch();
    pb_game_debug(&game, PB_DEBUG_WIZARD, 0);
    CHECK_EQ_U(game.mode, PB_MODE_WIZARD);
    tick(240 * 6);
    CHECK(pb_world_active_balls(&game.world) >= 3u);
    CHECK_EQ_U(game.stats.wizards, 1u);
}

static void test_extra_ball(void)
{
    new_game(17, 3);
    launch();
    game.players[0].missions.completed_count = 2;
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_RAMPS);
    while (game.mission == PB_MISSION_RAMPS && game.stats.ramps < 6u) cradle_shot(SHOT_RAMP, 240);
    /* third mission lights the extra ball at the scoop */
    CHECK(game.players[0].extra_ball_lit || game.players[0].extra_balls > 0u);
    if (game.players[0].extra_ball_lit) cradle_shot(SHOT_SCOOP, 240 * 3);
    CHECK(game.players[0].extra_balls_earned >= 1u);
}

static void test_game_over(void)
{
    unsigned t;
    new_game(18, 3);
    for (t = 0; t < 240u * 60u * 10u && game.phase != PB_PHASE_OVER; ++t) {
        /* never flip: every ball drains */
        if (game.ball_in_shooter && !game.ball_launched && t % 240u == 100u) in.launch = true;
        tick(1);
    }
    CHECK_EQ_U(game.phase, PB_PHASE_OVER);
    CHECK_EQ_U(game.stats.balls_played, 3u);
}

static void test_five_ball_game(void)
{
    unsigned t;
    new_game(19, 5);
    for (t = 0; t < 240u * 60u * 15u && game.phase != PB_PHASE_OVER; ++t) {
        if (game.ball_in_shooter && !game.ball_launched && t % 240u == 100u) in.launch = true;
        tick(1);
    }
    CHECK_EQ_U(game.phase, PB_PHASE_OVER);
    CHECK_EQ_U(game.stats.balls_played, 5u);
}

static void test_determinism(void)
{
    uint64_t h[2];
    unsigned run;
    for (run = 0; run < 2u; ++run) {
        new_game(20, 3);
        launch();
        cradle_shot(SHOT_RAMP, 200);
        cradle_shot(SHOT_ORBIT_LEFT, 200);
        in.nudge = 2;
        tick(240 * 5);
        h[run] = pb_game_hash(&game);
    }
    CHECK(h[0] == h[1]);
}

static void test_goal_text(void)
{
    char buf[64];
    new_game(21, 3);
    launch();
    CHECK(pb_mission_goal_text(&game, buf, sizeof(buf))[0] != '\0');
    pb_game_debug(&game, PB_DEBUG_MISSION, PB_MISSION_RAMPS);
    pb_mission_goal_text(&game, buf, sizeof(buf));
    CHECK(strstr(buf, "RAMP") != NULL);
}

int main(void)
{
    RUN(test_start_and_serve);
    RUN(test_skill_shot);
    RUN(test_ball_save);
    RUN(test_drain_bonus_next_ball);
    RUN(test_ramp_mission_completes);
    RUN(test_orbit_mission_and_combo);
    RUN(test_spinner_mission);
    RUN(test_boiler_mission);
    RUN(test_unlit_scoop_spots_letter);
    RUN(test_mission_times_out);
    RUN(test_kilix_lights_mission_and_scoop_starts_it);
    RUN(test_locks_start_multiball_and_jackpot);
    RUN(test_top_lanes_bonus_multiplier);
    RUN(test_bumpers_score);
    RUN(test_kickback);
    RUN(test_tilt);
    RUN(test_gentle_nudges_do_not_tilt);
    RUN(test_wizard_mode);
    RUN(test_extra_ball);
    RUN(test_game_over);
    RUN(test_five_ball_game);
    RUN(test_determinism);
    RUN(test_goal_text);
    return test_summary("rules");
}
