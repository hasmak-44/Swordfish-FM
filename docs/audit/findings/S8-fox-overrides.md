# S8: FOX overrides

Baseline: `69b03c20` (0.0.5 RC1). Started 14 December 2026, 18:26 UTC.
Audit only; no application, test, build or packaging changes.

## Coverage

- `src/foxhacks.cpp` (4986 lines) and `src/moderncontrols.cpp` (4717):
  top-to-bottom read, caller checks and focused probes complete.
- `src/ComboBox.cpp` (986 lines) and `src/ComboBox.h`: top-to-bottom read,
  every construction site traced; in-process handler probes against the
  same objects (no input injection or second X client).
- Isolated probe: reused the S7 ASan/UBSan objects after comparing the
  source tree's tracked C/C++ inputs with `69b03c20`. Linked a temporary
  driver in `/tmp` with a renamed copy of `main.o`, FOX 1.6.57 and GLib
  2.80.0. Private Xvfb, home, settings and clipboard; no file transfers,
  full-suite rerun or changes to the frozen build. The checks below
  describe the fixture and results; the driver exited 0.
- S0 `sameSettingsStat` (`:271`): no uninitialized operand established.
  Snapshots start value-initialized; `:280` compares only present ones.
  `:293-325` returns on `fstat`/`stat` failure before comparing, and `:430`
  and `:451` gate the moved-link comparisons on successful `lstat` calls.
- S0 `_NET_WM_ICON` (`:3619-3620`): no null write established on the
  shipped path. `:3608` checks the pixels, `:3617-3618` reserves **two
  additional** elements even for zero pixels. Both callers (`:3646`,
  `src/main.cpp:669`) use `xfedockicon`, loaded from the default 48x48
  PNG with scale at least 1 (`src/icons.cpp:766`, `:968`). Failed PNG
  decoding is a separate issue (S1-022).
- Other S0 warnings: the inner `unchanged` at `foxhacks.cpp:554` compares
  a different, later snapshot. The seven checkmark rectangles at
  `moderncontrols.cpp:641` are distinct from the four border rectangles.
  The cut/copy/paste key fallthroughs and expose-to-return path are
  intentional. No distinct defect established from those warnings.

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
- **Verification**: Same unchanged profile, `xf_portablesettingschanged`
  took 39 microseconds with no contention and 250361 microseconds with a
  peer holding the exclusive lock for 250 ms. Both calls reported no change.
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
- **Verification**: A native registry with a directory at its destination
  returned `saved=0 temporary_remains=1`. The close-only error path is
  static evidence; no delayed filesystem failure was injected.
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
- **Verification**: Confirmed (rubber-duck; model identifier unavailable);
  severity and line references accepted. With a second
  X connection offering two 15-byte URI records, `getDNDData` returned
  `INCR complete ok=1 bytes=30 advertised=30` with the empty terminator and
  `INCR paused_no_terminator ok=1 bytes=15 advertised=30` when the sender
  paused for 200 ms after the first acknowledgement. No paste was performed.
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
- **Verification**: After a UTF-8 request expired, the test owner replied
  `None` to that request while URI-list was outstanding, then sent the
  valid URI-list reply 40 ms later. Result: `first_ok=0 second_ok=0
  correct_reply_queued=1`.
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
- **Verification**: Two X connections exchanged ownership and the original
  window reacquired the clipboard before dispatching the queued clear.
  `clipboard_owner=1 offered_before=1 offered_after=0` for `text/uri-list`.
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
- **Verification**: A button 1 release followed by a button 8 press through
  FOX `getNextEvent` and `XFApp::dispatchEvent` delivered
  `selector=SEL_LEFTBUTTONRELEASE raw_button=1` and then
  `selector=SEL_LEFTBUTTONRELEASE raw_button=8` to the test widget.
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
- **Verification**: A frame with a hidden first text field and a focused
  second child that declined `a` returned `first_hidden=1 focused_other=1
  first_text=a`. An unhandled key with the first child focused produced
  `focused_first unhandled_visits=2`.
- **Related**: `src/ComboBox.cpp:73`; `src/foxhacks.cpp:4582`.

