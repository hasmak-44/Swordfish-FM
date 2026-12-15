# S15 - Vendored code (`st/`, `libsn/`)

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, 11:45-12:03 UTC.
Audit only: no application, test, build or packaging changes.
Final: **9 findings: 0 Critical, 0 High, 3 Medium, 4 Low, 2 Info**.

## Coverage

Complete. Both vendored trees were compared line by line with their upstream
releases and upstream history, every Xfe/Swordfish change was reviewed, the
callers and build integration were traced, and all S0 leads tagged S15 were
resolved. The one initially High finding (S15-001) was reviewed
independently and lowered to Medium.

- Provenance: `st/` is suckless st 0.9.2 as modified by Xfe (ChangeLog:
  "upgrade st terminal to version 0.9.2", Xfe 2.0 era). `libsn/` is
  freedesktop startup-notification 0.12. Neither has changed in this
  repository since `36298512` ("Update to Xfe 2.1.1", 2025-05-30).
- Method: the baseline files were extracted with `git archive 69b03c20` and
  compared with the upstream release tarballs (`st-0.9.2.tar.gz` from
  dl.suckless.org, `startup-notification-0.12.tar.gz` from freedesktop.org),
  and with upstream st git after tag `0.9.2`. Both trees were normalised with
  the same clang-format style first, because Xfe reformatted st.
- `libsn/` against 0.12: identical apart from blank lines in `sn-common.c`
  and a forced `#define SN_API_NOT_YET_FROZEN` (`sn-common.h:35`). Upstream's
  `sn-internals.c` is empty and is correctly omitted.
- `st/` local changes (after normalisation, about 200 lines): the
  `main()` to `st()` rename with `extern "C"` in `x.h`; `usage()` removed and
  `EARGF()` changed to `exit(EXIT_FAILURE)`; `getdpi()` added and used in
  `xloadfonts()`; `termname` changed to `"Xfe"`; default colours changed to
  black on white; `_XOPEN_SOURCE`; `width = 0` initialiser in `tputc`; the
  `static` prototype of `selclear_` removed; an MIT licence block and Xfe
  ChangeLog added to `x.c`. Everything else is upstream 0.9.2.
- Use: `st()` is reached only from `xf_runst` (`src/xfeutils.cpp:2938`),
  called by `XFileExplorer::onCmdSu` (`XFileExplorer.cpp:6613`) and
  `MessageBox::onCmdSu` (`MessageBox.cpp:483`), to show a 60x4 password
  terminal for the sudo and su root modes. The default root mode is pkexec
  (`root_auth` 0, `Preferences.cpp:1553`), which doesn't use `st`.
  `libsn` provides launcher, launchee and monitor contexts for
  `startupnotification.cpp` and `main.cpp`. Both are compiled into
  `swordfish` and `swfw`.
- Build warnings (S0 leads): compiling upstream 0.9.2 and the vendored copy
  with `-Wall -Wextra` gives the same sign-compare (14), type-limits (7),
  missing-initialiser (4, `config.h:182-185`), unused-parameter (22) and
  fall-through (1) warnings. Upstream libsn 0.12 gives the same 7
  unused-parameter warnings. None was introduced by Xfe or Swordfish; the
  only difference is S15-007.
- `debian/copyright` lacking an `st/*` stanza is already S14-038 and is not
  repeated here.
- Probe: the frozen `st/x.c` and `st/st.c` were compiled with a small driver
  that registers an `atexit` marker, forks, and calls `st()` in the child as
  `xf_runst` does. It ran under Xvfb with openbox. Results are quoted in
  S15-001 and S15-002. No preloading or raw X clients were used.

## Findings

### S15-001 - The password terminal runs Swordfish's exit cleanup and deletes the live archive cache

- **Severity**: Medium (reported High; lowered by independent review)
- **Category**: Broken
- **Location**: `src/xfeutils.cpp:3008-3017` (`xf_runst`); `st/x.c:2353-2356`
  (`cmessage`); `st/st.c:768-776` (`die`), `:845-869` (`sigchld`),
  `:992-995` (`ttyread`); `src/ArchiveDirectory.cpp:725-728,764-765`
  (`removeOwnCache`, `cacheDirectory`).
