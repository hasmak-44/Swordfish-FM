# S4: FilePanel

Baseline: `69b03c20`. Locations below are in `src/FilePanel.cpp` unless another
file is named. These are findings, not fixes. Evidence is from the frozen source
except for the explicitly labelled command probe.

**Final count:** 35 findings: 2 Critical, 11 High, 18 Medium and 4 Low.
An independent rubber-duck reviewer checked all 16 initially High/Critical
findings against the frozen code: 12 retained their rating, four were
downgraded, none were disputed. The runtime did not expose the reviewer's
model identifier. “Confirmed” below means verified by that static second
review, not reproduced in the GUI.

### S4-001 — Network login puts the password in a process argument

- **Severity**: High
- **Category**: Security
- **Location**: `src/FilePanel.cpp:1011`, 1030 (`resolveNetworkPath`), `src/FilePanel.cpp:752` (`networkRun`)
- **Evidence**: The password is quoted into a shell command string both for mounting and for saving it in the keyring. `xf_getcommandoutput` executes that string with `popen` (`src/xfeutils.cpp:3115`). Quoting preserves the password as data for the shell; it does not keep it out of the shell's argument list.
- **Impact**: Process observers with permission to see those arguments can see the password during a connection attempt. No credentials were collected or tested.
- **Suggested fix**: Start the helper with argument vectors and feed the secret through a private stdin pipe, or use the GIO/keyring APIs directly.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). The exposure is in the command arguments, not the mount URI or the logged URI.
- **Related**: S13 (Connect to Server)

### S4-002 — Panel destruction deletes non-owning links and an already-owned child

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/FilePanel.cpp:1333` (`~FilePanel`)
- **Evidence**: `current` can be `this` (1369); `next` is the other pane, wired in both directions (`src/XFileExplorer.cpp:1372`). The destructor deletes both after deleting `list`. It also deletes `statusbar` before `closefilter`, a child of a frame under that bar. The main window itself deletes both panels.
- **Impact**: Explicit teardown of an initialized panel can recursively destroy the same panel or destroy already-freed widgets. This does not establish a crash on ordinary Quit: `src/main.cpp:723` returns from the event loop without explicitly deleting the main window.
- **Suggested fix**: Treat active/peer links as borrowed; let FOX destroy descendant widgets and explicitly release only separately owned objects.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier unavailable). Explicit destruction is unsafe, but normal process exit does not destroy the panels.
- **Related**: `src/XFileExplorer.cpp:4341`; S5 teardown review

### S4-003 — Requesting one clipboard format changes what other formats return

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/FilePanel.cpp:1501` (`onClipboardRequest`)
- **Evidence**: The GNOME branch prepends the operation to the shared `clipboard` in place; the URI-list branch at 1560 sends that same string unchanged. Detection searches for a substring anywhere, not a header line. The KDE flag branch supplies data but falls through to the unhandled return.
- **Impact**: A clipboard manager requesting several formats can receive a non-URI `copy`/`cut` line as part of the standard URI list. A URI line ending in `copy` or `cut` can also be mistaken for an existing header when followed by another URI.
- **Suggested fix**: Store paths and operation separately; serialize into a local buffer for each requested format and return handled after setting the data.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 cppcheck 1521/1551; `src/DirPanel.cpp:3608` (S6)

