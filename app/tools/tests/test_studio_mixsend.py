"""US-42: Studio's mixer volume and pan go to the FM-1 with Send (the fitted piece's channel volume / pan)."""
import math

from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser, open_piece  # noqa: F401

FITTED = "() => { const m = window.studioDesk.fitted(); return [Array.from(m.f1p), m.report.split('\\n')] }"


def half_up(x):
    return math.floor(x + 0.5)                                                       # as Rust's f32::round, for these values


def table(f1p):
    """(role byte, volume, pan) per channel, from the .f1p header (48 + 16 B per channel)."""
    return [(f1p[48 + 16 * k], f1p[48 + 16 * k + 2], f1p[48 + 16 * k + 3]) for k in range(f1p[5])]


def strip(f, track, **kw):
    return f.evaluate("([t, kw]) => window.studioDesk.call('strip', {track: t, ...kw})", [track, kw])


def ids(f):
    return [t["id"] for t in f.evaluate("() => window.studioDesk.call('view').tracks")]


def test_42_1_a_fader_and_pan_change_that_channels_volume_and_pan_on_the_fm1(studio):
    page, _, _ = studio()
    f = open_piece(page)
    flat, rep0 = f.evaluate(FITTED)
    before = table(flat)
    lead = ids(f).index("lead")
    strip(f, lead, gain_db=-6, pan=-0.5)
    mixed, rep = f.evaluate(FITTED)
    after = table(mixed)
    changed = [k for k in range(len(before)) if before[k] != after[k]]
    assert len(changed) == 1, (before, after)                                       # just the lead's channel
    k = changed[0]
    assert after[k][1] == half_up(before[k][1] * 10 ** (-6 / 20))                   # volume × −6 dB
    assert after[k][2] == max(0, min(127, half_up(before[k][2] - 0.5 * 63)))        # pan half left
    assert any(r.startswith("from Studio's mixer: lead volume") for r in rep) and not any("mixer" in r for r in rep0)


def test_42_1_the_master_fader_scales_every_channels_volume(studio):
    page, _, _ = studio()
    f = open_piece(page)
    before = table(f.evaluate(FITTED)[0])
    f.evaluate("() => window.studioDesk.call('master', {gain_db: -6})")
    after = table(f.evaluate(FITTED)[0])
    assert [a[1] for a in after] == [half_up(b[1] * 10 ** (-6 / 20)) for b in before]
    assert [a[2] for a in after] == [b[2] for b in before]                          # pan untouched


def test_42_2_effects_and_mute_stay_in_studio_and_values_clamp(studio):
    page, _, _ = studio()
    f = open_piece(page)
    flat = f.evaluate(FITTED)[0]
    for t in range(len(ids(f))):
        strip(f, t, low=12, mid=-12, high=6, comp=1, reverb=1)                       # effects: Studio's own
    f.evaluate("() => window.studioDesk.call('mix', {muted: [true, true, true, true], soloed: [], looping: false})")
    assert f.evaluate(FITTED)[0] == flat, "effects and mute leave the FM-1 piece byte for byte as it was"
    names = ids(f)
    strip(f, names.index("lead"), gain_db=6, pan=1)
    strip(f, names.index("chords"), gain_db=-60, pan=-1)
    f.evaluate("() => window.studioDesk.call('master', {gain_db: 6})")
    flat_t, t = table(flat), table(f.evaluate(FITTED)[0])
    moved = sorted(x[1:] for x in t if x not in flat_t)                            # master +6 dB: the rest go to 127 too
    assert (0, 1) in moved and (127, 127) in moved, moved                          # chords off, hard left (64 − 63); lead loudest, hard right
    assert all(x == (127, 64) for x in moved if x not in ((0, 1), (127, 127))), moved
    assert all(0 <= v <= 127 and 0 <= p <= 127 for _, v, p in t)
    assert sorted(x[1] for x in t) != sorted(x[1] for x in flat_t)