- **Evidence**: `xf_runst` forks the GUI process and calls `st()` in the
  child without `exec`. `st` ends with `exit()`, not `_exit()`, on ordinary
  paths: the window is closed (`cmessage`: `ttyhangup(); exit(0);`), the
  command exits non-zero or on a signal (`sigchld` calls `die`, which calls
  `exit(1)`), and the pty reads EOF or fails (`ttyread`). Argument errors,
  display and font failures go through `die` or `exit` too, and so does the
  unreachable `exit(EXIT_SUCCESS)` after `st()` in `xf_runst`. Only the
  `sigchld` branch for a clean zero exit uses `_exit(0)`. If the pty EOF is
  seen first, `ttyread` calls `exit(0)` even then. `exit()` runs every
  `atexit` handler and static destructor inherited from the parent. After
  the user opens a file or a nested archive from inside an archive,
  `cacheDirectory()` sets `cacheRoot` to
  `<user cache>/swordfish/archives/<parent pid>` (`g_get_user_cache_dir()`,
  normally `~/.cache`, `:734`) and calls `atexit(removeOwnCache)`. The child inherits both, and `removeOwnCache`
  doesn't check the PID, so the child removes the parent's live folder. The
  recursive removal restores owner permissions before it descends
  (`:691-712`), so the read-only snapshot modes don't protect it. Probe
  output (frozen `st` with an `atexit` marker, fork, then `st()`):
  - Command `exit 1`, as su or sudo after a failed password:
    `child exited with status 1`,
    `parent=997050 child=997051 exited=1 code=1`, marker
    `atexit-ran pid=997051`.
  - Command `exit 0`: `parent=997063 child=997064 exited=1 code=0`, marker
    `none`.
  - Window closed with Alt+F4 while waiting:
    `parent=997107 child=997108 exited=1 code=0`, marker
    `atexit-ran pid=997108`.
- **Impact**: In sudo or su root mode, cancelling the password window or
  failing authentication deletes the running Swordfish's "Open from Archive"
  copies (`open-XXXXXX/`) and nested-archive files (`nested-XXXXXX`). Files
  still open in a viewer or editor disappear from under it, and further work
  in a nested archive fails until it is reopened. The copies are read-only
  snapshots (`0444`/`0500`, `:2236-2238`), and the UI directs editing to Edit
  a Copy, which saves elsewhere (`FilePanel.cpp:2858-2860`). The archives
  themselves and normal edited copies are therefore not lost, and the
  deleted copies can be recreated. With the default su command, the dialog's
  su launch (`MessageBox::onCmdSu`) exits non-zero for ordinary folders
  (S11-009), so it takes this path every time. Other inherited exit handlers
  also run in the child, and any `stdout` data the parent had buffered at
  the fork is written a second time. The pkexec default is not affected.
- **Suggested fix**: Don't run parent exit-time code in the child. Either
  exec a separate helper (for example `swordfish --st ...` or a small
  `swordfish-st` program) rather than calling `st()` in a fork, or end every
  child exit path with `_exit()`: `die`, `cmessage`, `ttyread`, `EARGF` and
  the argument-error default (flushing `stderr` first), plus the fallback in
  `xf_runst`. In either case, record the creating PID and make
  `removeOwnCache` do nothing in any other process.
- **Effort**: S
- **Confidence**: High
- **Verification**: Reproduced (exit-handler probe). Downgraded to Medium by
  independent review (rubber-duck; model identifier unavailable). The review
  confirmed the fork without exec, the `exit()` paths and the inherited
  cache removal from baseline code. It found the original "saved edits are
  lost" impact overstated because opened copies are read-only snapshots.
- **Related**: S15-002, S15-004 (upstream `sigchld` fix), S11-009, S2
  (archive cache).

