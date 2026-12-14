# S5: Main window

Baseline: `69b03c20`. Locations below are in `src/XFileExplorer.cpp` unless another
file is named. Scope: `XFileExplorer.cpp/.h`, `DirHistBox.cpp/.h`,
`BookmarkDialog.cpp/.h`. These are findings, not fixes. Evidence is from the
frozen source; the only probe was a tiny FOX program confirming
`FXPath::name("/")` returns an empty string.

**Final count:** 28 findings: 0 Critical, 1 High, 9 Medium and 18 Low.
The only High finding (S5-001) was checked by an independent rubber-duck
reviewer and retained its rating. The runtime did not expose the reviewer's
model identifier. Other findings are static auditor assessments, not GUI
reproductions.

### S5-001 — Run dialog history copy overflows a 256-byte global row

- **Severity**: High
- **Category**: Stability
- **Location**: `src/XFileExplorer.cpp:6457`, 6461 (`onCmdRun`); `RunHistory` at line 67
- **Evidence**: `RunHistory` is `char[RUN_HIST_SIZE][MAX_COMMAND_SIZE]` with `MAX_COMMAND_SIZE` 256 (`src/xfedefs.h:85`). `xf_strlcpy(RunHistory[0], command.text(), command.length() + 1)` passes the *source* length as the capacity, so the copy is never truncated. The command comes from the Run dialog text field, which has no length limit (`HistInputDialog.cpp` sets none). The shifting loop at 6461 uses the same pattern for history items.
- **Impact**: Pasting or typing a command of 256 or more characters into Execute Command (Ctrl-R) and accepting it writes past the row into the next history rows and, for the last row, adjacent globals. Memory corruption from ordinary user input.
- **Suggested fix**: Pass `sizeof(RunHistory[0])` as the capacity, or hold history in `std::vector<FXString>`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable) as High. `xf_strlcpy` trusts the size argument and the Run dialog imposes no length limit.
- **Related**: S5-002, S4-014

### S5-002 — Registry history load uses the source length as the capacity

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/XFileExplorer.cpp:3687`, 3712, 3737, 3762, 3787, 3812, 3837, 3862 (`create`)
- **Evidence**: Eight copy-pasted blocks call `xf_strlcpy(XxxHistory[i], histent.text(), histent.length() + 1)`. Row sizes are `MAX_COMMAND_SIZE`, `MAX_PATTERN_SIZE` (128), `MAX_FIND_SIZE`, `MAX_SERVER_SIZE`, and so on, so any registry entry longer than its row overflows it. An empty entry also ends the load, silently dropping later entries.
- **Impact**: A hand-edited, corrupted or merged `xferc` (also reachable once S5-001 stores a long command, because history is saved back) crashes or corrupts memory at startup.
- **Suggested fix**: Use the row size as the capacity; collapse the eight blocks into one table-driven helper.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-001, S5-013

### S5-003 — Startup crashes when a shown toolbar is missing from every dock list

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:1155`–1262 (constructor)
- **Evidence**: Toolbars are created only while walking the `top_toolbars`, `bottom_toolbars`, `left_toolbars` and `right_toolbars` registry lists. Afterwards the code calls `generaltoolbar->handle(...)` and the equivalents for tools, panel, address and tab toolbars without a null check. The members are `NULL` by default (`XFileExplorer.h:108-112`).
- **Impact**: A hand-edited or inconsistent `xferc` that marks a toolbar shown but lists it in no dock makes the constructor dereference NULL and the app cannot start. This is the S0 "possible null-object call" lead; the `MainToolBar::onCommand` instance at line 416 is a false positive, as `ButtonTarget` is always set.
- **Suggested fix**: Create any missing shown toolbar in a default dock after the list walk, or null-check each pointer.
- **Effort**: S
- **Confidence**: Medium (static; no corrupted config was run)
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-004

