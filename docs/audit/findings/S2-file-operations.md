# S2 findings: file operations core

Baseline: `69b03c20`.

### S2-001 — Regular-file copies can write into special destinations

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.cpp:1225-1230,1352-1353,1903-1924`; `src/OverwriteBox.cpp:44-78`
- **Evidence**: For a regular source, `copyrec` treats every non-directory destination as compatible and does not remove it. `copyfile` stages symlinks, but otherwise defaults `copy_intermediate` to `COPY_INTERMEDIATE_NEVER` and opens the destination with `O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC` without checking that it is a regular file. The overwrite dialog offers Replace for a destination identified as a special file.
- **Impact**: After the user explicitly chooses Replace, writing to a character or block device can corrupt that device's data; opening a FIFO can block. The operation also requires existing permission to write to the destination node.
- **Suggested fix**: Reject special-file destinations or safely replace the node itself; never pass them to the regular-file write path.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by independent rubber-duck reviewer; model identifier unavailable from task runtime: serious data-integrity hazard, but requires explicit Replace and existing permission, so Critical is not supported)

### S2-002 — Cross-filesystem directory copies can silently skip subtrees

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.h:35-39` (`inodelist`); `src/File.cpp:1723-1754` (`File::copydir`); `src/File.cpp:1884-1924` (`File::copyrec`)
- **Evidence**: `copydir` compares the source directory's `parentinfo.st_ino` against the inode list, but adds `linfo.st_ino` from the destination directory to that list. The list stores no device ID. When a source directory's inode number matches a destination ancestor's inode number on a different filesystem, `copydir` returns success without creating or copying that subtree.
- **Impact**: A directory copy can report success while omitting files and directories. Cross-filesystem moves can also leave a partially moved tree.
- **Suggested fix**: Track source directory identities as `(st_dev, st_ino)` pairs and compare those pairs when detecting recursion.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)

### S2-003 — Copying a directory leaves an added owner-write permission

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/File.cpp:1731-1732,1821-1851` (`File::copydir`)
- **Evidence**: Newly created destination directories use `parentinfo.st_mode | S_IWUSR` so children can be added. After recursion, `copydir` may restore the timestamp with `utime`, but never restores the source mode.
- **Impact**: A copied or cross-filesystem-moved directory that was not owner-writable becomes owner-writable at the destination.
- **Suggested fix**: Restore the intended source permissions on newly created directories after their contents are complete, while propagating any failure.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-004 — Directory-copy enumeration errors are treated as end of directory

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.cpp:1755-1819` (`File::copydir`)
- **Evidence**: The `readdir` loop exits on every null result and does not check `errno`; the subsequent `closedir` result is also ignored. An enumeration error is therefore followed by normal timestamp handling and a successful return.
- **Impact**: A copy can report success with only part of a directory tree copied. A cross-filesystem move may leave a partially moved source tree.
- **Suggested fix**: Clear and check `errno` around enumeration, treat read/close failures as operation errors, and avoid returning success for a partial copy.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)

