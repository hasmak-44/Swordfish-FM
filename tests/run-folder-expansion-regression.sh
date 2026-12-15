#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
require_second_device
require_tools lsblk python3
run_for 15 lsblk -P -n -o PATH,LABEL,FSTYPE,MOUNTPOINT,HOTPLUG,TYPE >/dev/null
build_regression

run_case() {
    ln -s "$native/src/swordfish" "$scratch/usr/bin/swordfish"
    ln "$run_dir/regression" "$scratch/test"
    install -m 755 "$root/tests/fake-remote-directory.py" "$scratch/swordfish-network"
    for tool in gio xdg-open fake-player lsblk udisksctl; do
        ln -s swordfish-network "$scratch/$tool"
    done
    mkdir "$scratch/fixture/folder" "$scratch/fixture/empty" "$scratch/fixture/large"
    touch "$scratch/fixture/folder/nested.txt"
    ln -s folder "$scratch/fixture/link-folder"
    ln -s missing "$scratch/fixture/broken-link"
    mkdir -p "$scratch/fixture/large/folder-"{0..792}/subfolder/subsubfolder

    SWORDFISH_HOST_PATH="$scratch:/usr/bin:/bin" \
    SWORDFISH_HOST_LD_LIBRARY_PATH="" SWORDFISH_HOST_GIO_MODULE_DIR="" \
    SWORDFISH_HOST_XDG_DATA_DIRS="$scratch/no-system-data" SWORDFISH_HOST_XDG_CONFIG_DIRS="$scratch/no-system-config" \
    LD_LIBRARY_PATH="/nonexistent/swordfish-test-bundle" GIO_MODULE_DIR="/nonexistent/swordfish-test-modules" \
    SWORDFISH_TEST_MOUNT_LOG="$scratch/mount.log" SWORDFISH_TEST_MOUNT_PATH="$scratch/fixture/large" \
        run_xvfb 300 1280x1024x24 "" "$scratch/test" "$scratch/fixture" \
            "$scratch/usr/bin/swordfish" "$scratch/usr/share/swordfish/icons/default-theme"
}
run_gui_cases
