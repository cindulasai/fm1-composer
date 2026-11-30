/* SPDX-License-Identifier: GPL-3.0-only */
/* US-6: lib.c through its interface on a simulated NOR flash (erase sets 0xFF, a write can only clear bits) that
 * can lose power at any erase or write: a cut applies part of that operation, then nothing more until reboot. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "piece.h"
#include "store.h"
#define REGION (LIB_SECT * 4096u)

static uint8_t fl[REGION];
static uint32_t ops, cut_at, outside, erases;   /* cut_at 0 = never */
static int powered = 1, cut_hit;
static uint32_t rnd_state = 1;
static uint32_t rnd(void) { rnd_state = rnd_state * 1103515245u + 12345u; return rnd_state >> 8; }
static uint64_t lo_touch = ~0ull, hi_touch;     /* (US-61) the lowest offset and the highest end any erase / write asked for */
static void touch(uint32_t off, uint32_t n) { if (off < lo_touch) lo_touch = off; if ((uint64_t)off + n > hi_touch) hi_touch = (uint64_t)off + n; }

static int in_region(uint32_t off, uint32_t n) { return off >= LIB_AT && n <= REGION && off - LIB_AT <= REGION - n; }
static int sim_read(uint32_t off, void *p, uint32_t n)
{
    if (!powered || !in_region(off, n)) return -1;
    memcpy(p, fl + (off - LIB_AT), n);
    return 0;
}
static int sim_cut(void) { return cut_at && ++ops == cut_at; }
static int sim_erase(uint32_t off)
{
    touch(off, 4096);
    if (!powered) return -1;
    if (!in_region(off, 4096) || (off & 4095u)) { outside++; return -1; }
    if (sim_cut()) { memset(fl + (off - LIB_AT), 0xFF, rnd() % 4096u); powered = 0; cut_hit = 1; return -1; }
    memset(fl + (off - LIB_AT), 0xFF, 4096);
    erases++;
    return 0;
}
static int sim_write(uint32_t off, const void *p, uint32_t n)
{
    const uint8_t *s = p;
    uint32_t i, m = n;
    touch(off, n);
    if (!powered) return -1;
    if (!in_region(off, n)) { outside++; return -1; }
    if (sim_cut()) { m = n ? rnd() % n : 0; powered = 0; cut_hit = 1; }
    for (i = 0; i < m; i++) fl[off - LIB_AT + i] &= s[i];
    return m == n ? 0 : -1;
}
#define LIB_READ(off, p, n) sim_read(off, p, n)
#define LIB_ERASE(off) sim_erase(off)
#define LIB_WRITE(off, p, n) sim_write(off, p, n)
static int hold;                                /* (US-63) LIB_HOLD: music plays */
static uint32_t tidied;                         /* (US-63) LIB_TIDYING calls */
#define LIB_HOLD() hold
#define LIB_TIDYING() (tidied++)
#include "lib.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint8_t buf[LIB_MAX + 16], got[LIB_MAX + 16];
static void fill(uint32_t seed, uint32_t n) { uint32_t i, s = seed * 2654435761u + 1u; for (i = 0; i < n; i++) { s = s * 1664525u + 1013904223u; buf[i] = (uint8_t)(s >> 24); } }
static void erase_all(void) { memset(fl, 0xFF, sizeof fl); powered = 1; cut_at = 0; ops = 0; cut_hit = 0; }
static uint32_t span_of(uint32_t len) { return (LIB_HDR + len + 4095u) / 4096u; }

static void test_6_1_put_remount_newest_first(void)
{
    int32_t a, b, c;
    erase_all();
    lib_mount();
    CHECK(lib_count() == 0 && lib_free() == REGION && lib_room() == LIB_LONG_MAX, "empty: %u %u", lib_count(), lib_free());
    fill(1, 1000); a = lib_put("first", buf, 1000);
    fill(2, 32768); b = lib_put("second", buf, 32768);
    fill(3, 4032); c = lib_put("third", buf, 4032);         /* exactly one sector */
    CHECK(a >= 0 && b > a && c > b, "ids %d %d %d", a, b, c);
    lib_mount();
    CHECK(lib_count() == 3, "3 after remount: %u", lib_count());
    CHECK(lib_entry(0)->id == (uint32_t)c && !strcmp(lib_entry(0)->name, "third") && lib_entry(2)->id == (uint32_t)a, "newest first");
    CHECK(lib_entry(1)->len == 32768 && lib_entry(1)->span == 9 && lib_entry(0)->span == 1, "spans");
    fill(2, 32768);
    CHECK(lib_read(1, got, sizeof got) == 32768 && !memcmp(got, buf, 32768), "data intact");
    CHECK(lib_free() == REGION - 11u * 4096u, "free %u", lib_free());
    CHECK(lib_find((uint32_t)b) == 1 && lib_find(9999) == LIB_NONE, "find");
}

