/* SPDX-License-Identifier: GPL-3.0-only */
/* feel.c (US-74, decision 101): a song composed on the FM-1 gets each part's sound from its style's palette and a
 * human feel, after gen.c made it (gen.c's piece stays text2midi's, byte for byte: only what is done here differs).
 *   feel_sounds: per style, 2..4 sounds per role (FEEL_PAL); each part picks one with the song's seed, no two
 *     pitched parts on one sound, LEAD and CHORDS in different categories (synth.c CAT_*), kits only from kits.
 *   feel_groove: each note's onset moves by a few ticks (at most 8 ms, or one tick when a tick is longer; a drum note
 *     on a beat never), its velocity by -8..+8 with accents on the beats (1..127); drawn from the seed, the part
 *     (role + source channel) and the note's tick: the same song, the same feel. Never before 0, never at or past
 *     the loop end, never before the part's previous note (time order kept), a note's end never later than it was
 *     (no new overlap, nothing over the loop end), at least 1 tick long.
 * Pure: the piece's bytes and const tables only (no synth.c), so tests/gen_host.c makes the same piece. RAM 0. */
#include <stdint.h>
#include "piece.h"

enum { FK_KEYS, FK_PADS, FK_BASS, FK_LEADS, FK_BELLS, FK_STRINGS, FK_VOICES, FK_DRONES, FK_FX, FK_DRUMS };   /* = synth.c CAT_* */
enum { FS_LEAD, FS_COUNTER, FS_CHORDS, FS_PAD, FS_BASS, FS_ARP, FS_KIT, FS_N };                   /* palette slots */
#define FEEL_PER 4u
#define FEEL_NONE 255u
#ifdef FEEL_NAMES                               /* (tests: each id with the engine and preset it must be) */
typedef struct { uint8_t id, cat; const char *e, *p; } feel_snd_t;
#define FSND(id, c, e, p) {id, c, e, p}
#else
typedef struct { uint8_t id, cat; } feel_snd_t;
#define FSND(id, c, e, p) {id, c}
#endif
#define FL___ {FEEL_NONE, 0}
/* the sounds the palettes use (synth.c ids: fixed, a piece stores them) */
#define FL_SAW_LEAD    FSND(3, FK_LEADS, "ANALOG", "SAW LEAD")
#define FL_SOFT_PAD    FSND(4, FK_PADS, "ANALOG", "SOFT PAD")
#define FL_SQR_BASS    FSND(5, FK_BASS, "ANALOG", "SQR BASS")
#define FL_PWM_STR     FSND(6, FK_PADS, "ANALOG", "PWM STR")
#define FL_ACID        FSND(7, FK_BASS, "ANALOG", "ACID")
#define FL_SINE_KEY    FSND(8, FK_KEYS, "ANALOG", "SINE KEY")
#define FL_RAVE        FSND(9, FK_LEADS, "ANALOG", "RAVE")
#define FL_SUB_BASS    FSND(10, FK_BASS, "ANALOG", "SUB BASS")
#define FL_PLUCK       FSND(11, FK_BELLS, "ANALOG", "PLUCK")
#define FL_BRASS       FSND(12, FK_LEADS, "ANALOG", "BRASS")
#define FL_WIND        FSND(13, FK_PADS, "ANALOG", "WIND")
#define FL_STRINGS_A   FSND(14, FK_STRINGS, "ANALOG", "STRINGS")
#define FL_ORGAN       FSND(16, FK_KEYS, "PHASE", "ORGAN")
#define FL_RESO        FSND(18, FK_LEADS, "PHASE", "RESO")
#define FL_WIRE        FSND(20, FK_BELLS, "PHASE", "WIRE")
#define FL_FAT_BASS    FSND(21, FK_BASS, "TRIO", "FAT BASS")
#define FL_ARP_LEAD    FSND(22, FK_LEADS, "TRIO", "ARP LEAD")
#define FL_SYNC_LEAD   FSND(23, FK_LEADS, "TRIO", "SYNC LEAD")
#define FL_FULL_ORGAN  FSND(26, FK_KEYS, "WHEEL", "FULL ORGAN")
#define FL_JAZZ_PERC   FSND(27, FK_KEYS, "WHEEL", "JAZZ PERC")
#define FL_GOSPEL      FSND(28, FK_KEYS, "WHEEL", "GOSPEL")
#define FL_SOFT_FLUTE  FSND(29, FK_LEADS, "WHEEL", "SOFT FLUTE")
#define FL_ROCK_DRIVE  FSND(30, FK_KEYS, "WHEEL", "ROCK DRIVE")
#define FL_PULSE_LD    FSND(31, FK_LEADS, "LOFI", "PULSE LD")
#define FL_WAVE_BASS   FSND(32, FK_BASS, "LOFI", "WAVE BASS")
#define FL_WAVE_LEAD   FSND(34, FK_LEADS, "LOFI", "WAVE LEAD")
#define FL_TINE_EP     FSND(72, FK_KEYS, "FM6", "TINE EP")
#define FL_ROUND_BASS  FSND(74, FK_BASS, "FM6", "ROUND BASS")
#define FL_BRASS_SECT  FSND(75, FK_STRINGS, "FM6", "BRASS SECT")
#define FL_NYLON_PICK  FSND(79, FK_STRINGS, "FM6", "NYLON PICK")
#define FL_CELLO_BOW   FSND(95, FK_STRINGS, "PHYS", "CELLO BOW")
#define FL_NYLON_GTR   FSND(89, FK_STRINGS, "PHYS", "NYLON GTR")
#define FL_STEEL_GTR   FSND(90, FK_STRINGS, "PHYS", "STEEL GTR")
#define FL_MUTED_GTR   FSND(91, FK_STRINGS, "PHYS", "MUTED GTR")
#define FL_PLUCK_BASS  FSND(92, FK_BASS, "PHYS", "PLUCK BASS")
#define FL_VIBRA_BAR   FSND(99, FK_BELLS, "PHYS", "VIBRA BAR")
#define FL_STEEL_PAN   FSND(101, FK_BELLS, "PHYS", "STEEL PAN")
#define FL_RHODES      FSND(106, FK_KEYS, "DIGITAL", "RHODES")
#define FL_DX_RHODES   FSND(107, FK_KEYS, "DIGITAL", "DX RHODES")
#define FL_WURLI       FSND(108, FK_KEYS, "DIGITAL", "WURLI")
#define FL_CLAV        FSND(109, FK_KEYS, "DIGITAL", "CLAV")
#define FL_M1_PIANO    FSND(110, FK_KEYS, "DIGITAL", "M1 PIANO")
#define FL_TRAP_BELL   FSND(112, FK_BELLS, "DIGITAL", "TRAP BELL")
#define FL_MUSIC_BOX   FSND(113, FK_BELLS, "DIGITAL", "MUSIC BOX")
#define FL_MARIMBA     FSND(114, FK_BELLS, "DIGITAL", "MARIMBA")
#define FL_KALIMBA     FSND(115, FK_BELLS, "DIGITAL", "KALIMBA")
#define FL_PLUGG_BELL  FSND(116, FK_BELLS, "DIGITAL", "PLUGG BELL")
#define FL_GLASS_PAD   FSND(117, FK_PADS, "DIGITAL", "GLASS PAD")
#define FL_FM_BASS     FSND(118, FK_BASS, "DIGITAL", "FM BASS")
#define FL_STEEL_DRUM  FSND(119, FK_BELLS, "DIGITAL", "STEEL DRUM")
#define FL_GLOCKEN     FSND(120, FK_BELLS, "DIGITAL", "GLOCKEN")
#define FL_CELESTA     FSND(121, FK_BELLS, "DIGITAL", "CELESTA")
#define FL_HARP        FSND(123, FK_STRINGS, "DIGITAL", "HARP")
#define FL_BASS_GTR    FSND(124, FK_BASS, "DIGITAL", "BASS GTR")
#define FL_FM_PLUCK    FSND(126, FK_BELLS, "DIGITAL", "FM PLUCK")
#define FL_FM_GRAND    FSND(127, FK_KEYS, "DIGITAL", "FM GRAND")
#define FL_CHOIR_AAH   FSND(128, FK_VOICES, "VOICE", "CHOIR AAH")
#define FL_SOUL_OOH    FSND(129, FK_VOICES, "VOICE", "SOUL OOH")
#define FL_TALKBOX     FSND(130, FK_VOICES, "VOICE", "TALKBOX")
#define FL_WOW_BASS    FSND(131, FK_BASS, "VOICE", "WOW BASS")
#define FL_HARMONICA   FSND(132, FK_LEADS, "VOICE", "HARMONICA")
#define FL_ROBOT       FSND(133, FK_VOICES, "VOICE", "ROBOT")
#define FL_VOX_PAD     FSND(134, FK_VOICES, "VOICE", "VOX PAD")
#define FL_PIANO       FSND(135, FK_KEYS, "SAMPLE", "PIANO")
#define FL_STRINGS_S   FSND(136, FK_STRINGS, "SAMPLE", "STRINGS")
#define FL_HORNS       FSND(137, FK_STRINGS, "SAMPLE", "HORNS")
#define FL_SILK_STR    FSND(138, FK_STRINGS, "ANALOG", "SILK STR")
#define FL_SUNSET_PAD  FSND(139, FK_PADS, "ANALOG", "SUNSET PAD")
#define FL_DARK_STRS   FSND(140, FK_STRINGS, "ANALOG", "DARK STRS")
#define FL_BONE_FLUTE  FSND(141, FK_LEADS, "ANALOG", "BONE FLUTE")
#define FL_HERO_BRASS  FSND(142, FK_LEADS, "ANALOG", "HERO BRASS")
#define FL_WAR_HORN    FSND(143, FK_LEADS, "ANALOG", "WAR HORN")
#define FL_PAN_PIPE    FSND(144, FK_LEADS, "ANALOG", "PAN PIPE")
#define FL_SOFT_KEYS   FSND(145, FK_KEYS, "PHASE", "SOFT KEYS")
#define FL_NEUTRINO    FSND(146, FK_BELLS, "PHASE", "NEUTRINO")
#define FL_LULLABY     FSND(147, FK_BELLS, "PHASE", "LULLABY")
#define FL_NEON_ARP    FSND(148, FK_BELLS, "TRIO", "NEON ARP")
#define FL_COLLIDER    FSND(149, FK_BELLS, "TRIO", "COLLIDER")
#define FL_DEW_PLUCK   FSND(150, FK_BELLS, "TRIO", "DEW PLUCK")
#define FL_CHIP_BELL   FSND(154, FK_BELLS, "LOFI", "CHIP BELL")
#define FL_CLARINET    FSND(152, FK_LEADS, "WHEEL", "CLARINET")
#define FL_ISOTOPE     FSND(157, FK_BELLS, "FM6", "ISOTOPE")
#define FL_VELVET_EP   FSND(158, FK_KEYS, "FM6", "VELVET EP")
#define FL_SNOW_BELL   FSND(159, FK_BELLS, "FM6", "SNOW BELL")
#define FL_UPRIGHT     FSND(161, FK_BASS, "PHYS", "UPRIGHT")
#define FL_TINE_BOX    FSND(162, FK_BELLS, "PHYS", "TINE BOX")
#define FL_FELT_PNO    FSND(163, FK_KEYS, "PHYS", "FELT PNO")
#define FL_MBIRA       FSND(164, FK_BELLS, "PHYS", "MBIRA")
#define FL_VOX_LEAD    FSND(166, FK_VOICES, "VOICE", "VOX LEAD")
#define FL_WHISPER     FSND(167, FK_VOICES, "VOICE", "WHISPER")
#define FL_CRYPT_CHR   FSND(168, FK_VOICES, "VOICE", "CRYPT CHR")
#define FL_OOH_PAD     FSND(171, FK_VOICES, "VOICE", "OOH PAD")
#define FL_TALK_WAH    FSND(173, FK_VOICES, "VOICE", "TALK WAH")
#define FL_WARM_CHOIR  FSND(174, FK_VOICES, "VOICE", "WARM CHOIR")
#define FL_VIBES       FSND(175, FK_BELLS, "SAMPLE", "VIBES")      /* (US-75) SWEET pack 2 */
#define FL_FLUTE       FSND(176, FK_LEADS, "SAMPLE", "FLUTE")
#define FL_CLOUD_PAD   FSND(177, FK_PADS, "GRAIN", "CLOUD PAD")
#define FL_SHIMMER     FSND(179, FK_PADS, "GRAIN", "SHIMMER")
#define FL_PIANO_HAZE  FSND(180, FK_PADS, "GRAIN", "PIANO HAZE")
#define FL_VIBE_HAZE   FSND(181, FK_PADS, "GRAIN", "VIBE HAZE")
#define FL_FLUTE_DUST  FSND(182, FK_PADS, "GRAIN", "FLUTE DUST")
#define FL_STR_CLOUD   FSND(183, FK_PADS, "GRAIN", "STR CLOUD")
#define FL_BELL_BLOOM  FSND(185, FK_PADS, "GRAIN", "BELL BLOOM")
#define FL_SINGER_EN   FSND(187, FK_VOICES, "VOICE", "SINGER EN")   /* (US-80) the singing voices */
#define FL_SCAT_EN     FSND(188, FK_VOICES, "VOICE", "SCAT EN")
#define FL_UTA_JA      FSND(189, FK_VOICES, "VOICE", "UTA JA")
#define FL_WORD_CHOIR  FSND(190, FK_VOICES, "VOICE", "WORD CHOIR")
#define FL_OOH_AH      FSND(191, FK_VOICES, "VOICE", "OOH AH")
#define FL_CHIP_CHOIR  FSND(25, FK_VOICES, "TRIO", "CHIP CHOIR")      /* (US-79) the FM-1's own styles */
#define FL_ARP_8BIT    FSND(33, FK_LEADS, "LOFI", "ARP 8BIT")
#define FL_STEP_LEAD   FSND(35, FK_LEADS, "LOFI", "STEP LEAD")
#define FL_GLASS_BELL  FSND(73, FK_BELLS, "FM6", "GLASS BELL")
#define FL_BELL_TREE   FSND(80, FK_BELLS, "PHYS", "BELL TREE")
#define FL_AFRO_KEYS   FSND(111, FK_KEYS, "DIGITAL", "AFRO KEYS")
#define FL_PHOTON      FSND(153, FK_BELLS, "LOFI", "PHOTON")
#define FL_HARPSICHRD  FSND(160, FK_KEYS, "PHYS", "HARPSICHRD")
#define FL_GLASS_HARP  FSND(165, FK_PADS, "PHYS", "GLASS HARP")
#define FL_DREAM_CHR   FSND(170, FK_VOICES, "VOICE", "DREAM CHR")
#define FL_FROZEN      FSND(178, FK_PADS, "GRAIN", "FROZEN")
#define FL_K_ELECTRO   FSND(54, FK_DRUMS, "KIT", "ELECTRO")
#define FL_K_JUNGLE    FSND(57, FK_DRUMS, "KIT", "JUNGLE")
#define FL_K_AMAPIANO  FSND(60, FK_DRUMS, "KIT", "AMAPIANO")
#define FL_K_AFRO      FSND(61, FK_DRUMS, "KIT", "AFRO")
#define FL_K_SYNTHWV   FSND(64, FK_DRUMS, "KIT", "SYNTHWV")
#define FL_K_CHIP      FSND(65, FK_DRUMS, "KIT", "CHIP")
#define FL_K_ARCADE    FSND(66, FK_DRUMS, "KIT", "ARCADE")
#define FL_K_GLITCH    FSND(67, FK_DRUMS, "KIT", "GLITCH")
#define FL_K_HYPER     FSND(69, FK_DRUMS, "KIT", "HYPER")
#define FL_K_STD       FSND(0, FK_DRUMS, "KIT", "STD KIT")
#define FL_K_TIGHT     FSND(1, FK_DRUMS, "KIT", "TIGHT KIT")
#define FL_K_BOOM      FSND(2, FK_DRUMS, "KIT", "BOOM KIT")
#define FL_K_808       FSND(40, FK_DRUMS, "KIT", "808")
#define FL_K_909       FSND(41, FK_DRUMS, "KIT", "909")
#define FL_K_80S       FSND(43, FK_DRUMS, "KIT", "80S")
#define FL_K_VINTAGE   FSND(44, FK_DRUMS, "KIT", "VINTAGE")
#define FL_K_TRAP      FSND(45, FK_DRUMS, "KIT", "TRAP")
#define FL_K_DRILL     FSND(46, FK_DRUMS, "KIT", "DRILL")
#define FL_K_BOOMBAP   FSND(47, FK_DRUMS, "KIT", "BOOMBAP")
#define FL_K_LOFI      FSND(48, FK_DRUMS, "KIT", "LO-FI")
#define FL_K_HOUSE     FSND(50, FK_DRUMS, "KIT", "HOUSE")
#define FL_K_DHOUSE    FSND(51, FK_DRUMS, "KIT", "D.HOUSE")
#define FL_K_TECHNO    FSND(52, FK_DRUMS, "KIT", "TECHNO")
#define FL_K_MINIMAL   FSND(53, FK_DRUMS, "KIT", "MINIMAL")
#define FL_K_DISCO     FSND(55, FK_DRUMS, "KIT", "DISCO")
#define FL_K_GARAGE    FSND(56, FK_DRUMS, "KIT", "GARAGE")
#define FL_K_LATIN     FSND(62, FK_DRUMS, "KIT", "LATIN")
#define FL_K_TRIBAL    FSND(63, FK_DRUMS, "KIT", "TRIBAL")
#define FL_K_AMBIENT   FSND(70, FK_DRUMS, "KIT", "AMBIENT")
#define FL_K_JAZZ      FSND(71, FK_DRUMS, "KIT", "JAZZ")

