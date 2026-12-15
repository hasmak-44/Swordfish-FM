# S12 - Search, text and commands

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, 10:20-10:33 UTC.
Audit only: no application, test, build or packaging changes.
Final: **25 findings: 5 Critical, 2 High, 12 Medium, 6 Low**.

## Coverage

- Read `FileSearch.cpp/.h` and `SearchEngine.cpp/.h` in full. Checked action
  delegation, navigation and folder-scan cancellation callers.
- Read `WriteWindow.cpp/.h`, `XFileWrite.cpp/.h`, `TextWindow.cpp/.h`,
  `CommandWindow.cpp/.h`, `HistInputDialog.cpp/.h`, `ArchInputDialog.cpp/.h`,
  `Preview.cpp/.h`, `PreviewWorker.cpp` and `DragPreview.h` in full.
- Caller checks and focused reproductions are complete. Independent
  code-review verified S12-002 through S12-007 and S12-011: all seven
  confirmed; S12-003 through S12-006 raised from High to Critical for data
  loss/corruption. No findings disputed. Reviewer model identifier unavailable.
  Review was source-based, not an independent rerun of the probes.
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
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable). The save-failure result is discarded on both close and drop.
- **Related**: S12-003.

### S12-003 - Saving truncates the original before allocation and successful writing

- **Severity**: Critical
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
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable), raised from High to Critical: existing file contents are
  destroyed before the new version is safely written.
- **Related**: S12-002; S17 should include editor saves in its data-loss reread.

### S12-004 - Large files can load as a silently truncated editable document

- **Severity**: Critical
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
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable), raised from High to Critical: the apparently complete prefix
  can overwrite the original through normal Save.
- **Related**: S12-003.

### S12-005 - Replace Next substitutes from a stale copy after the first edit

- **Severity**: Critical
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
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable), raised from High to Critical for silent document corruption.
- **Related**: S12-006.

### S12-006 - Replace All drops text following zero-width regex matches

- **Severity**: Critical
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
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable), raised from High to Critical for unintended deletion of text.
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
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable). Requires printing the named document, not merely opening it.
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
  `src/WriteWindow.h:232-233`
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

### S12-011 - Closing the last startup-created editor leaves a dangling SIGCHLD target

- **Severity**: High
- **Category**: Stability
- **Location**: `src/XFileWrite.cpp:379-423`;
  `src/WriteWindow.cpp:1129-1151,1655-1667,1893-1905`
- **Evidence**: Each command-line document registers SIGCHLD on its own
  `WriteWindow`, replacing the previous signal target. Closing that window
  neither removes nor reassigns the registration. New windows do not register
  it. A frozen-object Xvfb probe created two windows, registered the second
  as in startup, closed it through `close(true)`, then allowed an ordinary
  short-lived child to finish. Output:
  `signal-target window closed; dispatching child completion`, followed by
  `Program received signal SIGSEGV, Segmentation fault.`
  GDB's top frames were `FX::FXApp::getNextEvent` and `FX::FXApp::runOneEvent`.
- **Impact**: With another editor window still open, a later child exit can
  crash the editor and lose that window's unsaved edits.
- **Suggested fix**: Own the SIGCHLD handler on the application, whose lifetime
  encloses all document windows, rather than on a replaceable document.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (independent code-review; model identifier
  unavailable). The affected sequence keeps another document window alive.
- **Related**: Distinct from S5-009's broad child-reaping behavior.

### S12-012 - Idle commands keep the GUI event loop busy

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/CommandWindow.cpp:282-284,328-355`
- **Evidence**: A running child causes `ID_WATCHPROCESS` to re-add itself as
  a chore, even when there is no output. There is no delay or descriptor
  readiness subscription. A frozen command window running only `sleep 0.3`
  through the normal FOX event loop printed
  `idle-command iterations=33926 wall-ms=322.1 cpu-ms=255.2`.
- **Impact**: A sleeping or long-running command uses most of a CPU core
  merely to poll its status and empty output pipe, including hidden Custom
  Action windows.
- **Suggested fix**: Watch pipe readiness with FOX input notifications and
  use the central child harvester or a bounded timer for completion.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: History 3.31 intentionally retains hidden command windows until
  successful completion; it does not require busy polling.

### S12-013 - Window-manager close, Escape and Enter hide self-owned command windows

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/CommandWindow.cpp:48-56,205-222,416-434,462-468`;
  `src/DialogBox.cpp:160-211`
