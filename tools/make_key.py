#!/usr/bin/env python3
"""Assemble a ready USB key folder: key/ + YOUR private files, which never go into git.

  python tools/make_key.py --coding DIR --mfi DIR --out DIR [--arm]

--coding  Cod_Master_HMI.orig.bin / .mod.bin (120 bytes), Signature.orig.bin / .mod.bin (132 bytes)
--mfi     certificate.p7b, identity.pk8 (without them CarPlay installs but does not connect)
--out     new or empty folder; copy its content to the root of the FAT32 stick
--arm     adds CFW/fsprobe_write.marker: ONE write attempt. Without it nothing can be coded.
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from encdec_sh import transform

ROOT = Path(__file__).resolve().parent.parent
CODING = {"Cod_Master_HMI.orig.bin": 120, "Cod_Master_HMI.mod.bin": 120,
          "Signature.orig.bin": 132, "Signature.mod.bin": 132}
MFI = ("certificate.p7b", "identity.pk8")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--coding", type=Path, required=True)
    ap.add_argument("--mfi", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--arm", action="store_true")
    a = ap.parse_args()
    if a.out.exists() and (not a.out.is_dir() or any(a.out.iterdir())):
        ap.error("--out must be a new or empty folder")

    files = {p.relative_to(ROOT / "key").as_posix(): p.read_bytes()
             for p in (ROOT / "key").rglob("*") if p.is_file()}
    # the key's autorun is always the encoded form of the readable source
    files["copie_scr.sh"] = transform((ROOT / "src/copie_scr.src.sh").read_bytes())
    for name, size in CODING.items():
        p = a.coding / name
        if not p.is_file() or p.stat().st_size != size:
            ap.error(f"{p}: missing, or not {size} bytes")
        files["CFW/" + name] = p.read_bytes()
    if a.mfi:
        for name in MFI:
            p = a.mfi / name
            if not p.is_file():
                ap.error(f"{p}: missing")
            files["MFI/" + name] = p.read_bytes()
    if a.arm:
        files["CFW/fsprobe_write.marker"] = b"ARMED: consumed after one write attempt\n"

    for name, data in files.items():
        p = a.out / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        if p.read_bytes() != data:
            sys.exit(f"{p}: read back differs")
    print(f"{len(files)} files -> {a.out}  ({'ARMED for one write' if a.arm else 'NOT armed'})")
    if not a.mfi:
        print("no --mfi: CarPlay will not connect")


if __name__ == "__main__":
    main()
