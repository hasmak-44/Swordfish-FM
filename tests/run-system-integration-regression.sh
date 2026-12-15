#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
build_regression
bundle="$run_dir/system integration-%"
mkdir -p "$bundle/usr/bin"
mv "$run_dir/regression" "$bundle/usr/bin/swordfish"
private_home "$bundle"
XDG_CONFIG_HOME="$bundle/portable/config" \
XDG_DATA_HOME="$bundle/portable/data" \
SWORDFISH_HOST_XDG_CONFIG_HOME="$HOME/.config" \
SWORDFISH_HOST_XDG_DATA_HOME="$HOME/.local/share" \
SWORDFISH_HOST_PATH="$HOME/.local/bin" \
PATH="/usr/bin:/bin" \
run_for 60 "$bundle/usr/bin/swordfish"
