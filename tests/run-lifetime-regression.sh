#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_tools mkdir
build_regression

run_case() {
    ln -s "$native/src/swordfish" "$scratch/usr/bin/swordfish"
    printf '#!/bin/sh\nexit 1\n' > "$scratch/usr/bin/swordfish-network"
    chmod +x "$scratch/usr/bin/swordfish-network"
    ln "$run_dir/regression" "$scratch/test"
    mkdir -p "$scratch/fixture/sample/subfolder"
    run_xvfb 120 1280x1024x24 "" "$scratch/test" "$scratch/fixture" \
        "$scratch/usr/bin/swordfish" "$scratch/usr/share/swordfish/icons/default-theme"
}
run_gui_cases