### S4-004 — Paste without an operation header inherits the previous operation

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:1812` (`onCmdPaste`)
- **Evidence**: The documented fallback for a headerless GNOME list collects the first path but does not set a default operation. The switch at 1831 uses global `clipboard_type`: a previous Cut selects Move; a non-transfer type leaves the incoming Paste selector unchanged and redispatches it.
- **Impact**: A path list can move files when a copy was intended, or re-enter Paste rather than dispatch a transfer. Normal well-formed GNOME lists supply an explicit operation.
- **Suggested fix**: Parse into a fresh local result, reject missing/invalid operation headers or explicitly default to Copy; dispatch only a validated Copy or Move.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). S4-003 means Swordfish can itself produce a headerless list. The stale Cut/Copy case is reachable across windows; the Copy Path recursion case is normally blocked by Paste's update handler.
- **Related**: S4-003; `src/xfedefs.h:8`; tree-panel counterpart in S6

### S4-005 — Single click does not implement archive-folder activation

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/FilePanel.cpp:2526` (`onCmdItemClicked`), `src/FilePanel.cpp:2299` (`onCmdItemDoubleClicked`)
- **Evidence**: Double click accepts `isItemArchive`, exempts virtual folders from filesystem access checks, and calls `openablePath` for members. Single click tests only `isItemDirectory`, applies the real-filesystem access check, and sends file paths directly to associations.
- **Impact**: Depending on click mode, the same archive can open externally instead of as a folder, a member folder can be refused, or a viewer can receive a virtual path rather than an extracted copy.
- **Suggested fix**: Share item activation after the click-mode and hit-test decisions. Keep virtual-directory navigation and read-only member opening in one implementation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `PROJECT-HISTORY.md` §3.161

### S4-006 — Download keeps row numbers across the destination dialog

- **Severity**: High
- **Category**: Stability
- **Location**: `src/FilePanel.cpp:3173` (`onCmdMediaDownload`)
- **Evidence**: Selected media rows are saved as integers. After the modal dialog, 3206–3210 resolves names and stream addresses against the then-current list. File-list accessors terminate on an out-of-range index (`src/FileList.cpp:6673`, 6691).
- **Impact**: If the media listing changes while choosing a destination, a different file can be queued or an invalidated row can terminate the application. This is conditional on a list change, not a claim that every download refreshes it.
- **Suggested fix**: Snapshot stable media path/name pairs before the dialog. Resolve each stored path's stream address on acceptance, skipping explicitly if no longer available.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). A remote-list completion (`src/FileList.cpp:5818`) can rebuild rows while the dialog is open.
- **Related**: S13 remote-list lifecycle

### S4-007 — Paste chooses the focused row instead of the selected destination

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:3846` (`onCmdFileMan`)
- **Evidence**: When exactly one row is selected, Paste inspects `getCurrentItem()` instead of retrieving the selected index. It does not check whether that row is selected. Other commands (e.g. `onCmdOpenNewTab`, 2728) distinguish these states.
- **Impact**: When keyboard focus and selection differ, a copy or cut can be pasted into an unselected folder, or into the panel directory rather than the selected folder.
- **Suggested fix**: Use `getNumSelectedItems(&index)` and use the selected directory only if it is an eligible destination.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier unavailable). Focus and selection must differ, and the default destination-confirmation dialog lets the user correct the target. An invalid-index exit was not established.
- **Related**: `src/FileList.h:660`

### S4-008 — Inline rename reconstructs the wrong source for a drive Trash row

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:4724` (`onCmdInlineRename`)
- **Evidence**: The home Trash view also enumerates drive trashes (`src/FileList.cpp:8010`); `getItemPathname` returns the stored physical path for those rows (6700). Rename instead joins the displayed name to the panel directory, except for search results. The editor retains the row label, not the physical path (`src/IconList.cpp:5413`).
- **Impact**: Renaming a drive item from the combined Trash fails if there is no corresponding home entry; if both have the same basename the home entry can be renamed instead.
- **Suggested fix**: Bind the edit to the stored source path at edit start, revalidate that identity before commit, and define the Trash rename policy in S4-023.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). The combined listing retains the correct physical path but inline rename does not use it.
- **Related**: S4-023; distinct from the tab-delimited name issue S3-006

