#ifndef PB_AUTOPLAY_H
#define PB_AUTOPLAY_H

#include "pb_game.h"

/* A deterministic robot player. It watches ball positions the way a person
 * watches the playfield: flips when a ball is about to reach a flipper,
 * with timing jitter that sprays shots around the table, cradles now and
 * then, plunges for the skill shot, and nudges against outlane drains. */
typedef struct pb_autoplayer {
    uint32_t rng;
    double skill;          /* 0..1: reaction reliability and timing spread */
    double hold[2];        /* seconds left holding each flipper */
    double cooldown[2];
    double plunge_target;  /* seconds to hold the plunger */
    double plunge_held;
    double cradle[2];      /* seconds left holding a cradle */
    int aim_phase[2];      /* 0 idle, 1 cradled and settling, 2 released and counting */
    int aim_ticks[2];
    int aim_delay[2];      /* ticks from release to flip for the chosen shot */
    double still_time[2];
    double nudge_cooldown;
    bool plunging;
} pb_autoplayer;

void pb_autoplayer_init(pb_autoplayer *bot, uint32_t seed, double skill);
void pb_autoplayer_input(pb_autoplayer *bot, const pb_game *game, pb_input *input);

#endif
