#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
export LC_ALL=C
build_regression
for operation in copy move link; do
    for variant in direct alias alias-dotdot symlink-source directory-source \
                   open-error statx-error unrelated statx-fallback; do
        run_xvfb 30 1280x900x24 "" "$run_dir/regression" \
            "$run_dir/$operation-$variant" "$operation" "$variant"
    done
done
run_xvfb 30 1280x900x24 "" "$run_dir/regression" \
    "$run_dir/link-symlink-failure" link symlink-failure
if [[ ${SWORDFISH_TEST_BIND_MOUNTS:-0} == 1 ]]; then
    require_tools unshare
    for operation in copy move link; do
        for variant in bind-alias bind-alias-fallback; do
            run_xvfb 30 1280x900x24 "" unshare --user --map-root-user --mount --propagation private \
                "$run_dir/regression" "$run_dir/$operation-$variant" "$operation" "$variant"
        done
    done
fi
