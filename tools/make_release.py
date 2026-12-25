#!/usr/bin/env python3
"""Build one plug-and-play release zip for a FAT32 stick.

  python tools/make_release.py --coding DIR --version X.Y.Z --out DIR [--arm]

Assembles the stick (key/ template + coding + bundled MFi identity), zips the
contents at the ZIP ROOT so users unzip straight onto a FAT32 stick, and writes
SHA256SUMS + build-log.txt next to the zip. --arm makes a one-attempt stick.
"""
import argparse
import hashlib
import subprocess
import sys
import tempfile
import zipfile
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--coding", type=Path, required=True,
                    help="folder with Cod_Master_HMI.orig/mod.bin and Signature.orig/mod.bin")
    ap.add_argument("--version", required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--arm", action="store_true")
    a = ap.parse_args()

    a.out.mkdir(parents=True, exist_ok=True)
    zipname = a.out / f"cic-coder-carplay-stick-v{a.version}.zip"

    with tempfile.TemporaryDirectory() as td:
        stick = Path(td) / "stick"
        cmd = [sys.executable, str(ROOT / "tools" / "make_key.py"),
               "--coding", str(a.coding), "--out", str(stick)]
        if a.arm:
            cmd.append("--arm")
        subprocess.run(cmd, check=True)

        nfiles = 0
        with zipfile.ZipFile(zipname, "w", zipfile.ZIP_DEFLATED) as z:
            for p in sorted(stick.rglob("*")):
                if p.is_file():
                    z.write(p, p.relative_to(stick).as_posix())
                    nfiles += 1

    sha = hashlib.sha256(zipname.read_bytes()).hexdigest()
    (a.out / "SHA256SUMS").write_text(f"{sha}  {zipname.name}\n")
    (a.out / "build-log.txt").write_text(
        f"cic-coder-carplay stick v{a.version}\n"
        f"built: {datetime.now(timezone.utc).isoformat()}\n"
        f"coding: {a.coding.resolve()}\n"
        f"arm: {'yes (one write attempt)' if a.arm else 'no'}\n"
        f"files: {nfiles}\n"
        f"sha256: {sha}\n")
    print(f"{zipname}  ({sha})")


if __name__ == "__main__":
    main()
