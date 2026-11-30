/* SPDX-License-Identifier: GPL-3.0-only */
/* US-7: xfer.c through its interface (frames in, frames out) with the real library on a RAM flash. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "piece.h"
#include "store.h"

static uint8_t fl[LIB_SECT * 4096u];
static int broken;                              /* 1: erases and writes fail */
static int sim_read(uint32_t off, void *p, uint32_t n) { if (off < LIB_AT || off - LIB_AT + n > sizeof fl) return -1; memcpy(p, fl + (off - LIB_AT), n); return 0; }
static int sim_erase(uint32_t off) { if (broken || off < LIB_AT || off - LIB_AT >= sizeof fl) return -1; memset(fl + (off - LIB_AT), 0xFF, 4096); return 0; }
static int sim_write(uint32_t off, const void *p, uint32_t n) { uint32_t i; if (broken || off < LIB_AT || off - LIB_AT + n > sizeof fl) return -1; for (i = 0; i < n; i++) fl[(off - LIB_AT) + i] &= ((const uint8_t *)p)[i]; return 0; }
#define LIB_READ(off, p, n) sim_read(off, p, n)
#define LIB_ERASE(off) sim_erase(off)
#define LIB_WRITE(off, p, n) sim_write(off, p, n)
#include "lib.c"

static uint8_t sent[400][400];
static uint32_t sent_n[400], nsent;
static void cap(const uint8_t *p, uint32_t n) { if (nsent < 400u && n <= 400u) { memcpy(sent[nsent], p, n); sent_n[nsent] = n; } nsent++; }
#define XFER_SEND(p, n) cap(p, n)
#define XF_POOL
#include "xfer.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t now;
static int playing;
static uint8_t rp[300];                         /* the last reply: cmd, payload */
static uint32_t rcmd, rlen;

static int send_raw(const uint8_t *f, uint32_t n)
{
    uint32_t before;
    int ours;
    if (nsent >= 400u) nsent = 0;               /* (US-47: a long put sends more frames than are kept) */
    before = nsent;
    ours = xfer_frame(f, n, now, playing);
    rcmd = 0; rlen = 0;
    if (nsent > before) {
        const uint8_t *w = sent[nsent - 1u];
        uint32_t wn = sent_n[nsent - 1u];
        int32_t d;
        CHECK(w[0] == 0xF0 && w[wn - 1] == 0xF7 && w[1] == 0x7D && w[2] == 0x46 && w[3] == 0x31, "reply framing");
        d = xf_unpack7(w + 5, wn - 6u, rp, sizeof rp);
        CHECK(d >= 4 && lib_crc(0, rp, (uint32_t)d - 4u) == xf_rd32(rp + d - 4), "reply CRC");
        rcmd = w[4]; rlen = (uint32_t)d - 4u;
    }
    return ours;
}
static void send(uint32_t cmd, const uint8_t *pay, uint32_t n)
{
    uint8_t raw[300], f[400];
    uint32_t w;
    if (n) memcpy(raw, pay, n);
    xf_wr32(raw + n, lib_crc(0, raw, n));
    f[0] = 0x7D; f[1] = 0x46; f[2] = 0x31; f[3] = (uint8_t)cmd;
    w = 4u + xf_pack7(raw, n + 4u, f + 4);
    send_raw(f, w);
}
static void send32(uint32_t cmd, uint32_t v) { uint8_t p[4]; xf_wr32(p, v); send(cmd, p, 4); }
static int nak(uint32_t code) { return rcmd == 0x7F && rlen == 2 && rp[1] == code; }

