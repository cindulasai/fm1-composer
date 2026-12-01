//! text2midi's window commands, served in the browser: what text2midi_v2's app/src-tauri/src/main.rs does with
//! `t2m-session` and `t2m-audio`, without Tauri, files or a sound device. One open piece and one audio engine.
//! Each command takes and returns JSON shaped as the Tauri command's arguments and result, so text2midi's own
//! window (its Svelte code, unchanged) talks to this through a small `invoke` stand-in.
use serde_json::{Value, json};
use crate::mixer::{Mixer, Strip};
use t2m_core::Brief;
use t2m_midi::TuningProfile;
use t2m_session::Session;

pub struct Desk {
    session: Session,
    engine: Mixer,
    loaded: bool,
    /// US-44: the last regenerate, for its one-step undo.
    regen: Option<crate::regen::Done>,
    /// US-43: the ruler's loop region (ticks), and whether Loop is on (text2midi's checkbox): the region, else the piece.
    region: Option<(i64, i64)>,
    looping: bool,
}

fn s(v: &Value, k: &str) -> Result<String, String> {
    v.get(k).and_then(Value::as_str).map(str::to_string).ok_or_else(|| format!("missing {k}"))
}
fn opt(v: &Value, k: &str) -> Option<String> { v.get(k).and_then(Value::as_str).map(str::to_string) }
fn n(v: &Value, k: &str) -> Result<u64, String> {
    v.get(k).and_then(Value::as_u64).ok_or_else(|| format!("missing {k}"))
}
fn b(v: &Value, k: &str) -> Result<bool, String> {
    v.get(k).and_then(Value::as_bool).ok_or_else(|| format!("missing {k}"))
}
fn bools(v: &Value, k: &str) -> Vec<bool> {
    v.get(k).and_then(Value::as_array).map(|a| a.iter().map(|x| x.as_bool().unwrap_or(false)).collect()).unwrap_or_default()
}
fn to<T: serde::Serialize>(x: T) -> Result<Value, String> { serde_json::to_value(x).map_err(|e| e.to_string()) }
fn brief_of(json: &str) -> Result<Brief, String> { Brief::from_json(json).map_err(|e| format!("not a brief: {e}")) }

/// text2midi's offline note, word for word (main.rs cloud_brief).
fn offline_note(why: Option<&str>) -> String {
    match why {
        None => "No AI model is set up, so the plain keyword reader was used (open Settings to choose one).".to_string(),
        Some(e) => format!("The language model did not help ({e}), so the plain keyword reader was used."),
    }
}

impl Desk {
    pub fn new(sample_rate: u32) -> Result<Desk, String> {
        Ok(Desk { session: Session::new().map_err(|e| e.to_string())?, engine: Mixer::new(sample_rate), loaded: false, regen: None, region: None, looping: false })
    }

    fn reload(&mut self) {
        if let Ok(piece) = self.session.piece() {
            let end = piece.end;
            self.engine.load(piece);
            self.loaded = true;
            self.apply_loop(end);
        }
    }

    /// US-43: the engine loops the region (clipped to the piece; one starting past its end is dropped) when Loop is on,
    /// else the whole piece; Loop off: no loop.
    fn apply_loop(&mut self, end: i64) {
        self.region = self.region.filter(|r| r.0 < end).map(|(f, t)| (f, t.min(end)));
        self.engine.set_loop(if self.looping { Some(self.region.unwrap_or((0, end))) } else { None });
    }

