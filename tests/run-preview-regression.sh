#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_tools ffmpegthumbnailer
build_regression
mkdir "$run_dir/fixtures"
export PREVIEW_TEST_WORKER=${PREVIEW_TEST_WORKER:-$native/src/swordfish-preview}
require_tools "$PREVIEW_TEST_WORKER"
cat > "$run_dir/swordfish-preview" <<'EOF'
#!/bin/sh
case "$1" in
    */slow.png) exec /bin/sleep "$((30 * SWORDFISH_TEST_TIMEOUT_SCALE))" ;;
esac
exec "$PREVIEW_TEST_WORKER" "$@"
EOF
chmod 755 "$run_dir/swordfish-preview"
XDG_CACHE_HOME="$run_dir/cache" XDG_STATE_HOME="$run_dir/state" \
    run_xvfb 120 1280x1024x24 "" "$run_dir/regression" "$run_dir/fixtures"
