#include "ext.h"
#include "mix_fx.h"

/* The extension's entry points (struct extension_header) and the zone
 * helpers Resample uses. */

static void init(void) { grains_init(); filter_page_init(); timelock_page_init(); mix_fx_init(); mix_page_init(); resample_init(); timelock_init(); direction_init(); direction_page_init(); records_init(); }
/* The header keeps its layout; the overlay no longer sends commands, and
 * no request is ever pending. */
static void command(u32 command, u32 sequence, const u8 *p, u32 bytes) { (void)command; (void)sequence; (void)p; (void)bytes; }
static int busy(void) { return 0; }

u32 active_zones(u32 channel)
{
    u32 count = 0;
    while (count < ZONES && zone_record(channel, count)[0]) ++count;
    return count;
}
/* Structural edits (samples, zone lists) rebuild the whole runtime, as a
 * preset load does. */
static void rebuild(u32 channel, u32 first, u32 zones)
{
    for (u32 zone = first; zone < first + zones; ++zone)
        preset_sync_stereo_right_channel((void *)PRESET_MODEL, channel, zone);
    sample_runtime_rebuild_from_model_and_publish_channels((void *)SAMPLE_RUNTIME_OBJECT, (void *)PRESET_MODEL);
}

/* Put a sample in a zone, or in a new zone after the last: one of the active
 * folder, or with a folder prefix the file at `path` in that folder. The
 * stock loader takes a pooled sample of the same name before it reads the
 * card, so another folder's sample of that name refuses the choice. A take
 * plays as it was heard: no zone offsets, and the channel looping. */
u32 zone_assign(u32 channel, u32 zone, const char *name, int take, const char *prefix, const char *path, u32 *frames)
{
    u32 zones = active_zones(channel);
    if (zone >= ZONES || zone > zones) return BAD_STATE;
    u8 *z = zone_record(channel, zone);
    u8 previous[ZONE_BYTES];
    memcpy(previous, z, ZONE_BYTES);
    if (zone == zones) {
        /* A new zone starts as a copy of the one before, like stock Insert. */
        if (zone) memcpy(z, z - ZONE_BYTES, ZONE_BYTES);
        else preset_zone_initialize_empty(z);
    }
    sample_name_store_48((char *)z, name);
    put_u32(z + ZONE_SAMPLE_OBJECT, 0);
    put_u32(z + ZONE_SAMPLE_START, 0); put_u32(z + ZONE_SAMPLE_END, ZONE_POSITION_UNBOUNDED);
    put_u32(z + ZONE_LOOP_START, 0); put_u32(z + ZONE_LOOP_LENGTH, ZONE_POSITION_UNBOUNDED);
    preset_load_missing_sample_data((void *)PRESET_MODEL, (void *)SAMPLE_LOAD_PROGRESS, channel, 0, prefix);
    const u8 *sample = ready_sample(channel, zone);
    int other = sample && prefix && strcmp((const char *)sample + SAMPLE_PATH, path);
    if (!sample || other) {
        memcpy(z, previous, ZONE_BYTES);
        return other ? FILE_EXISTS : IO_ERROR;
    }
    if (zone == zones && zones) preset_channel_balance_zone_voltages(channel_record(channel), ZONE_BALANCE_5V);
    if (take) {
        put_u16(z + ZONE_PITCH_OFFSET, 0); put_u16(z + ZONE_LEVEL_OFFSET, 0);
        z[ZONE_SIDE] = 0;
        if (!channel_record(channel)[CHANNEL_LOOP_MODE]) channel_record(channel)[CHANNEL_LOOP_MODE] = CHANNEL_LOOP_ON;
    }
    rebuild(channel, zone, 1);
    *frames = REG32((u32)sample + SAMPLE_FRAMES);
    return OK;
}

static void foreground(void)
{
    grains_foreground();
    resample_foreground();
    filter_page_foreground();
    slice_maps_foreground();
    timelock_foreground();
    direction_foreground();
    mix_fx_foreground();
}

const struct extension_header extension_header __attribute__((section(".extension_header"), used)) = {
    {PATCH_MAGIC_0, EXTENSION_MAGIC}, {0}, 0, 0, 0, init, command, foreground, busy
};
