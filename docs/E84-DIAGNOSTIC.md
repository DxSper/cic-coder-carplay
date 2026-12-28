# X1 E84 and X5 E70: unknown CIC coding version

One owner reported `CAFD 015_015_015 NOT IN CATALOG` three times on a
2009 X1 running v0.3.0. The owner described the unit as factory-installed
and unmodified. Only the refusal display was confirmed on that vehicle.
There is no evidence that the knob failed: this path exits before input starts.

## What the data establishes

`src/catalog.h` formats bytes 5–7 of the eight-byte F9 header as decimal.
The early refusal in `src/dxmenu.c` requires the five-byte F9 prefix and
complete initial reads. Consequently the reported value implies the test
header `05 00 00 00 F9 0F 0F 0F`. This is a reconstruction from the log,
not an EEPROM dump. Nothing identifies `0F` as a placeholder here.

Local inventory, 2026-12-27:

| PSdZData | `swe/cafd/cafd_*.caf.*` | F9 versions | Any `*.caf.015_015_015` |
|---|---:|---:|---:|
| 4.37.31 | 6,558 | 110 | 0 |
| 4.63.22 Lite | 7,180 | 110 | 0 |

The F9 filenames and contents match across editions. Prefix counts are
004: 3, 005: 31, 006: 27, 007: 49. All 74 catalogue versions occur in both.
This only compares files; it does not establish a valid coding layout for
the reported version.

In both editions `mapping/brref.xml` lines 29–41 place `E084` under `E89X`.
Neither installation has `mainseries/E89X` or `kiswb/E89X`. Searching
`mainseries` for `HU_CIC.odx-d` finds F001, F010, F020 and F025 only.
The series mapping is not a per-vehicle CAFD assignment. The missing
coverage explains why these data sets cannot resolve the case, not why
the unit returned that value.

The X5 has a different data path: in both editions `brref.xml` lines
18–22 put `E070` under `E070`, not `E89X`. Both also lack
`mainseries/E070` and `kiswb/E070`. The same refusal on these two chassis
does not identify a common coding index. For a replacement unit, identify
the donor CIC separately. A useful comparison needs the actual CIC coding
index and a named parameter reading from that unit, not just its chassis.

## Connection or coding layout?

A community report describes USB Ethernet configuration in an F13 firmware
dump. The author reported no physical adapter test. This is not evidence
that a 2009 E84 loads the same driver, or that its coding layout matches
the F13. The stick does not use a network connection to read the identifier.

The external `bmw-cic-emulator` file `emulator/cic/coding.py` references
`params-f9-006-008-004.json` and `params-codingtool.json` in its model
loader. A model filename is not a measurement of this X1's `CAF_ID`.
Do not substitute `006_008_004` for `015_015_015` or add an alias.

| What the existing log shows | What to do next |
|---|---|
| `NOT IN CATALOG`, no second read | Share the short report and stick version. Older releases do not record a second read. |
| `caf_check=changed` or `unavailable` | Report the read discrepancy. Neither reading authorizes coding. |
| `hmi_mirror=different` or `unavailable` | Mention the mirror result separately. Do not restore a backup from another CIC. |
| `stable` and `match` | Include the software build if already known. The unknown layout still needs independent evidence. |
| No recognized refusal | The helper found no matching record. This is not a pass. Describe the screen rather than guessing a CAFD. |

## New diagnostic (not in v0.3.1)

After returning the display, the menu reopens CAF_ID once and compares
the first 120 bytes of the HMI mirror to the initial HMI read. The check
only runs when logging is available. It never replaces the initial ID or
resumes coding, even if a later read matches a catalogue entry.

| `DXMENU.TXT` field | Interpretation |
|---|---|
| `caf_check=stable` / `changed` | The two eight-byte reads agreed / disagreed. |
| `caf_check=unavailable` | The second read was missing or incomplete. |
| `hmi_mirror=match` / `different` | The compared HMI bytes agreed / disagreed. |
| `hmi_mirror=absent` / `unavailable` | Mirror not found / could not be read reliably. |

`stable` and `match` do **not** certify compatibility. `elapsed` is the
display-path timer, not the end of the extra reads. Share only redacted
`verdict=`, `refusal display=` and `caf_check=` lines. If already known,
include the CIC software version and integration level, not the VIN.
Do not retry a write, post a dump or use another model's coding data.

To prepare a short reply from an existing log, run
`python -I tools/refusal_report.py DXMENU.TXT` locally. This optional helper
prints only recognized CAFD refusal fields, without paths or free text.
Review the output before sharing. Missing checks are not inferred. Exit 0
means a refusal was found, 1 means none was recognized and 2 means the
input could not be read or the arguments were invalid.

## X5 E70: separate installer reading

