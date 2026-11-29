// Studio's mixer (US-41) on text2midi's mute / solo row, its files unchanged: each part's strip gets a fader, a pan and an
// FX button (pan, a 3-band EQ, compressor, reverb send: SoundCraft's DSP in the engine, mixer.rs), and the row a
// master fader. Settings are kept per piece while the page is open. Volume and pan reach the FM-1 on Send (the
// engine applies them to the fitted piece: mixer.rs onto_fm1, US-42); mute, EQ, compressor and reverb stay Studio's.
const ROW = '.mixer[role="group"]';
const kept = new Map();                    // piece title -> { strips: [...], master }
let desk = null, title = '', current = { strips: [], master: 0 };

const STRIP = { gain_db: 0, pan: 0, low: 0, mid: 0, high: 0, comp: 0, reverb: 0 };
const FX = [                                // [field, label, min, max, step, unit]
  ['pan', 'Pan', -1, 1, 0.05, ''],
  ['low', 'Low', -12, 12, 0.5, 'dB'],
  ['mid', 'Mid', -12, 12, 0.5, 'dB'],
  ['high', 'High', -12, 12, 0.5, 'dB'],
  ['comp', 'Compressor', 0, 1, 0.05, ''],
  ['reverb', 'Reverb', 0, 1, 0.05, ''],
];
const dbText = (v) => (v <= -60 ? '−∞' : (v > 0 ? '+' : '') + Number(v).toFixed(v % 1 ? 1 : 0)) + ' dB';
const panText = (v) => (Math.abs(v) < 0.025 ? 'C' : (v < 0 ? 'L' : 'R') + Math.round(Math.abs(v) * 100));
const fxText = (f, v) => (f === 'pan' ? panText(v) : f === 'comp' || f === 'reverb' ? Math.round(v * 100) + '%' : dbText(v));

function send(cmd, args) {
  if (!desk) return null;
  try { return desk.call(cmd, args); } catch { return null; }   // no piece loaded yet: the next open re-sends
}

function el(tag, attrs = {}, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === 'class') e.className = v; else if (k.startsWith('on')) e.addEventListener(k.slice(2), v); else e.setAttribute(k, v);
  }
  e.append(...kids);
  return e;
}

function fader(label, value, oninput, cls = 'fader') {
  const out = el('output', { class: 'value' }, dbText(value));
  const show = (v) => { out.textContent = dbText(v); input.title = `${label}: ${dbText(v)}`; input.setAttribute('aria-valuetext', dbText(v)); };
  const input = el('input', { type: 'range', min: '-60', max: '6', step: '0.5', 'aria-label': label, class: cls,
    oninput: () => { show(+input.value); oninput(+input.value); } });
  input.value = String(value);
  show(value);
  input.addEventListener('dblclick', () => { input.value = '0'; input.dispatchEvent(new Event('input')); });   // back to 0 dB
  return [input, out];
}

function setStrip(i, field, v) {
  current.strips[i] = { ...STRIP, ...current.strips[i], [field]: v };
  send('strip', { track: i, ...current.strips[i] });
  if (field === 'pan') document.querySelectorAll(`input[data-pan="${i}"]`).forEach((e) => { if (+e.value !== v) e.value = String(v); });
}

function panKnob(i, name, value) {                      // pan on the strip itself (the FX panel's pan follows it)
  const show = (v) => { input.title = `Pan ${name}: ${panText(v)}`; input.setAttribute('aria-valuetext', panText(v)); };
  const input = el('input', { type: 'range', min: '-1', max: '1', step: '0.05', 'aria-label': `Pan ${name}`, class: 'studio-pan',
    'data-pan': String(i), oninput: () => { show(+input.value); setStrip(i, 'pan', +input.value); } });
  input.value = String(value);
  show(value);
  input.addEventListener('dblclick', () => { input.value = '0'; input.dispatchEvent(new Event('input')); });   // centre
  return input;
}

