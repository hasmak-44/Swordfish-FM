#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_user
require_build
require_tools python3 tee
export LC_ALL=C.UTF-8
focused=$(focused_cases)
if [[ -n $focused ]]; then
    printf 'A full run cannot use focused selectors: %s\n' "$focused" >&2
    exit 2
fi
if [[ -n ${PREVIEW_TEST_WORKER:-} ]]; then
    echo "Run the preview test individually to override PREVIEW_TEST_WORKER" >&2
    exit 2
fi

passed=0
failed=()
unavailable=()
check() {
    local name=$1 status=0
    shift
    printf '\n=== %s ===\n' "$name"
    "$@" 2>&1 | tee "$run_dir/$name.log" || status=$?
    if ((status == 0)) && grep -Eq '^(SKIP:|UNAVAILABLE:)' "$run_dir/$name.log"; then
        status=77
    fi
    if ((status == 0)) && grep -q '^OK (skipped=' "$run_dir/$name.log"; then
        if [[ $name != portable-profile || ${SWORDFISH_TEST_ROOT:-0} == 1 ]] ||
           ! grep -Fxq 'OK (skipped=1)' "$run_dir/$name.log" ||
           ! grep -q '^test_root_window_save_keeps_normal_window_writable .* skipped ' "$run_dir/$name.log"; then
            status=77
        fi
    fi
    if ((status == 0)); then
        printf 'PASSED: %s\n' "$name"
        passed=$((passed + 1))
    else
        printf 'FAILED: %s (exit %d)\n' "$name" "$status" >&2
        failed+=("$name")
    fi
}

printf 'Build: %s\nTimeout scale: %s\n' "$native" "$SWORDFISH_TEST_TIMEOUT_SCALE"
for test in icon-links-regression network-discovery-diagnostic-test portable-launcher-regression; do
    check "$test" run_for 120 python3 "$root/tests/$test.py"
done
for test in custom-actions system-integration network-discovery command-link launch-error file-copy file-containment \
            search-engine preview archive-folder portable-profile folder-expansion search-window \
            theme-workflow custom-actions-ui clipboard filename-identity properties buffer-safety \
            owned-children lifetime; do
    runner="$root/tests/run-$test-regression.sh"
    if [[ $test == custom-actions-ui ]]; then
        check "$test" env SWORDFISH_TEST_WM=1 "$runner" "$native"
    else
        check "$test" "$runner" "$native"
    fi
    if [[ $test == network-discovery ]]; then
        check native-directory-helper run_for 60 python3 "$root/tests/native-directory-helper-regression.py" \
            "$native/src/swordfish-network"
    fi
done

if [[ ${SWORDFISH_TEST_ROOT:-0} != 1 ]]; then
    unavailable+=("Root-window check (requires explicit SWORDFISH_TEST_ROOT=1)")
fi
if [[ -n ${SWORDFISH_TEST_DEB:-} ]]; then
    check portable-deb "$root/tests/run-portable-deb-regression.sh" "$SWORDFISH_TEST_DEB"
else
    unavailable+=("Portable Debian install (no SWORDFISH_TEST_DEB supplied)")
fi
printf '\nSuites passed: %d; failed: %d\n' "$passed" "${#failed[@]}"
for reason in "${unavailable[@]}"; do printf 'UNAVAILABLE: %s\n' "$reason"; done
if ((${#failed[@]})); then
    printf 'Failed suites: %s\n' "${failed[*]}" >&2
    exit 1
fi
