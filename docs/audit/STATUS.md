# Code audit status

Protocol: [README.md](README.md). Baseline commit: `69b03c20` (0.0.5 RC1).

## Current position

- **Third local test build cut** (2 January 2027): `0.0.5-rc1-fix3.20270102-1350`, carrying T-01 to T-04 and
  the T-05 fix. `configure.ac` carries `0.0.5-rc1-fix3` (commit `1a53010a`) with `configure` regenerated via
  `./autogen.sh`, and the tester guide `docs/testing/TEST-PROCEDURE.txt` was rewritten for this build (commit
  `a8ac32c8`) to cover the copy operations **done twice**, the thumbnail size in its **three places** and the
  **independence** checks. The release configuration built in a clean `/tmp` tree from `a8ac32c8` with **0
  warnings**; focused suites pass (`lifetime` `LIFE_EXIT:0`, `search-window` `SW_EXIT:0`, `custom-actions-ui`
  `CAU_EXIT:0`). Artifact `build/Swordfish-Portable-0.0.5-rc1-fix3.20270102-1350-amd64.tar.gz` (86,940,089 bytes,
  SHA-256 `b6e78b1fe4ef932a7f709c83aaa0f4ff8d62cda0bb6b1fb9d1767493de8bbd52`); the binary reports
  `swordfish version 0.0.5-rc1-fix3` and its `TEST-PROCEDURES.txt` is byte-identical to the source guide; CI run
  `116` on `649ca81a` is `completed`/`success` in both jobs. **Not a tag and not a release.** Next: the owner's
  report on this build, then **T-06** in its own session. Details in [FIX-LOG.md](FIX-LOG.md).

- **T-04 fixed** (2 January 2027): the four thumbnail sizes (96/128/192/256) were reachable only from
  Preferences, although the design agreed in December said the View menu and the Thumbnails-view context
  menu should offer them. `FileList` already had the sizes, the `thumbnail_size` setting and the command
  and update handlers, but **no menu item anywhere created them**, so the handlers were dead code; the
  ids still carried the old preset names (`ID_THUMB_SIZE_64/96/128/160`) while indexing
  `{96,128,192,256}`, so the id called `_96` selected 128. The View menu now carries `Icon Sizes`
  (File Panes, Tree and Places, Main Toolbars, Custom Actions) and `Thumbnail Sizes`, both before
  `Zoom`, and the pane context menu carries `Thumbnail Size` beside `File Pane Icon Size`; the ids are
  renamed to match their values, the custom-actions labels are uniform, and the Preferences page is
  `Icon and Thumbnails Sizes`. The value stays **global**, by the owner's decision. R11: the new
  `checkSizeMenus` case fails before the rename (`selector 0 selected 128, expected 96`, abort at
  `lifetime-regression.cpp:767`) and passes after; debug and release clean trees are 0 warnings. The
  first push failed both CI jobs because the rename and two relabels had been swept across `src/` only -
  `tests/custom-actions-ui-regression.cpp` asserted the old ids, labels and page title; corrected in
  `862e2720`, and CI run `115` is `completed`/`success`. Recorded as **L-09**, with R2 now naming the
  test tree. Commits `6e4231eb` and `862e2720`. Details in [FIX-LOG.md](FIX-LOG.md).

- **T-03 fixed** (1 January 2027): the left-pane preview stayed near 150-190 px
  whatever the pane size. `SidebarFrame::layout` capped the preview overlay at
  `FXMIN(190, FXMAX(60, height / 2))` (`src/Places.cpp:806`), and the image limit is
  derived from the label inside that overlay, so the 512 px ceiling was unreachable.
  The overlay is now `FXMIN(552, FXMAX(60, height - 120))`: 552 px hosts the 512 px
  image plus the header and padding, and the tree keeps at least 120 px. R11/R12: the
  new `checkPreviewOverlayHeight` case in the lifetime suite aborts at
  `lifetime-regression.cpp:758` with the fix reverted (overlay 190 px) and passes with
  it (552 px), and it shrinks and re-grows the sidebar to check repeated layout
  passes. Debug and release full suites are 24/25, the single failure in each being
  the known RA-04 `folder-expansion` timing flake. Commit `474b582d`. Details in
  [FIX-LOG.md](FIX-LOG.md).

- **R11-R13 added to the verification rules** (1 January 2027): tracing T-05 showed
  that the M-025 fix (`add07b8f`) broke Copy Path because its premise about FOX's
  `onClipboardLost` was never verified and the fix had no test of its own. **R11**
  (fail-before applies to the fix, not only the defect), **R12** (repeat-state: a test
  for state that survives an operation performs it at least twice in one session) and
  **R13** (pin the framework contract) are now in `.clinerules` section 2, `AGENTS.md`
  and `FIX-PLAN.md` section 2. Commit `779af5cc`; *Native regressions* run `102` on it
  is `completed`/`success`.

- **T-05 fixed** (1 January 2027): Copy Path worked only **once per session** -
  every copy after the first served nothing until the application restarted.
  `clipboard_type` was set **before** `acquireClipboard()`, and FOX's
  `acquireClipboard()` calls `onClipboardLost()` on the current clipboard owner
  (the same panel on a second copy), which resets the type to `NO_CLIPBOARD`
  (M-025). The type is now set **after** the acquire in all six handlers
  (`FilePanel`/`DirPanel` Copy, Cut and Copy Path, plus `RenameDialog`). R1: the
  search-window suite aborts at `search-window-regression.cpp:5676` on the pre-fix
  tree and passes with the fix; the runtime reproduction (first Copy Path served
  the path, the second did not) is fixed. Commit `fb712115`. Details in
  [FIX-LOG.md](FIX-LOG.md).

- **Build-2 feedback recorded** (1 January 2027): the owner's test report
  (`build/feedback on 0.0.5-rc1-fix 2.txt`) raised four items. **T-04** (the
  Thumbnail Size choice missing from the View and context menus) was already
  recorded. **T-03** (the preview pinned near 150-190 px) was fixed on
  1 January 2027 (see above). **T-05** (the file-pane "Copy Path" does not copy) and
  **T-06** (startup/restart up to 47+ s, dominated by `custom-actions-built` and
  `tabs-restored`) are recorded as new defects. No fixes started; the order is to
  be set by the owner. Details in [FIX-LOG.md](FIX-LOG.md).

- **T-04 recorded** (1 January 2027): the agreed Thumbnail Size choice (96/128/192/256) is missing
  from the **View** menu and from the **Thumbnails-view context menu**; the four sizes are reachable
  only in Preferences -> Appearance -> "Icon Sizes" -> "Thumbnails" -> "Thumbnail size:". The
  View-menu cascade was never implemented and the context-menu cascade was removed in `ff33180f`.
  Recorded only, not fixed: no code change, no version bump. Details in [FIX-LOG.md](FIX-LOG.md).

- **Second local test build `0.0.5-rc1-fix2.20261231-2337` produced** (31 December 2026): the release
  configuration builds with **0 warnings**, `configure.ac` carries `0.0.5-rc1-fix2` so `swordfish --version`
  identifies it, and `portable/build-portable.sh` returned `PORTABLE_EXIT:0` inside Debian 10 buster (glibc 2.28).
  Artifact: `build/Swordfish-Portable-0.0.5-rc1-fix2.20261231-2337-amd64.tar.gz`, 86,931,359 bytes, SHA-256
  `e9713d9f8f64220961ebd3c76aa82f5e4c02b171909f1593f3c873242a6f06e0`, with tester notes beside it. It contains
  everything from the first build plus H-38, H-39, H-46, the WP-11 rewrite and T-01 to T-03. Suites at that label:
  debug 24 of 25 and release 23 of 25, the test-side exceptions being RA-04's marginal timing check and an
  obsolete `custom-actions-ui` thumbnails expectation, which was corrected afterwards and now passes
  (`CAU_EXIT:0`). CI for that label is `completed` / `success` in both jobs (run `53046919229`). **Not a tag and not
  a release**; `build/` is preserved as evidence.

- **T-01 to T-03 fixed** (31 December 2026), from the owner's testing of `0.0.5-rc1-fix1.20261231-2009`:
  the Thumbnails view now has its **own baseline size** (96/128/192/256) offered in the View menu and in
  Preferences -> Appearance -> Thumbnails, the zoom scales *that* baseline as a fraction (so the chosen size is
  the 100% position and a new size keeps the factor), the icon size and DPI setting no longer change it, the
  cached render is scaled to the cell in both directions so small images fill it, and the pane preview is no
  longer capped at 130 px - it fits the image label up to 512 px and re-fits on every resize, with the worker
  rendering in 64 px steps. 0 warnings; the lifetime suite passes with the new `checkThumbnailBaseline` case.
  T-03 needs the owner's visual confirmation once he has build 2.

- **WP-11 closed** (31 December 2026): the settings backup and restore were rewritten to the owner's four steps
  (copy, number, prune the oldest of ours, restore over the settings) and the whole finding cluster closed with
  it - **H-19** (a missing or empty source yields `NothingToBackUp`, and the copy is verified before it is
  published), **H-20** (the working-file rule is `xferc_<digits>` at the top level only, so `scripts/xferc_report`
  is copied and restored), **H-21** (pruning uses the stored count, never the unsaved spinner), plus M-111,
  M-112, M-115 to M-120, M-200, L-080 and L-081. Results are tracked per request id, the settings lock spans the
  replacement, a failed rollback keeps its recovery tree, and the quit path waits two seconds for an accepted
  backup. Six backup cases in `portable-profile-guard-regression`; **36 cases and the 24 Python profile tests
  pass**. **147 of 470 addressed, 340 remain.** Next: T-01 to T-03 (thumbnail and preview sizing), then the
  second local test build.

