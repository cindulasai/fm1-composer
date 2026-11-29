//! 41.1: the mix, rendered (US-41).
use super::*;
use t2m_audio::{PlayNote, Timbre};
use t2m_core::TICKS_PER_QUARTER;

const RATE: u32 = 48_000;

/// `tracks` channels, each one long note (channel t at `hz[t]`), 120 BPM, 4 beats.
fn piece(hz: &[f32], timbre: Timbre, vel: u8) -> Piece {
    let end = TICKS_PER_QUARTER * 4;
    let notes = hz.iter().enumerate()
        .map(|(t, &hz)| PlayNote { start: 0, end, hz, vel, track: t, timbre, bend: Vec::new() }).collect();
    Piece { notes, tempo_bpm: 120, tracks: hz.len(), end }
}

fn mixer(p: Piece) -> Mixer { let mut m = Mixer::new(RATE); m.load(p); m.play(); m }

/// `secs` of interleaved stereo, after `skip` seconds (past the attack).
fn take(m: &mut Mixer, skip: f32, secs: f32) -> Vec<f32> {
    let mut pre = vec![0.0; (skip * RATE as f32) as usize * 2];
    m.render(&mut pre);
    let mut out = vec![0.0; (secs * RATE as f32) as usize * 2];
    m.render(&mut out);
    out
}

fn rms(x: impl Iterator<Item = f32>) -> f32 {
    let (s, n) = x.fold((0.0f64, 0usize), |(s, n), v| (s + f64::from(v) * f64::from(v), n + 1));
    (s / n.max(1) as f64).sqrt() as f32
}
fn left(b: &[f32]) -> impl Iterator<Item = f32> + '_ { b.iter().step_by(2).copied() }
fn right(b: &[f32]) -> impl Iterator<Item = f32> + '_ { b.iter().skip(1).step_by(2).copied() }

fn with(m: &mut Mixer, t: usize, f: impl Fn(&mut Strip)) { let mut s = m.strips()[t]; f(&mut s); assert!(m.set_strip(t, s)); }

#[test]
fn test_41_1_fader_at_the_floor_is_silence() {
    let mut m = mixer(piece(&[220.0, 330.0], Timbre::Soft, 100));
    for t in 0..2 { with(&mut m, t, |s| s.gain_db = FLOOR_DB); }
    let mut warm = vec![0.0; BLOCK * 2];
    m.render(&mut warm);                                        // the one ramp pass down from unity
    let out = take(&mut m, 0.1, 0.5);
    assert!(out.iter().all(|&x| x == 0.0), "a fader at {FLOOR_DB} dB must be silent");
}

#[test]
fn test_41_1_minus_6_db_is_half_the_amplitude() {
    let quiet = |db: f32| {
        let mut m = mixer(piece(&[220.0], Timbre::Sine, 30));
        m.set_master(-20.0);                                     // well inside tanh's straight part
        with(&mut m, 0, |s| s.gain_db = db);
        let out = take(&mut m, 0.2, 0.5);
        rms(left(&out))
    };
    let (full, half) = (quiet(0.0), quiet(-6.0));
    assert!(full > 1e-3, "the note sounds ({full})");
    let ratio = half / full;
    assert!((ratio - 0.501).abs() <= 0.01, "−6 dB gave ×{ratio}, not ×0.501 ±1 %");
}

#[test]
fn test_41_1_minus_6_db_is_half_the_amplitude_on_the_right_too() {
    let quiet = |db: f32| {
        let mut m = mixer(piece(&[220.0], Timbre::Sine, 30));
        m.set_master(-20.0);
        with(&mut m, 0, |s| s.gain_db = db);
        let out = take(&mut m, 0.2, 0.5);
        (rms(left(&out)), rms(right(&out)))
    };
    let ((fl, fr), (hl, hr)) = (quiet(0.0), quiet(-6.0));
    assert!(fr > 1e-3 && (fr / fl - 1.0).abs() <= 0.01, "centred: right ({fr}) as loud as left ({fl})");
    let ratio = hr / fr;
    assert!((ratio - 0.501).abs() <= 0.01, "−6 dB gave ×{ratio} on the right, not ×0.501 ±1 %");
    assert!((hr / hl - 1.0).abs() <= 0.01, "−6 dB: right ({hr}) as left ({hl})");
}

#[test]
fn test_41_1_pan_hard_left_silences_the_right() {
    let mut m = mixer(piece(&[220.0], Timbre::Soft, 100));
    with(&mut m, 0, |s| s.pan = -1.0);
    let mut warm = vec![0.0; BLOCK * 2];
    m.render(&mut warm);
    let out = take(&mut m, 0.1, 0.5);
    assert!(rms(left(&out)) > 1e-3);
    assert!(right(&out).all(|x| x == 0.0), "hard left: the right channel is silent");
}

