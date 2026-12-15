# S1 findings: startup and core utilities

Baseline: `69b03c20`.

### S1-001 — StringList leaks removed and retained history nodes

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/StringList.cpp:149` (`StringList::removeItem`), `src/StringList.h:17` (`StringList`)
- **Evidence**: `removeItem` only relinks `first`, `last`, `prev` and `next`; it never deletes the detached `StringItem`. All removal helpers delegate to it. `StringList` has no destructor to release nodes still linked when the list object is destroyed. Both histories are allocated by `FileList::setDirectory` and `FileList::~FileList` deletes the two `StringList` objects, but not their nodes; history updates also call `forwardhist->removeAllItems()`. `FileSelector` uses the same removal operations.
- **Impact**: Navigation and history changes permanently retain each removed node and its `FXString` storage for the process lifetime. The back history also retains all navigated paths; deleting a `FileList` releases only the list object, not those nodes. A long-running session with frequent navigation can therefore accumulate memory without bound.
- **Suggested fix**: Delete each detached node in `removeItem` and add a `StringList` destructor that clears remaining nodes through the same safe removal path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 lead in `docs/audit/tools/S0-summary.md:241-243`

### S1-002 — Startup notification wait-cursor accounting is unbalanced

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/main.cpp:93` (`snmonitor`), `src/main.cpp:193` (`FXApp::runOneEvent`), `src/xfeutils.cpp:2469` (`xf_setwaitcursor`)
- **Evidence**: `snmonitor` calls `BEGIN_CURSOR` for both `INITIATED` and every `CHANGED` event, but calls `END_CURSOR` only once for a terminal event. The bundled monitor can emit repeated `CHANGED` events (`libsn/sn-monitor.c:763-892`). Separately, `runOneEvent` calls `END_CURSOR` when `startup_end` expires, but the terminal-event branches do not clear `startup_end`. `xf_setwaitcursor` increments its counter on every begin; its end path decrements only once (clamped at zero). Thus repeated changes can leave a positive wait count after completion, and the uncleared timeout can end a later operation's cursor.
- **Impact**: Under launch sequences with multiple changes, the application can retain a busy cursor after the launched application has completed; a stale timeout can also interfere with an unrelated wait cursor.
- **Suggested fix**: Track active startup sequences and their deadlines, acquiring and releasing the wait cursor once per sequence; remove the sequence and its deadline on completion or cancellation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `libsn/sn-monitor.h:43-46`; `src/xfeutils.cpp:2469-2497`

### S1-003 — Invalid panel-mode text is silently parsed as mode zero

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/main.cpp:502` (panel-mode argument parsing)
- **Evidence**: The parser passes the argument to `atoi` and only checks the resulting integer range. Since `atoi("invalid")` yields zero, `--panel invalid` is accepted as mode 0 instead of reaching the existing “Unknown panel mode” warning; values such as `2extra` are accepted as mode 2.
- **Impact**: A malformed command line silently opens a different panel layout than requested.
- **Suggested fix**: Parse with `strtol`, require at least one digit and complete consumption of the argument, then range-check 0 through 3.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Usage text at `src/main.cpp:341-342`

### S1-004 — Unused startup locals remain in `main`

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/main.cpp:392-397`
- **Evidence**: The local variables `startfiledir1`, `startdir2`, and `xmodifiers` are declared but never read or written after initialization. Whole-source search finds no uses of these `main` locals; the similarly named `startdir2` in `XFileExplorer` is a separate member.
- **Impact**: Dead declarations obscure which startup state is actually used and add avoidable noise to the already large `main` function.
- **Suggested fix**: Remove the three unused local declarations.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: None

