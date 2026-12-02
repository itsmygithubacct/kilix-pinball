#ifndef PB_TABLE_H_INCLUDED
#define PB_TABLE_H_INCLUDED

#include "pb_physics.h"

#include <stdint.h>

#define PB_TABLE_CENTER_X 241.0
#define PB_RAMP_HALF_WIDTH 22.0

void pb_table_build(pb_world *world);

typedef enum pb_lamp {
    PB_LAMP_LANE_0 = 0, PB_LAMP_LANE_1, PB_LAMP_LANE_2,
    PB_LAMP_KILIX_0, PB_LAMP_KILIX_1, PB_LAMP_KILIX_2, PB_LAMP_KILIX_3, PB_LAMP_KILIX_4,
    PB_LAMP_LOCK_0, PB_LAMP_LOCK_1, PB_LAMP_LOCK_2,
    PB_LAMP_CORE,
    PB_LAMP_RAMP, PB_LAMP_RAMP_JACKPOT,
    PB_LAMP_ORBIT_L, PB_LAMP_ORBIT_L_JACKPOT,
    PB_LAMP_ORBIT_R, PB_LAMP_ORBIT_R_JACKPOT,
    PB_LAMP_SCOOP, PB_LAMP_EXTRA_BALL,
    PB_LAMP_MISSION_0, PB_LAMP_MISSION_1, PB_LAMP_MISSION_2,
    PB_LAMP_MISSION_3, PB_LAMP_MISSION_4, PB_LAMP_MISSION_5,
    PB_LAMP_WIZARD,
    PB_LAMP_SHOOT_AGAIN,
    PB_LAMP_KICKBACK,
    PB_LAMP_MULT_2, PB_LAMP_MULT_4, PB_LAMP_MULT_6, PB_LAMP_MULT_8, PB_LAMP_MULT_10,
    PB_LAMP_INLANE_L, PB_LAMP_INLANE_R, PB_LAMP_OUTLANE_L, PB_LAMP_OUTLANE_R,
    PB_LAMP_SPINNER,
    PB_LAMP_COUNT
} pb_lamp;

typedef enum pb_lamp_shape {
    PB_LAMP_SHAPE_ROUND = 0,
    PB_LAMP_SHAPE_ARROW,     /* points along angle */
    PB_LAMP_SHAPE_LETTER,    /* label is a single glyph */
    PB_LAMP_SHAPE_TRIANGLE,
    PB_LAMP_SHAPE_STAR
} pb_lamp_shape;

typedef enum pb_lamp_state {
    PB_LAMP_OFF = 0, PB_LAMP_ON, PB_LAMP_BLINK, PB_LAMP_FAST
} pb_lamp_state;

typedef struct pb_lamp_def {
    double x, y;
    double size;     /* radius, mm */
    double angle;    /* arrows: direction, radians */
    uint32_t color;  /* 0xRRGGBB when lit */
    uint8_t shape;
    char label[4];
} pb_lamp_def;

extern const pb_lamp_def pb_lamp_defs[PB_LAMP_COUNT];

#endif
