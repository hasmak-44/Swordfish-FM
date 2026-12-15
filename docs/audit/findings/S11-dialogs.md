# S11 - Dialogs

Baseline: `69b03c20` (0.0.5 RC1). Locations below refer to that commit.
Findings are recorded here, not fixed in the application.

## Results

**27 findings: 0 Critical, 2 High, 19 Medium, 6 Low.** The independent
rubber-duck reviewer received the four initially High findings as text only.
It confirmed S11-001 and S11-003 as High and moved S11-002 and S11-004 to
Medium. None was disputed as a defect. The model identifier was unavailable.

| High | Consequence | Evidence |
|---|---|---|
| S11-001 | The root button in a Swordfish Write file chooser error crashes the editor. | Reproduced under gdb. |
| S11-003 | Accept on a multi-file Properties dialog resets every file to the first file's mode and owner without any change. | Mode reproduced; owner by code. |

## Coverage and validation

- Read all eight `.cpp`/`.h` pairs in full and followed callers.
- Built the frozen baseline in a scratch tree and drove it under Xvfb with
  disposable HOME/XDG directories, using only ordinary tools (`xdotool`,
  gdb). Reproduced S11-001, S11-002, S11-003, S11-004 and S11-006.
  Small standalone probes covered `su -c ... /path`, `FXSystem::userName` for
  an unnamed id and the `FXString` `before`/`after`/`substitute` cases.
- Not probed: S11-005, S11-007 to S11-021 (code evidence only), the Return
  handling with Cancel focused (S11-024) and the window-manager close path
  of Properties (S11-011).
- No source, build, test or packaging file was changed; the scratch tree was
  removed at handoff.

## Progress

Started 2026-12-15 09:57 UTC; completed 10:20 UTC. Scope: `FileDialog`, `Properties`,
`RenameDialog`, `MessageBox`, `DialogBox`, `InputDialog`,
`BrowseInputDialog`, `ExecuteBox` (`.cpp` + `.h`).

Files read: all eight pairs, every line (`DialogBox`, `MessageBox`,
`InputDialog`, `ExecuteBox`, `BrowseInputDialog`, `FileDialog` 2,663 lines,
`Properties` 2,446 lines, `RenameDialog` 2,092 lines), plus callers
(`FilePanel::bulkRename`, the Properties creators, the `FileDialog` API users).

## Findings

### S11-001 - "Launch Swordfish as root" in a swfw file chooser dereferences a NULL main window

- **Severity**: High
- **Category**: Broken
- **Location**: `src/MessageBox.cpp:384-413`; `src/XFileWrite.cpp:42`; `src/FileDialog.cpp:1108,1113,1179,1184,1198,1203`; `src/Makefile.am` (`swfw_SOURCES` contains both `MessageBox.cpp` and `FileDialog.cpp`).
- **Evidence**: `MessageBox::onCmdSu` unconditionally casts the global `mainWindow` to `XFileExplorer*` and calls `getCurrentPanel()`, `getDirPanel()` (lines 397, 404, 409, 413). swfw defines `mainWindow = NULL` and never assigns it, yet its file chooser raises `BOX_OK_SU` errors (new folder, new file, and so on). A frozen-baseline `swfw` was started under Xvfb under gdb: Open, File System, New Folder, name `newf`, giving the "Can't create folder /newf: Permission denied" error with the root button. Clicking that button produced `SIGSEGV` in `MessageBox::onCmdSu` (called from `MessageBox::error` from `FileSelector::onCmdNewDir`).
- **Impact**: Any user of Swordfish Write who hits a permission error in the file chooser and clicks the root button kills the editor, and any unsaved text is lost. This corrects the S0 note that swfw never uses `BOX_OK_SU`.
- **Suggested fix**: In swfw, do not offer the root button (use `BOX_OK` when no `XFileExplorer` exists), or make `onCmdSu` fall back to the current directory when `mainWindow` is NULL.
- **Effort**: S
- **Confidence**: High
- **Verification**: Reproduced (gdb backtrace). Confirmed High (rubber-duck; model identifier unavailable).

