#include "ext.h"

/* The pages after EQ CV on Mutate (direction.c):
 * - Direction: the channel's Reverse CV input and mode, its loop's direction
 *   and the crossfade at a turn;
 * - Scrub: the CV input that sets the playhead, its smoothing, Offset and
 *   Scale, and the incoming CV with where it lands.
 * A Scrub channel ignores the Direction page, and Time Lock the Scrub page:
 * they gray. */

int sprintf(char *buffer, const char *format, ...);
char *ui_format_cv_input_selector(char *dest, const signed short *selector, s32 channel);

#define COLOR_GRAY          0x14a5u
#define ROW_DY              11
#define ROW_1_Y             13
#define ROW_2_Y             39
#define ROW_3_Y             65
#define NOTE_Y              91
#define XFADE_COARSE        10     /* a push-turn moves Turn XFade 10 ms */
#define SMOOTH_COARSE       10     /* and Smooth 10 ms */
#define OFFSET_COARSE       10     /* and Offset 1% */
#define SCALE_COARSE        10     /* and Scale 10% */
#define HUNDREDTHS          100
#define POPUP_DY            6
#define TEXT_BYTES          24u
#define INPUTS              (EQ_CV_SOURCE_MAX - EQ_CV_SOURCE_OFF) /* the last stored input */

static u32 own_revision;
static s32 clamp(s32 x, s32 low, s32 high) { return x < low ? low : x > high ? high : x; }
static s32 linear(s32 low, s32 high, u32 q16) { return low + (s32)((q16 * (u32)(high - low) + 0x8000u) >> 16); }
static void heading(s32 x, s32 y, const char *line)
{
    ui_draw_proportional_text(UI_HEADING_FONT, x, y, line, COLOR_TEAL, COLOR_BLACK, 1, 0);
}
static void text(s32 x, s32 y, const char *line, u32 selected, u32 gray)
{
    ui_draw_proportional_text(UI_RENDER_DEFAULT_FONT_CONTEXT, x, y, line,
        selected ? COLOR_BLACK : gray ? COLOR_GRAY : COLOR_WHITE, selected ? COLOR_SELECTED : COLOR_BLACK, 1, 0);
}
static void popup(s32 row_y, const char *line, const char *title)
{
    ui_render_parameter_row(UI_PARAMETER_ROW_STYLE, 0, row_y + ROW_DY + POPUP_DY, line, title, "", 0, POPUP_BACKGROUND_FROM_STYLE, 0);
}
static void input_text(char *out, u32 c, u8 stored)
{
    signed short selector = (signed short)(stored + EQ_CV_SOURCE_OFF);
    ui_format_cv_input_selector(out, &selector, (s32)c);
}
static void ms_text(char *out, u32 ms) { if (ms) sprintf(out, "%d ms", ms); else sprintf(out, "Off"); }
static void no_sample(u32 channel) { (void)channel; }

/* ---- Direction ---- */

enum { D_REVERSE, D_MODE, D_LOOP, D_XFADE, D_FIELDS };
static const char *const mode_names[REVERSE_MODES] = {"Note", "Live"};
static const char *const loop_names[LOOP_DIRECTIONS] = {"Forward", "Backward", "Ping-Pong"};
static const char *const d_titles[D_FIELDS] = {"Reverse CV", "Reverse Mode", "Loop Direction", "Turn XFade"};
static const s32 d_rows[D_FIELDS] = {ROW_1_Y, ROW_1_Y, ROW_2_Y, ROW_3_Y};
static u32 mode_of(u32 c) { return direction_reverse_mode[c] < REVERSE_MODES ? direction_reverse_mode[c] : REVERSE_MODE_NOTE; }
static u32 loop_of(u32 c) { return direction_loop[c] < LOOP_DIRECTIONS ? direction_loop[c] : LOOP_DIRECTION_FORWARD; }

static void d_value(char *out, u32 c, u32 f)
{
    if (f == D_REVERSE) input_text(out, c, direction_reverse_input[c]);
    else if (f == D_MODE) sprintf(out, "%s", mode_names[mode_of(c)]);
    else if (f == D_LOOP) sprintf(out, "%s", loop_names[loop_of(c)]);
    else ms_text(out, direction_turn_fade[c]);
}