/* by gen.c's style (gen_style_name order), then slot: LEAD, COUNTER, CHORDS, PAD (+ DRONE), BASS, ARP, KIT. (US-75)
 * SWEET pack 2 in slots that were free: GRAIN pads (HOUSE, TECHNO, TRAP, BOOMBAP, LOFI, BOSSA, CINEMA), VIBES
 * (LOFI, JAZZ, BOSSA), FLUTE (JAZZ, CINEMA). (US-79) then the FM-1's own styles, in t2m_kb.py FM1_STYLES' order.
 * (US-80) the singing voices: SINGER EN leads POP (for SYNC LEAD) and RNB (for SOFT FLUTE), SCAT EN answers in RNB's
 * counter (for HORNS), UTA JA leads AMBIENT (for FLUTE), WORD CHOIR in CINEMA's pads (for CHOIR AAH), OOH AH in POP's
 * free pad slot (the sounds they replace are in other styles' palettes still, but CHOIR AAH) */
#define FEEL_NSTYLE 18u                          /* = gen.c's T2M_NSTYLE (styles_test 79.4) */
static const feel_snd_t FEEL_PAL[FEEL_NSTYLE][FS_N][FEEL_PER] = {
    {   /* POP */
        {FL_WAVE_LEAD, FL_SOFT_FLUTE, FL_VOX_LEAD, FL_SINGER_EN}, {FL_PLUCK, FL_DEW_PLUCK, FL_FM_PLUCK, FL_KALIMBA},
        {FL_PIANO, FL_TINE_EP, FL_SOFT_KEYS, FL_STEEL_GTR}, {FL_SOFT_PAD, FL_SUNSET_PAD, FL_OOH_PAD, FL_OOH_AH},
        {FL_SQR_BASS, FL_BASS_GTR, FL_ROUND_BASS, FL___}, {FL_NEON_ARP, FL_ARP_LEAD, FL_NEUTRINO, FL___}, {FL_K_STD, FL_K_80S, FL_K_DISCO, FL___}},
    {   /* ROCK */
        {FL_SAW_LEAD, FL_BRASS, FL_HARMONICA, FL_RESO}, {FL_STEEL_GTR, FL_MUTED_GTR, FL_FULL_ORGAN, FL___},
        {FL_ROCK_DRIVE, FL_FULL_ORGAN, FL_STEEL_GTR, FL_PIANO}, {FL_STRINGS_A, FL_PWM_STR, FL_SOFT_PAD, FL___},
        {FL_BASS_GTR, FL_PLUCK_BASS, FL_FAT_BASS, FL___}, {FL_ARP_LEAD, FL_PLUCK, FL_MUTED_GTR, FL___}, {FL_K_STD, FL_K_VINTAGE, FL_K_BOOM, FL___}},
    {   /* HOUSE */
        {FL_RAVE, FL_SAW_LEAD, FL_VOX_LEAD, FL_RESO}, {FL_FM_PLUCK, FL_PLUCK, FL_NEON_ARP, FL___},
        {FL_M1_PIANO, FL_ORGAN, FL_TINE_EP, FL_DX_RHODES}, {FL_GLASS_PAD, FL_SUNSET_PAD, FL_OOH_PAD, FL_CLOUD_PAD},
        {FL_SUB_BASS, FL_FAT_BASS, FL_FM_BASS, FL___}, {FL_NEON_ARP, FL_ARP_LEAD, FL_DEW_PLUCK, FL___}, {FL_K_HOUSE, FL_K_DHOUSE, FL_K_GARAGE, FL___}},
    {   /* TECHNO */
        {FL_RESO, FL_SYNC_LEAD, FL_RAVE, FL_ROBOT}, {FL_WIRE, FL_COLLIDER, FL_NEUTRINO, FL___},
        {FL_SINE_KEY, FL_ORGAN, FL_DX_RHODES, FL___}, {FL_PWM_STR, FL_GLASS_PAD, FL_WIND, FL_SHIMMER},
        {FL_ACID, FL_SUB_BASS, FL_FAT_BASS, FL___}, {FL_ISOTOPE, FL_ARP_LEAD, FL_NEON_ARP, FL___}, {FL_K_TECHNO, FL_K_MINIMAL, FL_K_909, FL___}},
    {   /* TRAP */
        {FL_PLUGG_BELL, FL_TRAP_BELL, FL_PAN_PIPE, FL_BONE_FLUTE}, {FL_MUSIC_BOX, FL_GLOCKEN, FL_CRYPT_CHR, FL___},
        {FL_FM_GRAND, FL_FELT_PNO, FL_DARK_STRS, FL___}, {FL_CRYPT_CHR, FL_GLASS_PAD, FL_SUNSET_PAD, FL_BELL_BLOOM},
        {FL_SUB_BASS, FL_WOW_BASS, FL_ROUND_BASS, FL___}, {FL_PLUGG_BELL, FL_CHIP_BELL, FL_MUSIC_BOX, FL___}, {FL_K_TRAP, FL_K_DRILL, FL_K_808, FL___}},
    {   /* BOOMBAP */
        {FL_HARMONICA, FL_SOFT_FLUTE, FL_CLARINET, FL_VIBRA_BAR}, {FL_VIBRA_BAR, FL_MARIMBA, FL_SOUL_OOH, FL___},
        {FL_RHODES, FL_PIANO, FL_WURLI, FL_FELT_PNO}, {FL_SOUL_OOH, FL_SOFT_PAD, FL_VOX_PAD, FL_VIBE_HAZE},
        {FL_UPRIGHT, FL_BASS_GTR, FL_SUB_BASS, FL___}, {FL_KALIMBA, FL_MARIMBA, FL_PLUCK, FL___}, {FL_K_BOOMBAP, FL_K_BOOM, FL_K_VINTAGE, FL___}},
    {   /* LOFI */
        {FL_MBIRA, FL_BONE_FLUTE, FL_SOFT_FLUTE, FL_TINE_BOX}, {FL_KALIMBA, FL_MUSIC_BOX, FL_SNOW_BELL, FL_VIBES},
        {FL_FELT_PNO, FL_VELVET_EP, FL_RHODES, FL_SOFT_KEYS}, {FL_SUNSET_PAD, FL_OOH_PAD, FL_WHISPER, FL_PIANO_HAZE},
        {FL_UPRIGHT, FL_ROUND_BASS, FL_WAVE_BASS, FL___}, {FL_TINE_BOX, FL_LULLABY, FL_KALIMBA, FL___}, {FL_K_LOFI, FL_K_BOOMBAP, FL_K_AMBIENT, FL___}},
    {   /* FUNK */
        {FL_TALKBOX, FL_TALK_WAH, FL_PULSE_LD, FL_BRASS}, {FL_HORNS, FL_BRASS_SECT, FL_MUTED_GTR, FL___},
        {FL_CLAV, FL_MUTED_GTR, FL_WURLI, FL_FULL_ORGAN}, {FL_STRINGS_A, FL_SOUL_OOH, FL_PWM_STR, FL___},
        {FL_WOW_BASS, FL_PLUCK_BASS, FL_BASS_GTR, FL___}, {FL_MUTED_GTR, FL_PLUCK, FL_FM_PLUCK, FL___}, {FL_K_DISCO, FL_K_VINTAGE, FL_K_STD, FL___}},
    {   /* JAZZ */
        {FL_VIBRA_BAR, FL_CLARINET, FL_SOFT_FLUTE, FL_BRASS}, {FL_HORNS, FL_CLARINET, FL_HARMONICA, FL_FLUTE},
        {FL_PIANO, FL_RHODES, FL_JAZZ_PERC, FL_NYLON_GTR}, {FL_STRINGS_S, FL_SILK_STR, FL_SOUL_OOH, FL___},
        {FL_UPRIGHT, FL_PLUCK_BASS, FL___, FL___}, {FL_VIBRA_BAR, FL_MARIMBA, FL_NYLON_GTR, FL_VIBES}, {FL_K_JAZZ, FL_K_VINTAGE, FL_K_TIGHT, FL___}},
    {   /* REGGAE */
        {FL_SOFT_FLUTE, FL_HARMONICA, FL_BRASS, FL_STEEL_PAN}, {FL_STEEL_PAN, FL_HORNS, FL_STEEL_DRUM, FL___},
        {FL_ORGAN, FL_MUTED_GTR, FL_GOSPEL, FL_RHODES}, {FL_SOFT_PAD, FL_VOX_PAD, FL_STRINGS_A, FL___},
        {FL_SUB_BASS, FL_ROUND_BASS, FL_BASS_GTR, FL___}, {FL_MUTED_GTR, FL_STEEL_PAN, FL_PLUCK, FL___}, {FL_K_VINTAGE, FL_K_STD, FL_K_LATIN, FL___}},
    {   /* BOSSA */
        {FL_SOFT_FLUTE, FL_CLARINET, FL_VIBRA_BAR, FL_PAN_PIPE}, {FL_VIBRA_BAR, FL_MARIMBA, FL_SOUL_OOH, FL_VIBES},
        {FL_NYLON_GTR, FL_NYLON_PICK, FL_RHODES, FL_PIANO}, {FL_SILK_STR, FL_SOUL_OOH, FL_SOFT_PAD, FL_FLUTE_DUST},
        {FL_UPRIGHT, FL_PLUCK_BASS, FL_BASS_GTR, FL___}, {FL_NYLON_GTR, FL_MARIMBA, FL_KALIMBA, FL___}, {FL_K_LATIN, FL_K_TIGHT, FL_K_JAZZ, FL___}},
    {   /* CINEMA (orchestral) */
        {FL_HERO_BRASS, FL_CLARINET, FL_WAR_HORN, FL_BONE_FLUTE}, {FL_CLARINET, FL_BONE_FLUTE, FL_CELLO_BOW, FL_FLUTE},
        {FL_SILK_STR, FL_STRINGS_S, FL_DARK_STRS, FL_HORNS}, {FL_WARM_CHOIR, FL_WORD_CHOIR, FL_DARK_STRS, FL_STR_CLOUD},
        {FL_UPRIGHT, FL_CELLO_BOW, FL_SUB_BASS, FL___}, {FL_HARP, FL_CELESTA, FL_MUSIC_BOX, FL___}, {FL_K_AMBIENT, FL_K_STD, FL_K_TRIBAL, FL___}},
    {   /* AMBIENT (US-79): bells over GRAIN pads, soft keys, a sub, the AMBIENT kit */
        {FL_VIBES, FL_SNOW_BELL, FL_GLASS_BELL, FL_UTA_JA}, {FL_CELESTA, FL_TINE_BOX, FL_LULLABY, FL_NEUTRINO},
        {FL_GLASS_PAD, FL_FELT_PNO, FL_SOFT_KEYS, FL_GLASS_HARP}, {FL_CLOUD_PAD, FL_SHIMMER, FL_FROZEN, FL_DREAM_CHR},
        {FL_SUB_BASS, FL_ROUND_BASS, FL___, FL___}, {FL_HARP, FL_MUSIC_BOX, FL_DEW_PLUCK, FL_BELL_TREE}, {FL_K_AMBIENT, FL_K_MINIMAL, FL_K_LOFI, FL___}},
    {   /* DNB: a reese / sub bass, a hard lead, liquid keys and pads, the JUNGLE kit */
        {FL_RESO, FL_SYNC_LEAD, FL_VOX_LEAD, FL_RAVE}, {FL_NEUTRINO, FL_FM_PLUCK, FL_COLLIDER, FL___},
        {FL_DX_RHODES, FL_GLASS_PAD, FL_VELVET_EP, FL_PWM_STR}, {FL_STR_CLOUD, FL_SUNSET_PAD, FL_OOH_PAD, FL_WIND},
        {FL_FAT_BASS, FL_SUB_BASS, FL_WOW_BASS, FL_ACID}, {FL_NEON_ARP, FL_ISOTOPE, FL_DEW_PLUCK, FL___}, {FL_K_JUNGLE, FL_K_HYPER, FL_K_ELECTRO, FL___}},
    {   /* RNB (neo-soul): electric pianos, a voice or flute lead, soul choir pads, a round bass, a dusty kit */
        {FL_VOX_LEAD, FL_TALKBOX, FL_FLUTE, FL_SINGER_EN}, {FL_SOUL_OOH, FL_VIBES, FL_VIBRA_BAR, FL_SCAT_EN},
        {FL_RHODES, FL_VELVET_EP, FL_WURLI, FL_TINE_EP}, {FL_SOUL_OOH, FL_WARM_CHOIR, FL_SILK_STR, FL_VIBE_HAZE},
        {FL_WOW_BASS, FL_ROUND_BASS, FL_BASS_GTR, FL_SUB_BASS}, {FL_MUTED_GTR, FL_KALIMBA, FL_NYLON_PICK, FL___}, {FL_K_LOFI, FL_K_BOOMBAP, FL_K_VINTAGE, FL___}},
    {   /* AFRO (afrobeat): horns calling, organ / guitar answering, a funky bass, the AFRO kit */
        {FL_HORNS, FL_BRASS_SECT, FL_BRASS, FL_SAW_LEAD}, {FL_BRASS_SECT, FL_HORNS, FL_MARIMBA, FL_FULL_ORGAN},
        {FL_AFRO_KEYS, FL_MUTED_GTR, FL_ORGAN, FL_CLAV}, {FL_FULL_ORGAN, FL_SOFT_PAD, FL_STRINGS_A, FL_VOX_PAD},
        {FL_BASS_GTR, FL_PLUCK_BASS, FL_WOW_BASS, FL___}, {FL_MUTED_GTR, FL_MARIMBA, FL_KALIMBA, FL_MBIRA}, {FL_K_AFRO, FL_K_AMAPIANO, FL_K_LATIN, FL_K_TRIBAL}},
    {   /* SYNTHWV: saw leads, 80s keys and pads, a fat eighths bass, gated drums */
        {FL_SAW_LEAD, FL_SYNC_LEAD, FL_HERO_BRASS, FL_RESO}, {FL_NEON_ARP, FL_PLUCK, FL_FM_PLUCK, FL___},
        {FL_DX_RHODES, FL_PWM_STR, FL_M1_PIANO, FL_SINE_KEY}, {FL_SUNSET_PAD, FL_GLASS_PAD, FL_PWM_STR, FL_VOX_PAD},
        {FL_FAT_BASS, FL_SQR_BASS, FL_FM_BASS, FL___}, {FL_ARP_LEAD, FL_NEON_ARP, FL_DEW_PLUCK, FL___}, {FL_K_SYNTHWV, FL_K_80S, FL_K_ELECTRO, FL___}},
    {   /* CHIP: the LOFI engine's pulse and wave voices, chip bells, the CHIP kit */
        {FL_PULSE_LD, FL_WAVE_LEAD, FL_STEP_LEAD, FL_ARP_8BIT}, {FL_CHIP_BELL, FL_PHOTON, FL_ARP_8BIT, FL___},
        {FL_CHIP_CHOIR, FL_PLUCK, FL_SINE_KEY, FL_HARPSICHRD}, {FL_CHIP_CHOIR, FL_SOFT_PAD, FL_PWM_STR, FL___},
        {FL_WAVE_BASS, FL_SQR_BASS, FL_FM_BASS, FL___}, {FL_ARP_8BIT, FL_CHIP_BELL, FL_PHOTON, FL_NEON_ARP}, {FL_K_CHIP, FL_K_ARCADE, FL_K_GLITCH, FL___}},
};
#undef FSND
#undef FL___
#undef FL_SAW_LEAD
#undef FL_SOFT_PAD
#undef FL_SQR_BASS
#undef FL_PWM_STR
#undef FL_ACID
#undef FL_SINE_KEY
#undef FL_RAVE
#undef FL_SUB_BASS
#undef FL_PLUCK
#undef FL_BRASS
#undef FL_WIND
#undef FL_STRINGS_A
#undef FL_ORGAN
#undef FL_RESO
#undef FL_WIRE
#undef FL_FAT_BASS
#undef FL_ARP_LEAD
#undef FL_SYNC_LEAD
#undef FL_FULL_ORGAN
#undef FL_JAZZ_PERC
#undef FL_GOSPEL
#undef FL_SOFT_FLUTE
#undef FL_ROCK_DRIVE
#undef FL_PULSE_LD
#undef FL_WAVE_BASS
#undef FL_WAVE_LEAD
#undef FL_TINE_EP
#undef FL_ROUND_BASS
#undef FL_BRASS_SECT
#undef FL_NYLON_PICK
#undef FL_CELLO_BOW
#undef FL_NYLON_GTR
#undef FL_STEEL_GTR
#undef FL_MUTED_GTR
#undef FL_PLUCK_BASS
#undef FL_VIBRA_BAR
#undef FL_STEEL_PAN
#undef FL_RHODES
#undef FL_DX_RHODES
#undef FL_WURLI
#undef FL_CLAV
#undef FL_M1_PIANO
#undef FL_TRAP_BELL
#undef FL_MUSIC_BOX
#undef FL_MARIMBA
#undef FL_KALIMBA
#undef FL_PLUGG_BELL
#undef FL_GLASS_PAD
#undef FL_FM_BASS
#undef FL_STEEL_DRUM
#undef FL_GLOCKEN
#undef FL_CELESTA
#undef FL_HARP
#undef FL_BASS_GTR
#undef FL_FM_PLUCK
#undef FL_FM_GRAND
#undef FL_CHOIR_AAH
#undef FL_SOUL_OOH
#undef FL_TALKBOX
#undef FL_WOW_BASS
#undef FL_HARMONICA
#undef FL_ROBOT
#undef FL_VOX_PAD
#undef FL_PIANO
#undef FL_STRINGS_S
#undef FL_HORNS
#undef FL_SILK_STR
#undef FL_SUNSET_PAD
#undef FL_DARK_STRS
#undef FL_BONE_FLUTE
#undef FL_HERO_BRASS
#undef FL_WAR_HORN
#undef FL_PAN_PIPE
#undef FL_SOFT_KEYS
#undef FL_NEUTRINO
#undef FL_LULLABY
#undef FL_NEON_ARP
#undef FL_COLLIDER
#undef FL_DEW_PLUCK
#undef FL_CHIP_BELL
#undef FL_CLARINET
#undef FL_ISOTOPE
#undef FL_VELVET_EP
#undef FL_SNOW_BELL
#undef FL_UPRIGHT
#undef FL_TINE_BOX
#undef FL_FELT_PNO
#undef FL_MBIRA
#undef FL_VOX_LEAD
#undef FL_WHISPER
#undef FL_CRYPT_CHR
#undef FL_OOH_PAD
#undef FL_TALK_WAH
#undef FL_WARM_CHOIR
#undef FL_VIBES
#undef FL_FLUTE
#undef FL_CLOUD_PAD
#undef FL_SHIMMER
#undef FL_PIANO_HAZE
#undef FL_VIBE_HAZE
#undef FL_FLUTE_DUST
#undef FL_STR_CLOUD
#undef FL_BELL_BLOOM
#undef FL_K_STD
#undef FL_K_TIGHT
#undef FL_K_BOOM
#undef FL_K_808
#undef FL_K_909
#undef FL_K_80S
#undef FL_K_VINTAGE
#undef FL_K_TRAP
#undef FL_K_DRILL
#undef FL_K_BOOMBAP
#undef FL_K_LOFI
#undef FL_K_HOUSE
#undef FL_K_DHOUSE
#undef FL_K_TECHNO
#undef FL_K_MINIMAL
#undef FL_K_DISCO
#undef FL_K_GARAGE
#undef FL_K_LATIN
#undef FL_K_TRIBAL
#undef FL_K_AMBIENT
#undef FL_K_JAZZ
#undef FL_CHIP_CHOIR
#undef FL_ARP_8BIT
#undef FL_STEP_LEAD
#undef FL_GLASS_BELL
#undef FL_BELL_TREE
#undef FL_AFRO_KEYS
#undef FL_PHOTON
#undef FL_HARPSICHRD
#undef FL_GLASS_HARP
#undef FL_DREAM_CHR
#undef FL_FROZEN
#undef FL_K_ELECTRO
#undef FL_K_JUNGLE
#undef FL_K_AMAPIANO
#undef FL_K_AFRO
#undef FL_K_SYNTHWV
#undef FL_K_CHIP
#undef FL_K_ARCADE
#undef FL_K_GLITCH
#undef FL_K_HYPER

