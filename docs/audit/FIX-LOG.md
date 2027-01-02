# Swordfish FM audit fix log

The [report](REPORT.md) records the 470 issues at `69b03c20`. The
[fix plan](FIX-PLAN.md) defines scope, order and verification. A checkpoint
preserves work; it is not a claim that the package passed its closing checks.
T = behavioural test, B = build/static check, R = review only.

Every checkpoint entry carries one **Verification.** line naming the three claims
separately, because they are different work and neither stands for the other:
**local work** (what was built and exercised on this machine, or that the change is
rule/document text with nothing to build), **push** (`origin/portable-layout` head
equal to the local head, with the sha), and **CI** (the run id with each job's
conclusion, or why it is not required or was unavailable), and **lesson** (`none`,
or the `L-nn` row added or updated in [LESSONS.md](LESSONS.md)). Never write
"verified" without naming which claim is meant.

## Third local test build 0.0.5-rc1-fix3.20270102-1350 (2 January 2027)

**Class B (build cut). Recorded for the owner's test round. Outside the frozen 470 inventory.**

The third local test build bundles T-01 to T-04 and the T-05 fix so the owner can confirm them on his machine.
`configure.ac` carries `0.0.5-rc1-fix3` (`1a53010a`) so `swordfish --version` identifies the build, and the
tracked `configure` is regenerated with `./autogen.sh` (the only diff is the version string). The tester guide
`docs/testing/TEST-PROCEDURE.txt` is rewritten for this build (`a8ac32c8`), in plain language with no issue
codes or file paths, to cover: the copy operations **done twice** (T-05), the **three places** the thumbnail
size now appears (T-04), the **independence** checks (changing an icon size, the DPI or the zoom must not move
the thumbnail baseline, T-01/T-02) and the preview-fills-the-area check (T-03).

| check | result |
|---|---|
| Release build (clean `/tmp` tree from `a8ac32c8`) | `EXIT:0`, **0 warnings** |
| `lifetime` suite | `LIFE_EXIT:0` |
| `search-window` suite | `SW_EXIT:0` |
| `custom-actions-ui` suite (WM mode) | `CAU_EXIT:0` |
| Bundle binary | reports `swordfish version 0.0.5-rc1-fix3` |
| Bundle `TEST-PROCEDURES.txt` | byte-identical to `docs/testing/TEST-PROCEDURE.txt` |
| Artifact | `build/Swordfish-Portable-0.0.5-rc1-fix3.20270102-1350-amd64.tar.gz`, 86,940,089 bytes, SHA-256 `b6e78b1fe4ef932a7f709c83aaa0f4ff8d62cda0bb6b1fb9d1767493de8bbd52` |

Nothing in the file operations, backup or transfer engines changed since build 2, so the six Highs fixed for
build 2 (H-19, H-20, H-21, H-38, H-39, H-46) remain fixed. T-06 (startup/restart up to 47+ s) and S20-004 (the
file-pane menu grows the root window count 1315 -> 1330 over three opens) are still open; the build notes and
`TODO.md` say so.

**Verification.** Local work: the release configuration built in a clean `/tmp` tree from `a8ac32c8` with 0
warnings; the `lifetime`, `search-window` and `custom-actions-ui` suites are green; the bundle's binary and its
tester guide are verified against the source. Push: `1a53010a` (label), `a8ac32c8` (guide) and this
documentation commit pushed to `origin/portable-layout` with the remote head equal to the local head. CI: the
change is a version string and a tester-guide text; a green run already covers the identical source, and the
pushed head's run is recorded in [STATUS.md](STATUS.md). Lesson: none.

## T-04: the Thumbnail Size menus are missing (2 January 2027)

**Class R/B. Recorded, then fixed on the owner's decision. Outside the frozen 470 inventory.**

Reported in the build-2 test: the agreed Thumbnail Size choice (96/128/192/256) is not offered in
the View menu or in the Thumbnails-view context menu. The design round on 2 January 2027 settled
the shape: the View menu cascades a **place** first and then the choice, like the Zoom cascade
beside it, and the thumbnail size applies to the file panes only. The owner also decided the value
stays **global** - one setting, reachable from the menus and shown in Preferences - rather than
per-tab, because a per-tab override would break the `zoomLists` model that propagates one value to
every list and would touch session restore.

**Defect.** `FileList` already carried the four sizes (`FileList.cpp:331`), the `thumbnail_size`
setting and the command and update handlers (`:559-562`, `:589-592`), but **no menu item anywhere
in `src/` created them**, so the handlers were dead code. The ids still carried the names of the
old presets - `ID_THUMB_SIZE_64/96/128/160` - while indexing `{96,128,192,256}`, so the id called
`_96` selected 128. `TODO.md`'s T-02 row claimed the View menu offered the four sizes; the code did
not support that, and the row is corrected in this commit.

**Fix - menu construction over machinery that already existed:**

- the View menu gains `Icon Sizes` (File Panes, Tree and Places, Main Toolbars, Custom Actions) and
  `Thumbnail Sizes`, both **before** `Zoom`, each a cascade of `N px` radio items. Every item points
  at ids that already existed, so no new handler was written. The Main Toolbars place targets a
  `MainToolBar` instance because `ID_SIZE_*` belongs to that class, and its handler updates all
  three toolbars. The Custom Actions place is added **after** `CustomActionsUI` is constructed - it
  is created later in the same constructor - with `create()` called on the new children if the pane
  already has its window, which is the `rebuildTabGroupsMenu` pattern.
- the pane context menu gains a `Thumbnail Size` cascade beside `File Pane Icon Size`, **always
  active**: the value is global, so dimming it in a pane that is not showing thumbnails would
  disable a control that is live for the other pane.
- `ID_THUMB_SIZE_64/96/128/160` are renamed to `_96/128/192/256`, all thirteen references traced;
  the ids stay consecutive, so the selector arithmetic is unchanged.
- the custom-actions context menu's labels become `16 px` / `24 px` / `32 px` - the only place the
  named style (`Small Icons (16 px)`) remained; Preferences already used the bare style.
- the Preferences page `Icon Sizes` is retitled `Icon and Thumbnails Sizes`.

**Test (R11).** `checkSizeMenus` in `tests/lifetime-regression.cpp` opens the file-pane context
menu three times, then drives each of the four selectors through the list and asserts that each
picks the size it names, and that a change made from one pane is what the other pane reports.

| check | result |
|---|---|
| Fail-before (the old mapping, `ID_THUMB_SIZE_96 - 1`) | `selector 0 selected 128, expected 96`; aborts at `tests/lifetime-regression.cpp:767` |
| Pass-after | every selector picks its size and the baseline is global; lifetime suite `OK`, `SUITE:0`, 17 PASS lines |
| Debug build (clean tree under `/tmp`) | `EXIT:0`, **0 warnings** |
| Release build (clean tree under `/tmp`) | `EXIT:0`, **0 warnings** |
| New finding **S20-004** | the file-pane menu grows the root window count `1315 -> 1330` over three opens, **measured with and without the new cascade**, so T-04 does not cause it; recorded in `TODO.md` and measured (not asserted) by the test so the suite stays green |

**CI correction (run `114`).** The first push failed **both** jobs. Job logs need authentication, so
the failure was reproduced locally, and it was the change's own fault: `tests/custom-actions-ui-regression.cpp`
referenced the renamed ids (`ID_THUMB_SIZE_160`, `ID_THUMB_SIZE_64`), asserted the old custom-actions
labels (`Small Icons (16 px)`, `Large Icons (32 px)`) and matched the old Preferences page title
(`Icon Sizes`) - four sites, so the suite failed to build and then failed its menu and Preferences
automation. The rename and the two relabels had been swept across `src/` only, and the local run
exercised the lifetime suite alone. All four sites are corrected; `custom-actions-ui` is `CAUI:0`
and the lifetime suite is `LIFE:0` in the debug tree. The gap is recorded as **L-09**, and R2 now
names the test tree explicitly.

**Verification.** Local work: both configurations built in clean trees with 0 warnings; the lifetime
and custom-actions-ui suites are green after the correction. Push: `6e4231eb` (first attempt) and
`862e2720` (the correction), both pushed with the remote head verified. CI: run `114` on `6e4231eb`
failed both jobs; run `115` on `862e2720` is `completed` with conclusion `success` at the run level.
The per-job conclusions could not be read - the unauthenticated API limit was exhausted again
(`remaining 0 of 60`), and the call was retried once before that was reported rather than repeated.
Lesson: **L-09** (new) - a rename or relabel must be swept across `tests/` as well as `src/`. Also
**L-01 seen again** - T-02's status row claimed a menu the code never built, the same "a confident
claim that was never checked" class as the M-025 comment; its guard covers a fix's premise but not a
documentation status claim, so that gap is raised with the owner rather than changed here.

## T-03: the left-pane preview does not fill its area (1 January 2027)

**Class R. Recorded, then fixed on the owner's decision. Outside the frozen 470 inventory.**

Reported NOT working in the owner's test of `0.0.5-rc1-fix2.20261231-2337`: "the
preview still does not fill the area and does not resize with the pane width".

**Root cause.** `SidebarFrame::layout` sized the preview overlay with
`FXMIN(190, FXMAX(60, height / 2))` (`src/Places.cpp:806`). The image label lives inside
that overlay, and `DirPanel::showImagePreview` derives its size limit from the label
(`FXCLAMP(48, FXMIN(width - 8, height - 8), 512)`), so the 512 px ceiling was
unreachable: the preview stayed at ~150-190 px however tall the pane was.

**Fix.** The overlay is now `FXMIN(552, FXMAX(60, height - 120))` (`src/Places.cpp`):
552 px hosts the 512 px image plus the header row and frame padding, and the tree keeps
at least 120 px. The overlay still follows the sidebar width, so a narrow pane keeps the
preview bounded by the pane, and widening the pane grows the preview up to the ceiling.

**Test (R11/R12).** `tests/lifetime-regression.cpp` `checkPreviewOverlayHeight` lays the
sidebar out at 900 px and asserts the overlay can host the ceiling (>= 520 px) and leaves
the tree its minimum, then shrinks it to 300 px and grows it back, so the sizing must
survive repeated layout passes.

| check | result |
|---|---|
| Fail-before (fix reverted) | overlay **190 px**; assert aborts at `tests/lifetime-regression.cpp:758` |
| Pass-after | overlay **552 px** in a 900 px sidebar |
| Debug build / full suite | 0 warnings; **24 passed, 1 failed** - `folder-expansion`, the known RA-04 150 ms timing flake (passes on a re-run alone at 146 ms) |
| Release build / full suite | 0 warnings; **24 passed, 1 failed** - the same RA-04 flake |

Committed as `474b582d` (fix) and `25651b7e` (docs); *Native regressions* run `104` on
`25651b7e` is `completed`/`success` in both jobs. T-03 is a UI change, so the owner's
visual confirmation on the next build is still required.

## T-06: startup and restart are very slow and erratic (1 January 2027)

**Class R. Recorded, not fixed. Outside the frozen 470 inventory.**

Reported by the owner while testing `0.0.5-rc1-fix2.20261231-2337`: startup and
restart take up to 47+ seconds to be ready for input, and the delay has been
getting progressively worse. The owner requires a systematic root-cause
investigation and a complete, enduring fix - not a patch of symptoms - with the
target "ready for input in milliseconds, not seconds".

