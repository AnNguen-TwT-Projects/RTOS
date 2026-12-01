"""Pure measurement helpers. Times are microseconds from the STM32's own 1 MHz counter."""

NOMINAL_PERIOD_US = 10000


def period_stats(t_us: list, seq: list, nominal_us: int = NOMINAL_PERIOD_US) -> dict:
    diffs = []
    dropped = 0
    jitter = 0
    for i in range(1, len(t_us)):
        gap = seq[i] - seq[i - 1]
        if gap > 1:
            dropped += gap - 1
        elif gap == 1:
            d = t_us[i] - t_us[i - 1]
            diffs.append(d)
            jitter = max(jitter, abs(d - nominal_us))
    mean = round(sum(diffs) / len(diffs)) if diffs else 0
    return {"mean_us": mean, "max_jitter_us": jitter, "dropped": dropped}


def temp_stats(temps: list) -> dict:
    if not temps:
        return {"mean": 0, "p2p": 0}
    return {"mean": round(sum(temps) / len(temps)), "p2p": max(temps) - min(temps)}


def ref_error(mean_centi: int, ref_centi: int) -> int:
    return abs(mean_centi - ref_centi)


def alert_latency_us(t_cross_us: int, t_alert_us: int) -> int:
    return t_alert_us - t_cross_us


def edge_after_alert_ok(t_edge_ns: int, t_frame_ns: int, max_ms: int = 100) -> bool:
    """The ALERT_OUT rising edge must come before the ALERT frame, within max_ms."""
    delta = t_frame_ns - t_edge_ns
    return 0 <= delta <= max_ms * 1_000_000
