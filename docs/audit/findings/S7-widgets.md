# S7: custom widgets

Baseline: `69b03c20` (0.0.5 RC1). Audit started 14 December 2026,
17:38 UTC. In progress; no application, test, build or packaging changes.

## Coverage

- First top-to-bottom read complete: `IconList.cpp` (6378 lines),
  `IconList.h` (890), `TextLabel.cpp` (1817), `TextLabel.h` (263),
  `TabButtons.cpp` (1704), `TabButtons.h` (197).
- Caller checks and focused probes are in progress. A clean sanitizer build
  of the frozen source is being prepared under `/tmp`; the old workspace
  objects are not used as baseline evidence.

## Findings

### S7-001 - Detailed-view icons use icon height instead of row height

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/IconList.cpp:593` (`IconItem::drawDetails`), `:630`
- **Evidence**: The local `FXuint h = miniIcon->getHeight()` shadows the
  row-height parameter. Within that block, clipping uses the icon height,
  and `y + (h - ih) / 2` reduces to `y` because `ih` is the same icon
  height. `recompute` deliberately makes file-list rows at least
  `detailIconSize + 8 * scalefrac` high (`:1469`).
- **Impact**: Detailed-view icons and their badges are top-aligned rather
  than vertically centered in the padded row; the discrepancy grows with
  a larger font or row padding. Text uses the actual row height.
- **Suggested fix**: Rename the pixel-buffer height and retain the
  row-height parameter for clipping and vertical placement.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; no rendering probe yet).
- **Related**: S0 `-Wshadow` lead at `src/IconList.cpp:593`.

### S7-002 - Detailed-column ellipsizing splits UTF-8 characters

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/IconList.cpp:695` (`IconItem::drawDetails`)
- **Evidence**: The clipping loop shortens a UTF-8 label with `drw--`
  and passes that byte count to `getTextWidth`/`drawText`. Unlike the
  big-icon and mini-icon paths (`:354`, `:471`), it does not use
  `FXString::dec` to stay on character boundaries.
- **Impact**: A narrow Name or metadata column can pass an incomplete
  multibyte character to FOX's text renderer immediately before the
  ellipsis. ASCII labels do not expose this.
- **Suggested fix**: Move backward by UTF-8 character boundaries relative
  to `tbeg`, and keep measurement and drawing on the same valid prefix.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; renderer output not yet
  exercised).
- **Related**: Big/mini icon label trimming in the same file.

### S7-003 - Every detailed-row repaint re-renders its icon

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/IconList.cpp:589` (`IconItem::drawDetails`)
- **Evidence**: Both selected and unselected branches duplicate the
  entire mini-icon pixel buffer, blend it, call `FXIcon::render()`, then
  restore the pixels with `setData`. This runs for every painted row,
  including successive rows sharing the same icon and blend color.
- **Impact**: Scrolling, selection repaint and exposure perform allocation,
  pixel processing and server-resource updates per row instead of merely
  drawing a prepared icon. There is no measured latency claim.
- **Suggested fix**: Cache rendered variants by icon, effective background
  color and size; invalidate on icon/theme changes. At minimum share the
  duplicated branch and skip rendering when the existing variant matches.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source-confirmed work in the paint path;
  performance impact not benchmarked).
- **Related**: S7-001; theme/icon invalidation must be checked in S10.

### S7-004 - Bulk selection assumes row zero is always a parent folder

- **Severity**: High
- **Category**: Broken
- **Location**: `src/IconList.cpp:4254` (`onCmdselectAll`), `:4280`
  (`onCmdSelectInverse`), `:3474` (`deselectItem`)
- **Evidence**: Both commands unconditionally call `deselectItem(0, true)`
  for non-search/non-standard lists. An empty list therefore takes
  `deselectItem`'s `exit(EXIT_FAILURE)` path. `FilePanel::onCmdSelect`
  forwards the commands without checking the item count
  (`src/FilePanel.cpp:8680`). `FileList::listItems` can produce zero rows
  when a directory's metadata is readable but `opendir` fails
  (`src/FileList.cpp:8062`). Server listings deliberately omit the parent
  row (`:8077`).
- **Impact**: Select All or Invert Selection terminates the application
  on an empty non-search listing. On a populated server listing, the
  first actual share is instead incorrectly excluded from the result.
- **Suggested fix**: Remove a parent row from the selection only if the
  row exists and is actually the parent entry; don't infer identity from
  position or list type.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (focused reproduction and independent
  review pending).
- **Related**: S0 fatal-index lead; the specific reachable failure here
  is in `deselectItem`, not merely a hypothetical invalid API call.

### S7-005 - Type-to-find rejects non-ASCII input

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/IconList.cpp:4702` (`IconList::onKeyPress`),
  `:3166` (`compcase`), `:3261` (`lookupMatches`)
- **Evidence**: The default key branch accepts input only if
  `Ascii::isPrint(event->text[0])`. A UTF-8 leading byte is not printable
  ASCII, so a valid non-ASCII key never reaches `lookup.append`.
  The ignore-case comparator also lowers individual ASCII bytes rather
  than Unicode characters.
- **Impact**: Keyboard prefix navigation works for ASCII names but cannot
  start or extend a name with an accented/non-Latin character. The
  ignore-case setting does not make non-ASCII case variants equivalent.
- **Suggested fix**: Accept valid printable Unicode input and compare
  Unicode code points with the chosen case policy, retaining the existing
  nested-row basename behavior.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; key-event probe pending).
- **Related**: PROJECT-HISTORY section 3.21's type-to-find extension is
  intentional; this finding does not propose reverting nested-row support.

