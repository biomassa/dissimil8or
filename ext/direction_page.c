#include "ext.h"

/* The Direction page, after EQ CV on Mutate: the channel's Reverse CV input
 * and mode, its loop's direction, the crossfade at a turn, and Scrub's CV
 * input and smoothing (direction.c). */

int sprintf(char *buffer, const char *format, ...);
char *ui_format_cv_input_selector(char *dest, const signed short *selector, s32 channel);

#define COLOR_GRAY          0x14a5u
#define ROW_DY              11
#define REVERSE_Y           13
#define LOOP_Y              39
#define XFADE_Y             65
#define SCRUB_Y             91
#define NOTE_Y              117
#define SMOOTH_COARSE       10     /* a push-turn moves Smooth 10 ms */
#define XFADE_COARSE        10     /* a push-turn moves Turn XFade 10 ms */
#define POPUP_DY            6
#define TEXT_BYTES          24u
#define INPUTS              (EQ_CV_SOURCE_MAX - EQ_CV_SOURCE_OFF) /* the last stored input */

enum { FIELD_REVERSE, FIELD_MODE, FIELD_LOOP, FIELD_XFADE, FIELD_SCRUB, FIELD_SMOOTH, FIELDS };
static const char *const mode_names[REVERSE_MODES] = {"Note", "Live"};
static const char *const loop_names[LOOP_DIRECTIONS] = {"Forward", "Backward", "Ping-Pong"};
static const char *const titles[FIELDS] = {"Reverse CV", "Reverse Mode", "Loop Direction", "Turn XFade", "Scrub CV", "Scrub Smooth"};
static const s32 rows[FIELDS] = {REVERSE_Y, REVERSE_Y, LOOP_Y, XFADE_Y, SCRUB_Y, SCRUB_Y};
static u32 mode_of(u32 c) { return direction_reverse_mode[c] < REVERSE_MODES ? direction_reverse_mode[c] : REVERSE_MODE_NOTE; }
static u32 own_revision;

static s32 clamp(s32 x, s32 low, s32 high) { return x < low ? low : x > high ? high : x; }
static u32 loop_of(u32 c) { return direction_loop[c] < LOOP_DIRECTIONS ? direction_loop[c] : LOOP_DIRECTION_FORWARD; }

static void heading(s32 x, s32 y, const char *line)
{
    ui_draw_proportional_text(UI_HEADING_FONT, x, y, line, COLOR_TEAL, COLOR_BLACK, 1, 0);
}
static void text(s32 x, s32 y, const char *line, u32 selected, u32 gray)
{
    ui_draw_proportional_text(UI_RENDER_DEFAULT_FONT_CONTEXT, x, y, line,
        selected ? COLOR_BLACK : gray ? COLOR_GRAY : COLOR_WHITE, selected ? COLOR_SELECTED : COLOR_BLACK, 1, 0);
}
static void value_text(char *out, u32 c, u32 f)
{
    if (f == FIELD_REVERSE || f == FIELD_SCRUB) {
        signed short selector = (signed short)((f == FIELD_REVERSE ? direction_reverse_input[c] : direction_scrub_input[c]) + EQ_CV_SOURCE_OFF);
        ui_format_cv_input_selector(out, &selector, (s32)c);
    }
    else if (f == FIELD_SMOOTH) {
        if (direction_scrub_smooth[c]) sprintf(out, "%d ms", direction_scrub_smooth[c]); else sprintf(out, "Off");
    } else if (f == FIELD_MODE) sprintf(out, "%s", mode_names[mode_of(c)]);
    else if (f == FIELD_LOOP) sprintf(out, "%s", loop_names[loop_of(c)]);
    else if (direction_turn_fade[c]) sprintf(out, "%d ms", direction_turn_fade[c]);
    else sprintf(out, "Off");
}

static void draw(u32 channel, u32 field, u32 editing)
{
    char line[TEXT_BYTES];
    u32 c = channel, locked = timelock_wanted(c) != 0, scrub = direction_scrub_input[c] != 0, gray = locked || scrub;
    heading(LEFT_X, REVERSE_Y, "REVERSE CV");
    value_text(line, c, FIELD_REVERSE);
    text(LEFT_X, REVERSE_Y + ROW_DY, line, field == FIELD_REVERSE, gray);
    value_text(line, c, FIELD_MODE);
    text(CV_COLUMN_X, REVERSE_Y + ROW_DY, line, field == FIELD_MODE, gray || !direction_reverse_input[c]);
    heading(LEFT_X, LOOP_Y, "LOOP DIRECTION");
    value_text(line, c, FIELD_LOOP);
    text(LEFT_X, LOOP_Y + ROW_DY, line, field == FIELD_LOOP, gray);
    heading(LEFT_X, XFADE_Y, "TURN XFADE");
    value_text(line, c, FIELD_XFADE);
    text(LEFT_X, XFADE_Y + ROW_DY, line, field == FIELD_XFADE, gray);
    heading(LEFT_X, SCRUB_Y, "SCRUB CV");
    value_text(line, c, FIELD_SCRUB);
    text(LEFT_X, SCRUB_Y + ROW_DY, line, field == FIELD_SCRUB, locked);
    value_text(line, c, FIELD_SMOOTH);
    text(CV_COLUMN_X, SCRUB_Y + ROW_DY, line, field == FIELD_SMOOTH, locked || !scrub);
    if (locked) text(LEFT_X, NOTE_Y, "Off: Time Lock on", 0, 1);
    if (editing && field < FIELDS) {
        value_text(line, c, field);
        ui_render_parameter_row(UI_PARAMETER_ROW_STYLE, 0, rows[field] + ROW_DY + POPUP_DY,
                                line, titles[field], "", 0, POPUP_BACKGROUND_FROM_STYLE, 0);
    }
}

