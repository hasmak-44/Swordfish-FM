# S12 - Search, text and commands

Baseline: `69b03c20` (0.0.5 RC1). Started 15 December 2026, 10:20 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage

- Read `FileSearch.cpp/.h` and `SearchEngine.cpp/.h` in full. Checked action
  delegation, navigation and folder-scan cancellation callers.
- Read `WriteWindow.cpp/.h`, `XFileWrite.cpp/.h`, `TextWindow.cpp/.h`,
  `CommandWindow.cpp/.h`, `HistInputDialog.cpp/.h`, `ArchInputDialog.cpp/.h`,
  `Preview.cpp/.h`, `PreviewWorker.cpp` and `DragPreview.h` in full.
- Caller checks, focused reproductions and independent review remain in progress.
- All locations below refer to the frozen baseline. Source-only conclusions
  are distinguished from runtime reproductions.

## Findings

### S12-001 - Starting a background search still stats its root on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/SearchEngine.cpp:671-690`; `src/FileSearch.cpp:1220-1268`
- **Evidence**: `FileSearch::startSearch`, invoked directly by the 250 ms
  debounce timeout and Search button, calls `SearchEngine::start`. That
  function calls `stat(query.root)` before creating the worker. The worker
  repeats root metadata/path resolution at `SearchEngine.cpp:359-372`.
  No slow-filesystem runtime probe was run.
- **Impact**: A search rooted on a slow or unavailable mounted filesystem can
  block the UI before the cancellable background search starts. Merely
  changing search text repeats the synchronous metadata lookup.
- **Suggested fix**: Validate only the path syntax on the GUI thread and
  return root-validation errors through worker progress; keep filesystem
  metadata access in the worker.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S12 search responsiveness; S0 test passes do not simulate slow mounts.

### S12-002 - Failed saves do not veto closing or replacing an edited document

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1788-1827,1751-1768,1893-1905`
- **Evidence**: `saveChanges()` ignores `saveFile(file)`'s return value and
  returns true after the user chooses Yes. Both `close()` and the file-drop
  handler use that boolean to decide whether to discard the current buffer.
  A frozen-source Xvfb probe loaded a writable fixture, edited it, made it
  read-only, chose Yes and acknowledged the save error:
  `save-failure before modified=1`,
  `modal=Unsaved Document`, `modal=Error`,
  `save-failure after accepted=1 modified=1`.
- **Impact**: Closing after a failed save discards the only copy of unsaved
  edits; dropping another document can replace the buffer after the same error.
- **Suggested fix**: Return the save result and leave the current window and
  buffer intact on every failure.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced; independent review pending)
- **Related**: S12-003.

### S12-003 - Saving truncates the original before allocation and successful writing

- **Severity**: High
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1258-1327`
- **Evidence**: `FXFile(file, FXFile::Writing)` uses
  `ReadWrite|Create|Truncate` (FOX 1.6 `FXIO.h:102`). It precedes allocation
  of the output buffer. A single `writeBlock` follows; allocation or write
  failure leaves the original truncated, and no checked flush/close protects
  the success path. A process-local file-size limit on a disposable fixture
  produced `partial-save saved=0 original-bytes=8 remaining-bytes=4`.
- **Impact**: Allocation failure, disk/quota exhaustion or a write error can
  destroy the previous on-disk document. The free-space precheck does not
  guarantee that the subsequent write succeeds.
- **Suggested fix**: Write and check a same-directory temporary file, preserve
  the intended permissions/link semantics, flush and close successfully, then
  publish it without discarding the old version on failure.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (reproduced; independent review pending)
- **Related**: S12-002; S17 should include editor saves in its data-loss reread.

### S12-004 - Large files can load as a silently truncated editable document

- **Severity**: High
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1171-1249`
- **Evidence**: `FXFile::size()` is narrowed to `int size`; a single read is
  accepted whenever `n >= 0`, without checking for a short read or an
  unrepresentable size. A sparse 4 GiB + 3 byte fixture containing `abc` at
  its start produced
  `large-load file-bytes=4294967299 loaded=1 editor-bytes=3`.
  The function sets `filenameset`, the original filename and a clean undo mark.
- **Impact**: The user sees an apparently complete document; editing and
  saving overwrites the original with only the loaded prefix.
- **Suggested fix**: Reject sizes outside the widget's supported range before
  narrowing; perform checked reads and do not expose a partial load as success.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (reproduced; independent review pending)
- **Related**: S12-003.

### S12-005 - Replace Next substitutes from a stale copy after the first edit

- **Severity**: High
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:2259-2343`
- **Evidence**: The replacement handler snapshots `buffer` and `length` once
  before its modal loop. Subsequent `findText` offsets refer to the modified
  editor, but `FXRex::substitute` still reads the original buffer. Two Replace
  Next operations for `a` with `aa&` on `a a` produced
  `replace-next expected='aaa aaa' actual='aaa aa'`.
