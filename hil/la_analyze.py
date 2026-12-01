"""Analyse logic-analyzer captures stored as level changes.

Each row is {"t": seconds, "uart_tx", "uart_rx", "alert_out", "scl", "sda"} and gives the state
of all channels from time t until the next row.
"""
import bisect
import csv

CHANNELS = ("uart_tx", "uart_rx", "alert_out", "scl", "sda")
DEFAULT_SALEAE_MAP = {0: "uart_tx", 1: "uart_rx", 2: "alert_out", 3: "scl", 4: "sda"}
DEFAULT_VCD_MAP = {"D0": "uart_tx", "D1": "uart_rx", "D2": "alert_out", "D3": "scl", "D4": "sda",
                   **{c: c for c in CHANNELS}}
_TIME_UNITS = {"s": 1.0, "ms": 1e-3, "us": 1e-6, "ns": 1e-9, "ps": 1e-12}


def _blank(t: float) -> dict:
    row = {c: 0 for c in CHANNELS}
    row["t"] = t
    return row


def read_csv(path: str) -> list:
    rows = []
    with open(path, newline="", encoding="utf-8-sig") as f:
        for rec in csv.DictReader(f):
            row = {"t": float(rec["time_s"])}
            for c in CHANNELS:
                row[c] = int(rec[c])
            rows.append(row)
    return rows


def read_saleae_csv(path: str, channel_map: dict = None) -> list:
    channel_map = channel_map or DEFAULT_SALEAE_MAP
    rows = []
    with open(path, newline="", encoding="utf-8-sig") as f:
        reader = csv.reader(f)
        header = [h.strip() for h in next(reader)]
        cols = {}
        for i, h in enumerate(header):
            if h.lower().startswith("channel"):
                n = int(h.split()[-1])
                if n in channel_map:
                    cols[i] = channel_map[n]
        for rec in reader:
            if not rec or not rec[0].strip():
                continue
            row = {"t": float(rec[0])}
            for c in CHANNELS:
                row[c] = 0
            for i, name in cols.items():
                row[name] = int(rec[i])
            rows.append(row)
    return rows


def read_vcd(path: str, channel_map: dict = None) -> list:
    channel_map = channel_map or DEFAULT_VCD_MAP
    ids = {}          # vcd identifier -> channel name
    scale = 1.0
    state = {c: 0 for c in CHANNELS}
    rows = []
    cur_t = None
    pending = False
    in_defs = True
    with open(path, encoding="utf-8-sig") as f:
        tokens = f.read().split()
    i = 0

    def flush():
        nonlocal pending
        if pending and cur_t is not None:
            row = dict(state)
            row["t"] = cur_t
            rows.append(row)
        pending = False

    while i < len(tokens):
        tok = tokens[i]
        if tok == "$timescale":
            j = tokens.index("$end", i)
            spec = "".join(tokens[i + 1:j])
            num = "".join(ch for ch in spec if ch.isdigit())
            unit = spec[len(num):]
            scale = int(num or 1) * _TIME_UNITS[unit]
            i = j + 1
        elif tok == "$var":
            # $var wire 1 <id> <name> $end
            ident, name = tokens[i + 3], tokens[i + 4]
            if name in channel_map:
                ids[ident] = channel_map[name]
            i = tokens.index("$end", i) + 1
        elif tok == "$enddefinitions":
            in_defs = False
            i = tokens.index("$end", i) + 1
        elif tok.startswith("$"):
            i += 1               # $dumpvars / $end etc.: value lines follow normally
        elif in_defs:
            i += 1
        elif tok.startswith("#"):
            flush()
            cur_t = int(tok[1:]) * scale
            i += 1
        elif tok[0] in "01xXzZ" and len(tok) > 1:
            ident = tok[1:]
            if ident in ids:
                state[ids[ident]] = 1 if tok[0] == "1" else 0
                pending = True
            i += 1
        else:
            i += 1
    if cur_t is None and pending:
        cur_t = 0.0
    flush()
    return rows


def read_capture(path: str, channel_map=None) -> list:
    with open(path, encoding="utf-8-sig") as f:
        head = f.readline().strip()
    if head.startswith("$"):
        return read_vcd(path, channel_map)
    if "Time [s]" in head:
        return read_saleae_csv(path, channel_map)
    return read_csv(path)


def i2c_write_stops(rows: list) -> list:
    """STOP = SDA rises while SCL stays high."""
    stops = []
    for prev, cur in zip(rows, rows[1:]):
        if prev["sda"] == 0 and cur["sda"] == 1 and prev["scl"] == 1 and cur["scl"] == 1:
            stops.append(cur["t"])
    return stops


def alert_rising_edges(rows: list) -> list:
    return [cur["t"] for prev, cur in zip(rows, rows[1:])
            if prev["alert_out"] == 0 and cur["alert_out"] == 1]


def latency_stop_to_alert(rows: list, t_stop: float):
    for t in alert_rising_edges(rows):
        if t >= t_stop:
            return t - t_stop
    return None


def alert_latency_from_capture(rows: list, write_index: int = None):
    """Latency from the I2C STOP of the DAC write that crossed the threshold to the first
    ALERT_OUT edge. write_index = position of that write among all STOPs in the capture
    (capture must start at the beginning of the scenario); None = last STOP before the edge."""
    edges = alert_rising_edges(rows)
    if not edges:
        return None
    stops = i2c_write_stops(rows)
    if write_index is not None and 0 <= write_index < len(stops):
        return latency_stop_to_alert(rows, stops[write_index])
    before = [s for s in stops if s <= edges[0]]
    return latency_stop_to_alert(rows, before[-1]) if before else None


def uart_bytes(rows: list, channel: str, baud: int = 115200) -> list:
    """Decode 8N1 (LSB first); frames with a bad stop bit are skipped."""
    if not rows:
        return []
    times = [r["t"] for r in rows]
    levels = [r[channel] for r in rows]
    bit = 1.0 / baud

    def level_at(t):
        k = bisect.bisect_right(times, t) - 1
        return levels[k] if k >= 0 else levels[0]

    falls = [times[k] for k in range(1, len(rows)) if levels[k - 1] == 1 and levels[k] == 0]
    out = []
    next_ok = float("-inf")
    for t0 in falls:
        if t0 <= next_ok:
            continue
        if level_at(t0 + 0.5 * bit) != 0:
            continue                               # glitch, not a start bit
        value = 0
        for k in range(8):
            value |= level_at(t0 + (k + 1.5) * bit) << k
        if level_at(t0 + 9.5 * bit) != 1:
            next_ok = t0 + 9.5 * bit               # bad stop bit: drop the byte
            continue
        out.append(value)
        next_ok = t0 + 9.5 * bit
    return out


def compare_streams(pi_bytes: bytes, la_bytes: bytes) -> dict:
    common = min(len(pi_bytes), len(la_bytes))
    mismatches = sum(1 for a, b in zip(pi_bytes[:common], la_bytes[:common]) if a != b)
    return {
        "pi_len": len(pi_bytes),
        "la_len": len(la_bytes),
        "mismatches": mismatches,
        "only_pi": len(pi_bytes) - common,
        "only_la": len(la_bytes) - common,
    }