    /// One command: `cmd` with `args` (JSON) → its result (JSON), or the error text the window shows.
    /// AI commands take what the browser got from the model: `brief` (checked brief JSON) or `ai_error`.
    pub fn call(&mut self, cmd: &str, args: &str) -> Result<String, String> {
        let a: Value = if args.trim().is_empty() { json!({}) } else { serde_json::from_str(args).map_err(|e| e.to_string())? };
        let e = |x: t2m_session::SessionError| x.to_string();
        let out = match cmd {
            "gallery" => to(self.session.gallery())?,
            "open_example" => to(self.session.open_example(&s(&a, "id")?, n(&a, "seed")?).map_err(e)?)?,
            "open_prompt" => {
                let (text, seed) = (s(&a, "text")?, n(&a, "seed")?);
                match opt(&a, "brief") {
                    Some(brief) => json!({ "view": to(self.session.open_brief(brief_of(&brief)?, seed))?, "source": "cloud", "note": null }),
                    None => {
                        let view = self.session.open_prompt(&text, seed).map_err(e)?;
                        let note = a.get("asked").and_then(Value::as_bool).unwrap_or(false)
                            .then(|| offline_note(opt(&a, "ai_error").as_deref()));
                        json!({ "view": to(view)?, "source": "offline", "note": note })
                    }
                }
            }
            "make" => {
                let (text, seed) = (s(&a, "text")?, n(&a, "seed")?);
                let mut fresh = Session::new().map_err(|e| e.to_string())?;
                let (view, source) = match opt(&a, "brief") {
                    Some(brief) => (fresh.open_brief(brief_of(&brief)?, seed), "cloud"),
                    None => (fresh.open_prompt(&text, seed).map_err(e)?, "offline"),
                };
                let note = (source == "offline").then(|| offline_note(opt(&a, "ai_error").as_deref()));
                json!({ "json": fresh.save().map_err(e)?, "title": view.title, "gallery_id": view.gallery_id,
                        "seed": view.seed, "source": source, "note": note })
            }
            "view" => to(self.session.view().map_err(e)?)?,
            "takes" => to(self.session.takes(&s(&a, "track")?, opt(&a, "section").as_deref(), n(&a, "count")? as u8).map_err(e)?)?,
            "keep_take" => to(self.session.keep_take(&s(&a, "track")?, opt(&a, "section").as_deref(), n(&a, "take")? as u8).map_err(e)?)?,
            "reroll" => to(self.session.reroll(&s(&a, "track")?, opt(&a, "section").as_deref()).map_err(e)?)?,
            "reseed" => to(self.session.reseed(n(&a, "seed")?).map_err(e)?)?,
            "lock" => to(self.session.lock(&s(&a, "track")?, b(&a, "on")?).map_err(e)?)?,
            "undo" => to(self.session.undo().map_err(e)?)?,
            "redo" => to(self.session.redo().map_err(e)?)?,
            "save" => {
                let v = self.session.view().map_err(e)?;
                json!({ "json": self.session.save().map_err(e)?, "title": v.title, "gallery_id": v.gallery_id, "seed": v.seed })
            }
            "open_project" => to(self.session.open_project(&s(&a, "json")?).map_err(e)?)?,
            "play" => {
                let piece = self.session.piece().map_err(e)?;
                self.engine.load(piece);
                self.loaded = true;
                let sets = self.voices().map(|v| v.into_iter().map(|x| x.2).collect::<Vec<_>>()).unwrap_or_default();
                self.engine.set_sampled(&sets);   // US-36: the parts the FM-1 plays sampled, sampled here too
                let end = self.session.view().map_err(e)?.end;
                self.apply_loop(end);
                if let Some(t) = a.get("from").and_then(Value::as_i64) { self.engine.seek(t); }
                self.engine.play();
                self.transport()
            }
            "stop" => { self.engine.stop(); self.transport() }
            "transport" => self.transport(),
            "mix" => {
                let piece = self.session.piece().map_err(e)?;
                let (muted, soloed) = (bools(&a, "muted"), bools(&a, "soloed"));
                for t in 0..piece.tracks {
                    self.engine.set_mute(t, muted.get(t).copied().unwrap_or(false));
                    self.engine.set_solo(t, soloed.get(t).copied().unwrap_or(false));
                }
                self.looping = b(&a, "looping")?;
                self.apply_loop(piece.end);
                Value::Null
            }
            // Studio's mixer (US-41): one channel's fader / pan / EQ / compressor / reverb send, the master fader
            "strip" => {
                let t = n(&a, "track")? as usize;
                let st: Strip = serde_json::from_value(a.clone()).map_err(|e| format!("not a strip: {e}"))?;
                if !self.engine.set_strip(t, st) { return Err(format!("no channel {}", t + 1)); }
                json!({ "strips": to(self.engine.strips())?, "master": self.engine.master() })
            }
            "master" => {
                let db = a.get("gain_db").and_then(Value::as_f64).ok_or("missing gain_db")? as f32;
                self.engine.set_master(db);
                json!({ "strips": to(self.engine.strips())?, "master": self.engine.master() })
            }
            "voices" => {
                let v = self.voices()?;
                let note = if crate::samples::SETS.is_empty() && v.iter().any(|x| x.1.is_some_and(|s| crate::samples::SOUNDS.contains(&crate::sounds::NAMES[usize::from(s)]))) {
                    "This build has no sample tables: the FM-1's sampled sounds (PIANO, STRINGS, HORNS, VIBES, FLUTE, GRAIN pads, singers) play Studio's preview sound."
                } else { "" };
                json!({ "tracks": v.iter().map(|(id, snd, set)| json!({ "id": id, "sound": snd, "name": snd.map(|s| crate::sounds::NAMES[usize::from(s)]),
                                                                          "sampled": set.map(|i| crate::samples::SOUNDS[i]) })).collect::<Vec<_>>(),
                        "playing": self.engine.sampled().iter().map(|x| x.map(|i| crate::samples::SOUNDS[i])).collect::<Vec<_>>(), "note": note })
            }
            // US-44: regenerate bars from..=to of one part from take 1-3; its one-step undo; the bar lines
            "regen_bars" => {
                let take = u8::try_from(n(&a, "take")?).map_err(|_| "take is 1, 2 or 3".to_string())?;
                let done = crate::regen::regen_bars(&mut self.session, &s(&a, "track")?, n(&a, "from_bar")? as i64, n(&a, "to_bar")? as i64, take)?;
                self.regen = Some(done);
                to(self.session.view().map_err(e)?)?
            }
            "regen_undo" => {
                let done = self.regen.take().ok_or("nothing to undo")?;
                if let Err(x) = crate::regen::regen_undo(&mut self.session, &done) { self.regen = Some(done); return Err(x); }
                to(self.session.view().map_err(e)?)?
            }
            "bars" => to(crate::regen::bar_lines(&self.session)?)?,
            // US-43: the ruler's region {from, to} (ticks), or {} to clear it
            "loop" => {
                let end = self.session.view().map_err(e)?.end;
                match (a.get("from"), a.get("to")) {
                    (None, None) => self.region = None,
                    (Some(f), Some(t)) => match (f.as_i64(), t.as_i64()) {
                        (Some(f), Some(t)) if f >= 0 && t > f && f < end => self.region = Some((f, t.min(end))),
                        _ => return Err("not a region: from and to are ticks, from < to, inside the piece".into()),
                    },
                    _ => return Err("not a region: from and to are ticks, from < to, inside the piece".into()),
                }
                self.apply_loop(end);
                json!({ "region": self.region, "looping": self.looping })
            }
            "mixer" => json!({ "strips": to(self.engine.strips())?, "master": self.engine.master() }),
            other => return Err(format!("unknown command {other:?}")),
        };
        if !matches!(cmd, "play" | "stop" | "transport" | "mix" | "strip" | "master" | "mixer" | "voices" | "bars" | "loop" | "gallery" | "make" | "save" | "view" | "takes") {
            self.reload();
        }
        Ok(out.to_string())
    }