static void test_6_3_full_then_delete_reclaims(void)
{
    uint32_t i;
    int32_t ids[9], r;
    erase_all();
    lib_mount();
    erases = 0;
    for (i = 0; i < 8; i++) { fill(10 + i, 32768); ids[i] = lib_put("big", buf, 32768); CHECK(ids[i] >= 0, "put %u", i); }
    fill(99, 32768);
    r = lib_put("one too many", buf, 32768);
    CHECK(r == LIB_FULL && lib_count() == 8, "full: %d", r);
    CHECK(lib_free() == 4096 && lib_room() == 4032, "free %u room %u", lib_free(), lib_room());
    fill(98, 4032);
    CHECK(lib_put("small", buf, 4032) >= 0 && lib_free() == 0 && lib_room() == 0, "the last sector used");
    CHECK(erases == 0, "a fresh flash needs no erase: %u", erases);
    fill(97, 1); CHECK(lib_put("tiny", buf, 1) == LIB_FULL, "nothing left");
    for (i = 0; i < 8; i++) { fill(10 + i, 32768); CHECK(lib_read((uint32_t)lib_find((uint32_t)ids[i]), got, sizeof got) == 32768 && !memcmp(got, buf, 32768), "intact %u", i); }
    CHECK(lib_del((uint32_t)ids[3]) == LIB_OK && lib_count() == 8 && lib_free() == 9u * 4096u, "deleted");
    CHECK(lib_del((uint32_t)ids[3]) == LIB_NONE, "delete twice");
    fill(99, 32768);
    r = lib_put("reclaimed", buf, 32768);                  /* erases the dead sectors */
    CHECK(r >= 0 && lib_count() == 9, "reclaimed: %d", r);
    lib_mount();
    CHECK(lib_count() == 9 && lib_entry(0)->id == (uint32_t)r && lib_read(0, got, sizeof got) == 32768 && !memcmp(got, buf, 32768), "after remount");
    {                                           /* the entry at the very end deleted, then remounted */
        uint32_t k;
        for (k = 0; k < lib_count(); k++) if (lib_entry(k)->first + lib_entry(k)->span == LIB_SECT) break;
        CHECK(k < lib_count() && lib_del(lib_entry(k)->id) == LIB_OK, "delete the last entry");
        lib_mount();
        CHECK(lib_count() == 8, "after deleting the end: %u", lib_count());
    }
    CHECK(outside == 0, "nothing outside the library touched");
}

static void test_6_3_prefers_free_sectors_and_73_entries(void)
{
    uint32_t i;
    int32_t a;
    erase_all(); lib_mount(); erases = 0;
    fill(1, 100); a = lib_put("a", buf, 100);
    CHECK(lib_del((uint32_t)a) == LIB_OK, "del");
    fill(2, 100); CHECK(lib_put("b", buf, 100) >= 0 && erases == 0, "a free sector before a dirty one: %u erases", erases);
    erase_all(); lib_mount();
    for (i = 0; i < LIB_SECT; i++) { fill(i, 50); CHECK(lib_put("t", buf, 50) >= 0, "tiny %u", i); }
    CHECK(lib_count() == 73 && lib_put("t", buf, 50) == LIB_FULL, "73 entries, then full");
    CHECK(lib_del(lib_entry(40)->id) == LIB_OK && lib_count() == 72, "delete from a full table");
    fill(7, 50); CHECK(lib_read(0, got, 50) == 50, "a read into exactly its length");
}

