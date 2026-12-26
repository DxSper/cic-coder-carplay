# CIC HIGH validation

These results describe the candidate tested on 2026-12-26. Its two binary
hashes match v0.2.2. The bench used synthetic MFi files, not a live phone.
These results do not cover the separate installation action in development.

**Recovery limitation discovered after the original campaign:** with an
injected EEPROM byte matching neither the old nor the new value, the
v0.2.2 writer refused recovery (exit 2) despite a valid backup. The original
51 cases did not exercise this fault. It has not been observed on a real car.

| Executable extracted from the test ZIP | SHA-256 |
|---|---|
| `dx/dxmenu` | `2448c15601684b294f980c9a7544a0c5325b227e5af18c86d68de9aca735b817` |
| `CFW/remotehmi_writer` | `44a517faf821c71efd686df2bf79f58de406d2914b139a9265e63d823b167c13` |

## Reproducible without the VM

Run `bash tools/ci-host.sh` from the repository root. Tested with Git Bash,
GCC/MinGW and Python 3 on Windows. The test copy contained only `src/`,
`tools/` and `tests/`. No vehicle dump, USB template, QNX SDK or MFi identity
was used. The file-size checks use nonfunctional synthetic files.

| Check | Result | Scope |
|---|---|---|
| C edit set, verdict and reconstruction | Pass | Field masks, input checks and synthetic vectors |
| Navigation model | 24/24 | Six options, default NO, YES, RESTORE, REMOVE, CANCEL and wraparound |
| Native menu simulation | 20,000 runs, no reported violations | Actual menu logic, simulated display delays and queued events; not a physical knob |
| Native writer simulation | 77,181 invocations, no reported violations | In-memory faults, recovery, unrelated settings and multiple synthetic cars |

The native simulators are in `tools/bench/sim/`. They model the hardware and
cannot establish power-loss durability or actual display behavior.

## Private SH4/QNX bench

The emulator, its images, vehicle-specific fixtures, scripts and raw logs are
not part of the public test suite. These results cannot be reproduced from
this repository alone.

- **11/11 checks passed** with the candidate executables, both before and after
  moving the bench. Tests covered unknown version, invalid witness, inconsistent
  data, missing or misplaced MFi files, already-coded state, write, rollback
  and both confirmation choices. NO did not launch the writer; the three
  emulated blocks were unchanged before YES.
- **51/51 fault and recovery cases passed** in one run on the private FAT
  bench, without rerunning failed cases. This included interrupted writes,
  interrupted recovery, a truncated backup and two vehicles sharing a stick.
  The final two RESTORE cases detected the controller in 0.95 and 0.81 seconds
  of host time. Both restored the original HMI, signature and mirror, including
  after a second invocation. These are not physical controller timings.
- **Installation failure:** with no emulated hard disk, the installer reported
  the missing directory, returned an error and did not request a reboot. The
  launcher propagated the failure. With a RAM disk, the unmodified installer
  reached the plugin step but could not remount the emulator's frozen flash.
- **Simulated storage:** a separate run used QNX RAM storage for the HDD and
  the plugin directory. Only the test wrapper redirected the plugin path,
  substituted a writable-volume check for the flash remount and recorded the
  reboot request instead of rebooting. The launcher reached installation after
  YES, consumed the marker and reported completion. All three plugin files
  and four runtime files matched their inputs byte for byte. The DSP image was
  nonempty and the coding blocks still matched the post-write read-back.
  This does not turn the failed flash remount into a pass.
- **Catalogue sweep:** the version-selection check accepted 74 versions and rejected
  five absent versions by varying the header on one F30 baseline. This tests
  version selection, not independent layouts or 74 installations. The current
  private check groups the 74 versions into 11 HMI layouts (group 3000).
  All six edited fields share offsets, masks and value sets across those layouts.
  Real captures for `007_006_059` and `007_003_022` passed the read-only
  checks, covering **2 of 11**. The suite fails the coverage check for the
  other nine; synthetic headers do not count as additional captures.

The current menu reads EEPROM directly. There is no diagnostic-first fallback.
Five of the six field checks accept both possible single-bit states; `REMOTE_HMI`
can reject reserved encodings. These checks are not independent proof of a
layout. The already-coded shortcut in the verdict precedes the field checks.

## What remains a vehicle test

The guest uses volatile EEPROM, a simulated controller and a FAT16 test image.
The menu is driven without drawing. The launcher is invoked from its decoded
source, verified against the ZIP. A test marker is supplied only in the guest.
These checks do not prove physical FAT32 autorun, real flash remounts, persistence
after ignition off, a live iPhone connection or operation on every CIC HIGH build.
The v0.2.2 launcher can start installation after immediate read-back; it does
not wait for a power-cycle check.
