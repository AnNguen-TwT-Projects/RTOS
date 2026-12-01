from hil import bert, frame, link


def test_patterns_deterministic():
    a = bert.make_patterns(1, 10, 8)
    assert a == bert.make_patterns(1, 10, 8)
    assert a != bert.make_patterns(2, 10, 8)
    assert any(frame.SYNC in p for p in a)
    assert all(len(p) == 8 for p in a)


def test_stats_clean():
    s = [b"\x01\x02", b"\xFF"]
    st = bert.bit_error_stats(s, list(s))
    assert st["bit_errors"] == 0 and st["ber"] == 0.0 and st["bits_compared"] == 24


def test_stats_bit_flip():
    st = bert.bit_error_stats([b"\x00"], [b"\x03"])
    assert st["bit_errors"] == 2


def test_stats_lost_not_counted_as_bit_errors():
    st = bert.bit_error_stats([b"\x00", b"\x00"], [None, b"\x00"])
    assert st["frames_lost"] == 1 and st["bit_errors"] == 0 and st["bits_compared"] == 8


def test_stats_empty():
    st = bert.bit_error_stats([], [])
    assert st["ber"] == 0.0 and st["frames_sent"] == 0


class EchoLink:
    def __init__(self, silent=False):
        self.last, self.silent = None, silent

    def send(self, type_, payload=b""):
        assert type_ == frame.CMD_ECHO
        self.last = payload

    def wait_echo(self, timeout_s=1.0):
        return None if self.silent else self.last


def test_run_bert_with_fake_link():
    sent, rec = bert.run_bert(EchoLink(), 5, 8, seed=3)
    assert rec == sent
    sent, rec = bert.run_bert(EchoLink(silent=True), 5, 8, seed=3)
    assert rec == [None] * 5


class FakeSerial:
    def __init__(self, rx=b""):
        self.rx, self.tx = bytearray(rx), bytearray()

    @property
    def in_waiting(self):
        return len(self.rx)

    def write(self, b):
        self.tx += b

    def read(self, n):
        out, self.rx = bytes(self.rx[:n]), self.rx[n:]
        return out


def test_link_wait_echo_and_sample_decode():
    import struct
    sample = frame.encode(frame.SAMPLE, struct.pack("<IIhB", 7, 70000, 2510, 1))
    echo = frame.encode(frame.ECHO_REPLY, b"\xA5\x00")
    lk = link.Link(ser=FakeSerial(sample + echo))
    assert lk.wait_echo(0.5) == b"\xA5\x00"
    lk2 = link.Link(ser=FakeSerial(sample))
    assert lk2.next_frame(0.5) == link.Sample(7, 70000, 2510, 1)


def test_link_wait_echo_timeout_and_send():
    ser = FakeSerial()
    lk = link.Link(ser=ser)
    lk.send(frame.CMD_START)
    assert bytes(ser.tx) == frame.encode(frame.CMD_START, b"")
    assert lk.wait_echo(0.02) is None
