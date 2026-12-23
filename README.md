# fm1-composer

Free, open-source hobby project. No affiliation. Made with ❤️ for the love of music.

### ▶ Try it now: **[COMPOSER Studio, live in your browser](https://cindulasai.github.io/fm1-composer/)**: no install, no device

**COMPOSER** is free firmware that turns the M-VAVE FM-1 into a song-writing synth. Press two buttons and it writes
a whole song: drums, bass, chords and melody, each with its own sound. Then it plays it, and keeps changing it while it
plays so it never gets boring. Change any part's sound, mix it, play along on the keys and save what you like.

![COMPOSER on the FM-1: EVOLVE changing the song as it plays, with the time left and a slider](docs/evolve.png)

## Get it

- **Download:** [the latest release](https://github.com/cindulasai/fm1-composer/releases/latest) (`composer.fwsc`),
  built and signed by The Firmware Hub's own build workflow. How to install it: [app/README.md](app/README.md#installing-on-a-real-fm-1).
- **No FM-1?** Try it in the browser in [COMPOSER Studio](https://cindulasai.github.io/fm1-composer/): an emulated FM-1
  runs the same firmware.
- **Cheat sheet:** [every control on one page](https://cindulasai.github.io/fm1-composer/cheat.html). On the FM-1,
  **hold HOME** on any screen for the same list.

**New in 2.0.3:** a smoother Player with 8 parts: the screen sends only what changed, so knobs and buttons answer faster ([what changed](docs/RELEASE-2.0.3.md)). 2.0.2: SAVE always saves over your song (hold SAVE for a copy), room is kept free in the library, the safe-mode screen says your songs are safe, and each release starts with an empty library ([2.0.2](docs/RELEASE-2.0.2.md)). 2.0.1: SAVE no longer stalls the FM-1 ([2.0.1](docs/RELEASE-2.0.1.md)). 2.0.0 brought live part muting and new takes, a clearer Library and Player, and mix settings that come back when you reopen your song ([2.0.0](docs/RELEASE-2.0.0.md)).

**Status:** tested in the fm1-emu emulator; testing on a real FM-1 has started.

## Your first song

1. Press **SAVE**. The NEW SONG screen opens.
2. Turn **SELECT** to pick a style (POP, ROCK, LOFI, JAZZ, TECHNO, AMBIENT and 12 more). Press **OCT -** / **OCT +** for
   the key and mood (major or minor).
3. Press **PLAY**. COMPOSER writes the song and plays it.

That's it. Every new song is a little different. Want to choose more first? Read on.

## The controls

**On NEW SONG** (before the song is written):

| Control | What it does |
| --- | --- |
| **SELECT** | the style |
| **OCT - / +** | the key and mood |
| **KNOB1** | how many parts (1 to 8) |
| **KNOB2** / **KNOB3** | tempo / length |
| **KNOB4** | pick a part |
| **PRESETS** | that part's sound type: KEYS, PADS, BASS, LEADS, BELLS, STRINGS, VOICES, DRONES, FX, DRUMS (or STYLE'S: let the style choose) |
| **ALGORITHM** | the sound in that type (PADS: SOFT PAD, WIND…; STRINGS: KOTO, TANPURA, SILK STR…) |
| **SEQ** | LOOP (plays round), SONG (plays once, with an ending) or EVOLVE (keeps growing) |
| **GLO** | surprise me: random choices |
| **REC** | play your idea on the keys and the song is built from it |
| **PLAY** | write the song and play it |

**While a song plays** (or after you stop it):

| Control | What it does |
| --- | --- |
| **PLAY** | play / stop |
| **SELECT** or **KNOB1** | pick a part |
| **PRESETS** / **ALGORITHM** | that part's sound type / the sound: change it any time |
| **white keys** | mute a part (hold **SEL** for solo) |
| **black keys** | fill, break, build, key change: live, on the beat |
| **ENV** | write a new song with the same choices |
| **GLO** | a new take for the selected part |
| **SEL** (tap) | mute or unmute the selected part during playback |
| **hold SEQ** | EVOLVE on / off |
| **FX** | the mixer, a page per press: MIX, EFFECTS, FILTER, ADSR (attack, decay, sustain, release), SONG |
| **ARP** | play the keys yourself, locked to the song's key, with auto-chords |
| **REC** | record what you play into a part |
| **EDIT** / **LFO** | a piano roll / a step sequencer |
| **SAVE** | save the song you are on (up to 8 parts, with your sounds and mix); hold it to keep a separate copy |
| **HOME** | your library |

The screen always says where you are: the part, its sound, the position and the **seconds left**, with a slider of
the song.

## EVOLVE: a song that keeps growing

Turn EVOLVE on (SEQ on NEW SONG, or hold SEQ while a song plays) and every few bars one thing changes: the melody is
turned around or ornamented, the chords get richer, the drums switch feel, a part moves to a related sound. The screen
says what just changed and what comes next.

- **KNOB4** picks how it grows: GROW (builds up), DREAM (slower, softer), REMIX (chopped, with builds and drops),
  JAZZ (richer chords), CINEMA (big sound changes), MINIMAL (rare, slow changes) or AUTO (moves through them all).
- **Chapters** (WARM, DREAMY, ELECTRIC, CINEMATIC, BRIGHT) come on their own and slowly change the colour of the sounds.
- **SAVE** saves the moment you like over your song (one song in the library, however often you press). **Hold SAVE** to keep it as a separate copy. EVOLVE goes on.
- **Hold SEQ** again: your original song comes back exactly as it was.

It is rule-based composing (classic techniques like inversion, call and response, reharmonisation), not AI: the same
song evolves the same way every time.

## On the FM-1's screen

![COMPOSER on the FM-1's screen: the start screen, LIBRARY, the player, FX, STEPS and the piano roll](docs/fm1-screens.png)

Calm dark screens with one amber accent for where you are. Each part keeps its own colour everywhere (lead orange,
bass blue, drums red…), and a bar at the bottom always says what the four knobs do.

## COMPOSER Studio: compose from a sentence

[![COMPOSER Studio: text2midi writes the music on the left, the FM-1 emulator plays it on the right](docs/studio.png)](https://cindulasai.github.io/fm1-composer/)

## Try it in three steps

1. Open **[COMPOSER Studio](https://cindulasai.github.io/fm1-composer/)**. Describe a piece (*"slow lo-fi in D minor,
   70 bpm, warm keys and a lazy beat"*) and an AI writes it, or pick one of the examples (no AI key needed; for your
   own pieces you paste your own key, and it stays in your browser).
2. Press **Send to FM-1 →**. The piece appears at the top of the emulated FM-1's LIBRARY.
3. Press **PLAY** on the FM-1 (or Space) and change it with the controls above.

## What's inside

- **204 sounds** in 10 types: synth engines, effects and 32 drum kits from the SLOOP firmware (reused with provenance),
  presets from [Skiff](https://github.com/illuminus5/skiff) by illuminus5 and [JIANT](https://github.com/juanjiant-bit/JIANT)
  by Juan Ignacio Antonucci (both GPL-3.0), recorded piano, vibes and flute, ten GRAIN pads, five voices that sing
  words on the notes, and twelve heavy analog drones.
- **18 styles**, written on the FM-1 itself from text2midi's music knowledge (chord progressions, grooves, instruments).
- **fm1c**: a command-line tool that turns any MIDI file into an FM-1 song and sends it over USB.

The full guide (every control, every screen, fm1c, building, installing): **[app/README.md](app/README.md)**.

Licence: GPL-3.0-only ([LICENSING.md](LICENSING.md)).
