from hil import dac, frame, link, runner
from hil.tests.helpers import FakeClock, raises


class FakeGpio:
    def __init__(self, edges=()):
        self.edges = list(edges)

    def clear(self):
        pass

    def rising_edges(self):
        return list(self.edges)


class FakeLink:
    def __init__(self):
        self.n = 0
        self.sent = []

    def send(self, type_, payload=b""):
        self.sent.append(type_)

    def poll(self):
        self.n += 1
        return [link.Sample(self.n, self.n * 10000, 2500, 0)]


class FakeDac:
    def __init__(self, fail_at=None):
        self.calls, self.fail_at = [], fail_at

    def write_centi(self, centi):
        if self.fail_at is not None and len(self.calls) + 1 == self.fail_at:
            raise dac.DacError("nack")
        self.calls.append(centi)


def test_run_dac_scenario_unplug():
    d, lk = FakeDac(), FakeLink()
    res = runner.run_dac_scenario(lk, FakeGpio(), d, "unplug", clock=FakeClock())
    assert len(d.calls) == 1000 and set(d.calls) == {0}
    assert res["setpoint_centi_mean"] == 0
    assert res["period"]["dropped"] == 0
    assert lk.sent[0] == frame.CMD_START and lk.sent[-1] == frame.CMD_STOP


def test_run_dac_scenario_steady_tracking():
    res = runner.run_dac_scenario(FakeLink(), FakeGpio(), FakeDac(), "steady", clock=FakeClock())
    assert res["setpoint_centi_mean"] == 2500 and res["tail_mean_reported"] == 2500


def test_run_dac_scenario_stops_on_nack():
    d = FakeDac(fail_at=5)
    with raises(dac.DacError):
        runner.run_dac_scenario(FakeLink(), FakeGpio(), d, "heat", clock=FakeClock())
    assert len(d.calls) == 4


def test_heat_cross_write_index():
    res = runner.run_dac_scenario(FakeLink(), FakeGpio(), FakeDac(), "heat", clock=FakeClock())
    pts = __import__("hil.waveforms", fromlist=["x"]).build("heat")
    assert pts[res["cross_write_index"]].centi >= 5000
    assert pts[res["cross_write_index"] - 1].centi < 5000


def test_summarize_alert_edge_and_latency():
    items = [link.Sample(1, 0, 4900, 0), link.Sample(2, 10000, 5000, 1),
             link.Alert(1000, 31000, 5000, rx_ns=2_000_000_000)]
    ok = runner.summarize(items, FakeGpio([1_990_000_000]))
    assert ok["alert_latency_us"] == 30000 and ok["edge_ok"] is True and ok["alarm_changes"] == 1
    bad = runner.summarize(items, FakeGpio([]))
    assert bad["edge_ok"] is False


def test_summarize_no_alert():
    res = runner.summarize([link.Sample(1, 0, 2500, 0)], FakeGpio())
    assert res["alert_latency_us"] is None and res["edge_ok"] is None


def test_summarize_faults_excluded_from_temp():
    items = [link.Sample(1, 0, 2500, 0), link.Sample(2, 10000, 0, frame.FLAG_SENSOR_FAULT)]
    res = runner.summarize(items, FakeGpio())
    assert res["fault_samples"] == 1 and res["temp"]["p2p"] == 0