### S2-005 — Symlink replacement deletes the old destination before creating the link

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/File.cpp:2568-2583` (`File::symlink`)
- **Evidence**: After overwrite confirmation, `File::symlink` removes an existing destination before calling `symlink`. If link creation fails, the old destination has already been deleted.
- **Impact**: A failed symlink operation can destroy the file, link, or folder the user chose to replace.
- **Suggested fix**: Create a temporary symlink first and atomically replace non-directory destinations only after creation succeeds; keep explicit directory replacement semantics separate.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified

### S2-006 — Recursive ownership and permission changes hide enumeration errors

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/File.cpp:2764-2800` (`File::rchmod`); `src/File.cpp:2956-2990` (`File::rchown`)
- **Evidence**: Both functions stop iterating when `readdir` returns null, but do not distinguish end-of-directory from an enumeration error. They then apply the requested change to the parent directory and return success if `closedir` succeeds.
- **Impact**: A recursive chmod or chown can silently leave some children unchanged while reporting success.
- **Suggested fix**: Check `errno` after enumeration and propagate the failure without reporting the recursive operation as successful.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-007 — File deletion keeps directory-mode progress suppression globally

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/File.cpp:2022-2042,2128-2132` (`File::remove`)
- **Evidence**: `ISDIR` is a function-static flag set to true when any directory deletion starts and is never reset. The file-deletion path guards progress-timeout checks, event processing, cancellation, and label updates with `if (!ISDIR)`.
- **Impact**: After the process deletes any directory, later file-only deletions skip their per-file progress and cancellation processing, including in separate `File` instances.
- **Suggested fix**: Make this state local to the top-level recursive deletion operation and restore it on every exit path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-008 — Copy success ignores output close errors

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/File.cpp:1553-1574` (`File::copyfile`)
- **Evidence**: The success path ignores the return value of `close(dst)`. With the default `COPY_INTERMEDIATE_NEVER` and verification disabled, `fdatasync` is not called before close; a delayed writeback error reported by close is therefore discarded and the copy can return success.
- **Impact**: A destination with failed or incomplete writes can be reported as a successful copy.
- **Suggested fix**: Check and report `close` failures before marking the copy complete; ensure staged copies do not get committed after a close error.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-009 — Transfer request size is checked after serialization

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/Transfer.cpp:43-44,349-399,1208-1232`
- **Evidence**: `TransferManager::start` creates and unlinks a temporary request file before calling `writeRequest`. `writeRequest` serializes every item and setting before checking the final file size against `maxRequestSize` (64 MiB).
- **Impact**: A large selection can write substantially more than the configured request limit to an unlinked temporary file before it is rejected, potentially exhausting the temporary filesystem.
- **Suggested fix**: Track the serialized size and reject before each write that would exceed the limit, or preflight the complete request size before writing it.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-010 — JAR classification captures an unbounded manifest synchronously

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/Execution.h:60-68,75-78`; `src/xfeutils.cpp:3105-3127`; callers include `src/FilePanel.cpp:7410` and `src/FileSearch.cpp:1975`
- **Evidence**: For a ZIP-format `.jar`, `xf_executionKind` runs `unzip -p` to read `META-INF/MANIFEST.MF` through `xf_getcommandoutput`. That helper calls `popen`, appends every output line to an `FXString` until EOF, and has no output limit or timeout. `xf_administratorActionAvailable` invokes this classifier while building file-operation menus; `xf_executeFile` also classifies the file before `executionCommand` classifies it again.
- **Impact**: A selected JAR with a very large manifest can block the GUI while its full uncompressed contents are captured in memory, potentially exhausting memory. Repeated classification can repeat the synchronous extraction.
- **Suggested fix**: Read only the required `Main-Class` metadata with strict output and time bounds, and avoid repeating the extraction for the same operation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified

### S2-011 — Archive progress parsing truncates filenames ending in OK

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ExtractProgress.cpp:73-77` (`itemName`)
- **Evidence**: After removing a recognized tool prefix, `itemName` unconditionally removes the final two characters whenever a line ends in uppercase `OK`; it does not check whether `OK` is a separate status token.
- **Impact**: During extraction or archive creation, an item named `BOOK` or `reportOK` is displayed as `BO` or `report` in the progress window.
- **Suggested fix**: Remove `OK` only when parsing a known extractor status suffix, rather than whenever the item text has those final characters.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-012 — Archive publication fallback can overwrite a concurrently created name

- **Severity**: High
- **Category**: Broken
- **Location**: `src/ArchiveDirectory.cpp:1266-1272` (`runExtraction`)
- **Evidence**: Publication first uses `renameat2(..., RENAME_NOREPLACE)`. When the filesystem/kernel reports `EINVAL` or `ENOSYS`, the fallback checks the destination with `fstatat` and then calls ordinary `renameat`. A concurrent process can create the destination between those calls; `renameat` can then replace that file (or an empty directory) without the normal conflict dialog.
- **Impact**: On filesystems that require the fallback, extraction can silently destroy a destination created after the existence check, violating the no-overwrite behavior.
- **Suggested fix**: Preserve atomic no-replace semantics on the fallback path, or fail safely and route the item through the normal conflict handling.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)
- **Related**: `PROJECT-HISTORY.md` §3.172 documents exclusive publication and normal conflict handling.

### S2-013 — Archive freshness checks miss same-size rewrites with restored mtime

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ArchiveDirectory.cpp:153-156` (`sameStamp`); `1491-1495`, `1968-1974`, `2126-2130`
- **Evidence**: `sameStamp` compares device, inode, size and nanosecond mtime, but not ctime. Rewriting an archive in place with the same size and restoring its previous mtime leaves every compared field unchanged even though its contents changed. The cached index can then be applied to the new archive contents.
- **Impact**: A stale member name or ordinal can be used to extract the wrong data, or the archive listing and extracted contents can disagree.
- **Suggested fix**: Include ctime (seconds and nanoseconds) in the stamp comparisons and invalidate/rebuild the index when it changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-014 — Worker-thread creation failures escape archive UI paths

