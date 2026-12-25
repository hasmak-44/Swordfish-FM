#!/bin/bash
set -euo pipefail
root=${1:?Pass the instrumented build directory}
work=${2:?Pass a new output directory}
mode=${3:-drag}
case $mode in
    drag|idle) count=50; specification= ;;
    scroll-solid) count=200; specification= ;;
    scroll-gradient) count=200; specification='fill=gradient colors=#135563,#0A2A33,#05141A direction=vertical' ;;
    copy|copy-idle) count=0; specification= ;;
    *) echo "Expected drag, idle, scroll-solid, scroll-gradient, copy or copy-idle" >&2; exit 2 ;;
esac
mkdir "$work"
work=$(cd "$work" && pwd -P)
root=$(cd "$root" && pwd -P)
mkdir -p "$work/home/config/swordfish" "$work/home/.config/swordfish" "$work/fixture" "$work/usr/bin" "$work/usr/share/swordfish"
cp "$root/src/swordfish" "$root/src/swordfish-network" "$work/usr/bin/"
ln -s "$root/icons" "$work/usr/share/swordfish/icons"
if ((count)); then
    for n in $(seq -w 1 "$count"); do touch "$work/fixture/file-$n.txt"; done
else
    mkdir "$work/target"
    truncate -s 256M "$work/fixture/transfer.bin"
fi
printf '[SETTINGS]\niconpath=%s/usr/share/swordfish/icons/GNOME-Human\nlist_background_effect=%s\n[OPTIONS]\nwelcome_completed=1\nroot_warn=0\nmount_warn=0\n' "$work" "$specification" > "$work/home/config/swordfish/swordfishrc"
cp "$work/home/config/swordfish/swordfishrc" "$work/home/.config/swordfish/xferc"
cp "$work/home/config/swordfish/swordfishrc" "$work/home/.config/swordfish/swordfishrc"
export HOME="$work/home" SWORDFISH_PAINT_PROBE="$work/paint.csv"
unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME
: > "$SWORDFISH_PAINT_PROBE"
unset SWORDFISH_SCROLL_PROBE
unset SWORDFISH_TRANSFER_PROBE
if [[ $mode == scroll-* ]]; then
    export SWORDFISH_SCROLL_PROBE="$work/scroll.csv"
    : > "$SWORDFISH_SCROLL_PROBE"
fi
if [[ $mode == copy* ]]; then
    export SWORDFISH_TRANSFER_PROBE="$work/transfer.csv"
    : > "$SWORDFISH_TRANSFER_PROBE"
fi
openbox >"$work/wm.log" 2>&1 &
wm=$!
"$work/usr/bin/swordfish" -p3 "$work/fixture" >"$work/app.log" 2>&1 &
app=$!
printf '%s\n' "$app" > "$work/app-pid.txt"
cleanup() {
    if [[ -n $app ]]; then
        while read -r child command; do
            if [[ $command == *--internal-transfer-worker* ]]; then kill "$child" 2>/dev/null || true; fi
        done < <(ps -o pid=,args= --ppid "$app")
        kill "$app" 2>/dev/null || true
        wait "$app" 2>/dev/null || true
    fi
    kill "$wm" 2>/dev/null || true
    wait "$wm" 2>/dev/null || true
}
trap cleanup EXIT
sleep 5
window=$(xdotool search --onlyvisible --name 'SwordFish -' | head -n 1)
xdotool windowfocus --sync "$window"
xwininfo -root -tree > "$work/tree-before.txt"
if [[ $mode == scroll-* ]]; then xdotool mousemove 400 400; fi
sleep 1
if [[ $mode == copy* ]]; then
    xdotool mousemove 300 180 click 1
    xdotool key ctrl+a
    sleep 0.3
    if [[ $mode == copy ]]; then
        xdotool key F5
        for _ in $(seq 1 50); do
            if dialog=$(xdotool search --onlyvisible --name '^Copy$' | head -n 1); then break; fi
            sleep 0.1
        done
        if [[ -z ${dialog:-} ]]; then echo "Copy dialog did not appear" >&2; exit 1; fi
        xdotool windowfocus --sync "$dialog"
        xdotool mousemove 350 238 click 1
        xdotool key ctrl+a
        xdotool type --clearmodifiers -- "$work/target"
    fi
fi
python3 -c 'import time; print(time.monotonic_ns() // 1000)' > "$work/start.txt"
if [[ $mode == idle ]]; then
    sleep 0.9
elif [[ $mode == copy-idle ]]; then
    sleep 3
elif [[ $mode == copy ]]; then
    xdotool key Return
    for _ in $(seq 1 100); do
        if [[ -f $work/target/transfer.bin ]] &&
           [[ $(stat -c %s "$work/target/transfer.bin") == 268435456 ]]; then break; fi
        sleep 0.1
    done
    if [[ ! -f $work/target/transfer.bin ]] ||
       [[ $(stat -c %s "$work/target/transfer.bin") != 268435456 ]]; then
        echo "Copy did not complete" >&2
        exit 1
    fi
    cmp "$work/fixture/transfer.bin" "$work/target/transfer.bin"
    sleep 2
    if ps -o args= --ppid "$app" | grep -q -- '--internal-transfer-worker'; then
        echo "Transfer worker has not exited" >&2
        exit 1
    fi
elif [[ $mode == scroll-* ]]; then
    xdotool click --repeat 20 --delay 25 5
    sleep 1
else
    xdotool mousemove 622 300 mousedown 1
    for x in $(seq 622 4 750); do
        xdotool mousemove "$x" 300
        sleep 0.02
    done
    xdotool mouseup 1
fi
python3 -c 'import time; print(time.monotonic_ns() // 1000)' > "$work/end.txt"
sleep 2
xwininfo -root -tree > "$work/tree-after.txt"
xdotool windowfocus --sync "$window"
xdotool key alt+F4
wait "$app"
app=
if [[ -s $work/app.log ]]; then
    cat "$work/app.log" >&2
    exit 1
fi
