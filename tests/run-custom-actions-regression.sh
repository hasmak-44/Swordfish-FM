#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
build_regression
run_for 60 "$run_dir/regression" "$run_dir/actions.rc"