### S7-006 - File-dialog Columns arrangement performs the Rows action

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/IconList.cpp:4113` (`onCmdArrangeByColumns`),
  `:4143` (`onCmdArrangeByRows`); `src/FileDialog.cpp:1836`
- **Evidence**: For every `ICONLIST_FILELIST`, both commands set
  `ICONLIST_COLUMNS`. Their update handlers nevertheless present opposite
  radio states. `FileList` always adds the file-list flag in its constructor
  (`src/FileList.cpp:556`), and the file-dialog context menu still exposes
  both commands.
- **Impact**: Choosing Columns in the file chooser does not change the
  layout and leaves Rows checked.
- **Suggested fix**: Either implement the advertised alternate arrangement
  in the chooser or remove/disable that unsupported option. Preserve any
  intentionally fixed grid arrangement in the main panes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; selector probe pending).
- **Related**: File-dialog menu review in S11.

### S7-007 - Sorting moves the current item but not the selection anchor

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/IconList.cpp:4370` (`IconList::sortItems`),
  `:3610` (`extendSelection`); `src/FileList.cpp:6463`
- **Evidence**: The synchronous shell sort remembers and relocates only
  `current`; `anchor`, `extent` and `viewable` remain numeric positions
  in the old order. The normal file-list path and search lists up to 512
  items use this implementation. The sliced search sorter already tracks
  all four item identities (`src/FileList.cpp:6526`).
- **Impact**: After a sort or refresh that changes order, Shift selection
  can extend from a different file than the one the user anchored.
- **Suggested fix**: Track all index-bearing item identities across the
  synchronous sort, as the sliced search sorter already does.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; identity probe pending).
- **Related**: S3 search-sort implementation; no duplicate of S3's
  comparator-ordering findings.

### S7-008 - Reused rows keep a stale symbolic-link badge

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/IconList.cpp:867` (`IconItem::setBigIcon`),
  `:893` (`setMiniIcon`); `src/FileList.cpp:8656`
- **Evidence**: Both icon setters assign the badge only when the new badge
  argument is non-NULL. Normal-file and broken-link branches pass no badge.
  Directory rescans reuse an old `FileItem` by name
  (`src/FileList.cpp:8192`), and there is no badge reset in that reuse path.
- **Impact**: Replacing a symlink with a regular file of the same name
  leaves the link overlay on that row after refresh; a newly broken link
  can also retain the previous overlay.
- **Suggested fix**: Make badge replacement explicit, including clearing
  a badge. Existing scale-copy callers already pass the retained badge
  when preservation is intended (`src/FileList.cpp:6405`).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; setter probe pending).
- **Related**: S3-028 covers separate search-list icon scaling drift.

### S7-009 - Unused item replacement copies ownership flags

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/IconList.cpp:5588` (`IconList::setItem`)
- **Evidence**: `item->state = items[index]->state` transfers
  `BIGICONOWNED`/`MINIICONOWNED` from the old item to the new item,
  regardless of the new icons' ownership, before deleting the old item.
  It also permits `setItem(index, getItem(index))`, which deletes the
  object stored back into the list. Whole-tree call-site searches found
  no production/test caller of this IconList API; `ComboBox` uses
  `FXList::setItem`, not this method.
- **Impact**: Dormant API traps: using replacement can delete a borrowed
  icon, leak an owned replacement icon or retain a freed item. No current
  application trigger is claimed.
- **Suggested fix**: Remove the unused replacement API, or reject self
  replacement and copy only selection/focus/enabled/drag state while
  preserving the replacement's ownership bits.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source/caller search only).
- **Related**: S0 unused-section inventory.

### S7-010 - Unused moveItem double-adjusts adjacent tracked indices

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/IconList.cpp:5780` (`IconList::moveItem`)
- **Evidence**: Moving item 1 to 0 with `current == 0` first increments
  `current` to 1 in the shifted range, then sees `current == oldindex`
  and resets it to 0. The current item should have remained the original
  item, now at index 1. The same ordering affects anchor, extent and
  viewable. Whole-tree searches found no caller of this IconList method;
  `ComboBox` forwards to FOX's `FXList` instead.
- **Impact**: Dormant identity corruption if this inherited API is reused.
- **Suggested fix**: Remove the unused method or compute each new index
  from its original value with mutually exclusive cases.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; identity probe pending).
- **Related**: S0 unused-section inventory; S7-007 is a separate live
  sorting path.

### S7-011 - Selectable labels do not implement Ctrl+C

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/TextLabel.cpp:1557` (`TextLabel::onKeyPress`),
  `:1423` (`onCmdCopySel`)
- **Evidence**: The `KEY_c`/Control branch only breaks out of the switch
  and returns 0. It never sends `ID_COPY_SEL`; only the Sun Copy key
  (`KEY_F16`) invokes that command. The selectable labels in Properties
  (`src/Properties.cpp:696`, `:711`) and BrowseInputDialog
  (`src/BrowseInputDialog.cpp:66`) have no target that could supply a
  replacement handler.
- **Impact**: Selecting a location/message and pressing Ctrl+C does not
  put that text on the clipboard, despite the dialog's intended
  copy/paste use. X11 primary selection remains a workaround.
- **Suggested fix**: Route Ctrl+C (including the intended Caps Lock
  variant) to `ID_COPY_SEL`, matching the existing text-field behavior.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source-confirmed; clipboard probe pending).
- **Related**: The BrowseInputDialog comment at line 63 explicitly states
  the copy/paste purpose.