### S15-002 - Portable sudo keeps the root session inside the password window; closing it kills root Swordfish

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:6574-6581,6613` (`onCmdSu`);
  `src/xfedefs.h:309`; `st/x.c:2353-2356`; `st/st.c:1131-1135`
  (`ttyhangup`).
- **Evidence**: The native default is `sudo -b swordfish`. In the portable
  build, `onCmdSu` replaces it with
  `sudo env SWORDFISH_PORTABLE=1 '<AppRun>'`, without `-b`. sudo then runs
  root Swordfish in the foreground of `st`'s pty. The 60x4 window stays open
  for the whole root session and receives root Swordfish's `stderr`.
  Closing it calls `ttyhangup()` (`kill(pid, SIGHUP)`), which sudo passes
  on to the command. Probe (same harness, `-e sudo -n env PROBE=1 sh -c`
  with a `HUP` trap, then Alt+F4): the root command recorded
  `got-HUP-as-uid-0`, and the parent showed
  `parent=997891 child=997892 exited=1 code=0`. Swordfish installs no
  `SIGHUP` handler (`main.cpp`, `XFileExplorer.cpp`, `xfeutils.cpp`), and
  `AppRun` `exec`s the binary (`portable/AppRun:108`). The root instance
  therefore ends at once, without saving. When root Swordfish exits
  non-zero, `st` also takes the `die` path from S15-001. The portable test
  calls `sudo` directly (`tests/portable-profile-ui-regression.py:443-457`),
  so this route is not tested.
- **Impact**: Portable users of sudo root mode get a small terminal that
  must stay open. Closing it, which is natural after typing the password,
  kills the root window and any root copy or move in progress, which can
  leave files half-copied.
- **Suggested fix**: Use `sudo -b env SWORDFISH_PORTABLE=1 ...`, as the
  native default does, and add a check through `xf_runst`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Not required (Medium)
- **Related**: S15-001, S15-003, PROJECT-HISTORY.md section 3.4 (portable
  root routed through `AppRun`).

### S15-003 - The "Launch as root" button in dialogs ignores portable mode

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/MessageBox.cpp:384-483` (`MessageBox::onCmdSu`,
  especially `:432,448,455`); compare `src/XFileExplorer.cpp:6524-6539,
  6574-6581`.
- **Evidence**: Found while tracing `xf_runst` callers; it belongs with S11.
  `XFileExplorer::onCmdSu` replaces the default pkexec and sudo commands in
  portable mode. It runs the bundle's `AppRun` and forwards `DISPLAY` and
  `XAUTHORITY`. History section 3.4 records that without this, portable root
  launches authenticated but showed no window. `MessageBox::onCmdSu` reads
  the same defaults (`pkexec swordfish`, `sudo -b swordfish`, the su
  command) but has no `SWORDFISH_PORTABLE` check, so it starts whatever
  `swordfish` root's `PATH` finds.
- **Impact**: In the portable build, "Launch as root" from a dialog either
  fails, possibly with no window, or starts a different, system-installed
  Swordfish. The main-window root command works.
- **Suggested fix**: Move the command construction into one helper shared
  by both handlers, so portable routing, quoting (S11-008) and the su form
  (S11-009) are fixed once.
- **Effort**: S
- **Confidence**: High (code)
- **Verification**: Not required (Medium)
- **Related**: S11-008, S11-009, S5 (`onCmdSu`), S15-002.

### S15-004 - Vendored st lacks the upstream fixes made since 0.9.2

- **Severity**: Low
- **Category**: Stability
- **Location**: `st/st.c:845-869` (`sigchld`), `:1157` (`tsetdirt`),
  `:1413` (`tsetchar`), `:3136` (`draw`); `st/x.c:2145` (`xseturgency`).
- **Evidence**: After normalisation, the vendored `st.c` is upstream 0.9.2
  plus two trivial edits. Upstream st git has these fixes since tag `0.9.2`:
  - In 0.9.3 (2025-08-09): `6009e6e` (`ESC [1J` on the second line left the
    first line uncleared), `98610fc` (`CSI ? u` treated as DECRC),
    `f114bce` (`CSI 58`), `d6c4318` (OSC 110-112), `a0274bc` (embedding
    BadMatch) and `5dbcca4` (colons in SGR).
  - After 0.9.3: `04ce0d6` (`sigchld` called `die()`, so `vfprintf` and
    `exit` ran inside a signal handler and "can make st hang or crash"),
    `688f70a` (`tsetdirt` out-of-bounds access with zero rows), `3caed3e`
    (`XGetWMHints` NULL dereference) and `2f02c15` (out-of-bounds write
    before the line start; upstream reproducer
    `printf '\u4e00\r\033[PA'`).
