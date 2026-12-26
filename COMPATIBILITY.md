# Compatibility — CIC HIGH

The stick targets the **BMW CIC HIGH** head unit (fitted to F-series and late E-series cars —
not a specific body). On insertion it reads the car's **CAFD version** from the coding block and
matches it against this catalogue. A listed version is eligible for the six-setting
edit set, subject to the live checks. An unlisted version blocks APPLY.

## Catalogue — 74 CAFD versions

All 74 share the same coding (6 parameters, verified per version against the PSdzData CAFD
dictionary). Keyed by the CAFD version `CAFD_000000F9_<V>`.

**`006_*` (27)**

`006_003_006 · 006_003_008 · 006_003_010 · 006_003_012 · 006_003_013 · 006_003_014 · 006_003_015 · 006_003_115 · 006_006_005 · 006_006_006 · 006_006_010 · 006_006_013 · 006_006_105 · 006_007_003 · 006_007_005 · 006_008_005 · 006_008_010 · 006_008_105 · 006_008_107 · 006_008_155 · 006_008_205 · 006_008_207 · 006_008_218 · 006_009_004 · 006_009_007 · 006_009_009 · 006_009_011`

**`007_*` (47)**

`007_001_005 · 007_001_008 · 007_001_009 · 007_001_010 · 007_001_013 · 007_001_015 · 007_001_105 · 007_001_115 · 007_002_006 · 007_002_007 · 007_003_002 · 007_003_005 · 007_003_007 · 007_003_011 · 007_003_013 · 007_003_016 · 007_003_017 · 007_003_020 · 007_003_022 · 007_003_023 · 007_003_024 · 007_003_031 · 007_003_034 · 007_003_067 · 007_003_111 · 007_003_114 · 007_003_116 · 007_003_117 · 007_003_167 · 007_006_006 · 007_006_008 · 007_006_010 · 007_006_059 · 007_006_119 · 007_007_001 · 007_007_007 · 007_008_006 · 007_008_007 · 007_008_009 · 007_008_010 · 007_008_067 · 007_008_106 · 007_009_004 · 007_009_005 · 007_009_006 · 007_009_007 · 007_056_119`

The authoritative list lives in [`src/catalog.h`](src/catalog.h).
See [Validation](docs/VALIDATION.md) for the scope of the private sweep.

## E-series and F-series: what a match means

The catalogue is keyed by CAFD version, not chassis or model year. A match does
not identify the controller objects used by the menu. The current
[controller table](src/hmi_profiles.h) contains `B1107-501-1123S`. A working
controller, readable blocks and compatible software are separate requirements.
The sweep does not establish full E-series or F-series coverage.

## What is proven, and what isn't

- **Bench evidence:** write, read-back and rollback in an emulated unit. The
  sweep varies the version on a single baseline, not 74 independent dumps.
- **Not established by the VM:** real power-cycle persistence, controller
  coverage across other builds or a live iPhone connection.
- **Omitted on purpose:** 34 early CAFDs whose own layout does not document all six parameters,
  and 2 with no group-3000 layout. They are refused, never guessed.