### S4-009 — A search result can be redirected to a file that was not renamed

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:4761` (`onCmdInlineRename`)
- **Evidence**: The panel treats the integer result of `File::rename` as boolean and publishes the requested `target` to the search list. `File::rename` returns `-1` for errors, true for Skip, and can succeed under a different, numbered destination (`src/File.cpp:2204`, 2234, 2269; `resolveConflict` at 971).
- **Impact**: After a failed, skipped or auto-numbered rename, the search row can point to an existing unrelated file. Subsequent actions use the replacement `searchPath`, not the original file.
- **Suggested fix**: Return an explicit outcome including the actual destination. Retarget the row only after a completed rename; preserve it on skip, cancel or error.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). Error, Skip and numbered rename can misdirect the row; Cancel returns zero and does not.
- **Related**: `src/FileList.cpp:6716`; S17

### S4-010 — Move to Trash proceeds even when restore metadata was not saved

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:5007`, `src/FilePanel.cpp:5036` (`onCmdFileTrash`)
- **Evidence**: Both write-protection branches ignore `xf_create_trashinfo` and then call `fmove`. The writer can return an error opening the sidecar and does not check its write or close result (`src/xfeutils.cpp:825`). Conversely, neither branch rolls back a successfully created sidecar if the move fails.
- **Impact**: An item can leave its original folder with no usable Restore information, or a failed move can leave orphan information. This is the ordinary Trash command, not just the drag fallback.
- **Suggested fix**: Reserve the name and persist a complete sidecar before moving. Abort on a metadata error; remove only the operation's sidecar if the payload did not move.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). An unreported write/close error can leave unusable metadata even when the subsequent same-filesystem move succeeds.
- **Related**: S3-013; compare the transfer worker's checked call at `src/Transfer.cpp:891`

### S4-011 — Restore passes its option as a byte count and changes the destination

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:5238` (`onCmdFileRestore`)
- **Evidence**: `fmove(pathname, origpathname, "", true)` passes `1` as `sourcesize`. `restore` is the **sixth** parameter and defaults to false (`src/File.h:264`). For an existing destination directory, `File::fmove` therefore appends the Trash basename instead of resolving a conflict at the original path (`src/File.cpp:2322`). The nonzero byte count also enables an unnecessary directory-size walk.
- **Impact**: Restoring a deleted folder after its original folder has been recreated can put it *inside* the recreated folder instead of restoring/merging at the promised location.
- **Suggested fix**: Supply the restore flag in the correct argument position; prefer a named restore entry point so a boolean cannot silently bind to a size.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). The default `restore=false` reaches the directory-appending branch.
- **Related**: `src/DirPanel.cpp:5114` has the same argument mismatch (S6); S17; manual, “Restore Selected Items”

### S4-012 — Cancelling Restore can leave periodic refresh disabled

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:5118`, `src/FilePanel.cpp:5181` (`onCmdFileRestore`)
- **Evidence**: The list's periodic refresh is turned off before confirmation. Cancelling the first dialog returns directly instead of reaching the re-enable at 5265.
- **Impact**: The pane can stop reflecting changes made elsewhere until a later path explicitly enables refresh again.
- **Suggested fix**: Confirm before suppressing refresh, or scope suppression to the operation and restore it on every exit.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/FileList.cpp:5781`, 5908

### S4-013 — New File does not create exclusively

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:6341` (`onCmdNewFile`)
- **Evidence**: After a separate existence check, creation uses a truncating open, not exclusive creation. Permissions are then changed by pathname after the file has been closed.
- **Impact**: A concurrent creator can win the name between check and open and have its file truncated by “New File”. The later permission change is not tied to the created file either.
- **Suggested fix**: Create atomically with `O_CREAT | O_EXCL` and mode `0666` filtered by the process umask; report `EEXIST` and avoid reopening/chmod by path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from Critical (rubber-duck; model identifier unavailable). Truncation requires a competing change in a narrow interval; High is consistent with S2-012. The atomic-create fix is still needed.
- **Related**: S2-012 (another check/publication race); S17

### S4-014 — History writes use input length as the destination capacity

