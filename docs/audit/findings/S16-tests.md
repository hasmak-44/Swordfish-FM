# S16 - Tests (`tests/`)

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, from 12:14 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage

Done. `tests/` has 35 files (24,011 lines): 15 `run-*.sh` runners,
13 C++ test programs, 6 Python scripts and one shell stand-in. None changed
between the baseline and the start of this stage. S0 leads tagged S16 are
in [`tools/S0-summary.md`](../tools/S0-summary.md).

- Read in full: all 15 runners, the nine smaller C++ programs, the six
  Python scripts and both fake helpers.
- Read by structure: the four large GUI programs (custom-actions-ui
  4,845 lines, search-window 4,871, theme-workflow 3,756,
  folder-expansion 3,315). For each, the review covered the PASS list,
  helpers, waits and sleeps, environment switches and their call sites,
  host paths and skip paths, plus targeted reads where these pointed.
- Coverage gaps: the test files were compared with the `src/` modules
  and with every Critical and High finding from S1-S15 (S16-011).

Probes, all on clean `git archive 69b03c20` extractions under
`/tmp/audit-s16` (removed at the end of the stage):

- Release configure and preprocessing (S16-001).
- An Xvfb start with the custom-actions UI runner's options (S16-010).
- The network-discovery runner (S16-008).
- On a default debug build, three runners with no `SWORDFISH_TEST_*` set:
  - theme-workflow: rc 0 in 83 s, 29 of its 31 PASS lines printed.
  - search-window: rc 0 in 128 s, 65 of its 66 PASS lines printed.
  - folder-expansion: rc 0 in 111 s, all 66 PASS lines printed.

  None of the three emitted compiler warnings (S16-012). Not run: the
  custom-actions UI runner (it opens a TCP display; S0 ran it and it
  passed), the command-link and portable-deb runners (both need Docker,
  and portable-deb also a built `.deb`; S0 didn't run them either) and
  the portable-profile UI script.
- The search-window run left `/tmp/swordfish-transfer-<uid>` outside
  its scratch folder, which led to S16-013.

S0 leads:

- Folder-expansion and preview runner flags: S16-004 and S16-007.
- Stale Xfe object names in the exclusion list: S16-003.
- Fixed timeouts: S16-005.
- The test-only leaks at `search-window-regression.cpp:2993,3195` are
  exit-time allocations from the test's own synthetic X input. They
  affect neither the application nor the results, so they are not
  recorded.

**13 findings: 0 Critical, 0 High, 5 Medium, 8 Low.** No High or Critical
finding, so no independent review was needed.

## Findings

### S16-001 - With `--enable-release`, six runners compile out every assertion and still report PASS

- **Severity**: Medium
- **Category**: Broken
- **Location**: `configure.ac:267-271`; flag reuse in
  `tests/run-file-copy-regression.sh:18,23`,
  `tests/run-launch-error-regression.sh:18,23`,
  `tests/run-portable-profile-regression.sh:19,24`,
  `tests/run-custom-actions-ui-regression.sh:38,43`,
  `tests/run-search-window-regression.sh:37,42`,
  `tests/run-theme-workflow-regression.sh:37,42`; the matching test sources
  include `<cassert>` with no `#undef NDEBUG`
  (`tests/custom-actions-ui-regression.cpp:27`,
  `tests/search-window-regression.cpp:9`,
  `tests/theme-workflow-regression.cpp:20`, and the others at their include
  block)
- **Evidence**: These runners copy the configured `CXXFLAGS` line from
  `src/Makefile` into the test compile. `./configure --enable-release`
  puts `-DNDEBUG` in that line. On a clean baseline extraction:
  `CXXFLAGS = -O3 -Wall -ffast-math -fomit-frame-pointer -fno-strict-aliasing -DNDEBUG  -I/usr/include/fox-1.6 -DHAVE_XFT_H -DHAVE_XRANDR_H=1 -DSTARTUP_NOTIFICATION -DXFE_AUTOMOUNTER`.
  Preprocessing two tests with the runner's own flag extraction gave
  `launch-error: preprocess=0 __assert_fail_calls=0 void0_stmts=6` and
  `file-copy: preprocess=0 __assert_fail_calls=0 void0_stmts=82`; with the
  default flags `launch-error` keeps its calls (`__assert_fail_calls=7`).
  The six affected tests hold 2,932 `assert(` calls and every check
  except a few helpers uses them. A simple pattern search finds at least
  262 of those calls that also carry the fixture setup or the action under
  test, for example
  `assert(mkdir(root.text(), 0700) == 0)` at
  `tests/search-window-regression.cpp:515`, so those steps disappear too.
  `tests/archive-folder-regression.cpp:13` already has `#undef NDEBUG`
  before `<cassert>`, and `debian/rules:10` uses `--enable-minimalflags`,
  which puts `-DNDEBUG` in `CPPFLAGS` (not read by the runners).
- **Impact**: After a release-style configure, these runners print their
  PASS lines without checking anything, or fail later in confusing ways
  because skipped setup left fixtures missing. A regression can be
  "verified" by a test that never ran its assertions.
- **Suggested fix**: Add `#undef NDEBUG` before `<cassert>` in every test
  (as `archive-folder` does), or have runners strip `-DNDEBUG` from the
  copied flags. Move side effects out of `assert()` arguments.
- **Effort**: S
- **Confidence**: High
- **Verification**: Clean-extraction configure and preprocessing probe
  (output above).
- **Related**: S16-003.

### S16-002 - GUI runners link whatever `src/*.o` files exist, without building or checking them

- **Severity**: Medium
- **Category**: Stability
- **Location**: `tests/run-archive-folder-regression.sh:10-17`,
  `tests/run-file-copy-regression.sh:10-17`,
  `tests/run-launch-error-regression.sh:10-17`,
  `tests/run-portable-profile-regression.sh:11-18`,
  `tests/run-custom-actions-ui-regression.sh:30-37`,
  `tests/run-folder-expansion-regression.sh:31-38`,
  `tests/run-search-window-regression.sh:29-36`,
  `tests/run-theme-workflow-regression.sh:29-36`
- **Evidence**: Each runner globs `"$native"/src/*.o` (or `$root`), drops a
  hard-coded list of objects that have their own `main` or belong to
  `swfw`, and links the rest with the test. None runs `make` or checks
  that the objects match the sources (only `run-preview-regression.sh:8`
  builds first). An object left behind by a removed source file is linked
  too: `run-folder-expansion-regression.sh:35` already has to skip
  `XFileArchive.o`, `XFileImage.o` and `XFilePackage.o`, whose sources no
  longer exist, while the seven other runners do not skip them. The
  handover and the repository memory both tell agents to rebuild `src/`
  first because of this.
- **Impact**: After a source edit without `make`, the GUI suites test the
  old code and pass. A leftover object from an older checkout can add
  duplicate symbols (link failure in seven runners) or silently replace
  current behaviour. A new program with its own `main` in `src/` breaks
  all eight runners until each exclusion list is edited.
- **Suggested fix**: Run `make -C "$native/src" swordfish` (or fail on
  `make -q`) before linking, and take the object list from the Makefile's
  `swordfish_OBJECTS` instead of a glob plus exclusions.
- **Effort**: M
- **Confidence**: High
- **Verification**: Code reading; leftover names checked against
  `git ls-tree 69b03c20 src/`.
- **Related**: S16-003, S16-004.

### S16-003 - The application link recipe is copied into eight runners and has drifted

- **Severity**: Medium
- **Category**: Prune
- **Location**: the eight runners listed in S16-002, link commands at
  `run-archive-folder-regression.sh:18-28`,
  `run-file-copy-regression.sh:18-28`, `run-launch-error-regression.sh:18-27`,
  `run-portable-profile-regression.sh:19-29`,
  `run-custom-actions-ui-regression.sh:38-47`,
  `run-folder-expansion-regression.sh:39-48`,
  `run-search-window-regression.sh:37-47`,
  `run-theme-workflow-regression.sh:37-46`; `src/Makefile.am:89,139`
- **Evidence**: The same 15-20 lines (strip `main`, glob objects, scrape
  `CXXFLAGS`, detect Xrandr, list libraries) are repeated, with
  differences that are not explained:
  - compiler: `${CXX:-g++}` in five, plain `g++` in three
    (folder-expansion, search-window, theme-workflow);
  - `-Wall`: present in six, absent in search-window and theme-workflow;
  - configured flags: used in seven, read but not used in folder-expansion
    (S16-004);
  - build directory: a `native` argument in six, `$root` only in
    folder-expansion and theme-workflow, so those two can't test an
    out-of-tree build;
  - exclusions: the three extra names only in folder-expansion.
  All eight hard-code `-lutil -lfontconfig -lpng -lFOX-1.6 -lX11 -lfreetype
  -lXft -lxcb -lxcb-util -lX11-xcb -ldl` instead of using the Makefile's
  `LIBS`, `LDFLAGS` and `@LIBINTL@` (`src/Makefile.am:89`). `LDFLAGS` is
  therefore ignored, so a sanitizer or custom-prefix build can't be
  linked without editing the scripts, and a non-glibc system that needs
  `libintl` can't link at all. The libarchive workaround in the handover
  (`/tmp/swordfish-build-deps`) has to be passed through environment
  variables for the same reason.
- **Impact**: Every build change (new library, new program, new flag)
  must be repeated in eight places, and the copies already disagree.
- **Suggested fix**: One shared helper (for example `tests/link-app.sh`
  sourced by each runner) or a `check` target in `src/Makefile.am` that
  links tests with `$(swordfish_OBJECTS)`, `$(LDADD)`, `$(LIBS)` and
  `$(LDFLAGS)`.
- **Effort**: M
- **Confidence**: High
- **Verification**: Code reading; differences listed from the baseline
  files.
- **Related**: S16-001, S16-002, S16-004; S0 "S16 leads".

### S16-004 - The folder-expansion runner builds its test without the configured flags and needs an installed prefix

- **Severity**: Low
- **Category**: Broken
- **Location**: `tests/run-folder-expansion-regression.sh:6-11`, `:35`,
  `:39-48`; `tests/folder-expansion-regression.cpp:976-990`;
  `src/Properties.h:90-94`
- **Evidence**: The runner reads `configured_flags` (line 39) but uses them
  only to detect Xrandr; the compile at line 44 has no `-DSTARTUP_NOTIFICATION`
  or other configured defines. The test includes `Properties.h`, whose
  `PropertiesBox` has three extra members under `STARTUP_NOTIFICATION`,
  so the test sees a different class layout than `Properties.o` (an ODR
  violation). It works only because the test uses `PropertiesBox` through
  `dynamic_cast` and a virtual `delete`
  (`folder-expansion-regression.cpp:1622-1629`). The same omission is why
  S0's sanitizer run failed to link (no `-fsanitize` flags reach the
  compile, not only missing `LDFLAGS`). The test also sets
  `execpath = $prefix/bin/swordfish` (lines 981, 990), so the icon argument
  must lie at `PREFIX/share/swordfish/icons/default-theme`; the default
  (line 6) is the system-installed `/usr/share/swordfish/...`, so without
  an argument it tests whatever icons an older installation left there.
  The file is not executable (mode 100644) and uses `$root`, not a build
  directory.
