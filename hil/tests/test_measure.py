from hil import measure as m


def test_period_stats_ideal():
    t = [i * 10000 for i in range(100)]
    st = m.period_stats(t, list(range(100)))
    assert st["max_jitter_us"] == 0 and st["dropped"] == 0 and st["mean_us"] == 10000


def test_period_stats_jitter():
    t = [0, 10000, 20800, 30800]
    assert m.period_stats(t, [0, 1, 2, 3])["max_jitter_us"] == 800


def test_dropped_from_seq_gap():
    assert m.period_stats([0, 10000, 30000], [5, 6, 8])["dropped"] == 1


def test_temp_stats():
    assert m.temp_stats([2500, 2530, 2480])["p2p"] == 50


def test_ref_error():
    assert m.ref_error(2530, 2500) == 30


def test_alert_latency():
    assert m.alert_latency_us(1000, 31000) == 30000


def test_edge_after_alert():
    assert m.edge_after_alert_ok(1_000_000_000, 1_020_000_000)          # 20 ms before frame
    assert not m.edge_after_alert_ok(1_020_000_000, 1_000_000_000)      # after the frame
    assert not m.edge_after_alert_ok(1_000_000_000, 1_150_000_000)      # > 100 ms before