- **Severity**: High
- **Category**: Stability
- **Location**: `src/FilePanel.cpp:6933` (`onCmdOpenWith`), `src/FilePanel.cpp:7010` (`onCmdItemFilter`)
- **Evidence**: The Open With history and folder filter copy text with `xf_strlcpy`, passing the source length plus one. The rows have fixed capacities independent of the supplied text (`src/XFileExplorer.cpp:70`, 74; `src/xfedefs.h:84`, 89). The entry-count limit on filters does not limit the length of an entry.
- **Impact**: A long command or filter can overwrite other history data or corrupt process memory. No overflow or exploit was exercised.
- **Suggested fix**: Bound each copy by the destination row size and handle overlength input explicitly, or store history as strings. Apply the same rule to history restoration in S5.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). The same mistake affects history shifting at 6936 and the S5 history-loading paths.
- **Related**: S1-011 (different caller/buffer); `src/XFileExplorer.cpp:3712`, 3737

### S4-015 — Single-stream compression ignores the chosen name and can remove the input

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:8005` (`onCmdAddToArch`); decompression counterparts at 8209, 8386 and 8490
- **Evidence**: Single-stream command branches pass input operands without specifying the requested output. gzip/bzip2/xz normally replace the input with a sibling. The extract path similarly passes the absolute compressed filename; setting the child working directory does not redirect that output. `File::archive`/`extract` and `ExtractProgress::run` do not supply a separate output stream.
- **Impact**: “Add to Archive” can remove the original and report success without creating the chosen output. “Extract Here” can remove its input archive. The selected destination for extraction, when this handler is invoked with one, is not honored by these tools. This is not a claim that zstd deletes input by default.
- **Suggested fix**: For a single stream, preserve the source, write to the explicitly selected destination through a temporary file, and publish on success. Reject multiple sources for a single-stream output or offer a tar container.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). One isolated gzip/gunzip command-semantics probe, not an end-to-end UI test: creation exited 0, replaced `sample` with `sample.gz` instead of creating `out/custom.gz`; extraction from `out` exited 0 and converted `sample.gz` back to `sample` beside it, not in `out`.
- **Related**: `src/ArchInputDialog.cpp:88`; `src/ExtractProgress.cpp:183`; S17

### S4-016 — Ordinary archive extraction can silently replace destination files

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:7868` (`extractArchiveFromDrop`), `src/FilePanel.cpp:8229`, 8406, 8510 (menu counterparts)
- **Evidence**: ZIP, 7z and RAR branches request unconditional overwrite or assume-yes behavior. GNU tar's normal extraction also replaces existing files by default. `File::extract` checks that the directory exists, then runs the command there without a per-file conflict decision. “Extract to Folder” explicitly accepts an already-existing output directory.
- **Impact**: A like-named file already in the destination can be replaced without a collision prompt or backup. This concerns ordinary archives and the external-command extraction path, not libarchive's separate member-copy workflow.
- **Suggested fix**: Extract to private staging, then use the existing file-conflict policy when publishing; at minimum use no-clobber behavior and report skipped collisions.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). Ordinary extraction can destroy existing destination data without a collision decision. The separate single-stream zstd branch also requests forced overwrite; this should not be generalized to every decompressor.
- **Related**: `src/File.cpp:2997`; `src/ExtractProgress.cpp:183`; S17

### S4-017 — Package removal trusts a filename rather than the package identity

- **Severity**: Critical
- **Category**: Security
- **Location**: `src/FilePanel.cpp:8622` (`onCmdPkgUninstall`)
- **Evidence**: The RPM branch takes text before the first hyphen; the Debian branch takes text before the first underscore. Neither queries the package metadata. Both concatenate the result into a shell command; `File::pkgUninstall` starts a `CommandWindow`, which invokes a shell (`src/File.cpp:3403`; `src/CommandWindow.cpp:266`). This handler does not itself elevate privileges.
- **Impact**: Legitimate hyphenated RPM names can target a different package. Shell interpretation of file-controlled text can execute unintended commands with the file manager's existing privileges, including in root mode.
- **Suggested fix**: Read and validate the package name from metadata, display the resolved identity for confirmation, and invoke the package manager with separate arguments rather than shell text.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). `CommandWindow::create` starts the command immediately (`src/CommandWindow.cpp:152`); there is no intervening confirmation of the resolved identity. Standard Debian filename conventions do not make a filename authoritative.
- **Related**: S17 root-mode review

