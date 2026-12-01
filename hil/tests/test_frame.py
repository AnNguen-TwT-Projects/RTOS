from hil import frame


def feed_all(parser, data):
    return [r for r in (parser.feed(b) for b in data) if r is not None]


def test_frame_vector():
    assert frame.encode(0x01, bytes([0x12, 0x34])) == bytes.fromhex("A50102123431")
    assert frame.crc8(b"123456789") == 0xF4


def test_parser_resync():
    p = frame.Parser()
    junk = bytes([0x00, 0x13, 0xA5, 0x01, 0x05, 0x77, 0x99, 0xFE] + list(range(1, 13)))
    got = feed_all(p, junk + frame.encode(0x01, b"\x12\x34"))
    assert got == [(0x01, b"\x12\x34")]


def test_parser_fake_sync_swallowing_real_frame():
    p = frame.Parser()
    got = feed_all(p, bytes([0xA5, 0x01, 0x05]) + frame.encode(0x01, b"\x12\x34"))
    assert got == [(0x01, b"\x12\x34")]


def test_bad_crc_dropped_next_ok_and_counted():
    p = frame.Parser()
    bad = bytearray(frame.encode(0x01, b"\x09\x08"))
    bad[-1] ^= 0xFF
    assert feed_all(p, bytes(bad)) == []
    assert p.crc_errors == 1
    assert feed_all(p, frame.encode(0x02, b"\x09\x08")) == [(0x02, b"\x09\x08")]
    assert p.crc_errors == 1


def test_payload_with_sync_byte():
    p = frame.Parser()
    assert feed_all(p, frame.encode(frame.CMD_ECHO, b"\xA5\xA5\xA5")) == [(0x16, b"\xA5\xA5\xA5")]


def test_oversize_len_rejected_then_recovers():
    p = frame.Parser()
    assert feed_all(p, bytes([0xA5, 0x01, 0xFF])) == []
    assert feed_all(p, frame.encode(0x03, b"")) == [(0x03, b"")]


def test_encode_oversize_raises():
    from hil.tests.helpers import raises
    with raises(ValueError):
        frame.encode(1, bytes(33))
