"""text2midi's knowledge base (app/studio/engine/crates/t2m-core/data, RON) for the FM-1's composer (US-65).

  python3 tools/t2m_kb.py                 writes firmware/gen/t2m_kb.h (the C tables gen.c reads)
  python3 tools/t2m_kb.py --brief S M K T B ROLES SEED   prints the brief the FM-1 composes for those knobs

The FM-1 has no AI: its knobs choose a style, a mood, a key, a tempo, a length and the parts, and this module turns
them into a text2midi brief exactly as gen.c does (brief()): the style's own form, groove, progression and palette,
as text2midi's repair() fills a brief from a style. gen.c then composes that brief as text2midi's composer does; the
tests compare the two (test_gen.py)."""
from __future__ import annotations

import json, re, struct, sys
from pathlib import Path

APP = Path(__file__).resolve().parents[1]
DATA = APP / "studio/engine/crates/t2m-core/data"
FM1 = APP / "tools/fm1_kb"                 # (US-79) the FM-1's own styles, grooves, progressions, modes: not text2midi's
OUT = APP / "firmware/gen/t2m_kb.h"

# ---------------------------------------------------------------------------------------------- RON (the subset used)
_TOK = re.compile(r'\s+|//[^\n]*|"(?:[^"\\]|\\.)*"|-?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?|[A-Za-z_][A-Za-z0-9_]*|[()\[\]{},:]')


def _tokens(text):
    out, at = [], 0
    while at < len(text):
        m = _TOK.match(text, at)
        if not m:
            raise ValueError(f"RON: cannot read at {text[at:at + 30]!r}")
        t = m.group(0)
        at = m.end()
        if t[0].isspace() or t.startswith("//"):
            continue
        out.append(t)
    return out


def ron(text):
    """RON text as Python: a struct (k: v) is a dict, a tuple (a, b) a tuple, a list a list, an identifier a str"""
    toks, i = _tokens(text), 0

    def value():
        nonlocal i
        t = toks[i]
        i += 1
        if t == "[":
            items = []
            while toks[i] != "]":
                items.append(value())
                if toks[i] == ",":
                    i += 1
            i += 1
            return items
        if t == "(":
            named = i + 1 < len(toks) and re.match(r"[A-Za-z_]", toks[i]) and toks[i + 1] == ":"
            if named:
                d = {}
                while toks[i] != ")":
                    k = toks[i]
                    i += 2
                    d[k] = value()
                    if toks[i] == ",":
                        i += 1
                i += 1
                return d
            items = []
            while toks[i] != ")":
                items.append(value())
                if toks[i] == ",":
                    i += 1
            i += 1
            return tuple(items)
        if t[0] == '"':
            return json.loads(t)
        if re.match(r"-?\d", t):
            return float(t) if any(c in t for c in ".eE") else int(t)
        if t in ("true", "false"):
            return t == "true"
        if i < len(toks) and toks[i] == "(" and t[0].isupper() and t not in ("Mode",):   # Some(x)
            i += 1
            v = value()
            i += 1
            return v
        return t

    v = value()
    return v


def load():
    """{kind: {id: entry}}: text2midi's knowledge base alone (what studio-cli knows)"""
    kb = {}
    for kind in ("styles", "grooves", "instruments", "progressions", "tonal", "tunings"):
        kb[kind] = {}
        for f in sorted((DATA / kind).glob("*.ron")):
            for e in ron(f.read_text()):
                kb[kind][e["id"]] = e
    return kb


def load_all():
    """(US-79) text2midi's knowledge base, then the FM-1's own entries (tools/fm1_kb/<kind>.ron) after each kind's:
    text2midi's keep their places (indices), an FM-1 id never replaces one of text2midi's"""
    kb = load()
    for kind in ("styles", "grooves", "progressions", "tonal"):
        f = FM1 / f"{kind}.ron"
        for e in ron(f.read_text()) if f.exists() else []:
            assert e["id"] not in kb[kind], e["id"]
            e["fm1"] = True
            kb[kind][e["id"]] = e
    return kb


# ----------------------------------------------------------------------------------------------------- the knobs
# The 12 styles, in the order the FM-1's STYLE knob shows them, with their names on the screen (7 characters at most)
STYLES = [("pop.generic", "POP"), ("rock.classic", "ROCK"), ("electronic.house", "HOUSE"),
          ("electronic.techno", "TECHNO"), ("hiphop.trap", "TRAP"), ("hiphop.boombap", "BOOMBAP"),
          ("hiphop.lofi", "LOFI"), ("funk.classic", "FUNK"), ("jazz.swing", "JAZZ"), ("reggae.roots", "REGGAE"),
          ("latin.bossa", "BOSSA"), ("cinematic.orchestral", "CINEMA")]
