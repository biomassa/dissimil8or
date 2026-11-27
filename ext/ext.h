/* Assimil8or extension image: stock model layout and entry points. The
 * offsets match PRESET_FORMAT.md. */
#ifndef EXT_H
#define EXT_H

#include "patch.h"
#include "eq.h"
#include "panel_page.h"

typedef unsigned long long u64;
typedef signed long long s64;

/* Working preset: WORKING_PRESET_STATE holds the library index in word 0
 * and the mutable model at +8. */
#define WORKING_PRESET_STATE      0x80114a5cu
#define PRESET_MODEL              (WORKING_PRESET_STATE + 8u)
#define PRESET_NAME_BYTES         12u
#define PRESET_CHANNELS_OFFSET    0x20u
#define PRESET_CHANNEL_BYTES      0x2c8u
#define PRESET_CHANNELS           8u
#define PRESET_RECORD_BYTES       (PRESET_CHANNELS_OFFSET + PRESET_CHANNELS * PRESET_CHANNEL_BYTES)
#define PRESET_LIBRARY_BASE       0x80116bccu /* record N at + N * PRESET_RECORD_BYTES */
#define PRESET_LIBRARY_FIRST      1u
#define PRESET_LIBRARY_LAST       199u
#define ZONES                     8u
#define ZONE_BYTES                0x4cu
#define ZONE_NAME_BYTES           0x30u
#define ZONE_SAMPLE_OBJECT        0x30u
#define ZONE_SIDE                 0x34u
#define ZONE_MIN_VOLTAGE          0x36u
#define ZONE_SAMPLE_START         0x38u
#define ZONE_SAMPLE_END           0x3cu
#define ZONE_LOOP_START           0x40u
#define ZONE_LOOP_LENGTH          0x44u
#define ZONE_PITCH_OFFSET         0x48u
#define ZONE_LEVEL_OFFSET         0x4au
#define ZONE_POSITION_UNBOUNDED   0x7fffffffu
#define ZONE_LOOP_LENGTH_SHIFT    5u    /* 1/32-frame units */
#define ZONE_LOOP_LENGTH_MIN      128u
#define ZONE_BALANCE_5V           0u
#define CHANNEL_MODE              0x264u
#define CHANNEL_MODE_MASTER       0u
#define CHANNEL_MODE_STEREO_RIGHT 2u
#define CHANNEL_MODE_CYCLE        3u
#define CHANNEL_LOOP_MODE         0x266u
#define CHANNEL_LOOP_ON           1u

/* Runtime sample objects (SAMPLE_OBJECT_*): 32-bit frames per channel
 * buffer after a zeroed leading guard. */
#define SAMPLE_NAME_BYTES         0x30u /* the short name, at the object's start */
#define SAMPLE_PATH               SAMPLE_NAME_BYTES
#define SAMPLE_PATH_BYTES         128u
#define SAMPLE_FRAMES             0xb0u
#define SAMPLE_RATE               0xb4u
#define SAMPLE_CHANNELS           0xbcu
#define SAMPLE_LOAD_STATE         0xc0u
#define SAMPLE_LOAD_READY         2u
#define SAMPLE_BUFFER_0           0xc4u
#define SAMPLE_BUFFER_1           0xc8u /* buffers 2 and 3 follow: 0 and 1 reversed */
#define SAMPLE_BUFFER_REVERSED    2u    /* the first reversed buffer: stock Reverse's copy */
#define CHANNEL_REVERSE           0x265u /* stock Reverse, in the channel record */
#define SAMPLE_GUARD_FRAMES       128u
/* The pool of sample objects; a free slot's name is empty. */
#define SAMPLE_POOL_FIRST_OBJECT  (0x800dee00u + 0xd8u)
#define SAMPLE_POOL_OBJECT_BYTES  0xd4u
#define SAMPLE_POOL_OBJECTS       1000u

#define ACTIVE_FOLDER_NAME        0x8022e6d4u
#define ACTIVE_FOLDER_BYTES       64u
#define SAMPLE_RUNTIME_OBJECT     0x80237e30u
#define SAMPLE_LOAD_PROGRESS      0x80096ae8u /* SAMPLE_LOAD_PROGRESS_CALLBACK_OBJECT */

void sample_runtime_rebuild_from_model_and_publish_channels(void *runtime, void *model);
void preset_sync_stereo_right_channel(void *model, u32 channel, u32 zone);
void channel_mix_rebuild_masks_and_publish(void *runtime);
void preset_channel_balance_zone_voltages(void *zones, u32 mode);
void preset_zone_initialize_empty(void *zone);
u32 preset_load_missing_sample_data(void *model, void *progress, u32 channel, u32 leds, const char *prefix);
void sample_name_store_48(char *name, const char *source);
u32 strlen(const char *text);
int strcmp(const char *a, const char *b);
int strncasecmp(const char *a, const char *b, u32 bytes);

static inline u8 *channel_record(u32 channel)
{
    return (u8 *)PRESET_MODEL + PRESET_CHANNELS_OFFSET + channel * PRESET_CHANNEL_BYTES;
}
static inline u8 *zone_record(u32 channel, u32 zone) { return channel_record(channel) + zone * ZONE_BYTES; }
/* The zone's sample object once its audio is decoded, else null. */
static inline const u8 *ready_sample(u32 channel, u32 zone)
{
    const u8 *sample = (const u8 *)REG32((u32)zone_record(channel, zone) + ZONE_SAMPLE_OBJECT);
    return sample && BYTE((u32)sample + SAMPLE_LOAD_STATE) == SAMPLE_LOAD_READY ? sample : 0;
}
static inline void put_u16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

