//! Studio's mixer (US-41): text2midi's preview engine (t2m-audio, unchanged) once per channel, each channel through
//! SoundCraft's Channel Strip (3-band EQ + compressor, crates/soundcraft-dsp, unchanged), its fader and pan
//! (SoundCraft's equal-power pan law), and a send to one SoundCraft Room Reverb; then the master fader.
//! The sum is soft-clipped (tanh): never past full scale, never NaN. Settings stay per channel index across a reload.
//! Mute and solo are the engines' own (text2midi's behaviour: voices fade out, new notes skip).
use serde::{Deserialize, Serialize};
use soundcraft_dsp::pan::{PanLaw, gains};
use soundcraft_dsp::{Plugin, create};
use t2m_audio::{Engine, Piece, PlayNote};
use crate::samples::SampleSynth;
use t2m_core::Tick;

/// Frames mixed per pass: the scratch buffers are this long, allocated once.
const BLOCK: usize = 256;
/// A fader at or below this is off (−inf dB).
pub const FLOOR_DB: f32 = -60.0;
pub const MAX_DB: f32 = 6.0;
pub const EQ_DB: f32 = 12.0;

/// One channel's settings, as the page sends and reads them.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Strip {
    /// Fader, dB: FLOOR_DB (off) .. MAX_DB.
    pub gain_db: f32,
    /// −1 (left) .. 1 (right).
    pub pan: f32,
    /// EQ bands, dB, ±EQ_DB: low shelf 100 Hz, peak 1 kHz, high shelf 8 kHz.
    pub low: f32,
    pub mid: f32,
    pub high: f32,
    /// Compressor amount 0 (off) .. 1 (threshold −30 dB, ratio 4, makeup 9 dB).
    pub comp: f32,
    /// Reverb send 0 .. 1.
    pub reverb: f32,
}

impl Default for Strip {
    fn default() -> Strip { Strip { gain_db: 0.0, pan: 0.0, low: 0.0, mid: 0.0, high: 0.0, comp: 0.0, reverb: 0.0 } }
}

fn finite(x: f32, lo: f32, hi: f32, default: f32) -> f32 { if x.is_finite() { x.clamp(lo, hi) } else { default } }

impl Strip {
    /// Every value in range; NaN / inf become the default.
    pub fn clean(self) -> Strip {
        let d = Strip::default();
        Strip {
            gain_db: finite(self.gain_db, FLOOR_DB, MAX_DB, d.gain_db),
            pan: finite(self.pan, -1.0, 1.0, d.pan),
            low: finite(self.low, -EQ_DB, EQ_DB, 0.0),
            mid: finite(self.mid, -EQ_DB, EQ_DB, 0.0),
            high: finite(self.high, -EQ_DB, EQ_DB, 0.0),
            comp: finite(self.comp, 0.0, 1.0, 0.0),
            reverb: finite(self.reverb, 0.0, 1.0, 0.0),
        }
    }
    fn uses_strip(&self) -> bool { self.low != 0.0 || self.mid != 0.0 || self.high != 0.0 || self.comp > 0.0 }
}

/// dB → amplitude; the floor is silence.
pub fn amp(db: f32) -> f32 { if db <= FLOOR_DB { 0.0 } else { 10f32.powf(db / 20.0) } }

struct Channel {
    engine: Engine,
    /// US-36: a part fitted to an FM-1 sampled sound plays its set here (the engine, kept silent, keeps the time).
    smp: Option<SampleSynth>,
    notes: Vec<PlayNote>,
    fx: Box<dyn Plugin>,
    set: Strip,
    /// Gains used at the end of the last pass (ramped to the new ones over a pass: no zipper noise).
    last: [f32; 3],
}

