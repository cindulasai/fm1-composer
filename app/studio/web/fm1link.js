// COMPOSER's transfer SysEx (as app/tools/fm1c/link.py writes it): PUT, the 256-byte chunks, COMMIT. And the FM-1's
// footer read off its screen (US-34: a piece sent while it plays shows NEXT: <name>, then LIVE: <name>).
import { UI_S, UI_XS, UI_XN } from './font.js';
const CRC = new Uint32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
export function crc32(b) { let c = ~0; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return ~c >>> 0; }

function pack7(b) {
  const out = [];
  for (let i = 0; i < b.length; i += 7) {
    const g = b.subarray(i, i + 7);
    out.push(g.reduce((m, x, k) => m | (((x >> 7) & 1) << k), 0));
    for (const x of g) out.push(x & 0x7f);
  }
  return out;
}

function frame(cmd, payload = new Uint8Array(0)) {    // as app/tools/fm1c/link.py's frame()
  const p = new Uint8Array(payload.length + 4);
  p.set(payload);
  new DataView(p.buffer).setUint32(payload.length, crc32(payload), true);
  return [0xf0, 0x7d, 0x46, 0x31, cmd, ...pack7(p), 0xf7];
}

const u32 = (n) => { const b = new Uint8Array(4); new DataView(b.buffer).setUint32(0, n, true); return b; };

/** the same transfer as whole SysEx messages, one per frame (as a MIDI cable carries them) */
export function transferFrames(piece) {
  const out = [Uint8Array.from(frame(3, u32(piece.length)))];
  for (let off = 0; off < piece.length; off += 256) {
    const c = new Uint8Array(4 + Math.min(256, piece.length - off));
    c.set(u32(off));
    c.set(piece.subarray(off, off + 256), 4);
    out.push(Uint8Array.from(frame(4, c)));
  }
  out.push(Uint8Array.from(frame(5)));
  return out;
}

const LIB_AT = 0x97000, LIB_SECT = 73, LIB_MAGIC = 0x3142494c;   // COMPOSER's library (firmware/src/store.h, lib.c)
const FLASH = 1 << 20, SECTOR = 4096;

/** COMPOSER's library in a flash image: [{ seq, name, bytes }], newest first */
export function library(flash) {
  const v = new DataView(flash.buffer, flash.byteOffset, flash.byteLength), out = [];
  for (let s = 0; s < LIB_SECT; s++) {
    const o = LIB_AT + s * SECTOR;
    if (v.getUint32(o, true) !== LIB_MAGIC || v.getUint32(o + 48, true) !== 0xffffffff) continue;
    const len = v.getUint32(o + 16, true);
    if (len < 1 || len > LIB_SECT * SECTOR - 64 || o + 64 + len > flash.length) continue;
    const bytes = flash.slice(o + 64, o + 64 + len);
    if (crc32(bytes) !== v.getUint32(o + 20, true)) continue;
    const raw = flash.subarray(o + 24, o + 48);
    const name = String.fromCharCode(...raw.subarray(0, raw.indexOf(0) < 0 ? 24 : raw.indexOf(0)));
    out.push({ seq: v.getUint32(o + 12, true), name, bytes });
  }
  return out.sort((a, b) => b.seq - a.seq);
}

/** the libraries in fm1-emu's saved flash (its IndexedDB "fm1-emulator", one state per firmware) */
export async function savedLibraries(idb = indexedDB) {
  const db = await new Promise((ok, no) => { const r = idb.open('fm1-emulator'); r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); });
  try {
    if (!db.objectStoreNames.contains('states')) return [];
    const states = await new Promise((ok, no) => {
      const r = db.transaction('states', 'readonly').objectStore('states').getAll();
      r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error);
    });
    return states.map((st) => {
      const flash = new Uint8Array(FLASH).fill(0xff);
      for (const s of st.sectors || []) if (s.at + SECTOR <= FLASH) flash.set(new Uint8Array(s.data), s.at);
      return library(flash);
    });
  } finally { db.close(); }
}