- **Impact**: Limited, because this terminal only shows su or sudo output,
  plus root Swordfish's `stderr` in the portable sudo case (S15-002). That
  output can include a folder name: the dialog's su path prints
  `su: user <path> does not exist` (S11-009). A crafted name could hit
  the `2f02c15` write. A crash ends the password window. In the portable
  sudo case it also hangs up root Swordfish (S15-002). The `sigchld`
  defect is the signal-handler side of S15-001.
- **Suggested fix**: Rebase the vendored copy on current upstream and keep
  the Xfe changes as a short patch list, or remove `st` (S15-009).
- **Effort**: M
- **Confidence**: High (upstream diff); no probe of the crafted-name case.
- **Verification**: Not required (Low)
- **Related**: S15-001, S15-002, S15-009, S11-009.

### S15-005 - `TERM=Xfe` names a terminal type that doesn't exist and is passed to root Swordfish

- **Severity**: Low
- **Category**: Stale
- **Location**: `st/config.h:77`; `st/st.c:831` (`execsh`); `st/x.c:1050-1051`
  (`xhints`).
- **Evidence**: Upstream sets `termname = "st-256color"`. Xfe changed it to
  `"Xfe"` back with st 0.8.2 (`ChangeLog:350`: `change st terminal name to
  "Xfe"`), apparently for the window class, which `xhints` takes from `termname`. `execsh` also
  exports it as `TERM`. No `Xfe` terminfo entry exists. `su` without `-l`
  keeps `TERM`, and so does sudo: `TERM=Xfe sudo -n env` printed
  `TERM=Xfe`. `TERM=Xfe tput cols` printed `tput: unknown terminal "Xfe"`.
  The root window's class is also the old Xfe name.
- **Impact**: Root Swordfish started through sudo or su, and every command
  it runs (Command Window, Custom Actions, scripts), sees an unknown
  terminal type. Terminfo-based tools then fail or fall back. Window
  managers group or label the password window as "Xfe".
