#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_user
require_second_device
require_tools gio
if [[ -n ${SWORDFISH_TEST_DELETE_DIALOG_SCREENSHOT:-} ]]; then require_tools import; fi
build_regression
run_xvfb 120 1280x900x24 "" "$run_dir/regression" "$run_dir/files"
