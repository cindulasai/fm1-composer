/* SPDX-License-Identifier: GPL-3.0-only */
/* US-61: the warm-reset guard (bootguard.h, Felucca's, unchanged) as platform.c drives it: fm1_cstart clears it on a
 * power-on reset and calls bootguard_begin; 30 s up clears it (the firmware boots); recovery_main sets pending = 2.
 * Two failed boots in a row (a reset before 30 s): the third is the USB rescue; the rescue itself resetting: the
 * mask ROM's UBOOT. RAM left by anything else (power-on garbage, another firmware): cleared, a normal boot. And
 * bootguard_manual: OCT- alone at power-on asks for the rescue; both OCT keys do not (they keep calibration). */
#include <stdio.h>
#include <stdint.h>
#include "bootguard.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t boot(bootguard_t *b, int power_on)   /* fm1_cstart: (p3 & 1) && !(p3 & 0x44) is a power-on reset */
{
    if (power_on) bootguard_clear(b);
    return bootguard_begin(b);
}
static void up_30s(bootguard_t *b) { if (b->pending) bootguard_clear(b); }     /* platform.c's main loop */

static void test_61_1_normal_boot_then_up_clears(void)
{
    bootguard_t b = {0, 0, 0};
    uint32_t i;
    CHECK(boot(&b, 1) == BOOT_NORMAL && b.pending == 1 && b.failed == 0, "power-on: normal, pending");
    up_30s(&b);
    CHECK(b.magic == BOOTGUARD_MAGIC && !b.pending && !b.failed, "30 s up: cleared");
    for (i = 0; i < 20; i++) {                 /* warm resets after a good run each: never the rescue */
        CHECK(boot(&b, 0) == BOOT_NORMAL, "warm reset %u after a good run", i);
        up_30s(&b);
    }
    CHECK(boot(&b, 0) == BOOT_NORMAL && b.failed == 0, "a crash after 30 s is not a failed boot");
}

static void test_61_1_two_failed_boots_then_recovery_then_rom(void)
{
    bootguard_t b = {0, 0, 0};
    CHECK(boot(&b, 1) == BOOT_NORMAL, "boot 1");
    CHECK(boot(&b, 0) == BOOT_NORMAL && b.failed == 1, "failed once: still normal");
    CHECK(boot(&b, 0) == BOOT_RECOVERY && b.pending == 2, "failed twice: the USB rescue");
    b.pending = 2;                             /* recovery_main */
    CHECK(boot(&b, 0) == BOOT_ROM && b.magic == BOOTGUARD_MAGIC && !b.pending && !b.failed, "the rescue reset: ROM, cleared");
    CHECK(boot(&b, 0) == BOOT_NORMAL, "after ROM's UBOOT (a new install): a normal boot again");
    CHECK(boot(&b, 0) == BOOT_NORMAL && boot(&b, 0) == BOOT_RECOVERY, "and the count starts over");
    CHECK(boot(&b, 1) == BOOT_NORMAL && b.failed == 0, "a power cycle always boots normally");
}

static void test_61_1_rescue_leaves_by_uboot_or_install(void)
{
    bootguard_t b = {0, 0, 0};
    boot(&b, 1); boot(&b, 0);
    CHECK(boot(&b, 0) == BOOT_RECOVERY, "rescue");
    bootguard_clear(&b);                       /* recovery_step: UBOOT asked; ota_commit: an install */
    CHECK(boot(&b, 0) == BOOT_NORMAL && b.failed == 0, "the installed firmware boots normally");
    b.pending = 0;                             /* the app's own UBOOT request (platform.c) */
    CHECK(boot(&b, 0) == BOOT_NORMAL && b.failed == 0, "UBOOT from the app: no failed boot counted");
}

static void test_61_1_garbage_ram_is_cleared(void)
{
    static const bootguard_t junk[] = {
        {0, 0, 0}, {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu}, {0x42475233u, 2, 2}, {0, 2, 2},
        {BOOTGUARD_MAGIC, 3, 1}, {BOOTGUARD_MAGIC, 1, 3}, {BOOTGUARD_MAGIC, 0xFFFFFFFFu, 2}, {BOOTGUARD_MAGIC, 2, 0x80000002u},
    };
    uint32_t i;
    for (i = 0; i < sizeof junk / sizeof junk[0]; i++) {
        bootguard_t b = junk[i];
        CHECK(bootguard_begin(&b) == BOOT_NORMAL && b.magic == BOOTGUARD_MAGIC && b.failed == 0 && b.pending == 1,
              "junk %u: cleared, a normal boot", i);
    }
    {   /* the magic right, the counts in range: kept (that is the guard working) */
        bootguard_t b = {BOOTGUARD_MAGIC, 1, 1};
        CHECK(bootguard_begin(&b) == BOOT_RECOVERY, "magic right: counted");
        b = (bootguard_t){BOOTGUARD_MAGIC, 0, 2};
        CHECK(bootguard_begin(&b) == BOOT_ROM, "pending 2 kept: ROM");
    }
}

static void test_61_1_oct_minus_alone_asks_for_the_rescue(void)
{
    CHECK(FM1_BTN_OCT_DOWN == 0 && FM1_OCT_BOTH == 3u, "host defaults are the FM-1's (fm1_input.h: OCT- bit 0, OCT+ bit 1)");
    CHECK(bootguard_manual(1u << 0), "OCT- alone");
    CHECK(bootguard_manual(1u << 0 | 1u << 12 | 1u << 20), "OCT- with other keys");
    CHECK(!bootguard_manual(0u), "nothing held");
    CHECK(!bootguard_manual(1u << 1), "OCT+ alone");
    CHECK(!bootguard_manual(3u), "both OCT keys: calibration, not the rescue");
    CHECK(!bootguard_manual(0xFFFFFFFCu), "every other key");
}

int main(void)
{
    test_61_1_normal_boot_then_up_clears();
    test_61_1_two_failed_boots_then_recovery_then_rom();
    test_61_1_rescue_leaves_by_uboot_or_install();
    test_61_1_garbage_ram_is_cleared();
    test_61_1_oct_minus_alone_asks_for_the_rescue();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
