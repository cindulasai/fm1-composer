# Release checklist: COMPOSER on a real FM-1

What has to be true before COMPOSER goes on a real FM-1 (the owner's first install) and before it goes to
[The Firmware Hub](https://thefirmwarehub.com). **DONE** items name their evidence (a test, a CI step);
**OPEN** items name who must do them. Written for US-61 on 2026-11-29; re-check every item on the release commit.

COMPOSER has **never run on a real FM-1**. Everything marked DONE is proven on a computer: host unit tests, host
mode, and fm1-emu running the CI-built package. None of it replaces the first install on hardware.

## Verdict

| | |
| --- | --- |
| The owner's first install on their own FM-1 | **Go, once CI is green on the commit you install**, at your own risk, following `app/README.md` "Installing on a real FM-1": test the OCT- rescue before anything else |
| A public Firmware Hub submission | **No-go.** The identity `FM-1_950` is already used by other Hub firmwares, there is no GitHub release, and the Hub lists only firmwares tested on a real FM-1 |

## Build and test

| Item | State | Evidence / owner |
| --- | --- | --- |
| CI green on the release commit | **OPEN** | Owner: pick the release commit and wait for the `firmware` workflow to pass on it. Last green on main: `692a54d` (run 46314382427). `d8a9344` failed in a Studio page test (`test_studio_timeline.py`, not firmware); later runs were cancelled or still running when this was written |
| The package builds with JieLi's toolchain | DONE | CI step "Build the FM-1 package" (`app/build.sh`, `tools/build.py`): `composer.fwsc`, identity `FM-1_950`, with the build's checks (register access only in `hal/`, both flash chips checked in the app and the loader: `test_flash_id.py` test_50_1 to test_50_3) |
| The package has its update loader (so you can leave COMPOSER again) | DONE | `tools/build.py` puts `usb_hid_ota.bin` (the loader, `firmware/loader/`) in every package; `tools/fm1_install.py` reads the package back: 20 blocks, product `FM-1_950` |
| The real package in fm1-emu | DONE | CI step "Gate" runs `tests/emu_e2e.sh` (`tools/tests/test_emu.py`): boot screen pixel-identical to host mode (test_9_1), pushes over emulated USB and playing heard on USB audio (test_9_2), a power cut at every flash write of a save (test_9_3), on-chip timing (test_9_4 and the strict tests below) |
| The install itself (update loader writing the flash), on any machine | **OPEN** | Cannot be tested here: fm1-emu lays a package into flash directly and does not run the update loader. Owner: the first real install. The loader and `ota.c` are Felucca's / Dinghy's / OberVave's, which the Hub's firmwares in that family install with |

## Flash and data safety

| Item | State | Evidence / owner |
| --- | --- | --- |
| The library stays in 0x97000-0xDFFFF and never touches the updater's staging at 0xE0000 | DONE | Compile time: `firmware/src/store.h` asserts "library: exactly FL_DATA" and "library: clear of the updater's staging". Run time: `tests/lib_test.c` test_61_3 drives the library to both ends and records every erase / write asked for: lowest exactly 0x97000, highest end exactly 0xE0000; every other library test checks `outside == 0`. The updater's own writes are held to 0xE0000-0xE4FFF by `ota_in_area` (`platform.c`) |
| Nothing else in reach: calibration, BT pairing, stock resources, key_mac | DONE | `store.h` FL_RANGE_OK is the app's allow-list (settings 0xFC000, blobs 0xF4000-0xFBFFF, library, staging), checked by the RAM flash driver (`hal/fm1_flash_map.h` FL_GUARD); compile-time asserts in both files |
| Power-cut safety (README: "tested at every single flash write") | DONE (emu, host) / **OPEN** (hardware) | fm1-emu: test_9_3 cuts the power at each erase / program of a save, then powers on: the library is as before or with the new piece, and the next push works. Host flash simulator: `lib_test.c` test_6_2 (1000 random runs, a cut anywhere), test_52_4 (mid-delete), test_47_3 (mid long piece). Owner: one pulled cable during a save on hardware is enough to confirm |
| JEDEC flash check: the original Puya P25Q80 (0x856014) and the newer UC25HQ80 (0xB36014), in the app and the loader | DONE | `tests/flash_id_test.c` (US-50: both accepted, 9 others refused), `test_flash_id.py` (the build refuses code missing a chip). Without a known chip the rescue says `UNKNOWN FLASH` and installs nothing (`recovery.c`) |
| Installing COMPOSER over another firmware loses that firmware's projects | Known, documented | COMPOSER's library is where Felucca / SLOOP keep projects; it reads none of it (`lib_test.c` test_6_4: foreign data is an empty library) and its first save writes over it. `app/README.md` says: back up first |

## Recovery

| Item | State | Evidence / owner |
| --- | --- | --- |
| Warm-reset guard (`bootguard.h`): two failed boots → USB rescue; the rescue resetting → ROM download mode; garbage RAM → a normal boot | DONE (host) | `tests/bootguard_test.c` test_61_1_* (wired into `check.sh` with every `tests/*_test.c`). `bootguard.h`, `recovery.c`, `platform.c` unchanged from Felucca / Dinghy |
| OCT- held at power-on → the USB rescue answers the updater as `FM-1_000`; audio and the app never start | DONE (emu) | `tools/tests/test_release.py` test_61_2 in fm1-emu on the CI-built package (run by `tests/emu_e2e.sh`): `FM-1_000` twice, no reply to a pushed piece, every USB audio sample 0 after PLAY, the rescue's own screen; the control run without OCT- answers `FM-1_95N` and plays |
| The rescue on hardware | **OPEN** | Owner, **first thing after the first install**: switch off, hold OCT- alone, switch on: `COMPOSER USB RESCUE`, and `tools/fm1_install.py --info` shows `FM-1_000`. If it does not, go back to stock while COMPOSER still starts |
| Back to stock / another firmware from COMPOSER | **OPEN** | COMPOSER answers the identity query (test_61_2's control run) and starts an update with Felucca's `ota.c`, but no update has ever been run from it. Owner: after the rescue check, install another firmware (the Hub's "Back to official V15" or another Hub firmware), then COMPOSER again |

## Timing

| Item | State | Evidence / owner |
| --- | --- | --- |
| Voices and CPU under fm1-emu's on-chip timing (`FM1_STRICT`) | DONE (emu) / **OPEN** (hardware) | No empty USB audio half on the densest piece: test_9_4, test_18_9 (every effect), test_20_6, test_23_6, test_24_6, test_25_6, test_30_7, test_34_6, test_35_3, test_60_4. fm1-emu's timing is a model of the chip. Owner: play the densest piece (`dense()` in `test_emu.py`, or a full 8-part Studio piece) on hardware and listen for dropouts |

## Licence

| Item | State | Evidence / owner |
| --- | --- | --- |
| GPL-3.0-only, full text | DONE | `LICENSE` (root), SPDX headers in the sources, `LICENSING.md` (who made what) |
| Third-party notices present in the repository | DONE (fixed in US-61) | SLOOP (GPL-3.0, `app/firmware/SLOOP-PROVENANCE.md`); Felucca-Engines (MIT, `app/engines/LICENSE`); msfa in `fm6_core.c` (Apache-2.0, `app/engines/LICENSE-Apache-2.0-msfa.txt`); samples CC0 (`app/assets/samples-cc0/ATTRIBUTION.txt`); Inter (OFL 1.1, `app/tools/fonts/OFL.txt`); Terminus (OFL 1.1, `app/assets/fonts/Terminus-LICENSE.txt`, **missing until US-61** though `LICENSING.md` cited it); SoundCraft DSP (MIT / Apache-2.0); fm1-emu (MIT, test tool and Studio's page, not in the firmware). US-61 also added the missing Inter, msfa and fm1-emu rows to `LICENSING.md`, removed its duplicated rows, and corrected its note on Dinghy's logo (not in this tree) |
| Notices with the package | **OPEN** | A `.fwsc` is a binary and carries no text. Owner: the GitHub release notes link `LICENSING.md` and the source at the release tag (the Hub requires the complete source browsable at the tag) |

## Firmware Hub listing

From the Hub's [submit page](https://thefirmwarehub.com/submit/) and its `catalog.json`, read 2026-11-29. Nothing
was submitted.

| Item | State | Evidence / owner |
| --- | --- | --- |
| Open source, complete source public | DONE | Public repository, GPL-3.0-only |
| A unique `FM-1_` identity | **OPEN, blocker** | `FM-1_950` (`tools/build.py` `BOARD_PREFIX` + minor; `--release X.Y` gives `FM-1_95Y`) is already the identity of CS-1, OPN-1 and S1Vave, and FM-1_951 to 959 belong to FMEL-1, S1Vave, B3 ORGAN, DFD Acid Engine, Kawa, Alter, Frodhes and Textura; every 3-digit `FM-1_9NN` is taken. Owner: choose a longer, project-unique number (the Hub suggests a personal part plus version digits, e.g. its `FM-1_9010003` for X0X 1.0.3), check it with the Hub's "Is my identity free?", then change `tools/build.py` (and the `FM-1_95\d` in `test_release.py`). Check that `tools/fm1_install.py` and the Hub still treat it as a Felucca-family identity: the Hub's knowledge base says `FM-1_9NN` identities get interrupted-update recovery, and a longer number may not count |
| A GitHub release with the `.fwsc` attached | **OPEN** | CI makes an artifact, not a release (`firmware.yml`: "No release"). Owner: `tools/build.py --release X.Y` (after the identity change), attach the package to a release. Keep the same asset name and identity between releases so players can update in place; 0.x versions are marked beta |
| `fmhub.json` in the repository root | DONE (prepared) | `fmhub.json`: `what` (290 characters), `author`, `kinds`, `play` (Studio), `image` (`docs/card.png`, 240 x 240 PNG from fm1-emu, 13 KB), `sounds` (the CC0 sample sets). The page's example writes `"kinds": ["groove"]` but its text says "one of"; the Hub's catalogue stores one `kind`. Owner: add `"verify"` with the code from the Hub's e-mail |
| Tested on a real FM-1: install from V15 and from another firmware, then leave it again | **OPEN** | Owner. The Hub: "'It builds' or 'runs in the emulator' is not enough" |
| Flash chip UC25HQ80 supported, in the loader too | DONE | See JEDEC above |
| Submission form, e-mail confirmation, review | **OPEN** | Owner, after everything above |

## The first real-device test (owner)

Follow `app/README.md` "Installing on a real FM-1", then record here what happened:

1. `tools/fm1_install.py --info` on the FM-1 as it is (expect `FM-1_015` on V15).
2. Install `composer.fwsc` from a green CI run; it restarts on COMPOSER and `--info` shows its identity.
3. **The OCT- rescue**: `COMPOSER USB RESCUE` on screen, `--info` shows `FM-1_000`. Leave by switching off and on.
4. Push a piece, PLAY, hear it on the speaker and over USB audio. Switch off and on: still in LIBRARY.
5. The densest piece plays without dropouts; pull the cable during a save once: the library is as before or with
   the piece.
6. Leave COMPOSER: the Hub's "Back to official V15" (or another firmware), then install COMPOSER again.
