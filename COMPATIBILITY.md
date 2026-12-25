# Compatibility — CIC HIGH

The stick targets the **BMW CIC HIGH** head unit (fitted to F-series and late E-series cars —
not a specific body). On insertion it reads the car's **CAFD version** from the coding block and
matches it against this catalogue. A version in the list below gets the 6-parameter coding; a
version that is absent is **refused, nothing written**, and the stick saves logs so the build can
be added.

## Catalogue — 74 CAFD versions

All 74 share the same coding (6 parameters, verified per version against the PSdzData CAFD
dictionary). Keyed by the CAFD version `CAFD_000000F9_<V>`.

**`006_*` (27)**

`006_003_006 · 006_003_008 · 006_003_010 · 006_003_012 · 006_003_013 · 006_003_014 · 006_003_015 · 006_003_115 · 006_006_005 · 006_006_006 · 006_006_010 · 006_006_013 · 006_006_105 · 006_007_003 · 006_007_005 · 006_008_005 · 006_008_010 · 006_008_105 · 006_008_107 · 006_008_155 · 006_008_205 · 006_008_207 · 006_008_218 · 006_009_004 · 006_009_007 · 006_009_009 · 006_009_011`

**`007_*` (47)**

`007_001_005 · 007_001_008 · 007_001_009 · 007_001_010 · 007_001_013 · 007_001_015 · 007_001_105 · 007_001_115 · 007_002_006 · 007_002_007 · 007_003_002 · 007_003_005 · 007_003_007 · 007_003_011 · 007_003_013 · 007_003_016 · 007_003_017 · 007_003_020 · 007_003_022 · 007_003_023 · 007_003_024 · 007_003_031 · 007_003_034 · 007_003_067 · 007_003_111 · 007_003_114 · 007_003_116 · 007_003_117 · 007_003_167 · 007_006_006 · 007_006_008 · 007_006_010 · 007_006_059 · 007_006_119 · 007_007_001 · 007_007_007 · 007_008_006 · 007_008_007 · 007_008_009 · 007_008_010 · 007_008_067 · 007_008_106 · 007_009_004 · 007_009_005 · 007_009_006 · 007_009_007 · 007_056_119`

The authoritative list lives in [`src/catalog.h`](../src/catalog.h); this file is generated from
it and the bench sweep (`tools/bench/bench_catalog_sweep.py`) re-checks all 74 on every run.

## E-series and F-series: one head unit, one coding

The CIC HIGH is a **single ECU family** (`HU_CIC` / `HU_CICHB`) fitted across the late
E-series (E81/E82/E84/E87/E88/E89, E90/E91/E92/E93, E60/E61, E70/E71) and the F-series
(F01/F02/F07/F10/F11/F25/F30...). Both sides share the **same F9 CAFD family (`000000F9`)**,
the same 648-byte coding block, the same six parameters at the same offsets/masks, and the
same signing key (`000003FC`).

Because the catalogue below is keyed by the **CAFD version, not by the chassis**, an E-series
CIC whose version is in the list is coded **exactly like the F30** — the verdict, the
edit-set, the re-sign and the write path are all chassis-independent. The bench sweep covers
every version in the list, E-series-era included.

Two edges stay refused on purpose:
- the **earliest E-series CIC (2008)** whose layout predates `CONNECTED_DRIVE` — those are the
  34 early CAFDs omitted below; the CarPlay set needs all six parameters;
- any version whose layout does not document the full set — **refused, never guessed**.

## What is proven, and what isn't

- **Proven:** the coding edit-set for all 74 versions (PSdzData dictionary, byte-level layout);
  the on-stick re-sign matches a real car's Signature byte-for-byte; the write + rollback are
  validated on an emulated bench (10/10 CI cases).
- **Not yet proven:** power-cycle persistence on a real car — the one thing only real hardware
  can confirm.
- **Omitted on purpose:** 34 early CAFDs whose own layout does not document all six parameters,
  and 2 with no group-3000 layout. They are refused, never guessed.