- **Impact**: Fragile builds (any configured define that changes a class
  used by the test causes undefined behaviour), no sanitizer coverage
  for the largest tree/list test, and silent use of stale installed icons.
- **Suggested fix**: Pass `"${configured_flags[@]}"` and `-I"$native"` like
  the other runners, default the icon directory to a temporary prefix
  that links the worktree's `icons/default-theme`, and drop the three
  stale exclusions once S16-002 is fixed.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: S16-002, S16-003; S0 lead `run-folder-expansion-regression.sh:39-44`.

### S16-005 - Runner interfaces are inconsistent and there is no single entry point

- **Severity**: Low
- **Category**: Conflict
- **Location**: `tests/run-*.sh` (15 files); `.gitignore:19-20`;
  `Makefile.am:93-112`
- **Evidence**:
  - Executable bit: 9 of 15 runners are mode 100644 (`command-link`,
    `file-copy`, `folder-expansion`, `launch-error`, `network-discovery`,
    `portable-deb`, `portable-profile`, `preview`, `theme-workflow`);
    6 are 100755. Docs call them variously with `bash`, `sh` or directly.
  - First argument: native build directory in six runners, icon
    directory in folder-expansion, `.deb` path in portable-deb, and
    nothing in the other seven.
  - Scratch location: `/tmp` in nine; inside the source tree in four
    (`tests/.custom-actions-run-*`, `.custom-actions-ui-run-*`,
    `.portable-profile-run-*`, `.system integration-%-run-*`).
    `.gitignore` covers only the first two, so a killed run leaves the
    other two as untracked folders.
  - Time limits: none in nine runners (archive-folder, file-copy,
    launch-error, portable-profile, custom-actions, search-engine,
    system-integration and the two Docker runners), fixed 20-240 s in the
    other six; no way to scale them (S0 saw three sanitizer timeouts).
  - `ulimit -c 0` in six runners only.
  - There is no `make check` or wrapper that runs the suite and reports a
    combined status; the handover lists 5 of the 15 runners.
  - Four Python tests have no runner at all: `icon-links-regression.py`
    is referenced only by `EXTRA_DIST` (`Makefile.am:109`), with no
    instructions anywhere; `native-directory-helper-regression.py` needs
    the built helper as its first argument and is documented only in
    `PROJECT-HISTORY.md:6536`; the network diagnostic and portable
    launcher tests are documented in `portable/README.md:522,555`.
  - The tests and fake helpers read 78 `SWORDFISH_TEST_*` variables (none
    is read by `src/`). 19 are `*_ONLY` switches that run one part of the
    three largest GUI programs (9 in custom-actions-ui, 9 in
    search-window, 2 in theme-workflow, `DIALOG_LAYOUT_ONLY` in two), and
    9 turn on screenshots or captures. Only 5 of the 19 appear in any
    document, each in a `PROJECT-HISTORY.md` narrative entry (for example
    `OVERFLOW_ONLY` at line 4293 and `WHEEL_ONLY` at line 6245); no
    runner or README lists them.
