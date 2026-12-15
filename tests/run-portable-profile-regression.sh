#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_user
require_tools python3 openbox xprop xdotool strace rsvg-convert
if [[ ${SWORDFISH_TEST_ROOT:-0} == 1 ]]; then require_tools sudo; fi
build_regression
run_for 120 "$run_dir/regression" "$run_dir"
run_xvfb 420 1280x900x24 "" python3 "$root/tests/portable-profile-ui-regression.py" "$native"
