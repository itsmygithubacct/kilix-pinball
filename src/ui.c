#include "pb_ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TXT_FONT SR_FONT_FIXED_8X16
#define COL_TEXT 0xf2e6d0u
#define COL_DIM 0x9a8a78u
#define COL_ACCENT 0xffa040u
#define COL_TEAL 0x52e0d0u
#define COL_GOLD 0xffd34au
#define COL_PANEL 0x15100cu
#define COL_EDGE 0x8a5a2eu

typedef struct ui_ctx {
    sr_canvas *c;
    int scale;      /* integer text scale */
    int line;       /* line height in pixels */
} ui_ctx;

static int text_w(const ui_ctx *u, const char *s)
{
    return sr_text_width_in(TXT_FONT, s, u->scale);
}

static void text(const ui_ctx *u, int x, int y, const char *s, uint32_t rgb, float alpha)
{
    sr_text_in(TXT_FONT, u->c, (float)(x + u->scale), (float)(y + u->scale), s, 0x000000u, alpha * 0.7f, u->scale);
    sr_text_in(TXT_FONT, u->c, (float)x, (float)y, s, rgb, alpha, u->scale);
}

static void text_center(const ui_ctx *u, int cx, int y, const char *s, uint32_t rgb, float alpha)
{
    text(u, cx - text_w(u, s) / 2, y, s, rgb, alpha);
}

static void text_right(const ui_ctx *u, int rx, int y, const char *s, uint32_t rgb, float alpha)
{
    text(u, rx - text_w(u, s), y, s, rgb, alpha);
}

static void panel(const ui_ctx *u, int x, int y, int w, int h, float alpha)
{
    float r = (float)(6 * u->scale);
    sr_fill_round_rect(u->c, (float)x, (float)y, (float)w, (float)h, r, COL_PANEL, alpha);
    sr_stroke_round_rect(u->c, (float)x, (float)y, (float)w, (float)h, r, (float)u->scale, COL_EDGE, 0.9f);
}

static void commas(uint64_t v, char *out, size_t size)
{
    char digits[32];
    int n = snprintf(digits, sizeof(digits), "%llu", (unsigned long long)v), i;
    size_t j = 0;
    for (i = 0; i < n && j + 2 < size; ++i) {
        if (i > 0 && (n - i) % 3 == 0) out[j++] = ',';
        out[j++] = digits[i];
    }
    out[j] = '\0';
}

void pb_ui_attract_lamps(double t, pb_lamp_view *v)
{
    unsigned i;
    memset(v, 0, sizeof(*v));
    for (i = 0; i < PB_LAMP_COUNT; ++i) {
        const pb_lamp_def *d = &pb_lamp_defs[i];
        double phase = fmod(t, 24.0) < 12.0
            ? sin(d->y * 0.018 - t * 4.0) + 0.5 * sin(d->x * 0.03 + t * 2.1)
            : sin(atan2(d->y - 640.0, d->x - 241.0) * 2.0 - t * 5.0) + 0.3;
        v->state[i] = phase > 0.35 ? PB_LAMP_ON : PB_LAMP_OFF;
        v->boost[i] = phase > 0.95 ? 0.6f : 0.0f;
    }
}

/* ---- side panels -------------------------------------------------------- */

static void draw_backglass(pb_renderer *R, const ui_ctx *u, int x, int y, int w)
{
    const pb_art *art = R->art;
    int h = w * 3 / 4;
    if (!art || !art->backglass.px || w < 40) return;
    if (!R->art_scaled.px || R->art_scaled_w != w || R->art_scaled_h != h) {
        sr_canvas_free(&R->art_scaled);
        pb_scale_canvas_area(&art->backglass, &R->art_scaled, w, h);
        R->art_scaled_w = w;
        R->art_scaled_h = h;
    }
    if (R->art_scaled.px) {
        sr_blit(u->c, &R->art_scaled, x, y);
        sr_stroke_round_rect(u->c, (float)x, (float)y, (float)w, (float)h, (float)(4 * u->scale),
                             (float)u->scale, COL_EDGE, 1.0f);
        if (w > text_w(u, "CLOCKWORK CAVERN") + 12)
            text_center(u, x + w / 2, y + h / 18, "CLOCKWORK CAVERN", 0xffdf9eu, 1);
    }
}

