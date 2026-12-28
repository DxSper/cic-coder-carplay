# Checking a CIC HMI dump offline

Keep the ZIP private. The report contains build labels, not the contents
of a car's logs. Run from a checkout on a little-endian host:

```sh
gcc -std=c99 -O2 -Wall -Wextra -Werror -Isrc tools/bench/sim/check_hmi.c -o check_hmi
python -I tools/hmi_evidence.py --check ./check_hmi /path/to/dump.zip
```

On Windows use `check_hmi.exe` in both commands. Pass only a checker you
built yourself. Omit `--check ./check_hmi` for a metadata-only report.
The reader checks ZIP integrity and declared file sizes, not authenticity.
It reads the image as data, without executing it or extracting files.

| HMI | Variant | Embedded FDL | Paired field labels | Menu CCS resolver |
|---|---|---|---|---|
| B1103-500-1048A | L6-43 | 006_003_004 | 6 of 6 | resolved offline |
| B1009-500-1019C | L6-91 | 005_018_005 | 5 of 6 | resolved offline |

Both images have labels for REMOTE_HMI, A4A, A4A_REMOTE_APPS, TERMINAL_UI
and SVS. Only the first has a matching CONNECTED_DRIVE label. An absent
label is not a measured inactive setting. The FDL is a layout string
inside the executable, **not** a vehicle CAF_ID or a catalogue key.

The simulation runs the same `hmi_resolve` as the menu against file-backed
segments. A match does not test a controller instance, a gesture, coding,
or persistence. Neither dump identifies a vehicle chassis. No fallback
profile or write permission is derived from these observations.