### S8-008 - List row and menu paints regenerate shared icon pixmaps

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/foxhacks.cpp:4350` (`FXListItem::draw`), `:4375-4385`,
  `:4400-4410`; `src/moderncontrols.cpp:3925`, `:3976`, `:4060`
- **Evidence**: Both branches duplicate the pixels, blend into the shared
  icon, call `render` and restore the CPU buffer. Rendering also recomputes
  the etch threshold, creates an X image and GC and uploads two masks
  (`:4198-4320`). The only branch difference here is the background.
  Stock `FXList` rows use icons in `src/FileDialog.cpp:2072` and
  `src/XFileExplorer.cpp:7992`, `:8002`. Enabled menu commands and cascades
  repeat the same copy/blend/render/restore sequence.
- **Impact**: Every expose or selection repaint repeats pixel allocation
  and server work for unchanged rows. Restoring the pixel buffer alone
  does not restore the last rendered pixmap shared with other widgets.
- **Suggested fix**: Choose the background once and draw a cached blended
  variant without modifying the shared source. Invalidate on source,
  size or palette changes.
- **Effort**: M
- **Confidence**: High
- **Verification**: A counting `FXIcon` on the same unselected `FXListItem`
  returned `same_list_row paints=3 renders=3`, excluding initial creation.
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

### S8-010 - Caps Lock breaks shifted letter accelerators

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/foxhacks.cpp:3841`, `:3880` (`FXAccelTable` key
  press/release); `src/xfeutils.cpp:401-424` (`xf_parseaccel`)
- **Evidence**: The parser registers shifted letters uppercase. With
  Caps Lock the event handlers lowercase uppercase letters and leave
  already-lowercase letters alone, regardless of Shift. Thus neither
  form can match the shifted uppercase entry.
- **Impact**: Shortcuts such as Copy Path (`Ctrl-Shift-N`) and Deselect All
  (`Ctrl-Shift-A`) stop working with Caps Lock enabled.
- **Suggested fix**: Normalize alphabetic keysyms according to Shift,
  independent of Caps Lock, in one shared press/release lookup.
- **Effort**: S
- **Confidence**: High
- **Verification**: `XLookupString` plus the registered `xf_parseaccel`
  binding yielded `Ctrl-Shift-N caps=0 key=N down=1 up=1` versus
  `Ctrl-Shift-N caps=1 key=n down=0 up=0`.
- **Related**: `src/XFileExplorer.cpp:2120-2123`, `:2184-2187`; S9.

### S8-011 - Exported file URIs can name a different path in another application

- **Severity**: High
- **Category**: Broken
- **Location**: `src/foxhacks.cpp:3925` (`FXURL::encode`), `:3935`,
  `:3946`; `src/xfeutils.cpp:1726` (`xf_filetouri`)
- **Evidence**: The helper prefixes the raw path with `file://`. Encoding
  quotes controls and `%` only, leaving literal `#` and `?` as fragment
  and query delimiters. This is exactly how `src/FilePanel.cpp:1690`,
  `src/DirPanel.cpp:3790`, `src/FileList.cpp:2509` and `src/DirList.cpp:1128`
  build file lists for clipboard and drag consumers.
- **Impact**: A receiving application can resolve a different file or
  directory, not merely an invalid URI. If that prefix exists, the
  receiving operation can use it instead of the selected source.
- **Suggested fix**: Use a dedicated file-path-to-URI conversion at the
  export boundary that escapes path components exactly once. Keep the
  separate registry and Trash encodings compatible.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable).
  The reviewer noted that `xf_encodeuripath` (`src/xfeutils.cpp:1850-1869`)
  already escapes `#` and `?` and could serve the fix, and that the wrong
  target depends on the receiving parser; it did not itself run GLib. Both
  `g_filename_from_uri` and `g_file_new_for_uri`/`g_file_get_path` resolved
  `file:///tmp/Q#1.txt`, `file:///tmp/Q?x` and `file:///tmp/Q#part/subdir`
  to `/tmp/Q`. FOX's own decode round trip retained all three original
  names. All three readers retained a space and a literal percent in the
  control cases. No external file operation was performed.
- **Related**: S3-011, S6-020 are separate inbound parsers; S17.

