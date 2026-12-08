# COMPOSER for the M-VAVE FM-1

COMPOSER is community firmware for the M-VAVE FM-1. It turns the FM-1 into a player for finished, multi-part
arrangements made on your computer. You keep a library of pieces on the FM-1, pick one, play it, and choose
the sound of each of its up to 8 channels on the device. Mute and solo channels as it plays and set the tempo.
Your choices are saved with the piece.

**COMPOSER Studio** writes those pieces with you, in your browser. Describe the music in plain English, and an AI
writes a brief. [text2midi](https://github.com/cindulasai/text2midi_v2)'s composer, running in the page, turns it into
a full arrangement, and one click pushes it to the FM-1 beside it, where you play it and hear it. On the computer,
`fm1c` also turns any MIDI file into a piece and pushes it over USB. Every reduction made to fit the FM-1 is reported.

![COMPOSER Studio: an idea on the left becomes a piece, which plays on the FM-1 emulator on the right](docs/studio.png)

It is inspired by [SLOOP](https://github.com/isod89/sloop-fm1). It is a different instrument, a library player
rather than a live groovebox, and is built on the same community platform (Dinghy / Felucca).

> **Status:** developed and tested in the emulator [fm1-emu](https://github.com/joakimeriksson/fm1-emu)
> (including its on-chip timing mode). It has **not yet been run on a real FM-1**. Installing a community
> firmware on hardware is at your own risk.
> Both FM-1 flash chips are supported: the original Puya P25Q80 and the UC25HQ80 in newer units
> (JEDEC 0xB36014), by the app and by its update loader; the build refuses firmware that does not check for both.

## Quick start (in the emulator)

From the `app` folder of this repository (macOS on Apple silicon, or Linux; Python 3.11+):

```sh
python3 -m venv ../.venv && ../.venv/bin/pip install -q -r tools/requirements.txt && ../.venv/bin/python -m playwright install chromium-headless-shell
```

Then:

```sh
sh tools/get_emu.sh                                         # fm1-emu 0.5.1, checksum-verified, into ../vendor
gh run download -n composer-fwsc -D build                   # the firmware CI built (needs the GitHub CLI)
./fm1c emu                                                  # COMPOSER in fm1-emu, with USB
./fm1c convert song.mid -o song.f1p                         # in a second terminal
./fm1c push song.f1p                                        # "pushed 1, verified 1"
```

`fm1c emu` keeps the emulated FM-1's library in `~/.fm1c/emu-flash.bin`, so it is still there next time
(`--flash FILE` picks another).

## COMPOSER Studio

One page, two apps you may already know, joined by a MIDI cable:

- **Left: [text2midi](https://github.com/cindulasai/text2midi_v2)'s own window**, the same one as its desktop app.
  Describe the music and press **Make it**, or pick an example. Reroll any part, try takes, lock what you like, undo,
  and hear it with **Play**. text2midi's composer runs in the page (compiled to WebAssembly); the AI is called straight
  from the page with your own key.
- **Prompt ideas**, in text2midi's prompt box (no AI involved): as you type, grey text finishes your word and adds
  what the prompt still lacks (a style, instruments, a key, a tempo, a scene, an arrangement idea). **Tab** takes it,
  **→** takes one word, **Esc** hides it. Typos are fixed (`lofy` → lofi); a tradition or instrument steers it
  (`sitar`, `kora`, `salsa`, `gamelan`: 34 traditions, 66 genre flavours). **Surprise me** writes a whole new prompt,
  never repeating a recent style, key and tempo; **Another idea** and the idea buttons offer more. A line under the box
  says what text2midi's keyword reader will take from it (`text2midi hears: Lo-fi hip hop · D minor · 80 bpm`).
- **The notes panel** shows the whole piece; the title and Play stay on top as you scroll. Drag the divider between
  text2midi and the FM-1 to give either more room (arrow keys too; double-click resets). An empty panel offers
  three ways in: write a prompt, have one written, or open an example.
- **The mixer**, in each part's header on the arrangement: M / S, a volume fader and an **FX** button
  (pan, a 3-band EQ, a compressor, a reverb send), and **Master** sets the whole mix. You hear it in Play.
  **Send to FM-1** takes each part's volume (× Master) and pan along, as that channel's volume and pan on the FM-1
  (the report lists each change). Mute, solo and the effects stay Studio's (SoundCraft's DSP, MIT OR Apache-2.0):
  the FM-1 has its own. Double-click a fader to put it back; settings stay with each piece while the page is open.
  The mix is soft-clipped, never past full scale.
- **The FM-1's sampled sounds in Play.** A part that Send puts on the FM-1 as PIANO, STRINGS, HORNS, VIBES or FLUTE plays those very samples in Studio too: the tables are built from the firmware's own `engines/felucca_samples.h`, and Studio decodes them exactly as the firmware does (tested sample for sample). The envelope and the mix around them are Studio's own, so Play sounds like the FM-1's sampled sets without being identical to them. The GRAIN pads (CLOUD PAD, FROZEN, SHIMMER and the rest of SWEET 2) are not granulated in Studio: each plays the sample set its grains are cut from, at its pitch, with a slow pad swell (SPEC decision 105), so it is near the FM-1's sound, not the same. A part on another sound plays Studio's preview sound; a build without the tables says so and uses the preview.
- **The bar ruler**, above the arrangement: click a bar to play from it (Tab to a bar and press Enter works too); the readout shows where you are (`Bar 5 · beat 2`). Drag across bars to loop just those (Loop turns on); double-click the ruler or press Esc to clear the region, and Loop goes back to looping the whole piece. Clicking a section on the coloured ribbon still plays from that section.
- **Regenerate bars**, under the mixer row: pick a part and bars (dragging on the ruler fills them), then **Take 1**, **2** or **3**: each gives those bars only a fresh take from text2midi, every other note of the piece stays exactly as it was. Try another take for the same bars, play it (loop the bars on the ruler), and keep the one you like; **Undo** puts the bars back. The part is locked afterwards, since its notes are now yours (click its name to unlock it). Send to FM-1 carries the new bars.
- **Right: [fm1-emu](https://github.com/joakimeriksson/fm1-emu)'s own page**, the FM-1 emulator, running COMPOSER.
  Studio shows up in its **MIDI in** list as "COMPOSER Studio", like a MIDI keyboard would.
- **Send to FM-1** fits text2midi's piece to the FM-1 (every change is listed) and plays it into that cable, into the
  FM-1's MIDI IN (more slowly when the emulator runs slower than real time on this computer). Studio reads the piece
  back from the emulated flash before it says "On the FM-1". Press PLAY on the
  FM-1 (or Space) to hear it there.
- **Send while it plays**: if the FM-1 is playing, the new piece takes over at the next bar line, from its bar 1,
  at its own tempo, keeping the sounds, mutes, solos and effects you changed on the FM-1. Its footer shows
  `NEXT: <name>` until the switch, then `LIVE: <name>`; the piece is saved to the library once you stop. If you have
  unsaved edits on the FM-1, nothing is dropped: it waits and shows `NEXT AT STOP: <name>`, and switches when you stop.
  Send again before you stop and the newer piece replaces the live one at the next bar; the replaced piece is not
  saved, and Studio's status says `(replaces <name>, not saved yet)`.

Both apps run unchanged, at pinned versions: Studio adds only the cable, the Send button, and the small stand-in
that answers text2midi's window in the browser in place of its desktop shell.

To run it, from `app` (after the Quick start's first line; needs Rust and Node.js, see "Building and checking"):

```sh
sh tools/get_web_emu.sh             # fm1-emu's page, built at its pinned commit
gh run download -n composer-fwsc -D build                   # the firmware CI built
sh tools/studio_key.sh              # optional: your MiniMax key into a git-ignored file
./fm1c studio                       # builds Studio once, then opens http://127.0.0.1:8714/
```

text2midi's **Settings** (⚙) takes a key for any of its providers instead. In this page the key stays in this browser
(its local storage), and it is sent only to the provider you picked.
`tools/studio_key.sh` writes `studio/web/local/ai.json` (git-ignored, readable only by you). `fm1c studio` serves
the page to this computer only (127.0.0.1).

### Try it in your browser

Studio runs at **https://cindulasai.github.io/fm1-composer/**: CI publishes it after every green build of `main`
(the exported page is tested in a browser first). You bring your own AI key; it stays in your browser. Without a key
you can still open text2midi's example pieces and send them to the FM-1.

To host Studio yourself, export it as plain files (after the steps above) and put them on any static web server:

```sh
./fm1c studio --export site         # the whole Studio, with the firmware; never your AI key
python3 -m http.server -d site 8000 # then open http://127.0.0.1:8000/
```

## Playing

**Hold HOME** (0.6 s) on any screen for a help page: every control and what it does there, right now. SELECT turns its pages; the music plays on; let go and you are back where you were. A short press of HOME works as below.

| Screen | Control | Does |
| --- | --- | --- |
| LIBRARY | SELECT | moves through the pieces, newest first, one at a time |
| | ALGORITHM | moves a page (four pieces) at a time, stopping at the first and the last |
| | PLAY | opens the piece and plays it |
| | SAVE | NEW SONG: a set-up screen for an empty piece. KNOB1 the channels (1 to 8, default 4: DRUMS, BASS, CHORDS, LEAD), KNOB4 picks one, PRESETS its sound's type and ALGORITHM the sound (US-98; STYLE'S: the role's own), KNOB2 the tempo (40 to 240 BPM, default 120), KNOB3 the length (1 to 64 bars, default 8). PLAY makes it, saved at once as `NEW 1` (`NEW 2`… when the name is taken), and opens it in PLAYER: fill it with STEPS, REC or EDIT. HOME cancels: nothing is made. A full library says `LIBRARY FULL` and makes nothing. SELECT is the STYLE, round in a ring both ways (one left of POP is EMPTY, one right of EMPTY is POP): EMPTY (the above), or one of 18 styles to compose a song on the FM-1 (below): ALGORITHM then picks the key and mood (C MAJ … B MIN), PLAY composes it and GLO (SURPRISE) picks the style, key, mood and tempo too. SEQ: LOOP (the song plays round until stopped), SONG (an intro, verses, choruses, a bridge and an outro with a build: it plays through once, rings out and stops) or EVOLVE (the song plays forever and grows from itself: see EVOLVE below), shown beside the length, kept with the style (US-76, US-87); a new FM-1 starts on EVOLVE, then on what you composed last (US-90) |
| | SAVE, then REC (a style picked) | YOUR IDEA (US-82): a bar of clicks at the tempo shown (`PLAY YOUR IDEA  4 3 2 1`, the beat large), then play up to 2 bars on the note keys (or a keyboard on MIDI IN), heard on the style's lead sound, the notes appearing as dots (`BAR 1`, `BAR 2` large, the chip red). It stops after 2 bars, or sooner at REC (or any button). Then `YOUR IDEA` with `7 NOTES · A MINOR` large: the key you played in is set as ALGORITHM's (turn ALGORITHM to change it). PLAY, GLO (SURPRISE) and, in PLAYER, ENV (AGAIN) compose songs whose melody starts each verse and chorus with your idea, then varies and answers it; the other parts are composed as without it. In PLAYER, GLO's new take of the melody states it again with new answers; a MORPH keeps it. REC again: play it again (no notes: nothing changes, `NO NOTES: REC TO TRY AGAIN`). Hold REC 1 s, or turn to EMPTY: `IDEA CLEARED`. The idea lasts until then or a power cycle (a saved song keeps its notes). NEW SONG's footer says what PLAY, REC and GLO do (`PLAY · REC YOUR IDEA · GLO SURPRISE`; with an idea `GLO SURPRISE · WITH YOUR IDEA`, and `YOUR IDEA  HOLD REC CLEARS` above the knobs) |
| | ARP | adds the selected piece to the **setlist** (up to 16; the same piece may come more than once): `SET 3: name` |
| | SEQ | plays the setlist: each piece takes over at the end of the one before, with no gap (`SET 2/3 name`); the last plays once, then `SET DONE`. STOP, HOME or a piece pushed meanwhile ends it; SEQ again starts from the top. Kept across power-off; a piece deleted from the library leaves the set |
| | GLO | clears the setlist (`SET CLEARED`) |
| | FX | deletes the selected piece, after a question: the footer asks `DELETE name? FX = YES`, FX again deletes it from flash (`DELETED name`; the selection moves to the next). Any other button, an encoder turn or a key cancels and does nothing else. A deleted piece leaves the setlist too |
| | REC | MIDI Out on / off. The footer briefly confirms `MIDI OUT ON` or `MIDI OUT OFF`. Defaults to off and keeps your setting through a power cycle. On, whatever plays also goes out as USB MIDI for a DAW or another synth: part N on channel N (1 to 8), the piece's first DRUMS part on channel 10, the velocities heard; muted parts stay quiet there too; a stop, the next piece or a mute sends all-notes-off; MIDI clock (24 a quarter) with start / stop. A computer not reading it never holds up the sound: what does not fit is dropped |
| PLAYER | PLAY | stops / plays (from the start). The progress bar below the parts shows elapsed and remaining time for the song or active section loop. Part rows grow when there are fewer parts and make room for all eight. |
| | hold SEL + OCT+ | adds a channel after the last (up to 8), selected: its role the first of DRUMS, BASS, CHORDS, LEAD, PAD, ARP, COUNTER, PERC the piece lacks, PRESETS and ALGORITHM pick its sound; fill it with STEPS, REC or EDIT. Full: `8 CHANNELS MAX`; no room in the piece: `PIECE FULL` |
| | hold SEL + OCT- | removes the selected channel and its notes once you say yes (`REMOVE CH 3? PLAY = YES`; any other button keeps it). The channels after it move down one, their sounds, effects, mutes and solos with them; while playing, its notes let go at once. A song keeps at least 1 channel. Both are edits: SAVE keeps them, and the undo history starts again |
| | KNOB1 (or SELECT) | picks a channel |
| | PRESETS (not recording) | the sound's **type** (US-98): KEYS, PADS, BASS, LEADS, BELLS, STRINGS, VOICES, DRONES, FX, round; it lands on the sound you last used there (else its first). A DRUMS / PERC channel stays in DRUMS: its 35 kits. Each turn shows the category, the place, the sound's own number (of all 204, to find it again) and the sound large at the bottom, `PADS 3/18  #118` over `SOFT PAD`, for 2.5 s; the footer then says `PADS 3/18  #118  SOFT PAD` (in EDIT and STEPS too) |
| | ALGORITHM | the **sound** in that type, heard at once, round at the type's ends (a DRUMS / PERC channel: its kits). Before playing (NEW SONG), while playing or stopped, the same two knobs. The sound id is what is saved, so pieces and saved choices are unchanged (US-72) |
| | KNOB2 | tempo, 30 to 300 BPM |
| | SELECT past the last part | **`+ NEW PART`**: the row under the parts; play a key and a new part is added (the first role the song lacks, its sound ready; PRESETS another type, ALGORITHM another sound: turned on the row, either adds it too), KEYS on, that key already playing in it; REC records into it |
| | white keys F3 to F4 (1 to 8) | mute channel 1 to 8 (the footer says `DRUMS MUTED · ARP PLAYS KEYS`: to play notes, turn KEYS on with ARP) |
| | hold SEL + white key | solo |
| | keys F#4 to G5 (a piece with sections) | launch section 1 to 14: it starts at the next bar line (or where the playing section ends); stopped, it plays from that section; the playhead shows the section and the bar:beat in it (`VERSE1 3:2`), the strip under the channels lists them (playing amber, next white) |
| | OCT+ / OCT- (more than 14 sections) | the keys launch sections 15 to 24 / 1 to 14 |
| | SEQ | section loop on / off: the playing section repeats |
| | hold SEQ (0.6 s) | **EVOLVE** on / off (US-87) for the playing piece: it grows from itself, one change at a time (`EVOLVE ON`; off: `EVOLVE OFF: SONG AS IT WAS`). The header says `EVOLVE`, the personality and the chapter; each change is said on a card where the position was (US-88: see EVOLVE below) |
| | KNOB4 (EVOLVE on) | the personality: AUTO, GROW, DREAM, REMIX, JAZZ, CINEMA, MINIMAL (the knob bar shows `EVOLVE`; the glide stays as it was) |
| | hold F#3 (black key, KEYS off) | **FILL** (US-83): the drums play a roll (snare, then toms, getting busier) for as long as you hold it; let go: a crash on the next bar's first beat. `FILL` shows large. A piece without a DRUMS part: `NO DRUMS`, nothing changes |
| | hold G#3 | **BREAK**: only the drums (kick and hats) and the bass play, darker; let go: everything comes back on the next bar, your mutes as they were. `BREAK` shows large |
| | hold A#3 | **BUILD**: a snare roll that speeds up bar by bar (quarters, eighths, sixteenths, thirty-seconds), the kick drops out, the sound opens up; `BUILD 2/4` shows large. Let go: the **DROP** on the next bar: everything back with a crash and a bar of extra punch (`DROP!`) |
| | C#4 / D#4 | **KEY** down / up one semitone (−6 to +6), from the next bar; the drums never move. `KEY +2  D MAJ` shows large for a second (a song composed here names its key; any other piece: `KEY +2`) |
| | (the black keys) | live only: nothing is written to the piece (SAVE keeps it as it was), STOP puts everything back (key 0). The footer reminds you on a playing piece: `BLACK: FILL BREAK BUILD KEY-+`. With KEYS on they are KEYS' keys, as before |
| | ARP | KEYS on / off (on a song composed here, KEYS picks its LEAD part if the drums were selected): the 27 note keys play the selected channel's sound over the piece (instead of muting and launching), in the piece's key: text2midi's (from the brief, carried in the piece), else guessed from its notes. The white keys walk the scale, C4 = the root; the black keys are silent. The footer says it: `KEYS D DOR` |
| | OCT- / OCT+ (KEYS on) | the keys an octave down / up, 3 at most |
| | ENV (KEYS on) | auto-chords: off, FOLLOW, TRIAD, 7TH, 9TH, SUS4, POWER (SLOOP's): a white key plays its degree's chord, up to 4 notes, voiced nearest the last one; the black keys, held before the white key, change it (SLOOP's CHORD+): F# minor / major third, G# + 7th, A# sus4, C# + 9th, D# inverted. **FOLLOW** (US-84) plays along on the chord the song is playing now (read from its CHORDS / PAD parts): the white keys walk that chord's notes up from C4, the black keys play the scale note between, and when the chord changes the keys change with it (a held note keeps sounding). It shows large where the position is: `FOLLOW · Am7`; a piece with no chord part: `FOLLOW: SCALE` (the keys play the scale) |
| | ENV (KEYS off, a song composed here) | AGAIN: another song from the same NEW SONG choices, a new seed, opened playing (unsaved: asks first, ENV again makes it, any other button keeps this one; US-67) |
| | KNOB3 / KNOB4 (KEYS off) | the selected channel's voice mode, AUTO / POLY / MONO / LEGATO (AUTO: what its sound brings, SLOOP's; MONO retriggers one voice, LEGATO glides between overlapping notes without retriggering; then UNISON, four detuned voices on one note; MONO, LEGATO and UNISON each come plain, LO and HI: which held note sounds, the last, the lowest or the highest) / its glide, 0 to 127 (0: none; a SLIDE still glides). The footer says it: `VOICE 2 AUTO LEGATO GLIDE 36` (AUTO and the mode the sound plays), `VOICE 1 MONO GLIDE 40`, `VOICE 3 UNI LO GLIDE 0`. SAVE keeps them with the piece |
| | SEL held + KNOB1 / KNOB2 / PRESETS (a song composed here) | **MORPH** the whole song while it plays (US-77): **DENSITY** (1/5 to 5/5, 3/5 as composed: sparser / busier drums, chord rhythm, arp and melody), **CHORDS** (1/N as composed, then the mood's other progressions, flowing on across sections; the drums stay note for note), **GROOVE** (1/8 as composed, then a new bass line and melody). `DENSITY 4/5` shows large where the position is; the turns settle, then the song is composed again and comes in from bar 1 when it loops, no stop (stopped, a section looping or a SONG: at once; `DENSITY 4/5 FROM BAR 1`, then `PLAYING`). Back to the setting as composed: the very notes it had. Unsaved, as a new take (SAVE keeps it, HOME asks); `TOO MANY NOTES TO MORPH` when a long busy song does not fit 32 KB twice (it plays on as it was); any other piece: `MORPH: SONGS MADE HERE ONLY`. While SEL is held on a song composed here the knob bar reads `DENSITY` `CHORDS` `ENERGY` `SWING` with their settings, and the footer `PRESETS: GROOVE 1/8` (US-78) |
| | SEL held + KNOB3 / KNOB4 | **ENERGY** (−50 to +50: every note plays softer / harder) / **SWING** (0 to 100: every channel swings at least this much, on top of its own). Heard at once and kept with the song by SAVE |
| | KNOB3 / KNOB4 (KEYS on) | the scale (SLOOP's 16: CHR MAJ MIN DOR MIX PEN MPEN HARM PHRY LYD LOC MEL BLUES WHOLE DIMHW DIMWH, then CHROMATIC: every key as it is) / the root |
| any but LIBRARY | MIDI IN (USB or the jack) | notes play as sent (no scale): MIDI channel 1 to 8 on channel 1 to 8 in its sound (a channel the piece does not have: the selected one), other MIDI channels on the selected one. Live notes (keys and MIDI) take at most 4 of the 16 voices; while one sounds the piece keeps to 12 and never cuts it. A note-off lost to a full MIDI buffer ends every MIDI note (as SLOOP 2.8.3); leaving the piece ends them too |
| | SAVE | saves the song you are on (never a second copy): its tracks and their sounds, mixer levels, effects, envelopes, mute and solo choices, tempo, Energy, and Swing. A song not yet in the library is kept once, then saved over. Nothing changed: `ALREADY SAVED`, nothing written. **Hold SAVE** (1 s) to keep a separate copy, a save point (`COPY: <song> COPY 1`, or `EVO 1` while EVOLVE runs) |
| | HOME | stops and goes back to the library |
| | EDIT | opens the selected channel in EDIT, at the octave that shows its notes (US-83: the drums' kick, snare and hats at once) |
| | FX | opens the selected channel's effects |
| | LFO | opens STEPS, from the playing section's start |
| | REC | records live play into the selected channel: a bar of clicks first (playing: the next whole bar, or this one from its line; stopped: one bar at the tempo, then it plays from the start), the footer counting `REC IN 4` .. `REC IN 1`, then `RECORDING 1/16 OVERDUB` and a red REC by the playhead. Each note played on that channel (the keys with KEYS on, or MIDI IN that plays on it) goes into the piece where you heard it: SLOOP's latency compensation takes the key-to-ear delay (512 samples) back, then the grid snaps it (or not). It keeps its velocity and the length you held it. REC again, PLAY (stop), or leaving the PLAYER ends the pass (`REC OFF: 4 NOTES`). Recording past the end wraps with the loop. A full piece (32 KB) or a pass of more than 640 changes stops it, keeps what fits and says so (`PIECE FULL: 7 NOTES KEPT`). A pass is one undo (FX in EDIT or STEPS; only the last pass is kept). SAVE keeps it, as an edit |
| | GLO | NEW TAKE: the selected part changes at the current playhead. A recorded or imported phrase keeps its pitches, with different timing and accents. An empty part gets a pattern for its role. The other parts keep their notes. SAVE keeps the take |
| | GLO (during recording or count-in) | OVERDUB keeps existing notes. REPLACE clears notes just ahead of the playhead as you record |
| | SEL (quick tap) | mute or unmute the selected part without stopping playback. Works with KEYS on or off. The part's lane reads `MUTED` while its notes are silenced |
| | PRESETS (during a REC pass or its count-in: press REC, then turn it) | REC's grid: OFF (the tick it was heard at), 1/32, 1/16 (the default), 1/8, 1/4 |
| FX | FX | the next page of 4 knobs (US-89): **MIX** (VOLUME, PAN, BASS, TREBLE), **EFFECTS** (SPACE, ECHO, WIDTH, DRIVE), **FILTER** (CUTOFF, RESONANCE), **ADSR** (US-101: ATTACK, DECAY, SUSTAIN, RELEASE of the part's sound, from its own, kept per song by SAVE; `-` on a drum kit or an FM6 sound, which shape themselves), **SONG** (the whole song: DENSITY, CHORDS, ENERGY, SWING on the knobs, GROOVE on PRESETS: MORPH, the same as SEL held in PLAYER), then MIX again. The header says where you are: `MIX · 2 BASS` (page, channel, role), `1/4` |
| | PRESETS (SONG page) | GROOVE: a new bass line and melody (a song composed here) |
| | SELECT | the next / previous channel, on the same page |
| | SEL (quick tap) | mute or unmute the selected part |
| | KNOB1..KNOB4 | the knob under each value, heard at once: VOLUME 0 to 127; PAN L50 .. C .. R50; BASS / TREBLE -12 to +12 dB (a shelf below about 200 Hz / above about 3 kHz); SPACE (reverb), ECHO (delay), WIDTH (chorus), DRIVE, CUTOFF 0 to 127; RESONANCE 0 to 10. The footer says `FX NEXT PAGE · SELECT CHANNEL` |
| | PLAY / SAVE | PLAY starts or stops the song. SAVE keeps the current mix for all parts, including VOLUME and PAN for songs streamed from flash |
| | HOME (or LFO) | back to PLAYER |
| EDIT | SELECT | moves the cursor one grid step |
| | a note key | adds that note at the cursor (you hear it), or removes it if it is already there |
| | KNOB1 | grid: 1/32, 1/16, 1/8, 1/4 |
| | KNOB2 / KNOB3 | length / velocity of the note at the cursor (and of the next new one) |
| | OCT- / OCT+ | the keys an octave down / up (the roll follows) |
| | EDIT held | the part tools (SLOOP's EDIT knobs; the press says `SHIFT  X2 1/2  TRANSPOSE`): **KNOB1** every note of the part a grid step later / earlier, wrapping in the part (`SHIFT +1`); **KNOB2** right: ×2, the part copied after itself, a loop up to 64 steps, else up to the piece's end (`X2`); left: ½, only the first half kept (`1/2`); **KNOB3** every note of the channel a semitone up / down (`TRANSPOSE -3`). The part is the channel's loop (STEPS' KNOB4), else the bars up to its last note. Let go, then **FX** takes back the whole hold in one step; SAVE keeps it. Refused, nothing changed: `A NOTE WOULD PASS G9` (or `C-1`), `DRUMS DO NOT TRANSPOSE` (kit sounds), `EMPTY CHANNEL`, `PIECE FULL`, `64 STEPS AT MOST`, `THE PART FILLS THE PIECE`, `SHORTEST ALREADY`, `PART TOO BIG TO UNDO` (more than 853 events), `STOP TO EDIT` (playing). Only the last hold (or REC pass) is kept for undo |
| | FX | undo (the last 64 edits) |
| | PLAY | plays from the cursor's bar / stops; edits wait until it is stopped |
| | SAVE | saves the edited piece in place of the old one, with your sounds, mutes and tempo |
| | HOME | back to PLAYER; leaving the piece with unsaved edits asks for HOME twice |
| STEPS | SELECT | moves the cursor one 1/16 step (64 steps, 16 a page) |
| | KNOB1 | the next / previous channel (row) |
| | a note key | adds that note at the cursor's step (you hear it), up to 4 a step, or removes it if it is already there |
| | KNOB2 / KNOB3 | length in steps (1 to 64: a longer note is a tie) / velocity of the step's notes (and of the next new one) |
| | KNOB4 | the channel's loop length: OFF, 1 to 64 steps; shorter than the section, the channel plays its first steps over and over (polymeter: 12 against 16) |
| | ALGORITHM | the channel's swing, 0 to 100: every 2nd 1/16 starts late, 100 = half a step (SLOOP's, MPC-style) |
| | ENV | SLIDE on / off for the step's notes (shown on the step's card as a `SLIDE` pill): the note glides into the next step's note, on every voice mode (its voice goes on into the next note, no second voice; GLIDE 0: in about 50 ms, as an acid slide) |
| | OCT- / OCT+ | the keys an octave down / up |
| | FX | undo (the last 64 edits, shared with EDIT) |
| | PLAY | plays / stops; edits go on while it plays; the playing step is blue, `PLAY 5` the selected channel's |
| | SEQ | section loop on / off, as in PLAYER |
| | SAVE | as in EDIT: the piece, with its loop lengths and swing |
| | HOME (or LFO) | back to PLAYER |

![COMPOSER's screens: the start screen, LIBRARY, the player, FX's MIX page, STEPS and the piano roll](docs/fm1-screens.png)

At power-on COMPOSER shows its mark (four parts in their roles' colours on a tile), its name and its version for
1.2 s; any button, key or knob, or a piece arriving over USB / MIDI, goes straight to LIBRARY.

Every screen has the same shape: a header (the screen's name in a chip, amber `PLAY` while playing, grey `STOP`,
red `IN` / `REC` while recording, then what is open and a figure on the right), the screen itself in rounded cards, a
knob bar naming what KNOB 1 to 4 set there with their values (in LIBRARY, what its buttons do), and a status line at
the foot. The picked row is lifted and its name amber; each part keeps its role's colour (LEAD orange, BASS blue,
DRUMS red, PAD cyan…) on every screen. LIBRARY shows four pieces, `LONG` (streamed from flash, play only) or
`MADE HERE` (composed on the FM-1) beside a name, and under them a card for the picked one: its parts, bars, BPM and
length, where it is in the list (`3/12`) and its size, without opening it; the foot shows the free space as a bar and
in KB. The text is Inter (SIL Open Font License, `tools/fonts/`), anti-aliased.
`python3 tools/screens.py` renders every screen in host mode to `build/screens/` for a look (`readme.png` there is
the picture above).

EDIT shows one channel as a piano roll: 16 grid steps across, the pitches of the 27 note keys down, the cursor's
step lit, notes in its role's colour (a note begun before the page dimmer). `*` after the channel's name means
unsaved edits. The knob bar shows the grid, the note's length and velocity, and the note under the cursor.

STEPS shows the 8 channels across 16 steps (one page of four): a note starting in a step in its role's colour, a
note sounding on from an earlier step dimmer, the cursor framed white. Under the grid: the cursor's step and its notes
(`STEP 5  E4 G4`), the channel's loop and swing; the knob bar: the part, the step's length and velocity, the loop. The steps are the piece's own notes from the section's start
(no separate patterns): what STEPS changes, EDIT shows, and the other way round.

**Composing on the FM-1.** NEW SONG can compose a whole song with no computer: press SAVE in LIBRARY, then PLAY,
and a song plays (NEW SONG opens on the style you used last, POP the first time). Turn SELECT to another style (POP,
ROCK, HOUSE, TECHNO, TRAP, BOOMBAP, LOFI, FUNK, JAZZ, REGGAE, BOSSA, CINEMA, then the FM-1's own six: AMBIENT, DNB,
RNB, AFRO, SYNTHWV, CHIP; its tempo and mood come with it; EMPTY, last, makes a blank grid to fill by hand; the list goes round, so one turn left of POP is EMPTY, then CHIP), OCT - / + to
the key and mood, KNOB3 to the length (the screen shows it in bars and minutes at the tempo, `16 BARS  0:34`, up to
64 bars), KNOB2 the tempo, KNOB1 the number of parts (up to 8; KNOB4 picks one: PRESETS its sound's type, STYLE'S first, the style's own; ALGORITHM the sound in that type, kept when it composes, the part's role following the type), and press
PLAY. Each control's name is on the screen beside what it sets. GLO (SURPRISE) picks the style, key, mood and tempo
for you. The song opens in PLAYER and plays on and on, growing from itself (EVOLVE, below: the first time ever, NEW SONG
opens on it; SEQ once for `LOOP`, a loop until you stop it, and the choice is kept), named after its style
and its number (`TECHNO 17`); the footer says what was made (`TECHNO A MIN 130 BPM 16 BARS`), or `CUT TO 40 BARS: 32 KB
IS FULL` when a very long, busy song had to be shorter. Each part comes already mixed (AUTO-MIX, US-89): its volume,
pan, reverb, echo, chorus and bass / treble set for its role (the bass and drums centred and dry, the chords a little
left, the pads wide and roomy) and its style (CINEMA and AMBIENT roomier, TECHNO, DNB and TRAP drier); FX shows and
changes every value. Every PLAY, GLO and ENV makes a song never made before: each
takes a fresh seed (a count kept in flash, so not even after switching off and on), and the seed also varies the
song within its style (how each part is phrased, legato or staccato, and its chord progression). It is not saved until
you press SAVE (HOME asks first, as for any edit); press PLAY or GLO again on NEW SONG for another, or ENV (AGAIN,
shown beside the position) in PLAYER: a new song from the same choices, at once when this one is saved; unsaved, the
first press asks (`UNSAVED: ENV AGAIN = NEW`), ENV again makes it, any other button keeps this one. Like
the song but not one part? Pick it with KNOB1 and press GLO: only that part (the bass, the melody, the chords, the
drums) gets a new take at the current playhead. Every other part keeps its notes and the song plays on. Press GLO
again for another take. SAVE keeps
it. Want a song with a beginning and an end rather than a loop? Press SEQ on NEW SONG: the ring beside the length
goes round `EVOLVE`, `LOOP`, `SONG`, and the choice is kept for next time. A SONG is the same song with an
energy arc over its sections (`firmware/src/song.c`): a sparse intro (no melody, drums on the beat), verses
without the counter-melody, choruses a little louder with a short drum fill into each (and a crash, when the kit has
one), a half-time bridge with the bass held, and an outro that fades and lets its last chord ring to the end. It
plays through once (the chip says `SONG`), the last notes ring out, and it stops; GLO's new take of a part gets the
same arc and comes in at once (a song never comes round to bar 1), ENV makes another SONG. A POP, ROCK, CINEMA,
RNB, SYNTHWV or CHIP SONG lifts its last chorus a semitone, the classic pop key change (US-83; the loop and groove
styles stay in their key). Longer lengths (24 bars and
up) give each section room to breathe. Have a tune in your head? On NEW SONG press REC, wait for the four clicks and
play it on the keys (up to 2 bars): the FM-1 finds its key, then PLAY builds the song on it, the melody opening each
verse and chorus with your notes, transposed into the song's key and range, and answering them; hold REC to clear it.
Want the whole song to change while it plays? Hold SEL and twist: KNOB1 is
DENSITY (busier drums and chords, a quicker arp, more melody notes, or sparser), KNOB2 CHORDS (a new chord
progression in the same key, the drums untouched), PRESETS GROOVE (a new bass line and melody). The setting shows
large (`DENSITY 5/5`); once you stop turning, the FM-1 composes the song again with it and switches when the song
comes round to bar 1, without a stop (`firmware/src/gen.c` gen_morph, SPEC decision 104). Turn back to 3/5, 1/N, 1/8
and the song you started with comes back, note for note. The
composer is text2midi's own, ported to C (`firmware/src/gen.c`, SPEC decisions 93 and 97): for the same choices and seed
it makes the same notes, byte for byte, as Studio does (`tools/tests/test_gen.py`). The last six styles are the FM-1's own, not text2midi's
(US-79, SPEC decision 106; their data in `tools/fm1_kb`, composed by the same port): AMBIENT (72 BPM, lydian, bells
over granular pads, drums only in its two BLOOM sections and soft), DNB (174 BPM two-step breakbeat, a rolling bass,
liquid seventh chords), RNB (84 BPM neo-soul: swung sixteenths, a late snare, ninth chords on electric piano), AFRO
(112 BPM afrobeat: a cowbell bell pattern, toms, horns calling and organ answering in CALL / ANSWER sections), SYNTHWV
(104 BPM: driving eighth-note bass, gated drums with tom fills, arps) and CHIP (150 BPM: square leads, arpeggiated
chords, the CHIP kit). Then the FM-1 gives the song its
style's sounds and a human feel (`firmware/src/feel.c`, SPEC decision 101): each style has a small palette of sounds
per part (LOFI: FELT PNO or VELVET EP chords, an MBIRA or BONE FLUTE lead, an UPRIGHT bass, the LO-FI kit; CINEMA:
SILK STR, HERO BRASS, CLARINET, WARM CHOIR …), the seed picks from it (so every new song sounds a little different),
no two parts share a sound and the lead and the chords are never the same kind (never two pianos). And it grooves:
each note comes a few milliseconds early or late (at most 8 ms, or one tick at slow tempos; drums on the beat stay on
it) and a little softer or louder, the beats accented, the same way every time the song plays. Only sounds and feel
change, never which notes; PRESETS and ALGORITHM still change any part's sound, and pieces from Studio or fm1c play exactly as
sent. Limits: a song is at most 32 KB (a
very busy one is made a few bars shorter, and says so), only major or minor, and no words to describe it.
Tested in host mode and against Studio on a computer only; it has not yet run on a real FM-1.

The player shows each channel's role (LEAD, BASS, DRUMS…), its sound and M / S, with the position as
bar:beat, the seconds left (`-0:42`: till the song ends, or plays round again in a loop; the section's end with its
loop on) and a slider of the song under them (US-99; it shows where you are, it does not seek). There are 204 sounds: 40 from six Felucca engines plus COMPOSER's own drum kits, then SLOOP's (copied
unchanged): 32 synthesized kits (ids 40–71), FM6's DX7 patches (72–79), PHYS physical models (plucked strings, bells,
bars, drum heads, sitar: 80–105), DIGITAL 4-operator FM keys and mallets (106–127) and VOICE sung vowels (128–134),
then three recorded instruments played by SLOOP's SAMPLE engine (`engines/eng_sample.c`, IMA ADPCM): **PIANO** (a
Steinway B grand, from VCSL), **STRINGS** (violin and viola sections) and **HORNS** (trumpet and trombone, both from
VSCO-2 CE), ids 135–137. They are SLOOP's CC0 sample sets (`assets/samples-cc0`, each file's source in its
`ATTRIBUTION.txt`), 59.5 KB of flash in all; a held STRINGS or HORNS note loops, a held PIANO note fades out.
Then the **SWEET pack** (US-73, ids 138–174, `firmware/src/sweet.c`): 37 gentle, distinct sounds as presets of those
same engines, each unlike every other sound on its engine (a test holds them to it), in tune and as loud as their
category. 24 from [Skiff](https://github.com/illuminus5/skiff) by illuminus5 and 3 from
[JIANT](https://github.com/juanjiant-bit/JIANT) (Juan Ignacio Antonucci), both GPL-3.0, and 10 of COMPOSER's own; where
each comes from and what changed: `firmware/SWEET-PROVENANCE.md`. KEYS: SOFT KEYS, CATHEDRAL, VELVET EP, HARPSICHRD,
FELT PNO; PADS: SUNSET PAD, GLASS HARP; BASS: UPRIGHT; LEADS: BONE FLUTE, HERO BRASS, WAR HORN, PAN PIPE, CLARINET;
BELLS: NEUTRINO, LULLABY, NEON ARP, COLLIDER, DEW PLUCK, PHOTON, CHIP BELL, GRAVE BELL, ISOTOPE, SNOW BELL, TINE BOX,
MBIRA; STRINGS: SILK STR, DARK STRS; VOICES: VOX LEAD, WHISPER, CRYPT CHR, MONK CHANT, DREAM CHR, OOH PAD, CHANT,
TALK WAH, WARM CHOIR; FX: OCEAN.
Then **SWEET pack 2** (US-75, ids 175–186): two more of SLOOP's CC0 sets on the SAMPLE engine, **VIBES** (a
vibraphone, VCSL; BELLS) and **FLUTE** (VSCO-2 CE; LEADS), 43 KB more of samples, and ten pads (PADS) on SLOOP's
**GRAIN** engine (`engines/eng_grain.c`: clouds of short grains read from those same sets): CLOUD PAD, FROZEN, SHIMMER,
PIANO HAZE (from Skiff), VIBE HAZE, FLUTE DUST, STR CLOUD, HORN CLOUD (from SLOOP), BELL BLOOM and LOW FLUTES
(COMPOSER's own). Each unlike the others on its engine, in tune and as loud as its category (tests hold them to it);
the rows' sources in `firmware/SWEET-PROVENANCE.md`. Some style palettes offer them (US-74: LOFI, CINEMA, BOSSA…).
Then the **singing voices** (US-80, ids 187–191, VOICES): JIANT's VOICE engine in its WORDS mode
(`engines/eng_sing.c`, from [JIANT](https://github.com/juanjiant-bit/JIANT)'s `sing.c`): each note sings the next
syllable of the sound's words, the consonants and vowels shaped by moving formants, a vibrato on held notes. SINGER EN
sings "oh my love, you shine like the stars in the night…", SCAT EN "doo bee doo dah bop…", UTA JA "sora no hoshi, yume
no hikari…", WORD CHOIR (a choir) "luna de amor, cielo y mar…", OOH AH (a soft lullaby choir, COMPOSER's own) "u a lu
la…". The words: `assets/sing/lyrics.txt`; English read through a few CMU Pronouncing Dictionary words
(`assets/sing/en_words.txt`, BSD-2-Clause), Spanish and Japanese by JIANT's rules. POP and RNB may give a song a singing
lead, AMBIENT UTA JA, CINEMA a WORD CHOIR pad.
Then the **drones** (US-93, ids 192–203, a category of their own, DRONES): twelve heavy, raw analog drones, COMPOSER's
own, as ANALOG presets: long swells (0.2–2.4 s), full sustain and long tails, detuned saws and squares beating against
each other, the octave-down sub, hard sync a fifth or an octave up, noise, resonance and drive. RAW DRONE, SUB DRONE,
DIRT DRONE, DARK DRONE, PWM DRONE, SYNC FIFTH, SYNC OCT, RUMBLE, BUZZ DRONE, WIND DRONE, RESO DRONE, TRI DRONE: hold a
low key (KEYS on: ARP), or pick one for a part: PRESETS to DRONES, then ALGORITHM. A song never gets one by itself, and
EVOLVE never swaps one in: they are yours to choose.
PHYS, GRAIN and the singers can play on all 8 channels at once (GRAIN's state is a block of the engine pool, as PHYS's; 8 channels
on GRAIN cost less than 8 on PHYS), FM6 on 3, the sampled sounds on all 8. A piece starts each channel on its
instrument's sound: text2midi's instrument (named in the track), else the part's General MIDI program (the pianos,
programs 0–7, play PIANO; the strings, 40–51, STRINGS; the brass, 56–63, HORNS; an upright bass ROUND BASS, a GM
drum kit one of the kits; the one table is `tools/fm1c/sounds.py`). A part with neither starts on its role's default
sound, and fm1c lists it in its report.

Every channel has SLOOP's effects: sends to a shared reverb (SLOOP's feedback delay network), a delay that follows
the tempo (1/8 note) and a chorus, plus a low-pass FILTER with RESO and DRIVE (SLOOP's DIST). After them, SLOOP's
look-ahead limiter keeps a loud mix clean. Each role starts with fitting effects (a pad wet, the bass and drums dry);
the code is SLOOP's own, copied (`firmware/SLOOP-PROVENANCE.md`).

## EVOLVE

Press SEQ on NEW SONG until the ring says `EVOLVE` (LOOP, SONG, EVOLVE), or hold SEQ for a moment on any piece
playing in PLAYER. The song then never ends and never plays the same way twice, but it stays itself: the song you
composed is the only seed. Every few bars, always at the start of a phrase, one thing changes: the melody is turned
upside down, played backwards, stretched, chopped or ornamented; the bass or the counter-melody echoes it; the chords
grow a 7th or a 9th, open to a sus chord or borrow a chord; the drums go half-time, double their hats, follow the
melody or fill each phrase; a part steps out and comes back; one part moves to a related sound (`UPRIGHT TAKES THE
BASS`), matched in loudness, from the style's own palettes (a LOFI song never turns into a chiptune). Every few changes
a new chapter begins (`CHAPTER 2: DREAMY`) and the sounds drift toward its palette. The melody comes home to your theme
regularly, and a key lift always returns.

The screen shows what it is doing (US-88). The header: `EVOLVE`, the personality at work (`GROW`, amber) and the
chapter (`WARM`). Where the position was, each change appears on a card for 4 seconds, on one line (`BASS
ECHOES THE MELODY`; US-99: small enough to keep the parts in sight), with a bar in the part's colour; that part's row lights up in its colour for a moment, and a
sound change shows on its row as `SOFT FLUTE -> FLUTE`. Then the card says what comes: `NEXT IN 4 BARS` and the part
(`BASS`, in its colour), on the same line; under it, the time played, a slider and the seconds left (`1:12`, `-0:48`); in the bar before a change it names the part that change is for. The footer says what to
press: `SAVE KEEPS THIS · HOLD SEQ STOP` (KNOB4's personality is on the knob bar).

SAVE while it evolves saves this moment over your song: the library keeps one song, whatever you press, and STOP now
brings back the moment you saved. Pressing SAVE again with nothing changed says `ALREADY SAVED` and writes nothing.
To keep a moment as a separate song (a save point), **hold SAVE** for a second: `COPY: POP 12 EVO 1` (outside EVOLVE:
`POP 12 COPY 1`); holding again on the same moment says `COPY ALREADY KEPT`. A new song made on the FM-1 leaves three
places of the library free, so saving over a song and deleting always work; from five places left the footer says
`SAVED: ROOM FOR 4 MORE`, and when it is full, `LIBRARY FULL: HOME, FX DELETES`. Saving writes to flash while the music
plays: if the library has to clear a used sector first, the sound can stop for a moment (about 50 ms).

KNOB4 picks how it grows: GROW (builds up), DREAM (slower, softer, stretched), REMIX (twice as often, chopped, the
drums in and out, with a build and a drop), JAZZ (extended chords, ornaments, syncopation), CINEMA (big sound changes,
strings and brass), MINIMAL (rarely, phasing parts), or AUTO (the default: it moves through them, a new one every two
chapters). STOP gives you the song back exactly as it was: nothing is written to the library while it evolves unless you SAVE
(a very long piece, over 12 KB, or one interrupted by a new take, keeps what it grew into as a new unsaved piece).
How each personality moves (how often, which changes it likes, how long a chapter lasts) is one table at the top of
`firmware/src/evolve.c` (`EV_TUNE`), so it can be tuned by ear.

To be clear about what this is: EVOLVE is rule-based musical development (classic composing techniques: sequence,
inversion, retrograde, augmentation, call and response, reharmonisation, re-orchestration), chosen by a deterministic
walker seeded from your song's notes. There is no AI and no machine learning in the FM-1; the same song evolves the
same way every time. Code: `firmware/src/evolve.c`.

## fm1c

```
fm1c convert FILE.mid [-o OUT.f1p] [--name NAME] [--poly 1..16] [--force]
fm1c compose BRIEF.json [--seed N] [-o OUT.f1p] [--t2m PATH]     text2midi's t2m-cli, unchanged
fm1c push FILES... [--no-wait]                                     each piece read back to verify
fm1c list | delete ID | pull ID [-o OUT]
fm1c emu [--fwsc FILE] [--flash FILE]
fm1c studio [--port N] [--no-open]                                 COMPOSER Studio in your browser
fm1c studio --export DIR [--force]                                 the same Studio as static files
```

By default fm1c finds the FM-1 by its USB name ("Felucca", as with every Felucca-based firmware), else
"FM-1". `--port PART-OF-NAME` or `$FM1C_PORT` choose another. Exit codes: 0 done, 1 the FM-1 refused (the
reason is printed), 2 a problem with the command, a file or the connection.

If you push while a piece is playing, the music keeps going: the new piece takes over at the next bar line (the
FM-1 shows `NEXT: <name>`, then `LIVE: <name>`) and is saved to the library when playback stops. `fm1c` says
"staged" and then "saved" (or exits at once with `--no-wait`). If the FM-1 has unsaved edits, the piece waits for the
stop instead (`NEXT AT STOP: <name>`). Replaced: a piece pushed while the one before it is still waiting or playing
unsaved takes its place, and the one before is never saved (no flash write while music plays); `fm1c` says
`<a>: replaced by <b> before it was saved, not in LIBRARY` and exits 1.

A piece over 32 KB (up to the library's free space) goes straight into the FM-1's flash as it arrives, is checked
there and kept as one LIBRARY entry (its size shown, e.g. `120 KB`); `fm1c pull` reads it back byte for byte. Push it
while stopped (`stop playback first`); one longer than the free space `fm1c list` shows is not sent (`fm1c push`
names both sizes; the FM-1 itself says `library full`) and nothing is kept, nor is anything kept of a transfer cut
short. When the free space adds up but lies in gaps between pieces, the FM-1 tidies its library first (LIBRARY's
footer says `TIDYING LIBRARY`): pieces move down into the gaps, keeping their ids, names and order, until one run
is long enough. It never tidies while music plays. A piece only moves into a gap it fills whole, so free space in
gaps smaller than every piece above them (say, 1-sector gaps between 2-sector pieces) cannot be gathered: then
`fm1c push` says so before sending (`does not fit in one place … the biggest piece it takes is …`). `fm1c convert` / `compose` and Studio's Send make such a piece whole: a 10-minute, 8-part arrangement is one
.f1p over 32 KB, no notes cut. Such a piece plays streamed from flash: PLAYER shows `PLAY ONLY` beside its name, and
sections, mutes, solos, tempo and the macros work as for any piece, but EDIT, STEPS, REC, voice / glide and adding or
removing a channel say `TOO LONG TO EDIT: PLAY ONLY` and change nothing. A live send takes over from it as usual, and
in a setlist it plays in its turn like any other piece, before or after a short one or another long one: it takes over
at the last bar line of the piece before (after another long piece its first notes may come a moment late, well under
a tick on the device). A long piece in the set that can no longer be read is `SKIPPED name`. If the stream ever falls behind, a note sounds late (never a wrong one) and the footer says `STREAM LATE <n>`.
Deleting a long piece while it plays (`fm1c delete`) stops it first, every note let go, then deletes it: the footer
says `STOPPED: name DELETED`, and PLAY then says `DELETED: OPEN ANOTHER` until you open a piece in LIBRARY (LIBRARY's
own delete happens stopped: HOME stops the music). A long piece a set is about to play next, deleted, is passed over.
A piece of 32 KB or less plays from RAM and keeps playing when deleted, as before.

## Limits, measured

- A piece: up to 8 channels, 999 bars, 96 ticks per quarter; to edit, 32 KB (about 5,000 notes). Longer pieces,
  up to the whole library (291 KB), go to the library (`fm1c push`, up to its free space) and play streamed; only MIDI
  past that is cut, and fm1c reports it.
- The library: 292 KB of the FM-1's flash, every piece whole-sector (4 KB) aligned. A power cut during a
  push or a save never leaves a broken piece: you have the library as it was before, or with the new piece.
  This is tested at every single flash write in the emulator, and so is tidying (each piece there once, whole,
  whatever erase or write the cut lands on). The biggest piece it takes is its free space unless that space is
  in gaps it cannot gather (above); `fm1c push` checks both first.
- 16 voices are shared by the 8 channels, and a new note takes the oldest released voice first. The densest
  piece the format allows plays without an audio dropout in fm1-emu's on-chip timing mode (`FM1_STRICT`).
  That is a measurement in the emulator, not yet on hardware.

## Building and checking

CI (GitHub Actions) builds the `.fwsc` with JieLi's toolchain (`sh build.sh`, Linux x86-64). Everything else runs
on your computer. Studio's engine and the browser emulator are Rust compiled to WebAssembly, so checking needs
[Rust](https://rustup.rs) with `rustup target add wasm32-unknown-unknown` and
`cargo install wasm-bindgen-cli --version 0.2.130`, [Node.js](https://nodejs.org) (to build text2midi's window), plus a
headless Chromium for the page tests
(`../.venv/bin/python -m playwright install chromium-headless-shell`). Then:

```sh
sh check.sh
```

The gate runs, in order:
- C unit tests under the sanitizers.
- pytest: unit, property and hostile tests, plus end-to-end tests through host mode (the firmware compiled
  for this computer, driven by scripted keys and SysEx, checked by the screen text and the WAV it makes).
- Studio: the engine against `fm1c` (the same bytes for every suite brief and for 300 random MIDI files), and the
  page in headless Chromium with the AI faked: text2midi's window (making, takes, undo, preview sound, AI failures),
  fm1-emu's page served unchanged, Send read back from its flash, and its screen compared pixel for pixel with host
  mode.
- The CI-built firmware in fm1-emu (`tests/emu_e2e.sh`): screens pixel-identical to host mode, pushes over
  emulated USB, USB audio, a power cut at every flash write, and on-chip timing. Without the emulator or a
  `build/composer.fwsc`, this step prints one `emu e2e: SKIP` line saying which is missing.

## Installing on a real FM-1

> **Status: COMPOSER has never run on a real FM-1.** Everything below is tested in fm1-emu only, and the
> install itself (the update loader writing the flash) cannot be tested there at all. Install it at your own risk;
> there is no warranty. The release checklist, what is proven and what is still open: [`../RELEASE.md`](../RELEASE.md).

**What you need.** An FM-1, charged. A USB *data* cable, plugged straight into the computer (no hub). Quit your DAW,
M-UPGRADE and any browser tab that uses MIDI. For COMPOSER: this repository's Python tools (`tools/fm1_install.py`,
Felucca's / SLOOP's installer, needs the `mido` and `python-rtmidi` from Quick start). For going back: Chrome or Edge
(Web MIDI) for [The Firmware Hub](https://thefirmwarehub.com).

**The package.** CI builds `composer.fwsc` on every push to main (GitHub Actions, artifact `composer-fwsc`):
`gh run download -n composer-fwsc -D build`. It answers the updater as `FM-1_9266700` (the base in `app/IDENTITY`
plus `00`) and calls itself version 0.0, a development build. A tag `vX.Y` makes a GitHub release with
`composer.fwsc` (identity: the base plus `XY`; `v1.0.0-rc1`: `FM-1_9266710`), built and signed by The Firmware Hub's
shared workflow (`.github/workflows/release.yml`, US-86). The newest: [v1.0.0-rc2](https://github.com/cindulasai/fm1-composer/releases/tag/v1.0.0-rc2)
(identity `FM-1_9266710`; check it with `gh attestation verify composer.fwsc --repo cindulasai/fm1-composer
--signer-workflow zvenson/fm1-build/.github/workflows/build.yml`). COMPOSER is not listed on The Firmware Hub yet, so
the Hub cannot install it for you: use `tools/fm1_install.py` below. The first release's notes: `../docs/RELEASE-1.0.0-rc1.md`.

**The identity (for the release).** It lives in one place: the last line of `app/IDENTITY` (today `FM-1_92667`:
9, then 2667, "COMP" on a phone's keys). US-86 checked every identity it makes (dev and every release X.Y) against The
Firmware Hub's catalogue of 2026-12-02 (`tools/tests/fixtures/hub_ids.json`, `test_hub.py` test_86_1): no listed
firmware answers as one of them. Confirm with `python3 tools/build.py --release X.Y --print-identity`, then push a tag
`vX.Y` on a green commit: CI builds that release and publishes it (RELEASE.md).

**Before you install.** Save the whole flash first: [M-Flasher](https://github.com/jvitkauskas/m-flasher) (macOS,
Windows, Linux) puts the FM-1 in the chip's download mode (its **DOWNLOAD MODE** button), backs up all 1 MiB and can
restore it byte for byte. Save your work from the firmware you are on, with that firmware's own backup too. COMPOSER keeps
its library in flash 0x97000-0xDFFFF, where Felucca, SLOOP and the firmwares built on them keep their projects:
COMPOSER does not read their data (it starts with an empty LIBRARY), and its first save writes over it.

**Install** (from this `app` folder, the FM-1 on and connected):

```sh
../.venv/bin/python tools/fm1_install.py --info               # who is answering: e.g. FM-1_015 (M-VAVE's V15)
../.venv/bin/python tools/fm1_install.py build/composer.fwsc  # about a minute; never unplug while it writes
```

The installer asks the running firmware to start the package's update loader, feeds the loader the package, then
waits for the restart and checks that the package's identity (`FM-1_9266700`) answers. If the install is cut off, the FM-1 stays in update mode:
run the same command again and it finishes.

**First checks, in this order.**
1. *The rescue, before anything else:* switch off, hold **OCT-** alone and switch on. The screen says
   `COMPOSER SAFE MODE`, `YOUR SONGS ARE SAFE`, `SWITCH OFF AND ON`, `OR CONNECT USB AND`, `OPEN THE INSTALLER`
   (audio stays off), and `fm1_install.py --info` shows `FM-1_000`. Switch off and on (no keys) to leave it.
   COMPOSER also opens SAFE MODE by itself if it restarts twice within 30 seconds of switching on. It writes nothing
   to flash, so your songs and settings are untouched. A line `CODE W` (watchdog), `CODE C <8 digits>` (a crash and
   where it happened) or `CODE R` says why: a photo of it helps the bug report. If this does not work, do not keep COMPOSER on the FM-1:
   go back to stock (below) while it still starts.
2. The start screen, then LIBRARY; push a piece (`./fm1c push song.f1p`), PLAY it, and hear it.
3. Switch off and on: the piece is still in LIBRARY.

**If COMPOSER does not start.**
- Hold **OCT-** alone while you switch on: the USB rescue above. Audio, settings and your library are never
  touched there; it only waits for an installer (COMPOSER again, or any other firmware).
- On its own: if COMPOSER resets twice in a row within 30 s of starting, the third start is the USB rescue; if the
  rescue itself resets, the FM-1 goes to the chip's ROM download mode (it shows up on the computer as
  `WL82 UBOOT1.00`). Both are tested in host unit tests (`tests/bootguard_test.c`) and the OCT- rescue in fm1-emu
  (`test_61_2`), not on hardware. The rescue is part of COMPOSER, not a second copy of the firmware: it needs
  COMPOSER's start-up code to be intact.
- If no installer finds the FM-1: follow The Firmware Hub's [FM-1 rescue guide](https://thefirmwarehub.com/tools/rescue/)
  (ROM download mode, M-Flasher / Unbricker, the FM-1 Transporter). The Hub says the chip's ROM bootloader cannot be
  overwritten by any firmware. COMPOSER has no OCT- + OCT+ download-mode shortcut (Felucca and SLOOP have one); the
  Hub's "Send the FM-1 to its bootloader" SysEx works while COMPOSER runs (`usb.c`), untested on hardware.

**Going back to stock, or to another firmware.** First keep your pieces: `./fm1c pull ID -o piece.f1p` for each
(`./fm1c list`). Then any of these, as for the other community firmwares (from the Hub's pages and SLOOP's README;
none tried with COMPOSER on hardware):
- The Firmware Hub in Chrome or Edge: **Connect FM-1**, then **Back to official V15** (M-VAVE's file, checked byte
  for byte) or **Install** on any listed firmware.
- M-VAVE's M-UPGRADE with M-VAVE's official `FM-1.fwsc`.
- `tools/fm1_install.py OTHER.fwsc` with another firmware's package.
- If the running COMPOSER is not found by them: the OCT- rescue, then install from the rescue (the Hub: "Stuck
  FM-1: hold OCT- while switching it on, then install again").

COMPOSER answers the updater's identity query while running (`FM-1_9266700`, tested in fm1-emu) and starts an update
with the same code as Felucca's (`ota.c`); the update itself has never been run.

## Credits and licence

GPL-3.0-only, see `../LICENSING.md`. COMPOSER is built on these:
- Dinghy (zvenson)
- Felucca (Leo Kuroshita, Hügelton Instruments)
- SLOOP (isod89): its engines, effects and voice code, copied (GPL-3.0); the SAMPLE engine `engines/eng_sample.c`
  and its generator `tools/gen_samples.py` with them
- The PIANO, STRINGS, HORNS, VIBES and FLUTE samples: SLOOP's CC0 sets from Versilian Studios' VCSL and VSCO-2 CE
  (CC0 1.0, public domain), `assets/samples-cc0/ATTRIBUTION.txt`; SLOOP's GRAIN engine `engines/eng_grain.c`
- Felucca-Engines (MIT)
- fm1-emu (Joakim Eriksson, MIT): used for testing, and Studio's FM-1 on the page
- text2midi (the composer crates in `studio/engine`, copied unchanged; see `studio/engine/PROVENANCE.md`)
- SoundCraft (storytold, MIT OR Apache-2.0): Studio's mixer effects, its DSP crate copied unchanged into
  `studio/engine/crates/soundcraft-dsp` (see its `PROVENANCE.md`, `LICENSE-MIT`, `LICENSE-APACHE`)

"M-VAVE" and "FM-1" belong to their owners; COMPOSER is not made or endorsed by them.