/* a valid piece of exactly `size` bytes (filler notes; size >= 68 and (size - 68) % 6 == 0) */
static uint8_t pc[PIECE_MAX_BYTES];
static uint32_t make_piece(uint32_t size, uint32_t seed)
{
    uint32_t nev = (size - 68u) / 6u, i, off = 64;
    memset(pc, 0, sizeof pc);
    memcpy(pc, "F1P1", 4); pc[4] = 1; pc[5] = 1; pc[8] = 0xB0; pc[9] = 0x04; pc[10] = 96;
    xf_wr32(pc + 12, 96u * 4u * 999u);
    snprintf((char *)pc + 16, 24, "piece %u", seed);
    xf_wr32(pc + 40, size);
    pc[48] = ROLE_LEAD; pc[49] = 255; pc[50] = 100; pc[51] = 64;
    xf_wr32(pc + 56, nev); xf_wr32(pc + 60, 64);
    for (i = 0; i < nev; i++, off += 6u) { pc[off] = (uint8_t)(i ? 60 : 0); pc[off + 2] = 30; pc[off + 4] = (uint8_t)(36 + (i * 7u + seed) % 60u); pc[off + 5] = 100; }
    xf_wr32(pc + off, piece_crc32(pc, off));
    return size;
}

static int put(const uint8_t *b, uint32_t n)   /* BEGIN, DATA..., END; the END reply's cmd */
{
    uint32_t off = 0;
    send32(0x03, n);
    if (rcmd != 0x43) return -1;
    while (off < n) {
        uint8_t p[4 + XF_CHUNK];
        uint32_t c = n - off > XF_CHUNK ? XF_CHUNK : n - off;
        xf_wr32(p, off); memcpy(p + 4, b + off, c);
        send(0x04, p, 4 + c);
        if (rcmd != 0x44 || xf_rd32(rp) != off + c) return -2;
        off += c;
    }
    send(0x05, 0, 0);
    return (int)rcmd;
}

static void fresh(void) { memset(fl, 0xFF, sizeof fl); lib_w_on = 0; xf_long = 0; lib_mount(); xf_state = XS_IDLE; xf_expired = 0; now = 1000; playing = 0; }

static void test_7_1_put_32k_then_get(void)
{
    uint32_t n = make_piece(32768 - (32768 - 68) % 6, 1), id, off = 0;
    static uint8_t back[PIECE_MAX_BYTES];
    fresh();
    CHECK(n > 32700 && piece_check(pc, n) == PE_OK, "test piece");
    CHECK(put(pc, n) == 0x45 && rlen == 4, "saved: reply %02X", rcmd);
    id = xf_rd32(rp);
    CHECK(lib_count() == 1 && lib_entry(0)->id == id && !strcmp(lib_entry(0)->name, "piece 1") && xf_changed, "in the library");
    while (off < n) {
        uint8_t q[8];
        xf_wr32(q, id); xf_wr32(q + 4, off);
        send(0x07, q, 8);
        CHECK(rcmd == 0x47 && xf_rd32(rp) == off && rlen > 4, "get at %u", off);
        if (rcmd != 0x47) break;
        memcpy(back + off, rp + 4, rlen - 4);
        off += rlen - 4;
    }
    CHECK(off == n && !memcmp(back, pc, n), "get returns identical bytes");
    send(0x01, 0, 0);
    CHECK(rcmd == 0x41 && rp[0] == 2 && rp[1] == 1 && xf_rd32(rp + 2) == lib_free() && xf_rd32(rp + 6) == lib_room() && rp[10] == 0, "info");
    { uint8_t i0 = 0; send(0x02, &i0, 1); }
    CHECK(rcmd == 0x42 && rp[0] == 0 && xf_rd32(rp + 1) == id && xf_rd32(rp + 5) == n && !memcmp(rp + 9, "piece 1", 8), "list");
    send32(0x06, id);
    CHECK(rcmd == 0x46 && lib_count() == 0, "delete");
}