- **WP-10 Stage B/C closed** (31 December 2026): three Highs fixed and verified with fail-before evidence.
  **H-38** repairs the stored screen resolution to the spinner's range and the menu painters can no longer divide
  by zero (`Floating point exception`, `exit 136` before; clean after, via the shared `xf_repairedscreenres` /
  `xf_integerscale`); **H-39** gives each combo box one context menu, reused and freed with it (root window count
  `1301 -> 1316` over three right-clicks before; stable after); **H-46** frees the Thumbnails view's hidden chain
  items before the array is cleared (`4646216 bytes kept per directory change` before; under the 8 kB bound
  after). Three new cases in `tests/lifetime-regression.cpp`; the suite is `SUITE_EXIT:0`. **133 of 470 addressed,
  340 remain.** Next: WP-11 (the backup/restore rewrite to the owner's specification), then T-01 to T-03
  (thumbnail and preview sizing), then the second local test build.

- **Local test build `0.0.5-rc1-fix1.20261231-2009` produced** (31 December 2026): the WP-00R-closed candidate,
  cut for the owner's own testing. The label lives in `configure.ac` (`aa240627`), so `swordfish --version`
  prints `swordfish version 0.0.5-rc1-fix1`; the release build is `EXIT:0` with 0 warnings; the portable bundle
  was built inside Debian 10 (buster, glibc 2.28) as
  **`build/Swordfish-Portable-0.0.5-rc1-fix1.20261231-2009-amd64.tar.gz`** (86,927,682 bytes, SHA-256
  `b1c16d71bb261671edced0145a57cb44dd27bd0cb09241b558cc98b56d25f319`) beside its bundle directory. Debug
  configuration suite **25 of 25**; release configuration **24 of 25**, the one exception being RA-04's marginal
  150 ms single-event check on this machine. Tester-facing notes sit beside the artifact and state plainly that
  **backup and restore are unreliable in this build** (H-19, H-20, H-21 still open). **Not a tag, not a release**;
  `build/` is preserved as evidence. Details in [RC-MANIFEST.md](RC-MANIFEST.md) and
  [FIX-LOG.md](FIX-LOG.md).

- **WP-00R Stage 1 closed** (31 December 2026): **130 of 470 addressed, 340 remain**. All nine Tier-1 items have a
  verdict with an input-class table, and the pass produced **twelve findings**: two real defects found and fixed
  with regression tests (**RA-01** in the archive status parser, **RA-06** in the owned-children registry) and ten
  recorded observations (RA-02 to RA-05, RA-07 to RA-12). Item 9 (`b63a02f2`, M-057) closed the read: no `TreeItem`
  survives that is not an `FXTreeItem`, and `DirItem` carries both `FXDECLARE` and `FXIMPLEMENT`, which is the type
  information the removed phantom class lacked. Tier 2 is covered by the triage, the suites and the harness stage.
  **[RC-MANIFEST.md](RC-MANIFEST.md)** records the evidence level per source commit (14 at L3/L4, 47 at L2, 8 at
  L1), that nothing was deferred or reverted, the six known open Highs this build does not fix - with the plain
  warning that backup and restore are unreliable in it - and the known-unverified classes. Next: the **local test
  build** labelled `0.0.5-rc1-fix1.<date>-<time>`.

- **WP-00R stage 1, items 6 and 7** (31 December 2026): **130 of 470 addressed, 340 remain**. Both **clean**.
  **M-201** (`c6c9fe78`): the archive cache is removed only by the process that created it - the pid is recorded as
  the cache root is created, immediately before `atexit(removeOwnCache)` is registered - and `xf_runst`'s child
  leaves with `_exit` instead of running the parent's exit handlers; **RA-11** recorded (a single-pid guard: a
  cache created inside a fork-without-exec child would outlive its parent, and no such child exists today).
  **Directory recursion identities** (`a45edf20`): the target-inside-source refusal is loud and reached by every
  entry point including the transfer worker (all end in `File::copy`/`File::fmove`), and it now matches on
  `(st_dev, st_ino)` - the same pairing as the H-41 correction - which also removes the old inode-only false
  positive across filesystems. Details in [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).

- **WP-00R stage 1, item 5 — `c9ff98e3` (WP-04 archive and package actions)** (31 December 2026): **130 of 470
  addressed, 340 remain**. **No defects.** The largest commit in the delta (941 changed lines in `FilePanel.cpp`)
  is mostly new functionality - archive-save watching with verification, a package-identity lookup with a timeout,
  and extraction progress reporting - and it already carries `search-window` coverage for those paths. Every
  refusal it adds is loud and names the archive or path; `delete closefilter` is the standard FOX detach idiom
  rather than a double free; `ArchiveSaveWarning::dismiss` notifies its owner **before** `delete this`; and both
  new timers are removed at the top of `~FilePanel`, which also stops and reaps every verification and lookup child
  group - closing the "timer outlives its object" class for this machinery. **RA-09** (an open archive-save warning
  survives only because it is a child window of the panel; the assumption is now recorded together with the
  hardening it would need) and **RA-10** (closing a panel intentionally abandons the post-save verification) are
  recorded. Details in [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).

- **Plan set: reduced audit, then two local test builds** (31 December 2026). WP-00R runs in its reduced form -
  Stage 1 finishes the Tier-1 items and the Stage 3 manifest, and the harness stage waits for the rc2 test
  round. When the audit closes I produce a **local test build labelled `0.0.5-rc1-fix1.<date>-<time>`** (the
  version string in `configure.ac` carries the label so `swordfish --version` identifies the build; the artifact
  lands under `build/` beside its bundle, built with `portable/build-portable.sh` and the locally present
  `swordfish-portable-builder:debian-buster-slim-amd64` image) for the user to test. A second local build follows
  once the open High issues are closed (H-38, H-39, H-46, H-19, H-20, H-21). A local test build is not a tag or a
  release, and `build/` stays as evidence.

- **WP-00R stage 1, item 4 — H-27 credentials** (31 December 2026): **130 of 470 addressed, 340 remain**. The
  property holds, and it is the one item of this pass asserted end to end: every network command is now an argv
  vector with the credential on **stdin**, `networkMountUri` carries only user and domain (never the password),
  and the commit's fake helper logs its own argv, its parent's `/proc/<pid>/cmdline` and its stdin, with the
  suite asserting that `password` appears in neither argv nor the parent's cmdline while stdin is exactly the
  password. The main regression hypothesis was checked rather than assumed: dropping the shell had to preserve
  the callers' stalled-server detection, which searches for the localized "The server did not respond in time."
  text, and `xf_runargvoutput` appends that same gettext string for exit status 124/137. `3aa9088b` gives the
  host environment to the network helper alone, and the SIGCHLD masking that `1afd63cc` added was correctly
  removed by M-043 because that child is never registered. **RA-08** (both environment builders act only on
  variables that have a `SWORDFISH_HOST_*` companion) is recorded as pre-existing. No defect, no new fixture
  needed; details in [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).

- **WP-00R stage 1, item 3 — M-043 owned children** (31 December 2026): **130 of 470 addressed, 340 remain**.
  The owned-child registry design holds: `xf_reapowned` probes only registered pids, clears the slot it reaps
  itself and drops a slot whose child its owner reaped first, so the harvester cannot consume a child another
  owner waits for; the blanket `waitpid(-1)` and its two workarounds (`ChildSignalGuard`, the network helper's
  `sigprocmask`) are correctly gone, and all 14 `waitpid` sites in the tree were checked for the
  `EINTR`/`errno`/uninitialised-status pattern. **RA-06 was found and fixed:** three owner-reap paths
  (`PropertiesBox::stopSizeWorker`, `PropertiesBox::onWatchProcess`, `PreviewQueue::stop`) reaped a registered
  child without releasing its registry entry, leaving a stale slot whose pid reuse could steal an unrelated
  child's status. **RA-05 and RA-07 are recorded** (the registry refuses silently at 64 entries; the Properties
  size worker's exit status is discarded, so a worker that died early can look like a completed scan). A new
  suite case pins the registry capacity: `owned-children` 6 cases PASS, `EXIT:0`. **Confirmed:** the debug full
  suite reported **25 of 25 suites, `SUITE_EXIT:0`** (576 PASS, `folder-expansion` passing inside it at 142 ms)
  and the *Native regressions* run `52995532790` on `cb5e4c06` `completed` with `success` on **both** jobs.
  Details in
  [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md).

- **WP-00R stage 1 — RC verification of the shipped delta, items 1 and 2** (31 December 2026):
  **130 of 470 addressed, 340 remain** (WP-00R findings carry `RA-` ids and are outside the frozen
  inventory). The two commits of the delta that add refusals or error branches with no test in the commit
  were re-verified against the **current** code, not the diff: `66ae7404` has no defects (every refusal is
  loud; the archive path is quoted once; the size preflight's `mkstemp` precondition holds; the SIGCHLD
  harvester reaps only registered children; and a sweep of all 14 `waitpid` sites found no status read
  after a failed wait), while `923bcb9a` yielded one real defect - **RA-01**: `itemName` compared
  `line.right(4)` with the three-character literal `"\tOK"`, so a tab-separated `OK` marker was never
  stripped from the extraction progress label. It is fixed, with the new `checkExtractionProgressNames`
  case in the archive suite as its regression test (33 cases PASS, `EXIT:0`; R1: `EXIT:134` against the
  pre-L-004 condition). Recorded rather than changed: **RA-02** (the rpm identity line passes `--`, the
  `dpkg-deb` one does not - unreachable, the argument is an absolute path) and **RA-03** (a `readdir` error
  now fails a delete/chmod/chown instead of continuing). Details in
  [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md); the package is WP-00R in [FIX-PLAN.md](FIX-PLAN.md). Two
  full-suite failures on the release build were both this suite's own load-sensitive checks (a 170 ms single
  UI event against its 150 ms budget, and an exact tab-drag geometry equality); the suite is `EXIT:0` alone
  on a quiet machine (longest event 140 ms) and neither check is reachable from this change - recorded as
  **RA-04**.

