# CarPlay for BMW CIC HIGH

[![Latest tag](https://badgen.net/github/tag/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/tags)
[![Release asset downloads across all versions](https://badgen.net/github/assets-dl/DxSper/cic-coder-carplay/total)](https://github.com/DxSper/cic-coder-carplay/releases)
[![Stars](https://badgen.net/github/stars/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/stargazers)
[![Last commit](https://badgen.net/github/last-commit/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/commits/main)
[![README views estimated by hits.sh](https://hits.sh/github.com/DxSper/cic-coder-carplay.svg?label=views)](https://hits.sh/github.com/DxSper/cic-coder-carplay/)

**Code a compatible CIC HIGH with a FAT32 USB stick and the original iDrive knob.**
No BimmerCode, E-Sys, ENET cable or laptop in the car. CarPlay installation is a separate choice.
Not for CIC MID, NBT or NBT Evo.

**[v0.3.1 release notes](https://github.com/DxSper/cic-coder-carplay/releases/tag/v0.3.1)** · Full USB stick, not a menu patch.
It replaces the earlier menu-only archive. You don't need a v0.3.0 stick.
The release includes `SHA256SUMS` and `build-log.txt`.

**Upgrading from v0.3.0?** v0.3.1 changes iDrive detection and offers
installation directly after a successful coding check. It does **not** add
CAFD versions. If you saw **NOT IN CATALOG**, don't retry with v0.3.1.

<sub>Downloads count release files across all versions, not successful installs.
Views are badge requests, not unique visitors.</sub>

## Start here

1. **Prepare the USB.** Back up the drive before formatting it as FAT32. Extract the full stick ZIP, not the source archive. `copie_scr.sh` should be at the root.
2. **Park** and keep power stable. Insert the stick at the BMW main menu. Allow one minute.
3. **Turn** the knob to move the blue highlight. The yellow bar is a timer. For a controls-only test, select **CANCEL**.
4. **Check CAR NOW.** These are the current values, not the requested settings. All six **ON**? Skip coding. Choose **INSTALL CARPLAY** if offered.

![QNX bench: six CAR NOW values are ON and the menu offers three installation choices](docs/images/dev-apps.png)

*Simulated CIC. This example has Android Auto support and highlights INSTALL BOTH.
For CarPlay alone, choose INSTALL CARPLAY.*

## Install CarPlay

If the menu refuses or the knob doesn't respond, [stop here](#troubleshooting).

**Some settings OFF?** If the menu allows it, select **APPLY CODING** to review
the changes. The prompt starts on **NO, GO BACK**. **YES, WRITE** changes the
CIC. A failed write can disable it. Recovery is not guaranteed. Never interrupt a write.

**v0.3.1:** After a successful read-back and eligibility check, the menu offers
CarPlay without an ignition cycle. **NO, FINISH** stops after coding.
**YES, INSTALL** confirms installation separately. The stick allows one coding
attempt. Immediate read-back does not prove that coding survives a power cycle.

Keep the USB connected until installation and any restart finish. Open **CD/Multimedia → Apple CarPlay**.

## Compatibility and controls

The [catalogue](src/catalog.h) lists **74 CAFD versions**, not 74 tested cars.
The [36 other F9 versions reviewed](docs/F9-REVIEW.md) remain unsupported.
Browse the [compatibility matrix](docs/COMPAT-MATRIX.md) or [individual reports](docs/compatibility-reports.csv)
by vehicle, build, CAFD and stick version. `community` means an unverified
owner report; `host` and `qnx` are simulations. `unknown` is not a match.
The F11 report does not establish whether coding was already enabled.
Only a separate post-cycle check can confirm persistence. The menu never
uses reports to authorize coding.
The menu checks coding compatibility separately from iDrive input. In v0.3.1 it
can detect the knob without a fixed firmware profile. If it finds conflicting
controls it refuses to guess. Lost input clears pending gestures and resets
confirmation to **NO**.

### X1 E84: what the refusal means

One owner of a **2009 BMW X1 (E84)** reported a factory-installed unit with
no known modifications or updates. On **v0.3.0**, the owner saw **NOT SUPPORTED**
and the log showed `CAFD 015_015_015 NOT IN CATALOG` three times.

The message closes after about seven seconds. The menu stops **before**
checking the knob, writing coding or starting installation. `display=0`
means the refusal screen was shown successfully.

**v0.3.1 still refuses this identifier.** In a host simulation, the same
input produced the refusal three times per version (v0.3.0 and v0.3.1),
with no writer or installer calls. Only v0.3.0 was reported on this car.
We don't yet know why the unit returned this value. This is not a verdict
on all E84s or all E-Series cars.

**Would a USB-to-Ethernet adapter fix this?** No. The stick already read
the identifier. Changing the connection does not add a missing coding
layout. Don't buy an adapter or try another car's settings for this error.

**Already have `DXMENU.TXT`?** No need to reconnect to the car. From the
source checkout, optionally run `python -I tools/refusal_report.py DXMENU.TXT`
with the path to your existing log. Review the short output before sharing.

**X5 E70: why does the CarPlay installer say `CIC Unsupported` too?**
The [2011 X5 report](https://github.com/DxSper/cic-coder-carplay/issues/2)
shows two different checks. The coder did not recognize `015_015_015`.
The separate installer read `REMOTE_HMI` as inactive. That reading does
not identify the coding layout or prove a hardware incompatibility.

If you already have the installer's `INSTMENU.TXT`, run
`python -I tools/refusal_report.py --instmenu INSTMENU.TXT` separately.
The [X1 and X5 diagnostic guide](docs/E84-DIAGNOSTIC.md) explains both
reports. Neither helper is required to use the stick.

<details>
<summary>Why don't I see Android Auto or Install Both?</summary>

These options require a compatible Android Auto runtime already on the CIC. **INSTALL BOTH** installs CarPlay first, then the Android Auto interface. Restart manually after either Android Auto option finishes.

</details>

## Troubleshooting

- **SEARCHING KNOB** or **TIMEOUT**: let the menu close. Don't try a write to test the knob.
- **KNOB TEST - READ ONLY**: only **CANCEL** is available. Report whether turning and pressing worked.
- **NOT SUPPORTED** or **CAFD … NOT IN CATALOG**: the menu closes automatically without coding. Do not retry. For a missing CAFD, share the [short report](#x1-e84-what-the-refusal-means) or the redacted lines below.
- **Red KEEP IGNITION ON**: leave power and USB connected. Follow the recovery prompt and check the result.

[Report a problem](https://github.com/DxSper/cic-coder-carplay/issues/new?template=test-report.yml)
with the release version, model, year, factory or retrofit status, and what
appeared on screen. For an unsupported CAFD, include the `verdict=` and
`refusal display=` lines from the existing log. Remove VINs and serial numbers.
Never post the full stick, raw logs, keys or backups.

The bundled experimental MFi identity was **not issued to us**. Treat any
shared private key as publicly exposed. Its presence does not guarantee a
phone connection or imply Apple certification.

[Build, test and credits](CONTRIBUTING.md) · [License](LICENSE.md) · [Third-party notices](NOTICE.md) · [SpoolStreet](https://spoolstreet.com/members/0xsper.19457/)
