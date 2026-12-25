#!/bin/bash
set -euo pipefail
root=${1:?Pass the instrumented build directory}
work=${2:?Pass a new output directory}
mode=${3:-drag}
case $mode in
    drag|idle) count=50; specification= ;;
    scroll-solid) count=200; specification= ;;
    scroll-gradient) count=200; specification='fill=gradient colors=#135563,#0A2A33,#05141A direction=vertical' ;;
    *) echo "Expected drag, idle, scroll-solid or scroll-gradient" >&2; exit 2 ;;
esac
mkdir "$work"
work=$(cd "$work" && pwd -P)
root=$(cd "$root" && pwd -P)
mkdir -p "$work/home/config/swordfish" "$work/home/.config/swordfish" "$work/fixture" "$work/usr/bin" "$work/usr/share/swordfish"
cp "$root/src/swordfish" "$root/src/swordfish-network" "$work/usr/bin/"
ln -s "$root/icons" "$work/usr/share/swordfish/icons"
for n in $(seq -w 1 "$count"); do touch "$work/fixture/file-$n.txt"; done
printf '[SETTINGS]\niconpath=%s/usr/share/swordfish/icons/GNOME-Human\nlist_background_effect=%s\n[OPTIONS]\nwelcome_completed=1\nroot_warn=0\nmount_warn=0\n' "$work" "$specification" > "$work/home/config/swordfish/swordfishrc"
cp "$work/home/config/swordfish/swordfishrc" "$work/home/.config/swordfish/xferc"
cp "$work/home/config/swordfish/swordfishrc" "$work/home/.config/swordfish/swordfishrc"
export HOME="$work/home" SWORDFISH_PAINT_PROBE="$work/paint.csv"
unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME
: > "$SWORDFISH_PAINT_PROBE"
unset SWORDFISH_SCROLL_PROBE
if [[ $mode == scroll-* ]]; then
    export SWORDFISH_SCROLL_PROBE="$work/scroll.csv"
    : > "$SWORDFISH_SCROLL_PROBE"
fi
openbox >"$work/wm.log" 2>&1 &
wm=$!
"$work/usr/bin/swordfish" -p3 "$work/fixture" >"$work/app.log" 2>&1 &
app=$!
cleanup() {
    if [[ -n $app ]]; then kill "$app" 2>/dev/null || true; wait "$app" 2>/dev/null || true; fi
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
python3 -c 'import time; print(time.monotonic_ns() // 1000)' > "$work/start.txt"
if [[ $mode == idle ]]; then
    sleep 0.9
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
