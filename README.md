# cic-coder-carplay

[![Views](https://hits.sh/github.com/DxSper/cic-coder-carplay.svg?label=views)](https://hits.sh/github.com/DxSper/cic-coder-carplay/)
[![Downloads](https://img.shields.io/github/downloads/DxSper/cic-coder-carplay/total?label=downloads)](https://github.com/DxSper/cic-coder-carplay/releases)
[![Latest release](https://img.shields.io/github/v/release/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/releases/latest)
[![Stars](https://img.shields.io/github/stars/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/stargazers)
[![Last commit](https://img.shields.io/github/last-commit/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/commits/main)

A USB stick for BMW **CIC HIGH** head units. From the car's own iDrive menu it writes the
coding CarPlay needs, then installs CarPlay.

**No coding hardware needed.** Everything runs from one USB stick: no laptop, no BimmerCode,
no ENET cable, no E-Sys. Coding and the CarPlay install both go over USB.

> Covers **CIC HIGH** across F-series and late E-series: the stick matches your car's **CAFD
> version** against a 74-version catalogue (see [COMPATIBILITY.md](COMPATIBILITY.md)). The
> on-stick re-sign is byte-for-byte verified against a real car's Signature and the write is
> bench-validated; power-cycle persistence on a real car is the one open item.
> **A failed EEPROM write can brick the unit. Use at your own risk.**

## What's on the stick

An on-screen menu, a coding writer, and the CarPlay files. Plug the stick in with the car on;
the menu appears on the display and you drive it with the iDrive knob.

| Path | What it is |
|---|---|
| `src/dxmenu.c` | the on-screen menu |
| `src/remotehmi_writer.c` | the coding writer: backup, write, read-back, rollback |
| `src/dxknob_probe.c` | read-only knob/version probe (writes nothing; for compatibility checks) |
| `src/copie_scr.src.sh` | the script the car runs when the stick is inserted (readable form) |
| `key/` | the stick template, with CarPlay 2027.1.43 — no car data, not armed |
| `tools/make_key.py` | builds a ready stick from the template plus your own private files |
| `tools/make_release.py` | builds the plug-and-play release zip (stick + SHA256SUMS) |
| `key/tutorial.txt` | short quick-start that ships on every stick |
| `tools/build.sh` | compiles the menu and the writer (QNX 6.3.2 SH4 toolchain) |
| `tests/` | offline test of the menu navigation |

## Source vs. what runs on the stick

The stick carries a **compiled** binary of `src/` — the CIC runs SH4/QNX machine code, not C.
The source is all here, and `tools/build.sh` is the exact command that produces the binary, so
you can rebuild it yourself and check it matches. Nothing is hidden behind a blob.

Two things are treated specially:

- **Your coding and its signature** (`Cod_Master_HMI.*.bin`, `Signature.*.bin`) are **never**
  committed: they are specific to one car. Never use another car's.
- **The MFi identity** (`certificate.p7b`, `identity.pk8`) is **bundled** in `key/MFI/` so a
  stick connects out of the box. It is a shared experimental identity from the public
  [DiPlay 0.2.6](https://github.com/shihabal3amri/DiPlay/releases/tag/v0.2.6) APK — see
  `key/MFI/SOURCE.txt`. It is **not** an Apple-issued certificate and Apple may stop trusting
  it at any time; if you have your own identity, pass `--mfi YOUR_DIR` to `make_key.py`.

`.gitignore` blocks the car-specific coding and the BMW firmware files.

## Build

Prebuilt SH4 binaries ship in the [latest release](../../releases/latest)
(`cic-coder-carplay-bin-*.zip`, with `SHA256SUMS`), so building is optional — do it to audit or
rebuild from source. To compile yourself:

```sh
CIC_LIBS=/path/to/your/cic/libs tools/build.sh
```

Needs the QNX 6.3.2 SH4 toolchain and two libraries copied from your own CIC (`libgf.so.1` and
the layer-manager client). Output goes to `out/`.

## Make a stick

```sh
python tools/make_key.py --out OUT_DIR --arm
```

`--mfi MFI_DIR` is optional: without it the bundled identity in `key/MFI/` is used, so CarPlay
connects without you supplying anything. Copy the contents of `OUT_DIR` to the root of a FAT32
stick. Without `--arm` the menu shows but nothing is written. With `--arm`, exactly one write
attempt is allowed. In-car steps are in `key/README-INSTALL.txt`.

To publish a release zip users unzip straight onto a FAT32 stick:

```sh
python tools/make_release.py --version 0.2.1 --out dist --arm
```

produces `dist/cic-coder-carplay-stick-v0.2.1.zip` + `SHA256SUMS` + `build-log.txt`.

On a car that is not in the supported list the stick writes nothing: it saves
`LOGS/CICINFO.TXT`, the menu and writer logs, and the car's coding blocks under `BACKUP/`, and
writes `SEND-LOGS.txt` telling the user which files to send. Those logs are how a build gets
added.

## Compatibility

Target is the **CIC HIGH** head unit — fitted to both F-series and late E-series cars, not a
specific body. The stick reads the car's **CAFD version** and matches it against a catalogue of
**74 CAFD_000000F9 versions** (PSdzData-derived). The full list is in
[COMPATIBILITY.md](COMPATIBILITY.md); the authoritative source is `src/catalog.h`.

- **74 versions catalogued** (all sharing the same 6-parameter coding), from `006_003_006` to
  `007_056_119`. On a version that is absent the stick refuses and saves logs.
- **Proven:** the edit-set per version (byte-level PSdzData evidence), the on-stick re-sign
  (byte-for-byte against a real car's Signature), and the write + rollback (emulated bench).
- **Open:** power-cycle persistence on a real car.
- **Community reports (unverified):** an F11 got CarPlay without the owner coding it (factory
  coding may already have `REMOTE_HMI` aktiv). On the oldest `09` firmware the USB driver can
  hang and needs a power-cycle.

If your CAFD version isn't in the catalogue, the probe + log procedure is in the discussion thread.

## Safety

- disarmed by default, with a "YES" confirmation on the knob;
- refuses if the car's coding isn't the expected reference;
- backup written to the stick and read back before the first byte;
- read-back after writing, automatic rollback on failure;
- "Restore original coding" works even from a disarmed stick.

## Licences and credits

- This project's own code: [PolyForm Noncommercial 1.0.0](LICENSE.md) -- free to use, modify and
  share, **not to sell**. Third-party components in `key/` keep their own licences ([NOTICE.md](NOTICE.md)).
- CarPlay (`key/CPL`, `key/CPLSET`, `key/ICONS`, `key/carplay`): version 2027.1.43 from
  [FullBashes/bmw-cic-mmi](https://github.com/FullBashes/bmw-cic-mmi), based on
  [wdijahah/bmw-cic-mmi](https://github.com/wdijahah/bmw-cic-mmi). GPL-3.0 except for the
  components listed in `key/NOTICE`.
- `key/CPL/cicaalive` and `key/CPL/dspload`: josemalm32, PolyForm Noncommercial 1.0.0.
- `dxmenu` reuses the display code from
  [AAPlugin](https://github.com/josemalm32/bmw-cic-androidauto) by josemalm32: PolyForm
  Noncommercial 1.0.0 — **no commercial use** (`key/AAPLUGIN-LICENSE.md`, `key/AAPLUGIN-NOTICE.md`).

- Inspired by the closed-source EWESB / "Subwoofer" CIC coder: this project is an
  independent, open reimplementation — different code, no shared binaries.
- How it differs from those closed tools: see [COMPARISON.md](COMPARISON.md).

Not affiliated with BMW or Apple.

## Contact

[@0xSper on SpoolStreet](https://spoolstreet.com/members/0xsper.19457/) — send a DM there for
build requests or questions.
