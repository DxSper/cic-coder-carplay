"""Offline mono PCM QA. Run with --synthetic or REFERENCE CAPTURE (WAV).
For headerless signed little-endian 16-bit files specify --raw-rate HZ.
Use a broadband reference with a shared time origin and include a capture tail.
No recording, sample output or file writes. Offline data cannot verify phone
negotiation, acoustic routing, or live end-to-end delay.
"""
import argparse
import json
import math
from pathlib import Path
import random
import struct
import wave


def read_pcm(path, raw_rate=None):
    if raw_rate is None:
        with wave.open(str(path), "rb") as stream:
            if stream.getnchannels() != 1 or stream.getsampwidth() != 2:
                raise ValueError("expected mono 16-bit PCM WAV")
            rate = stream.getframerate()
            frames = stream.getnframes()
            data = stream.readframes(frames + 1)
            if len(data) != 2 * frames:
                raise ValueError("incomplete WAV frames")
    else:
        rate = raw_rate
        data = path.read_bytes()
        if data.startswith(b"RIFF") and data[8:12] == b"WAVE":
            raise ValueError("omit --raw-rate for WAV")
    if not data or len(data) % 2:
        raise ValueError("expected complete 16-bit samples")
    return rate, list(struct.unpack("<%dh" % (len(data) // 2), data))


def synthetic():
    rng = random.Random(82)
    ref = [8 * rng.randint(-1200, 1200) for _ in range(8000)]
    capture = [0] * (len(ref) + 1280)
    for i, sample in enumerate(ref):
        capture[i + 320] += sample // 2
        capture[i + 1280] += sample // 8
    return (16000, ref), (16000, capture)


def dot(a, b):
    if hasattr(math, "sumprod"):
        return math.sumprod(a, b)
    return sum(x * y for x, y in zip(a, b))


def peak(probe, signal, start, stop):
    """Normalized correlation, removing DC from both windows."""
    n = len(probe)
    total = sum(signal[start:start+n])
    power = dot(signal[start:start+n], signal[start:start+n])
    norm = dot(probe, probe)
    best = (0.0, None)
    for lag in range(start, stop + 1):
        variance = power - total * total / n
        if variance > 0:
            score = abs(dot(probe, signal[lag:lag+n])) / math.sqrt(norm * variance)
            if score > best[0]:
                best = (min(score, 1.0), lag)
        if lag < stop:
            old, new = signal[lag], signal[lag+n]
            total += new - old
            power += new * new - old * old
    return best


def analyze(reference, recording, max_ms=250):
    rate, ref = reference
    actual, capture = recording
    if rate != actual:
        raise ValueError("sample rate mismatch")
    if not 8000 <= rate <= 48000 or not 1 <= max_ms <= 1000:
        raise ValueError("expected 8000-48000 Hz and 1-1000 ms search")
    # Keep a common comparison window at every lag, including truncated tails.
    limit = min(rate * max_ms // 1000, len(capture) // 2)
    usable = min(len(ref), len(capture) - limit)
    if usable < 256:
        raise ValueError("need at least 256 comparable samples")
    size = min(2048, usable)
    offsets = list(range(0, usable - size + 1, size)) + [usable - size]

    def energy(i):
        block = ref[i:i+size]
        return dot(block, block) - sum(block) ** 2 / size

    offset = max(offsets, key=energy)
    if energy(offset) <= 0:
        raise ValueError("no varying reference in search window")
    block = ref[offset:offset+size]
    mean = sum(block) / size
    probe = [x - mean for x in block]
    score, pos = peak(probe, capture, offset, offset + limit)
    clipped = sum(x in (-32768, 32767) for x in capture)
    report = dict(phone_negotiation="unverified", sample_rate_hz=rate,
                  samples=len(capture), clipped_samples=clipped,
                  clipped_fraction=clipped / len(capture), correlation=score,
                  search_samples=limit, latency_samples=None, latency_ms=None,
                  gain=None, gain_db=None, echo_delay_ms=None, echo_db=None)
    # Reject weak matches and ambiguous periodic references.
    if score < 0.6:
        report["status"] = "no_match"
        return report
    lag = pos - offset
    guard = max(1, rate // 1000)
    for left, right in ((offset, pos - guard), (pos + guard, offset + limit)):
        if left <= right and peak(probe, capture, left, right)[0] >= score * 0.98:
            report["status"] = "ambiguous"
            return report

    def fit(delay, signal):
        n = min(len(ref), len(signal) - delay)
        x, y = ref[:n], signal[delay:delay+n]
        return (dot(x, y) - sum(x) * sum(y) / n) / (dot(x, x) - sum(x)**2 / n)

    gain = fit(lag, capture)
    report.update(status="matched", latency_samples=lag, latency_ms=1000 * lag / rate,
                  gain=gain, gain_db=20 * math.log10(abs(gain)) if gain else None)
    # Remove the primary path before looking for a delayed copy. Echo level
    # is relative to the primary gain and delay is relative to its arrival.
    if gain and lag + guard <= limit:
        residual = capture.copy()
        for i in range(min(len(ref), len(capture) - lag)):
            residual[lag+i] -= gain * ref[i]
        echo_score, echo = peak(probe, residual, pos + guard, offset + limit)
        if echo_score >= 0.6:
            ratio = abs(fit(echo - offset, residual) / gain)
            if ratio >= 0.001:
                report.update(echo_delay_ms=1000 * (echo - pos) / rate,
                              echo_db=20 * math.log10(ratio))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="*", type=Path)
    parser.add_argument("--synthetic", action="store_true")
    parser.add_argument("--raw-rate", type=int)
    parser.add_argument("--max-ms", type=int, default=250,
                        help="maximum absolute lag including echo (default 250 ms)")
    args = parser.parse_args()
    if args.synthetic:
        if args.files or args.raw_rate is not None:
            parser.error("--synthetic takes no files or raw rate")
        pair = synthetic()
    else:
        if len(args.files) != 2:
            parser.error("provide reference and capture or --synthetic")
        try:
            pair = [read_pcm(path, args.raw_rate) for path in args.files]
        except (OSError, EOFError, wave.Error, struct.error, ValueError):
            parser.error("cannot read complete mono 16-bit PCM inputs")
    try:
        report = analyze(*pair, max_ms=args.max_ms)
    except ValueError as exc:
        parser.error(str(exc))
    report["source"] = "synthetic" if args.synthetic else "user_pcm"
    print(json.dumps(report, allow_nan=False, sort_keys=True))
    return 0 if report["status"] == "matched" else 1


if __name__ == "__main__":
    raise SystemExit(main())