# (US-79, decision 106) the FM-1's own styles, after text2midi's on the knob (then EMPTY): never in a brief for studio-cli
FM1_STYLES = [("fm1.ambient", "AMBIENT"), ("fm1.dnb", "DNB"), ("fm1.rnb", "RNB"), ("fm1.afrobeat", "AFRO"),
              ("fm1.synthwave", "SYNTHWV"), ("fm1.chiptune", "CHIP")]
# COMPOSER's roles (piece.h ROLE_*) -> text2midi's (OTHER plays as a lead, its track named "other")
ROLES = ["lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp", "drone", "fx", "other"]
T2M_ROLE = {"other": "lead"}
TONICS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
MOODS = ["MAJ", "MIN"]
MOOD_PROG = {"MAJ": "prog.axis", "MIN": "prog.minor_axis"}   # a style's progression in the other mood: the axis
BUSY = 0.5                                                    # text2midi's MIDDLE: what repair() gives every part


def minor_system(kb, sid):
    steps = kb["tonal"][sid]["steps"]
    return kb["tunings"]["12tet"]["cents"][steps[2]] < 350        # repair's tonic_chord(): the third


def mood_of(kb, style):
    return "MIN" if minor_system(kb, style["system"]) else "MAJ"


def system_for(kb, style, mood):
    """the style's own mode in its own mood, else plain major / minor; (US-79) an FM-1 style may name both"""
    if "systems" in style:
        return style["systems"][MOODS.index(mood)]
    if mood_of(kb, style) == mood:
        return style["system"]
    return "mode.major" if mood == "MAJ" else "mode.minor"


def progression_for(kb, style, mood):
    """the style's progression when its tonic chord is the mood's, else the mood's axis; (US-79) an FM-1 style lists
    one per mood: the first of the mood's (text2midi's list one: the same)"""
    for prog in style["progressions"]:
        first = kb["progressions"][prog]["roman"][0].lstrip("b#")
        if (first[0].islower()) == (mood == "MIN"):
            return prog
        if not style.get("fm1"):
            break
    return MOOD_PROG[mood]


def instrument_for(kb, style, role):
    """the style's palette entry for the role (instrument, pattern, register), else the first instrument of the
    knowledge base that lists the role (and is a kit exactly when the role needs one), in file order"""
    t2m = T2M_ROLE.get(role, role)
    for e in style["palette"]:
        if e["role"] == t2m:
            return e["instrument"], e.get("pattern", ""), e.get("register", "mid")
    kit = t2m in ("drums", "percussion")
    for i in kb["instruments"].values():
        if t2m in i["roles"] and bool(i.get("kit")) == kit:
            return i["id"], "", "mid"
    for i in kb["instruments"].values():
        if bool(i.get("kit")) == kit:
            return i["id"], "", "mid"
    raise ValueError(role)


def track_ids(roles):
    """text2midi's unique_ids: the role's name, a repeat gets _2, _3 ..."""
    seen, out = set(), []
    for r in roles:
        fresh, n = r, 2
        while fresh in seen:
            fresh = f"{r}_{n}"
            n += 1
        seen.add(fresh)
        out.append(fresh)
    return out


ARTS = ["normal", "legato", "staccato"]                      # (US-70) gen.h GEN_ART_*