### S8-012 - Formatted strings use a fixed 8 KiB margin instead of sizing the output

- **Severity**: Medium
- **Category**: Simplify
- **Location**: `src/foxhacks.cpp:4119` (`FXString::vformat`), `:4125-4137`
- **Evidence**: Every nonempty template sets the string length to the
  template length plus 8192 before formatting, then resizes again to the
  result. `vsprintf` receives no capacity and the only length assertion
  is after formatting. The estimate does not depend on the substitutions.
- **Impact**: Short, repeated strings such as the recent-directory keys in
  `src/FileDialog.cpp:2082` request far more storage than they need, while
  the same estimate provides no general sizing contract for long paths.
- **Suggested fix**: Use checked, size-aware formatting with `va_copy`
  for any second pass and handle negative results before resizing.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified; allocation policy inspected, not benchmarked.
  No failure on a specific application call was established.
- **Related**: S18; `src/AppLogger.cpp:285`, `:322`.

### S8-013 - Both entry points depend on a specific order of included implementation files

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/main.cpp:31-32`, `src/XFileWrite.cpp:28-29`,
  `src/Makefile.am:76`, `:126`, `:186-187`
- **Evidence**: Both applications include `foxhacks.cpp` then
  `moderncontrols.cpp`. It is not just duplicate compilation: tree painting
  at `moderncontrols.cpp:2966` uses `SIDE_SPACING` from `foxhacks.cpp:4333`
  and the check/radio/tab painters rely on its fixed-palette macros and
  helper at `:4850-4897`. `swfw` also gets the unused portable-watch entry
  points listed under `XFileWrite.o` in S0.
- **Impact**: Editing a paint helper recompiles both entry points; the
  dependencies and which symbols must interpose on FOX are easy to miss.
- **Suggested fix**: Group the overrides in one explicit shared translation
  unit, make shared constants local to it, and link the object directly
  into both binaries. Check symbol resolution and both applications
  before removing the textual includes.
- **Effort**: M
- **Confidence**: High
- **Verification**: S0 build and garbage-collection report; the duplicate
  entries are not evidence that the main application's helpers are unused.
- **Related**: S8-009; S18.

### S8-014 - A repainted icon can keep its old disabled image

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/moderncontrols.cpp:71` (`disabledIcon`), `:117-142`;
  `src/icons.cpp:505-519` (`xf_reblendicons`)
- **Evidence**: Address, XID, dimensions and destination background form
  the key. Repainting pixels in place does not change any of the first
  four. A live theme change can do exactly that while a particular
  widget retains its background. A hit returns before inspecting the
  pixels. Only a miss at 1024 entries deletes the whole cache.
- **Impact**: A disabled control can show its previous variant until an
  unrelated eviction. The raw-pointer map also retains the final batch
  at exit, as S0 noted; this is bounded, not an unbounded runtime leak.
- **Suggested fix**: Invalidate affected variants when the source changes,
  or clear them on global reblend. Give the cache an explicit cleanup
  point while its FOX display is still valid.
- **Effort**: M
- **Confidence**: High
- **Verification**: Drawing a black source, repainting it white in place
  and drawing a fresh white control on the same background gave disabled
  red-channel values `same_id=1 old=106 after_repaint=106 fresh=233`.
- **Related**: S0 LeakSanitizer; history 3.156 explains the intended
  legibility improvement; `src/XFileExplorer.cpp:4257`; S8-008, S10.

### S8-015 - Descending gradients shift negative channel deltas

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/moderncontrols.cpp:157` (`drawGradientRectangle`),
  `:209-212`, `:315-317`
- **Evidence**: Channel deltas are lower minus upper. The common button
  palette uses approximately 90% versus 110% of the base channel, so
  nonzero channels routinely have negative deltas. Left-shifting those
  signed values by 16 is undefined in the pre-C++20 build.
- **Impact**: Ordinary paints produce sanitizer errors and depend on
  compiler behavior for color interpolation.
- **Suggested fix**: Multiply the signed deltas by 65536 in a wide type
  and use the same wide intermediate for the extent step.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed by S0 UBSan at `:209-211` and the delta
  calculation. No visible rendering failure inferred from this alone.
- **Related**: [S0 summary](../tools/S0-summary.md), sanitizer results.

### S8-016 - Tiny arrow buttons calculate negative glyph geometry

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/moderncontrols.cpp:1952-1972` (`FXArrowButton::onPaint`)
- **Evidence**: Width and height minus padding and both borders can be
  nonpositive. The code still doubles these signed extents with shifts,
  then derives triangle dimensions from them. Both orientations do this.
