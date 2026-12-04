# The SWEET pack: where each sound comes from

US-73 (SPEC decision 100): 37 sounds appended to COMPOSER's catalog at ids 138-174, as preset rows of the engines
COMPOSER already has (`firmware/src/sweet.c`; no engine code copied). Licences: Skiff and JIANT are GPL-3.0 (Skiff:
GPL-3.0, its `LICENSE`; JIANT: GPL-3.0-only), both built on Felucca (GPL-3.0-only, Copyright (C) 2026 Leo Kuroshita
(@kurogedelic), Hügelton Instruments); COMPOSER is GPL-3.0-only. Credit: "Skiff by illuminus5"; JIANT, Copyright (C)
2026 Juan Ignacio Antonucci (Juan Jiant), whose voice rows carry both copyright lines (Hügelton's and "Portions" his).
They are credited for the licence, as LICENSING.md does; they are not contributors to this repository.

What every ported row keeps: EDIT 1-8, ATK DEC SUS REL, ENV -> FILTER, MONO (the EDIT parameters of these engines are
the same, in the same order, in Felucca, Skiff and JIANT). Dropped from every row (COMPOSER does not play them): the FX
sends and the pattern hint (a piece's effects are its own), Skiff's type tag, JIANT's tag bits in MONO and its `xp`.
"more[] dropped" names Skiff's extra values a row loses (its LFO, glide, ENV -> PITCH). Left out on purpose: Skiff's
NEON LEAD (near SAW LEAD), TURBO SYNC (near SYNC LEAD) and GLASS KEYS (near TINE EP: the same patch, +8 MLVL, +24
DTUN), each under the uniqueness rule (sweet_test.c 73.3); its four GRAIN rows (COMPOSER has no GRAIN engine).

| source | repo @ commit | file:line | original name | our name | engine | what changed |
| --- | --- | --- | --- | --- | --- | --- |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_analog.c:191 | STRINGS | SILK STR | ANALOG | renamed (ANALOG STRINGS exists); more[] dropped: LFO -> SHAPE 20, LFO rate 72, LFO -> PITCH 8, LFO fade 80 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_analog.c:199 | SUNSET PAD | SUNSET PAD | ANALOG | more[] dropped: LFO wave 1, rate 52, LFO -> SHAPE 48 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_analog.c:196 | DARK STRINGS | DARK STRS | ANALOG | renamed (10 letters); more[] dropped: LFO rate 30, LFO -> FILTER 8, LFO -> PITCH 8, LFO fade 110 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_analog.c:194 | BONE FLUTE | BONE FLUTE | ANALOG | more[] dropped: LFO rate 84, fade 90, LFO -> PITCH 8 (its vibrato) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_analog.c:200 | HERO BRASS | HERO BRASS | ANALOG | as it is |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_analog.c:195 | WAR HORN | WAR HORN | ANALOG | more[] dropped: LFO rate 80, fade 96, LFO -> PITCH 8 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_phase.c:307 | SOFT KEYS | SOFT KEYS | PHASE | as it is (Skiff's PHASE is the CrispyZebra port, ours Felucca-Engines' own: same EDIT labels; checked by ear and in tune, sweet_test 73.5) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_phase.c:304 | NEUTRINO | NEUTRINO | PHASE | as it is (PHASE: as SOFT KEYS) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_trio.c:355 | NEON ARP | NEON ARP | TRIO | as it is |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_trio.c:356 | COLLIDER | COLLIDER | TRIO | more[] dropped: ENV -> PITCH 36 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_wheel.c:276 | CATHEDRAL | CATHEDRAL | WHEEL | as it is |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_wheel.c:279 | CLARINET | CLARINET | WHEEL | more[] dropped: LFO -> PITCH 8, rate 89, fade 70 (its vibrato) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_lofi.c:215 | PHOTON | PHOTON | LOFI | as it is (SWP: a chirp down from the note, by design) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_lofi.c:218 | CHIP BELL | CHIP BELL | LOFI | as it is (SWP: as PHOTON) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_noise.c:271 | OCEAN | OCEAN | NOISE | more[] dropped: LFO rate 20, LFO -> FILTER 40, wave 1 (its swell: static here) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_fm6.c:398 | GRAVE BELL | GRAVE BELL | FM6 | as it is (factory slot F2, the same in felucca_fm6.h) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_fm6.c:400 | ISOTOPE | ISOTOPE | FM6 | MRAT +2 -> +3: at +2 it sounds ~110 cents flat here (sweet_test 73.5), at +3 in tune |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_phys.c:237 | HARPSICHORD | HARPSICHRD | PHYS | renamed (10 letters); STRC 44 -> 38: the string's dispersion made it 30 cents flat low down |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_phys.c:239 | UPRIGHT | UPRIGHT | PHYS | STRC 60 -> 40: at 60 it plays a semitone flat from C2 to C4 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_formant.c:215 | VOX LEAD | VOX LEAD | VOICE | as it is |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_formant.c:217 | WHISPER | WHISPER | VOICE | as it is |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_formant.c:219 | CRYPT CHOIR | CRYPT CHR | VOICE | renamed (10 letters); more[] dropped: LFO rate 70, LFO -> PITCH 8 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_formant.c:220 | MONK CHANT | MONK CHANT | VOICE | more[] dropped: LFO rate 82, fade 96, LFO -> PITCH 8 |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_formant.c:221 | DREAM CHOIR | DREAM CHR | VOICE | renamed (10 letters) |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:431 | OOH PAD | OOH PAD | VOICE | as it is (VOICE words off: xp 0) |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:432 | CHANT | CHANT | VOICE | as it is |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:433 | TALK BOX | TALK WAH | VOICE | renamed (COMPOSER has TALKBOX); MONO kept, the type tag in its bits dropped |
| original | fm1-composer | firmware/src/sweet.c | - | PAN PIPE | ANALOG | original (fm1-composer): two sines a hair apart over filtered noise |
| original | fm1-composer | firmware/src/sweet.c | - | LULLABY | PHASE | original (fm1-composer): a round bell, resonant triangle ringing a double sine |
| original | fm1-composer | firmware/src/sweet.c | - | DEW PLUCK | TRIO | original (fm1-composer): three soft triangles an octave apart, the low-pass closing |
| original | fm1-composer | firmware/src/sweet.c | - | VELVET EP | FM6 | original (fm1-composer): the tine EP softened (less, shorter index, a little detune) |
| original | fm1-composer | firmware/src/sweet.c | - | SNOW BELL | FM6 | original (fm1-composer): a celesta: the wooden-bar patch with its modulators a ratio up, softly struck |
| original | fm1-composer | firmware/src/sweet.c | - | TINE BOX | PHYS | original (fm1-composer): a music box, bright harmonic tines ringing on |
| original | fm1-composer | firmware/src/sweet.c | - | FELT PNO | PHYS | original (fm1-composer): a felt piano, a string struck soft and dark |
| original | fm1-composer | firmware/src/sweet.c | - | MBIRA | PHYS | original (fm1-composer): a kalimba, a bright tine struck hard near its end |
| original | fm1-composer | firmware/src/sweet.c | - | GLASS HARP | PHYS | original (fm1-composer): rubbed glass rims, the modal bank bowed |
| original | fm1-composer | firmware/src/sweet.c | - | WARM CHOIR | VOICE | original (fm1-composer): an "oh" turning slowly to "ah", formants a little low, some breath |

## SWEET pack 2

US-75 (SPEC decision 102): 12 sounds appended at ids 175-186 (`firmware/src/sweet.c` SWEET2[], after the SWEET pack):
two of SLOOP's CC0 sample sets on the SAMPLE engine and ten presets of SLOOP's GRAIN engine, the engine's code copied
too (`engines/eng_grain.c`, SLOOP 2.8.5 @ `bac9c05`, blob `1526d4ae`; GPL-3.0-only, Copyright (C) 2026 Leo Kuroshita
(@kurogedelic), Hügelton Instruments; COMPOSER's changes marked "COMPOSER:" in it: the user sample slots cut, its seek
index sized to COMPOSER's sets, a missing pool block ends the voice). SLOOP's GRAIN is used rather than Skiff's: it is
the newer of the two (a held note no longer starved of grains by a fading one; a grain's rate not capped at 2) and it
reads the same SAMPLE engine COMPOSER has (SLOOP's). The samples: SLOOP's `assets/samples-cc0/VIBES` (VCSL) and
`FLUTE` (VSCO-2 CE), CC0 1.0, byte for byte (`assets/samples-cc0/ATTRIBUTION.txt` names each file's source); kept
0.7 s / 0.6 s of each, looped, by `tools/gen_samples.py`. Skiff and SLOOP are credited for the licence, as
LICENSING.md does; they are not contributors to this repository.

A GRAIN row's SRC is COMPOSER's set (0 PIANO, 1 STRGS, 2 HORNS, 3 VIBES, 4 FLUTE): Skiff numbers Felucca's sets
(0 PIANO, 2 FLUTE, 3 SAX), SLOOP its own (0 PIANO, 2 VIBES, 3 HORNS, 4 STRGS, 5 FLUTE); renumbered to the same
recording kind (Skiff's piano is another recording than COMPOSER's VCSL grand). Kept: EDIT 1-8, ADSR, ENV -> FILTER,
MONO; dropped: the sends, the pattern hint, Skiff's type tag. Left out on purpose, by ear (the same set, the same idea
as a row here): SLOOP's PNO FREEZE (as FROZEN), SHIMMER (as Skiff's SHIMMER), LOFI CLOUD (as PIANO HAZE), DRONE (a dark
horn drone, not sweet); Skiff's GLITCH, QUARK CLOUD, SCATTER (noise and glitches) and SAX DRONE (no SAX set here).

| source | repo @ commit | file:line | original name | our name | engine | what changed |
| --- | --- | --- | --- | --- | --- | --- |
| SLOOP | [isod89/sloop-fm1](https://github.com/isod89/sloop-fm1) @ `bac9c05` | assets/samples-cc0/VIBES, tools/gen_samples.py:56 | VIBES | VIBES | SAMPLE | its tremolo (an LFO) dropped; rings as PIANO does: 0.7 s kept, its tail looped, the decay (DEC 116, SUS 0) ends it (SLOOP: a 1 s one-shot, REL 72) |
| SLOOP | [isod89/sloop-fm1](https://github.com/isod89/sloop-fm1) @ `bac9c05` | assets/samples-cc0/FLUTE, tools/gen_samples.py:59 | LOFI FLUTE | FLUTE | SAMPLE | made clean: BITS 12 -> 0, CUT 100 -> 112; its vibrato extras dropped (the recording has its own); 0.6 s kept, looped where the wave matches; roots in the octave heard (VSCO-2's C4 = MIDI 72) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_grain.c:442 | CLOUD PAD | CLOUD PAD | GRAIN | SRC 2 (Felucca's FLUTE) -> 4 (FLUTE) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_grain.c:444 | FROZEN | FROZEN | GRAIN | as it is (SRC 0: PIANO) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_grain.c:445 | SHIMMER | SHIMMER | GRAIN | as it is (SRC 0: PIANO, +12) |
| Skiff | [illuminus5/skiff](https://github.com/illuminus5/skiff) @ `392c1df` | firmware/src/eng_grain.c:449 | PIANO HAZE | PIANO HAZE | GRAIN | as it is (SRC 0: PIANO) |
| SLOOP | [isod89/sloop-fm1](https://github.com/isod89/sloop-fm1) @ `bac9c05` | firmware/src/eng_grain.c:442 | VIBE HAZE | VIBE HAZE | GRAIN | SRC 2 -> 3 (VIBES) |
| SLOOP | [isod89/sloop-fm1](https://github.com/isod89/sloop-fm1) @ `bac9c05` | firmware/src/eng_grain.c:443 | FLUTE DUST | FLUTE DUST | GRAIN | SRC 5 -> 4 (FLUTE) |
| SLOOP | [isod89/sloop-fm1](https://github.com/isod89/sloop-fm1) @ `bac9c05` | firmware/src/eng_grain.c:445 | STR CLOUD | STR CLOUD | GRAIN | SRC 4 -> 1 (STRGS) |
| SLOOP | [isod89/sloop-fm1](https://github.com/isod89/sloop-fm1) @ `bac9c05` | firmware/src/eng_grain.c:449 | HORN CLOUD | HORN CLOUD | GRAIN | SRC 3 -> 2 (HORNS) |
| original | fm1-composer | firmware/src/sweet.c | - | BELL BLOOM | GRAIN | original (fm1-composer): the vibraphone's strike an octave up, short dense grains near the mallet |
| original | fm1-composer | firmware/src/sweet.c | - | LOW FLUTES | GRAIN | original (fm1-composer): flutes an octave down, long soft grains over the breath, the top rolled off |

## The singing voices

US-80 (SPEC decision 107): 5 sounds at ids 187-191 (`firmware/src/sweet.c` SWEET3[], VOICES), on a singing engine
ported from [JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` (GPL-3.0-only, Copyright (C) 2026 Juan Ignacio
Antonucci (Juan Jiant), with Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments):
`engines/eng_sing.c` is JIANT's `firmware/src/sing.c` (the phonemes, the Spanish / Japanese / English readers, the
articulation: `sy_enter`, `sy_adv`, `sy_next`, `sy_tick`, `sing_block`) and the WORDS part of its
`firmware/src/eng_formant.c` (`formant_word_render`, `formant_amp`), with COMPOSER's changes marked "COMPOSER:" (the
lyric is the sound's, not a typed text or JIANT's lyric generator; the English dictionary a plain table of the words
sung; the singer's state in the channel's engine pool block; POS, THEME, LOOP and the S-curve glide not ported).
`tools/gen_sing_words.py` keeps JIANT's `tools/gen_lyrics.py` phoneme list and `en_phones` unchanged. The English
words: 27 lines of the CMU Pronouncing Dictionary as JIANT's `tools/lyrics/en_dict.txt` has them
(`assets/sing/en_words.txt`, BSD-2-Clause, `assets/sing/CMUdict-LICENSE.txt`). COMPOSER's VOICE engine (SLOOP's
`eng_formant.c`) is not touched: every older sound renders bit for bit as before (sweet_test 80.2). JIANT is credited
for the licence, as LICENSING.md does; not a contributor to this repository.

A row keeps JIANT's EDIT 1-8, ADSR, ENV -> FILTER and MONO; EDIT 2 (JIANT's THEME, which only its lyric generator
reads) is WORDS here, the lyric of `assets/sing/lyrics.txt` (with its language: what JIANT's `WORDS(LANG, LYRIC)` gave);
dropped as in SWEET: the sends, the pattern hint, the tag bits. Left out: CANTOR ES, CANTORA ES (Spanish solo voices:
WORD CHOIR sings Spanish), ROBOT EN (near the VOICE ROBOT), WHISPER JA (near WHISPER) — SOUND_MAX leaves 5 ids.

| source | repo @ commit | file:line | original name | our name | engine | what changed |
| --- | --- | --- | --- | --- | --- | --- |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:439 | SINGER EN | SINGER EN | VOICE (eng_sing.c) | WORDS(EN, W3: the dice's words) -> LOVE ("oh my love you shine like the stars in the night …"); THEME 64 -> WORDS 0 |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:442 | SCAT EN | SCAT EN | VOICE (eng_sing.c) | WORDS(EN, S1: scat drawn from JIANT's SCAT_EN) -> SCAT, a fixed phrase of those syllables ("doo bee doo dah bop …"); THEME 64 -> WORDS 1 |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:440 | UTA JA | UTA JA | VOICE (eng_sing.c) | WORDS(JA, W4) -> UTA ("sora no hoshi yume no hikari …", romaji); THEME 48 -> WORDS 2 |
| JIANT | [juanjiant-bit/JIANT](https://github.com/juanjiant-bit/JIANT) @ `99faf54` | firmware/src/eng_formant.c:441 | WORD CHOIR | WORD CHOIR | VOICE (eng_sing.c) | WORDS(ES, W5) -> CORO ("luna de amor cielo y mar …"); THEME 64 -> WORDS 3 |
| original | fm1-composer | firmware/src/sweet.c | - | OOH AH | VOICE (eng_sing.c) | original (fm1-composer): a lullaby choir singing "u a lu la …" (LULLA, Spanish vowels), soft and breathy, the consonants slurred |

## DRONES (US-93, ids 192-203)

All twelve original (fm1-composer): ANALOG preset rows in `firmware/src/sweet.c` SW_DRONE, nothing copied.

| Source | Repo | File | Original name | Name here | Engine | What changed |
|---|---|---|---|---|---|---|
| original | fm1-composer | firmware/src/sweet.c | - | RAW DRONE | ANALOG | original (fm1-composer): two saws 14 cents apart, driven |
| original | fm1-composer | firmware/src/sweet.c | - | SUB DRONE | ANALOG | original (fm1-composer): a saw over its octave-down square |
| original | fm1-composer | firmware/src/sweet.c | - | DIRT DRONE | ANALOG | original (fm1-composer): saws wide, a hiss, heavy drive |
| original | fm1-composer | firmware/src/sweet.c | - | DARK DRONE | ANALOG | original (fm1-composer): squares weighted unevenly, the filter low and ringing |
| original | fm1-composer | firmware/src/sweet.c | - | PWM DRONE | ANALOG | original (fm1-composer): pulse widths drifting apart |
| original | fm1-composer | firmware/src/sweet.c | - | SYNC FIFTH | ANALOG | original (fm1-composer): OSC 2 hard-synced a fifth up |
| original | fm1-composer | firmware/src/sweet.c | - | SYNC OCT | ANALOG | original (fm1-composer): OSC 2 hard-synced an octave up |
| original | fm1-composer | firmware/src/sweet.c | - | RUMBLE | ANALOG | original (fm1-composer): the sub loud and low, a growl of noise |
| original | fm1-composer | firmware/src/sweet.c | - | BUZZ DRONE | ANALOG | original (fm1-composer): squares a third of a semitone apart, clipped |
| original | fm1-composer | firmware/src/sweet.c | - | WIND DRONE | ANALOG | original (fm1-composer): saws in a resonant howl of noise |
| original | fm1-composer | firmware/src/sweet.c | - | RESO DRONE | ANALOG | original (fm1-composer): the resonance near singing |
| original | fm1-composer | firmware/src/sweet.c | - | TRI DRONE | ANALOG | original (fm1-composer): triangles driven into warmth |
