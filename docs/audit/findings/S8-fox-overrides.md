# S8: FOX overrides

Baseline: `69b03c20` (0.0.5 RC1). Started 14 December 2026, 18:26 UTC.
Audit only; no application, test, build or packaging changes.

## Coverage

- `src/foxhacks.cpp`: first read through line 4986, including the registry,
  X11 event and selection paths, placement, drawing and keyboard overrides.
  Focused checks in progress.
- S0 `sameSettingsStat` (`:271`): no uninitialized operand established.
  Snapshots start value-initialized; `:280` compares only present ones.
  `:293-325` returns on `fstat`/`stat` failure before comparing, and `:430`
  and `:451` gate the moved-link comparisons on successful `lstat` calls.
- S0 `_NET_WM_ICON` (`:3619-3620`): no null write established on the
  shipped path. `:3608` checks the pixels, `:3617-3618` reserves **two
  additional** elements even for zero pixels. Both callers (`:3645`,
  `src/main.cpp:669`) use `xfedockicon`, loaded from the default 48x48
  PNG with scale at least 1 (`src/icons.cpp:766`, `:968`). Failed PNG
  decoding is a separate issue (S1-022).

## Findings

### S8-001 - Idle portable windows wait on writers and rehash the profile every second

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/foxhacks.cpp:724` (`refreshPortableSettings`), `:243`,
  `:311-325`, `:823`; `src/XFileExplorer.cpp:4611`, `:4625`
- **Evidence**: The GUI timer calls `xf_portablesettingschanged`, takes
  a blocking shared `flock`, then reads the entire file in 32 KiB chunks
  and computes SHA-256 before even the unchanged-snapshot check at `:741`.
  This recurs at 1000 ms per watching window. The writer holds its exclusive
  lock from `:994` through serialization, verification and publication.
- **Impact**: An otherwise idle window does work proportional to profile
  size at every tick. A slow or paused writer can stop input and repaint
  in other windows for the duration of the save.
- **Suggested fix**: Give just the periodic check a nonblocking busy/retry
  path and move snapshot I/O off the event thread, coalescing pending polls.
  Keep full verification under the lock for saves and startup; do not
  substitute a timestamp for the content check.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: History 3.105, 3.137; `tests/portable-profile-ui-regression.py:415`
  deliberately tests waiting on a peer at **startup**, not idle polling.

### S8-002 - Only the watched registry checks for close errors

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/foxhacks.cpp:1054` (`FXSettings::unparseFile`),
  `:1060`, `:1140-1156`, `:1006-1015`
- **Evidence**: `if (!guarded || file.close()) { return true; }`
  short-circuits for every settings object except `portableSettingsRegistry`.
  The destructor can close the handle but cannot change the success result.
  The native registry can then rename the temporary file and clear its
  modified flag. `src/CustomActions.cpp:693` also trusts this return value
  when writing an action definition.
- **Impact**: A delayed write error reported only at close is invisible
  outside the portable registry. On earlier write or rename errors the
  native registry also leaves its temporary file behind.
- **Suggested fix**: Check close for every writer before returning success;
  retain the portable diagnostics and clean up a failed native registry
  temporary in the code that created it.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/XFileExplorer.cpp:3421`; S14 Custom Actions.

### S8-003 - A stalled incremental clipboard transfer is accepted as a complete paste

- **Severity**: High
- **Category**: Broken
- **Location**: `src/foxhacks.cpp:1817` (`fxrecvdata`), `:1753-1769`,
  `:1842-1877`, `:1904-1905`, `:1932`
- **Evidence**: An X11 INCR transfer is complete only when the owner
  sends the empty final property. If the wait expires after a nonempty
  chunk (ten 10 ms sleeps), the loop exits with the accumulated data
  intact. `fxrecvprop` can also stop partway and its byte count is ignored.
  `FXWindow::getDNDData` tests only `data != NULL`. The paste parsers
  accept the end of the buffer as the end of a URI even without a newline
  (`src/FilePanel.cpp:1774-1839`, `src/DirPanel.cpp:3845-3910`).
- **Impact**: A large copy or cut from a busy external owner can dispatch
  a file operation on just the prefix of the selection, potentially
  including an incomplete last pathname. This is distinct from a timeout
  before any data arrives, or a same-process paste.
- **Suggested fix**: Track successful completion separately from the byte
  count. On timeout, read or allocation failure, discard the entire buffer,
  zero the length and report the failed transfer rather than dispatch it.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-004, S6-008 concern the operation header, not transport;
  include this handoff in S17.

### S8-004 - Selection waits can consume the wrong reply or an unrelated window update

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/foxhacks.cpp:1731` (`fxsendrequest`), `:1753`,
  `:1842-1849`, `:1904`
