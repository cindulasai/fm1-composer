// COMPOSER Studio: text2midi's window (left) and fm1-emu's page running COMPOSER (right), side by side, joined by a
// MIDI cable. Send to FM-1 fits text2midi's open piece for the FM-1 (every change reported) and plays its transfer
// SysEx into the cable, paced to the MIDI jack's 31250 baud (slower while the emulator runs slower than real time).
import { transferFrames, savedLibraries, screenName, footerSays } from './fm1link.js';

const $ = (s) => document.querySelector(s);
const BYTES_PER_MS = 2.5;                     // under the jack's 3.125 bytes/ms, with room for a slow emulation
const JACK_PER_MS = 3.125, AHEAD = 2000;     // the jack takes 3.125 bytes per emulated ms; fm1-emu drops past ~1 s of
                                              // backlog (~3125 bytes), so Send keeps its jack queue at most 2000 + a frame
const STATUS_EVERY = 1000;                    // fm1-emu rewrites its status line (the emulated time) once a second: a
                                              // reading may be that stale, so progress counts only past it (never more)
const left = () => $('#t2m').contentWindow, right = () => $('#fm1').contentWindow;
let sending = false;
const sentNames = new Set();                  // the names Send gave the FM-1 since this page loaded (a reload restarts it)

function say(text, kind = '') { $('#status').textContent = text; $('#status').className = kind; }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

function openPiece() {                         // text2midi's open piece, or null
  const desk = left()?.studioDesk;
  if (!desk) return null;
  try { desk.call('view'); return desk; } catch { return null; }
}

setInterval(() => { if (!sending) $('#send').disabled = !openPiece(); }, 500);