static void test_7_2_staged_while_playing(void)
{
    uint32_t n = make_piece(68 + 6 * 100, 2);
    fresh();
    playing = 1;
    CHECK(put(pc, n) == 0x4F && lib_count() == 0, "staged, not yet in flash");
    send(0x01, 0, 0);
    CHECK(rp[10] == 3, "info: playing + staged");
    make_piece(68 + 6 * 10, 3);                 /* 34.4: a second put while one is staged: the newer wins (was busy) */
    CHECK(put(pc, 68 + 6 * 10) == 0x4F && xf_state == XS_STAGED && xf_puts == 2u && lib_count() == 0, "the newer staged");
    nsent = 0;
    xfer_poll(now += 10, 1);
    CHECK(nsent == 0 && lib_count() == 0, "still playing: nothing written");
    xfer_poll(now += 10, 0);
    CHECK(nsent == 1 && lib_count() == 1 && !strcmp(lib_entry(0)->name, "piece 3"), "stopped: the newer saved, once");
    { const uint8_t *w = sent[0]; int32_t d = xf_unpack7(w + 5, sent_n[0] - 6, rp, sizeof rp); CHECK(w[4] == 0x45 && d == 8 && xf_rd32(rp) == lib_entry(0)->id, "SAVED id sent unasked"); }
    CHECK(put(pc, 68 + 6 * 10) == 0x4F, "staged again");   /* 34.4: a put begun and given up drops it; nothing saved */
    send32(0x03, 128);
    send(0x08, 0, 0);
    CHECK(rcmd == 0x48 && xf_state == XS_IDLE, "abort: idle");
    nsent = 0;
    xfer_poll(now += 10, 0);
    CHECK(nsent == 0 && lib_count() == 1, "nothing more saved");
    playing = 0;
    make_piece(68 + 6 * 10, 4);
    { int r = put(pc, 68 + 6 * 10); CHECK(r == 0x45, "next put works: %d / %02X %u", r, rcmd, rlen ? rp[1] : 0); }
}

