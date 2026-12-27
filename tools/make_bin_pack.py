#!/usr/bin/env python3
"""Bundle the prebuilt SH4 binaries (+ SHA256SUMS) so users don't need the QNX toolchain.

  python tools/make_bin_pack.py --out-dir out --pack dist/bin-pack --zip dist/cic-coder-carplay-bin-v0.1.0.zip

Expects out/dxknob_probe, out/dxmenu, out/remotehmi_writer (build them with tools/build.sh).
"""
import argparse
import hashlib
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BINS = ("dxknob_probe", "dxmenu", "remotehmi_writer")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out-dir", type=Path, default=ROOT / "out", help="folder with the built binaries")
    ap.add_argument("--pack", type=Path, required=True)
    ap.add_argument("--zip", type=Path)
    a = ap.parse_args()

    files = {}
    for b in BINS:
        p = a.out_dir / b
        if not p.is_file():
            ap.error(f"{p}: not found (build it first with tools/build.sh)")
        files[b] = p.read_bytes()
    files["README-BIN.txt"] = (ROOT / "tools" / "README-BIN.txt").read_bytes()
    sums = "".join(f"{hashlib.sha256(files[n]).hexdigest()}  {n}\n" for n in sorted(files))
    files["SHA256SUMS"] = sums.encode()

    for name, data in files.items():
        p = a.pack / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    print(f"{len(files)} files -> {a.pack}")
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
