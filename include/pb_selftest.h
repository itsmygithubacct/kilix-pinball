#ifndef PB_SELFTEST_H
#define PB_SELFTEST_H

#include "pb_game.h"

#include <stdbool.h>
#include <stdio.h>

typedef struct pb_selftest_report {
    unsigned games;
    unsigned failures;
    double score_median, score_min, score_max;
    double ball_time_median, ball_time_min, ball_time_max;
    double game_minutes_median;
    pb_stats totals;
    unsigned max_substeps;
    double max_speed;
    bool deterministic;
} pb_selftest_report;

/* Plays `games` complete autoplayed games from `seed`, checking physics
 * invariants every tick and replay determinism. Returns true on success. */
bool pb_selftest_run(unsigned games, uint32_t seed, unsigned balls, pb_selftest_report *report, FILE *log);

#endif