// ---- the FM-1's status line (firmware/src/ui.c u_foot: UI_S, else UI_XS, else UI_XN (u_fit), centred in x 4..236 at row 223,
// C_SUB blended onto C_BG) ----
const GLYPHS = new Map([UI_S, UI_XS, UI_XN].map((f) => [f, Uint8Array.from(atob(f.data), (c) => c.charCodeAt(0))]));
const rgb = (r, g, b) => (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3);
const BG = rgb(0, 0, 0), SUB = rgb(240, 244, 255), FOOT_Y = 223, BOX_X = 4, BOX_W = 232;   // (US-107 colours, US-109 row)
const mix = (a, b, t) => ((((a >> 11) * (15 - t) + (b >> 11) * t) / 15 | 0) << 11) | (((((a >> 5) & 63) * (15 - t) + ((b >> 5) & 63) * t) / 15 | 0) << 5)
  | ((((a & 31) * (15 - t) + (b & 31) * t) / 15) | 0);   // gfx.c mix565

/** the name the FM-1 shows for a piece: its 24 name bytes up to the first 0, other than 32..126 as '?' (composer.c) */
export function screenName(piece) {
  const raw = piece.subarray(16, 40), end = raw.indexOf(0) < 0 ? 24 : raw.indexOf(0);
  return String.fromCharCode(...[...raw.subarray(0, end)].map((c) => (c >= 32 && c <= 126 ? c : 63)));
}

/** the status line's pixels (RGB565, 240 x UI_S.h) as the FM-1 draws this text: smaller when too long, then cut with ".." (ui.c) */
export function footerPixels(text) {
  const glyph = (ch) => { const c = ch.charCodeAt(0); return (c < 32 || c > 126 ? 63 : c) - 32; };   // (both fonts: 32..126)
  let ks = [...text].map(glyph);
  const fits = (g) => ks.reduce((n, k) => n + g.adv[k], 0) <= BOX_W;
  const f = fits(UI_S) ? UI_S : fits(UI_XS) ? UI_XS : UI_XN, w = 240, out = new Uint16Array(w * UI_S.h).fill(BG);
  const width = (a) => a.reduce((n, k) => n + f.adv[k], 0);
  if (width(ks) > BOX_W) {
    const dot = glyph('.'), dots = 2 * f.adv[dot], keep = [];
    let acc = 0;
    for (const k of ks) { if (keep.length + 3 >= 48 || acc + f.adv[k] + dots > BOX_W) break; acc += f.adv[k]; keep.push(k); }
    ks = [...keep, dot, dot];
  }
  let x = BOX_X + Math.trunc((BOX_W - width(ks)) / 2);
  for (const k of ks) {
    const bw = f.bw[k], bpr = (bw + 1) >> 1;
    for (let y = 0; y < f.h; y++) {
      for (let gx = 0; gx < bw; gx++) {
        const byte = GLYPHS.get(f)[f.off[k] + y * bpr + (gx >> 1)], v = gx & 1 ? byte & 15 : byte >> 4, px = x - f.pad + gx;
        if (v && px >= 0 && px < w) out[y * w + px] = mix(out[y * w + px], SUB, v);
      }
    }
    x += f.adv[k];
  }
  return out.subarray(0, (240 - FOOT_Y) * w);   // (on the screen: rows FOOT_Y..239, as the FM-1 shows them)
}

/** the FM-1's screen (RGB565, 240 x 240) shows exactly this footer */
export function footerSays(lcd, text) {
  if (!lcd || lcd.length !== 240 * 240) return false;
  const want = footerPixels(text);
  const n = Math.min(want.length, (240 - FOOT_Y) * 240);   // (the font's last row is past the screen's)
  for (let i = 0; i < n; i++) if (lcd[FOOT_Y * 240 + i] !== want[i]) return false;
  return true;
}
