# CarPlay for BMW CIC HIGH

[![Views](https://hits.sh/github.com/DxSper/cic-coder-carplay.svg?label=views)](https://hits.sh/github.com/DxSper/cic-coder-carplay/)
[![Downloads](https://img.shields.io/github/downloads/DxSper/cic-coder-carplay/total?label=downloads)](https://github.com/DxSper/cic-coder-carplay/releases)
[![Latest release](https://img.shields.io/github/v/release/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/releases/latest)
[![Stars](https://img.shields.io/github/stars/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/stargazers)
[![Last commit](https://img.shields.io/github/last-commit/DxSper/cic-coder-carplay)](https://github.com/DxSper/cic-coder-carplay/commits/main)

Use the original iDrive knob to check six coding settings and install CarPlay
from a FAT32 USB stick. The menu also offers Android Auto and Install Both on
units already provisioned for Android Auto. No BimmerCode, E-Sys, ENET cable
or laptop in the car.

**[Get the USB release](https://github.com/DxSper/cic-coder-carplay/releases/latest)** · [Check compatibility](COMPATIBILITY.md) · [Contribute](CONTRIBUTING.md)

![The iDrive menu: six coding settings beside the values read from the car](docs/images/cic-menu.png)

## Try the menu without coding

**1. Prepare the stick.** Download `cic-coder-carplay-stick-v0.3.0.zip` from
the release assets, not the source code ZIP. Extract it onto a FAT32 drive.
You should see `copie_scr.sh` without opening a folder. Back up the drive
before formatting it.

**2. Check the controls.** The first press opens a confirmation. For this
test, leave **NO, GO BACK** selected. Never select **YES, WRITE**.

Park, keep the ignition on and wait for the CIC
main menu. Insert the USB stick. Once the controller is detected, turn the
knob to **APPLY CODING** and press once. Coding and installation are separate
choices: nothing is installed unless you confirm it later.
If the menu refuses or the highlight won't move, stop there.

![The confirmation screen starts on NO, GO BACK](docs/images/cic-confirm.png)

**3. Leave NO selected.** Press once to go back, then scroll to **CANCEL**
and press again. That's all we need for a navigation test.

Earlier builds sometimes left **CANCELLED** on screen or distorted the BMW
menu text. v0.3.0 fixes this. If it still happens, press **MENU** once and
report what you see. Don't repeat the test to collect logs.

The menu images use simulated car data. **CAR NOW** shows the current
values, not the requested ones.

## Preview: choose your phone apps

These screenshots come from the QNX test bench. The bench simulates a
prepared unit with both packages available. No phone was connected.
Android Auto and Install Both only appear on a unit already provisioned
for Android Auto.

![Development menu with Install CarPlay, Install Android Auto and Install Both](docs/images/dev-apps.png)

| CarPlay display mode | Android Auto |
|---|---|
| ![CarPlay mode: Standard or experimental HUD test while parked](docs/images/dev-hud.png) | ![Android Auto confirmation defaults to No](docs/images/dev-android.png) |
| Standard is the default. The HUD preview is for parked tests. | The Android Auto UI needs an already provisioned unit. |

![Install Both confirmation for CarPlay and Android Auto](docs/images/dev-both.png)

**Install Both** requests standard CarPlay first, then the Android Auto UI.
Use one app at a time. The screenshots demonstrate menu navigation, not a
completed installation.

## Will it work on my BMW?

Start with the head unit, not the chassis. This project targets **CIC HIGH**,
not CIC MID, NBT or NBT Evo.

| What we checked | Result |
|---|---|
| Coding | [74 CAFD versions](COMPATIBILITY.md) list all six settings. Real samples cover 2 of 11 layouts. |
| iDrive | The F10 software sample matches the F30 rotation and push references for `B1107-501-1123S`. Both gestures worked on the bench, not yet confirmed in that F10. |
| Installation | The [QNX bench](docs/VALIDATION.md) tested file copies on simulated storage. It cannot prove persistence after shutdown or an iPhone connection. |

## Safety

**YES, WRITE is not a preview.** Coding and installation are separate choices:
APPLY CODING writes the six settings, and INSTALL CARPLAY, INSTALL ANDROID AUTO
or INSTALL BOTH run only after you confirm a full ignition cycle. The release
includes a marker for one coding attempt. It doesn't select YES for you.

The writer backs up the current coding, changes only the six requested fields,
reads the result back and attempts rollback on failure. In a bench test, an
injected corrupt byte prevented restoration despite a valid backup. We recommend
the navigation test above while this remains unresolved.

If you see **KEEP IGNITION ON**, leave the USB connected and maintain power.
Pressing the knob requests recovery. Check the result; don't assume it worked.

## Help test or build

Tell us your model, year, whether the menu appeared and whether you could
scroll and press. A refusal is useful too. [Send a test report](https://github.com/DxSper/cic-coder-carplay/issues/new?template=test-report.yml)
with redacted status lines only. Keep backups, credentials and raw logs private.

No car? [Run the menu simulator or improve the guide](CONTRIBUTING.md).

<details>
<summary><strong>Source, tests and SH4 build</strong></summary>

The [menu](src/dxmenu.c) calls the [writer](src/remotehmi_writer.c).
The [USB launcher](src/copie_scr.src.sh) handles installation. The
[edit set](src/edit_set.h) covers `REMOTE_HMI`, `A4A`, `A4A_REMOTE_APPS`,
`TERMINAL_UI`, `CONNECTED_DRIVE` and `SVS`.

Run `bash tools/ci-host.sh` for offline tests. To rebuild the menu and writer,
use the QNX 6.3.2 SH4 toolchain and your own CIC graphics and layer-manager
libraries:

```sh
CIC_LIBS=/path/to/your/cic/libs sh tools/build.sh
python tools/make_key.py --out OUT_DIR
```

The full build refreshes the binaries under `key/`. The command above creates
a disarmed template. CarPlay is a separate third-party runtime.

</details>

<details>
<summary><strong>Licences and credits</strong></summary>

The project's own code uses [PolyForm Noncommercial 1.0.0](LICENSE.md).
Third-party components retain their [own licences](NOTICE.md).
CarPlay 2027.1.43 comes from [FullBashes](https://github.com/FullBashes/bmw-cic-mmi),
based on [wdijahah](https://github.com/wdijahah/bmw-cic-mmi).
The menu display code, `cicaalive` and `dspload` use work by
[josemalm32](https://github.com/josemalm32/bmw-cic-androidauto)
under [noncommercial terms](key/AAPLUGIN-LICENSE.md).

The bundled experimental MFi identity was **not issued to us**. File-size
checks do not establish its validity or guarantee an iPhone connection.

</details>

## Contact

[@0xSper on SpoolStreet](https://spoolstreet.com/members/0xsper.19457/) · Independent project, not affiliated with BMW or Apple.
