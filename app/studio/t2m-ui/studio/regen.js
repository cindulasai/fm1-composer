// Studio's "Regenerate bars" (US-44) under text2midi's mixer row, its files unchanged: a part, bars from / to (the
// ruler's region fills them), Take 1 / 2 / 3 (each an alternative for those bars only, from text2midi's takes; the
// rest of the piece as it was), Undo. Each action goes through text2midi's own step (a click on the part's name in
// the arrangement: its lock path, so its view refreshes); core.js's lock runs the action instead (takeAction).
const CANVAS = 'canvas[aria-label^="Arrangement"]';
const RIBBON = 26, LANE = 64;                                 // text2midi src/lib/layout.ts
let desk = null, panel = null, action = null, current = null, title = '';

export function takeAction() {                                // (core.js lock) a regenerate asked for: run it instead
  if (!action) return null;
  const run = action;
  action = null;
  return run();
}

const call = (c, a) => desk.call(c, a);
const el = (tag, attrs = {}, ...kids) => { const e = document.createElement(tag); for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v); e.append(...kids); return e; };

function viaText2midi(track, run) {                           // text2midi's step around `run` (its view follows)
  const canvas = document.querySelector(CANVAS);
  const view = call('view');
  const lane = view.tracks.findIndex((t) => t.id === track);
  if (!canvas || lane < 0) return;
  const r = canvas.getBoundingClientRect();
  action = run;
  canvas.dispatchEvent(new MouseEvent('click', { bubbles: true, clientX: r.left + 12, clientY: r.top + RIBBON + lane * LANE + LANE / 2 }));
  setTimeout(() => { if (action === run) action = null; }, 2000);   // (text2midi's step is async; not taken: dropped)
}

function say(text) { panel.querySelector('.studio-regen-msg').textContent = text; }

function take(k) {
  const track = panel.querySelector('select').value;
  const [from, to] = [...panel.querySelectorAll('input')].map((i) => Number(i.value));
  const same = current && current.track === track && current.from === from && current.to === to;
  viaText2midi(track, () => {
    if (same) call('regen_undo');                             // takes are alternatives: back first, then this one
    let v;
    try { v = call('regen_bars', { track, from_bar: from, to_bar: to, take: k }); } catch (e) {
      if (same) current = null;
      say(String(e).replace(/^Error: /, ''));
      throw e;
    }
    current = { track, from, to, take: k };
    const lines = call('bars');
    const n = v.tracks.find((t) => t.id === track).notes.filter((x) => x[0] >= lines[from - 1] && x[0] < lines[to]).length;
    say(n ? `Bars ${from}–${to} of ${track}: take ${k}. Undo puts them back.`
          : `Bars ${from}–${to} of ${track}: take ${k} has no notes there, kept as silence. Undo puts them back.`);
    paint();
    return v;
  });
}

function undo() {
  if (!current) return;
  const { track } = current;
  viaText2midi(track, () => {
    let v;
    try { v = call('regen_undo'); } catch (e) { current = null; paint(); say(String(e).replace(/^Error: /, '')); throw e; }
    say(`Bars ${current.from}–${current.to} of ${track} are back as they were.`);
    current = null;
    paint();
    return v;
  });
}

function paint() {
  panel.querySelectorAll('[data-take]').forEach((b) => b.setAttribute('aria-pressed', String(!!current && current.take === Number(b.dataset.take))));
  panel.querySelector('.studio-regen-undo').disabled = !current;
}

function build(row) {
  const view = call('view');
  panel?.remove();
  current = null;
  title = document.querySelector('h2')?.textContent?.trim() || '';   // as sync() reads it (a title can end in a space: never rebuild forever)
  const sel = el('select', { 'aria-label': 'Part to regenerate' }, ...view.tracks.map((t) => el('option', { value: t.id }, t.id)));
  const bars = call('bars').length - 1;
  const num = (label, v) => el('input', { type: 'number', min: '1', max: String(bars), value: String(v), 'aria-label': label, inputmode: 'numeric' });
  panel = el('div', { class: 'studio-regen', role: 'group', 'aria-label': 'Regenerate bars of one part' },
    el('span', { class: 'name' }, 'Regenerate'), sel, el('span', {}, 'bars'), num('From bar', 1), el('span', {}, 'to'), num('To bar', Math.min(4, bars)),
    ...[1, 2, 3].map((k) => { const b = el('button', { type: 'button', 'data-take': String(k), 'aria-pressed': 'false' }, `Take ${k}`); b.onclick = () => take(k); return b; }),
    (() => { const b = el('button', { type: 'button', class: 'studio-regen-undo' }, 'Undo'); b.onclick = undo; b.disabled = true; return b; })(),
    el('output', { class: 'studio-regen-msg', 'aria-live': 'polite' }));
  row.after(panel);
}

function fromRuler() {                                        // the ruler's region fills the bars
  const r = window.studioTimeline?.region?.();
  if (!r || !panel) return;
  const [a, b] = panel.querySelectorAll('input');
  a.value = String(r[0]); b.value = String(r[1]);
}

function sync() {
  const row = document.querySelector('.mixer[role="group"]');
  if (!row) { panel?.remove(); panel = null; return; }
  const t = document.querySelector('h2')?.textContent?.trim() || '';
  if (!panel?.isConnected || t !== title) build(row);
}

export function attach(d) {
  desk = d;
  window.studioRegen = { current: () => current && { ...current } };
  new MutationObserver(sync).observe(document.body, { childList: true, subtree: true });
  document.addEventListener('pointerup', () => setTimeout(fromRuler, 0));
  sync();
}