static uint32_t feel_mix(uint32_t h)            /* murmur3's finaliser */
{
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}
static void fl_w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void fl_w32(uint8_t *p, uint32_t v) { fl_w16(p, v & 0xFFFFu); fl_w16(p + 2, v >> 16); }

static uint32_t feel_slot(uint32_t role)       /* a role's palette slot; FS_N: keep gen.c's sound (FX) */
{
    switch (role) {
    case ROLE_LEAD: case ROLE_OTHER: return FS_LEAD;
    case ROLE_COUNTER: return FS_COUNTER;
    case ROLE_CHORDS: return FS_CHORDS;
    case ROLE_PAD: case ROLE_DRONE: return FS_PAD;
    case ROLE_BASS: return FS_BASS;
    case ROLE_ARP: return FS_ARP;
    case ROLE_DRUMS: case ROLE_PERC: return FS_KIT;
    default: return FS_N;
    }
}

/* each channel's sound from the style's palette (piece b passes piece_check; its CRC is left to feel_seal) */
static void feel_sounds(uint8_t *b, uint32_t style, uint32_t seed)
{
    uint8_t used[PIECE_MAX_CH], ucat[PIECE_MAX_CH], urole[PIECE_MAX_CH];
    uint32_t nch = b[5], i, j, k, nu = 0;
    if (style >= FEEL_NSTYLE) return;
    for (i = 0; i < nch && i < PIECE_MAX_CH; i++) {
        uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        uint32_t slot = feel_slot(c[0]), kit = slot == FS_KIT, h = feel_mix(seed ^ 0xFEE15u ^ (i + 1u) * 0x9E3779B9u);
        uint32_t pass, got = FEEL_NONE, gcat = 0;
        if (slot == FS_N) { used[nu] = c[1]; ucat[nu] = FK_FX; urole[nu++] = c[0]; continue; }
        /* pass 0: its own slot, the contrast kept; 1: its own slot; 2: the style's other pitched slots (never a kit) */
        for (pass = 0; pass < 3u && got == FEEL_NONE; pass++) {
            uint32_t s0 = pass < 2u ? slot : 0u, s1 = pass < 2u ? slot + 1u : FS_KIT, s;
            if (pass == 2u && kit) break;
            for (s = s0; s < s1 && got == FEEL_NONE; s++) {
                const feel_snd_t *p = FEEL_PAL[style][s];
                uint32_t n = 0;
                while (n < FEEL_PER && p[n].id != FEEL_NONE) n++;
                for (k = 0; k < n && got == FEEL_NONE; k++) {
                    const feel_snd_t *e = &p[(h + k) % n];
                    uint32_t ok = 1;
                    for (j = 0; j < nu && ok; j++) {
                        if (used[j] == e->id) ok = 0;   /* (a kit too: two kit parts, two kits) */
                        if (!pass && ((c[0] == ROLE_LEAD && urole[j] == ROLE_CHORDS) || (c[0] == ROLE_CHORDS && urole[j] == ROLE_LEAD))
                            && ucat[j] == e->cat)
                            ok = 0;
                    }
                    if (ok) got = e->id, gcat = e->cat;
                }
            }
        }
        if (got == FEEL_NONE) got = c[1], gcat = kit ? FK_DRUMS : FK_FX;   /* (none left: gen.c's own) */
        c[1] = (uint8_t)got;
        used[nu] = (uint8_t)got; ucat[nu] = (uint8_t)gcat; urole[nu++] = c[0];
    }
}

