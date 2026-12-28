"""Summarize one coding or installer log without printing the source text."""
import re
import sys
from pathlib import Path
from typing import Iterable, Iterator

STAMP = re.compile(rb"([0-9]{1,12})\.([0-9]{2}) (.*)")
REFUSAL = re.compile(rb"verdict=0 CAFD ([0-9]{3}_[0-9]{3}_[0-9]{3}) NOT IN CATALOG - no action")
DISPLAY = re.compile(rb"refusal display=([01]) elapsed=([0-9]{1,3}\.[0-9]{2})s")
CHECK = re.compile(rb"caf_check=(stable|changed|unavailable) hmi_mirror=(match|different|absent|unavailable)")
REMOTE = re.compile(rb"support: codingtool: codingtool set +gHMI fREMOTE_HMI (vNICHT_AKTIV # 0x0|vAKTIV # 0x1)")
BUILD_ID = rb"B[0-9]{4}-[0-9]{3}-[0-9]{4}[A-Z]{1,2}"
IDENTITY = re.compile(rb"build: (CarPlay's HmiMain profile|HmiMain) (" + BUILD_ID + rb")")
FULL_BUILD = re.compile(
    rb"build: HmiMain CIC_(L[56])(?:_[0-9]{4})?_Release (" + BUILD_ID + rb") Build ([0-9]{1,3})"
    rb"(?: - Rev:[0-9]{1,8}(?:\(\+LC\))? +[0-9]{4}/[0-9]{2}/[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2})?"
)


def record_id(fields: dict[str, str], key: str, value: str) -> None:
    if fields.setdefault(key, value) != value:
        fields[key] = "unknown"


def installer_summary(state: str, identifiers: dict[str, str]) -> str:
    summary = f"INSTMENU REMOTE_HMI={state}"
    if identifiers:
        summary += f" | build={identifiers.get('build', 'unknown')} | profile={identifiers.get('profile', 'unknown')}"
        if "variant" in identifiers:
            variant = "unknown" if identifiers["build"] == "unknown" else identifiers["variant"]
            summary += f" | variant={variant}"
    return summary + " | coding compatibility=unknown"


def installer_reports(lines: Iterable[bytes]) -> Iterator[str]:
    """Only trust a single codingtool reply followed by its initial status."""
    in_session = False
    pending: tuple[bytes, str] | None = None
    confirmed = ""
    identifiers: dict[str, str] = {}
    for raw in lines:
        line = raw.rstrip(b"\r\n")
        if line.startswith(b"==="):
            if confirmed:
                yield installer_summary(confirmed, identifiers)
            confirmed = ""
            identifiers.clear()
            in_session = line == b"=== instmenu cpl"
            pending = None
        elif confirmed:
            # The installer reports these after its initial support decision.
            if full := FULL_BUILD.fullmatch(line):
                record_id(identifiers, "build", full[2].decode("ascii"))
                record_id(identifiers, "variant", (full[1] + b"-" + full[3]).decode("ascii"))
            elif identity := IDENTITY.fullmatch(line):
                key = "build" if identity[1] == b"HmiMain" else "profile"
                record_id(identifiers, key, identity[2].decode("ascii"))
        elif in_session and line.startswith(b"support:"):
            if pending:
                expected, state = pending
                if line == expected:
                    confirmed = state
                in_session = False
            elif match := REMOTE.fullmatch(line):
                if match[1] == b"vAKTIV # 0x1":
                    pending = b"support: CIC Supported", "active"
                else:
                    pending = b"support: CIC Unsupported", "inactive"
            else:
                in_session = False
    if confirmed:
        yield installer_summary(confirmed, identifiers)


def reports(lines: Iterable[bytes]) -> Iterator[str]:
    pending = ""
    displayed = False
    last_tick = -1
    for raw in lines:
        stamp = STAMP.fullmatch(raw.strip())
        if not stamp:
            continue
        # dxmenu uses CLOCK_MONOTONIC. Even if a header was lost when
        # appending logs, a backward step breaks the chain of evidence.
        tick = int(stamp[1]) * 100 + int(stamp[2])
        line = stamp[3]
        reset = tick < last_tick
        last_tick = tick
        if reset or line.startswith((b"===", b"verdict=")):
            if pending:
                yield pending
            pending = ""
            displayed = False
            match = REFUSAL.fullmatch(line)
            if match and all(int(part) <= 255 for part in match[1].split(b"_")):
                pending = f"CAFD {match[1].decode('ascii')} NOT IN CATALOG"
        elif pending and not displayed and (display := DISPLAY.fullmatch(line)):
            state = "shown" if display[1] == b"0" else "failed"
            pending += f" | display={state} elapsed={display[2].decode('ascii')}s"
            displayed = True
        elif pending and displayed and (check := CHECK.fullmatch(line)):
            yield f"{pending} | {check[0].decode('ascii')}"
            pending = ""
    if pending:
        yield pending


def main(args: list[str]) -> int:
    installer = args[:1] == ["--instmenu"]
    if len(args) != (2 if installer else 1):
        print("Usage: python -I tools/refusal_report.py DXMENU.TXT | --instmenu INSTMENU.TXT",
              file=sys.stderr)
        return 2
    count = 0
    try:
        with Path(args[-1]).open("rb") as source:
            observations = installer_reports(source) if installer else reports(source)
            for count, report in enumerate(observations, 1):
                print(f"{count}. {report}")
    except OSError:
        print("Cannot read the input log.", file=sys.stderr)
        return 2
    if not count:
        if installer:
            print("No confirmed installer reading. This does not establish compatibility.")
            return 1
        print("No recognized CAFD refusal. This does not establish compatibility.")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