- **Evidence**: After `XConvertSelection`, the first `SelectionNotify`
  for the window wins. Neither selection, target nor request time is
  compared. Paste tries successive formats on the same window and property.
  The INCR wait similarly removes any `PropertyNotify` on that window,
  discarding nonmatches instead of leaving them for normal dispatch.
- **Impact**: A delayed reply to an earlier format can be mistaken for
  the next one or make it appear unavailable. Other property changes can
  disappear from the event queue during a large transfer.
- **Suggested fix**: Match the outstanding conversion with an X event
  predicate, including the failure case `property == None`. Match only
  the current transfer's property notifications and use one deadline.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S8-003; `src/FilePanel.cpp:1853`, `:1875`, `:1928`.

### S8-005 - A late selection-clear event drops the new owner's offered types

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/foxhacks.cpp:2977-3008` (`FXApp::dispatchEvent`),
  `:3029-3030`, `:3055-3056`
- **Evidence**: Both PRIMARY and CLIPBOARD check the current X owner
  before delivering a loss event and clearing the window pointer, but
  free the type array and set its count to zero **outside** that check.
  `fxsendtypes` (`:2293`) returns `None` for an empty type list.
- **Impact**: If ownership is reacquired before an older loss event is
  dispatched, Swordfish can still own the clipboard but no longer advertise
  any formats to the next client asking for TARGETS.
- **Suggested fix**: Retire the types together with the corresponding
  ownership, not on a stale clear. Keep any new ownership acquired during
  the loss callback intact.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: History 3.147 addresses a different case (departed requestor).

### S8-006 - Extra mouse buttons reuse the last FOX event selector

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/foxhacks.cpp:2724-2831` (`FXApp::dispatchEvent`)
- **Evidence**: Wheel buttons 4/5 return early. Only 1/2/3 assign
  `event.type` in the remaining press and release branches. Other button
  numbers still update the shared event and reach `FXSEL(event.type, 0)`
  on the grab or pointer window. `src/DialogBox.cpp:322-345` forwards
  these events to the override unchanged.
- **Impact**: Side buttons or horizontal wheel events can replay a
  previous action instead of being ignored or handled once.
- **Suggested fix**: Select a supported button type before changing click
  state and return without dispatch for unmapped buttons.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/main.cpp:186-199`; keep the 4/5 scroll chaining intact.

### S8-007 - The combo-list key workaround dispatches to every composite's first child

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/foxhacks.cpp:4782` (`FXComposite::onKeyPress`),
  `:4790-4809`
- **Evidence**: After focus and target decline a key, `getFirst()->handle`
  runs before accelerators. There is no popup, visibility or focus check.
  If the first child is the focus child, it is called twice; the same
  fallback repeats at each nested composite.
- **Impact**: An unrelated field or list can consume a key intended for
  an accelerator or navigation, or an unhandled key can visit the same
  subtree repeatedly.
- **Suggested fix**: Give the combo list focus on posting, or scope the
  fallback to that popup without a focused child. Keep normal focus,
  target and accelerator routing elsewhere.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/ComboBox.cpp:73`; `src/foxhacks.cpp:4582`.

### S8-008 - List row paints regenerate shared icon pixmaps

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/foxhacks.cpp:4350` (`FXListItem::draw`), `:4375-4385`,
  `:4400-4410`
- **Evidence**: Both branches duplicate the pixels, blend into the shared
  icon, call `render` and restore the CPU buffer. Rendering also recomputes
  the etch threshold, creates an X image and GC and uploads two masks
  (`:4198-4320`). The only branch difference here is the background.
  Stock `FXList` rows use icons in `src/FileDialog.cpp:2072` and
  `src/XFileExplorer.cpp:7992`, `:8002`.
- **Impact**: Every expose or selection repaint repeats pixel allocation
  and server work for unchanged rows. Restoring the pixel buffer alone
  does not restore the last rendered pixmap shared with other widgets.
- **Suggested fix**: Choose the background once and draw a cached blended
  variant without modifying the shared source. Invalidate on source,
  size or palette changes.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S7-003 is the analogous custom `IconList` path.

### S8-009 - Unused FOX internals travel with the event override

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/foxhacks.cpp:2198-2253`, `:2283-2286`, `:1581`
- **Evidence**: Whole-tree `git grep` at `69b03c20` finds `FXCBSpec`,
  `FXTimer`, `FXSignal`, `FXChore`, `FXInput` and `FXRepaint` only in
  these declarations or references within the group. `MAXSIGNALS`,
  the function-like `SELECT` macro and `SEARCH_MASK` have no consumers.
  In contrast, the dispatcher dereferences `FXInvocation` at `:2646`.
- **Impact**: Both applications compile private FOX layouts that this
  code does not need, obscuring the actual toolkit compatibility contract.
- **Suggested fix**: Drop the unused block and macros, keeping the
  invocation layout until the modal checks can use public APIs.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 double inclusion (`src/main.cpp:31-32`,
  `src/XFileWrite.cpp:28-29`); S18.
