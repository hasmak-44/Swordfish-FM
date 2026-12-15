#!/bin/bash
set -euo pipefail
wm=$1
shift
options=()
if [[ $wm == fluxbox ]]; then options=(-rc /dev/null -no-slit -no-toolbar); fi
"$wm" "${options[@]}" >"$TMPDIR/wm.log" 2>&1 &
pid=$!
stop_wm() {
    local result=$? status=0
    # Let the WM process the client's last window removals before terminating it.
    for ((n = 0; n < 50; ++n)); do
        if ! xprop -root _NET_CLIENT_LIST | grep -q '0x[[:xdigit:]]'; then break; fi
        sleep 0.02
    done
    if kill "$pid" 2>/dev/null; then
        wait "$pid" || status=$?
        if ((status == 0 || status == 143)); then return; fi
    else
        wait "$pid" || status=$?
    fi
    echo "$wm exited unexpectedly (status $status)" >&2
    tail -20 "$TMPDIR/wm.log" >&2
    if ((result == 0)); then exit 1; fi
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
