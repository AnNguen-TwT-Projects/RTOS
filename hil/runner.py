"""Scenario runners. `gpio` needs clear() and rising_edges() -> list[int ns]; `clock` is the time module."""
import time

from hil import frame, link, measure, scenarios, waveforms

ALERT_THRESHOLD_CENTI = 5000
SETTLE_S = 0.5


class AlertGpio:
    """Records rising edges of ALERT_OUT with time.monotonic_ns() (lgpio, Pi only)."""

    def __init__(self, pin: int, chip: int = 0):
        import lgpio
        self._lgpio = lgpio
        self._h = lgpio.gpiochip_open(chip)
        lgpio.gpio_claim_alert(self._h, pin, lgpio.RISING_EDGE)
        self._edges = []
        self._cb = lgpio.callback(self._h, pin, lgpio.RISING_EDGE,
                                  lambda *_: self._edges.append(time.monotonic_ns()))

    def clear(self):
        self._edges.clear()

    def rising_edges(self):
        return list(self._edges)

    def close(self):
        self._cb.cancel()
        self._lgpio.gpiochip_close(self._h)


def summarize(items: list, gpio) -> dict:
    samples = [i for i in items if isinstance(i, link.Sample)]
    alerts = [i for i in items if isinstance(i, link.Alert)]
    valid = [s.temp_centi for s in samples if not s.flags & frame.FLAG_SENSOR_FAULT]
    alarm_changes = sum(1 for a, b in zip(samples, samples[1:])
                        if (a.flags & frame.FLAG_ALARM) != (b.flags & frame.FLAG_ALARM))
    res = {
        "samples": [{"seq": s.seq, "t_us": s.t_us, "temp_centi": s.temp_centi, "flags": s.flags}
                    for s in samples],
        "period": measure.period_stats([s.t_us for s in samples], [s.seq for s in samples]),
        "temp": measure.temp_stats(valid),
        "alerts": len(alerts),
        "alarm_changes": alarm_changes,
        "fault_samples": len(samples) - len(valid),
        "alert_latency_us": None,
        "edge_ok": None,
    }
    if alerts:
        a = alerts[0]
        res["alert_latency_us"] = measure.alert_latency_us(a.t_cross_us, a.t_alert_us)
        edges = gpio.rising_edges()
        if edges:
            res["edge_ok"] = measure.edge_after_alert_ok(edges[0], a.rx_ns)
        else:
            res["edge_ok"] = False
    return res


def run_scenario(link_, gpio, name: str, clock=time) -> dict:
    """lm35 mode: the operator acts on the sensor (instruction printed), Pi records."""
    sc = scenarios.SCENARIOS[name]
    print(f"[{name}] {sc.thao_tac} ({sc.duration_s} s). Kiểm: {sc.kiem}")
    gpio.clear()
    link_.send(frame.CMD_START)
    items = []
    end = clock.monotonic_ns() + int(sc.duration_s * 1e9)
    while clock.monotonic_ns() < end:
        items.extend(link_.poll())
    link_.send(frame.CMD_STOP)
    return summarize(items, gpio)


def run_dac_scenario(link_, gpio, dac, name: str, clock=time) -> dict:
    """DAC mode: play waveform `name`. A DacError (NACK) aborts the scenario and propagates."""
    points = waveforms.build(name)
    gpio.clear()
    link_.send(frame.CMD_START)
    items = []
    cross_index = None
    t0 = clock.monotonic_ns()
    for idx, p in enumerate(points):
        wait = (t0 + int(p.t_s * 1e9) - clock.monotonic_ns()) / 1e9
        if wait > 0:
            clock.sleep(wait)
        dac.write_centi(p.centi)                 # raises DacError: stop, never continue blind
        if cross_index is None and p.centi >= ALERT_THRESHOLD_CENTI:
            cross_index = idx
        items.extend(link_.poll())
    end = clock.monotonic_ns() + int(SETTLE_S * 1e9)
    while clock.monotonic_ns() < end:
        items.extend(link_.poll())
        clock.sleep(0.01)
    link_.send(frame.CMD_STOP)
    res = summarize(items, gpio)
    tail_pts = points[-max(1, len(points) // 5):]
    res["setpoint_centi_mean"] = round(sum(p.centi for p in tail_pts) / len(tail_pts))
    tail_s = res["samples"][-max(1, len(res["samples"]) // 5):]
    tail_valid = [s["temp_centi"] for s in tail_s if not s["flags"] & frame.FLAG_SENSOR_FAULT]
    res["tail_mean_reported"] = measure.temp_stats(tail_valid)["mean"] if tail_valid else None
    res["cross_write_index"] = cross_index
    return res