### S1-005 — Unused startup-simulation macro remains

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/xfedefs.h:234-235`
- **Evidence**: `SIMULATED_STARTUP_TIME` is defined as `1`, with a comment saying it simulates startup time when startup notification is disabled. A whole-repository search finds no use of the macro outside its definition; the startup path only uses `STARTUP_TIMEOUT` when startup notification is enabled.
- **Impact**: The stale definition and comment imply a fallback startup behavior that is not implemented, making startup configuration harder to understand.
- **Suggested fix**: Remove the unused macro and its stale comment, or implement the fallback if it is still intended.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: None

### S1-006 — Mount-timeout polling busy-spins on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/xfeutils.h:507` (`xf_statvfs_timeout`); callers at `src/DirList.cpp:230,1653` and `src/FileList.cpp:753`
- **Evidence**: While the child is running, the parent repeatedly calls `waitpid(..., WNOHANG)` and checks the clock without sleeping or yielding. The helper is called from the `DirList` and `FileList` constructors and `DirList::onUpdevicesRefresh`, all on the GUI thread.
- **Impact**: An unresponsive mount blocks startup or event processing for up to the configured timeout per mount while consuming a CPU core. With the default 30-second timeout, one mount can make the window unresponsive for roughly that long.
- **Suggested fix**: Run mount probes outside the GUI thread and deliver results through the event loop; avoid a tight polling loop.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/xfedefs.h:240-241` (`MOUNT_TIMEOUT`)

### S1-007 — A successful mount probe is repeated without a timeout

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/xfeutils.h:559` (`xf_statvfs_timeout`)
- **Evidence**: After the child reports a successful `statvfs`, the parent calls `statvfs(filename, &buf)` again and returns that result. The second call is not in the child and has no timeout; its result data is not otherwise used.
- **Impact**: If the mount stops responding between the child probe and the redundant parent call, the caller can block indefinitely despite using the timeout helper.
- **Suggested fix**: Return success based on the reaped child status instead of repeating `statvfs` in the parent.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: S1-006

### S1-008 — A startup timeout can leave a mount-probe child unreaped

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/xfeutils.h:544-550` (`xf_statvfs_timeout`)
- **Evidence**: On timeout, the parent sends `SIGKILL`, calls `waitpid(pid, NULL, WNOHANG)` once, and returns even if that call returns 0 (the child is still running). Initial probes run in the `DirList`/`FileList` constructors, before `main` registers the application's `SIGCHLD` reaper at `src/main.cpp:647`; if the child exits in that gap, no later wait is guaranteed.
- **Impact**: A timed-out child that exits before the application reaper is installed can remain a zombie for the process lifetime. The later refresh path is covered by the registered application reaper.
- **Suggested fix**: Ensure startup probes' children are reaped even before the application's `SIGCHLD` handler is registered, without making the GUI thread wait indefinitely.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S1-006

### S1-009 — Cached-down stat wrappers leave `errno` stale

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/xfeutils.h:584-585` (`xf_stat`) and `src/xfeutils.h:617-618` (`xf_lstat`)
- **Evidence**: Both wrappers return `-1` immediately when `updevices` marks a mount as down, without setting `errno`. `FileList::setDirectory` clears `errno` before calling `xf_stat` in diagnostic mode, captures it, and later reports it for a failed root stat; this path can therefore report `errno=0` for failure. `File.cpp:1294` also uses `errno == ENOENT` after `xf_lstat` to decide whether a destination is absent.
- **Impact**: Error diagnostics can report success for a failed stat, and callers that inspect `errno` can make decisions from an unrelated stale error.
- **Suggested fix**: Set an appropriate error such as `EIO` before returning `-1` for a cached-down mount.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Project-history item A5 (mount-state cache behavior)

### S1-010 — Natural sorting passes signed filename bytes to ctype

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/xfeutils.h:217-228` (`xf_comparenat`)
- **Evidence**: The comparator stores filename bytes in `char` variables and passes them directly to `isspace` and `isdigit`. Non-ASCII UTF-8 bytes can be negative when `char` is signed. The comparator is used for file and directory names, including `FileList` and `DirList` sorting.
- **Impact**: The ctype calls have undefined behavior for negative values other than `EOF`; sorting names containing non-ASCII bytes can behave differently across C libraries.
- **Suggested fix**: Convert each byte to `unsigned char` before calling the ctype functions.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/FileList.cpp:4545`; `src/DirList.cpp:347`

### S1-011 — Recursive path sizing can overrun caller buffers

- **Severity**: High
- **Category**: Stability
- **Location**: `src/xfeutils.cpp:1162` (`xf_pathsize`); callers at `src/Properties.cpp:2227,2259` and `src/XFileExplorer.cpp:6724,6728`
- **Evidence**: `xf_pathsize` appends `/` to the caller's mutable path and then copies each directory-entry name into the remaining suffix with `xf_strlcpy(ptr, dirp->d_name, strlen(dirp->d_name) + 1)`. It has no buffer-capacity argument or bounds check. The callers provide stack buffers of `MAXPATHLEN + 1` bytes; a valid directory path near `MAXPATHLEN` can need more space for a child name and terminator, and deeper recursion extends it further.
- **Impact**: Sizing or copying a deeply nested directory can write past the stack buffer and corrupt memory.
- **Suggested fix**: Replace the mutable fixed buffer with a dynamically sized path, or pass and enforce its capacity through every recursive call.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed High (S19 independent rubber-duck review; model identifier unavailable). The S1 review outcome was not recorded in this file, so S19 repeated it. The principal unchecked write is `src/xfeutils.cpp:1226`, before `lstat` can reject an overlong path; `src/Properties.cpp:2227,2259` and `src/XFileExplorer.cpp:6724-6728` declare the buffers and reach the function through Properties sizing and the Trash size calculation.
- **Related**: None