- **Impact**: New contributors and agents can't tell how to run the suite,
  hung GUI tests in the untimed runners block until killed, and
  interrupted runs litter the worktree. Re-running only the failing part
  of a large GUI program (runner limits 90-240 s) means finding its
  switch in the source.
- **Suggested fix**: Make all runners executable with one shell, one
  argument convention (`[build-dir]`), `/tmp` scratch, a
  `SWORDFISH_TEST_TIMEOUT_SCALE` factor, and add `tests/run-all.sh` (or
  `make check`) that runs the runnable set and prints a summary. List the
  `*_ONLY` and screenshot switches in a short `tests/README.md`.
- **Effort**: S
- **Confidence**: High
- **Verification**: `git ls-tree 69b03c20 tests/` modes and code reading;
  `git grep` of `SWORDFISH_TEST_` in `tests/`, `src/` and the documents.
- **Related**: S14-039 (docs say there is no test harness); S0 "S16 leads".

### S16-006 - The search-window libselinux fixture tests a `find` launch that no longer exists and needs a specific host `find`

- **Severity**: Low
- **Category**: Stale
- **Location**: `tests/run-search-window-regression.sh:17-28`;
  `tests/search-window-regression.cpp:4145-4156`
- **Evidence**: The runner builds an unversioned `libselinux.so.1`, runs
  the host's `find` with it and requires the loader warning
  (`grep -q 'no version information available'`, line 27), then prints
  `PASS: reproduced the reported libselinux version warning...`. The test
  then sets `LD_LIBRARY_PATH` to that folder and checks that a filename
  search returns `match.txt` (`PASS: filename search works with
  incompatible host libraries...`). The fixture was added for 0.0.3, when
  the search window ran `find -P`/`find -L` through `execvp`
  (`src/SearchWindow.cpp:803-807,1007` at `64dfde39`; history line 1058).
  Commit `d640421e` (1 December 2026) replaced that with `SearchEngine`,
  which reads folders in-process (`src/SearchEngine.cpp:430`); a
  baseline-wide search finds no remaining `find` launch in `src/`. The
  search check can therefore no longer fail for the reason it was written.
  Line 27 is a precondition on the host, not on Swordfish: on a system
  whose `find` is not linked against libselinux, `set -e` stops the whole
  runner before any Swordfish test. The following
  `xf_hostcommandoutput` checks (lines 4158-4165) still test the
  environment restoration and remain useful.