### S5-004 — Duplicate dock-list entries create a second toolbar and leak the first

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:1060`–1250
- **Evidence**: Each list entry such as `0;0` runs `new MainToolBar(...)` and assigns the same member pointer. A repeated entry, or a hidden toolbar that is also listed, replaces the pointer and leaves the earlier toolbar in the dock with no owner.
- **Impact**: Two copies of a toolbar are shown; only one tracks hide/show and saved position.
- **Suggested fix**: Skip an entry whose toolbar was already created and log it.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-003

### S5-005 — Toolbar galley save logic is inconsistent between docks

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:3080`–3180 (`saveConfig`)
- **Evidence**: The top and left branches test `j > 1` where the bottom and right branches use the equivalent of `j > 0`, so a toolbar at index 1 is never saved as `DOCK_NEXT`. Positions come from `round(y / h)` and `round(x / w)`; a zero height or width yields inf/NaN cast to `int`, which is undefined behaviour. Floating toolbars save shell-relative x and y.
- **Impact**: Toolbars drift between rows after a restart, and a toolbar not yet laid out at save time can write garbage positions.
- **Suggested fix**: Share one save helper for all four docks, guard zero sizes, and use `j > 0` consistently.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-003

### S5-006 — Back/Forward history menus use the de-duplicated index on the raw history

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:4770` (`onCmdDirBackHist`), 4900 (`onCmdDirForwardHist`); `src/DirHistBox.cpp` (`box` returns `list->getCurrentItem()`)
- **Evidence**: The dropdown list is de-duplicated before it is shown, but the chosen position is compared with the raw `num - 1` and passed to `backhistGetItemAtPos(pos + 1)` and `RemoveAllItemsBefore`. With repeated directories in the history the chosen row does not match the raw index.
- **Impact**: Picking an entry in the history dropdown can jump to a different directory and drop the wrong span of back/forward history.
- **Suggested fix**: Keep a parallel vector mapping each visible row to its raw history position.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-018

### S5-007 — startAutomounter blocks the GUI thread for up to 10 seconds

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/XFileExplorer.cpp:4100`–4160 (`startAutomounter`)
- **Evidence**: The startup chore runs `xf_hostcommandoutput("timeout -k 2 10 udisksctl status")`, `xf_getcommandoutput(pgrep ...)`, `system("killall ...")` and `system("swf-automount &")` synchronously. `killall` and `swf-automount` are looked up through `PATH`, and a user name is built into a shell string. If the check fails while an automounter is already running, it is left running.
- **Impact**: A slow or absent udisks daemon freezes the main window for up to 10 s after it appears.
- **Suggested fix**: Run the probe on a worker or with `fork/exec` and a short timeout; avoid shell strings.
- **Effort**: M
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S0 lead (automount)

### S5-008 — `~XFileExplorer` never runs and would double-delete if it did

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/XFileExplorer.cpp:4313` (destructor); `src/main.cpp:723`–725
- **Evidence**: `main` returns after `application->run()` without deleting the window, so the destructor and `xf_destroyTransferManager(transfers)` are never reached. If it were reached it deletes `menubar` and then `filemenutitle`, `editmenutitle` and the other titles, which are children of `menubar`, and deletes toolbars and panels before their parents.
- **Impact**: No effect today; a future clean shutdown would crash. `onQuit` does not consult the transfer manager, so whether quitting during a running transfer is intended is unconfirmed.
- **Suggested fix**: Reduce the destructor to owned non-child objects, or delete it and document that shutdown is by `exit`.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-009 — SIGCHLD harvest reaps with `waitpid(-1)`

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/XFileExplorer.cpp:4568` (`onSigHarvest`); similar at `src/WriteWindow.cpp:1584`
- **Evidence**: `waitpid(-1, &status, WNOHANG)` reaps any child. Other code waits for specific children, for example `src/File.cpp:743` (`waitpid(child, &status, 0)`) and `src/CustomActions.cpp:1558`.
- **Impact**: If the harvester reaps a child that a worker is waiting on, that waiter sees `ECHILD` and may report the operation as failed or lose its exit status.
- **Suggested fix**: Reap only children the main window launched, or have waiters tolerate `ECHILD`.
- **Effort**: M
- **Confidence**: Medium (race not reproduced)
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S2

