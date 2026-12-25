#!/usr/bin/env python3
"""Assemble the read-only probe tester pack (+ SHA256SUMS) into a folder, and optionally a zip.

  python tools/make_probe_pack.py --probe out/dxknob_probe --out dist/probe-pack --zip dist/probe-pack.zip

The pack contains ONLY the read-only probe, its autorun and a readme. No coding, no
signature, no writer, no arm marker -- it cannot write to a car.
"""
import argparse
import hashlib
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from encdec_sh import transform

ROOT = Path(__file__).resolve().parent.parent


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--probe", type=Path, required=True, help="built out/dxknob_probe")
    ap.add_argument("--out", type=Path, required=True, help="pack folder to create")
    ap.add_argument("--zip", type=Path, help="also write this zip")
    a = ap.parse_args()
    if not a.probe.is_file():
        ap.error(f"{a.probe}: not found (build it first with tools/build.sh)")

    files = {
        "probe/dxknob_probe": a.probe.read_bytes(),
        "README-PROBE.txt": (ROOT / "probe/README-PROBE.txt").read_bytes(),
        "copie_scr.sh": transform((ROOT / "probe/copie_scr.src.sh").read_bytes()),
    }
    sums = "".join(f"{hashlib.sha256(files[n]).hexdigest()}  {n}\n" for n in sorted(files))
    files["SHA256SUMS"] = sums.encode()

    for name, data in files.items():
        p = a.out / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    print(f"{len(files)} files -> {a.out}")
    print(sums, end="")
    if a.zip:
        a.zip.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(a.zip, "w", zipfile.ZIP_DEFLATED) as z:
            for name in files:
                z.writestr(name, files[name])
        print(f"zip -> {a.zip}")
        print(f"zip sha256 = {hashlib.sha256(a.zip.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