- **WP-10 H-41 correction — the walk takes the directory identity from the row** (31 December 2026):
  **130 of 470 addressed, 340 remain**. The guard added with `94d9719e` stat'ed the row's path before the
  identity test, so a row whose path cannot be stat'ed was refused silently, and on a filesystem that
  reports inode 0 for its directories every row shared the identity `(0,0)`, so the second such directory
  was refused. The identity now travels with the row (`DirItem::identityDev`/`identityIno`, recorded in
  `listChildItems` and for the `/` row in `listRootItems`), a row without an identity is never refused, and
  `EXPLORE_MAX_ROWS` (20000) and `EXPLORE_MAX_MILLISECONDS` (3000) join the depth cap, with the reached
  bound reported in the status bar. Evidence: clean rebuild `EXIT:0` with 0 warnings; `lifetime` 9 cases
  PASS `EXIT:0`; the new `checkExpandTreeRowIdentity` fails (`EXIT:134`) against the stat-based rule
  restored temporarily. The fix log **corrects my earlier claim** that this made Expand Tree a no-op on
  `smb://`/`dlna://` tree rows: the folders tree builds rows from the `/` root downwards and holds
  filesystem paths only, so that scenario is not reachable and the severity I reported was overstated.
  Ship [RC2-TEST-CHECKLIST.md](RC2-TEST-CHECKLIST.md) - tester checklist plus known-unverified list - with
  the candidate.

- **WP-10 Stage D complete — H-41** (31 December 2026): **130 of 470 addressed, 340 remain**.
  Expand Tree walked the subtree under the clicked row with two mutually recursive helpers, no
  visited set, no depth limit and no cancellation, while `DirList::listChildItems` lists a symlinked
  directory as a folder, so a directory whose links point back into it doubled its subtree at every
  level and never returned. The walk now carries a visited `(st_dev, st_ino)` set and a depth, the
  clicked row is seeded and always expanded, and `EXPLORE_MAX_DEPTH` caps a pathological hierarchy;
  a normal subtree still expands to its leaves and symlinked folders stay expandable. New
  `checkExpandTreeCycle` in `tests/lifetime-regression.cpp` runs the walk on a cyclic fixture under a
  20 s alarm and a 512 MB address-space limit. R1: the pre-fix tree at `11b323d5` segfaults (exit
  139); the fixed debug tree returns in 1 ms and passes all eight cases (`EXIT:0`, 0 warnings).
  `94d9719e`; *Native regressions* run `52951891181` completed successfully. WP-10 still has Stage B
  (H-38, H-39) and Stage C (H-46, M-020, M-033, M-194).

- **WP-10 Stage A complete** (31 December 2026): M-190 addressed and verified, and with it the
  whole tree/sidebar group (H-37, M-051, M-053, M-057, M-190);
  **129 of 470 addressed, 341 remain**. `sidebarScaledIcons` is keyed by the source icons the
  sidebar rows hold and was emptied only when the icon size changed, so a rebuild that replaced
  those rows (and the custom icon a bookmark owns) left scaled copies of icons that no longer
  existed: a reused address drew another row's icon and the pixmaps lived for the session.
  `syncSidebar` now clears the cache when it replaces a group's rows, and
  `SidebarTree::scaledIconCacheSize()` lets `tests/lifetime-regression.cpp`'s new
  `checkSidebarIconCache` fill the cache through the row layout path and assert a rebuild leaves
  nothing behind. R1: a tree at `222351ab` with only the accessor added reports 4 entries and
  fails the assertion (exit 134); the fixed debug tree passes all six cases (`EXIT:0`,
  0 warnings). `1fe29ccb`; *Native regressions* run `52943405207` completed with both jobs
  `success`. Stage B (H-38, H-39) is next.

- **WP-10 Stage A M-057 checkpoint** (31 December 2026): M-057 addressed and verified;
  **128 of 470 addressed, 342 remain**. `src/DirList.h` declared a phantom
  `class TreeItem : public FXTreeItem` with `FXDECLARE` but no `FXIMPLEMENT` and no construction;
  `createItem` built a `DirItem` and cast it to `TreeItem*`, and the whole tree API then passed
  items around as that unrelated sibling type (95 uses). The class is removed and the API uses
  `DirItem`, so the invalid downcasts and the missing type information are gone with no behaviour
  change. Verified: the word-boundary sweep is empty, a clean debug rebuild is `EXIT:0` with
  0 warnings and 0 errors, `lifetime` passes all five cases and `custom-actions-ui` (WM mode)
  passes. `b63a02f2`; *Native regressions* run `52939106702` completed with both jobs `success`.
  Stage A has M-190 left.

- **WP-10 Stage A M-053 checkpoint** (31 December 2026): M-053 addressed and verified;
  **127 of 470 addressed, 343 remain**. The folder panel's Tree, Places, Mounts, Bookmarks and
  sidebar context menus allocated their `FXMenuPane`s with `new` and never freed them, and
  `appendTreeIconSizeMenu` returned `void`, so every reopened menu retained its pane, items and
  X windows for the session. The helper now returns the pane, the four list popups delete their
  menu after the modal loop, and a `MenuPaneReaper` frees cascaded panes after the pane holding
  their cascade. New `checkContextMenuPanes` case in `tests/lifetime-regression.cpp` opens and
  dismisses the directory-list menu three times and asserts the application's window count is
  unchanged. R1: frozen `cacc2b0c` grows from 1286 to 1385 windows over three menus (exit 134);
  the fixed debug tree passes (`EXIT:0`, five cases, 0 warnings after a clean rebuild).
  `04d847e1`. The sweep's first pass recorded **S20-003** for the same pattern in `Preferences`, `RenameDialog` and `TabButtons`; that record was **wrong** (those files free their pane with `delete(menu);`) and is corrected: only the one-time
  `XFileExplorer` startup panes remain, deferred to WP-15 and not in rc2 scope, while the
  accumulating `appendFolderSizeMenu` callers stay as M-033 in Stage C. Stage A continues
  with M-057 and M-190.

