#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_user
build_regression
mkdir "$run_dir/files"
run_for 180 "$run_dir/regression" "$run_dir/files"