static u32 revision(void)
{
    u32 c = panel_selected_channel();
    return ((((own_revision * 31 + direction_reverse_input[c]) * 31 + direction_loop[c]) * 31 + direction_turn_fade[c]) * 31
            + direction_reverse_mode[c]) * 31 + (u32)timelock_wanted(c) + direction_scrub_input[c] * 977u
           + direction_scrub_smooth[c] * 7919u;
}

static void step(u32 channel, u32 field, s32 delta)
{
    if (!delta) return;
    if (field == FIELD_REVERSE) direction_reverse_input[channel] = (u8)clamp((s32)direction_reverse_input[channel] + delta, 0, INPUTS);
    else if (field == FIELD_MODE) direction_reverse_mode[channel] = delta > 0 ? REVERSE_MODE_LIVE : REVERSE_MODE_NOTE;
    else if (field == FIELD_LOOP) direction_loop[channel] = (u8)clamp((s32)loop_of(channel) + (delta > 0 ? 1 : -1), 0, LOOP_DIRECTIONS - 1);
    else if (field == FIELD_XFADE)
        direction_turn_fade[channel] = (u8)clamp(panel_step(direction_turn_fade[channel], delta, XFADE_COARSE, 0), 0, TURN_FADE_MS_MAX);
    else if (field == FIELD_SCRUB) direction_scrub_input[channel] = (u8)clamp((s32)direction_scrub_input[channel] + delta, 0, INPUTS);
    else if (field == FIELD_SMOOTH)
        direction_scrub_smooth[channel] = (u8)clamp(panel_step(direction_scrub_smooth[channel], delta, SMOOTH_COARSE, 0), 0, SCRUB_SMOOTH_MS_MAX);
    else return;
    ++own_revision;
}

static s32 linear(s32 low, s32 high, u32 q16) { return low + (s32)((q16 * (u32)(high - low) + 0x8000u) >> 16); }
static void position(u32 channel, u32 field, u32 q16)
{
    if (field == FIELD_REVERSE) direction_reverse_input[channel] = (u8)linear(0, INPUTS, q16);
    else if (field == FIELD_MODE) direction_reverse_mode[channel] = q16 >= 0x8000u ? REVERSE_MODE_LIVE : REVERSE_MODE_NOTE;
    else if (field == FIELD_LOOP) direction_loop[channel] = (u8)linear(0, LOOP_DIRECTIONS - 1, q16);
    else if (field == FIELD_XFADE) direction_turn_fade[channel] = (u8)linear(0, TURN_FADE_MS_MAX, q16);
    else if (field == FIELD_SCRUB) direction_scrub_input[channel] = (u8)linear(0, INPUTS, q16);
    else if (field == FIELD_SMOOTH) direction_scrub_smooth[channel] = (u8)linear(0, SCRUB_SMOOTH_MS_MAX, q16);
    else return;
    ++own_revision;
}

/* Hold ENTER: the field back to its default (Off, Note, Forward). */
static u32 hold(u32 channel, u32 field)
{
    if (field == FIELD_REVERSE && direction_reverse_input[channel]) direction_reverse_input[channel] = 0;
    else if (field == FIELD_MODE && direction_reverse_mode[channel]) direction_reverse_mode[channel] = REVERSE_MODE_NOTE;
    else if (field == FIELD_LOOP && direction_loop[channel]) direction_loop[channel] = LOOP_DIRECTION_FORWARD;
    else if (field == FIELD_XFADE && direction_turn_fade[channel]) direction_turn_fade[channel] = 0;
    else if (field == FIELD_SCRUB && direction_scrub_input[channel]) direction_scrub_input[channel] = 0;
    else if (field == FIELD_SMOOTH && direction_scrub_smooth[channel]) direction_scrub_smooth[channel] = 0;
    else return 0;
    ++own_revision;
    return 1;
}
static void no_sample(u32 channel) { (void)channel; }

static const struct panel_page direction_page = {
    FIELDS, draw, step, position, revision, no_sample, 0, 0, hold, 0, 0, 0};

void direction_page_init(void) { patch_mutate_page = &direction_page; }
