import os
import tempfile

from hil import la_analyze as la

BIT = 1 / 115200


def make_rows(events, base=None):
    rows = [dict({c: 0 for c in la.CHANNELS}, t=0.0, **(base or {}))]
    for t, ch in events:
        row = dict(rows[-1])
        row.update(ch)
        row["t"] = t
        rows.append(row)
    return rows


def uart_events(bytes_, t0=0.001, bad_stop=()):
    ev, t = [], t0
    for i, b in enumerate(bytes_):
        bits = [0] + [(b >> k) & 1 for k in range(8)] + [0 if i in bad_stop else 1]
        for k, lv in enumerate(bits):
            ev.append((t + k * BIT, {"uart_tx": lv}))
        if i in bad_stop:
            ev.append((t + 10 * BIT, {"uart_tx": 1}))
            t += 12 * BIT
        else:
            t += 10 * BIT
    return ev


def test_i2c_stop_detected():
    rows = make_rows([(1.0, {"sda": 0}), (1.1, {"scl": 0}), (1.2, {"scl": 1}), (1.3, {"sda": 1})],
                     base={"scl": 1, "sda": 1})
    assert la.i2c_write_stops(rows) == [1.3]


def test_sda_rise_with_scl_low_not_stop():
    rows = make_rows([(1.0, {"scl": 0}), (1.1, {"sda": 1})], base={"scl": 1, "sda": 0})
    assert la.i2c_write_stops(rows) == []


def stop_alert_rows(alert_t=1.030):
    ev = [(0.9, {"sda": 0}), (0.95, {"scl": 0}), (0.98, {"scl": 1}), (1.0, {"sda": 1})]
    if alert_t is not None:
        ev.append((alert_t, {"alert_out": 1}))
    return make_rows(ev, base={"scl": 1, "sda": 1})


def test_latency():
    assert abs(la.latency_stop_to_alert(stop_alert_rows(), 1.0) - 0.030) < 1e-9


def test_latency_none_without_alert():
    assert la.latency_stop_to_alert(stop_alert_rows(None), 1.0) is None
    assert la.alert_latency_from_capture(stop_alert_rows(None)) is None


def test_alert_latency_from_capture_by_index():
    rows = stop_alert_rows()
    assert abs(la.alert_latency_from_capture(rows) - 0.030) < 1e-9
    assert abs(la.alert_latency_from_capture(rows, write_index=0) - 0.030) < 1e-9


def test_uart_decode():
    rows = make_rows(uart_events([0xA5, 0x00]), base={"uart_tx": 1})
    assert la.uart_bytes(rows, "uart_tx") == [0xA5, 0x00]


def test_uart_bad_stop_bit_skipped():
    rows = make_rows(uart_events([0x55, 0x0F], bad_stop={0}), base={"uart_tx": 1})
    assert la.uart_bytes(rows, "uart_tx") == [0x0F]


def test_compare_streams():
    assert la.compare_streams(b"\x01\x02\x03", b"\x01\x09\x03")["mismatches"] == 1
    c = la.compare_streams(b"\x01\x02\x03", b"\x01\x02")
    assert c["only_pi"] == 1 and c["only_la"] == 0 and c["mismatches"] == 0
    c = la.compare_streams(b"\x01", b"\x01\x02\x03")
    assert c["only_la"] == 2 and c["pi_len"] == 1 and c["la_len"] == 3


REF = [
    {"t": 0.0, "uart_tx": 1, "uart_rx": 1, "alert_out": 0, "scl": 1, "sda": 1},
    {"t": 0.000010, "uart_tx": 0, "uart_rx": 1, "alert_out": 0, "scl": 1, "sda": 0},
    {"t": 0.000025, "uart_tx": 0, "uart_rx": 1, "alert_out": 1, "scl": 0, "sda": 0},
]


def same(a, b):
    assert len(a) == len(b)
    for x, y in zip(a, b):
        assert abs(x["t"] - y["t"]) < 1e-12
        assert all(x[c] == y[c] for c in la.CHANNELS)


def write(tmp, name, text):
    p = os.path.join(tmp, name)
    with open(p, "w", encoding="utf-8") as f:
        f.write(text)
    return p


def sample_files(tmp):
    csv_text = "time_s,uart_tx,uart_rx,alert_out,scl,sda\n" + "".join(
        f"{r['t']},{r['uart_tx']},{r['uart_rx']},{r['alert_out']},{r['scl']},{r['sda']}\n" for r in REF)
    saleae = "Time [s], Channel 0, Channel 1, Channel 2, Channel 3, Channel 4\n" + "".join(
        f"{r['t']:.9f}, {r['uart_tx']}, {r['uart_rx']}, {r['alert_out']}, {r['scl']}, {r['sda']}\n"
        for r in REF)
    ids = dict(zip(la.CHANNELS, "!\"#$%"))
    vcd = ["$timescale 1 us $end", "$scope module top $end"]
    vcd += [f"$var wire 1 {ids[c]} {c} $end" for c in la.CHANNELS]
    vcd += ["$upscope $end", "$enddefinitions $end", "$dumpvars"]
    prev = None
    for r in REF:
        vcd.append(f"#{round(r['t'] * 1e6)}")
        for c in la.CHANNELS:
            if prev is None or prev[c] != r[c]:
                vcd.append(f"{r[c]}{ids[c]}")
        prev = r
    vcd.append("$end")
    return (write(tmp, "a.csv", csv_text), write(tmp, "b.csv", saleae), write(tmp, "c.vcd", "\n".join(vcd) + "\n"))


def test_read_saleae_csv():
    with tempfile.TemporaryDirectory() as tmp:
        _, sal, _ = sample_files(tmp)
        same(la.read_saleae_csv(sal, la.DEFAULT_SALEAE_MAP), REF)


def test_read_vcd():
    with tempfile.TemporaryDirectory() as tmp:
        _, _, vcd = sample_files(tmp)
        same(la.read_vcd(vcd, {c: c for c in la.CHANNELS}), REF)


def test_read_capture_detects_format():
    with tempfile.TemporaryDirectory() as tmp:
        a, b, c = sample_files(tmp)
        for p in (a, b, c):
            same(la.read_capture(p), REF)