static void test_7_4_hostile(void)
{
    uint8_t f[64], p[300];
    uint32_t n = make_piece(68 + 6 * 200, 5);
    fresh();
    nsent = 0;
    { static const uint8_t upd[] = {0x00, 0x20, 0x59, 0x11, 0x00}, uboot[] = {0x22, 0x24, 0x35, 0x7D}, other[] = {0x7D, 0x00, 0x01, 0x02, 0x03};
      CHECK(!send_raw(upd, sizeof upd) && !send_raw(uboot, sizeof uboot) && !send_raw(other, sizeof other) && nsent == 0, "other SysEx: not ours, no reply"); }
    f[0] = 0x7D; f[1] = 0x46; f[2] = 0x31; f[3] = 0x01; f[4] = 0x00; f[5] = 0x10; f[6] = 0x20; f[7] = 0x30; f[8] = 0x40;
    CHECK(send_raw(f, 9) && nak(XF_EFRAME), "bad CRC");
    f[5] = 0x90;
    CHECK(send_raw(f, 9) && nak(XF_EFRAME), "a byte with bit 7");
    CHECK(send_raw(f, 4) && nak(XF_EFRAME), "no payload");
    send(0x55, 0, 0); CHECK(nak(XF_ECMD), "unknown command");
    send32(0x03, LIB_LONG_MAX + 1u); CHECK(nak(XF_ESIZE), "oversize (US-47: past the whole library)");
    send32(0x03, 10); CHECK(nak(XF_ESIZE), "undersize");
    send32(0x03, PIECE_HDR); CHECK(rcmd == 0x43, "a header-sized piece may begin"); send(0x08, 0, 0);
    send32(0x03, PIECE_HDR - 1u); CHECK(nak(XF_ESIZE), "one byte under a header");
    send(0x03, p, 2); CHECK(nak(XF_ESIZE), "short begin");
    xf_wr32(p, 0); memcpy(p + 4, pc, 8); send(0x04, p, 12); CHECK(nak(XF_ENOPUT), "data with no put");
    send(0x05, 0, 0); CHECK(nak(XF_ENOPUT), "end with no put");
    send32(0x03, n); CHECK(rcmd == 0x43, "begin");
    xf_wr32(p, 256); memcpy(p + 4, pc + 256, 256); send(0x04, p, 260); CHECK(nak(XF_ESEQ), "missing chunk");
    xf_wr32(p, 0); memcpy(p + 4, pc, 256); send(0x04, p, 260); CHECK(rcmd == 0x44, "first chunk");
    send(0x04, p, 260); CHECK(rcmd == 0x44 && xf_rd32(rp) == 256, "same chunk twice: answered again (an answer lost)");
    send(0x04, p, 4); CHECK(nak(XF_EFRAME), "a chunk of nothing");
    send(0x05, 0, 0); CHECK(nak(XF_ESHORT), "end before all data");
    xf_wr32(p, 256); memset(p + 4, 0, 256); send(0x04, p, 260); xf_wr32(p, 512); send(0x04, p, 260);
    xf_wr32(p, 768); send(0x04, p, 260); xf_wr32(p, 1024); send(0x04, p, 4 + n - 1024); CHECK(rcmd == 0x44 && xf_rd32(rp) == n, "rest");
    xf_wr32(p, n); send(0x04, p, 5); CHECK(nak(XF_ESIZE), "past the end");
    send(0x05, 0, 0); CHECK(nak(XF_EPIECE) && lib_count() == 0, "not a valid piece: nothing committed");
    send32(0x03, n); send(0x08, 0, 0); CHECK(rcmd == 0x48, "abort");
    xf_wr32(p, 0); send(0x04, p, 10); CHECK(nak(XF_ENOPUT), "data after abort");
    send32(0x03, n); xfer_poll(now + 4000, 0); xf_wr32(p, 0); memcpy(p + 4, pc, 256); now += 4000; send(0x04, p, 260);
    CHECK(rcmd == 0x44, "4 s apart is fine");
    xfer_poll(now + 5001, 0); now += 5001;
    send(0x04, p, 260); CHECK(nak(XF_ETIMEOUT), "idle 5 s: timed out");
    send(0x05, 0, 0); CHECK(nak(XF_ETIMEOUT), "end after timeout");
    CHECK(lib_count() == 0, "nothing committed");
    CHECK(put(pc, n) == 0x45 && lib_count() == 1, "the next put works");
    send32(0x06, 999); CHECK(nak(XF_ENONE), "delete unknown");
    send(0x06, p, 3); CHECK(nak(XF_ENONE), "delete, short id");
    { uint8_t q[8]; xf_wr32(q, 999); xf_wr32(q + 4, 0); send(0x07, q, 8); CHECK(nak(XF_ENONE), "get unknown");
      xf_wr32(q, lib_entry(0)->id); xf_wr32(q + 4, n + 1); send(0x07, q, 8); CHECK(nak(XF_ESIZE), "get past the end");
      xf_wr32(q + 4, n); send(0x07, q, 8); CHECK(rcmd == 0x47 && rlen == 4, "get at the end: empty");
      send(0x07, q, 4); CHECK(nak(XF_ENONE), "get, short"); }
    { uint8_t i1 = 1; send(0x02, &i1, 1); CHECK(nak(XF_ENONE), "list past the end"); send(0x02, p, 2); CHECK(nak(XF_EFRAME), "list, bad"); }
    broken = 1;                                 /* the flash refuses erases and writes */
    CHECK(put(pc, n) == 0x7F && nak(XF_EIO), "flash failing: EIO");
    send32(0x06, lib_entry(0)->id); CHECK(nak(XF_EIO), "delete on failing flash: EIO");
    broken = 0;
    { uint8_t big[600]; memset(big, 0x01, sizeof big); big[0] = 0x7D; big[1] = 0x46; big[2] = 0x31; big[3] = 0x04;
      CHECK(send_raw(big, sizeof big) && nak(XF_EFRAME), "too long a frame"); }
}