### S4-018 — Closing a legacy archive mount can block the GUI for ten minutes

- **Severity**: High
- **Category**: Stability
- **Location**: `src/FilePanel.cpp:9217` (`onCmdArchiveClose`)
- **Evidence**: After a successful unmount, a loop checks the serving PID and sleeps for 100 ms up to 6,000 times inside the command handler. No FOX event processing occurs in the loop. The later return-to-start-directory result at 9224 is ignored.
- **Impact**: While a legacy archive saves, both panes and the rest of the window can become unresponsive. The acceptance of legacy mounts is intentional; the synchronous wait is not required for save verification.
- **Suggested fix**: Use a FOX timeout to poll completion with a deadline, preserve the verification step, and avoid changing the parent's working directory.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable). The polling loop runs synchronously on the GUI thread after unmount.
- **Related**: `PROJECT-HISTORY.md` §3.161; S0 dead-store lead at 9224

### S4-019 — Copy Path can leave Paste disabled after another app copies files

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/FilePanel.cpp:1472` (`onClipboardLost`), `src/FilePanel.cpp:10007` (`onUpdPaste`)
- **Evidence**: Copy Path sets global `clipboard_type` to `COPYNAME_CLIPBOARD`; losing clipboard ownership does not clear it. Even after reading valid external URI data, the update handler disables Paste when that global still says Copy Name.
- **Impact**: An external file copy can leave Paste greyed out until a Swordfish copy/cut resets the global.
- **Suggested fix**: Apply the internal text-only policy only while Swordfish owns that specific clipboard; use offered types/data for external owners.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-003; `src/DirPanel.cpp:6457`

### S4-020 — Status updates repeatedly walk and format the entire selection

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FilePanel.cpp:9518` (`onUpdStatus`)
- **Evidence**: After counting selection, the handler collects prefixes for sized selected directories and compares each selected path against those prefixes. With many unrelated selected directories this is quadratic. Running byte totals are formatted inside the loop, although only the final value is shown. Unselected listings also walk and format on updates.
- **Impact**: Large listings or large folder selections can repeatedly consume UI-thread time even if the selection did not change.
- **Suggested fix**: Cache aggregates by list/selection/size generation, format the total once, and use ancestor lookup rather than scanning every selected prefix.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 complexity lead; `src/FileList.h:645`

### S4-021 — An unmapped update handler is the only reader of `selmult`

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/FilePanel.cpp:10303` (`onUpdSelMult`), `src/FilePanel.h:58`
- **Evidence**: Whole-baseline `git grep` for `onUpdSelMult` and `selmult` found only the declaration, definition, initialization, status-handler assignments and the read in that definition. There is no map or direct caller; S0's link-time unused-section list independently names it.
- **Impact**: Status updates maintain state for an action that cannot run. The redundant `else if (num > 1)` reported by cppcheck is part of the same dead work.
- **Suggested fix**: Remove the handler, member and assignments together after confirming no new binding is intended.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 GC and cppcheck leads

### S4-022 — The filter shortcut splits one operation across two panes

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:6954` (`onCmdItemFilter`)
- **Evidence**: The main shortcut sends `ID_FILTER_CURRENT` to the left panel (`src/XFileExplorer.cpp:2487`). Only `setPattern` uses `current->list`; the initial pattern, `setFilterFolders`, refresh and focus use the receiver's `list`.
- **Impact**: With the right pane active, the dialog can start with the left pattern, change the left pane's folder-filter flag and return focus there, while applying the pattern on the right.
- **Suggested fix**: Resolve the intended panel once on entry; use its list for every part of the operation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-014 (separate filter-history storage issue)

