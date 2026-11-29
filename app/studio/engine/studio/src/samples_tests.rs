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
    let note = note_of(hz);
    let z = zone_for(set, note.round() as u8).unwrap();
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
