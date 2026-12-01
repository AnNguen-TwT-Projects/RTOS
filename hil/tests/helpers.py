"""Test helpers that work with or without pytest."""
from contextlib import contextmanager


@contextmanager
def raises(exc):
    try:
        yield
    except exc:
        return
    raise AssertionError(f"{exc.__name__} was not raised")


class FakeClock:
    """Virtual time: sleep() just advances the clock."""

    def __init__(self):
        self.now_ns = 0

    def monotonic_ns(self):
        return self.now_ns

    def sleep(self, s):
        self.now_ns += int(s * 1e9)
