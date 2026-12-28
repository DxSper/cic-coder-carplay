"""Print only structured unknown-CAFD refusal details, never the source log."""
import re
import sys
from pathlib import Path
from typing import Iterable, Iterator

STAMP = re.compile(rb"([0-9]{1,12})\.([0-9]{2}) (.*)")
REFUSAL = re.compile(rb"verdict=0 CAFD ([0-9]{3}_[0-9]{3}_[0-9]{3}) NOT IN CATALOG - no action")
DISPLAY = re.compile(rb"refusal display=([01]) elapsed=([0-9]{1,3}\.[0-9]{2})s")
CHECK = re.compile(rb"caf_check=(stable|changed|unavailable) hmi_mirror=(match|different|absent|unavailable)")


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
    if len(args) != 1:
        print("Usage: python -I tools/refusal_report.py DXMENU.TXT", file=sys.stderr)
        return 2
    count = 0
    try:
        with Path(args[0]).open("rb") as source:
            for count, report in enumerate(reports(source), 1):
                print(f"{count}. {report}")
    except OSError:
        print("Cannot read the input log.", file=sys.stderr)
        return 2
    if not count:
        print("No recognized CAFD refusal. This does not establish compatibility.")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
