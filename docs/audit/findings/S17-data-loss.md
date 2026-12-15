# S17 — independent second read: data loss

Baseline `69b03c20`. The S17 reader (`gpt-6.3-astra`) differed from the
readers recorded in local session usage for S2–S4. Evidence comes from
static application traces and an isolated FOX widget check for S17-008,
not end-to-end reproductions.

**24 findings: 3 Critical, 8 High, 13 Medium.** Independent reviewer
`claude-opus-5.5` checked the 22 initially Critical or High findings
against RC1. The individual verdicts confirm four ratings and lower 18;
none disputes the underlying behaviour. These totals use the per-ID
verdicts because the reviewer's summary counts did not match its table.
The two original Medium findings (009 and 024) were not submitted.

All three Critical findings are in swfw: dismissing an overwrite prompt
can authorize replacement (019), a failed save can still discard the
buffer (020), and Replace Next followed by Replace All can corrupt text
(023). The comparison below separates earlier findings from new cases.

### S17-001 — Replacing a containing folder can delete the input itself

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.cpp:1960-2015,1896-1924,2294-2389`
- **Evidence**: Copy To or Move To accepts a writable folder (`src/FilePanel.cpp:3974-4004,4172-4258`).
  For a file `work/notes/notes` and destination `work`, the final target is
  `work/notes`. It is neither identical to the file nor below it. The
  conflict dialog warns of deleting the folder but also offers to replace
  it with the source (`src/OverwriteBox.cpp:63-67`). With overwrite
  confirmation off, replacement is automatic (`src/File.cpp:476,940-943`).
  Both paths recursively remove that folder before opening or renaming
  the file inside it. The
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
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  unusual name and containment combination, with a deletion warning by default).
- **Related**: S17-002

### S17-002 — Replace can write inside a linked folder instead of replacing the link

- **Severity**: High
- **Category**: Broken
- **Location**: `src/File.cpp:1891-1924,1194-1206,1225-1234,1352-1353`
- **Evidence**: A regular incoming file can conflict with a symbolic link
  to a folder at the final name, during a merge, a top-level copy or an
  `EXDEV` move (`src/File.cpp:1987-2015,2323-2331,2483-2488`).
  `resolveConflict` compares the link itself (`:912-954`), and the
  dialog identifies it as a link
  (`src/OverwriteBox.cpp:45-47,63-72`). `copyrec` leaves the link in
  place. But `copyfile` tests the resolved entry with `xf_isdirectory`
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
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  overwrite requires a same-named child, otherwise the copy is misplaced).
- **Related**: Project history §3.143 (intended symlink replacement).

### S17-003 — A late output error can still authorize removal of the move source

- **Severity**: High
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
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  requires a write failure reported only at close, not during the write loop).
- **Related**: Project history §3.145 accepts the direct-overwrite limitation,
  not deletion of the source after a failed write.

### S17-004 — A directory read error looks like a complete copy

- **Severity**: Medium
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
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  uncommon mid-read failure, with the unread originals still available).
- **Related**: The size pass at `src/File.cpp:239-259` also cannot establish
  that enumeration finished.

### S17-005 — Deleting a folder disables later file-level cancellation

- **Severity**: Medium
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
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  deletion was already authorized and entering a subfolder still checks Cancel).
- **Related**: `src/File.cpp:636-642,795-805,3423-3445`

### S17-006 — Both Restore commands pass the restore flag as a byte count

- **Severity**: Medium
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
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  the restored contents survive in the wrong folder).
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
  between children. For example, clearing group write on a `0775`
  folder can turn a `0600` child into `0755`. Only Set should assign
  an identical mode.
- **Suggested fix**: Pass the command and mask down and compute the
  result against each included item's own mode.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (by `claude-opus-5.5`).
- **Related**: S17-008

### S17-008 — A disabled Files only filter can still cause recursion

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Properties.cpp:120-132,2350-2361,1508-1509,1590-1591`, `src/File.cpp:2664-2695,2862-2893`
- **Evidence**: Selecting Files only and then clearing Recursively disables
  the radio buttons but does not reset their separate data target.
  An isolated FOX 1.6 check under Xvfb used a check button and a radio
  button bound to an integer option. After an option update and the
  same enable/disable logic, `(recursive, enabled, checked, filter)`
  went from `(0,0,0,0)` to `(1,1,1,1)` to `(0,0,1,1)` (1 = Files only
  in the probe). This checked widget state, not filesystem changes.
  Properties passes the check states even when disabled (also `:1713-1714,1800-1801`).
  On a folder the non-recursive branches require **both** `!rec` and
  `!fileonly`. With Files only retained, the recursive helpers run instead.