- **Evidence**: Only `ID_CLOSE` maps to the self-deleting handler. WM close
  inherits `DialogBox::onClose`; Escape and Enter explicitly send the base
  `ID_CANCEL`/`ID_ACCEPT`, which only hide. After a command completed, sending
  its normal `SEL_CLOSE` printed
  `command-wm-close shown=0 still-root-child=1`.
  Visible command windows are not kept by their callers for later reopening
  (`XFileExplorer.cpp:6405-6409`, `File.cpp:3388-3409`).
- **Impact**: Closing the window through standard window controls retains the
  object, text and resources for the app's lifetime. During execution Escape
  hides it rather than invoking the button labelled Cancel, leaving the user
  without its output or cancellation control.
- **Suggested fix**: Route all close paths through one explicit lifetime
  policy; make cancellation and detach/continue behavior distinct and consistent.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: S11-011 has the same base-message mismatch in Properties.

### S12-014 - Command-window fonts are never released

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/CommandWindow.cpp:135-146,462-468`;
  `src/CommandWindow.h:10-22`
- **Evidence**: `create()` allocates and creates an `FXFont`, assigns it to
  the text widget, then loses the owning pointer. FOX text widgets do not own
  assigned fonts. The destructor has no font cleanup. S0 LeakSanitizer
  independently reported this exact allocation.
- **Impact**: Every command run leaks a font and its associated resources,
  including successful hidden actions that otherwise delete their windows.
- **Suggested fix**: Retain an owned font member and delete it after detaching
  it from the text widget, or use a shared application-owned font.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source confirms S0 runtime lead)
- **Related**: `tools/S0-summary.md`, LeakSanitizer section.

### S12-015 - Command stdin is connected to its own output pipe

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/CommandWindow.cpp:229-279,334-341`;
  `src/XFileExplorer.cpp:6400-6409`
- **Evidence**: One `pipe()` is used for all three standard descriptors:
  its read end becomes stdin while its write end becomes both stdout and
  stderr. The GUI also reads that read end and sets its shared open-file
  description to nonblocking mode. The shell uses `-v`, writing the command
  into the same pipe before execution.
- **Impact**: Commands reading stdin in Execute Command's Console mode can
  consume their own diagnostics/output, race the GUI reader, receive EAGAIN,
  or wait for input while themselves keeping the pipe's writer open. This is
  not a functioning interactive console.
- **Suggested fix**: Connect stdin to `/dev/null` for output-only execution;
  send interactive commands to the existing terminal path, or implement a
  separate input channel if interaction is intended.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: `CustomActionsUI.cpp:1914` already explicitly supplies
  `</dev/null` for nonterminal custom actions.

### S12-016 - Captured command output has no memory or per-dispatch bound

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/CommandWindow.cpp:342-355,369-382`
- **Evidence**: Every read is appended to an `FXText` with no retained-byte
  limit, including hidden `quietSuccess` windows. A continuously full pipe
  keeps the loop running until a short read or EAGAIN; no time/byte budget
  guarantees return to the event loop.
- **Impact**: Verbose or long-lived commands can consume unbounded memory;
  sustained output can monopolize GUI dispatch and delay Cancel.
- **Suggested fix**: Bound each dispatch and retain a capped tail, with an
  explicit truncation notice or optional full log outside the widget.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence; no unbounded-output probe)
- **Related**: S12-012; history 3.31 requires captured failure output, not
  unlimited in-memory retention.

### S12-017 - Desktop-entry parsing changes quoted arguments and file placement

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/HistInputDialog.cpp:114-143,245-250`;
  `src/FilePanel.cpp:6846-6856`
- **Evidence**: `desktopExecCommand` deletes field codes and applies
  `FXString::simplify()` to the whole command, including quoted arguments.
  The caller appends selected files at the end rather than expanding the
  original field-code position. An isolated installed-application fixture
  with `Exec=/usr/bin/printf "two  spaces" %F --suffix` yielded
  `desktop id=s12.desktop command=/usr/bin/printf "two spaces" --suffix`.
  `%c`, `%k` and `%i` are also deleted rather than expanded.
- **Impact**: Open With changes literal argument values and argument order;
  applications with legitimate desktop-entry templates can receive a different
  invocation from their desktop launcher.
- **Suggested fix**: Use GIO desktop-application launch semantics or a proper
  desktop-entry argv parser/field expander; do not treat the Exec field as
  an arbitrary shell command or normalize spaces inside quoted arguments.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (parser behavior reproduced)
- **Related**: History 3.8 intends installed-desktop-application support.