### S11-002 - Pressing Enter in the multi-file Properties dialog crashes the whole application

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Properties.cpp:2404-2420` (`onCmdKeyPress`), `1187` (`onCmdAcceptSingle`), `166` (key map).
- **Evidence**: `PropertiesBox::onCmdKeyPress` maps Return and keypad Enter to `ID_ACCEPT_SINGLE` regardless of mode. The multi-file constructor never creates the single-file widgets (`input`, `open`, `ext` and so on, which stay NULL), so `onCmdAcceptSingle` reads them. Frozen build under gdb: select two files, F9, press Return. Result: `SIGSEGV` in `FX::FXString::FXString(FXString const&)` called from `PropertiesBox::onCmdAcceptSingle` called from `PropertiesBox::onCmdKeyPress`. Without gdb the process simply disappeared.
- **Impact**: A natural keystroke in a common dialog terminates the file manager, losing all tabs and state.
- **Suggested fix**: Route Return to `ID_ACCEPT_MULT` when the dialog was built for several files (for example test `input == NULL`).
- **Effort**: S
- **Confidence**: High
- **Verification**: Reproduced. Reviewer (rubber-duck; model identifier unavailable) confirmed the defect and downgraded it from High to Medium (needs a multi-selection, Properties and Enter; no data is changed, but it terminates the application).

### S11-003 - Multi-file Properties applies the first file's mode and owner to every selected file even if nothing was changed

- **Severity**: High
- **Category**: Broken
- **Location**: `src/Properties.cpp:1637-1850` (`onCmdAcceptMult`, chown loop from ~1680, chmod from ~1765); constructor initialising `mode`/`cmd`.
- **Evidence**: The multi-file Accept always runs chown for every item and, unless the "Owner only" box is ticked, chmod with `cmd == ID_SET` and the permission set copied from the first file. Frozen build: `bbb.txt` mode 755, `ccc.txt` mode 600, select both, F9, Accept, OK on the "Apply permissions to the selected items?" prompt without touching any control. Afterwards `stat` reported `755 bbb.txt` and `755 ccc.txt`. Chown runs unconditionally with the first file's user and group text (unlike the single-file path, which tests for a change).
- **Impact**: Opening Properties on a mixed selection and pressing Accept silently makes private files world-readable, makes data files executable, or removes the executable bit from scripts. As root, it also re-owns every file to the first file's owner. Non-owners get EPERM errors part-way through. The confirmation prompt describes it as "Apply permissions", so users reasonably expect nothing happens for unchanged controls.
- **Suggested fix**: Track which permission and owner controls the user changed and apply only those (as `ID_ADD`/`ID_CLEAR` semantics), or show a mixed state for the check boxes and skip chmod and chown when nothing changed.
- **Effort**: M
- **Confidence**: High
- **Verification**: Reproduced (mode). The owner part is by code. Confirmed High (rubber-duck; model identifier unavailable).

### S11-004 - Bulk rename accepts target names containing `/`, `.`/`..` or colliding names

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/RenameDialog.cpp:504-1130` (`doReplace`, `doInsert`, `doRemove`, `doChangeCase`), `onCmdAccept`; `src/FilePanel.cpp:3688-3730` (`bulkRename`).
- **Evidence**: No stage validates the generated names. Frozen build: three files in `fx/dir`, bulk Rename, search `aaa`, replace `../zz`. The preview showed `../zz.txt` and the dialog accepted it. After Accept, `aaa.txt` had been moved to the parent folder as `zz.txt`. The same applies to `.`/`..`, an empty replacement of the whole name (guarded only by `target != ""`) and two sources mapping to one name (the second rename relies on the overwrite prompt). `bulkRename` stops at the first error, leaving a half-done batch with no rollback or summary.
- **Impact**: A typo or a deliberate `/` moves files out of the folder (and out of the user's view) with no warning, and the preview gives no indication. Collisions can overwrite data after a single prompt per item.
- **Suggested fix**: Validate every target before enabling Accept: reject `/`, `.`, `..` and empty names, detect duplicate targets and targets that already exist (but are not themselves being renamed), and highlight them in the list.
- **Effort**: M
- **Confidence**: High
- **Verification**: Reproduced (move out of folder). Collisions by code. Reviewer (rubber-duck; model identifier unavailable) confirmed the defect and downgraded it from High to Medium: the preview shows the target, collisions prompt before overwrite in `File::rename`, and `.`/`..` targets fail at execution as existing directories.

### S11-005 - Properties single-file Accept ignores the result of the rename and then changes the owner and mode of whatever is at the target name

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Properties.cpp:1463-1470` (rename), `1471-1660` (chown/chmod on `targetpath`).
- **Evidence**: `File::rename` (`src/File.cpp:2204`) returns -1 on error, 0 for unknown error, or true (also for Skip). Properties calls `f->rename(sourcepath, targetpath);` and discards it, then runs chown/chmod, the registry writes and the refresh on `targetpath`. If the target name already exists and the user answers Skip or Cancel in the overwrite prompt, the permission changes are applied to the *other* pre-existing file.
- **Impact**: Renaming to an existing name and declining the overwrite can alter the permissions or owner of the existing file.
- **Suggested fix**: Check the return value and stop (restoring the name field) on failure or skip.
- **Effort**: S
- **Confidence**: Medium-High
- **Verification**: Unverified; by code.

### S11-006 - Properties refuses to rename a read-only file in a writable folder

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Properties.cpp:1439-1446`.
- **Evidence**: The rename check is `xf_iswritable(sourcepath)`, which tests the file, not the directory that holds it. `rename(2)` needs write permission on the directory only. Frozen build: `ccc.txt` mode 444 in a writable folder, F9, name changed to `ddd.txt`, Accept, OK. The result was the error "Can't write to ccc.txt: Permission denied" with the root-launch button, and the file stayed unrenamed. The `targetparentdir` branch below it is the check that should apply, but is effectively dead because slashes are rejected earlier so the parent never differs.
- **Impact**: Read-only files (very common: downloads, archives, source tarballs) cannot be renamed from Properties, and the user is pushed towards running as root. Inversely, a writable file in a read-only folder passes this check, then fails later in `File::rename`.
- **Suggested fix**: Test the parent directory (`FXPath::directory(sourcepath)`) instead of the file.
- **Effort**: S
- **Confidence**: High
- **Verification**: Reproduced.

### S11-007 - Properties falls back to uid/gid 32768 when an owner or group has no name

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Properties.cpp:1481-1482,1688-1689` (and the lookups that follow); `FXSystem::userName`.
- **Evidence**: The dialog turns the owner into text, then converts the text back to an id by scanning `getpwent()`/`getgrent()`, starting from `uid = 32768`/`gid = 32768`. For ids without a passwd or group entry FOX shows the number as text (a small probe printed `54321` for `FXSystem::userName(54321)` and `groupName(54321)`), which never matches a name. So the ids stay 32768. A recursive chown (the `rec` check box), or a change to only the group of a file whose owner has no name (typical for container bind-mounts and restored backups), then `lchown`s the file or tree to 32768.
- **Impact**: Silent, wide-reaching ownership corruption when run as root (or as owner for the group only).
- **Suggested fix**: Initialise to the file's current uid/gid, and treat a purely numeric name as an id.
- **Effort**: S
- **Confidence**: Medium-High
- **Verification**: Name probe run; the chown path is by code.

### S11-008 - "Launch Swordfish as root" builds its command from an unquoted path

- **Severity**: Medium
- **Category**: Security
- **Location**: `src/MessageBox.cpp:433,463`; `src/startupnotification.cpp:42` (`launchCommand`); `src/xfeutils.cpp:2938` (`xf_runst`).
- **Evidence**: `cmd += " " + seldir;` joins the selected path to `pkexec swordfish`, `sudo -b swordfish` and the `su` command line without quoting. The pkexec form is run with `sh -c` by `launchCommand`. A name with a space, quote, `;`, `$(...)` or `&` is split or interpreted.
- **Impact**: Wrong folder or failing launch for ordinary names with spaces, and command injection (running as the user) for files whose names are controlled by others, for example from an extracted archive. The attacker-chosen name needs the victim to click the button while that item is selected.
- **Suggested fix**: Quote with `xf_quote()` as the other launchers do.
- **Effort**: S
- **Confidence**: Medium-High
- **Verification**: Code only; the `sh -c` hand-off was read at `startupnotification.cpp`.

### S11-009 - `su` root mode can never work with the default command

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/MessageBox.cpp:445-465`; `src/xfedefs.h:312-313`.
- **Evidence**: `DEFAULT_SU_CMD` is `su -c 'nohup swordfish >& /dev/null &'`, and the code then appends `" " + seldir`, giving `su -c '...' /path`. `su` takes the final word as the user name. A probe with `su -c true /tmp` printed `su: user /tmp does not exist or the user entry does not contain all the required fields`. Sudo (`sudo -b swordfish <path>`) and pkexec are unaffected.
- **Impact**: Users who pick "su" in Preferences always get an error terminal, never a root window.
- **Suggested fix**: Put the path inside the quoted `-c` string (with proper quoting), or document that a custom `su_cmd` must accept it.
- **Effort**: S
- **Confidence**: High
- **Verification**: Probe of the `su` behaviour; the code path read.

### S11-010 - File chooser filter history copy overflows a global array for patterns over 127 bytes

- **Severity**: Medium
- **Category**: Security
- **Location**: `src/FileDialog.cpp:1321` (also `1276`); `src/FileDialog.cpp:31`; `src/xfedefs.h:89,176`.
- **Evidence**: `xf_strlcpy(FilterHistory[FilterNum], pat.text(), pat.length() + 1)` passes the *source length* as the capacity. `FilterHistory` is `char[FILTER_HIST_SIZE][MAX_PATTERN_SIZE]` with `MAX_PATTERN_SIZE` 128. A pattern of 128 characters or more, typed in the filter combo box, writes past its row (into the next history rows, or off the end of the global for the last row).
- **Impact**: Memory corruption triggered by an over-long filter pattern. The same defect pattern as S4 (filter history in the panel) and S5-002 (history load); this is a third site.
- **Suggested fix**: Pass `MAX_PATTERN_SIZE`.
- **Effort**: S
- **Confidence**: Medium-High
- **Verification**: Code only.

### S11-011 - Closing the Properties window with the window manager leaks the dialog, child process, pipes and arrays

- **Severity**: Medium
- **Category**: Leak
- **Location**: `src/Properties.cpp:1845,1870` (`delete this` only in Accept and Cancel), `2404-2410` (Escape), `2210-2290` (`onUpdSizeAndPerms`); `src/DialogBox.cpp` (`onClose` → `ID_CANCEL`); `src/FilePanel.cpp:6128-6171`; `src/DirPanel.cpp:1322,1743,1855,1926,3409`.
- **Evidence**: The dialog is non-modal and self-deleting. The window-manager close goes through `DialogBox::onClose`, which sends `DialogBox::ID_CANCEL` to `DialogBox::onCmdCancel` (hide only); `PropertiesBox` maps its own `PropertiesBox::ID_CANCEL`, a different selector. So a close box leaves a hidden dialog, its size-computing child process (which keeps running), two pipe descriptors and the chore. For several files, the `files`/`paths` arrays allocated at `FilePanel.cpp:6150-6151` are freed only in `onCmdAcceptMult`. In `onCmdCancel`, the killed child is never waited for (a zombie unless the SIGCHLD handler reaps it), and `pid` is not reset after normal completion, so a later `kill(pid, SIGTERM)` may hit a recycled pid.
- **Impact**: Leaks per use, a runaway `du`-style child scanning a large tree, and a possible stray SIGTERM.
- **Suggested fix**: Map the dialog's close to `PropertiesBox::ID_CANCEL`, reset `pid` after completion, reap the child, free the arrays in the destructor.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Unverified; by code. The chain of IDs was not probed.

### S11-012 - Properties on a mount point runs `df` through a shell with an unescaped path, and blocks the UI

- **Severity**: Medium
- **Category**: Security
- **Location**: `src/Properties.cpp:427-470`.
- **Evidence**: `snprintf(buf, sizeof(buf), "df -k '%s'", pathname.text())` followed by `popen`. A `'` in the mount-point path breaks out of the quotes; `popen` returning NULL is not checked before `fgets`; the `strtok` parser breaks for file-system names containing spaces, and `xf_strlcpy(used, pstr, strlen(pstr)+1)` can pass NULL for short output. A stale network mount makes `df` hang the whole UI because it runs synchronously in the constructor. `mnttype[64]` is also copied using the source length as the capacity.
- **Impact**: Self-inflicted injection with user-created mount points, a hang and a possible crash on odd mounts.
- **Suggested fix**: Use `statvfs()` and `getmntent` instead of `df`.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Code only.

### S11-013 - Properties rename happens before the remaining checks, leaving a stale dialog after a later cancel or failure

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Properties.cpp:1187-1660`.
- **Evidence**: In single mode the order is: validate slash, check writability, rename, file association and startup-notification registry writes, owner and mode changes, and then the "special permissions could be unsafe" warning. If the user cancels that warning (or chown/chmod fails) the function returns 0 after the rename but with the dialog still open and `source` unchanged. The next Accept then tests the old name (`xf_iswritable(sourcepath)`) and reports "Can't write to ...". The invalid-name check (`""`, `.`, `..`) also runs after the file association and startup-notification exceptions have already been written.
- **Impact**: Half-applied changes and an unusable dialog that has to be closed and reopened.
- **Suggested fix**: Do all validation and confirmation first, then apply; refresh `source` after a successful rename.
- **Effort**: M
- **Confidence**: Medium-High
- **Verification**: Code only.

### S11-014 - Wait cursor stays on after "pkexec not found"

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/MessageBox.cpp:427`.
- **Evidence**: The error branch calls `getApp()->beginWaitCursor();` where `endWaitCursor()` is intended, then returns. Every other exit uses `endWaitCursor()` (lines 490, 495).
- **Impact**: The busy cursor remains until restart on machines without pkexec after clicking the root button.
- **Suggested fix**: Replace with `endWaitCursor()`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code only.

### S11-015 - Open/save dialog sidebar stats every location synchronously (stale mounts freeze the dialog)

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FileDialog.cpp:1898-1915` (`sidebarIsFolder`), `2040-2260` (`fillSidebar`).
- **Evidence**: Each candidate (recently used, mounts, bookmarks, gvfs entries) is checked with `stat` and `access`. A hung NFS or gvfs mount blocks `stat` indefinitely. `recently-used.xbel` is read completely, and XML entities are not decoded (`&amp;`), so recent folders whose path has an `&` are silently dropped.
- **Impact**: The chooser can hang on opening when a network location is stale.
- **Suggested fix**: Skip network file systems, or stat on a worker thread/with a timeout; decode entities.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Code only.

### S11-016 - The multi-file owner change re-reads the whole passwd and group databases for every file

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/Properties.cpp:89-100` (constructor), `1484-1494`, `1691-1701` (inside the per-file loop of `onCmdAcceptMult`).
- **Evidence**: `getpwent()`/`getgrent()` are enumerated in full in the constructor, again in the single-file Accept, and again *inside the loop over files* of the multi-file Accept, i.e. O(files x accounts).
- **Impact**: With LDAP/SSSD thousands of accounts times hundreds of files makes Accept (and opening the dialog) take minutes.
- **Suggested fix**: Resolve ids once before the loop with `getpwnam`/`getgrnam`.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code only.

### S11-017 - The "file name is not UTF-8" warning in BrowseInputDialog can never appear

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/BrowseInputDialog.cpp:79-84`; callers `src/DirPanel.cpp:4284,4288`, `src/FilePanel.cpp:3188-3192,4098-4150,6029-6039`.
- **Evidence**: The constructor shows the warning only if its `message` argument is invalid UTF-8, but every caller passes `""` and sets the text afterwards with `setMessage()`.
- **Impact**: A designed safety hint (non-UTF-8 file names) is dead code.
- **Suggested fix**: Do the check in `setMessage()`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code only; all call sites read.

### S11-018 - `getFilenames` never limits the number of files (`FXMAX` instead of `FXMIN`)

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FileDialog.cpp:1481,1506`; `src/xfedefs.h:75`.
- **Evidence**: `n = FXMAX(n, MAX_OPEN_FILES);` after the comment "Limit the number of files to open". With `MAX_OPEN_FILES` = 1000, `n` is raised to at least 1000, so the limit does nothing and every call allocates a 1001-element `FXString` array.
- **Impact**: Wasted allocation; intended safety cap missing. Currently no caller of `getOpenFilenames` exists (see S11-027), so no user-visible effect.
- **Suggested fix**: Use `FXMIN`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code only.

### S11-019 - Selecting items in the file chooser rebuilds the whole file name field on every event

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/FileDialog.cpp:484-600` (`onCmdItemSelected`, `onCmdItemDeselected`).
- **Evidence**: Each select or deselect event loops over every item and re-quotes the whole selection with `xf_quote` into the text field. Select-all in a folder of N files emits N events, so O(N^2) work.
- **Impact**: Visible lag for large folders.
- **Suggested fix**: Rebuild once per batch or on idle.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code only; not timed.

### S11-020 - Rename dialog "Remove text ... from end" removes the wrong span when it runs past the start

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/RenameDialog.cpp:917-967`.
- **Evidence**: `rpos = FXMAX(count - pos - len, 0)` clamps the start but still removes `len` characters from it. For `abcdef`, position 4 from the end, length 4: the intended span is the two characters before the last four (`ab`), but the code removes `abcd`.
- **Impact**: Wrong preview and wrong names when a long removal reaches the start of the name.
- **Suggested fix**: Clamp the end (`count - pos`) and the start separately.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading; arithmetic worked by hand.

### S11-021 - Rename dialog "Insert/Overwrite" uses the byte length of the raw pattern as the overwrite width

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/RenameDialog.cpp:1006,1056-1119`.
- **Evidence**: `len = inserttext.length()` counts bytes of the typed text including `%n` tokens, but the overwrite spans are applied to the *expanded* text and used as a character count. Typing `%n` (2 bytes) overwrites two characters although the insertion is `1`; a multi-byte insertion such as `é` overwrites two characters for one.
- **Impact**: Wrong characters overwritten in the new names.
- **Suggested fix**: Use the character count of the expanded `text`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.

### S11-022 - New File in the chooser checks then creates non-atomically, then chmods by name

- **Severity**: Low
- **Category**: Security
- **Location**: `src/FileDialog.cpp:1167-1200`.
- **Evidence**: `xf_existfile` (an `lstat`) is followed by `fopen(name, "w+")` (follows symbolic links, truncates) and `chmod(name, 438 & ~mask)` (follows symbolic links). `umask(0)` is set process-wide for a moment to read the mask.
- **Impact**: A file or link created by someone else in between can be truncated or have its mode changed; low because it needs a writable shared folder.
- **Suggested fix**: `open(..., O_CREAT|O_EXCL, 0666)`, which honours the umask without the dance.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code only. See also S18.

### S11-023 - Properties constructor leaves a half-built dialog after an `lstat` failure, and keeps a dangling `files` pointer

- **Severity**: Low
- **Category**: Defect
- **Location**: `src/Properties.cpp` single-file constructor (`files = &file`), and the early returns after `lstat`.
- **Evidence**: The single constructor stores the address of its by-value `file` parameter in `files` (dangling after return; never dereferenced in single mode). When `lstat` fails the constructor returns early, leaving a dialog that still has an Accept button operating on empty state. In the multi-file constructor `fileassoc` is not reset per iteration, so a file without extension inherits the previous association and shows the wrong Type; a link whose association description is empty gets the type "Link to ". `extension == "Z"` after `.lower()` never matches. `onCmdBrowse` keeps only the file name, losing the folder. `str = new char*[2]` passed to `mainWindow->handle(ID_FILE_ASSOC...)` must be freed by the receiver (not checked).
- **Impact**: Latent dangling pointer, occasionally wrong type text.
- **Suggested fix**: Reset per iteration, remove the dangling store, return an error to the caller.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code only.

### S11-024 - `BrowseInputDialog`, `InputDialog` and `FileSelector` accept with Enter even when Cancel has the focus

- **Severity**: Low
- **Category**: Defect
- **Location**: `src/InputDialog.cpp` and `src/BrowseInputDialog.cpp` (`onCmdKeyPress`), `src/RenameDialog.cpp` (`onKeyPress`), `src/Properties.cpp:2404`.
- **Evidence**: Each handler maps Return unconditionally to accept, and always returns 1, so the trailing `return 0` is unreachable. The `onCmdKeyPress` body is duplicated in `InputDialog`, `BrowseInputDialog`, `HistInputDialog` and `ArchInputDialog`. By code, Return with Cancel focused performs the accept (not probed). RenameDialog accepts an N-file rename from any text field with no confirmation.
- **Impact**: Surprising keyboard behaviour; copy-paste maintenance.
- **Suggested fix**: Share one helper in `DialogBox` and respect the focused button.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code only; not probed.

### S11-025 - `&` in dialog text is swallowed or doubled inconsistently

- **Severity**: Low
- **Category**: Defect
- **Location**: `src/ExecuteBox.cpp` (label), `src/InputDialog.cpp` message (`File.cpp:169`, `DirList.cpp:919` callers), `src/MessageBox.cpp` (`setText`).
- **Evidence**: FOX labels treat `&` as a mnemonic marker. `MessageBox::setText` doubles `&` (so `getText()` returns the doubled text), `ExecuteBox` and the `InputDialog` message label do not. A file name with `&` in an Execute box or a copy prompt is shown with the `&` missing and the next letter underlined.
- **Impact**: Cosmetic but misleading file names in confirmation dialogs.
- **Suggested fix**: Double `&` for every label built from a path.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code only.

### S11-026 - Smaller defects in `MessageBox`, `FileDialog` and `RenameDialog`

- **Severity**: Low
- **Category**: Defect
- **Location**: see each bullet.
- **Evidence**:
  - `MessageBox.cpp` `onCmdSu`: a `root_auth` above 2 leaves `cmd` and `title` empty; the terminal font is built with `-f 'family'`, which breaks when the family contains `'`. Escape in a `BOX_YES_NO` box returns `BOX_CLICKED_CANCEL`.
  - `MessageBox.cpp` `LinkText`: link opening uses `system(cmd + " &")`; an empty word handed to `findLinks` would loop forever (the single caller does not pass one).
  - `FileDialog.cpp:1319-1322`: `int i` shadowed; the default "All Files (*)" is not translated; new-folder/new-file errors are not wrapped in `_()` and use `getApp()` as owner.
  - `FileDialog.cpp` `onCmdAccept`: in multiple mode the comment says "all exist" but any one is enough; `SELECT_FILE_EXISTING` with a missing path silently re-enters the directory.
  - `FileDialog.cpp`: the history popups hard-code positions `owner->getX()+245/285, getY()+37` and are near-duplicates; `setCurrentPattern`, `setPatternText` and `getPatternText` call `exit(EXIT_FAILURE)` on a bad index.
  - `FileDialog.cpp` destructor removes accelerators (BackSpace, Ctrl-H, Ctrl-W, Ctrl-A, Ctrl-I) that do not match those added in the constructor (`319-331`); harmless because the table dies with the dialog.
  - `RenameDialog.cpp:407`: `info` is uninitialised if `xf_stat` fails after a successful `lstat` (a race), then read by `S_ISCHR`.
  - `RenameDialog.cpp`: a `FXLabel` is built with an ID as `opts` and a flag as `x`; `onCmdCopyName` returns inverted success and overwrites the global file clipboard; the `doChangeCase` title-case code is copied three times.
  - `before('.',1)`/`after('.',1)` treat everything after the first dot as the extension (probe: `my.photo.jpg` gives name `my`, extension `photo.jpg`; `.bashrc` gives an empty name).
  - A probe also showed `FXString::substitute("", ...)` with an empty search leaves the text unchanged (no loop).
  - `BrowseInputDialog`: destructor deletes children FOX already owns; `setMessage` compares bytes to `MAX_MESSAGE_LENGTH`; `onCmdBrowsePath` always starts in the home folder. `DialogBox::show` cursor placement is probably overridden by FOX's `place()`.
  - `ExecuteBox`: the icon label uses `LAYOUT_FILL_X`; Cancel returns 0 only by coincidence.
- **Impact**: Minor.
- **Suggested fix**: Fix individually when the owning area is next touched.
- **Effort**: S each
- **Confidence**: Medium
- **Verification**: Code only, except the `FXString` probes (run).

### S11-027 - Unused `FileDialog` API (orphaned code)

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/FileDialog.cpp` (`FileDialog::getOpenFilename`, `getSaveFilename`, `getOpenFilenames`, many getters/setters); `src/FileDialog.h`.
- **Evidence**: A whole-tree grep found no callers of the three static helpers outside `FileDialog.cpp`; only `FileDialog::getOpenDirectory` is used (`src/ThemeEditor.cpp:2824,3237`). S0 counted about 35 unused members; the dialog destructors also write the registry on every destruction (dead store at `FileDialog.cpp:295`; `switch` without default near 135).
- **Impact**: Maintenance weight; it hides the defects in S11-018.
- **Suggested fix**: Remove after S12/S18 confirm no further users.
- **Effort**: S
- **Confidence**: High
- **Verification**: Whole-tree grep.