- **Impact**: A host-specific failure can block the largest search/UI
  suite, and one PASS line claims coverage that no longer exists.
- **Suggested fix**: Drop the runner's `find` precondition and the
  search part of the check, or replace it with a check that a host tool
  launched by the search window (for example "Open with") gets the host
  library path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code and history reading; `git grep` for `find`
  launches in `src/` at the baseline.
- **Related**: S16-005.

### S16-007 - The preview runner rebuilds in the source tree and compiles its test without the configured flags

- **Severity**: Low
- **Category**: Conflict
- **Location**: `tests/run-preview-regression.sh:7-13`;
  `tests/preview-regression.cpp:112,146`; `src/PreviewWorker.cpp:231-237`
- **Evidence**: The runner changes to the source root and runs
  `make -C src -j2 swordfish swordfish-preview` (line 8). It is the only
  runner that builds first (good), but it always builds in the source
  tree: it can't test an out-of-tree build, it fails in an unconfigured
  checkout, and it rebuilds the worktree's objects as a side effect while
  other runners may be linking them. Lines 9-13 then compile with plain
  `g++ -std=gnu++11 -Isrc $(fox-config --cflags)` and link only
  `src/Preview.o` and `src/AppLogger.o`: no `CXX`, no configured
  `CXXFLAGS`/`LDFLAGS`, no build-directory include. That is why S0 could
  not run it against the sanitizer build. The test always includes a
  `video.avi` fixture (lines 112, 146), whose preview needs the
  `ffmpegthumbnailer` program (`src/PreviewWorker.cpp:235`); the runner
  doesn't check for it, so on a host without it the run fails at that
  assert instead of skipping video.
