# S17 — independent second read: data loss

Baseline `69b03c20`. Static evidence, not runtime reproductions. The first
pass records the decisions that can change user data before comparison with
the earlier reports. The examples describe ordinary file-manager operations.

### S17-001 — Replacing a containing folder can delete the input itself

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/File.cpp:1960-2015,1896-1924,2294-2389`
- **Evidence**: Copy To or Move To accepts a writable folder (`src/FilePanel.cpp:3974-4004,4172-4258`).
  For a file `work/notes/notes` and destination `work`, the final target is
  `work/notes`. It is neither identical to the file nor below it. The
  conflict dialog warns of deleting the folder but also offers to replace
  it with the source (`src/OverwriteBox.cpp:63-67`). Both paths recursively
  remove that folder before opening or renaming the file inside it. The
  worker checks source and destination parent identity, not containment
  (`src/Transfer.cpp:713-757,925-927`).
- **Impact**: Replace loses the original and cannot produce the promised
  replacement. This is not just loss of the previous destination.
- **Suggested fix**: Before destructive replacement, reject a destination
  directory that contains the source. Compare actual ancestor identities
  after resolving the final name; apply the same rule to link creation
  (`src/File.cpp:2549-2583`).
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S17-002

### S17-002 — Replace can write inside a linked folder instead of replacing the link

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/File.cpp:1891-1924,1194-1206,1225-1234,1352-1353`
- **Evidence**: In a folder merge a regular incoming file can conflict
  with a symbolic link to a folder. `resolveConflict` compares the link
  itself (`:912-954`), and the dialog identifies it as a link
  (`src/OverwriteBox.cpp:45-47,63-72`). `copyrec` retains it for staged
  replacement. But `copyfile` tests the resolved entry with `xf_isdirectory`
  (`src/xfeutils.cpp:2240-2244`, `src/xfeutils.h:575-603`), appends the
  source basename **again**, and only then tests for a link. There is no
  second conflict or identity check on that child.
- **Impact**: The link survives. An existing same-named file inside the
  linked folder can be overwritten without being the item approved for
  replacement. Staging still publishes to that child (`:1670-1683`).
- **Suggested fix**: Treat the `copyrec` destination as the final pathname
  in `copyfile`. Only the outer copy operation should expand a chosen
  destination folder.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Project history §3.143 (intended symlink replacement).

### S17-003 — A late output error can still authorize removal of the move source

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/File.cpp:1537-1585,1669-1701,2473-2512`
- **Evidence**: On the native write path, EOF without a loop error sets
  `ok = true`. With default direct output and verification off (`:1183,1225-1229`),
  there is no `fdatasync`, and `close(dst)` at `:1573` discards its result.
  A delayed write error reported only at close therefore leaves success
  intact. After `EXDEV`, `fmove` checks whether the source changed in the
  worker, not whether the output closed successfully, and removes the
  unchanged source.
- **Impact**: On a filesystem reporting writeback failure at close, the
  only complete copy may be deleted. This does not require an overwrite.
- **Suggested fix**: Check the output close result once, preserve the
  error, and require successful output finalization before publication or
  source removal. Sync before destructive cross-filesystem moves.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Project history §3.145 accepts the direct-overwrite limitation,
  not deletion of the source after a failed write.

### S17-004 — A directory read error looks like a complete copy

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.cpp:1746-1819,1856-1879,596-618`
- **Evidence**: `copydir` treats every null `readdir` result as end of
  directory. It neither clears `errno` immediately before the call nor
  checks it on null. For a copy it can go straight through timestamp
  handling to `true`. The worker sees no item error (`src/Transfer.cpp:967-982`);
  the clean completion path sets 100% without comparing the counts.
- **Impact**: A read error partway through enumeration can leave missing
  children with “Copy complete”. A move uses `rmdir`, not recursive
  deletion of the unread remainder; do not infer source loss there.
- **Suggested fix**: Distinguish EOF from a failed read per call, report
  the source folder and error, and propagate failure before finalization.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: The size pass at `src/File.cpp:239-259` also cannot establish
  that enumeration finished.

