#include "pb_app.h"
#include "pb_audio.h"
#include "pb_gpu.h"
#include "pb_paths.h"
#include "pb_scenes.h"
#include "pb_selftest.h"
#include "pb_terminal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *out)
{
    fputs("usage: kilix-pinball [--renderer=auto|gl|scalar] [--balls=3|5]\n"
          "       kilix-pinball --help | --version\n"
          "       kilix-pinball --selftest [GAMES [SEED]]\n"
          "       kilix-pinball --render-test OUTPUT SCENE [--size=WxH]\n"
          "       kilix-pinball --list-scenes | --asset-check\n"
          "\n"
          "Kilix Pinball: an original arcade pinball table for the terminal.\n"
          "\n"
          "  --renderer=auto    GPU window when a Wayland session allows it,\n"
          "                     otherwise Kitty graphics in this terminal (default)\n"
          "  --renderer=gl      require the native Wayland/EGL/GLES window\n"
          "  --renderer=scalar  draw in the terminal with the Kitty graphics protocol\n"
          "  --balls=3|5        balls per game for this session\n"
          "  --selftest         play GAMES robot games headless (default 12) and check\n"
          "                     physics invariants, balance and replay determinism\n"
          "  --render-test      render SCENE to OUTPUT (.png, or .ppm) without a terminal\n"
          "  --list-scenes      list the render-test scenes\n"
          "  --asset-check      verify artwork and audio load from the data directory\n"
          "\n"
          "Controls: Left/Right Shift or Z and / flip, hold Space to pull the plunger,\n"
          "Enter starts and launches, A/D/W nudge, Esc pauses, H shows help, Q quits.\n"
          "\n"
          "Environment: KILIX_PINBALL_DATA_DIR overrides where artwork and audio load\n"
          "from. Settings and high scores live in $XDG_DATA_HOME/kilix-pinball.\n",
          out);
}

static bool parse_size(const char *s, int *w, int *h)
{
    char *end;
    long a = strtol(s, &end, 10), b;
    if (*end != 'x' && *end != 'X') return false;
    b = strtol(end + 1, &end, 10);
    if (*end || a < 64 || b < 64 || a > 8192 || b > 8192) return false;
    *w = (int)a;
    *h = (int)b;
    return true;
}

static int selftest(int argc, char **argv)
{
    pb_selftest_report r;
    unsigned games = 12;
    uint32_t seed = 1;
    bool ok;
    const pb_stats *t = &r.totals;
    if (argc > 2) games = (unsigned)strtoul(argv[2], NULL, 10);
    if (argc > 3) seed = (uint32_t)strtoul(argv[3], NULL, 10);
    if (games == 0 || games > 10000) {
        fputs("kilix-pinball: --selftest GAMES must be 1..10000\n", stderr);
        return 2;
    }
    ok = pb_selftest_run(games, seed, 3, &r, NULL);
    printf("selftest: %u games from seed %u: %s\n", r.games + r.failures, seed, ok ? "PASS" : "FAIL");
    printf("  invariants: %u failures, max substeps %u, top ball speed %.0f mm/s\n", r.failures,
           r.max_substeps, r.max_speed);
    printf("  replay determinism: %s\n", r.deterministic ? "identical" : "DIVERGED");
    printf("  score: median %.0f (min %.0f, max %.0f)\n", r.score_median, r.score_min, r.score_max);
    printf("  ball time: median %.1f s (min %.1f, max %.1f); game median %.1f min\n",
           r.ball_time_median, r.ball_time_min, r.ball_time_max, r.game_minutes_median);
    printf("  drains: %u left outlane, %u right outlane, %u center; %u ball saves, %u tilts\n",
           t->drains_left_outlane, t->drains_right_outlane, t->drains_center, t->saves, t->tilts);
    printf("  per game: %.1f ramps, %.1f orbits, %.1f scoops, %.1f locks, %.1f combos, %.2f skill shots\n",
           (double)t->ramps / games, (double)t->orbits / games, (double)t->scoops / games,
           (double)t->locks / games, (double)t->combos / games, (double)t->skill_shots / games);
    printf("  totals: %u multiballs, %u jackpots, %u super jackpots, %u missions started,"
           " %u completed, %u wizard modes, %u extra balls, %u kickbacks\n",
           t->multiballs, t->jackpots, t->super_jackpots, t->missions_started, t->missions_completed,
           t->wizards, t->extra_balls, t->kickbacks);
    return ok ? 0 : 1;
}

static int asset_check(void)
{
    pb_art art;
    unsigned audio_found = 0, audio_total = 0;
    bool ok;
    char root[1024];
    if (!pb_data_root(root, sizeof(root))) {
        fputs("kilix-pinball: no data directory found (set KILIX_PINBALL_DATA_DIR)\n", stderr);
        return 1;
    }
    (void)pb_art_load(&art);
    pb_audio_asset_check(&audio_found, &audio_total);
    ok = art.missing == 0 && audio_found == audio_total;
    printf("data root: %s\nartwork: %u loaded, %u missing\naudio: %u of %u cues\n%s\n", root,
           art.loaded, art.missing, audio_found, audio_total, ok ? "assets ok" : "assets INCOMPLETE");
    pb_art_free(&art);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    pb_launch launch;
    int i;
    memset(&launch, 0, sizeof(launch));
    launch.renderer = PB_RENDERER_AUTO;
    launch.renderer_forced = false;

    if (argc >= 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--version") == 0) {
        printf("kilix-pinball %s\n", PB_VERSION);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--selftest") == 0) return selftest(argc, argv);
    if (argc == 2 && strcmp(argv[1], "--list-scenes") == 0) {
        unsigned k;
        for (k = 0; k < pb_scene_count(); ++k) printf("%-10s %s\n", pb_scene_name(k), pb_scene_description(k));
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--asset-check") == 0) return asset_check();
    if (argc >= 4 && strcmp(argv[1], "--render-test") == 0) {
        int w = 0, h = 0;
        if (argc == 5 && (strncmp(argv[4], "--size=", 7) != 0 || !parse_size(argv[4] + 7, &w, &h))) {
            fprintf(stderr, "kilix-pinball: bad option '%s'\n", argv[4]);
            return 2;
        }
        if (argc > 5) {
            usage(stderr);
            return 2;
        }
        return pb_scene_render(argv[3], argv[2], w, h, stderr) ? 0 : 1;
    }
    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--renderer=auto") == 0) {
            launch.renderer = PB_RENDERER_AUTO;
            launch.renderer_forced = true;
        } else if (strcmp(argv[i], "--renderer=gl") == 0) {
            launch.renderer = PB_RENDERER_GL;
            launch.renderer_forced = true;
        } else if (strcmp(argv[i], "--renderer=scalar") == 0) {
            launch.renderer = PB_RENDERER_SCALAR;
            launch.renderer_forced = true;
        } else if (strcmp(argv[i], "--balls=3") == 0) {
            launch.balls = 3;
        } else if (strcmp(argv[i], "--balls=5") == 0) {
            launch.balls = 5;
        } else {
            fprintf(stderr, "kilix-pinball: unknown option '%s'\n\n", argv[i]);
            usage(stderr);
            return 2;
        }
    }
    return pb_run(&launch);
}
