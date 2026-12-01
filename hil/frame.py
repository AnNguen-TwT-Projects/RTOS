"""UART frame: 0xA5, type, len, payload[len], crc8(type, len, payload). Mirrors firmware/app/frame.c."""

SYNC = 0xA5
MAX_PAYLOAD = 32

SAMPLE = 0x01        # seq u32, t_us u32, temp_centi i16, flags u8
ALERT = 0x02         # t_cross_us u32, t_alert_us u32, temp_centi i16
CMD_START = 0x10
CMD_STOP = 0x11
CMD_READ_LOG = 0x12
LOG_RECORD = 0x13
CMD_ERASE_LOG = 0x14
CMD_LOAD = 0x15
CMD_ECHO = 0x16
ECHO_REPLY = 0x17

FLAG_ALARM = 0x01
FLAG_SENSOR_FAULT = 0x02
FLAG_QUEUE_OVERFLOW = 0x04


def crc8(data: bytes) -> int:
    """CRC-8, poly 0x07, init 0 (bit-by-bit, same as C)."""
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c


def encode(type_: int, payload: bytes = b"") -> bytes:
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too long")
    body = bytes([type_, len(payload)]) + bytes(payload)
    return bytes([SYNC]) + body + bytes([crc8(body)])


class Parser:
    """Byte-at-a-time parser; resyncs after garbage or bad CRC without losing a following frame."""

    def __init__(self):
        self._raw = bytearray()
        self._replay = 0
        self.crc_errors = 0

    def feed(self, byte: int):
        raw = self._raw
        if not raw:
            if byte == SYNC:
                raw.append(byte)
            return None
        raw.append(byte)
        n = len(raw)
        if n >= 3:
            ln = raw[2]
            if ln > MAX_PAYLOAD:
                return self._fail()
            if n == ln + 4:
                if crc8(bytes(raw[1:n - 1])) == byte:
                    result = (raw[1], bytes(raw[3:3 + ln]))
                    raw.clear()
                    return result
                if not self._replay:
                    self.crc_errors += 1
                return self._fail()
        return None

    def _fail(self):
        tail = bytes(self._raw[1:])     # drop the false sync byte, replay the rest
        self._raw.clear()
        self._replay += 1
        try:
            for b in tail:
                r = self.feed(b)
                if r is not None:
                    return r
        finally:
            self._replay -= 1
        return None
