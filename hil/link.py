"""UART link to the STM32. pyserial is imported lazily; tests inject a fake `ser`."""
import struct
import time
from collections import deque
from dataclasses import dataclass, field

from hil import frame


@dataclass(frozen=True)
class Sample:
    seq: int
    t_us: int
    temp_centi: int
    flags: int


@dataclass(frozen=True)
class Alert:
    t_cross_us: int
    t_alert_us: int
    temp_centi: int
    rx_ns: int = field(default=0, compare=False)   # Pi monotonic time the frame arrived


@dataclass(frozen=True)
class LogRecord:
    seq: int
    t_us: int
    temp_centi: int
    flags: int


@dataclass(frozen=True)
class EchoReply:
    payload: bytes


def decode(type_: int, payload: bytes, rx_ns: int = 0):
    try:
        if type_ == frame.SAMPLE and len(payload) == 11:
            return Sample(*struct.unpack("<IIhB", payload))
        if type_ == frame.ALERT and len(payload) == 10:
            return Alert(*struct.unpack("<IIh", payload), rx_ns=rx_ns)
        if type_ == frame.LOG_RECORD and len(payload) == 11:
            return LogRecord(*struct.unpack("<IIhB", payload))
        if type_ == frame.ECHO_REPLY:
            return EchoReply(bytes(payload))
    except struct.error:
        return None
    return None


class Link:
    def __init__(self, port: str = "/dev/serial0", baud: int = 115200, ser=None):
        if ser is None:
            import serial
            ser = serial.Serial(port, baud, timeout=0.01)
        self._ser = ser
        self._parser = frame.Parser()
        self._q = deque()

    @property
    def crc_errors(self) -> int:
        return self._parser.crc_errors

    def send(self, type_: int, payload: bytes = b"") -> None:
        self._ser.write(frame.encode(type_, payload))

    def _fill(self) -> int:
        n = max(1, getattr(self._ser, "in_waiting", 0))
        data = self._ser.read(n)
        for b in data:
            r = self._parser.feed(b)
            if r is not None:
                obj = decode(r[0], r[1], time.monotonic_ns())
                if obj is not None:
                    self._q.append(obj)
        return len(data)

    def poll(self) -> list:
        """Read whatever is available now and return all parsed items."""
        self._fill()
        items = list(self._q)
        self._q.clear()
        return items

    def next_frame(self, timeout_s: float):
        deadline = time.monotonic() + timeout_s
        while True:
            if self._q:
                return self._q.popleft()
            if time.monotonic() >= deadline:
                return None
            if self._fill() == 0:
                time.sleep(0.0005)

    def frames(self, duration_s: float):
        deadline = time.monotonic() + duration_s
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return
            item = self.next_frame(remaining)
            if item is not None:
                yield item

    def wait_echo(self, timeout_s: float = 1.0):
        """Payload of the next EchoReply, or None on timeout (other frames are discarded)."""
        deadline = time.monotonic() + timeout_s
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return None
            item = self.next_frame(remaining)
            if isinstance(item, EchoReply):
                return item.payload
