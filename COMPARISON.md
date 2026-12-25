# How this compares to the closed tools (EWESB / "Subwoofer" V2.0.0, F-series)

A fair, factual comparison. The goal isn't to say one is "better" — the closed tools are
mature and support more cars. It's to be clear about the differences that matter before you
run anything that writes your CIC's EEPROM.

| | **cic-coder-carplay** (this project) | **EWESB / "Subwoofer" V2.0.0** |
|---|---|---|
| Source code | **Public**, auditable, builds reproducibly | **Private / closed** |
| Coding it applies | **Your own car's** pre-signed coding set only | Handles coding for you (closed tooling) |
| BMW signature | **Does not generate or forge it** — bring your own signed coding | Produced by its own closed tooling |
| Arming | **Disarmed by default**, marker-gated, one write attempt | Not independently verifiable (closed) |
| On a coding mismatch | **Refuses, writes nothing** | Not independently verifiable (closed) |
| Backup / rollback | **Backup read back before writing; auto-rollback on failure** | Not independently verifiable (closed) |
| Unknown HmiMain build | **Clean on-screen refusal, writes nothing** | — |
| Supported cars/builds | **CIC HIGH; F30 (`B1107-501-1123S`) verified; others need a profile** | More models/builds (mature) |

## What each difference means for you

- **Open vs. closed.** You can read every line that touches your EEPROM here, and rebuild the
  binaries yourself (`tools/build.sh`) and check them against the published SHA256. With a
  closed tool you have to trust it. Neither is automatically safer — but only one is auditable.

- **Bring-your-own-coding.** This project deliberately does **not** produce or forge BMW's
  coding signature. It applies a coding set that is already signed for *your* car, and refuses
  anything that doesn't match your car. That's narrower than a tool that signs for you, and
  it's a deliberate safety and scope choice — it can't write a mismatched/forged coding onto
  someone's car.

- **Coverage.** Because it doesn't do its own signing and maps the iDrive knob per firmware
  build, this project supports fewer cars today (one verified build). The closed tools cover
  more. Adding a build here is done in the open: run the read-only probe, share the log, a
  verified profile gets added (until then that build is refused).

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
to **see exactly what runs on your car**, with explicit safety gates and no forged signatures,
that's what this project is for — and it only works from your car's own coding.

Not affiliated with, or derived from, the closed tools. Credited as inspiration only.
