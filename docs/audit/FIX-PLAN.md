# Swordfish FM audit fix plan

**Status:** originally agreed on 15 December 2026; on 22 December the user
prioritized completing WP-03, then the remaining High issues, starting with
common-use cases WP-05 and WP-06.
On 25 December the user agreed to a short rendering investigation before
WP-05, followed by WP-05 and WP-06 unless the evidence identifies a blocker.
The [feedback and initial trace](FIX-LOG.md#user-test-feedback-and-rendering-investigation-25-december-2026)
also track the reported dialog sizing and thumbnail issues separately from
the frozen audit inventory. Their relative scheduling remains to be agreed.
Package boundaries, dependencies and the R10 user check-in remain in force.
Prepared after the final report ([REPORT.md](REPORT.md), baseline `69b03c20`).
The report stays frozen; this plan and the [fix log](FIX-LOG.md) record progress.

## 1. Goal

Fix all 470 consolidated issues (11 Critical, 46 High, 213 Medium, 195 Low,
5 Info), and make sure the fixes stay fixed. The `swfw` retirement is the
first fix: it covers 21 issues by removing the audited code and one by
repairing the surviving shortcut check, leaving 448 assigned to other packages.

The plan answers two questions from the discussion:

- **Order:** complete WP-03, including the seven previously deferred Theme
  Editor findings, then address remaining High issues, prioritizing common-use
  operations in WP-05 and WP-06. Thereafter prioritize Medium and Low/Info.
  Keep the 23 package scopes, dependencies and per-package user check-ins.
- **Why earlier fixes later turned out to have problems:** section 2 lists the
  specific gaps and the rule that closes each one.

## 2. Rules for every fix

These rules close the gaps found in the audit: stale objects linked into
runners (M-203), assertions compiled out of release builds (M-213), checks
hidden behind a switch (M-206), tests that only try the success path, and
fixes applied to one entry point while another kept the defect.

| # | Rule | Closes |
|---|------|--------|
| R1 | **Fail before, pass after.** Each behavioural test is run against a baseline build of `69b03c20` (a `git worktree` built once under `/tmp/swf-baseline`) and must fail there, then pass on the fix. The log records both results. | Tests that pass without testing the defect |
| R2 | **Every entry point and a pattern sweep.** Before closing an issue, list every caller or path that reaches the same code (menu, drag and drop, keyboard, command line, tree and panel) and search the tree for the same pattern. The log lists what was checked. | A fix applied to one path while a copy stays broken |
| R3 | **Failure injection, not only success.** A small helper in `tests/` (no `LD_PRELOAD`): a full device (`/dev/full`), `RLIMIT_FSIZE` with `SIGXFSZ` ignored, read-only or unsearchable directories, FIFOs and directories where files are expected, symlink loops, removal of the source mid-operation. Every write, close, read and enumeration result a fix touches is tested on its error path. | Ignored errors (themes 2, 3, 5) |
| R4 | **Two builds.** The whole suite runs on a debug build and on a `--enable-release` build before a package closes. | Assertions compiled out (M-213) |
| R5 | **No stale objects, no skipped checks.** Runners build what they link, run without hidden switches, and print the host tools and tests they ran and skipped. A skipped check is a failure unless it is listed as unavailable in the log. | M-203, M-204, M-206 |
| R6 | **Independent review.** A separate reviewer reads each package diff and tests against the issue text and answers: does the test exercise the reported defect, and does the fix leave a sibling path broken? Findings are fixed before the check-in. | Self-review blind spots |
| R7 | **UI changes need screenshots.** Default and narrow size, long text, every status, light and dark theme, plus independent screenshot review (existing project rule). | Visual regressions |
| R8 | **Full suite at the end of every package**, not only the new test. | Fixes breaking earlier fixes |
| R9 | **Build hygiene.** Header changes: `make -C src clean` first. `/usr/bin` before `/opt/conda/bin` in `PATH`. Builds staged in `/tmp`. Regenerated Autotools files, `.gmo` and policy outputs are never committed. Commits carry the Copilot co-author trailer. | Stale-object crashes, noisy commits |
| R10 | **Check-in per package.** After each package: summary, test evidence (R1 and R4), review result, open questions. The next package starts after the user says so. | Surprises |
| R11 | **Fail-before applies to the fix, not only the defect.** Every fix carries its own fail-before test; a fix that touches shared or global state, ownership or a framework callback is never accepted on review alone. The premise it relies on is written into the fix log, and a premise recorded only in a **code comment** is not evidence - it reads like a checked fact, so a fix must not rest on one that no test has exercised. | A fix that breaks a sibling path (M-025 → T-05) |
| R12 | **Repeat-state.** A regression test for state that survives an operation performs the action at least twice in one session, and once after a restart where the state is persisted. | "Works once, then stops" defects that single-shot tests cannot see |
| R13 | **Pin the framework contract.** A fix that relies on a framework callback pins its actual firing conditions (when, how often, on which object) in a test, and records the assumption; if it cannot be pinned, the fix must not depend on the callback firing only in the assumed case. | Fixes built on an unverified callback premise |

Test class per issue, recorded in the fix log:

- **T** – behavioural test (R1, R3 apply). Default for High and Critical.
- **B** – build or static check (dead code, include order, `POTFILES.in`,
  warnings), verified on both builds.
- **R** – review only, for pure comment, naming or documentation fixes, with
  the diff cited.

A Medium or Low issue may be closed as "by design" or "not reproducible" only
with the reason recorded and the user's approval.

## 3. Phases and order

The priority queue below supersedes the former phase order. Package definitions
in sections 4–5 remain grouped by subsystem; use this section to decide what
work is next. The roll-up is against the frozen baseline, not a count of
unaddressed project defects generally.

| Priority | Remaining work | Position |
|----------|----------------|----------|
| Foundation | WP-01 and WP-02 core | Complete; prerequisites for the audit fixes |
| Critical | 11 issues across WP-01, WP-03 and WP-04 | All 11 have tested fix checkpoints |
| WP-03 | Closed with user-accepted limitations | Track the real-profile delay and missing portable licence notice separately; see the closure record |
| High | **8 issues remain**, all in WP-10 and WP-11 | WP-10 and WP-11 are the last High packages; each is fixed together with its tightly coupled Mediums |
| Medium / Low / Info | **340 issues deferred** until `0.0.5-rc2` is released (decision 6) | Classified in [DEFERRED.md](DEFERRED.md) with class, reachability and cost; promotion candidates are decided by the user before the rc2 cut |

As of 22 December, 71/470 issues had been addressed. As of 31 December, **126 of 470
are addressed** (all 11 Critical, 38 High, about 54 Medium and 18 Low): WP-01 to WP-08 are
closed, WP-09 is complete (Stages A, B and C) and WP-10 Stage A is in progress (H-37 and
M-051 fixed, M-053, M-057 and M-190 next). The remaining High work is WP-10 (H-38, H-39, H-41,
H-46) and WP-11 (H-19, H-20, H-21); every other remaining issue is Medium, Low or Info and
is deferred by decision 6 until rc2 is released. The user has specifically prioritized
completing WP-03 before the remaining High packages, and on 30 December set the High-first
rule above. The former deferral of seven WP-03 findings is superseded; determine the
appropriate fix or re-audit for each, and consult the user before any redesign requiring a
new functional or visual decision.

Dependencies and sequencing:

- WP-01 before everything (clean tree, smaller code base).
- WP-02 core items (M-203, M-204, M-206, M-211, M-213) before any other fix.
- Critical issues in WP-01, WP-03 and WP-04 are checkpointed; complete WP-03
  before starting the remaining High packages, at the user's direction.
- WP-04 and WP-03 touch `FilePanel.cpp` or `Preferences.cpp` code; keep their
  package work serial, not parallel.
- WP-06 after WP-05 (Trash and paste use the transfer engine).
- WP-13 after WP-04 and WP-06 (same `FilePanel.cpp` code).
- WP-16 and WP-17 after WP-03 (same `Preferences.cpp`, `ThemeEditor.cpp`).
- WP-18 after WP-10 (same `moderncontrols.cpp` and `ComboBox.cpp` code).
- WP-15 after WP-09 (same `XFileExplorer.cpp` code).
- Within the Medium and lower queue, preserve the package order and shared-file
  dependencies: WP-12, then WP-13 through WP-23.
- **rc2 sequence (decision 6):** WP-09 Stage C (M-043, M-201) first, because the
  owned-PID registry replaces the `waitpid(-1)` harvester that every child-spawning
  test in the later packages exercises and the current workaround would have to be
  redone; then WP-10, then WP-11. WP-12 to WP-23 and every deferred Medium, Low and
  Info issue resume after rc2 is released, in the order recorded in
  [DEFERRED.md](DEFERRED.md) and under its ride-along rule.

## 4. Work packages: WP-01 to WP-11

These detailed package definitions are grouped by subsystem, not execution
priority. Issue titles are in [REPORT.md](REPORT.md). Counts: C = Critical,
H = High, M = Medium, L = Low, I = Info; effort S/M/L as in the report.

### WP-00R RC verification: re-audit the shipped delta (no frozen-audit issues; open)

Added 31 December 2026 at the user's request, after the WP-10 H-41 fix (`94d9719e`) gave a guard a
precondition that does not always hold and refused work **silently**. This package re-verifies the fixes
already shipped in the delta between the tag `swordfish-0.0.5-rc1` (9 December 2026) and the candidate, at
evidence level L3, and it owns the harness that makes the remaining verification cheap.

Findings live in [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md). They are **not** part of the frozen 470
inventory; a defect found here gets an `RA-` id, a severity and a disposition (fixed / recorded / raised).

**Stage 1 (in progress).** Tier 1, in order: `66ae7404` and `923bcb9a` (new refusals and error branches
with no test in the commit), then `963ceb0b` (M-043, process ownership across 11 files), `1afd63cc` and
`3aa9088b` (H-27 credentials), `c9ff98e3` (WP-04 archive and package actions), `c6c9fe78` (M-201 archive
cache), `a45edf20` (its directory-recursion identity guard must agree with the H-41 correction), the
transfer and containment refusal commits (`10d59468`, `36eade30`, `9eb0e7c0`, `3d5f8f82`, `023aae26`) and
the rest of the `b63a02f2` (M-057) mechanical read.

**Stage 2 (agreed, to run during the rc2 test window).** Harness: an ASan+UBSan CI job, an Xvfb UI smoke
matrix, a fake-remote Expand Tree case, and the coverage-of-changed-lines report wired into the
per-package gate.

**Stage 3.** The keep / defer / revert manifest for the candidate, with each commit's evidence level and a
known-unverified appendix.

Tier 2 (the remaining source commits of the delta) is covered by the suites, the harness and the
behaviour-delta triage rather than by reading every patch.

### WP-01 Retire `swfw` (22 issues; S 13, M 9)

Issues assigned to retirement:
C-01 C-02 C-03 C-04 C-05 C-06 H-26 H-35 H-36 M-001 M-002 M-003 M-004 M-005
M-102 M-103 M-109 M-146 M-197 L-001 L-002 L-003

Removing the editor, including its only free-space query (M-197), does not
by itself resolve M-103. The file manager still uses Undo and Redo; they
must participate in both remaining shortcut sections' conflict checks.
The [WP-01 evidence](FIX-LOG.md#wp-01---retire-swordfish-write) covers
the retirement, the surviving bindings, saved settings and packaging.
Keep `S19-FU-001` (Key Bindings clipping on resize) in WP-16.

Still open and moved to their own packages: H-38 (WP-10), M-043 (WP-09),
L-169 (WP-15), M-205 (WP-02).

### WP-02 Verification foundation (13 issues; S 10, M 2, L 1)

M-203 M-204 M-205 M-206 M-211 M-213 L-175 L-176 L-177 L-178 L-179 L-180 L-181

Work:

- One shared runner library (`tests/lib`): builds the objects it links,
  one link recipe, host-tool check, deadline-based waits, one entry point
  `tests/run-all.sh` (M-203, M-204, M-206, L-175, L-176, L-179, L-180).
- Run every runner on debug and release configurations and fail when a test
  was compiled out (M-213); no hidden switch (M-206).
- Make a fresh checkout build with the tracked `configure`: keep it tracked
  and make it work (M-211; decided by the user, 15 December 2026).
- Add a CI job that runs `tests/run-all.sh` on a debug and a
  `--enable-release` build (agreed by the user, 15 December 2026).
- Failure-injection helper (R3) and the baseline worktree build (R1).
- Fix the remaining runner issues L-177, L-178, L-181.
- M-205 closes in steps: each package that fixes an untested area adds its
  tests (package commands WP-04, backup WP-11, dialogs WP-19); the editor part
  is closed by WP-01.

The core items (M-203, M-204, M-206, M-211, M-213) come before any other fix;
the rest can follow in the same package.

### WP-03 Theme and settings registry (24 issues; C 3, H 4, M 14, L 3; S 18, M 6)

C-08 C-09 C-10 H-22 H-23 H-24 H-43
M-087 M-088 M-089 M-095 M-096 M-105 M-131 M-141 M-143 M-144 M-154 M-157 M-161 M-175
L-091 L-095 L-096

**Closed (22 December 2026), with user-accepted limitations:** C-08, C-09, C-10, H-22, H-23, H-43,
M-087, M-088, M-089, M-095 and L-096 have tested, independently reviewed checkpoints.
M-096, M-105, M-175, H-24, M-131, M-143, M-144, M-154 and M-157 have tested mount-warning delay,
key-editor rollback, Properties lifecycle, current-theme refresh, cancelled-save
and invalid shared palette index checkpoints, plus locale-independent colour and
gradient number handling and protected graphic replacement. M-141 and the
tightly coupled L-091 have tested palette-format and safe-export checkpoints.
M-089 was moved here from WP-16 after the user reported the same removal bug.
L-091 moved here from WP-17 with the palette export fix. M-161 now keeps a
running command window open unless Cancel is used; all close routes clean up
after completion. L-095 moved here from WP-16 after property-heavy synthetic
themes exposed a related performance bottleneck.
On 22 December the user requested all seven formerly deferred findings before
closure; H-24, M-131, M-141, M-143, M-144, M-154 and M-157 are checkpointed.
See the [user reports](FIX-LOG.md#user-reports-under-investigation-22-december-2026).

Approach (report themes 5 and 6):

- One theme serializer used by both persistence paths (L-096); write to a
  temporary file, rename, re-read and compare before reporting success; reject
  names the reader cannot reload (H-22, H-23, M-088).
- Deleting or replacing a theme is staged and applied only on Apply; Cancel,
  Escape and window-manager close go through the dialog's own cancel path in
  `DialogBox` (C-10, M-095, M-096, M-105, M-131, M-161, M-175).
- A missing bundled theme never deletes a user theme (C-09); the active theme
  and shared palettes are never truncated on save (C-08).
- Locale-independent number parsing for colours and gradients (M-144, M-157).
- Non-file theme entries do not block Preferences (H-43).

Tests: round-trip and failure injection (R3) for each writer; Cancel, Escape
and close for every dialog that stages a change; decimal-comma locale.

### WP-04 Archive extraction and package commands (13 issues; C 2, H 4, M 4, L 3; S 5, M 8)

C-07 C-11 H-12 H-17 H-40 H-42 M-012 M-013 M-015 M-159 L-005 L-006 L-007

Approach (theme 4): extract into a staging folder and resolve conflicts
through the existing conflict dialog (C-07); pass explicit output names and
argument vectors instead of shell text (H-12, M-012, M-159); verify package
identity from package metadata before removal (C-11); no overwrite on
publication fallback (H-17); worker-thread creation failures handled (H-40);
bounded close of legacy archive mounts (H-42); cancellation stops publication
(M-013, M-015).

Tests: extraction onto existing files and folders for every entry point
(menu, drag and drop, command line); package removal with a misleading
filename; failed thread creation by `RLIMIT_NPROC`; closing a stalled mount.

### WP-05 Transfer engine, `File.cpp` (15 issues; H 6, M 7, L 2; S 10, M 5)

H-01 H-02 H-03 H-04 H-05 H-06 M-006 M-007 M-008 M-009 M-010 M-014 M-186
L-004 L-008

Approach (theme 2): check every `readdir`, write and `close` result before
reporting success or removing a source; resolve the replace target with
`lstat`; refuse a target that contains the source; never write into special
destinations; replace a link rather than writing through it.

Tests: failure injection (R3) for copy, move, replace and delete of files,
directories and links, including cross-filesystem moves.

### WP-06 Trash, Restore, rename, New File and clipboard (23 issues; H 10, M 11, L 2; S 13, M 10)

H-09 H-10 H-11 H-13 H-14 H-15 H-16 H-18 H-30 H-44
M-021 M-024 M-025 M-028 M-046 M-049 M-054 M-059 M-074 M-075 M-202
L-023 L-159

Detailed Scope & Technical Sub-themes:
1. **Trash & Restore transactions**:
   - `H-14`: Do not move or trash an item until its restore `.trashinfo` metadata record is written, flushed, and verified.
   - `H-13`: `fmove` calls for restore passed `restore` as a boolean in the `sourcesize` argument position; give Restore an explicit named entry point `frestore()` rather than positional booleans.
   - `H-10`: Drive Trash inline rename source path reconstruction.
   - `M-024`, `M-028`, `M-202`, `L-023`, `L-159`: Read names and dates from the sidecar metadata, not parsed from UI display text.
2. **Clipboard & Selection Encoding**:
   - `H-11`: Paste without an operation header defaults safely to Copy instead of inheriting prior cut/move state.
   - `M-046`: Unify clipboard path-plus-operation encoding between `FilePanel.cpp` and `DirPanel.cpp`.
   - `M-021`, `M-025`, `M-049`, `M-054`, `M-059`, `M-074`, `M-075`, `H-30`, `H-44`: Handle hostile file names (tabs, newlines, quotes, shell chars) in clipboard data and selections.
3. **Item Label & Filename Delimiters**:
   - `H-09`: Tab character in file names shifts column fields in `FileList`, causing actions to target wrong files.
   - `H-15`, `H-16`, `H-18`: Row identity preservation across inline and bulk renames and dialog executions.

Tests:
- File names containing tabs, newlines, spaces, quotes, and shell metacharacters across copy, move, trash, and rename.
- Clipboard paste with and without `xfe-action:` headers.
- Restore with failure injection on `.trashinfo` parsing and target conflicts.

**Closed (29 December 2026).** All 23 issues addressed and verified (see the
[closure record](FIX-LOG.md#wp-06-closure-29-december-2026)): clean debug and
release builds with no warnings, the full suite passed 19/21 in the
CI-equivalent container on both configurations (2 container-only
unavailabilities), and the independent review found no defects. Local-host
environment failures are recorded in the closure record.

### WP-07 Properties (2 issues; H 2)

H-07 H-08

Approach: apply only the fields and bits the user changed; recursive Add and
Clear change only the named bits. Tests: multi-file selections with different
modes and owners; no change means no write.

**Closed (29 December 2026).** Both issues fixed and verified (see the
[closure record](FIX-LOG.md#wp-07-properties-recursive-permission-bits-and-unchanged-multi-accept-29-december-2026)):
`File::chmod`/`rchmod` carry a `ChmodOp` so a recursive Add/Clear computes
against each item's own mode, and a multi Accept with nothing changed writes
nothing. Clean debug and release builds, the full suite 20/20 in the
CI-equivalent container on both configurations, and CI run `52563151549`
(debug and release) passed.

### WP-08 Buffers and strings (6 issues; H 4, M 2; S 3, M 3)

H-31 H-32 H-33 H-34 M-080 M-187

Approach (theme 7): `FXString` or bounded copies using the destination size;
one bounded history type; free the buffer that was returned. Tests: long
paths, long histories and colour clipboard data, run under a memory checker.

**Closed (29 December 2026).** All six issues addressed (H-31, H-32, H-33,
M-080 and M-187 R1-verified; H-34 verified by review), with clean debug and
release builds and the full suite 21/21 in the CI-equivalent container on both
configurations. See the
[closure record](FIX-LOG.md#wp-08-fixed-buffers-and-in-place-c-string-edits-29-december-2026).

### WP-09 Shell, credential and process boundaries (16 issues; H 5, M 10, L 1; S 11, M 5)

H-25 H-27 H-28 H-29 H-45 M-043 M-044 M-048 M-162 M-163 M-173 M-174 M-176
M-185 M-201 L-136

Approach (themes 8 and 12): argument vectors, no shell; secrets never in
`argv`; the working directory is passed to the child, not changed in the
parent; reap only owned children; bounded pipes and output; the portable
deb's root-run `chown` works only on paths the installer created (H-28).

Tests: hostile path and file names; hostile HTTP chunk sizes; output flood;
`ps` check that no secret appears in a process argument.

### WP-10 Lifetime and crash fixes (12 issues; H 5, M 7; S 10, M 2)

H-37 H-38 H-39 H-41 H-46 M-020 M-033 M-051 M-053 M-057 M-190 M-194

Approach (theme 11): the existing registered-and-deleted popup pattern in the
file pane; explicit ownership for detached menus; visited-set and limit for
Expand Tree; guard the zero divisor for stored scales (H-38, narrowed by the
`swfw` retirement); free the hidden `FileItem`s in Thumbnails view.

Tests: drag-hover on an absent row, combo menu outliving its combo, symlink
cycles, out-of-range scale values, repeated open and close with a leak check.

### WP-11 Settings backups (14 issues; H 3, M 9, L 2; S 8, M 6)

H-19 H-20 H-21 M-111 M-112 M-115 M-116 M-117 M-118 M-119 M-120 M-200
L-080 L-081

Approach: write and verify the new backup before pruning; prune only with the
applied retention count; report every failure; coherent snapshot under the
settings lock. Tests: missing or short-read sources, failed safety copies,
retention counts, backup destination inside its own source.

## 5. Work packages: WP-12 to WP-23

These detailed package definitions are grouped by subsystem, not execution
priority. Issues are assigned to the package of their primary file (Medium
and Low issues were mapped through the `Location` lines of the stage findings).
An issue found to belong elsewhere is moved with a note in the fix log. Each
package is committed in clusters of about ten issues, ordered by severity;
every behavioural change gets a test (class T), pure cleanup is class B or R.

### WP-12 Blocking work and repeated scans on the GUI thread (25 issues; M 25; S 3, M 22)

M-026 M-031 M-032 M-042 M-052 M-060 M-061 M-062 M-063 M-072 M-078 M-085
M-113 M-121 M-153 M-156 M-158 M-160 M-166 M-167 M-178 M-191 M-193 M-195 M-196

Approach (theme 10): bounded waits and background workers for blocking probes;
no repeated scans inside paint and update handlers. The report measured only
M-061; each package item states what was measured before and after, and no
speed claim is made without a measurement.

### WP-13 File panel, folder tree and rename dialog (22 issues; M 16, L 6)

M-011 M-022 M-023 M-027 M-029 M-030 M-034 M-035 M-036 M-037 M-055 M-056
M-169 M-180 M-183 M-184 L-033 L-034 L-035 L-036 L-054 L-055

### WP-14 File list, icon list and folder-tree list (45 issues; M 14, L 31)

M-016 M-017 M-018 M-019 M-058 M-064 M-065 M-066 M-067 M-068 M-069 M-070
M-133 M-134 L-009 L-010 L-011 L-012 L-013 L-014 L-015 L-016 L-017 L-018
L-019 L-020 L-021 L-022 L-024 L-025 L-026 L-027 L-028 L-029 L-030 L-031
L-032 L-056 L-057 L-058 L-059 L-060 L-061 L-062 L-106

### WP-15 Main window and startup (31 issues; M 10, L 21)

M-038 M-039 M-040 M-041 M-045 M-047 M-050 M-071 M-108 M-199 L-037 L-038
L-039 L-040 L-041 L-042 L-043 L-044 L-045 L-046 L-047 L-049 L-050 L-052
L-053 L-110 L-152 L-153 L-154 L-164 L-169

### WP-16 Settings, key bindings and fonts (37 issues; M 24, L 13)

M-090 M-091 M-092 M-093 M-094 M-097 M-098 M-099 M-100 M-101 M-104
M-106 M-107 M-110 M-114 M-122 M-123 M-124 M-125 M-126 M-127 M-128 M-129
M-130 L-071 L-072 L-073 L-074 L-075 L-076 L-077 L-078 L-079 L-082 L-083
L-084 L-085

Also takes the deferred `S19-FU-001` (narrow Key Bindings dialog clipping).

### WP-17 Theme editor, colours and backgrounds (24 issues; M 11, L 13)

M-132 M-135 M-136 M-137 M-138 M-139 M-140 M-142 M-145 M-147 M-155 L-086
L-087 L-088 L-089 L-090 L-092 L-093 L-094 L-101 L-102 L-103 L-104
L-105

### WP-18 FOX overrides and custom controls (17 issues; M 9, L 8)

M-073 M-076 M-077 M-079 M-081 M-082 M-083 M-084 M-086 L-063 L-064 L-065
L-066 L-067 L-068 L-069 L-070

### WP-19 Dialogs, search, viewer, commands and previews (25 issues; M 10, L 15)

M-164 M-165 M-168 M-170 M-171 M-172 M-177 M-179 M-181 M-182 L-048 L-051
L-107 L-108 L-109 L-111 L-112 L-113 L-114 L-115 L-116 L-117 L-118 L-129
L-130

Adds the dialog tests that close the dialog part of M-205.

### WP-20 Places, network, system integration and icons (30 issues; M 7, L 21, I 2)

M-148 M-149 M-150 M-151 M-152 M-188 M-189 L-097 L-099 L-119 L-120 L-121
L-122 L-123 L-124 L-125 L-126 L-127 L-128 L-131 L-132 L-133 L-134 L-135
L-166 L-167 L-168 L-170 I-1 I-2

### WP-21 Custom Actions (19 issues; M 1, L 17, I 1)

M-192 L-098 L-100 L-137 L-138 L-139 L-140 L-141 L-142 L-143 L-144 L-145
L-146 L-147 L-148 L-149 L-150 L-151 I-3

### WP-22 Core utilities, vendored code and automount (22 issues; M 3, L 18, I 1)

M-198 M-207 M-208 L-155 L-156 L-157 L-158 L-160 L-161 L-162 L-163 L-165
L-171 L-172 L-173 L-174 L-182 L-183 L-184 L-193 L-195 I-5

### WP-23 Packaging, portable bundle, translations and documentation (13 issues; M 3, L 9, I 1)

M-209 M-210 M-212 L-185 L-186 L-187 L-188 L-189 L-190 L-191 L-192 L-194 I-4

Also takes `S19-FU-002` (source-built library notices in the portable bundle).

## 6. Totals

| Package | Issues | C | H | M | L | I | Effort S / M / L |
|---------|-------:|--:|--:|--:|--:|--:|------------------|
| WP-01 | 22 | 6 | 3 | 10 | 3 | | 13 / 9 / 0 |
| WP-02 | 13 | | | 6 | 7 | | 10 / 2 / 1 |
| WP-03 | 22 | 3 | 4 | 14 | 1 | | 16 / 6 / 0 |
| WP-04 | 13 | 2 | 4 | 4 | 3 | | 5 / 8 / 0 |
| WP-05 | 15 | | 6 | 7 | 2 | | 10 / 5 / 0 |
| WP-06 | 23 | | 10 | 11 | 2 | | 13 / 10 / 0 |
| WP-07 | 2 | | 2 | | | | 0 / 2 / 0 |
| WP-08 | 6 | | 4 | 2 | | | 3 / 3 / 0 |
| WP-09 | 16 | | 5 | 10 | 1 | | 11 / 5 / 0 |
| WP-10 | 12 | | 5 | 7 | | | 10 / 2 / 0 |
| WP-11 | 14 | | 3 | 9 | 2 | | 8 / 6 / 0 |
| WP-12 | 25 | | | 25 | | | 3 / 22 / 0 |
| WP-13 | 22 | | | 16 | 6 | | 15 / 7 / 0 |
| WP-14 | 45 | | | 14 | 31 | | 39 / 5 / 1 |
| WP-15 | 31 | | | 10 | 21 | | 23 / 8 / 0 |
| WP-16 | 38 | | | 24 | 14 | | 32 / 6 / 0 |
| WP-17 | 25 | | | 11 | 14 | | 19 / 6 / 0 |
| WP-18 | 17 | | | 9 | 8 | | 11 / 6 / 0 |
| WP-19 | 25 | | | 10 | 15 | | 21 / 4 / 0 |
| WP-20 | 30 | | | 7 | 21 | 2 | 25 / 5 / 0 |
| WP-21 | 19 | | | 1 | 17 | 1 | 16 / 3 / 0 |
| WP-22 | 22 | | | 3 | 18 | 1 | 17 / 5 / 0 |
| WP-23 | 13 | | | 3 | 9 | 1 | 11 / 1 / 1 |
| **Total** | **470** | **11** | **46** | **213** | **195** | **5** | **331 / 136 / 3** |

The numbers are mechanical: each of the 470 IDs appears in exactly one
package. The effort letters are the report's; no time estimates are given.

## 7. What each check-in contains

1. The package's issue list with status (fixed, closed by another fix, by
   design with reason).
2. For each class T issue: the test name, the baseline result (fails) and the
   fix result (passes), and the pattern sweep (R1, R2).
3. Debug and release suite results (R4, R8), with skipped checks listed (R5).
4. The independent review result and what it changed (R6); screenshots for UI
   changes (R7).
5. Commit hashes, confirmed remote checkpoints and any work still local.
   For packages with user-visible behaviour, a portable
   `.tar.gz` test build named by build date and time, staged under `/tmp`, so
   the user can check the behaviour by hand (the tested RC1 system has
   FeatherPad as default editor and a root-mode setup). The bundle must contain
   a plain-language tester guide (`TEST-PROCEDURES.txt`, from
   `docs/testing/TEST-PROCEDURE.txt`) written for non-technical testers, saying
   what to try, what to look for, and how to report.

## 8. Not in this plan

- Removing the remaining Xfe traces (prefix `swf`, window class
  `SwordfishWindow`, `xferc`, icon file names): deferred until after the review
  fixes, as agreed; inventory in `PROJECT-HISTORY.md` §3.208. File renames
  would break the paths cited in the report, so they follow the last fix.
- New features and any new or changed function follow the design-only rule in
  `.clinerules` §0.2: ask exhaustive design questions and take no action until
  the user approves every parameter (questionnaire:
  `docs/design/DESIGN-QUESTIONNAIRE-TEMPLATE.md`).

## 9. Fix log and tracking

- Package status is tracked in the table in section 10.
- Issue-level evidence goes into `docs/audit/FIX-LOG.md`, created with WP-01:
  one row per issue (ID, package, class, test name, baseline result, fix
  result, commit, reviewer note).
- `REPORT.md` is not edited except for a link to this plan; its ratings stay
  those of the frozen baseline.
- The "record defects, do not fix them" exception in `AGENTS.md` and
  `.github/copilot-instructions.md` was replaced by a pointer to this plan.
  Follow the severity-first queue in section 3, subject to package boundaries
  and dependencies. A new defect that is not in the report is added to the
  fix log and fixed with the package for the same file, unless it blocks the
  current package.

## 10. Package status

| Package | Status |
|---------|--------|
| WP-01 | Closed: [21 retired, M-103 fixed](FIX-LOG.md#wp-01---retire-swordfish-write) at `f23ca6e2`; independent review and full verification passed |
| WP-02 | [Foundation complete](FIX-LOG.md#verification-at-f229a7cc) at `f229a7cc`: 18/18 debug and release locally and in CI. 12 addressed; M-205 remains incremental |
| WP-04 | Complete: [package verification and accepted baseline-test exception](FIX-LOG.md#wp-04-completion-16-december-2026); debug and release each passed 18/18 locally. Transfer-engine race deferred to WP-05. |
| WP-03 | Closed: all 24 issues checkpointed; real-profile delay and portable notice tracked separately with user approval. [Closure](FIX-LOG.md#wp-03-closure-22-december-2026) |
| WP-05 | Closed: [all 15 issues checkpointed](FIX-LOG.md#wp-05-closure-27-december-2026); physical MTP hardware limitations recorded |
| WP-06 | Closed: [all 23 issues checkpointed](FIX-LOG.md#wp-06-closure-29-december-2026); clean debug and release builds, full suite 19/21 with 2 container-only unavailabilities, independent review passed |
| WP-07 | Closed: [H-07, H-08 fixed](FIX-LOG.md#wp-07-properties-recursive-permission-bits-and-unchanged-multi-accept-29-december-2026); clean builds, full suite 20/20 in the container, CI run `52563151549` passed |
| WP-08 | Closed: [all six issues fixed](FIX-LOG.md#wp-08-fixed-buffers-and-in-place-c-string-edits-29-december-2026); clean builds, full suite 21/21 in the container on both configurations |
| WP-09 | Closed: Stages A and B (H-29, H-25, H-45, H-27, H-28) and Stage C (M-043, M-201) fixed and verified; the RC audit's item 6 re-checked M-201 and RA-06 came out of that package |
| WP-10 | **Stages A and D complete**: H-37 (`cacc2b0c`), M-051 (`2ab3e0a5`), M-053 (`04d847e1`), M-057 (`b63a02f2`), M-190 (`1fe29ccb`) and H-41 (`94d9719e`) fixed, plus **S20-002** (`7e9978d4`); **Stages B and C (H-38, H-39, H-46) fixed and verified on 31 December 2026, the H-46 fix reworked after the full suite caught a segfault in it**; Stages B and C are closed; M-020, M-033 and M-194 are the Medium/Low remainder of this package. **S20-003** was corrected on 31 December: only the one-time `XFileExplorer` startup panes remain and they are deferred to WP-15, not in rc2 scope |
| WP-11 | Closed 31 December 2026: the settings backup and restore rewritten to the owner's four steps (copy, number, prune the oldest of ours, restore over the settings); H-19, H-20, H-21 and the coupled Mediums and Lows (M-111, M-112, M-115–M-120, M-200, L-080, L-081) fixed and verified |
| WP-12 to WP-23 | Deferred until rc2 is released (decision 6); every remaining Medium is classified in [DEFERRED.md](DEFERRED.md), Lows and Info as a group |

## 11. Decisions

1. **22 December 2026:** the user prioritized completing WP-03, including
   its seven previously deferred findings, before the remaining High items;
   common-use cases WP-05 then WP-06 come next. This supersedes the 20 December
   priority for WP-03; package dependencies and check-ins remain unchanged.
2. **Keep `portable-layout` for audit fixes only.** Push each ready checkpoint
   to `origin/portable-layout` without waiting for a separate request or the
   end of the package. Verify the commit on the remote. If a push fails,
   report what is still local. Stop and ask before changing the destination,
   resolving divergent histories or publishing a tag or release. A checkpoint
   does not close a package or replace the R10 check-in.
3. M-211: **keep the tracked `configure` and make it work.**
4. CI job running `tests/run-all.sh` on debug and release builds: **yes**
   (added to WP-02).
5. Closing a Medium or Low issue as "by design" still needs the user's
   approval each time.
6. **30 December 2026 — High-first scope until rc2.** Only High issues and the
   Medium/Low issues tightly coupled to them are fixed before `0.0.5-rc2`; the rest
   of Medium/Low is deferred until rc2 is released. rc2 is a test build for the
   user's own evaluation and is published as rc2 only if approved; its target is a
   build with no known data-loss defect reachable in a normal workflow and no crash
   in a normal workflow. Coupling is decided by the rubric in
   [DEFERRED.md](DEFERRED.md): same function or class, same failure mode and fixture,
   a verification dependency, or shared ownership/lifetime. A new fixture or harness,
   a file outside the package, a product decision, a user-visible change beyond the
   High, or an effort larger than the High all exclude an issue. Every deferred issue
   is recorded with its class, reachability and now-cost; a promotion is presented to
   the user with that cost before it starts. Committed rc2 scope: WP-09 Stage C
   (M-043, M-201), WP-10 and WP-11. The version bump to `0.0.5-rc2` is one commit made
   when the artifact is cut, not during development.
7. **31 December 2026 — WP-00R RC verification.** The fixes already shipped in the delta since
   `swordfish-0.0.5-rc1` are re-verified at evidence level L3 before rc3, starting with the commits that
   carry new refusals or error branches and no test in the commit. Findings use `RA-` ids, are recorded in
   [REGRESSION-AUDIT.md](REGRESSION-AUDIT.md), and are not part of the frozen 470. A defect found here is
   fixed when the fix is trivial and clear, or logged and raised with the user.
8. **31 December 2026 — reduced audit and local test builds.** WP-00R runs in its reduced form: Stage 1
   finishes the Tier-1 items (read-only where the triage already classifies the hunks as loud or benign),
   then the Stage 3 candidate manifest; the **harness stage waits for the rc2 test round** instead of
   running before it. When the audit closes, a **local test build** is produced for the user, labelled
   `0.0.5-rc1-fix1.<date>-<time>`: the version string in `configure.ac` carries the label so
   `swordfish --version` identifies the build, and the artifact is
   `build/Swordfish-Portable-<label>-<arch>.tar.gz` beside its bundle directory (built with
   `portable/build-portable.sh`, whose `swordfish-portable-builder:debian-buster-slim-amd64` image is
   already present locally). The user tests that build until the open High issues (H-38, H-39, H-46, H-19,
   H-20, H-21) are resolved, then a second local build follows. A local test build is **not** a tag or a
   release, and `build/` is preserved as evidence.
