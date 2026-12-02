#include "pb_render.h"
#include "kilix_game_test.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    static pb_world w; pb_art art; pb_renderer R; sr_canvas c = {0}; pb_lamp_view lamps = {0};
    pb_playfield_view v = {0}; int width = 1600, height = 1000;
    if (argc < 2) return 2;
    if (argc >= 4) { width = atoi(argv[2]); height = atoi(argv[3]); }
    pb_world_init(&w, NULL);
    pb_art_load(&art);
    pb_renderer_init(&R, &art);
    pb_renderer_resize(&R, width, height);
    sr_canvas_init(&c, width, height);
    for (int i = 0; i < PB_LAMP_COUNT; ++i) lamps.state[i] = (i % 3) ? PB_LAMP_ON : PB_LAMP_OFF;
    pb_world_add_ball(&w, w.shooter_rest, kilix_v2(0, 0));
    pb_world_add_ball(&w, kilix_v2(240, 700), kilix_v2(0, 0));
    int b = pb_world_add_ball(&w, kilix_v2(80, 400), kilix_v2(0, 0)); w.balls[b].layer = PB_LAYER_RAMP;
    w.flippers[1].angle = w.flippers[1].up_angle;
    v.world = &w; v.lamps = &lamps; v.gi_on = true; v.time = 0.1;
    pb_render_playfield(&R, &c, &v);
    sr_write_ppm(&c, argv[1]);
    printf("colliders=%u triggers=%u art loaded=%u missing=%u\n", w.collider_count, w.trigger_count, art.loaded, art.missing);
    return 0;
}
