/* SPDX-License-Identifier: GPL-3.0-only */
/* US-102 (brick safety, 2026-12-05: "we never make the fm1 brick and safe to install in any fm1"). The FM-1 app's
 * flash allow-list (store.h FL_RANGE_OK, what the RAM driver's FL_GUARD lets through): COMPOSER may erase / program
 * only its library (0x97000..0xDFFFF), the updater's staging (0xE0000..0xE4FFF), its blobs (0xF4000..0xFBFFF) and
 * settings (0xFC000..0xFCFFF); never the boot head, its own code (below 0x93000), anything between, the globals'
 * tail or key_mac (0xFF000), and no range that wraps or straddles an edge.
 * 102.1 the allow-list at every edge (test_102_1 below: main) */
#include <stdio.h>
#include <stdint.h>
#include "store.h"

int main(void)
{
    static const uint32_t ok[][2] = {
        {0x97000u, 0x1000u}, {0xDF000u, 0x1000u}, {0x97000u, 73u * 0x1000u},          /* the library, all of it */
        {0xE0000u, 0x1000u}, {0xE4000u, 0x1000u}, {0xE0000u, 0x5000u},                /* the updater's staging */
        {0xF4000u, 0x1000u}, {0xF8000u, 0x1000u}, {0xFB000u, 0x1000u},                /* blobs 0, 4 (US-101), 7 */
        {0xFC000u, 0x1000u}, {0xFCFFFu, 1u},                                          /* settings */
    };
    static const uint32_t bad[][2] = {
        {0x0u, 0x1000u}, {0x0u, 1u}, {0x3000u, 0x1000u},                              /* the boot head */
        {0x4000u, 0x1000u}, {0x10000u, 0x1000u}, {0x92000u, 0x1000u},                 /* COMPOSER's own code */
        {0x93000u, 0x1000u}, {0x96000u, 0x1000u}, {0x96FFFu, 2u},                     /* below the library, an edge */
        {0xDF000u, 0x2000u}, {0xE4000u, 0x2000u}, {0xE5000u, 0x1000u},                /* past the staging */
        {0xF0000u, 0x1000u}, {0xF3000u, 0x2000u}, {0xFC000u, 0x2000u},                /* gaps, straddles */
        {0xFD000u, 0x1000u}, {0xFE000u, 0x1000u}, {0xFF000u, 0x1000u}, {0xFFFFFu, 1u}, /* globals' tail, key_mac */
        {0x100000u, 0x1000u}, {0x197000u, 0x1000u},                                   /* past the 1 MiB part (it wraps) */
        {0xFFFFF000u, 0x2000u}, {0x97000u, 0xFFFFFFFFu}, {0xF4000u, 0xFFF0D000u},     /* off + n wraps to low flash */
    };
    unsigned i, fails = 0;
    for (i = 0; i < sizeof ok / sizeof ok[0]; i++)
        if (!FL_GUARD(ok[i][0], ok[i][1])) { printf("FAIL: %05X+%X refused\n", (unsigned)ok[i][0], (unsigned)ok[i][1]); fails++; }
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++)
        if (FL_GUARD(bad[i][0], bad[i][1])) { printf("FAIL: %05X+%X allowed\n", (unsigned)bad[i][0], (unsigned)bad[i][1]); fails++; }
    printf(fails ? "FAILED\n" : "ok\n");
    return fails ? 1 : 0;
}
