"""Temperature waveforms (centi-degC) played through the DAC. dt_s = 0.01 means 100 Hz."""
import random
from dataclasses import dataclass


@dataclass(frozen=True)
class Point:
    t_s: float
    centi: int


def _count(duration_s: float, dt_s: float) -> int:
    return max(1, round(duration_s / dt_s))


def steady(centi: int, duration_s: float, dt_s: float = 0.01) -> list:
    return [Point(i * dt_s, centi) for i in range(_count(duration_s, dt_s))]


def ramp(c0: int, c1: int, duration_s: float, dt_s: float = 0.01) -> list:
    n = _count(duration_s, dt_s)
    if n == 1:
        return [Point(0.0, c0)]
    return [Point(i * dt_s, round(c0 + (c1 - c0) * i / (n - 1))) for i in range(n)]


def noisy(centi: int, amp_centi: int, duration_s: float, seed: int, dt_s: float = 0.01) -> list:
    rng = random.Random(seed)
    return [Point(i * dt_s, centi + rng.randint(-amp_centi, amp_centi))
            for i in range(_count(duration_s, dt_s))]


def spike(centi: int, spike_centi: int, at_s: float, width_s: float,
          duration_s: float, dt_s: float = 0.01) -> list:
    lo = round(at_s / dt_s)
    hi = lo + max(1, round(width_s / dt_s))
    return [Point(i * dt_s, spike_centi if lo <= i < hi else centi)
            for i in range(_count(duration_s, dt_s))]


def build(name: str) -> list:
    table = {
        "steady": lambda: steady(2500, 60),
        "heat": lambda: ramp(2500, 6000, 60),
        "cool": lambda: ramp(6000, 4000, 60),
        "hover": lambda: noisy(5000, 100, 60, seed=1),
        # exactly one ADC sample above the alarm threshold; the 8-sample average stays ~33 degC
        "disturb": lambda: spike(2500, 9000, at_s=10, width_s=0.01, duration_s=30),
        "unplug": lambda: steady(0, 10),   # 0 V -> sensor fault
    }
    return table[name]()
