# How this compares to the closed tools (EWESB / "Subwoofer" V2.0.0, F-series)

A fair, factual comparison. The goal isn't to say one is "better" — the closed tools are
mature and support more cars. It's to be clear about the differences that matter before you
run anything that writes your CIC's EEPROM.

| | **cic-coder-carplay** (this project) | **EWESB / "Subwoofer" V2.0.0** |
|---|---|---|
| Source code | **Public**, auditable, builds reproducibly | **Private / closed** |
| Coding it applies | Declarative edit-set, computed from **your car's own block** | Handles coding for you (closed tooling) |
| BMW signature | Re-signed on the stick (RSA-1024 key `000003FC`, verified byte-for-byte against the car) | Produced by its own closed tooling |
| Arming | **Disarmed by default**, marker-gated, one write attempt | Not independently verifiable (closed) |
| On a coding mismatch | **Refuses, writes nothing** | Not independently verifiable (closed) |
| Backup / rollback | **Backup read back before writing; auto-rollback on failure** | Not independently verifiable (closed) |
| Unknown HmiMain build | **Clean on-screen refusal, writes nothing** | — |
| Supported cars/builds | **CIC HIGH; 74 CAFD versions in the catalogue (1 car-verified), keyed by the CAFD version** | More models/builds (mature) |

## What each difference means for you

- **Open vs. closed.** You can read every line that touches your EEPROM here, and rebuild the
  binaries yourself (`tools/build.sh`) and check them against the published SHA256. With a
  closed tool you have to trust it. Neither is automatically safer — but only one is auditable.

- **Declarative coding.** The stick reads your car's actual block and computes the target from
  a declarative edit-set (offset / mask / value / build ranges), then writes only the bits the
  masks cover. It refuses when your build isn't in the catalog, the witness fields don't match,
  or the state is inconsistent — not because your coding differs from a fixed reference. The
  one open question is the BMW signature: a P1 test on the verified F30 (write, cycle contact,
  re-read) decides whether the car re-verifies it — branch A, the edit-set alone suffices;
  branch B, signing happens off-stick; branch C, refusal.

- **Coverage.** One verified build today (F30 `B1107-501-1123S`); the F10 write path is
  validated on the bench. Coverage grows by adding catalog entries and a runtime knob scan,
  not by rebuilding per firmware. Adding a build is done in the open: run the read-only probe,
  share the log, the build gets a catalog entry (until then it's refused).

## What V2.0.0 did on a second unit (field observation)

A V2.0.0 stick run was captured on a different CIC HIGH unit (its `CODINGMENU/run-1/` log):

- Unit identity: `Firmware K10265K`, `Software LxH_A_K10201A_CL_asn_SW_K10185A|6.7.12`,
  `HU CicHighAsn`. A second build, distinct from `B1107-501-1123S`.
- It reads coding over the HSFZ diag socket (`127.0.0.1:6801`, `22 3000`, source `f4`,
  target `63`). On that unit the request got zero reply bytes (`tx_bytes=11 rx_bytes=0`,
  `NO_DIAG_REPLY`, `SERIES_DETECTED unknown`) and the tool refused to code.
- Its menu finds the iDrive knob at runtime by scanning for the controller object
  (`CCS gate +0xb0 proxy +0x30 turn +0x754 push +0x7e8`) instead of hardcoding per-build
  vtable addresses. That runtime scan is the mechanism worth adopting here: the menu could
  navigate on unmapped builds without a per-firmware table, then log the build and refuse
  coding until that build is verified.

On an F10 (`Firmware M12162A`, `Software LxH_U_M11413A_CL280157_us_SW_M11232A|8.17.2`,
`HU CicHighEceUsa`) the diag read DID answer (`22 3000` -> 120-byte coding), but the write
path stayed closed: `2E 3000` -> NRC `0x33` (securityAccessDenied), `27 01` -> NRC `0x34`,
and its own file route aborted at `FILEWRITE_ABORTED gate=sigdiag`. Same conclusion: on
F-series the diag coding write is gated, and the EEPROM-file route this project uses is the
one that applies. The F10's `FS0.IMG` (128 MiB) was captured in that dump and handed to the
VM work so that build can be booted and verified on the bench.

## The honest bottom line

If you want the widest car coverage and a turnkey tool, the closed tools do more. If you want
to **see exactly what runs on your car**, with explicit safety gates and refusal logs collected
on the stick, that's what this project is for — it judges your car against a published build
catalog and writes only the bits the catalog says.

Not affiliated with, or derived from, the closed tools. Credited as inspiration only.
