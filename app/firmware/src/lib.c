/* SPDX-License-Identifier: GPL-3.0-only */
/* lib.c: the library of pieces in flash, LIB_SECT sectors from LIB_AT (store.h). Survives a power cut at any
 * erase or write: an entry counts only once its header is written, and the header goes last.
 *
 * Each entry is a run of whole sectors: a 64-byte header, then the piece. Header: magic "LIB1", a CRC of the
 * header, id, seq, length, the data's CRC, name[24], and a "dead" word: 0xFFFFFFFF live, anything else deleted
 * (programmed in place, no erase: a delete is one short write). Mount reads every sector: a valid header with a
 * matching data CRC is an entry, an erased sector is free, anything else is "dirty" and erased when a put needs
 * it. A foreign store (another firmware's data) is all dirty: an empty library, nothing parsed, nothing erased
 * until a put.
 *
 * Interface: lib_mount, lib_count, lib_entry, lib_read, lib_pread, lib_put, lib_del, lib_find, lib_free, lib_room (US-63: tidying included). Entries
 * are listed newest first. The flash calls are LIB_READ / LIB_ERASE / LIB_WRITE (the host tests' flash sim).
 * (US-47) A piece longer than LIB_MAX is written straight to flash as it arrives, never whole in RAM: lib_wbegin keeps
 * a run of sectors for it (lib_fit then passes it by), lib_wdata writes each part (erasing a dirty sector as the data
 * reaches it), lib_wread reads it back, lib_wend writes its header (the commit, as lib_put's), lib_wabort erases what
 * was written. A power cut before the header leaves dirty sectors: no entry, as any put cut short.
 * (US-63) Tidying: when a put (or a long piece's run) finds no run big enough but the sectors not in use add up, live
 * entries move down into the gaps, lowest gap first, each filled by the lowest entry above it that fits there whole
 * (never overlapping itself), until the run exists; planned in RAM first, so a put that cannot fit changes nothing. A
 * move: the copy written to the gap (256 B at a time, read back), then its header, the same as the old one (id, seq,
 * name, CRCs: an identical twin), then the old one marked dead. A power cut at any erase or write leaves the old copy,
 * or both (mount keeps the lower one, and lib_clean marks the other dead before anything else changes), or the new
 * one: never none, never two. Not while music plays (LIB_HOLD: an erase silences it) nor while a long piece is being
 * written; LIB_TIDYING() tells the screen first. lib_room: the biggest piece the library takes now, tidying included. */
#ifndef LIB_HOLD
#define LIB_HOLD() 0                            /* (US-63) 1: no tidying (composer.c: while music plays) */
#endif
#ifndef LIB_TIDYING
#define LIB_TIDYING()                           /* (US-63) tidying begins: the screen says so */
#endif
#ifndef LIB_READ
#define LIB_READ(off, p, n) st_read(off, p, n)
#define LIB_ERASE(off) lib_erase_dev(off)
#define LIB_WRITE(off, p, n) fl_write(off, (const uint8_t *)(p), n)
static int lib_erase_dev(uint32_t off) { uint32_t took; fm1_wdt_feed(); return fl_erase4k(off, &took); }
#define LIB_FEED() fm1_wdt_feed()               /* (2.0.2) the long walks over the library feed the watchdog too */
#endif
#ifndef LIB_FEED
#define LIB_FEED()
#endif

#define LIB_SECTOR 4096u
#define LIB_HDR 64u
#ifndef DATA_EPOCH
#define DATA_EPOCH 0u                           /* (store.h; the tests that take lib.c alone) */
#endif
#define LIB_MAGIC (0x3142494Cu ^ DATA_EPOCH)    /* "LIB1"; (2.0.2) a release's DATA_EPOCH: each version starts empty */
#define LIB_MAX PIECE_MAX_BYTES
#define LIB_LONG_MAX (LIB_SECT * LIB_SECTOR - LIB_HDR)   /* (US-47) the longest piece: the whole library */
enum { LIB_OK = 0, LIB_FULL = -1, LIB_EIO = -2, LIB_BAD = -3, LIB_NONE = -4 };
enum { LS_FREE, LS_DIRTY, LS_USED };

typedef struct {
    uint32_t id, seq, len;
    uint8_t first, span;
    char name[PIECE_NAME + 1];
} lib_entry_t;

