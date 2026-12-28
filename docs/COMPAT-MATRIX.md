# CIC compatibility evidence

Generated from [individual reports](compatibility-reports.csv) and the [coding catalogue](../src/catalog.h). Run `python -I tools/compat_matrix.py --check` to verify this page. Omit `--check` to print the Markdown.

Each result applies only to the recorded scenario and configuration. Community reports are unverified. Host and QNX runs exercise synthetic inputs. Unknown values never match. Catalogue membership alone cannot authorize coding.

## E-series

| Report | Vehicle | Year | Origin | HMI | CAFD | Stick | Evidence | Scenario | Outcome | Persistence | Reference |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| E70-01 | E70 | 2011 | unknown | unknown | 015_015_015 (absent) | v0.3.0 | community | menu | catalogue_refusal | not_applicable | E84-DIAGNOSTIC.md |
| E84-01 | E84 | 2009 | factory | unknown | 015_015_015 (absent) | v0.3.0 | community | menu | catalogue_refusal | not_applicable | E84-DIAGNOSTIC.md |
| E87-01 | E87 | unknown | unknown | unknown | unknown | not_applicable | community | third_party_plugin | reported_plugin_running | unknown | Volume Popup v1.1 post 21 (CIC C1A) |

The [E84 refusal](E84-DIAGNOSTIC.md) establishes only that the menu displayed a refusal. Knob operation, coding and CarPlay support remain unproven.

Third-party plugin reports do not validate this USB stick, CarPlay, coding or persistence. A CIC coding index is not an HmiMain build or a CAFD version.

## F-series

| Report | Vehicle | Year | Origin | HMI | CAFD | Stick | Evidence | Scenario | Outcome | Persistence | Reference |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| F11-01 | F11 | unknown | unknown | unknown | unknown | unknown | community | carplay | reported_working | unknown | SpoolStreet public USB install thread post 4 |

The F11 report leaves prior coding and the need for a write unresolved.

## Unknown or other chassis

No reports.

## Simulations

| Report | Vehicle | Year | Origin | HMI | CAFD | Stick | Evidence | Scenario | Outcome | Persistence | Reference |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| SIM-01 | synthetic | unknown | synthetic | unknown | 015_015_015 (absent) | v0.3.0 | host | menu | catalogue_refusal | not_applicable | E84-DIAGNOSTIC.md |
| SIM-02 | synthetic | unknown | synthetic | unknown | 015_015_015 (absent) | v0.3.1 | host | menu | catalogue_refusal | not_applicable | E84-DIAGNOSTIC.md |
| VM-01 | synthetic | unknown | synthetic | unknown | 015_015_015 (absent) | v0.3.1 | qnx | menu | catalogue_refusal | not_applicable | E84-DIAGNOSTIC.md |
| VM-02 | synthetic | unknown | synthetic | unknown | 015_015_015 (absent) | 9080974 | qnx | menu | refusal_repeat_stable_mirror_match | not_applicable | E84-DIAGNOSTIC.md |

## Feature evidence and gaps

Cells list report IDs for each scenario, including refusals. A dash means no report. A separate post-cycle check is needed to establish persistence.

| Scenario | E-series | F-series | Unknown or other chassis | Simulations |
| --- | --- | --- | --- | --- |
| menu | E70-01, E84-01 | - | - | SIM-01, SIM-02, VM-01, VM-02 |
| knob | - | - | - | - |
| coding | - | - | - | - |
| carplay | - | F11-01 | - | - |
| rollback | - | - | - | - |
| third_party_plugin | E87-01 | - | - | - |

### Factory and retrofit coverage

Keep retrofit units separate from factory units even on the same chassis. Record donor HMI and CAFD when available. Unknown origin stays separate.

| Origin | E-series | F-series | Unknown or other chassis |
| --- | --- | --- | --- |
| factory | E84-01 | - | - |
| retrofit | - | - | - |
| unknown | E70-01, E87-01 | F11-01 | - |

## Catalogue evidence

CAFD versions (74) and HMI builds (1) are counted by distinct key. `theorique` means dictionary layout evidence only.

| HMI build | I-Stufe | Catalogue grade | Edit set |
| --- | --- | --- | --- |
| B1107-501-1123S | M15361A/M11232A | voiture | EDITS_1123S |

The catalogue notes for B1107-501-1123S distinguish **F30** (coding survived a power cycle) from **F10** (bench validation only, vehicle acceptance pending). These notes do not establish end-to-end CarPlay operation or the origin of either unit.

### theorique / EDITS_1123S (74 CAFD keys)

`006_003_006` `006_003_008` `006_003_010` `006_003_012` `006_003_013` `006_003_014`
`006_003_015` `006_003_115` `006_006_005` `006_006_006` `006_006_010` `006_006_013`
`006_006_105` `006_007_003` `006_007_005` `006_008_005` `006_008_010` `006_008_105`
`006_008_107` `006_008_155` `006_008_205` `006_008_207` `006_008_218` `006_009_004`
`006_009_007` `006_009_009` `006_009_011` `007_001_005` `007_001_008` `007_001_009`
`007_001_010` `007_001_013` `007_001_015` `007_001_105` `007_001_115` `007_002_006`
`007_002_007` `007_003_002` `007_003_005` `007_003_007` `007_003_011` `007_003_013`
`007_003_016` `007_003_017` `007_003_020` `007_003_022` `007_003_023` `007_003_024`
`007_003_031` `007_003_034` `007_003_067` `007_003_111` `007_003_114` `007_003_116`
`007_003_117` `007_003_167` `007_006_006` `007_006_008` `007_006_010` `007_006_059`
`007_006_119` `007_007_001` `007_007_007` `007_008_006` `007_008_007` `007_008_009`
`007_008_010` `007_008_067` `007_008_106` `007_009_004` `007_009_005` `007_009_006`
`007_009_007` `007_056_119`