- **Impact**: Transient small layouts can produce undefined arithmetic
  and draw an inverted or misplaced arrow.
- **Suggested fix**: After drawing the frame, skip the glyph if there
  is insufficient interior space and calculate its dimensions only from
  positive extents.
- **Effort**: S
- **Confidence**: High
- **Verification**: S0 UBSan observed the vertical branch at `:1957` and
  `:1959`. The analogous horizontal branch is a static check.
- **Related**: S8-015; spinner arrows in `src/foxhacks.cpp:4016`.

### S8-017 - A short scrollbar can have negative thumb travel

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/moderncontrols.cpp:968` (`FXScrollBar::setPosition`),
  `:985-996`, `:1011-1022`, `:1303`, `:1327`
- **Evidence**: The proportional thumb is raised to twice `barsize` with
  no upper bound from the track remaining between the arrows. For
  `range > page`, position is still calculated using `total - thumbsize`.
  The painter calls the bar non-scrollable when the thumb fills or
  exceeds that track.
- **Impact**: A short but scrollable list can lose the draggable thumb,
  and its computed position moves toward the wrong arrow.
- **Suggested fix**: Use a common geometry calculation for both axes.
  Bound the minimum to the available track, reserving positive travel
  when possible, and handle an arrow-only track explicitly.
- **Effort**: S
- **Confidence**: High
- **Verification**: A 12x40 vertical bar, size 12, range 1000, page 40,
  positions 0 and 960 gave `track=16 thumb=24 thumb_at_start=12
  thumb_at_end=4`.
- **Related**: `src/XFileExplorer.cpp:3583-3584` defaults to size 12.

### S8-018 - Indicator painting scales independently of label and row geometry

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/moderncontrols.cpp:550`, `:1519`, `:2579`, `:2682`,
  `:2840`; `src/foxhacks.cpp:4908`, `:4920`, `:4952`, `:4964`
- **Evidence**: Non-fixed check and radio controls request space for a
  13 px indicator but place `13 * scaleint`. The menu versions start text
  at 22 px while the indicator starts at `5 / scaleint` and spans
  `9 * scaleint`. At 3x that runs from x=1 to x=28, into the text area.
- **Impact**: Supported high scales can clip the indicator or crowd the
  first letters. The separate fixed-palette 19 px dialog path is not the
  cause.
- **Suggested fix**: Derive preferred size, text origin and painted marker
  from the same scale-aware metrics; preserve the fixed-palette rules.
- **Effort**: M
- **Confidence**: High
- **Verification**: With a constant font at 1x, 2x and 3x, FOX requested
  height 20 for both menu controls and width 51 for both non-fixed
  controls labelled `label`. A 3x menu marker alone needs 27 px.
- **Related**: `src/Preferences.cpp:2126` supports 60-800%; history
  "Display scaling (discussion; not implemented)".

### S8-019 - Out-of-range stored scale can leave a zero divisor in menu painting

- **Severity**: High
- **Category**: Stability
- **Location**: `src/moderncontrols.cpp:2682` (`FXMenuRadio::onPaint`),
  `:2840` (`FXMenuCheck::onPaint`); `src/main.cpp:581-582`,
  `src/XFileWrite.cpp:279-280`
- **Evidence**: Both startups round `screenres / 100.0` to `scaleint`
  without applying the Preferences bounds. A stored percentage in 0-49
  rounds to zero. Both painters calculate `5 / scaleint` even if
  disabled or unchecked. The normal default is 100 and the UI minimum
  is 60, so the setting must come from outside the supported UI range.
- **Impact**: With an out-of-range profile, displaying a menu such as
  View (`src/XFileExplorer.cpp:2202`, `:2212`) can terminate the process.
  This is not a failure of the normal 60% minimum.