### S12-018 - Open With synchronously rescans installed applications twice

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/HistInputDialog.cpp:254-294,335-340,702-747,771-805`
- **Evidence**: Every `appendInstalledApplications()` scans/parses every
  applications directory and eagerly loads every icon. It then calls
  `xf_defaultApplications()`, which independently repeats the complete scan
  to establish installed IDs. File-panel callers do this before entering the
  dialog's modal loop.
- **Impact**: Opening or reopening Open With blocks on redundant metadata,
  desktop-file and icon I/O. Large application inventories and remotely
  mounted home/XDG directories amplify the delay.
- **Suggested fix**: Pass the just-read application inventory to default
  resolution; cache or asynchronously refresh it and lazily load visible icons.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence; no timing claim)
- **Related**: Preserve host XDG precedence and Hidden-entry masking.

### S12-019 - Preview eligibility still reads source files on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/Preview.cpp:219-232,243-283`;
  `src/FileList.cpp:6184-6196`; `src/DirPanel.cpp:2828-2829`
- **Evidence**: Before queueing a worker, `request()` stats the source and
  calls `mimeType()`, which opens and reads up to 4096 bytes synchronously.
  `O_NONBLOCK` does not make regular-file or network-filesystem reads
  asynchronous. File-list thumbnail setup and sidebar preview invoke this
  from GUI handlers. Unsupported files are not added to the known/failed
  sets, so later requests can repeat the content read.
- **Impact**: Browsing or selecting files on slow mounts can still freeze the
  interface despite decoder isolation and the worker's 12-second timeout.
- **Suggested fix**: Move source metadata/content sniffing into the bounded
  worker path and cache unsupported results using the source identity.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence; no slow-mount probe)
- **Related**: History 3.11; worker resource limits do not cover the caller.

### S12-020 - Preview cache cleanup leaves abandoned temporary outputs

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Preview.cpp:72-96,156-170,123-127`
- **Evidence**: Jobs create `<digest>.png.XXXXXX` and a corresponding `.log`.
  Normal completion/stop unlinks them, but cache startup/pruning counts and
  removes only names ending in `.png`. A crash or forced application exit
  before cleanup leaves the other files outside the nominal 128 MB budget.
- **Impact**: Abandoned partial previews and diagnostics can accumulate across
  sessions and are never reclaimed by this cache's cleanup.
- **Suggested fix**: Safely reclaim old orphan temporary/log files, accounting
  for concurrent application instances; include their size in cache budgeting.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: Normal success/failure cleanup and atomic publication are present.

### S12-021 - Closing Write Preferences with the title-bar X bypasses rollback

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/WriteWindow.h:123-128`;
  `src/WriteWindow.cpp:138-140,314-335,341-368`;
  `src/DialogBox.cpp:160-181`
- **Evidence**: Write Preferences declares its own `ID_CANCEL` after
  `DialogBox::ID_LAST`, and maps that to the handler restoring previewed
  colors. The inherited `SEL_CLOSE` handler sends `DialogBox::ID_CANCEL`,
  which invokes the base hide-only handler instead.
- **Impact**: Closing Preferences with the window manager leaves live color
  edits applied instead of cancelling them; closing the document later writes
  those unintended colors to settings.
- **Suggested fix**: Map WM close and every cancel path to the same rollback
  handler, while preserving Accept's explicit commit behavior.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S12-013, S11-011 share the base/derived selector trap.

### S12-022 - swfw help and version require a display and full GUI initialization

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileWrite.cpp:269-377`
- **Evidence**: `application->init`, application creation, icon loading and
  possible modal icon errors all precede parsing `--help` and `--version`.
  With DISPLAY unset, both frozen-binary commands printed
  `XFileWrite::openDisplay: unable to open display :0.0` and exited 1.
- **Impact**: Informational CLI options fail without an X display and can be
  delayed by unrelated GUI/icon startup failures.
- **Suggested fix**: Handle informational options before opening the display,
  as independent early exits.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: No change to the deliberately retained editor application.

### S12-023 - Removed compress formats retain unreachable archive-dialog branches

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/ArchInputDialog.h:23,28,43,48`;
  `src/ArchInputDialog.cpp:433-488,728-778,974-977,998-1001`
- **Evidence**: Constructor review and whole-tree searches for `option_taz`
  and `option_z` find only their NULL initializers and `setCurrent` uses;
  no options are ever constructed for them. Command branches and IDs for
  tar.Z and Z remain, and typed legacy suffixes select those NULL pointers.
- **Impact**: The dialog carries obsolete format-conversion code and cannot
  accurately display a format selection for those legacy names.
- **Suggested fix**: Remove unsupported branches/IDs or deliberately expose
  them only when the matching archive backend is supported.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source and whole-tree search)