- **Impact**: The preview checks can't run on sanitizer, release or
  out-of-tree builds, and running them silently rebuilds the in-tree
  build.
- **Suggested fix**: Take a build-directory argument like the other
  runners, run `make` there, reuse its `CXX`, `CXXFLAGS` and `LDFLAGS`,
  and skip the video case with a message when `ffmpegthumbnailer` is
  missing.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading; S0 runner table ("not run: runner
  hard-codes `g++ -std=gnu++11` with no flags").
- **Related**: S16-002, S16-003, S16-009; S0 "S16 leads".

### S16-008 - Several checks depend on timing margins or wait without a deadline

- **Severity**: Low
- **Category**: Stability
- **Location**: `tests/preview-regression.cpp:149-151`;
  `tests/search-engine-regression.cpp:107-108,246-249,264-267,333-338,371-376,389-391,401`;
  `tests/run-search-engine-regression.sh:9`;
  `tests/search-window-regression.cpp:504-508`;
  `tests/run-network-discovery-regression.sh:9`;
  `tests/portable-profile-ui-regression.py:404,409,437,467,485,489,493,533`;
  `src/XFileExplorer.cpp:4625`
- **Evidence**:
  - Fixed upper bounds on elapsed time: `Preview::request` must return in
    under 100 ms for each of eight formats (`preview-regression.cpp:149-151`),
    and `SearchEngine::stop()` must return in under 100 ms while a real
    whole-`/` search is running (`search-engine-regression.cpp:389-391`).
    Both measure wall-clock time on a possibly busy machine.
  - Waits without a deadline: four `while (!...finished)` loops in the
    search-engine test (lines 246, 264, 338, 376) poll forever, and its
    runner has no `timeout`, so an engine that never finishes hangs the
    run instead of failing. The search-window scan hook
    `blockSearchScanEnd` (`search-window-regression.cpp:504-508`) also
    spins on a flag with no deadline; only the runner's 180 s limit ends
    it.
  - The search-engine test hard-codes `/tmp/sf-search-XXXXXX` and doesn't
    check `mkdtemp` (line 107-108; a `NULL` result goes into a
    `std::string`). It ignores `TMPDIR` and the runner's own `run_dir`,
    creates more than 211,000 files there (200,003 for the result cap
    alone) and deletes them only at the very end (line 401), so a crash
    or kill leaves them in `/tmp`.
  - The network-discovery runner gives the whole program 20 s
    (`timeout 20s`); on this Codespace a passing run took
    `real 0m13.275s`, two thirds of the limit.
  - The portable-profile UI test proves that no "Portable settings
    changed" dialog appears by sleeping 1.2 s and then checking (eight
    places). The application checks every 1000 ms
    (`src/XFileExplorer.cpp:4625`), so on a slow machine a wrong dialog
    can appear after the check and the test still passes.
- **Impact**: False failures under load or sanitizers, hangs with no
  diagnostic, leftover fixture trees in `/tmp`, and false passes for the
  absence checks.
- **Suggested fix**: Replace upper time bounds with generous limits
  scaled by an environment factor, add deadlines to every polling loop and
  a `timeout` to every runner, use `$TMPDIR` with a checked `mkdtemp`,
  and wait for an observable event (for example a test-only log line
  after the settings check) before asserting absence.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading; network runner timed on this
  Codespace with `time bash tests/run-network-discovery-regression.sh`.
- **Related**: S16-005 (runner time limits).

### S16-009 - Runners don't check or list the host tools the tests need

- **Severity**: Low
- **Category**: Stability
- **Location**: `tests/run-*.sh`; for example
  `tests/archive-folder-regression.cpp:626-634` (`zip`),
  `tests/custom-actions-ui-regression.cpp:1518` (`xdotool`),
  `tests/portable-profile-ui-regression.py:36-42,164-212` (`openbox`,
  `xprop`, `xdotool`), `tests/run-search-window-regression.sh:54-61`
  (`openbox`, `xprop`), `tests/run-archive-folder-regression.sh:10`
  (`objcopy`), `tests/run-preview-regression.sh:9` (`fox-config`)