static void draw_scores_panel(const pb_app *app, const ui_ctx *u, int x, int y, int w, int h)
{
    const pb_game *g = &app->game;
    char line[64], s[32];
    unsigned i;
    int yy = y + u->line / 2;
    panel(u, x, y, w, h, 0.92f);
    if (app->screen != PB_SCREEN_GAME) {
        text_center(u, x + w / 2, yy, "HIGH SCORES", COL_ACCENT, 1.0f);
        yy += u->line + u->line / 3;
        for (i = 0; i < app->scores.count && i < 8u && yy + u->line < y + h; ++i) {
            commas(app->scores.entries[i].score, s, sizeof(s));
            snprintf(line, sizeof(line), "%u %s", i + 1u, app->scores.entries[i].name);
            text(u, x + u->line / 2, yy, line, i == 0 ? COL_GOLD : COL_TEXT, 1.0f);
            text_right(u, x + w - u->line / 2, yy, s, i == 0 ? COL_GOLD : COL_TEXT, 1.0f);
            yy += u->line;
        }
        return;
    }
    for (i = 0; i < g->player_count && yy + u->line < y + h; ++i) {
        bool up = i == g->current;
        commas(g->players[i].score, s, sizeof(s));
        snprintf(line, sizeof(line), "%sPLAYER %u", up ? "> " : "  ", i + 1u);
        text(u, x + u->line / 3, yy, line, up ? COL_ACCENT : COL_DIM, 1.0f);
        text_right(u, x + w - u->line / 2, yy, s, up ? COL_TEXT : COL_DIM, 1.0f);
        yy += u->line;
    }
    yy += u->line / 3;
    if (yy + u->line < y + h) {
        const pb_player *p = &g->players[g->current];
        snprintf(line, sizeof(line), "BALL %u OF %u", p->ball, g->config.balls_per_game);
        text(u, x + u->line / 2, yy, line, COL_TEXT, 1.0f);
        if (p->extra_balls) text_right(u, x + w - u->line / 2, yy, "SHOOT AGAIN", COL_GOLD, 1.0f);
        yy += u->line;
    }
    if (g->tilt_warnings && !g->tilted && yy + u->line < y + h) {
        snprintf(line, sizeof(line), "TILT WARNINGS %u/2", g->tilt_warnings);
        text(u, x + u->line / 2, yy, line, 0xff6040u, 1.0f);
    }
}

static void draw_controls_hint(const ui_ctx *u, int x, int y, int w, int h)
{
    static const char *const rows[][2] = {
        {"L-SHIFT / Z", "LEFT FLIPPER"}, {"R-SHIFT / /", "RIGHT FLIPPER"},
        {"SPACE (HOLD)", "PLUNGER"}, {"ENTER", "LAUNCH / START"}, {"A  D  W", "NUDGE"},
        {"ESC  H", "PAUSE  HELP"},
    };
    unsigned i;
    int yy = y + u->line / 2;
    panel(u, x, y, w, h, 0.85f);
    for (i = 0; i < sizeof(rows) / sizeof(rows[0]) && yy + u->line <= y + h; ++i) {
        text(u, x + u->line / 2, yy, rows[i][0], COL_ACCENT, 1.0f);
        text_right(u, x + w - u->line / 2, yy, rows[i][1], COL_DIM, 1.0f);
        yy += u->line;
    }
}