static void test_6_4_foreign_and_corrupt_flash(void)
{
    uint32_t i;
    int32_t a, b;
    memset(fl, 0x00, sizeof fl); powered = 1; cut_at = 0;   /* all zero */
    lib_mount();
    CHECK(lib_count() == 0 && lib_free() == REGION, "zeros: empty, all reclaimable");
    for (i = 0; i < REGION; i++) fl[i] = (uint8_t)(i * 7u + (i >> 9));   /* someone else's store */
    memcpy(fl, "COMP", 4); memcpy(fl + 4096, "SLOT", 4); memcpy(fl + 8192, "LIB1", 4);
    lib_mount();
    CHECK(lib_count() == 0, "foreign: empty");
    fill(5, 5000); a = lib_put("mine", buf, 5000);
    CHECK(a >= 0 && lib_count() == 1, "put on foreign data");
    fill(6, 300); b = lib_put("mine too", buf, 300);
    fl[(uint32_t)lib_entry(1)->first * 4096u + 20u] ^= 0x40;  /* a header byte of the first entry flipped */
    lib_mount();
    CHECK(lib_count() == 1 && lib_entry(0)->id == (uint32_t)b, "corrupt record skipped: %u", lib_count());
    fl[(uint32_t)lib_entry(0)->first * 4096u + LIB_HDR + 10u] ^= 1;   /* a data byte flipped */
    lib_mount();
    CHECK(lib_count() == 0, "corrupt data skipped");
    erase_all(); lib_mount();
    CHECK(lib_count() == 0 && lib_free() == REGION, "erased: empty");
    CHECK(outside == 0, "never outside 0x97000-0xDFFFF");
}

static void test_6_4_hostile_calls(void)
{
    char name[40];
    erase_all(); lib_mount();
    fill(1, 10);
    CHECK(lib_put("x", buf, 0) == LIB_BAD && lib_put("x", buf, LIB_MAX + 1) == LIB_BAD, "lengths");
    CHECK(lib_put(0, buf, 10) >= 0 && !strcmp(lib_entry(0)->name, ""), "no name");
    CHECK(lib_put("with space", buf, 10) >= 0 && !strcmp(lib_entry(0)->name, "with space"), "spaces kept");
    lib_mount();
    CHECK(!strcmp(lib_entry(0)->name, "with space"), "spaces kept after remount");
    memset(name, 'n', sizeof name); name[39] = 0; name[1] = '\n'; name[2] = (char)0xC3;
    CHECK(lib_put(name, buf, 10) >= 0 && strlen(lib_entry(0)->name) == 24 && lib_entry(0)->name[1] == '?' && lib_entry(0)->name[2] == '?', "name cleaned: %s", lib_entry(0)->name);
    CHECK(lib_entry(3) == 0 && lib_read(3, got, 100) == LIB_NONE && lib_read(0, got, 9) == LIB_BAD, "bad reads");
    CHECK(lib_del(12345) == LIB_NONE, "unknown id");
    powered = 0;
    CHECK(lib_put("x", buf, 10) == LIB_EIO && lib_del(lib_entry(0)->id) == LIB_EIO && lib_read(0, got, 100) == LIB_EIO, "dead flash");
    powered = 1;
}

/* ---- 6.2: random operations, a power cut at a random erase or write each run ---- */
typedef struct { uint32_t id, len, seed; } m_t;
static m_t model[80];
static uint32_t nmodel;

static int model_matches(int put_in_flight, uint32_t maybe_seed, uint32_t maybe_len, int maybe_gone_id)
{
    uint32_t i, extra = 0;
    for (i = 0; i < nmodel; i++) {
        int k = lib_find(model[i].id);
        if (k < 0) { if ((int)model[i].id == maybe_gone_id) continue; return 0; }
        fill(model[i].seed, model[i].len);
        if (lib_read((uint32_t)k, got, sizeof got) != (int)model[i].len || memcmp(got, buf, model[i].len)) return 0;
    }
    for (i = 0; i < lib_count(); i++) {
        uint32_t j, known = 0;
        for (j = 0; j < nmodel; j++) known |= lib_entry(i)->id == model[j].id;
        if (known) continue;
        if (!put_in_flight || extra++) return 0;  /* only the put in flight may appear, and complete */
        fill(maybe_seed, maybe_len);
        if (lib_read(i, got, sizeof got) != (int)maybe_len || memcmp(got, buf, maybe_len)) return 0;
    }
    return 1;
}

