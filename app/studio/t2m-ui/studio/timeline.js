// Studio's bar ruler (US-43) over text2midi's arrangement, its files unchanged: a button a bar (click: play from that
// bar; drag across bars: loop them, Loop turned on; double-click or Esc: the region cleared) and a readout (Bar · beat).
// A bar click goes through text2midi's own seek (a click on its section ribbon, so its Play button and playhead follow);
// core.js's play then starts at the bar instead of the section (takeFrom). The region is the desk's `loop` command.
const CANVAS = 'canvas[aria-label^="Arrangement"]';
const HEADER = 168;                                          // text2midi src/lib/layout.ts HEADER_WIDTH
const RIBBON = 26;                                           // its RIBBON_HEIGHT
let wrap = null, desk = null, bars = [], tpq = 960, key = '', ruler = null, readout = null, pending = null, drag = null, region = null;

export function takeFrom(a) {                                // (core.js play) a bar asked for: from there
  if (pending === null) return a;
  const from = pending;
  pending = null;
  return { ...(a ?? {}), from };
}

const call = (c, a) => { try { return desk.call(c, a); } catch { return null; } };
const end = () => bars[bars.length - 1] ?? 0;
const barAt = (tick) => Math.max(0, bars.findIndex((b, i) => tick >= b && tick < (bars[i + 1] ?? Infinity)));

function playFrom(i) {
  const canvas = document.querySelector(CANVAS);
  if (!canvas || !bars.length) return;
  const r = canvas.getBoundingClientRect();
  const x = HEADER + ((bars[i] + 1) / end()) * (r.width - HEADER);   // inside bar i's section on the ribbon
  pending = bars[i];
  canvas.dispatchEvent(new MouseEvent('click', { bubbles: true, clientX: r.left + Math.min(x, r.width - 1), clientY: r.top + RIBBON / 2 }));
}

function setRegion(a, b) {
  const [lo, hi] = a <= b ? [a, b] : [b, a];
  region = [lo, hi];
  call('loop', { from: bars[lo], to: bars[hi + 1] });
  const box = document.querySelector('.mixer .loop input[type=checkbox]');
  if (box && !box.checked) box.click();                      // Loop on (text2midi's checkbox: it tells the engine)
  paint();
}

function clearRegion() {
  if (!region) return;
  region = null;
  call('loop', {});
  paint();
}

function paint() {
  ruler?.querySelectorAll('button').forEach((b, i) => b.classList.toggle('in', !!region && i >= region[0] && i <= region[1]));
  if (ruler) ruler.setAttribute('data-region', region ? `${region[0] + 1}-${region[1] + 1}` : '');
}

function build(canvas) {
  const width = canvas.getBoundingClientRect().width;
  const got = call('bars');
  const view = call('view');
  if (!Array.isArray(got) || got.length < 2 || !view) return;
  bars = got;
  tpq = view.ticks_per_quarter || 960;
  const starts = new Set((view.sections || []).map((s) => s.start));
  ruler = document.createElement('div');
  ruler.className = 'studio-ruler';
  ruler.setAttribute('role', 'group');
  ruler.setAttribute('aria-label', 'Bars: click a bar to play from it, drag across bars to loop them');
  ruler.style.width = `${width}px`;
  ruler.style.paddingLeft = `${HEADER}px`;
  readout = document.createElement('output');
  readout.className = 'studio-pos';
  readout.setAttribute('aria-live', 'off');
  readout.textContent = 'Bar 1 · beat 1';
  ruler.append(readout);
  const n = bars.length - 1;
  for (let i = 0; i < n; i++) {
    const b = document.createElement('button');
    b.type = 'button';
    b.setAttribute('aria-label', `Play from bar ${i + 1}`);
    if (starts.has(bars[i])) b.classList.add('sect');
    b.addEventListener('pointerdown', (e) => {
      drag = { from: i, to: i, was: region };
      e.preventDefault();
      if (b.hasPointerCapture(e.pointerId)) b.releasePointerCapture(e.pointerId);   // a finger: the bars it crosses get pointerenter (US-59)
    });
    b.addEventListener('pointerenter', () => { if (drag) { drag.to = i; region = [Math.min(drag.from, i), Math.max(drag.from, i)]; paint(); } });
    b.addEventListener('click', (e) => { if (e.detail === 0) playFrom(i); });   // keyboard: Enter / Space
    b.addEventListener('dblclick', clearRegion);
    ruler.append(b);
  }
  size(width);
  if (region) region = region[0] < n ? [region[0], Math.min(region[1], n - 1)] : null;   // a new length: clipped
  paint();
  const host = canvas.closest('.host');
  wrap?.remove();
  wrap = document.createElement('div');                      // clipped to the panel; follows the arrangement's sideways scroll
  wrap.className = 'studio-ruler-wrap';
  wrap.append(ruler);
  host?.before(wrap);
  const follow = () => { ruler.style.transform = `translateX(${-host.scrollLeft}px)`; };
  host?.addEventListener('scroll', follow, { passive: true });
  follow();
}

function size(width) {                    // the bars' widths and labels for the arrangement's width: in place, the buttons kept
  ruler.style.width = `${width}px`;
  const bs = ruler.querySelectorAll('button'), span = width - HEADER, n = bs.length;
  const step = Math.ceil(n / Math.max(1, Math.floor(span / 22)));
  bs.forEach((b, i) => {
    b.style.width = `${((bars[i + 1] - bars[i]) / end()) * span}px`;
    b.textContent = i % step === 0 ? String(i + 1) : '';
  });
}

let width = -1;
function sync() {
  const canvas = document.querySelector(CANVAS);
  if (!canvas) { wrap?.remove(); ruler = null; wrap = null; return; }
  const view = call('view');
  const k = `${view?.title}|${view?.end}|${(view?.sections || []).length}`;
  const w = Math.round(canvas.getBoundingClientRect().width);
  if (k !== key || !ruler?.isConnected) { key = k; width = w; build(canvas); }
  else if (w !== width) { width = w; size(canvas.getBoundingClientRect().width); }   // only narrower / wider: the same bars (US-57)
}

function tick() {
  const t = call('transport');
  if (readout && t && bars.length) {
    const i = barAt(t.position);
    readout.textContent = `Bar ${i + 1} · beat ${Math.floor((t.position - bars[i]) / tpq) + 1}`;
  }
}

export function attach(d) {
  desk = d;
  window.studioTimeline = { bars: () => bars.slice(), region: () => (region ? region.map((x) => x + 1) : null), playFrom: (bar) => playFrom(bar - 1) };
  document.addEventListener('pointerup', () => {
    if (!drag) return;
    const { from, to } = drag;
    drag = null;
    if (from === to) { region = region && region[0] === region[1] ? null : region; playFrom(from); }   // no width: a click
    else setRegion(from, to);
  });
  document.addEventListener('pointercancel', () => { if (drag) { region = drag.was; drag = null; paint(); } });   // (the browser took the touch: nothing set)
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') clearRegion(); });
  new MutationObserver(() => sync()).observe(document.body, { childList: true, subtree: true });
  window.addEventListener('resize', () => sync());
  setInterval(tick, 100);
  sync();
}