static void draw_goals(const pb_app *app, const ui_ctx *u, int x, int y, int w, int h)
{
    const pb_game *g = &app->game;
    const pb_player *p = &g->players[g->current];
    char line[64], goal[64];
    unsigned i;
    int yy = y + u->line / 2, pad = u->line / 2;
    panel(u, x, y, w, h, 0.9f);
    text(u, x + pad, yy, app->screen == PB_SCREEN_GAME ? "GOALS" : "HOW TO PLAY", COL_ACCENT, 1.0f);
    yy += u->line + u->line / 4;
    if (app->screen != PB_SCREEN_GAME) {
        static const char *const tips[] = {
            "K-I-L-I-X TARGETS", "  LIGHT A MISSION", "SCOOP STARTS IT",
            "3 DROP TARGETS", "  LIGHT A LOCK", "LOCK 3 IN THE CORE",
            "  FORGE MULTIBALL", "PAW LANES: BONUS X", "ALL 6 MISSIONS:", "  CORE OVERLOAD",
        };
        for (i = 0; i < sizeof(tips) / sizeof(tips[0]) && yy + u->line <= y + h; ++i) {
            text(u, x + pad, yy, tips[i], tips[i][0] == ' ' ? COL_DIM : COL_TEXT, 1.0f);
            yy += u->line;
        }
        return;
    }
    /* Current objective, wrapped onto two lines if needed. */
    pb_mission_goal_text(g, goal, sizeof(goal));
    {
        int max_chars = (w - 2 * pad) / (8 * u->scale);
        if ((int)strlen(goal) <= max_chars) {
            text(u, x + pad, yy, goal, COL_GOLD, 1.0f);
            yy += u->line;
        } else {
            int cut = max_chars;
            while (cut > 0 && goal[cut] != ' ') --cut;
            if (cut <= 0) cut = max_chars;
            snprintf(line, sizeof(line), "%.*s", cut, goal);
            text(u, x + pad, yy, line, COL_GOLD, 1.0f);
            yy += u->line;
            text(u, x + pad, yy, goal + cut + (goal[cut] == ' '), COL_GOLD, 1.0f);
            yy += u->line;
        }
    }
    yy += u->line / 4;
    for (i = 0; i < PB_MISSION_COUNT && yy + u->line <= y + h; ++i) {
        const char *mark = p->missions.done[i] ? "+" : (int)i == g->mission ? ">" :
                           (p->mission_lit && i == p->mission_select) ? "*" : "-";
        uint32_t col = p->missions.done[i] ? COL_TEAL : (int)i == g->mission ? COL_GOLD : COL_DIM;
        snprintf(line, sizeof(line), "%s %s", mark, pb_mission_name(i));
        text(u, x + pad, yy, line, col, 1.0f);
        yy += u->line;
    }
    yy += u->line / 4;
    if (yy + u->line <= y + h) {
        static const char letters[] = "KILIX";
        int lx = x + pad;
        text(u, lx, yy, "TARGETS", COL_DIM, 1.0f);
        lx = x + w - pad - 5 * 12 * u->scale;
        for (i = 0; i < 5; ++i) {
            char ch[2] = {letters[i], 0};
            text(u, lx + (int)i * 12 * u->scale, yy, ch, (p->kilix >> i) & 1u ? COL_TEAL : 0x3a3530u, 1.0f);
        }
        yy += u->line;
    }
    if (yy + u->line <= y + h) {
        int bx;
        text(u, x + pad, yy, "FORGE LOCKS", COL_DIM, 1.0f);
        bx = x + w - pad - 3 * 12 * u->scale;
        for (i = 0; i < 3; ++i) {
            float cx = (float)(bx + (int)i * 12 * u->scale + 4 * u->scale), cy = (float)(yy + 8 * u->scale);
            bool lit = i < p->locks || g->mode == PB_MODE_MULTIBALL;
            sr_fill_circle(u->c, cx, cy, (float)(4 * u->scale), lit ? 0xc58bffu : 0x2a2530u, 1.0f);
            if (!lit && i == p->locks && p->lock_lit && fmod(app->time, 0.6) < 0.3)
                sr_ring(u->c, cx, cy, (float)(4 * u->scale), (float)u->scale, 0xc58bffu, 1.0f);
        }
        yy += u->line;
    }
    if (yy + u->line <= y + h) {
        snprintf(line, sizeof(line), "BONUS X%u", p->bonus_mult);
        text(u, x + pad, yy, line, COL_TEXT, 1.0f);
        text_right(u, x + w - pad, yy, p->kickback_lit ? "KICKBACK" : "", 0x7dffb0u, 1.0f);
        yy += u->line;
    }
    if (g->ball_save_timer > 0.0 && yy + u->line <= y + h) {
        snprintf(line, sizeof(line), "BALL SAVE %.0f", ceil(g->ball_save_timer));
        text(u, x + pad, yy, line, 0xff7060u, fmod(app->time, 0.5) < 0.3 ? 1.0f : 0.6f);
    }
}

