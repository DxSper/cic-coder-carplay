#!/usr/bin/env python3
"""Check a CIC USB root offline. Compare a native probe against this checkout."""
import argparse
import os
from pathlib import Path
import re
import stat
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_key import diagnostic_files


def filesystem(root):
    """Only identify an actual Windows volume root, never its staging folder."""
    if os.name != "nt":
        return None
    import ctypes

    api = ctypes.windll.kernel32
    volume = ctypes.create_unicode_buffer(32768)
    name = ctypes.create_unicode_buffer(256)
    if (api.GetVolumePathNameW(str(root), volume, len(volume))
            and Path(volume.value) == root
            and api.GetVolumeInformationW(volume.value, None, 0, None, None, None,
                                          name, len(name))):
        return name.value
    return None


def metadata(path):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return None
    if (stat.S_ISLNK(info.st_mode) or
            getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
        raise ValueError("linked path")
    return info


def present(root, name, *, allow_empty=False):
    path = root
    for part in Path(name).parts:
        path /= part
        info = metadata(path)
        if info is None:
            return False
    if not stat.S_ISREG(info.st_mode):
        raise ValueError("expected a regular file")
    return allow_empty or info.st_size > 0


def inspect_stick(root, expected_version=None):
    """Return (passed, lines). Unknown format requires a manual check."""
    root = Path(root)
    if root.drive.startswith("\\\\"):
        return False, ["Choose a local USB drive or extracted folder."]
    root = root.absolute()
    for path in (*reversed(root.parents), root):
        info = metadata(path)
        if not info or not stat.S_ISDIR(info.st_mode):
            return False, ["Choose an existing folder or the top level of the USB drive."]

    fmt = filesystem(root)
    lines = [f"File system: {fmt or 'unknown'}."]
    ok = not fmt or fmt.upper() == "FAT32"
    if not fmt:
        lines.append("Check that the USB drive uses FAT32 in its properties.")
    elif not ok:
        lines.append("Use a FAT32 drive. Back up your files before preparing another drive.")

    if metadata(root / "dx") and metadata(root / "dx/native-read.sh"):
        if expected_version:
            return False, lines + ["This diagnostic has no CarPlay VERSION."]
        allowed = {"dx", "copie_scr.sh", "DXNATIVE.TXT", "System Volume Information", "$RECYCLE.BIN"}
        if (any(p.name not in allowed for p in root.iterdir())
                or any(p.name != "native-read.sh" for p in (root / "dx").iterdir())):
            return False, lines + ["Mixed diagnostic stick. Extract only the diagnostic ZIP to an empty drive."]
        if metadata(root / "DXNATIVE.TXT"):
            present(root, "DXNATIVE.TXT", allow_empty=True)
        for name, payload in diagnostic_files().items():
            if not present(root, name) or (root / name).stat().st_size != len(payload):
                return False, lines + ["Incomplete or mismatched diagnostic files."]
            if (root / name).read_bytes() != payload:
                return False, lines + ["Diagnostic contents differ from this checkout."]
        return ok, lines + ["Native HMI diagnostic only. No writer or installer. "
                            "Read DXNATIVE.TXT after use. Coding compatibility is unknown."]

    required = ["copie_scr.sh", "dx/dxmenu", "CFW/remotehmi_writer"]
    missing = [name for name in required if not present(root, name)]
    version = ""
    if present(root, "VERSION"):
        with (root / "VERSION").open("rb") as stream:
            raw = stream.read(129)
        if len(raw) <= 128 and re.fullmatch(rb"v?[0-9]+\.[0-9]+\.[0-9]+", raw.strip()):
            version = raw.strip().decode("ascii")
    lines.append(f"Stick VERSION: {version or 'missing or invalid'} (separate from the ZIP release).")
    if not version:
        missing.append("VERSION")
    elif expected_version and version.lstrip("v") != expected_version.lstrip("v"):
        lines.append("Version mismatch. Check the VERSION in your intended full package.")
        ok = False

    armed = present(root, "CFW/fsprobe_write.marker", allow_empty=True)
    lines.append("Coding marker: " + ("present (one write attempt)." if armed else "absent."))
    if missing:
        lines.append("Missing, empty or invalid: " + ", ".join(missing))
        lines.append("Extract the full stick ZIP directly to the top level of the drive. "
                     "Keep copie_scr.sh outside any enclosing folder.")
        return False, lines

    modes = ["Menu review", "Restore original (requires a matching backup)"]
    if armed:
        modes.append("Apply coding")
    apps = []
    for label, files in (
        ("CarPlay", ("carplay/install.sh", "CPL/install.sh", "CPL/libcicplay.so", "CPL/CPPlugin.so")),
        ("Android Auto", ("AAP/install.sh", "AAP/libcicaa.so", "AAP/AAPlugin.so")),
    ):
        found = [present(root, name) for name in files]
        if all(found):
            apps.append(label)
        elif any(found):
            lines.append(f"Incomplete {label} files. Extract the full package again.")
            ok = False
    modes.extend(apps)
    if len(apps) == 2:
        modes.append("Install both")
    lines.append("Possible modes from file names: " + ", ".join(modes) + ".")
    lines.append("The menu checks eligibility. This check cannot verify file contents or compatibility.")
    if ok:
        lines.append("Compare the files with your trusted package and read its installation guide.")
    else:
        lines.append("Resolve the issues above and run this check again before use.")
    return ok, lines


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="USB drive root or extracted folder")
    parser.add_argument("--expected-version", help="expected stick VERSION, e.g. 2027.1.43")
    args = parser.parse_args(argv)
    try:
        ok, lines = inspect_stick(args.root, args.expected_version)
    except (OSError, ValueError):
        print("Cannot check this layout. Choose a readable local folder without links or special files.")
        return 1
    print(*lines, sep="\n")
    return int(not ok)


if __name__ == "__main__":
    raise SystemExit(main())