### S4-023 — Renaming a top-level item in Trash loses its restore information

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:4761` (`onCmdInlineRename`), 3712 (`bulkRename`), 4340 (`onCmdFileMan`)
- **Evidence**: Renaming is allowed inside Trash. After a successful local rename, `File::rename` calls `xf_cleanuptrashinfo(source)`; for a direct Trash child whose old name has disappeared, that helper removes the old sidecar. Neither the core nor the panel moves that information to the new basename. Restore looks up the sidecar using the new basename.
- **Impact**: The renamed payload still exists in Trash but Restore can no longer determine its original path. This also applies when the panel correctly identifies a home Trash row.
- **Suggested fix**: Disallow renaming direct Trash entries unless the operation can rename the payload and preserve its sidecar together; do not treat an in-Trash rename as removal from Trash.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier unavailable). Renaming within Trash is deliberate and the payload can be moved out manually; the original restore path is nevertheless lost.
- **Related**: S4-008; `src/File.cpp:2272`; `src/xfeutils.cpp:3794`, 3853

### S4-024 — Trash status uses a frozen count and assumes a fixed column order

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:9742` (`onUpdStatus`, one selected row)
- **Evidence**: The panel saves `nbCols = nc` at construction. For Trash it assumes `nbCols + 2` and skips the first three fields as name/original path/deletion date. `FileList::setItemLabels` actually orders columns by the live per-view IDs; the documented default starts Name, Size, Type. The final field is appended separately without the computed-folder-details substitution.
- **Impact**: Status can omit Size/Type or display the wrong metadata after column changes, even when the visible row itself is correct.
- **Suggested fix**: Iterate the actual current header IDs and apply exclusions/substitutions by ID, including the last field.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/FileList.cpp:1002`, 7176; S3-001

### S4-025 — Mixed-association View discards the resolved archive-member paths

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:5641`, `src/FilePanel.cpp:5833` (`onCmdEdit`)
- **Evidence**: The shared-viewer pass calls `openablePath` for archive members. If associations differ, the second pass starts again from `getItemPathname` and requires `xf_isfile` on that virtual path. The older `ID_EDIT` branches inside both passes are unreachable because Edit already returns at the top.
- **Impact**: Selecting archive members needing different viewers can silently open none, despite creating temporary copies in the first pass.
- **Suggested fix**: Resolve each selected item once into a path and viewer, then group those records; remove the obsolete edit branches.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-005; S0 `onCmdEdit` complexity lead

### S4-026 — Bulk rename reports directory read failures as empty or partial input

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:3622` (`onCmdContextRename`)
- **Evidence**: After a writability check the folder scan ignores `opendir` failure and does not distinguish `readdir` errors from EOF. An empty vector always results in “Folder … is empty”; a partial vector goes straight to the rename dialog.
- **Impact**: A writable but unreadable folder can be reported empty, or only part of the intended batch can be offered without warning. Hidden-only input is also indistinguishable from an empty directory when hidden rows are excluded.
- **Suggested fix**: Report open/enumeration errors, abort an incomplete scan, and distinguish “no visible items” from an empty folder.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S2-004 (same enumeration-error pattern in a different operation)

### S4-027 — Script submenus recursively rescan directories on the UI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FilePanel.cpp:7565` (`readScriptDir`)
- **Evidence**: Each popup builds all nested menus immediately. Each directory is opened, checked for emptiness and scanned in two sorted passes. Directory checks follow links, with no visited-directory set or explicit depth bound.
- **Impact**: Large script trees and linked copies of the same subtree impose repeated I/O and allocations before a context menu appears, even if Scripts is never opened.
- **Suggested fix**: Enumerate each directory once when its submenu opens; avoid directory symlink recursion or track visited device/inode pairs.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Called through `appendScriptsMenu` in the panel context menu