static void test_7_4_pack7_round_trip(void)
{
    uint8_t in[300], w[400], out[300];
    uint32_t n, i;
    for (n = 0; n < 300; n++) {
        for (i = 0; i < n; i++) in[i] = (uint8_t)(i * 37u + n);
        CHECK(xf_unpack7(w, xf_pack7(in, n, w), out, sizeof out) == (int32_t)n && !memcmp(in, out, n), "round trip %u", n);
        if (fails) break;
    }
    w[0] = 0; CHECK(xf_unpack7(w, 1, out, 10) == -1, "a group with no data");
    CHECK(xf_unpack7(w, xf_pack7(in, 20, w), out, 19) == -1, "longer than max");
}

static void test_7_4_a_repeated_chunk_is_answered_again(void)
{
    uint8_t p[4 + 256];
    static uint8_t got[PIECE_MAX_BYTES];
    uint32_t n = make_piece(602, 9);
    fresh();
    send32(0x03, n); CHECK(rcmd == 0x43, "begin");
    xf_wr32(p, 0); memcpy(p + 4, pc, 256);
    send(0x04, p, 260); CHECK(rcmd == 0x44 && xf_rd32(rp) == 256, "chunk 0");
    send(0x04, p, 260); CHECK(rcmd == 0x44 && xf_rd32(rp) == 256, "chunk 0 again: the same answer");
    p[10] ^= 1;
    send(0x04, p, 260); CHECK(nak(XF_ESEQ), "chunk 0 again, different bytes: refused");
    p[10] ^= 1;
    xf_wr32(p, 256); memcpy(p + 4, pc + 256, 256);
    send(0x04, p, 260); CHECK(rcmd == 0x44 && xf_rd32(rp) == 512, "chunk 1");
    xf_wr32(p, 0); memcpy(p + 4, pc, 256);
    send(0x04, p, 260); CHECK(nak(XF_ESEQ), "an older chunk: refused");
    xf_wr32(p, 256); memcpy(p + 4, pc + 256, 200);
    send(0x04, p, 204); CHECK(nak(XF_ESEQ), "part of the last chunk: refused");
    xf_wr32(p, 512); memcpy(p + 4, pc + 512, n - 512);
    send(0x04, p, 4 + n - 512); CHECK(rcmd == 0x44, "the rest");
    send(0x05, 0, 0); CHECK(rcmd == 0x45 && lib_count() == 1, "saved, whole");
    CHECK(lib_read(0, got, sizeof got) == (int)n && !memcmp(got, pc, n), "the bytes as sent");
}

/* ---- US-47: a piece longer than 32 KB, straight to flash ---- */
static uint8_t lp[LIB_LONG_MAX];
/* a valid 8-channel piece of nev notes a channel: 180 + 48 * nev bytes (2500: 120,180 B, 20,000 notes) */
static uint32_t make_long(uint32_t nev, uint32_t seed)
{
    uint32_t ch, i, off = PIECE_HDR + 8u * PIECE_CHREC, n = off + 8u * nev * 6u + 4u;
    memset(lp, 0, n);
    memcpy(lp, "F1P1", 4); lp[4] = 1; lp[5] = 8; lp[8] = 0xB0; lp[9] = 0x04; lp[10] = 96;
    xf_wr32(lp + 12, 96u * 4u * 999u);
    snprintf((char *)lp + 16, 24, "long %u", seed);
    xf_wr32(lp + 40, n);
    for (ch = 0; ch < 8u; ch++) {
        uint8_t *c = lp + PIECE_HDR + ch * PIECE_CHREC;
        c[0] = (uint8_t)ch; c[1] = 255; c[2] = 100; c[3] = 64;
        xf_wr32(c + 8, nev); xf_wr32(c + 12, off);
        for (i = 0; i < nev; i++, off += 6u) {
            lp[off] = (uint8_t)(i ? 48 : ch); lp[off + 2] = 24; lp[off + 4] = (uint8_t)(36 + (i * 5u + ch + seed) % 60u); lp[off + 5] = 90;
        }
    }
    xf_wr32(lp + off, piece_crc32(lp, off));
    return n;
}
static void reseal(uint32_t n) { xf_wr32(lp + n - 4u, piece_crc32(lp, n - 4u)); }
static uint8_t snap[sizeof fl];
static int flash_as(void) { return !memcmp(fl, snap, sizeof fl); }

