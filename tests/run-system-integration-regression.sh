#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
parent=$HOME
build_regression
# Helper discovery rejects every path under a group/world-writable parent like /tmp.
fixture=$(mktemp -d -- "$parent/.swordfish-integration-XXXXXXXX")
readonly fixture
trap 'rm -rf -- "$run_dir" "$fixture"' EXIT
bundle="$fixture/system integration-%"
umask 077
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