static void test_6_2_power_cut_anywhere(void)
{
    uint32_t run, bad = 0, cuts = 0;
    for (run = 0; run < 1000; run++) {
        uint32_t op, nops = 8 + rnd() % 20;
        rnd_state = run * 7919u + 3u;
        erase_all();
        if (run % 5 == 4) memset(fl, 0x00, sizeof fl);
        lib_mount();
        nmodel = 0;
        cut_at = 1 + rnd() % 30;
        ops = 0;
        for (op = 0; op < nops; op++) {
            uint32_t kind = rnd() % 10;
            int32_t r;
            int inflight_put = 0, gone = -1;
            uint32_t seed = rnd(), len = rnd() % 5 == 0 ? 20000 + rnd() % 12769 : 1 + rnd() % 6000;
            if (kind < 6) {
                fill(seed, len);
                r = lib_put("p", buf, len);
                if (r >= 0) { model[nmodel].id = (uint32_t)r; model[nmodel].len = len; model[nmodel].seed = seed; nmodel++; }
                inflight_put = r < 0 && r != LIB_FULL;
            } else if (kind < 9 && nmodel) {
                uint32_t k = rnd() % nmodel;
                gone = (int)model[k].id;
                r = lib_del(model[k].id);
                if (r == LIB_OK) { model[k] = model[--nmodel]; gone = -1; }
            } else {
                lib_mount();
            }
            if (cut_hit) {                      /* reboot */
                cuts++;
                powered = 1; cut_hit = 0; cut_at = 0;
                lib_mount();
                if (!model_matches(inflight_put, seed, len, gone)) { bad++; if (bad < 4) printf("run %u op %u: library differs after the cut\n", run, op); }
                {                               /* and the next put works */
                    uint32_t i;
                    int32_t nr;
                    for (i = 0; i < lib_count(); i++) {   /* (what survived is now committed) */
                        uint32_t j, known = 0;
                        for (j = 0; j < nmodel; j++) known |= lib_entry(i)->id == model[j].id;
                        if (!known) { model[nmodel].id = lib_entry(i)->id; model[nmodel].len = len; model[nmodel].seed = seed; nmodel++; }
                    }
                    for (i = 0; i < nmodel;) { if (lib_find(model[i].id) < 0) model[i] = model[--nmodel]; else i++; }
                    fill(seed + 1, 777);
                    nr = lib_put("after", buf, 777);
                    if (nr >= 0) { model[nmodel].id = (uint32_t)nr; model[nmodel].len = 777; model[nmodel].seed = seed + 1; nmodel++; }
                    else if (nr != LIB_FULL) { bad++; printf("run %u: put after the cut failed %d\n", run, nr); }
                }
            }
        }
        lib_mount();
        if (!model_matches(0, 0, 0, -1)) { bad++; if (bad < 4) printf("run %u: library differs at the end\n", run); }
    }
    CHECK(bad == 0 && cuts > 500, "%u bad of 1000 runs (%u cuts)", bad, cuts);
    CHECK(outside == 0, "nothing outside the library touched");
}

/* ---- 52.4: a power cut during a delete (its one write, every partial length): the library mounts, the piece either
 * whole or gone, the others intact, and the next put works ---- */
static void test_52_4_power_cut_mid_delete(void)
{
    uint32_t run, victim, k;
    for (run = 0; run < 64; run++) {
        int32_t id[3];
        erase_all();
        lib_mount();
        for (k = 0; k < 3; k++) { fill(100 + k, 2000 + 700 * k); id[k] = lib_put("p", buf, 2000 + 700 * k); }
        victim = run % 3u;
        rnd_state = run * 31u + 7u;             /* (the cut keeps rnd() % 4 of the delete's 4 bytes) */
        cut_at = 1; ops = 0;
        CHECK(lib_del((uint32_t)id[victim]) == LIB_EIO && cut_hit, "run %u: the cut hit the delete", run);
        powered = 1; cut_hit = 0; cut_at = 0;
        lib_mount();
        for (k = 0; k < 3; k++) {
            int i = lib_find((uint32_t)id[k]);
            if (k == victim && i < 0) continue;
            fill(100 + k, 2000 + 700 * k);
            CHECK(i >= 0 && lib_read((uint32_t)i, got, sizeof got) == (int)(2000 + 700 * k) && !memcmp(got, buf, 2000 + 700 * k),
                  "run %u: piece %u after the cut", run, k);
        }
        fill(9, 500);
        CHECK(lib_put("q", buf, 500) >= 0, "run %u: a put after the cut", run);
        if (lib_find((uint32_t)id[victim]) >= 0) CHECK(lib_del((uint32_t)id[victim]) == LIB_OK, "run %u: deleted again", run);
    }
}

/* ---- 47.3: a power cut while a long piece is written straight to flash (lib_w*): at any erase or write, the
 * library mounts clean after it: no entry for it, the others intact, the free space as before it began, and the next
 * long piece goes in whole ---- */