### S4-028 — Network connection timeouts still block the whole window

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FilePanel.cpp:750` (`networkRun`), `src/FilePanel.cpp:889` (`resolveNetworkPath`)
- **Evidence**: The address-bar handler calls synchronous command output capture for mount and information probes. Each probe may wait 10 or 20 seconds, and several are attempted serially; the wait cursor does not process FOX events.
- **Impact**: Even bounded calls can leave both panes unresponsive for multiple timeout intervals during a connection attempt. This is interactive connection handling, not the separate startup/tab-restore issue.
- **Suggested fix**: Run connect/probe work asynchronously with cancellation and one overall deadline; only UI updates and credential dialogs belong on the event thread.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-001; S13

### S4-029 — Unused panel selector IDs, handler declaration and flag

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/FilePanel.h:57`, 173, 228, 352
- **Evidence**: A whole-tree `git grep -w` at the freeze found `ctrlkey` and `ID_LABEL` only in this header. `ID_FILE_ASSOC` and `onCmdFileAssoc` have a live main-window implementation and target, but the **FilePanel** versions have no definition, mapping or sender. The active popup control flag is `ctrl`, not `ctrlkey`.
- **Impact**: The header advertises an association handler the panel cannot service and keeps unused selector slots and state.
- **Suggested fix**: Remove the panel-only declarations and flag, keeping the main-window association command intact; preserve any necessary selector range boundaries.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-021; `src/Properties.cpp:1407`, `src/XFileExplorer.cpp:809`

### S4-030 — Each local context menu leaves its Folder Sizes submenu behind

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/FilePanel.cpp:7311`, 7349, 7551 (`onCmdPopupMenu`); `src/FileList.cpp:1534`
- **Evidence**: Both local-menu branches call `appendFolderSizeMenu`, which allocates a separate `FXMenuPane` with the panel as owner and returns void. Unlike the Sort submenu, it is not added to `ownedPanes` and so is not deleted when the popup closes. The installed FOX 1.6 `FXMenuCascade` destructor clears its popup reference without deleting that popup.
- **Impact**: Repeated context menus accumulate popup objects and their menu widgets for the session, even when Folder Sizes was never selected.
- **Suggested fix**: Return the allocated pane and register it with the popup's existing ownership list, or supply an explicitly owned pane to populate.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 menu allocation leads (the cascade *children* themselves are not the leak)

### S4-031 — Panel Refresh scans the wrong directory first and does nothing at root

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:8663` (`onCmdRefresh`)
- **Evidence**: Refresh sets the directory to `/` and then back. `FileList::setDirectory` clears rows and scans only on a directory change (`src/FileList.cpp:6045`, 6081). At `/` neither call changes directories. Outside `/` this rebuilds two lists instead of updating the displayed list. The dedicated list refresh already invalidates relevant caches and scans in place (`src/FileList.cpp:5757`).
- **Impact**: Operations relying on an immediate panel refresh at root can show stale results until another refresh. Elsewhere the extra work can discard selection or terminate an inline edit unnecessarily.
- **Suggested fix**: Use the list's explicit refresh path and update panel chrome separately. Preserve the active pane's focus.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: The `notify` parameter of the `FilePanel.h:473` forwarding method actually controls **history**, not UI notification.

### S4-032 — Open With can leave the wait cursor active after opening an archive member

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:2855` (`openablePath`), `src/FilePanel.cpp:6852` (`onCmdOpenWith`)
- **Evidence**: For a member, the helper ends a wait cursor before extracting and begins one afterward, assuming the caller was already waiting. Direct Open With resolves the paths *before* starting its own wait cursor at 6859. It ends only its own wait at 6941; an empty path also returns before this cleanup. In the installed FOX toolkit, ending a wait at depth zero is a no-op.
- **Impact**: The cursor can remain busy after the dialog/launch completes or member extraction fails.
- **Suggested fix**: Let the scope that starts a wait end it. Do not have a path resolver resume a cursor it did not establish.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-005, S4-025 (other differences between open paths)

### S4-033 — Paste button updates fetch clipboard contents and stat paths repeatedly

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FilePanel.cpp:9910` (`onUpdPaste`)
- **Evidence**: A routine FOX update requests the selection payload in multiple formats until one succeeds. For plain text it walks all lines and calls `xf_existfile` on each absolute path. There is no cache by clipboard owner/content. Empty plain text also leaves `clipboard_valid` true without any path having passed validation.
- **Impact**: Merely updating the toolbar can perform repeated synchronous X selection transfers and filesystem lookups, including on mounted shares; empty text can enable an action with nothing to paste.
- **Suggested fix**: Check offered types cheaply, require a nonempty selection, and validate paths when pasting or once per clipboard change.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-019

