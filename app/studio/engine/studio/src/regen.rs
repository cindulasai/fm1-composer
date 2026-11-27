//! US-44: regenerate a bar range of one part, keeping the rest — through text2midi's public session API only
//! (decision 69): save the project, keep take `k` of the part in the sections covering the bars, splice the notes that
//! start inside the bars into the saved part (a note crossing the range's start or end is cut there), and reopen the
//! project with that part locked (open_project takes a locked part's notes exactly as saved). Bars are counted from 1
//! over the whole piece; each section's bars are its ticks over its bar count in the brief's form (any meter).
use serde_json::Value;
use t2m_session::Session;

/// What a regenerate did, for Studio's one-step undo: the project before and after (JSON).
pub struct Done { pub before: String, pub after: String }

fn err<E: std::fmt::Display>(e: E) -> String { e.to_string() }

/// Every bar's start tick, and the piece's end (bar k, from 1, is `[b[k-1], b[k])`).
pub fn bar_lines(s: &Session) -> Result<Vec<i64>, String> {
    let view = s.view().map_err(err)?;
    let project: Value = serde_json::from_str(&s.save().map_err(err)?).map_err(err)?;
    let brief = project["brief"]["form"].as_array().cloned().unwrap_or_default();
    let mut lines = vec![0];
    for sec in &view.sections {
        let bars = brief.iter().find(|b| b["id"] == sec.id.as_str()).and_then(|b| b["bars"].as_i64()).unwrap_or(1).max(1);
        for k in 1..=bars { lines.push(sec.start + (sec.end - sec.start) * k / bars); }
    }
    Ok(lines)
}

/// The bars `from ..= to` of `track` from take `take` (1 to 3); the part locked after.
pub fn regen_bars(s: &mut Session, track: &str, from: i64, to: i64, take: u8) -> Result<Done, String> {
    let view = s.view().map_err(err)?;
    let part = view.tracks.iter().find(|t| t.id == track).ok_or(format!("no part {track:?}"))?;
    if part.locked { return Err(format!("{track} is locked: unlock it first")); }
    if !(1..=3).contains(&take) { return Err("take is 1, 2 or 3".into()); }
    let lines = bar_lines(s)?;
    let bars = lines.len() as i64 - 1;
    if from < 1 || to < from || to > bars { return Err(format!("bars {from} to {to}: the piece has bars 1 to {bars}")); }
    let (a, b) = (lines[(from - 1) as usize], lines[to as usize]);
    let before = s.save().map_err(err)?;
    for sec in view.sections.iter().filter(|x| x.start < b && x.end > a) {
        if let Err(e) = s.keep_take(track, Some(&sec.id), take) {
            s.open_project(&before).map_err(err)?;                 // (back as it was)
            return Err(err(e));
        }
    }
    let fresh: Value = serde_json::from_str(&s.save().map_err(err)?).map_err(err)?;
    let mut project: Value = serde_json::from_str(&before).map_err(err)?;
    let notes_of = |p: &Value| -> Vec<Value> {
        p["score"]["tracks"].as_array().and_then(|t| t.iter().find(|x| x["id"] == track)).and_then(|t| t["notes"].as_array().cloned()).unwrap_or_default()
    };
    let cut = |mut n: Value, end: i64| -> Value {
        let start = n["start"].as_i64().unwrap_or(0);
        if n["dur"].as_i64().unwrap_or(0) + start > end { n["dur"] = Value::from((end - start).max(1)); }
        n
    };
    let start_of = |n: &Value| n["start"].as_i64().unwrap_or(0);
    let mut notes: Vec<Value> = notes_of(&project).into_iter().filter(|n| start_of(n) < a).map(|n| cut(n, a)).collect();
    notes.extend(notes_of(&fresh).into_iter().filter(|n| (a..b).contains(&start_of(n))).map(|n| cut(n, b)));
    notes.extend(notes_of(&project).into_iter().filter(|n| start_of(n) >= b));
    notes.sort_by_key(start_of);
    if let Some(t) = project["score"]["tracks"].as_array_mut().and_then(|t| t.iter_mut().find(|x| x["id"] == track)) {
        t["notes"] = Value::from(notes);
    }
    if let Some(l) = project["locked"].as_array_mut() && !l.iter().any(|x| x == track) { l.push(Value::from(track)); }
    let json = project.to_string();
    if let Err(e) = s.open_project(&json) {
        s.open_project(&before).map_err(err)?;
        return Err(err(e));
    }
    Ok(Done { before, after: s.save().map_err(err)? })
}

/// Studio's undo of the last regenerate: only while the piece is as it left it.
pub fn regen_undo(s: &mut Session, done: &Done) -> Result<(), String> {
    if s.save().map_err(err)? != done.after { return Err("the piece changed since: nothing to undo".into()); }
    s.open_project(&done.before).map(|_| ()).map_err(err)
}

#[cfg(test)]
#[path = "regen_tests.rs"]
mod tests;
