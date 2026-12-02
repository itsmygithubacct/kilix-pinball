#ifndef PB_SCENES_H
#define PB_SCENES_H

#include <stdbool.h>
#include <stdio.h>

/* Deterministic screens for --render-test: name, default size, setup. */
unsigned pb_scene_count(void);
const char *pb_scene_name(unsigned index);
const char *pb_scene_description(unsigned index);
/* Renders scene to a PNG (or PPM when the path ends in .ppm). */
bool pb_scene_render(const char *scene, const char *output, int width, int height, FILE *log);

#endif