- **Evidence**: Beyond compilers and `-dev` packages, the suite needs
  `xvfb-run` (eight runners; the custom-actions UI runner starts `Xvfb`
  itself and needs `xauth`, `mcookie`, `xdpyinfo` and, with
  `SWORDFISH_TEST_WM=1`, `fluxbox`), `objcopy` (eight), `python3`,
  `openbox`, `xprop`, `xdotool`, `zip`, `ffmpegthumbnailer` (S16-007),
  `pkg-config` and `fox-config`, plus Docker for two runners. The
  folder-expansion test also runs the real host `lsblk` from
  `/usr/bin:/bin` and asserts that it succeeds
  (`folder-expansion-regression.cpp:1024-1029`). Only
  `run-command-link-regression.sh:14` (the Docker image) and the
  search-window `find` fixture (S16-006) check a prerequisite before
  starting. Everywhere else a missing tool shows up as an `assert`
  failure or a `set -e` exit partway through, for example
  `assert(system("xdotool mousemove 1278 898") == 0)` or the
  `zip -r 'created.zip'` command passed to `File::archive` in the archive
  test. No document lists the test prerequisites; the handover and
  `README.md` cover only build dependencies.
- **Impact**: On a fresh machine or CI image the first missing tool
  looks like a Swordfish regression, and each one is found only by
  running and failing.
- **Suggested fix**: Add a prerequisite check at the top of each runner
  (or in the shared helper from S16-003) that names the missing tools and
  exits with a distinct "skipped" status, and list the tools in the test
  documentation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading; tools found by searching the runners
  and tests for `execlp`, `system(`, `subprocess.run` and direct
  commands.
- **Related**: S16-003, S16-005, S16-007.

### S16-010 - The Custom Actions UI runner opens its test display on every network interface

- **Severity**: Low
- **Category**: Security
- **Location**: `tests/run-custom-actions-ui-regression.sh:48-53,76-80`
- **Evidence**: The runner starts
  `Xvfb ":$display_number" ... -nolock -nolisten unix -listen tcp -auth "$run_dir/authority"`
  and connects with `DISPLAY="localhost:$display_number"`. The display
  number is `200 + $$ % 10000`. Started the same way (display 347, fresh
  `mcookie` cookie), Xvfb listened on all addresses:
  `LISTEN 0      4096         0.0.0.0:6347       0.0.0.0:*` and
  `LISTEN 0      4096            [::]:6347          [::]:*`.
  The cookie file is the only protection. No other runner uses TCP
  (they use `xvfb-run`, which keeps the default Unix socket), and the
  history doesn't say why this one does (the line dates from `64dfde39`,
  0.0.3 beta 1). `-nolock` also skips the lock file that would report a
  clash with another server on the same number.
- **Impact**: While the suite runs (up to 180-240 s), any host that can
  reach the machine can connect to the port and attempt to authenticate;
  a leaked cookie would let it read and drive the test windows. On a
  shared machine a display-number clash shows up as a confusing
  `xdpyinfo` failure.
- **Suggested fix**: Use the default Unix socket with the same `-auth`
  file (as `xvfb-run -a` does for the other runners), connect with
  `DISPLAY=":$display_number"`, and drop `-nolock`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Ran Xvfb with the runner's options and listed the
  listening sockets with `ss -ltn`; the server was stopped afterwards.
- **Related**: S16-005, S16-009.

### S16-011 - The text editor, package commands, settings backup and several dialogs have no tests, including every area with a Critical finding in S12

- **Severity**: Medium
- **Category**: Stability
- **Location**: `tests/` as a whole; the link recipe that leaves the
  editor out (for example `tests/run-launch-error-regression.sh:14`);
  `.github/workflows/portable-release.yml:140`