static void test_47_1_a_long_piece_goes_straight_to_flash_and_is_one_entry(void)
{
    uint32_t n = make_long(2500, 1), id, off = 0, span = (LIB_HDR + n + 4095u) / 4096u, k;
    static uint8_t back[LIB_LONG_MAX];
    fresh();
    CHECK(n == 120180u && n > PIECE_MAX_BYTES && piece_check_at(lp, n, 0) == PE_SIZE, "a 120 KB piece, too long for RAM: %u", n);
    memset(xf_buf, 0xA5, sizeof xf_buf);
    send32(0x03, n); CHECK(rcmd == 0x43 && xf_long, "begin: straight to flash");
    for (off = 0; off < n; off += XF_CHUNK) {   /* each frame is in flash once answered */
        uint8_t p[4 + XF_CHUNK];
        uint32_t c = n - off > XF_CHUNK ? XF_CHUNK : n - off;
        xf_wr32(p, off); memcpy(p + 4, lp + off, c);
        send(0x04, p, 4 + c);
        if (rcmd != 0x44 || memcmp(fl + lib_w_first * 4096u + LIB_HDR + off, lp + off, c)) { CHECK(0, "frame at %u not in flash", off); break; }
    }
    for (k = 0; k < sizeof xf_buf && xf_buf[k] == 0xA5; k++) {}
    CHECK(k == sizeof xf_buf, "the 32 KB staging buffer never touched (no RAM copy)");
    CHECK(lib_count() == 0, "no entry before END");
    send(0x05, 0, 0);
    CHECK(rcmd == 0x45 && rlen == 4 && xf_state == XS_IDLE && !xf_long, "saved: %02X", rcmd);
    id = xf_rd32(rp);
    CHECK(lib_count() == 1 && lib_entry(0)->id == id && lib_entry(0)->len == n && lib_entry(0)->span == span && !strcmp(lib_entry(0)->name, "long 1"), "one library entry, %u sectors", span);
    CHECK(lib_free() == sizeof fl - span * 4096u, "free less its sectors: %u", lib_free());
    { uint8_t i0 = 0; send(0x02, &i0, 1); }
    CHECK(rcmd == 0x42 && xf_rd32(rp + 1) == id && xf_rd32(rp + 5) == n, "LIST: its size (fm1c list)");
    for (off = 0; off < n;) {
        uint8_t q[8];
        xf_wr32(q, id); xf_wr32(q + 4, off);
        send(0x07, q, 8);
        if (rcmd != 0x47 || xf_rd32(rp) != off || rlen <= 4) { CHECK(0, "get at %u", off); break; }
        memcpy(back + off, rp + 4, rlen - 4); off += rlen - 4;
    }
    CHECK(off == n && !memcmp(back, lp, n), "GET: byte for byte");
    lib_mount();
    CHECK(lib_count() == 1 && lib_entry(0)->len == n && lib_entry(0)->id == id, "kept across a remount");
    CHECK(lib_read(0, back, PIECE_MAX_BYTES) == LIB_BAD, "never read whole into a 32 KB buffer (US-48 streams it)");
    n = make_long(2500, 2);                     /* the check reads the piece back from flash in windows */
    lp[PIECE_HDR + 8u * PIECE_CHREC + 7u * 2500u * 6u + 4u] = 200;   /* the last channel's first note: pitch 200 */
    reseal(n);
    CHECK(put(lp, n) == 0x7F && nak(XF_EPIECE) && lib_count() == 1, "structure checked from flash (its CRC good, a note bad)");
    n = make_long(1000, 3);
    CHECK(put(lp, n) == 0x45 && lib_count() == 2, "a second long piece");
}

