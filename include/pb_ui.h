#ifndef PB_UI_H
#define PB_UI_H

#include "pb_app.h"

enum { PB_TITLE_START = 0, PB_TITLE_BALLS, PB_TITLE_SETTINGS, PB_TITLE_HELP, PB_TITLE_SCORES,
       PB_TITLE_QUIT, PB_TITLE_ROWS };
enum { PB_PAUSE_RESUME = 0, PB_PAUSE_SETTINGS, PB_PAUSE_HELP, PB_PAUSE_END, PB_PAUSE_QUIT,
       PB_PAUSE_ROWS };
enum { PB_SET_BALLS = 0, PB_SET_DIFFICULTY, PB_SET_TILT, PB_SET_MASTER, PB_SET_MUSIC, PB_SET_SFX,
       PB_SET_RENDERER, PB_SET_FLASH, PB_SET_BACK, PB_SETTINGS_ROWS };
#define PB_HELP_PAGES 3

#define PB_DMD_COLOR 0xff8c2au

void pb_ui_render(pb_app *app, pb_renderer *renderer, sr_canvas *canvas);
/* Lamp pattern used while the attract demo runs. */
void pb_ui_attract_lamps(double time, pb_lamp_view *view);

#endif
