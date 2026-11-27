/* Assimil8or patch: shared declarations.
 *
 * The patch is an overlay on the vendor v3.04 payload. Stock functions are
 * called at their fixed addresses (stock_abi.ld); the hardware and stock
 * data addresses below are that image's.
 */
#ifndef PATCH_H
#define PATCH_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed int s32;
typedef signed short s16;
typedef unsigned int size_t;

#define REG32(address) (*(volatile u32 *)(address))

/* Identity record at the start of the patch region; tools/build_patch.py
 * fills build_id and image_crc. */
#define PATCH_MAGIC_0             0x38415153u /* "SQA8" */
#define PATCH_MAGIC_1             0x48435450u /* "PTCH" */
#define PATCH_PROTOCOL_VERSION    1u

struct patch_identity {
    u32 magic[2];
    u32 protocol;
    u8 build_id[8];
    u32 image_crc; /* CRC-32 of the payload with this field zeroed */
};
extern const struct patch_identity patch_identity;
/* Release version, from VERSION via make_patch.py. The About screen shows
 * patch_version_text. */
#if !defined(PATCH_VERSION_MAJOR) || !defined(PATCH_VERSION_MINOR) || !defined(PATCH_VERSION_PATCH) || !defined(PATCH_VERSION_DEV)
#error "build through make_patch.py, which defines PATCH_VERSION_* from VERSION"
#endif
extern const char patch_version_text[];

/* The patch's zeroed storage (patch.ld), in DDR between the stacks above
 * the heap ceiling and the startup tables near 0x9bff0000, below the second
 * code image. No stock code references 0x9b000000..0x9b0fffff. It is not
 * part of the image: the reset entry clears it before any other patch code
 * runs. */
#define PATCH_STORAGE_BASE        0x9b001000u
extern u8 patch_storage_start[], patch_storage_end[];

/* Second code image (extension.c): linked at EXTENSION_BASE inside the
 * reserved 0x9b000000 range, which no stock code addresses; the stock DSP
 * default tables begin near 0x9bffef7e. */
#define EXTENSION_BASE            0x9b010000u
#define EXTENSION_MAX_BYTES       0x000f0000u /* image plus BSS, to 0x9b100000 */
/* Folder-load sector cache (sector_cache.c), in DDR above the extension that
 * no stock code addresses: one tag a slot, then the slots' sectors. */
#define SECTOR_CACHE_BASE         0x9b100000u
#define SECTOR_CACHE_SLOTS        4096u /* a power of two */
#define SECTOR_BYTES              512u
#define EXTENSION_MAGIC           0x31545845u /* "EXT1" after "SQA8" */
/* Where MLO leaves the extension the patcher appends to `app`: the load
 * address plus the stock payload (patch_layout.json extension.append_offset
 * less the 8-byte header). */
#define EXTENSION_APP_COPY        0x8009bac8u
#define CACHE_LINE_BYTES          64u         /* Cortex-A8 L1 */
enum { EXTENSION_UNTRIED, EXTENSION_LOADED, EXTENSION_INVALID };
/* Grain mode (grain.S, ext/grains.c): the renderer records each channel's
 * pitch step every frame, a signed Q25 count of sample frames per output
 * frame, and while a hook is set it hands the hook the eight rendered Q31
 * samples before channel effects, to replace any of them. */
#define AUDIO_CHANNELS            8u
#define AUDIO_STEP_SHIFT          25u
extern void (*volatile patch_grain_hook)(s32 *mix, const s32 *steps);
/* Mix effects (ext/mix_fx.c). The channel hook gets the eight Q31 channel
 * samples after the EQ, before the direct outputs and the mix, to replace.
 * The mix hook gets patch_mix_frame: the stereo mix (left, right) as the
 * renderer holds it, then the two output trims; mix = trim - value. */
extern void (*volatile patch_channel_fx_hook)(s32 *channels);
extern void (*volatile patch_mix_fx_hook)(s32 *mix);
extern s32 patch_mix_frame[4];
/* The Sample input's stereo frame this frame, Q31 (left, right). */
extern s32 patch_input_frame[2];
/* The eight channels this frame after Mix Output Level, mute and solo, Q31. */
extern s32 patch_fader_out[AUDIO_CHANNELS];
/* Stock copies of a channel, zone or whole preset record, and zone clears
 * (from 0), as they happen: the extension moves the extras with them. */
