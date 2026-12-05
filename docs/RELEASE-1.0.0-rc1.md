# COMPOSER 1.0.0-rc1 · beta

A draft of the notes for the first release of COMPOSER on [The Firmware Hub](https://thefirmwarehub.com). Tag
`v1.0.0-rc1`; package `composer.fwsc`, identity `FM-1_9266710`. Tagged and released on GitHub; not yet submitted
to the Hub (that is the owner's step: see Posting it on the Hub, below).

## What it is

COMPOSER is a firmware for the M-VAVE FM-1 that writes songs on the device. Pick a style and a length, press PLAY,
and it composes drums, bass, chords, a lead and more on up to 8 parts, then plays them. It is also a song player
for pieces you write elsewhere: COMPOSER Studio, in the browser, writes songs from a sentence or a MIDI file and
sends them to the FM-1 over USB.

## What is in it

- **Compose on the FM-1.** NEW SONG: 18 styles (text2midi's 12 and 6 of the FM-1's own: AMBIENT, DNB, RNB, AFRO,
  SYNTHWV, CHIP), a length, then EVOLVE (the first choice: the song plays forever and grows from itself, a move every 8 bars,
  shown on the screen as it happens), LOOP (plays round) or SONG (intro, verse, chorus, bridge, outro, then it ends). A new song
  every press, never the same one twice.
- **Change it while it plays.** Morph the density, the chords or the groove; ask for a new take of one part (GLO);
  ENV composes another song in the same style.
- **Play along and add to it.** Turn SELECT past the last part to `+ NEW PART` and play a key: a new part joins the
  song with its sound ready and the keys playing it; REC records what you play. KEYS FOLLOW keeps your notes on the
  chord sounding now; the black keys perform fills, breaks, builds and key changes.
- **MIX on the FM-1.** Pages of four knobs: VOLUME, PAN, BASS, TREBLE; SPACE, ECHO, WIDTH, DRIVE; CUTOFF, RESONANCE.
  Songs composed on the device come mixed for their style.
- **Every control on screen.** Hold HOME on any screen for what each control does there, now; each press says what
  it did; PRESETS shows the sound's own number (`#118`).
- **204 sounds** in 10 categories: Felucca's and SLOOP's engines, 32 drum kits, sampled piano, strings, horns,
  vibes and flute, GRAIN pads, word-singing voices, and DRONES: 12 heavy, raw analog drones (detuned saws, sub,
  sync, PWM, noise and resonance) that swell in and hold.
- **Play and edit**: sections you launch live, a piano roll, steps, recording, the keys or MIDI IN as a keyboard,
  MIDI out to a DAW, per-part voice modes (POLY, MONO, LEGATO with glide, UNISON).
- **COMPOSER Studio** (browser): a song from a sentence or a MIDI file, a mixer, the FM-1 emulated on the page, and
  Send to your FM-1.

New in this release candidate (v38): its own identity, an even loudness across the sounds (each sound within 3 dB
of its category; level only, nothing else about the sound changed), a release built and signed from the source by
the Hub's shared workflow, and these notes.

## Install it from the Hub

1. Back up the firmware you are on with its own backup. COMPOSER keeps its library where Felucca, SLOOP and the
   firmwares built on them keep their projects: it reads none of it, and its first save writes over it.
2. Open [thefirmwarehub.com](https://thefirmwarehub.com) in **Chrome or Edge** (Web MIDI), on a computer. Use a USB
   data cable straight into the computer; quit your DAW and other MIDI apps.
3. Press **Connect FM-1**, find COMPOSER, press **Install**. It takes about a minute: never unplug while it says
   Writing. The FM-1 restarts on COMPOSER.

**Going back:** Connect FM-1, then **Back to official V15** (M-VAVE's own firmware), or Install on any other card.

**If it does not start:** switch off, hold **OCT−** alone and switch on. COMPOSER's USB rescue starts (it says
`COMPOSER USB RESCUE`) and waits for an installer: install COMPOSER again, V15 or any firmware from the Hub. If even
that fails, follow the Hub's FM-1 rescue guide.

## Posting it on the Hub (the owner's checklist)

1. The GitHub release `v1.0.0-rc1` exists, with `composer.fwsc` and its build attestation ("Built from source on
   GitHub"), made by the Hub's shared workflow `zvenson/fm1-build@v1`.
2. `fmhub.json` at the repository root is current (what, play, cheat, image `docs/card.png`, sounds credits);
   `app/tools/tests/test_hub.py` checks it against the Hub's rules.
3. The live page works: <https://cindulasai.github.io/fm1-composer/> (the FM-1 emulated, running this firmware) and
   <https://cindulasai.github.io/fm1-composer/cheat.html>.
4. Submit the repository on [thefirmwarehub.com](https://thefirmwarehub.com) as its submission page asks, signed in
   as `cindulasai`. The listing reads `fmhub.json`.
5. Say it plainly in the listing and any post: tested in the emulator only, not yet on a real FM-1 (see Known limits).

## Known limits

- **Tested in the emulator only.** Every test runs on a computer (host unit tests, host mode, and fm1-emu running
  the built package). The first test on a real FM-1, installing it from V15 and from another firmware and leaving it
  again, is the owner's and still to come. Until then: at your own risk.
- A beta: how it saves songs may change from one release to the next.
- The update loader is Felucca's; an install cut short is resumed by pressing Install again (the Hub resumes
  loaders that answer `ota-FM-1_9NN`).
- Some sounds meet the master limiter at the ends of the keyboard (C2, C6) at full velocity: plucked and bowed
  models, formant voices and a few others whose level at C4 is in their band. The limiter catches the peak; nothing
  clips.
- Studio previews a few sounds with stand-ins (the singers, the GRAIN pads): the FM-1 itself plays the real ones.

## Reliability (US-86 findings)

- **Flash wear.** Composing (PLAY, GLO, ENV) does not save the song (SAVE does). It writes one 4 KiB settings
  sector (blob 7: the seed counter and the last style) once every 16 songs in the same style, and once whenever
  the style differs from the last one composed. One sector, no wear levelling, about 100,000 erases: 1.6 million
  songs in one style; at worst (another style every time) 100,000 songs, which is 100 songs a day for 2.7 years.
  Proposed (not built: `composer.c`): append each change as a 16-byte record in the erased part of the sector and
  erase only when it is full, 256 records an erase: 25 million songs at worst.
- **CPU.** In fm1-emu's on-chip timing (`FM1_STRICT`, its model of the chip; its default clock is 240 MHz), the
  densest piece (8 parts, 16 voices) with every part singing, every part on a GRAIN pad, every part on PHYS's
  GLASS BOWL (the dearest sound) and on the default sounds never leaves an audio half empty, also with the emulator
  at 100 MHz (`fm1-live --mhz 100`). At 75 and 60 MHz the test fails earlier: the piece pushed over USB is no longer
  saved (the reply is 0x7F, not 0x45), so the audio's own margin below 100 MHz is not measured, and the USB push is
  the first thing to give way. On the host, 8 singing parts take 44 µs per 256 frames and 8 GRAIN parts 71 µs,
  against PHYS GLASS BOWL's 99-103 µs; one 256-frame half lasts 5,805 µs. Not measured on the chip itself.
- **The newer flash chip (UC25HQ80, 0xB36014).** COMPOSER's app, its USB rescue and its update loader accept it
  and the original Puya P25Q80 (0x856014) alike (`FL_JEDEC_OK`; the build refuses code missing either check), so
  saving and updating should work on newer units. Not tried on one.

## Licence and credits

GPL-3.0-only: [`LICENSE`](../LICENSE), and who made what in [`LICENSING.md`](../LICENSING.md), with the licence files
it names (`app/engines/LICENSE`, `app/engines/LICENSE-Apache-2.0-msfa.txt`, `app/assets/samples-cc0/ATTRIBUTION.txt`,
`app/assets/fonts/Terminus-LICENSE.txt`, `app/tools/fonts/OFL.txt`). "M-VAVE" and "FM-1" belong to their owners;
COMPOSER is not made or endorsed by them.
