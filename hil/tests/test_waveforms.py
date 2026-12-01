from hil import waveforms as w
from hil.tests.helpers import raises


def test_steady_length():
    pts = w.steady(2500, 1.0)
    assert len(pts) == 100 and all(p.centi == 2500 for p in pts)


def test_ramp_endpoints():
    pts = w.ramp(2500, 6000, 1.0)
    assert pts[0].centi == 2500 and pts[-1].centi == 6000
    assert all(a.centi <= b.centi for a, b in zip(pts, pts[1:]))


def test_noisy_bounded_and_deterministic():
    a = w.noisy(5000, 100, 1.0, seed=1)
    assert all(4900 <= p.centi <= 5100 for p in a)
    assert a == w.noisy(5000, 100, 1.0, seed=1)
    assert a != w.noisy(5000, 100, 1.0, seed=2)


def test_spike_window():
    pts = w.spike(2500, 9000, at_s=0.10, width_s=0.02, duration_s=0.5)
    hit = [p for p in pts if p.centi == 9000]
    assert len(hit) == 2
    assert all(0.10 - 1e-9 <= p.t_s < 0.12 - 1e-9 for p in hit)
    assert all(p.centi == 2500 for p in pts if p not in hit)


def test_build_all_scenarios():
    for n in ["steady", "heat", "cool", "hover", "disturb", "unplug"]:
        assert w.build(n)
    assert all(p.centi == 0 for p in w.build("unplug"))


def test_disturb_single_sample_above_threshold():
    pts = w.build("disturb")
    assert [p.centi for p in pts].count(9000) == 1
    assert all(p.centi == 2500 for p in pts if p.centi != 9000)
    assert 9000 > 5000


def test_unknown_name():
    with raises(KeyError):
        w.build("nope")
