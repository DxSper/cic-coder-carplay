#!/bin/sh
# Host checks only. No QNX guest, vehicle dump or real MFi identity required.
# Usage: bash tools/ci-host.sh
set -e
cd "$(dirname "$0")/.."
bash tests/test_cpl_switches.sh
bash tests/test_plugin_flash.sh
bash tests/test_hud_layout.sh
bash tests/test_support.sh
"${PYTHON:-python}" -I -B tests/test_compat_matrix.py
"${PYTHON:-python}" -I -B tests/test_f9_inventory.py
"${PYTHON:-python}" -I -B tests/test_release.py
"${PYTHON:-python}" -I -B tests/test_stick_assistant.py
"${PYTHON:-python}" -I -B tests/test_endurance.py
"${PYTHON:-python}" -I -B tests/test_backup_inventory.py
"${PYTHON:-python}" -I -B tests/test_audio_qa.py
"${PYTHON:-python}" -I -B tests/test_hmi_evidence.py
"${PYTHON:-python}" -I -B tests/test_refusal_report.py
GCC=${GCC:-gcc}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
"$GCC" -std=c99 -O2 -Wall -Wextra -Werror -Isrc tools/bench/sim/check_hmi.c -o "$T/check_hmi"
"$GCC" -std=c99 -O2 -Wall -Wextra -Werror tests/cic_capabilities_test.c -o "$T/cic_capabilities"
"$T/cic_capabilities"
mkdir "$T/MFI"
# Nonfunctional size fixtures for the prerequisite checks.
dd if=/dev/zero of="$T/MFI/identity.pk8" bs=67 count=1 status=none
dd if=/dev/zero of="$T/MFI/certificate.p7b" bs=607 count=1 status=none
"$GCC" -std=gnu99 -Wall -O2 -Isrc src/edit_set_test.c -o "$T/edit_set_test"
"$T/edit_set_test" "$T"
"$GCC" -std=gnu99 -Wall -O2 -Isrc src/ncd_sign_test.c -o "$T/ncd_sign_test"
"$T/ncd_sign_test"
"${PYTHON:-python}" -I -B tests/test_dxmenu_nav.py
sh tools/bench/sim/run_menu.sh
sh tools/bench/sim/run_menu_modes.sh src/dxmenu.c 0
sh tools/bench/sim/run.sh
echo "ci-host: green"