### S5-010 — Run command changes the process working directory and can leave it changed

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:6340`–6480 (`onCmdRun`)
- **Evidence**: `chdir` into the panel directory happens before the dialog. The failure return after `system(...)` (about line 6420) skips the `chdir(startlocation)` restore at the end. The history update runs even when the command is the single space default.
- **Impact**: After one failed launch the whole process keeps the wrong cwd, which affects relative paths used elsewhere.
- **Suggested fix**: Restore the directory with a scope guard; skip history for empty commands.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-001

### S5-011 — Root launcher leaves the wait cursor unbalanced

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:6560`–6700 (`onCmdSu`)
- **Evidence**: `beginWaitCursor` runs on entry. The `chdir(currdir)` failure return and the `chdir(startlocation)` failure path never call `endWaitCursor`; the latter calls `beginWaitCursor` again. A root mode that is neither pkexec, sudo nor su ("Should not happen") launches `st` with an empty command. The font family is embedded in single quotes without escaping.
- **Impact**: The cursor stays busy after those failures.
- **Suggested fix**: Use a wait-cursor scope guard; reject unknown `root_auth`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-010

### S5-012 — openFiles reports "Command not found" when none of the URIs is a file

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:7324` (`openFiles`)
- **Evidence**: `same` starts true and `samecmd` empty. If no URI passes `xf_isfile` (directories, missing paths), the first branch runs `xf_existcommand("")` and shows an error with an empty or stale command name. The association `switch` is duplicated twice, and `progs[cmd]` inserts into the map on lookup.
- **Impact**: Launching with only folder arguments pops a spurious error.
- **Suggested fix**: Return early when no file was collected; factor the switch into one helper.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-013 — History save de-duplication is a substring test and misses element 0

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:3250`–3360 (`saveConfig`)
- **Evidence**: `(i == 1 && contains(h + ":")) || (i != 1 && contains(":" + h + ":"))` checks substrings of a joined string. It never compares element 0 for `i >= 2` and drops an entry that is merely a suffix of another. Entries containing `:` are split again on load. Eight copy-pasted save blocks repeat it.
- **Impact**: Some history entries vanish or duplicate across sessions.
- **Suggested fix**: De-duplicate with a set of whole entries; escape or reject `:`.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-002

### S5-014 — Late config bootstrap in `create()` is stale and fragile

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/XFileExplorer.cpp:3880`–3960 (`create`)
- **Evidence**: After all settings were consumed, `create()` copies the global `swordfishrc` and reads/writes the registry again. It calls `exit(EXIT_FAILURE)` from inside the GUI, ignores `FXFile::copy` results, toggles the umask, and contains typo'd strings (`"Can.t create..."`) and `/opt/local` paths. `main.cpp` already reads settings at startup.
- **Impact**: Dead or misleading code that can abort the app on a failed copy.
- **Suggested fix**: Confirm it is vestigial and remove it, or move it before settings are read.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-015 — onKeyPress: Shift-Tab branch is shadowed and the comment disagrees with the code

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:4359` (`onKeyPress`)
- **Evidence**: The first `KEY_Tab` branch also matches Shift-Tab (`KEY_Tab` with `SHIFTMASK`), so the reverse-direction branch is reachable only through `KEY_ISO_Left_Tab`. A comment says "Ctrl-Shift-F10" while the code tests Shift-F10. The context-menu popup always targets `lpanel->getCurrent()`. Cognitive complexity is 89.
- **Impact**: Shift-Tab may move forward on keyboards that send `KEY_Tab` with Shift; the popup may open on the wrong panel.
- **Suggested fix**: Test `SHIFTMASK` in the first branch; fix the comment; route the popup to the active panel.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-016 — onNetworkUnmounted waits up to 3 s on the GUI thread

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/XFileExplorer.cpp` (`onNetworkUnmounted`)
- **Evidence**: It calls `FileList::stopFolderScans(3000)` synchronously.
- **Impact**: A stuck scan freezes the window for the full timeout on unmount.
- **Suggested fix**: Cancel scans without blocking, then finish on a callback.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S3

### S5-017 — "Keep Running" stops portable-settings conflict watching

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp` (`handlePortableSettingsConflict`)
- **Evidence**: Choosing "Keep Running" removes the `ID_PORTABLE_SETTINGS_CHECK` timeout and never adds it back.
- **Impact**: A later conflicting change from another instance is no longer noticed in that session.
- **Suggested fix**: Re-arm the timeout after the dialog.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-018 — Back/Forward commands do not check for a missing history item

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp` (`onCmdDirBack`, `onCmdDirForward`)
- **Evidence**: A NULL history item yields an empty path passed to `setDirectory("")`. Back calls `setDirectory(pathname, false)` and Forward calls it with `true` without an explanation. The Update handlers disable the button when history is empty, which limits the exposure to keyboard accelerators.
- **Impact**: Rare empty-path navigation; inconsistent focus behaviour.
- **Suggested fix**: Return when the item is NULL; unify the second argument.
- **Effort**: S
- **Confidence**: Low
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-006

### S5-019 — `onUpdTrashSize` is never called

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/XFileExplorer.cpp:874`–875, 7112
- **Evidence**: Both `onUpdEmptyTrash` and `onUpdTrashSize` are mapped to `SEL_UPDATE, ID_EMPTY_TRASH`. FOX takes the first matching entry, so the second is dead; `ID_TRASH_SIZE` (menu item at line 2426) has no update entry. Likewise `onCmdNewTab` (line 5261) has no map entry and is unreachable (confirmed orphan; the File menu targets `FilePanel::ID_NEW_TAB`).
- **Impact**: The Trash Size item is never disabled with the trash option; dead code remains.
- **Suggested fix**: Map `onUpdTrashSize` to `ID_TRASH_SIZE`; delete `onCmdNewTab`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S0 lead (`onCmdNewTab` orphan)