- **Evidence**: A `grep` of `tests/` for each module's class name, header,
  message IDs and handlers found:
  - **swfw editor** (`src/WriteWindow.cpp`, `src/XFileWrite.cpp`, 2,855
    lines): no reference. All eight runners that link `src/*.o` exclude
    `WriteWindow.o` and `XFileWrite.o`. The two `swfw` hits are a fake
    launch target (`tests/custom-actions-ui-regression.cpp:145-154`) and
    a launcher symlink (`tests/portable-launcher-regression.py:64-65`).
    S12-002 to S12-006 (Critical: failed save closes the document, save
    truncates first, silent truncation on load, both Replace bugs) and
    S12-007 (High: printing, `ID_PRINT` at `src/WriteWindow.h:302`) sit
    here.
  - **Package query/install/uninstall** (`ID_PKG_QUERY`,
    `ID_PKG_INSTALL`, `ID_PKG_UNINSTALL`, `src/FilePanel.h:243-245`): no
    reference to the IDs, handlers, `dpkg` or `rpm`. S4-017 (Critical)
    is in this path.
  - **Settings backup and restore** (`ID_BACKUP_NOW`, `ID_BACKUP_RESTORE`,
    `ID_BACKUP_CHECK`, `src/Preferences.h:439-441`): no reference. S9-042,
    S9-043 and S9-048 (High) are in this path.
  - **Theme removal**: the one call,
    `tests/theme-workflow-regression.cpp:1076`, checks that a bundled
    theme is refused. Removing a custom theme followed by Apply, Escape or
    window close, where S9-001 and S9-018 (Critical) occur, is not tested.
  - **Properties**: `tests/folder-expansion-regression.cpp:1622-1630`
    opens it for one volume item to check the path. Applying changes to a
    multi-file selection (S11-003, High) is not tested.
  - **Dialogs with no reference at all**: `BookmarkDialog`,
    `ConnectDialog`, `KeyBindingsDialog`. Key bindings appear only as
    registry values for the Undo/Redo migration
    (`tests/custom-actions-ui-regression.cpp:3241-3245,3704-3706`).
  - **Custom Actions edge cases** named in S14 are missing from both
    Custom Actions tests: no `$` before a placeholder (S14-001), no
    folder with more than 256 entries (S14-003), no new action named
    after a skipped folder (S14-002).
  - **No automatic run**: CI runs only the portable-deb test, in the
    release workflow (`.github/workflows/portable-release.yml:140`);
    everything else depends on someone running the runners by hand
    (see S16-005).
- **Impact**: The audit's most serious data-loss defects are in code that
  no test executes, so fixing them has no safety net, and a future change
  can break the editor, package removal or backup restore without any
  test failing. The large GUI programs cover the file panels, transfers,
  Trash, mounts, themes and Custom Actions in depth, which can give a
  false sense that the whole application is covered.