- **Related**: S12-010; do not infer support merely from old message IDs.

### S12-024 - WriteWindow exposes unimplemented, unused editor APIs

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/WriteWindow.h:226-227,252,261-262,273,294,303,312`
- **Evidence**: Whole-tree searches, including source, tests and build files,
  found only declarations for `backwardByContext`, `forwardByContext`,
  `onCmdOpenSelected`, `onCmdLineNumbers`, `onUpdLineNumbers` and this class's
  `onTextChanged`; the matching old IDs `ID_OPEN_TREE`, `ID_TEXT_LINENUMS`
  and `ID_INCLUDE_PATH` have no users. Live line-number handlers are named
  `onCmdLinesNum`/`onUpdLinesNum`.
- **Impact**: The header advertises APIs that have no implementation and
  obscures the handlers actually wired into the editor.
- **Suggested fix**: Remove the proven-unused declarations and IDs, leaving
  the live FOX message map and selectors intact.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (whole-tree search)
- **Related**: HistInputDialog's old app-name translation vectors were already
  identified by S8-025 and are not counted again here.

### S12-025 - Drag previews can still extend beyond the screen

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/DragPreview.h:26-51`; `src/TabButtons.cpp:343-347`
- **Evidence**: `move()` switches sides only when the entire preview fits on
  the opposite side. If it fits neither side, it leaves `left=x+16` and
  `top=y+18` without clamping. For a 900 px preview on a 1280 px root with
  pointer x=600, the computed right edge is 1516. `show()` also takes the
  maximum of the requested and natural widths without a screen bound.
- **Impact**: Long tab labels or dragging near screen edges can put relevant
  preview text off screen.
- **Suggested fix**: Bound/elide the preview size and clamp its final geometry
  to the usable monitor rectangle after choosing the preferred side.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source geometry; no screenshot claim)
- **Related**: Ownership cleanup through `hide()` was checked and is present.

## Additional checks and existing findings

- S11-010's filter-history overflow also occurs while restoring the editor's
  registry history: `WriteWindow.cpp:1083` passes `histent.length()+1` as the
  destination capacity for a 128-byte row. This is another path to the same
  fixed-buffer defect, not a separate count.
- S9-026, S9-035 and S9-070 already cover Write's separate shortcut registry,
  Cut/Paste accelerator targets and font-cancel persistence. Those were
  checked and not duplicated here.
- `TextWindow.cpp/.h` has no additional confirmed defect after checking its
  FOX child ownership and call sites. Its unused `ID_CLOSE` and duplicate
  constructor layout are minor consolidation candidates for S18. The Help
  caller's font leak is already S5-024.
- `PreviewWorker.cpp` was read in full. Its decoder work is isolated in the
  helper with parent-supplied memory/CPU/output/time limits. No additional
  confirmed worker defect was established; allocation/codec failure details
  should not be presented as a demonstrated application crash.
- Setting FOX's tab width to zero in the frozen editor yielded
  `tab-columns after zero=1`; the toolkit clamps it. No zero-tab crash finding
  is recorded.
- `HistInputDialog::execute` reverses the lower/value arguments to `FXCLAMP`
  (`:962-963`), but `DialogBox::show` independently clamps the final dialog
  dimensions (`DialogBox.cpp:409-426`). No off-screen dialog claim is made.
- The unfilled `appnames`/`appcommands` vectors (S8-025 lead), write-only
  `contextPath`, and unused `SearchProgress::error` are S18 pruning leads;
  whole-tree source/test/build searches found no active producer/consumer.

## Validation

- Archived `69b03c20` into `/tmp/swordfish-audit-s12-20261215/src`, ran
  `./autogen.sh`, `./configure`, and `make -C src -j2 swfw` with system tools
  first in PATH. All succeeded with no warning/error matches in their logs.
  This was an isolated native editor build, not a package or release.
- Linked a disposable in-process probe against those frozen objects (renamed
  only the editor entry-point symbol), plus the frozen archive-dialog object.
  Xvfb runs exercised actual editor, dialog and command-window handlers.
  Fault fixtures were restricted to the scratch tree; the write limit was
  process-local. No source, test, build or packaging file in the worktree changed.
- Reproductions and exact result lines are recorded in the corresponding
  findings. The SIGCHLD probe used GDB; the CLI checks ran without DISPLAY.
  No general regression suite was rerun, per the audit protocol.
- All probe/Xvfb processes finished. The S12 scratch tree was removed after
  verification. Existing generated Autotools/translation changes remain
  untouched and unstaged.