extern void (*volatile patch_record_copied)(void *to, const void *from, u32 bytes);
extern s32 patch_grain_steps[AUDIO_CHANNELS], patch_grain_mix[AUDIO_CHANNELS];
/* The playhead stage's channel bits (grain.S), captured every frame as it
 * starts: byte STAGE_TRIGGERS has a channel's bit clear on the frame a note
 * starts it from Sample Start, byte STAGE_LOOPING its bit set while its loop
 * is on. patch_stage_unloop[STAGE_LOOPING] is cleared from the stage's copy
 * first: a channel set there never comes round its loop in the stage, and
 * the extension moves its playhead itself (ext/direction.c). */
#define STAGE_TRIGGERS            0u
#define STAGE_LOOPING             1u
#define STAGE_BYTES               8u
extern u8 patch_stage_bits[STAGE_BYTES], patch_stage_unloop[STAGE_BYTES];
/* A channel's pitch step this frame, replaced: where patch_step_override_mask
 * is all ones, the stage adds patch_step_override (Q25) in place of the
 * step pitch gave (ext/direction.c, Scrub). patch_grain_steps keeps the
 * pitch's. */
extern s32 patch_step_override_mask[AUDIO_CHANNELS], patch_step_override[AUDIO_CHANNELS];
/* Grain settings, one set per channel: the fields in wire order, and a CV
 * route for eight of them. They belong to the preset (preset_extras.c) and
 * live in the overlay, so presets keep them even when the extension is not
 * loaded. patch_grain_loaded counts loads that replaced them. */
enum { GRAIN_ON, GRAIN_SIZE, GRAIN_OVERLAP, GRAIN_SPRAY, GRAIN_DETUNE, GRAIN_OCTAVE, GRAIN_REVERSE,
       GRAIN_PAN, GRAIN_SHAPE, GRAIN_SCAN, GRAIN_SLIDE, GRAIN_SKEW, GRAIN_FIELDS };
enum { GRAIN_ROUTE_SIZE, GRAIN_ROUTE_OVERLAP, GRAIN_ROUTE_SPRAY, GRAIN_ROUTE_DETUNE, GRAIN_ROUTE_SLIDE,
       GRAIN_ROUTE_SCAN, GRAIN_ROUTE_SHAPE, GRAIN_ROUTE_PAN, GRAIN_ROUTES };
struct grain_settings {
    s16 value[GRAIN_FIELDS]; /* value[GRAIN_ON]: 1 for the one channel that plays grains */
    signed char source[GRAIN_ROUTES], amount[GRAIN_ROUTES]; /* as an EQ route's (eq.h) */
};
struct grain_range { s16 low, high, initial; };
extern const struct grain_range grain_ranges[GRAIN_FIELDS];
extern u32 patch_grain_loaded;
extern u32 patch_extras_saved; /* counts the times a Save took the live settings */
/* Resampling (eq.S, grain.S, record.c): each frame keeps the eight channels'
 * outputs, after level, envelope, Bits and EQ. While patch_resample_source
 * points at one, the stock 48 kHz capture stage records it and the word
 * after it (a Stereo/Right partner) in place of the Sample input. The
 * extension asks for the next Arm to record a channel (1-8) and names its
 * take. */
extern s32 patch_channel_out[AUDIO_CHANNELS + 1];
extern const s32 *volatile patch_resample_source;
extern u32 patch_take_source;
extern const char *patch_take_name;

struct extension_header {
    u32 magic[2];
    u8 build_id[8];   /* overlay this image links against */
    u32 file_bytes;
    u32 bss_bytes;    /* zeroed after the image */
    u32 crc;          /* CRC-32 of the file with this field zero */
    void (*init)(void);
    void (*command)(u32 command, u32 sequence, const u8 *payload, u32 bytes); /* unused; layout only */
    void (*foreground)(void);
    int (*busy)(void);
};

/* OLED shadow image and display task. */
#define OLED_SHADOW_FRAMEBUFFER_BASE 0x40308000u
#define OLED_SIDE                 128u
#define OLED_TRANSFER_KIND_RECT   1u
#define OLED_PIXEL_MASK           0xffffu
#define OLED_PIXEL_WHITE          0xffffu
#define OLED_PIXEL_BLACK          0x0000u
#define CDISPLAY_TASK_OBJECT      0x800b1e58u
#define UI_PAGE_RENDER_PREVIOUS_PAGE 0x38u
#define BYTE_MASK                 0xffu
#define RGB565_RED_SHIFT          11u
#define RGB565_GREEN_SHIFT        5u
#define RGB565_GREEN_MASK         0x3fu
#define RGB565_BLUE_MASK          0x1fu
#define LUMA_RED_WEIGHT           10u /* 0.299 per 1/31 */
#define LUMA_GREEN_WEIGHT         10u /* 0.587 per 1/63 */
#define LUMA_BLUE_WEIGHT          4u  /* 0.114 per 1/31 */
enum display_mode { DISPLAY_MODE_STOCK, DISPLAY_MODE_TEXT_WHITE, DISPLAY_MODE_ALL_WHITE };