- **Suggested fix**: When the Critical and High fixes from S4, S9, S11
  and S12 are made, add a regression case for each (the editor needs a
  runner that links `WriteWindow.o` and `XFileWrite.o` into an isolated
  `swfw`-style app). Run the runnable set in a CI job on pull requests
  (S16-005's `run-all.sh`).
- **Effort**: L
- **Confidence**: High
- **Verification**: `grep` of `tests/` for each class, header, message ID
  and handler named above; runner exclusion lists read in all eight
  linking runners.
- **Related**: S4-017, S9-001, S9-018, S9-042, S9-043, S9-048, S11-003,
  S12-002 to S12-007, S14-001 to S14-003, S16-005.

### S16-012 - Several GUI checks run only behind an undocumented switch, so the default runs never execute them

- **Severity**: Medium
- **Category**: Stale
- **Location**: `tests/custom-actions-ui-regression.cpp:92-165,492-520,1304-1447,1449-1538,3712-3723,3737-3761`;
  `tests/theme-workflow-regression.cpp:545-618,803-847,3719-3723`;
  `tests/search-window-regression.cpp:3973-4009,4097-4101`
- **Evidence**:
  - Each of these checks has one call site, inside an
    `if (getenv("SWORDFISH_TEST_..._ONLY"))` (or `SEARCH_LIMIT`) branch
    that ends in `std::_Exit(0)`, and no runner sets the variable:
    - custom-actions-ui: `checkLaunchEnvironment` (lines 92-165; "external
      launches receive host XDG settings and bundled Swordfish helpers
      retain portable settings") only under `ENVIRONMENT_ONLY`
      (3756-3761); `checkIndependentAreaZoom` (1304-1447) only under
      `ZOOM_AREAS_ONLY` (3712-3717); `checkFineFilePanelZoom`
      (1449-1538) only under `WHEEL_ONLY` (3718-3723); the Custom
      Actions dialog-footer assertions (492-520) and the block ending in
      PASS line 3752 only under `DIALOG_LAYOUT_ONLY` (3737-3755).
    - theme-workflow: `ThemeWorkflowRegression::dialogs` (803-847),
      which is the only caller of `checkDialogLayout` (545-618), only
      under `DIALOG_LAYOUT_ONLY` (3719-3723).
    - search-window: `checkSearchResultLimit` (3973-4009, "a real search
      stops at 200,000 results, displays the limit, and resets it") only
      under `SEARCH_LIMIT` (4097-4101). The `SEARCH_PERF` benchmark at
      4092-4096 is opt-in by design and prints timings only.
  - Runtime check on a clean debug build of the baseline in
    `/tmp/audit-s16/dbg` (no `SWORDFISH_TEST_*` set): the theme-workflow
    runner passed (rc 0, 83 s) and printed 29 of its 31 PASS lines; the
    missing two are `initial natural dialog size and persistent ordered
    actions after shrinking` and `Preferences and Theme Editor keep
    ordered actions outside scrolling content`. The search-window runner
    passed (rc 0, 128 s) and printed every PASS line except `a real
    search stops at 200,000 results, displays the limit, and resets it on
    the next search`. The custom-actions-ui runner was not run (it opens
    a TCP display, S16-010); its gaps follow from the call sites above.
  - The switches mean different things in different programs: in
    search-window every `*_ONLY` is "stop after this part" (all earlier
    parts still run, for example lines 4128 and 4354-4400), while in
    custom-actions-ui and theme-workflow several add a part the full run
    never reaches. `MAIN_TOOLBAR_ONLY` and `WHEEL_ONLY` also rewrite
    toolbar and zoom settings before the window is created (3690-3701),
    so those subsets start from a different state than the full run.
  - Only `DIALOG_LAYOUT_ONLY` and `WHEEL_ONLY` of these are mentioned in
    any document (`PROJECT-HISTORY.md:4339,6245`); see S16-005.
- **Impact**: About 510 lines of GUI checks, including the portable
  launch-environment check and the search-result cap display, don't run
  when the suite is run as documented, so a regression there passes. A
  reader who sees the PASS strings in the source would assume they're
  covered.
- **Suggested fix**: Call these checks in the default sequence (keeping
  the switches only as shortcuts that stop early), or have each runner
  make one extra invocation per switch-only part. Use one meaning for
  `*_ONLY` across the programs and print a `SKIP:` line for any part a
  run leaves out.
- **Effort**: S
- **Confidence**: High
- **Verification**: Call-site `grep` in all three programs; theme-workflow
  and search-window runners run from a clean `git archive 69b03c20`
  debug build, PASS strings in the source compared with the printed ones
  (`comm`).
- **Related**: S16-005 (undocumented switches), S16-011 (coverage gaps).

### S16-013 - Transfer locks use a fixed `/tmp` folder that tests share with the user's session and another local user can block

- **Severity**: Low
- **Category**: Security
- **Location**: `src/Transfer.cpp:597-615`;
  `tests/search-window-regression.cpp:1400-1540` (transfer window checks);
  `tests/run-search-window-regression.sh:5`
- **Evidence**: `DirectoryLocks::open`, called before every worker
  copy or move (`src/Transfer.cpp:823-830`, "Transfer could not
  start"), always uses `/tmp/swordfish-transfer-<uid>`. It `mkdir`s it with mode 0700, accepts
  `EEXIST`, then refuses the folder unless it is a directory owned by the
  user with no group or other bits (`info.st_uid != getuid() ||
  (info.st_mode & 077) != 0`), failing with "Unsafe or inaccessible
  transfer lock folder". Lock files inside are named by the SHA-256 of
  each path. The search-window runner keeps its `HOME` and files in a
  `mktemp -d` scratch folder that it removes, but its transfer checks
  still created this folder outside the scratch: after the clean-build
  run, `/tmp/swordfish-transfer-1000` remained (empty, `drwx------`,
  modified `2026-12-15 12:40:37`). No finding in S2, where `Transfer`
  was reviewed, covers this path. The only other runtime path in `src/`
  uses `XDG_RUNTIME_DIR` with a `/run/user/<uid>` fallback
  (`src/FilePanel.cpp:765-766`).
- **Impact**: On a multi-user machine, another local user can create
  `/tmp/swordfish-transfer-<uid>` first. The sticky `/tmp` stops the
  victim from removing it, and every worker copy or move then fails
  until an administrator deletes it. For the tests, the
  scratch folder doesn't hold all their state: a run leaves the folder
  behind, and a squatted or wrong-mode folder would fail the transfer
  checks for reasons unrelated to the code under test. Because lock
  names hash the full paths, test transfers in the scratch folder don't
  contend with the user's real transfers.
- **Suggested fix**: Put the lock folder under `XDG_RUNTIME_DIR` (as
  `FilePanel.cpp` already does, falling back to a private per-user
  folder), so the runner's isolated environment also isolates the locks.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading, plus the folder observed after the
  search-window run. Squatting by a second account was not reproduced;
  the refusal follows from the ownership check above and sticky `/tmp`
  semantics.
- **Related**: S2-009 (transfer request temporary file), S16-009.
