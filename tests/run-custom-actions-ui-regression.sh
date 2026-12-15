#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
icons=$(cd -- "${2:-$root/icons/default-theme}" && pwd -P)
if (($# == 2)); then set -- "$1"; fi
init_runner "$@"
require_tools xdotool rsvg-convert
if [[ -n ${SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS:-}${SWORDFISH_TEST_SCRIPT_SCREENSHOTS:-}${SWORDFISH_TEST_UNDO_REDO_SCREENSHOTS:-} ]]; then
    require_tools import
fi
build_regression
wm=
if [[ ${SWORDFISH_TEST_WM:-0} == 1 ]]; then wm=fluxbox; fi

run_case() {
    mkdir "$scratch/fixture/other"
    ln -s "$root/icons/preferences" "$scratch/usr/share/swordfish/icons/preferences"
    ln -s "$root/icons/system-icon-map.txt" "$scratch/usr/share/swordfish/icons/system-icon-map.txt"
    ln -s "$native/src/swordfish" "$scratch/usr/bin/swordfish"
    ln "$run_dir/regression" "$scratch/regression"
    install -m 755 "$root/tests/fake-swordfish-network.sh" "$scratch/swordfish-network"
    touch "$scratch/fixture/one 'quoted'.txt" "$scratch/fixture/two \$HOME.txt"
    cat > "$scratch/fake-terminal" <<'TERMINAL'
#!/bin/sh
test "$1" = "-e" || exit 99
shift
exec "$@" </dev/null
TERMINAL
    chmod +x "$scratch/fake-terminal"
    SWORDFISH_HOST_PATH="/usr/bin:/bin" \
    SWORDFISH_HOST_LD_LIBRARY_PATH="" SWORDFISH_HOST_GIO_MODULE_DIR="" \
    LD_LIBRARY_PATH="/nonexistent/swordfish-bundle" GIO_MODULE_DIR="/nonexistent/swordfish-modules" \
        run_xvfb 300 1280x900x24 "$wm" "$scratch/regression" "$scratch/fixture" "$scratch/usr" "$icons"
}
run_gui_cases ENVIRONMENT_ONLY ZOOM_AREAS_ONLY WHEEL_ONLY DIALOG_LAYOUT_ONLY