### S1-012 — Case-insensitive replacement can overwrite FXString storage

- **Severity**: High
- **Category**: Stability
- **Location**: `src/xfeutils.cpp:3371` (`xf_replacestring`) and `src/xfeutils.cpp:3413` (`xf_substitutecase`)
- **Evidence**: `xf_substitutecase` casts the `const char*` returned by `str.text()` to a writable pointer. When replacement text is longer than the match, `xf_replacestring` shifts and copies bytes in place and updates only the separate length variable; it does not allocate or resize the FXString storage. `RenameDialog` passes the user's replacement text to this function.
- **Impact**: A longer replacement during case-insensitive bulk rename can write beyond the string's allocation, corrupting the heap or crashing the application.
- **Suggested fix**: Build the result in a mutable, resizable string and perform each replacement through an operation that maintains its capacity.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed High (S19 independent rubber-duck review; model identifier unavailable). The S1 review outcome was not recorded in this file, so S19 repeated it. The unsafe writes are `src/xfeutils.cpp:3397-3408` on storage exposed at 3415; user text reaches them during the live rename preview (`src/RenameDialog.cpp:1796-1806`), before any rename is accepted.
- **Related**: `src/RenameDialog.cpp:576,587,616`

### S1-013 — Save-time free-space checks can block indefinitely on remote mounts

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/xfeutils.cpp:122` (`xf_getavailablespace`); caller at `src/WriteWindow.cpp:1264`
- **Evidence**: `xf_getavailablespace` calls `statvfs` synchronously on the target directory. `WriteWindow::saveFile` calls it directly before saving, on the GUI thread. Unlike the mount-probe helper, this call has no timeout or asynchronous execution.
- **Impact**: Saving from the editor to an unresponsive network or user-space mount can leave that editor window blocked without a bound; this finding is limited to the editor save path.
- **Suggested fix**: Perform the space check with a bounded, non-GUI-thread probe, or avoid a separate probe and report errors from the actual save operation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by independent code review: confirmed hang is limited to the editor save workflow)
- **Related**: S1-006; `src/xfeutils.h:507` (`xf_statvfs_timeout`)

### S1-014 — Trash deletion dates are adjusted by a fixed hour

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/xfeutils.cpp:845` (`xf_create_trashinfo`) and `src/xfeutils.cpp:2122` (`xf_deltime`)
- **Evidence**: The writer formats the current timestamp with `FXSystem::time("%FT%T", ...)`, while the reader subtracts one from the parsed hour and forces `tm_isdst` to zero before calling `mktime`. This fixed adjustment does not round-trip the stored date in UTC/standard-time zones and cannot correctly account for differing time zones or daylight-saving rules.
- **Impact**: Trash deletion times shown in the file list and Properties can be wrong, commonly by one hour.
- **Suggested fix**: Parse the stored local timestamp without a fixed-hour adjustment and let the platform apply the correct daylight-saving rule.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: `src/FileList.cpp:8307`; `src/Properties.cpp:875`

### S1-015 — Unreferenced core utility helpers remain

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/xfeutils.cpp:1084` (`xf_strlcat`), `src/xfeutils.cpp:2175` (`xf_hassubdirs`), `src/xfeutils.cpp:2259` (`xf_isgroupmember`), and `src/xfeutils.cpp:2344` (`xf_isreadable`)
- **Evidence**: The S0 unused-function report lists these helpers. Whole-repository search finds no active callers; the only `xf_hassubdirs` mention outside its declaration and definition is a commented-out call in `DirList.cpp`.
- **Impact**: Dead APIs increase the maintenance surface and obscure which utility functions are actually supported.
- **Suggested fix**: Remove the unused declarations and definitions if no external consumer is intended.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/audit/tools/gc-unused-functions.txt:204-208`

### S1-016 — Non-Linux executable-path lookup assumes `argv[0]` contains a slash

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/xfeutils.cpp:1663` (`xf_execpath`)
- **Evidence**: In the non-Linux branch, if `argv[0]` contains no `/`, the function returns the current working directory from `getcwd` as the executable directory. Launching the application by a bare name found through `PATH` therefore resolves its resource directory relative to the caller's working directory. The function is called with `argv[0]` in `main.cpp` and the companion application.
- **Impact**: On non-Linux builds, launching from `PATH` while in another directory can make bundled icons and other executable-relative resources fail to resolve.
- **Suggested fix**: Resolve the executable name through `PATH` when `argv[0]` has no slash, and check the `getcwd` result.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/main.cpp:615`; `src/XFileWrite.cpp:303`

