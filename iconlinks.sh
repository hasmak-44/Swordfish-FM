#!/bin/bash
echo "Installing fallback icons..."
set -e
SRC="$1"
DST="$2"

mkdir -p "$DST/icons/default-theme"

# Copy application icons into the default-theme fallback folder if missing
shopt -s nullglob
for f in "$SRC"/icons/default-theme/*.png "$SRC"/icons/apps/48x48/apps/*.png; do
  [ -f "$f" ] || continue
  bn=$(basename "$f")
  if [ ! -f "$DST/icons/default-theme/$bn" ]; then
    cp "$f" "$DST/icons/default-theme/$bn"
  fi
done

echo "Fallback icons done."
