#include "ext.h"

/* Resampling: a channel's output, or a channel's and its Stereo/Right
 * partner's, recorded into a zone of that channel.
 *
 * The overlay's recorder does the take (src/record.c): told the source and
 * the take's name, the stock capture records the channel in place of the
 * Sample input, unassigned, and writes its WAV. When the recorder is done the
 * foreground here puts the take in the channel's next free zone. With no
 * zone free the take stays on the card.
 *
 * Sample on the module's Grain page starts a take of the selected channel
 * that runs until Sample is pressed again or memory is full.
 *
 * A take is <preset>-<channel>-<NN>.wav, the lowest number neither on the
 * card nor loaded. */

int sprintf(char *buffer, const char *format, ...);

enum { TAKE_NONE, TAKE_RECORDING, TAKE_PLACED, TAKE_ON_CARD, TAKE_FAILED };
#define ARM_FRAMES_MAX        (48000u / 10u * (6000u - 20u)) /* the recorder's longest take */
#define RECORD_SIDE_STEREO    2u
#define RECORD_SIDE_SHIFT     5u
#define RECORD_LATENCY_SHIFT  2u
#define TAKE_NUMBERS          99u
#define TAKE_SUFFIX_BYTES     9u   /* "-C-NN.wav" */
#define MESSAGE_BYTES         20u
/* The operator's Sampling Setup (SAMPLE_SETUP_EDIT_RECORD): the recorder
 * writes its take into it, and its monitor would add the Sample input to the
 * mix while a take runs. It is put back when the take ends. The stock
 * service saves the setup whenever it differs from the saved copy
 * (SAMPLE_SETUP_SAVED_RECORD), so the copy follows it through the take. */
#define SETUP                 0x8023b8c8u
#define SETUP_SAVED           0x8023b8b8u
#define SETUP_BYTES           14u
#define SETUP_MONITOR_L       0x0cu
#define SETUP_MONITOR_R       0x0du
#define SETUP_ARM_GATE        0x3cu
#define INPUT_MODE            (0x802408c8u + 0x404u) /* SAMPLE_INPUT_RUNTIME_STATE's mode byte */
#define INPUT_MODE_WINDOWS    3u
#define INPUT_MODE_CAPTURE    2u
#define SETUP_FRAME_LIMIT     0x38u

static struct {
    u32 state, channel, zone, frames;
    char name[ZONE_NAME_BYTES];
} take;
static u8 setup[SETUP_BYTES], setup_saved[SETUP_BYTES];
/* The panel's Sample press, for the foreground: a channel + 1 to record, and
 * whether its take starts as soon as it is armed. */
static volatile u32 button_channel, start_armed;

static int digit(char c) { return c >= '0' && c <= '9'; }

static u8 *pool_object(const char *name)
{
    for (u32 i = 0; i < SAMPLE_POOL_OBJECTS; ++i) {
        u8 *object = (u8 *)SAMPLE_POOL_FIRST_OBJECT + i * SAMPLE_POOL_OBJECT_BYTES;
        if (object[0] && !strncasecmp((const char *)object, name, ZONE_NAME_BYTES)) return object;
    }
    return 0;
}

static int on_card(const char *name)
{
    char path[PATH_BYTES]; FIL file;
    if (!folder_path(path, (const u8 *)name, strlen(name)) || fatfs_open(&file, path, FA_READ)) return 0;
    resource_close(&file);
    return 1;
}

/* The next take's name for a channel. */
static u32 name_take(u32 channel)
{
    const char *preset = (const char *)PRESET_MODEL;
    u32 length = 0;
    for (u32 i = 0; i < PRESET_NAME_BYTES && preset[i]; ++i) {
        char c = preset[i];
        int plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || digit(c) || c == ' ' || c == '_' || c == '-';
        take.name[length++] = plain ? c : '_';
    }
    while (length && take.name[length - 1] == ' ') --length;
    if (!length) { memcpy(take.name, "Take", 4); length = 4; }
    char *s = take.name + length;
    memcpy(s, "-0-00.wav", TAKE_SUFFIX_BYTES + 1);
    s[1] = (char)('1' + channel);
    for (u32 n = 1; n <= TAKE_NUMBERS; ++n) {
        s[3] = (char)('0' + n / 10); s[4] = (char)('0' + n % 10);
        if (!pool_object(take.name) && !on_card(take.name)) return OK;
    }
    return FILE_EXISTS;
}

