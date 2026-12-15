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
| 8 | **Edit With…** → **Custom command...** → `x-terminal-emulator -e nano` | The selected file opened in nano. No save or subsequent ownership check was reported for nano. |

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
  with each of the four graphical editors from the RC1 root window. **Edit** used the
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

In an existing terminal, run `nano "my file.txt"`; Ctrl+O, Enter saves and
Ctrl+X exits. This worked in a Codespace pseudo-terminal. Having nano installed
does not automatically make it a desktop editor. The installed nano package
here supplied no `.desktop` file. These Codespace checks were separate from
the owner's RC1 tests.

| Path | RC1 behaviour |
|---|---|
| File panel **Edit** (F4), no saved edit command for the extension | `xf_editFiles` first runs `xdg-mime query filetype`, even before reading the text editor preference. Without `xdg-mime`, Swordfish reports "Unable to determine file type" and opens **Edit With** after dismissal. It never reaches `swordfish-open` (`src/Execution.cpp:437-455`, `src/xfeutils.cpp:2827-2840`, `src/FilePanel.cpp:5602-5606`). |
| **Edit** using `swordfish-open` | `xf_prepareAssociation` requires `xdg-mime` to return a file type and a default `.desktop` ID before launching the wrapper. A successful query without a usable default triggers the "No application is configured" dialog, not the missing-tool error (`src/Execution.cpp:47-65,467-486`, `src/xfeutils.cpp:2842-2885`). |
| `swordfish-open` invoked directly | The wrapper prefers `xdg-open` and uses `gio open` if `xdg-open` is absent (`swordfish-open:38-53`). This fallback does **not** replace Swordfish's earlier `xdg-mime` checks. |
| **Edit With** > **Custom command...** | Swordfish appends the quoted filename and runs the command without allocating a terminal (`src/FilePanel.cpp:6834-6890`, `src/startupnotification.cpp:42-80`). A direct command saved for the extension skips the initial MIME query on subsequent **Edit** requests. |

**Observed in Xvfb, 15 December 2026:** GIO reported `vim.desktop` as the
`text/plain` default. With no `xdg-mime`, F4 on a `.txt` file produced the
file-type error and then **Edit With**. Entering just `nano` there produced
"Application error"; the log recorded exit 1, `Standard input is not a
terminal`. Running `swordfish-open` separately reached GIO, which exited 2
with "Unable to find terminal required for application".

**Standalone opener checks only:** with `vim.desktop` (`Terminal=true`),
stand-in terminals recorded `xterm -e vim FILE` from GIO and
`x-terminal-emulator -e /usr/bin/vim FILE` from generic `xdg-open`.
These checks did not open Vim for editing. Swordfish filters `Terminal=true`
entries out of the application picker (`src/HistInputDialog.cpp:248,730`).

For the retirement, retain the manual command tested in case 8:
`x-terminal-emulator -e nano`. It requires nano and a compatible terminal
emulator; it does not depend on nano being the desktop default. Swordfish
does not use its internal `st` terminal for Edit (`src/MessageBox.cpp:483`,
`src/XFileExplorer.cpp:6613`).

## Effect of the retirement

- [REPORT.md](REPORT.md) lists 16 editor-area issues: 6 Critical (C-01 to
  C-06), 2 High (H-26, H-36), 5 Medium, 3 Low. H-35 (NULL main window in the
  `swfw` file chooser) is listed under Dialogs but only affects `swfw`.
  Retiring `swfw` removes these by deleting their code instead of fixing it.
- The approved change migrates saved `swfw` and `xfw` associations to
  `swordfish-open`, removes the editor-only keybindings UI, launcher, man
  page, desktop entry and icons, and removes the editor sources from the
  build. Validation passed: clean native build, theme-workflow migration
  regression, custom-actions UI regression, 10 portable-launcher tests,
  staged install without retired artifacts, and source-distribution
  generation without editor sources or icons.
- The migration covers Swordfish's own saved associations. It does not
  rewrite the desktop environment's `text/plain` default; if `swfw.desktop`
  was explicitly selected there, the user may need to select an installed
  editor after upgrading.
- The project owner approved retiring `swfw`; see REPORT.md section 8.

## Cleanup

The tester must remove `/etc/swordfish-root-test.txt` and
`/etc/swordfish-root-test.txt,` (root) and the fresh-install folder
(`sudo rm -rf` if root left root-owned files in it).