static uint8_t lbuf[LIB_LONG_MAX], lgot[LIB_LONG_MAX];
static void lfill(uint32_t seed, uint32_t n) { uint32_t i, x = seed * 2654435761u + 7u; for (i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; lbuf[i] = (uint8_t)(x >> 24); } }
static int32_t long_put(const char *name, uint32_t n)   /* the long path, as xfer.c drives it: 256 B a frame */
{
    uint32_t off;
    int rc = lib_wbegin(n);
    if (rc != LIB_OK) return rc;
    for (off = 0; off < n; off += 256u)
        if ((rc = lib_wdata(off, lbuf + off, n - off < 256u ? n - off : 256u)) != LIB_OK) return rc;
    return lib_wend(name);
}
static int long_intact(uint32_t i, uint32_t n)
{
    uint32_t off;
    if (!lib_entry(i) || lib_entry(i)->len != n) return 0;
    for (off = 0; off < n; off += 1000u) if (lib_pread(i, off, lgot + off, n - off < 1000u ? n - off : 1000u)) return 0;
    return !memcmp(lgot, lbuf, n);
}

static void test_47_3_power_cut_mid_long_put(void)
{
    uint32_t run, cuts = 0;
    for (run = 0; run < 300; run++) {
        int32_t a, b, d, id;
        uint32_t free0, k, had;
        erase_all();
        if (run % 2u) memset(fl, 0x00, sizeof fl);   /* (all dirty: each sector erased as the data reaches it) */
        lib_w_on = 0;
        lib_mount();
        fill(1, 3000); a = lib_put("a", buf, 3000);
        fill(2, 20000); d = lib_put("gone", buf, 20000);   /* deleted: dirty sectors the long piece may need erased */
        fill(3, 900); b = lib_put("b", buf, 900);
        CHECK(a >= 0 && b >= 0 && d >= 0 && lib_del((uint32_t)d) == LIB_OK, "run %u: set up", run);
        free0 = lib_free();
        lfill(run, 50000);
        rnd_state = run * 977u + 1u;
        cut_at = 1 + run % 230u; ops = 0;      /* (~200 writes and the erases: the cut lands anywhere, header included) */
        id = long_put("long", 50000);
        if (!cut_hit) {
            CHECK(id >= 0 && long_intact((uint32_t)lib_find((uint32_t)id), 50000), "run %u: no cut: whole", run);
            continue;
        }
        cuts++;
        powered = 1; cut_hit = 0; cut_at = 0;   /* reboot: RAM forgets the put in progress */
        lib_w_on = 0;
        lib_mount();
        had = lib_count() == 3u;                /* (a cut past the header's first 48 B: committed, so whole) */
        if (had) { k = (uint32_t)lib_find(lib_entry(0)->id); CHECK(!strcmp(lib_entry(0)->name, "long") && long_intact(k, 50000), "run %u: committed: whole", run); }
        CHECK(lib_count() == 2u + had && lib_find((uint32_t)a) >= 0 && lib_find((uint32_t)b) >= 0, "run %u: no entry for it: %u", run, lib_count());
        fill(1, 3000); CHECK(lib_read((uint32_t)lib_find((uint32_t)a), got, sizeof got) == 3000 && !memcmp(got, buf, 3000), "run %u: a intact", run);
        fill(3, 900); CHECK(lib_read((uint32_t)lib_find((uint32_t)b), got, sizeof got) == 900 && !memcmp(got, buf, 900), "run %u: b intact", run);
        if (!had) CHECK(lib_free() == free0, "run %u: free as before %u / %u", run, lib_free(), free0);
        lfill(run + 1000u, 50000);
        id = long_put("next", 50000);
        CHECK(id >= 0 && (k = (uint32_t)lib_find((uint32_t)id), long_intact(k, 50000)), "run %u: the next long piece whole", run);
        lib_mount();
        CHECK(lib_count() == 3u + had && long_intact((uint32_t)lib_find((uint32_t)id), 50000), "run %u: and after a remount", run);
    }
    CHECK(cuts > 250, "cuts %u", cuts);
    CHECK(outside == 0, "nothing outside the library touched");
}