- **Severity**: High
- **Category**: Stability
- **Location**: `src/ArchiveDirectory.cpp:858-869` (`startJob`); `1593-1605` (`ArchiveProgress::begin`)
- **Evidence**: Both paths construct and detach a `std::thread` without handling `std::system_error`. The index path has already assigned `archive.job` and changed the archive state to `LOADING`; the extraction path has already created its staging directory. The exception has no catch in the application source and can escape the GUI event dispatch.
- **Impact**: If the system cannot create a thread, the application can terminate; the extraction staging directory can also be left behind.
- **Suggested fix**: Catch thread-start failures, restore the archive state or remove the staging directory, and report the failure through the existing UI error path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)

### S2-015 — Cancellation does not stop archive publication or conflict handling

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ArchiveDirectory.cpp:1237-1284` (`runExtraction`); `1738-1748` (`onCmdCancel`); `2162-2165`, `2185-2188`
- **Evidence**: The publication loop does not check `x.cancel` between top-level items. If Cancel is clicked after publication begins, the worker can continue moving every staged item. After the progress dialog returns, both `extract` and `extractAll` call `moveConflicts` for any finished job with conflicts, without checking whether the result was `CANCELLED`.
- **Impact**: A cancelled extraction can continue writing files and can show overwrite/merge prompts after the user has cancelled.
- **Suggested fix**: Check cancellation during publication and do not start conflict resolution after a cancelled result; report and refresh any partial output already published.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified

### S2-016 — ARCHIVE_RETRY can publish an incomplete archive index as ready

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ArchiveDirectory.cpp:469-470,566-570,1013-1024`
- **Evidence**: `buildIndex` continues only for `ARCHIVE_OK` and `ARCHIVE_WARN`, and sets a diagnostic only for `ARCHIVE_FATAL` or `ARCHIVE_FAILED`. If `archive_read_next_header` returns `ARCHIVE_RETRY` (documented by the installed libarchive header as “Retry might succeed”), the loop ends without a diagnostic. `ArchiveQueue::onPoll` can consequently publish the members accumulated so far as `READY`.
- **Impact**: A transient retry result can leave an archive displayed as complete while its index contains only a prefix, or no members.
- **Suggested fix**: Retry `ARCHIVE_RETRY` with a bounded policy or fail the index with a diagnostic; do not mark a partial index ready.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified

### S2-017 — Directory timestamp restoration errors are ignored

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ArchiveDirectory.cpp:1248-1257` (`runExtraction`)
- **Evidence**: The return value from `utimensat` is ignored while restoring extracted directory timestamps. File timestamp restoration uses checked `futimens` at line 1204, but a directory timestamp failure is not added to the extraction errors and does not affect the result.
- **Impact**: Extraction can report success even when directory mtimes were not restored.
- **Suggested fix**: Check `utimensat` and report its failure through `x.fail`, consistent with file timestamp handling.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

### S2-018 — Archive path traversal variable shadows its parameter

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/ArchiveDirectory.cpp:935` (`resolve`)
- **Evidence**: The `resolve(..., FXbool start)` parameter is shadowed by a local `size_t start`. S0's `-Wshadow` build recorded this warning.
- **Impact**: The warning adds noise to compiler diagnostics and makes the distinct path-traversal offset and startup flag harder to distinguish.
- **Suggested fix**: Rename the local offset variable.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 lead in `docs/audit/tools/S0-summary.md`.