- **Impact**: An actual mode or ownership change intended only for the
  folder can affect files below it and skip the folder. Conversely,
  a retained Folders only filter skips selected regular files in a
  mixed selection (`src/File.cpp:2631-2636,2826-2831`).
- **Suggested fix**: Make `rec` alone determine descent. Ignore recursive
  filters when it is false, including for individual file selections.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  needs a specific filter selection followed by clearing Recursively).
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

### S17-010 — A duplicate Trash name can change the destination directory

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/xfeutils.cpp:794-820`
- **Evidence**: The collision loop calls `rbefore('_')` on the full path,
  not the basename. For an occupied `data_store/Trash/files/report`,
  the first candidate becomes `data_1` beside `data_store`. The metadata
  writer still uses the original info directory and the new basename
  (`:848`). The direct Trash handlers pass that full candidate to `fmove`
  (`src/FilePanel.cpp:5032-5039`, `src/DirPanel.cpp:4994-5001`).
- **Impact**: With a writable parent the item can disappear from its original
  location without appearing in Trash. With an unwritable parent the move
  can fail instead, leaving orphan metadata if the record was written.
  The loop skips occupied candidates; it does not overwrite them.
- **Suggested fix**: Build each candidate from the immutable files directory,
  original basename and counter. Never split the parent path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  the move either fails or relocates the item without deleting its contents).
- **Related**: S17-011

### S17-011 — Trash proceeds without a usable restore record

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/xfeutils.cpp:825-873`, `src/FilePanel.cpp:5003-5010,5032-5039`, `src/DirPanel.cpp:4959-4966,4994-5001`
- **Evidence**: The panels discard the status of `xf_create_trashinfo`
  before moving. Even the worker, which checks the result
  (`src/Transfer.cpp:888-898`), receives zero if opening succeeded but
  writing or closing failed. A basename that fits in `files` may be too
  long with `.trashinfo` appended. Restore requires a readable `Path=`
  (`src/xfeutils.cpp:3795-3829`, `src/FilePanel.cpp:5190-5195`).
- **Impact**: The item can move successfully but lose its original location.
  Manual recovery of the contents may still be possible.
- **Suggested fix**: Require successful creation, writes and close before
  moving in every caller. Remove incomplete records and report the error.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  the original path can be lost but the payload is recoverable by hand).
- **Related**: S17-006, S17-010

### S17-012 — A tab in a filename can redirect permanent deletion

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FileList.cpp:8087,8113-8114,8757-8767,7246-7253,6691-6711`
- **Evidence**: An ordinary row puts the stored name directly into the
  tab-separated label. The operation path is rebuilt from field zero.
  For distinct files `report` and `report<TAB>draft`, the latter row
  therefore also yields `report`. Both the confirmation and deletion
  use this reconstructed path (`src/FilePanel.cpp:5341-5354,5407-5408,5547-5550`).
  The separate search path at `src/FileList.cpp:6737-6741` is not used
  for these rows.
- **Impact**: Selecting one file can delete its unselected sibling. The
  confirmation repeats the truncated name rather than identifying the
  original row.
- **Suggested fix**: Keep a separate unmodified operation path for every
  row and escape column delimiters for display only.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  requires both a tab and an existing sibling named exactly like the prefix).
- **Related**: S17-013

### S17-013 — Skip during inline rename retargets a search result

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FileSearch.cpp:1827-1834`, `src/FilePanel.cpp:4724-4734,4759-4776`
- **Evidence**: `File::rename` returns true on Skip, uses a local numbered
  destination on Rename and returns -1 on error (`src/File.cpp:2206-2237,2270-2287`).
  The caller takes any nonzero result as success and writes the requested
  target, not the actual path, into `searchPath` (`src/FileList.cpp:6716-6725`).
  The row subsequently resolves to that stored path (`:6699-6703,6737-6741`).