/* folder.c: a file of the active folder. */
#define PATH_BYTES                (4u + ACTIVE_FOLDER_BYTES + ZONE_NAME_BYTES)
u32 folder_path(char *path, const u8 *name, u32 bytes);

/* editor.c: the zones a resampled take goes into. */
u32 active_zones(u32 channel);
u32 zone_assign(u32 channel, u32 zone, const char *name, int take, const char *prefix, const char *path, u32 *frames);

/* grains.c: grain mode for one channel or stereo pair, playing the
 * settings of patch.h. grain_request is the panel interrupt's way to set a
 * field, or past GRAIN_REQUEST_ROUTE a route's source (even) or amount (odd). */
#define GRAIN_REQUEST_ROUTE       32u
/* A route's field, and the span of it that five volts sweep at +1.00; a
 * zero span is five octaves. */
struct grain_route { u8 field; u16 span; };
extern const struct grain_route grain_routes[GRAIN_ROUTES];
void grain_request(u32 channel, u32 field, s32 value);
s32 grain_value(u32 channel, u32 field);
s32 grain_target(u32 channel, u32 field);  /* grain_value, or the edit still waiting */
s32 grain_low(u32 field);
s32 grain_high(u32 field);
u32 grain_revision(void);
u32 grain_ratio_q16(s32 cents);
/* The audio interrupt's hook, installed while Time Lock or grain mode is on. */
void audio_hook_update(void);
/* The stock voice: its playhead's frame within the sample it plays, and its
 * envelope. */
#define PLAYHEAD_FRAME_BASE    0x9ffff9c4u /* ENGINE_CHANNEL_PLAYHEAD_FRAME_BASE */
#define PLAYHEAD_FRAME_STRIDE  8u
#define LEVEL_WORD_BASE        0x9ffffce0u /* ENGINE_CHANNEL_LEVEL_WORD_BASE: full at 7fffffffh */
#define LEVEL_WORD_STRIDE      4u
#define LEVEL_SILENT           0x8000      /* MIDI_DYNAMIC_VOICE_LEVEL_LIMIT: the stock test for a free voice */
/* grain_page.c: the module's Grain page. */
extern const struct panel_page grain_page;
void grains_foreground(void);
void grains_init(void);
/* Extras follow stock record copies (records.c); counts copies into the working preset. */
void records_init(void);
extern u32 records_copied_count;
void filter_page_init(void);
void timelock_page_init(void); /* timelock_page.c: the Time Lock page, after Pitch */
void filter_page_foreground(void);

/* hits.c: Time Lock's hit detector, one job at a time, in steps, in the
 * foreground. A position is a sample frame. */
#define HIT_FLAG                  0x80000000u /* the position starts a slice; the others are rises */
void hits_begin(const s32 *left, const s32 *right, u32 frames, u32 rate);
int hits_step(void);
u32 hits_take(u32 *out, u32 room, u32 *analysed);
/* slice_maps.c: each played sample's hits, found in the foreground; a
 * sample's positions once they are ready, else null. */
void slice_maps_foreground(void);
const u32 *slice_map_find(const u8 *sample, u32 buffer, u32 *count, u32 *analysed);
/* timelock.c: Time Lock playback, from the audio hook. */
void timelock_frame(s32 *mix, const s32 *steps);
void timelock_foreground(void);
void timelock_init(void);
int timelock_active(void);
int timelock_wanted(u32 channel);
/* A channel's tempo for a zone, as the Time Lock page shows it: the
 * zone's Beats (guessed when Auto), the loop's own tempo, the tempo it plays
 * at (0 when a clock is not running), all BPM in tenths; whether it follows a
 * clock. */
struct timelock_tempo { u32 beats, own_bpm10, bpm10; u8 guessed, clock_live, clocked; };
void timelock_tempo(u32 channel, u32 zone, struct timelock_tempo *out);
u32 timelock_guess(const u8 *sample, u32 span, u32 rate);
u32 grain_playing_channel(void); /* grains.c: PRESET_CHANNELS and above when off */
u32 timelock_beat_q8(u32 channel);

/* direction.c: Reverse CV and loop direction, from the audio hook. */
void direction_frame(s32 *mix, const s32 *steps);
void direction_foreground(void);
void direction_init(void);
int direction_active(void);
int direction_down(u32 channel);   /* the voice plays toward Sample Start */
void direction_scrub_shown(u32 channel, s32 *cv, u32 *at); /* the Scrub CV (counts) and where it lands (Q32 of the zone) */
u32 direction_view(u32 channel);   /* Time Lock's view for the channel's note: 0 plain, 1 mirrored */
int timelock_mirror_ready(u32 channel); /* timelock.c: the channel's zone can play mirrored */
void direction_page_init(void);    /* direction_page.c: the Direction page, after EQ CV on Mutate */

/* resample.c: a channel's output recorded into one of its zones. */
void resample_button(u32 channel);
void resample_foreground(void);
void resample_init(void);

#endif
