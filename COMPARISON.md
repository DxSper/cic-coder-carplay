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

## The honest bottom line

If you want the widest car coverage and a turnkey tool, the closed tools do more. If you want
to **see exactly what runs on your car**, with explicit safety gates and no forged signatures,
that's what this project is for — and it only works from your car's own coding.

Not affiliated with, or derived from, the closed tools. Credited as inspiration only.