$('#send').addEventListener('click', async () => {
  if (sending) return;
  const desk = openPiece();
  if (!desk) return say('Open or make a piece in text2midi first.', 'error');
  const cable = right()?.composerCable;
  if (!cable) return say('The FM-1 emulator has not loaded yet.', 'error');
  if (!cable.connected()) return say(`Press Start on the FM-1, and choose "${cable.name}" in its MIDI in.`, 'error');
  let made;
  try { made = desk.fitted(); } catch (e) { return say(String(e), 'error'); }
  const report = made.report ? made.report.split('\n') : [];
  $('#report ul').replaceChildren(...report.map((t) => Object.assign(document.createElement('li'), { textContent: t })));
  $('#report').hidden = !report.length;
  sending = true;
  $('#send').disabled = true;
  say('Checking the FM-1 …');
  let before = -1;                             // the newest piece in the FM-1's saved flash now: Send must add a newer one
  try { before = Math.max(-1, ...(await savedLibraries()).flat().map((p) => p.seq)); } catch { /* nothing saved yet */ }
  const slow = () => { try { return Math.max(1, Math.min(10, cable.load())); } catch { return 1; } };
  const bar = $('#send-progress');
  bar.hidden = false;
  // US-34: what the FM-1's screens show from now on, every one of them (not only the latest when Studio looks): a
  // switch is a `LIVE: <name>` footer drawn after Send began, after one that was not it, so a `LIVE: <name>` already
  // up (the same name sent again) is not taken for the new switch, and one shown only briefly (a knob turned right
  // after) is still seen
  const name = screenName(made.f1p), screen = () => { try { return cable.screen?.() || null; } catch { return null; } };
  const replaces = [...sentNames].find((n) => footerSays(screen(), `LIVE: ${n}`));   // a live piece not saved yet
  sentNames.add(name);
  let live = false, next = false, atStop = false, wasLive = footerSays(screen(), `LIVE: ${name}`);
  const look = (lcd) => {
    const l = footerSays(lcd, `LIVE: ${name}`);
    if (l && !wasLive) live = true;
    wasLive = l;
    next ||= footerSays(lcd, `NEXT: ${name}`);
    atStop ||= footerSays(lcd, `NEXT AT STOP: ${name}`);
  };
  let unwatch = () => {};
  try { unwatch = cable.onScreen?.(look) || unwatch; } catch { /* an older cable: the latest screen only, below */ }
  try {
    const frames = transferFrames(made.f1p), total = frames.reduce((n, f) => n + f.length, 0);
    let sent = 0;
    say(`Sending "${made.name}": ${made.channels} channels, ${made.notes} notes, ${made.bars} bars …`);
    const emuMs = () => { try { return cable.emulatedMs(); } catch { return NaN; } };
    const e0 = emuMs();
    let waits = 0, queue = 0, done = 0;        // (waits: 50 ms each, 30 s in all, then on as before: no hang)
    for (const f of frames) {
      // a stalled emulator (a busy computer) takes nothing: wait for it rather than overflow its jack
      // the jack's queue as Studio can know it: drained by fm1-emu's progress (counted low: never more than it ran)
      for (;;) {
        const p = Number.isFinite(e0) ? Math.max(done, emuMs() - e0 - STATUS_EVERY) : done;
        queue = Math.max(0, queue - (p - done) * JACK_PER_MS);
        done = p;
        if (!Number.isFinite(e0) || waits >= 600 || queue + f.length <= AHEAD) break;
        waits++;
        await sleep(50);
      }
      queue += f.length;
      cable.send(f);
      sent += f.length;
      bar.value = sent / total;
      await sleep(f.length * slow() / BYTES_PER_MS);   // (fm1-emu drops what is more than a second behind)
    }
    const same = (p) => p.seq > before && p.bytes.length === made.f1p.length && p.bytes.every((x, k) => x === made.f1p[k]);
    // the FM-1 playing (US-34): it takes the piece over at its next bar line, its footer says NEXT: then LIVE: <name>;
    // saved to its flash only once it stops
    let saved = false, saidNext = false, saidStop = false;
    const eSent = emuMs(), t1 = performance.now();
    const log = window.studioSendLog = { e0, eSent, waits, bytes: sent, reads: 0 };   // (what a failed Send leaves to look at)
    const more = Number.isFinite(eSent)        // read back from fm1-emu's saved flash: until it has run 10 s of its own time
      ? () => emuMs() - eSent < 10000 && performance.now() - t1 < 90000     // (90 s at most: a computer too busy to run it)
      : ((tries) => () => log.reads < tries)(Math.ceil(20 * slow()));      // (no emulated time shown: 10 s, longer on a slow one)
    while (!saved && more()) {
      await sleep(500);
      log.reads++;
      look(screen());                          // (the latest too: a cable without onScreen)
      if (live) break;
      if (next && !saidNext) { saidNext = true; say(`Plays from the next bar: "${made.name}" is on the FM-1, waiting for the bar line …`); }
      if (atStop && !saidStop) { saidStop = true; say(`Plays when the FM-1 stops (it has unsaved edits): "${made.name}" waits on the FM-1 …`); }
      try { saved = (await savedLibraries()).some((lib) => lib.some(same)); } catch { /* not saved yet */ }
    }
    log.eEnd = emuMs();
    if (live) say(`Live on the FM-1: "${made.name}"${replaces === undefined ? '' : ` (replaces ${replaces}, not saved yet)`} (read back from its screen: it took over at the bar line; ${made.channels} channels, ${made.notes} notes, ${made.bars} bars). It is saved to LIBRARY when the FM-1 stops.`);
    else if (!saved && atStop) say(`Plays when the FM-1 stops (it has unsaved edits): "${made.name}" waits on the FM-1; stopped, it is saved to the top of LIBRARY.`);
    else if (!saved) throw new Error(`the FM-1 did not save "${made.name}" (if a piece is playing, it is saved when it stops; then Send again)`);
    else say(`On the FM-1: "${made.name}" (read back from its flash; ${made.channels} channels, ${made.notes} notes, ${made.bars} bars, ${report.length ? `${report.length} changes to fit` : 'nothing had to change'}). It is at the top of LIBRARY: press PLAY.`);
  } catch (e) {
    say(`Sending stopped: ${e.message || e}`, 'error');
  } finally {
    unwatch();
    sending = false;
    bar.hidden = true;
    $('#send').disabled = !openPiece();
  }
});

