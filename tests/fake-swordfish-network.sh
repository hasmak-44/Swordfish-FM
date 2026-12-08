#!/bin/sh
# Test stand-in for swordfish-network: a USB monitor that never finds devices,
# so GUI tests stay independent of the host's volumes.
# Some tests run the app with a restricted PATH.
PATH=/usr/bin:/bin
if [ "$#" -eq 2 ] && [ "$1" = "--list" ]; then
     printf 'DONE\n'
     exit 0
fi
if [ "$#" -ne 1 ] || [ "$1" != "--usb-monitor" ]; then
    echo "fake-swordfish-network: unexpected arguments: $*" >&2
    exit 2
fi
trap 'kill "$pause" 2>/dev/null; exit 0' TERM INT
while :; do
    echo DONE || exit 0
    sleep 10 &
    pause=$!
    wait "$pause"
done