/* each channel's notes humanized (above), chord by chord: the notes of one tick move together, so the order a piece
 * keeps (tick, pitch, length: fm1c / Studio's) stays and each later tick stays later. len: the loop's end (at most
 * the piece's length; a note at or past it stays where it is). The piece's CRC is left to feel_seal */
static void feel_groove(uint8_t *b, uint32_t seed, uint32_t len)
{
    uint32_t nch = b[5], i, j, k, m, tempo = pc_u16(b + 8);
    if (len > pc_u32(b + 12)) len = pc_u32(b + 12);
    m = tempo * 768u / 600000u;                 /* 8 ms in ticks: tempo/10 * 96 * 8 / 60000; at least one */
    if (m < 1u) m = 1u;
    for (i = 0; i < nch && i < PIECE_MAX_CH; i++) {
        const uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        uint8_t *ev = b + pc_u32(c + 12);
        uint32_t nev = pc_u32(c + 8), key = seed ^ ((uint32_t)c[4] << 8 | c[0]) * 0x27D4EB2Du, t = 0, prev = 0, pn = 0, pe = 0, any = 0;
        uint32_t drum = c[0] == ROLE_DRUMS || c[0] == ROLE_PERC || c[4] == 9u;
        for (j = 0; j < nev; j = k) {
            uint8_t *e = ev + j * PIECE_EV;
            uint32_t minend, tn, lo, hi, nt, h;
            int32_t off;
            t += pc_u16(e);
            k = j + 1u;
            if (e[4] == PIECE_REST) {           /* (only its time counts: kept, in order) */
                nt = t < prev ? prev : t > prev + 65535u ? prev + 65535u : t;
                fl_w16(e, nt - prev);
                prev = nt;
                continue;
            }
            minend = t + pc_u16(e + 2);
            for (; k < nev && pc_u16(ev + k * PIECE_EV) == 0u; k++)   /* the chord: the notes at this tick */
                if (ev[k * PIECE_EV + 4] != PIECE_REST && t + pc_u16(ev + k * PIECE_EV + 2) < minend) minend = t + pc_u16(ev + k * PIECE_EV + 2);
            tn = k < nev ? t + pc_u16(ev + k * PIECE_EV) : len;   /* the next tick: never reached */
            lo = any && pn + 1u > prev ? pn + 1u : prev;
            if (t >= pe && pe > lo) lo = pe;    /* (it did not overlap the part's notes before it: it still does not) */
            hi = len - 1u;
            if (minend - 1u < hi) hi = minend - 1u;
            if (tn - 1u < hi) hi = tn - 1u;
            if (prev + 65535u < hi) hi = prev + 65535u;
            h = feel_mix(key ^ t * 0x9E3779B9u);
            off = drum && t % PIECE_PPQ == 0u ? 0 : (int32_t)(h % (2u * m + 1u)) - (int32_t)m;
            nt = (int32_t)t + off < 0 ? 0u : (uint32_t)((int32_t)t + off);
            if (nt > hi) nt = hi;
            if (nt < lo) nt = lo;               /* (lo <= t <= hi: never empty) */
            if (t >= len) nt = t;               /* (past the loop's end, a new take's: stays there, never into it) */
            fl_w16(e, nt - prev);
            for (; j < k; j++) {                /* each note: its onset, its end where it was, its velocity */
                uint8_t *n = ev + j * PIECE_EV;
                uint32_t end = t + pc_u16(n + 2), g;
                int32_t v;
                if (n[4] == PIECE_REST) continue;
                fl_w16(n + 2, end - nt);
                if (end > pe) pe = end;
                g = feel_mix(h ^ (uint32_t)n[4] * 0x85EBCA6Bu);
                v = (int32_t)(n[5] & 127u) + (int32_t)(g % 17u) - 8;   /* -8..+8, then the accents */
                v += t % (4u * PIECE_PPQ) == 0u ? 8 : t % PIECE_PPQ == 0u ? 4 : t % (PIECE_PPQ / 2u) == 0u ? 0 : -3;
                v = v < 1 ? 1 : v > 127 ? 127 : v;
                n[5] = (uint8_t)((uint32_t)v | (n[5] & PIECE_SLIDE));
            }
            prev = pn = nt;
            any = 1;
        }
    }
}

