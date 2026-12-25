#!/bin/sh
# Host merge gate: run the host unit tests (edit-set/verdict + signer/reconstruction).
# Usage: bash tools/ci-host.sh
set -e
cd "$(dirname "$0")/.."
GCC=${GCC:-gcc}
"$GCC" -std=gnu99 -Wall -O2 -Isrc src/edit_set_test.c -o /tmp/edit_set_test
/tmp/edit_set_test
"$GCC" -std=gnu99 -Wall -O2 -Isrc src/ncd_sign_test.c -o /tmp/ncd_sign_test
/tmp/ncd_sign_test
echo "ci-host: green"
