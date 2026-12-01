"""Pass/fail evaluation and report files.

`results` may contain any subset of these keys; each present key produces a check row:
  period {"mean_us","max_jitter_us","dropped"}, temp {"mean","p2p"}, alert_latency_us (int|None),
  ref_error (int|None), log_match (bool|None),
  bert {"frames_sent","frames_lost","bits_compared","bit_errors"}, stm_rx_ok, stm_crc_err,
  dac_tracking {"mean_reported","setpoint"}, la_latency_s (float|None)
Rows are (name, passed, detail). A skipped row is (name, True, "bỏ qua: ...").
"""
import csv

MIN_BITS = 1_000_000


def _skip(name, why):
    return (name, True, f"bỏ qua: {why}")


def evaluate(results: dict) -> list:
    checks = []
    if "period" in results:
        p = results["period"]
        checks.append(("period_jitter", p["max_jitter_us"] < 1000,
                       f"jitter tối đa {p['max_jitter_us']} µs (< 1000), chu kỳ TB {p['mean_us']} µs"))
        checks.append(("dropped_samples", p["dropped"] == 0, f"mất {p['dropped']} mẫu (phải 0)"))
    if "temp" in results:
        p2p = results["temp"]["p2p"]
        checks.append(("noise_p2p", p2p < 50, f"đỉnh–đỉnh {p2p} centi (< 50)"))
    if "alert_latency_us" in results:
        v = results["alert_latency_us"]
        checks.append(_skip("alert_latency_stm", "không có cảnh báo") if v is None else
                      ("alert_latency_stm", v < 50000, f"{v} µs (< 50000)"))
    if "ref_error" in results:
        v = results["ref_error"]
        checks.append(_skip("ref_error", "không có nhiệt kế tham chiếu") if v is None else
                      ("ref_error", v < 100, f"{v} centi (< 100)"))
    if "log_match" in results:
        v = results["log_match"]
        checks.append(_skip("flash_log_match", "chưa đọc log") if v is None else
                      ("flash_log_match", bool(v), "khớp 100%" if v else "không khớp"))
    if "bert" in results:
        b = results["bert"]
        ok = b["frames_lost"] == 0 and b["bit_errors"] == 0 and b["bits_compared"] >= MIN_BITS
        checks.append(("bit_errors", ok,
                       f"{b['frames_lost']} khung mất, {b['bit_errors']} bit lỗi / "
                       f"{b['bits_compared']} bit (cần ≥ {MIN_BITS}; ngưỡng do kế hoạch đề xuất)"))
        if "stm_rx_ok" in results and "stm_crc_err" in results:
            got = results["stm_rx_ok"] + results["stm_crc_err"]
            checks.append(("stm_counters_match", b["frames_sent"] == got,
                           f"Pi gửi {b['frames_sent']}, STM32 rx_ok+crc_err = {got}"))
    if "dac_tracking" in results:
        d = results["dac_tracking"]
        err = abs(d["mean_reported"] - d["setpoint"])
        checks.append(("dac_tracking_error", err < 100,
                       f"|{d['mean_reported']} − {d['setpoint']}| = {err} centi (< 100)"))
    if "la_latency_s" in results:
        v = results["la_latency_s"]
        checks.append(_skip("alert_latency_la", "không có cảnh báo trong bản bắt") if v is None else
                      ("alert_latency_la", v < 0.06, f"{v * 1000:.3f} ms (< 60 ms)"))
    return checks


def overall_pass(checks: list) -> bool:
    return all(ok for _, ok, _ in checks)


def write_report(path: str, checks: list, raw: dict):
    """Writes <path>.txt (pass/fail) and <path>.csv (raw samples). Returns both paths."""
    txt, csv_path = path + ".txt", path + ".csv"
    with open(txt, "w", encoding="utf-8") as f:
        f.write("Báo cáo HIL\n===========\n")
        for name, ok, detail in checks:
            f.write(f"[{'PASS' if ok else 'FAIL'}] {name}: {detail}\n")
        f.write(f"\nKẾT QUẢ: {'ĐẠT' if overall_pass(checks) else 'KHÔNG ĐẠT'}\n")
        f.write("\nGhi chú: độ trễ STM32 tự đo; thời gian phía Pi (Linux) chỉ chính xác cỡ vài trăm µs.\n")
    cols = ["seq", "t_us", "temp_centi", "flags"]
    with open(csv_path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(cols)
        for s in raw.get("samples", []):
            w.writerow([s[c] for c in cols])
    return txt, csv_path