- **Suggested fix**: Restore an existing `termname` (`st-256color` falls
  back badly without st's terminfo, so `xterm-256color` is safer). Pass
  `-c Swordfish -n swordfish` from `xf_runst` callers for the class.
- **Effort**: S
- **Confidence**: High
- **Verification**: Not required (Low)
- **Related**: S15-002.

### S15-006 - `getdpi()` opens an unchecked second display connection, and the font size can be read uninitialised

- **Severity**: Low
- **Category**: Stability
- **Location**: `st/x.c:1183-1214` (`getdpi`), `:1217-1245` (`xloadfonts`),
  called from `:1432` (`xinit`) and `:372` (`zoomabs`).
- **Evidence**: The Xfe addition `getdpi()` calls `XOpenDisplay(NULL)` on
  every font load: once at start and again on each zoom shortcut. It doesn't
  check for NULL, always uses screen 0 rather than `xw.scr`, and divides by
  `DisplayWidthMM`/`DisplayHeightMM` without checking for 0. `xloadfonts`
  ignores the result of `FcPatternGetDouble(pattern, FC_PIXEL_SIZE, 0,
  &fontval)`. A font string without `pixelsize` (for example `size=10` or
  an XLFD) leaves `fontval` uninitialised, and that value then becomes the
  pixel size. The local `double floor(double);` repeats `<math.h>`. Today
  both callers pass `pixelsize=`, so the uninitialised read is latent.
- **Impact**: Normally none. If the second connection fails, the password
  window crashes. A future caller or user `st` font without `pixelsize`
  would get a random font size.
- **Suggested fix**: Use `xw.dpy` and `xw.scr`. Skip scaling when the
  millimetre size is 0. Scale only if `FcPatternGetDouble` returns
  `FcResultMatch`. Drop the redeclaration.
- **Effort**: S
- **Confidence**: High (code)
- **Verification**: Not required (Low)
- **Related**: S5-011 (also notes the unescaped font family in the same
  `-f` argument).

### S15-007 - `selclear_` became an unused global, and the Xfe change note says it was removed

- **Severity**: Low
- **Category**: Stale
- **Location**: `st/x.c:746-750` (`selclear_`), `:269` (commented-out
  handler entry), `:50` (Xfe change note).
- **Evidence**: Upstream declares `static void selclear_(XEvent *);` and
  leaves its handler entry commented out. Compiled upstream, it gives the
  only `-Wunused-function` warning. Xfe removed the `static` prototype
  ("removed unused selclean() function") but kept the definition. It is now
  an external, unreferenced symbol in both programs (S0 linker list: `st/x.o
  selclear_`), and the warning is hidden. The other S0 leads were checked:
  the sign-compare, type-limits, missing-initialiser, unused-parameter and
  fall-through warnings, and the cppcheck `st/` items, are identical in
  upstream 0.9.2. In libsn, the cppcheck item at `sn-xmessages.c:713` is
  upstream design (`unescape_string_inplace` always returns TRUE), and the
  42 unused libsn functions are normal library API. Trimming them is not
  worth diverging from upstream; S15-008 removes them from the tree instead.
- **Impact**: Maintenance noise only.
- **Suggested fix**: Delete `selclear_` or restore `static`, and correct
  the note. Compile vendored C with per-file warning suppression, or accept
  the upstream warnings explicitly, so new project warnings stand out.
- **Effort**: S
- **Confidence**: High
- **Verification**: Not required (Low)
- **Related**: S0 `gc-unused-functions.txt`, `gcc-warnings-extra.txt`.

### S15-008 - Vendored libsn is stock 0.12 and could come from the system

- **Severity**: Info
- **Category**: Prune
- **Location**: `libsn/` (4,212 lines); `src/Makefile.am:79-86,129-136`;
  `configure.ac:186-207`.
- **Evidence**: The copy matches the startup-notification 0.12 release
  except for blank lines and the forced `SN_API_NOT_YET_FROZEN`. 0.12
  (2011) is still the latest release. Its only later code fix (`a7e49fe`,
  64-bit `time_t` on 32-bit systems) changes
  `sn_startup_sequence_get_initiated_time` and `_get_last_active_time`, which
  Swordfish never calls. Distributions ship the same library
  (`libstartup-notification-1.0` in pkg-config). The bundled sources are
  compiled separately into `swordfish` and `swfw`. `configure` requires
  `xcb-event` only for the header macro `XCB_EVENT_RESPONSE_TYPE`
  (`sn-common.c:379`). `$xcb_event_LIBS` is never linked, and no xcb
  `CFLAGS` are added. This works only because the headers are on the
  default include path.
- **Impact**: About 4.2k lines of third-party code to maintain, two
  compilations of it, and an extra `-dev` build dependency (xcb-util) for one
  macro.
- **Suggested fix**: Use `PKG_CHECK_MODULES([SN],
  [libstartup-notification-1.0])` and let the portable bundler copy the
  library. If it stays vendored, build it once as a convenience library and
  drop the `xcb-event` check.
- **Effort**: M
- **Confidence**: High
- **Verification**: Not required (Info)
- **Related**: S14 (build system), S18.

### S15-009 - st exists only to show a sudo/su password prompt

- **Severity**: Info
- **Category**: Simplify
- **Location**: `st/` (6,459 lines); `src/xfeutils.cpp:2938-3047`
  (`xf_runst`); `src/XFileExplorer.cpp:6550-6613`;
  `src/MessageBox.cpp:440-483`.
- **Evidence**: The only use is a 60x4 terminal that runs the sudo or su
  command for the non-default root modes. In `swfw`, it is reachable only
  through the dialog root button, which crashes there first (S11-001). The
  embedding is the cause of S15-001 (fork without exec), S15-002
  (terminal lifetime tied to the root session), S15-004 (stale terminal
  emulator), S15-005 and S15-006. Its colours are fixed black on white
  (`config.h:133-135`), so it ignores Swordfish themes.
- **Impact**: A full terminal emulator with its own fonts, escape-sequence
  parser and exit paths for a password prompt.
- **Suggested fix**: Replace it with a FOX password dialog used as the
  `SUDO_ASKPASS` helper (`sudo -A -b ...`). Run su in a pty owned by a small
  helper, or drop su mode in favour of pkexec and sudo. Then remove `st/`
  and its Xft/fontconfig use from `swfw`. If `st` is kept, at least fix
  S15-001 and S15-002.
- **Effort**: M
- **Confidence**: Medium (design proposal)
- **Verification**: Not required (Info)
- **Related**: S15-001 to S15-006, S11-001, S11-008, S11-009.
