#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"

if [ "$#" -ne 1 ] || [ ! -f "$1" ]; then
    echo "usage: $0 /path/to/swordfish-portable.deb" >&2
    exit 2
fi

init_runner
require_tools docker dpkg-deb realpath
deb=$(realpath -- "$1")
arch=$(dpkg-deb -f "$deb" Architecture)
case "$arch" in
    i386) platform=linux/386 ;;
    armhf) platform=linux/arm/v7 ;;
    arm64) platform=linux/arm64 ;;
    *) platform=linux/amd64 ;;
esac
run_for 300 docker run --rm --network none --platform "$platform" \
    --mount "type=bind,src=$deb,dst=/tmp/swordfish-portable.deb,readonly" \
    debian:bookworm-slim sh -eu -c '
        useradd -m tester
        parent=/home/tester/Applications
        existing=$parent/.Swordfish-Portable.installing
        target=$parent/Swordfish-Portable
        link=/usr/local/bin/swordfish-portable

        mkdir -p "$existing"
        printf "%s\n" "existing user data" > "$existing/user-data"
        chown -R tester:tester "$parent"

        SUDO_USER=tester DEBIAN_FRONTEND=noninteractive dpkg -i /tmp/swordfish-portable.deb
        if ! grep -Fxq "existing user data" "$existing/user-data"; then
            echo "FAIL: installation removed an existing staging folder" >&2
            exit 1
        fi
        if [ ! -x "$target/AppRun" ] || [ ! -L "$link" ] ||
           [ "$(readlink "$link")" != "$target/AppRun" ]; then
            echo "FAIL: installation did not create the portable app and command" >&2
            exit 1
        fi

        install -d -o tester -g tester "$target/portable-data"
        printf "%s\n" "saved settings" > "$target/portable-data/settings"
        chown tester:tester "$target/portable-data/settings"
        SUDO_USER=tester DEBIAN_FRONTEND=noninteractive dpkg -i /tmp/swordfish-portable.deb
        if ! grep -Fxq "saved settings" "$target/portable-data/settings" ||
           ! grep -Fxq "existing user data" "$existing/user-data"; then
            echo "FAIL: reinstall did not preserve settings and existing staging data" >&2
            exit 1
        fi

        # H-28: root must not create the staging folder or change ownership inside a
        # folder the install user can write to. Wrap chown and mktemp so the calls the
        # maintainer script makes are recorded, then install again.
        h28=/tmp/h28.log
        for tool in chown mktemp; do
            mv "/usr/bin/$tool" "/usr/bin/$tool.real"
            printf "%s\n" "#!/bin/sh" \
                "echo uid=\$(id -u) $tool \"\$*\" >> $h28" \
                "exec /usr/bin/$tool.real \"\$@\"" > "/usr/bin/$tool"
            chmod 755 "/usr/bin/$tool"
        done
        SUDO_USER=tester DEBIAN_FRONTEND=noninteractive dpkg -i /tmp/swordfish-portable.deb
        for tool in chown mktemp; do mv "/usr/bin/$tool.real" "/usr/bin/$tool"; done
        if grep -q "^uid=0 chown .*$parent" "$h28"; then
            echo "FAIL: root changed ownership inside a folder the user can write to (H-28)" >&2
            exit 1
        fi
        if ! grep -Eq "^uid=[1-9][0-9]* mktemp .*$parent" "$h28"; then
            echo "FAIL: the staging folder was not created by the install user (H-28)" >&2
            exit 1
        fi
        if [ -n "$(find "$target" ! -user tester -print -quit)" ]; then
            echo "FAIL: the installed copy has files the install user does not own (H-28)" >&2
            exit 1
        fi
        echo "PASS: the install user creates the staging folder and root never changes ownership in a writable folder (H-28)"

        DEBIAN_FRONTEND=noninteractive dpkg -r swordfish-portable
        if [ -e "$target" ] || [ -L "$link" ] ||
           ! grep -Fxq "existing user data" "$existing/user-data"; then
            echo "FAIL: removal affected the wrong files" >&2
            exit 1
        fi
        echo "PASS: install, reinstall and removal preserve existing staging data"
    '
