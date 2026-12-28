"""Classify one offline QNX observation window. Read JSON from a file or stdin.

Example (one boot, chronological samples):
{"bench_ok": true, "supervisor": "", "samples": [
  {"guest_s": 1, "pidin": "42 HmiMain 1 Jan 01 00:00 1.0 0.1 0 0", "heartbeat": 7},
  {"guest_s": 7, "pidin": "42 HmiMain 1 Jan 01 00:00 1.0 0.1 0 0", "heartbeat": 8}
]}

Supply only supervisor lines since the baseline through the final sample.
Each pidin field holds one 'pidin -p HmiMain times' output. guest_s is guest
monotonic time. heartbeat is an independently sampled HMI event-loop counter
expected to advance within --timeout seconds. Omit unavailable measurements.
Set bench_ok false for transport, guest or collection failure. Output contains
only a verdict and reason. Exit 0 for healthy, 1 for HMI events, 2 otherwise.
"""

import argparse
import json
import math
import re
import sys
from pathlib import Path


HEADER = "pid name sid start time utime stime cutime cstime"
ROW = re.compile(
    r"(\d+) (?:\S*/)?HmiMain \d+ (\w+ \d+ \d\d:\d\d)"
    r"(?: \d+(?:\.\d+)?){4}"
)
EVENT = re.compile(
    r"\bProcess(?:\[\d+\])?:?\s+'?(?:/[^'\s]*/)?HmiMain'?\s+"
    r"(terminated\b|restarted\b|should '[^']+': not restarted\b)"
)


def process(output):
    """Return identity, None for a header alone, or reject ambiguous data."""
    lines = [" ".join(line.split()) for line in output.splitlines() if line.strip()]
    if lines and lines[0] == HEADER:
        lines.pop(0)
        if not lines:
            return None
    match = ROW.fullmatch(lines[0]) if len(lines) == 1 else None
    if not match or int(match[1]) == 0:
        raise ValueError
    return int(match[1]), match[2]


def classify(session, timeout=5.0):
    """Return (state, reason). Never infer responsiveness from CPU usage."""
    if not isinstance(session, dict):
        return "unknown", "invalid_session"
    if session.get("bench_ok") is False:
        return "bench_failure", "collection_failed"
    if session.get("bench_ok") is not True:
        return "unknown", "bench_unverified"
    samples = session.get("samples")
    log = session.get("supervisor", "")
    if not isinstance(samples, list) or not samples or not isinstance(log, str):
        return "unknown", "missing_evidence"
    if not math.isfinite(timeout) or timeout <= 0:
        return "unknown", "invalid_timeout"
    try:
        identities = [process(s["pidin"]) for s in samples]
    except (AttributeError, KeyError, TypeError, ValueError):
        return "unknown", "invalid_pidin"
    previous_time = None
    for sample in samples:
        now = sample.get("guest_s")
        if now is None:
            continue
        if (type(now) not in (int, float) or not 0 <= now < math.inf
                or (previous_time is not None and now <= previous_time)):
            return "unknown", "invalid_guest_clock"
        previous_time = now
    events = [m[1] for line in log.splitlines() if (m := EVENT.search(line))]
    if identities[-1] is None:
        transitions = [e for e in events if e in {"terminated", "restarted"}]
        if transitions and transitions[-1] == "terminated":
            return "dead", "supervisor_exit_and_absence"
        return "unknown", "unconfirmed_absence"
    if len(set(identities) - {None}) > 1:
        return "restarted", "process_identity_changed"
    if events:
        if events[-1] == "restarted":
            return "restarted", "supervisor_restart"
        return "unknown", "exit_with_live_pid"
    if None in identities or len(samples) < 2:
        return "unknown", "incomplete_baseline"

    previous_beat = unchanged_since = None
    for sample in samples:
        now, beat = sample.get("guest_s"), sample.get("heartbeat")
        if now is None or type(beat) is not int or beat < 0:
            return "unknown", "missing_or_invalid_heartbeat_sample"
        if previous_beat is not None and beat < previous_beat:
            return "unknown", "counter_discontinuity"
        if beat != previous_beat:
            unchanged_since = now
        previous_beat = beat
    if now - unchanged_since >= timeout:
        return "hung", "heartbeat_stalled"
    if beat > samples[-2]["heartbeat"]:
        return "healthy", "heartbeat_advanced"
    return "unknown", "short_observation"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("session", nargs="?", default="-")
    parser.add_argument("--timeout", type=float, default=5.0)
    args = parser.parse_args()
    try:
        data = sys.stdin.buffer.read() if args.session == "-" else Path(args.session).read_bytes()
        state, reason = classify(json.loads(data), args.timeout)
    except OSError:
        state, reason = "bench_failure", "unreadable_capture"
    except (ValueError, RecursionError, OverflowError):
        state, reason = "unknown", "invalid_capture"
    print(json.dumps({"state": state, "reason": reason}))
    return 0 if state == "healthy" else 1 if state in {"dead", "hung", "restarted"} else 2


if __name__ == "__main__":
    sys.exit(main())
