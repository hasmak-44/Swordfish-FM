#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
run_dir=$(mktemp -d)
trap 'rm -rf "$run_dir"' EXIT HUP INT TERM
${CXX:-g++} ${CXXFLAGS:-} -std=c++11 -Wall -Wextra -I"$root/src" $(pkg-config --cflags glib-2.0) \
    "$root/tests/search-engine-regression.cpp" "$root/src/SearchEngine.cpp" \
    $(pkg-config --libs glib-2.0) -o "$run_dir/regression"
"$run_dir/regression"
