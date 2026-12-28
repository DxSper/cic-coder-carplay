#!/usr/bin/env python3
"""Assemble a USB folder from the public key/ template.

  python tools/make_key.py --out DIR [--arm] [--mfi DIR]

--mfi     local use only. Supply your own certificate.p7b and identity.pk8
          from outside this checkout. Never distribute the resulting folder.
--out     new or empty folder; copy its content to the root of the FAT32 stick
--arm     adds CFW/fsprobe_write.marker: ONE write attempt. Without it nothing can be coded.
--diagnostic  only the read-only HMI probe, without binaries or identity
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from encdec_sh import transform

ROOT = Path(__file__).resolve().parent.parent
MFI = ("certificate.p7b", "identity.pk8")
USB_BINARIES = ("dx/dxmenu", "CFW/remotehmi_writer")

# Only reviewed paths may leave the checkout. Never sweep up backups,
# local identities, or a marker left on a previously used stick.
PUBLIC_FILES = USB_BINARIES + (
    "AAP/AAPlugin.manifest",
    "AAP/AAPlugin.so",
    "AAP/AAPlugin.xml",
    "AAP/aapsplash",
    "AAP/cicaalive",
    "AAP/dspload",
    "AAP/install.sh",
    "AAP/libcicaa.so",
    "AAPLUGIN-LICENSE.md",
    "AAPLUGIN-NOTICE.md",
    "BACKUP/.gitkeep",
    "CPL/CPPlugin.manifest",
    "CPL/CPPlugin.so",
    "CPL/CPPlugin.xml",
    "CPL/auxsrc",
    "CPL/cicaalive",
    "CPL/cplsplash",
    "CPL/dspload",
    "CPL/fw/rtl8821c_config.bin",
    "CPL/fw/rtl8821c_fw.bin",
    "CPL/fw/rtw8821c_fw.bin",
    "CPL/h264blob.bin",
    "CPL/h264blob_2026684.bin",
    "CPL/h264blob_2362232.bin",
    "CPL/h264blob_2362340.bin",
    "CPL/h264blob_2363004.bin",
    "CPL/install.sh",
    "CPL/libcicplay.so",
    "CPLSET/arrows-near.txt",
    "CPLSET/arrows-street.on",
    "CPLSET/arrows.on",
    "CPLSET/autostart.off",
    "CPLSET/buttons.txt",
    "CPLSET/callpop.on",
    "CPLSET/calls-list.on",
    "CPLSET/cardata.on",
    "CPLSET/charge.txt",
    "CPLSET/drive.txt",
    "CPLSET/keeppic.on",
    "CPLSET/maxfps.txt",
    "CPLSET/mirror.on",
    "CPLSET/name.txt",
    "CPLSET/popups.on",
    "CPLSET/switches.list",
    "ICONS/icon_104.png",
    "ICONS/icon_156.png",
    "ICONS/icon_256.png",
    "LICENCE.rtlwifi-firmware.txt",
    "LICENSE",
    "MBEDTLS-LICENSE.txt",
    "NOTICE",
    "README-INSTALL.txt",
    "VERSION",
    "carplay/install.sh",
    "carplay/remove.sh",
    "dx/support.sh",
    "tutorial.txt",
)


def checked_path(root, name, ap):
    p = root / name
    if p.resolve() != p:
        ap.error(f"linked input: {name}")
    return p


def diagnostic_files():
    launcher_path = ROOT / "src/native_read.src.sh"
    reader_path = ROOT / "key/dx/support.sh"
    if any(p.resolve() != p for p in (launcher_path, reader_path)):
        raise ValueError("linked diagnostic input")
    launcher = launcher_path.read_bytes()
    reader = reader_path.read_bytes()
    if not launcher or not reader:
        raise ValueError("empty diagnostic input")
    return {"dx/native-read.sh": reader, "copie_scr.sh": transform(launcher)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mfi", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--arm", action="store_true")
    ap.add_argument("--diagnostic", action="store_true")
    a = ap.parse_args()
    if a.out.exists() and (not a.out.is_dir() or any(a.out.iterdir())):
        ap.error("--out must be a new or empty folder")

    if a.diagnostic:
        if a.arm or a.mfi is not None:
            ap.error("--diagnostic cannot be combined with --arm or --mfi")
        try:
            files = diagnostic_files()
        except ValueError as exc:
            ap.error(str(exc))
        (a.out / "dx").mkdir(parents=True)
        for name, payload in files.items():
            (a.out / name).write_bytes(payload)
        return

    # A clean checkout can use the template. Never mix a partial local build
    # or stale template with the other executable.
    built = ROOT / "out"
    local = any((built / Path(name).name).exists() for name in USB_BINARIES)
    for name in USB_BINARIES:
        template = checked_path(ROOT / "key", name, ap)
        binary = checked_path(built, template.name, ap)
        if not template.is_file() or not template.stat().st_size:
            ap.error(f"missing or empty template binary: {name}")
        if local and (not binary.is_file() or binary.read_bytes() != template.read_bytes()):
            ap.error(f"build/template mismatch: {name}; run a complete SH4 build")

    files = {}
    for name in sorted(PUBLIC_FILES):
        p = checked_path(ROOT / "key", name, ap)
        if p.is_file():
            files[name] = p.read_bytes()
    # the key's autorun is always the encoded form of the readable source
    files["copie_scr.sh"] = transform(checked_path(ROOT, "src/copie_scr.src.sh", ap).read_bytes())
    if a.mfi is not None:
        mfi_dir = a.mfi.resolve()
        if not mfi_dir.is_dir() or ROOT == mfi_dir or ROOT in mfi_dir.parents:
            ap.error("--mfi requires a local directory outside the checkout")
        for name in MFI:
            p = checked_path(mfi_dir, name, ap)
            if not p.is_file() or not p.stat().st_size:
                ap.error(f"--mfi requires nonempty {name}")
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
    if a.mfi is None:
        print("no MFi identity: CarPlay will not connect")


if __name__ == "__main__":
    main()
