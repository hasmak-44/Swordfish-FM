# S19 follow-up: root-window editing without `swfw`

Run by the project owner on their own machine on 15 December 2026
(local time UTC+2), using a **fresh RC1 install** (0.0.5-rc1, portable
bundle, separate folder, default settings, no settings from an older
install). Purpose: the condition recorded in
[PROJECT-HISTORY.md](../../PROJECT-HISTORY.md) §3.155/§3.156 for retiring
`swfw` was that root-mode editing through `swordfish-open` must be tested
first. Code is unchanged (`69b03c20`); this file records evidence only.

## Setup

- Test file `/etc/swordfish-root-test.txt` (owner `root:root`, mode 644,
  6 bytes), opened from a **root window** (File > New Root Window).
- Normal-user editor setting: the system default (`swordfish-open`), which
  resolves to FeatherPad on this machine.

## Results

| # | Action in the root window | Result |
|---|---|---|
| 1 | Context menu **Edit**, no FeatherPad running | FeatherPad opened the file; edit and save worked. File stayed `root:root`, mode 644, same birth time, so it was saved in place (`stat`: birth 16:43:18, modify 17:09:47). |
| 2 | **Edit With…** → FeatherPad | Edit and save worked. |
| 3 | **Edit** again while that FeatherPad window was open | The file opened in a new tab, **read-only**. Editing the first tab still worked; afterwards the read-only tab warned "file changed elsewhere" and could not be saved. |
| 4 | **Open With…** → Pluma | Edit and save worked, file stayed root-owned and was saved in place. |
| 5 | **Open With…** → Pluma again while its window was open | Pluma reused the existing window; the file was **editable**. |
| 6 | **Edit With…** → Mousepad while Pluma still had the file open | The tester saw a red root warning and saved edit 5 in Mousepad. Pluma then asked "The file /etc/swordfish-root-test.txt changed on disk. Do you want to drop your changes and reload the file?"; choosing reload showed edit 5. |
| 7 | **Edit With…** → Geany while Pluma and Mousepad both had the file open | Geany saved edit 6. On switching back to each editor, both Pluma and Mousepad detected the change and offered to reload. |

