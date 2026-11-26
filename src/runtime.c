#include "patch.h"
#include "eq.h"

void *memcpy(void *to, const void *from, size_t bytes)
{
    u8 *d = to; const u8 *s = from;
    while (bytes--) *d++ = *s++;
    return to;
}
void *memset(void *to, int value, size_t bytes)
{
    u8 *d = to;
    while (bytes--) *d++ = (u8)value;
    return to;
}
int memcmp(const void *a, const void *b, size_t bytes)
{
    const u8 *x = a, *y = b;
    while (bytes--) { if (*x != *y) return *x - *y; ++x; ++y; }
    return 0;
}
u32 crc32_update(u32 crc, const void *data, u32 bytes)
{
    const u8 *p = data;
    while (bytes--) {
        crc ^= *p++;
        for (u32 bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (CRC32_POLYNOMIAL & (0u - (crc & 1u)));
    }
    return crc;
}

const struct patch_identity patch_identity
    __attribute__((section(".identity"), used)) = {
        {PATCH_MAGIC_0, PATCH_MAGIC_1}, PATCH_PROTOCOL_VERSION, {0}, 0
    };
#define VERSION_STRING(x) #x
#define VERSION_NUMBER(x) VERSION_STRING(x)
/* The About screen's version line (prefs.c). */
const char patch_version_text[] = "dissimil8or Rev v" VERSION_NUMBER(PATCH_VERSION_MAJOR) "." VERSION_NUMBER(PATCH_VERSION_MINOR)
    "." VERSION_NUMBER(PATCH_VERSION_PATCH);
void patch_startup(void)
{
    /* Runs after stock constructors. Patch BSS is zeroed by the reset entry
     * in DDR storage, not stock BSS. The cycle counter serves foreground
     * work budgets (ext/slice_maps.c) and Time Lock's event budget. */
    u32 irq = cpu_irq_save();
    cpu_cycles_enable();
    cpu_irq_restore(irq);
    uart0_module_clock_and_bootstrap();
}

int stock_busy(void)
{
    u8 mode = BYTE(SAMPLE_INPUT_RUNTIME_MODE_ADDRESS);
    return BYTE(POWERDOWN_LOW) || BYTE(SAMPLE_SERVICE_STATE_ADDR) ||
        mode == SAMPLE_INPUT_MODE_CAPTURE_ACTIVE || mode == 4; /* finalizing */
}
int storage_claim(void)
{
    u32 irq = cpu_irq_save();
    int available = !stock_busy() && !BYTE(UI_ASYNC_OPERATION) &&
        (s32)REG32(UI_ASYNC_OPERATION + UI_ASYNC_PENDING_LEVEL) <= 1;
    if (available) {
        REG32(UI_ASYNC_OPERATION + UI_ASYNC_PENDING_LEVEL) = 0;
        REG32(UI_ASYNC_OPERATION + UI_ASYNC_OWNER_LEVEL) = 1;
        BYTE(UI_ASYNC_OPERATION) = 1;
    }
    cpu_irq_restore(irq);
    return available;
}
void storage_release(void)
{
    u32 irq = cpu_irq_save();
    REG32(UI_ASYNC_OPERATION + UI_ASYNC_OWNER_LEVEL) = 0;
    BYTE(UI_ASYNC_OPERATION) = 0;
    cpu_irq_restore(irq);
}

/* The panel interrupt's service slot (the stock MIDI service hook, which
 * does nothing). */
void patch_panel_service(void)
{
    status_panel_tick();
    record_panel_tick();
}

void patch_foreground_pass(void)
{
    record_foreground_poll();
    preset_extras_foreground();
    eq_foreground_poll();
    filter_foreground_poll();
    extension_foreground_poll();
}