    fn transport(&self) -> Value { json!({ "playing": self.engine.is_playing(), "position": self.engine.position() }) }

    /// Interleaved stereo frames of the preview; silence while stopped.
    pub fn render(&mut self, out: &mut [f32]) { if self.loaded { self.engine.render(out) } else { out.fill(0.0) } }

    /// The open piece's MIDI, as text2midi exports it (`profile`: approx, mpe, tuning): (file name, bytes) each.
    pub fn export(&self, profile: &str) -> Result<Vec<(String, Vec<u8>)>, String> {
        let profile = match profile {
            "mpe" => TuningProfile::Mpe,
            "tuning" => TuningProfile::TuningFile,
            "approx" => TuningProfile::Approx12,
            other => return Err(format!("unknown profile {other:?}")),
        };
        Ok(self.session.export(profile, &[]).map_err(|e| e.to_string())?.files)
    }

    /// US-36: each track's FM-1 sound after Send (the same fit), and the sample set it plays, if any:
    /// (track id, sound id or None when the part is not on the FM-1, set).
    pub fn voices(&self) -> Result<Vec<(String, Option<u8>, Option<usize>)>, String> {
        let v = self.session.view().map_err(|e| e.to_string())?;
        let (_, f) = self.fitted(crate::POLY)?;
        Ok(v.tracks.iter().map(|t| {
            let k = f.names.iter().position(|n| n.split(" \u{2013} ").next() == Some(t.id.as_str()));
            let snd = k.and_then(|k| f.piece.channels.get(k)).map(|c| c.sound);
            (t.id.clone(), snd, snd.and_then(crate::samples::set_of_sound))
        }).collect())
    }

    /// The open piece fitted for the FM-1 (its approx MIDI, as fm1c convert reads it).
    pub fn fitted(&self, poly: usize) -> Result<(Vec<u8>, crate::fit::Fitted), String> {
        let v = self.session.view().map_err(|e| e.to_string())?;
        let midi = self.export("approx")?.into_iter().find(|f| f.0.ends_with(".mid")).map(|f| f.1)
            .ok_or("text2midi wrote no MIDI")?;
        let mut fitted = crate::fit::fit(&midi, &v.title, poly)?;
        let ids: Vec<String> = v.tracks.iter().map(|t| t.id.clone()).collect();
        crate::mixer::onto_fm1(&mut fitted, &ids, &self.engine.strips(), self.engine.master())?;   // US-42
        Ok((midi, fitted))
    }
}

