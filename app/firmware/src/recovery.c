/* SPDX-License-Identifier: GPL-3.0-only */
/* Application-level recovery, not a second firmware bank. The intact app's
 * startup, RAM flash driver and USB stack are still required. TIMER5, audio,
 * settings, samples, projects, editor and normal UI are never started here. */
static uint32_t recovery_last, recovery_fraction, recovery_usb_last;

static void recovery_poll(void)
{
    uint32_t now = fm1_ticks(), elapsed = now - recovery_last;
    recovery_last = now;
    /* Split before adding: also safe across the 32-bit TIMER4 wrap. */
    fm1_ms += elapsed / (1000u * FM1_TICKS_PER_US);
    recovery_fraction += elapsed % (1000u * FM1_TICKS_PER_US);
    fm1_ms += recovery_fraction / (1000u * FM1_TICKS_PER_US);
    recovery_fraction %= 1000u * FM1_TICKS_PER_US;
    fm1_wdt_feed();
    if (now - recovery_usb_last >= 500u * FM1_TICKS_PER_US) {
        recovery_usb_last = now;
        usb_poll();
    }
}

static void recovery_step(void)
{
    recovery_poll();
    usb_retry(fm1_ms);
    if (usb.uboot_req) {
        usb_detach();
        fm1_delay_ms(30);
        bootguard_clear(&bootguard);
        fm1_enter_uboot();
        return;
    }
    ota_service();
    if (usb.ota_req) {
        usb.ota_req = 0;
        if (flash_ok) ota_session();         /* same validated updater as normal mode */
    }
}

static int recovery_key(void)
{
    uint32_t start = fm1_ticks();
    fm1_input_init();
    do {
        fm1_wdt_feed();
        fm1_input_scan();
    } while ((uint32_t)(fm1_ticks() - start) < 50u * 1000u * FM1_TICKS_PER_US);
    return bootguard_manual(fm1_in.buttons);
}

/* (2.0.2) why it is here, for a photo: W the watchdog, C a crash and where (its pc), R another restart; empty when
 * OCT- was held at power-on */
static void recovery_code(char *b, uint32_t automatic)
{
    uint32_t k, pc = fm1_crash.pc;
    b[0] = 0;
    if (!automatic) return;
    b[0] = 'C'; b[1] = 'O'; b[2] = 'D'; b[3] = 'E'; b[4] = ' ';
    b[5] = fm1_boot.p3_rst & 4u ? 'W' : fm1_crash.magic == FM1_CRASH_MAGIC ? 'C' : 'R';
    b[6] = 0;
    if (b[5] != 'C') return;
    b[6] = ' ';
    for (k = 0; k < 8u; k++) b[7 + k] = "0123456789ABCDEF"[(pc >> (28u - 4u * k)) & 15u];
    b[15] = 0;
}

static void recovery_main(uint32_t automatic)
{
    static char code[16];
    recovery_active = 1;
    bootguard.pending = 2;                   /* WDT/exception here falls back to ROM */
    recovery_last = recovery_usb_last = fm1_ticks();
    recovery_fraction = fm1_ms = 0;
    /* No persist_boot or OTA cleanup: no flash write just for entering rescue. */
    flash_ok = FL_JEDEC_OK(FL_FAR(fl_jedec_ram)());
    recovery_code(code, automatic);
    lcd_init();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    /* (2.0.2) calm words: nothing is lost, nothing is broken; a power cycle starts COMPOSER again */
    draw_text_box(0, 36, 240, &FONT_S, APP_NAME " SAFE MODE", C_WHITE, 1);
    draw_text_box(0, 68, 240, &FONT_S, "YOUR SONGS ARE SAFE", C_WHITE, 1);
    draw_text_box(0, 100, 240, &FONT_S, "SWITCH OFF AND ON", C_WHITE, 1);
    draw_text_box(0, 140, 240, &FONT_S, flash_ok ? "OR CONNECT USB AND" : "UNKNOWN FLASH", C_WHITE, 1);
    if (flash_ok) draw_text_box(0, 164, 240, &FONT_S, "OPEN THE INSTALLER", C_WHITE, 1);
    if (code[0]) draw_text_box(0, 204, 240, &FONT_S, code, C_WHITE, 1);
    lcd_sync();
    usb_start();
    for (;;) recovery_step();
}
