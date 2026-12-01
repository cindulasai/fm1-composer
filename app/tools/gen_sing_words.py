#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
# Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
"""COMPOSER (US-80): the singing voices' words as constant tables (engines/eng_sing.c reads them).
  assets/sing/lyrics.txt     the lyrics: a name, a language (ES EN JA), the words
  assets/sing/en_words.txt   the English words of those lyrics with their CMU Pronouncing Dictionary phonemes (BSD-2)
English is read through the dictionary only (every English lyric word must be there); Spanish and Japanese by rules,
on the device (eng_sing.c, JIANT's sing.c readers). The phoneme list and en_phones (ARPAbet -> the codes, syllables by
maximal onset) are JIANT's tools/gen_lyrics.py @ 99faf54, unchanged; the Huffman packing and the lyric generator's
banks are not used (a few dozen words: a plain table).
  tools/gen_sing_words.py OUT.h"""
import re
import sys
from pathlib import Path

SING = Path(__file__).resolve().parent.parent / "assets" / "sing"

# ---- JIANT tools/gen_lyrics.py @ 99faf54: PHONEMES .. en_phones, unchanged ----
PHONEMES = [
    ("SIL", "_"),
    ("A", "a"), ("E", "e"), ("I", "i"), ("O", "o"), ("U", "u"), ("UJ", "u"),            # ES / JA (UJ: Japanese u)
    ("IH", "ih"), ("EH", "eh"), ("AE", "ae"), ("AA", "aa"), ("AO", "ao"), ("UH", "uh"), ("AH", "ah"),
    ("ER", "er"), ("AX", "ax"),                                                           # EN
    ("Y", "y"), ("W", "w"),
    ("L", "l"), ("RT", "r"), ("RR", "rr"), ("RA", "r"),                                   # tap, trill, EN approximant
    ("M", "m"), ("N", "n"), ("NY", "ny"), ("NG", "ng"), ("NM", "N"),                      # NM: Japanese moraic n
    ("P", "p"), ("T", "t"), ("K", "k"), ("B", "b"), ("D", "d"), ("G", "g"),
    ("F", "f"), ("S", "s"), ("SH", "sh"), ("H", "h"), ("X", "x"), ("TH", "th"), ("V", "v"), ("Z", "z"),
    ("ZH", "zh"), ("DH", "dh"),
    ("CH", "ch"), ("TS", "ts"), ("J", "j"),
]
PH = {c: i for i, (c, _) in enumerate(PHONEMES)}
VOWELS = {PH[c] for c in ("A", "E", "I", "O", "U", "UJ", "IH", "EH", "AE", "AA", "AO", "UH", "AH", "ER", "AX")}
assert len(PHONEMES) < 64

ARPA = {"AA": ["AA"], "AE": ["AE"], "AO": ["AO"], "EH": ["EH"], "ER": ["ER"], "IH": ["IH"], "IY": ["I"], "UH": ["UH"],
        "UW": ["U"], "AW": ["AA", "UH"], "AY": ["AA", "IH"], "EY": ["E", "IH"], "OW": ["O", "UH"], "OY": ["AO", "IH"],
        "AH": ["AH"], "B": ["B"], "CH": ["CH"], "D": ["D"], "DH": ["DH"], "F": ["F"], "G": ["G"], "HH": ["H"], "JH": ["J"], "K": ["K"],
        "L": ["L"], "M": ["M"], "N": ["N"], "NG": ["NG"], "P": ["P"], "R": ["RA"], "S": ["S"], "SH": ["SH"], "T": ["T"],
        "TH": ["TH"], "V": ["V"], "W": ["W"], "Y": ["Y"], "Z": ["Z"], "ZH": ["ZH"]}
EN_ONSET2 = {("P", "L"), ("B", "L"), ("K", "L"), ("G", "L"), ("F", "L"), ("S", "L"), ("P", "RA"), ("B", "RA"),
             ("T", "RA"), ("D", "RA"), ("K", "RA"), ("G", "RA"), ("F", "RA"), ("TH", "RA"), ("SH", "RA"), ("S", "P"),
             ("S", "T"), ("S", "K"), ("S", "M"), ("S", "N"), ("S", "W"), ("T", "W"), ("K", "W"), ("D", "W"), ("G", "W"),
             ("P", "Y"), ("B", "Y"), ("K", "Y"), ("G", "Y"), ("F", "Y"), ("H", "Y"), ("M", "Y"), ("V", "Y"), ("S", "F")}
EN_ONSET3 = {("S", "P", "L"), ("S", "P", "RA"), ("S", "T", "RA"), ("S", "K", "RA"), ("S", "K", "W"), ("S", "K", "Y"),
             ("S", "P", "Y")}


