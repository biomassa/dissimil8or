#include "patch.h"

/* Stock timer setup clears CPSR.I before it soft-resets the INTC, relying on
 * the boot loader leaving the INTC quiet. Mask, acknowledge, then soft-reset,
 * as the stock init does later, so no line left unmasked or IRQ already
 * sorted can dispatch through the still-empty handler table. The INTC is
 * always clocked, so this is safe on every boot. */
static void intc_reset(void)
{
    for (u32 bank = 0; bank < INTC_MIR_BANKS; ++bank)
        REG32(INTC_BASE + INTC_MIR_SET0 + bank * INTC_MIR_BANK_STRIDE) = ~0u;
    REG32(INTC_BASE + INTC_CONTROL) = INTC_CONTROL_NEW_AGREEMENT;
    REG32(INTC_BASE + INTC_SYSCONFIG) = INTC_SYSCONFIG_SOFTRESET;
    __asm__ volatile("dsb" ::: "memory");
    for (u32 left = 1000000; left; --left)
        if (REG32(INTC_BASE + INTC_SYSSTATUS) & INTC_SYSSTATUS_RESETDONE) break;
}

/* The patcher appends the extension image to `app` after the stock image,
 * and MLO loads it with the rest. The stock reset path clears its BSS next,
 * from just past the image, so the image is copied into place first. A word
 * loop: with the MMU off memory is strongly ordered, and the image is
 * word-aligned at both ends. extension.c checks the copy before using it;
 * without one the header is cleared so that check fails. */
static void extension_place(void)
{
    const struct extension_header *h = (const struct extension_header *)EXTENSION_APP_COPY;
    volatile u32 *to = (volatile u32 *)EXTENSION_BASE;
    if (h->magic[0] != PATCH_MAGIC_0 || h->magic[1] != EXTENSION_MAGIC ||
        h->file_bytes < sizeof(*h) || h->file_bytes > EXTENSION_MAX_BYTES) {
        for (u32 i = 0; i < sizeof(*h) / 4; ++i) to[i] = 0;
        return;
    }
    const u32 *from = (const u32 *)h;
    for (u32 i = 0; i < (h->file_bytes + 3) / 4; ++i) to[i] = from[i];
}

/* First patch code of every boot, before the stock BSS clear and the C
 * runtime; MMU is off. */
void patch_reset_entry(void)
{
    extension_place();
    memset(patch_storage_start, 0, (u32)(patch_storage_end - patch_storage_start));
    intc_reset();
}

void *patch_demangle_disabled(const char *name, char *buffer, size_t *length, int *status)
{
    (void)name; (void)buffer; (void)length;
    if (status) *status = -2;
    return 0;
}