pub struct Mixer {
    rate: u32,
    channels: Vec<Channel>,
    master_db: f32,
    last_master: f32,
    reverb: Box<dyn Plugin>,
    scratch: Vec<f32>,
    io: Vec<Vec<f32>>,
    send: Vec<Vec<f32>>,
    sum: Vec<Vec<f32>>,
    muted: Vec<bool>,
    soloed: Vec<bool>,
    /// Frames the reverb still rings after the last send closed.
    tail: usize,
    /// The piece's tempo, end and loop (US-36: a channel switched to its samples joins them).
    tempo: u16,
    end: Tick,
    looping: Option<(Tick, Tick)>,
}

fn plugin(id: &str, rate: u32) -> Box<dyn Plugin> {
    // Both ids are SoundCraft built-ins; `create` returns None only for an unknown id.
    let mut p = create(id).unwrap_or_else(|| create("gain").unwrap_or_else(|| unreachable!("SoundCraft has a gain plugin")));
    p.prepare(rate as f32, BLOCK, 2);
    p
}

impl Mixer {
    pub fn new(sample_rate: u32) -> Mixer {
        let mut reverb = plugin("room_reverb", sample_rate);
        reverb.set_param("mix", 100.0);      // a send bus: wet only
        reverb.set_param("decay", 1.6);
        reverb.set_param("pre_delay", 12.0);
        Mixer {
            rate: sample_rate,
            channels: Vec::new(),
            master_db: 0.0,
            last_master: 1.0,
            reverb,
            scratch: vec![0.0; BLOCK * 2],
            io: vec![vec![0.0; BLOCK]; 2],
            send: vec![vec![0.0; BLOCK]; 2],
            sum: vec![vec![0.0; BLOCK]; 2],
            muted: Vec::new(),
            soloed: Vec::new(),
            tail: 0,
            tempo: 120,
            end: 0,
            looping: None,
        }
    }

    /// The piece, one engine per channel (each plays only its channel's notes). Settings of kept channels stay.
    pub fn load(&mut self, piece: Piece) {
        let n = piece.tracks;
        (self.tempo, self.end) = (piece.tempo_bpm, piece.end);
        while self.channels.len() < n {
            self.channels.push(Channel { engine: Engine::new(self.rate), smp: None, notes: Vec::new(), fx: plugin("channel_strip", self.rate),
                                         set: Strip::default(), last: [1.0, 1.0, 0.0] });
        }
        self.channels.truncate(n);
        self.muted.resize(n, false);
        self.soloed.resize(n, false);
        for (t, c) in self.channels.iter_mut().enumerate() {
            let notes: Vec<PlayNote> = piece.notes.iter().filter(|x| x.track == t).cloned().collect();
            if let Some(s) = c.smp.as_mut() { s.load(notes.clone(), piece.tempo_bpm, piece.end); }
            c.notes = notes.clone();
            c.engine.load(Piece { notes, tempo_bpm: piece.tempo_bpm, tracks: n, end: piece.end });
        }
        self.apply_audibility();
    }

    pub fn play(&mut self) { self.channels.iter_mut().for_each(|c| { c.engine.play(); if let Some(s) = c.smp.as_mut() { s.play(); } }); }
    pub fn stop(&mut self) {
        self.channels.iter_mut().for_each(|c| { c.engine.stop(); if let Some(s) = c.smp.as_mut() { s.stop(); } });
        self.reverb.reset();
        self.tail = 0;
    }
    pub fn seek(&mut self, tick: Tick) { self.channels.iter_mut().for_each(|c| { c.engine.seek(tick); if let Some(s) = c.smp.as_mut() { s.seek(tick); } }); }
    pub fn set_loop(&mut self, range: Option<(Tick, Tick)>) {
        self.looping = range;
        self.channels.iter_mut().for_each(|c| { c.engine.set_loop(range); if let Some(s) = c.smp.as_mut() { s.set_loop(range); } });
    }