function fxPanel(i, name) {
  const s = { ...STRIP, ...current.strips[i] };
  const panel = el('div', { class: 'studio-fx', role: 'dialog', 'aria-label': `Effects ${name}` },
    el('div', { class: 'studio-fx-head' }, el('strong', {}, name), el('span', { class: 'studio-db' }, dbText(s.gain_db)),
       el('span', { class: 'studio-tag', title: 'Heard in Studio; Send gives the FM-1 volume and pan, mute and the effects stay here' }, 'Studio')));
  for (const [f, label, min, max, step] of FX) {
    const out = el('output', {}, fxText(f, s[f]));
    const input = el('input', { type: 'range', min: String(min), max: String(max), step: String(step), 'aria-label': `${label} ${name}`,
      ...(f === 'pan' ? { 'data-pan': String(i) } : {}),
      oninput: () => { out.textContent = fxText(f, +input.value); setStrip(i, f, +input.value); } });
    input.value = String(s[f]);
    input.addEventListener('dblclick', () => { input.value = '0'; input.dispatchEvent(new Event('input')); });   // centre / flat / off
    panel.append(el('label', {}, el('span', {}, label), input, out));
  }
  return panel;
}

function closeFx() { document.querySelectorAll('.studio-fx').forEach((p) => p.remove()); document.querySelectorAll('.studio-fxbtn[aria-expanded="true"]').forEach((b) => b.setAttribute('aria-expanded', 'false')); }

function decorate(row) {
  if (row.dataset.studioMixer === title) return;
  row.querySelectorAll('.studio-add').forEach((e) => e.remove());
  row.dataset.studioMixer = title;
  row.querySelectorAll('.strip').forEach((strip, i) => {
    const name = strip.querySelector('.name')?.textContent?.trim() || `part ${i + 1}`;
    const [input, out] = fader(`Volume ${name}`, current.strips[i]?.gain_db ?? 0, (v) => setStrip(i, 'gain_db', v));
    const fx = el('button', { class: 'studio-fxbtn', 'aria-label': `Effects ${name}`, 'aria-expanded': 'false', type: 'button',
      onclick: (e) => {
        e.stopPropagation();
        const open = fx.getAttribute('aria-expanded') === 'true';
        closeFx();
        if (!open) { fx.setAttribute('aria-expanded', 'true'); strip.append(fxPanel(i, name)); }
      } }, 'FX');
    strip.append(el('span', { class: 'studio-add' }, input, panKnob(i, name, current.strips[i]?.pan ?? 0), fx));      // the dB: its tooltip, the FX panel too
  });
  const [m, mo] = fader('Master volume', current.master, (v) => { current.master = v; send('master', { gain_db: v }); }, 'fader master');
  const loop = row.querySelector('.loop');
  row.insertBefore(el('span', { class: 'studio-add studio-master' }, el('span', { class: 'name' }, 'Master'), m, mo), loop);
}

function sync() {
  const row = document.querySelector(ROW);
  if (!row) return;
  const t = document.querySelector('h2')?.textContent?.trim() || '';
  const parts = row.querySelectorAll('.strip').length;
  if (t !== title || current.strips.length !== parts) {
    if (title) kept.set(title, current);
    title = t;
    current = kept.get(t) ?? { strips: [], master: 0 };
    current.strips = Array.from({ length: parts }, (_, i) => ({ ...STRIP, ...current.strips[i] }));
    current.strips.forEach((s, i) => send('strip', { track: i, ...s }));
    send('master', { gain_db: current.master });
    row.dataset.studioMixer = '';
  }
  decorate(row);
}

export function attach(d) {
  desk = d;
  window.studioMixer = { state: () => ({ title, strips: current.strips.map((s) => ({ ...s })), master: current.master }) };
  new MutationObserver(sync).observe(document.body, { childList: true, subtree: true, characterData: true });
  document.addEventListener('click', (e) => { if (!e.target.closest?.('.studio-fx')) closeFx(); });
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') closeFx(); });
  sync();
}