/* ---- overlays ----------------------------------------------------------- */

static void dim(sr_canvas *c, float alpha)
{
    sr_fill_rect(c, 0.0f, 0.0f, (float)c->w, (float)c->h, 0x000000u, alpha);
}

static void menu_list(const ui_ctx *u, int cx, int y, const char *const *rows, int count, int selected,
                      double time)
{
    int i;
    for (i = 0; i < count; ++i) {
        bool sel = i == selected;
        if (sel) {
            int w = text_w(u, rows[i]) + 4 * u->line;
            sr_fill_round_rect(u->c, (float)(cx - w / 2), (float)(y + i * u->line * 3 / 2 - u->line / 4),
                               (float)w, (float)(u->line + u->line / 2), (float)(4 * u->scale),
                               0x4a2a10u, 0.95f);
            text_center(u, cx, y + i * u->line * 3 / 2, rows[i], COL_GOLD, 1.0f);
            if (fmod(time, 0.8) < 0.55) {
                text(u, cx - w / 2 + u->line / 2, y + i * u->line * 3 / 2, ">", COL_ACCENT, 1.0f);
            }
        } else {
            text_center(u, cx, y + i * u->line * 3 / 2, rows[i], COL_TEXT, 0.9f);
        }
    }
}

static void draw_title_card(const pb_app *app, pb_renderer *R, const ui_ctx *outer)
{
    sr_canvas *c = outer->c;
    const pb_layout *L = &R->layout;
    char balls[32];
    const char *rows[PB_TITLE_ROWS];
    ui_ctx u = *outer;
    int w, h, x, y, cx;
    snprintf(balls, sizeof(balls), "BALLS PER GAME: %u", app->settings.balls);
    rows[PB_TITLE_START] = "START GAME";
    rows[PB_TITLE_BALLS] = balls;
    rows[PB_TITLE_SETTINGS] = "SETTINGS";
    rows[PB_TITLE_HELP] = "HOW TO PLAY";
    rows[PB_TITLE_SCORES] = "HIGH SCORES";
    rows[PB_TITLE_QUIT] = "QUIT";
    w = (int)L->table_w - 24;
    if (w > c->w - 8) w = c->w - 8;
    /* Shrink the text until the widest row fits the card. */
    while (u.scale > 1 && text_w(&u, "BALLS PER GAME: 3") + 4 * u.line > w) {
        --u.scale;
        u.line = 18 * u.scale;
    }
    h = u.line * (6 + PB_TITLE_ROWS * 3 / 2) + u.line;
    cx = (int)(L->table_x + L->table_w / 2);
    x = cx - w / 2;
    if (x < 4) x = 4;
    y = (int)(L->table_y + L->table_h * 0.30);
    if (y + h > c->h - 4) y = c->h - 4 - h;
    if (y < 4) y = 4;
    panel(&u, x, y, w, h, 0.9f);
    {
        int ty = y + u.line / 2;
        ui_ctx big = u;
        big.scale = u.scale * 2;
        while (big.scale > 1 && text_w(&big, "KILIX PINBALL") > w - u.line) --big.scale;
        text_center(&big, cx, ty, "KILIX PINBALL", COL_ACCENT, 1.0f);
        ty += 16 * big.scale + u.line / 4;
        text_center(&u, cx, ty, "~ CLOCKWORK CAVERN ~", COL_TEAL, 1.0f);
        ty += u.line * 2;
        menu_list(&u, cx, ty, rows, PB_TITLE_ROWS, app->menu_row, app->time);
        ty += PB_TITLE_ROWS * u.line * 3 / 2 + u.line / 2;
        text_center(&u, cx, ty, "PRESS ENTER TO PLAY", COL_DIM, fmod(app->time, 1.2) < 0.8 ? 1.0f : 0.5f);
    }
}

