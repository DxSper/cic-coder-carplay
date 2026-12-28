"""Offline hudlab/fiab report. One file = one run, never pool retries or versions.

python tools/endurance.py res-a0-1.txt --expect idle=300 cycles=100,200 idle=600 calls=10,500 calls=10,500 calls=10,500 usb=30,200 usb=30,200 plug=30

Use --baseline FILE --same-config to attest identical settings outside STEP
(e.g. logging mode). Version provenance is supplied by the caller. --gate
requires an ordered plan and comparison. VM logs alone cannot clear the
physical-write requirement. Exit 0 for reporting, 1 for a blocked gate.
"""
import argparse
import hashlib
import json
import re
from collections import defaultdict
from pathlib import Path

PLAN = re.compile(r"(?:idle|plug)=[1-9]\d*|(?:cycles|usb|calls)=[1-9]\d*,\d+")
STEP = re.compile(r"STEP (\S+) took (\d+) s; disk KB ([+-]?\d+(?:\.\d+)?), files ([+-]?\d+)")
STAT = re.compile(r"threads (\d+) fds (\d+) heap_used (\d+) heap_arena (\d+) free_kb (\d+) cpu_ms (\d+)")
FIELDS = ("threads", "fds", "heap_used", "heap_arena", "free_kb", "cpu_ms")
IO = re.compile(r"IO .+ opens (\d+) writes (\d+) bytes (\d+) fsync (\d+)")
SUMMARY = re.compile(r"IO renames (\d+) unlinks (\d+) mkdirs (\d+) truncs (\d+)")


def resources(samples):
    """Compare like phases. Report ranges even when growth later recovers."""
    result = {"samples": len(samples)}
    for field in FIELDS:
        values = [s[field] for s in samples]
        if values:
            result[field] = dict(min=min(values), max=max(values), delta=values[-1]-values[0])
            if field in ("heap_used", "heap_arena", "free_kb"):
                sign = -1 if field == "free_kb" else 1
                changes = [sign * (b-a) for a, b in zip(values, values[1:])]
                result[field]["progressive"] = (sum(x > 0 for x in changes) >= 2
                                                and sum(changes) > 0)
    return result


def analyze(data, expected=None):
    lines = data.decode("utf-8-sig", errors="replace").strip().splitlines()
    errors, lots, rows = [], [], []
    phases = defaultdict(list)
    before = after = kind = idle = None
    boot = pid = ended = summaries = last_cpu = 0
    io = defaultdict(int)
    lot_io = defaultdict(int)
    io_reports = 0

    def issue(reason):
        errors.append(f"line {number}: {reason}")

    def sample(match):
        nonlocal last_cpu
        if not match:
            issue("missing resource sample")
            return None
        values = dict(zip(FIELDS, map(int, match.groups())))
        if values["cpu_ms"] < last_cpu:
            issue("restarted CPU counter")
        last_cpu = values["cpu_ms"]
        return values

    for number, line in enumerate(lines, 1):
        line = line.strip()
        if not line:
            continue
        if ended:
            issue("duplicate or restarted after END")
            break
        if line == "END ok":
            ended = True
        elif re.match(r"(?:FAIL|SKIP|ERROR|END|RESTART|Traceback)", line, re.I):
            issue("failed, skipped or restarted")
        elif line.startswith("boot "):
            if pid or lots or kind:
                issue("restarted run")
            if line.startswith("boot to HMIReady "):
                boot += 1
            else:
                issue("boot retry")
        elif line.startswith("HmiMain pid "):
            if not boot or kind or lots or not re.fullmatch(r"HmiMain pid \['[1-9]\d*'\]", line):
                issue("invalid process start")
            pid += 1
        elif match := re.match(r"(cycles|calls|usb) BEFORE |(plug) before STAT |idle (\d+) s: STAT ", line):
            if kind or not pid:
                issue("partial or restarted lot")
            kind = match[1] or match[2] or "idle"
            before = sample(STAT.match(line, match.end()))
            if kind == "idle":
                idle = int(match[3])
                after = sample(STAT.fullmatch(line.partition(" -> STAT ")[2]))
        elif line.startswith(("AFTER ", "plug after STAT ")):
            if not kind or after or (kind == "plug") != line.startswith("plug"):
                issue("unexpected AFTER")
            prefix = "plug after STAT " if kind == "plug" else "AFTER "
            after = sample(STAT.fullmatch(line[len(prefix):]))
        elif line.startswith("C "):
            prefix = r"C (\d+) mounted ([01]) STAT " if kind == "plug" else r"C (\d+) ok ([01]) up_ms \d+ down_ms \d+ "
            match = re.match(prefix, line)
            if not match or kind in (None, "idle") or after:
                issue("unexpected or malformed cycle")
                continue
            if int(match[1]) != len(rows)+1:
                issue("duplicate, skipped or restarted cycle")
            if match[2] != "1":
                issue(f"failed {kind} {match[1]}")
            rows.append(sample(STAT.match(line, match.end())))
        elif line.startswith("IO "):
            if not after or summaries:
                issue("misplaced IO")
            if match := IO.fullmatch(line):
                keys = ("opens", "writes", "bytes", "fsync")
            elif match := SUMMARY.fullmatch(line):
                keys = ("renames", "unlinks", "mkdirs", "truncs")
                summaries += 1
            else:
                issue("malformed IO")
                continue
            for key, value in zip(keys, match.groups()):
                lot_io[key] += int(value)
        elif line.startswith("STEP"):
            step = STEP.fullmatch(line)
            if not step or not PLAN.fullmatch(step[1]):
                issue("invalid STEP")
                continue
            spec, elapsed, kb, files = step.groups()
            name, args = spec.split("=")
            count = int(args.split(",")[0])
            if not before or not after or name != kind or not int(elapsed):
                issue("missing or inconsistent lot boundaries")
            if name == "idle":
                if idle != count or int(elapsed) < count:
                    issue("unproven idle duration")
            elif len(rows) != count:
                issue("partial or duplicate lot")
            if summaries != 1:
                issue("missing IO summary")
            else:
                io_reports += 1
                for key, value in lot_io.items():
                    io[key] += value
            samples = [s for s in rows if s]
            if before and after:
                phases[spec].append(after)
                if name == "idle":
                    samples = [before, after]
            lots.append(dict(step=spec, seconds=int(elapsed), rows=len(rows),
                             disk_delta_kb=float(kb), files_delta=int(files),
                             vm_io=dict(lot_io) if summaries == 1 else None,
                             resources=resources(samples), before=before, after=after))
            lot_io.clear()
            before = after = kind = idle = None
            summaries, rows = 0, []

    if boot != 1 or pid != 1:
        errors.append("missing or restarted boot/process")
    if kind or rows or after or not ended or not lots:
        errors.append("partial run")
    scenario = [lot["step"] for lot in lots]
    if expected and scenario != expected:
        errors.append("missing, duplicate, skipped or reordered lots")
    repeated = {key: resources(values) for key, values in phases.items() if len(values) > 1}
    series = [lot["resources"] for lot in lots] + list(repeated.values())
    drift = sorted({key for s in series for key in FIELDS[:5] if key in s and
                    (s[key].get("progressive") or
                     (key in ("threads", "fds") and s[key]["max"] != s[key]["min"]))})
    # Quiescent boundaries also catch persistent changes hidden by active samples.
    for lot in lots:
        if lot["before"] and lot["after"]:
            for key in ("threads", "fds"):
                if lot["before"][key] != lot["after"][key] and key not in drift:
                    drift.append(key)
    counts = {name: sum(lot["rows"] for lot in lots if lot["step"].startswith(name+"="))
              for name in ("cycles", "calls", "usb", "plug")}
    longest = max((int(spec.split("=")[1]) for spec in scenario if spec.startswith("idle=")), default=0)
    return dict(errors=errors, scenario=scenario, lots=lots, observed_rows=counts,
                longest_idle_s=longest, repeated_after=repeated, drift=drift,
                vm_io=dict(io) if io_reports else None, physical_write_bytes=None)


