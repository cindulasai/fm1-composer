// The prompt muse (US-51): suggestions in text2midi's "Describe the music" box, its files unchanged, no language model.
// As you type, grey text after the caret continues the prompt (Tab adds it, → one word, Esc hides); a mistyped word is
// corrected; three buttons offer other next phrases; "Surprise me" writes a whole new prompt. Every phrase comes from
// muse-words.js through a small grammar: what the prompt already has (style, mood, key, tempo, instruments, scene) is
// read first, and only what is missing is suggested, keeping style, mood, key and tempo consistent with each other.
// Surprise me never repeats a style / key / tempo it used recently (a per-browser history), so each prompt it writes
// asks text2midi for different music.
import * as W from './muse-words.js';
import * as G from './muse-world.js';

export const MAX = 2000;                                   // the box's maxlength (App.svelte), t2m MAX_PROMPT_CHARS
const HISTORY = 'composer-studio.muse-history';
const KEEP = 300;                                          // signatures remembered

// ---- seeded randomness: the same text and salt give the same suggestion (no flicker while typing) ----
function hash(s) { let h = 2166136261; for (let i = 0; i < s.length; i++) { h ^= s.charCodeAt(i); h = Math.imul(h, 16777619); } return h >>> 0; }
function rng(seed) {
  let a = hash(String(seed)) || 1;
  const next = () => { a = (a + 0x6d2b79f5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  return { next, int: (n) => Math.floor(next() * n), pick: (l) => l[Math.floor(next() * l.length)], chance: (p) => next() < p };
}

// ---- the library, indexed ----
const BY_ID = new Map(W.STYLES.map((s) => [s.id, s]));
const STYLE_OF = new Map(W.STYLES.flatMap((s) => s.words.map((w) => [w, s])));
const MOOD_OF = new Map(W.MOODS.map((m) => [m.w, m]));
const FEEL_OF = new Map(W.FEELS.map((f) => [f.w, f]));
const INST_WORDS = ['guitar', 'piano', 'bass', 'bassline', 'drums', 'drum', 'synth', 'strings', 'sax', 'saxophone', 'horns', 'horn',
  'flute', 'organ', '808', 'bell', 'bells', 'choir', 'violin', 'cello', 'trumpet', 'trombone', 'clarinet', 'harp', 'rhodes',
  'vibraphone', 'kick', 'snare', 'hats', 'hi-hats', 'claps', 'pads', 'pad', 'arpeggio', 'koto', 'marimba', 'congas', 'clavinet'];
const SCENE_PARTS = [...W.TIMES, ...W.PLACES, ...W.ACTIONS].map((s) => s.toLowerCase());
const ARRANGE_LOW = W.ARRANGE.map((s) => s.toLowerCase());
const STOP = new Set(['with', 'melody', 'riff', 'line', 'lines', 'groove', 'rhythms', 'rhythm', 'pattern', 'call', 'beat', 'section', 'shimmer',
  'drone', 'strum', 'slide', 'roll', 'reel', 'run', 'tremolo', 'flourish', 'colours', 'echoing', 'voices', 'swells', 'hook', 'parade']);
const WORLD_WORDS = [...new Set([...G.REGIONS.flatMap((r) => r.on), ...G.FLAVOURS.map((f) => f.w.toLowerCase()),
  ...G.REGIONS.flatMap((r) => r.inst.flatMap((i) => tokens(i))).filter((w) => w.length >= 4 && !STOP.has(w))])];
const NAMES = { 'hiphop.lofi': 'Lo-fi hip hop', 'hiphop.trap': 'Trap', 'hiphop.boombap': 'Boom bap', 'electronic.house': 'House',
  'electronic.techno': 'Techno', 'funk.classic': 'Funk', 'jazz.swing': 'Swing jazz', 'latin.bossa': 'Bossa nova', 'reggae.roots': 'Roots reggae',
  'rock.classic': 'Classic rock', 'cinematic.orchestral': 'Cinematic orchestral', 'pop.generic': 'Pop' };
// words offered while a word is being typed, most useful first
const VOCAB = [...new Set([...W.STYLES.flatMap((s) => s.words), ...W.MOODS.map((m) => m.w), ...W.FEELS.map((f) => f.w),
  ...W.THEMES.flatMap((t) => t.on), ...INST_WORDS, ...WORLD_WORDS, ...W.STYLES.flatMap((s) => s.nouns)])];
const RANK = new Map(VOCAB.map((w, i) => [w, i]));
// every word the muse itself writes (its phrases, scenes, traditions): never "corrected" as a typo (US-57: the
// "clarinet melody" it had just added became "clarinet melodica", depending on the page's salt)
const OWN = new Set((function words(x) { return typeof x === 'string' ? tokens(x) : x && typeof x === 'object' ? Object.values(x).flatMap(words) : []; })([W, G]));

const seq = (ws, ft) => ft.length > 0 && ws.some((_, k) => ft.every((t, n) => ws[k + n] === t));   // ft appears in ws, in order

export function tokens(text) {
  return text.split(/[^\p{L}\p{N}#.\-']+/u).map((w) => w.replace(/^[-.']+|[-.']+$/g, '').toLowerCase()).filter(Boolean);
}

/** What a prompt already says: style, mood, feel, key, tempo, instruments, scene, arrangement, themes. */
export function analyse(text) {
  const low = text.toLowerCase(), ws = tokens(text);
  const key = text.match(/\b([A-Ga-g])(?:\s+(flat|sharp)|([#b]))?\s+(major|minor)\b/);
  const bpm = low.match(/(\d{2,3})\s*bpm\b/);
  return {
    style: ws.map((w) => STYLE_OF.get(w)).find(Boolean) ?? null,
    mood: ws.map((w) => MOOD_OF.get(w)).find(Boolean) ?? null,
    feel: ws.map((w) => FEEL_OF.get(w)).find(Boolean) ?? null,
    key: key ? { tonic: key[1].toUpperCase() + (key[2] ? ' ' + key[2] : key[3] === '#' ? ' sharp' : key[3] === 'b' ? ' flat' : ''), mode: key[4] } : null,
    bpm: bpm ? +bpm[1] : null,
    inst: ws.some((w) => INST_WORDS.includes(w)),
    scene: SCENE_PARTS.some((p) => low.includes(p)),
    arrange: ARRANGE_LOW.some((p) => low.includes(p)),
    region: G.REGIONS.find((r) => seq(ws, tokens(r.adj))) ?? G.REGIONS.find((r) => ws.some((w) => r.on.includes(w))) ?? null,   // its name first: "North African" is not West African
    flavour: G.FLAVOURS.find((f) => seq(ws, tokens(f.w))) ?? null,
    themes: W.THEMES.filter((t) => ws.some((w) => t.on.includes(w) || (w.length >= 4 && t.on.some((o) => o.length >= 4 && (o.startsWith(w) || w.startsWith(o)))))),
  };
}

// ---- the grammar: a consistent plan for what is missing ----
function plan(a, r, styleId, world = 0.25) {
  const themeStyles = a.themes.flatMap((t) => t.styles);
  // a tradition or a flavour: the one named, else sometimes one that suits the style (or any, before a style is named)
  let region = a.region, flavour = a.flavour;
  const fixed = a.style ?? BY_ID.get(styleId) ?? null;
  if (!region && !flavour && r.chance(world)) {
    const fits = (x) => !fixed || x.styles.includes(fixed.id);
    if (r.chance(0.55)) region = r.pick(G.REGIONS.filter(fits).concat(G.REGIONS.filter(fits).length ? [] : [null])) ?? null;
    else flavour = r.pick(G.FLAVOURS.filter(fits).concat(G.FLAVOURS.filter(fits).length ? [] : [null])) ?? null;
  }
  const worldStyles = (flavour ?? region)?.styles ?? [];                   // a flavour is the more exact of the two
  const style = fixed ?? BY_ID.get(worldStyles.length ? r.pick(worldStyles) : themeStyles.length && r.chance(0.8) ? r.pick(themeStyles) : r.pick(W.STYLES).id);
  const mode = a.key?.mode ?? (a.mood && a.mood.mode !== 'any' ? a.mood.mode : r.chance(0.7) ? style.lean : style.lean === 'minor' ? 'major' : 'minor');
  const themeMoods = a.themes.flatMap((t) => t.moods).filter((w) => { const m = MOOD_OF.get(w); return !m || m.mode === 'any' || m.mode === mode; });
  const moods = W.MOODS.filter((m) => m.mode === mode || m.mode === 'any').map((m) => m.w);
  const [lo, hi] = style.tempo, third = Math.max(1, Math.floor((hi - lo) / 3));
  const lean = a.feel?.lean ?? r.pick(['slow', 'mid', 'fast']);
  const base = lean === 'slow' ? lo : lean === 'fast' ? hi - third : lo + third;
  const feels = W.FEELS.filter((f) => f.lean === lean).map((f) => f.w);
  const themeScenes = a.themes.flatMap((t) => t.scenes);
  const inst = [...style.inst].sort(() => r.next() - 0.5);
  if (region) inst.unshift(r.pick(region.inst));
  const flav = flavour ? flavour.w : region ? region.adj : '';
  const nounish = style.words.filter((w) => w !== 'funky');               // "salsa funk", not "salsa funky"
  const styleWord = r.pick(flav && nounish.length ? nounish : style.words);
  const sw = flav && !a.flavour && !flav.toLowerCase().split(/\s+/).includes(styleWord) ? `${flav} ${styleWord}` : styleWord;   // (a typed flavour is not said twice)
  const placeScene = region && r.chance(0.6) ? `${r.pick(region.places)} ${r.pick(W.TIMES)}` : null;
  return {
    style, mode, lean, region, flavour, sw,
    styleWord, noun: r.pick(style.nouns),
    mood: themeMoods.length && r.chance(0.7) ? r.pick(themeMoods) : r.pick(moods),
    feel: r.pick(feels),
    tonic: r.pick(W.TONICS),
    bpm: Math.min(hi, base + r.int(third + 1)),
    inst1: inst[0], inst2: inst[1], inst3: inst[2],
    tex: r.pick(style.tex),
    scene: placeScene ?? (themeScenes.length && r.chance(0.75) ? r.pick(themeScenes) : scene(r)),
    arrange: r.pick(W.ARRANGE),
  };
}
function scene(r) {
  const t = r.pick(W.TIMES), p = r.pick(W.PLACES), act = r.pick(W.ACTIONS);
  return r.pick([`${act} ${t}`, `${p} ${t}`, `${act} through ${p}`, `like ${act} in ${p}`, `${p}, ${act}`]);
}

/** What text2midi's keyword reader will take from the prompt, in words (null: nothing typed). */
export function hears(text) {
  if (!text.trim()) return null;
  const a = analyse(text), bits = [];
  bits.push(a.style ? NAMES[a.style.id] : 'no style yet (it picks one)');
  if (a.key) bits.push(`${a.key.tonic} ${a.key.mode}`); else if (a.mood && a.mood.mode !== 'any') bits.push(`a ${a.mood.mode} key`);
  if (a.bpm) bits.push(a.bpm >= 30 && a.bpm <= 300 ? `${a.bpm} bpm` : `${a.bpm} bpm is out of range (30–300)`);
  else if (a.feel && a.feel.lean !== 'mid') bits.push(a.feel.lean === 'slow' ? 'slower' : 'faster');
  if (a.flavour) bits.push(`${a.flavour.w} colour`); else if (a.region) bits.push(`${a.region.adj} colour`);   // a flavour is the more exact
  return bits.join(' · ');
}

/** The next phrases the prompt lacks, in order (each joins onto the text as written). */
function nextChunks(a, p) {
  const out = [];
  if (!a.style) out.push(a.mood ? `${p.sw} ${p.noun}` : `${p.mood} ${p.sw} ${p.noun}`);
  if (!a.inst) out.push(`with ${p.inst1} and ${p.inst2}`);
  if (!a.key) out.push(`in ${p.tonic} ${p.mode}`);
  if (!a.bpm) out.push(`at ${p.bpm} bpm`);
  if (!a.scene) out.push(`, ${p.scene}`);
  if (!a.arrange) out.push(`, ${p.arrange}`);
  out.push(`, ${p.tex}`, `, ${p.inst3} on top`);
  return out;
}
function join(text, chunk) {
  if (!text.trim()) return chunk.replace(/^,\s*/, '').replace(/^./, (c) => c.toUpperCase());
  if (chunk.startsWith(',')) return /[,;:—-]\s*$/.test(text) ? chunk.replace(/^,\s*/, /\s$/.test(text) ? '' : ' ') : (text.endsWith(' ') ? chunk.replace(/^,/, '').trimStart() : chunk);
  return /\s$/.test(text) ? chunk : ' ' + chunk;
}
function fit(text, add) {                                 // never past the box's 2000 characters, cut at a word
  const room = MAX - text.length;
  if (add.length <= room) return add;
  const cut = add.slice(0, Math.max(0, room)), sp = cut.lastIndexOf(' ');
  return sp > 0 ? cut.slice(0, sp) : '';
}

// ---- typing: the word being typed ----
function dist(a, b) {                                     // Damerau-Levenshtein (adjacent swaps count 1)
  const d = Array.from({ length: a.length + 1 }, (_, i) => [i, ...Array(b.length).fill(0)]);
  for (let j = 1; j <= b.length; j++) d[0][j] = j;
  for (let i = 1; i <= a.length; i++)
    for (let j = 1; j <= b.length; j++) {
      d[i][j] = Math.min(d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
      if (i > 1 && j > 1 && a[i - 1] === b[j - 2] && a[i - 2] === b[j - 1]) d[i][j] = Math.min(d[i][j], d[i - 2][j - 2] + 1);
    }
  return d[a.length][b.length];
}
/** The word `part` most likely means: {word, fix} — fix: a correction (replace), else a completion (append); null: none. */
export function matchWord(part, r = rng(part)) {
  const p = part.toLowerCase();
  if (!p || VOCAB.includes(p)) return null;
  const pre = VOCAB.filter((w) => w.startsWith(p)).sort((x, y) => RANK.get(x) - RANK.get(y));
  if (pre.length) return { word: pre[Math.min(pre.length - 1, r.int(Math.min(3, pre.length)) * (p.length < 2 ? 1 : 0))], fix: false };
  if (p.length < 3 || OWN.has(p)) return null;
  const lim = p.length >= 6 ? 2 : 1;
  const near = VOCAB.map((w) => [w, Math.min(dist(p, w), w.length > p.length ? dist(p, w.slice(0, p.length)) + 0.5 : 9)])
    .filter(([, d]) => d <= lim).sort((x, y) => x[1] - y[1] || RANK.get(x[0]) - RANK.get(y[0]));
  return near.length ? { word: near[0][0], fix: true } : null;
}

/**
 * The suggestion for `text` (salt: varies it between visits / "Another idea"): {replace, add, alts}.
 * The new text is text.slice(0, text.length - replace) + add; alts are other `add`s (their own replace is the same).
 */
export function complete(text, salt = '') {
  const r = rng(salt + '|' + text);
  if (!text.trim()) {
    const ideas = [0, 1, 2, 3].map((i) => surprise(`${salt}|empty|${i}`, []).text);
    return { replace: text.length, head: '', add: ideas[0], alts: ideas.slice(1).map((t) => t.split(/,| in [A-G]/)[0]) };
  }
  const m = text.match(/([\p{L}\p{N}'-]+)$/u);
  let base = text, replace = 0, head = '';
  if (m) {
    const w = matchWord(m[1], r);
    if (w && w.fix) { replace = m[1].length; base = text.slice(0, -replace); head = w.word; }
    else if (w) { head = w.word.slice(m[1].length); }
  }
  const done = base + head, a = analyse(done);
  const uniq = [];                     // four different ideas: a duplicate is drawn again (bounded), so 51.3's three buttons always come
  for (let i = 0; uniq.length < 4 && i < 32; i++) {
    const p = plan(a, rng(`${salt}|${text}|${i}`));
    const c = nextChunks(a, p)[0];
    const add = fit(text.slice(0, text.length - replace), head + join(done, c));
    if (add && !uniq.includes(add)) uniq.push(add);
  }
  return { replace, head, add: uniq[0] ?? '', alts: uniq.slice(1, 4) };
}

// ---- Surprise me: a whole prompt, never a recent style / key / tempo ----
const TEMPLATES = [
  (p) => `${cap(p.mood)} ${p.sw} ${p.noun} with ${p.inst1} and ${p.inst2}, in ${p.tonic} ${p.mode} at ${p.bpm} bpm, ${p.scene}`,
  (p) => `${cap(p.scene)}: ${an(p.mood)} ${p.sw} ${p.noun}, ${p.inst1} over ${p.inst2}, ${p.bpm} bpm in ${p.tonic} ${p.mode}`,
  (p) => `${cap(p.feel)} and ${p.mood} ${p.sw} in ${p.tonic} ${p.mode}, ${p.bpm} bpm, ${p.tex} and ${p.inst1}, ${p.arrange}`,
  (p) => `${cap(p.styleWord)} ${p.noun} for ${p.scene}: ${p.mood}, ${p.feel}, ${p.inst1}, ${p.tex}, in ${p.tonic} ${p.mode} at ${p.bpm} bpm`,
  (p) => `${cap(an(p.mood))} ${p.feel} ${p.sw} ${p.noun} in ${p.tonic} ${p.mode}, ${p.inst1} leading, ${p.inst2} underneath, ${p.bpm} bpm, ${p.arrange}`,
  (p) => `${cap(p.mood)} ${p.sw} at ${p.bpm} bpm in ${p.tonic} ${p.mode}, ${p.inst1}, ${p.inst2} and ${p.inst3}, ${p.scene}, ${p.arrange}`,
];
const cap = (s) => s.charAt(0).toUpperCase() + s.slice(1);
const an = (w) => (/^[aeiou]/i.test(w) ? 'an ' : 'a ') + w;              // "an airy", "a dreamy"
const sigOf = (p) => `${p.style.id}|${p.tonic}|${p.mode}|${p.bpm}`;

/** A whole new prompt: {text, sig, style, tonic, mode, bpm}. `history`: signatures to avoid, newest last. */
export function surprise(salt = '', history = []) {
  const seen = new Set(history);
  const recent = history.slice(-8).map((s) => s.split('|')[0]);
  const fresh = W.STYLES.filter((s) => !recent.includes(s.id));
  for (let i = 0; i < 80; i++) {
    const r = rng(`${salt}|surprise|${i}`);
    const pool = fresh.length && i < 60 ? fresh : W.STYLES;
    const p = plan(analyse(''), r, null, 0.45);
    if (!pool.includes(p.style) && i < 60) continue;
    const sig = sigOf(p);
    if (seen.has(sig) && i < 79) continue;
    const text = r.pick(TEMPLATES)(p), a = analyse(text), g = a.flavour ?? a.region;
    if (g && !g.styles.includes(p.style.id) && i < 79) continue;               // a place in the scene must not suggest another colour
    return { text, sig, style: p.style.id, tonic: p.tonic, mode: p.mode, bpm: p.bpm };
  }
  return null;                                              // (unreachable: the last try always returns)
}

/** How big the library is: phrases, and how many different whole prompts it can write. */
export function size() {
  const phrases = W.STYLES.reduce((n, s) => n + s.inst.length + s.tex.length + s.words.length + s.nouns.length, 0)
    + W.MOODS.length + W.FEELS.length + W.TIMES.length + W.PLACES.length + W.ACTIONS.length + W.ARRANGE.length
    + W.THEMES.reduce((n, t) => n + t.on.length + t.scenes.length, 0);
  const scenes = W.TIMES.length * W.ACTIONS.length + W.PLACES.length * W.TIMES.length + 2 * W.ACTIONS.length * W.PLACES.length + W.PLACES.length * W.ACTIONS.length;
  const prompts = W.STYLES.reduce((n, s) => n + s.words.length * s.nouns.length * s.inst.length * (s.inst.length - 1) * (s.tempo[1] - s.tempo[0] + 1), 0)
    * W.TONICS.length * 2 * 20 * scenes;
  const world = G.REGIONS.reduce((n, g) => n + 1 + g.on.length + g.inst.length + g.places.length, 0) + G.FLAVOURS.length;
  return { phrases: phrases + world, scenes, prompts: prompts * (1 + G.REGIONS.length + G.FLAVOURS.length), regions: G.REGIONS.length, flavours: G.FLAVOURS.length };
}

// ---- the box ----
function history() { try { return JSON.parse(localStorage.getItem(HISTORY) || '[]').filter((x) => typeof x === 'string'); } catch { return []; } }
function remember(sig) {
  if (!sig) return;
  try { localStorage.setItem(HISTORY, JSON.stringify([...history().filter((s) => s !== sig), sig].slice(-KEEP))); } catch { /* private window: no memory */ }
}
function sigOfText(text) {
  const a = analyse(text);
  return a.style && a.key && a.bpm ? `${a.style.id}|${a.key.tonic}|${a.key.mode}|${a.bpm}` : '';
}

const GHOST_COPY = ['fontFamily', 'fontSize', 'fontWeight', 'fontStyle', 'lineHeight', 'letterSpacing', 'wordSpacing', 'textIndent', 'tabSize',
  'paddingTop', 'paddingRight', 'paddingBottom', 'paddingLeft', 'borderTopWidth', 'borderRightWidth', 'borderBottomWidth', 'borderLeftWidth', 'boxSizing'];

export function attach() {
  const salt = (() => { try { return crypto.getRandomValues(new Uint32Array(1))[0].toString(36); } catch { return String(Date.now()); } })();
  let ta = null, ghost = null, typed = null, hint = null, reads = null, bar = null, chips = null, roll = 0, dismissed = false, composing = false, s = null, queued = false;

  const el = (tag, attrs = {}, ...kids) => { const e = document.createElement(tag); for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v); e.append(...kids); return e; };
  const setValue = (v) => {
    ta.value = v.slice(0, MAX);
    ta.dispatchEvent(new Event('input', { bubbles: true }));       // text2midi's bind:value hears it
    ta.focus();
    ta.setSelectionRange(ta.value.length, ta.value.length);
    ta.scrollTop = ta.scrollHeight;
  };
  const apply = (add, replace) => { dismissed = false; setValue(ta.value.slice(0, ta.value.length - replace) + add); };

  let shown = null;
  function render() {
    queued = false;
    if (!ta || !ta.isConnected) return;
    s = complete(ta.value, `${salt}|${roll}`);
    shown = ta.value;
    const atEnd = ta.selectionStart === ta.value.length && ta.selectionEnd === ta.value.length;
    const show = document.activeElement === ta && atEnd && !composing && !dismissed && !!s.add;
    const cs = getComputedStyle(ta);
    for (const k of GHOST_COPY) ghost.style[k] = cs[k];
    Object.assign(ghost.style, { left: ta.offsetLeft + 'px', top: ta.offsetTop + 'px', width: ta.offsetWidth + 'px', height: ta.offsetHeight + 'px' });
    typed.textContent = ta.value;
    ghost.lastChild.textContent = show ? (s.replace ? ` → ${s.add}` : s.add) : '';
    ghost.hidden = !show;
    ghost.scrollTop = ta.scrollTop;
    ghost.dataset.fix = s.replace ? '1' : '';
    const h = hears(ta.value);
    reads.textContent = h ? `text2midi hears: ${h}` : '';
    reads.hidden = !h;
    chips.replaceChildren(...s.alts.map((alt, i) => el('button', { type: 'button', class: 'studio-muse-chip', 'aria-label': `Add idea ${i + 1}`, title: alt.slice(s.head.length).replace(/^[,\s]+/, ''), 'data-i': String(i) }, label(alt.slice(s.head.length)))));
  }
  const label = (t) => { const x = t.replace(/^[,\s]+/, ''); return x.length > 44 ? x.slice(0, 42) + '…' : x; };
  const later = () => { if (!queued) { queued = true; requestAnimationFrame(render); } };

  function hook() {
    const t = document.querySelector('textarea[aria-label="Describe the music"]');
    if (!t || t === ta) return;
    ta = t;
    const form = ta.form ?? ta.parentElement;
    form.classList.add('studio-muse-host');
    typed = el('span', { class: 'studio-muse-typed' });
    ghost = el('div', { class: 'studio-muse-ghost', 'aria-hidden': 'true' }, typed, el('span', { class: 'studio-muse-grey' }));
    ta.after(ghost);
    hint = el('p', { class: 'studio-muse-hint', id: 'studio-muse-hint' }, 'Grey text is a suggestion: Tab adds it, → adds one word, Esc hides it.');
    reads = el('p', { class: 'studio-muse-reads', 'aria-live': 'polite' });
    chips = el('span', { class: 'studio-muse-chips' });
    bar = el('div', { class: 'studio-muse', role: 'group', 'aria-label': 'Prompt ideas' },
      el('button', { type: 'button', class: 'studio-muse-btn', 'data-act': 'surprise' }, 'Surprise me'),
      el('button', { type: 'button', class: 'studio-muse-btn', 'data-act': 'another' }, 'Another idea'),
      chips);
    form.append(reads, bar, hint);
    ta.setAttribute('aria-describedby', 'studio-muse-hint');

    ta.addEventListener('input', () => { dismissed = false; later(); });
    ['focus', 'blur', 'click', 'select', 'keyup', 'scroll'].forEach((e) => ta.addEventListener(e, later));
    ta.addEventListener('compositionstart', () => { composing = true; later(); });
    ta.addEventListener('compositionend', () => { composing = false; later(); });
    ta.addEventListener('keydown', (e) => {
      if (composing) return;
      if (shown !== ta.value) render();                                     // typed faster than a frame: never act on an old suggestion
      if (!s || ghost.hidden) return;
      if (e.key === 'Tab' && !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey) { e.preventDefault(); apply(s.add, s.replace); }
      else if (e.key === 'ArrowRight' && !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey) {
        const w = s.add.match(/^[\s,:;—-]*[^\s,]+/);
        if (w) { e.preventDefault(); apply(w[0], s.replace); }
      } else if (e.key === 'Escape') { e.preventDefault(); dismissed = true; later(); }
    });
    form.addEventListener('submit', () => remember(sigOfText(ta.value)), true);
    bar.addEventListener('mousedown', (e) => { if (e.target.closest('button')) e.preventDefault(); });   // keep the caret in the box
    bar.addEventListener('click', (e) => {
      const b = e.target.closest('button');
      if (!b) return;
      if (b.dataset.act === 'surprise') { const p = surprise(`${salt}|${Date.now()}|${roll++}`, history()); remember(p.sig); dismissed = true; setValue(p.text); }
      else if (b.dataset.act === 'another') { roll++; dismissed = false; ta.focus(); ta.setSelectionRange(ta.value.length, ta.value.length); }
      else if (b.dataset.i && s) apply(s.alts[+b.dataset.i] ?? '', s.replace);
      later();
    });
    new ResizeObserver(later).observe(ta);
    render();
  }

  window.studioMuse = { analyse, complete, surprise, matchWord, size, hears, words: W, world: G, history,
                        state: () => ({ ghost: ghost && !ghost.hidden ? ghost.lastChild.textContent : '', alts: s ? s.alts : [], add: s?.add ?? '', replace: s?.replace ?? 0 }) };
  new MutationObserver(hook).observe(document.body, { childList: true, subtree: true });
  hook();
}