// the divider between the two windows (US-53): drag, arrow keys, double-click resets; remembered in this browser.
// On a phone (US-59) the windows are one column and the same divider sets text2midi's height instead (% of the screen).
{
  const split = document.getElementById('split'), KEY = 'composer-studio.split', KEY_H = 'composer-studio.split-h';
  const phone = matchMedia('(max-width: 720px), (max-height: 500px) and (max-width: 900px)');   // (style.css's)
  const main = document.querySelector('main');
  // by default text2midi's side gets room for its list and a whole arrangement (896 px: 232 list + 600 lanes + padding and a scrollbar), within 62–72 %
  const def = () => Math.max(62, Math.min(72, Math.ceil((896 / Math.max(1, main.clientWidth)) * 100)));
  const DEF_H = 86, LO_H = 40, HI_H = 95;
  let saved = NaN, savedH = NaN;
  const set = (p, keep = true) => {
    p = Math.max(35, Math.min(80, Math.round(p)));
    main.style.setProperty('--split', `${p}%`);
    if (!phone.matches) split.setAttribute('aria-valuenow', String(p));
    if (keep) { saved = p; try { localStorage.setItem(KEY, String(p)); } catch { /* private window: not remembered */ } }
  };
  const setH = (p, keep = true) => {
    p = Math.max(LO_H, Math.min(HI_H, Math.round(p)));
    main.style.setProperty('--split-h', String(p));
    if (phone.matches) split.setAttribute('aria-valuenow', String(p));
    if (keep) { savedH = p; try { localStorage.setItem(KEY_H, String(p)); } catch { /* not remembered */ } }
  };
  const mode = () => {                         // the divider's own words for the layout it is in
    const ph = phone.matches;
    split.setAttribute('aria-orientation', ph ? 'horizontal' : 'vertical');
    split.setAttribute('aria-label', ph ? 'Resize the text2midi window' : 'Resize the two windows');
    split.setAttribute('aria-valuemin', String(ph ? LO_H : 35));
    split.setAttribute('aria-valuemax', String(ph ? HI_H : 80));
    split.setAttribute('aria-valuenow', ph ? String(Math.round(parseFloat(main.style.getPropertyValue('--split-h')) || DEF_H))
                                          : String(parseInt(main.style.getPropertyValue('--split'), 10) || def()));
  };
  try { saved = parseFloat(localStorage.getItem(KEY)); savedH = parseFloat(localStorage.getItem(KEY_H)); } catch { /* none */ }
  set(Number.isFinite(saved) ? saved : def(), false);
  setH(Number.isFinite(savedH) ? savedH : DEF_H, false);
  mode();
  phone.addEventListener('change', mode);
  addEventListener('resize', () => { if (!Number.isFinite(saved)) set(def(), false); });
  const at = (e) => { const r = main.getBoundingClientRect(); return ((e.clientX - r.left) / r.width) * 100; };
  let grab = null;                             // phone: where the drag began (finger y, height)
  split.addEventListener('pointerdown', (e) => {
    split.setPointerCapture(e.pointerId); document.body.classList.add('splitting'); e.preventDefault();
    grab = { y: e.clientY, h: parseFloat(main.style.getPropertyValue('--split-h')) || DEF_H };
  });
  split.addEventListener('pointermove', (e) => {
    if (!split.hasPointerCapture(e.pointerId)) return;
    if (phone.matches) { if (grab) setH(grab.h + ((e.clientY - grab.y) / Math.max(1, innerHeight)) * 100); } else set(at(e));
  });
  const end = (e) => { if (split.hasPointerCapture?.(e.pointerId)) split.releasePointerCapture(e.pointerId); document.body.classList.remove('splitting'); grab = null; };
  split.addEventListener('pointerup', end);
  split.addEventListener('pointercancel', end);
  split.addEventListener('dblclick', () => {
    if (phone.matches) { setH(DEF_H, false); savedH = NaN; try { localStorage.removeItem(KEY_H); } catch { /* none */ } return; }
    set(def(), false); saved = NaN; try { localStorage.removeItem(KEY); } catch { /* none */ }
  });
  split.addEventListener('keydown', (e) => {
    const now = +split.getAttribute('aria-valuenow'), step = e.shiftKey ? 10 : 2;
    if (phone.matches) {
      const next = { ArrowUp: now - step, ArrowDown: now + step, Home: LO_H, End: HI_H }[e.key];
      if (next !== undefined) { setH(next); e.preventDefault(); }
      return;
    }
    const next = { ArrowLeft: now - step, ArrowRight: now + step, Home: 35, End: 80 }[e.key];
    if (next !== undefined) { set(next); e.preventDefault(); }
  });
}

// the FM-1 on a phone (US-59): below the piece, folded and unfolded by its heading (folded, it keeps running)
{
  const btn = document.getElementById('fm1-toggle'), fm1 = document.getElementById('fm1');
  btn.addEventListener('click', () => {
    const open = btn.getAttribute('aria-expanded') !== 'true';
    btn.setAttribute('aria-expanded', String(open));
    fm1.classList.toggle('folded', !open);
  });
}