static void d_draw(u32 channel, u32 field, u32 editing)
{
    char line[TEXT_BYTES];
    /* With Time Lock on everything here applies; with Scrub, nothing. */
    u32 c = channel, scrub = direction_scrub_input[c] != 0 && !timelock_wanted(c);
    heading(LEFT_X, ROW_1_Y, "REVERSE CV");
    d_value(line, c, D_REVERSE);
    text(LEFT_X, ROW_1_Y + ROW_DY, line, field == D_REVERSE, scrub);
    d_value(line, c, D_MODE);
    text(CV_COLUMN_X, ROW_1_Y + ROW_DY, line, field == D_MODE, scrub || !direction_reverse_input[c]);
    heading(LEFT_X, ROW_2_Y, "LOOP DIRECTION");
    d_value(line, c, D_LOOP);
    text(LEFT_X, ROW_2_Y + ROW_DY, line, field == D_LOOP, scrub);
    heading(LEFT_X, ROW_3_Y, "TURN XFADE");
    d_value(line, c, D_XFADE);
    text(LEFT_X, ROW_3_Y + ROW_DY, line, field == D_XFADE, scrub);
    if (scrub) text(LEFT_X, NOTE_Y, "Off: Scrub on", 0, 1);
    if (editing && field < D_FIELDS) { d_value(line, c, field); popup(d_rows[field], line, d_titles[field]); }
}

static u32 revision(void)
{
    u32 c = panel_selected_channel(), sum = own_revision;
    const u8 *b[] = {&direction_reverse_input[c], &direction_reverse_mode[c], &direction_loop[c], &direction_turn_fade[c],
                     &direction_scrub_input[c], &direction_scrub_smooth[c]};
    for (u32 i = 0; i < sizeof(b) / sizeof(b[0]); ++i) sum = sum * 31 + *b[i];
    sum = sum * 31 + (u32)(u16)direction_scrub_offset[c];
    sum = sum * 31 + (u32)(u16)direction_scrub_scale[c];
    return sum * 31 + (u32)timelock_wanted(c);
}

static void d_step(u32 channel, u32 field, s32 delta)
{
    if (!delta) return;
    if (field == D_REVERSE) direction_reverse_input[channel] = (u8)clamp((s32)direction_reverse_input[channel] + delta, 0, INPUTS);
    else if (field == D_MODE) direction_reverse_mode[channel] = delta > 0 ? REVERSE_MODE_LIVE : REVERSE_MODE_NOTE;
    else if (field == D_LOOP) direction_loop[channel] = (u8)clamp((s32)loop_of(channel) + (delta > 0 ? 1 : -1), 0, LOOP_DIRECTIONS - 1);
    else if (field == D_XFADE)
        direction_turn_fade[channel] = (u8)clamp(panel_step(direction_turn_fade[channel], delta, XFADE_COARSE, 0), 0, TURN_FADE_MS_MAX);
    else return;
    ++own_revision;
}

static void d_position(u32 channel, u32 field, u32 q16)
{
    if (field == D_REVERSE) direction_reverse_input[channel] = (u8)linear(0, INPUTS, q16);
    else if (field == D_MODE) direction_reverse_mode[channel] = q16 >= 0x8000u ? REVERSE_MODE_LIVE : REVERSE_MODE_NOTE;
    else if (field == D_LOOP) direction_loop[channel] = (u8)linear(0, LOOP_DIRECTIONS - 1, q16);
    else if (field == D_XFADE) direction_turn_fade[channel] = (u8)linear(0, TURN_FADE_MS_MAX, q16);
    else return;
    ++own_revision;
}

/* Hold ENTER: the field back to its default (Off, Note, Forward). */
static u32 d_hold(u32 channel, u32 field)
{
    if (field == D_REVERSE && direction_reverse_input[channel]) direction_reverse_input[channel] = 0;
    else if (field == D_MODE && direction_reverse_mode[channel]) direction_reverse_mode[channel] = REVERSE_MODE_NOTE;
    else if (field == D_LOOP && direction_loop[channel]) direction_loop[channel] = LOOP_DIRECTION_FORWARD;
    else if (field == D_XFADE && direction_turn_fade[channel]) direction_turn_fade[channel] = 0;
    else return 0;
    ++own_revision;
    return 1;
}