/* Front panel: 28 button records. */
#define FRONT_PANEL_STATE         0x80236f20u
#define FRONT_PANEL_RECORD_SIZE   0x50u

/* Utilities > Preferences. */
#define UI_SCREEN_CONTEXT         0x800db570u
#define UI_SCREEN_STATE_WORD      0u /* word indices into the screen record */
#define UI_SCREEN_CONFIRM_WORD    1u
#define UI_SCREEN_ENCODER_WORD    2u
#define UI_SCREEN_TEXT_LINE       0x10u
#define UI_SCREEN_CONTENT_Y_ORIGIN 0x14u
#define UI_SCREEN_CONTENT_ROW_PITCH 0x18u
#define UI_SCREEN_PENDING_CONTROL_VALUE 0x190u /* DATA 2 knob, float 0..1 */
#define UI_SCREEN_COMMITTED_CONTROL_VALUE 0x194u
#define UI_SCREEN_PREFERENCES_CURSOR 0x198u
#define FLOAT_ONE_HALF_BITS       0x3f000000u /* 0.5f; positive floats order as integers */
#define PREFERENCES_STATE_DRAW    0u
#define PREFERENCES_STATE_BROWSE  1u
#define PREFERENCES_STATE_EDIT_BASE 10u
#define PREFERENCES_STATE_SAVE    30u
#define PREFERENCES_ROW_BRIGHTNESS    0u
#define PREFERENCES_ROW_SCREEN_SAVER  1u
#define PREFERENCES_ROW_GATE_DELAY    2u
#define PREFERENCES_ROW_AUTO_AUDITION 3u
#define PREFERENCES_ROW_LOAD_WARNING  4u
#define PREFERENCES_ROW_HIGH_CONTRAST 5u
#define PREFERENCES_STATE_EDIT_HIGH_CONTRAST (PREFERENCES_STATE_EDIT_BASE + PREFERENCES_ROW_HIGH_CONTRAST)
#define PREFERENCES_HIGH_CONTRAST_LINE 6u /* content lines below the origin */
#define PREFERENCES_LINES_BELOW_HIGH_CONTRAST 2u /* its row and the exit prompt */
#define PREFERENCES_RUNTIME_STATE 0x80240e70u
#define PREFERENCES_RUNTIME_HIGH_CONTRAST 5u /* stock reserved byte */
#define PREFERENCES_VALUE_FRAME_COLOR 0x18c6u
#define PREFERENCES_VALUE_FRAME_Y_BACK 1u
#define PREFERENCES_ON_OFF_FRAME_X 102u /* PREFERENCES_AUTO_AUDITION_FRAME_X */
#define PREFERENCES_ON_OFF_FRAME_WIDTH 24u
#define UI_RENDER_DEFAULT_FONT_CONTEXT 0x800ac1f4u
#define UI_FONT_CONTEXT_BITMAP_ROWS 0x04u
#define PREFS_PATH                "0:/prefs.yml"
#define PREFS_FILE_MAX_BYTES      1024u

/* Stock status band (UI_OPERATION_STATUS_*). */
#define UI_OPERATION_STATUS_STATE 0x800ac350u
#define UI_OPERATION_STATUS_MODE  0x98u /* byte */
#define UI_OPERATION_STATUS_MODE_IDLE  0u
#define UI_OPERATION_STATUS_MODE_TIMED 2u
#define UI_STATUS_TEXT_COLOR      198u /* UI_OPERATION_STATUS_DEFAULT_TEXT_COLOR */
#define STATUS_MESSAGE_TICKS      10000 /* outlasts the gap between block refreshes */
#define STATUS_NOTICE_START_TICKS 3000u /* let the stock UI settle after boot */
#define STATUS_NOTICE_REFRESH_TICKS 5000u

