"""Run the HIL suite on the Pi and write a pass/fail report.

  python -m hil.run_all --mode dac --out docs/results/2026-12-10 --la-csv capture.csv ...
  python -m hil.run_all --mode lm35 --ref 25.0 --out docs/results/<date>
"""
import argparse
import datetime
import os
import sys

from hil import bert, dac as dac_mod, la_analyze, link as link_mod, measure, report, runner


def parse_args(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--mode", choices=["dac", "lm35"], default="dac")
    ap.add_argument("--out", default=os.path.join("docs", "results", datetime.date.today().isoformat()))
    ap.add_argument("--ref", type=float, help="reference thermometer, degC (lm35 mode)")
    ap.add_argument("--port", default="/dev/serial0")
    ap.add_argument("--alert-pin", type=int, default=17)
    ap.add_argument("--dac-addr", type=lambda s: int(s, 0), default=0x60)
    ap.add_argument("--la-csv", help="logic-analyzer capture (CSV or VCD) of the heat scenario")
    ap.add_argument("--stm-rx-ok", type=int, help="g_echo_stats.rx_ok read through ST-Link")
    ap.add_argument("--stm-crc-err", type=int, help="g_echo_stats.crc_errors read through ST-Link")
    ap.add_argument("--bert-frames", type=int, default=4000)
    ap.add_argument("--bert-size", type=int, default=32)
    ap.add_argument("--bert-seed", type=int, default=1)
    ap.add_argument("--scenarios", nargs="*",
                    default=["steady", "heat", "cool", "hover", "disturb", "unplug"])
    return ap.parse_args(argv)


def scenario_results(name, res, ref_centi, args):
    out = {"period": res["period"], "temp": res["temp"], "alert_latency_us": res["alert_latency_us"]}
    if name == "steady":
        if ref_centi is not None:
            out["ref_error"] = measure.ref_error(res["temp"]["mean"], ref_centi)
        if args.mode == "dac" and res.get("tail_mean_reported") is not None:
            out["dac_tracking"] = {"mean_reported": res["tail_mean_reported"],
                                   "setpoint": res["setpoint_centi_mean"]}
    if name == "heat" and args.la_csv:
        rows = la_analyze.read_capture(args.la_csv)
        out["la_latency_s"] = la_analyze.alert_latency_from_capture(rows, res.get("cross_write_index"))
    return out


def main(argv=None):
    args = parse_args(argv)
    os.makedirs(args.out, exist_ok=True)
    lnk = link_mod.Link(args.port)
    gpio = runner.AlertGpio(args.alert_pin)
    checks, raw = [], {"samples": []}

    def add(prefix, results):
        checks.extend((f"{prefix}:{n}", ok, d) for n, ok, d in report.evaluate(results))

    # Bit-error test first (works in both modes; needs the echo firmware).
    sent, received = bert.run_bert(lnk, args.bert_frames, args.bert_size, args.bert_seed)
    results = {"bert": bert.bit_error_stats(sent, received)}
    if args.stm_rx_ok is not None and args.stm_crc_err is not None:
        results["stm_rx_ok"], results["stm_crc_err"] = args.stm_rx_ok, args.stm_crc_err
    add("bert", results)

    dac = None
    if args.mode == "dac":
        dac = dac_mod.Mcp4725(dac_mod.open_bus(), args.dac_addr)
    ref_centi = round(args.ref * 100) if args.ref is not None else None
    for name in args.scenarios:
        try:
            res = (runner.run_dac_scenario(lnk, gpio, dac, name) if dac
                   else runner.run_scenario(lnk, gpio, name))
        except dac_mod.DacError as e:
            print(f"DẶT DAC THẤT BẠI ở kịch bản {name}: {e}", file=sys.stderr)
            return 2
        raw["samples"].extend(res["samples"])
        add(name, scenario_results(name, res, ref_centi, args))
        if res["edge_ok"] is False:
            checks.append((f"{name}:alert_edge", False, "cạnh ALERT_OUT không khớp khung ALERT"))
    txt, csv_path = report.write_report(os.path.join(args.out, "report"), checks, raw)
    print(open(txt, encoding="utf-8").read())
    return 0 if report.overall_pass(checks) else 1


if __name__ == "__main__":
    sys.exit(main())
