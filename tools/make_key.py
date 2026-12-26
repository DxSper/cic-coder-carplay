#!/usr/bin/env python3
"""Assemble a ready USB key folder from the key/ template (binaries + CarPlay + MFi).

  python tools/make_key.py --out DIR [--arm] [--mfi DIR]

--mfi     optional override: certificate.p7b, identity.pk8. Default: key/MFI/ (bundled test identity)
--out     new or empty folder; copy its content to the root of the FAT32 stick
--arm     adds CFW/fsprobe_write.marker: ONE write attempt. Without it nothing can be coded.
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from encdec_sh import transform

ROOT = Path(__file__).resolve().parent.parent
MFI = ("certificate.p7b", "identity.pk8")
USB_BINARIES = ("dx/dxmenu", "CFW/remotehmi_writer")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mfi", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--arm", action="store_true")
    a = ap.parse_args()
    if a.out.exists() and (not a.out.is_dir() or any(a.out.iterdir())):
        ap.error("--out must be a new or empty folder")

    # A clean checkout can use the template. Never mix a partial local build
    # or stale template with the other executable.
    built = ROOT / "out"
    local = any((built / Path(name).name).exists() for name in USB_BINARIES)
    for name in USB_BINARIES:
        template = ROOT / "key" / name
        binary = built / template.name
        if not template.is_file() or not template.stat().st_size:
            ap.error(f"missing or empty template binary: {name}")
        if local and (not binary.is_file() or binary.read_bytes() != template.read_bytes()):
            ap.error(f"build/template mismatch: {name}; run a complete SH4 build")

    files = {p.relative_to(ROOT / "key").as_posix(): p.read_bytes()
             for p in (ROOT / "key").rglob("*")
             if p.is_file() and "MFI" not in p.relative_to(ROOT / "key").parts}
    # the key's autorun is always the encoded form of the readable source
    files["copie_scr.sh"] = transform((ROOT / "src/copie_scr.src.sh").read_bytes())
    mfi_added = False
    mfi_dir = a.mfi or (ROOT / "key" / "MFI")
    if mfi_dir.is_dir():
        for name in MFI:
            p = mfi_dir / name
            if not p.is_file():
                ap.error(f"{p}: missing")
            files["MFI/" + name] = p.read_bytes()
        src = mfi_dir / "SOURCE.txt"
        if src.is_file():
            files["MFI/SOURCE.txt"] = src.read_bytes()
        mfi_added = True
    if a.arm:
        files["CFW/fsprobe_write.marker"] = b"ARMED: consumed after one write attempt\n"

    for name, data in files.items():
        p = a.out / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        if p.read_bytes() != data:
            sys.exit(f"{p}: read back differs")
    print(f"{len(files)} files -> {a.out}  ({'ARMED for one write' if a.arm else 'NOT armed'})")
    if not mfi_added:
        print("no MFi identity: CarPlay will not connect")


if __name__ == "__main__":
    main()
