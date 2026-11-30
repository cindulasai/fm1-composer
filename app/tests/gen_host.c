/* SPDX-License-Identifier: GPL-3.0-only */
/* US-65: gen.c on the host, for tools/tests/test_gen.py: gen_host STYLE MOOD KEY TEMPO BARS ROLES SEED NAME OUT.f1p
 * (ROLES: piece.h role numbers, comma separated) writes the piece gen_song makes; prints its bytes and the time.
 * GEN_HOST_WORK=N gives it N bytes of work area (to 64 KB) in place of 32 KB: a longer score, then cut to 32 KB. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gen.c"

static uint8_t work[2 * GEN_WORK], out[PIECE_MAX_BYTES];

int main(int argc, char **argv)
{
    gen_opts_t o;
    const char *p;
    struct timespec t0, t1;
    uint32_t bars = 0;
    int n;
    FILE *f;
    if (argc != 10) { fprintf(stderr, "usage: gen_host STYLE MOOD KEY TEMPO BARS ROLES SEED NAME OUT\n"); return 2; }
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)atoi(argv[1]); o.mood = (uint8_t)atoi(argv[2]); o.key = (uint8_t)atoi(argv[3]);
    o.tempo = (uint16_t)atoi(argv[4]); o.bars = (uint16_t)atoi(argv[5]);
    for (p = argv[6]; *p && o.parts < GEN_MAX_PARTS; ) {
        o.role[o.parts++] = (uint8_t)strtol(p, (char **)&p, 10);
        if (*p == ',') p++;
    }
    o.name = argv[8];
    o.work = work;
    o.work_len = GEN_WORK;
    if (getenv("GEN_HOST_WORK")) o.work_len = (uint32_t)atoi(getenv("GEN_HOST_WORK"));
    if (o.work_len > sizeof work) o.work_len = sizeof work;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    n = gen_song_bars(&o, (uint32_t)strtoul(argv[7], 0, 10), out, sizeof out, &bars);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (n < 0) { fprintf(stderr, "gen_song: %d\n", n); return 1; }
    if (piece_check(out, (uint32_t)n) != PE_OK) { fprintf(stderr, "piece_check fails\n"); return 1; }
    f = fopen(argv[9], "wb");
    if (!f || fwrite(out, 1, (size_t)n, f) != (size_t)n) return 1;
    fclose(f);
    printf("%d bytes, %u bars, %.2f ms\n", n, bars, (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
    return 0;
}