def report(paths, expected=None, baseline=None, same_config=False):
    runs, seen = [], set()
    for path in [*paths, *([baseline] if baseline else [])]:
        try:
            data = path.read_bytes()
            run = analyze(data, expected)
            digest = hashlib.sha256(data.replace(b"\r\n", b"\n").strip()).digest()
            if digest in seen:
                run["errors"].append("duplicate run")
            seen.add(digest)
        except (OSError, ValueError, OverflowError):
            run = {"errors": ["missing, unreadable or malformed result"]}
        runs.append(run)

    blocked = ["135 physical writes unproven by VM counters or file sizes"]
    if not expected:
        blocked.append("138 missing ordered plan")
    comparison = None
    if expected and baseline and same_config and len(paths) == 1 and not any(r["errors"] for r in runs):
        candidate, reference = runs
        if candidate["scenario"] == reference["scenario"]:
            comparison = [dict(step=a["step"], seconds_delta=a["seconds"]-b["seconds"],
                               heap_after_delta=a["after"]["heap_used"]-b["after"]["heap_used"])
                          for a, b in zip(candidate["lots"], reference["lots"])]
    if comparison is None:
        blocked.append("137 missing valid equal-scenario baseline or configuration attestation")
    for index, run in enumerate(runs, 1):
        if run["errors"]:
            blocked.append(f"138 run {index} invalid")
            continue
        if index > len(paths):
            continue
        counts = run["observed_rows"]
        if counts["cycles"] < 1000:
            blocked.append(f"131 run {index} below 1000 cycles")
        if counts["calls"] < 500:
            blocked.append(f"run {index} below 500 simulated calls")
        if run["longest_idle_s"] < 43200:
            blocked.append(f"132 run {index} lacks one 12h idle")
        if any(k in run["drift"] for k in FIELDS[2:5]) or not any(
                lot["resources"]["samples"] >= 3 for lot in run["lots"]):
            blocked.append(f"133 run {index} memory drift or insufficient samples")
        if any(k in run["drift"] for k in FIELDS[:2]):
            blocked.append(f"134 run {index} threads/fds changed")
    return dict(runs=runs, comparison=comparison, blocked=blocked, release_ok=not blocked)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+", type=Path)
    parser.add_argument("--expect", nargs="+", help="ordered STEP specifications including repetitions")
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--same-config", action="store_true")
    parser.add_argument("--gate", action="store_true")
    args = parser.parse_args()
    result = report(args.files, args.expect, args.baseline, args.same_config)
    print(json.dumps(result, indent=2))
    return int(args.gate and not result["release_ok"])


if __name__ == "__main__":
    raise SystemExit(main())