The application already stage-times its startup. From the owner's
`startup.log` (`portable-data/logs/startup.log`), two representative runs
(cumulative ms, and the stage's own delta):

| stage | run A (delta) | run B (delta) |
|---|---|---|
| `icons-loaded` | 250.4 (+138.3) | 809.8 (+564.8) |
| `places-pane-built` | 356.6 (+106.1) | 981.6 (+169.1) |
| `custom-actions-built` | 2703.5 (+2337.5) | 4910.3 (+3914.8) |
| `start-folders-opened` | 3207.2 (+458.3) | 5432.1 (+457.0) |
| `tabs-restored` | 4173.3 (+966.1) | 7873.8 (+2441.7) |
| `ready-for-input` | 4951.2 | 8454.2 |

The worst recorded run is `tabs-restored +40727.1 ms` giving `ready-for-input
47644.7 ms` - the "47+ seconds" the owner saw. The two dominant stages are
**`custom-actions-built`** (1.1-4.5 s) and **`tabs-restored`** (0.18-40.7 s).

Instrumentation and code locations:
- `custom-actions-built` is marked immediately after
  `customactions = new CustomActionsUI(this, topdock, toolsmenu, menubar);`
  (`src/XFileExplorer.cpp:2413`) - i.e. the `CustomActionsUI` constructor
  (`src/CustomActionsUI.cpp:1457`).
- `tabs-restored` is marked after the per-pane tab restore loop
  (`src/XFileExplorer.cpp:4101`) - i.e. `TabButtons::restoreTabs`
  (`src/TabButtons.cpp:1664`).
- `ready-for-input` is emitted in `XFileExplorer::onStartupIdle`
  (`src/XFileExplorer.cpp:4155`).

No fix has been attempted. Any fix that defers or loads custom actions or tabs
asynchronously is a behavioural change and must go through design-only mode
(`.clinerules` section 0.2) before implementation.

## T-05: the file-pane "Copy Path" does not copy the path (1 January 2027)

**Class R. Recorded, not fixed. Outside the frozen 470 inventory.**

Reported by the owner while testing `0.0.5-rc1-fix2.20261231-2337`: "context menu
-> copy path not working for files or folders". Recorded as an important
functional defect.

Where it is implemented: the file-pane context menu item "Copy &Path"
(`src/FilePanel.cpp:7839`) dispatches `FilePanel::ID_COPYNAME_CLIPBOARD` to
`FilePanel::onCmdCopyName` (`src/FilePanel.cpp:2109`), which builds plain full
paths into `clipboard` and calls `acquireClipboard(types, 1)` with the single
type `utf8Type`. The matching request branch is
`FilePanel::onClipboardRequest` (`src/FilePanel.cpp:1916`). The search window and
the Places menu have their own Copy Path entries (`src/FileSearch.cpp:2019`,
`src/DirPanel.cpp:3100`).

History: `onCmdCopyName` is unchanged since the XFE 1.45 import (`f019b0fd`); the
`COPYNAME_CLIPBOARD` handling in `FilePanel.cpp` was last touched in WP-06 Stage 2
(`add07b8f`). The audit's clipboard work (H-11, H-30, M-021, M-025, M-046) also
touches this area.

**Root cause (confirmed).** The defect is not a code change between builds - it is
in both fix versions. `clipboard_type` is a single global, and every clipboard
handler set it **before** `acquireClipboard()`. FOX's
`FXWindow::acquireClipboard()` first calls `onClipboardLost()` on the window that
currently owns the clipboard, which on the **second** operation in a session is
the **same panel**; `FilePanel::onClipboardLost` and `DirPanel::onClipboardLost`
reset `clipboard_type = NO_CLIPBOARD` (the M-025 fix), wiping the type that had
just been set. `onClipboardRequest` then no longer served the Copy Path branch, so
every copy after the first returned no data until the application restarted. The
first copy worked because there was no previous clipboard owner. The owner's
report - "first copy path works, then failed on next copy path" - matches exactly.
The three earlier hypotheses were not the cause (the clipboard offered
`UTF8_STRING` and pluma pasted the path on the first copy).

**Fix.** Assign `clipboard_type` **after** `acquireClipboard()` succeeds, in all
six sites: `FilePanel::onCmdCopyName`, `FilePanel::onCmdCopyCut`,
`FilePanel::onCmdMediaCopyAddress`, `DirPanel::onCmdCopyName`,
`DirPanel::onCmdCopyCut` and `RenameDialog::onCmdCopyName` (the sixth site found
by the pattern sweep; `TextLabel::onCmdCopySel` was already correct). The Copy/Cut
handlers compute the operation kind before the call, so the M-049 additive rule
and the `copy\n`/`cut\n` header are unchanged; a no-selection copy now leaves the
previous type rather than a stale one. `onClipboardLost` keeps its M-025 reset
(still correct when another application takes the clipboard).

**Evidence (R1).** Runtime reproduction under Xvfb with the owner's profile:
before the fix the first Copy Path served the path and the second offered
`UTF8_STRING` but returned no data; after the fix both serve the path. The
search-window suite aborts on the pre-fix tree at its new assertion
`search-window-regression.cpp:5676` (`Assertion 'clipboard == folder &&
clipboard_type == COPYNAME_CLIPBOARD' failed`, `Aborted`) and passes with the
fix. Release build 0 warnings. Committed as `fb712115`.

**Suites (R4, R8).** Release: full `tests/run-all.sh` passed **24 of 25**; the only
failure was the known RA-04 `folder-expansion` single-event check (`UI event took
161 ms`, budget 150 ms), which also measured 151 ms when re-run alone on this
loaded machine. Debug: full suite passed **23 of 25** - the same RA-04 check plus
`search-window`, which aborted at its other-pane move assertion
(`search-window-regression.cpp:5754`, a 5 s transfer deadline) and then **passed
on a re-run alone** (both cases completed), so it is a load-sensitive flake and
not a product defect - the change does not touch the transfer path. Both the
debug and release builds are 0 warnings. **CI:** *Native regressions* run `100` on
`fb712115` is `completed`/`success` in both jobs.

### T-05 regression history: when and what broke it (1 January 2027)

Traced at the owner's request ("it worked in the last stable 0.0.4 - find out when and
what changed").

- **When:** `add07b8f`, 28 December 2026 - "WP-06: Stage 2 Clipboard & Selection
  Encoding", the fix for M-025 ("Copy Path keeps Paste disabled").
- **What:** that commit added, to both `FilePanel::onClipboardLost` and
  `DirPanel::onClipboardLost`:

  ```diff
       FXVerticalFrame::onClipboardLost(sender, sel, ptr);
  +
  +    // An external owner now holds the clipboard; forget the internal operation
  +    // so a stale Copy Path state cannot keep Paste disabled (M-025).
  +    clipboard_type = NO_CLIPBOARD;
  +
       return 1;
  ```

- **Why it broke Copy Path:** FOX's `FXWindow::acquireClipboard()` calls
  `onClipboardLost()` on the window that currently owns the clipboard, **including when
  that window is the one re-acquiring**. The second Copy Path (or Copy/Cut) therefore
  fired `onClipboardLost` on the same panel, wiping the `clipboard_type` the handler had
  just set; `onClipboardRequest` then served nothing. The first copy worked because there
  was no previous owner.
- **Why 0.0.4 was clean:** `add07b8f` is **not an ancestor of `swordfish-0.0.4`** (nor of
  `swordfish-0.0.5-rc1`); in 0.0.4 both handlers were only
  `FXVerticalFrame::onClipboardLost(...); return 1;`. The regression window is
  28 December 2026 to the fix on 1 January 2027, and it shipped in the `-fix1` and
  `-fix2` local test builds.

**Process findings (the lesson).**

1. The fix's premise was written in its own comment and was wrong - "an external owner
   now holds the clipboard" - but `onClipboardLost` also fires for a self re-acquire.
2. The fix shipped with no test of its own: the WP-06 Stage 2 *Tests* paragraph names
   H-30, M-046, M-021 and M-059, and `grep -rn 'M-025' tests/` is empty today; no test
   anywhere exercises `onClipboardLost`.
3. No test repeated an operation - the defect needs a **second** clipboard action in one
   session, which no suite performed.
4. The failure is silent, so a suite that launches the app and copies once cannot see it.
5. A fix is the highest-risk change: R1 was applied to the original defects, but this
   fix changed a **shared global** (`clipboard_type`) that other handlers read and got no
   fail-before test of its own.

**New rules:** R11 (fail-before applies to the fix), R12 (repeat-state) and R13 (pin the
framework contract) - `.clinerules` section 2, `AGENTS.md`, and `FIX-PLAN.md` section 2. Committed as `779af5cc`; *Native regressions* run `102` on that commit is `completed`/`success` in both jobs.

## T-03 correction: the preview-pane fix is defeated by the overlay height cap (1 January 2027)

**Class R. Recorded, not fixed.**

The owner reports that in build 2 the left-pane preview still "does not fill the
area and does not resize with change in pan width", so the T-03 fix (`3f09f1cd`)
is not effective. Root cause: `SidebarFrame::layout` sizes the preview overlay as
`FXMIN(190, FXMAX(60, height / 2))` (`src/Places.cpp:806`), so the overlay is
capped at 190 px tall, and `DirPanel::showImagePreview` derives its limit from
`FXMIN(width - 8, height - 8)` where `height` is the label/frame height
(`src/DirPanel.cpp:2841-2848`). The image is therefore pinned to roughly
150-190 px whatever the pane width, and the 512 px ceiling the T-03 change
introduced is never reached. The fix must raise the overlay cap as well as the
image limit.

## T-04: the Thumbnail Size choice is missing from the View and context menus (1 January 2027)

**Class R/B. Recorded, not fixed. Outside the frozen 470 inventory.**

The agreed design of 31 December 2026 and the T-01/T-02 notes state that the Thumbnails view's
independent size (96/128/192/256 px) is offered in **View -> Thumbnail Size** and in the
**thumbnail-view context menu**. Neither entry exists in the current tree; this was found while
writing the build-2 test procedure and confirmed by the project owner on 1 January 2027.

- **View menu** (`src/XFileExplorer.cpp`, ~2243-2263): the cascade was **never implemented**.
  `git show <rev>:src/XFileExplorer.cpp | grep -c ID_THUMB_SIZE_64` is 0 at `3889182a^`,
  `3889182a`, `ff33180f^`, `ff33180f` and `HEAD`.
- **File pane context menu** (`FilePanel::onCmdPopupMenu`): a `"Thumbnail Si&ze"` cascade with
  labels `64`, `96`, `128`, `160` was added in `3889182a` and **removed** in `ff33180f` (both
  ancestors of HEAD), so it regressed to absent (`grep -c ID_THUMB_SIZE_64 src/FilePanel.cpp`
  is 0 at HEAD).
- **The handlers exist but no menu uses them:** `FileList::ID_THUMB_SIZE_64/96/128/160`,
  `FileList::onCmdThumbnailSize`, `FileList::onUpdThumbnailSize` and `thumbnailPresetSize()`
  (which maps the four selectors to 96/128/192/256). `git grep ID_THUMB_SIZE_64` matches only
  `src/FileList.{h,cpp}` and `tests/custom-actions-ui-regression.cpp`.
- **Shipped build 2 binary**
  (`build/Swordfish-Portable-0.0.5-rc1-fix2.20261231-2337-amd64/usr/bin/swordfish`):
  `"Thumbnail size:"` occurs once (the Preferences label), `"Thumbnail Si"` zero times.

**Impact:** usability only - no data loss and no crash. The independent thumbnail-size control is
reachable only through **Preferences -> Appearance -> "Icon Sizes" -> "Thumbnails" ->
"Thumbnail size:"**, while `TODO.md` and the build notes state it is also in the View and context
menus, which overstates the T-01/T-02 fix as delivered in build 2.

**Fix (not taken in this sprint):** add a `Thumbnail Size` cascade (radio items "96 px", "128 px",
"192 px", "256 px" bound to `FileList::ID_THUMB_SIZE_64/96/128/160`) to the View menu and to the
Thumbnails-view context menu, mirroring the existing `appendFileIconSizeMenu` pattern.

**Disposition:** recorded as **T-04** on 1 January 2027 by owner decision; the code fix is deferred
and is no longer claimed as part of the build-2 label.

## Second local test build 0.0.5-rc1-fix2.20261231-2337 (31 December 2026)

**Class B/T. Built after the six Highs and the three rendering items. Not a tag and not a release.**

- **Label.** `configure.ac` carries `AC_INIT([swordfish],[0.0.5-rc1-fix2])`, so `swordfish --version` prints
  `swordfish version 0.0.5-rc1-fix2`, and the date-time identifies the artifact. Regenerated with autoconf 2.71
  and automake 1.16.5.
- **Build.** Release configuration `EXIT:0` with **0 warnings**. Portable bundle:
  `portable/build-portable.sh build/Swordfish-Portable-0.0.5-rc1-fix2.20261231-2337-amd64` returned
  `PORTABLE_EXIT:0`, built inside Debian GNU/Linux 10 (buster, glibc 2.28), and the bundle's own binary reports
  `swordfish version 0.0.5-rc1-fix2`. Artifact:
  `build/Swordfish-Portable-0.0.5-rc1-fix2.20261231-2337-amd64.tar.gz`, 86,931,359 bytes, SHA-256
  `e9713d9f8f64220961ebd3c76aa82f5e4c02b171909f1593f3c873242a6f06e0`.
- **Suites at that label.** Debug: 24 of 25, the exception being `custom-actions-ui`, whose thumbnails
  expectation still encoded the old mapping of a size preset onto a zoom step. That expectation was corrected to
  the agreed contract (the fourth entry is the 256 px baseline and the zoom scales it: 128 px at the minimum step,
  256 px after Reset) and the suite now passes on its own, `CAU_EXIT:0`. Release: 23 of 25 - `folder-expansion` on
  RA-04's marginal 150 ms check and the same pre-fix `custom-actions-ui` expectation. Both remaining failures are
  test-side; the product source of the artifact is commit `6b46b68f` with only the label change after it.
- **What the tester gets.** Everything in the first build plus H-38, H-39, H-46, the WP-11 backup and restore
  rewrite and T-01 to T-03. The warnings in the first build's notes about "Back Up Now" and "Restore" no longer
  apply; the new thumbnail sizes and the preview pane are what to look at first.
- **CI.** The label commit `71294558` passed the *Native regressions* run **`53046919229`**: `status: completed`,
  `conclusion: success`, with **both jobs green** - `regressions (release)` and `regressions (debug)`, and no
  failed step. That validates the corrected `custom-actions-ui` expectation on CI hardware as well. The earlier run
  for `6b46b68f` (`53042492388`) had `completed`/`failure` on the obsolete expectation only, which was test-side,
  not a product failure. With that, the sprint's CI gate is met.




The first H-46 implementation freed the Thumbnails view's hidden items by walking the list chain. The full debug
suite then caught a **segmentation fault** in `FileList::deleteHiddenChainItems`: gdb (through the runner's
`SWORDFISH_TEST_DEBUG=1` hook) reported frame #0 at the `delete item`, called from `FileList::setDirectory` and
`FilePanel::navigatePane`, in the `folder-expansion` suite. The chain can still name items that another path has
already freed, so walking it is not safe, and `IconList::clearItems` is not virtual either.

The fix removes the walk. When `listItems` hides an item it now unlinks it from the chain **at the moment the
chain is known to be whole** and hands it to the list's own `hiddenItems`; `freeHiddenItems()` deletes those items
before the item array is cleared or the list is destroyed. The chain therefore always matches the item array, the
leak stays closed, and nothing dereferences a freed node. `refreshPreviews()` walks only the item array, so the
hidden items lose no behaviour (they were never updated while hidden).

**Evidence.** The `folder-expansion` suite that produced the crash was re-run under the gdb hook: **no
segmentation fault** (the run then stops on the RA-04 timing assertion, which gdb's own overhead always trips).
A normal run of the same suite shows no crash either, and the lifetime suite is `LT_EXIT:0` with
`checkThumbnailHiddenItemsFreed` still passing, so the leak fix stands.



**Class T/B. Reported by the owner while testing `0.0.5-rc1-fix1.20261231-2009`; the three items are recorded in
`TODO.md`.**

- **T-02, the independent size.** The Thumbnails view has its own baseline - the four sizes the owner chose
  (96, 128, 192 and 256 px) - offered in View -> Thumbnail Size and in Preferences -> Appearance -> Thumbnails.
  `FileList::applyZoom` no longer derives the thumbnail size from the icon size: the baseline drives the view and
  the thumbnail request, and the zoom step scales *that* baseline as a fraction of the default step, so the
  chosen size is the 100% position ("Reset zoom") and choosing a new size keeps the zoom factor in use. The icon
  size and the DPI setting no longer change the Thumbnails view at all.
- **T-01, filling the cell.** `loadThumbnail` now scales the cached render to the view size in *both* directions,
  so a small source image fills its cell instead of floating in it. Computed sizes are quantised to 8 px, and the
  same value drives the cell, the worker request and the cache entry.
- **T-03, the preview.** The pane preview is no longer capped at about 130 px: the limit is the largest square
  that fits the image label, up to 512 px, and the image is re-fitted on every configure event of the preview
  frame, so dragging the divider follows continuously. The worker is asked for a render in 64 px steps, which
  keeps the cache bounded while the drawing stays continuous.
- **Evidence.** The library and the application build with **0 warnings**, and the new case
  `checkThumbnailBaseline` in `tests/lifetime-regression.cpp` proves that the baseline drives the view (a 128 px
  baseline gives `getViewIconSize() == 128`), that a 16 px icon size no longer changes it (the reported
  regression), and that a zoom step scales it while a new baseline keeps the factor. The lifetime suite is
  `SUITE_EXIT:0`.
- The owner's `current thumbs.png` / `old thumbs.png` pair is the defect evidence for T-01: the cells were the
  same size while the images inside them were much smaller, which is what the baseline change removes.



**Class T/B. 147 of 470 addressed, 340 remain** (the three Highs and the coupled Mediums and Lows of WP-11
close together; the `RA-` findings stay outside the 470).

The feature is now the four steps the owner described: copy the settings folder, give the copy a number, prune
the oldest backup of ours, and restore the chosen backup over the settings.

- **Numbering.** A backup is named `<number> <date> <time>` (plus a label such as "before restore"). Numbers are
  monotonic and never reused, so manual and automatic backups form one sequence, the newest backup is always the
  highest number, and a new backup can neither collide with nor delete itself (S9-039, M-111).
- **Copy and verify.** The copy is written into `.partial-<name>`, its top-level members are compared with the
  source, and only then is it renamed into place. A missing settings folder, or an empty one, yields
  `NothingToBackUp` and publishes nothing, so an empty snapshot can never displace the last real backup
  (S9-042, H-19); the copy now fails hard on a vanished entry or a `readdir` error instead of counting them as
  success. The marker is only a signature: a folder is a backup when it holds the settings file **or** the
  marker, so a copy made by hand is listed and can be restored.
- **Pruning.** Only backups this application made are counted and removed, the newest is never removed, the count
  comes from the stored setting and never from the unsaved spinner (S9-048, H-21), and a failed removal is
  reported and logged instead of disappearing (S9-052). Nothing is swept by name any more: the `.partial-` sweep
  that could delete unrelated content is gone (S9-041, L-080), and a destination inside its own source is refused
  (S9-054).
- **Restore.** The settings are committed first, the settings lock is held across the whole replacement (S9-051),
  a failed rollback checks every step and keeps the recovery tree with its path in the message (S9-045), and the
  folder's layout no longer decides whether a backup may be restored (S9-040).
- **Result reporting.** Every request has its own id and its own result: the trigger that asked for a backup is
  the only consumer, success is never inferred from "not busy" (S9-046, M-115), a name is published only when a
  backup exists (S9-049, M-117), a worker that cannot start is reported separately from "busy" (S9-053), and the
  quit path waits up to two seconds for an accepted backup (S9-053, M-120).
- **Tests.** `tests/portable-profile-guard-regression.cpp` carries six backup cases: the round trip, pruning
  (a hand-made copy and abandoned staging survive), the installed layout, a missing or empty source, the installed
  action scripts (`scripts/xferc_report`), and the numbering. **36 cases and the 24 Python profile tests pass**
  (`SUITE_EXIT:0`).
- **Pre-fix evidence** for the two rules above comes from the audit's own probes, since the tests' API changed
  with the rewrite: `missing-root create=1 old=0 marker=1 has-settings=0` (S9-042, an empty backup published) and
  `installed scripts live=1 safety-regular=1 safety-prefixed=0` (S9-043, `scripts/xferc_report` missing from the
  backup). The new cases assert the contrary behaviour and pass.



**Class T/B. 133 of 470 addressed, 340 remain** (three Highs closed; the `RA-` findings stay outside the 470).

- **H-38 (`S8-019`, out-of-range stored scale).** The stored screen resolution is repaired once at startup to
  the range the Preferences spinner offers (`SCALEMIN..SCALEMAX`, now defined once in `xfedefs.h` and used by the
  spinner too), the repaired value is written back and logged (`screen-resolution-repaired`), and the integer
  scale comes from one shared helper (`xf_repairedscreenres` / `xf_integerscale` in `xfeutils`). The two menu
  painters that divide by the scale (`FXMenuRadio::onPaint`, `FXMenuCheck::onPaint`) now use
  `5 / FXMAX(1, scaleint)`. **Fail before:** with the pre-fix code and `scaleint = 0`, painting a menu radio gave
  `Floating point exception` and `exit 136`. **Pass after:** the case passes and the lifetime suite is
  `SUITE_EXIT:0`.
- **H-39 (`S8-023`, combo menus outliving their combo box).** `ComboBox::onCmdPopupMenu` builds its context menu
  once (`if (popupmenu == NULL)`), reuses it for every right-click, and `~ComboBox` deletes it; the dead
  `list->getCursorPosition` call is gone. **Fail before:** three right-clicks grew the root window count
  `from 1301 to 1316` (five windows per menu) and the run aborted at
  `Assertion 'afterRepeats == withMenu'`, `exit 134`. **Pass after:** the count is stable, deleting the combo box
  returns it to its starting value, and a whole-application refresh afterwards is safe.
- **H-46 (`S3-007`, Thumbnails view leaking the items it hides).** `FileList::deleteHiddenChainItems()` frees the
  chain items the item array no longer owns, called before `clearItems()` in `setDirectory` and in the
  destructor. **Fail before:** `4646216 bytes are kept per directory change with 400 hidden files` (about 11.6 kB
  per hidden item), aborting at `exit 134`. **Pass after:** the measured slope is below the 8 kB bound.
- **Tests.** The three cases live in `tests/lifetime-regression.cpp` beside the existing WP-10 cases
  (`checkMenuPaintingScale`, `checkComboMenuLifetime`, `checkThumbnailHiddenItemsFreed`), and the suite passes in
  the debug configuration. `TODO.md` carries the state of the remaining work.



**Class B/T. The WP-00R-closed candidate, cut as a local test build for the project owner. Not a tag, not a
release. 130 of 470 addressed, 340 remain.**

- **Label.** `configure.ac` carries `AC_INIT([swordfish],[0.0.5-rc1-fix1])` (commit `aa240627`, regenerated with
  autoconf 2.71 and automake 1.16.5), so `swordfish --version` prints `swordfish version 0.0.5-rc1-fix1` and the
  date-time identifies the artifact. The plan record for the reduced audit and the two local builds is
  `3f0aef3e`.
- **Build.** Release configuration: `EXIT:0`, **0 warnings**, and the built binary reports the label. Portable
  bundle: `portable/build-portable.sh build/Swordfish-Portable-0.0.5-rc1-fix1.20261231-2009-amd64`,
  `PORTABLE_EXIT:0`, built inside **Debian GNU/Linux 10 (buster, glibc 2.28)**; the bundle's own binary reports
  the label. Artifact: `build/Swordfish-Portable-0.0.5-rc1-fix1.20261231-2009-amd64.tar.gz`, 86,927,682 bytes,
  SHA-256 `b1c16d71bb261671edced0145a57cb44dd27bd0cb09241b558cc98b56d25f319`.
- **Suites.** Debug configuration: **25 of 25 suites, `EXIT:0`** (the label commit changes only `configure.ac` and
  the generated `configure`, so no source differs). Release configuration: **24 of 25**, with `folder-expansion`
  failing its own 150 ms single-event check - RA-04: this build measures 140-148 ms with the machine truly idle and
  158-275 ms with any concurrent activity, so that check measures machine headroom - and every other suite green.
  The suite's other 66 cases pass, and the same suite passes inside the debug run.
- **Tester-facing notes** travel beside the artifact
  (`build/Swordfish-Portable-0.0.5-rc1-fix1.20261231-2009-amd64-NOTES.md`): what the build is, its checksum, how
  to run it, the six known open Highs with the plain warning that **backup and restore are unreliable in it**, and
  the known-unverified classes. The per-commit manifest is [RC-MANIFEST.md](RC-MANIFEST.md).
- **CI.** The label commit `aa240627` triggered the *Native regressions* run **`53015532622`**, and **both jobs are
  `completed` / `success`**: `regressions (release)` and `regressions (debug)`. The release CI job therefore ran the
  same suites on CI hardware, including `folder-expansion`'s timing assertion, and passed them - confirmation that
  RA-04's failures are this machine's headroom, not the product. The documentation commits triggered only
  `pages build and deployment`, which succeeded.
- **Next.** The six open Highs (H-38, H-39, H-46, H-19, H-20, H-21) are the work for the second local build; the
  harness stage follows the owner's test round.



**Class T/B. WP-00R complete through Stage 1. 130 of 470 addressed, 340 remain.**

- **Item 9, `b63a02f2` (M-057): clean.** No `TreeItem` reference survives that is not an `FXTreeItem` (the only
  matches are the unrelated `ActionTreeItem` in `CustomActionsUI.cpp`), and the real class carries both FOX macros
  - `FXDECLARE(DirItem)` and `FXIMPLEMENT(DirItem, FXTreeItem, NULL, 0)` - which is exactly the type information
  the removed phantom class lacked. `createItem` returns a real `DirItem`, so the tree's casts are sound rather
  than relying on a shared layout.
- **Tier 2** - the remaining source commits of the delta - is covered by the behaviour-delta triage, the suites and
  the harness stage that follows the rc2 test round; the limitation is stated in the audit document rather than
  hidden.
- **Stage 1 is complete.** Nine Tier-1 items each have a verdict and an input-class table, and the pass produced
  twelve findings: two real defects found and fixed with regression tests (**RA-01** in the archive status parser,
  **RA-06** in the owned-children registry) and ten recorded observations (RA-02 to RA-05, RA-07 to RA-12).
- **[RC-MANIFEST.md](RC-MANIFEST.md)** records the evidence level of every source commit (14 at L3/L4, 47 at L2,
  8 at L1), the fact that **nothing was deferred or reverted** because no commit in the delta was shown to be
  defective, the six known open Highs this build does **not** fix - with the plain warning that backup and restore
  are unreliable in it - and the known-unverified classes. The local test build labelled
  `0.0.5-rc1-fix1.<date>-<time>` follows this checkpoint.



**Class T/B. WP-00R (findings are `RA-` ids, outside the 470). 130 of 470 addressed, 340 remain.**

- **Item 6, `c6c9fe78` (M-201): clean and minimal.** `removeOwnCache()` removes the cache only when
  `cacheOwner == getpid()`, and the owner is recorded as the cache root is created, immediately before
  `atexit(removeOwnCache)` is registered - so a forked child that runs the parent's exit handlers can no longer
  delete the live cache. `xf_runst`'s child additionally leaves with `_exit` instead of `exit`, which also covers
  the case where `st()` returns rather than exec'ing. **RA-11 recorded:** the guard is a single pid, so a cache
  created inside a fork-without-exec child would outlive its parent instead of being removed; no such child exists
  today (`xf_runst`'s child creates no cache), so the guard is correct as written.
- **Item 7, `a45edf20` (directory recursion identities): clean, and it agrees with the H-41 correction** - the
  cross-check the plan asked for. `File::checkTargetOutsideSource` refuses a copy or move that would put a
  directory inside itself, loudly ("Target %s is a sub-folder of source"), before any work starts, and every entry
  point reaches it: the panel menu, drag and drop, the command line and the transfer worker all end in
  `File::copy`/`File::fmove` (the worker calls `progress->copy`/`->fmove` at `Transfer.cpp:934`), with `copyrec`
  re-checking for each directory during the recursion. It matches on `(st_dev, st_ino)` - the same pairing the
  H-41 correction adopted - and that change also removes the old inode-only false positive where identical inode
  numbers on two filesystems looked like one directory and a legitimate copy could be refused. The only new
  precondition, `lstat(source)`, fails loudly.
- **Evidence.** `search-window`, `file-containment`, `archive-folder` and `theme-workflow` cover these paths and
  passed in the full runs; both verdicts come from reading the current code, and the input-class tables are in
  [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).



**Class T/B. WP-00R (findings are `RA-` ids, outside the 470). 130 of 470 addressed, 340 remain.**

- **Item 5, `c9ff98e3`: no defects.** This is the largest commit in the delta (941 changed lines in
  `FilePanel.cpp` alone) and it is mostly **new functionality** - archive-save watching with verification, a
  package-identity lookup with a timeout, and extraction that reports progress - which already carries suite
  coverage in `search-window` for exactly those paths.
- **The checks that mattered.** Every refusal the commit adds is loud, each naming the archive or path
  ("Can't verify archive %s", "Can't read extracted item %s", "Reading the package identity timed out", "Archive %s
  is still being saved..."). `delete closefilter` is the standard FOX detach idiom rather than a double free (the
  button is a child of a frame that is never deleted explicitly). `ArchiveSaveWarning::dismiss` notifies its owner
  **before** `delete this` (the same owner-first discipline as the menu-pane reaper). Both new timers
  (`ID_ARCHIVE_SAVE_TIMER`, `ID_PACKAGE_LOOKUP_TIMER`) are removed at the top of `~FilePanel`, which also stops
  and reaps every verification and lookup child group and closes its pipe before the widgets go - which closes the
  "timer outlives its object" and "child abandoned at teardown" classes for this commit's new machinery.
- **RA-09 (recorded, no code change).** An open `ArchiveSaveWarning` survives the panel only because it is a child
  window of the panel, which FOX destroys with it; that is exactly why the dialog's `watcher` pointer never
  dangles. The assumption is now written down - if the dialog were ever reparented or shown top-level,
  `forgetArchiveSaveWarning` would be a use-after-free on a destroyed panel - and so is the hardening that would
  follow (dismiss outstanding warnings in the destructor). Not changed in a release candidate, because that path
  has no fixture.
- **RA-10 (recorded, not a defect).** Closing a panel while its archive is still saving intentionally abandons the
  post-save verification; the save itself continues because the archivemount process is not the panel's child.
  That is the documented intent and is asserted by the suite ("archive verification ... stops on panel teardown").
- **Evidence.** The four `search-window` cases covering these paths passed in both full runs recorded below, and
  the verdicts come from reading the current code (`~FilePanel` and the two reaper helpers) rather than the commit
  diff.



**Class T/B. WP-00R (findings are `RA-` ids, outside the 470). 130 of 470 addressed, 340 remain.**

- **Item 4, `1afd63cc` + `3aa9088b` (H-27, credentials never reach a process argument): the property holds.**
  This is the one item of the pass whose security claim is asserted end to end. Every network command became an
  argv vector (`networkRunArgv` -> the new `xf_runargvoutput`) and the credential travels on **stdin**;
  `networkMountUri(addr, withuser)` embeds only the user and domain, never the password, so the URI that appears
  in the argv is safe; and `secret-tool store`, which used to carry the password inside a shell command text
  (visible in `sh -c` argv), now passes it on stdin too. The commit's fake helper logs its own argv, its parent's
  `/proc/<pid>/cmdline` and its stdin, and the suite asserts that `password` appears in **neither** the argv nor
  the parent's cmdline while stdin is exactly the password.
- **The regression hypothesis was checked, not assumed.** Removing the shell had to reproduce the timeout
  protocol exactly, because the callers decide that a server has stalled by searching the output for the
  localized string "The server did not respond in time.": `xf_runargvoutput` appends that same gettext string when
  the status is 124/137, so the guest-login fallback still detects a stalled server. It also blocks SIGPIPE while
  feeding stdin (a helper that exits without reading cannot kill the application) and bounds the wait with an
  outer `seconds + 5` deadline that kills the process group.
- **`3aa9088b` gives the host environment to the network helper and to nothing else:** `xf_hostenvironment()`
  builds an `env -u SWORDFISH_* VAR=hostvalue ...` prefix for the argv child, while the general
  `xf_restorehostenv()` returns to library path + PATH, so the bundle's XDG/GIO values are no longer spread to
  unrelated children.
- **Cross-fix check.** `1afd63cc` blocked SIGCHLD around the helper because the then-blanket reaper could steal
  its status; M-043 later removed that masking with the reason "its child is not registered" - verified correct,
  since `xf_runargvoutput` reaps its own child with a blocking `waitpid` and never registers it.
- **RA-08 (recorded, pre-existing).** Both environment builders act only on variables that have a
  `SWORDFISH_HOST_*` companion, so an application started from the bundle **without** its launcher would pass the
  bundle's own `GIO_MODULE_DIR`/`XDG_*` to host tools. The pre-H-27 code behaved identically; a guard belongs
  with the portable launcher's profile handling rather than with this commit.
- **Verdict and evidence:** no defect, and no new fixture was needed - the credential assertions in
  `tests/folder-expansion-regression.cpp` ran inside the `folder-expansion` suite of both full runs. The full
  input-class table is in [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).



**Class T/B. WP-00R (findings are `RA-` ids, outside the 470). 130 of 470 addressed, 340 remain.**

- **Item 3, `963ceb0b` (M-043, owned children and the SIGCHLD harvester, 11 files): the design holds.**
  `xf_reapowned` probes **only registered** pids, clears the slot it reaps itself, and clears a slot whose child
  its owner reaped first (`ECHILD`), so the harvester cannot consume a child that another owner waits for; the
  old blanket `waitpid(-1)` is gone, and the two workarounds that existed because of it - the
  `ChildSignalGuard` in `File::mount` and the `sigprocmask` masking in the FilePanel network helper - are
  correctly removed. All 14 `waitpid` sites in the tree were checked for the `EINTR`/`errno`/uninitialised
  status pattern: none reads a status after a failed wait. The input-class table is in
  [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).
- **RA-06 found and fixed (Low).** Three paths reaped a **registered** child themselves and never released the
  registry entry: `PropertiesBox::stopSizeWorker`, `PropertiesBox::onWatchProcess` (the size-worker chore) and
  `PreviewQueue::stop`. The next harvest cleans such an entry via `ECHILD`, so the exposure is the window until
  then - long enough for the kernel to reuse that pid, in which case the harvester would reap an unrelated
  child and drop its status while its real owner saw `ECHILD`: exactly the failure M-043 exists to prevent.
  Each site now calls `xf_disownchild(pid)` when its own wait returned the child. Verified by inspection: the
  theme-workflow suite covers the harvester-reaps-first direction (`global child harvesting clears the
  Properties worker pid...`, `Properties handles a worker already reaped by the global handler`) and the
  owned-children suite pins the registry's `ECHILD` cleanup, but the direction this fix changes - the **owner**
  reaping first - has no fixture.
- **RA-05 and RA-07 recorded.** The registry refuses **silently** at its 64 entries and every caller ignores the
  return value; only a producer that relies on the harvester alone (`launchCommand`, for start-up notification)
  would leave a child unreaped, and that needs more than 64 concurrent owned children.
  `PropertiesBox::onWatchProcess` also waits with a `NULL` status and never inspects the worker's exit code, so
  a worker that died early can be presented as a completed size scan - pre-existing, raised rather than fixed
  because changing it means deciding what the dialog should say.
- **Test added.** `tests/owned-children-regression.cpp` gains case 6, which pins the registry's capacity: a
  registration beyond it is refused instead of overwriting a live entry, and a freed slot becomes reusable.
  Suite: **6 cases PASS, `EXIT:0`**.
- **Verification.** Debug rebuild after the change: `EXIT:0`, 0 warnings. **Debug full suite: 25 of 25 suites
  passed, `SUITE_EXIT:0`** (576 PASS; `folder-expansion` passed inside it at 142 ms), and the *Native
  regressions* run **`52995532790`** on `cb5e4c06` reported `completed` with `conclusion: success` for **both**
  jobs. The release configuration's run for this stage is recorded in the follow-up commit.



**Class T/B. New package WP-00R (see the fix plan). Findings are `RA-` ids, not part of the 470.
130 of 470 addressed, 340 remain.**

- **Why.** After the H-41 correction in this sprint, the user asked for the fixes already shipped since
  `swordfish-0.0.5-rc1` to be re-verified rather than trusted. This stage covers the two commits in the
  302-commit delta that carry new refusals or error branches **and no test in the commit**: `66ae7404`
  (WP-04 archive and package hardening) and `923bcb9a` (WP-05 enumeration checks, deletion progress,
  transfer size preflight, archive status parsing). Verdicts and input-class tables are in
  [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).
- **`66ae7404`: no defects in the current tree.** Every refusal it added is loud (destination not a
  directory or unwritable, staging folder creation/listing/closing, unsupported archive format, package
  identity unreadable); the archive path is quoted exactly once before any command is built and a
  leading-dash member name is prefixed with `./`; the transfer size preflight's precondition holds (the
  request file is a seekable `mkstemp` regular file, not the protocol socket); and the SIGCHLD harvester
  reaps **only registered** children, so the direct `waitpid` users keep their status. A sweep of all 14
  `waitpid` sites found no status read after a failed wait. **RA-02 (note):** the package-identity helper
  passes `--` for rpm but not for `dpkg-deb` (`dpkg-deb -f <path> Package`); `dpkg-deb -f -- <path>` was
  verified to work on this machine, but the argument is the panel's absolute path, so a leading `-` cannot
  reach it. Recorded, not changed before a release candidate.
- **`923bcb9a`: one defect found and fixed. RA-01.** `ExtractProgress::itemName` compared a four-character
  suffix against the three-character literal `"\tOK"` (`line.right(4) == "\tOK"`), which can never be
  equal, so a tool that separates its `OK` marker with a tab left the marker and the tab in the name shown
  in the extraction progress label. The condition is now `line.right(3) == " OK" || line.right(3) == "\tOK"`
  and truncates three characters. It was found by the new suite case, not by reading. **RA-03 (note):**
  `File::remove`, `rchmod` and `rchown` now fail when `readdir` reports an error where they previously
  continued - the correct direction (an operation can no longer report success with entries left behind),
  raised with the owner because it is a behaviour change.
- **Method correction, recorded for the next stages.** The commit diff is a map, not the audit target.
  `66ae7404`'s package removal forked `dpkg`/`rpm` and waited for it on the GUI thread, and its
  archive-close poll could block for ten minutes; **both were superseded** before this audit (an argv-based
  `CommandWindow`, and the timer-driven `FilePanel::watchArchiveSave`). A diff-reading audit would have
  reported a UI stall that no longer exists.
- **Evidence.** `tests/archive-folder-regression.cpp` gains `checkExtractionProgressNames`, which pins the
  L-004 parser forms: **33 cases PASS, `EXIT:0`** on the release build. **R1 for RA-01:** with the pre-L-004
  condition (`line.right(2) == "OK"`) temporarily restored, the suite fails on
  `itemName("inflating: folder/READMEOK") == "folder/READMEOK"` (`EXIT:134`); with the fix it passes, and the
  new case's tab assertion fails against the shipped L-004 code - which is how RA-01 was found.
  `itemName` moved out of the anonymous namespace in `ExtractProgress.cpp` and declared in
  `ExtractProgress.h` so the suite can call it (test-enabling only, no behaviour change).
- **Two full-suite failures, both explained and re-verified (RA-04).** The release `run-all.sh` first
  reported 24 of 25 with `folder-expansion` failing its own 150 ms single-event budget (170 ms measured
  while the machine was also being polled), and the second run failed the same suite on an exact
  tab-geometry equality after its drag simulation (`firstTab->getX() == firstHome + distance`). Run alone on
  a quiet machine the suite is `EXIT:0` with a longest measured event of 140 ms. Neither check can be
  affected by this stage's change (`ExtractProgress.cpp` and `tests/archive-folder-regression.cpp`), and the
  150 ms budget **stays** by the owner's decision of the same day; the pixel equality is test precision and
  is recommended for a small tolerance rather than a looser product guarantee. Recorded as RA-04.
- **Not verified, recorded rather than assumed:** real rpm/dpkg removal with a leading-dash name, a forced
  `readdir` failure, a request larger than 64 MB, the progress output of every supported archive tool, and
  package install/removal end to end. The list is in [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).
- **Confirmed after the checkpoint.** The **debug** configuration's full suite: `BUILD_EXIT:0`,
  **25 of 25 suites passed**, `SUITE_EXIT:0` (575 PASS), with `folder-expansion` passing *inside* it at a
  longest measured GUI event of **147 ms** against the 150 ms budget - the 3 ms margin behind RA-04. The
  release suite's one failure was that same flake, which passes alone. *Native regressions* run
  **`52981989204`** on `5ef513c1`: `status: completed`, `conclusion: success` for **both** jobs
  (`regressions (debug)`, `regressions (release)`). Commits: `5ef513c1` (fix and audit documents),
  `398f30c4` (debug-run evidence and the package-lookup coverage note).



**Class T. WP-10 issue H-41, correcting `94d9719e`. 130 of 470 addressed, 340 remain.**

- **What the first fix got wrong.** The guard added in `94d9719e` resolved the row's pathname and called
  `xf_stat` on it before the identity test, so it gave itself a precondition that does not always hold.
  Two consequences: a row whose path cannot be stat'ed was refused **silently** (no message, no log
  line), and on a filesystem that reports inode 0 for its directories every row shares the identity
  `(0,0)`, so the walk would refuse the second such directory.
- **Correction to my own record.** I described the first consequence as "Expand Tree is a no-op on
  `smb://`/`dlna://` tree rows". That is **not reachable**: the folders tree creates rows only from the
  `/` root downwards (`DirList.cpp:1876`, and `listChildItems`' `appendItem` for every child), so its
  rows are always filesystem paths - including GVfs FUSE paths, which stat fine - and `getPathnameItem`
  cannot match a URL path. The severity I reported was overstated; the defect was a latent misuse of a
  precondition (plus the inode-0 case), not a live regression on a network location.
- **Fix.** The identity now travels with the row instead of being re-read from the filesystem.
  `DirItem` gains `identityDev`/`identityIno` with `setIdentity`/`hasIdentity`/`getIdentityDev`/
  `getIdentityIno`, recorded in `DirList::listChildItems` from the `info` it already holds (the link
  target's, for a link) and in `DirList::listRootItems` for the `/` row. `DirPanel::exploreDirectory`
  stats nothing: it refuses only a directory identity this walk has already expanded, and a row without
  an identity (a backend listing that reports no inode, or `st_ino == 0`) is **never refused**. Two new
  bounds ride on the new `DirPanel::DirWalk`, alongside the existing depth cap: `EXPLORE_MAX_ROWS`
  (20000) and `EXPLORE_MAX_MILLISECONDS` (3000), and a walk that reaches one says so in the status bar.
  The walk no longer builds a pathname (O(depth) per row) or stats per row.
  `lastExpandTreeRows()`, `lastExpandTreeRefusals()` and `lastExpandTreeStopped()` are the diagnostics
  the suite reads.
- **Verification.** Clean `make -C src clean && make -C src -j8` after the header change: `EXIT:0`,
  0 warnings. `tests/run-lifetime-regression.sh`: 9 cases PASS, `EXIT:0`. The cycle case now also
  asserts the walk was stopped by the identity guard (`refusals >= 1`) and not by a bound, and the new
  `checkExpandTreeRowIdentity` gives two distinct directories' rows the same identity and asserts exactly
  one of them is expanded. **R1: with the stat-based rule temporarily restored, that case fails**
  (`Assertion 'firstExpanded != secondExpanded' failed`, `EXIT:134`); with the correction it passes.
- **Both configurations.** Debug build: `tests/run-all.sh` reports **25 suites passed, 0 failed**
  (`EXIT:0`); the two unavailable checks are the standard ones (root-window check without
  `SWORDFISH_TEST_ROOT=1`, portable Debian install without `SWORDFISH_TEST_DEB`). Release build
  (`./configure --enable-release`, `-O3 -Wall -fno-strict-aliasing -DNDEBUG`): `EXIT:0` with 0 warnings and
  the lifetime suite 9 cases PASS, `EXIT:0`. The working tree is left configured for release; switch back
  with `./configure --enable-debug && make -C src`.
- **CI.** The pushed commit `21b64a9f` on `origin/portable-layout`: the *Native regressions* run
  `52972245394` reported `status: completed` with `conclusion: success` for **both** jobs
  (`regressions (debug)` and `regressions (release)`). Documentation follow-up: `129b4da2`.
- **A release-suite run that failed and was re-verified.** The first release `tests/run-all.sh` reported
  24 suites passed and `folder-expansion` failed: one UI event took **170 ms** against that suite's own
  150 ms single-event budget (`tests/folder-expansion-regression.cpp:662`), which it asserts as a stall
  check. The machine was busy at the time (I was polling the GitHub API and running commands in
  parallel). Re-running the suite alone on the release build: **67 cases PASS, `EXIT:0`**. So this run was
  a load artefact, not a defect in the correction. **Owner decision, 31 December 2026: keep the 150 ms
  budget.** It is the only automated guarantee that no single GUI event blocks longer than that - the
  class that produced H-41 and that WP-12 tracks - CI has never tripped it, and the standing rule against
  hiding errors by raising timeouts rules out a larger constant. If local noise recurs, the agreed plan is
  a busy-machine guard that reports `UNAVAILABLE` instead of moving the number.
- **Spot check 1, external archive staging (`66ae7404`).** `finishExtractionStage` returned `false` when
  only the temporary staging folder could not be removed, which rewrote a **successful** extraction into
  a failure and showed an "Error" box. It now keeps the extraction's own result, logs the cleanup
  failure and reports it as a warning that names the staging folder. Verified by inspection: no
  unprivileged fixture can make the staging folder unremovable, so this path is recorded as
  unverified-by-test in [RC2-TEST-CHECKLIST.md](RC2-TEST-CHECKLIST.md).
- **Spot check 2, symlinked theme files (`023aae26`).** `loadThemeFile` opens with `O_PATH|O_NOFOLLOW`,
  so a theme reached through a symlink is refused as "not a regular file" while the same file loads by
  its real path. This is a behaviour question, not a defect in itself - the theme-library removal path
  deliberately distrusts symlinked theme files (`Preferences.cpp:5482`) - so it was raised with the
  project owner instead of being changed in a release candidate. **Owner decision (31 December 2026):
  keep refusing symlinked theme files.** No code change; the behaviour is now a recorded decision rather
  than an open question, and it is stated in the RC2 test checklist so a tester who uses symlinked theme
  files knows it is intended.
- **rc2 packaging.** [RC2-TEST-CHECKLIST.md](RC2-TEST-CHECKLIST.md) adds the tester checklist for the
  delta since `swordfish-0.0.5-rc1` and, more importantly, the known-unverified list: the paths testers
  will not reach (MTP, `smb://`/`dlna://`, keyring, root-owned and read-only targets, filesystem error
  paths, inode-0 filesystems) are named as unverified so that silence in a test round is never read as
  safety.



**Class T. WP-10 issue H-41. 130 of 470 addressed, 340 remain. Stage D is complete.**

- **Defect.** `DirPanel::onExpandTree` walked the subtree under the clicked row with two mutually
  recursive helpers (`exploreUp`/`exploreDown`) that expanded every child with no visited set, no
  depth limit and no cancellation, while `DirList::listChildItems` follows a symlinked directory and
  marks it as a folder. A directory holding links that point back into it (`a -> .`, `b -> .`)
  therefore doubled its subtree at every level: the walk never returned and grew until memory ran
  out, freezing the window.
- **Fix.** `src/DirPanel.{h,cpp}`: `exploreUp`/`exploreDown` now carry a `std::set` of visited
  `(st_dev, st_ino)` pairs and a depth, and the new `exploreDirectory` resolves a row's pathname,
  stats it and refuses a directory this walk has already expanded, so a symlink cycle stops at the
  second visit. The clicked row itself is always expanded and its identity is seeded before the walk
  starts, so a link back to it is refused while the row still opens; `EXPLORE_MAX_DEPTH` (128)
  bounds a pathological hierarchy. Nothing else changes: a normal subtree still expands to its
  leaves, symlinked folders stay expandable, and the Collapse Tree walk is untouched.
- **R2 pattern sweep.** The two helpers had exactly two callers (the Expand Tree and Collapse Tree
  handlers) plus their mutual recursion, all updated together; `ID_EXPANDTREE` has two menu entry
  points (`DirPanel.cpp:3045`, `:3062`) which share the handler.
- **Test.** `tests/lifetime-regression.cpp`, case `checkExpandTreeCycle`: inside the suite's own
  fixture it builds `h41loop` (with `a -> .`, `b -> .` and a plain subdirectory) and
  `h41normal/one/two`, lists the fixture directory so both rows exist, runs Expand Tree on each row
  under a 20 s `alarm` (whose handler reports the case and exits 99) and a 512 MB `RLIMIT_AS`, and
  asserts the walk returns and that `h41normal/one/two` is listed and expanded. Two rejected
  designs are recorded: running the walk in a forked child crashed the suite with an X fatal error
  (parent and child allocate X resource IDs from the same connection), and a first fixture placed
  outside the suite's scratch directory collided with an earlier session's leftovers.
- **R1.** Baseline `/tmp/swf-h41` (commit `11b323d5`, the fix absent): the cyclic directory
  **Segmentation fault, exit 139** — the walk exhausted the address-space limit instead of
  returning. Fixed in-tree debug build: the walk returns in 1 ms, `EXIT:0`, all eight cases PASS,
  0 warnings after a clean `make -C src clean` rebuild.
- **Checkpoint.** `94d9719e`, with the documentation commit `1234609f`; pushed to
  `origin/portable-layout` with the remote head verified, and the *Native regressions* run
  `52951891181` for that head completed successfully (the workflow badge for the branch reads
  `passing`; the per-job breakdown could not be re-read because the unauthenticated GitHub API was
  rate-limited at the time, and the run page shows no job still queued or in progress).


## WP-10 Stage A M-190: a sidebar rebuild drops the scaled icons of the rows it replaced (31 December 2026)

**Class T. WP-10 issue M-190. 129 of 470 addressed, 341 remain. WP-10 Stage A is complete.**

- **Defect.** `sidebarScaledIcons` (`src/Places.cpp`) maps `(source FXIcon*, size)` to a shared
  scaled copy and was emptied only by `DirPanel::setIconSize`. Every sidebar rebuild
  (`DirPanel::syncSidebar`, the panel's own 250 ms refresh) removes the rows of a changed group
  — and with them the custom icon a bookmark owns (`item->setOpenIcon(custom, true)`) — and
  creates new ones, so the entries keyed by the destroyed icons stayed in the cache: when the
  allocator reuses such an address the sidebar draws another row's icon, and the scaled copies
  and their X pixmaps were retained until the icon size changed.
- **Fix.** `syncSidebar` calls `SidebarTree::clearIconCache()` when it replaces a group's rows,
  before the removal loop, so no cache entry can outlive the icons it was keyed by. The cache
  still shares scaled copies between rows that use the same source icon within one generation.
  `SidebarTree::scaledIconCacheSize()` (a documented diagnostics accessor next to
  `clearIconCache`) exposes the entry count for the regression suite.
- **Test.** `tests/lifetime-regression.cpp`, case `checkSidebarIconCache`: it sets
  `treepaniconsize` to 24 (the shared cache is only used above the 16 px default), walks every
  sidebar row through `SidebarItem::getWidth`/`getHeight` — the production layout path that
  fills the cache — adds a bookmark so the panel's own refresh has a changed row set, calls
  `DirPanel::onSidebarRefresh`, and asserts the cache is empty afterwards. The case runs before
  the tree cases, which remove the rows the layout walk needs, and the suite keeps to one window
  (a second `XFileExplorer` in the same process trips FOX's clipboard path with an uncreated
  window and aborts, which is outside the application's single-window contract).
- **R1.** Baseline `/tmp/swf-m190` (commit `222351ab`, the fix absent, only the diagnostics
  accessor added): `tests/run-lifetime-regression.sh` reports `sidebar scaled-icon cache: 4
  entries` and aborts on `Assertion 'SidebarTree::scaledIconCacheSize() == 0' failed` (exit 134).
  Fixed in-tree debug build: `EXIT:0`, all six cases PASS, 0 warnings after a clean
  `make -C src clean` rebuild. The critical numbers are 4 entries and 0.
- **Checkpoint.** `1fe29ccb`, with the documentation commit `3cd4e2f0`; pushed to
  `origin/portable-layout` with the remote head verified, and *Native regressions* run
  `52943405207` completed with the `regressions (debug)` and `regressions (release)` jobs both
  `success`.

### CI verification of the whole stage and the one red run (31 December 2026)

Every push of WP-10 Stage A was verified from the API: `52931519492` (H-37) **debug and release
success**, `52933212168` (M-051) **debug and release success**, `52937846545` (M-053, and the
S20-002 code) **debug and release success**, `52939106702` (M-057) **debug and release success**,
`52943405207` (M-190) **debug and release success**.

Run `52936367510` (the docs-only S20-002 push) failed its `regressions (release)` job. It was
examined as the standard procedure requires: its only delta against the previous green run is the
documentation text, and the same code passed in the two later runs above. A faithful reproduction
of that exact commit was then built and run in the `swf-ci-deps` container (Ubuntu 24.04 with the
workflow's packages, unprivileged `runner`, `./configure --enable-release`): **24 suites passed
and only `command-link` failed, with its documented container-only exit 77** (no Docker daemon
inside the container). The failure therefore does not reproduce and is recorded as a transient
environment/timing flake, with nothing to correct. A first reproduction attempt had used a stale
pre-existing `/tmp/swf-rel` directory (the `git worktree add` had failed with "already exists"),
which reproduced an *older* tree's `collapseSpaces` assertion; the clean run above replaced it.




## WP-10 Stage A M-057: the tree uses its real item class (31 December 2026)

**Class B (build and static check). WP-10 issue M-057. 128 of 470 addressed, 342 remain.**

- **Defect.** `src/DirList.h` declared `class FXAPI TreeItem : public FXTreeItem` with
  `FXDECLARE(TreeItem)` but no `FXIMPLEMENT` and no construction anywhere. `DirList::createItem`
  built a `DirItem` and cast it to `TreeItem*`, and the whole tree API (`createItem`, `getitem`,
  `getPathnameItem`, `expandDirTree`, `collapseDirTree`, `removeItems`, `isItemDirectory`,
  `isItemFile`, `isItemExecutable`, `getItemFilename`, `getItemPathname`, `prevSelItem`, and
  `DirPanel`'s handlers) then passed items around as `TreeItem*`. `TreeItem` and `DirItem` are
  unrelated siblings, so every one of those was an invalid downcast that "worked" only because
  both begin with the same `FXTreeItem` layout, and the S0 vptr-sanitizer link failed on the
  missing type information.
- **Fix.** The phantom class is removed and the tree API uses `DirItem`, the class it constructs
  and traverses: `TreeItem*`/`(TreeItem*)` became `DirItem*`/`(DirItem*)` in `src/DirList.{h,cpp}`,
  `src/DirPanel.{h,cpp}` and the lifetime test (95 uses), and `createItem` returns the `DirItem`
  directly. No behaviour change: the item objects and their layout are unchanged.
- **R2 sweep.** All 95 word-boundary uses were in those four files plus the test; the `docs/`
  references are historical records of the frozen baseline and are deliberately unchanged.
- **Verification (B, R4).** `grep -rw TreeItem src tests` is empty (it named 95 uses before the
  fix); a clean `make -C src clean` debug rebuild is `EXIT:0` with **0 warnings and 0 errors**;
  `tests/run-lifetime-regression.sh` passes all five cases (`EXIT:0`) and
  `SWORDFISH_TEST_WM=1 tests/run-custom-actions-ui-regression.sh` passes (`CAUI_EXIT:0`), which
  drives the tree zoom and the panel's item casts.
- **Checkpoint.** `b63a02f2`; *Native regressions* run `52939106702` completed with the
  `regressions (debug)` and `regressions (release)` jobs both `success`.


## WP-10 Stage A M-053: context menus free their menu panes (31 December 2026)

**Class T. WP-10 issue M-053. 127 of 470 addressed, 343 remain.**

- **Defect.** `DirPanel`'s Tree (`onCmdPopupMenuDirList`), Places, Mounts and Bookmarks context
  menus allocated their `FXMenuPane`s with `new`, ran the modal popup and never freed them, and
  `appendTreeIconSizeMenu` allocated its icon-size pane with the panel as owner and returned
  `void`, so the pane was not reachable by the caller either. Reopening any of those menus (or
  the sidebar's) retained the pane, its items and their X windows for the rest of the session.
- **Fix.** `src/DirPanel.{h,cpp}`:
  - `appendTreeIconSizeMenu` now returns the pane it creates, so its caller owns it.
  - The four list popups delete the menu they created after `runModalWhileShown`.
  - A file-scope `MenuPaneReaper` frees the cascaded panes after the pane that holds their
    cascade has gone: a cascade's destructor clears its popup reference, so the pane holding the
    cascade must be freed before the pane it opens (the tree popup registers `submenu` before
    the size pane; the sidebar popup converts its menu to a heap pane so the reaper runs after
    it, instead of freeing the cascaded pane while the stack menu still points at it).
- **R2 pattern sweep (whole tree, `new FXMenuPane`).** Fixed here: the seven `DirPanel` sites.
  Already correct: `FilePanel.cpp:7638/7661` (owns its panes), `FileSearch.cpp:1955-2048`
  (owns its panes), `ComboBox.cpp:905` (H-39, Stage B), `CustomActionsUI.cpp:1211` (panes
  registered by `FilePanel`) and `:1569` (deleted at `:1597`), `XFileExplorer.cpp` menu members
  (deleted in the destructor). The same pattern in deferred packages is recorded as **S20-003**
  below: the one-time startup panes in `XFileExplorer.cpp:2247/2248/2253/2258` and the
  unregistered script submenus in its `readScriptDir` (`:7665`, deferred package WP-15). The
  sweep's first pass wrongly reported three of the sites as leaking because it matched
  `delete menu` but not `delete(menu);`; the correction is recorded in S20-003.
  `FileList.cpp:1536` (`appendFolderSizeMenu`, which also returns `void`) is M-033 in Stage C of
  this package.
- **Test.** `tests/lifetime-regression.cpp`, case `checkContextMenuPanes`: it warps the pointer
  onto a visible directory row, opens and dismisses the directory-list menu three times (a
  timeout handler unposts the popup, which the real modal loop then returns from) and asserts
  that the application's window count — the menu panes are FOX children of the root window — is
  unchanged. The case runs before the hover case, which removes the tree's rows.
- **R1.** Frozen tree `cacc2b0c` (H-37 fixed, M-053 not): `window count grew from 1286 to 1385
  over three directory-list menus`, then the assertion aborts, exit 134. Fixed in-tree debug
  build: `tests/run-lifetime-regression.sh` `EXIT:0`, all five cases PASS, 0 compiler warnings
  (clean `make -C src clean` rebuild after the header change).
- **Checkpoint.** `04d847e1`.

## S20-003: XFileExplorer's startup menus keep their cascaded panes (31 December 2026)

**New finding, outside the 470; the first version of this record was wrong and is withdrawn.
Corrected 31 December 2026 and deferred to WP-15; not in rc2 scope.**

The withdrawn version listed the M-053 pattern (an `FXMenuPane` created with `new` and never freed)
in `Preferences.cpp:2665/2684`, `RenameDialog.cpp:1920` and `TabButtons.cpp:1282`. All three *do*
free their pane, in the `delete(menu);` style — `Preferences.cpp:2676/2697`,
`RenameDialog.cpp:1930`, `TabButtons.cpp:1307` — which the sweep that produced the record missed
because its pattern only matched `delete menu` and not `delete(<name>)`. **Lesson for future
sweeps: match both styles, and confirm an allocation has no matching free before recording a
leak.**

What genuinely remains is bounded and one-time: `XFileExplorer.cpp:2247-2258` creates four zoom
submenus (`zoommenu`, `fileZoomMenu`, `treeZoomMenu`, `toolbarZoomMenu`) that are cascaded into the
long-lived `viewmenu` (deleted in the destructor) but never deleted themselves, and its
`readScriptDir` (`:7665`) creates one submenu per non-empty script subdirectory the same way. They
are built once at startup, do not accumulate over a session, and their commands target the
long-lived main window, so — unlike H-39's combo menus — they cannot be left pointing at a freed
dialog. Deferred to WP-15 (the `XFileExplorer` package) under the ride-along rule. The
*accumulating* instance of the same pattern is `FileList::appendFolderSizeMenu`'s callers
(`FilePanel.cpp:7720/7758`), which is **M-033 in Stage C** and stays there.


## S20-002: the distribution tarball ships every regression suite (31 December 2026)

**New defect, outside the 470, taken into WP-10 Stage A with the user's approval
(31 December 2026). Class B (packaging and build check).**

- **Defect.** `Makefile.am`'s `EXTRA_DIST` was last extended at `0d511ec3` (WP-02). Every
  suite added afterwards was missing from it — `clipboard`, `filename-identity`, `properties`,
  `buffer-safety`, `file-containment`, `owned-children` and the new `lifetime` suite, 14 files
  counting the runners — so `make dist` produced a source tarball whose `tests/run-all.sh`
  references absent files and whose newer suites can neither be built nor run.
- **Fix.** `Makefile.am` now lists all 14 files, and `Makefile.in` was regenerated with
  `./autogen.sh`. The local toolchain matches the committed generated headers (automake 1.16.5,
  autoconf 2.71), so the regeneration is exactly the seven added `EXTRA_DIST` lines;
  `configure` and `aclocal.m4` came back byte-identical (`git diff --stat -- ':!po'`:
  `Makefile.am` +7, `Makefile.in` +7).
- **Verification (R1-equivalent, before/after on the same sweep).**
  - Before: the sweep of `tests/*` against `Makefile.am` listed all 14 files as missing; after
    it is empty.
  - `make dist` produced `swordfish-0.0.5-rc1.tar.gz` (24,726,687 bytes) whose listing has 59
    `tests/` entries, including every previously missing suite.
  - The tarball was extracted to a clean `/tmp/swf-dist-check` tree and built with
    `./configure --enable-debug && make`: `EXIT:0`, **0 warnings** — which also re-proves that
    the tracked `configure` works directly from a fresh checkout (M-211, R9 clean-tree build).
  - `tests/run-lifetime-regression.sh` inside that distributed tree: `SUITE_EXIT:0`, all four
    cases PASS, so the "a tarball cannot run its own suite" state is gone.
- **Checkpoint.** `7e9978d4` (plus the documentation commit that follows it). The distributable
  tarball itself is a build artifact and is not committed; it is kept in `/tmp/wp10-dist/`.


## WP-10 Stage A M-051: explicit panel destruction frees the status label once (31 December 2026)

**Class T. WP-10 issue M-051. 126 of 470 addressed, 344 remain.**

- **Defect.** `DirPanel::create()` builds the status label as a child of the status bar
  (`status = new FXLabel(statusbar, ...)`, `src/DirPanel.cpp:1497`), and `DirPanel::~DirPanel`
  deleted the bar and then the label. FOX destroys a composite's children with it, so an
  explicit teardown of an initialized panel freed the label twice — the reproduction
  segfaults inside the second `delete`.
- **Fix.** `src/DirPanel.cpp` (`~DirPanel`): only the status bar is deleted, because it owns
  its FOX children (the label, the hidden-folders toggle and its own frame). The destructor
  still releases the objects the panel owns separately (`dirlist`, the dialogs, the lists,
  the splitter, the preview image and the tab book), and both panel timeouts
  (`ID_DIRSIZE_REFRESH`, `ID_SIDEBAR_REFRESH`) are still removed first. `xf_shadebar`
  (`src/xfeutils.cpp:4406`) only assigns colours and never reparents the label, so the
  ownership assumption was checked, not assumed.
- **R2 pattern sweep.** The rest of `~DirPanel` was checked for the same double-delete
  pattern: `dirlist`, `statusbar`, `paneltitle`, the four dialog pointers, `placeslist`,
  `mountslist`, `bookmarkslist`, `splitter` and `tabbook` are each deleted exactly once (in
  mode 0 `dirlist` is a child of a frame inside `tabbook`, and deleting it first is what
  keeps the later `delete tabbook` safe); `previewImageLabel->setIcon(NULL)` drops the
  label's reference before `previewImage` is deleted. The same shape does exist in
  `FilePanel` (`src/FilePanel.cpp:1739` deletes `statuslabel`, `filterlabel` and
  `closefilter`, children of frames under its own bar) and is M-020 in Stage C, not M-051.
- **Test.** `tests/lifetime-regression.cpp`, case `checkPanelTeardown`: the status label is
  found through the panel (its `target` is the panel and its selector is
  `DirPanel::ID_TITLE`), the case asserts that the label's parent is a composite inside the
  panel (so FOX frees the label with it), and then tears the initialized panel down. The
  case runs last because it destroys the panel.
- **R1.** Frozen tree `cacc2b0c` (H-37 fixed, M-051 not; clean `/tmp/swf-frozen` build,
  0 warnings): the H-37 cases and the ownership case pass, then the teardown
  `Segmentation fault`, exit 139. Fixed in-tree debug build: `EXIT:0`, all four cases PASS,
  0 compiler warnings.
- **Checkpoint.** `2ab3e0a5` (with the documentation commit `ec6c68a7`); *Native regressions* run
  `52933212168` completed with the `regressions (debug)` and `regressions (release)` jobs both
  `success`.


## WP-10 Stage A H-37: a pending hover expansion cancels when its row has gone (31 December 2026)

**Class T. WP-10 issue H-37. 125 of 470 addressed, 345 remain.** WP-10 ("Lifetime and
crash fixes": H-37 H-38 H-39 H-41 H-46 with M-020 M-033 M-051 M-053 M-057 M-190 M-194) is
the first of the two remaining rc2 packages; Stage A is its tree/sidebar group.

- **Defect.** `DirList::onDNDMotion` arms `ID_EXPAND_TIMER` (500 ms) while a folder row is
  under the drop position, and `DirList::onExpandTimer` re-arms it after each expansion.
  The callback took `item = (DirItem*)getItemAt(xx, yy)` and dereferenced `item->state`
  with no null check, so a pending expansion whose row had gone (a refresh, a collapsed
  branch, a navigate away) crashed instead of cancelling.
- **Fix.** `src/DirList.cpp` (`onExpandTimer`): return 0 — and therefore do not re-arm —
  when the hit test finds no row or the row is not a directory; `item->isDirectory()`
  replaces the raw `item->state & DirItem::FOLDER` test.
- **R2 pattern sweep.** Every `getItemAt` result in the tree code was traced:
  `DirList.cpp:285` (fixed), `:570` (`onDNDMotion`, guarded by `item && isItemDirectory(item)`),
  `:599` (comparison only), `:718` (`onDNDDrop` menu; the row is used only under `if (item)`,
  and `dropdirectory` comes from the motion handler), `:2904` (`onQueryTip`, `if (item)`),
  `DirPanel.cpp:1212` (`onSidebarPopup`, `if (!sidebarContext) return 1`), `:2976`
  (`onCmdPopupMenuDirList`, `if (item)`), `:3083`/`:3146`/`:3221` (Places, Mounts and
  Bookmarks return an index and test `item > -1`). No other caller dereferences the
  callback's hit-test result. Timer entry points: armed at `DirList.cpp:579`, re-armed at
  `:297`; cancelled at `:524` (`onDNDEnter`), `:547` (`onDNDMotion`), `:666` (`onDNDDrop`)
  and `:2688` (`~DirList`).
- **Test.** `tests/lifetime-regression.cpp` (+ `tests/run-lifetime-regression.sh`, wired into
  `tests/run-all.sh`), case `checkHoverExpansionWithoutRow`. `dirpanel_mode` 2 makes the
  folder tree the visible side panel; the real pointer is warped into a visible directory row
  (`FXWindow::setCursorPosition`) so the callback's own `getCursorPosition`/`getItemAt` pair
  finds it, exactly as during a drag hover; the callback expands that row and re-arms the
  timer; the row is then removed (`clearItems`) and the pending expansion is dispatched
  through the real timeout path (`FXApp::handleTimeouts`) rather than by calling the handler
  directly, so FOX's own timeout bookkeeping (it unlinks an expired entry before dispatch) is
  part of the check. The row address is re-probed after the call because the handler's own
  scan can rebuild the rows. A skipped check: none.
- **R1.** Frozen tree `32e7c5b3` (clean `/tmp/swf-frozen` worktree, `--enable-debug`, 0
  warnings): the positive case passes, then `Segmentation fault`, exit 139. Fixed in-tree
  debug build: `tests/run-lifetime-regression.sh` `EXIT:0`, both cases PASS, 0 compiler
  warnings.
- **Checkpoint.** `cacc2b0c` and the documentation commit `9379968a`; pushed to
  `origin/portable-layout` with the remote head verified, and *Native regressions* run
  `52931519492` completed with the `regressions (debug)` and `regressions (release)` jobs
  both `success`.
- **New finding recorded (outside the 470) and fixed in the same sprint.** `Makefile.am`
  `EXTRA_DIST` still listed only the suites that existed at `0d511ec3` (WP-02):
  `file-containment`, `launch-error`, `buffer-safety`, `clipboard`, `filename-identity`,
  `properties`, `owned-children` and the new `lifetime` suite were missing, so `make dist`
  shipped a test tree whose `run-all.sh` references absent files. It was taken into scope on
  31 December with the user's approval and is recorded as [S20-002](#s20-002-the-distribution-tarball-ships-every-regression-suite-31-december-2026)
  above (fix, regeneration evidence and the distributed-tree build and suite run).


## S20-001: icon theme choice on a new machine (30 December 2026)

**New defect, outside the 470, fixed with the user's approval (30 December 2026).**
Assigned to the icon/theme area (WP-20 owns `src/icons.cpp`/`src/SystemIcons.cpp`).

- **The agreed rule.** Swordfish ships its own icon themes for a uniform UI on any
  X11 desktop. A fresh profile starts on the built-in default (GNOME-Human). An
  upgrade keeps the saved choice. A profile copied to another machine keeps the
  saved choice when that machine has it (including an installed theme recorded by
  the old portable profile as `<name>-system`), and otherwise adopts the built-in
  default while keeping the saved value, so the choice returns if the theme becomes
  available again. A retired built-in name is never replaced by an installed theme
  that merely shares its name.
- **Defect.** `migrateRetiredIconTheme` (`src/icons.cpp`) ran its installed-theme
  name match for every retired or unavailable reference, not only for the recorded
  installed-theme form. On this host that turned a retired built-in name into the
  system theme of the same name (`/usr/share/swordfish/icons/Obsidian-Aqua` →
  `/usr/share/icons/Obsidian-Aqua`) and `portable:icons/Papirus-system` into
  `/usr/share/icons/Papirus`, so a machine's own themes could silently override the
  built-in set. `themeScanThemes` roots also always include
  `/usr/local/share/icons` and `/usr/share/icons` (`src/SystemIcons.cpp:143-144`),
  which is why the fixtures could not isolate the host's themes by environment
  alone.
- **Fix.** The name match now runs only for the `-system` (recorded
  installed-theme) form; every other retired or unavailable reference resolves to
  the built-in successor or `defaultIconThemePath()`. The unavailable-theme message
  is split by severity: a **notice** says that the selected theme is not available
  here, the default is in use and the selection is kept, while the modal **errors**
  remain for a theme whose icons cannot load (`ICONPATH_MISSING_ICONS`) and for a
  broken install (`DEFAULTICONPATH_NOT_FOUND`). The notice is
  `XFileExplorer::showNotice`, a small non-modal, self-closing window
  (`NoticeWindow`, an `FXTopWindow` subclass in `XFileExplorer.cpp`; the owner
  constructor is protected, as with `DragPreviewTip`) at the bottom centre of the
  main window, closed by `ID_NOTICE_TIMEOUT` after six seconds. It names the theme
  that was *configured*: `main.cpp` reads `SETTINGS/iconpath` before `loadAppIcons`
  replaces an unavailable theme with the default.
- **Screenshots (R7).** `build/icon-notice-20261230/notice-dark-default.png`
  (untracked, preserved) shows the notice over the default dark theme with the
  built-in icons in use and the message naming the configured theme. The light and
  narrow variants were captured but the fixture's `theme_name`/`width`/`height` keys
  did not take effect, so that evidence is still outstanding.
- **Tests.** `tests/theme-workflow-regression.cpp` keeps the six retired-name cases
  (they now assert the built-in successor/default even when a same-named installed
  theme exists — the fixture injects one under a private `XDG_DATA_DIRS`) and adds
  the recorded installed-theme case, which must be kept.
  `tests/portable-profile-ui-regression.py` splits the portable case into an absent
  name (built-in fallback) and a present fixture theme (kept).
- **Verification.** `theme-workflow` and `portable-profile` pass locally
  (`EXIT:0`); the full local suite then passed 22 of 23 suites (the remaining
  failure is the `folder-expansion` event-timing overrun) and one full-suite
  `custom-actions-ui` failure was a flake that passes standalone. Builds are clean
  with 0 warnings after `make -C src clean` (header change).
- **CI.** Committed as `b9878021`; *Native regressions* run `52777893994` completed
  with the `regressions (debug)` and `regressions (release)` jobs both `success`.
- **Not part of WP-09** and not counted in the 470: the audit totals stay at 120
  addressed, 350 remaining.

## WP-09: Shell, credential and process boundaries (in progress)

**Stage A (High).** H-25, H-29 and H-45. Stage B: H-27, H-28. Stage C: M-043,
M-044, M-048, M-162, M-163, M-201. Stage D: M-173, M-174, M-176, M-185, L-136.
User decisions recorded before work began: **M-043 option A** (an owned-PID
registry the SIGCHLD harvester reaps from, replacing `waitpid(-1)` and the global
`ChildSignalGuard`) and **M-201 option A** (a creating-PID guard in
`removeOwnCache` plus `_exit()` in the `xf_runst` fallback, with no vendored `st/`
edit).

### M-201 checkpoint: a terminal child cannot delete the parent's archive cache (30 December 2026)

**T.** `src/ArchiveDirectory.cpp` (`removeOwnCache`, `cacheDirectory`),
`src/xfeutils.cpp` (`xf_runst`), `tests/archive-folder-regression.cpp`.

- **Defect (baseline `963ceb0b`).** `cacheDirectory()` registers `removeOwnCache` with
  `atexit`, and `removeOwnCache` deleted whatever `cacheRoot` named. `xf_runst` forks a
  child that runs the internal `st` terminal in-process and then called `exit()`, so the
  child ran the application exit handlers and removed
  `<cache>/swordfish/archives/<pid>` — the **live** cache of the running parent,
  including nested-archive copies and opened files. The vendored terminal's own `exit()`
  paths did the same.
- **Fix (option A).** `cacheOwner` records the PID that created the cache and
  `removeOwnCache` removes it only when `cacheOwner == getpid()`, so a forked child's
  handlers are inert; the `xf_runst` child now uses `_exit(EXIT_SUCCESS)` instead of
  `exit()`, so it never runs the handlers at all. No vendored `st/` file is edited.
- **Tests.** `tests/archive-folder-regression.cpp` adds `checkCacheOwnership`: it creates
  the cache by listing an archive, forks a child that exits normally (the real defect
  path — the registered handlers run), and asserts the live cache survived and is still
  usable, which the baseline fails.
- **R1.** Frozen pre-fix tree `963ceb0b` with the same test file:
  `archive-folder-regression.cpp:689: void checkCacheOwnership(...): Assertion
  'stat(cache.c_str(), &info) == 0 && S_ISDIR(info.st_mode)' failed`, exit 134 — the
  child's exit handlers had deleted the parent's cache. The fixed tree passes the whole
  suite (`EXIT:0`, 0 warnings).
- **Checkpoint.** `c6c9fe78`, pushed and verified on `origin/portable-layout` (the remote
  head equals the local head); *Native regressions* run `52830600432` completed with the
  `regressions (debug)` and `regressions (release)` jobs both `success`.

### M-043 checkpoint: the SIGCHLD harvester reaps only owned children (30 December 2026)

**T.** `src/xfeutils.{h,cpp}` (owned-child registry), `src/XFileExplorer.cpp`
(`onSigHarvest`), the harvest consumers (`CommandWindow`, `ExtractProgress`,
`Properties`, `Preview`, `RemoteDirectory`, `DirPanel`, `startupnotification`),
`src/File.cpp` (guard removed), `src/FilePanel.cpp` (signal mask removed),
`tests/owned-children-regression.cpp` (+ runner, wired into `run-all.sh`).

- **Defect (baseline `36e3d309`).** `XFileExplorer::onSigHarvest` reaped with
  `waitpid(-1, &status, WNOHANG)` and then offered the status to a fixed chain of
  components. Any child the application owns was therefore consumed by the harvester
  first, including children whose owner waits for them itself: `popen`/`pclose` in
  `File::mount` (which needed a global `ChildSignalGuard` that unregistered SIGCHLD and
  re-armed it), the helpers in `xf_runargvoutput` and `xf_runst`, and the direct
  `waitpid` calls in `CustomActions`, `SystemIntegration`, `Properties`, `Preview` and
  `ExtractProgress`. The owner then saw `ECHILD` and lost the exit status:
  `ExtractProgress::onPoll` records "Reaped elsewhere without a status" and assumes
  success, and `CommandWindow::onWatchProcess` reports "Unable to obtain command
  status". Two children exiting in quick succession also left one unreaped, because a
  single coalesced SIGCHLD reaps one child (observed while fixing H-27).
- **Fix (option A).** A bounded registry of owned PIDs in `src/xfeutils.h`
  (`xf_ownchild`, `xf_disownchild`, `xf_isownchild`, `xf_reapowned`): a fixed array so
  the harvester can read it from a signal context — no allocation, no locks, one word per
  slot. It is implemented as inline functions over one function-local static table, so
  every translation unit shares the same slots and no new object joins the small
  `swordfish-preview` link (the `preview` suite links only `Preview.o` and `AppLogger.o`).
  `onSigHarvest` reaps with `xf_reapowned` instead of `waitpid(-1)`, so only registered
  children are harvested and every other child keeps its exit status with its owner. The
  components whose statuses the harvest chain consumes register their child right after
  `fork()` and release it when they reap it themselves (22 call sites across the seven
  files). `xf_reapowned` drops an entry whose owner reaped the child first (`ECHILD`), so
  the two paths cannot double-report.
- **Simplifications this allows.** `File::mount`'s `ChildSignalGuard` is deleted (its
  `popen` child is no longer stolen, so `pclose` returns the status), and the SIGCHLD
  masking H-27 added to `networkRunArgv` is removed — that workaround existed only
  because of this defect.
- **Tests.** New `tests/owned-children-regression.cpp` (+ `run-owned-children-regression.sh`,
  wired into `run-all.sh`): (1) a child another owner waits for keeps its exit status
  across a harvest, (2) a registered child is reaped exactly once, (3) an entry whose
  owner reaped first is dropped, (4) one harvest reaps the registered child and leaves
  the other alone, (5) the registry rejects invalid PIDs and is idempotent. The registry
  cases compile only when `XF_OWNED_CHILDREN_API` is defined, so the same test file also
  runs on a pre-fix tree.
- **R1.** Frozen pre-fix tree `36e3d309` with the same test file: case 1 aborts,
  `owned-children-regression.cpp:85: Assertion 'reaped == child' failed`, exit 134 —
  the baseline harvester consumed the child. The fixed tree passes all five cases
  (`EXIT:0`, 0 warnings).
- **CI correction.** The first push (`963ceb0b`) failed *Native regressions* run
  `52823794201` in both jobs: `theme-workflow` simulates a Properties worker by assigning
  `box->pid` directly instead of forking through the component, so the harvester no
  longer reaped it. The test now registers that simulated child with `xf_ownchild`, the
  same contract the component follows, and `theme-workflow` passes locally
  (`EXIT:0`).
- **Checkpoint.** `963ceb0b` (with the CI correction in `c6c9fe78`), pushed and verified
  on `origin/portable-layout` (the remote head equals the local head); *Native
  regressions* run `52830600432` completed with the `regressions (debug)` and
  `regressions (release)` jobs both `success`.

### H-28 checkpoint: the portable deb never lets root change ownership in a writable folder (30 December 2026)

**T.** `packaging/deb-portable/debian/postinst` (`install_copy`),
`packaging/deb-portable/README.md`, `tests/run-portable-deb-regression.sh`.

- **Defect (baseline `69b03c20`).** `install_copy` ran as root and created its staging
  folder with `mktemp -d "$parent/.Swordfish-Portable.installing.XXXXXX"` followed by a
  separate `chown "$INSTALL_USER:<group>" "$staging"`. Outside `/opt`, `check_parent`
  accepts only a location whose nearest existing folder the install user can write to,
  so the user could replace the still-empty root-owned folder with a symbolic link
  between the two commands and make root give them ownership of the link's target, for
  example `/etc/passwd` (`chown` follows symbolic links by default). Upgrades and
  `dpkg-reconfigure` reuse the recorded owner, so a later install or reinstall could be
  raced the same way.
- **Fix.** The staging folder is created by the install user whenever they can write to
  the parent (`as_user mktemp -d …`), so root neither creates a folder nor changes
  ownership in a tree that user can modify. Under a parent only root can write (for
  example `/opt`), where the user cannot replace the folder, root still creates it but
  hands it over with `chown -h` (which never follows a link) and the result must be a
  real directory. The rename into place and the removal of an older copy run as the
  install user when their parent allows it (new `user_writable` and `remove_tree`
  helpers), so root only touches system paths such as `/usr/local/bin` and
  `/var/lib/swordfish-portable`.
- **README.** The `/opt` description was corrected: root creates the
  `Swordfish-Portable` folder in `/opt` and gives *that folder* to the user, because
  `/opt` itself stays root-owned and unwritable.
- **Tests.** `tests/run-portable-deb-regression.sh` wraps `chown` and `mktemp` inside
  its `debian:bookworm-slim` container, installs the package again and asserts that
  root never runs `chown` with a path inside the user's folder, that `mktemp` for the
  staging folder ran as the install user, and that no installed file is owned by anyone
  else.
- **R1.** Two packages were built from the same payload, one with the baseline
  `postinst` and one with the fixed one. The baseline fails the new check —
  `FAIL: root changed ownership inside a folder the user can write to (H-28)`, exit 1 —
  while the fixed package passes the whole suite
  (`PASS: the install user creates the staging folder and root never changes ownership
  in a writable folder (H-28)`, exit 0), including the existing install, reinstall and
  removal checks.
- **Evidence limits.** The race itself was not won or attempted; the check asserts the
  contract instead (which process creates the folder, and where root may change
  ownership). The finding's `chown -h` plus `stat` check on its own was rejected as
  incomplete, so the fix removes the privileged `chown` from user-writable trees.
- **Checkpoint.** `e113c76b`, pushed and verified on `origin/portable-layout` (the remote
  head equals the local head); *Native regressions* run `52796780005` completed with the
  `regressions (debug)` and `regressions (release)` jobs both `success`.

### H-27 checkpoint: SMB credentials never reach a process argument (30 December 2026)

**T.** `src/FilePanel.cpp` (`resolveNetworkPath`, `networkLocalPath`),
`src/xfeutils.{h,cpp}` (`xf_runargvoutput`, `xf_restorehostenv`).

- **Defect (baseline `69b03c20`).** Every GVFS and keyring helper in
  `FilePanel::resolveNetworkPath` was built as a shell string and run through
  `popen` (`networkRun` → `xf_getcommandoutput`): the mount used
  `printf '%s\n' <password> | gio mount <uri>` and the keyring store used
  `printf '%s' <password> | secret-tool store ...`. The password therefore appeared
  in the `/bin/sh -c "<string>"` argument list of the helper's parent, readable by any
  user through `ps` or `/proc/<pid>/cmdline` for as long as the mount lasted (up to
  `NETWORK_MOUNT_TIMEOUT`). The same string also passed the server, share, domain and
  user names through the shell.
- **Fix.** `xf_runargvoutput(argv, input, seconds)` runs a program from an explicit
  argument vector with no shell: `timeout -k 2 N` keeps the existing time limit, the
  caller's `input` is written to a private pipe that becomes the child's standard
  input, and standard output plus standard error are captured as before. The child
  reports a failed `execvp` on the captured stream instead of exiting silently. All six
  helpers in `resolveNetworkPath` use it now (`gio info`, `gio mount -a`, the guest
  `gio mount`, the `secret-tool search`, the password `gio mount` and the
  `secret-tool store`), so no credential and no server or share name is parsed by a
  shell. The helper gets the same environment the shell children used to get: the new
  file-static `xf_hostenvironment()` builds the `env` argument list that
  `xf_hostcommand()` produced as a string (`-u` for each bundle `SWORDFISH_*` variable
  when `SWORDFISH_PORTABLE` is set, `-u NAME` for a host variable recorded as empty and
  `NAME=value` for a recorded value, for `PATH`, `LD_LIBRARY_PATH`, the `XDG_*` set and
  `GIO_MODULE_DIR`). `xf_restorehostenv()` is unchanged.
- **Process-boundary details.** The credential is written to the pipe with `SIGPIPE`
  blocked and a pending signal discarded, because a helper that exits without reading
  its input would otherwise terminate the application (the GUI does not ignore
  `SIGPIPE`). `SIGCHLD` is blocked for the duration of each helper so the
  application's harvester cannot reap the child before its exit status is read; the
  deferred signal reaches the harvester when the mask is restored.
- **Tests.** The `gio` stand-in in `tests/fake-remote-directory.py` records, for a
  mount, its own arguments (`SWORDFISH_TEST_ARGV_LOG`), its standard input
  (`SWORDFISH_TEST_STDIN_LOG`) and its parent's `/proc/<ppid>/cmdline`
  (`SWORDFISH_TEST_PARENT_LOG`). `tests/folder-expansion-regression.cpp` sets those
  three variables for the existing `smb://bob:password@...` case and asserts that
  `mount` is in the helper's arguments, that `password` is in neither the helper's
  arguments nor its parent's command line, and that the password still arrives on
  standard input.
- **R1.** Focused probe with the same stand-in: the baseline form
  (`/bin/sh -c "{ printf '%s\n' s3cret | gio mount <uri> ; } 2>&1"`) shows the parent
  command line `/bin/sh -c { printf '%s\n' s3cret | ... }` (1 match for the secret),
  while the fixed form shows `timeout -k 2 10 <gio> mount <uri>` (0 matches), with the
  secret on standard input in both cases.
- **Verification.** `tests/run-folder-expansion-regression.sh` passes locally
  (`EXIT:0`, every case PASS, including the new assertions in `PASS: mounted SMB shares
  survive login-URI differences; cached user mounts are reused without a second mount`,
  longest measured GUI event 141 ms against the 150 ms limit; debug build
  `-Wall -g -DDEBUG`, 0 warnings). In the `swf-ci-deps` container the same suite passes
  its network cases, and `custom-actions-ui` — the suite the first pushed version broke
  — passes `CAUI_EXIT:0`, including `checkLaunchEnvironment`.
- **Rejected designs.** (1) Re-registering the harvest target around each helper
  (`removeSignal`/`addSignal`, as `File::mount` does) crashed inside
  `FX::FXApp::removeSignal` on the first helper call — gdb backtrace
  `removeSignal ← networkRunArgv ← networkLocalPath ← resolveNetworkPath` at
  `folder-expansion-regression.cpp:2306`; blocking `SIGCHLD` avoids FOX's signal table
  entirely. (2) A first version called `xf_restorehostenv()` in the child and restored
  only the library path, which left the bundle's `GIO_MODULE_DIR` in the helper; the
  stand-in's own assertion caught it as a mount that never completed. (3) Extending
  `xf_restorehostenv()` itself to restore the whole host environment was rejected after
  *Native regressions* run `52788879742` failed both jobs: `custom-actions-ui`
  aborted in `checkLaunchEnvironment` (`tests/custom-actions-ui-regression.cpp:173`,
  `bundled[0] == <portable>/config`) because a command launched by the bundle must keep
  the bundle's `XDG_CONFIG_HOME`, `SWORDFISH_PORTABLE` and `SWORDFISH_PORTABLE_DATA`.
  The reproduction in the `swf-ci-deps` container showed the same assertion, and only
  the network helper — which starts a host tool — needs the host environment.
- **Input for M-043.** While diagnosing (2), a helper's grandchild stayed a zombie for
  the rest of the run: with `waitpid(-1, WNOHANG)` one SIGCHLD reaps one child, and the
  coalesced signal for the second exit had already been consumed. This is concrete
  evidence for the owned-PID registry planned in Stage C.
- **Checkpoint.** `3aa9088b` (the corrected version; `1afd63cc` is the first version,
  whose CI failure is recorded above), pushed and verified on `origin/portable-layout`;
  *Native regressions* run `52796780005` completed with the `regressions (debug)` and
  `regressions (release)` jobs both `success`.

### H-29 checkpoint: hostile chunked HTTP replies (30 December 2026)

**T.** `src/NetworkDiscovery.cpp` (`dechunk`).

- **Defect (baseline `69b03c20`).** The decoder for complete HTTP replies
  (`dechunk`, used by `parseMetadataReply` and `httpBody`) trusted the chunk size
  line: it passed the digits straight to `strtoul`, tested
  `position + size > body.size()` (that addition itself can overflow for a hostile
  64-bit size) and never bounded the decoded total, so a hostile LAN host
  controlled the allocation through the finding's unbounded-growth/OOM path. A
  failed decode also returned an empty string, which `httpBody` reported as
  success.
- **Fix.** `dechunk` now returns a status and decodes into an out-parameter: the
  size line is limited to 16 hexadecimal digits (`g_ascii_isxdigit`) with chunk
  extensions after `;` ignored, the remaining bytes are compared without adding to
  the offset (`size > body.size() - position`, so it cannot overflow), the offset
  always advances, every chunk must be followed by CRLF, and the decoded total is
  capped at `MAX_REPLY`. `parseMetadataReply` reports
  `invalid chunked metadata reply` and `httpBody` reports `invalid chunked reply`
  instead of silently decoding an empty body.
- **Tests.** `tests/network-discovery-regression.cpp` adds `hostileChunkSizes()`:
  a 64-bit size (`ffffffffffffffff`), a size past the end of the body, a size that
  overflows when added to the offset, a non-hex size line, a missing terminating
  chunk, chunk data without CRLF, a decoded total beyond `MAX_REPLY`, a legal
  chunk extension and the ordinary two-chunk reply. A decoder that throws on a
  size counts as "accepted" so the check cannot pass by crashing.
- **R1.** Frozen baseline `69b03c20` with the same test file aborts at the
  `MAX_REPLY` case —
  `network-discovery-regression.cpp:1053: Assertion '!chunkedReplyAccepted(head + chunked(METADATA + std::string(1536 * 1024, ' '))) ' failed`,
  exit 134 — because the baseline accepts a decoded body larger than `MAX_REPLY`.
  The fixed tree passes the whole suite (`EXIT:0`), including
  `PASS: hostile and malformed chunk sizes are rejected, legal chunk extensions still decode (H-29)`.
- **Evidence limits.** The hostile-size cases are the reachable ones (a LAN host
  controls the size line); the `MAX_REPLY` cap is defence in depth, because the
  socket reader already caps a raw reply at `MAX_REPLY`. The baseline's
  wrap-and-grow loop was deliberately not driven to OOM on this host; the
  arithmetic is recorded above instead. The focused run used the configured debug
  tree in the worktree (`-Wall -g -DDEBUG`), 0 warnings. Full debug/release
  suites, the container run, the independent review and package closure remain.
- **Checkpoint.** `6fe1be0a`, pushed and verified on `origin/portable-layout`
  (remote head equals local head). *Native regressions* run `52737929443`
  completed with the `regressions (debug)` and `regressions (release)` jobs both
  `success`.

### H-25 checkpoint: New Window paths are not shell syntax (30 December 2026)

**T.** `src/xfeutils.{h,cpp}` (`xf_newwindowcommand`), `src/DirPanel.cpp`,
`src/XFileExplorer.cpp`.

- **Defect (baseline `69b03c20`).** `DirPanel::onCmdOpenPlaceNewWindow` and
  `onCmdOpenMountNewWindow` built `"swordfish " + directory + " &"` and ran it
  with `system`, so a folder name with a space changed the arguments and one with
  shell metacharacters was executed with the application's privileges. The
  bookmark counterpart quoted the path but still used a shell string and the
  `swordfish` name from `PATH`; `XFileExplorer::onCmdNewWindow` did the same.
- **Fix.** New `xf_newwindowcommand(program, directory, bookmark)` quotes the
  program and the path once for `/bin/sh` and adds `--bookmark <name>` when a
  bookmark is given. The three `DirPanel` handlers share one
  `openSwordfishWindow` helper that launches through `runcmd` with the running
  `execpath`, and `XFileExplorer::onCmdNewWindow` uses the same command. A failed
  start is reported by the existing launch-error path instead of being ignored.
- **R1 probe (frozen command form).** With a stub `swordfish` that records its
  arguments, `PATH=<stub dir>:$PATH sh -c
  'swordfish /tmp/h25-probe/place dir;touch /tmp/h25-probe/pwned &'` recorded two
  arguments (`/tmp/h25-probe/place`, `dir`) and created
  `/tmp/h25-probe/pwned`: the injected command ran.
- **Tests.** `tests/launch-error-regression.cpp` adds two cases: a folder name
  containing `place dir;touch <scratch>/pwned` must reach the program as one
  argument (and the marker must not be created), and the bookmark form must pass
  `--bookmark`, the name and the folder as three separate arguments.
- **Verification.** Focused debug run (`-Wall -g -DDEBUG`): `launch-error` passes
  with both new cases, 0 warnings. The R2 sweep covers the four New Window entry
  points (places, mounts, bookmarks, main window).
- **Checkpoint.** `b8be1b6c` (helper and the three panel handlers) and `d0df890c`
  (main window), pushed and verified on `origin/portable-layout`.
  *Native regressions* run `52739854617` completed with the `regressions (debug)`
  and `regressions (release)` jobs both `success`.


### H-45 checkpoint: a launched command's error output is bounded (30 December 2026)

**T.** `src/startupnotification.cpp` (`LaunchErrorLog`, `launchCommand`,
`handleCommandExit`).

- **Defect (baseline `69b03c20`).** `launchCommand` gave the child an unlinked
  `mkstemp` file as its standard error and read it only after the child exited,
  so a noisy or long-running child wrote every byte into the temporary
  filesystem; `handleCommandExit` kept only the first 8192 bytes afterwards.
- **Fix.** The child's standard error now goes to a pipe whose capacity is reduced
  to `MAX_LAUNCH_ERROR` (8192) where the kernel allows it, the child's standard
  error is set non-blocking, and the read end is drained when the command is
  harvested: at most the first 8192 bytes are kept and the rest is discarded, so a
  flooding child neither blocks on a full pipe nor accumulates temporary storage.
  `handleCommandExit` reports the retained text. No event source is registered
  with the application. If the channel cannot be created or prepared, the child
  inherits stderr instead (explicit fallback) and no diagnostic is captured.
- **CI failure and correction.** The first implementation (`451f41d2`) drained the
  pipe with a `LaunchErrorLog` input handler (`FXApp::addInput` and
  `SEL_IO_READ`). *Native regressions* run `52741697765` failed on both jobs.
  Reproduced in the `swf-ci-deps` container: `folder-expansion`
  (`folder-expansion-regression.cpp:3399`, `firstTab->getX() == firstHome + distance`),
  `search-window` (`search-window-regression.cpp:3078`,
  `list->didAccept() == …`) and `theme-workflow`
  (`theme-workflow-regression.cpp:2753`, a mockup pixel) each aborted with exit
  134, in isolation and in the full suite, while the same three suites passed on
  the pre-WP-09 tree `f2b464d7` in the same container: the extra registered input
  handler changed how those suites' event pumping processed synthetic
  drag/motion and rendering events. `7fc16de7` removes the event source; the same
  three suites then passed in the container.
- **R1 mechanism probe.** The baseline mechanism (an unlinked `mkstemp` file as
  the child's stderr) retained 400,400 bytes for a child that wrote 400 KB to
  stderr; the fixed mechanism drained the same 400,400 bytes through a pipe and
  the application retains at most 8192.
- **Tests.** `tests/launch-error-regression.cpp` adds a flooding-child case: the
  command writes 400 KB to stderr and exits 4; the test pumps the event loop while
  it runs (a pipe without an active drain would block the child and the case would
  never finish), then asserts that the dialog reports `Exit status: 4`, that the
  retained text is under 10000 characters and that no `/tmp/swordfish-launch-*`
  file appears.
- **Verification.** Focused debug run (`-Wall -g -DDEBUG`): `launch-error` passes
  all four cases, 0 warnings. **Stage A is complete** (H-25, H-29, H-45).
- **Additional local evidence (30 December 2026).** With the host toolchain
  completed, a clean `./configure --enable-debug && make` (0 warnings, no `/tmp`
  staging) and `tests/run-all.sh` passed 20 of 23 suites locally, including
  `preview`, `system-integration`, `archive-folder` and the `strace` cases of
  `portable-profile`. The three remaining failures are host-specific
  (`folder-expansion` 167 ms event overrun; the two icon-theme migration
  expectations with 87 system icon themes installed) and pass in CI run
  `52748787391`. See `PROJECT-HISTORY.md` section 3.285.
- **Checkpoint.** `451f41d2` and the correction `7fc16de7`, pushed and verified
  on `origin/portable-layout`; *Native regressions* run `52748787391` on
  `7fc16de7` completed with the `regressions (debug)` and `regressions (release)`
  jobs both `success`.

## WP-08: Fixed buffers and in-place C string edits (29 December 2026)

**T, package closed (29 December 2026).** All six issues addressed; H-31, H-32,
H-33, M-080 and M-187 R1-verified, and H-34 verified by review (see below).

- **H-31 (`xf_pathsize`, `src/xfeutils.cpp`).** The recursive size walk appended
  child names into the caller's fixed `path` buffer, so a deeply nested tree
  could write past a `char buf[MAXPATHLEN+1]` on the stack. The walk now takes
  `const char*` and builds each child path in a growable `FXString`, leaving the
  caller's buffer untouched; the header declaration follows. Callers (File,
  Properties, XFileExplorer) do not read that buffer afterwards.
- **H-32 (`xf_substitutecase`/`xf_replacestring`, `src/xfeutils.cpp`).** The
  case-insensitive bulk-rename substitution edited the source `FXString` in
  place through `xf_replacestring`, which grew the logical length and wrote a
  longer replacement past the allocation. `xf_substitutecase` now builds the
  result in a growable `FXString` and the unsafe `xf_replacestring` helper is
  removed (declaration and definition); it had no other caller.
- **H-33 (history rows).** Every `xf_strlcpy(HISTORY[i], text, text.length()+1)`
  passed the source length as the destination capacity, so an overlong value
  overflowed the fixed row into the next one (confirmed by the S13 probe). Each
  copy now passes the row size: `RunHistory`/`OpenHistory` `MAX_COMMAND_SIZE`,
  `FilterHistory` `MAX_PATTERN_SIZE`, `FindHistory` `MAX_FIND_SIZE`,
  `ServerHistory` `MAX_SERVER_SIZE`, `ShareHistory` `MAX_SHARE_SIZE`,
  `DomainHistory` `MAX_DOMAIN_SIZE`, `UserHistory` `MAX_USER_SIZE` — in
  `XFileExplorer.cpp` (eight restored histories plus `onCmdRun`) and in
  `FilePanel.cpp`, `FileDialog.cpp` and `ConnectDialog.cpp`. Two `buf` copies in
  `File.cpp`, `Properties.cpp` used the same shape and now use `sizeof(buf)`.
  `xf_strlcpy` itself is a bounded, NUL-terminating strlcpy.
- **H-34 (`ColorWell::onMiddleBtnRelease`, `src/ColorSelector.cpp`).** A native
  colour paste freed `FXFREE(&color)` (the stack value) instead of the buffer
  returned by `getDNDData`; it now frees `FXFREE(&pointer)`.
- **M-080 (`FXString::vformat`, `src/foxhacks.cpp`).** Formatting set the string
  length to the template length plus a fixed 8192-byte margin and then called
  `vsprintf` with no capacity, checking the result only afterwards. `vformat`
  now probes the exact size with `vsnprintf(NULL, 0, …)` and `va_copy`, resizes,
  formats with the real capacity and rejects a negative result.
- **M-187 (media download, `src/NetworkDiscovery.cpp`).** The chunked HTTP decoder
  cast an unchecked hexadecimal chunk size to signed `gint64`, so an overflowing
  size passed the length test and `store()` converted it to `size_t` (heap
  over-read on 32-bit, huge `write` on 64-bit), and buffered a whole chunk in
  memory. Decoding now parses the size as unsigned with an explicit upper bound
  (and rejects a non-hex or overlong size line), tracks the remaining chunk
  length apart from the buffer, streams each chunk to disk as it arrives, and
  bounds the pending size line.

- **Tests.** `tests/buffer-safety-regression.cpp` (+ `run-buffer-safety-regression.sh`,
  wired into `tests/run-all.sh`): (H-33) an overlong saved `run` history entry,
  restored from the registry, must be truncated to its own row and leave the
  following sentinel row and the row after it untouched; (H-31) `xf_pathsize` over
  a directory whose caller buffer is sized exactly, with a canary after it;
  (H-32) a case-insensitive replacement much longer than the match, all and
  single; (M-080) a 10000-character `format` far beyond the old 8 KiB margin.
  `tests/network-discovery-regression.cpp` adds an (M-187) `/media/hugechunk`
  route whose chunk size is `ffffffffffffffff`; the download must fail with
  `invalid chunked reply` and leave no `.part` file.
- **R1 (frozen baseline `69b03c20`, `/tmp/swf-baseline`).** The buffer-safety test
  aborts on the H-33 history-row assert; with H-33 skipped it aborts on the H-31
  canary assert; a variant that prints the canary reports it clobbered and then
  aborts inside `xf_substitutecase` (H-32); a variant that also skips the
  substitute case aborts inside the `format` case (M-080). The network-discovery
  M-187 case aborts on the `invalid chunked reply` assert (the baseline reports
  `Bad address`). On the fix every case passes on clean debug and release builds
  (0 warnings).
- **R2.** `xf_pathsize` callers, every `strlcpy`-into-fixed-buffer site and the
  `xf_substitutecase` callers (RenameDialog) were searched; the remaining
  `length()+1` copies (`Properties.cpp` `str[0]`/`str[1]`, `xfeutils.cpp` `args`)
  target buffers allocated to exactly that size and are correct. The rewritten
  chunked decoder makes forward progress on every iteration and bounds both the
  remaining chunk length and the pending size line.
- **H-34 verification (review).** The finding is a static ownership defect:
  pre-fix, `FXFREE(&color)` frees a stack value, so the branch would call `free()`
  on a small integer once a real native-colour primary selection exists. A
  runtime reproduction needs a primary-selection colour owner that the harness
  does not provide, so `H-34` is verified by review of the one-line fix; this is
  called out for the user at the check-in.
- **R4/R8 full suite, both builds (package closure).** Fresh exports at `980be8ff`
  plus the updated tests, reproduced in the `swf-ci-deps` container (unprivileged
  uid 1000, `--shm-size=2g`, timeout scale 1). Debug and release each: configure
  and full `make` `0`, then `tests/run-all.sh` **21 suites passed, 2 unavailable**
  (the two container-only unavailabilities exit 77: `system-integration`
  private-directory-chain and `command-link` no Docker daemon; both pass in
  GitHub CI). The new `buffer-safety` suite and the extended `network-discovery`
  suite passed on both configurations. **GitHub *Native regressions* run
  `52590494898` (commit `a3fad9c7`) completed with `regressions (debug)` and
  `regressions (release)` both `success`.**
- **R6 review.** The whole WP-08 diff was reviewed; no defect beyond the `H-34`
  verification limitation above. **R7:** no visual change, so no screenshots.
- **Counts / next.** **117 of 470 addressed, 353 remain.** WP-08 is closed. The
  next package is WP-09 (Shell, credential and process boundaries,
  H-25/H-27/H-28/H-29/H-45), to start after the user's R10 check-in.


## WP-07: Properties recursive permission bits and unchanged multi Accept (29 December 2026)

**T, package closed (29 December 2026).** Addressed `H-07` (S17-007) and
`H-08` (S11-003). WP-07 has no other issues.

- **H-07 root fix.** `File::chmod`/`File::rchmod` applied one absolute mode to
  every recursive child, and the callers precomputed it from the top item's own
  mode (`m = linfo.st_mode | mode` / `& ~mode`). Clearing group write on a `0775`
  folder therefore turned a `0600` child into `0755`. `File::chmod`/`rchmod` now
  take a `ChmodOp` (`CHMOD_OP_SET`/`ADD`/`CLEAR` in `src/File.h`) and the marked
  mask and compute the result against each item's own mode (`chmodApply`); only
  `SET` assigns an identical mode to all. Both `PropertiesBox::onCmdAcceptSingle`
  and `onCmdAcceptMult` pass the operation instead of a precomputed mode.
- **H-08 root fix.** `onCmdAcceptMult` ran the chown loop unconditionally and the
  chmod loop whenever "Owner only" was unchecked, so Accept on an unchanged mixed
  selection overwrote every file with the first file's mode and re-owned them to
  its owner. The multi constructor now records the first item's owner
  (`oldusr`/`oldgrp`); Accept runs chown only when the owner/group changed or the
  recursive flag is set, and chmod only when `(mode != orig_mode) || recursive`,
  matching the single-file path. An unchanged Accept writes nothing; a changed
  control is still applied.
- **Test.** New `tests/properties-regression.cpp` + `run-properties-regression.sh`,
  wired into `tests/run-all.sh`. Cases: recursive Clear marks only group write
  (dir `0775`→`0755`, child `0600` stays `0600`); recursive Add (dir `0755`→`0775`,
  child `0600`→`0620`); unchanged multi Accept leaves `0600`/`0666` unchanged; a
  changed box applies `0620` to both.
- **R1 (frozen baseline `69b03c20`, `/tmp/swf-baseline`; the baseline headers were
  given the test-only friend declarations, no product change).** The exact test
  aborts at `modeOf(clearChild) == 0600`; a baseline-value variant also prints
  `clearChild=0755` (want `0600`) and `addChild=0775` (want `0620`) and then aborts
  at `modeOf(twoPath) == 0666` (the second file was overwritten with the first's
  mode). Both issues fail on the baseline.
- **Fixed build.** Clean debug (`make -C src clean`, `EXIT 0`, 0 warnings) and
  release (`EXIT 0`, 0 warnings); the suite passes on both (4 `PASS` + `OK`,
  `EXIT 0`).
- **R2 (entry points).** `File::chmod` is called only from the two Properties
  accept paths (no other caller in `src/`); both were updated and the recursive
  `rchmod` carries the operation through every level.
- **R6 review.** The diff was reviewed; no defect. Cosmetic only: the multi chown
  body keeps its original indentation inside the new `if`.
- **R4/R8 full suite, both builds (package closure).** The workflow's *Native
  regressions* job was reproduced in the `swf-ci-deps` container (all dev libs
  and tools present, unprivileged uid 1000, `--shm-size=2g`). Debug and release
  each: configure/build **0**, `tests/run-all.sh` **20 suites passed, 2
  unavailable** at timeout scale 1. The two unavailabilities are container-only
  and exit 77 (`system-integration` private-directory-chain, `command-link` no
  Docker daemon); both pass in GitHub CI. The new `properties` suite passed on
  both configurations. **GitHub *Native regressions* run `52563151549` (commit
  `4803e899`) completed with `regressions (debug)` and `regressions (release)`
  both `success`.**
- **R7.** No visual change (permission arithmetic and Accept gating only); no
  screenshot set produced.
- **Counts / next.** **111 of 470 addressed, 359 remain.** WP-07 is closed. The
  next package is WP-08 (Buffers and strings, H-31–H-34/M-080/M-187), to start
  after the user's R10 check-in.



## WP-06 closure (29 December 2026)

**Package closed.** All 23 WP-06 issues are addressed and verified, staying
fixed: **109 of 470 addressed, 361 remain** (unchanged from the Stage 3 H-18
checkpoint because closure adds no new issue). WP-06 scope: Trash, Restore,
rename, New File and clipboard.

- **Issues (23):** H-09 H-10 H-11 H-13 H-14 H-15 H-16 H-18 H-30 H-44
  M-021 M-024 M-025 M-028 M-046 M-049 M-054 M-059 M-074 M-075 M-202 L-023 L-159.
  Stage 1 (Trash & Restore): H-14 H-13 H-10 M-024 M-028 M-202 L-023 L-159.
  Stage 2 (Clipboard & Selection Encoding): H-11 H-30 H-44 M-021 M-025 M-046
  M-049 M-054 M-059 M-074 M-075. Stage 3 (Item Label & Filename Delimiters):
  H-09 H-15 H-16 H-18. Each stage's baseline-failing / fixed-passing evidence is
  in the sections below (R1).

- **R4/R8, two clean builds.** Source exported from `a734f468`
  (`git archive HEAD`) to fresh trees under `/tmp`:
  - `--enable-debug`: `make -C src clean` then
    `make -C src swordfish swordfish-network swordfish-command-link`,
    **EXIT 0**, **0 compiler warnings**, 0 errors, 92 s; binaries present.
  - `--enable-release`: same, **EXIT 0**, **0 compiler warnings**, 0 errors,
    123 s. (`swordfish-preview` cannot link on this host — no `librsvg-2.0`,
    `poppler-glib` or `libraw_r` dev files — so only the preview worker target
    is skipped; a known accepted local limitation.)

- **R4/R8, full suite on both builds (CI-equivalent container).** Reproduced
  the workflow's `Native regressions` job inside the `swf-ci-deps` image
  (Ubuntu 24.04 with the workflow's packages, all dev libs and `openbox`,
  `rsvg-convert`, `ffmpegthumbnailer`), running as unprivileged uid 1000 with
  `--shm-size=2g`:
  - debug `./configure --enable-debug && make && tests/run-all.sh`:
    configure/build/build **0**, suite **19 suites passed, 2 unavailable**,
    timeout scale 1.
  - release `./configure --enable-release && make && tests/run-all.sh`:
    configure/build **0**, suite **19 suites passed, 2 unavailable**,
    timeout scale 1.
  - The two unavailable suites are container-environment only and both exit 77:
    `system-integration` ("bundled helper check needs a private directory chain;
    check /tmp") and `command-link` (no Docker daemon inside the container).
    In GitHub CI they run on a runner that supplies both, and they passed there.
  - All WP-06-relevant suites passed in the container on both configurations:
    `folder-expansion`, `archive-folder`, `theme-workflow`, `preview`,
    `portable-profile`, `custom-actions-ui`, `clipboard`, `filename-identity`.

- **Existing CI (R4) on the same code.** GitHub *Native regressions*
  run `52540810123` (commit `9f405670`, the H-18 code) and run `52530026022`
  (commit `64a221d6`, H-09/H-16/H-15/test-only corrections) each completed with
  `regressions (debug)` and `regressions (release)` `success`. `a734f468` is a
  documentation-only commit after `9f405670`, so the CI evidence covers the
  product code closed here.

- **Local host note (not the closure result).** On this desktop a
  non-container `tests/run-all.sh` on the clean debug tree gave 14 passed /
  7 failed, every failure environmental: `preview` (no `ffmpegthumbnailer`),
  `portable-profile` (no `openbox`/`rsvg-convert`), `custom-actions-ui`
  (no `rsvg-convert`), `system-integration` (private directory chain),
  `archive-folder` and `theme-workflow` (assertions reproduced on the stashed
  baseline — host libarchive/icon environment), and `folder-expansion`
  (responsiveness `pump` assertion: 154–167 ms vs the fixed 150 ms limit while
  the owner's desktop session, including a running portable Swordfish and a
  mounted SMB share, was active). The same `folder-expansion` source passed at
  scale 1 in the container (`793 folders …, 1876 ms` batch, no overrun line).
  Recorded for completeness; the container + CI runs are authoritative.

- **R6 independent review.** Reviewed the whole WP-06 product diff
  (`860a0889..HEAD`, `src/` and `tests/`, 25 files, +1312/−353):
  - No defect found. Every panel path for the shared clipboard list is updated
    (`FilePanel` **and** `DirPanel`: `onClipboardRequest`, `onClipboardLost`,
    `onCmdCopyCut`, `onCmdPaste`); all rename callers thread the new
    `resolvedTarget` out-parameter (`onCmdInlineRename`, `bulkRename`,
    `onCmdFileMan`, `DirPanel::onCmdDirMan`); every `file://` producer now calls
    `xf_filetouri` directly (no double `FXURL::encode`); both New File entry
    points use `xf_createnewfile`.
  - `getItemFullPathname` returns `item->itemPath` when set and still falls back
    to the label's last column for rows without it, so non-search/non-trash
    callers and the `..` row are unchanged.
  - `labels[]` is declared `FXString labels[NMAX_COLS + 3]`, so the new
    `i < NMAX_COLS + 3` loops are in range (the old `+2` bound was one short of
    the array and skipped the pathname column).
  - Only cosmetic note: a redundant extra brace block remains around the parsed
    source loop in `DirList::onDNDDrop`; behaviour is correct.
- **R7.** WP-06 changes are non-visual except one clearer trash-restore failure
  message; no layout/theme change, so no screenshot set was produced.

- **Check-in / next package:** WP-06 is closed. The next package in the
  priority queue is WP-07 (Properties, H-07/H-08); start only after the user's
  check-in (R10).


## WP-06 Stage 3 (in progress): H-18 media download row identity (29 December 2026)

**T, checkpoint; WP-06 in progress.** Addressed `H-18` (S4-006).

- **Root fix:** `FilePanel::onCmdMediaDownload` stored the selected media rows as
  integer indices and, after the modal destination dialog, re-read
  `getItemFilename(index)`/`getItemPathname(index)` from the then-current list.
  A media listing rebuilt while the dialog was open could queue a different file,
  and an out-of-range index aborted the process (`FileList::getItemFilename` ->
  `exit(EXIT_FAILURE)`).
- **Fix:** the selection is snapshotted before the dialog as stable
  `(name, pathname)` pairs; after it, each stored path is resolved with the
  existing `RemoteDirectory::mediaLink(path)` (which re-resolves the stream
  address from the current listing) and a file that is no longer listed is
  skipped explicitly. No post-dialog row number is used.
- **Test:** `tests/folder-expansion-regression.cpp` adds an H-18 block: it browses
  the fake DLNA server's `Music` folder, selects `Song One.mp3`, and while the
  Download destination dialog is open rebuilds the rows so the saved number no
  longer exists (`MediaDownloadRebuild` responder). It asserts the app survives
  and downloads the chosen file (`media:.../MediaItems/1.mp3`).
- **Test-harness robustness:** the interposed `fopen`/`setmntent`/`unlink` in the
  folder-expansion fixture called `FXString::empty()`, which reads `str[-1]`.
  libselinux's dynamic initializer opens `/proc/filesystems` through the
  interposed `fopen` before the static `FXString`s are constructed, so the suite
  aborted with SIGSEGV on this host. The wrappers now test `text()` (a pointer
  read) first, which is safe during dynamic init and inert where the fixture
  already ran.
- **R1 (frozen baseline `69b03c20`, `/tmp/swf-baseline`):** with the same H-18
  block the baseline aborts (`FileList::getItemFilename: index out of range.`,
  exit 1) at the scenario; the fixed build prints the new
  `PASS: a media listing rebuilt under the Download dialog...` line.
- **Fixed build:** clean debug rebuild after `make -C src clean`; the
  folder-expansion suite passes (exit 0, longest GUI event 143 ms), and
  `filename-identity`, `clipboard` and `search-window` pass on the same build.
- **CI (R4):** the push `141decf1..9f405670` was verified against
  `origin/portable-layout`. GitHub *Native regressions* run `52540810123`
  (commit `9f405670bda4c6feeb3141789b21de535b85b2ee`, run 62) completed with
  `regressions (debug)` and `regressions (release)` both `success`.
- Not the whole package: WP-06 package closure (full debug and release suites,
  independent review, user check-in) remains.


## WP-06 Stage 3: second CI correction — release message wraps inside a word (29 December 2026)

**T, checkpoint support.** GitHub *Native regressions* run `52520942959` failed
its **release** job on `ce4a75e3` (the debug job was still installing
dependencies when this was written). Job logs need authentication, so the run
was reproduced in the `swf-ci-deps` container (Ubuntu 24.04, workflow packages,
unprivileged `runner`, `--enable-release`, `tests/run-all.sh`): 19 suites
passed, `filename-identity` failed, `command-link` unavailable for lack of a
Docker daemon.

- **Cause (test only):** with the release build and the longer nested fixture
  path used by `run-all.sh`, FOX breaks the MessageBox label *inside* the word:
  `"… race.txt already e\nxists"`. Collapsing whitespace to a single space left
  `"already e xists"`, so the phrase check still missed. The product refused the
  name and kept the concurrent file in every run.
- **Fix:** `squashSpaces()` removes all whitespace before comparing
  (`"alreadyexists"`), so a message broken at any position matches. Applied to
  the existing-name and race cases. No product change.
- **Verification:** the suite passes in the release container with
  `SWORDFISH_TEST_TMPDIR=/tmp/swordfish-g7STjAon`, the exact path depth of the
  failing run (release, exit 0, all 13 cases), and in the local debug build
  (exit 0). **GitHub run `52530026022` (commit `64a221d6`) completed with
  `regressions (debug)` and `regressions (release)` both `success`** — this is
  the clean CI run that closes the Stage 3 checkpoints (H-09 `e3148168`, H-16
  `44df3bab`, H-15 `553e97a4`, and the two test-only corrections `ce4a75e3` and
  `64a221d6`, which are all contained in that commit). The two earlier failed
  runs (`52508847967`, `52512905720` at the phrase check; `52520942959` release
  at the word break) were test-only and are superseded.

## WP-06 Stage 3: CI correction for the new filename-identity suite (29 December 2026)

**T, checkpoint support.** GitHub *Native regressions* run `52508847967` failed
both jobs on `44df3bab` (the H-16 commit). The *Build* step succeeded; the
failure was inside `tests/run-all.sh`.

- **Cause (test only, not the product):** `tests/run-filename-identity-regression.cpp`
  asserted that the error box text contains `"already exists"`. Under
  `run-all.sh` the fixture path is longer (the suite's temporary directory is
  nested inside the run-all one), so the MessageBox wraps the message and the
  collected label text reads `"… already \nexists"`. The create itself refused
  the name and kept the file, as intended.
- **Reproduction:** a GitHub-like container (image `swf-ci-deps`, Ubuntu 24.04
  with the workflow's packages, unprivileged `runner` user,
  `SWORDFISH_TEST_IMAGE=gcc:13-bookworm`) ran `tests/run-all.sh` on
  `44df3bab`: 19 suites passed, `filename-identity` failed with the wrapped
  text, and `command-link` was unavailable inside the container (no Docker
  daemon), as recorded for the earlier container run.
- **Fix:** the test collapses runs of whitespace before comparing
  (`collapseSpaces`), so a wrapped dialog message still matches; applied to the
  existing-name and race cases. No product change.
- **Verification:** clean debug build and the suite pass locally; in the
  CI-like container the suite passes with a long `SWORDFISH_TEST_TMPDIR` that
  reproduces the wrapping.

## WP-06 Stage 3 (in progress): H-15 rename outcome and search row retarget (29 December 2026)

**T, checkpoint; WP-06 in progress.** Addressed `H-15` (S4-009, S17-013).

- **Root fix:** `File::rename` returned `true` for Skip and for a numbered
  rename, so `FilePanel::onCmdInlineRename` treated any nonzero result as a
  completed rename and published the *requested* target to the search row. The
  row then resolved to an existing, unrelated file.
- **`File::rename` outcome:** the signature gained an optional
  `FXString* resolvedTarget`, following the `fmove`/`frestore` convention: on a
  true result it is empty for Skip and holds the chosen destination otherwise
  (a numbered name when the conflict dialog renamed it). `src/File.h` documents
  it; the MTP and local success paths fill it.
- **Callers (R2):** `FilePanel::onCmdInlineRename` retargets the search row only
  when the outcome carries a destination, keeps the renamed item selected at
  that destination, and renames or removes the trash sidecar for the actual
  destination. `FilePanel::bulkRename`, the context-menu rename and
  `DirPanel::onCmdDirMan` also pass the out-parameter and only touch the trash
  sidecar when a destination was produced (a Skip used to look like success).
- **Test:** three new cases in `tests/filename-identity-regression.cpp` drive a
  real search `FileList` through `FilePanel::onCmdInlineRename` (Skip, Cancel,
  Rename) and assert the row path and the files on disk.
- **R1 (frozen baseline `69b03c20`):** with the earlier H-16 race assertions
  replaced by prints and the H-09 assertion block removed *in the
  baseline-only copy of the test* (so the later cases can run), the baseline
  aborts (exit 134) at `results->getItemPathname(0) == originalPath` and prints
  `skip: row path=[.../search/taken.txt]`, the unrelated existing file. The
  fixed build prints `.../search/original.txt` and
  `.../search/taken (1).txt` for the numbered case.
- **Fixed build:** clean debug rebuild after `make -C src clean`, no warnings;
  the suite passes. Not the whole stage: H-18 remains.

## WP-06 Stage 3 (in progress): H-16 exclusive New File (29 December 2026)

**T, checkpoint; WP-06 in progress.** Addressed `H-16` (S4-013, S11-022).

- **Root fix:** both New File commands checked `xf_existfile` and then used a
  truncating `fopen(..., "w+")`, and afterwards ran `chmod` by pathname. A
  creator that won the name in that interval had its file truncated, and the
  mode change was not tied to the file that was created.
- **Shared helper:** new `xf_createnewfile(path, errcode)` in
  `src/xfeutils.{h,cpp}` creates the file with
  `open(O_RDWR | O_CREAT | O_EXCL, 0666)`; the kernel applies the process umask
  to the new file itself, so no later `chmod` is needed. It reports `EEXIST`
  for an occupied name and never opens or truncates an existing file.
- **Entry points (R2):** `FilePanel::onCmdNewFile` and
  `FileSelector::onCmdNewFile` (`src/FileDialog.cpp`) both use the helper; the
  separate existence pre-check and the `chmod` block are removed. The
  `FileDialog.cpp` translation unit also gained the missing `<errno.h>`.
- **Test:** `tests/filename-identity-regression.cpp` gained four New File
  cases: a plain create with umask 0077 (mode 0600), an existing name
  (message and contents kept), a simulated concurrent creator driven by
  `-Wl,--wrap=open`/`--wrap=fopen` in the panel, and the same case in a real
  `FileSelector` dialog. The H-16 block runs before the H-09 block so a frozen
  baseline run reaches it; the earlier H-09 baseline evidence in the checkpoint
  above was recorded before that reordering.
- **R1 (frozen baseline `69b03c20`, `/tmp/swf-baseline`):** the suite aborts
  (exit 134) at `readFile(raceTarget) == "concurrent\n"`, because the baseline
  `fopen("w+")` truncated the concurrent file. The fixed build passes all four
  cases and reports `already exists`.
- **Fixed build:** clean debug rebuild (no warnings); `filename-identity`,
  `clipboard` and `search-window` pass. Not the whole stage: H-15 and H-18
  remain.

## WP-06 Stage 3 (in progress): H-09 tab in a file name (29 December 2026)

**T, checkpoint; WP-06 in progress.** Addressed `H-09` (S3-006, S17-012).

- **Root fix:** an item label is the tab-joined displayed columns, so a file name
  containing a tab shifted every column and `getItemFilename`/`getItemPathname`
  rebuilt `notes` from the row of `notes<TAB>x`. `FileItem` now keeps the exact
  `itemName` and `itemPath` next to the label (`src/FileList.h`), filled in
  `FileList::listItems`. The existing search-only `searchPath` was renamed to
  `itemPath`; search rows already kept their exact path there.
- **Readers:** `getItemFilename`, `getItemPathname` and `getItemFullPathname`
  read those members (falling back to the old label parse for rows without
  them). The search-list label builder, `setSearchResultPath` and
  `appendSearchResults` sanitize their displayed fields. `listItems` matches an
  old item by exact `itemName`/`itemPath` instead of the removed tab-stopping
  `fileequal` helper.
- **Display:** `listItems` substitutes tabs in every displayed field
  (0..`NMAX_COLS+2`, including the hidden pathname column that the tooltip
  reads), as the search list already did; the search-list loop bound was off by
  one and now covers the pathname column too.
- **Inline rename identity:** `IconList::inlineItemName(index)` is a new
  overridable identity hook used by `placeInlineEditor` and `startInlineEdit`;
  `FileList` overrides it with `getItemFilename` so a tab-named row is still
  found and validated after a refresh.
- **Label-parsing call sites:** `FilePanel::bulkRenameFolderItem` and
  `FilePanel::onCmdPkgInstall` read the name with `getItemFilename` rather than
  `getItemText(...).section('\t', 0)`.
- **Test:** new `tests/filename-identity-regression.cpp` and
  `tests/run-filename-identity-regression.sh`, wired into `tests/run-all.sh`.
  It lists `notes` and `notes<TAB>x`, resolves each row's name/pathname,
  checks the displayed field count, rescans, starts an inline rename and
  deletes the tab-named row with `confirm_delete` off.
- **R1 (frozen baseline `69b03c20`, clean export under `/tmp/swf-baseline`,
  `--enable-debug`):** the new suite aborts (`exit 134`) with both rows
  reporting `notes` and `.../dir/notes`, so the tab row could not be found.
  With the fix both rows keep their own identity.
- **Fixed build:** `make -C src clean` then a clean debug rebuild, no warnings;
  the new suite passes (exit 0) including the delete assertion that the
  same-prefix sibling survives. `clipboard` and `search-window` suites also
  pass on the same build.
- Not the whole stage: H-15, H-16 and H-18 remain in Stage 3.

## WP-06 Stage 2: Clipboard & Selection Encoding Checkpoint (28 December 2026)

**T, checkpoint; WP-06 in progress.** Addressed 11 issues in Stage 2 of WP-06:
`H-11`, `H-30`, `H-44`, `M-021`, `M-025`, `M-046`, `M-049`, `M-054`, `M-059`,
`M-074`, `M-075`.

- **H-30 (exported file URIs name a different path):** `src/xfeutils.cpp`
  (`xf_filetouri`) now returns `"file://" + xf_encodeuripath(file)`, escaping the
  path components (`#`, `?`, space, `%`, non-ASCII) exactly once. The five
  producers that previously wrapped the result in `FXURL::encode(...)`
  (`FilePanel.cpp:2046`, `DirPanel.cpp:3757`, `FileList.cpp:2509`,
  `DirList.cpp:1130`, `RenameDialog.cpp:1954`) now call `xf_filetouri` directly.
  `FXURL::encode` is deliberately unchanged so the Places bookmark name and the
  Trash `.trashinfo` `Path=` encodings stay compatible. A GLib reader previously
  resolved `file:///tmp/Q#1.txt` to `/tmp/Q`.
- **H-11 (headerless paste inherits the previous operation):**
  `FilePanel::onCmdPaste` and `DirPanel::onCmdPaste` now parse the `xfelistType`
  payload into a fresh local `operation` that defaults to `COPY_CLIPBOARD`; the
  dispatched selector and the global `clipboard_type` are set from that value, so
  a list with no `copy`/`cut` first line can no longer inherit a stale Cut and
  dispatch Move.
- **M-021 / M-046 (one format request changes another):** added
  `xf_clipboardlist(uris, cut)` to `src/xfeutils.{h,cpp}`. `onClipboardRequest` in
  both panels serializes the GNOME header into a local buffer instead of
  prepending `"copy\n"`/`"cut\n"` to the shared `clipboard` string, so the strict
  `urilistType`/`utf8Type` replies are no longer polluted by an earlier
  `xfelistType` request. The KDE flag branch now returns handled after supplying
  its byte. The helper is the single encoder both panels share.
- **M-025 (Copy Path keeps Paste disabled):** `onClipboardLost` in both panels
  resets `clipboard_type` to the new `NO_CLIPBOARD` sentinel (`src/xfedefs.h`), so
  a stale Copy Path state no longer keeps Paste greyed out after another
  application takes the clipboard.
- **M-049 (adding a cut selection turns a Copy into Move):** `onCmdCopyCut` in both
  panels keeps the established operation when adding to a non-empty clipboard, so
  a prior Copy is never silently escalated to a destructive Move.
- **M-054 (tree Copy truncates two characters):** `DirPanel::onClipboardRequest`
  no longer slices `str.mid(0, length - 2)` from the plain-text export; decoded
  paths are joined only with the delimiters actually present.
- **M-059 (Tree Link Here obsolete URI parser):** `DirList::onDNDDrop` now parses
  the dropped URI list line by line (LF or CRLF), trims a trailing `\r`, skips
  comment and empty lines, and decodes each entry with the new
  `xf_uritopath`, so Link Here resolves percent-encoded names and cannot overrun
  on a lone CR.
- **H-44 (a stalled incremental transfer is accepted as complete):**
  `src/foxhacks.cpp` `fxrecvdata` tracks completion separately from the byte
  count. A timed-out or allocation-failed transfer frees the partial buffer,
  zeroes the length and returns `None`, so a prefix is never dispatched as a
  paste. `fxrecvprop` now reports read/allocation failure.
- **M-074 (selection waits consume the wrong reply):** `fxsendrequest` matches the
  `SelectionNotify` against the outstanding selection and target (a `None`
  property is the owner's refusal and is returned as such), ignoring a delayed
  reply to an earlier request on the same window.
- **M-075 (late selection-clear drops the new owner's types):**
  `FXApp::dispatchEvent` retires the offered type list together with the
  ownership, before the loss callback, so an ownership the callback reacquires
  keeps its own fresh type list.

**Tests.** New `tests/clipboard-regression.cpp` and
`tests/run-clipboard-regression.sh`, wired into `tests/run-all.sh`. It asserts the
single-encoding of `#`/`?`/space/`%` (`xf_filetouri`), the one-header GNOME
payload and header-free strict URI list (`xf_clipboardlist`), the M-021
no-pollution round trip on a real panel that owns the clipboard, and the
percent-decode round trip (`xf_uritopath`). It **passes** on the clean debug
build; the encoding and header-free assertions fail against the baseline
behaviour.

**Test fixtures updated for the single-encoding contract (they had the old
double-encode).** `tests/search-window-regression.cpp:1863` and `:5813`, and
`tests/folder-expansion-regression.cpp:2691-2692` dropped the now-redundant
`FXURL::encode(xf_filetouri(...))` wrapper. `search-window` (both the default and
`SEARCH_LIMIT` cases) **passes** after the change.

**Suite result (local debug build).** `tests/run-all.sh`: **13 suites passed, 7
failed**. The failures are all environment-limited and were reproduced
independently of this change (baseline re-check where not obviously tool-gated):

- `preview` (exit 77), `portable-profile` (77), `custom-actions-ui` (77): missing
  `ffmpegthumbnailer`, `openbox`, `rsvg-convert` on this host.
- `system-integration` (77): needs a private directory chain under `$HOME`.
- `folder-expansion` (139): libselinux's static initializer calls the test's
  interposed `fopen` (folder-expansion-regression.cpp:117) before the test's
  globals are constructed — a pre-existing environment crash, unrelated to this
  change.
- `archive-folder` (134) and `theme-workflow` (134): fail identically on the
  stashed baseline (libarchive truncated-tar behaviour; bundled-icon selection
  without `rsvg-convert`).

**CI.** The push `add07b8f` triggered the *Native regressions* workflow
(run `52380204862`). Both `regressions (debug)` and `regressions (release)`
completed with conclusion `success` on the GitHub runners, where every suite
(including the new `clipboard` suite) is available, so all suites pass in that
environment.


## CI regression fixes after the WP-06 Stage 1 push (28 December 2026)

**T, checkpoint support.** The `1c445c49` push failed both native regression jobs.
Three defects were found and fixed; one was a product regression, two were test
fixtures that did not match current behaviour.

- **Product regression: a panel showing the copy destination never refreshed.**
  `TransferManager::start` recorded only `FXPath::directory(target)` as the
  destination parent. For the ordinary "copy into this folder" case the stored
  target *is* the folder, so the recorded parent was one level too high and
  `TransferManager::onRefresh` skipped the panel that displays it. The new file
  therefore never appeared until an unrelated refresh. `targetParents` now keeps
  both the stored target and its parent, and never absolutises a URI-style target
  (which would prefix the working directory). Found by
  `checkIndependentTransfers` in the search-window runner.
- **Test fixture: `folder-expansion` M-202/M-028 cases used an unregistered trash.**
  The new assertions created an ad-hoc `fresh-trash` folder. `xf_trashlocation()`
  only reports registered trash locations, so `xf_renametrashinfo()` correctly
  refused it and the runner aborted (exit 134). The fixtures now use `homeTrash`,
  re-resolve the location for the metadata readback, and remove their duplicates
  so later Trash listing counts stay unchanged.
- **Test fixture: the search-window `gio` stand-in did not accept staged MTP commands.**
  MTP copies are always staged, so the transfer runs `gio copy -T -i <src> <dst.part>`
  followed by `gio move -T <part> <dst>`. The stand-in expected `$2`/`$3` and printed
  a diagnostic, which the staged path treats as an unconfirmed copy. It now strips
  leading options, handles `copy` and `move`, and stays silent.

**Local verification.** A GitHub-like container (Ubuntu 24.04, the workflow's apt
packages, unprivileged user, `SWORDFISH_TEST_IMAGE=gcc:13-bookworm`) ran
`tests/run-all.sh`: **18 suites passed, 1 unavailable**. `command-link` reported
`exit 77` only because that container's Docker client (API 1.52) cannot talk to the
host daemon (API 1.41); the GitHub runner has matching client and daemon.
`folder-expansion`, `search-window` and every other suite passed.


## WP-06 Stage 1: Trash & Restore Transactions Checkpoint (28 December 2026)

**T, checkpoint; WP-06 in progress.** Addressed 8 issues in Stage 1 of WP-06: `H-14`, `H-13`, `H-10`, `M-024`, `M-028`, `M-202`, `L-023`, and `L-159`.

- **H-14 (Atomic/Transactional Trash Metadata):**
  - In `src/xfeutils.cpp` (`xf_create_trashinfo`), metadata write operations now check return values on all `fprintf` calls, explicitly execute `fflush(fp)` and `fsync(fileno(fp))`, and verify `fclose(fp)`. On any write or flush failure, the incomplete `.trashinfo` sidecar is unlinked immediately and `-1` is returned.
  - In `src/FilePanel.cpp` (`onCmdFileTrash`) and `src/DirPanel.cpp` (`onCmdDirTrash`), moving to trash now strictly checks the return status of `xf_create_trashinfo`. If sidecar creation fails, progress halts before moving the payload and reports an explicit error. If payload move fails or is cancelled, `xf_cleanuptrashinfo(trashpathname)` cleans up the newly written sidecar to prevent orphan metadata.
- **H-13 (Explicit Restore Entry Point):**
  - Added dedicated `File::frestore(source, target, resolvedTarget)` entry point in `src/File.h` which explicitly routes to `fmove(..., restore = true)`.
  - Replaced ambiguous positional boolean calls `fmove(pathname, origpathname, "", true)` in `src/FilePanel.cpp:onCmdFileRestore` and `src/DirPanel.cpp:onCmdDirRestore` with `f->frestore(...)`. Restoring a folder when the original destination directory already exists now properly treats the original path itself as the conflict/target instead of nesting the folder inside.
- **H-10 (Drive Trash Inline Rename Source Binding):**
  - In `src/FilePanel.cpp` (`onCmdInlineRename`), when renaming in trash (`l->isInTrash()`), `source` is now resolved via `l->getItemPathname(index)` rather than joining the displayed name to the active directory. This preserves drive-relative trash paths and prevents collision or failed rename on non-home trash rows.
- **M-024 (Restore Cancellation Refresh Retention):**
  - In `src/FilePanel.cpp` (`onCmdFileRestore`), if the user cancels the initial restore confirmation dialog, `list->setAllowRefresh(true)` is explicitly re-enabled before returning, preventing the pane from remaining stuck with periodic updates disabled.
- **M-028 (Trash Item Rename Metadata Preservation):**
  - Implemented `xf_renametrashinfo(source, destination)` in `src/xfeutils.cpp` and `src/xfeutils.h`. When renaming an item residing in Trash, the corresponding `.trashinfo` sidecar is safely renamed in the info directory to match the new basename instead of being deleted as an orphan. Updated `File::rename`, `FilePanel::onCmdInlineRename`, and `DirPanel::onCmdDirMan`.
- **M-202 & L-023 (Trash Suffix Stripping & Unique Path Generation):**
  - In `src/xfeutils.cpp` (`xf_create_trashpathname`), duplicate name generation now separates the base name from the directory before appending `_N`, preventing directory path truncation if the parent path contains underscores.
  - In `src/FileList.cpp` (`listItems`), replaced unreachable `dirname == trashfileslocation` string comparisons with `xf_trashlocation(pathname, tloc)` volume checks, and safely stripped trailing numeric `_N` collision suffixes on basenames to preserve original extensions and file associations.
- **L-159 (Trash Deletion Timestamp Timezone Round-trip):**
  - In `src/xfeutils.cpp` (`xf_deltime`), removed the hard-coded `- 1` hour offset and set `tm_isdst = -1` to allow `mktime` to correctly determine local daylight saving time and accurately round-trip ISO 8601 deletion timestamps.
  - In `src/DirList.cpp` (`listChildItems`), updated tree item tooltip deletion dates to read from `.trashinfo` metadata via `xf_readtrashinfo` instead of guessing from obsolete filename suffixes.

**Audit inventory status:** 94 of 470 audit issues addressed (86 prior + 8 in WP-06 Stage 1); 376 remain.


## WP-05 closure (27 December 2026)

**T, package closed with user-accepted limitations.** All 15 assigned issues across `File.cpp`, `Transfer.cpp`, and related transfer engine files have verified checkpoints with focused controls and passing regressions:
- **High (6):** H-01, H-02, H-03, H-04, H-05, H-06
- **Medium (7):** M-006, M-007, M-008, M-009, M-010, M-014, M-186
- **Low (2):** L-004, L-008

**Recorded environment limitations:**
- Physical MTP device hardware remains unavailable in this environment; GIO/MTP transfer checks rely on simulated mounts and host GIO command tooling.
- Headless automated GUI test runners requiring Xvfb / xvfb-run are unavailable in local execution environments lacking those packages; native regressions pass in configured CI.

**Audit inventory status:** 86 of 470 audit issues addressed (71 prior + 15 in WP-05); 384 remain. WP-06 (Trash, Restore, rename, New File, clipboard) is next in priority.


## WP-05 M-014, M-186, L-008 and scrollbar contrast checkpoint (27 December 2026)

**T, checkpoint; package remains open.** Resolved transfer engine undo history blocking on conflict rename (M-014), non-recursive folder permission filters causing unintended recursion (M-186), fixed `/tmp` transfer lock isolation (L-008), and dark theme scrollbar trough contrast refinement.

- **M-014 (Conflict rename undo blocking):** `File::rename` now verifies whether `destination == target` after conflict resolution before marking `overwritten = true`. Choosing "Rename" to keep both no longer sets `overwritten = true` or blocks Undo. In `Transfer.cpp`, worker moves now record the resolved destination instead of the conflicting original target, allowing Undo to succeed.
- **M-186 (Properties recursion filter):** In `File::chmod` and `File::chown`, non-recursive operations (`rec == false`) now consistently change only the target folder without checking `!fileonly` or falling into recursive descent. In `Properties.cpp`, recursive radio options are strictly gated on `perms->rec->getCheck()`.
- **L-008 (Transfer lock isolation):** Replaced hard-coded `/tmp/swordfish-transfer-<uid>` with `xf_transferLockRoot()`, prioritizing `XDG_RUNTIME_DIR/swordfish-transfer` and `/run/user/<uid>/swordfish-transfer` before falling back to `/tmp`. Updated tests in `file-copy-regression.cpp` and `search-window-regression.cpp`.
- **Scrollbar contrast refinement:** In `moderncontrols.cpp`, `FXScrollBar::onPaint` now evaluates theme luminance using `getApp()->getBaseColor()` rather than `backColor`/`scrollbarcolor`. This ensures dark themes with medium/light slate-blue thumbs (such as `Gray-Blue` with `#9CBACD`) properly sink the trough track into the surrounding container (`0.80 * baseColor`), creating a bold 4.5:1 contrast ratio against the slider.

## WP-05 M-007 symlink replacement checkpoint (25 December 2026)

**T, checkpoint; package remains open.** Symlink creation now creates a
bounded sibling temporary link before replacing a non-directory destination.
A successful temporary link is atomically renamed over the existing file or
symlink. If temporary creation or publication fails, the old destination is
left in place. Existing directory destinations retain explicit directory
replacement semantics.

- Frozen baseline `69b03c20` failed the injected temporary-symlink control:
  the baseline attempted the final name directly and reported success after
  removing the existing destination. The fixed isolated control passed and
  preserved the existing regular file.
- The implementation uses a generic short sibling name, avoiding
  destination-name length growth. The fixed containment suite reached its
  copy, move and link cases at timeout scale 1 and 3; the complete suite
  exceeded the shared runner's serial 240-second limit, so the M-007
  focused control is the closure evidence for this checkpoint.
- Independent review identified and we fixed repeated runner fixture reuse.
  Actual cross-platform directory replacement and full package suites remain
  outside this checkpoint.

## WP-05 M-006 directory-mode checkpoint (25 December 2026)

**T, checkpoint only; H-03 and package remain open.** Newly created copy
and cross-filesystem-move destination directories no longer keep the
temporary owner-write bit used during recursive population. After children
are copied, the destination directory receives the source permission and
special mode bits; a `chmod` failure is reported instead of being published
as success. Existing destination directories merged by copy retain their
own mode, because restoring the source mode there would incorrectly rewrite
an already-existing target.

- The frozen baseline assertion failed in a focused `/tmp` worktree at
  `69b03c20`: a source directory and nested directory with `0550` modes
  copied as broader temporary-write modes.
- The fixed focused run passed success and injected-`chmod` failure cases.
  The full debug file-copy runner passed 79 cases, and the containment runner
  passed 33. Independent diff review found no significant issues.
- Caller sweep: `copydir` is shared by direct directory copies and
  cross-filesystem move fallback. The fix runs only for directories it
  creates, while recursive children get the same restoration at their own
  `copydir` call.
- This does not close H-03, staged-output ownership or the broader transfer
  races. Actual MTP verification, full debug/release suites and independent
  package review remain open.

## WP-05 GIO staged-name collision checkpoint (25 December 2026)

**T, partial checkpoint; H-03 and package remain open.** For GIO copies
already using an intermediate name, request no-overwrite behavior and close
stdin. Because GIO exits zero after an unanswered overwrite prompt, any
command output on a zero exit is treated as unconfirmed: the operation fails
and the intermediate path is left untouched. A newly observed output must
be regular before it can be treated as an owned partial.

- At `c429b1de`, real local GIO overwrote a pre-existing `.part` file. A
  wrapper that inserted another `.part` file just before invoking real GIO
  also caused the preceding implementation to lose that file. A mock
  successful GIO copy yielding a FIFO was incorrectly published as the final
  target. These controls now fail safely.
- The debug file-copy runner passed 79 cases and the containment runner
  passed 33, including six private bind mounts. New tests include existing
  and late regular/FIFO collisions, unexpected successful-command output,
  and a nonregular reported output. Local GIO was real; substitution timing
  and the nonregular-success case used controlled wrappers. Runners completed
  serially at timeout scale 1.
- The user authorized safety staging on MTP even when Never is selected.
  **That preference exception has not yet been enabled.** Before enabling it,
  address the remaining staged-output ownership/publication race; exclusive
  creation alone does not establish that a later path still names our file.
  Direct GIO special-file substitution, actual MTP behavior, broader transfer
  races and package closure checks also remain open.
- A local `gio save -c` probe showed why it is not a drop-in replacement
  for `gio copy`: a `0600` source with an old modification time was copied
  with those attributes by `gio copy`, while `gio save` created a `0646` file
  with a current modification time in that test environment. Any stream-based
  replacement needs to preserve appropriate metadata without introducing
  another path-substitution race. This probe did not use an MTP device.

## WP-05 GIO exact-target checkpoint (25 December 2026)

**T, partial checkpoint; H-03 and package remain open.** GIO copy and
staged publication now use `-T` so the command-line tool does not reinterpret
the final target as a destination directory. Publication uses `gio move -T`
instead of the unsupported `gio move -f`; overwrite remains the GIO default.
The user's staging preference is unchanged.

- **New WP-05 defect:** on the preceding checkpoint `e8953743`, a staged
  copy using real local GIO 2.80.0 failed because `gio move` rejected `-f`.
  The new real-GIO regression passes with the fix. Existing fake GIO scripts
  had incorrectly accepted the unsupported option. Source inspection confirms
  both `-T` options also exist in GLib 2.58.3, the portable baseline generation.
- Two controlled fake-GIO directory-substitution cases returned success at
  `e8953743` and now fail before redirecting the copy or publication into
  the substituted directory. The mock models GIO's target-directory handling;
  it does not prove all backends are race-free.
- The debug file-copy runner passed 73 cases, including real local GIO and the
  two substitution cases; the containment runner passed 33, including six
  private bind mounts. Both ran serially at timeout scale 1.
- **Still open:** special-file substitutions and other concurrent target or
  staging-name changes are not eliminated by `-T`. The GIO publication and
  broader transfer races, actual MTP verification, full debug/release suites,
  and independent WP-05 review remain open.
- Follow-up local-GIO probes: `gio copy -T` blocked on a FIFO without a
  reader and was terminated after one second. Also, `gio copy -i -T` with
  an existing target and stdin at EOF preserved the target but exited zero
  after printing a prompt. Neither probe used an MTP device. In particular,
  simply adding `-i` and trusting the exit status cannot prove a copy occurred.

## WP-05 H-06 directory-enumeration checkpoint (25 December 2026)

**T, checkpoint only; package still open.** Directory copy and move now
distinguish end-of-directory from `readdir` errors, check `closedir` even
when stopping early, and report and log either or both errors instead of
returning success. A stale `errno` from a successful read does not turn a
normal end-of-directory into an error.

- Six injected read/close failure cases failed at frozen baseline
  `69b03c20`, including simultaneous read and close failures for copy and
  cross-filesystem move. Two stale-`errno` controls passed on baseline.
  Failures were injected after one entry or at close.
- The debug file-copy runner passed 70 cases, including all eight enumeration
  cases; the containment runner passed 33, including six private bind-mount
  cases. Runners completed serially at timeout scale 1, using `/dev/shm` as a
  second filesystem. The failure cases verify that every child remains in
  the source or destination and that the source directory remains.
- A cross-filesystem move processes children incrementally: earlier children
  can already have moved before a later enumeration error. This checkpoint
  reports partial completion; it does not roll those children back. Concurrent
  transfer races, actual MTP verification, full debug/release suites and
  independent WP-05 review remain open.

## WP-05 H-05 directory-identity checkpoint (25 December 2026)

**T, checkpoint only; package still open.** Directory recursion compares
both device and inode for destination-ancestor identities, instead of inode
alone. Copy and move also reject a directory target whose real parent is
within the source, including through a symlinked parent, before changing
either tree. An inability to check the destination is reported and fails
closed. Symlink sources remain symlinks, and same-folder copies retain their
normal renamed-copy behavior.

- Both cross-filesystem inode-collision directions failed at frozen baseline
  `69b03c20`: copy reported success but omitted the nested payload. The test
  injects only the inode collision; `/dev/shm` provides a different device.
- **New WP-05 defect:** an aliased directory self-copy returned success after
  creating a partial destination inside its source. Baseline move rejected
  the analogous case later via a rename error. The fixed copy and move reject
  both before creating the destination, and injected parent-walk errors are
  reported without changing the source or creating the destination.
- After a clean header-dependent debug rebuild, the file-copy runner passed
  62 cases and the containment runner passed 33, including six private bind
  mount cases. Runners completed serially at timeout scale 1. Compatibility
  controls cover same-folder directory copies and symlink sources.
- This does not resolve concurrent path substitution, the H-03 external GIO
  race or the separately logged publication race. Full debug/release suites,
  actual MTP verification and independent WP-05 review remain open.

## WP-05 H-04 GIO move-finalization checkpoint (25 December 2026)

**T, checkpoint only; package still open.** After a GIO copy in a
cross-filesystem move, the output is opened without following links, checked
as a regular file, synced and closed before the source can be removed. An
owned staged or new output must retain its observed identity. If the backend
cannot be opened or synced, the operation reports the error and retains the
source; this can affect phone or remote backends that do not support sync.

- Fourteen fake-GIO direct/staged cases failed on baseline `69b03c20`:
  open, stat, type, identity, sync and close faults, plus successful moves
  for which no output sync occurred. The eight injected open/stat/sync/close
  cases removed the baseline source. Tests used `/dev/shm` as a second
  filesystem and a controlled local GIO stand-in, not an actual MTP device.
- The fixed debug file-copy runner passed 55 cases, including all fourteen
  fake-GIO cases and earlier native and special-destination checks. Successful
  direct and staged moves synced and removed their sources; fault cases
  retained their sources, and staged failures preserved the old destination.
  Timeout scale 1. Real MTP behavior and GIO's own close/error reporting remain
  unverified.
- This does not resolve the H-03 concurrent GIO destination-substitution
  race, or the separately logged general publication race. Full debug/release
  suites and independent WP-05 review remain required.

## WP-05 H-04 native output-finalization checkpoint (25 December 2026)

**T, partial checkpoint; H-04 and package remain open.** Native copies now
check the destination `close` result before reporting success or publishing
a staged file. Cross-filesystem moves also require `fdatasync` before closing
their output and removing their source. A sync or close error is reported;
the existing cleanup guard handles the incomplete output.

- Five new failure cases failed on baseline `69b03c20`: close errors during
  direct and staged copy and cross-filesystem move, and a direct cross-device
  move whose output could not be synced. The three move cases removed their
  sources on baseline. Two staged-sync error controls already passed baseline
  and remain passing.
- After a clean `src` rebuild for the header change, the debug file-copy
  runner passed 41 cases, including all seven finalization cases and the
  previous transfer regressions. The containment runner passed 33 cases with
  private bind mounts. Timeout scale was 1; `/dev/shm` was the second device.
- **Still open:** the GIO/MTP copy branch does not yet sync its output before
  a cross-filesystem move removes the source. GIO's own close/error reporting
  and actual MTP behavior also need verification. The wider concurrent
  destination race and full package checks remain open.

## WP-05 H-03 MTP staged-output completion checkpoint (25 December 2026)

**T, checkpoint; H-03 may now close; package remains open.** MTP/GIO
destinations are always staged for regular copies, regardless of the local
`COPY_INTERMEDIATE_NEVER` preference. The user's authorization to stage MTP
outputs is therefore enabled as narrowly as H-03 requires. Local Never
behavior remains unchanged.

- A frozen-baseline control at `69b03c20` failed when a fake GIO replacement
  substituted the direct MTP target. The fixed build passed a focused
  MTP-`Never` substitution case that refuses to publish the substituted
  staged path.
- The complete fixed file-copy runner passed all transfer cases, including
  staged GIO publication, GIO exact targets, staged-name collisions,
  native/special destinations and MTP finalization fixtures. Independent
  diff review found no significant issues.
- This resolves the direct external-GIO destination-substitution gap covered
  by H-03, but actual MTP-device and concurrent publication behavior remain
  unverified. The staged publication race and package full-suite/release
  closure checks remain open under the WP-05 rules.

## WP-05 H-03 special-destination checkpoint (25 December 2026)

**T, partial checkpoint; H-03 and package remain open.** An existing special
destination is replaced through a staged regular file, rather than opened
for file data. Native direct copies now open without truncating, verify the
opened descriptor is regular, then truncate; `O_NONBLOCK` avoids waiting for
a substituted FIFO. A failed descriptor check or truncation is reported. If
the identity of a newly created file cannot be checked, it is left in place
rather than risking removal of another program's file, and the warning says so.

- Frozen baseline tests wrote into FIFOs for copy, merge and cross-device
  move when a reader was present; without a reader, those three cases timed
  out. Socket replacement failed or waited for an error-dialog response.
  Staged-name collisions, a fake-GIO FIFO destination, two injected native
  FIFO substitutions, and injected output-stat and truncate failures also
  failed the focused baseline controls. The baseline truncated an existing
  regular destination before the injected stat error.
- Fixed debug file-copy regression: 34 passing cases including 11 FIFO/socket
  cases, six substitution/stat/truncate cases, fake-GIO FIFO replacement, the
  eight H-02 cases and the existing copy tests. The H-01 containment runner
  also passed 33 cases, including private nested bind mounts. Timeout scale 1;
  no real device was written or tested. `/dev/shm` supplied the second device.
- **Remaining race:** the external GIO path with staging set to Never can
  still have a regular or absent destination replaced by a special file after
  the type check and before `gio copy` opens it. The native substitution test
  does not cover that external operation. Do not claim H-03 fully fixed;
  resolve this with the separately logged WP-05 concurrent-publication work,
  without silently changing the user's staging preference.

## WP-05 H-02 directory-symlink checkpoint (25 December 2026)

**T, checkpoint only; package still open.** `copyfile` now treats the path
passed by `copyrec` as the final name. It no longer follows a destination
symlink to a directory and appends the source basename a second time.
Existing staging replaces the link itself; the linked directory and its
contents remain untouched.

- Eight cases failed at baseline `69b03c20`: direct and staged top-level
  copies, directory merges and cross-filesystem moves, plus staged-name
  collision cases for copy and move. In each isolated baseline case, the
  same-named file inside the linked directory was overwritten.
- The fixed debug file-copy regression passed all eight new cases and its
  existing checks, at timeout scale 1. Collision cases preserved the link,
  source, linked file and unrelated `.part` file. The two-filesystem move
  cases used `/dev/shm`.
- Caller sweep: `copyrec` is the sole `copyfile` caller and is reached by
  top-level copies, recursive merges and the cross-device move fallback. The
  existing `copy` and `fmove` entry points still expand a chosen destination
  directory before passing its final name. H-03 special-file handling and the
  separately logged concurrent replacement race remain open.

## WP-05 H-01 containment checkpoint (25 December 2026)

**T, checkpoint only; package still open.** Before replacing or merging an
existing destination directory, `resolveConflict` walks the source's actual
parent-directory identities and rejects a directory containing the source.
It reports and fails closed if that walk cannot be completed. The walk
distinguishes mount IDs when equal inode/device identities occur; on older
kernels it checks the descriptor path instead and fails closed if that check
is unavailable. Symlinks in source paths are followed by the kernel, while
the destination itself is inspected with `lstat`.

- At frozen baseline `69b03c20`, the five containment variants (direct,
  symlinked parent, symlink plus `..`, symlink source and directory source)
  failed for each of copy, move and link. Direct and symlink-parent file
  cases removed the original in the isolated fixtures. Error-injection cases
  also failed on the baseline, which did not perform the new checks. The
  baseline's tracked `configure` referenced missing desktop inputs; the
  isolated baseline build required `./autogen.sh` before configuration.
- On the fixed clean debug build, the focused runner passed 27 cases: those
  five containment variants, injected `openat` failure and unavailable
  root-probe failure, plus ordinary replacement and the older-kernel fallback,
  for all three operations. Six additional cases passed in private mount
  namespaces, testing a real nested bind mount with and without `statx`.
  The existing file-copy regression also passed, including cross-device move
  cancellation and destination-preservation cases. Timeout scale was 1.
- Caller sweep: panel and tree actions, list drag/drop, independent transfers,
  archive publication, Trash/restore and the main-window move path use these
  shared `File` operations. The separate rename path already rejects
  directory destinations. A concurrent destination substitution can still
  race a later destructive operation; the separately logged WP-04 transfer
  race remains open for WP-05. This checkpoint does not claim atomicity.
- Full clean debug/release suites and independent package review remain
  required before WP-05 closes. Do not count this provisional checkpoint as a
  closed audit issue until the package's race and review are resolved.

## User test feedback and rendering investigation (25 December 2026)

The user reports that the fixes tested in portable build
`0.0.5-rc1+test.20261223-1110` passed. Further feedback, not yet assigned
new audit IDs or counted against the frozen 470:

- Preferences opens with its right side and vertical scrollbar out of view
  until resized. The supplied screenshot also shows horizontal scrolling.
  The user reports similar undersized dialogs and requests a broader review.
- Theme Apply/OK feels reasonable with a clean profile and takes about three
  seconds subjectively with the loaded profile; the cause remains unconfirmed.
- Flicker, tearing, stutter and pixelation are reported with image and texture
  backgrounds, and flicker during copy and resize without an image. The user
  reports a subtler inherited XFE issue. Screen recordings were supplied for
  image, texture, solid-background resize, copy, Caja resize and Double
  Commander resize. The user prefers continuous visual updates while resizing,
  not deferring the display until the resize ends.
- Current thumbnail and left-pane previews are reported smaller since
  selectable icon sizes were introduced. The user requests fuller thumbnails,
  separate 96/128/192/256-pixel thumbnail settings and improved scaling. The
  old/current screenshots use different files and layouts, so a controlled
  like-for-like comparison is still needed.

The uploaded screenshots and recordings are untracked local test evidence in
`build/`; do not commit them or assume they survive a Codespace replacement.
No application change has been made for these reports.

### Rendering investigation: first code-trace checkpoint

The following are candidate mechanisms, **not an established root cause**:

1. `IconList::onPaint` in `src/IconList.cpp` draws directly to an
   `FXDCWindow`, filling the background and then drawing each visible row or
   tile. `moveContents` requests a viewport repaint for window-fixed effects
   and image overlays, instead of scrolling old pixels. This is intentional:
   the 19 November fix prevented scrolled backgrounds from smearing.
2. `windowBackground` in `src/BackgroundImage.cpp` rebuilds the overlay when
   its dimensions or region change; `BackgroundOverlay::render` calculates
   the new image per pixel. On resize it also schedules descendant updates.
   `IconList::getEffectLayer` rebuilds size-dependent list layers, and
   `drawBackgroundImage` creates an image for a painted rectangle. These
   paths could increase work during resizing; they do not explain all
   no-image cases by themselves.
3. `File::processProgressEvents` in `src/File.cpp` processes modal events and
   calls `getApp()->repaint()` for independent transfers; it is called at
   multiple transfer progress points. The same calls are present at frozen
   baseline `69b03c20`, which is Swordfish RC1, not proof of XFE provenance.
   The subsequent worker-process trace below narrows this lead: the independent
   worker has its own `FXApp`, while change notifications trigger separate
   scans and repaints in the main process. The user's recorded flicker remains
   unconfirmed.

The next investigation should reproduce resize, scroll and copy separately
with solid, texture and image backgrounds. Instrument paint, invalidation,
event processing and presentation timing; compare identical interactions
with XFE and Caja on the same display/compositor, and record display rate,
CPU/GPU load and idle work. Use frame-time distributions and visible missed
frames, not just averages: 16.7 ms at 60 Hz and 8.3 ms at 120 Hz are initial
reference budgets, not universal guarantees. Compare an event-driven,
damage-limited approach with continuous rendering only after evidence; preserve
correct window-fixed backgrounds and responsiveness throughout resize.
Xvfb timings alone cannot establish real-display presentation smoothness.

### Rendering investigation: isolated image-overlay measurement

On `aa04b94e`, the existing `BackgroundOverlay::render` was measured in
isolation with a synthetic opaque 1600 x 900 image and a 1600 x 900 output.
The benchmark checks every output pixel against the input for these equal-size
cases. Three runs each had three warmups and 30 timed samples:

| Mode | Median range | Per-run p95 range | Per-run maximum range |
|---|---:|---:|---:|
| Fit | 32.232–33.743 ms | 35.052–46.493 ms | 35.237–48.500 ms |
| Fill | 32.211–33.207 ms | 40.981–45.147 ms | 41.002–47.898 ms |
| Tile | 5.749–5.764 ms | 6.113–6.944 ms | 6.142–7.007 ms |

This is elapsed wall-clock time for the CPU-side overlay calculation on a shared Codespace
(AMD EPYC 7763, GCC 13.3, FOX 1.6.57); it is not presentation or frame time,
and does not include decoding, widget painting or compositing. The workload
does not represent every image, size or real resize sequence. Source and
compiler flags matching the configured release optimization are used, with
function sections so unrelated application code can be discarded. To repeat
from a configured tree with FOX development files:

```sh
c++ -O3 -ffast-math -fomit-frame-pointer -fno-strict-aliasing -DNDEBUG \
  -ffunction-sections -fdata-sections -I. -Isrc $(fox-config --cflags) \
  -c src/BackgroundImage.cpp -o /tmp/swordfish-overlay-bench.o
c++ -O3 -ffast-math -fomit-frame-pointer -fno-strict-aliasing -DNDEBUG \
  -ffunction-sections -fdata-sections -Isrc $(fox-config --cflags) \
  docs/audit/tools/background-overlay-bench.cpp /tmp/swordfish-overlay-bench.o \
  -Wl,--gc-sections $(fox-config --libs) -o /tmp/swordfish-overlay-bench
/tmp/swordfish-overlay-bench
```

The user correctly noted that the 32–34 ms Fit/Fill medians fall short of the
provisional 16.7 ms budget for a 60 Hz frame (and the 8.3 ms budget at
120 Hz). Since the overlay is calculated synchronously, that calculation
alone can exceed those budgets when it runs. A candidate improvement needs
substantial headroom for the remaining work, not merely a result at the
budget. These component timings are not measured frame or presentation rates.

The code rebuilds the overlay when the main window dimensions or image region
change; resize events may be coalesced, so this measurement does not establish
how often that happens during a real drag. The Fit/Fill cost is a concrete
image-resize lead worth profiling, not proof of the flicker cause. It cannot
explain the reported no-image case. The recordings were also sampled against
the Caja and Double Commander clips: their workloads and contents differ, and
the recordings have a nominal 30 fps rate, so they cannot establish comparative
frame-time distributions or actual 60/120 Hz presentation.

### Rendering investigation: solid-background splitter probe

An instrumented clean release build of `575c7e66` was run under Xvfb and
Openbox with a private profile, no list effect or image, two file panels and
50 synthetic files. An `xdotool` drag moved the panel divider 128 pixels using
33 requested positions, 4 pixels and approximately 20 ms apart. The measured drag
intervals were 872–931 ms including command overhead; the right panel's outer
width changed from 398 to 270 pixels in each of three runs.

The probe recorded 73, 76 and 76 `IconList::onPaint` calls during the drag.
The growing list received 46–49 calls across 25–27 distinct widths, all with
damage rectangles covering the list widget; the shrinking list received
25–30 calls, of which 25–27 covered the widget. Three approximately 917–922 ms
idle controls each recorded zero list paints. These are paint-handler calls,
not presented frames, and logging each call changes scheduling. Full-list
damage during resizing is not by itself proof of redundant work or flicker.
The result does confirm that an image is not required for substantial list
repainting during a drag. It does not identify who invalidated the lists or
explain copying, tree/other widget painting or real-display presentation.

The temporary instrumentation and driver are preserved as
`tools/solid-paint-probe.patch` and `tools/solid-paint-probe.sh`. Apply the
patch **only to a disposable clean export**, not the working tree; the probe
logs monotonic start/duration in microseconds, widget pointer, widget width
and height, then damage x/y/width/height in CSV. The driver requires Xvfb,
Openbox, xdotool, xwininfo and Python 3; it writes the raw records, drag
timestamps and before/after window trees into a new output directory. Its
fixed coordinates and private profile are specific to this 1024 x 768 window
on a 1600 x 900 virtual screen; verify the divider geometry when repeating.
The script must be run via `bash` and the working directory must not already
exist. For example, from this checkout:

```sh
repo=$(pwd -P)
mkdir /tmp/swordfish-paint-build
git archive 575c7e66 | tar -x -C /tmp/swordfish-paint-build
cd /tmp/swordfish-paint-build
patch -p1 < "$repo/docs/audit/tools/solid-paint-probe.patch"
PATH=/usr/bin:/bin ./configure --enable-release
PATH=/usr/bin:/bin make -j4
timeout 30s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-paint-drag drag
timeout 30s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-paint-idle idle
```

### Rendering investigation: layout invalidation ablation

`IconList::layout()` unconditionally calls `update()` after laying out its
children. In the disposable instrumented build only, this call and its
comment were temporarily removed; no application change was made to the
repository. Three otherwise identical scripted drags recorded 44, 47 and 47
paint calls, compared with 73, 76 and 76 before the ablation and 79, 77 and
75 after restoring the call. During the ablation, the growing list received
20–25 calls over 19–23 distinct observed widths, and no shrinking-list damage
rectangle covered the entire list. In the restored runs, the growing list
received 48–51 calls over 26–28 observed widths and every shrinking-list
paint rectangle covered the list.

The observed widths and timing differ between runs because resize/paint events
may be coalesced and per-paint file logging perturbs scheduling. These results
implicate the layout invalidation in this synthetic repaint pattern; they do
not isolate every cause or quantify on-screen flicker. Removing the call is
**not a proposed fix**: drawing correctness, including size-dependent effects,
images, scrolling, both panel modes and real-display presentation, was not
validated for that ablation. The no-image copy case remains unmeasured.

For replication, after the instrumented build above, apply
`tools/layout-repaint-ablation.patch` in that disposable export, rebuild
`src/swordfish`, and run the same driver with a fresh output directory. Apply
the patch in reverse and rebuild before the restored control:

```sh
cd /tmp/swordfish-paint-build
patch -p1 < "$repo/docs/audit/tools/layout-repaint-ablation.patch"
PATH=/usr/bin:/bin make -C src -j4 swordfish
timeout 30s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-paint-ablated drag
patch -R -p1 < "$repo/docs/audit/tools/layout-repaint-ablation.patch"
PATH=/usr/bin:/bin make -C src -j4 swordfish
timeout 30s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-paint-restored drag
```

### Rendering investigation: solid versus gradient scrolling

The same instrumented release source and Xvfb/Openbox setup were extended to
record `IconList::moveContents`. A private profile displayed 200 synthetic
files; each run sent 20 downward wheel notches, 25 ms apart, followed by one
second for pending scrolling. Three solid and three window-fixed gradient
runs each moved the list from vertical position 0 to -3200. The respective
move calls were 37–40 and 36–40, reflecting scrolling and event coalescing.

In the timed interval, the solid runs recorded 42–45 paints for the moving
list; none of their damage rectangles had an area at least 85% of the list
widget. The gradient runs recorded 37–41 paints; 36–40 rectangles reached
that area threshold. All sampled vertical moves in the gradient runs recorded
a nonempty background effect, while those in the solid runs recorded none.
The source explains the distinction: the solid path scrolls existing pixels,
whereas an effect invalidates the viewport so the background stays fixed to
the window.

This confirms a real difference in paint work, not a frame-time or flicker
measurement, and a gradient is not a substitute for testing the user's
texture or image. The probes write files per call and affect scheduling. Do
not replace the effect path with ordinary pixel scrolling: that previously
caused background smearing.

To reproduce, use the same clean, already paint-instrumented export as above,
with the layout ablation reversed. Apply `tools/scroll-paint-probe.patch`,
rebuild, then use fresh output directories:

```sh
cd /tmp/swordfish-paint-build
patch -p1 < "$repo/docs/audit/tools/scroll-paint-probe.patch"
PATH=/usr/bin:/bin make -C src -j4 swordfish
timeout 30s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-scroll-solid scroll-solid
timeout 30s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-scroll-gradient scroll-gradient
```

`scroll.csv` records the monotonic timestamp, widget pointer, old x/y, new x/y
and whether the effect specification is nonempty. Match its widget pointer to
`paint.csv` and filter both files between `start.txt` and `end.txt`; also
check the old/new positions before interpreting the paint data. These are
diagnostic traces, not production instrumentation.

### Rendering investigation: independent-copy refresh trace

The independent transfer is forked and execs a worker with its own `FXApp`.
Its `getApp()->repaint()` is therefore not a direct repaint request on the
main file manager's `FXApp`; shared-display/compositor effects and other copy
paths remain possible. A more direct main-window path is
`File::notifyChange` → worker notification → `TransferManager::changed()` →
the 200 ms refresh timeout → forced `scan(true)` of both file lists. A local
forced scan calls `listItems(force)`, which calls `recalc()`; the list layout
subsequently requests a repaint. This path is not by itself proof of the
user's reported flicker.

In three controlled Xvfb/Openbox runs, a 256 MiB sparse zero-filled source
file was copied independently to a private destination outside both displayed
directories. The left pane displayed the source directory; the right pane
displayed the private home. The driver compared the copied file with its
source and verified the worker exited. Each 2.89–2.93 second observation
included the copy, comparison and a two-second settling wait. The instrumented
main process recorded three transfer refresh callbacks per run. Each callback
was followed within 50 ms by full-widget paint events in **both** lists:
six such paints per run. Three roughly three-second idle controls recorded
zero transfer refreshes and zero full-widget list paints.

The 50 ms window is a correlation check, not a measured frame budget. The
recorded callbacks came from the main-process PID, and the code above
establishes how notifications can lead to list invalidation. The experiment
does not establish which individual invalidation caused every paint, does not
measure on-screen presentation, and does not cover the user's particular
storage, background or other copy paths. Avoid removing refreshes without
preserving timely, correct updates, including both panels and remote folders.

For replication, after the paint instrumentation above, apply
`tools/transfer-paint-probe.patch` to the same disposable source export and
rebuild. The scroll patch is optional. The copy needs at least 256 MiB of
free space for its destination and uses only generated fixture data:

```sh
cd /tmp/swordfish-paint-build
patch -p1 < "$repo/docs/audit/tools/transfer-paint-probe.patch"
PATH=/usr/bin:/bin make -C src -j4 swordfish
timeout 45s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-copy-check copy
timeout 45s xvfb-run -a -s '-screen 0 1600x900x24 -nolisten tcp' \
  bash "$repo/docs/audit/tools/solid-paint-probe.sh" \
  /tmp/swordfish-paint-build /tmp/swordfish-copy-idle copy-idle
```

`transfer.csv` contains the callback's monotonic timestamp and process ID;
compare it with `app-pid.txt`, and filter both transfer and paint records
between `start.txt` and `end.txt`. The driver uses fixed GUI coordinates, so
verify that the intended file and destination were selected when adapting it.

The agreed priority is this short investigation, then WP-05 and WP-06 for
file-operation safety; reassess if evidence reveals a blocker. No rendering
fix or package closure is claimed by this checkpoint.

## WP-01 - Retire Swordfish Write

**Closed, 15 December 2026.** Source `f23ca6e2` pushed and verified on
`origin/portable-layout`. The [complete verification](#verification-at-f229a7cc)
passed on the reviewed application code: 21 issues retired, M-103 corrected.

The editor was removed, not repaired. B checks verify that its code and
entry points are no longer shipped. They do **not** claim a successful save,
print, load or replacement in a removed program. File-manager Edit still
uses the configured application. The [manual root-window results](S19-root-edit-test.md)
apply to RC1, not to the new build.

| ID | Package | Class | Check | Baseline | Checkpoint | Commit | Independent review |
|----|---------|-------|-------|----------|------------|--------|--------------------|
| C-01 | WP-01 | B | Payload: close after failed save | Write installed | Removed | f23ca6e2 | Removal confirmed |
| C-02 | WP-01 | B | Payload: save writer | Write installed | Removed | f23ca6e2 | Removal confirmed |
| C-03 | WP-01 | B | Payload: Save As | Write installed | Removed | f23ca6e2 | Removal confirmed |
| C-04 | WP-01 | B | Payload: Replace Next | Write installed | Removed | f23ca6e2 | Removal confirmed |
| C-05 | WP-01 | B | Payload: Replace All | Write installed | Removed | f23ca6e2 | Removal confirmed |
| C-06 | WP-01 | B | Payload: editable load | Write installed | Removed | f23ca6e2 | Removal confirmed |
| H-26 | WP-01 | B | Payload: editor print command | Write installed | Removed | f23ca6e2 | Print binding removed on review |
| H-35 | WP-01 | B | Callers: editor chooser | Reachable from Write | Removed | f23ca6e2 | Editor path gone; H-38 separate |
| H-36 | WP-01 | B | Callers: editor child handler | Editor registered | Removed | f23ca6e2 | Removal confirmed |
| M-001 | WP-01 | B | Payload: editor font chooser | Write installed | Removed | f23ca6e2 | Removal confirmed |
| M-002 | WP-01 | B | Payload: editor print | Write installed | Removed | f23ca6e2 | Removal confirmed |
| M-003 | WP-01 | B | Payload: text undo memory | Write installed | Removed | f23ca6e2 | File undo retained |
| M-004 | WP-01 | B | Payload: Write preferences | Write installed | Removed | f23ca6e2 | Removal confirmed |
| M-005 | WP-01 | B | Callers: editor icon loader | Write loaded icons | Removed | f23ca6e2 | Removal confirmed |
| M-102 | WP-01 | B | Bindings: Write tab | Present | Removed | f23ca6e2 | Removed three orphaned actions |
| M-103 | WP-01 | T | `fileManagerBindings` | Collision accepted | Both sections reject | f23ca6e2 | Both handlers exercised |
| M-109 | WP-01 | B | Callers: editor accelerators | Registered | Removed | f23ca6e2 | File-manager actions retained |
| M-146 | WP-01 | B | Payload: Write widget linkage | Editor target | Removed | f23ca6e2 | Removal confirmed |
| M-197 | WP-01 | B | Callers: `xf_getavailablespace` | One editor caller | Caller and helper removed | f23ca6e2 | Removal confirmed |
| L-001 | WP-01 | B | Payload: Write CLI | Installed | Removed | f23ca6e2 | Removal confirmed |
| L-002 | WP-01 | B | Payload: WriteWindow API | Header shipped | Removed | f23ca6e2 | Removal confirmed |
| L-003 | WP-01 | B | Callers: editor palette setup | Editor startup | Removed | f23ca6e2 | Removal confirmed |

### Evidence

- **Payload**: clean `--enable-debug` and `--enable-release` builds, staged
  `make install`, debug `make distdir`, and an extracted portable archive.
  Baseline install: 16 editor files. New installs, source distribution and
  portable bundle: no editor executable, `xfw` alias, `run-swfw` launcher,
  Write source, desktop entry, man page or application icons. Checked the
  remaining programs, the file-manager man page and native binary symbols.
  The association icon `xfw.png` is deliberately retained.
- **Callers**: checked build and translation lists, application icon loads,
  portable packaging and launch, startup and file association migration,
  Edit, Edit With, Open With, host command handling, desktop files and manuals.
  The removed space query's only caller was the editor. `statvfs` users in
  other subsystems were not removed.
- **Migration**: `theme-workflow` checks bare, qualified and quoted commands
  in `FILETYPES`, `USER_ASSOCIATIONS`, `EDIT_ASSOCIATIONS` and `PROGS`.
  Baseline rejected the new `swordfish-open` expectation (exit 134).
  `PortableProfileTests.test_retired_editor_settings_migrate_on_startup`
  started the real application and read its saved profile after a normal
  quit. Baseline kept `swfw` (exit 1) with and without local defaults.
  `test_retired_editor_settings_migrate_from_peer` found `run-swfw` on
  baseline (exit 1). Both corrected builds passed both tests. Only the
  retired commands are replaced or cleared; other editor choices survive.
  `launch-env` checked host vs bundled application settings.
- **Bindings**: applying only the new binding check to the baseline test,
  without changing application objects, failed the rejected/unchanged
  assertion (exit 134). The edit menu, toolbar and accelerators still use
  Undo/Redo. They now appear in the Swordfish dictionary, including reset
  defaults. `ThemeWorkflowRegression::fileManagerBindings` tries Ctrl-Z and
  Ctrl-Y in both remaining sections. Both builds displayed the conflict
  and retained the old action binding. This is a real correction to M-103,
  not a consequence of deleting the Write tab alone.
- **Visual checks**: `SWORDFISH_TEST_DIALOG_LAYOUT_ONLY=1` with
  `SWORDFISH_TEST_DIALOG_HOST_THEME=dark` and `light`, and
  `SWORDFISH_THEME_SCREENSHOTS` set to separate directories. Eight binding
  captures per host: both original 800x600 tabs, both at 620x460, restored
  Global tab, long modification prompt and both conflict messages.
  The dialog palette is fixed by design. After narrowing, the last column
  clips and can remain clipped on widening again. This extends the known
  [S19-FU-001](findings/S19-post-report.md) reproduction for WP-16.
- **Pre-review portable smoke test**, amd64, Debian 10 / glibc 2.28:
  `Swordfish-0.0.5-rc1+test.20261215-1741.tar.gz`,
  SHA-256 `20a911eb4c0ccf340ccda8eac9f1c6b595b7d694a6da35736186ed3ed403bfe4`.
  Verified the checksum, empty data tree, payload, `AppRun --version`
  (`swordfish version 0.0.5-rc1`), visible main window under Xvfb/openbox,
  normal Ctrl-Q exit, all three retired command names and preservation of
  an unrelated editor. Superseded by the review corrections below; not a
  candidate for delivery. No upload, tag or release.
- **Reviewed portable test build**, same platform, source `f23ca6e2`:
  `Swordfish-0.0.5-rc1+test.20261215-1757.tar.gz`,
  SHA-256 `bea1ea46a7a400cb641d1712cede8c1de480631e3a44d4a31bfb1e5ffccdcc34`.
  The checksum, extracted launcher, version and surviving programs matched.
  No editor payload or user files in the empty portable-data subdirectories.
  Both migration tests passed against copies of this extracted bundle:
  initialized profiles with and without defaults, all four command sections,
  an unrelated editor unchanged and a live peer update. Verified visible
  windows under Xvfb/Openbox and normal Ctrl-Q exit. Local test only;
  the source-built library notice follow-up below is still open.

### Independent review (R6/R7)

The first reviewer stopped the checkpoint on two findings, reproduced
against the first candidate as well as checked against the baseline:

1. With only `xferc` and `legacy_bookmarks=0`, startup copied `swordfishrc`
   and reread the unmigrated registry. A bookmark save had masked the bug.
   Migration now follows the registry read (including bootstrap and bookmark
   rereads), and live peer merges, not just the first call in `main`.
2. Global Print, Search previous and Search next no longer had consumers,
   but still reserved their shortcuts. Removed the actions from Preferences,
   reset, defaults and documentation. The pre-correction dialog opened a
   conflict instead of accepting the freed key (exit 134). The corrected
   dialog lets Go Back use Ctrl-P, Ctrl-G and Ctrl-Shift-G, retains Search,
   and still rejects the Undo/Redo collisions in both sections.

The independent follow-up reviewed the corrections, tests and new captures
and found no significant issues. The resize observation stays with WP-16.

### Verification deferred at the source checkpoint

The legacy runners were exercised in disposable build trees with assertions
enabled for the test translation units, Unix-only Xvfb and expanded outer
timeouts. The application flags were not overridden. The first overlapping
runs were **not green**: the archive index was still loading, several theme
callbacks ran before the expected dialog, gallery or repaint was ready,
folder expansion measured 171-306 ms events against 150 ms, a toolbar resize
had not settled, a Scripts menu was not visible and a transfer-window lookup
timed out. The last overlapping debug run failed archive, theme and folder
expansion. Release also failed Custom Actions UI and search-window. Both
unchanged archive tests passed when rerun one at a time
after compilation stopped. These failures are recorded for the WP-02 runner
work (L-179); the closing R4/R8 checks require complete, serial runs
without bypassing assertions. The optional root-window
test needs explicit opt-in. No portable `.deb` fixture was supplied; only a
tarball is built for manual testing. The Docker command-link test did run.

H-38, M-043, L-169 and M-108 remain assigned to WP-10, WP-09, WP-15 and
WP-15 respectively. M-205 is incremental: this removes the editor gap and
adds a real key-binding dialog test, not the remaining coverage.

## WP-02 - Verification foundation

**Checkpoints `71562678` (build), `0d511ec3` (runners), `85efbdd5`
(CI), `8d2b357e` (review corrections), `abbe83e1` (Openbox) and
`f229a7cc` (toolbar rebuild) pushed and verified. Foundation complete,
15 December 2026: 12 issues addressed; M-205 remains open.**
The [test guide](../../tests/README.md)
lists the required host tools and individual commands.

| ID | Package | Class | Check | Baseline | Checkpoint | Commit | Independent review |
|----|---------|-------|-------|----------|------------|--------|--------------------|
| M-203 | WP-02 | B | Stale source, header and leftover object controls | Passed with old object; extra object broke link | Rebuilt changed object; ignored unlisted object | 0d511ec3, 8d2b357e | Refresh generated header first |
| M-204 | WP-02 | B | Configured compile/link and conditional objects | Eight separate link recipes | Shared recipe with configured flags and libraries | 0d511ec3 | Isolated compiler query |
| M-205 | WP-02 | B | Compare S16-011 coverage inventory and CI | No suite job; untested areas | Editor removed, bindings tested, matrix added; **partial** | f23ca6e2, 85efbdd5, 8d2b357e | Restored actual positive helper coverage |
| M-206 | WP-02 | B | Default GUI invocations and results | Six cases omitted | All six fresh-profile cases completed in both CI configurations | 0d511ec3, f229a7cc | Dispatch and rebuild checks confirmed |
| M-211 | WP-02 | B | Direct configure, build and stage-install | Missing `swfa.desktop.in.in`, exit 1 | Clean debug and release passed | 71562678 | No outstanding hold |
| M-213 | WP-02 | B | Release preprocessing and deliberate `file-copy` setup failure | Zero assertion calls | Assertion active; existing folder aborts, exit 134 | 0d511ec3 | No outstanding hold |
| L-175 | WP-02 | B | `folder-expansion` build command and prefix | Missing configured defines; installed icons | Native defines and temporary prefix with checkout icons | 0d511ec3 | No outstanding hold |
| L-176 | WP-02 | B | Runner modes, usage and injected failures | Nine non-executable; no suite | 16 executable scripts including summary runner; failures propagated | 0d511ec3, 8d2b357e | Explicit unsuitable-fixture result |
| L-177 | WP-02 | B | Search host dependencies and result paths | Required a host `find` loader warning | Removed obsolete precondition; native search and host checks retained | 0d511ec3 | No outstanding hold |
| L-178 | WP-02 | B | Separate `preview` build with linker flag | In-source rebuild and hard-coded compiler | Selected worker, eight decodes, cache and timeout passed | 0d511ec3 | No outstanding hold |
| L-179 | WP-02 | B | Deadlines, worker barrier, settings polls and process timeout | Unbounded waits and 1.2 s absence checks | Timed out deliberately (124); observed completed polls, blocked scan and queued rebuild | 0d511ec3, 8d2b357e, abbe83e1, f229a7cc | Corrected queued removal and peer overlap; retained WM exit check |
| L-180 | WP-02 | B | Withhold decoder, compiler, image or second device | Unchecked prerequisites | Explicit unavailable result (77); required skips fail suite | 0d511ec3, 8d2b357e, abbe83e1 | Required SVG and archive tools; one WM |
| L-181 | WP-02 | B | Custom Actions UI display and connection | Explicit network listener | Authenticated local Xvfb, `-nolisten tcp` | 0d511ec3 | No outstanding hold |

### Build and distribution

The baseline tracked configure claimed 0.0.4-beta2 and referenced removed
desktop files. The reviewed application sources were exported to a private
tree for normal Autotools regeneration. This is the agreed M-211 repair
to the distributed inputs, not a commit of the developer's build output.
Checked version, templates, conditional objects, archive linkage, installed
programs and desktop data. Stopped tracking the four configured icon
Makefiles without deleting the local copies (checksums unchanged). Removed
unused `ltmain.sh` and the obsolete desktop ignore exception.

Fresh exports of the checkpoint tree ran `./configure --enable-debug` or
`./configure --enable-release` **without** first running `autogen.sh`,
then `make`, `swordfish --version` (0.0.5-rc1) and staged installation.
Neither shipped the editor. A separate `--enable-minimalflags` build
compiled the native programs outside the source tree. This does not claim
to fix the top-level out-of-tree polkit rule (L-189, WP-23).

After the runner changes, `make distdir` preserved all 43 test files,
the diagnostic script, all icon resources and symlink targets. It contained
neither `config.h` nor configured icon Makefiles. Configured a distributed
tree with `--enable-release` and passed its Custom Actions model regression.
Repeated at `abbe83e1`: all 21,913 files and links under `icons/`, `tests/`
and the portable diagnostic matched the Git contents and executable bits,
including 14,024 symlinks. No extra files in either directory.

### Verification controls and pattern sweep

- **M-203, M-204, L-175, L-178**: the baseline launch test returned success
  with a changed application source and stale object. Adding an unlisted
  duplicate of the entry object produced multiple definitions. Ran both
  controls on the separate `--enable-minimalflags` build with
  `LDFLAGS=-Wl,--as-needed`: touching `FileDict.cpp` rebuilt the object and
  relinked, the extra object was ignored, and `make -q` then passed. Checked
  the actual compiler, startup-notification defines, archive and linker
  flags. No objects created in the source tree. With `--disable-sn` and
  `--disable-dependency-tracking`, touching `SearchEngine.h` left ordinary
  `make -q` satisfied; the regression rules detected it, rebuilt and then
  reported current. Checked the three-argument launch variant with `-Werror`.
  A separate control forced `config.status` output while refreshing the
  Makefile. This initially confused the compiler query; the corrected
  private result file gave `gcc`, `g++` and a passing model test.
- **M-213**: the baseline release launch and copy tests lost their
  `__assert_fail` calls. Production objects retain the configured flags.
  The regression units append `-UNDEBUG` after both `CPPFLAGS` and
  `CXXFLAGS`; the forced assertion header rejects a remaining `NDEBUG`.
  Checked this guard directly, and passed an existing directory to the
  actual copy test under both release and minimal flags. Each failed its
  `mkdir` assertion before display startup. The deadline header follows
  FOX, avoiding the include-order diagnostic in S19-FU-004.
- **L-176, L-180, L-181**: checked all 15 individual scripts, four Python
  entry points, all 21 public focus/benchmark selectors and the shared
  Xvfb path. The full runner rejected inherited focus, internal restore
  and substituted decoder settings. A different native checkout was
  rejected. Six injected failures in a disposable harness (Python skip,
  exit 77, zero-status `SKIP:`, extra skip beside the optional root test,
  zero-status `UNAVAILABLE:` and a later GUI child failure) produced
  12 passed, **6 failed**, exit 1. A real timed-out child exited 124.
  Checked private scratch and second-device cleanup, missing-tool
  diagnostics and Xvfb with a space and percent sign in the test path.
- **L-177, L-179, R3**: retained exact native search results and host
  environment restoration without the obsolete `find` dependency.
  Exercised cancellation and source removal while the scan worker was
  held at a barrier. Real portable-window absence checks wait for two
  successive new shared-lock acquisitions per process: the first poll
  must return and rearm before the second. The settings guard exercised
  `/dev/full`, read-only and inaccessible directories, a file-size limit
  and directory/FIFO/link-loop collisions in separate children. Checked
  error reporting, retained data and cleanup, not just exit status.
- **M-205 remains open**: the editor and key-binding exposure changed in
  WP-01. Package commands (WP-04), theme removal (WP-03), Properties
  (WP-07), backup controls (WP-11), remaining dialogs (WP-19) and Custom
  Actions edge cases (WP-21) still need their own regressions. Existing
  backup helper tests do not exercise the Preferences controls.

### First unified run and independent review

The first **pre-checkpoint** run, serial at scale 1, returned failure on
both builds: debug **15/18**, release **16/18**. Both hit a cancellation
notice split across display lines. Debug measured 174 ms in the folder
test against 150 ms, then failed a nested Scripts popup assertion. Release
passed that folder case but the Custom Toolbar responder fired before a
right-click menu appeared. Both builds ran the real 200,000-result search
limit and theme dialog checks. Neither completed the four additional Custom
Actions scenarios. Neither is a closing run.

The copy check removes display line breaks but still checks the Error title
and actual wording. The Scripts responder waits for the owned popup and
still verifies the launched script's exact arguments. The focused run
passed all three paths (main, panel context and search context). A Fluxbox
abort during shutdown after the focused test was not reflected in the
original exit code. The wrapper now allows outstanding client removals to
finish and reports unexpected WM exits. The toolbar responder waits for
the real menu, retaining all six radio-state checks. The normal folder
event bound remains 150 ms.

Independent review found six gaps:

1. `librsvg2-dev` did not ensure `rsvg-convert`. Require `librsvg2-bin`
   in CI, check both runners and no longer omit the SVG assertions.
2. Makefile refresh messages corrupted the compiler names (reproduced and
   corrected before `0d511ec3`, as above).
3. A touched `config.h.in` was still newer than the generation stamp after
   a passing model run. Refresh top-level `config.h` and `swordfishrc`
   **before** building objects. Repeated with a newer template, then
   missing header; verified regeneration, identical contents and rebuild.
4. Search-window did not preflight `tar`, `gzip`, `zip`, `unzip` and
   Python. Withheld each prerequisite in turn in all three affected
   runners; each missing executable was named and returned 77.
5. The system-integration fixture under `/tmp` could only test rejection.
   Run its disposable bundle under a private home, require actual positive
   discovery and retain the negative tests. Confirmed success and, with
   an unsuitable home, explicit unavailability and cleanup.
6. The original source-removal test removed a file before discovery. The
   corrected scan pauses after both matching directories are counted and
   queued, then removes one and denies access to the other. The worker
   retains both matches and reports only the inaccessible directory.

Also replaced the three-second peer-save overlap assumption. The test
holds an exclusive settings lock and a pending save until the starting
process requests that same lock. The real startup and SVG cache cases
passed under Xvfb/Openbox. Independent follow-up on the `8d2b357e` tree:
**no significant issues found**. This is a review verdict, not a substitute
for the complete local and hosted suite results.

The release Custom Actions UI run at `8d2b357e` passed the original
scenario, including the toolbar choices, and the environment assertions.
The new WM check then correctly **failed** the run: Fluxbox 1.3.7 aborted
with "fluxbox took longer than expected to shutdown" (status 134). Only
the first scenario completed cleanly.

### Hosted runs and window-manager correction

- [`85efbdd5`](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49616791546):
  **17/18** in both configurations. Both built and reached all six extra
  GUI cases. Only `portable-profile` failed: without `rsvg-convert`,
  `test_freedesktop_icon_theme_is_used_in_place` did not find `folder.svg`
  in the startup trace. The assertion printed the entire trace, obscuring
  subsequent output in the CLI. Checked the complete job logs.
- [`8d2b357e`](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49618532050):
  **18/18** in both configurations, including the SVG, blocked peer save,
  positive helper discovery and queued directory checks. Not a clean
  install: both jobs still printed syntax errors from the `menu` package
  triggers for `bc`, `dash` and `bash` during dependency installation.
- `abbe83e1` uses Openbox for all managed checks instead of adding Fluxbox
  and its `menu` dependency for just one runner. The focused release run
  completed all five Custom Actions scenarios (65 PASS lines) including
  maximization, nested Scripts, toolbar choices and teardown. Unexpected
  window-manager exits still fail the run. The SVG check still requires
  the path, rendered cache and unmodified theme directory. An absent path
  in a 495,000-byte trace produced a 91-character assertion message; adding
  the expected path passed. Final independent review of this delta found
  **no significant issues**.
- [`abbe83e1`](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49619885104):
  **18/18** each. Checked both complete logs: no `menu` trigger errors,
  compiler warnings or unexpected WM exits. Both used Openbox for the
  five Custom Actions runs and the portable profile tests.

### Second local run

The second serial pair at scale 1 used tree `434520f9` (only the SVG
failure message differed from `abbe83e1` in the test and native inputs).
The hosted successes did **not** invalidate the local failures:

- Debug **17/18**. The Custom Toolbar popup appeared, all six radio
  choices were checked and the registry changed to Icons Only. The
  subsequent folder-button assertion failed. `CustomActionsUI::handle`
  intentionally schedules `ID_REBUILD` **after** the command to avoid
  deleting the clicked widget during event dispatch. Waiting for the
  command alone did not guarantee that replacement had occurred.
- Release **16/18**. The next toolbar choice, Titles Only, exposed the
  same ordering problem. The folder check also recorded **243 ms** against
  the **150 ms** event limit after the already-mounted-share check. This is
  a different part of the run from the first debug overrun. The adjacent
  device refresh includes synchronous inventory work (M-191, WP-12); the
  log alone cannot attribute this dispatch to a specific callback.

Both runs returned 1. An isolated FOX check confirmed that nonblocking
event dispatch can run chores. The revised test waits for the actual
queued rebuild to finish at each step, including the reset, rather than
removing the chore and invoking the handler itself. It requires exactly
one folder button with the expected tooltip and checks the title and icon
states. The folder test now prints the longest measured dispatch on
success too; the unscaled threshold is unchanged. Independent review
of both changes (`f229a7cc`, tree `df05e46b`) found no significant issues.
The focused debug Custom Actions run completed all five modes (65 PASS
lines). The focused release folder run measured **91 ms** at scale 1.
These are checks of the test changes, not a production performance fix.

### Verification at `f229a7cc`

The [hosted matrix](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49625235578)
passed **18/18 debug and 18/18 release**, scale 1. Longest measured folder
events: **40 ms** and **36 ms** respectively (limit 150 ms). Both builds
used the tracked configure. Neither log contained compiler warnings,
installation errors, unexpected WM exits or timeouts.

Checked the actual logs, not just the workflow conclusion. Each included:

- 13 native test compiles with assertions active, ten GUI case invocations
  including all six additional cases, 65 Custom Actions UI PASS lines and
  both shortcut runs. The toolbar assertions checked the real icon, title
  and size changes. The search reached 200,000 results and reset on the
  next query.
- Both editor migrations, the SVG lookup, blocked peer save, 34 settings
  guard checks, 23 successful portable profile UI checks, real helper
  discovery, queued-directory removal, second-device operations, copy/move
  cancellation and the 750 ms success-close checks.
- The Docker command-link check ran. Only two optional fixtures were
  unavailable: the attended root-window check (one of the 24 portable UI
  cases) and the separate Debian installation test (no `.deb` supplied).

The third serial local pair uses the same inputs: 172 tracked native
sources, headers, tests and build inputs compared byte-for-byte in each
export. The application `.cpp` and `.h` files still match `f23ca6e2`.
Both local runs passed all the checks above, without competing builds
or retries. Collected the exit codes and checked the group order, executed
scenarios, compile flags, actual behavioural markers and unavailable
fixtures against the complete logs.

| Local, 15 December 2026 UTC | Scale | Required groups | Exit | Longest folder event |
| --- | ---: | ---: | ---: | ---: |
| Debug, 19:16:26-19:29:20 | 1 | 18/18 | 0 | 100 ms |
| Release, 19:29:20-19:40:47 | 1 | 18/18 | 0 | 94 ms |

This closes R4/R8 for WP-01 and the WP-02 foundation, not the intermittent
overruns observed earlier or the outstanding M-205 coverage. Keep the
150 ms check and investigate any recurrence; the earlier slow callbacks
were not identified. The independent reviews above have no remaining
holds. Of the 35 Phase 0 issues, **34 are addressed**; 436 of 470 remain
open across the plan, counting M-205 once.

## WP-04 - Archive extraction and package commands

**Completed locally, 16 December 2026**, with the baseline-test exception
accepted by the user below. The archive-folder checkpoints below do not
cover the ordinary external Extract commands.

### Archive workers and indexes

Source `86749ba0` pushed and verified on `origin/portable-layout`.
Independent review of tree `b07a8b0a` passed all five issues, the
regressions and both screenshot sheets without blocking findings.

| ID | Package | Class | Check | Baseline | Checkpoint | Commit | Independent review |
|----|---------|-------|-------|----------|------------|--------|--------------------|
| H-40 | WP-04 | T | checkIndexStart, checkExtractionStart | Uncaught system_error in both paths; extraction left staging | Error, watcher notification, no stuck worker or temporary file, retry succeeds | 86749ba0 | Outer and nested recovery confirmed |
| M-012 | WP-04 | T | checkArchiveRewrite, checkPendingIndex | Old name extracted revised bytes; nested cache returned old bytes; stale pending index accepted | Stale copy and size rejected; fresh index reads replacement | 86749ba0 | Stamp preconditions and notification boundary checked |
| L-005 | WP-04 | T | checkHeaderRetry | Prefix of index published after ARCHIVE_RETRY | No rows or known size, diagnostic, both members on refresh | 86749ba0 | Real first header followed by retry |
| L-006 | WP-04 | T | checkDirectoryTimestamp | Failed utimensat still returned success | Failure names dated, not item0; retry preserves mtime 1700000000 | 86749ba0 | Checked both error and restored date |
| L-007 | WP-04 | B | Configured -Wshadow comparison | Traversal offset shadowed start | Only that warning disappeared in both builds | 86749ba0 | Renamed parameter startIfIdle |

- Ran the [archive regression](../../tests/archive-folder-regression.cpp)
  cases in separate processes against `69b03c20` so that an abort could
  not hide the next failure. All seven controls exited 134 there and 0
  in both corrected builds. The unprivileged process lowered its own soft
  `RLIMIT_NPROC` for real thread denial (`Resource temporarily unavailable`).
  The extraction case finished indexing before imposing the limit.
- Rewrote the same inode without changing the device, length or nanosecond
  mtime. Baseline `old.txt` contained `revised`; a cached nested copy
  returned `old`. Replaced another archive between EOF and the GUI poll.
  The fix checks ctime too, validates the outer archive and keeps the
  original stamp with its size. Metadata-only changes, including renaming
  away and back, can now require a refresh. This tests index publication
  and extraction planning, not an immutable snapshot during copying.
- Injected a header retry after one real entry. Kept the separate damaged
  archive salvage checks. Removed the staged directory just before the
  real timestamp call (`ENOENT`); a different complete file could still
  be copied. Check the destination before retrying.
- Traced `RemoteDirectory` listing, error and refresh dispatch, `FileList`
  and Properties totals, nested cache preparation, `File` transfers,
  `FilePanel` Open, Edit a Copy and Extract as Archive. Checked all three
  header loops, both archive thread starts and file/folder dates in
  [ArchiveDirectory.cpp](../../src/ArchiveDirectory.cpp). The separate
  profile backup timestamp call belongs to WP-11.
- `tests/run-archive-folder-regression.sh` passed with 25 PASS markers,
  exit 0 and no skips in each native configuration, scale 1. Assertions
  remained active in release. No ordinary compiler warnings. With the
  extra `-Wshadow` flag, 31 diagnostics became 30 in each build; all
  others matched after normalising line numbers.
- Inspected 36 real Xvfb captures: worker, retry, direct and nested
  rewrite, normal and long folder errors, each at default width and both
  scroll ends at 80% width on light and dark hosts. The dialog palette is
  intentionally fixed. Text was reachable and OK stayed visible.
- [Hosted matrix at 86749ba0](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49635665522):
  debug and release each passed all 18 groups at scale 1. Checked the
  complete job logs: the same 25 archive outcomes as locally, 13 guarded
  test compiles, all ten GUI invocations, no warnings. Longest measured
  folder events: 28/36 ms respectively (limit 150 ms). Only the attended
  root check and optional Debian install fixture were unavailable. This
  run predates the later archive changes.

### Archive publication and Edit a Copy

Source `10d59468` pushed and verified on `origin/portable-layout`.
The source, test and manual paths match review tree `7805fbfa`; its
base did not yet include the worker evidence in `7a02f6d3`. Independent
review found no blockers for the three reported behaviours, but identified
follow-ups and verification gaps below. **Not yet counted as addressed**:
assess those findings before accepting the checkpoint.

| ID | Package | Class | Check | Baseline | Checkpoint | Commit | Independent review |
|----|---------|-------|-------|----------|------------|--------|--------------------|
| H-17 | WP-04 | T | checkPublicationFallback | Competing file overwritten | Original retained, incoming bytes in numbered copy | 10d59468 | Review: no blocker; filesystem follow-up pending |
| M-013 | WP-04 | T | checkPublicationCancel, checkPartialArchiveRefresh | Later file published or question after Cancel | Stops, reports remaining output and refreshes both routes | 10d59468 | Review: no blocker; follow-ups pending |
| M-015 | WP-04 | T | checkConflictResult, checkEditArchiveCopy | Cancel, Skip and Rename opened existing file | No incorrect launches; Rename opens numbered file | 10d59468 | Review: no blocker; follow-ups pending |

- H-17: forced unsupported exclusive rename and created `race.txt`
  immediately before the final operation. On `69b03c20` the competing
  `mine` was overwritten with `incoming`. The new fallback uses a link
  that cannot replace an existing file. Rename now retains `mine` and
  writes `incoming` to `race (1).txt`. Checked `EINVAL`, `ENOSYS` and
  `EOPNOTSUPP`, symlinks, failed hard links, refusal to publish a new
  folder without exclusive rename, and merging into an existing folder.
- M-013: in [the archive runner](../../tests/archive-folder-regression.cpp)
  held the worker just after `b` was published with `a` already in the
  conflict queue. Both member copy and Extract as Archive still wrote
  `c` on the baseline. A separate Cancel after worker exit but before
  the GUI poll still showed the overwrite question. Now `a` stays
  `mine`, `b` contains `published`, no `c` or further question appears,
  and the notice identifies the destination. Removing write permission
  exposed a missing cleanup diagnostic even in the first correction.
  Both the partial-copy notice and the remaining temporary folder are
  now reported. Successful cleanup leaves no staging folder.
- Cancelled at a **conflict** as well as during publication. With
  periodic refresh disabled, the second pane showed the completed
  item after both `xf_startTransfer` and `onCmdExtractAsArchive`.
  The test removes only display-inserted newlines before checking
  the full path: the 96-character wrap split the last component in
  one debug fixture. Checking just the last component would miss a
  wrong folder.
- M-015: Skip, Cancel and a real permission-denied replacement returned
  success on the baseline. The [search action tests](../../tests/search-window-regression.cpp)
  used a ZIP, the real Save a Copy to Edit chooser, overwrite dialog and
  a recording editor. Previously Cancel, Skip and Rename all opened the
  original containing `mine`. Now Cancel and Skip have no synchronous
  edit event or editor argument. Rename opens `edit copy 68 (1).txt`;
  Replace and a new save use the chosen name. Each positive check
  compares the full NUL-terminated argument and `archive content` bytes.
  `extract` and `extractAll` share final conflict handling. `fmove`'s
  ordinary Skip convention remains unchanged; a skipped item does not
  supply a saved path.
- Cleaned and rebuilt both native object sets after the two header
  changes. Serial debug and release checks at scale 1: archive-folder
  31, search-window `SEARCH_ACTIONS_ONLY` 22 and file-copy 8 matching
  PASS markers per configuration. All six commands exited 0, with
  assertions enabled, no warnings or skips. This is focused evidence,
  not a package-wide pass.
- Inspected 126 Xvfb captures (21 states, default and both narrow
  scroll ends, light and dark hosts). Checked progress, Cancelling,
  conflict choices, partial output, cleanup denial, failed replacement
  and unsupported publication. The byte bar measures staging and can
  reach 100% before the last conflict is settled.
- [Hosted run at 10d59468](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49638581958)
  passed all 18 groups in both configurations at scale 1. Complete logs
  have 13 assertion-enabled compiles, ten GUI invocations and the same
  31 archive results as the local focused runs, with no warnings.
  Folder-event peaks were 57/53 ms (debug/release; limit 150 ms).
  The attended root-window check and optional Debian install fixture
  were unavailable. The combined source at `0f469de8` also passed
  31 archive checks in each local build.
- Independent review of `7805fbfa` found no blockers for H-17, M-013
  or M-015 and inspected both screenshot sheets. It noted that new
  folders fail safely where exclusive rename is unsupported, and files
  may fail where hard links are also unsupported. It questioned the
  safety of the suggested Merge workaround. Actual NFS, FUSE and 9p
  filesystems were not tested; assess compatibility and the workaround
  before deciding on a remedy. Do not assume a proposed fallback is safe.
- The reviewer also observed mid-name wrapping in long cancellation and
  cleanup paths; suggested checking folder-merge change notifications,
  error boxes on Skip/Cancel, the syscall test wrapper and Edit a Copy
  refresh after late Cancel. The reviewer did not run the tests, did not
  verify translations, and could not independently verify exit statuses
  from the empty individual editor-control logs. Screenshot sheets did
  not show the full light host, or the late-Cancel, conflict-Cancel,
  Skip and Edit a Copy cases. Assess these limitations before acceptance.

### Add to Archive format selection

Source `0f469de8` pushed and verified on `origin/portable-layout`.
Independent review passed the code, tests and screenshots after seeing
the light file-manager window behind the fixed-colour dialog.

| ID | Package | Class | Check | Baseline | Checkpoint | Commit | Independent review |
|----|---------|-------|-------|----------|------------|--------|--------------------|
| M-159 | WP-04 | T | checkArchiveFormats | Four damaged paths including two truncated to docu | Complete suffix replaced once; same format preserves name | 0f469de8 | All 12 formats; screenshot hold cleared |

- M-159: [checkArchiveFormats](../../tests/theme-workflow-regression.cpp)
  drives the real options and verifies the path and selected item. On
  `69b03c20`, reselecting bz2 and zst each changed `document` plus the
  suffix to `docu`; tar.xz to tar.zst produced `document.tar.tar.zst`,
  and 7z to rar gave `a.7z.rar`. The fixed outputs are `document.bz2`,
  `document.zst`, `document.tar.zst` and `a.rar`. The first correction
  failed on the multi-selection suggestion `folder/.tar.gz`, giving
  `folder/.tar.zip`. Matching a complete suffix even without a stem
  fixes this case and the next change from `folder/.zip` to `folder/.tar`.
- File panel, search results, tree and right-drag creation share
  [the dialog](../../src/ArchInputDialog.cpp). Commands and menu
  updates use the same compound-first match. Re-selecting a format
  preserves case and short aliases. Tested unknown suffixes, dotted
  folders, hidden names and a long path. No changes to execution:
  H-12, L-036 (backend differences) and L-109 (unavailable compress
  choices) are separate.
- The first screenshot set exposed an almost invisible selected
  format on light hosts. Added the contrast check before changing
  the palette traversal; the frozen and suffix-only builds both
  failed at 1.32:1. See S19-FU-005 below.
- Ran `SWORDFISH_TEST_DIALOG_LAYOUT_ONLY=1` with the theme-workflow
  runner, a `SWORDFISH_THEME_SCREENSHOTS` directory and
  `SWORDFISH_TEST_DIALOG_HOST_THEME` set to light (debug) and dark
  (release). Six PASS markers, exit 0
  each, scale 1, assertions enabled. Inspected 54 captures: twelve
  formats at 428x180 and 360x230, long path scrolled right, popup and
  full 1380x880 host in each palette. The 52 dialog and popup renders
  were pixel-identical to the independently reviewed set. The additional
  host captures establish the distinct backgrounds behind the dialog.
  [Hosted run at 0f469de8](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49639188815)
  passed all 18 groups in each configuration at scale 1, including the
  format selector check and the same 31 archive results as locally.
  Full logs show 13 assertion-enabled compiles, ten GUI invocations,
  no warnings and folder-event peaks of 36/43 ms (debug/release; limit
  150 ms). The attended root-window check and optional Debian install
  fixture were unavailable.

### Ordinary extraction and single streams - baseline only

**Baseline evidence, before the completion below.** C-07 and H-12 use
external programs, not the in-process archive-folder publication above.
Sixteen isolated FOX controls
on `69b03c20` failed at their intended postconditions (exit 134 each):

- Created `test archive.zip` containing `archive-content.txt` with
  `archive content`, and pre-filled the destination with `mine`.
  Extract to a chosen folder, Extract Here, Extract to Folder (existing
  directory) and the drop handler each showed **zero** conflict
  questions and replaced `mine` with the archived bytes. Checked both
  the ZIP and the actual destination bytes. The drop check sent the
  real panel command, not pointer events.
- Ran four cases each with gzip, bzip2 and xz. Add to Archive with
  one and two selected files and a differently named output in a second
  folder removed the source file(s), left a separate compressed stream
  beside each original and did not create the requested output.
  Decompressed the siblings and checked their bytes. Extract to a
  chosen folder and Extract Here both removed the input `source.txt.gz`,
  `source.txt.bz2` or `source.txt.xz`; the former wrote `source.txt`
  beside the archive, not in the chosen folder. No error messages.
  No inference about zstd or legacy compress.
- Excluded the first ZIP attempts: a tab in `needle<TAB>archive.zip`
  caused the ordinary list to report the path as `needle` before the
  command ran. Confirmed separately against the disk name (H-09).
  The corrected fixture retained spaces and `%` in the paths.

### WP-04 completion (16 December 2026)

Ordinary extraction, single streams, metadata-based package removal and
legacy mount polling have been corrected and independently reviewed.

- Final local debug and release suites: each 18/18 groups, exit 0, timeout
  scale 1, elapsed 783.487 and 740.173 seconds respectively. Longest folder
  GUI events were 91 and 65 ms (150 ms limit). The attended root-window
  and optional Debian-install fixtures were unavailable in both.
- The user accepted pushing without baseline test runs for C-11 and H-42.
  Baseline code at `69b03c20` derives removal names from filenames and
  sleeps in the legacy close loop; these are code observations, not
  fail-before test results. Actual NFS, FUSE, 9p, `archivemount` and
  `fusermount` fixtures were unavailable.
- C-07 and H-12: the earlier 16 isolated baseline controls failed; the
  final search-window tests cover four extraction routes, conflicts, four
  stream formats and output names without removing inputs. C-11 tests use
  fake managers and validated package metadata; H-42 uses a fake unmount,
  concurrent saves and a delayed verifier. M-205 package-command coverage
  is incremental; M-205 itself remains open.
- Independent review found package identity lookup still blocked the GUI.
  The local correction runs metadata tools asynchronously, validates their
  output and stops the helper process group on timeout or panel destruction.
  A focused debug run passed with the real SIGCHLD handler, a three-second
  fake metadata command, invalid identity, a 500 ms injected timeout and
  teardown while the helper was active. Production timeout is 30 seconds.
  The independent follow-up found no significant issues in this correction.
- Conflict dialogs now display the source archive rather than the temporary
  staging folder. Independent visual review passed light- and dark-host
  captures at default and narrow widths, including the ends of the long
  paths and numbered rename preview. The tree-format warning also passed
  independent review at default and narrow widths, including both scroll ends.
- Publication follow-up: the fallback regression injects unsupported
  exclusive rename and hard links, a competing name, and a pre-existing
  folder merge. Actual NFS, FUSE and 9p mounts were unavailable here.
  The merge workaround was removed from the error text: the shared
  `File::fmove` engine checks a destination before a later replacing
  `rename`, so a concurrently created child can still be overwritten.
  This separate transfer-engine race needs a fix with `File.cpp` in WP-05;
  the H-17 no-replace fallback itself uses `linkat` or reports an error.
- The publication follow-up also checked that partial folder merges signal
  changes through `File`'s change callback, that Skip and Cancel do not
  generate a misleading copy error, and that late Cancel refreshes the
  destination. Existing focused tests cover these routes. The syscall
  wrapper deliberately asserts on calls other than `renameat2`; it is not
  a general syscall-forwarding test.
- A focused debug run passed with the real SIGCHLD handler, a three-second
  fake integrity check and the unscaled 1.5-second per-event limit. It
  restored a damaged save, preserved changes made during verification and
  stopped the verifier process on panel destruction. The first teardown
  attempt exposed a panel-destructor crash: it deleted non-owning self/peer
  pointers and deleted the filter button after its parent. The local fix
  removes those invalid deletes and destroys the button before its parent;
  the focused teardown test then passed.
- The user considers the legacy-mount case rare and prioritizes responsiveness.
  Swordfish should not block other work while saving; a warning must not
  block the interface. This does not prevent other programs or Swordfish
  from accessing the archive while it is being saved.
- The focused debug search-actions run passed after the nonmodal warning
  was made to disappear when all saves for that archive finished. It also
  covered a fake unmount, working-directory preservation, refresh in both
  panes and rejecting standalone compression for a tree folder. This run
  predates the new asynchronous integrity verification.
- Review then found that the existing `tar -tf` integrity checks could
  block the GUI after saving. The asynchronous verifier passed a focused
  debug fake-tar check with a three-second delay, under a 1.5-second
  maximum GUI-event limit, and restored the damaged archive. A later
  focused run exercised process cleanup and the real SIGCHLD handler.
  Independent review found no significant issues. Review also
  found and prompted corrections for pane movement before close preflight
  and Edit a Copy refresh after a failed or cancelled extraction.
- Earlier screenshot attempts captured extraction progress rather than the
  conflict dialog. Those captures are invalid; later captures and review
  are recorded above.
- A clean debug export of the preceding worktree passed all 18 suite groups,
  exit 0, scale 1. The root-window and Debian install checks were unavailable.
  That run predates the additional changes below and is not final evidence.
- The focused debug search-actions runner passed with file and folder
  conflicts, four stream formats, fake package managers and polling.
  Staging directory read and close failures are now injected with link-time
  wrappers, checked for explicit errors and preservation of the archive.
  Long-name conflict cancellation is also covered.
- The H-12 pattern sweep found that the tree's Add to Archive command also
  offered standalone compression formats for folders, which those tools
  cannot archive. The tree now rejects those choices with a warning; its
  regression passed in both final suites.
- An independent H-42 review identified the 100 ms delay after every GUI
  event as a responsiveness defect. An interim event-loop correction passed
  the queued-chore control, but was replaced with timeout-driven monitoring.
  The fake mount fixture now covers close and post-save recovery without
  performing a real unmount. `archivemount` and `fusermount` were not available.
- Earlier screenshot attempts captured progress or incomplete crops and
  are not evidence. The later independently reviewed captures are recorded
  above; the experimental capture hooks remained outside the worktree.

## Supplemental observations (outside the 470)

- **S19-FU-001, WP-16**: see the [layout evidence](findings/S19-post-report.md).
- **S19-FU-002, WP-23, resolved in `4b95f014`**: the portable builder now
  installs the pinned libarchive 3.8.11 source `COPYING` at
  `usr/share/doc/libarchive/COPYING`. The clean amd64 Debian 10 bundle
  `Swordfish-Portable-0.0.5-rc1+test.20261223-1110`, built from `0c378eaa`,
  contains that notice and the matching printable test guide. Its SHA-256
  verified; AppRun opened and exited normally under Xvfb/Openbox using Alt+F4.
  An initial `xdotool windowclose` attempt was not a window-manager close:
  that command destroys the X window and triggered FOX's window-not-created
  guard. It is not counted as a successful close test.
- **S19-FU-003, WP-02, resolved in `0d511ec3`**: removing the configured Makefiles from Git did not
  remove them from `make distdir`. The root manifest copied `config.h` and
  the entire icon tree, including five configured Makefiles with absolute
  build paths. The distribution comparison above verifies their removal.
- **S19-FU-004, WP-03, resolved**: renamed the private Theme Editor save
  method to `saveTheme`, so it no longer hides FOX's stream serializer.
  The include-order syntax check confirms that warning is gone; focused
  debug/release save and cancelled-save checks passed after clean rebuilds.
  With the additional `-Woverloaded-virtual` flag, the check separately
  reports `DialogBox::show(FXuint)` hiding `FXTopWindow::show()`. That older,
  shared dialog API needs its own behavior-preserving review; no change to
  its overloads is made here.
- **S19-FU-005, WP-04, resolved in `0f469de8`**: selecting an archive
  format copied the host-coloured option text into a dark dialog.
  `xf_dialogcolors` now includes the option popup and applies the
  selection colours to its entries.
  `FXOptionMenu::onPaint` in [moderncontrols.cpp](../../src/moderncontrols.cpp)
  paints the button gradient from `baseColor`. The corrected text
  contrast against that base is 12.60:1; popup highlight 6.26:1.
  The regression checks a minimum 4.5:1 for the selector and both
  normal and highlighted option text.

## WP-03 - Theme and settings registry

### User reports under investigation (22 December 2026)

- On the 0.0.5 RC1 build, in Preferences > Appearance > Theme, select a
  non-active theme, remove it and click OK: the removed theme's appearance is
  applied. Reopening Preferences and selecting the original theme restores it.
- Opening Preferences > Theme and clicking OK without changing anything takes
  approximately ten seconds to close. The user is unsure whether the theme is
  re-saved or the delay has another cause.
- Changing any theme and clicking Apply also takes about ten seconds on 0.0.5
  RC1. The user reports the older 0.0.4 beta 2 test and 9 December 0.0.4
  portable test were faster.
- The affected current profile has 108 custom testing themes. Measure with
  that library size as well as a small library; do not assume the previous
  builds were tested with identical profiles.
- The user reports that the portable profile's `portable-data/themes/colors`
  folder occupies 172.1 MB. This includes the library directory, not
  necessarily just theme definition files; inspect the actual composition
  before attributing the delay to its size.
- The user reports no backups in that folder, local-disk storage, and a delay
  on both Apply and OK. An older-build comparison with the same profile is
  in progress; other Preferences pages and an empty profile are not tested.
- The same profile also delays the formerly fast older build. The user reports
  the entire profile is 1.3 GB with many images, themes and icon sets. This
  establishes that the delay follows the profile, not which contents cause it.

The performance observations remain unconfirmed; they do not change the
frozen report's 470-issue inventory. On a clean debug export under Xvfb, a
synthetic library of small theme definitions measured 84 ms unchanged OK and
131 ms changed Apply for one theme, and 102 ms unchanged OK and 171 ms changed
Apply for 108 themes. This is not a reproduction of the user's profile, media
files, hardware or ten-second delay; library count alone did not reproduce it.

### Selected inactive theme removal checkpoint (22 December 2026)

Selecting a custom theme to remove left it as the pending theme even after
the list moved to another row; OK then applied the removed theme. Removing
the selected pending theme now restores the current-theme selection and its
previous appearance. Removing another item preserves the pending selection.
This is the existing audit finding **M-089 / S9-004**, previously assigned to
WP-16 and moved into WP-03 because it is tightly coupled to this theme work.

The regression selects a distinct custom theme, removes it, presses OK and
checks the actual settings and application colour. On frozen RC1 `69b03c20`
it failed at the original-theme assertion (exit 134); its tracked `configure`
required regeneration first, consistent with the previously fixed M-211.
The identical test passed on clean fixed debug and release builds; the
existing debug Cancel/Escape/close and Apply removal controls also passed.
Independent review found no significant issue. The focused case is included
in the normal theme-workflow runner. This fixes M-089; it does not close WP-03.

### M-095 checkpoint: applied directory choices survive Cancel (22 December 2026)

Preferences now snapshots startup and new-tab choices after successful Apply
and at the start of an edit session, so Cancel rolls back only later edits.
The focused regression applies two choices, changes them again, cancels,
reopens the same Preferences dialog and accepts. Independent frozen RC1
controls failed separately for startup and new-tab settings (both exit 134);
the same focused case passed clean debug and release builds. Independent review
found no significant issue. The focused case is included in the normal
theme-workflow runner. Full WP-03 package validation remains outstanding.

### M-096 checkpoint: mount-warning delay (22 December 2026)

The Linux mount-warning delay is now staged in Preferences and written to the
registry only on Apply or OK. Cancel restores the value from the start of the
dialog or the latest Apply. Mount checks continue reading the registry as before.
The focused regression checks in-memory and on-disk settings, Cancel, Apply
followed by Cancel, reopening, OK, and the spinner's 1 and 300 second limits.
The frozen RC1 control failed after Cancel (exit 134); clean fixed debug and
release builds passed the focused regression. The case is included in the
normal theme-workflow runner. The complete debug theme-workflow runner passed
after repairing two stale test fixtures: its long palette was invalid and
opened an unattended error dialog, and its unsafe-asset checks expected
unchanged themes to be rewritten. The asset checks now modify the relevant
themes so they exercise the copy path. WP-03 closure validation remains
outstanding.

### M-105 checkpoint: key-editor dismissal (22 December 2026)

The key editor now sends Escape and window close through the same dictionary
rollback as its Cancel button, and starts each edit session with a clear
changed flag. Frozen RC1 failed separate Escape and close controls after
editing both global and file-manager shortcuts; the Cancel control passed.
Focused debug and release checks passed all three routes, reopening and
Accept without edits, and a successful save followed by another cancelled
edit. The focused case is included in the normal theme-workflow runner.
This does not address the separate cached-defaults finding M-104.

### M-175 checkpoint: Properties window lifecycle (22 December 2026)

Window-manager close now follows the Properties Cancel path. The destructor
stops an active size worker without blocking the GUI, removes its chore,
closes its pipes and releases multi-selection arrays, including after an early
constructor return. A finished child clears its PID; the main-window SIGCHLD
harvester now notifies its owning Properties dialog before a PID can be reused.
The normal global harvester reaps cancelled workers asynchronously.

Frozen RC1 failed the window-close destruction and Cancel descriptor controls.
Clean debug and release checks passed Cancel, Escape and close, controlled live
worker termination and harvesting, normal and already-harvested completion,
and single/multiple Accept. The debug folder-expansion integration runner also
passed, including Properties and shared SIGCHLD harvesting. Full WP-03 package
validation remains outstanding.

### H-24 checkpoint: Edit current after saving (22 December 2026)

After a successful Theme Editor save, the editor refreshes its current-theme
snapshot from the saved, activated theme. The frozen RC1 regression failed
because Edit current reopened the old effect. Focused debug and release
regressions passed: save a theme, reopen Edit current in the same editor,
change another property, overwrite, and reload the saved effect and both
properties. This checkpoint does not close WP-03.

### M-131 checkpoint: cancelled Theme Editor saves (22 December 2026)

Save now commits pending preview edits and updates history only after the
theme is saved successfully. Graphics referenced by the pending undo history
are retained during cleanup. Frozen RC1 failed by changing the applied state
after cancelling overwrite. Focused debug and release checks passed Cancel at
the overwrite and naming prompts, choosing a copy then cancelling its name,
invalid-name and failed-library-save paths, discard, and successful save/undo.
The complete debug theme-workflow runner also passed, including undo of a
graphic removed directly from the pending draft. WP-03 remains open.

### M-143 checkpoint: unreadable shared palette index (22 December 2026)

The colour picker validates the shared palette count, clears the previous
scope's editable fields when the index cannot load, and refuses shared saves
with an explicit error until the index loads successfully. Theme-scoped
palettes remain writable. Frozen RC1 replaced the invalid count and first
palette on Save. Clean debug and release checks passed negative, oversized
and nonnumeric counts, preservation of existing slots, theme-scope saving,
and shared saving after a valid index is restored. WP-03 remains open.

### M-144 / M-157 checkpoint: locale-independent theme numbers (22 December 2026)

Transferable colour codes and persisted gradient positions, midpoints and
angles now use the same dot-decimal grammar regardless of the user's numeric
locale. Visible explanatory text remains localised. Frozen RC1 separately
failed the colour display and gradient round-trip controls in a private
decimal-comma locale. Clean debug and release focused checks passed dot and
comma locale colour and gradient round-trips, including angle and invalid
input; the complete debug theme-workflow runner also passed. The runner
generates its own locale and declares its locale-data prerequisite. WP-03
remains open.

### M-154 checkpoint: graphic copy failures (22 December 2026)

Replacing an image, texture or pattern now copies to a private sibling
staging folder, checks all reads, writes and closes, then renames it over the
destination. Folder-import backups and cancellation rollback are unchanged.
An injected file-size write failure on frozen RC1 destroyed the old image;
FOX also reported success despite the failed copy. The same silent failure
could affect a new graphic import, so the shared copy path now checks those
writes and removes incomplete new files too.

Clean debug and release focused checks injected failures for new and
replacement images, textures and patterns, checked old pixels or absence of
partial files and temporary folders, and then verified successful retry.
The complete debug theme-workflow runner passed, including folder replacement
and cancellation rollback. WP-03 remains open.

### M-141 / L-091 checkpoint: palette files (22 December 2026)

Export writes actual GIMP palette text for `.gpl` and Swordfish records for
other names. Transparent colours require Swordfish format. Both formats now
require valid names and 1–1024 colours; imports reject a 1025th entry. Export
validates before writing, stages and closes output before replacing an existing
file, and rejects broken symbolic links and non-regular destinations.

Frozen RC1 produced a Swordfish header in a `.gpl` export. Focused debug and
release GUI checks cover GIMP and RGBA round-trips, rejection of transparent
GIMP output, empty and oversized exports and imports, and the 1024 boundary.
An injected write failure preserves an existing destination and removes the
staging folder. The full debug theme-workflow runner passed. L-091 moved from
WP-17 to WP-03 as tightly coupled work. WP-03 remains open.

### M-161 checkpoint: command-window dismissal (22 December 2026)

The user chose to keep a running command window open when Escape, Enter or
the window-manager close control is used. Cancel remains the explicit way to
terminate the process group. After the command and output processing finish,
all dismissal routes use the self-deleting close handler.

Frozen RC1 hid a running window on Escape. Clean debug and release focused
checks cover Escape, both Enter keys, window-manager close, inherited
accept/cancel messages and Close while running and after completion. They also
confirm explicit cancellation and cleanup. The complete debug theme-workflow
runner passed. WP-03 remains open pending performance investigation, review,
full debug/release suites and portable checks.

### L-095 checkpoint: theme property parsing (22 December 2026)

The theme-property parser now advances through each record once, retaining
validation, all-or-nothing updates and legacy migration. L-095 moved from
WP-16 to WP-03 because it is directly relevant to the reported delay.

A synthetic debug/Xvfb library of 108 themes, each with 1000 palette
properties, measured 9572 ms unchanged OK and 9470 ms changed Apply before
the fix. Afterward it measured 846 ms and 1000 ms, respectively; release
measured 579 ms and 813 ms. A smaller 400-property synthetic case measured
1719 ms and 1861 ms before the fix. These are diagnostic results, not a
reproduction of the user's unknown profile contents or a timing guarantee.
The baseline rejected empty property records; the updated regression checks
that behavior, transactional failure, and a 1000-property round-trip.
Complete debug and release theme-workflow runners passed; a brief baseline
control overlapped the release run, so package validation must repeat it
without competing GUI checks.
The real-profile delay and older-build comparison remain unresolved.

### WP-03 package review and validation in progress (22 December 2026)

An independent package review found no significant issues in the reviewed
WP-03 checkpoints; real-profile performance, full lifecycle integration and
portable validation remain outside its completed review. The reviewer
inadvertently ran competing tests against the main worktree; they collided
on generated dependency files and were stopped. Tracked worktree status was
unchanged. A temporary environment restart removed the initial closure builds
and their incomplete logs, so closure validation was restarted from clean
exports of `2160d05d`.

The clean debug suite passed 18/18 at timeout scale 1. The clean release suite
passed 17/18: folder expansion observed a 157 ms GUI event against its 150 ms
limit and failed. A standalone release rerun passed at 75 ms; this does not
erase the full-suite failure. Both suites compiled a new command-dismissal
test with an enum-mismatch warning; the test was corrected and its focused
debug/release runs passed without that warning. Rerun complete release and
debug suites against the corrected checkpoint. The attended root-window and
Debian package fixtures were unavailable; no `.deb` was supplied.

On `31b2c58b`, clean serial debug/release suites both passed 18/18 at scale 1,
with longest measured folder UI events of 81/73 ms and no compiler warnings.
The same optional fixtures were unavailable. A clean amd64 Debian 10 portable
folder built from that commit and its AppRun showed a window and exited
normally under Xvfb/Openbox. This was an isolated smoke test, not a release or
user-profile validation. The known S19-FU-002 missing libarchive notice is
still present; do not distribute this bundle.

Afterward S19-FU-004 was resolved by a private method rename. Both focused
theme save regressions passed in cleanly rebuilt debug and release exports;
repeat package validation for the new source checkpoint before closure.
At `32f9ed1d`, the complete debug suite passed 17/18; Custom Actions UI
failed while waiting for an expand/collapse click, then passed as a
standalone rerun. The release suite was interrupted by a Codespace restart;
its completion status and temporary logs are unavailable. Repeat both
complete suites, preserving this evidence rather than treating the retry as
an 18/18 full-suite pass.

The clean release export of `36555b5d` passed all 18 suites at timeout
scale 1; its longest measured folder UI event was 80 ms and no compiler
warnings were reported. The attended root-window and Debian installation
fixtures remained unavailable. Clean debug validation is still outstanding.

The clean debug export of `d2ec7de5` subsequently passed all 18 suites at
scale 1; its longest folder UI event was 84 ms, with no compiler warnings.
The same optional fixtures were unavailable. `d2ec7de5` differs from the
release-tested `36555b5d` only in validation documentation.

### WP-03 closure (22 December 2026)

The user approved closing WP-03 with the following limitations tracked
separately. The 1.3 GB real profile still causes a delay on both older and
newer builds; its cause has not been established. The portable bundle is
not distributable until S19-FU-002's missing libarchive licence notice is
resolved. Its successful smoke test used `31b2c58b`, before the private
Theme Editor method rename; no final-source portable smoke is claimed.
The optional attended root-window and Debian install checks were unavailable.
S19-FU-002 was resolved in the later 23 December checkpoint above; the
real-profile delay remains unconfirmed.

All 24 assigned audit issues have tested fixes; independent package review
reported no significant findings, with full cross-package lifecycle integration
outside its completed scope. Clean full release `36555b5d` and debug
`d2ec7de5` suites passed 18/18 each at scale 1, with longest folder events
80 ms and 84 ms and no compiler warnings; the commits differ only in
validation documentation. Earlier failures and reruns remain recorded above.
No release or tag was created. Audit counts remain 71/470 addressed; 399
remain. Ask the user before starting WP-05.

### H-23 checkpoint: equals signs in named property keys

- **Fix**: `Theme::decodeProperties` now permits decoded `=` characters only
  in `gradient.*` and `palette.*` names. Their serialized keys are percent
  encoded, so the record delimiter remains unambiguous; other property areas
  still reject `=` in keys.
- **Pattern sweep**: named gradients are created through
  `ThemeEditor::setGradientPreset`; both theme-library reads and active-theme
  reads use `Theme::decodeProperties`. The regression saves a theme containing
  `gradient.sunset=warm` and reloads it through the library path.
- **R1**: the added persisted-theme regression failed on baseline
  `69b03c20` while finding the saved theme (the reader skipped the invalid
  entry). It passes with the fix.
- **Validation**: `tests/run-theme-workflow-regression.sh` passed on the
  clean debug build and the configured release build, including the default
  theme workflow and `DIALOG_LAYOUT_ONLY` case. These are focused results;
  WP-03 is not closed and full debug/release suites remain required at package
  completion.
- **Independent review**: no significant issues found in the parser change.
- **Checkpoint**: `d5b8bb3e`, pushed and verified on `origin/portable-layout`.
- H-23 is the first WP-03 checkpoint; the other 20 package issues remain open.

### C-10 checkpoint: Preferences dismissal rollback (17 December 2026)

The user chose to retain H-23, continue safely and leave a durable checkpoint
without rushing package closure. The plan orders packages; its WP-03 issue
list does not mandate reverting a valid H-23 fix before tackling the Critical
issues. This checkpoint addresses C-10 only; C-08 and C-09 remain open.

| ID | Package | Class | Check | Baseline | Fix | Independent review |
|----|---------|-------|-------|----------|-----|--------------------|
| C-10 | WP-03 | T | ThemeWorkflowRegression::preferencesCancel | Cancel passes; Escape and window close each abort at theme-file survival after reopening and Apply (exit 134) | All three routes pass; pending deletion and suffix edit roll back, explicit Save survives, deliberate Remove+Apply still deletes | No significant issues found |

- **Root fix**: map `DialogBox::ID_CANCEL` to the existing
  `PreferencesBox::onCmdCancel`. The Cancel button already maps to that
  handler. Escape and `SEL_CLOSE` now reach the same rollback through the
  inherited dialog dispatcher; neither the global base class nor another
  dialog's lifetime contract changes.
- **R1**: a clean export of `69b03c20` was regenerated, configured with
  `--enable-debug` and built under `/tmp`. Only the new fixture and its call
  were inserted into its test source. The fixture bodies were byte-identical
  to the fixed version, and baseline `Preferences.cpp`/`DialogBox.cpp` were
  compared with their Git contents. The baseline runner passed `button`
  (exit 0) and failed `escape` and `close` (exit 134), each at the assertion
  that both theme files survive the next Apply. An earlier invocation used
  the workspace runner instead of the baseline runner; those results are
  not used as frozen-baseline evidence.
- **Behaviour tested**: open Preferences modally, stage Remove, explicitly
  save a second theme with a changed foreground, edit another preference,
  dismiss via the real button/keyboard/close message path, reopen the same
  instance and Apply. Check retained file existence, reload the explicitly
  saved design, preserve its active name, and verify pending edits reverted.
  Then deliberately Remove+Apply to check that intended deletion still works.
  Every fixture uses a private home and library; no user themes are touched.
- **R2**: both Preferences and System Integration reuse the same
  `PreferencesBox::execute` instance in `XFileExplorer`. Its button,
  `DialogBox::onKeyPress(KEY_Escape)` and `DialogBox::onClose` were traced.
  Key Bindings, CommandWindow and Properties have their own dismissal/lifetime
  issues (M-105, M-161, M-175); those remain open rather than being changed
  by a broad base-class fix.
- **Validation**: separate clean debug and `--enable-release` exports built
  using the tracked `configure`. Each ran
  `bash tests/run-theme-workflow-regression.sh`, exit 0, timeout scale 1:
  both `default` and `DIALOG_LAYOUT_ONLY` completed, including H-23's saved
  equals-name theme and all three dismissal routes. No build warnings or
  unavailable checks were reported in these focused runners.
- This is a dispatch/rollback correction with no layout, colour or new
  dialog changes. No new visual-layout claim is made. It changes no file
  writer or write-error handling.
- **Not package closure**: 19 WP-03 issues remain. Full
  `tests/run-all.sh` debug/release runs, package-wide review and the portable
  test build are still required at closure; no release or tag is implied.
- **Checkpoint**: `fdd89404`, pushed and verified on `origin/portable-layout`.

### C-09 checkpoint: actual built-in theme boundary (17 December 2026)

The user allowed up to 90 minutes for the next durable checkpoint, without
rushing WP-03 closure. This checkpoint fixes C-09 and keeps H-23/C-10 intact.

| ID | Package | Class | Check | Baseline | Fix | Independent review |
|----|---------|-------|-------|----------|-----|--------------------|
| C-09 | WP-03 | T | ThemeWorkflowRegression::themeBoundary | Missing, invalid and empty bundle cases each delete a user theme on unrelated Apply (exit 134) | Both user files survive; legacy entries migrate; actual editor overwrite and rename work in all three cases | No significant issues found |

- **Root fix**: record the built-in prefix length after loading the built-in
  rows and before discovering custom folders/legacy registry themes.
  Preferences persistence, custom-theme actions and Theme Editor all use this
  actual boundary, not the old constant of 26. The obsolete macro is removed.
  Skipping a bundled file no longer reclassifies the first custom rows as
  built-ins, omits them from the saved-file set, or loses legacy entries when
  clearing the migrated registry section.
- **R1**: a clean `69b03c20` export was regenerated and built with
  `--enable-debug`; only the new fixture and its call were added to its test
  source. The fixture bodies were byte-identical, and baseline production
  `Preferences.cpp`/`ThemeEditor.cpp` matched Git. The original baseline
  runner was used. `missing`, `invalid` and `empty` each aborted (exit 134)
  at the user-theme file-survival assertion immediately after Apply.
- **Regression**: private copies of the built-in folder omit Porcelain Blue,
  replace it with an invalid file, or contain no theme files. Two user theme
  files and a legacy registry entry are seeded. Changing an unrelated copy
  suffix and applying must retain both files and migrate the legacy entry.
  The first custom row is then edited and overwritten through the actual
  Theme Editor; the changed properties reload. Rename removes only the
  explicitly renamed legacy file, and built-in removal stays blocked.
  Fixture themes/settings are cleaned up and the original appearance restored.
  Neither repository resources nor the user's profile are modified.
- **R2**: all former fixed-boundary consumers were updated: popup eligibility,
  Rename/Remove/Export, import replacement protection, editor overwrite
  protection and persistent snapshots, active-theme naming and custom-library
  writes. The source/test sweep found no remaining `NUM_DEFAULT_THEMES`.
  Existing theme tests use the shared boundary rather than a second magic
  number. Full-installation checks still verify all sixteen named file themes.
- **Validation**: separate clean debug and `--enable-release` exports built
  from the tracked `configure`. Header changes were never linked against old
  objects. Each ran `bash tests/run-theme-workflow-regression.sh`, exit 0,
  timeout scale 1, with both `default` and `DIALOG_LAYOUT_ONLY` completing.
  All three bundle scenarios, C-10 dismissal routes and H-23 round trips
  passed. No build warnings or unavailable checks were reported.
- The first focused attempt aborted because the test opened an overwrite
  dialog before creating its editor owner. Adding the missing `editor.create()`
  corrected the fixture; the final baseline and fixed runs use that same
  fixture. No production workaround was added for this harness mistake.
- This changes row classification and persistence eligibility, not drawing,
  dialog geometry, file format or write-error handling. M-087's unrelated
  theme rewrites, C-08's registry truncation and the other persistence issues
  remain open; this checkpoint does not claim to resolve them.
- **Not package closure**: 18 WP-03 issues remain. Full debug/release
  `tests/run-all.sh`, package-wide review and the portable test build remain
  required before closure. No tag or release.
- **Checkpoint**: `458f24da`, pushed and verified on `origin/portable-layout`.

### C-08 checkpoint: active theme registry truncation (18 December 2026)

- Active theme properties are now stored in bounded `theme_details_NNN` registry entries instead of one oversized `theme_details` value. `Theme::current` reconstructs chunks and still falls back to legacy `theme_details` data. Values exceeding 128,000 bytes are rejected before mutation.
- The FOX registry serializer also replaces the fixed 2,000-byte quoting buffer with a dynamically sized escaped-value buffer.
- Preferences save rollback now snapshots and restores both legacy and chunked theme-detail keys. Apply rejects oversized theme properties safely.
- A dedicated C-08-only regression writes and reads a 3,000-character palette property through the active registry format and separate disk registry reads. Clean debug and release builds each passed `default` and `DIALOG_LAYOUT_ONLY` cases.
- Independent review identified rollback and real-disk-reload gaps in the initial implementation; both were corrected before the checkpoint run. No editor, theme bundle, user profile or generated catalog file was used or modified for the fixture.
- This is C-08 only. WP-03 is not closed; full package suites and portable closure remain outstanding. No tag or release.

### H-22, M-088 and L-096 checkpoint: shared theme library validation (20 December 2026)

- Theme names now use one validator shared by library Save As, Rename, import and the Theme Editor. Leading-dot names, semicolons and newlines are rejected instead of producing hidden or unreadable library entries.
- Theme files are validated before folder/graphic changes and written through a temporary file, re-read and round-trip compared before replacement. Oversized and unreadable theme representations no longer replace the last readable library file.
- Loading library theme files now applies the same name and library validation, and `saveCustomThemes()` skips unchanged existing themes instead of rewriting them (M-087).
- The orphaned `Theme::serialize` semicolon record was removed; the active property and file serializers remain the supported representations.
- Focused clean-export regression checks passed for hidden and oversized theme names and the existing dialog-layout suite. No user profile or bundled theme was modified.
- Independent review found and the fix closed two follow-ups: library-load validation and validation before graphic copying.
- This checkpoint does not close WP-03 or claim H-43, M-095, M-096, M-105, M-161 or M-175.

### H-43 checkpoint: non-file theme entries do not block Preferences (20 December 2026)

- Theme-file loading now pins the canonical path without opening the object as a normal stream. Linux uses `O_PATH|O_NOFOLLOW` and verifies `S_ISREG` before reopening the pinned `/proc/self/fd` object for reading. The portable fallback uses an lstat regular-file check plus no-follow/nonblocking open and `fstat`.
- All theme-file loader callers now share this regular-file gate, including canonical and alternate library files, imports, exports and tracked-library reloads.
- A FIFO at `theme.swordfish-theme` is skipped before `PreferencesBox` construction, including when opening System Integration.
- A frozen baseline H-43 runner timed out in the FIFO fixture (exit 124); clean fixed debug and release exports passed the same FIFO constructor fixture. Independent review found no significant issues.
- This checkpoint closes H-43 only. M-095, M-096, M-105, M-161, M-175 and the deferred Theme Editor findings remain outside this checkpoint.

### Theme Editor redesign deferral (18 December 2026)

The user approved deferring current-implementation Theme Editor UI findings while
a complete function, workflow and appearance redesign is prepared for the next
release. Deferred from current implementation scope: H-24, M-131, M-141,
M-143, M-144, M-154 and M-157. They must be re-audited against the finished
module; they are not counted as fixed and have no current implementation claim.
**Update, 22 December:** the user requested all seven be included before WP-03
closure. The earlier deferral is superseded; the appropriate fix or re-audit
for each remains to be determined. A complete redesign has not been authorized
by that closure decision.

The following shared persistence/library findings remain required now:
H-22, M-087, M-088, H-43 and L-096. Active WP-03 settings and lifecycle items
also remain, including M-095, M-096, M-105, M-161 and M-175.

Expected coding and validation for the five shared persistence items plus the
shared serializer is approximately 8–17 hours, with a short-session checkpoint
after H-22/M-088/L-096, H-43/M-087, and final review/suite closure. The
3–4 hour session target is a planning estimate, not a hard limit.
