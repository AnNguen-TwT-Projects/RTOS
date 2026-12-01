"""MCP4725 12-bit I2C DAC (fast-mode writes). Pi-side only; smbus2 is imported lazily."""


class DacError(Exception):
    pass


def volts_to_code(volts: float, vref: float = 3.3) -> int:
    code = round(volts / vref * 4095)
    return max(0, min(4095, code))


def centi_to_volts(centi: int) -> float:
    """LM35 emulation: 10 mV per degC, so 0.01 degC = 0.1 mV."""
    return centi / 10000


def open_bus(bus_number: int = 1):
    import smbus2
    return smbus2.SMBus(bus_number)


class Mcp4725:
    def __init__(self, bus, addr: int = 0x60, vref: float = 3.3):
        self._bus = bus
        self.addr = addr
        self.vref = vref

    def write_code(self, code: int) -> None:
        if not isinstance(code, int) or isinstance(code, bool) or not 0 <= code <= 4095:
            raise ValueError(f"DAC code out of range 0..4095: {code!r}")
        try:
            # fast mode: byte1 = 0b0000_D11..D8, byte2 = D7..D0
            self._bus.write_i2c_block_data(self.addr, (code >> 8) & 0x0F, [code & 0xFF])
        except OSError as e:
            raise DacError(f"I2C write to 0x{self.addr:02X} failed: {e}") from e

    def write_centi(self, centi: int) -> None:
        self.write_code(volts_to_code(centi_to_volts(centi), self.vref))