#[test]
fn test_41_1_low_shelf_minus_12_cuts_below_200_hz_by_9_db() {
    let level = |low: f32| {
        let mut m = mixer(piece(&[50.0], Timbre::Sine, 60));
        m.set_master(-12.0);
        with(&mut m, 0, |s| s.low = low);
        let out = take(&mut m, 0.3, 0.6);
        rms(left(&out))
    };
    let (flat, cut) = (level(0.0), level(-12.0));
    let db = 20.0 * (cut / flat).log10();
    assert!(db <= -9.0, "low shelf −12 dB moved 50 Hz by {db:.1} dB, not ≤ −9");
    let (flat, up) = (level(0.0), level(6.0));
    assert!(up > flat, "a boost raises it");
}

#[test]
fn test_41_1_solo_leaves_only_the_soloed_channel() {
    let solo_first = {
        let mut m = mixer(piece(&[220.0, 330.0], Timbre::Sine, 60));
        m.set_solo(0, true);
        take(&mut m, 0.3, 0.3)
    };
    let alone = {
        let mut m = mixer(piece(&[220.0], Timbre::Sine, 60));
        take(&mut m, 0.3, 0.3)
    };
    let diff = rms(solo_first.iter().zip(&alone).map(|(a, b)| a - b));
    assert!(diff < 1e-4 * rms(alone.iter().copied()).max(1e-6) + 1e-6, "solo 1 of 2 sounds as channel 1 alone ({diff})");
    let mut m = mixer(piece(&[220.0, 330.0], Timbre::Sine, 60));
    m.set_mute(0, true);
    m.set_mute(1, true);
    let out = take(&mut m, 0.5, 0.3);
    assert!(out.iter().all(|x| x.abs() < 1e-4), "everything muted: silence");
}

#[test]
fn test_41_1_everything_at_plus_6_never_passes_full_scale_or_nan() {
    let hz = [55.0, 110.0, 220.0, 330.0, 440.0, 660.0, 880.0, 1320.0];
    let mut m = mixer(piece(&hz, Timbre::Bright, 127));
    m.set_master(MAX_DB);
    for t in 0..8 { with(&mut m, t, |s| { s.gain_db = MAX_DB; s.low = EQ_DB; s.mid = EQ_DB; s.high = EQ_DB; s.comp = 1.0; s.reverb = 1.0; }); }
    let out = take(&mut m, 0.0, 1.5);
    assert!(out.iter().all(|x| x.is_finite() && x.abs() <= 1.0), "soft clip: inside −1..1, no NaN");
    assert!(rms(out.iter().copied()) > 0.1, "and loud");
}

#[test]
fn test_41_1_reverb_send_adds_a_tail_after_the_note() {
    let tail = |send: f32| {
        let mut m = mixer(piece(&[440.0], Timbre::Pluck, 100));
        with(&mut m, 0, |s| s.reverb = send);
        let _ = take(&mut m, 0.0, 2.1);                          // the note (2 s at 120 BPM) and its release
        let out = take(&mut m, 0.0, 0.3);
        rms(out.iter().copied())
    };
    assert!(tail(1.0) > 10.0 * tail(0.0).max(1e-7), "a send rings on after the dry sound ends");
}

#[test]
fn test_41_1_hostile_values_are_cleaned() {
    let s = Strip { gain_db: f32::NAN, pan: 9.0, low: f32::INFINITY, mid: -99.0, high: f32::NEG_INFINITY, comp: -1.0, reverb: 7.0 }.clean();
    assert_eq!(s, Strip { gain_db: 0.0, pan: 1.0, low: 0.0, mid: -EQ_DB, high: 0.0, comp: 0.0, reverb: 1.0 });
    let mut m = mixer(piece(&[220.0], Timbre::Soft, 100));
    assert!(!m.set_strip(5, Strip::default()), "no channel 5");
    m.set_master(f32::NAN);
    assert_eq!(m.master(), 0.0);
    m.set_master(99.0);
    assert_eq!(m.master(), MAX_DB);
    let mut odd = vec![0.0; 7];                                  // a half frame at the end is zeroed
    m.render(&mut odd);
    assert_eq!(odd[6], 0.0);
}

#[test]
fn test_41_1_settings_stay_across_a_reload_of_the_same_channels() {
    let mut m = mixer(piece(&[220.0, 330.0], Timbre::Soft, 100));
    with(&mut m, 1, |s| s.gain_db = -9.0);
    m.load(piece(&[220.0, 440.0], Timbre::Soft, 100));
    assert_eq!(m.strips()[1].gain_db, -9.0);
    m.load(piece(&[220.0], Timbre::Soft, 100));
    assert_eq!(m.strips().len(), 1);
    m.load(piece(&[220.0, 440.0], Timbre::Soft, 100));
    assert_eq!(m.strips()[1], Strip::default(), "a channel that went away comes back fresh");
}
