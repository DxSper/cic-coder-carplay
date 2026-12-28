# X1 E84: unknown CIC coding version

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