- **Suggested fix**: Validate the stored scale once at each startup using
  the same supported range, guarantee a positive integer scale and share
  the conversion with the worker (`src/Transfer.cpp:797`).
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable);
  static path, no claim of a crash with a UI-created profile.
- **Related**: S8-018; `src/Preferences.cpp:2126-2128`; S9.

### S8-020 - Scaling shifts root expand boxes off the left edge

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/moderncontrols.cpp:2940-2946`, `:2966`,
  `:3012-3027` (`FXTreeList::onPaint`); `src/Places.cpp:501-502`
- **Evidence**: With `TREELIST_ROOT_BOXES` and no horizontal scroll,
  the root item starts at `4 + indent`. The box center is therefore
  `7 - (scaleint - 1) * 6` while its half-width grows as `4 * scaleint`.
  Its left edge moves from x=3 at 1x to -7 at 2x to -17 at 3x.
- **Impact**: The Places root expand controls become partly clipped;
  at 3x even the plus sign's vertical stroke starts outside the window.
  The standard hit test does not move with the painted marker.
- **Suggested fix**: Reserve room for the scaled marker and use the same
  geometry for indentation, painting and hit testing, or fit the marker
  inside the existing hit area.
- **Effort**: M
- **Confidence**: High
- **Verification**: The isolated tree's FOX box hits at x=1 and x=7
  remained `3` at all three scales. Clipping follows from the paint
  coordinates, not a screenshot assessment.
- **Related**: S8-018; S13 `SidebarTree`. `src/CustomActionsUI.cpp:863`
  has a separate paint handler.

### S8-021 - Exposing one tree row measures every preceding row

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/moderncontrols.cpp:2931-2958`, `:3032-3047`
  (`FXTreeList::onPaint`)
- **Evidence**: Every paint starts at `firstitem` and `pos_y` and calls
  both dimension methods before testing visibility. Width is used only
  for drawing. The inclusive bottom-edge test also draws a preceding
  row ending exactly at the damage boundary.
- **Impact**: Tiny updates deep in a long expanded tree repeatedly pay
  for offscreen rows, including label measurement on the GUI thread.
- **Suggested fix**: Move width calculation inside the intersection test
  and use half-open bounds. Use layout's row positions or a cached first
  visible item to skip the prefix when scrolling.
- **Effort**: M
- **Confidence**: High
- **Verification**: A one-pixel-high expose on 256 flat 20 px rows
  measured one width/height and drew one row at y=0. At scroll y=-4800
  the same expose gave `width_queries=241 height_queries=241 draws=2`.
- **Related**: `src/DirPanel.cpp:1389`, `src/Places.cpp:265-290`; S18.

