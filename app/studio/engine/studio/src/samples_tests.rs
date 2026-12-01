//! 36.1: a sampled part rendered (US-36): its pitch follows the note, and left and right carry the same signal.
use super::*;
use t2m_audio::{PlayNote, Timbre};
use t2m_core::TICKS_PER_QUARTER;

const RATE: u32 = 48_000;

/// set `set`, one note at `hz`, 120 BPM, two beats: the rendered stereo frames
fn render(set: usize, hz: f32) -> Vec<f32> {
    let end = TICKS_PER_QUARTER * 2;
    let mut s = SampleSynth::new(RATE, set);
    s.load(vec![PlayNote { start: 0, end, hz, vel: 100, track: 0, timbre: Timbre::Sine, bend: Vec::new() }], 120, end);
    s.play();
    let mut out = vec![0.0f32; RATE as usize / 2 * 2];                  // half a second
    s.render(&mut out);
    out
}

/// the fundamental by autocorrelation over 50..2000 Hz of mono `x` at `rate` Hz, from 50 ms (past the attack), the
/// peak lag refined by a parabola through its neighbours
fn pitch_of(x: &[f32], rate: f32) -> f32 {
    let x: Vec<f32> = x.iter().skip(rate as usize / 20).take(8192).copied().collect();
    let (lo, hi) = ((rate / 2000.0) as usize, (rate / 50.0) as usize);
    let ac = |lag: usize| x.iter().zip(&x[lag..]).map(|(a, b)| a * b).sum::<f32>();
    let best = (lo..hi).max_by(|&a, &b| ac(a).total_cmp(&ac(b))).unwrap();
    let (a, b, c) = (ac(best - 1), ac(best), ac(best + 1));
    let shift = if a - 2.0 * b + c != 0.0 { 0.5 * (a - c) / (a - 2.0 * b + c) } else { 0.0 };
    rate / (best as f32 + shift.clamp(-0.5, 0.5))
}

/// the fundamental of a rendered part's left channel
fn pitch(out: &[f32]) -> f32 {
    let left: Vec<f32> = out.iter().step_by(2).copied().collect();
    pitch_of(&left, RATE as f32)
}

/// the pitch the note `hz` must play: its zone's own recording (decoded, at its rate), measured the same way, moved
/// by the note's distance from the zone's root (the sets are blends whose period can sit under the named root, so the
/// recording is the reference, not the note)
fn want(set: usize, hz: f32) -> f32 {
    let note = note_of(hz) + KINDS[set].shift;                            // (US-78: set is a SOUNDS index)
    let z = zone_for(KINDS[set].set, note.round() as u8).unwrap();
    let zi = ZONES.iter().position(|x| std::ptr::eq(x, z)).unwrap();
    let src: Vec<f32> = decode(zi, 12000, true).unwrap().iter().map(|&v| v as f32).collect();
    pitch_of(&src, z.rate as f32 / 65536.0 * 44_100.0) * ((note * 16.0 - f32::from(z.root16)) / 192.0).exp2()
}

#[test]
fn test_36_1_the_played_pitch_is_the_notes() {
    for set in 0..SOUNDS.len() {
        for hz in [220.0f32, 330.0, 440.0] {
            let (got, want) = (pitch(&render(set, hz)), want(set, hz));
            let cents = 1200.0 * (got / want).log2();                    // not folded: an octave off is 1200 cents
            assert!(cents.abs() < 25.0, "{} at {hz} Hz played {got} Hz, its recording gives {want} Hz ({cents:+.1} cents)",
                    SOUNDS[set]);
        }
    }
}

#[test]
fn test_36_1_left_and_right_are_the_same_signal() {
    let out = render(0, 220.0);
    assert!(out.iter().step_by(2).any(|&l| l.abs() > 1e-3), "it sounds");
    for f in out.chunks(2) {
        assert_eq!(f[0], f[1]);
    }
}

