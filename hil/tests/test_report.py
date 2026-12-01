import copy
import csv
import os
import tempfile

from hil import report

GOOD = {
    "period": {"mean_us": 10000, "max_jitter_us": 200, "dropped": 0},
    "temp": {"mean": 2500, "p2p": 20},
    "alert_latency_us": 30000,
    "ref_error": 30,
    "log_match": True,
    "bert": {"frames_sent": 4000, "frames_lost": 0, "bits_compared": 1_024_000, "bit_errors": 0},
    "stm_rx_ok": 4000,
    "stm_crc_err": 0,
    "dac_tracking": {"mean_reported": 2520, "setpoint": 2500},
    "la_latency_s": 0.04,
}


def status(results):
    return {n: ok for n, ok, _ in report.evaluate(results)}


def test_evaluate_pass():
    st = status(GOOD)
    assert st and all(st.values())


def test_evaluate_fail_each():
    cases = [
        (lambda r: r["period"].update(max_jitter_us=1000), "period_jitter"),
        (lambda r: r["period"].update(dropped=1), "dropped_samples"),
        (lambda r: r["temp"].update(p2p=50), "noise_p2p"),
        (lambda r: r.update(alert_latency_us=50000), "alert_latency_stm"),
        (lambda r: r.update(ref_error=100), "ref_error"),
        (lambda r: r.update(log_match=False), "flash_log_match"),
        (lambda r: r["bert"].update(bit_errors=1), "bit_errors"),
        (lambda r: r["bert"].update(frames_lost=1), "bit_errors"),
        (lambda r: r["bert"].update(bits_compared=999_999), "bit_errors"),
        (lambda r: r.update(stm_rx_ok=3999), "stm_counters_match"),
        (lambda r: r["dac_tracking"].update(setpoint=2400), "dac_tracking_error"),
        (lambda r: r.update(la_latency_s=0.06), "alert_latency_la"),
    ]
    for mutate, name in cases:
        r = copy.deepcopy(GOOD)
        mutate(r)
        st = status(r)
        assert st[name] is False, name
        assert [n for n, ok in st.items() if not ok] == [name], name


def test_evaluate_bit_errors_pass_and_fail():
    r = copy.deepcopy(GOOD)
    r["bert"]["bits_compared"] = 1_000_000
    assert status(r)["bit_errors"] is True


def test_evaluate_stm_counters():
    r = copy.deepcopy(GOOD)
    r["stm_rx_ok"], r["stm_crc_err"] = 3990, 10
    assert status(r)["stm_counters_match"] is True
    r["stm_crc_err"] = 11
    assert status(r)["stm_counters_match"] is False


def test_evaluate_dac_tracking_boundary():
    r = copy.deepcopy(GOOD)
    r["dac_tracking"] = {"mean_reported": 2599, "setpoint": 2500}
    assert status(r)["dac_tracking_error"] is True
    r["dac_tracking"] = {"mean_reported": 2600, "setpoint": 2500}
    assert status(r)["dac_tracking_error"] is False


def test_evaluate_la_latency_none_skipped():
    r = copy.deepcopy(GOOD)
    r["la_latency_s"] = None
    checks = report.evaluate(r)
    row = [c for c in checks if c[0] == "alert_latency_la"][0]
    assert row[2].startswith("bỏ qua")
    assert report.overall_pass(checks)


def test_write_report_roundtrip():
    raw = {"samples": [{"seq": i, "t_us": i * 10000, "temp_centi": 2500, "flags": 0} for i in range(5)]}
    with tempfile.TemporaryDirectory() as tmp:
        txt, csv_path = report.write_report(os.path.join(tmp, "rep"), report.evaluate(GOOD), raw)
        rows = list(csv.reader(open(csv_path, encoding="utf-8")))
        assert rows[0] == ["seq", "t_us", "temp_centi", "flags"] and len(rows) == 6
        assert "ĐẠT" in open(txt, encoding="utf-8").read()