### S8-022 - Repeated painters obscure which visual differences are intended

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/moderncontrols.cpp:2387`, `:2456`, `:2584`, `:2742`,
  `:3854`, `:4027`, `:4353`
- **Evidence**: The packer and frame groove bodies are identical. Radio
  and check menus repeat disabled, active and normal label/shortcut
  drawing before the different symbols. `FXMenuCascade` already computes
  fill and text once. The slider head tests `SLIDER_INSIDE_BAR` twice
  where both outcomes draw the same groove. `TABBOOK_MASK` (`:3487`)
  has no other whole-tree match.
- **Impact**: Palette, shortcut and geometry changes require parallel
  edits to long copies; unused branches imply behavior that is not there.
- **Suggested fix**: Share a groove painter and a menu caption painter
  with explicit state colors and offsets. Collapse identical slider
  branches and drop the unused macro.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified; source comparison and baseline `git grep`.
- **Related**: S8-008, S8-013; S18.

### S8-023 - Combo box context menus outlive their combo box

- **Severity**: High
- **Category**: Stability
- **Location**: `src/ComboBox.cpp:897-923` (`ComboBox::onCmdPopupMenu`),
  `:886-893` (destructor), `src/ComboBox.h:51`
- **Evidence**: Every right-button release on the text field (`:38`)
  creates a new `FXMenuPane(this)` (`:905`) and four or five
  `FXMenuCommand` children that target the combo box. The pointer in
  `popupmenu` is overwritten on the next right-click and the destructor
  deletes only `pane`, so a menu is not freed when its combo box is
  destroyed; it is retained until application teardown. The combo box is
  the menu's owner, not its parent: the pane is a child of the root
  window, so an application-wide refresh still walks it after the owning
  dialog is gone. Temporary dialogs with combo boxes include every
  `FileDialog` (filter field of the embedded `FileSelector`,
  `src/FileDialog.cpp:195`; 28 stack-allocated instances, for example
  `src/ArchInputDialog.cpp:139`), `PropertiesBox` (owner and group,
  `src/Properties.cpp:81`, `:84`; `delete this` at `:1630`, `:1845`,
  `:1870`), `ConnectDialog` and `FontDialog`. In-process
  file operations call `getApp()->forceRefresh()` before conflict and
  error prompts (`File::forceTimeout`, `src/File.cpp:810-817`, called from
  `:915` onwards) and when a delayed progress window appears
  (`src/File.h:138-149`, `File::onTimeout` at `src/File.cpp:3501`).
  `src/TabButtons.cpp:484` calls it when a drag hovers over a tab.
  The `list->getCursorPosition` result at `:902` is overwritten at `:917`.
- **Impact**: Each right-click leaks a menu and its X windows for the rest
  of the session. After a right-click in any closed dialog's combo field,
  the next application-wide forced refresh updates a menu command whose
  target is freed memory, which can crash the file manager during a later
  delete, overwrite prompt, delayed progress window or tab drag.
- **Suggested fix**: Allocate `popupmenu` only when it is null, reuse it for
  each popup, and delete it in the destructor. Deleting it in the destructor
  alone would still leak every overwritten menu. Separately, drop the dead
  `:902` call.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable);
  High retained because the right-click in a temporary dialog is a less
  common prerequisite; source-only review. Five right-click handler calls
  on a live combo gave `menus=5 created=5`; after deleting the combo the
  same five remained. A real `FileDialog` filter combo, after a direct
  right-button-release handler call, popdown and deletion with the dialog,
  survived the event loop, then `forceRefresh()` stopped with
  `AddressSanitizer: SEGV` in `FX::FXWindow::onUpdate` from
  `FX::FXMenuCaption::onUpdate` and `FX::FXWindow::forceRefresh()`.
- **Related**: S8-024; S10 dialog lifetime; S17 crash paths.

### S8-024 - Context menu Copy, Cut and Paste act on the whole field

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ComboBox.cpp:926-978`, `:45`
- **Evidence**: Copy, Cut, Paste and Clear each call `field->selectAll()`
  before forwarding to `FXTextField`. Paste therefore replaces the whole
  text instead of inserting at the cursor, and Cut removes everything
  regardless of the user's selection. `:45` maps `SEL_UPDATE` for Paste to
  `onUpdYes`, and Cut, Paste and Clear are offered on `COMBOBOX_STATIC`
  fields, where the read-only `FXTextField` ignores them.
- **Impact**: In Open With, Connect or a history input, using the menu to
  paste a path after a typed command discards the command; a partial Cut
  removes the whole entry. Ctrl+V inserts at the cursor, so keyboard and
  menu disagree. Static fields such as the Properties owner and group
  show enabled entries that do nothing.
- **Suggested fix**: Forward to the field without `selectAll()` (select all
  only when nothing is selected, for Copy), and disable or omit Cut,
  Paste and Clear when the field is not editable.
- **Effort**: S
- **Confidence**: High
- **Verification**: In-process handler calls: keyboard paste of
  `/home/user` after `xdg-open ` gave `"xdg-open /home/user"`; the menu
  Paste gave `"/home/user"`. Menu Cut with `gimp` selected in
  `gimp --new-instance` left `""`. A static field reported the Paste update
  handled, `editable=0`, and kept `"staff"` after Paste and Clear.
- **Related**: S8-023, S8-025.

