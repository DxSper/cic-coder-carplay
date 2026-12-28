# CIC HIGH: the 36 F9 versions outside the catalogue

**None of these versions is approved for writing.** This is a review of
field names, not a second runtime catalogue. If the menu refuses a version,
do not substitute the nearest number.

On 2026-12-28 the 110 F9 files in PSdZData 4.37.31 and the 110 in
4.63.22 Lite each matched the corresponding SHA-256 in the local F9
inventory (220/220). Subtracting the 74 distinct version IDs in
[`src/catalog.h`](../src/catalog.h) leaves the 36 IDs below.

Reproduce the comparison offline with two local `swe/cafd` directories:

```text
python -I tools/f9_inventory.py OLD/swe/cafd NEW/swe/cafd --history F9_VERSIONS.csv
```

Omit `--history F9_VERSIONS.csv` for a file-only comparison. The JSON
distinguishes added, removed and changed versions, including replacements
of equal size. Historical field names are used only when both the size
and SHA-256 match. Keep the inputs and raw inventory local.

The file inventory establishes which versions exist. A separate historical
group 3000 name table supplies the names below. An unlisted name does not
prove that a function is absent. A listed name does not establish its
offset, mask, accepted values, block length or behavior on a vehicle.

| Group | Names documented among the six requested settings | Versions |
|---|---|---:|
| A | SVS | 9 |
| B | SVS, REMOTE_HMI | 10 |
| C | SVS, REMOTE_HMI, A4A | 9 |
| D | SVS, REMOTE_HMI, A4A, A4A_REMOTE_APPS, TERMINAL_UI | 6 |
| U | No group 3000 mapping; all six unknown | 2 |

| F9 version | Group |
|---|---|
| 004_010_005 | A |
| 004_010_006 | A |
| 004_010_007 | A |
| 005_001_011 | A |
| 005_002_009 | A |
| 005_002_010 | A |
| 005_003_011 | A |
| 005_003_014 | A |
| 005_003_015 | A |
| 005_006_008 | B |
| 005_007_001 | B |
| 005_007_006 | B |
| 005_007_007 | B |
| 005_007_008 | B |
| 005_007_011 | B |
| 005_007_013 | B |
| 005_007_017 | B |
| 005_007_018 | B |
| 005_007_113 | B |
| 005_011_008 | C |
| 005_011_009 | C |
| 005_011_010 | C |
| 005_013_005 | C |
| 005_013_006 | C |
| 005_013_007 | C |
| 005_013_008 | C |
| 005_014_005 | C |
| 005_014_014 | C |
| 005_018_008 | D |
| 005_018_011 | D |
| 005_018_012 | D |
| 005_018_013 | D |
| 005_018_014 | D |
| 005_018_015 | D |
| 007_009_009 | U |
| 007_009_109 | U |

For group D, `CONNECTED_DRIVE` is the only unlisted name. Before adding
any entry, establish the actual block layout and independent witnesses for
that version. For group U, obtain a version-specific mapping first.
The [E84 report](E84-DIAGNOSTIC.md) is a different case: `015_015_015`
is absent from both file inventories, not one of these 36.