`ps -eo user,pid,args | grep -i [f]eatherpad` during case 3 showed **one**
FeatherPad process, owned by `root` (PID 172198), started through
Swordfish's host-command wrapper (`env -u SWORDFISH_PORTABLE …
XDG_CONFIG_HOME='/root/.config' … featherpad '/etc/swordfish-root-test.txt'`),
and no FeatherPad process owned by the normal user.

A stray `/etc/swordfish-root-test.txt,` (trailing comma, 6 bytes, birth time
equal to the real file's) was created by the tester's own shell command, not
by Swordfish.

## What the read-only tab was

FeatherPad's current source (upstream master, not the installed version)
marks a tab read-only when the same file is already open for editing in any
window of the same process (`FPwin::alreadyOpen` and the `setReadOnly (true)`
call in `fpwin.cpp`), and its "This file has been modified elsewhere or in
another way!" bar is its own check. Together with the single root process in
`ps`, this explains case 3 as FeatherPad's own duplicate-open protection, not
a Swordfish defect and not a root-versus-user instance problem. An earlier
hypothesis that a non-root instance had captured the request is **not
supported** by the `ps` output. Not verified: whether the second Edit reached
the running process over FeatherPad's D-Bus service or `ps` was taken while
only one window was open; the outcome is the same either way.

## Conclusions

- The tester confirmed that the file was still owned by `root` after saving
  with each of the four editors from the RC1 root window. **Edit** used the
  system default, FeatherPad; Pluma, Mousepad and Geany were selected
  explicitly. Group and mode after saving were recorded only for FeatherPad.
  The root-edit check for retiring `swfw` passed without using the bundled editor.
- The differences came from the editors, not Swordfish FM: FeatherPad made
  only the duplicate tab read-only; Pluma reused its editable window and,
  after Mousepad saved, offered to reload the new text from disk. After
  Geany saved, both Pluma and Mousepad offered to reload.
- `swfw` was **not** run for comparison.
- Other editors were not tested.
- Not tested: a normal-user editor already running when the root window
  asks for Edit. The same-process evidence above does not show whether a
  single-instance editor could pass the root window's request to a non-root
  instance.
- `featherpad --standalone` was not needed and not tested.

## Observation: root Preferences label

In the same root window, **Preferences > Programs** listed every program as
"Not configured" except the terminal ("Desktop default"), yet Edit found and
started FeatherPad. By code, the two lookups differ: Preferences uses
`xf_defaultApplications` (`src/HistInputDialog.cpp:303`), which reads
`mimeapps.list` files under the running (root) user's config and data
directories plus `/usr/share/applications/{mimeapps,defaults}.list`, while
Edit runs `xdg-mime query default` (`xf_missingassociation`,
`src/xfeutils.cpp`). Which file made them disagree on this machine was not
determined (open check: `xdg-mime query default text/plain` as root, and root's
`mimeapps.list`).

This is a **candidate Low issue** (a Preferences label that disagrees with
what Edit does in root windows). It is not in the REPORT.md counts and needs
that check before it is rated.

## Systems with only a terminal editor (nano, vim)

The tester expects systems without a graphical editor to have nano or a
similar terminal editor. Checked in the Codespace on 15 December 2026, in a
`/tmp` setup with isolated XDG directories (since removed), not on the tester's machine:

- **Typed `nano` in Edit With.** Swordfish starts programs with
  `sh -c` and passes its own stdin, without a terminal (`launchCommand`,
  `src/startupnotification.cpp:42-90`). nano started that way with stdin not
  a terminal exited with status 1 and printed `Standard input is not a
  terminal`; the file was unchanged. By code, Swordfish then shows "Application
  failed to run" with that text (`handleCommandExit`); not run in the GUI.
- **nano as the desktop default.** Debian's `nano` package installs no
  `.desktop` file (`dpkg -L nano`), so `xdg-mime` cannot name it, and Edit
  shows "No application is configured".
- **Editors with `Terminal=true` desktop files** (for example `vim.desktop`)
  are hidden from the Open With / Edit With list (`readDesktopApplication`,
  `src/HistInputDialog.cpp:248`; the list uses `xf_installedApplications()`
  with `includeUnlisted = false`). As the desktop default they do open in a
  terminal through `swordfish-open`: GLib 2.80 `gio open` ran
  `xterm -e vim FILE`, and generic `xdg-open` (xdg-utils
  1.1.3-4.1ubuntu3) ran `x-terminal-emulator -e /usr/bin/vim FILE`. With no
  terminal installed they fail instead: `gio` with "Unable to find terminal
  required for application" (exit 2), `xdg-open` with
  "x-terminal-emulator: not found" (exit 4).
- **Manual route (by code, not tested):** Edit With, or the Preferences text
  editor setting, with a command such as `x-terminal-emulator -e nano`. This
  runs through the same `sh -c` launch with the file path appended.
- Swordfish's built-in `st` terminal (`xf_runst`) is used only for the su/sudo
  password prompt (`src/MessageBox.cpp:483`, `src/XFileExplorer.cpp:6613`)
  and cannot host an editor.

If `swfw` is retired, a system with only terminal editors therefore needs a
terminal emulator plus either a documented manual command or a "run in
terminal" option in Edit With / Open With. This is a design point for the
retirement plan, not a defect in the current code.

## Effect on the retirement question

- [REPORT.md](REPORT.md) lists 16 editor-area issues: 6 Critical (C-01 to
  C-06), 2 High (H-26, H-36), 5 Medium, 3 Low. H-35 (NULL main window in the
  `swfw` file chooser) is listed under Dialogs but only affects `swfw`.
  Retiring `swfw` removes these by deleting their code instead of fixing
  it.
- Retiring still needs: extend `FileDict::migrateRetiredHelpers` for saved
  `swfw` choices (note that `tests/theme-workflow-regression.cpp` currently
  asserts they are kept), the Write key-bindings tab, the `swfw` launcher,
  man page, desktop file (`MimeType=text/plain`), build rules and
  tests, and user-facing guidance that root windows need a default editor
  for root's own profile.
- Decision belongs to the project owner as part of the action plan; see
  REPORT.md section 8.

## Cleanup

The tester must remove `/etc/swordfish-root-test.txt` and
`/etc/swordfish-root-test.txt,` (root) and the fresh-install folder
(`sudo rm -rf` if root left root-owned files in it).
