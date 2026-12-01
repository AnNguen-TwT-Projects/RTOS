from hil import dac
from hil.tests.helpers import raises


class FakeBus:
    def __init__(self, exc=None):
        self.calls, self.exc = [], exc

    def write_i2c_block_data(self, addr, cmd, data):
        if self.exc:
            raise self.exc
        self.calls.append((addr, cmd, list(data)))


def test_volts_to_code_25c():
    assert dac.volts_to_code(0.25) == 310


def test_volts_clamped():
    assert dac.volts_to_code(-1.0) == 0
    assert dac.volts_to_code(9.0) == 4095


def test_centi_to_volts():
    assert dac.centi_to_volts(2500) == 0.25


def test_write_code_fast_mode():
    bus = FakeBus()
    dac.Mcp4725(bus).write_code(0x123)
    assert bus.calls == [(0x60, 0x01, [0x23])]


def test_write_code_out_of_range():
    bus = FakeBus()
    d = dac.Mcp4725(bus)
    for bad in (4096, -1):
        with raises(ValueError):
            d.write_code(bad)
    assert bus.calls == []


def test_nack_raises_dac_error():
    with raises(dac.DacError):
        dac.Mcp4725(FakeBus(OSError(121, "nack"))).write_code(100)


def test_write_centi_uses_converted_code():
    bus = FakeBus()
    dac.Mcp4725(bus).write_centi(2500)
    assert bus.calls == [(0x60, 310 >> 8, [310 & 0xFF])]
