# S19 post-report follow-up

Baseline: `69b03c20` (0.0.5 RC1). This supplemental finding was recorded
after the consolidated report and is not included in its 470-issue totals.

### S19-FU-001 - Narrow Key Bindings dialog clips shortcut values

- **Severity**: Low
- **Category**: UI / layout
- **Location**: `src/KeyBindings.cpp:96-111,128-129`
- **Evidence**: In an Xvfb run, the default 800x600 dialog showed all three
  columns. Resizing it to 620x460 clipped the Key Binding column to a narrow
  sliver, with the vertical scrollbar overlapping its content. The lists use
  `HSCROLLER_NEVER`, and their column widths are set once from `getWidth()`
  during construction. An independent screenshot review confirmed the clipping.
- **Impact**: Shortcut values cannot be read in a narrow Key Bindings window.
- **Suggested fix**: Recalculate column widths when the dialog is resized,
  provide a horizontal scrollbar, or enforce a minimum size that keeps all
  columns readable.
- **Effort**: S
- **Confidence**: High
- **Verification**: Reproduced in Xvfb at default and narrow sizes. WP-01
  captures on both dark and light hosts also show the Global tab's Registry
  Key column taking space from Key Binding after returning from 620x460 to
  800x600. Compare `bindings-global.png`, `bindings-global-narrow.png`
  and `bindings-global-restored.png` in the theme dialog-layout run. Verify
  both tabs before, during and after the resize when correcting it.
- **Status**: Deferred to WP-16 in the [agreed fix plan](../FIX-PLAN.md).
  This finding is separate from the consolidated baseline totals.
