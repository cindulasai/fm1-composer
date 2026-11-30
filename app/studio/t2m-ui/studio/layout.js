// The notes panel as a DAW (US-53), text2midi's files unchanged: each part's mute / solo / fader / FX sit in that
// part's lane header on the arrangement (the strips stay text2midi's and Studio's nodes, only placed over the lane;
// the part's name and instrument stay readable and clickable), the title and transport stick to the top while the
// panel scrolls, and an empty panel says how to start. Too narrow for the lanes (the arrangement scrolls sideways):
// the strips go back to their own row.
const RIBBON = 26, LANE = 64, HEADER = 168;                  // text2midi's layout.ts
const TOUCH = matchMedia('(max-width: 720px), (pointer: coarse)');   // (theme.css's: 40 px targets do not fit a lane header)
let queued = false;

function place() {
  queued = false;
  const main = document.querySelector('#app .app > main'), row = document.querySelector('.mixer[role="group"]');
  const canvas = main?.querySelector('.host canvas[aria-label^="Arrangement"]');
  if (!main || !row || !canvas) return;
  const host = canvas.closest('.host');
  const strips = [...row.querySelectorAll(':scope > .strip')];
  const fits = !TOUCH.matches && host.scrollWidth <= host.clientWidth + 1 && canvas.clientHeight >= RIBBON + strips.length * LANE;
  row.classList.toggle('studio-lanes', fits);
  if (!fits) { strips.forEach((s) => { s.style.top = s.style.left = ''; }); return; }
  const m = main.getBoundingClientRect(), c = canvas.getBoundingClientRect();
  const top = c.top - m.top + main.scrollTop, left = c.left - m.left + main.scrollLeft;
  strips.forEach((s, i) => {
    s.style.top = `${Math.round(top + RIBBON + i * LANE + 2)}px`;
    s.style.left = `${Math.round(left + 6)}px`;
    s.style.width = `${HEADER - 12}px`;
  });
}
const later = () => { if (!queued) { queued = true; requestAnimationFrame(place); } };

function start() {                                           // the empty panel: three ways in
  const empty = document.querySelector('#app .app > main .empty');
  if (!empty || empty.querySelector('.studio-start')) return;
  const btn = (text, cls, on) => { const b = document.createElement('button'); b.type = 'button'; b.className = cls; b.textContent = text; b.addEventListener('click', on); return b; };
  const box = () => document.querySelector('textarea[aria-label="Describe the music"]');
  const card = document.createElement('div');
  card.className = 'studio-start';
  const steps = [
    ['Describe it', 'Type a few words in the prompt box: grey text finishes your idea, Tab takes it.', btn('Write a prompt', '', () => box()?.focus())],
    ['Let it surprise you', 'A whole new prompt each time: style, key, tempo, a scene.', btn('Give me a prompt', 'primary', () => {
      const t = box(), s = window.studioMuse?.surprise(String(Date.now()), window.studioMuse.history());
      if (!t || !s) return;
      t.value = s.text; t.dispatchEvent(new Event('input', { bubbles: true })); t.focus();
    })],
    ['Hear an example', 'Open one of the pieces in the list and press Play.', btn('Open the first example', '', () => document.querySelector('#app aside li button')?.click())],
  ];
  steps.forEach(([h, p, b], i) => {
    const step = document.createElement('div');
    step.className = 'studio-step';
    const n = document.createElement('span'); n.className = 'studio-step-n'; n.textContent = String(i + 1);
    const hh = document.createElement('strong'); hh.textContent = h;
    const pp = document.createElement('p'); pp.textContent = p;
    step.append(n, hh, pp, b);
    card.append(step);
  });
  empty.append(card);
}

export function attach() {
  const go = () => { later(); start(); };
  new MutationObserver(go).observe(document.body, { childList: true, subtree: true });
  new ResizeObserver(later).observe(document.documentElement);
  addEventListener('resize', later);
  TOUCH.addEventListener('change', later);
  // US-59: an on-screen keyboard covers the bottom of a phone's screen: the prompt box (and Studio's page around this
  // window) scroll so the box stays in view while it is typed in
  const keep = () => {
    const t = document.activeElement;
    if (t?.matches?.('textarea[aria-label="Describe the music"]')) t.scrollIntoView({ block: 'center', inline: 'nearest' });
  };
  document.addEventListener('focusin', (e) => { if (e.target.matches?.('textarea[aria-label="Describe the music"]')) setTimeout(keep, 300); });
  (window.visualViewport ?? window).addEventListener('resize', keep);
  try { window.parent?.visualViewport?.addEventListener('resize', keep); } catch { /* another origin: its own */ }
  window.studioLayout = { place, lanes: () => !!document.querySelector('.mixer.studio-lanes') };
  go();
}
