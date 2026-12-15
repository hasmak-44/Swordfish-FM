#!/bin/bash
# Shared by the individual regression runners and run-all.sh.
set -euo pipefail
ulimit -c 0
unset PYTHONOPTIMIZE
export PYTHONDONTWRITEBYTECODE=1
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
suite=${0##*/}
suite=${suite#run-}
suite=${suite%-regression.sh}
export SWORDFISH_TEST_TIMEOUT_SCALE=${SWORDFISH_TEST_TIMEOUT_SCALE-1}
if [[ ! $SWORDFISH_TEST_TIMEOUT_SCALE =~ ^[1-9][0-9]{0,2}$ ]]; then
    echo "SWORDFISH_TEST_TIMEOUT_SCALE must be an integer from 1 to 999" >&2
    exit 2
fi

require_tools() {
    local tool path missing=0
    for tool; do
        if path=$(command -v "$tool"); then
            printf 'Tool: %s\n' "$path"
        else
            printf 'UNAVAILABLE: %s needs %s\n' "$suite" "$tool" >&2
            missing=1
        fi
    done
    if ((missing)); then exit 77; fi
}

init_runner() {
    if (($# > 1)); then
        echo "Usage: $0 [build-dir]" >&2
        exit 2
    fi
    require_tools mktemp timeout grep
    native=$(cd -- "${1:-$root}" && pwd -P)
    local parent
    parent=$(cd -- "${SWORDFISH_TEST_TMPDIR:-${TMPDIR:-/tmp}}" && pwd -P)
    run_dir=$(mktemp -d -- "$parent/swordfish-XXXXXXXX")
    readonly run_dir
    trap 'rm -rf -- "$run_dir"' EXIT
    trap 'exit 129' HUP
    trap 'exit 130' INT
    trap 'exit 143' TERM
    export TMPDIR="$run_dir"
}

require_second_device() {
    local scratch_device
    require_tools stat
    scratch_device=$(stat -c %d "$run_dir")
    if [[ ! -d /dev/shm || ! -w /dev/shm || $(stat -c %d /dev/shm) == "$scratch_device" ]]; then
        echo "UNAVAILABLE: $suite needs writable /dev/shm on a different device from $run_dir" >&2
        exit 77
    fi
    second_dir=$(mktemp -d /dev/shm/swordfish-XXXXXXXX)
    readonly second_dir
    trap 'rm -rf -- "$run_dir" "$second_dir"' EXIT
    export SWORDFISH_TEST_SECOND_DIR="$second_dir/fixture"
    mkdir "$SWORDFISH_TEST_SECOND_DIR"
}

private_home() {
    export HOME="$1/home"
    mkdir -p "$HOME"
    unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME
    unset SWORDFISH_PORTABLE SWORDFISH_PORTABLE_DATA SWORDFISH_HOST_XDG_DATA_HOME
}

native_make() {
    run_for 1800 make --no-print-directory -C "$native/src" -f Makefile \
        -f "$root/tests/lib/regression.mk" TEST="$suite" TESTS="$root/tests" OUT="$run_dir" "$@"
}

require_build() {
    local cc cxx
    require_tools make
    if [[ ! -f $native/src/Makefile || ! -f $native/config.status ]]; then
        echo "UNAVAILABLE: configure the native build in $native first" >&2
        exit 77
    fi
    # config.status can print to stdout while make refreshes its own inputs.
    native_make regression-compilers
    read -r cc cxx < "$run_dir/compilers"
    require_tools "$cc" "$cxx"
}

require_user() {
    if ((EUID == 0)); then
        echo "UNAVAILABLE: $suite requires an unprivileged user for permission checks" >&2
        exit 77
    fi
}

run_for() {
    local seconds=$1
    shift
    timeout -k 10s "$((seconds * SWORDFISH_TEST_TIMEOUT_SCALE))s" "$@"
}

build_regression() {
    require_build
    case $suite in
        search-engine|network-discovery|custom-actions|system-integration|preview) ;;
        *) require_tools objcopy ;;
    esac
    run_for 1800 make --no-print-directory -C "$native" config.h swordfishrc
    native_make regression
    private_home "$run_dir"
}

run_xvfb() {
    local seconds=$1 screen=$2 wm=$3
    shift 3
    require_tools xvfb-run Xvfb xauth mcookie
    local manager=() debugger=()
    if [[ -n $wm ]]; then
        require_tools "$wm" xprop
        manager=(bash "$root/tests/lib/with-wm.sh" "$wm")
    fi
    if [[ ${SWORDFISH_TEST_DEBUG:-0} == 1 && $1 != python3 ]]; then
        require_tools gdb
        debugger=(gdb --batch --return-child-result -ex run -ex bt --args)
    fi
    # Some xvfb-run versions split the auth file path at spaces. Keep the
    # server's private authority outside the deliberately awkward fixtures.
    TMPDIR=/tmp run_for "$seconds" xvfb-run -a -s "-screen 0 $screen -nolisten tcp" \
        env TMPDIR="$TMPDIR" "${manager[@]}" "${debugger[@]}" "$@"
}

focused_cases() {
    compgen -e | grep -E '^SWORDFISH_TEST_([A-Z_]+_ONLY|SEARCH_LIMIT|SEARCH_PERF|RESTORE_SESSION|COLUMNS_RESTORE)$' || :
}

# Reuse the binary, not the profile, between the normal and switch-only cases.
run_gui_cases() {
    local selector focused
    focused=$(focused_cases)
    if [[ -n $focused ]]; then
        printf 'Focused run: %s\n' "$focused"
        set --
    fi
    for selector in default "$@"; do
        (
            printf 'Running %s: %s\n' "$suite" "$selector"
            if [[ $selector != default ]]; then export "SWORDFISH_TEST_$selector=1"; fi
            scratch="$run_dir/$selector"
            if [[ $suite == search-window ]]; then scratch+=" search-%"; fi
            private_home "$scratch"
            export TMPDIR="$scratch"
            mkdir -p "$HOME/config/swordfish" "$scratch/fixture" "$scratch/usr/bin" \
                "$scratch/usr/share/swordfish/icons"
            install -m 644 "$native/swordfishrc" "$HOME/config/swordfish/swordfishrc"
            ln -s "${icons:-$root/icons/default-theme}" "$scratch/usr/share/swordfish/icons/default-theme"
            run_case
            printf 'Completed %s: %s\n' "$suite" "$selector"
        )
    done
}