typedef struct {                                /* the header as stored (little-endian words) */
    uint32_t magic, hcrc, id, seq, len, dcrc;
    char name[PIECE_NAME];
    uint32_t dead, rsv[3];
} lib_hdr_t;
_Static_assert(sizeof(lib_hdr_t) == LIB_HDR, "lib header is 64 bytes");

static lib_entry_t lib_ent[LIB_SECT];
static uint8_t lib_st[LIB_SECT];
static uint32_t lib_n, lib_seq;
static uint32_t lib_w_first, lib_w_span, lib_w_prep, lib_w_len;   /* (US-47) the long piece being written: its run, */
static uint8_t lib_w_on;                                          /* the sectors made ready so far, its length */
static uint8_t lib_dup[LIB_SECT];               /* (US-63) a moved entry's twin left live by a power cut: its first */
static uint32_t lib_ndup;                       /* sector (lib_clean marks it dead) */

static uint32_t lib_crc(uint32_t c, const uint8_t *p, uint32_t n)   /* start at 0; CRC-32 as piece.h, 4 bits a step */
{
    static const uint32_t T[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u,
                                   0x4DB26158u, 0x5005713Cu, 0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
                                   0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    c = ~c;
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}

static uint32_t lib_hcrc(const lib_hdr_t *h) { return lib_crc(0, (const uint8_t *)&h->id, (uint32_t)((const uint8_t *)&h->dead - (const uint8_t *)&h->id)); }
static uint32_t lib_at(uint32_t s) { return LIB_AT + s * LIB_SECTOR; }

/* the CRC of n bytes of flash from off; -1 on a read error */
static int lib_flash_crc(uint32_t off, uint32_t n, uint32_t *crc)
{
    uint8_t b[256];
    uint32_t c = 0;
    while (n) {
        uint32_t k = n > sizeof b ? (uint32_t)sizeof b : n;
        LIB_FEED();
        if (LIB_READ(off, b, k)) return -1;
        c = lib_crc(c, b, k);
        off += k;
        n -= k;
    }
    *crc = c;
    return 0;
}

static int lib_erased(uint32_t s)
{
    uint32_t b[64], i, off;
    for (off = 0; off < LIB_SECTOR; off += sizeof b) {
        if (LIB_READ(lib_at(s) + off, b, sizeof b)) return 0;
        for (i = 0; i < 64u; i++)
            if (b[i] != 0xFFFFFFFFu) return 0;
    }
    return 1;
}

static void lib_sort(void)                      /* newest (highest seq) first; insertion sort (73 at most) */
{
    uint32_t i, j;
    for (i = 1; i < lib_n; i++) {
        lib_entry_t e = lib_ent[i];
        for (j = i; j > 0 && lib_ent[j - 1].seq < e.seq; j--) lib_ent[j] = lib_ent[j - 1];
        lib_ent[j] = e;
    }
}

static int lib_find(uint32_t id)                /* the index of an id; LIB_NONE if absent */
{
    uint32_t i;
    for (i = 0; i < lib_n; i++)
        if (lib_ent[i].id == id) return (int)i;
    return LIB_NONE;
}

/* read the library from flash */
static void lib_mount(void)
{
    uint32_t s = 0, k;
    lib_n = 0;
    lib_seq = 0;
    lib_ndup = 0;
    while (s < LIB_SECT) {
        lib_hdr_t h;
        uint32_t span = 0, dc;
        LIB_FEED();
        if (!LIB_READ(lib_at(s), &h, sizeof h) && h.magic == LIB_MAGIC && h.hcrc == lib_hcrc(&h) && h.len >= 1u &&
            h.len <= LIB_LONG_MAX) {
            span = (LIB_HDR + h.len + LIB_SECTOR - 1u) / LIB_SECTOR;
            if (s + span > LIB_SECT) span = 0;
        }
        if (span && h.seq >= lib_seq) lib_seq = h.seq + 1u;
        if (span && (h.dead != 0xFFFFFFFFu || lib_flash_crc(lib_at(s) + LIB_HDR, h.len, &dc) || dc != h.dcrc))
            span = 0;                           /* (a deleted or damaged entry: each of its sectors on its own, as a
                                                 * later put may have reused some past its header: US-63) */
        if (span && lib_find(h.id) >= 0) {     /* (US-63) a twin left by a cut mid-move: the lower one counts */
            lib_dup[lib_ndup++] = (uint8_t)s;
            for (k = 0; k < span; k++) lib_st[s + k] = LS_DIRTY;
            s += span;
        } else if (span) {
            lib_entry_t *e = &lib_ent[lib_n++];
            e->id = h.id;
            e->seq = h.seq;
            e->len = h.len;
            e->first = (uint8_t)s;
            e->span = (uint8_t)span;
            for (k = 0; k < PIECE_NAME; k++) e->name[k] = h.name[k] >= 32 && h.name[k] < 127 ? h.name[k] : 0;
            e->name[PIECE_NAME] = 0;
            for (k = 0; k < span; k++) lib_st[s + k] = LS_USED;
            s += span;
        } else {
            lib_st[s] = lib_erased(s) ? LS_FREE : LS_DIRTY;
            s++;
        }
    }
    lib_sort();
}

static uint32_t lib_count(void) { return lib_n; }
static const lib_entry_t *lib_entry(uint32_t i) { return i < lib_n ? &lib_ent[i] : 0; }

/* copy entry i into dst (max bytes): its length, or LIB_NONE / LIB_BAD (too big) / LIB_EIO (flash went bad) */
static int lib_read(uint32_t i, uint8_t *dst, uint32_t max)
{
    const lib_entry_t *e = lib_entry(i);
    if (!e) return LIB_NONE;
    if (e->len > max) return LIB_BAD;
    if (LIB_READ(lib_at(e->first) + LIB_HDR, dst, e->len)) return LIB_EIO;
    {
        lib_hdr_t h;
        if (LIB_READ(lib_at(e->first), &h, sizeof h) || lib_crc(0, dst, e->len) != h.dcrc) return LIB_EIO;
    }
    return (int)e->len;
}

/* n bytes of entry i from offset off (no CRC check: the piece carries its own): 0, or LIB_NONE / LIB_BAD / LIB_EIO */
static int lib_pread(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n)
{
    const lib_entry_t *e = lib_entry(i);
    if (!e) return LIB_NONE;
    if (off > e->len || n > e->len - off) return LIB_BAD;
    return LIB_READ(lib_at(e->first) + LIB_HDR + off, dst, n) ? LIB_EIO : LIB_OK;
}

static uint32_t lib_free(void)                  /* bytes of sectors not in use */
{
    uint32_t s, n = 0;
    for (s = 0; s < LIB_SECT; s++) n += lib_st[s] != LS_USED;
    return n * LIB_SECTOR;
}

/* the start of a run of `span` sectors not in use: the run needing the fewest erases; -1 if none */
static int lib_fit(uint32_t span)
{
    uint32_t s, k;
    int best = -1;
    uint32_t best_dirty = 0;
    for (s = 0; s + span <= LIB_SECT; s++) {
        uint32_t dirty = 0;
        for (k = 0; k < span && lib_st[s + k] != LS_USED && !(lib_w_on && s + k - lib_w_first < lib_w_span); k++)
            dirty += lib_st[s + k] == LS_DIRTY;
        if (k == span && (best < 0 || dirty < best_dirty)) { best = (int)s; best_dirty = dirty; }
    }
    return best;
}

/* (US-63) tidying, planned on a map of the sectors: own[s] = the entry there + 1, or 0 (not in use) */
typedef struct { uint8_t own[LIB_SECT], first[LIB_SECT], span[LIB_SECT]; } lib_map_t;
static lib_map_t lib_mp;                        /* (one: planning and moving take turns) */

static void lib_map(lib_map_t *m)
{
    uint32_t i, k;
    __builtin_memset(m->own, 0, sizeof m->own);
    for (i = 0; i < lib_n; i++) {
        m->first[i] = lib_ent[i].first;
        m->span[i] = lib_ent[i].span;
        for (k = 0; k < lib_ent[i].span; k++) m->own[lib_ent[i].first + k] = (uint8_t)(i + 1u);
    }
}

static uint32_t lib_map_run(const lib_map_t *m)  /* the longest run of sectors not in use */
{
    uint32_t s, run = 0, best = 0;
    for (s = 0; s < LIB_SECT; s++) {
        run = m->own[s] ? 0 : run + 1u;
        if (run > best) best = run;
    }
    return best;
}

/* the next move: the lowest gap that some entry above it fits whole, and the lowest such entry: 1 (*e to *dst), 0 none.
 * Every move takes an entry lower, so moves run out. */
static int lib_map_next(const lib_map_t *m, uint32_t *e, uint32_t *dst)
{
    uint32_t r, len, i;
    for (r = 0; r < LIB_SECT; r += len ? len : 1u) {
        int best = -1;
        for (len = 0; r + len < LIB_SECT && !m->own[r + len]; len++) {}
        if (!len) continue;
        for (i = 0; i < lib_n; i++)
            if (m->first[i] > r && m->span[i] <= len && (best < 0 || m->first[i] < m->first[best])) best = (int)i;
        if (best >= 0) { *e = (uint32_t)best; *dst = r; return 1; }
    }
    return 0;
}

static void lib_map_move(lib_map_t *m, uint32_t e, uint32_t dst)
{
    uint32_t k;
    for (k = 0; k < m->span[e]; k++) m->own[m->first[e] + k] = 0;
    for (k = 0; k < m->span[e]; k++) m->own[dst + k] = (uint8_t)(e + 1u);
    m->first[e] = (uint8_t)dst;
}

/* the longest run tidying reaches (stopping as soon as it is `want`: 0 = all the way) */
static uint32_t lib_plan(uint32_t want)
{
    uint32_t best, run, e, dst;
    lib_map(&lib_mp);
    best = lib_map_run(&lib_mp);
    while ((!want || best < want) && lib_map_next(&lib_mp, &e, &dst)) {
        lib_map_move(&lib_mp, e, dst);
        if ((run = lib_map_run(&lib_mp)) > best) best = run;
    }
    return best;
}

static uint32_t lib_room(void)                  /* the biggest piece the library takes now (tidying included) */
{
    uint32_t span = LIB_SECT;
    if (lib_w_on)                               /* (no tidying meanwhile: the biggest run as it is) */
        while (span && lib_fit(span) < 0) span--;
    else
        span = lib_plan(0);
    return span ? span * LIB_SECTOR - LIB_HDR : 0;
}

/* (US-63) each twin a cut left (mount found it) marked dead, before anything else changes: LIB_OK, LIB_EIO */
static int lib_clean(void)
{
    static const uint32_t zero = 0;
    while (lib_ndup) {
        if (LIB_WRITE(lib_at(lib_dup[lib_ndup - 1u]) + (uint32_t)__builtin_offsetof(lib_hdr_t, dead), &zero, 4u)) return LIB_EIO;
        lib_ndup--;
    }
    return LIB_OK;
}

/* (US-63) entry i moved to the run at dst (not in use, clear of it): copy, its header, the old one dead: LIB_OK, LIB_EIO */
static int lib_move(uint32_t i, uint32_t dst)
{
    static const uint32_t zero = 0;
    static uint8_t b[256];
    lib_entry_t *e = &lib_ent[i];
    lib_hdr_t h;
    uint32_t k, off, n, dc;
    if (LIB_READ(lib_at(e->first), &h, sizeof h) || h.id != e->id) return LIB_EIO;
    for (k = 0; k < e->span; k++)
        if (lib_st[dst + k] == LS_DIRTY) {
            if (LIB_ERASE(lib_at(dst + k))) return LIB_EIO;
            lib_st[dst + k] = LS_FREE;
        }
    for (k = 0; k < e->span; k++) lib_st[dst + k] = LS_DIRTY;   /* written to from here on */
    for (off = 0; off < e->len; off += n) {
        n = e->len - off < sizeof b ? e->len - off : (uint32_t)sizeof b;
        LIB_FEED();
        if (LIB_READ(lib_at(e->first) + LIB_HDR + off, b, n) || LIB_WRITE(lib_at(dst) + LIB_HDR + off, b, n)) return LIB_EIO;
    }
    if (lib_flash_crc(lib_at(dst) + LIB_HDR, e->len, &dc) || dc != h.dcrc) return LIB_EIO;   /* read back */
    if (LIB_WRITE(lib_at(dst), &h, sizeof h)) return LIB_EIO;   /* the twin counts from here */
    if (LIB_WRITE(lib_at(e->first) + (uint32_t)__builtin_offsetof(lib_hdr_t, dead), &zero, 4u)) {
        lib_dup[lib_ndup++] = (uint8_t)dst;     /* (both live: the new one marked dead next time) */
        return LIB_EIO;
    }
    for (k = 0; k < e->span; k++) lib_st[e->first + k] = LS_DIRTY;
    for (k = 0; k < e->span; k++) lib_st[dst + k] = LS_USED;
    e->first = (uint8_t)dst;
    return LIB_OK;
}

/* (US-63) a run of `span` sectors, tidying if it must: LIB_OK, LIB_FULL (nothing changed), LIB_EIO */
static int lib_tidy(uint32_t span)
{
    uint32_t e, dst;
    int rc;
    if ((rc = lib_clean()) != LIB_OK) return rc;
    if (lib_fit(span) >= 0) return LIB_OK;
    if (lib_w_on || LIB_HOLD() || lib_plan(span) < span) return LIB_FULL;
    LIB_TIDYING();
    while (lib_fit(span) < 0) {
        lib_map(&lib_mp);
        if (!lib_map_next(&lib_mp, &e, &dst)) return LIB_FULL;   /* (the plan said otherwise: not reached) */
        if ((rc = lib_move(e, dst)) != LIB_OK) return rc;
    }
    return LIB_OK;
}

/* write entry s's header (the commit) for len bytes of data whose CRC is dcrc: its new id, or LIB_EIO */
static int32_t lib_commit(uint32_t s, const char *name, uint32_t len, uint32_t dcrc)
{
    lib_hdr_t h;
    uint32_t k;
    __builtin_memset(&h, 0xFF, sizeof h);
    h.magic = LIB_MAGIC;
    h.id = lib_seq;
    h.seq = lib_seq;
    h.len = len;
    h.dcrc = dcrc;
    for (k = 0; k < PIECE_NAME; k++) h.name[k] = 0;
    for (k = 0; name && name[k] && k < PIECE_NAME; k++) h.name[k] = name[k] >= 32 && name[k] < 127 ? name[k] : '?';
    h.hcrc = lib_hcrc(&h);
    if (LIB_WRITE(lib_at(s), &h, sizeof h)) return LIB_EIO;
    lib_seq++;
    lib_mount();                                /* (re-read: the table is what flash says) */
#ifdef DINGHY_HOST
    if (lib_find(h.id) >= 0) printf("LIB PUT %u %u %08X\n", h.id, len, dcrc);   /* (tests: the library's every change) */
#endif
    return lib_find(h.id) >= 0 ? (int32_t)h.id : LIB_EIO;
}

/* store a piece: its new id (>= 0), or LIB_BAD (length), LIB_FULL (no room; nothing changed), LIB_EIO */
static int32_t lib_put(const char *name, const uint8_t *buf, uint32_t len)
{
    uint32_t span, k, dc, crc;
    int s;
    if (len < 1u || len > LIB_MAX) return LIB_BAD;   /* (no more entries than sectors: lib_ent cannot overflow) */
    span = (LIB_HDR + len + LIB_SECTOR - 1u) / LIB_SECTOR;
    if ((s = lib_tidy(span)) != LIB_OK) return s;
    if ((s = lib_fit(span)) < 0) return LIB_FULL;
    for (k = 0; k < span; k++)
        if (lib_st[s + k] == LS_DIRTY) {
            if (LIB_ERASE(lib_at((uint32_t)s + k))) return LIB_EIO;
            lib_st[s + k] = LS_FREE;
        }
    for (k = 0; k < span; k++) lib_st[s + k] = LS_DIRTY;   /* written to from here on */
    crc = lib_crc(0, buf, len);
    if (LIB_WRITE(lib_at((uint32_t)s) + LIB_HDR, buf, len)) return LIB_EIO;
    if (lib_flash_crc(lib_at((uint32_t)s) + LIB_HDR, len, &dc) || dc != crc) return LIB_EIO;   /* read back */
    return lib_commit((uint32_t)s, name, len, crc);
}

/* (US-47) a long piece, straight to flash. lib_wbegin: keep a run for len bytes: LIB_OK, LIB_BAD (length), LIB_FULL
 * (nothing changed). One at a time: a new begin drops the one before (lib_wabort). */
static int lib_wabort(void);
static int lib_wbegin(uint32_t len)
{
    uint32_t span;
    int s;
    if (lib_w_on) lib_wabort();
    if (len < 1u || len > LIB_LONG_MAX) return LIB_BAD;
    span = (LIB_HDR + len + LIB_SECTOR - 1u) / LIB_SECTOR;
    if ((s = lib_tidy(span)) != LIB_OK) return s;
    if ((s = lib_fit(span)) < 0) return LIB_FULL;
    lib_w_first = (uint32_t)s;
    lib_w_span = span;
    lib_w_prep = 0;
    lib_w_len = len;
    lib_w_on = 1;
    return LIB_OK;
}

/* n bytes of the long piece at off: LIB_OK, LIB_BAD (none begun, past its end), LIB_EIO */
static int lib_wdata(uint32_t off, const uint8_t *p, uint32_t n)
{
    uint32_t need;
    if (!lib_w_on || off > lib_w_len || n > lib_w_len - off) return LIB_BAD;
    need = (LIB_HDR + off + n + LIB_SECTOR - 1u) / LIB_SECTOR;
    for (; lib_w_prep < need; lib_w_prep++) {   /* each sector made ready once, as the data reaches it */
        uint32_t s = lib_w_first + lib_w_prep;
        if (lib_st[s] == LS_DIRTY && LIB_ERASE(lib_at(s))) return LIB_EIO;
        lib_st[s] = LS_DIRTY;                   /* written to from here on */
    }
    return n && LIB_WRITE(lib_at(lib_w_first) + LIB_HDR + off, p, n) ? LIB_EIO : LIB_OK;
}

/* n bytes of the long piece from off, as written: 0, or LIB_BAD / LIB_EIO (piece_rd_t's shape: piece_check_at) */
static int lib_wread(uint32_t off, uint8_t *dst, uint32_t n)
{
    if (!lib_w_on || off > lib_w_len || n > lib_w_len - off) return LIB_BAD;
    return LIB_READ(lib_at(lib_w_first) + LIB_HDR + off, dst, n) ? LIB_EIO : LIB_OK;
}

/* the long piece is whole and checked: its header written (the commit): its new id, or LIB_BAD / LIB_EIO */
static int32_t lib_wend(const char *name)
{
    uint32_t dc;
    if (!lib_w_on) return LIB_BAD;
    lib_w_on = 0;
    if (lib_flash_crc(lib_at(lib_w_first) + LIB_HDR, lib_w_len, &dc)) return LIB_EIO;
    return lib_commit(lib_w_first, name, lib_w_len, dc);
}

/* the long piece given up: what was written erased (free again, as before it began): LIB_OK, LIB_EIO */
static int lib_wabort(void)
{
    uint32_t k;
    int rc = LIB_OK;
    if (!lib_w_on) return LIB_OK;
    lib_w_on = 0;
    for (k = 0; k < lib_w_prep; k++) {
        if (LIB_ERASE(lib_at(lib_w_first + k))) { rc = LIB_EIO; continue; }   /* (left dirty: erased when needed) */
        lib_st[lib_w_first + k] = LS_FREE;
    }
    return rc;
}

/* delete by id: LIB_OK, LIB_NONE, LIB_EIO */
static int lib_del(uint32_t id)
{
    static const uint32_t zero = 0;
    int i = lib_find(id);
    uint32_t k;
    if (i < 0) return LIB_NONE;
    if (lib_clean() != LIB_OK) return LIB_EIO;  /* (US-63: no twin of it left to come back) */
    if (LIB_WRITE(lib_at(lib_ent[i].first) + (uint32_t)__builtin_offsetof(lib_hdr_t, dead), &zero, 4u)) return LIB_EIO;
    for (k = 0; k < lib_ent[i].span; k++) lib_st[lib_ent[i].first + k] = LS_DIRTY;
    for (k = (uint32_t)i; k + 1u < lib_n; k++) lib_ent[k] = lib_ent[k + 1u];
    lib_n--;
#ifdef DINGHY_HOST
    printf("LIB DEL %u\n", id);
#endif
    return LIB_OK;
}
