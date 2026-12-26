# Optional apps on CIC HIGH

The development menu separates apps from coding. It has a fixed list of
actions, not a marketplace. A new directory on a stick is not an invitation
to run a script.

| Action | What it changes | What it does not prove |
|---|---|---|
| APPLY CODING | Six masked HMI settings, subject to the writer's checks | Persistence after shutdown |
| INSTALL CARPLAY | Invokes the CarPlay installer after separate confirmation | A live phone connection |
| INSTALL ANDROID AUTO | Adds the AAPlugin UI to an already provisioned unit | A complete Android Auto retrofit |
| INSTALL BOTH | Runs standard CarPlay, then adds the Android Auto UI | Simultaneous phone sessions or an atomic two-app update |

## Choosing an app in the development menu

Only eligible actions are shown. **INSTALL BOTH** requires both individual
checks. It uses standard CarPlay, not the experimental HUD mode. The menu
checks coding again on confirmation. The launcher checks Android Auto before
CarPlay starts and again before adding the second UI. The CIC does not reboot
between the two steps. Restart manually after both finish.

If CarPlay fails, Android Auto is not attempted. If the second step fails,
CarPlay may already be installed. The two installers do not share a rollback.
Check `CODINGMENU.TXT`, `CPLINSTALL.TXT` and `AAINSTALL.TXT` locally.

Both apps can be present on one CIC. Disconnect the current phone session
before opening the other app. Do not start both at the same time.

For an uncoded unit, coding and installation remain separate. A successful
read-back in the same ignition cycle does not demonstrate persistence.
Installing an app is not a substitute for enabling Remote HMI.

## Android Auto: optional lab package

**Included from v0.3.0** as a UI add-on for already provisioned units. The
installer adds only the Android Auto interface; it cannot provision a stock
CIC. With no matching runtime, the menu hides this action.
The host build tested here used AAPlugin 1.1.2 for SH4. No live phone test
or real flash installation has been performed.

The launcher checks the following before showing the option and again before
dispatch. The installer repeats the checks before attempting a remount.

- A complete `AAP/` directory: `install.sh`, `AAPlugin.so`, `AAPlugin.xml`,
  `AAPlugin.manifest`, `libcicaa.so`, `cicaalive`, `dspload` and `aapsplash`.
- An existing runtime under `/mnt/hbdebug/aap/` with byte-identical
  `libcicaa.so`, `cicaalive` and `dspload`, plus a nonempty DSP image and
  existing head-unit certificate and key. Presence does not prove validity.
- The standard plugin directory exists, and no `AAP` entry is already there.
  Upgrades and alternate plugin roots are outside this first implementation.

The UI action does not invoke the coding writer, transfer credentials, patch
the DSP, remove old plugins, move logs or reboot automatically. It stages the
three UI files, compares them before and after the directory rename, and
requests a read-only remount on exit. On failure check `AAINSTALL.TXT` locally.
A failed remount or final comparison is not proof that the unit is unchanged.
An interrupted copy can leave a hidden staging directory.

This is not a hardware compatibility test. The CAFD catalogue does not tell
you whether AAPlugin supports your HmiMain or DSP. Only use trusted files.
See [licences and credits](../README.md#licences-and-credits).

## Additional settings

Keep application preferences separate from EEPROM coding. The CarPlay
template includes `CPLSET/maxfps.txt` (25), `autostart.off` and `mirror.on`.
The installer uses an existing `maxfps.txt` on the unit to recognize an
owner's saved preferences. `settings-from-stick.on` overrides that protection;
it is not enabled by default. See [the switch handling](../key/CPL/install.sh).

For a new app, document its supported units, licensing, prerequisites,
files changed, recovery procedure and observable failure states. Test a
missing payload, refusal, cancellation and interrupted installation before
offering it in the menu. Do not extend the six coding fields merely to expose
an app preference.
