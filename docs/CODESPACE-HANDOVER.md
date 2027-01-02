# Codespace Handover

This is the required session-start guide for continuing Swordfish FM work in a
new or resumed Codespace. Read it with the repository instructions and the
latest dated entry in `PROJECT-HISTORY.md`.

## Standard operating procedure (short focused sprints)

Work in **short, focused sprints**. Each sprint covers one issue or a
tightly-coupled group of issues, never a broad batch.

- **Per-fix rule**: at every verified and passed fix, immediately commit it
  locally, push the verified checkpoint to `origin/portable-layout`, and update
  the documentation (`docs/audit/FIX-LOG.md`, `PROJECT-HISTORY.md`, this file
  and `docs/audit/STATUS.md`). Never batch documentation or commits to the end
  of a sprint.
- **End-of-sprint rule**: at the end of a sprint, all verified fixes are pushed
  to GitHub (`origin/portable-layout`). The push must be verified against the
  remote and that verification documented. Any failed CI run must be examined,
  corrected, re-verified, and pushed until the run is clean.
- This SOP applies unless the user directs otherwise for a specific task.

## Start of each session

Every new task starts with the keyword `resume`.

1. Read `AGENTS.md`, `.github/copilot-instructions.md`, this file, [LESSONS.md](LESSONS.md)
   and the latest dated `PROJECT-HISTORY.md` section.
2. Run `git status --short --branch`, `git log -1 --oneline`, and inspect the
   configured remotes. Treat the live repository state as authoritative; this
   document is a guide, not a substitute for checking the branch and worktree.
3. Preserve all user changes. Never use `git clean`, `git reset --hard`, or
   checkout/revert commands to discard work. Generated autotools files,
   translation catalogs, and untracked binaries may be present after builds;
   identify their origin and stage only intentional source, test, and docs files.
4. **Scope check-in (before any edit)**: present a compact summary of the scope and
   the issues to be addressed — package or task, issue IDs with a one-line
   description, files affected, proposed stage order, and any alternative choices —
   then pause for the user's approval, a scope change or confirmation of the
   alternatives. Derive it from these documents; never ask the user to re-explain
   context. In Plan mode, wait for the user to toggle to Act mode. Any request
   for a **new or changed function** follows `.clinerules` §0.2: enter
   **design-only mode**, ask the exhaustive design questions in
   [design/DESIGN-QUESTIONNAIRE-TEMPLATE.md](design/DESIGN-QUESTIONNAIRE-TEMPLATE.md),
   and take no action until the user has approved every design parameter.
5. **Bounded waits (rule 6 in `.clinerules`)**: never poll a build, suite,
   container or CI run in an open-ended loop. Start the work detached
   (`setsid nohup <cmd> > /tmp/run.log 2>&1 </dev/null &`), wait with one
   command that carries its own deadline
   (`timeout 240 bash -c 'until grep -q "^EXIT:" /tmp/run.log; do sleep 10; done'`),
   and cap the checks per target at 10 in a counter file such as
   `/tmp/poll-<target>.count`; on the cap, stop and report the state and log
   path. CI verification means the API reports `status: completed` plus each
   job's `conclusion`; when job logs are unavailable, reproduce in the
   `swf-ci-deps` container and say so.
6. Session planning: at the start, report an approximate expected duration,
   normally 3–4 hours and not a hard requirement, plus the solid push point aimed
   for in that session. Stop or prepare to stop after each issue/package stage at a
   verified checkpoint rather than waiting for the whole package. A solid checkpoint
   includes focused pass/fail evidence, `git diff --check`, intentional source/test/docs
   commits, and a normal push to `origin/portable-layout`. Update this handover and
   PROJECT-HISTORY.md before ending, keep generated `.gmo` and policy outputs unstaged,
   and name the next concrete issue or stage.
7. During audit fixes, keep `portable-layout` for that work only. Push each
   ready checkpoint to `origin/portable-layout` without asking each time.
   Check the outgoing commits first, use a normal fast-forward push and verify
   the remote commit. Report any work still local if blocked. Ask before
   changing the destination or dealing with divergent history; never force
   a routine push.
8. Do not create, move, or publish tags/releases unless the user explicitly
   asks. A test build is not a release.
9. Before ending a work session, update `PROJECT-HISTORY.md` with decisions,
   verified tests, unresolved issues, and commit/push/release status. Update this
   file only when the continuation procedure or active handoff state changes.
10. **KISS, and leave working things alone (`.clinerules` section 0.3 - the
    authoritative text):** when there is a choice of ways, take the simplest, most
    straightforward, shortest one - the smallest change that satisfies what was asked.
    Do not touch working code, build inputs, configuration or documents the task does
    not require, and do not invent a new file, script, helper or process unless the
    task asks for one. When the answer to a question is an explanation, stop at the
    explanation; when the task is a rule change, change the rule. Before each step ask
    whether it is still the smallest thing that serves the request, and if it is not,
    stop and check in. A remedy much bigger than the defect it addresses means the path
    is wrong.
11. **Local work and push verification are separate claims (`.clinerules` section 0 and
    section 4 - the authoritative text):** local work is the change built and exercised
    on this machine; push verification is that it actually left it - the outgoing
    commits inspected, the push accepted, and the remote head equal to the local head.
    Report them as separate lines and never write "verified" without naming which. A
    failed push is examined, corrected and re-verified, and the push must be green
    before any summary or conclusion is published; a fatal push-verification error
    (authentication or permission failure, a rejected branch, divergent history, an
    unreachable remote, an unreadable remote head) is reported to the user immediately,
    never deferred. Every FIX-LOG entry carries one **Verification** line naming local
    work, push and CI separately.

## Project map

Swordfish FM is a native C++ application using FOX 1.6 and X11, built with
Autotools. `src/main.cpp` handles startup; `src/XFileExplorer.cpp` owns the main
window and toolbars; `src/FilePanel.cpp`, `src/FileList.cpp`, `src/DirPanel.cpp`,
`src/DirList.cpp`, and `src/Places.cpp` implement the browsing surfaces.
Portable packaging lives under `portable/`; user documentation is in
`docs/manual/`. Follow the existing XFE/FOX patterns and keep changes narrow.
Never hand-edit generated Autotools output such as `configure`, `Makefile.in`,
`aclocal.m4`, or generated translations unless the task specifically requires
it.

## Build and regression checks

Use a separate clean source export under `/tmp` for each configuration.
Keep `/usr/bin` before Conda in `PATH` for the polkit gettext rules. The
normal native build and suite are:

```sh
./configure --enable-debug
make
tests/run-all.sh
```

Use `./autogen.sh` when changing the Autotools inputs. Direct `./configure`
from a fresh checkout must work without it. Repeat with `--enable-release`
before closing each package. See [tests/README.md](../tests/README.md)
for dependencies, captures and focused checks, for example:

```sh
tests/run-search-window-regression.sh
tests/run-folder-expansion-regression.sh
tests/run-theme-workflow-regression.sh
SWORDFISH_TEST_WM=1 tests/run-custom-actions-ui-regression.sh
tests/run-portable-profile-regression.sh
```

The optional first argument is the configured native build directory for
this checkout, not an installed theme. The folder test uses checkout icons.
Run GUI suites serially without competing builds. Record exit status, timing
scale and unavailable fixtures, not just PASS lines. Do not opt in to the
sudo root-window test unattended.

Some Codespaces may have the libarchive runtime but lack `libarchive-dev` and
its pkg-config metadata. If a previous session extracted development files to
`/tmp/swordfish-build-deps/root`, verify that the directory still exists before
using it. For builds/tests in that case, set `PKG_CONFIG_PATH`, `CPPFLAGS`,
`LDFLAGS`, `LIBRARY_PATH`, and `LD_LIBRARY_PATH` to its matching `usr/lib` and
`usr/include` paths. Do not install system packages or assume temporary files
survive Codespace replacement without user approval.

## Portable test build and download

`portable/build-portable.sh` builds an AppDir-style bundle using Docker and
internet access. It defaults to `build/Swordfish-Portable` and creates a sibling
`.tar.gz`; use a unique test output name under `build/` to avoid overwriting
another build. The output directory must remain under `build/`. `JOBS` can limit
parallel compilation. See `portable/README.md` for supported architectures,
base images, and prerequisites.

Every bundle ships a plain-language tester guide as `TEST-PROCEDURES.txt` in its
top level, copied from `docs/testing/TEST-PROCEDURE.txt` (or the file named by
`TEST_PROCEDURE=`). Write it for non-technical testers — no issue codes, commit
ids, file paths or audit vocabulary — with what to try, what to look for and how
to report; update it for every build. The build fails if the guide is missing or
empty, so a distributed bundle always carries its own instructions.

For a download, stage only the intended archive and checksum in a dedicated
`build/download/` directory, not the whole `build/` tree. Start a temporary
server bound to `0.0.0.0` on an unused port, then forward that port as **Private**
in the VS Code Ports view. Share the forwarded download URL and checksum with
the user. Do not make a port public unless the user explicitly requests public
access. Stop the server when the download window is over; the archive itself is
an untracked build artifact unless the user asks to store it elsewhere.

## Current work context

**Branch:** `portable-layout` (the RC audit and the local test builds happen here; the earlier
render-engine overhaul work remains documented below).

**Session checkpoint (31 December 2026 — the six Highs closed, second local build pending):**
All six open Highs are fixed, verified and pushed, plus the three rendering items the owner reported from
testing the first build.

1. **WP-10 Stage B/C — H-38, H-39, H-46** (commit `a40f067c`): the stored screen resolution is repaired at
   startup and the menu painters cannot divide by zero (fail-before `Floating point exception`, `exit 136`); a
   combo box builds one context menu, reuses it and frees it with itself (fail-before: root window count
   `1301 -> 1316` over three right-clicks); the Thumbnails view frees the hidden chain items before the item
   array is cleared (fail-before: `4646216 bytes kept per directory change` with 400 hidden files). Three new
   cases in `tests/lifetime-regression.cpp`.
2. **WP-11 — the settings backup and restore rewritten** (commit `43ed2232`) to the owner's four steps: copy the
   settings folder, give the copy a number, prune the oldest backup of ours, restore the chosen backup over the
   settings. H-19, H-20, H-21 and the coupled Mediums and Lows (M-111, M-112, M-115 to M-120, M-200, L-080,
   L-081) close with it. Six backup cases in `portable-profile-guard-regression`; 36 cases and the 24 Python
   profile tests pass.