def brief(kb, style_ix, mood, key, tempo, bars, roles, arts=None, prog=0):
    """the brief for the knobs: roles are COMPOSER role names (ROLES), in channel order; (US-70) arts: each part's
    GEN_ART_* (else normal), prog: 0 the style's own progression, k the knowledge base's k-th (gen.h)"""
    sid = STYLES[style_ix][0]
    st = kb["styles"][sid]
    ids = track_ids(roles)
    tracks = []
    for k, (tid, r) in enumerate(zip(ids, roles)):
        inst, pattern, register = instrument_for(kb, st, r)
        tracks.append({"id": tid, "role": T2M_ROLE.get(r, r), "instrument": inst, "register": register,
                       "pattern": pattern, "busy": BUSY, "articulation": ARTS[arts[k]] if arts else "normal"})
    prog = list(kb["progressions"])[prog - 1] if prog else progression_for(kb, st, MOODS[mood])
    form = []
    for f in st["form"]:
        want = f.get("roles", [])
        form.append({"id": f["id"], "kind": f["kind"], "bars": f["bars"], "energy": f["energy"],
                     "density": f["density"], "harmony": {"kind": "named", "id": prog},
                     "tracks": [t["id"] for t in tracks if not want or t["role"] in want],
                     "transition": f.get("transition", "none")})
    return {"version": 1,
            "identity": {"title": "", "summary": "", "style": sid},
            "time": {"tempo_bpm": tempo, "meter": {"kind": "meter", "numerator": st["meter"][0],
                                                   "denominator": st["meter"][1]},
                     "feel": st["feel"], "length": {"bars": bars}},
            "tonality": {"tonic": TONICS[key], "system": system_for(kb, st, MOODS[mood]), "tuning": "12tet",
                         "harmonic_language": st["harmonic_language"]},
            "form": form, "tracks": tracks}


# ------------------------------------------------------------------------------------------------- the C tables
T2M_ROLES = ["lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp", "drone", "fx"]
BASS_FAM = ["root_hold", "root_eighths", "kick_lock", "walking", "octave_bounce", "syncopated", "tumbao_anticipated"]
CHORD_FAM = ["sustain", "stabs", "strum", "comping", "broken", "drone"]
ARP_SHAPE = ["up", "down", "updown", "random"]
REGISTER = {"low": -12, "mid_low": -5, "mid": 0, "mid_high": 5, "high": 12}
TRANSITION = ["none", "fill_light", "fill_heavy", "crash", "riser", "impact", "break"]
BAND = ["low", "mid", "high"]
LANG = ["functional", "modal", "drone", "none"]
SLOOP_MASKS = [0xFFF, 0xAB5, 0x5AD, 0x6AD, 0x6B5, 0x295, 0x4A9, 0x9AD, 0x5AB, 0xAD5, 0x56B, 0xAAD, 0x4E9, 0x555, 0x6DB,
               0xB6D]


def rust_round(x):
    """f64::round: half away from zero (x >= 0 here)"""
    import math
    r = math.floor(x)
    return r + 1 if x - r >= 0.5 else r


def band_of(e):
    return 0 if e < 1.0 / 3.0 else 1 if e < 2.0 / 3.0 else 2


def bass_family(groove):
    if isinstance(groove, dict):                             # (US-79) an FM-1 groove names its own
        return BASS_FAM.index(groove["bass"]) if groove.get("fm1") else bass_family(groove["id"])
    return {"groove.house": 4, "groove.techno": 4, "groove.trap": 0, "groove.lofi_swing": 0, "groove.boom_bap": 2,
            "groove.jazz_ride": 3, "groove.funk_16": 5, "groove.one_drop": 5, "groove.afrobeats": 5,
            "groove.bossa": 6}.get(groove, 1)


def chord_family(groove):
    """Family::default_for a role other than pad and drone"""
    if isinstance(groove, dict):                             # (US-79) an FM-1 groove names its own
        return CHORD_FAM.index(groove["chords"]) if groove.get("fm1") else chord_family(groove["id"])
    if groove in ("groove.house", "groove.techno", "groove.one_drop"):
        return 1
    if groove in ("groove.funk_16", "groove.jazz_ride", "groove.bossa", "groove.afrobeats"):
        return 3
    if groove == "groove.rock_8":
        return 2
    if groove in ("groove.lofi_swing", "groove.boom_bap"):
        return 4
    return 0


def parse_roman(sym):
    """harmony.rs parse_roman for the symbols the knowledge base uses: (degree, accidental, upper, intervals)"""
    acc, rest = 0, sym
    while rest and rest[0] in "b#":
        acc += -1 if rest[0] == "b" else 1
        rest = rest[1:]
    n = 0
    while n < len(rest) and rest[n] in "IViv":
        n += 1
    num, suf = rest[:n], rest[n:]
    upper = num.isupper()
    degree = ["I", "II", "III", "IV", "V", "VI", "VII"].index(num.upper())
    third, fifth, seventh, added = (4, 7, None, []) if upper else (3, 7, None, [])
    if suf.startswith("maj7"):
        seventh, suf = 11, suf[4:]
    elif suf.startswith("7"):
        seventh, suf = 10, suf[1:]
    elif suf.startswith("maj9"):                             # (US-79, the FM-1's progressions) + the major ninth
        seventh, added, suf = 11, [14], suf[4:]
    elif suf.startswith("9"):
        seventh, added, suf = 10, [14], suf[1:]
    assert suf == "" and "/" not in sym, sym
    iv = sorted([0, third, fifth] + ([seventh] if seventh is not None else []) + added)
    return degree, acc, iv


