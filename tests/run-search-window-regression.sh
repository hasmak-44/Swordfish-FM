#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_user
require_second_device
require_tools xdotool python3 tar gzip bzip2 xz zstd zip unzip
if [[ -n ${SWORDFISH_TEST_TRANSFER_SCREENSHOTS:-}${SWORDFISH_TEST_MISSING_PATH_SCREENSHOTS:-}${SWORDFISH_TEST_ICON_SIZE_SCREENSHOTS:-} ]]; then
    require_tools import
fi
build_regression
wm=
if [[ ${SWORDFISH_TEST_WM:-0} == 1 || -n ${SWORDFISH_TEST_MISSING_PATH_SCREENSHOTS:-} ]]; then
    wm=openbox
fi

run_case() {
    printf '\n[OPTIONS]\nroot_warn=0\nmount_warn=0\n' >> "$HOME/config/swordfish/swordfishrc"
    ln -s "$root/docs/manual" "$scratch/usr/share/swordfish/manual"
    install -m 755 "$root/tests/fake-swordfish-network.sh" "$scratch/usr/bin/swordfish-network"
    ln "$run_dir/regression" "$scratch/usr/bin/swordfish"
    mkdir "$scratch/fixture/data"
    printf 'needle\n' > "$scratch/fixture/data/match.txt"
    printf 'other\n' > "$scratch/fixture/data/other.txt"
    run_xvfb 360 1280x1024x24 "$wm" "$scratch/usr/bin/swordfish" "$scratch/usr" "$scratch/fixture"
}
run_gui_cases SEARCH_LIMIT
