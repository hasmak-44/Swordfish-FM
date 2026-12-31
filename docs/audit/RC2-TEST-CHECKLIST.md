# RC2 test-build checklist and known-unverified list

This file travels with the rc2 test build. It exists because of one lesson from the WP-10 H-41
correction: a green CI run proves a clean build and the local-path suites, and **nothing** about the
paths CI cannot reach. Testers cover routine work well; edge cases, non-routine errors and the paths
listed in Part 2 only come to light when someone works there deliberately.

**Silence is not safety.** If a tester does not meet a problem on a path listed in Part 2, that path is
still unverified, and it is recorded as such.

## Known open High issues in the build you are testing

Six High findings are **still open** in this build. They are pre-existing audit findings, not regressions from the
recent work, and the first three touch backup and restore:

| ID | Area | What it means |
|---|---|---|
| **H-19** | backup | a missing or incompletely read source can be published as a complete backup |
| **H-20** | backup | housekeeping exclusions applied inside installed scripts can lose files on restore |
| **H-21** | backup | Back Up Now prunes to a retention count that was never applied |

Those three are the **Preferences -> Backup** page ("Back Up Now", "Restore...", "Number of backups to keep:"),
which copies the settings folder (`portable-data/config/swordfish`, or `~/.config/swordfish` when installed) to the
backups folder and restores it back. "Back Up Now" can prune older recovery points to a count the spinner was never
set to, an incomplete snapshot can displace the last real one, and an installed script such as `scripts/xferc_report`
inside the settings folder is skipped by the working-file rule. The unrelated "Restore System Defaults...",
"Restore default key bindings..." and "Restore tabs on startup" controls are **not** affected.

**Treat Back Up Now and Restore as unreliable in this build** - keep your own copy of the settings folder before
testing that page, and do not rely on it for anything you cannot afford to lose. The other three:

| ID | Area | What it means |
|---|---|---|
| **H-38** | menu painting | an out-of-range stored scale can leave a zero divisor (crash class) |
| **H-39** | combo-box menus | a context menu can outlive its combo box (lifetime) |
| **H-46** | thumbnails view | the view leaks the FileItems it hides |

They are scheduled to be closed before the next local test build.


## Part 1 - please exercise these (the areas the shipping delta touched)

Work on copies for the bulk operations marked (!), not on originals.

**Tree and panels**
- Expand Tree and Collapse Tree on a normal folder, on a folder full of subfolders, and on a folder
  that contains links back to itself or to a parent (`ln -s . loop`, `ln -s .. up`). The expansion must
  return promptly and the window must stay responsive.
- Navigate the tree while a large folder is open; switch panes and tabs afterwards.
- Right-click the tree, the Places list, the Mounts list and the bookmarks several times in a row; open
  and dismiss the "Tree and Places Icon Size" submenu each time. Repeated use must not slow the window
  down or leave stray windows behind.
- Change the tree and Places icon size (16/24/32 px, and Ctrl+wheel zoom); rows must redraw with the
  correct icons, and a sidebar rebuild (add or remove a bookmark) must not show another row's icon.
- Hover over a folder row for half a second (this expands it), then navigate away or refresh before the
  timer fires; the application must not crash.

**File operations (! batch copies, moves, deletes and restores on copies)**
- Copy and move onto an existing file, onto a symlink, onto a folder, onto a special file (a FIFO or a
  device node), and into a folder that contains one of the sources.
- Copy or move a folder into itself or into a subfolder of itself; the operation must refuse with a message.
- Delete to trash and restore, including a restore onto an existing file.
- Copy to and from a mounted phone or camera (MTP) if you have one.
- Watch the overwrite dialog: leave it open a moment, then confirm overwrite.

**Archives (! work on copies)**
- Create an archive in each format offered; save it under a name with spaces and non-ASCII characters.
- Extract an archive with the built-in reader, and one with an external tool (tar, 7z, unrar).
- Extract into a read-only folder (must refuse with a message), extract onto an existing folder, and
  cancel an extraction in progress, then check the destination for leftovers.
- If an external tool is missing (temporarily rename `7z` or `unrar`), extraction must fall back or
  report it - not fail silently.

**Tabs, appearance and windows**
- Open several tabs, switch between them, close them, and restore a session.
- Switch directory and switch tabs while a copy is running in the background; the destination pane must
  refresh, and the tab bar and scrollbars must look right at narrow widths.
- Apply every bundled theme, then return to your own; the window must repaint completely.
- Change font sizes and toolbar sizes; nothing should overlap or clip.

**Network, devices, settings and startup**
- Browse a shared folder (SMB), a network media server (DLNA) and a GVfs-mounted share; open files from
  them and copy a small file to a local folder.
- Mount, unmount and re-mount a USB drive; disconnect one while its folder is open.
- If keyring or saved credentials are in use, open the share again and confirm it does not prompt again
  and does not hang.
- Change settings, close and start again; the settings must persist.
- Open Preferences, change a theme property, save, cancel, and Escape out of a modified dialog.
- Start the portable bundle on a machine with no profile yet (the browser-style welcome flow).

## Part 2 - known-unverified: what this build does NOT cover

These paths are **not** verified by this build's tests or by the audit so far. They are either
unreachable in CI or impossible to fabricate here. Treat them as untested.

| Area | Why it is unverified |
|---|---|
| Filesystems that report inode 0 (or no device) for every directory, as some FUSE and network mounts do | No such filesystem here. The tree walk's identity rule was written for exactly this case, but no fixture exercises it |
| MTP/camera transfers and every `smb://`/`dlna://` server listing | Needs real hardware or a live server. CI uses a fake backend for the panel, and the folders tree holds filesystem paths only |
| The archive extraction staging-folder cleanup path (a successful extraction whose temporary folder cannot be removed) | No unprivileged fixture can make the staging folder unremovable; this path is verified by inspection only |
| Themes reached through a symlink | **Intended behaviour, decided by the project owner on 31 December 2026**: a theme file reached through a symlink is refused ("not a regular file"), consistently with the library-removal path's distrust of symlinked theme files. Set the theme by its real path. Please do not report this as a defect |
| Signals and process ownership (`SIGCHLD`, command windows) with unusual child processes | The owned-children suite covers the normal producers only |
| Password, keyring and credential handling with a locked or absent keyring | Needs a live session keyring |
| Filesystem error paths (full disk, quota exceeded, I/O error) | Needs a fault-injecting block device |
| A single row with more than 20,000 folders under it | The work budget stops the walk and reports it in the status bar; no fixture that large is kept |
| Anything reachable only from a second window, a session-restore edge case, or a second X screen | Not driven by the suite |

One known test limitation, not a product defect: `tests/folder-expansion-regression.sh` fails a case
when a *single* UI event takes longer than 150 ms. On a busy machine a clean tree can trip it (observed
once at 170 ms while the machine was also running other work; the suite passes 67/67 when run alone).
**Owner decision, 31 December 2026: this budget stays** - it is the only automated guarantee that no
single GUI event blocks longer than 150 ms, and CI has never tripped it. If you run the suites yourself,
run them on an otherwise idle machine and re-run a failure there before reporting it.

## Part 3 - how to report

Write down what you did, what you expected, what happened instead, and whether the application stayed
responsive. For a crash or a hang, keep the terminal output if you started Swordfish FM from one, and
say whether the machine ran out of memory. The application log records errors with a category and the
path involved (`APP_LOG_FILE_OPERATIONS`, `APP_LOG_ERRORS`), which is usually enough to reproduce.

Report a problem even when you are unsure whether it is new: it is cheaper for the maintainer to check
than for you to guess.