static const char *const help_titles[PB_HELP_PAGES] = {"CONTROLS", "RULES", "MISSIONS"};
static const char *const help_pages[PB_HELP_PAGES][14] = {
    {"LEFT FLIPPER    LEFT SHIFT, Z, LEFT ARROW",
     "RIGHT FLIPPER   RIGHT SHIFT, /, RIGHT ARROW",
     "PLUNGER         HOLD SPACE OR DOWN, RELEASE",
     "AUTO LAUNCH     ENTER",
     "NUDGE           A LEFT, D RIGHT, W UP",
     "START / PLAYER  ENTER OR 1 (UP TO 4 PLAYERS)",
     "PAUSE MENU      ESC OR P",
     "HELP / SETTINGS H / O    HIGH SCORES  S",
     "QUIT            Q",
     "MOUSE           LEFT/RIGHT BUTTON FLIPPERS",
     "                MIDDLE BUTTON PLUNGER",
     "GAMEPAD         SHOULDERS FLIP, A PLUNGE",
     "                X/Y NUDGE, START PAUSE", NULL},
    {"SKILL SHOT  PLUNGE INTO THE FLASHING PAW LANE",
     "PAW LANES   LIGHT ALL 3: BONUS MULTIPLIER UP",
     "            FLIPPERS ROTATE THE LIT LANES",
     "K-I-L-I-X   HIT ALL 5 TARGETS: LIGHT MISSION",
     "SCOOP       STARTS A LIT MISSION",
     "DROPS       KNOCK DOWN 3: LOCK IS LIT",
     "FORGE CORE  LOCK 3 BALLS: FORGE MULTIBALL",
     "MULTIBALL   RAMP AND ORBITS SCORE JACKPOTS,",
     "            THEN THE CORE: SUPER JACKPOT",
     "COMBOS      MAJOR SHOTS IN QUICK SUCCESSION",
     "INLANES     DOUBLE THE OPPOSITE MAJOR SHOT",
     "KICKBACK    LEFT OUTLANE; SPINNER RELIGHTS",
     "TILT        NUDGE GENTLY: 2 WARNINGS", NULL},
    {"BOILER BLAST     POP BUMPERS, LANES AND ORBITS",
     "GEAR GRINDER     RIP THE SPINNER",
     "RAMP RUN         MAKE THE FORGE RAMP",
     "ORBIT EXPRESS    LOOP EITHER ORBIT",
     "TARGET PRACTICE  DROPS AND STANDUPS",
     "LANTERN HUNT     SHOOT THE ROVING LIT SHOT",
     "",
     "PICK A MISSION WITH THE RIGHT FLIPPER",
     "WHILE THE BALL WAITS IN THE SHOOTER LANE.",
     "",
     "FINISH ALL 6 TO LIGHT CORE OVERLOAD:",
     "4-BALL WIZARD MODE AT THE SCOOP.",
     "EXTRA BALL: 3 AND 5 MISSIONS, 15 RAMPS", NULL},
};

static void draw_help(const pb_app *app, const ui_ctx *u)
{
    sr_canvas *c = u->c;
    int w = (int)fmin(c->w - 8, 50.0 * 8 * u->scale), h, x, y, i, yy;
    char foot[64];
    h = u->line * 18;
    if (h > c->h - 8) h = c->h - 8;
    x = (c->w - w) / 2;
    y = (c->h - h) / 2;
    panel(u, x, y, w, h, 0.96f);
    yy = y + u->line / 2;
    text_center(u, c->w / 2, yy, help_titles[app->help_page], COL_ACCENT, 1.0f);
    yy += u->line * 3 / 2;
    for (i = 0; help_pages[app->help_page][i] && yy + u->line < y + h - u->line; ++i) {
        text(u, x + u->line, yy, help_pages[app->help_page][i], COL_TEXT, 1.0f);
        yy += u->line;
    }
    snprintf(foot, sizeof(foot), "< PAGE %d/%d >   ESC BACK", app->help_page + 1, PB_HELP_PAGES);
    text_center(u, c->w / 2, y + h - u->line - u->line / 3, foot, COL_DIM, 1.0f);
}

