#!/bin/bash
source "$(dirname -- "$0")/lib/runner.sh"
init_runner "$@"
build_regression
grep -Eq '^iconpath = .*/icons/GNOME-Human$' "$native/swordfishrc"

run_case() {
    local share="$scratch/usr/share/swordfish" theme
    if [[ ${SWORDFISH_TEST_NUMERIC_LOCALE_ONLY:-0} == 1 ]]; then
        require_tools localedef
        mkdir "$scratch/locale"
        if ! localedef -i de_DE -f UTF-8 "$scratch/locale/de_DE.UTF-8"; then
            echo "UNAVAILABLE: numeric locale regression requires de_DE locale data" >&2
            return 77
        fi
        export LOCPATH="$scratch/locale"
    fi
    mkdir "$scratch/manual-launcher" "$scratch/fixture/folder"
    sed -i "s|^iconpath =.*|iconpath = $share/icons/GNOME-Human|" "$HOME/config/swordfish/swordfishrc"
    for theme in GNOME-Human GNOME-Brave GNOME-Wise GNOME-Wine GNOME-Dust gnome-colors-common gnome elementary-xfce \
                 preferences system-icon-map.txt; do
        ln -s "$root/icons/$theme" "$share/icons/$theme"
    done
    ln -s "$root/textures" "$root/patterns" "$root/themes" "$root/docs/manual" "$share/"
    printf '#!/bin/sh\nprintf "%%s\\n" "$1" >> "$SWORDFISH_TEST_MANUAL_CAPTURE"\n' > "$scratch/manual-launcher/xdg-open"
    chmod +x "$scratch/manual-launcher/xdg-open"
    ln "$run_dir/regression" "$scratch/usr/bin/swordfish"
    install -m 755 "$root/tests/fake-swordfish-network.sh" "$scratch/usr/bin/swordfish-network"
    printf 'preview fixture\n' > "$scratch/fixture/real-preview-file.txt"
    XDG_CONFIG_HOME="$HOME/.config" \
    SWORDFISH_TEST_MANUAL_LAUNCHER="$scratch/manual-launcher" SWORDFISH_TEST_MANUAL_CAPTURE="$scratch/manual-urls" \
        run_xvfb 240 1600x1100x24 "" "$scratch/usr/bin/swordfish" "$scratch/usr" "$scratch/fixture"
}
run_gui_cases DIALOG_LAYOUT_ONLY THEME_PERSISTENCE_ONLY H43_FIFO_ONLY THEME_REMOVE_ONLY DIRECTORY_MODES_ONLY MOUNT_TIMEOUT_ONLY BINDING_CANCEL_ONLY PROPERTIES_LIFECYCLE_ONLY THEME_CURRENT_ONLY THEME_SAVE_CANCEL_ONLY PALETTE_INDEX_ONLY NUMERIC_LOCALE_ONLY GRAPHIC_REPLACE_ONLY PALETTE_FILES_ONLY COMMAND_DISMISS_ONLY