- **Impact**: After skipping a conflict the result now acts on the
  existing, unrelated destination. Choosing Rename instead can leave the
  actual numbered file unrepresented.
- **Suggested fix**: Return a distinct changed/skipped/error outcome and
  final pathname. Update the row only after an actual rename.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  data loss needs a later destructive action on the retargeted row).
- **Related**: S17-009

### S17-014 — Adding a cut selection can turn a prior Copy into Move

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/XFileExplorer.cpp:1813-1834,6902-6928`, `src/FilePanel.cpp:1652-1696,1500-1517`
- **Evidence**: Copy A, then add B with the additive Cut shortcut before
  an unlocked clipboard request. The two URIs share one `clipboard_type`,
  now Cut. The first request prepends `cut` to both. Paste dispatches
  both to Move (`:1799-1843,4005-4023,4254-4258`). If a previous request
  already inserted a `copy` header, that header instead survives the
  type change. The tree shares this state (`src/DirPanel.cpp:3622-3633,3764-3790`).
- **Impact**: A copied item may be removed from its original folder, or
  a cut item copied instead. The result depends on when the list was read.
- **Suggested fix**: Keep the operation separate from the URI list,
  serialize without mutating it, and refuse or explicitly confirm a
  change of operation when appending.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  operation depends on request order, but the data survives at the destination).
- **Related**: The ordinary clipboard update locks serialization at
  `src/FilePanel.cpp:9924,10017`.

### S17-015 — External extraction overwrites existing files without asking

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:7866-7899,8227-8269,8348-8353,8404-8438,8508-8542`
- **Evidence**: Drop, Extract To, Extract to Folder and Extract Here
  request automatic replacement, for example `unzip -o`. Single-stream
  `zstd -df` also forces replacement of an existing decompressed file
  (`src/FilePanel.cpp:8217,8394,8498`). Creating the
  named folder accepts `EEXIST`. `File::extract` checks the directory,
  then `ExtractProgress` runs the command there (`src/File.cpp:2997-3021`,
  `src/ExtractProgress.cpp:166-195`). There is no File conflict dialog in
  that path. Extract as Archive is a separate implementation (`:8310`
  in `FilePanel.cpp`).
- **Impact**: Extracting a ZIP again can silently replace local edits.
  Failure or cancellation does not roll back files already replaced.
- **Suggested fix**: Extract to staging and use the existing conflict
  workflow before publishing, including when a proposed folder exists.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  silent loss of edits requires an existing file at an extractor output name).
- **Related**: Project history §3.164; S17-017

### S17-016 — Single-stream archive commands use the input as the output template

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FilePanel.cpp:7984-8017,8038-8070,8190-8225,8257-8269,8384-8403,8488-8507`
- **Evidence**: For `.gz`, creation passes the selected input to gzip,
  not the dialog's output name. Extraction passes the absolute archive
  path to gunzip without requesting a separate output. Changing the
  working directory (`src/ExtractProgress.cpp:187-195`) does not change
  the absolute operand. `File::archive` only substitutes a staged name
  when the requested name is present in the command (`src/File.cpp:3068-3077`).
- **Impact**: The tool can replace its input with a compressed or
  decompressed sibling while the user-selected output is absent. This
  is not necessarily irreversible loss of the contents.
- **Suggested fix**: Keep the original, send the single stream to the
  explicitly chosen staged output, and reject multiple sources for one
  stream. Verify the actual output before declaring success.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  the transformed contents survive under another name. Forced overwrite
  by zstd is counted under S17-015).
- **Related**: `src/ArchInputDialog.cpp:50` (“New archive name”); S17-015.

### S17-017 — Edit a Copy can open the pre-existing file after Cancel

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ArchiveDirectory.cpp:1261-1278,1734,1753-1775,2162-2172`, `src/FilePanel.cpp:8146-8155`
- **Evidence**: A conflict alone qualifies as extraction success before
  the conflict is resolved. `moveConflicts` is void; cancelling the move
  only breaks its loop, then staging is removed. `extract` returns the
  original success. Edit a Copy opens the requested target, even after
  Cancel, Skip or a successful move to a different numbered name.