The [2011 X5 owner](https://github.com/DxSper/cic-coder-carplay/issues/2)
reported the same refusal on v0.3.0. Their separate CarPlay installer
excerpt shows `vNICHT_AKTIV # 0x0` followed by `CIC Unsupported`. The
word `set` is part of the tool's reply to a read, not evidence of a write.
The installer message alone is ambiguous: an unavailable reading can
produce the same message.

To check an existing installer log locally, without reconnecting the stick:

```text
python -I tools/refusal_report.py --instmenu INSTMENU.TXT
1. INSTMENU REMOTE_HMI=inactive | coding compatibility=unknown
```

This mode recognizes `=== instmenu cpl` sessions with a single valid
`REMOTE_HMI` reply and a matching initial installer status. It prints
confirmed observations in file order, not the current vehicle state.
Missing, conflicting or incomplete checks are skipped. Exit 0 means at
least one observation, 1 means none, and 2 means invalid arguments or
an unreadable file. It does not pair sessions across logs. Even `active`
does not validate the CAFD or authorize a write. Share only the summary.

If the same session also contains a recognized `build:` line after the
support check, the summary distinguishes two fields:

- `build` is the HmiMain name the installer read.
- `profile` is the CarPlay profile the installer selected. It is not a
  substitute for the build, even if the names look similar.

For example, `build=unknown | profile=B1107-501-1121A` means that only
the profile is established. Conflicting names for a field become `unknown`.
The helper accepts short names and recognized full `CIC_L5` or `CIC_L6`
release lines. Full names also give a `variant`: for example, `L6-11`
means L6 Build 11. Both L6 Build 11 and L5 Build 12 have been listed as
`B1107-501-1121A` with a 2363004-byte DSP image. Neither the short name
nor the DSP size distinguishes them. The revision and timestamp are omitted.

The seven-line X5 excerpt ends before the build check. In the **existing**
log, look for `build: HmiMain CIC_` after the support message. Report only
the L5/L6 designation, B-number and Build number, or say the line is missing.
No new vehicle run is needed. This identifies the software, not the coding
layout. Do not select a replacement CAFD based on a matching name.

For an offline check in a QNX shell, the stick's helper also accepts
`ksh dx/support.sh --instmenu INSTMENU.TXT`. This narrow check recognizes
only the two 1121A release names above in the last installer session.
It prints `installer_build=B1107-501-1121A variant=L6-11 coding=unknown`
or the equivalent `L5-12` result. A matching short `B1107-501-1121A` line
before or after the full name does not change the result. A short name
alone, a profile alone, a different build or conflicting full names yield
`support=unknown`. Unlike the Python report, this
check does not interpret `REMOTE_HMI`. The launcher never imports an old
installer log as evidence about the current car.

## Diagnostic-only stick (development build)

To collect the six named states without shipping a writer, build a **separate**
archive from the source checkout:

```text
python -I tools/make_release.py --diagnostic --version 0.1.0-dev --out dist/native-read
```

Extract `cic-native-read-v0.1.0-dev.zip` at the root of an **empty FAT32**
stick. Do not mix it with an installer. It contains only `copie_scr.sh`
and `dx/native-read.sh`. No menu is expected. On a parked car with CIC
running, insert the stick and wait for USB activity to stop before removal.
Check `DXNATIVE.TXT` locally. Each run replaces that report. A missing,
incomplete or unavailable result is inconclusive. The probe does not check
the vehicle model, read a VIN, test persistence or authorize coding.
Physical USB startup on E70/E84 is not verified.

Before insertion, run `python -I tools/stick_assistant.py DRIVE_ROOT`
from the same source revision. For this diagnostic, it compares both
scripts byte for byte and rejects a mixed installer. For a normal coder
stick it checks the layout, not payload integrity. If the file system
is unknown, verify FAT32 in the drive properties.

## Optional on-unit reading with the coder (source builds only, not v0.3.1)

On a stick built from this revision, an empty `NATIVE.ON` file at the
USB root opts in to six named reads **only after** the menu closes with
the `015_015_015` refusal. This is not a general diagnostic-only switch:
it does not disable normal menu options on a supported car. Do not select
an install or coding action to obtain a report.

The launcher appends one `native_hmi` line to `DXSUPPORT.TXT` if the
native reader is present. It queries `REMOTE_HMI`, `A4A`, `TERMINAL_UI`,
`A4A_REMOTE_APPS`, `CONNECTED_DRIVE` and `SVS` by name. `unknown` is not
`inactive`. A missing line is not evidence that the features are absent.
The output of `get` looks like a command; it is never executed. Only the
fixed field names and recognized states are exported. No reading changes
the refusal, starts the writer or proves the location of a bit on the car.

On the reference QNX guest, `list` returned success even for a nonexistent
field, while `get` returned 2. With a synthetic `015_015_015` header, the
six native reads tracked four simulated HMI states (all inactive, all
active, REMOTE_HMI restricted with the rest active, all inactive again).
This exercises the guest dictionary, not software from either owner.

## What the menu actually observed

After an unknown F9 refusal, source builds log a `capabilities` line in
`DXMENU.TXT`. Resolution is the first collected drawing surface, not a
screen model. `display=available` means the refusal rendering path
completed. `coding_read=available` means the first HMI, signature and
CAF_ID reads returned the requested lengths, not that coding is supported.
The controller thread never started on this path, so `knob=unknown` is
expected. Build, DSP, audio and USB capabilities are not inferred.

## Regression evidence

`sh tools/bench/sim/run_menu.sh src/dxmenu.c 20000` tests the real menu
with simulated files, display, time and input. Nine refusal cases include
a changed ID that becomes known, a changed prefix, short and missing reads,
and an absent, short or different mirror. The tests also check that queued
turns and presses cannot start navigation, writing or installation.
Before the change the new assertions failed in six categories; afterward
20,038 traversals passed. `sh tools/bench/sim/run_menu_modes.sh` passed
20,094 traversals. `python -I -B tests/test_dxmenu_nav.py` passed.

On a volatile SH4/QNX guest with a synthetic F9 header, matching simulated
HMI blocks and no writer or installer, v0.3.1 showed the refusal in a
7.39 s display interval. The candidate showed the same screen in 7.40 s
and exported `caf_check=stable hmi_mirror=match`. This tests the diagnostic
on the bench, **not** firmware from the owner's X1. An independent reference
for this unit's actual software and coding layout is still missing.