### S5-020 — Removing a tab group leaves its layout section in the registry

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/XFileExplorer.cpp:7870` (`removeTabGroup`), 7770 (`onCmdAddTabGroup`)
- **Evidence**: `onCmdAddTabGroup` writes `TAB GROUP <id>`, `TAB GROUP <id> LEFT` and `TAB GROUP <id> RIGHT`. `removeTabGroup` deletes only the LEFT and RIGHT sections. Rename does not check for duplicate names.
- **Impact**: Orphan `[TAB GROUP <id>]` sections accumulate in `xferc`.
- **Suggested fix**: Delete the layout section too; reject duplicate names on rename.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-021 — saveConfig re-reads bookmarks from disk and stops at the first gap

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/XFileExplorer.cpp:3391`–3410 (`saveConfig`)
- **Evidence**: If the on-disk registry has `bookmark0`, the in-memory `BOOKMARKS` section is deleted and rewritten from disk, stopping at the first empty entry. Bookmark edits in `Places.cpp` write to disk immediately, so the merge is normally a no-op; with two instances the last writer wins and entries after a gap are dropped.
- **Impact**: Rare bookmark loss with several running instances.
- **Suggested fix**: Do not re-read the section, or merge by name.
- **Effort**: S
- **Confidence**: Low
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-022

### S5-022 — Bookmark add accepts names and icon paths containing `;`

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:5027` (`onCmdAddBookmark`); `src/Places.cpp:1841` (`appendBookmark`); `src/BookmarkDialog.cpp`
- **Evidence**: A bookmark record is `name;path;icon`, split on `;` (`Places.h:290`). The rename path rejects `;` (`Places.cpp:1771`, 1777) but `appendBookmark` does not. The default name is `FXPath::name(dirpathname)`, so bookmarking a folder whose name contains `;` stores a corrupt record. Bookmarking `/` gives an empty name (probe: `FXPath::name("/")` is empty) and `appendBookmark` returns 0 without a message, so `onCmdAddBookmark` returns silently.
- **Impact**: A corrupt bookmark with the wrong name, path or icon; bookmarking the root does nothing visible.
- **Suggested fix**: Validate `;` in `appendBookmark`; use a fallback name for `/`; show an error.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-021

### S5-023 — BookmarkDialog icon browse passes the file as the directory and leaks icons

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/BookmarkDialog.cpp:176`–180 (`onCmdBrowseIcon`), 109–119 (`execute`)
- **Evidence**: After choosing a file, `xf_loadiconfile(getApp(), path, iconinp->getText(), ...)` passes the full file path as `iconpath` and the same path as `iconname`. The function searches `iconpath` as a directory (`FXPath::search(loadpath, iconname)`), which fails for a file, so the preview becomes NULL. `execute` handles the same job correctly with `FXPath::directory` and `FXPath::name`. Every load allocates an icon that is never deleted. The `showThumbnails` restore is skipped by the early `return 0`.
- **Impact**: The dialog's icon button goes blank after browsing; small leak per use.
- **Suggested fix**: Reuse the `execute` loading code; delete the previous icon.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-022

