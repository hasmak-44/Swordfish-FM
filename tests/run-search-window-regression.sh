#!/bin/bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
native=$(cd -- "${1:-$root}" && pwd)
scratch=$(mktemp -d '/tmp/swordfish search-%-test.XXXXXX')
trap 'rm -rf "$scratch"' EXIT
mkdir -p "$scratch/usr/bin" "$scratch/usr/share/swordfish/icons" \
    "$scratch/fixture/poison" "$scratch/fixture/data" "$scratch/home/config/swordfish"
install -m 644 "$native/swordfishrc" "$scratch/home/config/swordfish/swordfishrc"
printf '\n[OPTIONS]\nroot_warn=0\nmount_warn=0\n' >> "$scratch/home/config/swordfish/swordfishrc"
ln -s "$root/icons/default-theme" "$scratch/usr/share/swordfish/icons/default-theme"
ln -s "$root/docs/manual" "$scratch/usr/share/swordfish/manual"
# Keeps the startup USB monitor independent of the host's devices
install -m 755 "$root/tests/fake-swordfish-network.sh" "$scratch/usr/bin/swordfish-network"
printf 'needle\n' > "$scratch/fixture/data/match.txt"
printf 'other\n' > "$scratch/fixture/data/other.txt"
# An unversioned SELinux fixture reproduces the reported loader warning.
cc -shared -fPIC -x c -o "$scratch/fixture/poison/libselinux.so.1" - <<'C'
#include <stdlib.h>
int is_selinux_enabled(void) { return 0; }
void freecon(char* context) { free(context); }
int getfilecon(const char* path, char** context) { return -1; }
int lgetfilecon(const char* path, char** context) { return -1; }
C
LD_LIBRARY_PATH="$scratch/fixture/poison" find "$scratch/fixture/data" -type f \
    > "$scratch/baseline.out" 2> "$scratch/baseline.err"
grep -q 'no version information available' "$scratch/baseline.err"
printf 'PASS: reproduced the reported libselinux version warning with an unversioned fixture\n'
objcopy --redefine-sym main=swordfish_main "$native/src/main.o" "$scratch/main.o"
objects=()
for object in "$native"/src/*.o; do
    case "$(basename "$object")" in
        main.o|swordfish-command-link.o|NetworkDiscovery.o|swordfish_preview-PreviewWorker.o|WriteWindow.o|XFileWrite.o) ;;
        *) objects+=("$object");;
    esac
done
read -r -a configured_flags <<< "$(sed -n 's/^CXXFLAGS = //p' "$native/src/Makefile")"
randr_libs=()
if [[ " ${configured_flags[*]} " == *" -DHAVE_XRANDR_H=1 "* ]]; then
    randr_libs=(-lXrandr)
fi
g++ -std=gnu++11 "${configured_flags[@]}" -I"$native" -I"$root/src" -I"$root" $(fox-config --cflags) $(pkg-config --cflags gio-2.0) \
    "$root/tests/search-window-regression.cpp" "$scratch/main.o" "${objects[@]}" \
    "$native/st/x.o" "$native/st/st.o" "$native"/libsn/*.o \
    -lutil -lfontconfig -lpng -lFOX-1.6 -lX11 -lfreetype -lXft -lxcb -lxcb-util \
    -lX11-xcb -ldl -Wl,--wrap=_ZN2FX5FXApp15beginWaitCursorEv \
    -Wl,--wrap=_ZN2FX5FXApp13endWaitCursorEv "${randr_libs[@]}" $(pkg-config --libs gio-2.0 libarchive) -pthread -o "$scratch/usr/bin/swordfish"
runner=()
if [[ ${SWORDFISH_TEST_DEBUG:-0} == 1 ]]; then
    runner=(gdb --batch -ex run -ex bt --args)
fi
if [[ ${SWORDFISH_TEST_WM:-0} == 1 || -n ${SWORDFISH_TEST_MISSING_PATH_SCREENSHOTS:-} ]]; then
    HOME="$scratch/home" timeout 180s xvfb-run -a bash -c '
        openbox >/dev/null 2>&1 &
        wm_pid=$!
        trap "kill $wm_pid 2>/dev/null || true; wait $wm_pid 2>/dev/null || true" EXIT
        for ((waited=0; waited<50; ++waited)); do
            if xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q "window id"; then break; fi
            sleep 0.1
        done
        xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q "window id"
        "$@"
    ' bash "${runner[@]}" "$scratch/usr/bin/swordfish" "$scratch/usr" "$scratch/fixture"
else
    HOME="$scratch/home" timeout 180s xvfb-run -a "${runner[@]}" "$scratch/usr/bin/swordfish" "$scratch/usr" "$scratch/fixture"
fi
