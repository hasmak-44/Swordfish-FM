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

# Repository self-consistency (see docs/LESSONS.md). Two checks that no other suite
# can make, because they are about the repository rather than the product:
#   1. the distribution manifest must list every tracked test file, in Makefile.am and
#      in the generated Makefile.in, or `make dist` ships a tree that cannot run
#      (S20-002; lesson L-06);
#   2. every lesson row must be linked to a live guard by a `Why:` line in
#      .clinerules, and every `Why:` line must name a row - so deleting a guard
#      without retiring its lesson fails here (lessons L-01 to L-08).
# A distributed tarball carries neither .clinerules nor docs/LESSONS.md, so both
# report UNAVAILABLE there rather than failing.
check_repo_consistency() {
    local missing=() f id rows whys
    if [[ ! -f $root/Makefile.am || ! -f $root/Makefile.in ||
          ! -f $root/.clinerules || ! -f $root/docs/LESSONS.md ]]; then
        echo "UNAVAILABLE: repository self-consistency (not a source checkout)"
        return 0
    fi
    if ! command -v git >/dev/null 2>&1; then
        echo "UNAVAILABLE: repository self-consistency (git not installed)"
        return 0
    fi

    while IFS= read -r f; do
        [[ -n $f ]] || continue
        grep -q -- "$f" "$root/Makefile.am" || missing+=("$f missing from Makefile.am")
        grep -q -- "$f" "$root/Makefile.in" || missing+=("$f missing from Makefile.in")
    done < <(git -C "$root" ls-files tests/)

    rows=$(grep -oE '\*\*L-[0-9]{2}\*\*' "$root/docs/LESSONS.md" | grep -oE 'L-[0-9]{2}' | sort -u)
    whys=$(grep -oE 'Why: L-[0-9]{2}' "$root/.clinerules" | grep -oE 'L-[0-9]{2}' | sort -u)
    for id in $rows; do
        grep -qx "$id" <<<"$whys" || missing+=("$id has no 'Why: $id' guard in .clinerules")
    done
    for id in $whys; do
        grep -qx "$id" <<<"$rows" || missing+=("'Why: $id' names no row in docs/LESSONS.md")
    done

    if ((${#missing[@]})); then
        printf 'FAIL: %s\n' "${missing[@]}"
        return 1
    fi
    printf 'manifest complete; %d lesson rows each linked to a guard\n' "$(wc -w <<<"$rows")"
    return 0
}

printf 'Build: %s\nTimeout scale: %s\n' "$native" "$SWORDFISH_TEST_TIMEOUT_SCALE"
check repo-consistency check_repo_consistency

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