- **Impact**: The editor can present the user's previous file as the
  extracted copy. Saving changes would modify the wrong document.
- **Suggested fix**: Propagate the final conflict outcome and actual
  destination. Open the editor only for a successfully placed copy.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  opening the wrong document does not itself overwrite it).
- **Related**: Project history §3.165; `extractAll` also ignores conflict
  outcomes (`src/ArchiveDirectory.cpp:2185-2195`).

### S17-018 — The editor's file chooser offers a root action it cannot handle

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/FileDialog.cpp:1102-1114,1175-1185`, `src/MessageBox.cpp:281-292,384-397`
- **Evidence**: Failed New Folder or New File from a chooser can present
  the root button by default. Its handler unconditionally requests the
  current file panel from `mainWindow` (`src/XFileExplorer.h:440-443`).
  The standalone editor links those dialogs (`src/Makefile.am:92-126`)
  but initializes `mainWindow` to null (`src/XFileWrite.cpp:42`); only
  the file manager sets it (`src/main.cpp:642`).
- **Impact**: Choosing this button from a Save As chooser can crash the
  editor with unsaved work. The initial creation error alone is not the
  crash.
- **Suggested fix**: Offer the action only when the owner supplies a
  file-manager launch handler. Keep an ordinary error dialog in swfw.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: High to Medium;
  requires a creation failure in the chooser followed by the root action).
- **Related**: `src/WriteWindow.cpp:1806-1813,1867-1876`

### S17-019 — Closing the overwrite question authorizes Save As

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1814-1823,1877-1885`
- **Evidence**: Both overwrite checks reject only `BOX_CLICKED_NO`.
  `question` passes title and border options, but the owner-based
  constructor adds `DECOR_CLOSE` (`src/MessageBox.cpp:216-222,560-568`).
  Close and unconsumed Escape dispatch Cancel (`src/DialogBox.cpp:167-180,491-492`),
  mapped to `ID_CLICKED_CANCEL` (`src/MessageBox.cpp:37-38,375-378,502-504`).
  The modal result is 4, not No (2) or Yes (1) (`src/MessageBox.h:23-26`).
  The caller proceeds to open the existing file for truncating write.
- **Impact**: Dismissing the question without choosing Yes can replace
  another document, both from Save As and while closing an untitled edit.
- **Suggested fix**: Require explicit Yes for both paths; keep the
  document open for every other response.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by `claude-opus-5.5`).
- **Related**: S17-020, S17-021

### S17-020 — A failed save still permits closing or replacing the buffer

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1788-1826,1893-1905,1750-1769`
- **Evidence**: After Yes, `saveChanges` discards `saveFile`'s boolean
  result and returns true. Even a preflight refusal for insufficient space
  (`:1264-1279`) thus allows `close` to continue or a dropped file to
  replace the editor contents. Close All calls the same method via
  `src/XFileWrite.cpp:195-200`.
- **Impact**: The user gets an error but loses the unsaved version after
  acknowledging it. This does not depend on damaging the previous file.
- **Suggested fix**: Return `saveFile(file)` from the Yes branch. Only an
  explicit discard or successful save should allow the caller to proceed.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by `claude-opus-5.5`).
- **Related**: S17-021

### S17-021 — Saving truncates the only disk copy before preparing output

- **Severity**: High
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1282-1326`
- **Evidence**: FOX 1.6 `FXIO.h:95,102` defines Writing as
  `ReadWrite|Create|Truncate`. Opening precedes allocation and text
  extraction. Allocation failure leaves the destination empty; a short
  `writeBlock` leaves a prefix. No close result is checked before
  `undolist.mark()` declares a clean buffer (`:1165-1167`).
