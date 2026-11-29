//! 44.1 / 44.3: regenerate a bar range, against an independent session doing the same take.
use super::*;

fn open(id: &str) -> Session { let mut s = Session::new().unwrap(); s.open_example(id, 1).unwrap(); s }
fn notes(s: &Session, track: &str) -> Vec<(i64, i64, f64)> { s.view().unwrap().tracks.into_iter().find(|t| t.id == track).unwrap().notes }
fn others(s: &Session, track: &str) -> Vec<(String, Vec<(i64, i64, f64)>)> {
    s.view().unwrap().tracks.into_iter().filter(|t| t.id != track).map(|t| (t.id, t.notes)).collect()
}

#[test]
fn test_44_1_inside_from_the_take_outside_as_before_others_untouched_undo_exact() {
    for (id, track, from, to, take) in [("funk-classic-1", "lead", 5, 8, 2), ("hiphop-lofi-1", "chords", 2, 3, 1), ("jazz-swing-1", "lead", 1, 4, 3)] {
        let mut s = open(id);
        let lines = bar_lines(&s).unwrap();
        let (a, b) = (lines[from - 1], lines[to]);
        let old = notes(&s, track);
        let rest = others(&s, track);
        let project0 = s.save().unwrap();
        let mut t = open(id);                                   // the take, as text2midi makes it
        for sec in t.view().unwrap().sections.iter().filter(|x| x.start < b && x.end > a) { t.keep_take(track, Some(&sec.id), take).unwrap(); }
        let fresh = notes(&t, track);
        let done = regen_bars(&mut s, track, from as i64, to as i64, take).unwrap();
        let got = notes(&s, track);
        let cut = |n: &(i64, i64, f64), end: i64| (n.0, if n.0 + n.1 > end { (end - n.0).max(1) } else { n.1 }, n.2);
        let mut want: Vec<_> = old.iter().filter(|n| n.0 < a).map(|n| cut(n, a)).collect();
        want.extend(fresh.iter().filter(|n| (a..b).contains(&n.0)).map(|n| cut(n, b)));
        want.extend(old.iter().filter(|n| n.0 >= b).cloned());
        want.sort_by(|x, y| x.0.cmp(&y.0).then(x.2.total_cmp(&y.2)));
        let mut got_sorted = got.clone();
        got_sorted.sort_by(|x, y| x.0.cmp(&y.0).then(x.2.total_cmp(&y.2)));
        assert_eq!(got_sorted, want, "{id} {track}: inside from take {take}, outside as before");
        assert_ne!(got, old, "{id} {track}: something changed");
        assert_eq!(others(&s, track), rest, "{id}: every other part unchanged");
        assert!(s.view().unwrap().tracks.iter().find(|x| x.id == track).unwrap().locked, "locked after");
        regen_undo(&mut s, &done).unwrap();
        assert_eq!(s.save().unwrap(), project0, "{id}: undo puts it back exactly");
    }
}

#[test]
fn test_44_3_refusals_leave_the_piece_untouched() {
    let mut s = open("funk-classic-1");
    let bars = bar_lines(&s).unwrap().len() as i64 - 1;
    let p0 = s.save().unwrap();
    for (track, from, to, take, why) in [("lead", 0, 2, 1, "the piece has bars 1 to"), ("lead", 3, 2, 1, "the piece has bars 1 to"),
                                         ("lead", 1, bars + 1, 1, "the piece has bars 1 to"), ("lead", 1, 2, 0, "take is 1, 2 or 3"),
                                         ("lead", 1, 2, 4, "take is 1, 2 or 3"), ("nope", 1, 2, 1, "no part \"nope\"")] {
        let e = regen_bars(&mut s, track, from, to, take).err().unwrap_or_default();
        assert!(e.contains(why), "{track} {from}-{to} take {take}: {e}");
        assert_eq!(s.save().unwrap(), p0, "refused: untouched");
    }
    s.lock("bass", true).unwrap();
    let p1 = s.save().unwrap();
    assert_eq!(regen_bars(&mut s, "bass", 1, 2, 1).err().unwrap(), "bass is locked: unlock it first");
    assert_eq!(s.save().unwrap(), p1);
    let done = regen_bars(&mut s, "lead", bars, bars, 1).unwrap();       // the last bar
    s.reroll("chords", None).unwrap();                                   // the piece changes elsewhere
    let p2 = s.save().unwrap();
    assert_eq!(regen_undo(&mut s, &done).err().unwrap(), "the piece changed since: nothing to undo");
    assert_eq!(s.save().unwrap(), p2);
}

#[test]
fn test_44_3_the_same_range_twice_and_an_empty_take_and_a_project_file() {
    let mut s = open("funk-classic-1");
    regen_bars(&mut s, "lead", 5, 8, 2).unwrap();
    s.lock("lead", false).unwrap();
    regen_bars(&mut s, "lead", 5, 8, 1).unwrap();                        // as asked: take 1 of those bars now
    let mut t = open("funk-classic-1");
    regen_bars(&mut t, "lead", 5, 8, 1).unwrap();
    let inside = |s: &Session| { let l = bar_lines(s).unwrap(); notes(s, "lead").into_iter().filter(|n| (l[4]..l[8]).contains(&n.0)).collect::<Vec<_>>() };
    assert_eq!(inside(&s), inside(&t));
    let mut d = Session::new().unwrap();                                  // a project file opened, then regenerated
    d.open_project(&s.save().unwrap()).unwrap();
    d.lock("lead", false).unwrap();
    assert!(regen_bars(&mut d, "lead", 1, 2, 3).is_ok());
    let mut e = open("funk-classic-1");                                   // bars where the lead has no notes (it comes in at bar 5)
    let before = notes(&e, "lead").len();
    regen_bars(&mut e, "lead", 1, 2, 1).unwrap();
    let l = bar_lines(&e).unwrap();
    assert_eq!(notes(&e, "lead").iter().filter(|n| n.0 >= l[2]).count(), before, "the rest as it was");
}

#[test]
fn test_44_1_regenerated_with_another_part_locked_it_locks_too_once() {
    let mut s = open("funk-classic-1");
    s.lock("bass", true).unwrap();
    regen_bars(&mut s, "lead", 2, 3, 1).unwrap();
    let locked: Vec<String> = s.view().unwrap().tracks.into_iter().filter(|t| t.locked).map(|t| t.id).collect();
    assert_eq!(locked, ["lead", "bass"], "the regenerated part locks beside the one already locked");
    let p: serde_json::Value = serde_json::from_str(&s.save().unwrap()).unwrap();
    let n = p["locked"].as_array().unwrap().iter().filter(|x| *x == "lead").count();
    assert_eq!(n, 1, "lead locked once");
}
