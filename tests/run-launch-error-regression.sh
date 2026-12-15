#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
build_regression
run_xvfb 60 1280x900x24 "" "$run_dir/regression"
