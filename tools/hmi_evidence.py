"""Offline CIC HMI evidence. Never extract, execute or redistribute a dump."""
import argparse
import re
import subprocess
import zipfile
import zlib
from pathlib import Path

FIELDS = ("REMOTE_HMI", "A4A", "A4A_REMOTE_APPS", "TERMINAL_UI", "CONNECTED_DRIVE", "SVS")
BUILD = re.compile(rb"\bCIC_(L[56])_(\d{4})_Release (B\2-\d{3}-\d{4}[A-Z]{1,2}) Build (\d{1,4})\b")
FDL = re.compile(rb"cafd_000000f9_(\d{3}_\d{3}_\d{3})\.fdl\x00", re.I)


def inspect_dump(path, checker=None):
    with zipfile.ZipFile(path) as archive:
        members = archive.infolist()
        if len(members) > 256 or sum(m.file_size for m in members) > 160 * 1024**2:
            raise ValueError("archive limits")
        images = [m for m in members if m.filename.split("/")[-1].lower() == "hmimain"]
        if len(images) != 1 or images[0].file_size > 64 * 1024**2:
            raise ValueError("ambiguous image")
        image = images[0]
        folder = image.filename[:-len("HmiMain")]
        manifest = [m for m in members if m.filename == folder + "HMI.TXT"]
        if len(manifest) != 1 or manifest[0].file_size > 65536:
            raise ValueError("missing or ambiguous manifest")
        rows = archive.read(manifest[0]).decode("ascii").splitlines()
        sizes = {}
        for row in rows:
            match = re.fullmatch(r"[a-fA-F0-9]{8} (\d{1,9}) .+/([^/]+)", row)
            if not match or match[2] in sizes:
                raise ValueError("invalid manifest")
            sizes[match[2]] = int(match[1])
        if "HmiMain" not in sizes or archive.testzip() is not None:
            raise ValueError("incomplete dump")
        for name, size in sizes.items():
            if [m.file_size for m in members if m.filename == folder + name] != [size]:
                raise ValueError("manifest mismatch")
        data = archive.read(image)
    if data[:7] != b"\x7fELF\x01\x01\x01" or data[16:20] != b"\x02\x00\x2a\x00":
        raise ValueError("not a CIC executable")
    builds = set(BUILD.findall(data))
    layouts = set(FDL.findall(data))
    if len(builds) != 1 or len(layouts) > 1:
        raise ValueError("ambiguous identity")
    family, _, build, number = (v.decode("ascii") for v in builds.pop())
    layout = layouts.pop().decode("ascii") if layouts else "unknown"
    status = "not_tested"
    if checker:
        run = subprocess.run([checker.resolve(strict=True)], input=data, capture_output=True, timeout=15)
        if run.returncode == 0 and run.stdout.strip() == b"resolved":
            status = "resolved"
        elif run.returncode == 1 and not run.stdout:
            status = "unresolved"
        else:
            raise ValueError("invalid image or checker error")
    labels = [field for field in FIELDS if b"\0" + field.encode() + b"\0" in data
              and b"\0va_" + field.encode() + b"\0" in data]
    return (f"build={build} variant={family}-{number} fdl={layout} "
            f"entries={len(rows)} labels={','.join(labels) or 'none'} "
            f"ccs_static={status} live_input=unknown coding=unknown")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", type=Path, help="trusted local check_hmi executable built from source")
    parser.add_argument("archives", type=Path, nargs="+")
    args = parser.parse_args()
    failed = False
    for index, archive in enumerate(args.archives, 1):
        try:
            print(inspect_dump(archive, args.check))
        except (ValueError, OSError, RuntimeError, EOFError, zipfile.BadZipFile,
                zlib.error, subprocess.TimeoutExpired):
            print(f"input={index} evidence=unavailable coding=unknown")
            failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