### S1-017 — Empty paths are indexed before their first character

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/xfeutils.cpp:1306` (`xf_cleanpath`) and `src/xfeutils.cpp:1330,1364` (`xf_filepath`)
- **Evidence**: Each helper evaluates `in[in.length() - 1]` before checking whether the string is empty. `FXString::operator[]` does not bounds-check. Empty values can reach these helpers, including an empty command-line argument through `main.cpp:534` and a failed `xf_readlink` result through `FileList.cpp:7361`.
- **Impact**: Empty-path handling performs an out-of-bounds string access, invoking undefined behavior on those paths.
- **Suggested fix**: Return or handle empty strings before indexing.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: None

### S1-018 — Enabling logging after startup can write an orphan timing line

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/AppLogger.cpp:358,381`
- **Evidence**: `appStartupFinish` sets `startupWritten = true` before checking whether application logging is enabled. If logging is Off, it clears the buffered startup block and returns. `appStartupMark` later treats `startupWritten` as evidence that the block was written and appends milestones directly when logging is enabled. Preferences changes the level immediately, so turning logging on before the first search window is opened writes `first-search-window-shown` to `startup.log` without its header or earlier timing steps.
- **Impact**: `startup.log` can contain an isolated timing record that appears to belong to a startup block which was never recorded.
- **Suggested fix**: Track whether a startup block was actually written separately from whether startup has finished, and suppress or correctly initialize later milestones when it was not.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/XFileExplorer.cpp:6682`; `src/Preferences.cpp:4588`

### S1-019 — Captured command stderr can consume unbounded temporary storage

- **Severity**: High
- **Category**: Stability
- **Location**: `src/startupnotification.cpp:54-71,109-114`
- **Evidence**: Every `runcmd` launch creates and immediately unlinks a temporary file under `/tmp`, then redirects the child's standard error to it. The parent does not read the file until the child exits, and then reads at most 8 KiB. No limit is placed on the child's writes; a long-running command or a background descendant can keep the unlinked file open and continue growing it. If temporary-file creation fails, the external command is not launched.
- **Impact**: A noisy or long-running child can exhaust the temporary filesystem; subsequent launches and unrelated programs can fail for lack of space.
- **Suggested fix**: Capture stderr through a bounded, actively drained channel and discard or truncate output beyond the diagnostic limit; provide an explicit fallback if capture setup fails.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed High (S19 independent rubber-duck review; model identifier unavailable). The S1 review outcome was not recorded in this file, so S19 repeated it. Ordinary associated-file launches reach this path (`src/FilePanel.cpp:2410-2412`). The relevant test assertions are `tests/launch-error-regression.cpp:55-58`; they check that the path disappears, not that storage is bounded.
- **Related**: `tests/launch-error-regression.cpp:49-60`

### S1-020 — Launch-error capture loses stderr when the parent starts without it

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/startupnotification.cpp:54,66-71`
- **Evidence**: `mkstemp` can return descriptor 2 when the application starts with standard error closed. In the child, `dup2(fd, STDERR_FILENO)` is then a no-op, immediately followed by `close(fd)`, so the launched command has no standard error and its diagnostics cannot be captured.
- **Impact**: Launch-failure dialogs omit command diagnostics when Swordfish was started with file descriptor 2 closed.
- **Suggested fix**: Ensure the temporary descriptor is distinct from `STDERR_FILENO` before forking and redirecting.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/launch-error-regression.cpp`

### S1-021 — icons.h is not self-contained

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/icons.h:17-20`
- **Evidence**: The header includes `<functional>` but declares APIs using FOX types such as `FXbool`, `FXApp`, `FXuint`, `FXString`, and `FXSettings` without including their declarations. A targeted syntax-only compile of a translation unit containing only `#include "icons.h"` fails at `FXbool` and `FXString`; current users rely on including another FOX header first.
- **Impact**: Standalone inclusion of this header fails to compile and makes callers depend on fragile include ordering.
- **Suggested fix**: Include `<fx.h>` in `icons.h` or provide the required declarations there.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed by targeted g++ syntax-only probe
- **Related**: `src/Places.h:4-5`; `src/icons.cpp:15-18`

