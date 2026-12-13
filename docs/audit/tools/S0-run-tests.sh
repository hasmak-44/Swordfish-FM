#!/bin/bash
# Run regression runners against the sanitizer tree; one log per runner.
cd /tmp/audit-s0/asan || exit 1
export PATH=/usr/bin:/bin:/usr/local/bin:$PATH
export ASAN_OPTIONS="detect_leaks=1:log_path=/tmp/audit-s0/asanlogs/asan:abort_on_error=0"
export LSAN_OPTIONS="exitcode=0"
export UBSAN_OPTIONS="print_stacktrace=1:log_path=/tmp/audit-s0/asanlogs/ubsan"
SAN="-g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize=vptr"
mkdir -p /tmp/audit-s0/prefix-asan/share/swordfish/icons
ln -sfn /tmp/audit-s0/asan/icons/default-theme /tmp/audit-s0/prefix-asan/share/swordfish/icons/default-theme
run(){ name=$1; shift; start=$(date +%s); timeout ${T:-1200} "$@" >/tmp/audit-s0/testlogs/$name.log 2>&1; rc=$?; echo "$name rc=$rc $(( $(date +%s)-start ))s" | tee -a /tmp/audit-s0/testlogs/RESULTS; }
: > /tmp/audit-s0/testlogs/RESULTS
for t in "$@"; do
  case $t in
    custom-actions|search-engine|system-integration) CXXFLAGS="$SAN" run $t bash tests/run-$t-regression.sh ;;
    network-discovery) run $t bash tests/run-$t-regression.sh ;;
    preview) run $t bash tests/run-$t-regression.sh ;;
    folder-expansion) run $t bash tests/run-$t-regression.sh /tmp/audit-s0/prefix-asan/share/swordfish/icons/default-theme ;;
    theme-workflow) run $t bash tests/run-$t-regression.sh ;;
    custom-actions-ui) SWORDFISH_TEST_WM=1 run $t bash tests/run-$t-regression.sh /tmp/audit-s0/asan ;;
    portable-profile) SWORDFISH_TEST_TMPDIR=/tmp/audit-s0 run $t bash tests/run-$t-regression.sh /tmp/audit-s0/asan ;;
    *) run $t bash tests/run-$t-regression.sh /tmp/audit-s0/asan ;;
  esac
done