/* ---- 47.1: the long path's own calls ---- */
static void test_47_1_long_entries_and_their_run(void)
{
    int32_t id, s;
    uint32_t span = (LIB_HDR + 50000u + 4095u) / 4096u;
    erase_all(); lib_w_on = 0; lib_mount();
    CHECK(lib_wbegin(0) == LIB_BAD && lib_wbegin(LIB_LONG_MAX + 1u) == LIB_BAD, "lengths");
    CHECK(lib_wdata(0, lbuf, 10) == LIB_BAD && lib_wend("x") == LIB_BAD, "nothing begun");
    lfill(5, 50000);
    CHECK(lib_wbegin(50000) == LIB_OK && lib_w_span == span, "a run of %u sectors kept", span);
    CHECK(lib_wdata(49990, lbuf, 11) == LIB_BAD, "past its end");
    fill(4, 2000);                              /* a put meanwhile (a SAVE on the FM-1) passes the run by */
    s = lib_put("meanwhile", buf, 2000);
    CHECK(s >= 0 && (uint32_t)lib_entry(0)->first - lib_w_first >= lib_w_span, "a put meanwhile lands outside the run");
    CHECK(long_put("long", 50000) >= 0, "long put");   /* (a new begin: the old run dropped) */
    id = (int32_t)lib_entry(0)->id;
    CHECK(lib_count() == 2 && long_intact(0, 50000) && lib_entry(0)->span == span && !strcmp(lib_entry(0)->name, "long"), "one entry");
    lib_mount();
    CHECK(lib_count() == 2 && lib_entry(0)->id == (uint32_t)id && long_intact(0, 50000), "after a remount");
    CHECK(lib_read(0, got, LIB_MAX) == LIB_BAD, "too long to read whole");
    CHECK(lib_del((uint32_t)id) == LIB_OK && lib_free() == REGION - 4096u, "deleted: its sectors free");
    lfill(6, 50000);
    CHECK(lib_wbegin(50000) == LIB_OK && lib_wdata(0, lbuf, 5000) == LIB_OK && lib_wabort() == LIB_OK && !lib_w_on, "abort");
    CHECK(lib_count() == 1 && lib_free() == REGION - 4096u, "abort: nothing kept, the free space as before");
}

/* ---- 61.3: the library never erases or writes below 0x97000 or at / past 0xE0000 (the updater's staging, ota.c; the
 * flash driver's own guard allows that area for the updater, so only the library's bounds keep it out). Driven to both
 * ends: one long piece over the whole library on dirty flash (every sector erased), deleted, then 73 one-sector pieces
 * (every sector erased again), then hostile calls. Every erase / write asked for is recorded, refused or not. ---- */
static void test_61_3_library_stays_in_0x97000_to_0xDFFFF(void)
{
    uint32_t off, i;
    int32_t id;
    CHECK(LIB_AT == 0x97000u && LIB_AT + LIB_SECT * 4096u == 0xE0000u && FL_OTA_LO == 0xE0000u,
          "the map: library 0x97000-0xDFFFF, the updater's staging at 0xE0000");
    erase_all(); memset(fl, 0x00, sizeof fl);    /* all dirty */
    lib_w_on = 0; lib_mount();
    outside = 0; lo_touch = ~0ull; hi_touch = 0;
    lfill(61, 60000);
    CHECK(lib_wbegin(LIB_LONG_MAX) == LIB_OK && lib_w_first == 0 && lib_w_span == LIB_SECT, "one piece, the whole library");
    for (off = 0; off < LIB_LONG_MAX; off += 256u)
        if (lib_wdata(off, lbuf + off % 59904u, LIB_LONG_MAX - off < 256u ? LIB_LONG_MAX - off : 256u) != LIB_OK) break;
    CHECK(off >= LIB_LONG_MAX, "written to its last byte: %u", off);
    CHECK(lib_wdata(LIB_LONG_MAX, lbuf, 1) == LIB_BAD && lib_wdata(0xFFFFFF00u, lbuf, 256) == LIB_BAD, "past its end: refused");
    id = lib_wend("whole");
    CHECK(id >= 0 && lib_count() == 1 && lib_free() == 0, "committed: %d", id);
    CHECK(lib_del((uint32_t)id) == LIB_OK, "deleted");
    for (i = 0; i < LIB_SECT; i++) { fill(i, 4032); CHECK(lib_put("s", buf, 4032) >= 0, "sector-sized piece %u", i); }
    fill(1, 1);
    CHECK(lib_put("x", buf, 1) == LIB_FULL && lib_wbegin(1) == LIB_FULL && lib_wbegin(LIB_LONG_MAX + 1u) == LIB_BAD,
          "full: nothing more, nothing past the end");
    CHECK(outside == 0, "no erase / write outside the library asked for");
    CHECK(lo_touch == 0x97000u, "the lowest touched: %llx", (unsigned long long)lo_touch);
    CHECK(hi_touch == 0xE0000u, "the highest end: %llx (the updater's staging starts at 0xE0000)", (unsigned long long)hi_touch);
}