static void test_47_3_hostile_long_puts(void)
{
    uint32_t n, k, free0, cnt;
    uint8_t p[4 + XF_CHUNK];
    fresh();                                    /* longer than the free space: LIBRARY FULL, nothing kept */
    for (k = 0; k < 5; k++) { make_piece(32768 - (32768 - 68) % 6, 10 + k); CHECK(put(pc, 32768 - (32768 - 68) % 6) == 0x45, "fill %u", k); }
    n = make_long(2500, 4);
    CHECK(lib_free() < n + LIB_HDR, "less free than the piece: %u", lib_free());
    memcpy(snap, fl, sizeof fl); free0 = lib_free();
    send32(0x03, n); CHECK(nak(XF_EFULL) && xf_state == XS_IDLE && flash_as() && lib_free() == free0 && lib_count() == 5, "LIBRARY FULL at BEGIN, flash untouched");
    xf_wr32(p, 0); memcpy(p + 4, lp, 256); send(0x04, p, 260); CHECK(nak(XF_ENOPUT), "no put after it");
    n = make_long(1500, 5);                     /* (72,180 B: fits the 28 sectors left) */
    CHECK(put(lp, n) == 0x45 && lib_count() == 6, "one that fits still does");

#define LONG_BEGIN(sz) do { fresh(); memcpy(snap, fl, sizeof fl); free0 = lib_free(); send32(0x03, sz); CHECK(rcmd == 0x43, "begin"); } while (0)
#define DATA_AT(o) do { uint32_t c_ = n - (o) > XF_CHUNK ? XF_CHUNK : n - (o); xf_wr32(p, o); memcpy(p + 4, lp + (o), c_); send(0x04, p, 4 + c_); } while (0)
#define ERASED(what) CHECK(xf_state == XS_IDLE && !lib_w_on && flash_as() && lib_free() == free0 && lib_count() == 0, what ": refused, what was written erased")
    n = make_long(2500, 6);
    LONG_BEGIN(n);                              /* a frame lost */
    for (k = 0; k < 40; k++) DATA_AT(k * 256u);
    CHECK(!flash_as(), "(40 frames in flash)");
    DATA_AT(41u * 256u); CHECK(nak(XF_ESEQ), "a frame lost: out of order");
    ERASED("a lost frame");
    xf_wr32(p, 40u * 256u); send(0x04, p, 260); CHECK(nak(XF_ENOPUT), "the put is over");

    LONG_BEGIN(n);                              /* out of order: an older frame */
    for (k = 0; k < 40; k++) DATA_AT(k * 256u);
    DATA_AT(39u * 256u); CHECK(rcmd == 0x44 && xf_rd32(rp) == 40u * 256u, "the last frame again: answered again (its answer lost)");
    lp[39u * 256u + 9u] ^= 1; DATA_AT(39u * 256u); lp[39u * 256u + 9u] ^= 1;
    CHECK(nak(XF_ESEQ), "the last frame again with other bytes: refused");
    ERASED("a changed frame");
    LONG_BEGIN(n);
    for (k = 0; k < 40; k++) DATA_AT(k * 256u);
    DATA_AT(10u * 256u); CHECK(nak(XF_ESEQ), "an older frame");
    ERASED("an older frame");

    for (cnt = 0; cnt < 2; cnt++) {             /* a bad CRC: the piece's own, or one byte changed in transit */
        LONG_BEGIN(n);
        for (k = 0; k * 256u < n; k++) {
            uint32_t o = k * 256u;
            if (cnt == 0 && o + 256u >= n) lp[n - 1u] ^= 0x10;
            if (cnt == 1 && k == 200) lp[o + 3u] ^= 0x01;
            DATA_AT(o);
            if (cnt == 0 && o + 256u >= n) lp[n - 1u] ^= 0x10;
            if (cnt == 1 && k == 200) lp[o + 3u] ^= 0x01;
        }
        send(0x05, 0, 0); CHECK(nak(XF_EPIECE), "a bad CRC (%u): not a valid piece", cnt);
        ERASED("a bad CRC");
    }
    LONG_BEGIN(n);                              /* END early: refused, the put goes on */
    for (k = 0; k < 10; k++) DATA_AT(k * 256u);
    send(0x05, 0, 0); CHECK(nak(XF_ESHORT) && xf_state == XS_RECV, "END before all data");
    send(0x08, 0, 0); CHECK(rcmd == 0x48, "ABORT");
    ERASED("an abort");
    LONG_BEGIN(n);                              /* a damaged frame, then the sender's ABORT */
    for (k = 0; k < 10; k++) DATA_AT(k * 256u);
    { uint8_t f[9] = {0x7D, 0x46, 0x31, 0x04, 0x00, 0x10, 0x20, 0x30, 0x40}; CHECK(send_raw(f, 9) && nak(XF_EFRAME), "damaged frame"); }
    send(0x08, 0, 0);
    ERASED("a damaged frame + abort");
    LONG_BEGIN(n);                              /* idle 5 s */
    for (k = 0; k < 10; k++) DATA_AT(k * 256u);
    now += 5001; xfer_poll(now, 0);
    ERASED("a timeout");
    DATA_AT(10u * 256u); CHECK(nak(XF_ETIMEOUT), "then: timed out");
    LONG_BEGIN(n);                              /* a new BEGIN gives the long put up */
    for (k = 0; k < 10; k++) DATA_AT(k * 256u);
    send32(0x03, n); CHECK(rcmd == 0x43 && lib_w_on && lib_w_prep == 0 && flash_as(), "a new BEGIN: the half-written one erased");
    send(0x08, 0, 0);
    LONG_BEGIN(n);                              /* the flash fails mid-way */
    for (k = 0; k < 10; k++) DATA_AT(k * 256u);
    broken = 1; DATA_AT(10u * 256u); broken = 0;
    CHECK(nak(XF_EIO) && xf_state == XS_IDLE && !lib_w_on && lib_count() == 0, "flash failing: EIO, the put over");

    fresh(); playing = 1;                       /* while playing: refused (an erase would silence it), nothing kept */
    memcpy(snap, fl, sizeof fl);
    send32(0x03, n); CHECK(nak(XF_EPLAYING) && xf_state == XS_IDLE && flash_as(), "playing: refused");
    playing = 0;
    CHECK(put(lp, n) == 0x45 && lib_count() == 1, "stopped: the long put works");
    {                                           /* pieces <= 32 KB as before: in RAM, flash untouched until END */
        uint32_t m = make_piece(32768 - (32768 - 68) % 6, 20), o;
        memcpy(snap, fl, sizeof fl);
        send32(0x03, m); CHECK(rcmd == 0x43 && !xf_long, "32 KB: the RAM path");
        for (o = 0; o < m; o += 256u) { uint32_t c = m - o > 256u ? 256u : m - o; xf_wr32(p, o); memcpy(p + 4, pc + o, c); send(0x04, p, 4 + c); }
        CHECK(rcmd == 0x44 && flash_as() && !memcmp(xf_buf, pc, m), "in the staging buffer, nothing in flash yet");
        send(0x05, 0, 0); CHECK(rcmd == 0x45 && lib_count() == 2, "saved as before");
    }
#undef LONG_BEGIN
#undef DATA_AT
#undef ERASED
}

int main(void)
{
    test_7_4_a_repeated_chunk_is_answered_again();
    setvbuf(stdout, 0, _IONBF, 0);
    test_7_1_put_32k_then_get();
    test_7_2_staged_while_playing();
    test_7_4_hostile();
    test_7_4_pack7_round_trip();
    test_47_1_a_long_piece_goes_straight_to_flash_and_is_one_entry();
    test_47_3_hostile_long_puts();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