    /// US-36: which channels play an FM-1 sample set (`sets[t]`: the set, None: the preview sound). A channel that
    /// changes over joins the transport where it is.
    pub fn set_sampled(&mut self, sets: &[Option<usize>]) {
        let (tempo, end, looping) = (self.tempo, self.end, self.looping);
        for (t, c) in self.channels.iter_mut().enumerate() {
            let want = sets.get(t).copied().flatten();
            if c.smp.as_ref().map(SampleSynth::set) == want { continue; }
            c.smp = want.map(|set| {
                let mut s = SampleSynth::new(self.rate, set);
                s.load(c.notes.clone(), tempo, end);
                s.set_loop(looping);
                s.sync(c.engine.position(), c.engine.is_playing());
                s
            });
        }
        self.apply_audibility();
    }
    pub fn sampled(&self) -> Vec<Option<usize>> { self.channels.iter().map(|c| c.smp.as_ref().map(SampleSynth::set)).collect() }
    pub fn is_playing(&self) -> bool { self.channels.iter().any(|c| c.engine.is_playing()) }
    pub fn position(&self) -> Tick {
        self.channels.iter().find(|c| c.engine.is_playing()).or(self.channels.first()).map_or(0, |c| c.engine.position())
    }

    pub fn set_mute(&mut self, track: usize, on: bool) {
        if let Some(m) = self.muted.get_mut(track) { *m = on; }
        self.apply_audibility();
    }
    pub fn set_solo(&mut self, track: usize, on: bool) {
        if let Some(s) = self.soloed.get_mut(track) { *s = on; }
        self.apply_audibility();
    }
    /// Each channel's engine hears whether its channel sounds (text2midi's rule: muted, or another soloed, is silent).
    fn apply_audibility(&mut self) {
        let solo = self.soloed.iter().any(|&s| s);
        for (t, c) in self.channels.iter_mut().enumerate() {
            let on = !self.muted[t] && (!solo || self.soloed[t]);
            c.engine.set_mute(t, !on || c.smp.is_some());
            if let Some(s) = c.smp.as_mut() { s.set_audible(on); }
        }
    }

    /// A channel's settings (cleaned); false if there is no such channel.
    pub fn set_strip(&mut self, track: usize, s: Strip) -> bool {
        let Some(c) = self.channels.get_mut(track) else { return false };
        let s = s.clean();
        let fx = &mut c.fx;
        fx.set_param("eq_on", 1.0);
        fx.set_param("low_gain", s.low);
        fx.set_param("mid_gain", s.mid);
        fx.set_param("high_gain", s.high);
        fx.set_param("comp_on", if s.comp > 0.0 { 1.0 } else { 0.0 });
        fx.set_param("comp_threshold", -30.0 * s.comp);
        fx.set_param("comp_ratio", 1.0 + 3.0 * s.comp);
        fx.set_param("comp_makeup", 9.0 * s.comp);
        if !c.set.uses_strip() && s.uses_strip() { fx.reset(); }
        c.set = s;
        true
    }
    pub fn strips(&self) -> Vec<Strip> { self.channels.iter().map(|c| c.set).collect() }
    pub fn set_master(&mut self, db: f32) { self.master_db = finite(db, FLOOR_DB, MAX_DB, 0.0); }
    pub fn master(&self) -> f32 { self.master_db }

    /// Interleaved stereo frames. Never allocates.
    pub fn render(&mut self, out: &mut [f32]) {
        let frames = out.len() / 2;
        let mut done = 0;
        while done < frames {
            let n = (frames - done).min(BLOCK);
            self.pass(n);
            let (m0, m1) = (self.last_master, amp(self.master_db));
            for i in 0..n {
                let g = m0 + (m1 - m0) * (i + 1) as f32 / n as f32;
                out[(done + i) * 2] = soft_clip(self.sum[0][i] * g);
                out[(done + i) * 2 + 1] = soft_clip(self.sum[1][i] * g);
            }
            self.last_master = m1;
            done += n;
        }
        for s in out.iter_mut().skip(frames * 2) { *s = 0.0; }
    }