/* ---- US-63: a long piece fits whenever the free space adds up: entries move down into the gaps first ---- */
static uint8_t snap[REGION];
static uint32_t frag_n;                          /* the pieces fragment() left: */
static int32_t frag_id[LIB_SECT];
static uint32_t frag_len[LIB_SECT], frag_seed[LIB_SECT];

/* 24 pairs: a 1-sector piece, then a 2-sector one; the 2-sector ones deleted: 24 one-sector pieces, 48 sectors free in
 * gaps of 2 (and 1 at the end): no run longer than 2 */
static void fragment(void)
{
    uint32_t i;
    int32_t big[24];
    erase_all(); lib_w_on = 0; hold = 0; lib_mount();
    frag_n = 0;
    for (i = 0; i < 24u; i++) {
        frag_seed[frag_n] = 300u + i; frag_len[frag_n] = 500u + 100u * i;
        fill(frag_seed[frag_n], frag_len[frag_n]);
        frag_id[frag_n] = lib_put(i % 2u ? "odd" : "even", buf, frag_len[frag_n]);
        frag_n++;
        fill(900u + i, 6000); big[i] = lib_put("big", buf, 6000);
    }
    for (i = 0; i < 24u; i++) lib_del((uint32_t)big[i]);
}

static int frag_intact(void)                    /* every piece fragment() left, once, whole, its id and name */
{
    uint32_t i, k, seen;
    for (i = 0; i < frag_n; i++) {
        int x = lib_find((uint32_t)frag_id[i]);
        for (k = 0, seen = 0; k < lib_count(); k++) seen += lib_entry(k)->id == (uint32_t)frag_id[i];
        fill(frag_seed[i], frag_len[i]);
        if (x < 0 || seen != 1u || strcmp(lib_entry((uint32_t)x)->name, i % 2u ? "odd" : "even") ||
            lib_read((uint32_t)x, got, sizeof got) != (int)frag_len[i] || memcmp(got, buf, frag_len[i])) return 0;
    }
    return 1;
}

static void test_63_1_fragmented_library_long_put_after_tidying(void)
{
    uint32_t n = 47u * 4096u - LIB_HDR, i, order[LIB_SECT];
    int32_t id;
    fragment();
    CHECK(frag_n == 24u && lib_count() == 24u && lib_free() == 49u * 4096u && frag_intact(), "set up: %u free", lib_free());
    for (i = 0; i < 24u; i++) order[i] = lib_entry(i)->id;
    CHECK(lib_fit(47) < 0 && lib_room() == 49u * 4096u - LIB_HDR, "no run of 47, but room after tidying: %u", lib_room());
    lfill(63, n);
    memcpy(snap, fl, REGION);                   /* music plays: no tidying, nothing changed */
    hold = 1; tidied = 0;
    CHECK(lib_wbegin(n) == LIB_FULL && !lib_w_on && tidied == 0 && !memcmp(snap, fl, REGION), "while playing: refused, nothing changed");
    fill(1, 20000);
    CHECK(lib_put("p", buf, 20000) == LIB_FULL && !memcmp(snap, fl, REGION), "a put that needs tidying too");
    hold = 0;
    id = long_put("long", n);
    CHECK(id >= 0 && tidied == 1u, "stored after tidying: %d (%u)", id, tidied);
    CHECK(lib_count() == 25u && long_intact((uint32_t)lib_find((uint32_t)id), n) && !strcmp(lib_entry(0)->name, "long"), "it reads back whole");
    CHECK(frag_intact(), "every other piece: whole, once, its id and name");
    for (i = 0; i < 24u; i++) CHECK(lib_entry(i + 1u)->id == order[i], "LIBRARY's order kept: %u", i);
    lib_mount();
    CHECK(lib_count() == 25u && frag_intact() && long_intact((uint32_t)lib_find((uint32_t)id), n), "after a remount");
    CHECK(lib_free() == 2u * 4096u && lib_room() == 2u * 4096u - LIB_HDR, "free %u room %u", lib_free(), lib_room());
    /* room is the truth: room bytes fit, one more does not and changes nothing */
    fragment();
    n = lib_room();
    memcpy(snap, fl, REGION);
    lfill(64, n + 1u);
    CHECK(long_put("over", n + 1u) == LIB_FULL && !memcmp(snap, fl, REGION) && frag_intact(), "room + 1: full, nothing changed");
    CHECK(long_put("exact", n) >= 0 && frag_intact() && lib_free() == 0 && lib_room() == 0, "room exactly: stored");
    /* the limit: 2-sector pieces with 1-sector gaps cannot move (a move never overlaps itself): room says so (the gap
     * at the end and the free last sector: 2) */
    erase_all(); lib_mount();
    {
        int32_t one[24];
        for (i = 0; i < 24u; i++) { fill(i, 5000); CHECK(lib_put("two", buf, 5000) >= 0, "two %u", i); fill(i, 100); one[i] = lib_put("one", buf, 100); }
        for (i = 0; i < 24u; i++) lib_del((uint32_t)one[i]);
    }
    CHECK(lib_free() == 25u * 4096u && lib_room() == 2u * 4096u - LIB_HDR, "gaps of 1: room the last two sectors: %u", lib_room());
    memcpy(snap, fl, REGION);
    lfill(65, 40000); tidied = 0;
    CHECK(long_put("no", 40000) == LIB_FULL && tidied == 0 && !memcmp(snap, fl, REGION), "cannot gather: full, nothing changed");
    CHECK(outside == 0, "nothing outside the library touched");
}

