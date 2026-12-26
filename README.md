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
> catalogue describes coding layouts. It does not certify knob support, installation or
> power-cycle persistence on every unit.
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
| `tools/make_key.py` | assembles the stick from `key/`; no vehicle coding files required |
| `tools/make_release.py` | builds the plug-and-play release zip (stick + SHA256SUMS) |
| `key/tutorial.txt` | short quick-start that ships on every stick |
| `tools/build.sh` | compiles the menu and the writer (QNX 6.3.2 SH4 toolchain) |
| `tools/ci-host.sh` | runs the offline checks, including the native simulators |
| `tools/bench/sim/` | synthetic writer and menu simulations, no private VM |
| `tests/` | offline navigation model for all six options |

## Source vs. what runs on the stick

The stick carries a **compiled** binary of `src/` — the CIC runs SH4/QNX machine code, not C.
The source is all here, and `tools/build.sh` is the exact command that produces the binary, so
you can rebuild it yourself and check it matches. Nothing is hidden behind a blob.

Two things are treated specially:

- **Your coding and its signature** (`Cod_Master_HMI.*.bin`, `Signature.*.bin`) are **never**
  committed: they are specific to one car. Never use another car's.
- **The MFi identity** (`certificate.p7b`, `identity.pk8`) is **bundled** in `key/MFI/`.
  It is a shared experimental identity from the public
  [DiPlay 0.2.6](https://github.com/shihabal3amri/DiPlay/releases/tag/v0.2.6) APK — see
  `key/MFI/SOURCE.txt`. It was **not issued to us**. Its presence does not guarantee
  authentication. The prerequisite check tests file sizes, not certificate validity.

`.gitignore` blocks the car-specific coding and the BMW firmware files.

## Build

Prebuilt SH4 binaries ship in the [latest release](../../releases/latest)
(`cic-coder-carplay-bin-*.zip`, with `SHA256SUMS`), so building is optional — do it to audit or
rebuild from source. To compile yourself:

```sh
CIC_LIBS=/path/to/your/cic/libs tools/build.sh
```

Needs the QNX 6.3.2 SH4 toolchain and two libraries copied from your own CIC (`libgf.so.1` and
the layer-manager client). Output goes to `out/`. A full build also refreshes
`key/dx/dxmenu` and `key/CFW/remotehmi_writer` and compares them byte for byte.
Without `CIC_LIBS`, the build skips the menu and leaves `key/` unchanged.

## Make a stick

```sh
python tools/make_key.py --out OUT_DIR --arm
```

`--mfi MFI_DIR` is optional. Copy the contents of `OUT_DIR` to the root of a FAT32 stick.
`--arm` makes APPLY eligible for a coding attempt. It does not confirm the action.
See [Safety](#safety) and `key/README-INSTALL.txt`.

`make_key.py` uses `key/`. If either local executable exists in `out/`, both
must match the template. The release builder requires both, reopens the ZIP,
checks its entries and records both binary hashes in `build-log.txt`.

The USB root corresponds to the **contents** of the `key/` template. The menu,
writer and installer all look for `MFI/` at that root. The menu and writer check
file type and size, not whether an iPhone will accept the identity.

To publish a release zip users unzip straight onto a FAT32 stick:

```sh
python tools/make_release.py --version 0.2.1 --out dist --arm
```

produces `dist/cic-coder-carplay-stick-v0.2.1.zip` + `SHA256SUMS` + `build-log.txt`.

An unsupported version blocks APPLY before any EEPROM write. The launcher can collect
diagnostic logs on USB. A menu refusal may occur before a backup exists. Keep backups
private and redact identifiers from any log excerpts you share.

## Compatibility

Target is the **CIC HIGH** head unit — fitted to both F-series and late E-series cars, not a
specific body. The stick reads the car's **CAFD version** and matches it against a catalogue of
**74 CAFD_000000F9 versions** (PSdzData-derived). The full list is in
[COMPATIBILITY.md](COMPATIBILITY.md); the authoritative source is `src/catalog.h`.

- **74 versions catalogued** (all sharing the same 6-parameter coding), from `006_003_006` to
  `007_056_119`. On a version that is absent the stick refuses and saves logs.
- **Bench evidence:** write and rollback on an emulated unit. The version sweep varies
  the CAFD header on one F30 baseline; it does not exercise 74 independent vehicle dumps.
- **Open:** controller support on other builds and persistence after a real power cycle.
- **Community reports (unverified):** an F11 got CarPlay without the owner coding it (factory
  coding may already have `REMOTE_HMI` aktiv). On the oldest `09` firmware the USB driver can
  hang and needs a power-cycle.

If your CAFD version isn't in the catalogue, the probe + log procedure is in the discussion thread.

## Tests

Run `bash tools/ci-host.sh` from the repository root. See
[Validation](docs/VALIDATION.md) for dependencies, what the tests exercise and
which results require the private QNX bench.

## Safety

**APPLY starts with your CIC's current 120-byte HMI block.** Only the masks for
`REMOTE_HMI`, `A4A`, `TERMINAL_UI`, `A4A_REMOTE_APPS`, `CONNECTED_DRIVE` and `SVS`
change. Other settings are preserved, even on a byte shared with one of these fields.

- **Compatibility:** an unknown CAFD version, an out-of-range witness, inconsistent
  coding or an unavailable required read blocks coding. A different unrelated setting
  is not a reason to refuse. The current writer reads EEPROM directly.
- **Armed means eligible.** The USB marker permits one APPLY write attempt. It
  does not override the compatibility, signature, installation or backup checks.
- **YES is the human decision.** The confirmation page starts on NO. Selecting
  APPLY alone does not write. Turn to YES and press the knob to confirm.
- **Recovery:** the writer saves and rereads a backup before writing, verifies the
  result and attempts rollback on failure. RESTORE has its own confirmation and
  needs an unambiguous backup for the current coding, not the APPLY marker.
- **Already coded:** a consistent target needs no coding write. Immediate read-back
  does not prove persistence. The current launcher can start installation before a
  power cycle.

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
