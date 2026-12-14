# S2 findings: file operations core

Baseline: `69b03c20`.

### S2-001 — Regular-file copies can write into special destinations

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/File.cpp:1225-1230,1352-1353,1903-1924`; `src/OverwriteBox.cpp:44-78`
- **Evidence**: For a regular source, `copyrec` treats every non-directory destination as compatible and does not remove it. `copyfile` stages symlinks, but otherwise defaults `copy_intermediate` to `COPY_INTERMEDIATE_NEVER` and opens the destination with `O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC` without checking that it is a regular file. The overwrite dialog offers Replace for a destination identified as a special file.
- **Impact**: Replacing a character or block device can write file bytes to the device; replacing a FIFO can block while opening it. This is especially dangerous when running with permissions to write to the special node.
- **Suggested fix**: Reject special-file destinations or safely replace the node itself; never pass them to the regular-file write path.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified

### S2-002 — Cross-filesystem directory copies can silently skip subtrees

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.h:35-39` (`inodelist`); `src/File.cpp:1723-1754` (`File::copydir`); `src/File.cpp:1884-1924` (`File::copyrec`)
- **Evidence**: `copydir` compares the source directory's `parentinfo.st_ino` against the inode list, but adds `linfo.st_ino` from the destination directory to that list. The list stores no device ID. When a source directory's inode number matches a destination ancestor's inode number on a different filesystem, `copydir` returns success without creating or copying that subtree.
- **Impact**: A directory copy can report success while omitting files and directories. Cross-filesystem moves can also leave a partially moved tree.
- **Suggested fix**: Track source directory identities as `(st_dev, st_ino)` pairs and compare those pairs when detecting recursion.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified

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
- **Verification**: Unverified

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
