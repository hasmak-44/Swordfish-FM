# S7: custom widgets

Baseline: `69b03c20` (0.0.5 RC1). Audit started 14 December 2026,
17:38 UTC. In progress; no application, test, build or packaging changes.

## Coverage

- `src/IconList.h`: all 890 lines; implementation/caller cross-check ongoing.
- `src/IconList.cpp`: through line 2050; continue at line 2051.
- `src/TextLabel.cpp/.h`, `src/TabButtons.cpp/.h`: not yet read.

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
