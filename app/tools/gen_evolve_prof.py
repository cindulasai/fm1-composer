#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""US-87: writes firmware/src/evolve_prof.h, EVOLVE's profile of every sound (roles it suits, family, brightness
0..7, attack, register, loudness in dB). Loudness is measured (tests/evolve_loud.c renders each sound on the host);
the rest follows the sound's category (synth.c SOUND_CAT) and words in its name, rules written once here.
Run again when sounds are added or levelled (tests/evolve_test.c measures some again and fails on a stale table):
    python3 tools/gen_evolve_prof.py"""
import pathlib, subprocess, sys, tempfile

APP = pathlib.Path(__file__).resolve().parents[1]
R = dict(BASS=1, CHORDS=2, LEAD=4, PAD=8, ARP=16, COUNTER=32, PERC=64, DRUMS=128)
FAM = ["KEYS", "EKEYS", "MALLETS", "STRINGS", "BRASS", "VOICE", "SYNTH", "PAD", "FX", "DRUMS"]

EKEYS = {"RHODES", "DX RHODES", "WURLI", "CLAV", "TINE EP", "VELVET EP", "M1 PIANO", "AFRO KEYS", "SINE KEY", "SOFT KEYS"}
BRASSWIND = {"BRASS", "HERO BRASS", "WAR HORN", "BONE FLUTE", "PAN PIPE", "CLARINET", "SOFT FLUTE", "FLUTE", "HARMONICA",
             "BRASS SECT", "HORNS"}
SYNTHBELL = {"NEON ARP", "COLLIDER", "DEW PLUCK", "PHOTON", "CHIP BELL", "PLUCK", "FM PLUCK", "WIRE", "NEUTRINO", "ISOTOPE"}
BOWED = {"STRINGS", "STRING", "SILK STR", "DARK STRS", "CELLO BOW"}
VLEAD = {"VOX LEAD", "TALKBOX", "TALK WAH", "ROBOT", "SINGER EN", "SCAT EN", "UTA JA"}
HIGH = {"GLOCKEN", "CELESTA", "MUSIC BOX", "SNOW BELL", "CHIMES", "TINE BOX", "NEUTRINO", "LULLABY", "CHIP BELL", "PHOTON",
        "BELL TREE", "XYLOPHONE", "KALIMBA", "PLUGG BELL", "TRAP BELL"}
LOW = {"CELLO BOW", "DARK STRS", "LOW FLUTES", "TIMPANI", "BIG BELL", "GRAVE BELL", "TANPURA", "WAR HORN"}
UP2 = ("SAW", "RAVE", "SYNC", "ACID", "RESO", "CLAV", "DRIVE", "GLOCKEN", "CELESTA", "XYLOPHONE", "8BIT", "PULSE", "CHIP",
       "NEON", "COLLIDER", "ISOTOPE", "HERO", "BANJO", "HARPSICHRD", "STEEL", "SITAR", "ROBOT")
DOWN2 = ("SOFT", "WARM", "DARK", "SUB", "FELT", "VELVET", "CLOUD", "FROZEN", "HAZE", "DUST", "LOW", "WHISPER", "MUTED",
         "ROUND", "UPRIGHT", "CELLO", "WOOD", "CRYPT", "WIND", "OCEAN")
UP1 = ("BRASS", "BELL", "GLASS", "SHIMMER", "TALK", "WIRE", "PLUCK", "ORGAN", "VOX", "SINGER")
DOWN1 = ("PAD", "CHOIR", "OOH", "FLUTE", "HARP", "NYLON", "LULLABY", "MONK", "DREAM")
KIT_BRI = {"808": 2, "TRAP": 3, "LO-FI": 2, "AMBIENT": 1, "JAZZ": 2, "BOOMBAP": 3, "VINTAGE": 3, "STD KIT": 4, "TIGHT KIT": 4,
           "BOOM KIT": 3, "909": 5, "TECHNO": 5, "HYPER": 6, "INDUSTR": 6, "GLITCH": 6, "CHIP": 7, "ARCADE": 7, "606": 5,
           "ELECTRO": 5, "SYNTHWV": 5, "80S": 5, "MINIMAL": 4, "DRILL": 4, "PHONK": 4, "HOUSE": 4, "D.HOUSE": 4,
           "DISCO": 4, "GARAGE": 4, "JUNGLE": 5, "DUBSTEP": 5, "DEMBOW": 4, "AMAPIANO": 4, "AFRO": 3, "LATIN": 3, "TRIBAL": 3}


def profile(name, cat, atk, oneshot):
    if oneshot or cat == "DRUMS":
        return R["DRUMS"] | R["PERC"], "DRUMS", KIT_BRI.get(name, 4), 2, 1
    if cat == "KEYS":
        fam, roles = ("EKEYS" if name in EKEYS else "KEYS"), R["CHORDS"] | R["LEAD"] | R["COUNTER"] | R["ARP"]
        if "ORGAN" in name or name in ("GOSPEL", "CATHEDRAL", "DRAWBARS", "JAZZ PERC", "ROCK DRIVE"):
            roles = R["CHORDS"] | R["PAD"] | R["LEAD"]
    elif cat == "PADS":
        fam, roles = "PAD", R["PAD"] | R["CHORDS"]
    elif cat == "BASS":
        fam, roles = ("STRINGS" if name in ("UPRIGHT", "BASS GTR", "PLUCK BASS") else "SYNTH"), R["BASS"]
    elif cat == "LEADS":
        fam = "BRASS" if name in BRASSWIND else "SYNTH"
        roles = R["LEAD"] | R["COUNTER"] | (R["ARP"] if "ARP" in name or name in ("STEP LEAD", "PULSE LD") else 0)
    elif cat == "BELLS":
        fam = "SYNTH" if name in SYNTHBELL else "MALLETS"
        roles = R["ARP"] | R["COUNTER"] | R["LEAD"] | (R["CHORDS"] if name in ("MARIMBA", "VIBES", "VIBRA BAR") else 0)
        if name == "WOOD BLOCK":
            fam, roles = "FX", R["PERC"]
    elif cat == "STRINGS":
        if name in ("BRASS SECT", "HORNS"):
            fam, roles = "BRASS", R["CHORDS"] | R["LEAD"] | R["COUNTER"]
        elif name in BOWED:
            fam, roles = "STRINGS", R["CHORDS"] | R["PAD"] | R["LEAD"] | R["COUNTER"]
        elif name == "TANPURA":
            fam, roles = "STRINGS", R["PAD"]
        else:
            fam, roles = "STRINGS", R["CHORDS"] | R["ARP"] | R["COUNTER"] | R["LEAD"]
    elif cat == "VOICES":
        fam = "VOICE"
        roles = R["LEAD"] | R["COUNTER"] if name in VLEAD else R["PAD"] | R["CHORDS"] | R["COUNTER"]
    elif cat == "DRONES":                       # (US-93) yours to pick: EVOLVE never swaps one in
        fam, roles = "PAD", 0
    else:                                       # FX: hand drums are percussion; weather never picked
        fam = "FX"
        roles = R["PERC"] if name in ("HAND DRUM", "MEMB TOMS", "TABLA", "CONGA", "TIMPANI") else 0
    bri = {"KEYS": 3, "EKEYS": 3, "MALLETS": 5, "STRINGS": 3, "BRASS": 4, "VOICE": 3, "SYNTH": 5, "PAD": 2, "FX": 3}[fam]
    words = name.replace("-", " ")
    bri += 2 * any(w in words for w in UP2) - 2 * any(w in words for w in DOWN2)
    bri += any(w in words for w in UP1) - any(w in words for w in DOWN1)
    bri = max(0, min(7, bri))
    att = 0 if atk >= 50 or fam == "PAD" else 1 if atk >= 10 or fam in ("VOICE",) else 2
    if name in BOWED or name in ("CELLO BOW", "BOWED MTL", "GLASS BOWL"):
        att = min(att, 1) if name != "CELLO BOW" else 0
    reg = 0 if cat in ("BASS", "DRONES") or name in LOW else 2 if name in HIGH else 1
    return roles, fam, bri, att, reg


def main():
    with tempfile.TemporaryDirectory() as d:
        exe = pathlib.Path(d) / "loud"
        subprocess.run(["cc", "-O2", "-Wno-unused-function", f"-I{APP}/firmware/src", f"-I{APP}/firmware/gen",
                        f"-I{APP}/firmware/hal", f"-I{APP}/engines", "-o", str(exe), str(APP / "tests/evolve_loud.c"), "-lm"],
                       check=True)
        rows = [l.split("|") for l in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split("\n") if l]
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */",
           "/* evolve_prof.h (US-87): every sound's profile for EVOLVE's re-orchestration, by sound id. Written by",
           " * tools/gen_evolve_prof.py (do not edit): roles (EV_R_* bits), family (EV_F_*), brightness 0..7, attack 0 soft",
           " * 1 medium 2 hard, register 0 low 1 mid 2 high, loudness (dB, one note, tests/evolve_loud.c). 4 B a sound. */",
           f"#define EV_NPROF {len(rows)}u",
           "static const ev_prof_t EV_PROF[EV_NPROF] = {"]
    for r in rows:
        sid, eng, pre, cat, atk, _rel, one, db = r
        roles, fam, bri, att, reg = profile(pre, cat, int(atk), one == "1")
        loud = max(-127, min(0, round(float(db))))
        out.append(f"    EVP({roles:3d}, EV_F_{fam}, {bri}, {att}, {reg}, {loud:4d}, \"{eng}\", \"{pre}\"),   /* {sid} */")
    out.append("};")
    (APP / "firmware/src/evolve_prof.h").write_text("\n".join(out) + "\n")
    print(f"evolve_prof.h: {len(rows)} sounds")


if __name__ == "__main__":
    sys.exit(main())
