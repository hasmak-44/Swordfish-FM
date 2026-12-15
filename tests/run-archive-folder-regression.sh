#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_user
require_tools zip
build_regression
run_xvfb 300 1280x900x24 "" "$run_dir/regression"