    /// `n` frames of every channel into `sum` (with the reverb's return).
    fn pass(&mut self, n: usize) {
        for b in self.sum.iter_mut().chain(self.send.iter_mut()) { b[..n].fill(0.0); }
        let centre = gains(0.0, PanLaw::Minus3).0;
        let mut wet = false;
        for c in self.channels.iter_mut() {
            let buf = &mut self.scratch[..n * 2];
            c.engine.render(buf);
            if let Some(s) = c.smp.as_mut() { s.render(buf); }
            for i in 0..n { self.io[0][i] = buf[i * 2]; self.io[1][i] = buf[i * 2 + 1]; }
            if c.set.uses_strip() { c.fx.process(&mut self.io, n); }
            let (pl, pr) = gains(c.set.pan, PanLaw::Minus3);
            let g = amp(c.set.gain_db);
            let to = [g * pl / centre, g * pr / centre, g * c.set.reverb];
            let from = c.last;
            wet |= to[2] > 0.0 || from[2] > 0.0;
            for i in 0..n {
                let k = (i + 1) as f32 / n as f32;
                let (l, r, s) = (from[0] + (to[0] - from[0]) * k, from[1] + (to[1] - from[1]) * k, from[2] + (to[2] - from[2]) * k);
                let (x, y) = (self.io[0][i], self.io[1][i]);
                let (x, y) = (if x.is_finite() { x } else { 0.0 }, if y.is_finite() { y } else { 0.0 });
                self.sum[0][i] += x * l;
                self.sum[1][i] += y * r;
                self.send[0][i] += x * s;
                self.send[1][i] += y * s;
            }
            c.last = to;
        }
        if wet { self.tail = self.rate as usize * 4; }          // the decay (1.6 s) well past −60 dB
        if self.tail > 0 {
            self.tail = self.tail.saturating_sub(n);
            self.reverb.process(&mut self.send, n);
            for i in 0..n { self.sum[0][i] += self.send[0][i]; self.sum[1][i] += self.send[1][i]; }
        }
    }
}

/// The mixer's volume and pan onto a piece fitted for the FM-1 (US-42): each channel finds its part by the track name
/// text2midi wrote ("<id> – <instrument>"); volume × fader × master (0..127), pan + the strip's pan × 63 (0..127).
/// Mute, solo and the effects stay Studio's (the FM-1 has its own mute / solo and effects). Changed channels are
/// listed in the report and the piece re-encoded; a flat mixer leaves the bytes as they were.
pub fn onto_fm1(f: &mut crate::fit::Fitted, ids: &[String], strips: &[Strip], master_db: f32) -> Result<(), String> {
    let mut changed = Vec::new();
    for (k, c) in f.piece.channels.iter_mut().enumerate() {
        let name = f.names.get(k).map(String::as_str).unwrap_or("");
        let id = name.split(" \u{2013} ").next().unwrap_or("");
        let Some(s) = ids.iter().position(|x| x == id).and_then(|i| strips.get(i)) else { continue };
        let vol = (f32::from(c.vol) * amp(s.gain_db) * amp(master_db)).round().clamp(0.0, 127.0) as u8;
        let pan = (f32::from(c.pan) + s.pan * 63.0).round().clamp(0.0, 127.0) as u8;
        if (vol, pan) != (c.vol, c.pan) {
            changed.push(format!("{id} volume {} → {vol}, pan {} → {pan}", c.vol, c.pan));
            (c.vol, c.pan) = (vol, pan);
        }
    }
    if !changed.is_empty() {
        f.bytes = crate::f1p::encode(&f.piece).map_err(|e| e.to_string())?;
        f.report.push(format!("from Studio's mixer: {}", changed.join("; ")));
    }
    Ok(())
}

/// Keeps the mix inside −1..1 without harsh clipping; also removes any NaN (as text2midi's engine does).
fn soft_clip(x: f32) -> f32 { if x.is_finite() { x.tanh() } else { 0.0 } }

#[cfg(test)]
#[path = "mixer_tests.rs"]
mod tests;