static void draw_settings(const pb_app *app, const ui_ctx *u)
{
    static const char *const diff[] = {"EASY", "NORMAL", "HARD"};
    static const char *const tilt[] = {"FORGIVING", "NORMAL", "STRICT"};
    static const char *const rend[] = {"AUTO", "GPU WINDOW", "KITTY TERMINAL"};
    const pb_settings *s = &app->settings;
    sr_canvas *c = u->c;
    char rows[PB_SETTINGS_ROWS][48];
    const char *ptrs[PB_SETTINGS_ROWS];
    int w = (int)fmin(c->w - 8, 40.0 * 8 * u->scale), h = u->line * (4 + PB_SETTINGS_ROWS * 3 / 2) + u->line, x, y, i;
    snprintf(rows[PB_SET_BALLS], 48, "BALLS PER GAME   %u", s->balls);
    snprintf(rows[PB_SET_DIFFICULTY], 48, "DIFFICULTY   %s", diff[s->difficulty % 3u]);
    snprintf(rows[PB_SET_TILT], 48, "TILT   %s", tilt[s->tilt % 3u]);
    snprintf(rows[PB_SET_MASTER], 48, "MASTER VOLUME   %u", s->master);
    snprintf(rows[PB_SET_MUSIC], 48, "MUSIC   %u", s->music);
    snprintf(rows[PB_SET_SFX], 48, "SOUND EFFECTS   %u", s->sfx);
    snprintf(rows[PB_SET_RENDERER], 48, "RENDERER   %s", rend[s->renderer % 3u]);
    snprintf(rows[PB_SET_FLASH], 48, "FLASH AND SHAKE   %s", s->reduced_flash ? "REDUCED" : "FULL");
    snprintf(rows[PB_SET_BACK], 48, "BACK");
    for (i = 0; i < PB_SETTINGS_ROWS; ++i) ptrs[i] = rows[i];
    if (h > c->h - 8) h = c->h - 8;
    x = (c->w - w) / 2;
    y = (c->h - h) / 2;
    panel(u, x, y, w, h, 0.96f);
    text_center(u, c->w / 2, y + u->line / 2, "SETTINGS", COL_ACCENT, 1.0f);
    menu_list(u, c->w / 2, y + u->line * 2, ptrs, PB_SETTINGS_ROWS, app->menu_row, app->time);
    text_center(u, c->w / 2, y + h - u->line - u->line / 3,
                app->menu_row == PB_SET_RENDERER ? "RENDERER APPLIES NEXT LAUNCH" : "LEFT/RIGHT CHANGE  ESC BACK",
                COL_DIM, 1.0f);
}

static void draw_pause(const pb_app *app, const ui_ctx *u)
{
    static const char *const rows[PB_PAUSE_ROWS] = {"RESUME", "SETTINGS", "HOW TO PLAY", "END GAME", "QUIT"};
    sr_canvas *c = u->c;
    int w = (int)fmin(c->w - 8, 26.0 * 8 * u->scale), h = u->line * (3 + PB_PAUSE_ROWS * 3 / 2) + u->line;
    int x = (c->w - w) / 2, y = (c->h - h) / 2;
    panel(u, x, y, w, h, 0.96f);
    text_center(u, c->w / 2, y + u->line / 2, "PAUSED", COL_ACCENT, 1.0f);
    menu_list(u, c->w / 2, y + u->line * 2, rows, PB_PAUSE_ROWS, app->menu_row, app->time);
}

static void draw_confirm(const pb_app *app, const ui_ctx *u)
{
    static const char *const rows[2] = {"KEEP PLAYING", "QUIT"};
    sr_canvas *c = u->c;
    int w = (int)fmin(c->w - 8, 26.0 * 8 * u->scale), h = u->line * 6;
    int x = (c->w - w) / 2, y = (c->h - h) / 2;
    panel(u, x, y, w, h, 0.97f);
    text_center(u, c->w / 2, y + u->line / 2, "QUIT KILIX PINBALL?", COL_ACCENT, 1.0f);
    menu_list(u, c->w / 2, y + u->line * 2, rows, 2, app->menu_row, app->time);
}

