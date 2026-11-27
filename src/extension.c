#include "patch.h"
#include "panel_page.h"

/* Second code image: larger features live in the extension, which the
 * patcher appends to `app` and the reset entry copies into reserved DDR
 * above the patch storage (boot.c). The image must name the running
 * overlay's build ID (it calls overlay and stock code at fixed addresses)
 * and pass its CRC. Its foreground poll runs every pass. */

static u32 state;
void (*volatile patch_grain_hook)(s32 *mix, const s32 *steps);
s32 patch_grain_steps[AUDIO_CHANNELS], patch_grain_mix[AUDIO_CHANNELS];
u8 patch_stage_bits[STAGE_BYTES] __attribute__((aligned(8)));
u8 patch_stage_unloop[STAGE_BYTES] __attribute__((aligned(8)));
s32 patch_step_override_mask[AUDIO_CHANNELS] __attribute__((aligned(16)));
s32 patch_step_override[AUDIO_CHANNELS] __attribute__((aligned(16)));
const struct panel_page *volatile patch_panel_page;
const struct panel_page *volatile patch_envelope_page;
const struct panel_page *volatile patch_pitch_page;
const struct panel_page *volatile patch_mix_page;
const struct panel_page *volatile patch_mutate_page;
void (*volatile patch_channel_fx_hook)(s32 *channels);
void (*volatile patch_mix_fx_hook)(s32 *mix);
s32 patch_mix_frame[4];
s32 patch_input_frame[2];
s32 patch_fader_out[AUDIO_CHANNELS];
void (*volatile patch_record_copied)(void *to, const void *from, u32 bytes);
static struct extension_header *loaded;

static int extension_image_valid(u8 *image, u32 bytes)
{
    struct extension_header *h = (struct extension_header *)image;
    if (bytes < sizeof(*h) || bytes > EXTENSION_MAX_BYTES || h->magic[0] != PATCH_MAGIC_0 ||
        h->magic[1] != EXTENSION_MAGIC || h->file_bytes != bytes ||
        h->bss_bytes > EXTENSION_MAX_BYTES - bytes) return 0;
    u32 crc = h->crc;
    h->crc = 0;
    u32 actual = ~crc32_update(~0u, image, bytes);
    h->crc = crc;
    return crc == actual;
}

/* Make freshly written code visible to instruction fetch: clean L1 data
 * lines to the point of unification (L2), then invalidate the instruction
 * cache and branch predictor (Cortex-A8 TRM, CP15 c7). */
static void code_sync(u32 address, u32 bytes)
{
    for (u32 line = address & ~(CACHE_LINE_BYTES - 1u); line < address + bytes; line += CACHE_LINE_BYTES)
        __asm__ volatile("mcr p15, 0, %0, c7, c11, 1" :: "r"(line) : "memory");
    __asm__ volatile("dsb\n"
                     "mcr p15, 0, %0, c7, c5, 0\n"
                     "mcr p15, 0, %0, c7, c5, 6\n"
                     "dsb\nisb" :: "r"(0) : "memory");
}

/* Check the image the reset entry placed, then start it. */
static u32 load(void)
{
    u8 *image = (u8 *)EXTENSION_BASE;
    struct extension_header *h = (struct extension_header *)image;
    u32 bytes = h->file_bytes;
    if (!extension_image_valid(image, bytes) ||
        memcmp(h->build_id, patch_identity.build_id, sizeof(patch_identity.build_id))) return EXTENSION_INVALID;
    memset(image + bytes, 0, h->bss_bytes);
    code_sync(EXTENSION_BASE, bytes + h->bss_bytes);
    h->init();
    MEMORY_BARRIER();
    loaded = h;
    return EXTENSION_LOADED;
}

void extension_foreground_poll(void)
{
    if (state) {
        if (loaded) loaded->foreground();
        return;
    }
    if (!BYTE(TASK_EXEC_STARTED)) return;
    if (!storage_claim()) return;
    state = load();
    storage_release();
}

int extension_failed(void) { return state == EXTENSION_INVALID; }
int extension_ready(void) { return state == EXTENSION_LOADED; }
