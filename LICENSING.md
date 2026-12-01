# Licensing

Paths below are under `app/` unless they say otherwise.

Dinghy is free software under the GNU General Public License, version 3 only (`GPL-3.0-only`, full text in
`LICENSE`). You may use, study, change and share it. If you give someone a firmware built from it, give them its
complete source under the same licence too.

## Who made what

| | |
| --- | --- |
| The platform: `firmware/hal/`, `firmware/loader/`, `crt0.S`, `app.ld`, `firmware/src/` (`usb.c`, `ota.c`, `recovery.c`, `lcd.c`, `gfx.c`, `libc.c`, `bootguard.h`, `uac_fir.h`), `tools/` | Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments ([Felucca](https://github.com/hugelton/Felucca)), with the changes of [SLOOP](https://github.com/isod89/sloop-fm1) (isod89) |
| The SMK-37 board layer: `firmware/hal/smk_input.h`, `fm1_flash_map.h`, the SMK-37 parts of `fm1_cc.h`, `fm1_flash.h`, `fm1_lcd_hw.h`, `lcd.c`, `ota.c`, `bootguard.h`, `firmware/loader/`, `tools/fm1pkg_make.py`, `tools/fm1_install.py`, `tools/build.py`; `firmware/src/smk_wheel.h`; `tests/ota_test.c`, `ldr_test.c`, `install_test.py`, `smk_wheel_test.c`, `smk_pkg_test.py` | Copyright (C) 2026 M. Geisler (genkigenki/makkuro), from [genkigenki/sloop-fm1](https://github.com/genkigenki/sloop-fm1) branch `smk37` (the reference port of the [fm1-to-smk37](https://github.com/genkigenki/fm1-to-smk37) kit) |
| The TRS MIDI IN `firmware/src/midi_uart.c` | Felucca's, as sloopDX carries it, with the ring read by content from Felucca [Salt] 0.9-salt14 by ChanceTheMaker (found by keremimo) |
| The update loader's screen: `firmware/loader/ldr_screen.c`, `tests/ldr_screen_test.c` | Copyright (C) 2026 zvenson (from OberVave, the Firmware Hub's look); the idea, a loader that draws, its 5 x 7 letters and the order of things from [Skiff](https://github.com/illuminus5/skiff) by illuminus5, GPL-3.0 |
| From OberVave: the storage (blobs, slots), `LCD_IDLE`, the SMK-37 wiring of `platform.c`, `store.h`, the pad event queue in `smk_input.h`, `tests/smk_flash_test.c`, `tests/run_tests.sh`, the CI workflow | Copyright (C) 2026 zvenson |
| The app `firmware/src/dinghy.c`, the wiring `platform.c`, the host mode `tests/`, the docs | zvenson |
| COMPOSER, the app built on this platform: `firmware/src/composer.c`, `ui.c`, `synth.c`, `sweet.c` (the table; its 10 original presets), `drums.c`, `player.c`, `lib.c`, `xfer.c`, `piece.h`, `synth_tables.h`; the SysEx hook in `platform.c`; `tools/fm1c/`, `tools/gen_synth_tables.py`, `tools/get_emu.sh`; `tests/*_test.c`, `tests/xfer_host.c`, `tests/render_piece.c`, `tests/emu_e2e.sh`, `tools/tests/` | Copyright (C) 2026 cindulasai (fm1-composer), GPL-3.0-only |

## Third-party material

| What | Licence | Where |
| --- | --- | --- |
| Felucca-Engines: the sound engines in `engines/` (`eng_*.c`, `dsp.c`, `felucca_engine.h`, `fe_tables.h`) | MIT | `engines/LICENSE` |
| SLOOP's SAMPLE engine `engines/eng_sample.c`, its generator `tools/gen_samples.py` and `tools/sampleio.py` (COMPOSER v11; SLOOP's user sample slots cut); SLOOP's GRAIN engine `engines/eng_grain.c` (US-75; user slots cut, its index sized to COMPOSER's sets) | GPL-3.0-only, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, as [SLOOP](https://github.com/isod89/sloop-fm1) ships them | `firmware/SLOOP-PROVENANCE.md` |
| The PIANO, STRINGS, HORNS, VIBES and FLUTE samples: `assets/samples-cc0/` (SLOOP's CC0 sets PIANO, STRGS, HORNS, VIBES, FLUTE, byte for byte), IMA ADPCM in `engines/felucca_samples.h`: the grand piano and the vibraphone from VCSL, the violin + viola sections, trumpet + trombone and the flute from VSCO-2 CE (Versilian Studios, Sam Gossner) | CC0 1.0 (public domain) | `assets/samples-cc0/ATTRIBUTION.txt` (every file and its source); none of the Hügelton Sample Pack (all rights reserved) is in this tree |
| SoundCraft's DSP crate (EQ, compressor, reverb, pan law: Studio's mixer), copied unchanged into `app/studio/engine/crates/soundcraft-dsp/` | MIT OR Apache-2.0 | `app/studio/engine/crates/soundcraft-dsp/LICENSE-MIT`, `LICENSE-APACHE`, `PROVENANCE.md` |
| Terminus font 8x16 (ter-u16n), rendered into `firmware/gen/felucca_font.h` | SIL OFL 1.1 | `assets/fonts/Terminus-LICENSE.txt` |
| Inter (The Inter Project Authors), rendered into `firmware/gen/ui_font.h` (COMPOSER's screens) by `tools/gen_ui_font.py` from `tools/fonts/InterVariable.ttf` | SIL OFL 1.1 | `tools/fonts/OFL.txt` |
| The SWEET pack's ported presets in `firmware/src/sweet.c` (preset values only, no code): 24 from Skiff, 3 from JIANT; SWEET pack 2's GRAIN presets: 4 from Skiff (its `eng_grain.c` rows, from Felucca), 4 from SLOOP | GPL-3.0: [Skiff](https://github.com/illuminus5/skiff) by illuminus5 ("Skiff by illuminus5", built on Felucca, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments); [JIANT](https://github.com/juanjiant-bit/JIANT), Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant), with Hügelton's line, GPL-3.0-only | `firmware/SWEET-PROVENANCE.md` (one row per sound: repo, commit, file, original name, ours, what changed) |
| The singing voices (US-80): `engines/eng_sing.c`, JIANT's `firmware/src/sing.c` and the WORDS part of its `eng_formant.c` (`formant_word_render`, `formant_amp`), and `tools/gen_sing_words.py` (JIANT's `tools/gen_lyrics.py` phoneme code); COMPOSER's changes marked in them | GPL-3.0-only: [JIANT](https://github.com/juanjiant-bit/JIANT), Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant), with Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments | the files' own headers, `firmware/SWEET-PROVENANCE.md` (The singing voices) |
| The CMU Pronouncing Dictionary (cmudict 0.7b, <https://github.com/cmusphinx/cmudict>) by Carnegie Mellon University: the singing voices' English words, a subset of 27 words with their pronunciations (as JIANT's `tools/lyrics/en_dict.txt` has them), in `assets/sing/en_words.txt`, built into `engines/sing_words.h` | BSD-2-Clause, Copyright (C) 1993-2015 Carnegie Mellon University | `assets/sing/CMUdict-LICENSE.txt`, the notice in `assets/sing/en_words.txt` |
| msfa, the 6-operator FM core of Dexed, ported to C in `engines/fm6_core.c` (SLOOP's FM6 engine) | Apache-2.0 | `engines/LICENSE-Apache-2.0-msfa.txt`, the file's own header |
| fm1-emu (Joakim Eriksson): not in this tree or the firmware; used for testing and downloaded into `studio/web/emu/` for Studio's page | MIT | `studio/web/emu/LICENSE` (comes with the download) |
| JieLi AC79 SDK: `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` are read from your SDK checkout at build time and placed in the package; no SDK files are in this tree | Apache-2.0 | <https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK> |

## The logo

Dinghy's designburg signet (all rights reserved, not under the GPL) is not in this tree and not in COMPOSER's
firmware; COMPOSER draws its own mark.

## Trademarks

"Felucca" and "Hügelton Instruments" are names of Hügelton Instruments; "M-VAVE", "FM-1", "SMK-37" and "MKE-P37"
belong to their owners. Dinghy and COMPOSER are not made or endorsed by them.