### S17-005 — Deleting a folder disables later file-level cancellation

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.cpp:2022-2045,2069-2095,2130-2164`
- **Evidence**: `ISDIR` is function-static. Opening a directory sets it
  true, and no return path resets it. All later non-directory removals
  in that process bypass both `processProgressEvents()` and the
  cancellation test, including those on a new `File` instance. A flat
  directory also has no further event check in its enumeration loop.
- **Impact**: A long permanent deletion of ordinary files can run to
  completion while a Cancel click waits unprocessed. This does not mean
  a click already handled by the dialog was ignored by the caller.
- **Suggested fix**: Keep the throttled event check and cancellation
  test independent of whether the label describes a folder or file.
  Use per-call state for the label.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/File.cpp:636-642,795-805,3423-3445`

### S17-006 — Both Restore commands pass the restore flag as a byte count

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:5238`, `src/DirPanel.cpp:5114`, `src/File.h:264-265`
- **Evidence**: Both calls pass `(pathname, origpathname, "", true)`.
  The fourth parameter is `sourcesize`, so it becomes 1; `restore` is
  sixth and defaults to false. If the original folder has been recreated,
  `src/File.cpp:2323-2331` appends the trash basename instead of treating
  the original path itself as the conflict.
- **Impact**: Restoring a folder can nest it under the recreated folder
  rather than offering the expected merge. The successful move removes
  its original restore information (`src/File.cpp:2467-2470`).
- **Suggested fix**: Pass `("", 0, 0, true)` after the two paths in both
  callers, or expose a named restore operation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Recursive moves already pass the sixth argument at
  `src/File.cpp:1773`.

### S17-007 — Recursive Add and Clear replace unrelated permission bits

- **Severity**: High
- **Category**: Broken
- **Location**: `src/Properties.cpp:1557-1591,1772-1801`, `src/File.cpp:2695,2704-2801`
- **Evidence**: Properties computes `m` once per top-level selection as
  `linfo.st_mode | mode` or `linfo.st_mode & ~mode`. Recursive calls pass
  that exact result through each level to `::chmod`; they read child
  metadata but never use its mode as the base for the operation.
- **Impact**: Clearing one bit can also erase unrelated differences
  between children, for example making executable and non-executable
  files alike. Only Set should assign an identical mode.
- **Suggested fix**: Pass the command and mask down and compute the
  result against each included item's own mode.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S17-008

### S17-008 — A disabled Files only filter can still cause recursion

- **Severity**: High
- **Category**: Broken
- **Location**: `src/Properties.cpp:120-132,2350-2361,1508-1509,1590-1591`, `src/File.cpp:2664-2695,2862-2893`
- **Evidence**: Selecting Files only and then clearing Recursively disables
  the radio buttons but does not reset their separate data target.
  Properties passes the check states even when disabled (also `:1713-1714,1800-1801`).
  On a folder the non-recursive branches require **both** `!rec` and
  `!fileonly`. With Files only retained, the recursive helpers run instead.
- **Impact**: An actual mode or ownership change intended only for the
  folder can affect files below it and skip the folder.
- **Suggested fix**: Make `rec` alone determine descent. Ignore recursive
  filters when it is false, including for individual file selections.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: S17-007

### S17-009 — Choosing Rename to keep both still blocks Undo

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/File.cpp:971-975,2234-2237,2270-2274`, `src/Transfer.cpp:878-881,950-965`
- **Evidence**: Conflict Rename switches to a free numbered destination.
  `File::rename` still records `overwritten = true`. For a worker move
  `previousTarget` describes the original conflicting name, so the
  worker sends a blocked record even when the move went to a free name.
  `src/XFileExplorer.cpp:5820-5833,5886-5905` blocks Undo for that step.
- **Impact**: Neither item was replaced, but Undo is unavailable for
  the operation, including otherwise reversible items in the batch.
- **Suggested fix**: Return the actual destination and replacement outcome
  from conflict handling to the history producer; record the final identity.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/OverwriteBox.cpp:73-85` (“Rename keeps both”).
