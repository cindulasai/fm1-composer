/* SPDX-License-Identifier: GPL-3.0-only */
/* US-65: gen.c on the host, for tools/tests/test_gen.py: gen_host STYLE MOOD KEY TEMPO BARS ROLES SEED NAME OUT.f1p
 * (ROLES: piece.h role numbers, comma separated) writes the piece gen_song makes; prints its bytes and the time.
 * GEN_HOST_WORK=N gives it N bytes of work area (to 64 KB) in place of 32 KB: a longer score, then cut to 32 KB.
 * US-70: [ARTS PROG] after OUT: each part's GEN_ART_* (comma separated) and the progression (0: the style's own), or
 * "vary": gen_vary's for the seed, as the FM-1 draws them; the line then also says "arts A,B,.. prog P".
 * US-71: GEN_HOST_PART=CH,TAKE writes instead the one-channel piece gen_part makes of the song's channel CH (0..),
 * take TAKE, in 32 KB (as the FM-1's xf_buf).
 * US-74: "fm1" in place of "vary": gen_vary's, then the piece as the FM-1 keeps it (feel.c feel_apply: the style's
 * sounds, the feel); with GEN_HOST_PART the part felt as the FM-1 feels a new take (feel_groove, the song's length).
 * US-76: "song" in place of "fm1": that, then song.c's arc (SONG on NEW SONG); with GEN_HOST_PART the take gets the
 * song's arc (by the song's sections), as the FM-1's GLO in a SONG.
 * US-77: GEN_HOST_MORPH=D,C,G writes instead the song MORPH makes of it on the FM-1 (DENSITY D 0..4, 2 as composed;
 * CHORDS step C; GROOVE G): gen_morph in one 32 KB buffer, then as "fm1" / "song" (feel_apply, song_arc); "full" when
 * it does not fit (exit 3).
 * US-82: GEN_HOST_IDEA="KEY,MOOD:P@S+L,P@S+L,.." composes on that idea (as the host log's IDEA line: pitch, step, length;
 * velocity 100), as the FM-1 does after NEW SONG's REC. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gen.c"
#include "feel.c"
#include "song.c"

static uint8_t work[2 * GEN_WORK], out[PIECE_MAX_BYTES], part[PIECE_MAX_BYTES];
static gen_idea_t idea;

int main(int argc, char **argv)
{
    gen_opts_t o;
    const char *p;
    struct timespec t0, t1;
    uint32_t bars = 0, fm1 = 0, song = 0;
    int n;
    FILE *f;
    if (argc != 10 && argc != 11 && argc != 12) {
        fprintf(stderr, "usage: gen_host STYLE MOOD KEY TEMPO BARS ROLES SEED NAME OUT [ARTS PROG | vary | fm1 | song]\n");
        return 2;
    }
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)atoi(argv[1]); o.mood = (uint8_t)atoi(argv[2]); o.key = (uint8_t)atoi(argv[3]);
    o.tempo = (uint16_t)atoi(argv[4]); o.bars = (uint16_t)atoi(argv[5]);
    for (p = argv[6]; *p && o.parts < GEN_MAX_PARTS; ) {
        o.role[o.parts++] = (uint8_t)strtol(p, (char **)&p, 10);
        if (*p == ',') p++;
    }
    o.name = argv[8];
    if (argc == 11) gen_vary(&o, (uint32_t)strtoul(argv[7], 0, 10));
    song = argc == 11 && !strcmp(argv[10], "song");
    fm1 = song || (argc == 11 && !strcmp(argv[10], "fm1"));
    if (argc == 12) {
        uint32_t k = 0;
        for (p = argv[10]; *p && k < GEN_MAX_PARTS; ) {
            o.art[k++] = (uint8_t)strtol(p, (char **)&p, 10);
            if (*p == ',') p++;
        }
        o.prog = (uint8_t)atoi(argv[11]);
    }
    if ((p = getenv("GEN_HOST_IDEA")) != 0) {
        idea.key = (uint8_t)strtoul(p, (char **)&p, 10);
        if (*p == ',') idea.mood = (uint8_t)strtoul(p + 1, (char **)&p, 10);
        if (*p == ':') p++;
        while (*p && idea.n < GEN_IDEA_MAX) {
            gen_inote_t *v = &idea.v[idea.n++];
            v->pitch = (uint8_t)strtoul(p, (char **)&p, 10);
            if (*p == '@') v->step = (uint8_t)strtoul(p + 1, (char **)&p, 10);
            if (*p == '+') v->len = (uint8_t)strtoul(p + 1, (char **)&p, 10);
            v->vel = 100;
            if (*p == ',' || *p == ' ') p++;
        }
        o.idea = &idea;
    }
    o.work = work;
    o.work_len = GEN_WORK;
    if (getenv("GEN_HOST_WORK")) o.work_len = (uint32_t)atoi(getenv("GEN_HOST_WORK"));
    if (o.work_len > sizeof work) o.work_len = sizeof work;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    n = gen_song_bars(&o, (uint32_t)strtoul(argv[7], 0, 10), out, sizeof out, &bars);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (n < 0) { fprintf(stderr, "gen_song: %d\n", n); return 1; }
    if (piece_check(out, (uint32_t)n) != PE_OK) { fprintf(stderr, "piece_check fails\n"); return 1; }
    if (fm1) feel_apply(out, o.style, (uint32_t)strtoul(argv[7], 0, 10));
    if (song) { song_arc(out, out, (uint32_t)strtoul(argv[7], 0, 10), sizeof out); song_lift(out, out, o.style); n = (int)pc_u32(out + 40); }
    if (getenv("GEN_HOST_MORPH")) {
        uint32_t d = (uint32_t)strtoul(getenv("GEN_HOST_MORPH"), (char **)&p, 10), c = 0, g = 0, seed = (uint32_t)strtoul(argv[7], 0, 10);
        gen_opts_t v = o;
        if (*p == ',') c = (uint32_t)strtoul(p + 1, (char **)&p, 10);
        if (*p == ',') g = (uint32_t)strtoul(p + 1, 0, 10);
        v.energy = (int8_t)((int32_t)d - 2);
        gen_morph_chords(&v, c);
        n = gen_morph(&v, seed, bars, g, argv[8], part, GEN_WORK);
        if (n == GEN_EFULL) { fprintf(stderr, "full\n"); return 3; }
        if (n < 0) { fprintf(stderr, "gen_morph: %d\n", n); return 1; }
        if (fm1) feel_apply(part, o.style, seed);
        if (song) { song_arc(part, part, seed, GEN_WORK); song_lift(part, part, o.style); n = (int)pc_u32(part + 40); }
        memcpy(out, part, (size_t)n);
    } else if (getenv("GEN_HOST_PART")) {
        uint32_t ch = (uint32_t)strtoul(getenv("GEN_HOST_PART"), (char **)&p, 10), take = *p == ',' ? (uint32_t)strtoul(p + 1, 0, 10) : 1u;
        if (ch >= out[5]) { fprintf(stderr, "no channel %u\n", ch); return 1; }
        n = gen_part(&o, (uint32_t)strtoul(argv[7], 0, 10), bars, out + PIECE_HDR + ch * PIECE_CHREC, take, part, sizeof part);
        if (n < 0) { fprintf(stderr, "gen_part: %d\n", n); return 1; }
        if (fm1) { feel_groove(part, (uint32_t)strtoul(argv[7], 0, 10), pc_u32(out + 12)); feel_seal(part); }
        if (song) { song_arc(part, out, (uint32_t)strtoul(argv[7], 0, 10), sizeof part); song_lift(part, out, o.style); n = (int)pc_u32(part + 40); }
        memcpy(out, part, (size_t)n);
    }
    f = fopen(argv[9], "wb");
    if (!f || fwrite(out, 1, (size_t)n, f) != (size_t)n) return 1;
    fclose(f);
    printf("%d bytes, %u bars, %.2f ms, arts ", n, bars, (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
    for (n = 0; n < o.parts; n++) printf("%s%u", n ? "," : "", o.art[n]);
    printf(" prog %u\n", o.prog);
    return 0;
}
