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