/* ---- Scrub ---- */

enum { S_INPUT, S_SMOOTH, S_OFFSET, S_SCALE, S_FIELDS };
static const char *const s_titles[S_FIELDS] = {"Scrub CV", "Scrub Smooth", "Scrub Offset", "Scrub Scale"};
static const s32 s_rows[S_FIELDS] = {ROW_1_Y, ROW_1_Y, ROW_2_Y, ROW_2_Y};
static s32 scale_of(u32 c) { return direction_scrub_scale[c] + SCRUB_SCALE_DEFAULT; }
static s32 offset_of(u32 c) { return direction_scrub_offset[c] + SCRUB_OFFSET_DEFAULT; }

static void s_value(char *out, u32 c, u32 f)
{
    if (f == S_INPUT) input_text(out, c, direction_scrub_input[c]);
    else if (f == S_SMOOTH) ms_text(out, direction_scrub_smooth[c]);
    else if (f == S_OFFSET) {
        s32 o = offset_of(c), m = o < 0 ? -o : o;
        sprintf(out, "%c%d.%d%%", o < 0 ? '-' : '+', m / 10, m % 10);
    } else sprintf(out, "%c%d%%", scale_of(c) < 0 ? '-' : '+', scale_of(c) < 0 ? -scale_of(c) : scale_of(c));
}

/* The incoming CV in volts, and where it sends the voice: a bar of the zone
 * (Sample Start to Sample End) with a marker. */
#define BAR_Y               (ROW_3_Y + ROW_DY + 3)
#define BAR_WIDTH           (OLED_SIDE - 2 * LEFT_X)
#define BAR_HEIGHT          7
#define MARKER_WIDTH        3
#define COLOR_FRAME         0x18c6u
static void live_draw(u32 c, u32 off)
{
    char line[TEXT_BYTES];
    s32 cv; u32 at;
    direction_scrub_shown(c, &cv, &at);
    s32 cv100 = cv * 500 / EQ_CV_COUNTS_FULL, m = cv100 < 0 ? -cv100 : cv100;
    heading(LEFT_X, ROW_3_Y, "IN");
    if (off) sprintf(line, "--"); else sprintf(line, "%c%d.%02d V", cv100 < 0 ? '-' : '+', m / HUNDREDTHS, m % HUNDREDTHS);
    text(LEFT_X + 20, ROW_3_Y, line, 0, off);
    oled_shadow_fill_rect(LEFT_X, BAR_Y, BAR_WIDTH, BAR_HEIGHT, COLOR_FRAME);
    oled_shadow_fill_rect(LEFT_X + 1, BAR_Y + 1, BAR_WIDTH - 2, BAR_HEIGHT - 2, COLOR_BLACK);
    if (off) return;
    u32 x = LEFT_X + 1 + (u32)(((u64)at * (BAR_WIDTH - 2 - MARKER_WIDTH)) >> 32);
    oled_shadow_fill_rect(x, BAR_Y + 1, MARKER_WIDTH, BAR_HEIGHT - 2, COLOR_WHITE);
}

static void s_draw(u32 channel, u32 field, u32 editing)
{
    char line[TEXT_BYTES];
    u32 c = channel, locked = timelock_wanted(c) != 0, off = locked || !direction_scrub_input[c];
    heading(LEFT_X, ROW_1_Y, "SCRUB CV");
    heading(CV_COLUMN_X, ROW_1_Y, "SMOOTH");
    s_value(line, c, S_INPUT);
    text(LEFT_X, ROW_1_Y + ROW_DY, line, field == S_INPUT, locked);
    s_value(line, c, S_SMOOTH);
    text(CV_COLUMN_X, ROW_1_Y + ROW_DY, line, field == S_SMOOTH, off);
    heading(LEFT_X, ROW_2_Y, "OFFSET");
    heading(CV_COLUMN_X, ROW_2_Y, "SCALE");
    s_value(line, c, S_OFFSET);
    text(LEFT_X, ROW_2_Y + ROW_DY, line, field == S_OFFSET, off);
    s_value(line, c, S_SCALE);
    text(CV_COLUMN_X, ROW_2_Y + ROW_DY, line, field == S_SCALE, off);
    live_draw(c, off);
    if (locked) text(LEFT_X, NOTE_Y + ROW_DY, "Off: Time Lock on", 0, 1);
    if (editing && field < S_FIELDS) { s_value(line, c, field); popup(s_rows[field], line, s_titles[field]); }
}

