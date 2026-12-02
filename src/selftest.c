#include "pb_selftest.h"
#include "pb_autoplay.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GAME_TICK_LIMIT (240u * 60u * 90u)

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double median(double *v, unsigned n)
{
    if (n == 0) return 0.0;
    qsort(v, n, sizeof(double), cmp_double);
    return n % 2u ? v[n / 2u] : 0.5 * (v[n / 2u - 1u] + v[n / 2u]);
}

/* Plays one game; returns false if an invariant broke. */
static bool play_game(pb_game *g, uint32_t seed, unsigned balls, pb_selftest_report *r, uint64_t *hash, FILE *log)
{
    pb_game_config config;
    pb_autoplayer bot;
    pb_input in;
    uint32_t t;
    pb_game_config_default(&config);
    config.balls_per_game = balls;
    pb_game_init(g, &config, seed);
    pb_autoplayer_init(&bot, seed * 2654435761u + 1u, 0.7);
    memset(&in, 0, sizeof(in));
    in.start = true;
    pb_game_tick(g, &in);
    for (t = 0; t < GAME_TICK_LIMIT && g->phase != PB_PHASE_OVER; ++t) {
        unsigned i;
        pb_cue_event cue;
        pb_autoplayer_input(&bot, g, &in);
        pb_game_tick(g, &in);
        while (pb_game_pop_cue(g, &cue)) {
        }
        if (!pb_world_valid(&g->world)) {
            if (log) fprintf(log, "selftest: seed %u tick %u: world invalid\n", seed, t);
            return false;
        }
        for (i = 0; i < PB_MAX_BALLS; ++i) {
            const pb_ball *b = &g->world.balls[i];
            double speed;
            if (!b->active) continue;
            speed = kilix_v2_length(b->v);
            if (speed > r->max_speed) r->max_speed = speed;
            /* Inside the cabinet: anything else means a ball escaped a wall. */
            if (b->p.x < 4.0 || b->p.x > 516.0 || b->p.y < 4.0) {
                if (log) fprintf(log, "selftest: seed %u tick %u: ball %u escaped at (%.1f, %.1f)\n",
                                 seed, t, i, b->p.x, b->p.y);
                return false;
            }
        }
        if (g->world.substeps_max > r->max_substeps) r->max_substeps = g->world.substeps_max;
    }
    if (g->phase != PB_PHASE_OVER) {
        if (log) fprintf(log, "selftest: seed %u: game did not finish\n", seed);
        return false;
    }
    *hash = pb_game_hash(g);
    return true;
}

static void add_stats(pb_stats *a, const pb_stats *b)
{
    a->balls_played += b->balls_played;
    a->drains_left_outlane += b->drains_left_outlane;
    a->drains_right_outlane += b->drains_right_outlane;
    a->drains_center += b->drains_center;
    a->saves += b->saves;
    a->tilts += b->tilts;
    a->multiballs += b->multiballs;
    a->wizards += b->wizards;
    a->missions_started += b->missions_started;
    a->missions_completed += b->missions_completed;
    a->jackpots += b->jackpots;
    a->super_jackpots += b->super_jackpots;
    a->skill_shots += b->skill_shots;
    a->combos += b->combos;
    a->extra_balls += b->extra_balls;
    a->ramps += b->ramps;
    a->orbits += b->orbits;
    a->scoops += b->scoops;
    a->locks += b->locks;
    a->kickbacks += b->kickbacks;
    a->ball_time_total += b->ball_time_total;
}

bool pb_selftest_run(unsigned games, uint32_t seed, unsigned balls, pb_selftest_report *r, FILE *log)
{
    static pb_game game;
    double *scores, *ball_times, *minutes;
    unsigned n, bt = 0, ball_cap;
    uint64_t first_hash = 0, again = 0;
    bool ok = true;
    memset(r, 0, sizeof(*r));
    if (games == 0) games = 1;
    ball_cap = games * 16u;
    scores = calloc(games, sizeof(double));
    minutes = calloc(games, sizeof(double));
    ball_times = calloc(ball_cap, sizeof(double));
    if (!scores || !minutes || !ball_times) {
        free(scores);
        free(minutes);
        free(ball_times);
        return false;
    }
    r->ball_time_min = 1e9;
    r->score_min = 1e18;
    for (n = 0; n < games; ++n) {
        uint64_t hash = 0;
        double prev_total = 0.0;
        if (!play_game(&game, seed + n * 7919u, balls, r, &hash, log)) {
            ++r->failures;
            ok = false;
            continue;
        }
        if (n == 0) first_hash = hash;
        scores[r->games] = (double)game.players[0].score;
        minutes[r->games] = game.time / 60.0;
        ++r->games;
        if ((double)game.players[0].score < r->score_min) r->score_min = (double)game.players[0].score;
        if ((double)game.players[0].score > r->score_max) r->score_max = (double)game.players[0].score;
        if (game.stats.balls_played && bt < ball_cap) {
            /* Average per ball for this game; min/max kept exactly. */
            double avg = (game.stats.ball_time_total - prev_total) / (double)game.stats.balls_played;
            ball_times[bt++] = avg;
        }
        if (game.stats.ball_time_min > 0.0 && game.stats.ball_time_min < r->ball_time_min)
            r->ball_time_min = game.stats.ball_time_min;
        if (game.stats.ball_time_max > r->ball_time_max) r->ball_time_max = game.stats.ball_time_max;
        add_stats(&r->totals, &game.stats);
        if (log) fprintf(log, "game %2u seed %u: score %llu, %.1f min, balls %u, missions %u, multiballs %u\n",
                         n, seed + n * 7919u, (unsigned long long)game.players[0].score, game.time / 60.0,
                         game.stats.balls_played, game.stats.missions_completed, game.stats.multiballs);
    }
    /* Replay determinism: the first game again must match bit for bit. */
    if (first_hash != 0 && play_game(&game, seed, balls, r, &again, NULL)) r->deterministic = again == first_hash;
    if (!r->deterministic) {
        ok = false;
        if (log) fprintf(log, "selftest: replay of seed %u diverged\n", seed);
    }
    r->score_median = median(scores, r->games);
    r->game_minutes_median = median(minutes, r->games);
    r->ball_time_median = median(ball_times, bt);
    if (r->games == 0) r->score_min = 0.0;
    if (r->ball_time_min > 1e8) r->ball_time_min = 0.0;
    free(scores);
    free(minutes);
    free(ball_times);
    return ok;
}