/* Interrupt controller: 128 lines in four 32-line mask banks. */
#define INTC_BASE                 0x48200000u
#define INTC_SYSCONFIG            0x10u
#define INTC_SYSCONFIG_SOFTRESET  0x02u
#define INTC_SYSSTATUS            0x14u
#define INTC_SYSSTATUS_RESETDONE  0x01u
#define INTC_CONTROL              0x48u
#define INTC_CONTROL_NEW_AGREEMENT 0x03u /* NEWIRQAGR | NEWFIQAGR */
#define INTC_MIR_SET0             0x8cu
#define INTC_MIR_BANK_STRIDE      0x20u
#define INTC_MIR_BANKS            4u

/* Stock state read by busy checks. */
#define UI_ASYNC_OPERATION        0x800ac184u
#define UI_ASYNC_STATE            0x00u
#define UI_ASYNC_OWNER_LEVEL      0x04u
#define UI_ASYNC_PENDING_LEVEL    0x08u
#define UI_ASYNC_CLAIM_LEVEL_UI   2
#define SAMPLE_INPUT_RUNTIME_MODE_ADDRESS (0x802408c8u + 0x404u)
#define SAMPLE_INPUT_MODE_CAPTURE_ACTIVE 2u

/* Stock functions (stock_abi.ld). */
void uart0_module_clock_and_bootstrap(void);
void *malloc(size_t bytes);
void free(void *block);

/* FatFs R0.10 tiny: descriptor 0x24 bytes; file size at +0x0c. */
#define FIL_BYTES                 0x40u
#define FIL_FILE_SIZE             0x0cu
#define FA_READ                   0x01u
#define FA_WRITE                  0x02u /* existing file */
typedef struct { u32 words[FIL_BYTES / 4]; } FIL;
int fatfs_open(FIL *file, const char *path, u32 mode);
int resource_read_bytes(FIL *file, void *buffer, u32 bytes, u32 *done);
int resource_write_bytes(FIL *file, const void *buffer, u32 bytes, u32 *done);
int resource_close(FIL *file);
int resource_seek_absolute(FIL *file, u32 offset);

/* CPU helpers (entry.S). */
u32 cpu_irq_save(void);
void cpu_irq_restore(u32 state);
u32 cpu_cycles(void);
void cpu_cycles_enable(void);

/* Local freestanding runtime (runtime.c); the compiler may emit calls. */
void *memcpy(void *to, const void *from, size_t bytes);
void *memset(void *to, int value, size_t bytes);
int memcmp(const void *a, const void *b, size_t bytes);
u32 crc32_update(u32 crc, const void *data, u32 bytes);

_Static_assert(sizeof(struct patch_identity) == 24, "identity layout");

#define PATCH_ADDRESS             0x8006e4f8u
#define TICKS                     0x80240ce8u /* SYSTEM_MONOTONIC_TICKS, ~1.04 ms */
#define TASK_EXEC_STARTED         0x80240ce0u

#define CRC32_POLYNOMIAL          0xedb88320u

#define SAMPLE_SERVICE_STATE_ADDR (0x800dba88u + 0x134u)
#define POWERDOWN_LOW             0x80348e40u
#define BYTE(address)             (*(volatile u8 *)(address))
#define MEMORY_BARRIER()          __asm__ volatile("dmb" ::: "memory")

enum result {
    OK, BAD_COMMAND, BAD_LENGTH, BAD_RANGE, BUSY, IO_ERROR, BAD_CRC,
    BAD_IMAGE, BAD_STATE, NO_MEMORY, FILE_EXISTS
};

void patch_startup(void);
void patch_panel_service(void);
void patch_foreground_pass(void);
u32 patch_folder_load(const char *folder, u32 *loaded, void *progress);
int storage_claim(void);
void storage_release(void);
int stock_busy(void);

/* record.c: Resample's recorder. Arm, Start and Stop return a result. */
int record_busy(void);
u32 record_arm(u32 destination, u32 zone, u32 side, u32 rate, u32 latency_ms, u32 frames);
u32 record_start(void);
u32 record_stop(void);
u32 record_cancel(void);
void record_panel_tick(void);
void record_foreground_poll(void);

/* extension.c */
void extension_foreground_poll(void);
int extension_failed(void);
int extension_ready(void);

/* boot.c */
void patch_reset_entry(void);

/* display.c */
void display_glyph_colors(u32 *colors);
void display_before_enqueue(u32 kind, u32 x, u32 y, u32 width, u32 height);
void display_select_mode(u32 mode);

/* status.c */
void status_show(const char *text);
void status_panel_tick(void);

/* Little-endian field helpers. */
static inline u32 get_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static inline u32 get_u16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static inline void put_u32(u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

#endif