- **Impact**: Saving can destroy the previous version even when the editor
  detects the failure. A late error may also leave no unsaved prompt.
- **Suggested fix**: Prepare the bytes first, fully write and close a
  sibling temporary file, preserve intended metadata and link semantics,
  then commit the replacement before marking the buffer clean.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  detected write failures leave a modified buffer available for Save As
  unless S17-020 discards it. A late close error can still go unnoticed).
- **Related**: S17-020

### S17-022 — A partial load becomes a clean document at the original path

- **Severity**: High
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1172-1207,1224-1253,1831-1838`
- **Evidence**: `FXFile::size()` returns `FXlong` (FOX 1.6 `FXFile.h:78`),
  narrowed to `int`. The single read only rejects a negative count.
  With a 32-bit `int`, sizes from 2 GiB to just below 4 GiB narrow to
  negative values on this build and normally fail allocation. A file
  of 4 GiB plus 100 bytes instead narrows to 100. That case or a
  positive short read installs only a prefix, sets the filename
  and marks it clean. Save writes the current buffer length (`:1261,1306`).
- **Impact**: An ordinary edit and Save after that load can permanently
  discard the unread suffix. Opening alone does not modify the disk file.
- **Suggested fix**: Reject unrepresentable sizes before narrowing. Loop
  until the intended input is complete, failing before replacing the old
  buffer on error or premature EOF.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by `claude-opus-5.5`: Critical to High;
  requires a short read or a size that wraps to a usable count, then a save).
- **Related**: S17-021

### S17-023 — Replace Next mixes live match positions with stale text

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:2274-2279,2292-2312,2317-2342`
- **Evidence**: The buffer and length are captured once before the dialog
  loop. Replace Next modifies the editor and repeats the loop. Subsequent
  searches use the edited text but substitution and Replace All's
  intervening spans still use the original snapshot. For example, replace
  the first `a` with `XX` in `a a-a`, then choose Replace All for `a`.
  The live separator is now at byte 4, where the snapshot has `a`.
- **Impact**: Even a literal replacement can change unrelated characters
  between matches. Saving persists the corruption. If the live text
  grows enough, the copied span can also extend past the original
  snapshot. Undo helps only if the user notices the change.
- **Suggested fix**: Obtain a fresh text snapshot for each accepted dialog
  action, keeping the search, substitution and span copies on one version.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by `claude-opus-5.5`).
- **Related**: `src/WriteWindow.cpp:2329-2339`