#[test]
fn test_36_1_nothing_sounds_before_play_or_after_stop() {
    let beat = TICKS_PER_QUARTER;
    let note = |start| PlayNote { start, end: start + beat, hz: 220.0, vel: 100, track: 0, timbre: Timbre::Sine, bend: Vec::new() };
    let mut s = SampleSynth::new(RATE, 0);
    s.load(vec![note(0), note(beat)], 120, beat * 2);
    let mut out = vec![0.0f32; RATE as usize / 4 * 2];
    s.render(&mut out);
    assert!(out.iter().all(|&x| x == 0.0), "loaded, not played: silence");
    s.play();
    let mut out = vec![0.0f32; RATE as usize / 10 * 2];
    s.render(&mut out);
    assert!(out.iter().any(|&x| x.abs() > 1e-3), "played: the first note sounds");
    s.stop();
    let mut out = vec![0.0f32; RATE as usize * 2];                         // a second: past the second note's start
    s.render(&mut out);
    assert!(out.iter().all(|&x| x == 0.0), "stopped: silence, the second note never starts");
}

/// set `set`, one note at 220 Hz `beats` long at 120 BPM: `secs` of rendered stereo frames
fn render_long(set: usize, beats: i64, secs: f32) -> Vec<f32> {
    let end = TICKS_PER_QUARTER * beats;
    let mut s = SampleSynth::new(RATE, set);
    s.load(vec![PlayNote { start: 0, end, hz: 220.0, vel: 100, track: 0, timbre: Timbre::Sine, bend: Vec::new() }], 120, end * 4);
    s.play();
    let mut out = vec![0.0f32; (RATE as f32 * secs) as usize * 2];
    s.render(&mut out);
    out
}

/// the rms of the left channel from `a` to `b` seconds
fn rms(out: &[f32], a: f32, b: f32) -> f32 {
    let x: Vec<f32> = out.iter().step_by(2).skip((a * RATE as f32) as usize).take(((b - a) * RATE as f32) as usize).copied().collect();
    (x.iter().map(|v| v * v).sum::<f32>() / x.len() as f32).sqrt()
}

#[test]
fn test_36_1_a_held_strings_or_horns_note_sounds_until_its_end() {
    for set in [1, 2] {                                                   // STRINGS, HORNS: no decay while held
        let out = render_long(set, 4, 1.2);                               // a 2 s note
        for at in [0.4f32, 1.0] {
            let r = rms(&out, at, at + 0.1);
            assert!(r > 0.05, "{} held 2 s: rms {r} at {at} s (released early)", SOUNDS[set]);
        }
    }
}

#[test]
fn test_36_1_a_released_note_ends_in_exact_silence() {
    for set in 0..SOUNDS.len() {
        let out = render_long(set, 1, 2.5);                               // a 0.5 s note, 2 s after it
        assert!(rms(&out, 0.1, 0.4) > 0.01, "{} sounds", SOUNDS[set]);
        let tail = &out[(RATE as usize * 3 / 2) * 2..];                    // 1 s after its end, on
        assert!(tail.iter().all(|&x| x == 0.0), "{}: still sounding 1 s after its end ({:e})", SOUNDS[set],
                tail.iter().fold(0.0f32, |m, &x| m.max(x.abs())));
    }
}

#[test]
fn test_78_5_vibes_and_flute_play_their_own_fm1_sets() {
    for (id, name, set) in [(175u8, "VIBES", 3usize), (176, "FLUTE", 4)] {
        assert_eq!(crate::sounds::NAMES[usize::from(id)], name);
        let k = set_of_sound(id).unwrap_or_else(|| panic!("{name} ({id}) not sampled"));
        assert_eq!((SOUNDS[k], KINDS[k].set, KINDS[k].shift), (name, set, 0.0));
        assert_eq!(SETS[set].name, name, "the firmware's set {set}");
        let out = render(k, 330.0);
        assert!(rms(&out, 0.05, 0.3) > 0.01, "{name} sounds");
    }
}