/* The page redraws as the CV moves, at most about 25 times a second as the
 * EQ graph does (CURVE_REFRESH_TICKS): about a hundredth of a volt or of
 * the bar. */
#define LIVE_REFRESH_TICKS  40u
static u32 s_revision(void)
{
    static u32 at_tick, live;
    u32 now = REG32(TICKS);
    if ((u32)(now - at_tick) >= LIVE_REFRESH_TICKS) {
        at_tick = now;
        s32 cv; u32 at;
        direction_scrub_shown(panel_selected_channel(), &cv, &at);
        live = (u32)(cv >> 6) * 31 + (at >> 25);
    }
    return revision() * 31 + live;
}

static void s_step(u32 channel, u32 field, s32 delta)
{
    if (!delta) return;
    if (field == S_INPUT) direction_scrub_input[channel] = (u8)clamp((s32)direction_scrub_input[channel] + delta, 0, INPUTS);
    else if (field == S_SMOOTH)
        direction_scrub_smooth[channel] = (u8)clamp(panel_step(direction_scrub_smooth[channel], delta, SMOOTH_COARSE, 0), 0, SCRUB_SMOOTH_MS_MAX);
    else if (field == S_OFFSET)
        direction_scrub_offset[channel] = (s16)(clamp(panel_step(offset_of(channel), delta, OFFSET_COARSE, 0), -SCRUB_OFFSET_MAX, SCRUB_OFFSET_MAX) - SCRUB_OFFSET_DEFAULT);
    else if (field == S_SCALE)
        direction_scrub_scale[channel] = (s16)(clamp(panel_step(scale_of(channel), delta, SCALE_COARSE, 0), -SCRUB_SCALE_MAX, SCRUB_SCALE_MAX) - SCRUB_SCALE_DEFAULT);
    else return;
    ++own_revision;
}

static void s_position(u32 channel, u32 field, u32 q16)
{
    if (field == S_INPUT) direction_scrub_input[channel] = (u8)linear(0, INPUTS, q16);
    else if (field == S_SMOOTH) direction_scrub_smooth[channel] = (u8)linear(0, SCRUB_SMOOTH_MS_MAX, q16);
    else if (field == S_OFFSET) direction_scrub_offset[channel] = (s16)(linear(-SCRUB_OFFSET_MAX, SCRUB_OFFSET_MAX, q16) - SCRUB_OFFSET_DEFAULT);
    else if (field == S_SCALE) direction_scrub_scale[channel] = (s16)(linear(-SCRUB_SCALE_MAX, SCRUB_SCALE_MAX, q16) - SCRUB_SCALE_DEFAULT);
    else return;
    ++own_revision;
}

/* Hold ENTER: Off, Off, -50%, +50%. */
static u32 s_hold(u32 channel, u32 field)
{
    if (field == S_INPUT && direction_scrub_input[channel]) direction_scrub_input[channel] = 0;
    else if (field == S_SMOOTH && direction_scrub_smooth[channel]) direction_scrub_smooth[channel] = 0;
    else if (field == S_OFFSET && direction_scrub_offset[channel]) direction_scrub_offset[channel] = 0;
    else if (field == S_SCALE && direction_scrub_scale[channel]) direction_scrub_scale[channel] = 0;
    else return 0;
    ++own_revision;
    return 1;
}

static const struct panel_page scrub_page = {
    S_FIELDS, s_draw, s_step, s_position, s_revision, no_sample, 0, 0, s_hold, 0, 0, 0};
static const struct panel_page direction_page = {
    D_FIELDS, d_draw, d_step, d_position, revision, no_sample, &scrub_page, 0, d_hold, 0, 0, 0};

void direction_page_init(void) { patch_mutate_page = &direction_page; }
