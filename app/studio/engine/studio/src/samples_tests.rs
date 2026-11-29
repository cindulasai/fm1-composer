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

/// the fundamental by autocorrelation over 50..2000 Hz, on the left channel from 50 ms (past the attack)
fn pitch(out: &[f32]) -> f32 {
    let x: Vec<f32> = out.iter().step_by(2).skip(RATE as usize / 20).take(8192).copied().collect();
    let (lo, hi) = ((RATE / 2000) as usize, (RATE / 50) as usize);
    let ac = |lag: usize| x.iter().zip(&x[lag..]).map(|(a, b)| a * b).sum::<f32>();
    let best = (lo..hi).max_by(|&a, &b| ac(a).total_cmp(&ac(b))).unwrap();
    RATE as f32 / best as f32
}

#[test]
fn test_36_1_the_played_pitch_is_the_notes() {
    for set in 0..SOUNDS.len() {
        for hz in [220.0f32, 330.0, 440.0] {
            let got = pitch(&render(set, hz));
            let oct = (got / hz).log2();                                  // (autocorrelation may land an octave off)
            assert!((oct - oct.round()).abs() < 0.05, "{} at {hz} Hz played {got} Hz", SOUNDS[set]);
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
