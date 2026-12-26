# Contributing

You can help without a car, a USB stick or a private VM.

## Improve the documentation

Pick one confusing step in the [README](README.md) or [tutorial](TUTORIAL.md).
Check the paths and commands against the scripts, then explain what the reader
should see. In your pull request, say what was unclear and what you checked.

## Add a standalone host UI test

Run either check from the repository root:

| Check | Command |
|---|---|
| Navigation model (Python 3) | `python -I -B tests/test_dxmenu_nav.py` |
| Native menu simulation (shell and GCC) | `sh tools/bench/sim/run_menu.sh` |

For a first test, add a short sequence of turns and presses to the
[navigation model](tests/test_dxmenu_nav.py) and assert the resulting state.
For example, cancel a confirmation and check that reopening it defaults to
NO. The model copies the rules; the simulator runs the [C menu](src/dxmenu.c)
with synthetic input. Include the command and result in your pull request.

## Report a bug

Give the release tag or commit, test environment, shortest steps to reproduce,
expected result and actual result. Include the exact error if safe to share.

- **Host or VM:** Include the failing command or input sequence in your pull
  request, or use the [README contact](README.md#contact) for a standalone report.
- **Physical CIC HIGH:** Use the [Test report form](.github/ISSUE_TEMPLATE/test-report.yml)
  for an existing run, including refusals. Give the chassis, year, factory or
  retrofit status, menu build or refusal text and knob response.

**Keep private data out of reports and patches.** Paste only the relevant
redacted lines in the Logs field, or explain
why you omitted them. Remove VINs and other identifiers. Never share credentials,
keys, backups, vehicle coding files, signatures, private dumps or raw log archives.

Label results **host**, **QNX VM** or **hardware**. A VM pass does not verify
the physical knob, display or USB startup. Immediate read-back does not prove
persistence after a real power cycle. Mark anything you did not observe as
untested. See [Validation](docs/VALIDATION.md) for the limits of each check.