3. **T-01 to T-03 — the Thumbnails view and the preview pane** (commit `3f09f1cd`), from the owner's testing:
   the Thumbnails view has its own baseline (96/128/192/256) in the View menu and in Preferences -> Appearance,
   the zoom scales that baseline as a fraction, the icon size and DPI no longer change it, small images are
   scaled to fill their cells, and the pane preview fills the image label up to 512 px and follows the pane on
   every resize. `T-03` needs the owner's visual confirmation on build 2.
4. **The second local test build is cut:** `0.0.5-rc1-fix2.20261231-2337` - release configuration 0 warnings,
   portable bundle built in Debian 10 buster (glibc 2.28), artifact
   `build/Swordfish-Portable-0.0.5-rc1-fix2.20261231-2337-amd64.tar.gz` (86,931,359 bytes, SHA-256
   `e9713d9f…`) with tester notes beside it. The owner is testing it. The full suite also caught a segfault in
   the first H-46 fix (reworked so the list owns the hidden items) and an obsolete `custom-actions-ui`
   thumbnails expectation (corrected; that suite passes on its own).
5. **At the start of the next task, ask the owner for his test result on build 2** (`0.0.5-rc1-fix2.20261231-2337`):
   he is testing it and will report. His findings for the Thumbnails view (T-01/T-02), the preview pane (T-03) and
   the rewritten Backup page are the input for the next package. CI is confirmed for that label: run `53046919229`
   (commit `71294558`) is `completed` / `success` in both jobs, so nothing is left to verify on CI.
6. **Then:** the remaining Mediums and Lows in the audit's package order, with `TODO.md` as the live list of what
   is open and unverified.
7. **T-05 fixed, R11-R13 added, T-03 fixed** (1 January 2027): Copy Path worked only once per session
   (`clipboard_type` was set before `acquireClipboard()`, and FOX's `onClipboardLost` on a self re-acquire wiped
   it); the type is now set after the acquire in all six handlers (commit `fb712115`). Tracing it to the M-025 fix
   (`add07b8f`) added three verification rules - **R11** (fail-before applies to the fix, not only the defect),
   **R12** (repeat-state: a test for state that survives an operation performs it at least twice in one session)
   and **R13** (pin the framework contract) - in `.clinerules` section 2, `AGENTS.md` and `FIX-PLAN.md` section 2
   (commit `779af5cc`; *Native regressions* run `102` is `completed`/`success`). The preview pane now fills its
   area up to the 512 px ceiling (`SidebarFrame::layout` sized the overlay at 190 px; it is now
   `FXMIN(552, FXMAX(60, height - 120))`), with a fail-before/pass-after case in the lifetime suite (commit
   `474b582d`). Debug and release full suites are 24/25 each, the single failure in each being the known RA-04
   `folder-expansion` 150 ms timing flake.
8. **Third local test build cut** (2 January 2027): `0.0.5-rc1-fix3.20270102-1350` - the label is in
   `configure.ac` (commit `1a53010a`, `configure` regenerated with `./autogen.sh`), the tester guide was
   rewritten for this build (commit `a8ac32c8`) to cover the copy operations **done twice**, the thumbnail
   size in its **three places** and the **independence** checks, and the release configuration built in a
   clean `/tmp` tree from `a8ac32c8` with `EXIT:0` and **0 warnings**. Focused suites pass (`lifetime`
   `LIFE_EXIT:0`, `search-window` `SW_EXIT:0`, `custom-actions-ui` `CAU_EXIT:0`). Artifact
   `build/Swordfish-Portable-0.0.5-rc1-fix3.20270102-1350-amd64.tar.gz` (86,940,089 bytes, SHA-256
   `b6e78b1f…`); the binary reports `swordfish version 0.0.5-rc1-fix3` and its `TEST-PROCEDURES.txt` is
   byte-identical to the source guide. CI run `116` on `649ca81a` is `completed`/`success` in both jobs. It
   carries T-01 to T-04 and the T-05 fix. **Not a tag and not a
   release.**
9. **Next:** ask the owner for his report on `0.0.5-rc1-fix3.20270102-1350` - the copies done twice, the
   thumbnail sizes in the three places, the independence checks and the preview pane. Then **T-06**
   (startup/restart up to 47+ s) in a **session of its own**, because it needs measurement of the two
   hotspots (`custom-actions-built`, `tabs-restored`) before any design. The `UTF8_STRING` item is still
   recommended for removal, not yet confirmed by the owner.


The reduced RC audit the owner asked for is complete through Stage 1 (Tier-1 items 6 to 9 plus the evidence
manifest), and it produced the local test build he asked for.

1. **Verified by reading the current code, not the diffs:** item 6 (`c6c9fe78`, M-201 - the archive cache is
   removed only by the process that created it, and `xf_runst`'s child leaves with `_exit`; **RA-11** records that
   the guard is a single pid and no fork-without-exec child creates a cache); item 7 (`a45edf20` - the
   target-inside-source refusal is loud, reached by every entry point including the transfer worker, and matches on
   `(st_dev, st_ino)`, the pairing the H-41 correction adopted); item 8 (the five transfer and containment
   refusals - loud and leak-free; **RA-12** records that `3d5f8f82`'s "unconfirmed" heuristic can report a
   completed copy as failed); item 9 (`b63a02f2`, M-057 - mechanical, `DirItem` carries both `FXDECLARE` and
   `FXIMPLEMENT`). **Twelve findings in the pass: RA-01 and RA-06 fixed with regression tests, RA-02 to RA-05 and
   RA-07 to RA-12 recorded.**
2. **Local test build `0.0.5-rc1-fix1.20261231-2009`**: `configure.ac` carries
   `AC_INIT([swordfish],[0.0.5-rc1-fix1])` (commit `aa240627`) so `swordfish --version` identifies the build; the
   release configuration built with **0 warnings**, and `portable/build-portable.sh` produced
   `build/Swordfish-Portable-0.0.5-rc1-fix1.20261231-2009-amd64.tar.gz` inside Debian 10 buster (glibc 2.28),
   86,927,682 bytes, SHA-256 `b1c16d71bb261671edced0145a57cb44dd27bd0cb09241b558cc98b56d25f319`, with tester notes
   beside it. **Not a tag and not a release.**
3. **Suites:** debug configuration **25 of 25**; release configuration **24 of 25**, the single exception being
   `folder-expansion`'s own 150 ms single-event assertion (**RA-04**: the release build measures 140-148 ms with
   this machine idle and 158-275 ms with any concurrent activity - including the agent's own probing - so that
   check measures machine headroom; the budget stays by the owner's decision, and CI passes it consistently).
   CI for the label commit: run `53015532622`, **both jobs completed and successful** - `regressions (release)`
   and `regressions (debug)`. CI's release job ran the same suites, including `folder-expansion`'s timing
   assertion, and passed them.
4. **Next, in order:** close the six open Highs - **H-38, H-39, H-46** (WP-10 Stages B and C) and **H-19, H-20,
   H-21** (WP-11 backup and restore) - then cut the **second local test build**, and run the harness stage after
   the owner's test round on this build. `docs/audit/RC2-TEST-CHECKLIST.md` lists the six open Highs so a test
   round is honest about them; `docs/audit/RC-MANIFEST.md` holds the per-commit evidence levels.

**Session checkpoint (27 December 2026):**
The render engine overhaul and layout bug fixes are committed:
1. `src/FileList.cpp`: Decoupled background polling (FUSE every 3 s, normal every 30 s)
   from unsolicited viewport invalidation by tracking `itemsChanged`.
2. `src/IconList.cpp`: Fixed viewport gutter clipping leak in `IconItem::drawDetails`.
3. `src/IconList.cpp` & `src/IconList.h`: Implemented native off-screen double-buffering
   via `FXImage` backbuffer in `IconList::onPaint()`, blitting atomically via `screenDc.drawArea()`.
4. `src/FilePanel.cpp`: Fixed narrow-pane tab bar layout by setting `HSCROLLER_NEVER | VSCROLLER_NEVER`
   and proper button height on `tabscroll`, preventing horizontal scrollbars from stealing vertical space
   and compressing tab labels.
5. `src/TabButtons.cpp`: Added automatic scroll-into-view for the selected tab in `setCurrentTab()`.
6. `src/Transfer.cpp`: Throttled transfer progress refresh to 1000 ms and isolated notifications to
   only refresh panels that are actually displaying active destination directories.

**User validation & active status:**
- Verified by user on `Swordfish-Portable-0.0.5-rc1+test.20261227-0018-doublebuf-amd64` and `1448`:
  - **No flicker at rest**: Idle flicker completely eliminated.
  - Gutter text leak resolved.
  - Resize tearing significantly improved.
  - Narrow-pane layout: no top scrollbar.
  - Copy refresh isolation: confirmed passing.
  - Archive filename parsing: confirmed passing.
- Feedback fixes delivered in `Swordfish-Portable-0.0.5-rc1+test.20261227-1821-tab-and-scrollbar-fixes-amd64`:
  1. Restored full vertical baseline height to tab strip (`tabscroll`) so tab labels/buttons and descenders (`p`, `g`, `y`) are completely unclipped.
  2. Increased tab frame separation padding by 1 pixel (`hspacing = 3`).
  3. Increased rounded upper corner radius on tab frames from 4 to 5 with smooth curve points.
  4. Enhanced scrollbar contrast across all light and dark themes (recessed trough, elevated/distinct thumb, and embossed 3-dash grab handle).
  5. Inactive pane activation on tab click and remote GVFS/Samba permission error bypass retained and verified.
- **Delivered (`moderncontrols.cpp` & WP-05 transfer engine items):**
  - Refined `moderncontrols.cpp` (`FXScrollBar::onPaint`): checks `getApp()->getBaseColor()` for theme luminance. In dark themes where `scrollbarcolor` is medium/light (e.g. `Gray-Blue` with `#9CBACD`), sinks the trough track to match the container frame (`0.80 * baseColor` ~ `RGB(28, 38, 48)`), allowing the light thumb slider (`RGB(156, 186, 205)`) to stand out boldly with a distinct 4.5:1 contrast ratio.
  - Addressed M-014: `File::rename` now verifies `destination == target` before setting `overwritten = true`; conflict Rename to keep both no longer blocks Undo. `Transfer.cpp` records the final chosen destination for worker moves.
  - Addressed M-186: `File::chmod` and `File::chown` no longer evaluate `!fileonly` when `rec == false`, and `Properties.cpp` disables recursive filter options when non-recursive.
  - Addressed L-008: Transfer lock directories now use `xf_transferLockRoot()` under `XDG_RUNTIME_DIR` / `/run/user/<uid>` rather than world-accessible fixed `/tmp`.