### S8-025 - Clearing the history list also erases the typed text

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ComboBox.cpp:81`, `:982-986` (`onCmdClearList`),
  `:621-626` (`clearItems`)
- **Evidence**: The button is labelled "Clear" with the tip "Reset history
  list". Its handler calls `clearItems()`, which clears the list and then
  calls `field->setText(FXString::null)`. History combos are created with
  the clear button by `HistInputDialog` (`src/HistInputDialog.cpp:473`)
  and `ConnectDialog` (`src/ConnectDialog.cpp:74`, `:91`).
- **Impact**: Clearing old history while a command or server name is typed
  also deletes that entry, with no undo.
- **Suggested fix**: In `onCmdClearList`, save and restore the field text
  around `list->clearItems()`, or call the list directly.
- **Effort**: S
- **Confidence**: High
- **Verification**: In-process: `items=2 text="typed command"` before the
  clear handler, `items=0 text=""` after it.
- **Related**: S8-024. `HistInputDialog`'s `appnames` and `appcommands`
  (`src/HistInputDialog.h:73-74`) are never filled; left for S10.

### S8-026 - The address-bar Paste and Open path is unreachable

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/ComboBox.cpp:61`, `:911-914`, `:957-968`
  (`onCmdPasteOpen`); `src/ComboBox.h:43`, `:84`
- **Evidence**: "Paste and Open" is added only when `address` is true. Every
  constructor call passes `addr=false`: `ConnectDialog` (`:64`, `:74`,
  `:91`), `HistInputDialog` (`:473`, whose six creators pass `false`),
  `Preferences` (`:45`, `:2206`), `FileDialog` (`:195`), `FileSearch`
  (`:351`), `FontDialog` (`:101`, `:133`, `:149`) and `Properties` (`:81`,
  `:84`). The handler also sends `SEL_KEYPRESS` with a stack `FXEvent`
  whose fields other than `code` are uninitialized.
- **Impact**: Dead UI text, icon and handler; if revived, the key handler
  reads indeterminate `state`, `text` and coordinates.
- **Suggested fix**: Remove `address`, `ID_PASTE_OPEN`, the menu entry and
  the handler, or value-initialize the event and send `SEL_COMMAND`
  through the combo target instead of a synthetic key press.
- **Effort**: S
- **Confidence**: High
- **Verification**: Baseline `git grep` of every `ComboBox`,
  `HistComboBox` and `HistInputDialog` construction.
- **Related**: S8-027.

### S8-027 - Most of the ComboBox API has no caller

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/ComboBox.h:80`; `src/ComboBox.cpp:372-862`, `:573-595`
  (`moveItem`), `:599-617` (`removeItem`)
- **Evidence**: S0's linker report lists 29 unused `ComboBox` methods
  (`docs/audit/tools/gc-unused-functions.txt:49-77`), including `moveItem`,
  `removeItem`, `prependItem`, `fillItems` and most style accessors.
  `moveItem` sets `" "` when the moved item becomes current, while
  `removeItem` sets an empty text. `setItemText` is reached only through
  `FileSelector::setPatternText` (`src/FileDialog.cpp:1618`) and
  `FileDialog::setPatternText` (`:2464`), neither of which is called.
  `ID_POPUP_MENU` has no message map entry.
- **Impact**: Much of `:372-862`, which mirrors FOX's `FXComboBox`, is kept
  for no caller, and the copies already disagree with each other.
- **Suggested fix**: Delete the unused methods and ID, or keep only the
  members the callers need; make `moveItem` match `removeItem` if kept.
- **Effort**: M
- **Confidence**: Medium (other binaries checked through S0's per-binary
  report only)
- **Verification**: Unverified; S0 report and baseline `git grep`.
- **Related**: S0 summary prune candidates; S8-026, S8-028.

### S8-028 - The ComboBox header describes behaviour it does not have

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/ComboBox.h:5-18`, `:29`, `:43`
- **Evidence**: A commented-out copy of FOX's style enum remains at the top.
  The class comment says a change in the text sends `SEL_COMMAND`, but
  `onTextChanged` sends `SEL_CHANGED` (`src/ComboBox.cpp:231-234`).
  `address` is documented as "True if combo box is an address bar"
  although no combo box sets it (S8-026).
- **Impact**: Readers wiring a new combo box can listen for the wrong
  message or look for an address mode that is never enabled.
- **Suggested fix**: Delete the commented enum, state that `SEL_CHANGED`
  follows edits and `SEL_COMMAND` follows Enter or list selection, and
  drop the address comment with the member.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified; source reading.
- **Related**: S8-026, S8-027.
