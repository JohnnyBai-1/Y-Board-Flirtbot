#!/usr/bin/env python3
"""Capture and analyze Y-Board-Flirtbot serial logs for release verification."""

import argparse
import json
import re
import statistics
import sys
import time
from pathlib import Path

MEMORY_RE = re.compile(
    r"(\d+).*AiMode: \[mem monitor\] int=(\d+) largest=(\d+) dma=(\d+) "
    r"\| psram=(\d+) largest=(\d+) \| hwm=(\d+)"
)
FATAL_RE = re.compile(
    r"(Guru Meditation|Backtrace:|ESP_ERROR_CHECK failed|assert failed|abort\(\)|"
    r"Task watchdog got triggered|Stack canary watchpoint triggered)",
    re.IGNORECASE,
)


def capture(port: str, baud: int, hours: float, output: Path) -> int:
    try:
        import serial
    except ImportError:
        print("pyserial is required for capture", file=sys.stderr)
        return 2

    deadline = time.monotonic() + hours * 3600
    count = 0
    with serial.Serial(port, baud, timeout=1) as device, output.open("ab") as log:
        print(f"Capturing {port} at {baud} baud for {hours:g} hour(s) into {output}")
        while time.monotonic() < deadline:
            line = device.readline()
            if not line:
                continue
            log.write(line)
            log.flush()
            count += 1
            if count % 1000 == 0:
                remaining = max(0, deadline - time.monotonic())
                print(f"captured {count} lines; {remaining / 60:.1f} min remaining", flush=True)
    print(f"Capture complete: {count} lines in {output}")
    return 0


def percentile(values, fraction):
    if not values:
        return None
    ordered = sorted(values)
    index = round((len(ordered) - 1) * fraction)
    return ordered[index]


def analyze(path: Path) -> dict:
    text = path.read_text(encoding="utf-8", errors="replace")
    lines = text.splitlines()
    samples = []
    for line in lines:
        match = MEMORY_RE.search(line)
        if match:
            values = [int(v) for v in match.groups()]
            samples.append({
                "timestamp_ms": values[0],
                "internal": values[1],
                "internal_largest": values[2],
                "dma": values[3],
                "psram": values[4],
                "psram_largest": values[5],
                "stack_hwm": values[6],
            })

    fatal = [line.strip() for line in lines if FATAL_RE.search(line)]
    boots = sum("FlirtBot v1.0.0 ready" in line for line in lines)
    entries = sum("Center LONG-PRESS: enter AI Mode" in line for line in lines)
    exits = sum("Center LONG-PRESS: exit AI Mode" in line for line in lines)
    restore_failures = sum("Failed to restore FlirtBot" in line for line in lines)
    shutdown_failures = sum(
        "did not stop within 5 seconds" in line or "Audio task shutdown timed out" in line
        for line in lines
    )

    result = {
        "log": str(path),
        "lines": len(lines),
        "boots": boots,
        "ai_entries": entries,
        "ai_exits": exits,
        "fatal_lines": len(fatal),
        "fatal_examples": fatal[:10],
        "restore_failures": restore_failures,
        "shutdown_failures": shutdown_failures,
        "memory_samples": len(samples),
    }

    if samples:
        internal = [s["internal"] for s in samples]
        largest = [s["internal_largest"] for s in samples]
        dma = [s["dma"] for s in samples]
        psram = [s["psram"] for s in samples]
        hwm = [s["stack_hwm"] for s in samples]
        duration_s = (samples[-1]["timestamp_ms"] - samples[0]["timestamp_ms"]) / 1000
        window = max(1, len(internal) // 10)
        first_median = statistics.median(internal[:window])
        last_median = statistics.median(internal[-window:])
        result.update({
            "duration_seconds": round(duration_s, 1),
            "internal_min": min(internal),
            "internal_max": max(internal),
            "internal_first_decile_median": first_median,
            "internal_last_decile_median": last_median,
            "internal_decile_shift": last_median - first_median,
            "internal_largest_min": min(largest),
            "dma_min": min(dma),
            "psram_min": min(psram),
            "stack_hwm_min": min(hwm),
            "internal_p05": percentile(internal, 0.05),
        })

    failures = []
    if boots != 1:
        failures.append(f"expected one boot marker, found {boots}")
    if entries != exits:
        failures.append(f"AI entry/exit count mismatch: {entries}/{exits}")
    if fatal:
        failures.append(f"found {len(fatal)} fatal log lines")
    if restore_failures:
        failures.append(f"found {restore_failures} restore failures")
    if shutdown_failures:
        failures.append(f"found {shutdown_failures} shutdown timeouts")
    result["automatic_failures"] = failures
    result["verdict"] = "FAIL" if failures else "REVIEW"
    return result


def main() -> int:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)

    cap = sub.add_parser("capture")
    cap.add_argument("--port", required=True)
    cap.add_argument("--baud", type=int, default=115200)
    cap.add_argument("--hours", type=float, default=24.0)
    cap.add_argument("--output", type=Path, required=True)

    ana = sub.add_parser("analyze")
    ana.add_argument("log", type=Path)
    ana.add_argument("--json-output", type=Path)

    args = parser.parse_args()
    if args.command == "capture":
        return capture(args.port, args.baud, args.hours, args.output)

    result = analyze(args.log)
    rendered = json.dumps(result, indent=2)
    print(rendered)
    if args.json_output:
        args.json_output.write_text(rendered + "\n", encoding="utf-8")
    return 1 if result["automatic_failures"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