### S4-034 — Compare Sizes traverses selected directories twice and hides read errors

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FilePanel.cpp:9447` (`onCmdDirUsage`)
- **Evidence**: A first `du` computes sizes for sorting. `cut` then discards those sizes and `xargs` runs a second `du` over the same paths for display. Both size passes discard their standard error.
- **Impact**: Large or remote directory selections incur two full traversals; inaccessible entries can yield incomplete totals without explaining the missing data.
- **Suggested fix**: Keep each path with its first measured byte count; sort numerically, format and sum those results, and surface enumeration failures.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-020 (different size display)

### S4-035 — Different archive entry points disagree on the same suffix

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/FilePanel.cpp:7066` (`archiveMenuKind`), 7768 (`createArchiveFromDrop`), 7995 (`onCmdAddToArch`)
- **Evidence**: The menu classifier and drag-create code recognize `.taz` as a compressed tar archive. The ordinary create command omits it from the equivalent list and falls into the branch that appends `.tar.gz`. The dialog even contains handling for `.taz` (`src/ArchInputDialog.cpp:453`).
- **Impact**: The same requested archive name takes a different format/name path depending on whether creation started in the menu or from a drop. Adding support in one suffix list does not update the others.
- **Suggested fix**: Use one format lookup with explicit create/extract capabilities, shared by menu availability, naming and command selection.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-015, S4-016

## S0 lead disposition

- The duplicated clipboard tests and redundant `selmult` work are covered by
  S4-003 and S4-021. The initial `File* f = NULL` values reported at 3679,
  4809, 5089 and 5297 are dead initializers, not leaked file operations: the
  pointers are subsequently assigned and used.
- The null-object leads at 2794 and 2828 assume there is no active pane.
  At normal main-window construction `src/XFileExplorer.cpp:1372` wires both
  peers and activates the left; `setInactive` sets the peer's current pointer.
  Both panes receive the constructed `DirPanel` (1305, 1339, 1355), so the
  missing null guard at 9031 was not counted as a reachable production crash.
- The password text field at 871 is a child of the dialog's matrix. The
  specific menu items/cascades warned about at 7135–7453 are children of their
  menu panes, not separately owned allocations. S4-030 distinguishes the
  actual detached submenu from those warnings.
- S4-018 covers the ignored `chdir` result at 9224. The largest complexity
  leads have concrete consequences in transfer destination selection, clipboard
  parsing and the duplicated View path; no separate finding just for a score.

## What the existing regression evidence covers

The S0 suite was not rerun. Three relevant distinctions for follow-up:

- `tests/folder-expansion-regression.cpp:1698` and 1858 restore items from
  different trashes; those assertions don't test the case where a directory
  already occupies the intended restore destination (S4-011).
- `tests/search-window-regression.cpp:1373` checks the **filesystem** outcome
  of a numbered rename by calling `File::rename` directly, not the path the
  panel subsequently assigns to the search row (S4-009).
- `tests/archive-folder-regression.cpp:548` checks collisions through
  `ArchiveDirectory::extract`, as described in `PROJECT-HISTORY.md` §3.172.
  S4-016 concerns a different route, the external-command extractor. Passing
  the former test does not establish overwrite protection in the latter.
