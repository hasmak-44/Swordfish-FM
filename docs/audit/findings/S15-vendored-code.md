# S15 - Vendored code (`st/`, `libsn/`)

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, from 11:45 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage

In progress.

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

- **Severity**: High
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
  display and font failures go through `die` or `exit` too. Only a clean
  zero exit uses `_exit(0)`. `exit()` runs every `atexit` handler and static
  destructor inherited from the parent. After the user opens a file or a
  nested archive from inside an archive, `cacheDirectory()` sets `cacheRoot`
  to `~/.cache/swordfish/archives/<parent pid>` and calls
  `atexit(removeOwnCache)`. The child inherits both and removes the parent's
  live folder. Probe output (frozen `st` with an `atexit` marker, fork, then
  `st()`):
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
  copies (`open-XXXXXX/`) and nested-archive files (`nested-XXXXXX`). Edits
  the user saved into an opened copy are lost, editors can't save again, and
  further work in a nested archive fails. The su launch from the dialog
  button (`MessageBox::onCmdSu`) always exits non-zero (S11-009), so it
  takes this path every time. Other
  inherited exit handlers also run in the child, and unflushed parent
  `stdout` data is written a second time. The pkexec default is not
  affected.
- **Suggested fix**: Don't run parent exit-time code in the child. Either
  end the vendored `st` with `_exit()` in `die`, `cmessage` and `ttyread`
  (flushing `stderr` first), or exec a separate helper (for example
  `swordfish --st ...` or a small `swordfish-st` program) rather than calling
  `st()` in a fork. As a safeguard, record the creating PID and make
  `removeOwnCache` do nothing in any other process.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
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