def en_phones(arpa):
    """CMU phones -> [(code, syllable start)]: a syllable a vowel, consonants between two by the longest legal onset
    (maximal onset); a diphthong's second part stays in its syllable (an offglide)"""
    seq = []                                         # (code name, 1 = a syllable's vowel)
    for a in arpa:
        base = re.sub(r"\d", "", a)
        parts = ARPA[base]
        if base == "AH":
            parts = ["AX"] if a.endswith("0") else ["AH"]
        for j, c in enumerate(parts):
            seq.append((c, PH[c] in VOWELS and j == 0))
    nuc = [i for i, (c, v) in enumerate(seq) if v]
    starts = {0}
    for a, b in zip(nuc, nuc[1:]):
        cons = [i for i in range(a + 1, b) if PH[seq[i][0]] not in VOWELS]
        if not cons:
            starts.add(b)
            continue
        names = tuple(seq[i][0] for i in cons)
        k = len(names)
        if k >= 3 and names[-3:] in EN_ONSET3:
            starts.add(cons[-3])
        elif k >= 2 and names[-2:] in EN_ONSET2:
            starts.add(cons[-2])
        else:
            starts.add(cons[-1])
    if not nuc:
        return [], 0
    return [(PH[c], i in starts) for i, (c, _) in enumerate(seq)], len(nuc)
# ---- end of JIANT's code ----

LANGS = {"ES": 1, "EN": 2, "JA": 3}                  # eng_sing.c LG_ES LG_EN LG_JA (JIANT sing.c's)
SYB = 0x40                                           # a phoneme byte: the first of a syllable
LYR_LEN = 128                                        # eng_sing.c: a lyric's characters, at most (and the 0)
PH_MAX = 12                                          # eng_sing.c SING_EN_PHMAX: an English word's phonemes, at most


def lyrics():
    out = []
    for ln in (SING / "lyrics.txt").read_text().splitlines():
        if not ln.strip() or ln.startswith("#"):
            continue
        head, words = ln.split(":", 1)
        name, lang = head.split()
        words = " ".join(words.split())
        assert lang in LANGS and re.fullmatch(r"[a-z' -]+", words) and len(words) < LYR_LEN and len(name) <= 5, ln
        out.append((name, lang, words))
    return out


def en_words():
    d = {}
    for ln in (SING / "en_words.txt").read_text().splitlines():
        if ln and not ln.startswith("#"):
            w, *ph = ln.split()
            d[w] = ph
    return d


def main(out_path):
    lys, d = lyrics(), en_words()
    need = sorted({w for _, lang, t in lys if lang == "EN" for w in t.split() if w != "-"})
    missing = [w for w in need if w not in d]
    assert not missing, f"English lyric words not in en_words.txt: {missing}"
    assert sorted(d) == need, f"en_words.txt has words no lyric sings: {sorted(set(d) - set(need))}"
    rows = []
    for w in need:
        ph, ns = en_phones(d[w])
        assert ns and len(ph) <= PH_MAX, w
        rows.append((w, [c | (SYB if s else 0) for c, s in ph]))
    o = ["/* generated by tools/gen_sing_words.py from assets/sing/lyrics.txt and assets/sing/en_words.txt: do not edit.",
         " * The English words: a subset of the CMU Pronouncing Dictionary (BSD-2-Clause, assets/sing/CMUdict-LICENSE.txt) */",
         f"#define SING_NLYR {len(lys)}u",
         f"#define SING_LYR_LEN {LYR_LEN}u",
         "static const char *const SING_LYR_NAME[SING_NLYR + 1u] = {" + ", ".join(f'"{n}"' for n, _, _ in lys) + ", 0};",
         "static const uint8_t SING_LYR_LANG[SING_NLYR] = {" + ", ".join(str(LANGS[g]) for _, g, _ in lys) + "};",
         "static const char *const SING_LYR_TXT[SING_NLYR] = {"]
    o += [f'    "{t}",' for _, _, t in lys]
    o += ["};",
          f"#define SING_EN_N {len(rows)}u",
          f"#define SING_EN_PHMAX {PH_MAX}u",
          "typedef struct { const char *w; uint8_t n; uint8_t ph[SING_EN_PHMAX]; } sing_en_t;",
          "static const sing_en_t SING_EN[SING_EN_N] = {   /* sorted; a phoneme byte: 0x40 the first of a syllable | code */"]
    o += [f'    {{"{w}", {len(p)}, {{' + ", ".join(f"0x{b:02x}" for b in p) + "}}," for w, p in rows]
    o += ["};", ""]
    Path(out_path).write_text("\n".join(o))


if __name__ == "__main__":
    main(sys.argv[1])