/* a power cut at every erase and write of the tidying a long put needs (and then at every 5th of its own writes):
 * after a reboot each piece there before is there once, whole; no twin comes back after a delete; the next long put
 * goes in */
static void test_63_2_power_cut_at_every_erase_and_write_while_tidying(void)
{
    uint32_t n = 40u * 4096u - LIB_HDR, total, tidy, at, bad = 0, runs = 0, twins = 0, had;
    int32_t id;
    fragment();
    lfill(66, n);
    cut_at = 0xFFFFFFFFu; ops = 0;              /* (counted: every erase and write it takes) */
    tidied = 0;
    CHECK(lib_wbegin(n) == LIB_OK && tidied == 1u, "it tidies");
    tidy = ops;                                 /* (lib_wbegin: the tidying, every move) */
    lib_wabort();
    fragment();
    cut_at = 0xFFFFFFFFu; ops = 0;
    CHECK(long_put("long", n) >= 0, "no cut: stored");
    total = ops;
    CHECK(tidy > 60u && total > tidy + 600u, "ops %u, tidying %u", total, tidy);
    for (at = 1; at <= total; at += at <= tidy + 2u ? 1u : 5u) {
        runs++;
        fragment();
        rnd_state = at * 2654435761u + 9u;
        cut_at = at; ops = 0;
        id = long_put("long", n);
        if (!cut_hit) { bad++; printf("63.2 cut %u: not hit (%d)\n", at, id); continue; }
        powered = 1; cut_hit = 0; cut_at = 0; lib_w_on = 0;   /* reboot */
        lib_mount();
        twins += lib_ndup > 0u;                 /* (cut between a copy's header and the old one's dead word) */
        had = lib_count() == 25u;               /* (the long piece's header written: committed) */
        if (!frag_intact() || lib_count() != 24u + had || (had && !long_intact(0, n))) {
            bad++; if (bad < 5) printf("63.2 cut %u of %u: the library differs (%u entries)\n", at, total, lib_count());
            continue;
        }
        if (!had && ((id = long_put("again", n)) < 0 || !long_intact((uint32_t)lib_find((uint32_t)id), n) || !frag_intact())) {
            bad++; if (bad < 5) printf("63.2 cut %u: the next long put %d\n", at, id);
            continue;
        }
        while (lib_count()) if (lib_del(lib_entry(0)->id) != LIB_OK) break;
        lib_mount();
        if (lib_count()) { bad++; if (bad < 5) printf("63.2 cut %u: %u came back after deleting all\n", at, lib_count()); }
    }
    CHECK(bad == 0 && runs > tidy && twins > 0u, "%u bad of %u cuts (%u in the tidying, %u left twins)", bad, runs, tidy, twins);
    printf("63.2: %u cuts (at each of the tidying's %u erases / writes), %u left a twin\n", runs, tidy, twins);
    CHECK(outside == 0, "nothing outside the library touched");
}

int main(void)
{
    test_6_1_put_remount_newest_first();
    test_6_3_full_then_delete_reclaims();
    test_6_3_prefers_free_sectors_and_73_entries();
    test_6_4_foreign_and_corrupt_flash();
    test_6_4_hostile_calls();
    test_6_2_power_cut_anywhere();
    test_52_4_power_cut_mid_delete();
    test_47_1_long_entries_and_their_run();
    test_47_3_power_cut_mid_long_put();
    test_61_3_library_stays_in_0x97000_to_0xDFFFF();
    test_63_1_fragmented_library_long_put_after_tidying();
    test_63_2_power_cut_at_every_erase_and_write_while_tidying();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