### S17-024 — Root-window launch errors leave the busy cursor active

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:6500,6554-6569,6617-6633`, `src/MessageBox.cpp:391,423-428`
- **Evidence**: The main action begins a wait, returns without ending
  it on failure to enter the current directory and starts a second wait
  on failure to return to the starting directory. The error-dialog action
  also starts a second wait when the selected launcher is missing.
- **Impact**: The application can still look busy after the error is
  dismissed. This is not evidence that a file operation is still running.
- **Suggested fix**: Balance the original wait on every exit, preferably
  with one scoped guard per action.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S17-018

## Comparison after the independent pass

The observations above were committed through `84f0de07` before opening
the earlier reports. These are **not 24 additional defects** for S19.
The table uses the first-pass IDs even where severity differs. S19 should
reconcile the ratings rather than automatically replacing earlier ones.
In particular, S4-016 and S12-003/004 were Critical; S17-015 and
S17-021/022 are High. S17-004, 006, 013, 016 and 018 are Medium where
the corresponding earlier reports rated them High.

| S17 | Earlier reports | Consolidation notes |
|---|---|---|
| 001 | [S2-005](S2-file-operations.md) | Related removal-before-creation pattern, but loss of the input itself is a separate case. |
| 002 | [S2-001](S2-file-operations.md) | Different outcome: an ordinary file inside a linked directory, not a special destination. |
| 003 | [S2-008](S2-file-operations.md) | S2 rated the missed close error Medium. S17 follows the false success through removal of the move source. |
| 004, 005 | [S2-004, S2-007](S2-file-operations.md) | Same enumeration and cancellation defects. S2 rated the latter Low; S17 weighs the inability to interrupt permanent deletion. |
| 006 | [S4-011](S4-file-panel.md), [S6-010](S6-tree.md) | One argument error in two callers. |
| 007, 008 | [S2-006](S2-file-operations.md), [S11-003](S11-dialogs.md) | Distinct from enumeration failure and unchanged multi-selection defaults: wrong per-child mask calculation and unintended descent. |
| 009 | [S4-009](S4-file-panel.md) | Different consumer of the missing final-name result: Undo, not the search row. |
| 010 | [S3-022](S3-file-list.md) | S3's Low covers display and basename changes. An underscore in a parent can put the payload outside Trash; the earlier restore qualification does not cover this case. |
| 011 | [S4-010](S4-file-panel.md), [S6-009](S6-tree.md), [S3-013](S3-file-list.md) | S4 rated this High; S6 rated it Medium given manual recovery. Group the shared writer and its callers, including the worker's missed buffered write failures. |
| 012 | [S3-006](S3-file-list.md) | S3 already noted permanent deletion. Review reduced S17's initial Critical to High, matching S3. |
| 013 | [S4-009](S4-file-panel.md) | Same search-row update after an ambiguous rename result, independent of label parsing. |
| 014 | [S4-003, S4-004](S4-file-panel.md), [S6-006, S6-008](S6-tree.md) | Related shared clipboard state; mixed additive actions can change the operation even without a headerless external paste. |
| 015, 016 | [S4-016, S4-015](S4-file-panel.md) | Same external extractor and single-stream issues respectively. S4's command probe was not repeated. |
| 017 | [S2-015](S2-file-operations.md) | Separate cancellation point: conflict dialog after staging, not progress cancellation during publication. |
| 018 | [S11-001](S11-dialogs.md) | Same swfw crash; S11 has runtime evidence. |
| 019 | [S12-002, S12-003](S12-search-text-commands.md) | Separate decision error before writing. Can occur even when saving succeeds. |
| 020–023 | [S12-002 through S12-005](S12-search-text-commands.md) | Same four editor failures, in order. Keep S12-006 separately: even with a fresh snapshot, `src/WriteWindow.cpp:2300-2312` advances the unchanged-span start as well as the search cursor on an empty match. |
| 024 | [S5-011](S5-main-window.md), [S11-014](S11-dialogs.md) | Same two unbalanced waits, grouped here. |

### Evidence boundaries

- The transfer checks covered the worker route, including file-list, tree
  and tab drops (`src/FileList.cpp:1951-1956,2184-2192`,
  `src/DirList.cpp:800-809`, `src/TabButtons.cpp:1524-1535`).
  `src/File.cpp:2491` requires exactly 1, not any nonzero result (S0 lead).
  S17-003 concerns a false success **before** that comparison.
- The default direct-write trade-off is intentional (history §3.145).
  Cancelling an ordinary direct overwrite cannot restore previous bytes.
  This is not counted as an additional finding.
- Empty Trash checks each removal before proceeding to the next folder
  (`src/XFileExplorer.cpp:6780-6811`). The unavailable-Trash fallback
  rechecks the selection and identities (`src/xfeutils.cpp:3592-3635`).
  Neither substitutes for validating the normal Trash metadata write.
- `tests/search-window-regression.cpp:1365-1384` checks both filenames
  after conflict Rename, not Undo or the resulting search row.
  `tests/archive-folder-regression.cpp:525-550` checks preserved contents
  on Cancel and a numbered copy on Rename, not what Edit a Copy opens.
  No Swordfish build, elevated launch or suite rerun in S17.
