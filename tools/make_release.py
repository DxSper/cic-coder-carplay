#!/usr/bin/env python3
"""Build one plug-and-play release zip for a FAT32 stick.

  python tools/make_release.py --version X.Y.Z --out DIR [--arm]

Assembles the public stick without an MFi identity,
zips the contents at the ZIP ROOT so users unzip straight onto a FAT32 stick,
and writes SHA256SUMS + build-log.txt next to the zip. --arm makes a one-attempt
stick.
"""
import argparse
import hashlib
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_key import PUBLIC_FILES, USB_BINARIES

ROOT = Path(__file__).resolve().parent.parent


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", required=True)
    ap.add_argument("--out", type=Path, required=True)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--arm", action="store_true")
    mode.add_argument("--diagnostic", action="store_true", help="native HMI reader only")
    a = ap.parse_args()

    binaries = () if a.diagnostic else USB_BINARIES
    for name in binaries:
        if not (ROOT / "out" / Path(name).name).is_file():
            ap.error("release requires a complete SH4 build in out/")
    a.out.mkdir(parents=True, exist_ok=True)
    product = "cic-native-read" if a.diagnostic else "cic-coder-carplay-stick"
    zipname = a.out / f"{product}-v{a.version}.zip"

    with tempfile.TemporaryDirectory() as td:
        stick = Path(td).resolve() / "stick"
        cmd = [sys.executable, str(ROOT / "tools" / "make_key.py"),
               "--out", str(stick)]
        if a.arm:
            cmd.append("--arm")
        if a.diagnostic:
            cmd.append("--diagnostic")
        subprocess.run(cmd, check=True)

        nfiles = 0
        allowed = set(PUBLIC_FILES) | {"copie_scr.sh"}
        if a.diagnostic:
            allowed = {"copie_scr.sh", "dx/native-read.sh"}
        if a.arm:
            allowed.add("CFW/fsprobe_write.marker")
        candidate = Path(td) / zipname.name
        # Fixed metadata and stored bytes avoid filesystem and zlib variation.
        with zipfile.ZipFile(candidate, "w") as z:
            for p in sorted(stick.rglob("*"), key=lambda p: p.relative_to(stick).as_posix()):
                if p.is_file():
                    name = p.relative_to(stick).as_posix()
                    if name not in allowed or p.resolve() != p:
                        ap.error(f"unexpected release entry: {name}")
                    entry = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                    entry.create_system = 3
                    entry.external_attr = 0o100644 << 16
                    z.writestr(entry, p.read_bytes())
                    nfiles += 1
        hashes = []
        with zipfile.ZipFile(candidate) as z:
            bad = z.testzip()
            if bad is not None:
                ap.error(f"bad archive entry: {bad}")
            if a.diagnostic and (set(z.namelist()) != allowed or any(
                    not z.read(name) or z.read(name) != (stick / name).read_bytes()
                    for name in allowed)):
                ap.error("incomplete or inconsistent diagnostic package")
            for name in binaries:
                payload = z.read(name)
                if payload != (ROOT / "out" / Path(name).name).read_bytes():
                    ap.error(f"archive/build mismatch: {name}")
                hashes.append(f"{hashlib.sha256(payload).hexdigest()}  {name}\n")
        zipname.write_bytes(candidate.read_bytes())

    sha = hashlib.sha256(zipname.read_bytes()).hexdigest()
    (a.out / "SHA256SUMS").write_bytes(f"{sha}  {zipname.name}\n".encode("utf-8"))
    log = (
        f"{'CIC native read only' if a.diagnostic else 'cic-coder-carplay stick'} v{a.version}\n"
        f"arm: {'yes (one write attempt)' if a.arm else 'no'}\n"
        f"files: {nfiles}\n"
        f"sha256: {sha}\n" + "".join(hashes))
    (a.out / "build-log.txt").write_bytes(log.encode("utf-8"))
    print(f"{zipname}  ({sha})")


if __name__ == "__main__":
    main()
