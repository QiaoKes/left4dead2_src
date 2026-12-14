#!/usr/bin/env python3
"""Summarize single-chain PresentMon v1 exports without starting a game."""

from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
from pathlib import Path

FIELDS = {"frame": "msBetweenPresents", "gpu": "msGPUActive", "cpu": "CPUFrameTime"}
DEFAULT_LIMITS = Path(__file__).resolve().parents[1] / "tests/performance/thresholds.json"


def summarize(samples: list[float], frame: bool) -> dict:
    ordered = sorted(samples)
    n = len(samples)
    result = {
        "count": n,
        "mean_ms": statistics.fmean(samples),
        "max_ms": ordered[-1],
    }
    for name, rank in [("p50", 500), ("p95", 950), ("p99", 990), ("p999", 999)]:
        result[name + "_ms"] = ordered[(n * rank - 1) // 1000]
    if frame:
        result["average_fps"] = 1000 / result["mean_ms"]
        for name, scale in [("low1", 100), ("low01", 1000)]:
            count = math.ceil(n / scale)
            result[name + "_count"] = count
            result[name + "_fps"] = 1000 / statistics.fmean(ordered[-count:])
        for name, limit in [("over16", 16.67), ("over33", 33.33)]:
            result[name + "_per_minute"] = (
                60000 * sum(t > limit for t in samples) / math.fsum(samples)
            )
    return result


def analyze(path: Path, names: list[str], begin: int | None, end: int | None) -> dict:
    """QPC windows follow measure-perf.ps1 semantics, including the open end."""
    with path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream, strict=True)
        headers = [h.strip().lower() for h in reader.fieldnames or []]
        if not headers or len(headers) != len(set(headers)) or "" in headers:
            raise ValueError(f"{path}: invalid or ambiguous CSV header")
        reader.fieldnames = headers
        has_qpc = "qpctime" in headers
        required = {"processid", "swapchainaddress"}
        required.update(FIELDS[name].lower() for name in names)
        if begin is not None or end is not None:
            required.add("qpctime")
        if missing := required.difference(headers):
            raise ValueError(f"{path}: missing columns {sorted(missing)}")

        identity = None
        previous = None
        values = {FIELDS[name]: [] for name in names}
        dropped = 0 if "dropped" in headers else None
        for row in reader:
            where = f"{path}:{reader.line_num}"
            if None in row or None in row.values():
                raise ValueError(f"{where}: malformed CSV row")
            pid = int(row["processid"])
            chain = row["swapchainaddress"].strip().lower()
            if pid <= 0 or not chain:
                raise ValueError(f"{where}: missing PID or swap chain")
            if identity is not None and identity != (pid, chain):
                raise ValueError(f"{where}: mixed ProcessID or SwapChainAddress")
            identity = (pid, chain)
            if has_qpc:
                current = int(row["qpctime"])
                if current < 0 or (previous is not None and current <= previous):
                    raise ValueError(f"{where}: QPCTime must increase")
                start, previous = previous, current
                if start is None or (begin is not None and start < begin):
                    continue
                if end is not None and current >= end:
                    continue
            if dropped is not None:
                if row["dropped"] not in ("0", "1"):
                    raise ValueError(f"{where}: invalid Dropped")
                dropped += int(row["dropped"])
            for field, samples in values.items():
                value = float(row[field.lower()])
                if not math.isfinite(value) or value <= 0:
                    raise ValueError(f"{where}: invalid {field}")
                samples.append(value)
        if not identity or not all(values.values()):
            raise ValueError(f"{path}: no complete intervals")
    return {
        "source": str(path),
        "pid": identity[0],
        "swap_chain": identity[1],
        "dropped": dropped,
        "metrics": {
            key: summarize(samples, key == FIELDS["frame"])
            for key, samples in values.items()
        },
    }


def read_limits(path: Path, names: list[str]) -> dict:
    config = json.loads(path.read_text(encoding="utf-8-sig"))
    limits = config.get("limits") if isinstance(config, dict) else None
    if not isinstance(limits, dict) or set(limits) - FIELDS.keys():
        raise ValueError(f"{path}: expected limits keyed by frame, gpu or cpu")
    for name in names:
        limit = limits.get(name)
        if type(limit) not in (int, float) or not math.isfinite(limit) or limit < 0:
            raise ValueError(f"{path}: missing or invalid limit for {name}")
    return limits


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--metrics", default="frame,gpu", help="subset of frame,gpu,cpu")
    parser.add_argument("--thresholds", type=Path, default=DEFAULT_LIMITS)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--begin-qpc", type=int)
    parser.add_argument("--end-qpc", type=int, help="exclusive")
    args = parser.parse_args()
    names = [item.strip() for item in args.metrics.split(",")]
    if len(set(names)) != len(names) or set(names) - FIELDS.keys():
        raise ValueError("expected distinct metrics from frame,gpu,cpu")
    result = {"candidate": analyze(args.csv, names, args.begin_qpc, args.end_qpc)}
    if args.baseline:
        # A separate process has its own QPC window. Supply a trimmed main-chain.csv.
        result["baseline"] = analyze(args.baseline, names, None, None)
        limits = read_limits(args.thresholds, names)
        checks = []
        for name in names:
            field = FIELDS[name]
            baseline = result["baseline"]["metrics"][field]["p95_ms"]
            candidate = result["candidate"]["metrics"][field]["p95_ms"]
            change = (candidate / baseline - 1.0) * 100.0
            passed = change <= limits[name] or math.isclose(
                change, limits[name], rel_tol=1e-12, abs_tol=1e-12
            )
            checks.append({
                "metric": field,
                "baseline_p95_ms": baseline,
                "candidate_p95_ms": candidate,
                "change_pct": change,
                "limit_pct": limits[name],
                "status": "pass" if passed else "fail",
            })
        result["checks"] = checks
        result["passed"] = all(check["status"] == "pass" for check in checks)
    rendered = json.dumps(result, ensure_ascii=False, allow_nan=False, indent=2)
    if args.json:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    print(rendered)
    return 0 if result.get("passed", True) else 2


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (ValueError, OSError, ArithmeticError, csv.Error) as error:
        raise SystemExit(f"error: {error}")