- **Impact**: Repeated replacement with captured/matched text inserts wrong
  content; switching to Replace All within the same invocation also uses stale
  bytes and offsets, potentially reading beyond the original snapshot.
- **Suggested fix**: Refresh the snapshot and its length after each edit, or
  obtain every substitution span from the current editor text.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced; independent review pending)
- **Related**: S12-006.

### S12-006 - Replace All drops text following zero-width regex matches

- **Severity**: High
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:2292-2312`
- **Evidence**: For an empty match the search cursor `pos` is incremented,
  but that same cursor is the start of the next unchanged-text copy.
  Replacing `^|$` with `_` in `abc` produced
  `replace-zero expected='_abc_' actual='_bc_'`.
- **Impact**: A valid regex replacement silently removes unrelated document
  bytes. Advancing one byte can also split a UTF-8 character.
- **Suggested fix**: Keep separate search-progress and uncopied-text offsets;
  advance the search by a complete character without dropping its original
  bytes from the assembled result.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced; independent review pending)
- **Related**: S12-005.

### S12-007 - Printing interpolates a filename as shell syntax

- **Severity**: High
- **Category**: Security
- **Location**: `src/WriteWindow.cpp:1987-2028`
- **Evidence**: The print command is built as
  `"cat " + filename + " |" + printcommand + " &"` and passed to `system`.
  The filename is not quoted and there is no option terminator.
  `xf_hostcommand` restores the environment; it does not escape interpolated
  filenames. Source evidence only; no shell-injection probe was run.
- **Impact**: Ordinary spaces break printing; shell metacharacters in a
  document's filename are interpreted as commands with the editor's privileges.
- **Suggested fix**: Feed document bytes to the configured print command over
  a pipe, without placing the document path in shell syntax.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (independent review pending)
- **Related**: S12-008.

### S12-008 - Print ignores unsaved edits and has no useful job failure reporting

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:1987-2028`
- **Evidence**: The handler prints `cat filename`, not the current editor
  buffer, and does not save or prompt to save. A new untitled document has no
  backing file. The shell job runs in the background, and only `system < 0`
  is reported; printer/command failures are not observed.
- **Impact**: Print can output an old document version or nothing while
  appearing to have succeeded.
- **Suggested fix**: Print the current buffer and report the completed job's
  exit status and diagnostics.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S12-007.

### S12-009 - Undo memory accounting omits inserted text

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/WriteWindow.cpp:43-56,107-115,2114-2165`;
  `src/WriteWindow.h:226-230`
- **Evidence**: `FXTextCommand::size()` returns `sizeof(FXTextCommand)+ndel`;
  insert records allocate `nins` bytes and replacement records allocate
  `ndel+nins`. The nominal 1 MB trimming threshold therefore does not count
  inserted data. Probe: `undo inserted-bytes=2000000 reported-bytes=48`.
- **Impact**: Repeated large pastes can retain far more memory than the
  intended undo budget and eventually exhaust memory.
- **Suggested fix**: Include both deleted and inserted storage in record size
  accounting, using a representation that cannot overflow for supported text.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: The trim calls themselves are present and active.

### S12-010 - Archive format switching damages bz2/zst names and mishandles tar.xz

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ArchInputDialog.cpp:337-391,610-617,670-677`
- **Evidence**: Choosing bz2 or zst for a name already ending in that
  standalone suffix removes eight characters instead of leaving it unchanged.
  The tar.zst branch omits the tar.xz double-extension case.
  Frozen-handler probes printed:
  `archive-bz2 expected='document.bz2' actual='docu'`,
  `archive-zst expected='document.zst' actual='docu'`,
  `archive-xz-zst expected='document.tar.zst' actual='document.tar.tar.zst'`.
- **Impact**: Selecting a format unexpectedly changes or empties the basename,
  loses its extension, or adds a duplicate tar suffix.
- **Suggested fix**: Recognize the longest known suffix once and replace it
  using a format table; an already selected format must be a no-op.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: The large repeated suffix ladder is the source of these drifts.
