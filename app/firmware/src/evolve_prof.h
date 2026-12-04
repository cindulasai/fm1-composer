/* SPDX-License-Identifier: GPL-3.0-only */
/* evolve_prof.h (US-87): every sound's profile for EVOLVE's re-orchestration, by sound id. Written by
 * tools/gen_evolve_prof.py (do not edit): roles (EV_R_* bits), family (EV_F_*), brightness 0..7, attack 0 soft
 * 1 medium 2 hard, register 0 low 1 mid 2 high, loudness (dB, one note, tests/evolve_loud.c). 4 B a sound. */
#define EV_NPROF 204u
static const ev_prof_t EV_PROF[EV_NPROF] = {
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -30, "KIT", "STD KIT"),   /* 0 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -30, "KIT", "TIGHT KIT"),   /* 1 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -29, "KIT", "BOOM KIT"),   /* 2 */
    EVP( 36, EV_F_SYNTH, 7, 2, 1,  -25, "ANALOG", "SAW LEAD"),   /* 3 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -42, "ANALOG", "SOFT PAD"),   /* 4 */
    EVP(  1, EV_F_SYNTH, 5, 2, 0,  -28, "ANALOG", "SQR BASS"),   /* 5 */
    EVP( 10, EV_F_PAD, 2, 0, 1,  -33, "ANALOG", "PWM STR"),   /* 6 */
    EVP(  1, EV_F_SYNTH, 7, 2, 0,  -30, "ANALOG", "ACID"),   /* 7 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -29, "ANALOG", "SINE KEY"),   /* 8 */
    EVP( 36, EV_F_SYNTH, 7, 1, 1,  -23, "ANALOG", "RAVE"),   /* 9 */
    EVP(  1, EV_F_SYNTH, 3, 2, 0,  -21, "ANALOG", "SUB BASS"),   /* 10 */
    EVP( 52, EV_F_SYNTH, 6, 2, 1,  -30, "ANALOG", "PLUCK"),   /* 11 */
    EVP( 36, EV_F_BRASS, 5, 1, 1,  -26, "ANALOG", "BRASS"),   /* 12 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -31, "ANALOG", "WIND"),   /* 13 */
    EVP( 46, EV_F_STRINGS, 3, 0, 1,  -37, "ANALOG", "STRINGS"),   /* 14 */
    EVP( 36, EV_F_BRASS, 5, 2, 1,  -22, "PHASE", "BRASS"),   /* 15 */
    EVP( 14, EV_F_KEYS, 4, 2, 1,  -23, "PHASE", "ORGAN"),   /* 16 */
    EVP( 46, EV_F_STRINGS, 3, 1, 1,  -26, "PHASE", "STRING"),   /* 17 */
    EVP( 36, EV_F_SYNTH, 7, 2, 1,  -30, "PHASE", "RESO"),   /* 18 */
    EVP( 52, EV_F_MALLETS, 6, 2, 1,  -30, "PHASE", "BELL"),   /* 19 */
    EVP( 52, EV_F_SYNTH, 6, 1, 1,  -28, "PHASE", "WIRE"),   /* 20 */
    EVP(  1, EV_F_SYNTH, 5, 2, 0,  -29, "TRIO", "FAT BASS"),   /* 21 */
    EVP( 52, EV_F_SYNTH, 5, 2, 1,  -26, "TRIO", "ARP LEAD"),   /* 22 */
    EVP( 36, EV_F_SYNTH, 7, 2, 1,  -25, "TRIO", "SYNC LEAD"),   /* 23 */
    EVP( 52, EV_F_MALLETS, 6, 2, 1,  -33, "TRIO", "RING BELL"),   /* 24 */
    EVP( 42, EV_F_VOICE, 4, 0, 1,  -33, "TRIO", "CHIP CHOIR"),   /* 25 */
    EVP( 14, EV_F_KEYS, 4, 2, 1,  -27, "WHEEL", "FULL ORGAN"),   /* 26 */
    EVP( 14, EV_F_KEYS, 3, 2, 1,  -28, "WHEEL", "JAZZ PERC"),   /* 27 */
    EVP( 14, EV_F_KEYS, 3, 2, 1,  -27, "WHEEL", "GOSPEL"),   /* 28 */
    EVP( 36, EV_F_BRASS, 1, 2, 1,  -26, "WHEEL", "SOFT FLUTE"),   /* 29 */
    EVP( 14, EV_F_KEYS, 5, 2, 1,  -25, "WHEEL", "ROCK DRIVE"),   /* 30 */
    EVP( 52, EV_F_SYNTH, 7, 2, 1,  -25, "LOFI", "PULSE LD"),   /* 31 */
    EVP(  1, EV_F_SYNTH, 5, 2, 0,  -30, "LOFI", "WAVE BASS"),   /* 32 */
    EVP( 52, EV_F_SYNTH, 7, 2, 1,  -24, "LOFI", "ARP 8BIT"),   /* 33 */
    EVP( 36, EV_F_SYNTH, 5, 2, 1,  -27, "LOFI", "WAVE LEAD"),   /* 34 */
    EVP( 52, EV_F_SYNTH, 5, 2, 1,  -28, "LOFI", "STEP LEAD"),   /* 35 */
    EVP(  0, EV_F_FX, 1, 0, 1,  -46, "NOISE", "WIND"),   /* 36 */
    EVP(  0, EV_F_FX, 3, 1, 1,  -31, "NOISE", "RAIN"),   /* 37 */
    EVP(  0, EV_F_FX, 3, 2, 1,  -32, "NOISE", "ARCADE"),   /* 38 */
    EVP(  0, EV_F_FX, 3, 2, 1,  -33, "NOISE", "METAL"),   /* 39 */
    EVP(192, EV_F_DRUMS, 2, 2, 1,  -24, "KIT", "808"),   /* 40 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -25, "KIT", "909"),   /* 41 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -27, "KIT", "606"),   /* 42 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -26, "KIT", "80S"),   /* 43 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -27, "KIT", "VINTAGE"),   /* 44 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -24, "KIT", "TRAP"),   /* 45 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -25, "KIT", "DRILL"),   /* 46 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -25, "KIT", "BOOMBAP"),   /* 47 */
    EVP(192, EV_F_DRUMS, 2, 2, 1,  -25, "KIT", "LO-FI"),   /* 48 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -24, "KIT", "PHONK"),   /* 49 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -25, "KIT", "HOUSE"),   /* 50 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -25, "KIT", "D.HOUSE"),   /* 51 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -24, "KIT", "TECHNO"),   /* 52 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -27, "KIT", "MINIMAL"),   /* 53 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -25, "KIT", "ELECTRO"),   /* 54 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -25, "KIT", "DISCO"),   /* 55 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -26, "KIT", "GARAGE"),   /* 56 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -26, "KIT", "JUNGLE"),   /* 57 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -24, "KIT", "DUBSTEP"),   /* 58 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -24, "KIT", "DEMBOW"),   /* 59 */
    EVP(192, EV_F_DRUMS, 4, 2, 1,  -26, "KIT", "AMAPIANO"),   /* 60 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -26, "KIT", "AFRO"),   /* 61 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -27, "KIT", "LATIN"),   /* 62 */
    EVP(192, EV_F_DRUMS, 3, 2, 1,  -24, "KIT", "TRIBAL"),   /* 63 */
    EVP(192, EV_F_DRUMS, 5, 2, 1,  -26, "KIT", "SYNTHWV"),   /* 64 */
    EVP(192, EV_F_DRUMS, 7, 2, 1,  -29, "KIT", "CHIP"),   /* 65 */
    EVP(192, EV_F_DRUMS, 7, 2, 1,  -27, "KIT", "ARCADE"),   /* 66 */
    EVP(192, EV_F_DRUMS, 6, 2, 1,  -28, "KIT", "GLITCH"),   /* 67 */
    EVP(192, EV_F_DRUMS, 6, 2, 1,  -25, "KIT", "INDUSTR"),   /* 68 */
    EVP(192, EV_F_DRUMS, 6, 2, 1,  -25, "KIT", "HYPER"),   /* 69 */
    EVP(192, EV_F_DRUMS, 1, 2, 1,  -25, "KIT", "AMBIENT"),   /* 70 */
    EVP(192, EV_F_DRUMS, 2, 2, 1,  -28, "KIT", "JAZZ"),   /* 71 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -25, "FM6", "TINE EP"),   /* 72 */
    EVP( 52, EV_F_MALLETS, 6, 2, 1,  -33, "FM6", "GLASS BELL"),   /* 73 */
    EVP(  1, EV_F_SYNTH, 3, 2, 0,  -32, "FM6", "ROUND BASS"),   /* 74 */
    EVP( 38, EV_F_BRASS, 5, 2, 1,  -30, "FM6", "BRASS SECT"),   /* 75 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -32, "FM6", "SOFT PAD"),   /* 76 */
    EVP( 52, EV_F_MALLETS, 3, 2, 1,  -39, "FM6", "WOOD BARS"),   /* 77 */
    EVP( 14, EV_F_KEYS, 3, 2, 1,  -29, "FM6", "DRAWBARS"),   /* 78 */
    EVP( 54, EV_F_STRINGS, 2, 2, 1,  -36, "FM6", "NYLON PICK"),   /* 79 */
    EVP( 52, EV_F_MALLETS, 6, 2, 2,  -26, "PHYS", "BELL TREE"),   /* 80 */
    EVP( 52, EV_F_MALLETS, 5, 2, 1,  -39, "PHYS", "MODAL BAR"),   /* 81 */
    EVP( 54, EV_F_STRINGS, 4, 2, 1,  -35, "PHYS", "STR PLUCK"),   /* 82 */
    EVP( 52, EV_F_MALLETS, 5, 0, 1,  -40, "PHYS", "BOWED MTL"),   /* 83 */
    EVP( 52, EV_F_MALLETS, 5, 2, 1,  -33, "PHYS", "THUMB PNO"),   /* 84 */
    EVP( 64, EV_F_FX, 3, 2, 1,  -31, "PHYS", "HAND DRUM"),   /* 85 */
    EVP( 64, EV_F_FX, 3, 2, 1,  -32, "PHYS", "MEMB TOMS"),   /* 86 */
    EVP( 54, EV_F_STRINGS, 5, 2, 1,  -23, "PHYS", "SITAR"),   /* 87 */
    EVP( 54, EV_F_STRINGS, 2, 2, 1,  -25, "PHYS", "PHYS HARP"),   /* 88 */
    EVP( 54, EV_F_STRINGS, 2, 2, 1,  -36, "PHYS", "NYLON GTR"),   /* 89 */
    EVP( 54, EV_F_STRINGS, 5, 2, 1,  -32, "PHYS", "STEEL GTR"),   /* 90 */
    EVP( 54, EV_F_STRINGS, 1, 2, 1,  -39, "PHYS", "MUTED GTR"),   /* 91 */
    EVP(  1, EV_F_STRINGS, 4, 2, 0,  -32, "PHYS", "PLUCK BASS"),   /* 92 */
    EVP( 54, EV_F_STRINGS, 3, 2, 1,  -34, "PHYS", "KOTO"),   /* 93 */
    EVP( 54, EV_F_STRINGS, 5, 2, 1,  -38, "PHYS", "BANJO"),   /* 94 */
    EVP( 46, EV_F_STRINGS, 1, 0, 0,  -40, "PHYS", "CELLO BOW"),   /* 95 */
    EVP(  8, EV_F_STRINGS, 3, 2, 0,  -24, "PHYS", "TANPURA"),   /* 96 */
    EVP( 52, EV_F_MALLETS, 5, 2, 2,  -24, "PHYS", "CHIMES"),   /* 97 */
    EVP( 52, EV_F_MALLETS, 6, 2, 0,  -28, "PHYS", "BIG BELL"),   /* 98 */
    EVP( 54, EV_F_MALLETS, 5, 2, 1,  -29, "PHYS", "VIBRA BAR"),   /* 99 */
    EVP( 10, EV_F_PAD, 3, 0, 1,  -47, "PHYS", "GLASS BOWL"),   /* 100 */
    EVP( 52, EV_F_MALLETS, 7, 2, 1,  -27, "PHYS", "STEEL PAN"),   /* 101 */
    EVP( 64, EV_F_FX, 1, 2, 1,  -40, "PHYS", "WOOD BLOCK"),   /* 102 */
    EVP( 64, EV_F_FX, 3, 2, 1,  -29, "PHYS", "TABLA"),   /* 103 */
    EVP( 64, EV_F_FX, 3, 2, 1,  -30, "PHYS", "CONGA"),   /* 104 */
    EVP( 64, EV_F_FX, 3, 2, 0,  -24, "PHYS", "TIMPANI"),   /* 105 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -28, "DIGITAL", "RHODES"),   /* 106 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -31, "DIGITAL", "DX RHODES"),   /* 107 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -31, "DIGITAL", "WURLI"),   /* 108 */
    EVP( 54, EV_F_EKEYS, 5, 2, 1,  -31, "DIGITAL", "CLAV"),   /* 109 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -31, "DIGITAL", "M1 PIANO"),   /* 110 */
    EVP( 54, EV_F_EKEYS, 3, 2, 1,  -30, "DIGITAL", "AFRO KEYS"),   /* 111 */
    EVP( 52, EV_F_MALLETS, 6, 2, 2,  -31, "DIGITAL", "TRAP BELL"),   /* 112 */
    EVP( 52, EV_F_MALLETS, 5, 2, 2,  -30, "DIGITAL", "MUSIC BOX"),   /* 113 */
    EVP( 54, EV_F_MALLETS, 5, 2, 1,  -33, "DIGITAL", "MARIMBA"),   /* 114 */
    EVP( 52, EV_F_MALLETS, 5, 2, 2,  -31, "DIGITAL", "KALIMBA"),   /* 115 */
    EVP( 52, EV_F_MALLETS, 6, 2, 2,  -31, "DIGITAL", "PLUGG BELL"),   /* 116 */
    EVP( 10, EV_F_PAD, 2, 0, 1,  -33, "DIGITAL", "GLASS PAD"),   /* 117 */
    EVP(  1, EV_F_SYNTH, 5, 2, 0,  -28, "DIGITAL", "FM BASS"),   /* 118 */
    EVP( 52, EV_F_MALLETS, 7, 2, 1,  -32, "DIGITAL", "STEEL DRUM"),   /* 119 */
    EVP( 52, EV_F_MALLETS, 7, 2, 2,  -29, "DIGITAL", "GLOCKEN"),   /* 120 */
    EVP( 52, EV_F_MALLETS, 7, 2, 2,  -28, "DIGITAL", "CELESTA"),   /* 121 */
    EVP( 52, EV_F_MALLETS, 7, 2, 2,  -34, "DIGITAL", "XYLOPHONE"),   /* 122 */
    EVP( 54, EV_F_STRINGS, 2, 2, 1,  -28, "DIGITAL", "HARP"),   /* 123 */
    EVP(  1, EV_F_STRINGS, 3, 2, 0,  -28, "DIGITAL", "BASS GTR"),   /* 124 */
    EVP( 52, EV_F_MALLETS, 6, 2, 1,  -29, "DIGITAL", "TUBE BELL"),   /* 125 */
    EVP( 52, EV_F_SYNTH, 6, 2, 1,  -32, "DIGITAL", "FM PLUCK"),   /* 126 */
    EVP( 54, EV_F_KEYS, 3, 2, 1,  -30, "DIGITAL", "FM GRAND"),   /* 127 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -36, "VOICE", "CHOIR AAH"),   /* 128 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -36, "VOICE", "SOUL OOH"),   /* 129 */
    EVP( 36, EV_F_VOICE, 4, 1, 1,  -21, "VOICE", "TALKBOX"),   /* 130 */
    EVP(  1, EV_F_SYNTH, 5, 2, 0,  -30, "VOICE", "WOW BASS"),   /* 131 */
    EVP( 36, EV_F_BRASS, 4, 2, 1,  -26, "VOICE", "HARMONICA"),   /* 132 */
    EVP( 36, EV_F_VOICE, 5, 1, 1,  -21, "VOICE", "ROBOT"),   /* 133 */
    EVP( 42, EV_F_VOICE, 3, 0, 1,  -34, "VOICE", "VOX PAD"),   /* 134 */
    EVP( 54, EV_F_KEYS, 3, 2, 1,  -28, "SAMPLE", "PIANO"),   /* 135 */
    EVP( 46, EV_F_STRINGS, 3, 1, 1,  -25, "SAMPLE", "STRINGS"),   /* 136 */
    EVP( 38, EV_F_BRASS, 4, 2, 1,  -24, "SAMPLE", "HORNS"),   /* 137 */
    EVP( 46, EV_F_STRINGS, 3, 1, 1,  -29, "ANALOG", "SILK STR"),   /* 138 */
    EVP( 10, EV_F_PAD, 1, 0, 1,  -40, "ANALOG", "SUNSET PAD"),   /* 139 */
    EVP( 46, EV_F_STRINGS, 1, 0, 0,  -53, "ANALOG", "DARK STRS"),   /* 140 */
    EVP( 36, EV_F_BRASS, 3, 0, 1,  -32, "ANALOG", "BONE FLUTE"),   /* 141 */
    EVP( 36, EV_F_BRASS, 7, 0, 1,  -29, "ANALOG", "HERO BRASS"),   /* 142 */
    EVP( 36, EV_F_BRASS, 4, 0, 0,  -42, "ANALOG", "WAR HORN"),   /* 143 */
    EVP( 36, EV_F_BRASS, 4, 1, 1,  -28, "ANALOG", "PAN PIPE"),   /* 144 */
    EVP( 54, EV_F_EKEYS, 1, 2, 1,  -29, "PHASE", "SOFT KEYS"),   /* 145 */
    EVP( 52, EV_F_SYNTH, 5, 2, 2,  -29, "PHASE", "NEUTRINO"),   /* 146 */
    EVP( 52, EV_F_MALLETS, 4, 2, 2,  -28, "PHASE", "LULLABY"),   /* 147 */
    EVP( 52, EV_F_SYNTH, 7, 2, 1,  -31, "TRIO", "NEON ARP"),   /* 148 */
    EVP( 52, EV_F_SYNTH, 7, 2, 1,  -32, "TRIO", "COLLIDER"),   /* 149 */
    EVP( 52, EV_F_SYNTH, 6, 2, 1,  -30, "TRIO", "DEW PLUCK"),   /* 150 */
    EVP( 14, EV_F_KEYS, 3, 1, 1,  -31, "WHEEL", "CATHEDRAL"),   /* 151 */
    EVP( 36, EV_F_BRASS, 4, 1, 1,  -26, "WHEEL", "CLARINET"),   /* 152 */
    EVP( 52, EV_F_SYNTH, 5, 2, 2,  -33, "LOFI", "PHOTON"),   /* 153 */
    EVP( 52, EV_F_SYNTH, 7, 2, 2,  -32, "LOFI", "CHIP BELL"),   /* 154 */
    EVP(  0, EV_F_FX, 1, 0, 1,  -45, "NOISE", "OCEAN"),   /* 155 */
    EVP( 52, EV_F_MALLETS, 7, 2, 0,  -33, "FM6", "GRAVE BELL"),   /* 156 */
    EVP( 52, EV_F_SYNTH, 7, 2, 1,  -33, "FM6", "ISOTOPE"),   /* 157 */
    EVP( 54, EV_F_EKEYS, 1, 2, 1,  -25, "FM6", "VELVET EP"),   /* 158 */
    EVP( 52, EV_F_MALLETS, 6, 2, 2,  -39, "FM6", "SNOW BELL"),   /* 159 */
    EVP( 54, EV_F_KEYS, 4, 2, 1,  -34, "PHYS", "HARPSICHRD"),   /* 160 */
    EVP(  1, EV_F_STRINGS, 1, 2, 0,  -32, "PHYS", "UPRIGHT"),   /* 161 */
    EVP( 52, EV_F_MALLETS, 5, 2, 2,  -25, "PHYS", "TINE BOX"),   /* 162 */
    EVP( 54, EV_F_KEYS, 1, 2, 1,  -37, "PHYS", "FELT PNO"),   /* 163 */
    EVP( 52, EV_F_MALLETS, 5, 2, 1,  -29, "PHYS", "MBIRA"),   /* 164 */
    EVP( 10, EV_F_PAD, 2, 0, 1,  -31, "PHYS", "GLASS HARP"),   /* 165 */
    EVP( 36, EV_F_VOICE, 4, 1, 1,  -24, "VOICE", "VOX LEAD"),   /* 166 */
    EVP( 42, EV_F_VOICE, 1, 0, 1,  -28, "VOICE", "WHISPER"),   /* 167 */
    EVP( 42, EV_F_VOICE, 1, 0, 1,  -40, "VOICE", "CRYPT CHR"),   /* 168 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -23, "VOICE", "MONK CHANT"),   /* 169 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -38, "VOICE", "DREAM CHR"),   /* 170 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -31, "VOICE", "OOH PAD"),   /* 171 */
    EVP( 42, EV_F_VOICE, 3, 1, 1,  -21, "VOICE", "CHANT"),   /* 172 */
    EVP( 36, EV_F_VOICE, 4, 1, 1,  -25, "VOICE", "TALK WAH"),   /* 173 */
    EVP( 42, EV_F_VOICE, 0, 0, 1,  -39, "VOICE", "WARM CHOIR"),   /* 174 */
    EVP( 54, EV_F_MALLETS, 5, 2, 1,  -33, "SAMPLE", "VIBES"),   /* 175 */
    EVP( 36, EV_F_BRASS, 3, 1, 1,  -26, "SAMPLE", "FLUTE"),   /* 176 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -41, "GRAIN", "CLOUD PAD"),   /* 177 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -33, "GRAIN", "FROZEN"),   /* 178 */
    EVP( 10, EV_F_PAD, 3, 0, 1,  -28, "GRAIN", "SHIMMER"),   /* 179 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -39, "GRAIN", "PIANO HAZE"),   /* 180 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -38, "GRAIN", "VIBE HAZE"),   /* 181 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -31, "GRAIN", "FLUTE DUST"),   /* 182 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -38, "GRAIN", "STR CLOUD"),   /* 183 */
    EVP( 10, EV_F_PAD, 0, 0, 1,  -39, "GRAIN", "HORN CLOUD"),   /* 184 */
    EVP( 10, EV_F_PAD, 3, 0, 1,  -36, "GRAIN", "BELL BLOOM"),   /* 185 */
    EVP( 10, EV_F_PAD, 0, 0, 0,  -45, "GRAIN", "LOW FLUTES"),   /* 186 */
    EVP( 36, EV_F_VOICE, 4, 1, 1,  -21, "VOICE", "SINGER EN"),   /* 187 */
    EVP( 36, EV_F_VOICE, 3, 1, 1,  -27, "VOICE", "SCAT EN"),   /* 188 */
    EVP( 36, EV_F_VOICE, 3, 1, 1,  -24, "VOICE", "UTA JA"),   /* 189 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -30, "VOICE", "WORD CHOIR"),   /* 190 */
    EVP( 42, EV_F_VOICE, 2, 0, 1,  -36, "VOICE", "OOH AH"),   /* 191 */
    EVP(  0, EV_F_PAD, 2, 0, 0,  -26, "ANALOG", "RAW DRONE"),   /* 192 */
    EVP(  0, EV_F_PAD, 0, 0, 0,  -24, "ANALOG", "SUB DRONE"),   /* 193 */
    EVP(  0, EV_F_PAD, 2, 0, 0,  -25, "ANALOG", "DIRT DRONE"),   /* 194 */
    EVP(  0, EV_F_PAD, 0, 0, 0,  -30, "ANALOG", "DARK DRONE"),   /* 195 */
    EVP(  0, EV_F_PAD, 2, 0, 0,  -27, "ANALOG", "PWM DRONE"),   /* 196 */
    EVP(  0, EV_F_PAD, 4, 0, 0,  -24, "ANALOG", "SYNC FIFTH"),   /* 197 */
    EVP(  0, EV_F_PAD, 4, 0, 0,  -24, "ANALOG", "SYNC OCT"),   /* 198 */
    EVP(  0, EV_F_PAD, 2, 0, 0,  -25, "ANALOG", "RUMBLE"),   /* 199 */
    EVP(  0, EV_F_PAD, 2, 0, 0,  -24, "ANALOG", "BUZZ DRONE"),   /* 200 */
    EVP(  0, EV_F_PAD, 0, 0, 0,  -33, "ANALOG", "WIND DRONE"),   /* 201 */
    EVP(  0, EV_F_PAD, 4, 0, 0,  -25, "ANALOG", "RESO DRONE"),   /* 202 */
    EVP(  0, EV_F_PAD, 2, 0, 0,  -25, "ANALOG", "TRI DRONE"),   /* 203 */
};