#[test]
fn test_78_6_every_grain_pad_plays_its_source_set_never_silent() {
    // sweet.c SW_GRAIN: name, SRC (0 PIANO, 1 STRGS, 2 HORNS, 3 VIBES, 4 FLUTE), PTCH
    let grain = [("CLOUD PAD", 4, 0.0), ("FROZEN", 0, 0.0), ("SHIMMER", 0, 12.0), ("PIANO HAZE", 0, 0.0), ("VIBE HAZE", 3, 0.0),
                 ("FLUTE DUST", 4, 0.0), ("STR CLOUD", 1, 0.0), ("HORN CLOUD", 2, 0.0), ("BELL BLOOM", 3, 12.0), ("LOW FLUTES", 4, -12.0)];
    for (i, (name, src, ptch)) in grain.iter().enumerate() {
        let id = 177 + i as u8;
        assert_eq!(crate::sounds::NAMES[usize::from(id)], *name);
        let k = set_of_sound(id).unwrap_or_else(|| panic!("{name} ({id}) plays the preview"));
        assert_eq!((KINDS[k].set, KINDS[k].shift), (*src, *ptch), "{name}");
        assert!(KINDS[k].attack > 0.0 && KINDS[k].decay == 0.0, "{name}: a pad (a swell, held)");
        let out = render_long(k, 4, 1.6);                                 // a 2 s note
        assert!(out.iter().all(|x| x.is_finite()), "{name}: finite");
        for at in [0.4f32, 1.2] {
            assert!(rms(&out, at, at + 0.1) > 0.02, "{name}: silent at {at} s");
        }
        assert!(rms(&out, 0.0, 0.03) < rms(&out, 0.4, 0.5), "{name}: swells in");
    }
}

#[test]
fn test_78_7_any_sound_id_and_any_note_never_panics_or_goes_non_finite() {
    for id in 0..=255u8 {
        if let Some(k) = set_of_sound(id) { assert!(k < KINDS.len() && KINDS[k].set < SETS.len(), "{id}"); }
    }
    assert_eq!(set_of_sound(192), None);                                  // (US-81: 187 .. 191 the singers, sampled)
    assert_eq!(set_of_sound(255), None);
    for k in 0..KINDS.len() {
        for hz in [8.0f32, 27.5, 4186.0, 12_543.0, 0.0, -5.0] {                // MIDI 0 .. 127 and nonsense: clamped
            let out = render(k, hz);
            assert!(out.iter().all(|x| x.is_finite() && x.abs() <= 4.0), "{} at {hz} Hz", SOUNDS[k]);
        }
    }
}

#[test]
fn test_81_4_each_singer_previews_the_set_nearest_its_vowel_never_silent() {
    // decision 108: "ah" voices STRINGS (set 1), "oo / oh" voices FLUTE (set 4); the leads held, SCAT EN short, the rest pads
    let sung = [(187u8, "SINGER EN", 1usize, "lead"), (188, "SCAT EN", 4, "short"), (189, "UTA JA", 4, "lead"),
                (190, "WORD CHOIR", 1, "pad"), (191, "OOH AH", 4, "pad")];
    for (id, name, set, how) in sung {
        assert_eq!(crate::sounds::NAMES[usize::from(id)], name);
        let k = set_of_sound(id).unwrap_or_else(|| panic!("{name} ({id}) falls back to the preview"));
        assert_eq!((SOUNDS[k], KINDS[k].set, KINDS[k].shift), (name, set, 0.0), "{name}");
        assert_eq!(SETS[set].name, ["PIANO", "STRGS", "HORNS", "VIBES", "FLUTE"][set], "{name}: the firmware's set {set}");
        match how {
            "pad" => assert!(KINDS[k].attack >= 0.3 && KINDS[k].decay == 0.0, "{name}: a pad"),
            "lead" => assert!(KINDS[k].attack > 0.0 && KINDS[k].attack < 0.1 && KINDS[k].decay == 0.0, "{name}: a sung lead"),
            _ => assert!(KINDS[k].decay > 0.0 && KINDS[k].release < 0.2, "{name}: short syllables"),
        }
        let held = render_long(k, 4, 1.6);                                  // a 2 s note: still sounding at 1.2 s
        assert!(rms(&held, 1.2, 1.3) > 0.005, "{name}: silent while held");
        for hz in [110.0f32, 220.0, 440.0, 880.0] {                           // a singer's range and past it
            let out = render(k, hz);
            assert!(out.iter().all(|x| x.is_finite() && x.abs() <= 4.0), "{name} at {hz} Hz: finite");
            assert!(rms(&out, 0.1, 0.4) > 0.005, "{name} at {hz} Hz: silent");
        }
    }
}
