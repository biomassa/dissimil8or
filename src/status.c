#include "patch.h"

/* Messages in the stock status band.
 *
 * The OLED cannot be drawn directly during boot: stock init reconfigures the
 * GPMC display bus early and writes stall until its own OLED bring-up, so all
 * feedback waits for the stock UI and goes through its status record. */

void ui_operation_status_record_set_timed(void *record, const char *text, s32 ticks, u32 color);

/* Operator-initiated steps: always shown. */
void status_show(const char *text)
{
    ui_operation_status_record_set_timed((void *)UI_OPERATION_STATUS_STATE, text,
                                         STATUS_MESSAGE_TICKS, UI_STATUS_TEXT_COLOR);
}

/* Background notices: shown only over an idle band or, when over_timed, a
 * timed message; never over stock progress or persistent text such as
 * folder loading. */
static int status_notice(const char *text, int over_timed)
{
    u8 mode = BYTE(UI_OPERATION_STATUS_STATE + UI_OPERATION_STATUS_MODE);
    if (mode != UI_OPERATION_STATUS_MODE_IDLE && !(over_timed && mode == UI_OPERATION_STATUS_MODE_TIMED)) return 0;
    status_show(text);
    return 1;
}

/* Panel tick: once the stock UI settles, say once whether the extension
 * started. The good news waits for an idle band, so it never covers a stock
 * message. */
void status_panel_tick(void)
{
    static u32 next_notice = STATUS_NOTICE_START_TICKS, failed_shown, ready_shown;
    u32 now = REG32(TICKS);
    if ((s32)(now - next_notice) < 0) return;
    next_notice = now + STATUS_NOTICE_REFRESH_TICKS;
    if (extension_failed() && !failed_shown) failed_shown = status_notice("Extension damaged", 1);
    if (extension_ready() && !ready_shown) ready_shown = status_notice("dissimil8or ready", 0);
}