/* Put the take in a zone. */
static u32 place(u32 zone)
{
    u32 status = zone_assign(take.channel, zone, take.name, 1, 0, 0, &take.frames);
    if (status != OK) return status;
    take.zone = zone; take.state = TAKE_PLACED;
    return OK;
}

/* Arm a take of the channel, as long as memory allows. */
static u32 arm(u32 channel)
{
    if (channel >= PRESET_CHANNELS) return BAD_RANGE;
    if (channel_record(channel)[CHANNEL_MODE] == CHANNEL_MODE_STEREO_RIGHT || !active_zones(channel)) return BAD_STATE;
    if (record_busy() || take.state == TAKE_RECORDING) return BUSY;
    if (!storage_claim()) return BUSY;
    u32 status = name_take(channel);
    storage_release();
    if (status != OK) return status;
    u32 pair = channel + 1 < PRESET_CHANNELS && channel_record(channel + 1)[CHANNEL_MODE] == CHANNEL_MODE_STEREO_RIGHT;
    u8 request[6] = {(u8)((pair ? RECORD_SIDE_STEREO : 0) << RECORD_SIDE_SHIFT), (u8)(1u << RECORD_LATENCY_SHIFT)};
    put_u32(request + 2, ARM_FRAMES_MAX);
    /* The recorder runs in the panel interrupt; arm it as one step there. */
    u32 irq = cpu_irq_save();
    memcpy(setup, (const void *)SETUP, SETUP_BYTES);
    memcpy(setup_saved, (const void *)SETUP_SAVED, SETUP_BYTES);
    patch_take_name = take.name; patch_take_source = channel + 1;
    record_command(CMD_RECORD_ARM, 0, request, sizeof(request));
    int armed = record_busy();
    if (armed) {
        BYTE(SETUP + SETUP_MONITOR_L) = BYTE(SETUP + SETUP_MONITOR_R) = 0;
        memcpy((void *)SETUP_SAVED, (const void *)SETUP, SETUP_BYTES);
    } else memcpy((void *)SETUP, setup, SETUP_BYTES);
    cpu_irq_restore(irq);
    if (!armed) return BAD_STATE;
    take.channel = channel; take.frames = 0; take.state = TAKE_RECORDING;
    return OK;
}

/* Panel interrupt. A second press ends the take, or drops one not started. */
void resample_button(u32 channel)
{
    if (!record_busy()) { button_channel = channel + 1; return; }
    start_armed = 0;
    record_command(CMD_RECORD_STOP, 0, 0, 0);
    record_command(CMD_RECORD_CANCEL, 0, 0, 0);
}

static void button_foreground(void)
{
    u32 channel = button_channel;
    if (channel) {
        u32 status = arm(channel - 1);
        if (status == BUSY && !record_busy()) return; /* storage held: next pass */
        button_channel = 0;
        start_armed = status == OK;
        status_show(status == OK ? "Resampling" : "No take");
    }
    if (!start_armed) return;
    if (!record_busy()) { start_armed = 0; return; }
    if (BYTE(INPUT_MODE) != INPUT_MODE_WINDOWS || !BYTE(SETUP + SETUP_ARM_GATE)) return;
    start_armed = 0;
    u32 irq = cpu_irq_save();
    record_command(CMD_RECORD_START, 0, 0, 0);
    cpu_irq_restore(irq);
}

void resample_foreground(void)
{
    button_foreground();
    if (take.state != TAKE_RECORDING || record_busy() || !storage_claim()) return;
    memcpy((void *)SETUP, setup, SETUP_BYTES);
    memcpy((void *)SETUP_SAVED, setup_saved, SETUP_BYTES);
    channel_mix_rebuild_masks_and_publish((void *)SAMPLE_RUNTIME_OBJECT);
    /* A cancelled take wrote no file. */
    if (!on_card(take.name)) take.state = TAKE_FAILED;
    else {
        u32 zone = active_zones(take.channel);
        if (zone >= ZONES) take.state = TAKE_ON_CARD;
        else if (place(zone) != OK) take.state = TAKE_FAILED;
    }
    storage_release();
    static char placed[MESSAGE_BYTES];
    sprintf(placed, "Take in zone %d", (int)take.zone + 1);
    status_show(take.state == TAKE_PLACED ? placed : take.state == TAKE_ON_CARD ? "Zones full: take on card" : "No take");
}

void resample_init(void)
{
    memset(&take, 0, sizeof(take));
    button_channel = start_armed = 0;
}