**Session checkpoint (28 December 2026):**
WP-06 Stage 1 (Trash & Restore transactions: H-14, H-13, H-10, M-024, M-028, M-202, L-023, L-159) is completed and verified:
1. `src/xfeutils.cpp` (`xf_create_trashinfo`): Made `.trashinfo` metadata writes atomic and transactional with verified writes, `fflush`, `fsync`, and cleanup on error.
2. `src/FilePanel.cpp` & `src/DirPanel.cpp`: Gated move-to-trash on successful sidecar creation, and unlinked `.trashinfo` if payload move fails or is cancelled (H-14).
3. `src/File.h` (`File::frestore`): Added named restore entry point passing `restore = true` to `fmove`, preventing directory nesting when destination directory exists (H-13).
4. `src/FilePanel.cpp` (`onCmdInlineRename`): Bound source path to physical path via `l->getItemPathname(index)` when in trash, resolving drive trash inline rename path reconstruction (H-10).
5. `src/FilePanel.cpp` (`onCmdFileRestore`): Re-enabled list periodic refresh on restore dialog cancel (M-024).
6. `src/xfeutils.cpp` & `src/xfeutils.h` (`xf_renametrashinfo`): Renamed `.trashinfo` sidecars when renaming items within Trash, avoiding loss of restore metadata (M-028).
7. `src/xfeutils.cpp` (`xf_create_trashpathname`): Separated basename from directory before appending `_N`, preventing directory path corruption for names with underscores (M-202).
8. `src/FileList.cpp` (`listItems`): Handled duplicate trash name extension and file binding recovery across drive and home trashes (L-023).
9. `src/xfeutils.cpp` (`xf_deltime`): Fixed timestamp timezone parsing by removing hardcoded hour adjustment and setting `tm_isdst = -1` (L-159).
10. `src/DirList.cpp` (`listChildItems`): Switched tree tooltip deletion dates to read from `.trashinfo` metadata via `xf_readtrashinfo`.

**CI regression fixes (28 December 2026):** both native regression jobs failed on
`1c445c49`. Fixed in the next commit: (1) a product regression where a panel showing
the copy destination never refreshed, because `targetParents` recorded only the
parent of the stored target (`src/Transfer.cpp`); (2) the `folder-expansion`
M-202/M-028 fixtures now use the registered `homeTrash` and clean up their duplicates;
(3) the `search-window` `gio` stand-in accepts staged MTP commands. A GitHub-like
container ran `tests/run-all.sh` with 18 suites passed and `command-link` unavailable
only because its Docker client (API 1.52) cannot reach the host daemon (API 1.41).

**Session checkpoint (28 December 2026 — WP-06 Stage 2):**
WP-06 Stage 2 (Clipboard & Selection Encoding: H-11, H-30, H-44, M-021, M-025,
M-046, M-049, M-054, M-059, M-074, M-075) is completed and verified:
1. `src/xfeutils.cpp` (`xf_filetouri`): returns `"file://" + xf_encodeuripath(file)`,
   escaping `#`, `?`, space and `%` exactly once; the five producers that wrapped it
   in `FXURL::encode(...)` now call it directly (H-30). `FXURL::encode` is unchanged
   for the Places and Trash encodings.
2. `src/FilePanel.cpp` & `src/DirPanel.cpp` (`onCmdPaste`): the headerless
   `xfelistType` list resolves a fresh local operation defaulting to Copy (H-11).
3. `src/xfeutils.{h,cpp}` (`xf_clipboardlist`) + both panels' `onClipboardRequest`:
   the GNOME header is serialized into a local buffer, so one format request no
   longer mutates another (M-021, M-046); the KDE flag branch returns handled.
4. `src/xfedefs.h` (`NO_CLIPBOARD`) + both panels' `onClipboardLost`: a lost
   clipboard clears the internal operation (M-025).
5. Both panels' `onCmdCopyCut`: adding to a non-empty clipboard keeps the
   established operation (M-049).
6. `src/DirPanel.cpp` (`onClipboardRequest`): removed the plain-text `mid(0, len-2)`
   truncation (M-054).
7. `src/DirList.cpp` (`onDNDDrop`) + `xf_uritopath`: LF/CRLF line parsing with
   percent decoding (M-059).
8. `src/foxhacks.cpp`: `fxrecvdata` discards a stalled/truncated INCR transfer
   (H-44); `fxsendrequest` matches the outstanding selection/target (M-074);
   `dispatchEvent` retires offered types with their ownership before the loss
   callback (M-075).
9. New `tests/clipboard-regression.cpp` and `run-clipboard-regression.sh`, wired
   into `tests/run-all.sh`; `search-window` and `folder-expansion` fixtures updated
   for the single-encoding contract.

**Session checkpoint (29 December 2026 — WP-06 Stage 3, H-15):**
`File::rename(source, target, FXString* resolvedTarget = NULL)` now reports the
destination it actually used (empty on Skip, the numbered name after a Rename),
following the `fmove`/`frestore` convention. `FilePanel::onCmdInlineRename`
retargets a search row only when a destination came back, selects that path and
updates the trash sidecar for it; `FilePanel::bulkRename`, the context-menu
rename and `DirPanel::onCmdDirMan` use the same out-parameter. Three cases in
`tests/filename-identity-regression.cpp` drive a real search `FileList` through
Skip, Cancel and Rename.

**Session checkpoint (29 December 2026 — WP-06 Stage 3, H-16):**
`src/xfeutils.{h,cpp}` adds `xf_createnewfile(path, errcode)`
(`open(O_RDWR|O_CREAT|O_EXCL, 0666)`, umask applied by the kernel, `EEXIST` for
an occupied name); `FilePanel::onCmdNewFile` and `FileSelector::onCmdNewFile`
(`src/FileDialog.cpp`) use it instead of the existence check plus `fopen("w+")`
plus `chmod` by pathname. `tests/filename-identity-regression.cpp` adds four New
File cases (the race is injected with `-Wl,--wrap=open`/`--wrap=fopen`, added to
`tests/lib/regression.mk` for this suite) and runs them before the H-09 block.
Commit `44df3bab`; CI run `52506548130` for the H-09 commit `e3148168` passed
debug and release.

**Session checkpoint (29 December 2026 — WP-06 Stage 3, H-09):**
1. `src/FileList.h` (`FileItem`): exact `itemName` and `itemPath` are kept next to the
   displayed label; the search-only `searchPath` was renamed `itemPath`.
2. `src/FileList.cpp`: `listItems` fills both, matches an old row by exact identity
   (the tab-stopping `fileequal` helper is removed) and substitutes tabs in every
   displayed field; `getItemFilename`/`getItemPathname`/`getItemFullPathname` read the
   exact members; the search-list label loop bound now covers the pathname column.
3. `src/IconList.{h,cpp}`: new overridable `inlineItemName(index)` identity hook used by
   `placeInlineEditor`/`startInlineEdit`; `FileList` overrides it with `getItemFilename`.
4. `src/FilePanel.cpp`: `bulkRenameFolderItem` and `onCmdPkgInstall` use `getItemFilename`.
5. New `tests/filename-identity-regression.cpp` + runner, wired into `tests/run-all.sh`.

**Local environment note (updated 30 December 2026):** the host now has the full
build and test toolchain. Installed on 30 December: `librsvg2-dev`, `librsvg2-bin`,
`libpoppler-glib-dev`, `libraw-dev`, `ffmpegthumbnailer`, `openbox`,
`libarchive-dev`, `valgrind`, `clang-tidy`, `cppcheck`, `ccache`, `lhasa`,
`unace`, `arj`, `ncompress`, `lzip`, `lz4`, `devscripts` and `lintian`; `strace`
6.8 with `--kill-on-exit` was built into `~/.local/bin` (the distro 6.1 lacks the
option) and `~` is now mode 700. `libarchive-dev` makes the
`/tmp/swordfish-build-deps` staging and `/tmp/swf-env.sh` unnecessary, and
`./configure --enable-debug && make` builds `src/swordfish-preview` for real, so
the preview suite runs locally. The remaining host-specific suite failures are
recorded in the session checkpoint below.

**Session checkpoint (29 December 2026 — WP-06 Stage 3, H-18):**
`FilePanel::onCmdMediaDownload` now snapshots the selected media rows as stable
`(name, pathname)` pairs before the Download destination dialog; after it, each
stored path is resolved with `RemoteDirectory::mediaLink(path)` (which
re-resolves the stream address from the current listing) and skipped when the
file is no longer listed, so a listing rebuilt while the dialog is open can no
longer queue a different file or index an invalidated row.
`tests/folder-expansion-regression.cpp` adds an H-18 block (a
`MediaDownloadRebuild` responder rebuilds the rows while the dialog is open); it
fails on frozen baseline `69b03c20` (`FileList::getItemFilename: index out of
range.`) and passes on the fix. The folder-expansion fixture's interposed
`fopen`/`setmntent`/`unlink` now test `text()` before `empty()`, so libselinux's
dynamic initializer no longer crashes the suite locally. Stage 3 is complete:
**109 of 470 addressed, 361 remain.** Committed as `9f405670` and pushed
(verified); CI *Native regressions* run `52540810123` passed debug and release.


**Session checkpoint (29 December 2026 — WP-06 Stage 3 CI clean):**
GitHub run `52530026022` on `64a221d6` passed `regressions (debug)` and
`regressions (release)`. `64a221d6` contains H-09 (`e3148168`), H-16 (`44df3bab`),
H-15 (`553e97a4`) and two test-only corrections: `ce4a75e3` (MessageBox wraps the
message) and `64a221d6` (`squashSpaces`, because in release the label breaks inside
the word `already e\nxists`). Both were reproduced in the `swf-ci-deps` container
with `tests/run-all.sh`; job logs are not readable anonymously (403), so the
container is the way to diagnose a CI failure. `8c7b793f` added the bounded-wait and
poll-cap rule (`.clinerules` section 6).

