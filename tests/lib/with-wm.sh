#!/bin/bash
set -euo pipefail
wm=$1
shift
options=()
if [[ $wm == fluxbox ]]; then options=(-rc /dev/null -no-slit -no-toolbar); fi
"$wm" "${options[@]}" >"$TMPDIR/wm.log" 2>&1 &
pid=$!
stop_wm() {
    if kill -0 "$pid" 2>/dev/null; then kill "$pid"; fi
    wait "$pid" || :
}
trap stop_wm EXIT
for ((n = 0; n < 100 * SWORDFISH_TEST_TIMEOUT_SCALE; ++n)); do
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    if xprop -root _NET_SUPPORTING_WM_CHECK | grep -q 'window id'; then
        "$@"
        exit 0
    fi
    sleep 0.1
done
echo "Failed to start $wm" >&2
cat "$TMPDIR/wm.log" >&2
exit 1