def piece_names(kb):
    names = []
    for g in kb["grooves"].values():
        if g.get("fm1"):                                     # (US-79: the FM-1's grooves play only these pieces)
            continue
        for p in g.get("patterns", []) + g.get("fills", []):
            for l in p["lanes"]:
                if l["piece"] not in names:
                    names.append(l["piece"])
    for i in kb["instruments"].values():
        for p in i.get("kit", []):
            if p["name"] not in names:
                names.append(p["name"])
    return names


def hits_word(hits):
    code = {".": 0, "X": 1, "x": 2, "g": 3}
    w = 0
    for i, c in enumerate(hits):
        w |= code[c] << (2 * i)
    return w


def cstr(s):
    return json.dumps(s)


def tables(kb):
    """kb: load_all()'s: text2midi's 12 styles, then the FM-1's (FM1_STYLES)"""
    import fm1c.sounds as snd
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */",
           "/* generated by tools/t2m_kb.py from text2midi's knowledge base (app/studio/engine/crates/t2m-core/data):",
           " * do not edit. gen.c reads it: the 12 styles the FM-1's STYLE knob offers, their grooves, progressions,",
           " * instruments and tonal systems, already looked up (US-65); (US-79) then the FM-1's own styles, grooves,",
           " * progressions and modes (tools/fm1_kb), after text2midi's. */",
           "#ifndef T2M_KB_H", "#define T2M_KB_H", "#include <stdint.h>", ""]
    pieces = piece_names(kb)
    grooves = [g for g in kb["grooves"].values() if not g.get("cycles")]
    gix = {g["id"]: i for i, g in enumerate(grooves)}
    insts = list(kb["instruments"].values())
    iix = {i["id"]: n for n, i in enumerate(insts)}
    systems = ["mode.major", "mode.minor", "mode.dorian"] + [k for k, v in kb["tonal"].items() if v.get("fm1")]
    progs = list(kb["progressions"].values())
    pix = {p["id"]: n for n, p in enumerate(progs)}
    for s in systems:
        assert not kb["tonal"][s].get("moves"), s           # every move legal: snap() and legal_move() are trivial
    out.append(f"#define T2M_NPIECE {len(pieces)}u")
    out.append("static const char *const T2M_PIECE[T2M_NPIECE] = {" + ", ".join(cstr(p) for p in pieces) + "};")
    out.append(f"enum {{ T2M_KICK = {pieces.index('kick')}, T2M_CRASH = {pieces.index('crash')} }};")
    # lanes, patterns, fills
    lanes, pats, fills = [], [], []
    gl = []
    for g in grooves:
        assert tuple(g.get("meter", (4, 4))) == (4, 4) and not g.get("cycles"), g["id"]
        for p in g.get("patterns", []) + g.get("fills", []):
            for l in p["lanes"]:
                assert len(l["hits"]) == g.get("steps", 16) and l["piece"] in pieces, (g["id"], l)
        p0, f0 = len(pats), len(fills)
        for p in g.get("patterns", []):
            pats.append((BAND.index(p["energy"]), len(lanes), len(p["lanes"])))
            lanes += p["lanes"]
        for f in g.get("fills", []):
            first = min(l["hits"].find(next(c for c in l["hits"] if c != ".")) for l in f["lanes"])
            fills.append((0 if f["size"] == "light" else 1, len(lanes), len(f["lanes"]), first))
            lanes += f["lanes"]
        gl.append((g, p0, f0))
    out.append(f"typedef struct {{ uint32_t hits; int16_t late; uint8_t piece; }} t2m_lane_t;")
    out.append("static const t2m_lane_t T2M_LANE[] = {")
    for l in lanes:
        assert len(l["hits"]) <= 16
        out.append(f"    {{0x{hits_word(l['hits']):08X}u, {l.get('late', 0)}, {pieces.index(l['piece'])}}},")
    out.append("};")
    out.append("typedef struct { uint16_t first; uint8_t band, n; } t2m_pat_t;")
    out.append("static const t2m_pat_t T2M_PAT[] = {" + ", ".join(f"{{{a}, {b}, {n}}}" for b, a, n in pats) + "};")
    out.append("typedef struct { uint16_t first; uint8_t heavy, n, step; } t2m_fill_t;   /* step: its first hit */")
    out.append("static const t2m_fill_t T2M_FILL[] = {" + ", ".join(f"{{{a}, {h}, {n}, {s}}}" for h, a, n, s in fills) + "};")
    out.append("typedef struct {\n    uint8_t steps, swing_steps, nswing, human, pat0, npat, fill0, nfill, bass, chords;\n"
               "    uint16_t swing_bpm[6], swing_ratio[6];\n    int16_t timing[16];\n    int8_t accent[16];\n} t2m_groove_t;")
    out.append("static const t2m_groove_t T2M_GROOVE[] = {")
    for g, p0, f0 in gl:
        sw = g.get("swing") or []
        assert len(sw) <= 6
        tim = g.get("timing") or [0] * 16
        acc = g.get("accent") or [0] * 16
        out.append(f"    {{{g.get('steps', 16)}, {g.get('swing_steps', 2)}, {len(sw)}, {g.get('human_ticks', 8)}, {p0}, "
                   f"{len(g.get('patterns', []))}, {f0}, {len(g.get('fills', []))}, {bass_family(g)}, {chord_family(g)},\n"
                   f"     {{{', '.join(str(p['bpm']) for p in sw) or 0}}}, {{{', '.join(str(p['ratio']) for p in sw) or 0}}},\n"
                   f"     {{{', '.join(map(str, tim))}}}, {{{', '.join(map(str, acc))}}}}},   /* {g['id']} */")
    out.append("};")
    # instruments
    out.append("typedef struct { const char *id; uint8_t low, high, kit, sound, role; uint8_t note[T2M_NPIECE]; } t2m_inst_t;")
    out.append("/* sound: the FM-1 sound fit.rs gives a part playing it (sounds.rs); role: its role in sounds.rs (role_hint) */")
    out.append("static const t2m_inst_t T2M_INST[] = {")
    for i in insts:
        kit = bool(i.get("kit"))
        notes = [0] * len(pieces)
        for p in i.get("kit", []):
            notes[pieces.index(p["name"])] = p["note"]
        name = "x – " + i["id"]
        s = snd.sound(name, None if kit else i["gm_program"], "drums" if kit else "lead")
        role = snd.INSTRUMENTS[i["id"]][1]
        out.append(f"    {{{cstr(i['id'])}, {i['low']}, {i['high']}, {int(kit)}, {255 if s is None else s}, "
                   f"{ROLES.index(role)}, {{{', '.join(map(str, notes))}}}}},")
    out.append("};")
    out.append(f"enum {{ T2M_FM6_FIRST = {snd.FM6_FIRST}, T2M_FM6_POOL = {snd.FM6_POOL} }};")
    out.append("static const uint8_t T2M_FM6_ALT[] = {" + ", ".join(map(str, snd.FM6_ALT)) + "};")
    # progressions
    chords = []
    out.append("typedef struct { int8_t degree, acc; uint8_t n; int8_t iv[6]; } t2m_chord_t;")
    out.append("typedef struct { uint8_t bpc, first, n; } t2m_prog_t;")
    pl = []
    for p in progs:
        pl.append((p["bars_per_chord"], len(chords), len(p["roman"])))
        chords += [parse_roman(r) for r in p["roman"]]
    out.append("static const t2m_chord_t T2M_CHORD[] = {" + ", ".join(
        f"{{{d}, {a}, {len(iv)}, {{{', '.join(map(str, iv))}}}}}" for d, a, iv in chords) + "};")
    out.append("static const t2m_prog_t T2M_PROG[] = {" + ", ".join(f"{{{b}, {a}, {n}}}" for b, a, n in pl) + "};")
    # systems
    out.append("typedef struct { uint8_t steps[7], sloop; } t2m_sys_t;")
    sl = []
    for s in systems:
        st = kb["tonal"][s]["steps"]
        mask = sum(1 << x for x in st)
        sl.append(f"{{{{{', '.join(map(str, st))}}}, {SLOOP_MASKS.index(mask)}}}")
    out.append("static const t2m_sys_t T2M_SYS[] = {" + ", ".join(sl) + "};   /* " + ", ".join(s.split(".")[1] for s in systems) + " */")
    # styles
    forms = []
    out.append("typedef struct { const char *id; uint64_t scale; uint8_t bars, band, stabs, comping, transition; uint16_t roles; } t2m_form_t;")
    out.append("/* scale: expression's 0.55 + 0.45 * energy, the f64's bits; stabs / comping: 1 + round(density * 3), 2 + round(density * 5);"
               " roles: the t2m roles that play (bit per role), 0 = every part */")
    sty = []
    for sid, screen in STYLES + FM1_STYLES:
        st = kb["styles"][sid]
        assert len(screen) <= 7 and len(st["form"]) <= 8, sid           # (gen.c G_MAXSEC; the screen's 7 letters)
        f0 = len(forms)
        for f in st["form"]:
            e, d = min(max(f["energy"], 0.0), 1.0), min(max(f["density"], 0.0), 1.0)
            scale = 0.55 + (1.0 - 0.55) * e
            bits = struct.unpack("<Q", struct.pack("<d", scale))[0]
            roles = sum(1 << T2M_ROLES.index(r) for r in f.get("roles", []))
            forms.append(f"    {{{cstr(f['id'])}, 0x{bits:016X}ull, {f['bars']}, {band_of(f['energy'])}, "
                         f"{1 + rust_round(d * 3.0)}, {2 + rust_round(d * 5.0)}, "
                         f"{TRANSITION.index(f.get('transition', 'none'))}, 0x{roles:03X}}},")
        pal = []
        for r in ROLES:
            inst, pattern, register = instrument_for(kb, st, r)
            t2m = T2M_ROLE.get(r, r)
            p = pattern.strip()
            fam = {"bass": BASS_FAM, "chords": CHORD_FAM, "pad": CHORD_FAM, "drone": CHORD_FAM, "arp": ARP_SHAPE}.get(t2m, [])
            for pre in ("bass.", "chords.", "arp."):
                p = p[len(pre):] if p.startswith(pre) else p
            p = "random" if p == "random_seeded" else p
            pal.append(f"{{{iix[inst]}, {fam.index(p) if p in fam else 255}, {REGISTER[register]}}}")
        sysm = [systems.index(system_for(kb, st, m)) for m in MOODS]
        prgm = [pix[progression_for(kb, st, m)] for m in MOODS]
        t = st["tempo"]
        sty.append(f"    {{{cstr(screen)}, {cstr(sid)}, {t['min']}, {t['max']}, {t['default']}, {gix[st['feel']]}, "
                   f"{LANG.index(st['harmonic_language'])}, {MOODS.index(mood_of(kb, st))}, {{{sysm[0]}, {sysm[1]}}}, "
                   f"{{{prgm[0]}, {prgm[1]}}}, {f0}, {len(st['form'])},\n     {{{', '.join(pal)}}}}},")
    out.append("static const t2m_form_t T2M_FORM[] = {")
    out += forms
    out.append("};")
    out.append("typedef struct { uint8_t inst, pattern; int8_t shift; } t2m_pal_t;   /* pattern: the family / shape, 255 = the default */")
    out.append("typedef struct {\n    const char *name, *id;\n    uint16_t tmin, tmax, tdef;\n    uint8_t groove, lang, mood, sys[2], prog[2], form0, nform;\n"
               "    t2m_pal_t pal[11];                 /* by COMPOSER role (piece.h ROLE_*) */\n} t2m_style_t;")
    out.append(f"#define T2M_NSTYLE {len(STYLES) + len(FM1_STYLES)}u")
    out.append(f"#define T2M_NSTYLE_T2M {len(STYLES)}u                   /* (US-79) text2midi's own: 0 .. 11; the FM-1's after */")
    out.append(f"#define T2M_NPROG_T2M {sum(1 for p in progs if not p.get('fm1'))}u                   /* text2midi's progressions: a brief's 1 .. 10 */")
    out.append("static const t2m_style_t T2M_STYLE[T2M_NSTYLE] = {")
    out += sty
    out.append("};")
    out.append("#endif")
    return "\n".join(out) + "\n"


if __name__ == "__main__" and len(sys.argv) > 1 and sys.argv[1] == "--brief":
    s, m, k, t, b = (int(x) for x in sys.argv[2:7])
    print(json.dumps(brief(load(), s, m, k, t, b, sys.argv[7].split(",")), indent=1))
elif __name__ == "__main__":
    sys.path.insert(0, str(APP / "tools"))
    text = tables(load_all())
    if "--check" in sys.argv:
        sys.exit(0 if OUT.exists() and OUT.read_text() == text else 1)
    OUT.write_text(text)
    print(f"{OUT.relative_to(APP)}: {len(text)} bytes")
