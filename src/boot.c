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

/* First patch code of every boot, before the C runtime; MMU is off. */
void patch_reset_entry(void)
{
    memset(patch_storage_start, 0, (u32)(patch_storage_end - patch_storage_start));
    intc_reset();
}

void *patch_demangle_disabled(const char *name, char *buffer, size_t *length, int *status)
{
    (void)name; (void)buffer; (void)length;
    if (status) *status = -2;
    return 0;
}