### S5-024 — Help window creates a new font on every open

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/XFileExplorer.cpp:5505` (`onCmdHelp`)
- **Evidence**: Each call does `new FXFont(...)` and `helpwindow->setFont(font)` and never deletes the previous font.
- **Impact**: One font object leaked per Help open.
- **Suggested fix**: Create the font once or delete the old one.
- **Effort**: S
- **Confidence**: High
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-025 — Update handlers mutate layout, menu titles and panel state

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/XFileExplorer.cpp:6128` (`onUpdShowPanels`), 7040 (`onUpdEmptyTrash`), 7130 (`onUpdFileMan`)
- **Evidence**: `onUpdShowPanels` rewrites the panel percentages, shows or hides menu titles and sets the active panel on each idle update. `onUpdEmptyTrash` resets `helpmenutitle` text twice per call to force a redraw. `onUpdFileMan` hides the tab toolbar and toggles tab bars. `copynamesmc->setText(_("Copy &Path"))` is set to the same string in three branches.
- **Impact**: Repeated side effects on every update make behaviour hard to reason about and cause needless relayout.
- **Suggested fix**: Move state changes into the command handlers and keep updates pure.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: none

### S5-026 — Repeated code to collapse (sort functions, toolbars, history)

- **Severity**: Medium
- **Category**: Simplify
- **Location**: `src/XFileExplorer.cpp:1060`–1250 (toolbars), 1381–1690 (sort chains, three copies), 2623–3050 (sort chains in `saveConfig`, two copies), 3250–3360 and 3660–3870 (history)
- **Evidence**: Sort function name-to-pointer if-chains appear five times; clang-tidy `bugprone-branch-clone` flags 1381, 1404 and 1575. Toolbar creation is about 200 near-identical lines. History save/load is eight copies each.
- **Impact**: Copy-paste differences produced S5-002, S5-005 and S5-013.
- **Suggested fix**: A table of `{name, function}` pairs and one helper per area.
- **Effort**: M
- **Confidence**: High
- **Verification**: Not needed (maintainability)
- **Related**: S3 sort findings

### S5-027 — Dead code and stale comments in the main window

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/XFileExplorer.cpp:1`–2, 58, 1805, 1840, 1912–1936, 5099; `src/DirHistBox.h:4`–6; `src/DirHistBox.cpp:34`, 93; `src/BookmarkDialog.cpp:134`
- **Evidence**: Duplicate `#include "config.h"`; an empty "Address bar length" comment; unconditional `tabtoolbar->hide()` that makes `tab_shown` meaningless; a misplaced "Shift + cut key binding" comment; dead `btn` stores (S0 lead); both branches of `onUpdBookmarksMenu` call `enable()`. `DirHistBox.h` includes itself under its own guard, and the `const char** choices` constructor and `box` overload have no callers (whole-tree grep: only the `FXString` overload is used at `XFileExplorer.cpp:4839`, 4945 and `FileDialog.cpp:891`, 986). `BookmarkDialog::onCmdAccept` only forwards and returns 1 where the base returns 1, and its key handler's `return 0` is unreachable.
- **Impact**: Noise only.
- **Suggested fix**: Delete.
- **Effort**: S
- **Confidence**: High
- **Verification**: Not needed
- **Related**: S0 leads

### S5-028 — Script menu and tab-group menu rough edges

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:7580` (`readScriptDir`), 7720 (`rebuildTabGroupsMenu`)
- **Evidence**: `readScriptDir` indexes `dir[dir.length() - 1]` for an empty `dir` (out of range). Script names are used as menu labels without escaping `&`, so a name such as `a&b` loses a character to an accelerator, and symlinked directories that loop are followed until `ELOOP`. The submenu owner is `this` rather than the `owner` argument. The Scripts menu's "Go to Script Folder" and `MenuPane::popup` use `getLeftPanel()->getCurrent()` rather than the active panel. `connect_to_server` and Mount/Unmount menu items show accelerator text but have no `addAccel`, and work only while the toolbar button exists.
- **Impact**: Cosmetic or rare navigation errors.
- **Suggested fix**: Guard empty input; escape `&`; use the active panel.
- **Effort**: S
- **Confidence**: Low
- **Verification**: Static review by the auditor; not independently re-reviewed (not High/Critical)
- **Related**: S5-019