**Session checkpoint (29 December 2026 — WP-06 closure):**
WP-06 (Trash, Restore, rename, New File, clipboard; 23 issues) is **closed**.
All 23 are addressed and verified (H-09 H-10 H-11 H-13 H-14 H-15 H-16 H-18
H-30 H-44 M-021 M-024 M-025 M-028 M-046 M-049 M-054 M-059 M-074 M-075 M-202
L-023 L-159); **109 of 470 addressed, 361 remain**. From `a734f468` exports:
`--enable-debug` and `--enable-release` both built clean (`EXIT 0`, **0
warnings**); the full suite reproduced in the `swf-ci-deps` container passed
**19/21 on both configurations** (2 container-only unavailabilities:
`system-integration` and `command-link`; both pass in GitHub CI runs
`52540810123` and `52530026022`). Independent review of the whole WP-06 diff
found no defects. Local-host environment failures (missing preview/rsvg/openbox
tools, baseline-reproduced archive/theme assertions, a 154–167 ms folder-event
overrun on the loaded desktop) are recorded in the
[closure record](audit/FIX-LOG.md#wp-06-closure-29-december-2026).

**Session checkpoint (29 December 2026 — WP-07 closed):**
WP-07 (Properties, H-07/H-08) is **closed**. `File.h` adds `ChmodOp`;
`File::chmod`/`rchmod` now apply the marked mask against each item's own mode, so
a recursive Add/Clear keeps unrelated bits (only Set assigns an identical mode).
`onCmdAcceptMult` now runs chown only when the owner/group changed or
recursively, and chmod only when `(mode != orig_mode) || recursive`, so an
unchanged multi Accept writes nothing. New `tests/properties-regression.cpp`
(+ `run-properties-regression.sh`, wired into `run-all.sh`) fails on frozen
baseline `69b03c20` and passes on the fix. Clean debug and release builds (0
warnings); the full suite in the `swf-ci-deps` container passed **20/20 on both
configurations**; GitHub *Native regressions* run `52563151549` (`4803e899`)
passed debug and release. Independent review found no defects. **111 of 470
addressed, 359 remain.** See the
[closure](audit/FIX-LOG.md#wp-07-properties-recursive-permission-bits-and-unchanged-multi-accept-29-december-2026).

**Session checkpoint (29 December 2026 — WP-08 closed):**
WP-08 (fixed buffers and in-place C string edits) is **closed**; all six issues
addressed. `xf_pathsize` takes `const char*` and builds child paths in an
`FXString`; `xf_substitutecase` builds the result in a growable string and the
unsafe `xf_replacestring` is removed; every history-row copy passes the row
size; `ColorWell` frees the returned buffer; `FXString::vformat` sizes exactly
with `vsnprintf`/`va_copy`; the chunked media decoder parses a bounded unsigned
size and streams each chunk. New `tests/buffer-safety-regression.cpp` (+ runner,
wired into `run-all.sh`) and an extended `tests/network-discovery-regression.cpp`
fail on frozen baseline `69b03c20` (H-31/H-32/H-33/M-080/M-187) and pass on the
fix. The full suite in the `swf-ci-deps` container passed **21/21 on both
configurations** (2 container-only unavailabilities), and GitHub *Native
regressions* run `52590494898` (`a3fad9c7`) passed debug and release. H-34 is
verified by review (a runtime reproduction needs a native colour selection).
**117 of 470 addressed, 353 remain.** See the
[closure](audit/FIX-LOG.md#wp-08-fixed-buffers-and-in-place-c-string-edits-29-december-2026).

**Session checkpoint (30 December 2026 — WP-09 Stage A, H-29):**
`src/NetworkDiscovery.cpp` (`dechunk`) validates the chunk size line (hexadecimal,
at most 16 digits, chunk extensions after `;` ignored), compares the remaining
bytes without adding to the offset, requires forward progress and CRLF framing, and
caps the decoded total at `MAX_REPLY`; `parseMetadataReply` and `httpBody` report
an invalid chunked reply instead of silently using an empty body.
`tests/network-discovery-regression.cpp` adds `hostileChunkSizes()` (nine cases,
including a 64-bit size, a decoded body beyond `MAX_REPLY` and a legal chunk
extension). R1: frozen baseline `69b03c20` aborts at the `MAX_REPLY` case
(exit 134); the fixed debug tree passes the suite (`EXIT:0`, 0 warnings).
`6fe1be0a` is pushed and verified (*Native regressions* run `52737929443`,
both jobs `success`). H-45 remains in Stage A. The user's decisions for Stage C are M-043 option A and M-201 option A.
The scope check-in rule (`f2b464d7`, CI run `52737113203` completed with both
jobs `success`) is now part of the start-of-session procedure.

**Session checkpoint (30 December 2026 — WP-09 Stage A, H-25):**
`src/xfeutils.{h,cpp}` adds `xf_newwindowcommand(program, directory, bookmark)`,
which quotes the program and the folder once for `/bin/sh`; the places, mounts and
bookmark New Window handlers in `src/DirPanel.cpp` share one `openSwordfishWindow`
helper that launches the running `execpath` through `runcmd`, and
`XFileExplorer::onCmdNewWindow` uses the same command, so a folder name with spaces
or shell metacharacters can no longer change the arguments or run as shell syntax.
R1 probe: the frozen command form passed two arguments to the stub and executed the
injected `touch`. `tests/launch-error-regression.cpp` adds both cases (focused
debug run `EXIT:0`, 0 warnings). `b8be1b6c` and `d0df890c` are pushed and verified.
H-45 remains in Stage A. The scope check-in rule's CI run `52737113203` completed
with both jobs `success`.

**Session checkpoint (30 December 2026 — WP-09 Stage A, H-45; Stage A complete):**
`src/startupnotification.cpp` no longer gives a launched command an unlinked
`mkstemp` file as its standard error. The child's stderr goes to a bounded pipe
(capacity reduced to `MAX_LAUNCH_ERROR`, 8192, where the kernel allows) whose read
end is drained when the command is harvested and whose write end is non-blocking,
so a flooding child neither blocks nor accumulates temporary storage;
`handleCommandExit` reports the retained text. No event source is registered with
the application. R1 probe: the baseline mechanism retained 400,400 bytes of a
400 KB flood, the fixed one at most 8192. The first implementation drained the pipe
with a FOX input handler and failed *Native regressions* run `52741697765`
(`folder-expansion`, `search-window` and `theme-workflow` aborted in the
`swf-ci-deps` container, and passed on the pre-WP-09 tree `f2b464d7`); removing the
event source (`7fc16de7`) made the same three suites pass in the container.
`tests/launch-error-regression.cpp` adds the flooding-child case (focused debug
run `EXIT:0`, 0 warnings). `451f41d2` and `7fc16de7` are pushed and verified; *Native regressions* run
`52748787391` on the correction completed with both jobs `success`.
**WP-09 Stage A (H-25, H-29, H-45) is complete**; Stage B (H-27, H-28) is next.

**Session checkpoint (30 December 2026 — local test environment completed):**
After the package install and the host fixes above, a clean reconfigure and build
without the `/tmp` staging (`./configure --enable-debug && make`, 0 warnings)
produced a real `src/swordfish-preview`, and `tests/run-all.sh` on an otherwise
quiet host passed **20 of 23 suites**. Newly passing locally: `preview` (real
preview worker), `system-integration` (private home chain after `chmod 700 ~`),
`archive-folder` (system `libarchive-dev` instead of the `/tmp`-staged copy) and
`portable-profile`'s `strace` cases. Three failures remain, all host-specific and
none a product regression (CI run `52748787391` and the `swf-ci-deps` container
both pass them):
1. `folder-expansion` (exit 134) — `folder-expansion-regression.cpp:662`
   `pump(): Assertion 'elapsed < limit' failed` after
   `UI event took 167 ms (limit 150 ms)`: the documented event-timing overrun on
   this desktop.
2. `portable-profile` (exit 1, 23/24 tests pass) —
   `test_retired_icon_themes_are_replaced_silently`: this host has 87 system icon
   themes, and the retired-theme migration prefers an installed system theme with
   the same name, so the profile ended with `iconpath=/usr/share/icons/Papirus`
   instead of the bundled `bundle:icons/GNOME-Human` the test expects.
3. `theme-workflow` (exit 134) — `theme-workflow-regression.cpp:2292`, the same
   migration block: `migrateRetiredIconTheme` (`src/icons.cpp:377`) deliberately
   selects an installed system theme whose id matches the retired name before
   falling back to the bundled default, and this host has `gnome-human`,
   `gnome-brave`, `gnome-dust`, `Obsidian`, `Obsidian-Aqua` and `Papirus*`
   installed.
Items 2 and 3 are environment-sensitive test expectations rather than product
defects; whether to make those fixtures host-independent is a decision for the
user.

**Session checkpoint (30 December 2026 — S20-001 icon theme rule):**
A new defect outside the 470 was fixed with the user's approval. Swordfish ships its
own icon themes for a uniform UI: a fresh profile starts on the built-in default
(GNOME-Human), an upgrade keeps the saved choice, and a profile copied to another
machine keeps the saved choice when that machine has it (including an installed
theme recorded as `<name>-system`) or otherwise adopts the built-in default while
keeping the saved value. `migrateRetiredIconTheme` (`src/icons.cpp`) previously ran
its installed-theme name match for every retired/unavailable reference, so a
retired built-in name could become the system theme of the same name; the match is
now restricted to the recorded installed-theme form. The unavailable-theme message
is split by severity: a brief, non-modal, self-closing notice
(`XFileExplorer::showNotice`, a small `NoticeWindow`/`FXTopWindow` subclass that
closes itself after six seconds) instead of an error box, with the modal errors kept
for a theme whose icons cannot load and for a broken install. It names the theme
that was configured, because `main.cpp` reads `SETTINGS/iconpath` before
`loadAppIcons` replaces an unavailable theme. Screenshot evidence is in the
untracked `build/icon-notice-20261230/` (`notice-dark-default.png` verified); the
light and narrow variants are still outstanding because the fixture did not apply
its `theme_name`/`width`/`height` keys. Committed as `b9878021` and pushed (remote
head verified); *Native regressions* run `52777893994` completed with the
`regressions (debug)` and `regressions (release)` jobs both `success`. Tests updated in
`tests/theme-workflow-regression.cpp` (host-independent guard plus the kept-choice
case) and `tests/portable-profile-ui-regression.py` (absent vs present cases); both
suites pass locally. Note for future fixtures: `themeRoots()` always scans
`/usr/local/share/icons` and `/usr/share/icons`, so a fixture cannot isolate the
host's themes by environment alone. Not part of WP-09; the 470 totals are unchanged
(120 addressed, 350 remaining).

**Session checkpoint (30 December 2026 — WP-09 Stage B, H-27):** SMB and keyring
credentials no longer appear in any process argument. `FilePanel::resolveNetworkPath`
built every GVFS/keyring helper as a shell string for `popen`
(`printf '%s\n' <password> | gio mount <uri>`, `printf '%s' <password> |
secret-tool store ...`), so the password sat in the parent `/bin/sh -c "<string>"`
command line and was readable through `ps`/`/proc/<pid>/cmdline`. New
`xf_runargvoutput(argv, input, seconds)` in `src/xfeutils.{h,cpp}` runs a program from
an explicit argument vector with no shell (`timeout -k 2 N` keeps the time limit),
feeds the caller's `input` through a private pipe to the child's standard input, and
captures stdout+stderr; all six helpers use it now, so no credential and no
server/share name is parsed by a shell. `xf_restorehostenv()` was extended to restore
the whole host environment (`LD_LIBRARY_PATH`, the `XDG_*` set, `GIO_MODULE_DIR`) and
to clear the bundle's `SWORDFISH_*` variables, matching `xf_hostcommand()`; without
`GIO_MODULE_DIR` an exec'd helper kept the bundle's override. `SIGPIPE` is blocked
while the credential is written (a helper that exits without reading must not kill the
GUI), and `SIGCHLD` is blocked for the duration of each helper so the harvester cannot
reap it before its status is read. The `gio` stand-in records its arguments, its
standard input and its parent's command line; the suite's `smb://bob:password@...`
case asserts the password is in neither. R1 probe: baseline parent command line
contains the secret (1 match), fixed one does not (0 matches). Local
`tests/run-folder-expansion-regression.sh` passes with `EXIT:0`, all cases PASS,
longest GUI event 141 ms, 0 warnings. Two rejected designs are recorded in
`docs/audit/FIX-LOG.md`: re-registering the FOX harvest target around the helper
crashed inside `FX::FXApp::removeSignal` (gdb backtrace captured), and restoring only
the library path left `GIO_MODULE_DIR` from the bundle in the helper.

**Session checkpoint (30 December 2026 — WP-09 Stage B, H-28; Stage B complete):** The
portable deb no longer lets root create a folder or change ownership inside a tree the
install user can write to. `install_copy` created its staging folder with a root
`mktemp -d` and a separate `chown`, so the user could swap the empty folder for a
symbolic link and have root chown the link's target; now the staging folder is created
by the install user (`as_user mktemp -d …`) whenever they can write to the parent, and
only under a parent root alone can write (for example `/opt`) does root create it and
hand it over with `chown -h` plus a real-directory check. The rename into place and the
removal of an older copy run as the user when their parent allows it (new
`user_writable` and `remove_tree` helpers). The `/opt` wording in
`packaging/deb-portable/README.md` was corrected.
`tests/run-portable-deb-regression.sh` wraps `chown` and `mktemp` in its container,
installs again and asserts root never chowns inside the user's folder, that the staging
folder was created by the user and that the installed copy is entirely user-owned. R1:
packages built from the baseline and the fixed `postinst` behave differently — the
baseline prints `FAIL: root changed ownership inside a folder the user can write to
(H-28)` and exits 1, the fixed one prints the matching PASS and exits 0. The H-27
checkpoint also had to be corrected: extending `xf_restorehostenv()` broke
`custom-actions-ui` (`checkLaunchEnvironment`) in *Native regressions* run
`52788879742`, so only the network helper now gets the host environment, through an
`env` argument list; `custom-actions-ui` and `folder-expansion` both pass in the
`swf-ci-deps` container again. Committed as `e113c76b` (H-28) with the H-27 correction
`3aa9088b` and pushed; *Native regressions* run `52796780005` completed with the
`regressions (debug)` and `regressions (release)` jobs both `success`.

**Session checkpoint (30 December 2026 — WP-09 Stage C complete: M-043 and M-201):**
M-201: `removeOwnCache` now removes the archive cache only when the calling process
created it (`cacheOwner == getpid()`), and the internal terminal child started by
`xf_runst` uses `_exit(EXIT_SUCCESS)` instead of `exit()`, so a forked child can no
longer run the application exit handlers and delete the running parent's live cache.
No vendored `st/` file is edited. `tests/archive-folder-regression.cpp` adds
`checkCacheOwnership` (create the cache, fork a child that exits normally, assert the
live cache survived and is still usable); R1: frozen tree `963ceb0b` aborts at
`archive-folder-regression.cpp:689` (exit 134), the fixed tree passes the whole suite
(`EXIT:0`, 0 warnings). The M-043 checkpoint needed a CI correction after run
`52823794201` failed both jobs: `theme-workflow` simulates a Properties worker by
assigning `box->pid` directly, so the test now registers that child with `xf_ownchild`
like the component does, and `theme-workflow` passes locally. **WP-09 Stage C is
complete** (M-043 and M-201); the next package is WP-10. **124 of 470 addressed, 346
remain.** `c6c9fe78` is pushed with the remote head verified, and *Native regressions*
run `52830600432` completed with the `regressions (debug)` and `regressions (release)`
jobs both `success`.

**Session checkpoint (31 December 2026 — WP-10 Stage A, H-37):** WP-10 ("Lifetime and crash
fixes") started with Stage A, its tree/sidebar group (H-37, M-051, M-053, M-057, M-190).
H-37: `DirList::onExpandTimer` read the row found by `getItemAt` with no null check, so a
pending drag-hover expansion whose row had gone crashed instead of cancelling; it now returns
0 and leaves no timer when no directory row is under the pointer. New
`tests/lifetime-regression.cpp` (+ `tests/run-lifetime-regression.sh`, wired into
`tests/run-all.sh`) drives the pending expansion through the real timeout dispatch; R1:
frozen `32e7c5b3` segfaults (exit 139), the fixed debug tree passes (`EXIT:0`, 0 warnings).
`cacc2b0c` is pushed with the remote head verified, and *Native regressions* run
`52931519492` completed with the `regressions (debug)` and `regressions (release)` jobs both
`success`. **125 of 470 addressed, 345 remain.**
Stage A continues with M-051, M-053, M-057 and M-190. A new finding outside the 470 is
recorded in the fix log: `Makefile.am` `EXTRA_DIST` omits every test suite added since WP-02,
so `make dist` ships a test tree that cannot run; the fix needs an `automake` regeneration of
the tracked `Makefile.in` and a user decision (suggested id S20-002).

**Session checkpoint (31 December 2026 — WP-10 Stage A, M-051):** M-051 is fixed. The status
label is created as a FOX child of the status bar and `~DirPanel` deleted the bar and then the
label, so an explicit teardown of an initialized panel freed the label twice; only the bar is
deleted now, while the panel's separately owned objects are still released. The new
`checkPanelTeardown` case in `tests/lifetime-regression.cpp` locates the label through the
panel (its target is `DirPanel::ID_TITLE`), asserts the bar owns it and tears the panel down;
R1: frozen `cacc2b0c` segfaults on the teardown (exit 139) and the fixed debug tree passes
(`EXIT:0`, 0 warnings). `2ab3e0a5` is pushed. *Native regressions* run `52933212168` completed
with both jobs `success`. **126 of 470 addressed, 344 remain** at that checkpoint.

**Session checkpoint (31 December 2026 — WP-10 Stage A, M-053):** M-053 is fixed. The folder
panel's Tree, Places, Mounts, Bookmarks and sidebar context menus created their `FXMenuPane`s
with `new` and never freed them, and `appendTreeIconSizeMenu` returned `void`, so each reopened
menu retained its pane, its items and their X windows for the session. The helper now returns
the pane it creates, the four list popups delete their menu after the modal loop, and a
file-scope `MenuPaneReaper` frees the cascaded panes after the pane that holds their cascade (a
cascade's destructor clears its popup reference). New `checkContextMenuPanes` in
`tests/lifetime-regression.cpp` opens and dismisses the directory-list menu three times and
asserts the application's window count is unchanged; R1: frozen `cacc2b0c` grew from 1286 to
1385 windows (exit 134) while the fixed debug tree passes (`EXIT:0`, five cases, 0 warnings after
a clean rebuild). `04d847e1` is pushed. **127 of 470 addressed, 343 remain.** The whole-tree
sweep recorded **S20-003**; that first record was wrong for `Preferences` WP-16, `RenameDialog` WP-19,
and `TabButtons` WP-14 (all three free their pane with `delete(menu);`) and is corrected: only the
one-time `XFileExplorer` WP-15 startup panes remain and they are deferred, not in rc2 scope, while
the accumulating `appendFolderSizeMenu` callers are M-033 in Stage C.

**Session checkpoint (31 December 2026 — WP-10 Stage A, M-057):** M-057 is fixed. `DirList.h`
declared a phantom second tree-item class (`FXAPI TreeItem : FXTreeItem`, `FXDECLARE` but no
`FXIMPLEMENT` and no construction), and `createItem` cast the `DirItem` it built to that unrelated
sibling, which the whole tree API then used (95 casts). The class is removed and the tree API uses
`DirItem`, so the invalid downcasts and the missing type information are gone with no behaviour
change. Verified: the word-boundary sweep is empty, a clean `make -C src clean` debug rebuild is
`EXIT:0` with 0 warnings and 0 errors, `lifetime` passes all five cases and `custom-actions-ui`
(WM mode) passes. `b63a02f2` is pushed; *Native regressions* run `52939106702` completed with both
jobs `success`. **128 of 470 addressed, 342 remain.** Stage A has M-190
left, then Stage B (H-38, H-39).

**Session checkpoint (31 December 2026 — WP-10 Stage A complete, M-190):** M-190 is fixed.
`sidebarScaledIcons` in `Places.cpp` is keyed by the source icons the sidebar rows hold and was
emptied only when the icon size changed, so a rebuild that replaced those rows (and the custom
icon a bookmark owns) kept scaled copies of icons that no longer existed — a reused address drew
another row's icon, and the pixmaps lived for the session. `syncSidebar` now clears the shared
cache when it replaces a group's rows, and `SidebarTree::scaledIconCacheSize()` lets the new
`checkSidebarIconCache` case fill the cache through the row layout path and assert a rebuild
leaves nothing behind. R1: a tree at `222351ab` with only the accessor added reports 4 entries and
fails the assertion (exit 134); the fixed debug tree passes all six cases (`EXIT:0`, 0 warnings
after a clean rebuild). `1fe29ccb` is pushed; *Native regressions* run `52943405207` completed with
both jobs `success`. **129 of 470 addressed, 341 remain.** That closes
**WP-10 Stage A** (H-37, M-051, M-053, M-057, M-190); Stage B (H-38, H-39) is next, then Stage C,
Stage D and WP-11. The user's decisions of 31 December: **S20-003 is corrected and deferred** (only
the one-time `XFileExplorer` startup panes remain, for WP-15 after rc2; the accumulating callers are
M-033 in Stage C), and **H-41 must be fixed before the rc2 test build**. Work order from here: **H-41
as Stage D next** (its files and the tree fixtures are hot from Stage A, and it removes rc2's largest
remaining unknown earliest), then Stage B (H-38, H-39), then Stage C (H-46, M-020, M-033, M-194).
H-41's bounded fix is the visited `st_dev`/`st_ino` set plus a depth cap, which keeps symlinked
folders expandable; a symlink whose target is an archive stays a file row in the tree (archives are
browsed in the file panes through `ArchiveDirectory`), and making the tree open archives — including
symlinked ones — would be a new feature to schedule deliberately, not part of H-41.

**CI verification for the whole package (31 December 2026):** all five Stage A pushes are green
from the API, debug and release: `52931519492` (H-37), `52933212168` (M-051), `52937846545`
(M-053 and the S20-002 code), `52939106702` (M-057), `52943405207` (M-190). Run `52936367510`
(the docs-only S20-002 push) had a red `regressions (release)` job; it was examined and does not
reproduce — its only delta is documentation, the same code is green in the runs above, and a
clean `--enable-release` run of that exact commit in the `swf-ci-deps` container passed 24 suites
with only `command-link` unavailable (exit 77, no Docker daemon inside a container). It is
recorded as a transient flake with nothing to correct. Lesson for future reproductions: always
use a fresh `git worktree` directory — a stale `/tmp/swf-rel` made the first attempt test an older
tree.

**Session checkpoint (31 December 2026 — WP-10 Stage D complete, H-41):** H-41 is fixed. Expand Tree
walked the subtree under the clicked row with two mutually recursive helpers, with no visited set,
no depth limit and no cancellation, while `DirList::listChildItems` lists a symlinked directory as a
folder — so a directory whose links point back into it (`a -> .`, `b -> .`) doubled its subtree at
every level and never returned. The walk now carries a visited `(st_dev, st_ino)` set and a depth;
`exploreDirectory` refuses a directory the walk has already expanded, the clicked row is seeded and
always expanded, and `EXPLORE_MAX_DEPTH` (128) bounds a pathological hierarchy. A normal subtree still
expands to its leaves and symlinked folders stay expandable. New `checkExpandTreeCycle` in
`tests/lifetime-regression.cpp` runs the walk on the cyclic and the normal fixture inside the suite's
own directory under a 20 s alarm and a 512 MB address-space limit. R1: the pre-fix tree at `11b323d5`
segfaults on the cyclic directory (exit 139); the fixed debug tree returns in 1 ms and passes all
eight cases (`EXIT:0`, 0 warnings after a clean rebuild). `94d9719e` is pushed and *Native
regressions* run `52951891181` completed successfully. **130 of 470
addressed, 340 remain.** WP-10 still has Stage B (H-38, H-39) and Stage C (H-46, M-020, M-033,
M-194), then WP-11, before the rc2 cut.

**Session checkpoint (31 December 2026 — S20-002, distribution tarball completeness):** a
defect outside the 470, taken into this sprint with the user's approval. `Makefile.am`'s
`EXTRA_DIST` had not been extended since WP-02, so `make dist` shipped a `tests/run-all.sh`
referencing suites the tarball did not contain (`clipboard`, `filename-identity`, `properties`,
`buffer-safety`, `file-containment`, `owned-children`, `lifetime`; 14 files with their
runners). All 14 are listed now and `Makefile.in` is the `./autogen.sh` regeneration with the
matching toolchain (automake 1.16.5, autoconf 2.71), which leaves `configure` and `aclocal.m4`
byte-identical. Verified: empty missing-file sweep, a tarball with 59 `tests/` entries, a clean
`/tmp` build of the extracted tarball (`./configure --enable-debug && make`: `EXIT:0`,
0 warnings) and `tests/run-lifetime-regression.sh` running inside it (`EXIT:0`, four cases
PASS). `7e9978d4`. The 470 totals are unchanged (**126 of 470 addressed, 344 remain**).

**Next session target:** WP-10 Stage B (H-38, H-39), then Stage C
(H-38, H-39), Stage C (H-46, M-020, M-033, M-194) and Stage D (H-41 Expand Tree symlink
cycles, where the minimal bounded fix — a visited `st_dev`/`st_ino` set plus a depth cap — is
the default unless the incremental/cancellable walk is chosen), then WP-11. One issue or
coupled group per sprint with commit/push/document at every verified fix, and the promotion
tiers are confirmed before the rc2 cut.

**Session checkpoint (30 December 2026 — WP-09 Stage C, M-043):** The SIGCHLD harvester
no longer reaps with `waitpid(-1)`. A bounded registry of owned PIDs in `src/xfeutils.h`
(`xf_ownchild`, `xf_disownchild`, `xf_isownchild`, `xf_reapowned`; inline functions over
one shared static table, so no object is added to the small `swordfish-preview` link)
lets `XFileExplorer::onSigHarvest` reap only the children the application registered.
The seven harvest consumers register their child right after `fork()` and release it
when they reap it themselves (22 call sites), so a child another owner waits for keeps
its exit status. `File::mount`'s global `ChildSignalGuard` and the SIGCHLD masking H-27
added to `networkRunArgv` are both deleted — they existed only because of this defect.
New `tests/owned-children-regression.cpp` (+ runner, wired into `run-all.sh`) covers the
kept status, the single reap, the stale entry, the mixed harvest and the registry
bounds. R1: the frozen tree `36e3d309` aborts at
`owned-children-regression.cpp:85: Assertion 'reaped == child' failed` (exit 134); the
fixed tree passes all five cases and `preview`, `launch-error`, `properties` and
`archive-folder` pass locally. **123 of 470 addressed, 347 remain.**

**Next session target:** WP-09 Stage C — **M-201** (option A: a creating-PID guard in
`removeOwnCache` plus an `_exit()` fallback in the `xf_runst` path, with no vendored
`st/` edit), then WP-10 (H-37, H-38, H-39, H-41, H-46 with the seven coupled Mediums)
and WP-11. Short focused sprints with commit/push/document at every verified fix
continue, and the promotion tiers are confirmed before the rc2 cut.

**Session checkpoint (30 December 2026 — High-first scope rule, deferred register, rc2
plan):** The user set the scope for the run to `0.0.5-rc2`: only High issues and the
Medium/Low issues tightly coupled to them are fixed before rc2, and the rest of
Medium/Low is deferred until rc2 is released. rc2 is a test build for the user's own
evaluation and is published as rc2 only if approved; its target is a build with no
known data-loss defect reachable in a normal workflow and no crash in a normal
workflow. `docs/audit/DEFERRED.md` classifies all 159 remaining Mediums by class,
reachability, now-cost and decision — 42 data-loss, 19 crash, 3 security, 31
GUI-freeze, 50 wrong-result, 12 cosmetic, 2 code-quality — and lists 25 promotion
candidates in three tiers (about 9.5 sessions in total) for the user to choose from
before the cut; ~176 Lows and 5 Info stay deferred as a group and are picked up by the
ride-along rule. Committed rc2 scope: WP-09 Stage C (M-043, M-201), then WP-10 (H-37,
H-38, H-39, H-41, H-46 with the seven coupled Mediums M-020, M-033, M-051, M-053,
M-057, M-190, M-194), then WP-11 (H-19, H-20, H-21 with M-111, M-112, M-115–M-120,
M-200, L-080, L-081). The version bump to `0.0.5-rc2` is a single commit made when the
artifact is cut, not during development; local test builds for the user are produced
under `build/` with a descriptive name and checksums without touching the tree version,
and no tag or release is created without the user's instruction.

**Next session target:** WP-09 Stage C — M-043 (owned-PID registry, option A) then
M-201 (option A), each with baseline/fixed evidence and its own checkpoint; then WP-10
and WP-11. Short focused sprints with commit/push/document at every verified fix
continue, and the promotion tiers are confirmed before the rc2 cut.


**Process update (29 December 2026):** The user set a standing standard operating procedure (short focused sprints; commit/push/document at every verified fix; verify the end-of-sprint GitHub push and any CI runs, correcting failures until clean; every new task starts with `resume`). It is recorded in `.clinerules`, `AGENTS.md`, `.github/copilot-instructions.md`, this file and `PROJECT-HISTORY.md` section 3.280 (commit `0fbbd970`; *Native regressions* run `52496136009` passed debug and release).

**Current checkpoint:** WP-03, WP-05, WP-06, WP-07 and WP-08 are closed, **WP-09 is
complete** (Stages A, B and C: H-29, H-25, H-45, H-27, H-28, M-043, M-201) and **WP-10
Stage A is complete** (H-37, M-051, M-053, M-057 and M-190 fixed) and **Stage D (H-41) is complete**
too; Stage B (H-38, H-39) is next. Under the
High-first rule (FIX-PLAN decision 6) the remaining rc2 scope is WP-10 (H-37, H-38,
H-39, H-41, H-46 with seven coupled Mediums) and WP-11 (H-19, H-20, H-21 with nine
Mediums and two Lows); every other Medium, Low and Info issue is deferred to
`docs/audit/DEFERRED.md` until rc2 is released.
Total audit progress: **130 of 470 addressed, 340 remain** (8 High, 332 Medium/Low/Info).
Physical MTP hardware testing limitations are recorded. See the
[WP-05 closure record](audit/FIX-LOG.md#wp-05-closure-27-december-2026),
[GIO staged-name evidence](audit/FIX-LOG.md#wp-05-gio-staged-name-collision-checkpoint-25-december-2026),
[GIO exact-target evidence](audit/FIX-LOG.md#wp-05-gio-exact-target-checkpoint-25-december-2026),
[H-06 evidence](audit/FIX-LOG.md#wp-05-h-06-directory-enumeration-checkpoint-25-december-2026),
[H-05 evidence](audit/FIX-LOG.md#wp-05-h-05-directory-identity-checkpoint-25-december-2026),
[GIO finalization evidence](audit/FIX-LOG.md#wp-05-h-04-gio-move-finalization-checkpoint-25-december-2026),
[H-04 evidence](audit/FIX-LOG.md#wp-05-h-04-native-output-finalization-checkpoint-25-december-2026),
[H-03 evidence](audit/FIX-LOG.md#wp-05-h-03-special-destination-checkpoint-25-december-2026),
[H-02 evidence](audit/FIX-LOG.md#wp-05-h-02-directory-symlink-checkpoint-25-december-2026)
and [H-01 evidence](audit/FIX-LOG.md#wp-05-h-01-containment-checkpoint-25-december-2026).
Local-GIO follow-up probes found that a FIFO without a reader can block
`gio copy -T`, and `gio copy -i -T` can exit zero after declining an
overwrite at EOF. `gio save -c` does not preserve the source mode or time
like `gio copy` in the local probe. These do not establish actual MTP backend
behavior.
The user reports the fixes tested in
portable build `0.0.5-rc1+test.20261223-1110` passed and supplied new feedback
and visual evidence. See [the feedback and rendering trace](audit/FIX-LOG.md#user-test-feedback-and-rendering-investigation-25-december-2026)
and the latest `PROJECT-HISTORY.md` entry. The uploaded evidence remains in
ignored `build/`; preserve it and do not assume it survives Codespace
replacement. The private download server and port 8765 are closed.

The user agreed to a short root-cause rendering investigation before WP-05
and WP-06, with focused verified steps committed and pushed promptly. The
initial code trace identifies hypotheses, not a confirmed cause. An isolated
1600 x 900 image-overlay benchmark measured Fit/Fill CPU work at roughly
32–34 ms median on this Codespace; it does not measure presentation or explain
solid-background flicker. A separate Xvfb splitter-drag probe recorded repeated
full-list paint requests with no image, unlike matched idle controls. A
temporary ablation implicates an unconditional `IconList::layout()` update in
that synthetic pattern, but does not establish visible flicker or safe redraw
behavior without it. A separate controlled scroll probe confirms that the
window-fixed gradient path repaints much larger regions than the solid path;
this is intentional for background alignment and is not a flicker diagnosis.
The user notes that 32–34 ms exceeds the provisional 60 Hz frame budget.
A controlled independent-copy trace showed that main-process transfer refreshes
were followed by full paints of both lists, even though neither displayed the
destination. The worker's own `FXApp` is separate. See the fix log for
measurements and limitations. The user directed WP-05 and WP-06 next;
rendering changes remain separate and need real-display validation.
Preserve the existing modified `.gmo` files and untracked policy artifacts;
they are not part of the checkpoints.

**WP-03 closed (22 December 2026), with user-accepted limitations.** Twenty-four issues have tested
checkpoints: C-08, C-09, C-10, H-22, H-23, H-24, H-43, M-087, M-088, M-089,
M-095, M-096, M-105, M-131, M-141, M-143, M-144, M-154, M-157, M-161,
M-175, L-091, L-095 and L-096.
All seven previously deferred Theme Editor findings have tested fixes.
Overall, 71/470 issues are addressed and 399 remain; M-205 is incremental.
The 399 comprise 398 issues in WP-05–WP-23 and M-205.
M-089 moved from WP-16 into WP-03 with the tested theme-removal fix.
L-091 moved from WP-17 with the related palette-export fix.
L-095 moved from WP-16 after investigating property-heavy theme performance.
This is the inventory from frozen baseline `69b03c20`, not a count of all
historical project bugs or fixes.
Full WP-03 clean debug and release suites both passed 18/18 at scale 1.
Independent package review found no significant issues but did not complete
portable or full lifecycle validation. Clean debug and release at `31b2c58b`
passed 18/18 each at scale 1 after an earlier release folder responsiveness
failure (157 ms versus 150 ms). That earlier portable build lacked the
libarchive notice and remains unsuitable for distribution. A later private
Theme Editor method rename resolved S19-FU-004 and passed focused debug/release
tests; subsequent full suites passed on that source.
At `32f9ed1d`, the full debug suite passed 17/18: Custom Actions UI failed
an expand/collapse click assertion; its standalone rerun passed. The full
release suite was interrupted by a Codespace restart, which also erased
the `/tmp` builds and logs. Both suites were subsequently repeated.
Clean release validation on `36555b5d` subsequently passed 18/18 at scale 1,
longest folder event 80 ms, without compiler warnings. Root-window and Debian
install fixtures were unavailable. Clean debug validation on `d2ec7de5`
also passed 18/18 at scale 1, longest folder event 84 ms, without compiler
warnings. The two commits differ only in validation documentation.
The user approved closure while tracking the unresolved real-profile delay
and missing portable libarchive notice separately. S19-FU-002 was resolved
afterward in `4b95f014`; see the 23 December history entry for the final-source
portable smoke. The earlier smoke used `31b2c58b`, before the private Theme
Editor rename. No release or tag was created.
On 22 December the user prioritized completing WP-03 first, then the High
issues, starting with common-use WP-05 and WP-06 in that order. All Critical
issues have checkpointed fixes. This changes priority, not the package
check-in rule; do not start the next package without the user's check-in.
The user also reported incorrect theme removal and slow Apply/OK with 108
custom themes; see the [investigation](audit/FIX-LOG.md#user-reports-under-investigation-22-december-2026).
H-24 refreshes the editor's current-theme snapshot after a successful save.
M-131 preserves pending edits and history after cancelled or failed saves.
M-143 prevents unreadable shared palette indexes from being overwritten.
M-144 and M-157 use locale-independent colour and gradient numbers.
M-154 stages replacement graphics and detects new-import write failures.
M-141 and L-091 fix palette file formats and protect existing exports.
M-161 retains a running command window until completion or explicit Cancel,
and cleans it up on all dismissal routes after completion.
L-095 makes theme-property parsing single-pass; a synthetic 108-theme,
1000-property-per-theme debug case improved from about 9.5 seconds to about
one second. The user's profile characteristics and cause remain unconfirmed.
M-175 cleans up Properties windows, selection arrays and size workers on
dismissal, and tracks worker harvesting to avoid signalling a stale PID.
M-105 routes key-editor Escape and close through the same rollback as Cancel.
M-096 stages the mount-warning delay until Apply or OK, with Cancel restoring
the last applied value. M-095 snapshots startup and new-tab choices after Apply; independent
baseline controls and clean debug/release checks passed. The removal behavior has a focused frozen-baseline-failing, debug/release-
passing fix; its [evidence](audit/FIX-LOG.md#selected-inactive-theme-removal-checkpoint-22-december-2026)
does not close WP-03. A small synthetic 108-theme library did not reproduce
the user's delay. Their portable colors directory is 172.1 MB; investigate
actual media, storage and profile characteristics before attributing the cause.
The user reports local storage, no backups, and delays on both Apply and OK.
The same profile is slow on the formerly fast older build; it totals 1.3 GB
and contains many images, themes and icon sets. The precise cause is unknown.
The user reports about three seconds for Apply/OK on the loaded profile; the
real-profile performance follow-up remains open. S19-FU-002 is resolved.

H-43 uses a regular-file pinning gate: Linux pins with `O_PATH|O_NOFOLLOW`
and reopens the pinned `/proc/self/fd` object; fallback builds use lstat plus
no-follow, nonblocking open and fstat. A FIFO fixture timed out on baseline
`69b03c20` and passes clean debug/release fixed exports. Independent review
found no significant issues.

The shared-persistence checkpoint covers H-22/M-087/M-088/L-096: shared strict
theme-name/library validation, temp-file round-trip verification and unchanged
file preservation. Independent review follow-ups for library-load validation
and validation before graphic copies were closed.

**WP-03 C-09 checkpoint (17 December 2026).** Within the user's additional
90-minute window, `458f24da` was pushed and verified on
`origin/portable-layout`. The fixed built-in-theme count was replaced with the actual
loaded prefix shared by Preferences persistence/actions and Theme Editor.
Missing, invalid and empty bundle regressions each reproduce user-theme
deletion on `69b03c20` and pass with the fix, including legacy migration and
actual custom editor overwrite/rename. Clean debug and release theme-workflow
runs both passed their default and dialog-layout cases, including H-23/C-10.
Independent review passed. See the [C-09 evidence](audit/FIX-LOG.md#c-09-checkpoint-actual-built-in-theme-boundary-17-december-2026).
At the C-09 checkpoint, WP-03 was not closed: 18 issues remained and C-08
was the next Critical priority. This checkpoint snapshot is superseded by the
current position above.
Full application suites and portable package-closure verification remain.
Headers changed: use fresh exports or clean native objects before rebuilding;
do not link old root-worktree objects against the new Preferences layout.
Preserve the original generated catalogs and untracked policy files.

**Earlier WP-03 checkpoints (17 December 2026).** The user chose to keep the tested
H-23 checkpoint `d5b8bb3e`, continue safely and finish with a durable
checkpoint, not rushed package closure. H-23's push records are committed
at `82f683d0`. C-10 checkpoint `fdd89404` is pushed and verified on
`origin/portable-layout`. It routes Escape/window close through Preferences'
existing Cancel rollback; the identical regression loses a theme after
reopen+Apply on the frozen baseline but passes on clean debug and release
builds, including explicit-save preservation. Independent code review passed.
See the [C-10 evidence](audit/FIX-LOG.md#c-10-checkpoint-preferences-dismissal-rollback-17-december-2026).
Keep the H-23 regression. At that checkpoint, C-08/C-09 were next priorities.
Full debug/release application suites and package-closure checks
are still outstanding. Preserve the generated catalogs and untracked policy
files; do not stage them with audit source changes.

The older WP-04 progress notes below are historical and superseded by its
completion and the WP-03 position above.

**WP-04 complete (16 December 2026).** Final local debug and release suites
passed 18/18; the user accepted the baseline-test exception recorded in
[the fix log](audit/FIX-LOG.md#wp-04-completion-16-december-2026).
Independent code and visual reviews passed. Preserve generated catalogs and
untracked policy files. The newly logged transfer-engine race belongs to
WP-05.

**WP-04 in progress (15 December 2026).** `86749ba0` is the reviewed
[archive worker and index checkpoint](audit/FIX-LOG.md#archive-workers-and-indexes)
(18/18 on both CI builds). `10d59468` is the
[publication and Edit a Copy checkpoint](audit/FIX-LOG.md#archive-publication-and-edit-a-copy).
The independent review found no blockers for H-17, M-013 and M-015,
but identified compatibility and verification follow-ups; assess those
recorded in the log before counting the three. `0f469de8` is the reviewed
[format selection checkpoint](audit/FIX-LOG.md#add-to-archive-format-selection).
Both later CI runs linked from the log passed 18/18 in debug and release;
their complete logs were checked. WP-04 still needs its outstanding fixes,
review follow-ups and package-closure verification.

At the 15 December 20:41 UTC handoff, the remaining worktree changes
were generated `Makefile.in`, 25 `.gmo` catalogs and untracked
`org.swordfish.root.policy` and `.in`; none were included in the audit
commits. Preserve them on resume. The temporary builds, raw logs,
screenshots and earlier 17:57 portable test tarball are under
`/tmp/swf-checks.MqVkHkqT/` and are not backed up by Git; do not assume
they survive Codespace replacement or cleanup. GitHub retains the CI
logs for as long as its retention policy permits. The tarball predates
the WP-04 fixes; it is not a test build of the latest checkpoint.

Next: [ordinary extraction and streams](audit/FIX-LOG.md#ordinary-extraction-and-single-streams---baseline-only)
(C-07, H-12), package identity (C-11 and M-205 coverage), legacy
mount close (H-42). Keep external tools off the final destination
until conflict decisions have been made. Preserve progress and panel
refresh. Do not run a real package removal. Rebuild clean native
objects after header edits. Run both full suites before closure.

**RC2 test-build sprint (31 December 2026).** The baseline for the shipping delta is the tag
`swordfish-0.0.5-rc1` (9 December 2026): 302 commits, 72 of them touching `src/`, 11 of those with no
test change in the same commit, 10 added `stat`/`lstat`/`access`/`opendir` calls, 15 raw `delete`s and one
signal/env change. rc2 carries that delta.

- **WP-10 H-41 corrected.** The Expand Tree walk takes the directory identity from the tree row
  (`DirItem::identityDev/identityIno`, recorded while the row is listed) instead of stat'ing the row path,
  and adds a row budget and a time budget to the depth cap. A row without an identity - a backend listing
  that reports no inode - is never refused. The fix log also **corrects my own earlier record**: the
  "no-op on `smb://`/`dlna://` tree rows" I reported is not reachable, because the folders tree builds its
  rows from the `/` root downwards and therefore holds filesystem paths only. Evidence: clean rebuild
  `EXIT:0` with 0 warnings, lifetime suite 9 cases PASS `EXIT:0`, and R1 fail-before (`EXIT:134`) with the
  stat-based rule restored temporarily.
- **Ship with the candidate:** [docs/audit/RC2-TEST-CHECKLIST.md](audit/RC2-TEST-CHECKLIST.md) - the tester
  checklist for the delta plus the known-unverified list (MTP, `smb://`/`dlna://`, keyring, root-owned and
  read-only targets, filesystem error paths, inode-0 filesystems). Silence from a test round is not
  verification.
- **Decided, 31 December 2026: keep refusing a theme reached through a symlink.** `loadThemeFile` opens
  with `O_PATH|O_NOFOLLOW`, so a symlinked theme file is refused as "not a regular file"; the
  theme-library removal path distrusts symlinked theme files on purpose, so the refusal is intended
  behaviour and is stated as such in the RC2 test checklist. Do not "fix" it without asking again.
- **Also in this sprint:** `finishExtractionStage` no longer turns a successful archive extraction into a
  failure when only its temporary staging folder cannot be removed (warning instead of error, the
  extraction's own result kept); verified by inspection only, and recorded as such.
- **Verified on both configurations and in CI:** debug `run-all.sh` reports 25/25 suites `EXIT:0`; the
  release configuration builds with 0 warnings, its lifetime suite passes 9/9 and its `run-all.sh` passed
  24/25. The exception is the `folder-expansion` suite's own 150 ms single-event stall check tripping at
  170 ms on a loaded machine (67/67 when re-run alone) - a limitation of the test, **kept by the owner's
  decision (31 December 2026)** because that check is the only automated guarantee that a single GUI event
  cannot block longer than 150 ms. *Native regressions* run `52972245394` on
  `21b64a9f` reported `completed` with `success` for both jobs.
- **Audit programme agreed for the next sessions.** Tier 1, in this order: `66ae7404` and `923bcb9a` (new
  refusals and error branches with no test in the commit), `963ceb0b` (M-043, process ownership across 11
  files), `1afd63cc` + `3aa9088b` (H-27 credentials), `c9ff98e3` (WP-04 archive and package actions),
  `c6c9fe78` (M-201 archive cache), `a45edf20` (its directory-recursion identity guard must agree with the
  new one), the transfer and containment refusal commits (`10d59468`, `36eade30`, `9eb0e7c0`, `3d5f8f82`,
  `023aae26`) and the rest of the `b63a02f2` (M-057) mechanical read. Then the harness - ASan+UBSan job,
  Xvfb UI smoke matrix, a fake-remote Expand Tree case and the coverage-of-changed-lines report - during
  the rc2 test window, and the keep/defer/revert manifest for the candidate before rc3.
- **WP-00R stage 1 (same day):** the delta's two commits that add refusals or error branches with **no test
  in the commit** were re-verified against the **current** code. `66ae7404` is clean (all refusals loud;
  archive path quoted once; the size preflight's `mkstemp` precondition holds; the SIGCHLD harvester reaps
  only registered children; all 14 `waitpid` sites checked for a status read after a failed wait).
  `923bcb9a` hid one real defect - **RA-01**: `itemName` compared `line.right(4)` with the three-character
  `"\tOK"`, so a tab-separated `OK` marker was never stripped from the extraction progress name; fixed, with
  a new suite case as its regression test (33 PASS, `EXIT:0`; R1 `EXIT:134`). RA-02 and RA-03 are recorded.
  **Method for the next stages: audit the current code, not the commit diff** - two of `66ae7404`'s hunks
  had already been superseded, so a diff-reading audit would have reported a UI stall that no longer exists.
  Findings live in [docs/audit/REGRESSION-AUDIT.md](audit/REGRESSION-AUDIT.md); the package is WP-00R in the
  fix plan.
- **WP-00R stage 1, item 3:** `963ceb0b` (M-043) verified against the current code - the owned-child registry
  design holds (only registered pids are probed; the slot is cleared by the reaper and a slot whose child its
  owner reaped first is dropped), all 14 `waitpid` sites are clean, and the two workarounds the old blanket
  reaper required are correctly gone. **RA-06 was found and fixed:** three owner-reap paths
  (`PropertiesBox::stopSizeWorker`, `PropertiesBox::onWatchProcess`, `PreviewQueue::stop`) reaped a registered
  child without releasing its registry entry, and a reused pid could then have its status stolen. RA-05
  (silent 64-entry capacity) and RA-07 (the Properties size worker's exit status is discarded) are recorded.
  Next in Tier 1: `1afd63cc` + `3aa9088b` (H-27 credentials), then `c9ff98e3`, `c6c9fe78`, `a45edf20` and the
  five transfer/containment refusal commits.
- **WP-00R stage 1, item 4:** `1afd63cc` + `3aa9088b` (H-27) verified - the one item of this pass whose security
  claim is asserted end to end. Every network command is an argv vector with the credential on **stdin**,
  `networkMountUri` carries only user and domain, and the commit's fake helper test asserts that `password`
  appears in neither the helper's argv nor its parent's `/proc/<pid>/cmdline` while stdin is exactly the password.
  The regression hypothesis (that dropping the shell broke the callers' stalled-server detection, which searches
  for the localized "The server did not respond in time." text) was checked and is preserved for status 124/137.
  RA-08 recorded (the environment builders act only on variables with a `SWORDFISH_HOST_*` companion - pre-existing
  and a launcher-side matter). Next in Tier 1: `c9ff98e3` (WP-04 archive/package actions), `c6c9fe78` (M-201),
  `a45edf20` (its recursion-identity guard must agree with the H-41 correction) and the five
  transfer/containment refusal commits.
- **Plan set (31 December 2026): the audit runs in its reduced form** - the Tier-1 remainder plus the Stage 3
  candidate manifest, with the harness stage waiting for the rc2 test round. On closure a **local test build
  labelled `0.0.5-rc1-fix1.<date>-<time>`** is produced with `portable/build-portable.sh` (the builder image is
  already present locally; the version string is set at cut time so `swordfish --version` identifies the build;
  the artifact and its bundle land under `build/`, which stays as evidence) and handed to the user, who tests it
  until the six open Highs (H-38, H-39, H-46, H-19, H-20, H-21) are closed; a second local build follows. A local
  test build is **not** a tag or a release.
- **Estimate:** ~10-14 sprints for the whole audit programme, ~5 sprints for the rc2 minimum. The owner
  chose to ship the corrected candidate first: testers cover routine work, so the non-routine paths (MTP,
  credentials, mounts, archives, permissions) belong to the audit.

**Phase 0 check-in (15 December 2026).** WP-01 closed: `f23ca6e2` retired
`swfw`, migrated saved editor commands on registry reads and peer updates
and protected Undo/Redo. WP-02 foundation complete through `f229a7cc`:
18/18 debug and release both locally and in CI. See the
[fix log](audit/FIX-LOG.md#verification-at-f229a7cc) for the earlier
failures, timings, unavailable fixtures and independent review. Keep the
unscaled 150 ms folder-event check. M-205 remains incremental. Finish
WP-04 **before** WP-03. S19-FU-001 (shortcut clipping) is in
WP-16; S19-FU-002 (library notices) in WP-23. Do not distribute the
portable test archive publicly.

**Fix plan agreed (15 December 2026):** [docs/audit/FIX-PLAN.md](audit/FIX-PLAN.md)
groups the 470 issues into 23 work packages and sets the test and review rules
for every fix. The `swfw` retirement is its first package. Fixes proceed one
package at a time, each started when the user says so. Pushing a checkpoint
does not authorise starting the next package.

**Deferred: retire the remaining Xfe traces.** The user asked for it on
15 December 2026, then chose to wait until after the review fixes so the audit
and review are not disturbed. Do not start it earlier. The inventory, the
agreed names (`swf` prefix, `SwordfishWindow`) and the items that need a
separate decision are in `PROJECT-HISTORY.md` section 3.208.

The 8 December 2026 feedback batch is documented in the latest dated history
section. It covers saved GVFS-tab restore probes, Mount/Unmount target
selection, inline-rename editing actions, Ctrl+wheel zoom, and independent icon
sizes for Main Toolbars, File Panels, and Tree/Places. The Custom Toolbar size
remains independent. No new release or tag is implied.

Known follow-up: the supplied launcher logs showed long waits during restored
GVFS-tab checks, while process-origin restarts separately spent about 2-3
seconds loading icons. Focused restore checks pass, but startup timing still
needs confirmation with the user's portable profile; the process-origin icon
cost has not been resolved. The first-run 24 px defaults also lack a real
empty-profile UI regression because the current portable UI test seeds a
settings file to skip the welcome flow. Check the latest history section before
assuming any of these remain open.