static void draw_scores(const pb_app *app, const ui_ctx *u)
{
    sr_canvas *c = u->c;
    int w = (int)fmin(c->w - 8, 30.0 * 8 * u->scale), h = u->line * 13, x, y, yy;
    unsigned i;
    if (h > c->h - 8) h = c->h - 8;
    x = (c->w - w) / 2;
    y = (c->h - h) / 2;
    panel(u, x, y, w, h, 0.96f);
    yy = y + u->line / 2;
    text_center(u, c->w / 2, yy, "HIGH SCORES", COL_ACCENT, 1.0f);
    yy += u->line * 3 / 2;
    for (i = 0; i < app->scores.count && yy + u->line < y + h - u->line; ++i) {
        char line[32], s[32];
        commas(app->scores.entries[i].score, s, sizeof(s));
        snprintf(line, sizeof(line), "%2u. %s", i + 1u, app->scores.entries[i].name);
        text(u, x + u->line, yy, line, i == 0 ? COL_GOLD : COL_TEXT, 1.0f);
        text_right(u, x + w - u->line, yy, s, i == 0 ? COL_GOLD : COL_TEXT, 1.0f);
        yy += u->line;
    }
    text_center(u, c->w / 2, y + h - u->line - u->line / 3, "ESC BACK", COL_DIM, 1.0f);
}

static void draw_initials_card(const pb_app *app, pb_renderer *R, const ui_ctx *outer)
{
    ui_ctx fit = *outer;
    const ui_ctx *u = outer;
    sr_canvas *c = outer->c;
    const pb_layout *L = &R->layout;
    int w = (int)fmin(fmin(c->w - 8, 32.0 * 8 * u->scale), L->table_w - 24), h = u->line * 9;
    int cx = (int)(L->table_x + L->table_w / 2), x = cx - w / 2, y = (int)(L->table_y + L->table_h * 0.35);
    char line[48], s[32];
    unsigned i;
    ui_ctx big;
    while (fit.scale > 1 && text_w(&fit, "FLIPPERS CHOOSE  ENTER NEXT") + fit.line > w) {
        --fit.scale;
        fit.line = 18 * fit.scale;
    }
    big = *u;
    if (x < 4) x = 4;
    panel(u, x, y, w, h, 0.95f);
    commas(app->last_game.players[app->initials_player].score, s, sizeof(s));
    snprintf(line, sizeof(line), "PLAYER %u: NEW HIGH SCORE", app->initials_player + 1u);
    if (text_w(u, line) + u->line > w) snprintf(line, sizeof(line), "HIGH SCORE!");
    text_center(u, x + w / 2, y + u->line / 2, line, COL_ACCENT, 1.0f);
    text_center(u, x + w / 2, y + u->line * 3 / 2 + u->line / 4, s, COL_GOLD, 1.0f);
    big.scale = u->scale * 2;
    for (i = 0; i < app->initials.length; ++i) {
        char ch[2] = {app->initials.text[i] ? app->initials.text[i] : '_', 0};
        int gx = x + w / 2 - (int)app->initials.length * 12 * big.scale / 2 + (int)i * 12 * big.scale;
        bool cur = i == app->initials.cursor;
        text(&big, gx, y + u->line * 3, ch, cur ? COL_GOLD : COL_TEXT, cur && fmod(app->time, 0.5) < 0.2 ? 0.4f : 1.0f);
        if (cur) sr_fill_rect(c, (float)gx, (float)(y + u->line * 3 + 17 * big.scale), (float)(8 * big.scale),
                              (float)big.scale, COL_GOLD, 1.0f);
    }
    text_center(&fit, x + w / 2, y + h - fit.line * 2 - fit.line / 2, "FLIPPERS CHOOSE  ENTER NEXT", COL_DIM, 1.0f);
    text_center(&fit, x + w / 2, y + h - fit.line - fit.line / 2, "OR TYPE YOUR INITIALS", COL_DIM, 1.0f);
}

/* ---- frame -------------------------------------------------------------- */