### S1-022 — Failed PNG decoding is treated as a successful icon load

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/icons.cpp:717-722` (`loadRedIcon`); `src/xfeutils.cpp:3193-3204` (`xf_loadiconfile`)
- **Evidence**: Both functions call `FXPNGIcon::loadPixels`, which returns a success boolean, but discard that result. They continue to scale/create and return the non-null icon; `loadAppIcons` judges each icon load by whether the returned pointer is non-null.
- **Impact**: If PNG decoding fails, the file can be treated as present, preventing the default-theme fallback and leaving a blank or invalid icon without the normal missing-icon status.
- **Suggested fix**: Check the decode result and treat failure like a missing icon, including releasing the partial object.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `/usr/include/fox-1.6/FXPNGIcon.h:57` documents the boolean `loadPixels` result.

### S1-023 — Custom bookmark icons are not reblended after theme changes

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/icons.cpp:496-505,814,1072`; `src/xfeutils.cpp:3193-3204`; `src/Places.cpp:1654-1656`
- **Evidence**: `xf_rememberblend` ignores icons whenever `recordBlends` is false. `loadAppIcons` enables recording only for its own initial icon load and disables it before returning. `xf_loadiconfile` defaults to blending icons and is also used later to create custom bookmark icons; these icons are therefore blended with their then-current list background but are absent from the reblend registry. `XFileExplorer::applyTheme` changes the palette and calls `xf_reblendicons`, which can update only registered icons; its panel refresh does not reload the bookmark list.
- **Impact**: After a live theme change, transparent custom bookmark icons can retain pixels blended for the old background and appear with a stale halo or patch.
- **Suggested fix**: Reblend or reload persistent custom icons when applying a theme, while ensuring tracking does not retain pointers to destroyed icons.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/XFileExplorer.cpp:4245-4278,5574-5584`; `src/Places.cpp:1905-1910`

### S1-024 — Device-symbol icon cache grows for every new theme color

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/icons.cpp:638-658` (`makeDeviceIcon`, `drawDeviceSymbol`)
- **Evidence**: `drawDeviceSymbol` stores every generated icon in a function-static map keyed by symbol, size, and exact background color. No entry is removed or replaced. Theme application can change the background color used by sidebar device buttons, so each distinct theme color creates additional `FXIcon` objects retained for the process lifetime.
- **Impact**: Repeatedly applying themes with different colors causes avoidable, cumulative memory growth.
- **Suggested fix**: Bound the cache to the current palette or evict and destroy icons for superseded colors.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/Places.cpp:414`; `src/XFileExplorer.cpp:4245-4278`

### S1-025 — Interrupted command-link updates can strand ownership state

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/swordfish-command-link.cpp:91-111` (`saveRecord`); `src/swordfish-command-link.cpp:162-207` (record and link updates)
- **Evidence**: `saveRecord` truncates the ownership record in place before writing its replacement, so interruption or a write error can leave a partial record. `readRecord` accepts arbitrary record contents, after which create/remove rejects any nonempty value different from the expected record and has no recovery path. Also, creating a record with `openat(... O_CREAT ...)` is not followed by `fsync(state)`, while the final `fsync(destination)` result is ignored.
- **Impact**: An interrupted or failed update can leave the helper unable to create or remove the link without manual root cleanup. A crash can also preserve the system-wide symlink but lose its ownership-record directory entry, leaving an orphan that the helper refuses to manage.
- **Suggested fix**: Make ownership-record updates crash-safe and recoverable (for example, atomic replacement with a separate stable lock), sync the state and destination directories, and report sync failures.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/run-command-link-regression.sh` exercises normal create/remove and conflict handling, but not interrupted record writes or directory-sync failures.

### S1-026 — The SMB scheme breadcrumb navigates to local root

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/PathLinker.cpp:106-171` (`PathLinker::setPath`); `src/PathLinker.cpp:263-287` (`PathLinker::onCmdLinkButton`)
- **Evidence**: `FileList::setDirectory` preserves a valid SMB server URI such as `smb://host` (`src/FileList.cpp:6039`; recognized by `RemoteDirectory::isServer` at `src/RemoteDirectory.cpp:677-688`). `PathLinker::setPath` splits that URI at `/` and creates the first button from `smb:/`. `onCmdLinkButton` unconditionally maps the first button (`ID_START_LINK`) to `/`.
- **Impact**: In breadcrumb mode at an SMB server location, clicking the visible `smb:/` button switches the file list to the local root instead of navigating to an SMB root.
- **Suggested fix**: Treat URI scheme/authority roots separately from local `/` when constructing and activating breadcrumbs, or render the scheme prefix as non-interactive text.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/FilePanel.cpp:1193` constructs the path linker from the live `FileList`; `src/RemoteDirectory.cpp:664-675` recognizes SMB server roots.