- **S20-002 fixed** (31 December 2026, outside the 470, taken into WP-10 Stage A with the
  user's approval): the distribution tarball now ships every regression suite.
  `Makefile.am`'s `EXTRA_DIST` had not been extended since WP-02 (`0d511ec3`), so `clipboard`,
  `filename-identity`, `properties`, `buffer-safety`, `file-containment`, `owned-children` and
  the new `lifetime` suite (14 files with their runners) were missing from `make dist` and the
  tarball's `tests/run-all.sh` referenced absent files. `Makefile.in` was regenerated with
  `./autogen.sh` (local automake 1.16.5 / autoconf 2.71 match the committed headers, so
  `configure` and `aclocal.m4` are byte-identical and the change is the seven `EXTRA_DIST`
  lines). Verified: the missing-file sweep is empty, `make dist` yields a tarball with 59
  `tests/` entries, and the extracted tarball builds in a clean `/tmp` tree (`./configure
  --enable-debug && make`: `EXIT:0`, 0 warnings — also re-proving M-211) and runs
  `tests/run-lifetime-regression.sh` there (`EXIT:0`, four cases PASS). `7e9978d4`.
  The 470 totals are unchanged: **126 of 470 addressed, 344 remain**.

- **WP-10 Stage A M-051 checkpoint** (31 December 2026): M-051 addressed and verified;
  **126 of 470 addressed, 344 remain**. The status label is a FOX child of the status bar
  (`status = new FXLabel(statusbar, ...)`), and `~DirPanel` deleted the bar and then the
  label, so an explicit teardown of an initialized panel freed the label twice. Only the bar
  is deleted now; the panel's separately owned objects are still released. New
  `checkPanelTeardown` case in `tests/lifetime-regression.cpp` finds the label through the
  panel (`ID_TITLE` target), asserts the bar owns it and tears the panel down. R1: frozen
  `cacc2b0c` segfaults on the teardown (exit 139); the fixed debug tree passes (`EXIT:0`,
  0 warnings). `2ab3e0a5`; *Native regressions* run `52933212168` completed with both jobs
  `success`. Stage A continued with M-053.

- **WP-10 Stage A H-37 checkpoint** (31 December 2026): H-37 addressed and verified;
  **125 of 470 addressed, 345 remain**. `DirList::onExpandTimer` dereferenced the row
  returned by `getItemAt` with no null check, so a pending drag-hover expansion whose row
  had gone crashed instead of cancelling; it now returns 0 and leaves no timer when no
  directory row is under the pointer. New `tests/lifetime-regression.cpp` (+ runner, wired
  into `run-all.sh`) warps the real pointer onto a visible directory row, lets the callback
  expand it and re-arm the timer, removes the row and dispatches the pending expansion
  through `FXApp::handleTimeouts`. R1: frozen `32e7c5b3` segfaults (exit 139); the fixed
  debug tree passes (`EXIT:0`, 0 warnings). `cacc2b0c` is pushed to `origin/portable-layout`
  with the remote head verified, and *Native regressions* run `52931519492` completed with
  the `regressions (debug)` and `regressions (release)` jobs both `success`.
  WP-10 Stage A continues with M-051, M-053, M-057 and M-190.

- **WP-09 Stage C M-201 checkpoint** (30 December 2026): M-201 addressed and verified;
  **124 of 470 addressed, 346 remain**. `removeOwnCache` removes the archive cache only
  when the calling process created it (`cacheOwner == getpid()`), and the internal
  terminal child started by `xf_runst` now uses `_exit(EXIT_SUCCESS)` instead of
  `exit()`, so a forked child can no longer run the application exit handlers and delete
  the running parent's live cache (nested-archive copies and opened files). No vendored
  `st/` file is edited. `tests/archive-folder-regression.cpp` adds `checkCacheOwnership`,
  which creates the cache, forks a child that exits normally and asserts the live cache
  survived and is still usable. R1: frozen tree `963ceb0b` aborts at
  `archive-folder-regression.cpp:689 ... Assertion 'stat(cache.c_str(), &info) == 0'`
  (exit 134); the fixed tree passes the whole suite (`EXIT:0`, 0 warnings). The M-043
  checkpoint also needed a CI correction: run `52823794201` failed both jobs because
  `theme-workflow` assigns a simulated Properties worker PID directly; the test now
  registers it with `xf_ownchild` like the component does, and `theme-workflow` passes
  locally (`EXIT:0`). **WP-09 Stage C is complete**; `c6c9fe78` is pushed with the remote
  head verified, and *Native regressions* run `52830600432` completed with the
  `regressions (debug)` and `regressions (release)` jobs both `success`.

- **WP-09 Stage C M-043 checkpoint** (30 December 2026): M-043 addressed and verified;
  **123 of 470 addressed, 347 remain**. `XFileExplorer::onSigHarvest` no longer reaps
  with `waitpid(-1)`: a bounded registry of owned PIDs in `src/xfeutils.h`
  (`xf_ownchild`, `xf_disownchild`, `xf_isownchild`, `xf_reapowned`, inline over one
  shared static table) lets the harvester reap only the children the application
  registered, so a child another owner waits for keeps its exit status. The seven
  harvest consumers (`CommandWindow`, `ExtractProgress`, `Properties`, `Preview`,
  `RemoteDirectory`, `DirPanel`, `startupnotification`) register their child after
  `fork()` and release it when they reap it themselves — 22 call sites. `File::mount`'s
  global `ChildSignalGuard` is deleted and the SIGCHLD masking H-27 added to
  `networkRunArgv` is removed, because the defect they worked around is gone. New
  `tests/owned-children-regression.cpp` (+ runner, wired into `run-all.sh`) covers the
  kept status, the single reap, the stale entry, the mixed harvest and the registry
  bounds; its registry cases compile only when `XF_OWNED_CHILDREN_API` is defined so the
  same file runs on a pre-fix tree. R1: frozen tree `36e3d309` aborts at
  `owned-children-regression.cpp:85: Assertion 'reaped == child' failed` (exit 134); the
  fixed tree passes all five cases (`EXIT:0`, 0 warnings), as do `preview` (including
  its "centralized child harvesting ... leave no zombies" case), `launch-error`,
  `properties` and `archive-folder`.

- **High-first scope until rc2** (30 December 2026, FIX-PLAN decision 6): only High
  issues and the Medium/Low issues tightly coupled to them are fixed before
  `0.0.5-rc2`; the rest of Medium/Low is deferred until rc2 is released. rc2 is a test
  build for the user's evaluation, published as rc2 only if approved, and its target is
  a build with no known data-loss defect reachable in a normal workflow and no crash in
  a normal workflow. The 8 remaining Highs are all in WP-10 (H-37, H-38, H-39, H-41,
  H-46) and WP-11 (H-19, H-20, H-21); each is fixed together with its tightly coupled
  Mediums. Committed rc2 scope: WP-09 Stage C (M-043, M-201), then WP-10, then WP-11.
  All 159 remaining Mediums are classified by class, reachability and now-cost in
  [DEFERRED.md](DEFERRED.md) — 42 data-loss, 19 crash, 3 security, 31 GUI-freeze, 50
  wrong-result, 12 cosmetic, 2 code-quality — while ~176 Lows and 5 Info stay deferred
  as a group. 25 items are promotion candidates in three tiers (about 9.5 sessions in
  total); the user decides which tiers to take before the rc2 cut. **122 of 470
  addressed, 348 remain** (8 High plus 340 Medium/Low/Info). The version bump to
  `0.0.5-rc2` is one commit made when the artifact is cut, and no tag or release is
  created without the user's instruction.

- **WP-09 Stage B H-28 checkpoint** (30 December 2026): H-28 addressed and verified;
  **122 of 470 addressed, 348 remain**. The portable deb's `install_copy` no longer
  lets root create a folder or change ownership inside a tree the install user can
  write to: the staging folder is created by that user (`as_user mktemp -d …`), and only
  under a parent root alone can write (for example `/opt`) does root create it and hand
  it over with `chown -h` plus a real-directory check. The rename into place and the
  removal of an older copy run as the user when their parent allows it
  (`user_writable`/`remove_tree`), so root only touches `/usr/local/bin` and
  `/var/lib/swordfish-portable`. The `/opt` description in
  `packaging/deb-portable/README.md` was corrected.
  `tests/run-portable-deb-regression.sh` wraps `chown` and `mktemp` in its container and
  asserts root never chowns inside the user's folder, that the staging folder was
  created by the user and that the installed copy is entirely user-owned. R1: packages
  built from the baseline and fixed `postinst` behave differently — baseline
  `FAIL: root changed ownership inside a folder the user can write to (H-28)` (exit 1),
  fixed `PASS` and exit 0. Committed as `e113c76b` and pushed; *Native regressions* run
  `52796780005` completed with both jobs `success`.

- **WP-09 Stage B H-27 checkpoint** (30 December 2026): H-27 addressed and verified;
  **121 of 470 addressed, 349 remain**. `FilePanel::resolveNetworkPath` no longer
  builds any GVFS or keyring helper as a shell string: new
  `xf_runargvoutput(argv, input, seconds)` (`src/xfeutils.{h,cpp}`) runs an explicit
  argument vector with no shell, feeds the credential through a private pipe to the
  helper's standard input and captures its output, so the password (and the server,
  share, domain and user names) never appear in a process argument list. All six
  helpers use it (`gio info`, `gio mount -a`, guest `gio mount`, `secret-tool search`,
  password `gio mount`, `secret-tool store`). `xf_restorehostenv()` now restores the
  whole host environment (`LD_LIBRARY_PATH`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`,
  `XDG_CACHE_HOME`, `XDG_STATE_HOME`, `XDG_CONFIG_DIRS`, `XDG_DATA_DIRS`,
  `GIO_MODULE_DIR`) and clears the bundle's `SWORDFISH_*` variables, matching
  `xf_hostcommand()`. `SIGPIPE` is blocked while the credential is written and
  `SIGCHLD` while the helper runs (the deferred signal reaches the harvester when the
  mask is restored). `tests/fake-remote-directory.py` records the helper's arguments,
  its standard input and its parent's command line; `folder-expansion` asserts the
  password is in neither. R1 probe: the baseline parent command line contains the
  secret, the fixed one does not. `tests/run-folder-expansion-regression.sh` passes
  locally (`EXIT:0`, all cases PASS, longest GUI event 141 ms, 0 warnings). The first
  pushed version also restored the whole host environment in `xf_restorehostenv()` and
  failed *Native regressions* run `52788879742` (both jobs) at
  `custom-actions-ui`'s `checkLaunchEnvironment`, which requires a launched bundle
  command to keep the bundle's `XDG_CONFIG_HOME`; the corrected version gives only the
  network helper the host environment, through an `env` argument list, and passes
  `custom-actions-ui` (`CAUI_EXIT:0`) and `folder-expansion` in the `swf-ci-deps`
  container.

- **S20-001 icon theme rule** (30 December 2026, outside the 470): a retired or
  unavailable icon theme reference is no longer replaced by an installed theme that
  merely shares its name — only a reference recorded from an installed theme (the
  old `portable:icons/<name>-system` form) is re-resolved to that theme when the
  target machine has it. The unavailable-theme message is now a brief non-modal
  notice (`XFileExplorer::showNotice`) instead of an error box, while the two
  genuinely broken cases keep their modal errors. `theme-workflow` and
  `portable-profile` pass locally after the fixture updates; user-approved
  30 December 2026, assigned to the icon/theme area (WP-20 owns `src/icons.cpp`).

- **WP-09 Stage A complete** (30 December 2026): H-25, H-29 and H-45 addressed
  and verified; **120 of 470 addressed, 350 remain**. H-45: `launchCommand` no
  longer gives the child an unlinked temporary file as stderr; the output goes
  through a bounded pipe (capacity reduced to 8192 bytes where the kernel allows)
  whose read end is drained when the command is harvested and whose write end is
  non-blocking, so a flooding child neither blocks nor grows temporary storage
  (`handleCommandExit` reports the retained text). The baseline mechanism retained
  400,400 bytes for a 400 KB flood; the fixed one retains at most 8192.
  `tests/launch-error-regression.cpp` adds the flooding-child case (focused debug
  run `EXIT:0`, 0 warnings). The first implementation registered a FOX input
  handler and failed *Native regressions* run `52741697765` (both jobs):
  `folder-expansion`, `search-window` and `theme-workflow` aborted in the
  `swf-ci-deps` container while passing on the pre-WP-09 tree, so the event source
  was removed; the same three suites then passed in the container. `451f41d2` and
  the correction `7fc16de7` are pushed and verified; *Native regressions* run
  `52748787391` on the correction completed with both jobs `success`. Stage B
  (H-27, H-28) is next.

- **WP-09 Stage A H-25 checkpoint** (30 December 2026): H-25 addressed and
  verified; **119 of 470 addressed, 351 remain**. `xf_newwindowcommand`
  (`src/xfeutils.{h,cpp}`) quotes the program and the folder once for `/bin/sh`;
  the places, mounts and bookmark New Window handlers in `src/DirPanel.cpp` share
  one `openSwordfishWindow` helper that launches the running `execpath` through
  `runcmd`, and `XFileExplorer::onCmdNewWindow` uses the same command. On the
  frozen command form the stub received two arguments and the injected `touch`
  ran; the fixed command passes the folder as one argument.
  `tests/launch-error-regression.cpp` adds the hostile-name and bookmark-argument
  cases (focused debug run `EXIT:0`, 0 warnings). `b8be1b6c` and `d0df890c` are
  pushed and verified. H-45 remains in Stage A.

- **WP-09 Stage A H-29 checkpoint** (30 December 2026): H-29 addressed and
  verified; **118 of 470 addressed, 352 remain**. `dechunk` in
  `src/NetworkDiscovery.cpp` now validates the size line (hexadecimal, at most 16
  digits, chunk extensions after `;` ignored), compares the remaining bytes
  without adding to the offset, requires forward progress and CRLF framing, and
  caps the decoded total at `MAX_REPLY`; `parseMetadataReply` and `httpBody`
  report an invalid chunked reply instead of silently using an empty body.
  `tests/network-discovery-regression.cpp` adds `hostileChunkSizes()`; the frozen
  baseline `69b03c20` aborts at the `MAX_REPLY` case (exit 134) and the fixed
  debug tree passes the whole suite (`EXIT:0`, 0 warnings). *Native regressions*
  run `52737929443` completed with both jobs `success`. H-45 remains in Stage A.

- **WP-08 closed** (29 December 2026): all six issues (H-31, H-32, H-33, H-34,
  M-080, M-187) addressed; **117 of 470 addressed, 353 remain**. `xf_pathsize`
  takes `const char*` and builds child paths in an `FXString` (no caller-buffer
  writes); `xf_substitutecase` builds the result in a growable string and the
  unsafe `xf_replacestring` is removed; every history-row copy passes the row
  size; `ColorWell` frees the returned buffer; `FXString::vformat` sizes exactly
  with `vsnprintf`; the chunked media decoder bounds and streams. New
  `tests/buffer-safety-regression.cpp` (+ runner, wired into `run-all.sh`) and an
  extended `tests/network-discovery-regression.cpp` fail on frozen baseline
  `69b03c20` (overlong history row; canary clobber; `xf_substitutecase` abort;
  `format` abort; hostile chunk size) and pass on the fix on clean debug and
  release builds. Full suite in the CI-equivalent container passed **21/21 on
  both configurations** (2 container-only unavailabilities). GitHub *Native
  regressions* run `52590494898` (`a3fad9c7`) passed debug and release. H-34 is
  verified by review (a runtime reproduction needs a native colour selection). See
  the [closure](FIX-LOG.md#wp-08-fixed-buffers-and-in-place-c-string-edits-29-december-2026).


- **WP-07 closed** (29 December 2026): H-07 and H-08 addressed and verified;
  **111 of 470 addressed, 359 remain**. `File::chmod`/`rchmod` now carry a
  `ChmodOp` so a recursive Add/Clear computes against each item's own mode (only
  Set assigns an identical mode); the multi-file Accept now runs chown only when
  the owner/group changed or recursively, and chmod only when
  `(mode != orig_mode) || recursive`, so an unchanged Accept writes nothing.
  New `tests/properties-regression.cpp` (+ `run-properties-regression.sh`, wired
  into `run-all.sh`) fails on frozen baseline `69b03c20`
  (`clearChild=0755` want `0600`, `addChild=0775` want `0620`, `twoPath` mode
  overwritten) and passes on the fix. Clean debug and release builds (0
  warnings); the full suite in the CI-equivalent `swf-ci-deps` container passed
  **20/20 on both configurations** (2 container-only unavailabilities). GitHub
  *Native regressions* run `52563151549` (`4803e899`) passed debug and release.
  Independent review found no defects. See the
  [closure](FIX-LOG.md#wp-07-properties-recursive-permission-bits-and-unchanged-multi-accept-29-december-2026).


- **WP-06 closed** (29 December 2026): all 23 package issues (H-09 H-10 H-11
  H-13 H-14 H-15 H-16 H-18 H-30 H-44 M-021 M-024 M-025 M-028 M-046 M-049 M-054
  M-059 M-074 M-075 M-202 L-023 L-159) are addressed and verified;
  **109 of 470 addressed, 361 remain**. Clean debug (92 s) and release (123 s)
  builds from `a734f468`, both `EXIT 0` with **0 compiler warnings**; the full
  suite in the CI-equivalent `swf-ci-deps` container passed **19/21 on both
  configurations** (2 container-only unavailabilities: `system-integration`
  private-directory-chain and `command-link` no Docker daemon; both passed in
  GitHub CI runs `52540810123` and `52530026022`, debug and release).
  Independent review of the whole WP-06 diff found no defects. Local-host
  environment failures (missing preview/rsvg/openbox tools, baseline-reproduced
  archive/theme assertions, and a 154–167 ms folder-event overrun on the loaded
  desktop) are recorded in the
  [closure record](FIX-LOG.md#wp-06-closure-29-december-2026). Next package:
  WP-07 (Properties, H-07/H-08), after the user's R10 check-in.


- **WP-06 Stage 3 H-18 checkpoint** (29 December 2026): H-18 addressed and
  verified; **109 of 470 addressed, 361 remain**. `FilePanel::onCmdMediaDownload`
  snapshots the selected media rows as `(name, pathname)` pairs before the
  destination dialog and resolves each stored path with
  `RemoteDirectory::mediaLink` after it, so a listing rebuilt while the dialog is
  open can no longer queue a different file or index an invalidated row. The new
  folder-expansion case fails on frozen baseline `69b03c20`
  (`FileList::getItemFilename: index out of range.`) and passes on the fix. The
  folder-expansion fixture's interposed `fopen`/`setmntent`/`unlink` now guard
  with `text()` so libselinux's dynamic initializer no longer crashes the suite
  locally. Stage 3 (H-09, H-15, H-16, H-18) is complete; WP-06 package closure
  (full debug and release suites, independent review, check-in) remains.
  Committed as `9f405670`; CI *Native regressions* run `52540810123` passed
  debug and release.


- **WP-06 Stage 3 is CI-clean** (29 December 2026): GitHub run `52530026022`
  on `64a221d6` passed `regressions (debug)` and `regressions (release)`. That
  commit contains H-09 (`e3148168`), H-16 (`44df3bab`), H-15 (`553e97a4`) and
  two **test-only** corrections (`ce4a75e3`, `64a221d6`) for the new
  `filename-identity` suite's wording check: under `run-all.sh` the longer
  fixture path makes the MessageBox wrap — and in release break inside the word
  (`"already e\nxists"`) — so the test now compares with all whitespace removed
  (`squashSpaces`). No product change in either correction. **108 of 470
  addressed, 362 remain** at that checkpoint; H-18 was the last open Stage 3
  issue and is now closed (see the H-18 checkpoint above).
  A bounded-wait/poll-cap rule was added to `.clinerules` section 6,
  `AGENTS.md` and `.github/copilot-instructions.md` (`8c7b793f`) after a session
  polled a container run in an open-ended loop.

- **WP-06 Stage 3 H-15 checkpoint** (29 December 2026): H-15 addressed and
  verified; **108 of 470 addressed, 362 remain**. `File::rename` reports the
  destination it actually used through an optional out-parameter, and the search
  row is retargeted only after a completed rename. On the frozen baseline the
  Skip case leaves the row on the unrelated existing file. H-18 remains in
  Stage 3.

- **WP-06 Stage 3 H-16 checkpoint** (29 December 2026): H-16 addressed and
  verified; **107 of 470 addressed, 363 remain**. `xf_createnewfile` creates a
  new file exclusively through both New File entry points; the new suite case
  fails on frozen baseline `69b03c20` (the baseline truncates a concurrently
  created file) and passes on the fix. H-15 and H-18 remain in Stage 3. CI
  *Native regressions* run `52506548130` for the H-09 commit `e3148168` passed
  debug and release.

- **WP-06 Stage 3 checkpoint** (29 December 2026): H-09 addressed and verified;
  **106 of 470 addressed, 364 remain**, including incremental M-205. The total
  reconciles as 22 WP-01 + 12 WP-02 + 13 WP-04 + 24 WP-03 + 15 WP-05 + 19 WP-06 + 1
  Stage 3 checkpoint. The 364 remaining are 363 issues across WP-06–WP-23 and
  incremental M-205. Stage 3 continues with H-15, H-16 and H-18. New suite
  `tests/run-filename-identity-regression.sh` fails on frozen baseline `69b03c20`
  and passes on the fix (see the
  [fix log](FIX-LOG.md#wp-06-stage-3-in-progress-h-09-tab-in-a-file-name-29-december-2026)).
  This host lacks the librsvg/poppler/libraw development files,
  `rsvg-convert`, `ffmpegthumbnailer` and `openbox`, so the preview and portable
  suites are unavailable locally; `clipboard` and `search-window` passed on the
  same clean debug build.

- **WP-06 Stage 2 checkpoint** (28 December 2026): H-11, H-30, H-44, M-021, M-025,
  M-046, M-049, M-054, M-059, M-074, and M-075 addressed and verified;
  **105 of 470 addressed, 365 remain**, including incremental M-205. The total
  reconciles as 22 WP-01 + 12 WP-02 + 13 WP-04 + 24 WP-03 + 15 WP-05 + 19 WP-06
  checkpoints. The 365 remaining are 364 issues across WP-06–WP-23 and incremental
  M-205 (24 High, 161 Medium, 175 Low, 5 Info). Stage 3 (Item Label & Filename
  Delimiters: H-09, H-15, H-16, H-18) is next. Local debug suite: 13 suites passed
  and 7 failed for environment reasons recorded in the
  [fix log](FIX-LOG.md#wp-06-stage-2-clipboard--selection-encoding-checkpoint-28-december-2026);
  `clipboard` and `search-window` pass, and the two non-obvious failures
  (`archive-folder`, `theme-workflow`) were reproduced on the stashed baseline.

- **WP-06 Stage 1 checkpoint** (28 December 2026): H-14, H-13, H-10, M-024, M-028,
  M-202, L-023, and L-159 addressed and verified; **94 of 470 addressed, 376 remain**,
  including incremental M-205. The total reconciles as 22 WP-01 + 12 WP-02 + 13 WP-04 + 24 WP-03 + 15 WP-05 + 8 WP-06 checkpoints.
  The 376 remaining are 375 issues across WP-06–WP-23 and incremental M-205 (27 High, 169 Medium,
  175 Low, 5 Info). Stage 2 (Clipboard & Selection Encoding: H-11, H-30, H-44, M-046, etc.) is next.

- **WP-05 closed** (27 December 2026, with user-accepted limitations): H-01, H-02, H-03,
  H-04, H-05, H-06, M-006, M-007, M-008, M-009, M-010, M-014, M-186, L-004, and L-008
  have tested fixes; **86 of 470 addressed, 384 remain**, including incremental M-205.
  The total reconciles as 22 WP-01 + 12 WP-02 + 13 WP-04 + 24 WP-03 + 15 WP-05 checkpoints.
  The 384 remaining are 383 issues across WP-06–WP-23 and incremental M-205 (29 High, 173 Medium,
  177 Low, 5 Info). Physical MTP hardware testing remains unavailable in this environment
  and is tracked as an accepted limitation.
- **All audit stages are complete.** The final consolidated report is
  [REPORT.md](REPORT.md): 501 findings consolidated into **470 issues:
  11 Critical, 46 High, 213 Medium, 195 Low, 5 Info**. Every Critical/High
  issue has an independent review verdict.
- **Priority revised on 22 December 2026:** finish WP-03, including the seven
  previously deferred Theme Editor findings, then address High items starting
  with common-use WP-05 and WP-06. All 11 Critical fixes and all 15 WP-05
  transfer engine fixes are checkpointed. Of the remaining 384 baseline issues,
  29 are High, 173 Medium, 177 Low and 5 Info. WP-06 is next.
- **WP-03 closed** (22 December 2026, with user-accepted limitations): C-08, H-23, C-10, C-09, H-22, M-087, M-088, L-096, H-43, M-089, M-095, M-096, M-105, M-175, H-24, M-131, M-141, M-143, M-144, M-154, M-157, M-161, L-091 and L-095
  have tested fixes; **71 of 470 addressed, 399 remain**, including incremental M-205.
  The total reconciles as 22 WP-01 + 12 WP-02 + 13 WP-04 + 24 WP-03
  checkpoints. The 399 remaining are 398 issues in WP-05–WP-23 and incremental
  M-205. Earlier project-history fixes are not subtracted again: the report
  describes defects present at frozen baseline `69b03c20`.
  M-089 was moved from WP-16 to WP-03 because its fix is the user-reported
  theme-removal bug in the same code. L-091 moved from WP-17 to WP-03
  with the related palette-export fix. L-095 moved from WP-16 after a
  property-heavy theme timing investigation reproduced a comparable delay.
  C-09's three frozen-baseline bundle-failure cases lose a user theme on
  Apply; the clean debug/release theme-workflow runners pass with the fix,
  including H-23/C-10. Independent review found no significant issue.
  Independent package review reported no significant findings. Clean full
  debug/release suites passed 18/18 each at scale 1; optional attended root
  and Debian install checks were unavailable. The user accepted closure while
  tracking the unexplained real-profile delay separately. S19-FU-002 was
  resolved in `4b95f014`; an amd64 Debian 10 test bundle from `0c378eaa`
  includes the pinned libarchive notice and printable procedures, with its
  checksum and normal AppRun/WM-close smoke verified. This is not a release.
  M-205 remains incremental in WP-02. See the
  [closure record](FIX-LOG.md#wp-03-closure-22-december-2026) and
  [notice follow-up](FIX-LOG.md#supplemental-observations-outside-the-470).
- **WP-04 complete** (16 December 2026): all 13 package issues addressed;
  Final local debug and release suites each passed 18/18, with the
  user-accepted baseline-test exception and unavailable fixtures recorded
  in the [fix log](FIX-LOG.md#wp-04-completion-16-december-2026).
  A newly identified transfer-engine race is logged for WP-05.
- **WP-01 closed, WP-02 foundation complete** (15 December 2026):
  21 editor issues retired and M-103 fixed at `f23ca6e2`; 12 verification
  issues addressed through `f229a7cc`. Independent reviews passed after
  corrections. Both debug and release passed 18/18 locally and in
  [CI](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49625235578).
  The [fix log](FIX-LOG.md#verification-at-f229a7cc) preserves the earlier
  failures and lists the two optional unavailable fixtures. **34 addressed
  in Phase 0; M-205 remains incremental.** No release or tag.
- **Fix plan (originally agreed 15 December 2026): [FIX-PLAN.md](FIX-PLAN.md).**
  It assigns all 470 issues to 23 work packages and
  sets the rules every fix follows (baseline-failing tests, failure injection,
  debug and release builds, independent review, and a check-in per package).
  Decisions: complete WP-03 first as of 22 December; keep the tracked
  `configure` and make it work (M-211); add a CI job running the suite on
  debug and release builds. Keep `portable-layout` for audit fixes and push
  ready checkpoints to `origin/portable-layout` without separate approval.
  Verify each push. Fixes proceed one package at a time, each started when
  the user says so.
- **Deferred by the user (15 December 2026): retiring the remaining Xfe
  traces** (names, files, identifiers, wording). The user does not want it to
  disturb the audit or its review, so it starts only after the review fixes
  are done. Nothing has been changed; the inventory and agreed names are in
  [PROJECT-HISTORY.md](../../PROJECT-HISTORY.md) section 3.208. Renaming files
  will change paths cited in REPORT.md, so an old-to-new path map must be added
  here when that work is done.
- A root-window editing test on a fresh RC1 install (FeatherPad, Pluma, Mousepad, Geany)
  is recorded in [S19-root-edit-test.md](S19-root-edit-test.md). The user
  also confirmed that `x-terminal-emulator -e nano` opens the selected file.
- Screenshot validation recorded supplemental finding
  [S19-FU-001](findings/S19-post-report.md): the resizable Key Bindings dialog
  clips its shortcut column when narrowed and after being widened again.
  It is deferred with other findings;
  it is not part of the approved `swfw` retirement work or the 470 baseline
  totals.
- S19 recorded the missing S1 review verdicts (S1-011, S1-012, S1-019, all
  confirmed High). It also settled ten duplicate groups with conflicting
  ratings (REPORT.md section 6), keeping the higher rating in each.

## Stage plan

Line counts are `.cpp` + `.h` at the baseline. Each stage is sized for about
2 h 30 min; a stage may span two sessions if needed.

| Stage | Scope | Lines | Status |
|---|---|---:|---|
| S0 | Baseline and tooling: regenerate Autotools, warnings-max build (`-Wall -Wextra -Wshadow` etc.), cppcheck, clang-tidy, ASan/UBSan build with all regression runners, linker unused-section report, inventory of files nothing builds/installs/documents. Write summaries to `tools/`. | — | Done |
| S1 | Startup and core utilities: `main`, `xfedefs`, `xfeutils`, `AppLogger`, `startupnotification`, `help`, `icons`, `swordfish-command-link`, `PathLinker`, `StringList` | 9.5k | Done |
| S2 | File operations core (data-loss risk): `File`, `Transfer`, `FileDict`, `Execution`, `OverwriteBox`, `ExtractProgress`, `ArchiveDirectory` | 10.1k | Done; second review complete |
| S3 | `FileList` | 9.7k | Done; second review complete |
| S4 | `FilePanel` | 11.2k | Done; second review complete |
| S5 | Main window: `XFileExplorer`, `DirHistBox`, `BookmarkDialog` | 9.3k | Done; second review complete |
| S6 | Tree: `DirPanel`, `DirList` | 10.5k | Done; second review complete |
| S7 | Custom widgets: `IconList`, `TextLabel`, `TabButtons` | 11.2k | Done; second review complete |
| S8 | FOX overrides: `foxhacks`, `moderncontrols`, `ComboBox` | 11.0k | Done; second review complete |
| S9 | Settings: `Preferences`, `KeyBindings`, `KeyBindingsDialog`, `ProfileBackup`, `FontDialog` | 9.6k | Done; second review complete |
| S10 | Theming: `ThemeEditor`, `ColorSelector`, `ColorTools`, `Theme`, `SystemIcons`, `BackgroundImage`, `BackgroundEffect` | 10.8k | Done; second review complete |
| S11 | Dialogs: `FileDialog`, `Properties`, `RenameDialog`, `MessageBox`, `DialogBox`, `InputDialog`, `BrowseInputDialog`, `ExecuteBox` | 9.9k | Done; High findings reviewed |
| S12 | Search, text and commands: `FileSearch`, `SearchEngine`, `WriteWindow`, `XFileWrite`, `TextWindow`, `CommandWindow`, `HistInputDialog`, `ArchInputDialog`, `Preview`, `PreviewWorker`, `DragPreview` | 10.2k | Done; High/Critical findings reviewed |
| S13 | Places, network and desktop integration: `Places`, `NetworkDiscovery`, `RemoteDirectory`, `ConnectDialog`, `SystemIntegration` | 9.0k | Done; High findings reviewed |
| S14 | Custom Actions (`CustomActions`, `CustomActionsUI`); `automount/`; `portable/`; `packaging/`; `debian/`; build system (`configure.ac`, `Makefile.am`s, `autogen.sh`, `iconlinks.sh`, install script); desktop/man/policy files; `swordfish-open`; `.github/`; repository root strays | ~8k | Done; High findings reviewed |
| S15 | Vendored code: `st/`, `libsn/` (provenance, local changes, still needed, build warnings) | 10.6k | Done; High finding reviewed |
| S16 | Tests: stale, broken, duplicated or missing coverage; runner consistency | 24k | Done |
| S17 | Independent second read of data-loss code by a different model: delete/trash, copy/move/paste, overwrite, archive, permissions, root mode and editor | ~8k | Done; High/Critical findings reviewed |
| S18 | Cross-cutting: duplication across files, conflicts, orphans tree-wide, performance hotspots, simplification themes | — | Done |
| S19 | Final report `REPORT.md`: consolidate, deduplicate, rank; confirm all High/Critical verification status | — | Done |

After S19: follow the [agreed fix plan](FIX-PLAN.md). The report continues
to describe `69b03c20` regardless of which checkpoints have been pushed.

## Leads noted during setup (to confirm in the named stage)

- S14: `sfm_icons_official_3sets.zip` is tracked in the repository root; check
  whether anything builds, installs or documents it.
- S0/S14: the tracked generated `configure` at the baseline has
  `PACKAGE_VERSION='0.0.4-beta2'`, while `configure.ac` has `0.0.5-rc1`.
  Regenerate before building; in S14 decide whether generated Autotools files
  should stay tracked at all.
- S0 tool leads for every stage are in `tools/S0-summary.md`, tagged with
  their stage (e.g. "S4 lead"). Headline S0 leads: `TreeItem`/`DirItem`
  cast UB (S6); `swfw` links dialog/theme code that references main-window
  classes (S11/S10/S18); `CommandWindow::create` leaks a font per command
  window (S12); two FOX handlers with no message-map entry (S5, S4).
- S17: include the editor's load/save and replacement paths
  (`WriteWindow.cpp:1171-1327,1788-1827,2259-2343`), now independently
  confirmed as data-loss/corruption findings S12-002 through S12-006.

## Session log

| Date (UTC) | Stage | Codespace | Model | Start–end | Covered | Commit |
|---|---|---|---|---|---|---|
| 2026-12-13 | Setup | laughing-spoon | claude-opus-5.5 | 20:18–20:33 | Protocol, stage plan | (this commit) |
| 2026-12-13 | S0 | laughing-spoon (4-core) | claude-opus-5.5 | 20:37–21:50 | All S0 tooling; every runnable test passes on the baseline | `bc8552f8`–(this commit) |
| 2026-12-14 | S1 | Codespace (2-core) | — | 10:30–11:11 | Detailed review of all scoped files; S1-001–S1-026; independent second review of the four initially High findings (three retained High, S1-013 downgraded to Medium) | `26e561b1`–(this commit) |
| 2026-12-14 | S2 | Codespace (2-core) | — | 11:11–11:37 | Detailed review through `ArchiveDirectory.cpp`/`.h`; S2-001–S2-018; independent reviewer downgraded S2-001 to High and confirmed S2-002/S2-004/S2-012/S2-014; reviewer model identifier unavailable | `c76b2bc3`, `6ee0b74e` |
| 2026-12-14 | S3 | Codespace (2-core) | — | 11:38–12:05 | Detailed review of `FileList.cpp`/`.h`; S3-001–S3-030; independent reviewer confirmed S3-006/S3-007; reviewer model identifier unavailable | `8b6881bc`, `9351dd5b`, `e6bcb685`, (this commit) |
| 2026-12-14 | S4 | Codespace | — | 12:21–12:38 | Both files; S4-001–S4-035; one isolated gzip/gunzip probe. Independent review of all 16 initially High/Critical: 12 original ratings confirmed, four downgraded; reviewer model identifier unavailable | `4dcd42ff`, `3d983eba`, `0c5e9241`, `366a593d`, (this commit) |
| 2026-12-14 | S5 | Codespace | — | 12:41–12:50 | All of `XFileExplorer.cpp/.h`, `DirHistBox`, `BookmarkDialog`; S5-001–S5-028; one tiny `FXPath::name` probe. Independent review of the one High finding: confirmed; reviewer model identifier unavailable | `e073990d`, (this commit) |
| 2026-12-14 | S6 | Codespace | — | 13:09-14:12 | All four files; S6-001-S6-025. Isolated frozen-source ASan probes (teardown UAF, null hover timer, popup retention, empty-folder marker, dictionary removal, symlink-cycle growth). Independent review of 8 initially High/Critical findings: 4 confirmed, 3 downgraded to Medium, the Critical downgraded to Low (collapse handler unreachable); reviewer model identifier unavailable | `8744c58e`, `6f2ad880`, `8c595df7`, `334d68bb`, (this commit) |
| 2026-12-14 | S7 | Codespace | — | 17:38-18:20 | Read all six scoped files; completed caller searches and focused frozen-source probes. Recorded 13 findings (0 Critical, 0 High, 9 Medium, 4 Low). Independent review downgraded S7-004 and S7-012 from High to Medium. No application, test, build or packaging changes; generated Autotools and translation changes preserved unstaged. | (this commit) |
| 2026-12-14 | S8 | Codespace | — | 18:26-19:42 | Read all four scoped files (`foxhacks.cpp`, `moderncontrols.cpp`, `ComboBox.cpp/.h`); caller checks and isolated frozen-source Xvfb probes. Recorded 28 findings (0 Critical, 4 High, 15 Medium, 9 Low); independent review confirmed S8-003, S8-011, S8-019 and S8-023 as High. At 18:38 the provider blocked an Auto-selected OpenAI model as "possible cybersecurity risk" (also in S7 at 17:50). The cause was traced to probe techniques, and prevention was added to the protocol; work continued on Claude. No application, test, build or packaging changes; generated Autotools and translation changes preserved unstaged. | `2dadc9d2`, `75b57ac2`, `dc09ea6f`, `3e5920e5`, (this commit) |
| 2026-12-14 | S9 | Codespace | — | 19:45-20:39 | All ten settings files (9,608 lines), caller checks and isolated Xvfb probes. S9-001 through S9-070: 3 Critical, 5 High, 47 Medium, 15 Low. Independent review: 5 ratings confirmed, 10 downgraded, none disputed. Documentation only; generated changes preserved unstaged. | `264b57e3`, `1f9ef60d`, `deae061d`, `aad38c75`, `72b67440`, `c1f8b471`, `044b86ae`, `9250c453`, `9fa011bf`, `61d98563`, (this commit) |
| 2026-12-15 | S10 | Codespace | — | 09:19–09:54 | All 13 files (10,785 lines); S10-001 through S10-051. Final: 0 Critical, 3 High, 27 Medium, 21 Low. All seven initial Highs independently reviewed: three confirmed, four downgraded, none disputed. Frozen build and isolated readbacks; documentation only. | `c821e0b2` through `02dcef95`, (this commit) |
| 2026-12-15 | S11 | Codespace | — | 09:57–10:20 | All eight files (9,950 lines); S11-001 through S11-027. Final: 0 Critical, 2 High, 19 Medium, 6 Low. Four initial Highs independently reviewed: two confirmed, two downgraded, none disputed. Reproduced the swfw root-button crash, multi-file Properties Enter crash, unconditional mode change and bulk-rename `/` move on a frozen build; documentation only. | `c8f3d271`, `4d06301f`, (this commit) |
| 2026-12-15 | S12 | Codespace | — | 10:20–10:33 | All 20 files (10,204 lines); S12-001 through S12-025. Final: 5 Critical, 2 High, 12 Medium, 6 Low. All seven initially High/Critical findings independently confirmed, four raised to Critical. Frozen editor build and focused Xvfb/CLI probes; documentation only, scratch removed. | `15a25eb1`, `199be97f`, `5124e144`, `3e0e4b3e`, (this commit) |
| 2026-12-15 | S13 | Codespace | — | 10:36–11:05 | All scoped files (8,957 lines); S13-001 through S13-027. Final: 0 Critical, 1 High, 6 Medium, 18 Low, 2 Info. The High was independently confirmed; S13-002 (Medium) confirmed in part. Reproduced the `dechunk` loop, missing XDG keys, bookmark-removal settings revert, ConnectDialog history overflow and symlinked-config refusal on a frozen build; documentation only, scratch removed. | `a81cbe58`, `43e4b8fd`, `41d79952`, (this commit) |
| 2026-12-15 | S14 | Codespace | — | 11:12–11:41 | Custom Actions, `automount/`, `portable/`, both Debian packagings, build system, desktop/man/policy files, `swordfish-open`, `.github/` and root strays; S14-001 through S14-040. Final: 0 Critical, 1 High, 8 Medium, 30 Low, 1 Info. Independent review lowered S14-025 from High to Medium and confirmed S14-030 High with corrections; reviewer model identifier unavailable. Frozen-source and clean-extraction probes; no application, test, build or packaging changes; generated Autotools and translation changes preserved unstaged; scratch removed. | `a9f31e4a`, `22c32717`, `0c3cfee3`, `25bd1a0d`, (this commit) |
| 2026-12-15 | S15 | Codespace | — | 11:45–12:03 | Vendored `st/` (6,459 lines) and `libsn/` (4,212 lines): upstream diffs, caller and build tracing, warning comparison; S15-001 through S15-009. Final: 0 Critical, 0 High, 3 Medium, 4 Low, 2 Info. Independent review lowered S15-001 from High to Medium; reviewer model identifier unavailable. Frozen-source `st` probe under Xvfb (inherited `atexit` in the child, SIGHUP to root sudo); documentation only; generated Autotools and translation changes preserved unstaged; scratch removed. | `af96f1c8`, `019bb1ab`, `ad918696`, (this commit) |
| 2026-12-15 | S16 | Codespace | — | 12:14–12:55 | `tests/` (35 files, 24,011 lines): all runners, smaller C++ programs and Python scripts in full, the four large GUI programs by structure, and coverage against `src/` and S1-S15 Critical/High findings; S16-001 through S16-013. Final: 0 Critical, 0 High, 5 Medium, 8 Low; no review needed. Release-configure, Xvfb TCP and network-runner probes; on a clean debug build, the theme-workflow, search-window and folder-expansion runners passed with no warnings and their PASS output was compared with the source. Documentation only; generated Autotools and translation changes preserved unstaged; scratch removed. | `613d70cf`, `27a7fadd`, `737838bb`, `de02d626`, `1a229e64`, (this commit) |
| 2026-12-15 | S17 | Codespace | gpt-6.3-astra | 12:53–13:05 | Independent data-loss review including swfw; S17-001 through S17-024. Final: 3 Critical, 8 High, 13 Medium. `claude-opus-5.5` reviewed all 22 initially Critical/High: four ratings confirmed, 18 downgraded, none disputed. Prior reports compared after the independent pass; isolated FOX filter check, scratch removed. Documentation only. | `b32d56d6`, `571c2d07`, `0560a19a`, `84f0de07`, `c585b069`, `e6fb70a9`, (this commit) |
| 2026-12-15 | S18 | Codespace | — | 13:20–13:28 | Cross-file clones, settings and mount conflicts, test vs production reachability, icon loading, preview and sidebar work. S18-001 through S18-012: 4 Medium, 8 Low; no second review required. Isolated bookmark getter count; no suite rerun. Documentation only; generated changes preserved. | `bc03ff71`, `159ac74b`, `d7b48465`, (this commit) |
| 2026-12-15 | S19 | Codespace | — | 13:33–13:50 | Parsed all 501 findings (every required field present) and merged 55 into 24 groups using the S17 comparison and S18 handoff; screened cross-stage location overlaps. Result: 470 issues (11 Critical, 46 High, 213 Medium, 195 Low, 5 Info). Independent reviews confirmed S1-011/012/019 as High (verdicts had not been recorded) and settled ten rating conflicts, keeping the higher rating in each; reviewer model identifiers unavailable. Wrote [REPORT.md](REPORT.md). Documentation only; generated changes preserved unstaged. | `3d483e94`, `db961d9b`, `cc294deb`, `bceabff4` |
| 2026-12-15 | S19 follow-up | Codespace | — | — | On a fresh RC1 install, the project owner confirmed that the file remained root-owned after saves with FeatherPad, Pluma, Mousepad and Geany. Pluma and Mousepad both offered to reload after Geany saved edit 6. Recorded in [S19-root-edit-test.md](S19-root-edit-test.md). Documentation only. | `8da08a35`, `2923c9bb`, `6fece236`, `7291ea63`, `ac52210a`, (this commit) |
| 2026-12-15 | Retire `swfw` | Codespace | — | — | Removed the editor from source, build, portable launch, icons, desktop/man metadata and keybindings UI; migrated saved `swfw`/`xfw` commands. Clean build, theme migration, custom-actions UI, portable launcher, staged install and source-distribution checks passed. Supplemental narrow-dialog finding S19-FU-001 deferred. No commit or push. | (uncommitted) |
| 2026-12-31 | RC2 packaging | mx-ryzen (8-core) | claude-sonnet-4.5 | 10:20–13:20 | WP-10 H-41 corrected: the walk takes the directory identity from the tree row, adds a row and a time budget to the depth cap and reports a reached bound; diagnosis of my own earlier overstatement (the `smb://`/`dlna://` tree-row scenario is not reachable); the archive staging cleanup spot check (a cleanup failure no longer rewrites a successful extraction as a failure); the symlinked-theme refusal raised with the owner and left unchanged; RC2 tester checklist and known-unverified list written; delta since `swordfish-0.0.5-rc1` measured by shape (302 commits, 72 source, 11 with no test). Clean debug rebuild `EXIT:0`, 0 warnings; `lifetime` 9 cases PASS `EXIT:0`; R1 fail-before `EXIT:134`. Follow-up: release configuration (`./configure --enable-release`) `EXIT:0` with 0 warnings, lifetime 9 PASS; the release `run-all.sh` passed 24/25 suites — `folder-expansion` tripped its own 150 ms single-event stall check at 170 ms while the machine was busy, and passes 67/67 when re-run alone (raised with the owner as a test limitation, not changed). *Native regressions* run `52972245394` for `21b64a9f` completed successfully, both jobs `success`. | `21b64a9f`, `129b4da2`, (this commit) |
| 2026-12-31 | WP-00R stage 1 | mx-ryzen (8-core) | claude-sonnet-4.5 | — | RC verification of `66ae7404` and `923bcb9a` at L3 against the current code: one defect found and fixed (RA-01, the tab-separated `OK` marker in `itemName`), RA-02 and RA-03 recorded, `checkExtractionProgressNames` added to the archive suite (33 cases PASS, `EXIT:0`; R1 `EXIT:134`), method correction recorded (the commit diff is a map, not the target). Confirmed after the checkpoint: debug full suite **25/25 suites, `EXIT:0`** (575 PASS, `folder-expansion` passing inside it at 147 ms), and *Native regressions* run `52981989204` `completed`/`success` on both jobs. | `5ef513c1`, `398f30c4` |
| 2026-12-31 | WP-00R stage 1 (item 3) | mx-ryzen (8-core) | claude-sonnet-4.5 | — | M-043 RC verification against the current code: registry design holds, all 14 `waitpid` sites clean, **RA-06 fixed** in three owner-reap paths, **RA-05/RA-07 recorded**, `owned-children` case 6 added (6 cases PASS, `EXIT:0`). | (this commit) |
| 2026-12-31 | WP-00R stage 1 (item 4) | mx-ryzen (8-core) | claude-sonnet-4.5 | — | H-27 RC verification: the credential never reaches an argv or the parent's cmdline (asserted end to end by the commit's fake-helper test), the timeout/stalled-server protocol is preserved by `xf_runargvoutput`, the host environment now goes to the network helper alone, and the SIGCHLD masking was correctly superseded by M-043. RA-08 recorded. No defect, no new fixture. | (this commit) |
| 2026-12-31 | WP-00R stage 1 (item 5) | mx-ryzen (8-core) | claude-sonnet-4.5 | — | `c9ff98e3` (WP-04 archive/package, the largest commit in the delta) verified: no defects; every new refusal loud, both new timers removed in `~FilePanel` which also reaps the verification/lookup children, the FOX child-delete idiom and the owner-first dismiss confirmed; RA-09 (warning dialog lifetime assumption) and RA-10 (post-save verification abandoned on teardown, by design) recorded. | (this commit) |
| 2026-12-31 | WP-00R stage 1 (items 6-7) | mx-ryzen (8-core) | claude-sonnet-4.5 | — | M-201 and the directory-recursion identity guard verified: both clean. RA-11 recorded (single-pid cache guard; no fork-without-exec child creates a cache). The recursion guard is loud, reached by every entry point including the transfer worker, and matches on `(st_dev, st_ino)` - agreeing with the H-41 correction and removing an old inode-only false positive. | (this commit) |
| 2026-12-31 | WP-00R Stage 1 closed | mx-ryzen (8-core) | claude-sonnet-4.5 | — | Stage 1 closed: nine Tier-1 items verified, twelve findings (RA-01 and RA-06 fixed with regression tests, ten recorded), item 9 confirming M-057's class now carries both `FXDECLARE` and `FXIMPLEMENT`. `RC-MANIFEST.md` records per-commit evidence levels (14 L3/L4, 47 L2, 8 L1), that nothing was deferred or reverted, the six open Highs this build does not fix and the known-unverified classes. | (this commit) |
| 2026-12-31 | Local test build | mx-ryzen (8-core) | claude-sonnet-4.5 | — | Cut `0.0.5-rc1-fix1.20261231-2009`: the label in `configure.ac` (so `swordfish --version` identifies it), release build `EXIT:0`/0 warnings, portable bundle built in Debian 10 buster (glibc 2.28) with the tarball (SHA-256 `b1c16d71…`) and tester notes under `build/`; debug suite 25/25, release suite 24/25 (only RA-04's marginal 150 ms check). Not a tag or release. | (this commit) |
| 2026-12-31 | WP-10 Stage B/C | mx-ryzen (8-core) | claude-sonnet-4.5 | — | H-38, H-39 and H-46 fixed and verified with R1 fail-before evidence (`Floating point exception`/`exit 136`; root window count `1301 -> 1316`; `4646216 bytes per directory change`), three new cases in `tests/lifetime-regression.cpp`, debug suite `SUITE_EXIT:0`. 133 of 470 addressed, 340 remain. | (this commit) |
| 2026-12-31 | WP-11 | mx-ryzen (8-core) | claude-sonnet-4.5 | — | The settings backup and restore rewritten to the owner's specification: numbered single-sequence backups, verified copies, pruning of our oldest only and only with the stored count, a restore that overwrites under the settings lock with a checked rollback, per-request results. H-19, H-20, H-21 and the coupled Mediums and Lows closed. Six backup cases in the profile-guard suite; 36 cases + 24 Python tests `SUITE_EXIT:0`. 147 of 470 addressed. | (this commit) |
| 2026-12-31 | Second local test build | mx-ryzen (8-core) | claude-sonnet-4.5 | — | Cut `0.0.5-rc1-fix2.20261231-2337`: release build 0 warnings, bundle built in Debian 10 buster (glibc 2.28), artifact 86,931,359 bytes, SHA-256 `e9713d9f…`, the bundle's binary reports `swordfish version 0.0.5-rc1-fix2`. Debug 24/25 and release 23/25 at the label, both remaining failures test-side: RA-04's marginal 150 ms check and an obsolete `custom-actions-ui` thumbnails expectation, corrected afterwards and passing (`CAU_EXIT:0`). The full suite also caught a segfault in the first H-46 fix, which was reworked to own the hidden items. Not a tag or release. | (this commit) |

| 2027-01-02 | Third local test build | mx-ryzen (8-core) | claude-sonnet-4.5 | — | Cut `0.0.5-rc1-fix3.20270102-1350`, carrying T-01 to T-04 and the T-05 fix: the `configure.ac` label (commit `1a53010a`, `configure` regenerated) and the rewritten tester guide (commit `a8ac32c8`) covering the copies done twice, the sizes in three places and the independence checks. Release build in a clean `/tmp` tree from `a8ac32c8` = 0 warnings; focused suites `lifetime`, `search-window` and `custom-actions-ui` all pass. Artifact 86,940,089 bytes, SHA-256 `b6e78b1f…`; the bundle's binary reports `swordfish version 0.0.5-rc1-fix3` and its `TEST-PROCEDURES.txt` is byte-identical to the source guide; CI run `116` on `649ca81a` `completed`/`success` in both jobs. Not a tag or release. | (this commit) |

Rows for the WP-01 … WP-10 sessions (16-30 December 2026) are recorded in
[FIX-LOG.md](FIX-LOG.md) and `PROJECT-HISTORY.md`; this table resumes from 31 December 2026.