void pb_ui_render(pb_app *app, pb_renderer *R, sr_canvas *c)
{
    pb_lamp_view lamps;
    pb_playfield_view view;
    const pb_layout *L;
    ui_ctx u;
    const pb_game *g = &app->game;
    double fx = app->settings.reduced_flash ? 0.35 : 1.0;

    if (!pb_renderer_resize(R, c->w, c->h)) return;
    L = &R->layout;
    if (app->screen == PB_SCREEN_ATTRACT || app->screen == PB_SCREEN_INITIALS)
        pb_ui_attract_lamps(app->time, &lamps);
    else
        pb_game_lamps(g, &lamps);
    memset(&view, 0, sizeof(view));
    view.world = &g->world;
    view.lamps = &lamps;
    view.time = app->time;
    if (app->screen == PB_SCREEN_GAME && app->overlay == PB_OVERLAY_NONE) {
        double s = g->shake * fx * L->scale * 0.6;
        view.shake_x = s * sin(app->time * 83.0) + g->world.nudge_x * L->scale;
        view.shake_y = s * cos(app->time * 71.0) + g->world.nudge_y * L->scale;
        view.flash = (float)(g->flash * fx);
        view.flash_color = g->flash_color;
    }
    view.gi_on = !g->tilted;
    view.attract = app->screen != PB_SCREEN_GAME;
    pb_render_playfield(R, c, &view);

    u.c = c;
    u.scale = c->h >= 1500 ? 3 : c->h >= 860 ? 2 : 1;
    if (!L->portrait && L->right_w < 24 * 8 * u.scale && u.scale > 1) --u.scale;
    u.line = 18 * u.scale;

    /* DMD */
    if (app->screen == PB_SCREEN_INITIALS) {
        pb_dmd_initials(&app->dmd, &app->initials, app->last_game.players[app->initials_player].score,
                        (unsigned)app->initials_rank, app->initials_player, app->time);
    } else if (app->screen == PB_SCREEN_ATTRACT) {
        pb_dmd_attract(&app->dmd, app->attract_page, app->attract_time, app->art, &app->scores,
                       app->last_game.player_count ? &app->last_game : NULL);
    } else {
        pb_dmd_game(&app->dmd, g, app->art, app->time);
    }
    int glass_h = L->portrait ? 0 : L->dmd_w * 3 / 4;
    sr_fill_round_rect(c, (float)(L->dmd_x - 5), (float)(L->dmd_y - glass_h - 5),
                       (float)(L->dmd_w + 10), (float)(glass_h + L->dmd_h + 10),
                       5, 0x8e7857u, 1);
    if (!L->portrait)
        draw_backglass(R, &u, L->dmd_x, L->dmd_y - glass_h, L->dmd_w);
    pb_dmd_draw(c, &app->dmd, L->dmd_x, L->dmd_y, L->dmd_w, L->dmd_h, PB_DMD_COLOR);

    if (!L->portrait) {
        int gap = u.line / 2, y = L->dmd_y + L->dmd_h + gap + 5;
        int score_h = L->left_y + L->left_h - y;
        int hints = u.line * 7;
        if (score_h >= u.line * 3)
            draw_scores_panel(app, &u, L->left_x, y, L->left_w, score_h);
        if (L->right_h < hints + gap + u.line * 5) hints = 0;
        if (L->right_h - hints - gap >= u.line * 4)
            draw_goals(app, &u, L->right_x, L->right_y, L->right_w, L->right_h - hints - gap);
        if (hints) draw_controls_hint(&u, L->right_x, L->right_y + L->right_h - hints, L->right_w, hints);
    } else if (L->left_w >= 15 * 8 * u.scale && app->screen == PB_SCREEN_GAME) {
        draw_goals(app, &u, 2, L->left_y, L->left_w - 2, L->left_h / 2);
    }

    if (app->screen == PB_SCREEN_ATTRACT && app->overlay == PB_OVERLAY_NONE) draw_title_card(app, R, &u);
    if (app->screen == PB_SCREEN_INITIALS) draw_initials_card(app, R, &u);
    switch (app->overlay) {
    case PB_OVERLAY_PAUSE: dim(c, 0.45f); draw_pause(app, &u); break;
    case PB_OVERLAY_HELP: dim(c, 0.55f); draw_help(app, &u); break;
    case PB_OVERLAY_SETTINGS: dim(c, 0.55f); draw_settings(app, &u); break;
    case PB_OVERLAY_SCORES: dim(c, 0.55f); draw_scores(app, &u); break;
    case PB_OVERLAY_CONFIRM_QUIT: dim(c, 0.55f); draw_confirm(app, &u); break;
    default: break;
    }
}