static void feel_seal(uint8_t *b)               /* the CRC again */
{
    uint32_t len = pc_u32(b + 40);
    fl_w32(b + len - 4u, piece_crc32(b, len - 4u));
}

/* US-89 (SPEC decision 114) AUTO-MIX, levels: each composed part's volume and pan by its role (pan 64 = centre; L15
 * = 45, R20 = 89, R10 = 77, L20 = 38: L50 .. R50 on MIX's PAN), so a new song is not flat: the bass, drums and lead
 * centred and in front, the chords and percussion left, the counter-melody and arp right, the pads under them. The
 * effects half (SPACE, ECHO, WIDTH, BASS, TREBLE by role and style) is composer.c's mix_fx. The piece's notes and
 * sounds untouched; its CRC is left to feel_seal */
static const uint8_t MIX_LV[ROLE_COUNT][2] = {
    [ROLE_LEAD] = {100, 64}, [ROLE_COUNTER] = {88, 89}, [ROLE_CHORDS] = {86, 45}, [ROLE_PAD] = {78, 64},
    [ROLE_BASS] = {100, 64}, [ROLE_DRUMS] = {100, 64}, [ROLE_PERC] = {88, 38}, [ROLE_ARP] = {84, 77},
    [ROLE_DRONE] = {78, 64}, [ROLE_FX] = {84, 64}, [ROLE_OTHER] = {92, 64},
};
static void mix_levels(uint8_t *b)
{
    uint32_t i;
    for (i = 0; i < b[5] && i < PIECE_MAX_CH; i++) {
        uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        const uint8_t *m = MIX_LV[c[0] < ROLE_COUNT ? c[0] : ROLE_OTHER];
        c[2] = m[0], c[3] = m[1];
    }
}

/* (composer.c, a song just composed; gen_host "fm1") its style's sounds and its feel, (US-89) its AUTO-MIX levels, sealed */
static void feel_apply(uint8_t *b, uint32_t style, uint32_t seed)
{
    feel_sounds(b, style, seed);
    feel_groove(b, seed, pc_u32(b + 12));
#ifndef FEEL_NO_MIX                             /* (US-89 tests: the piece as v38 made it, to compare its notes) */
    mix_levels(b);
#endif
    feel_seal(b);
}
