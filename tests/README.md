# Swordfish regression tests

Use an unprivileged Linux account. From a fresh source tree:

```sh
./configure --enable-debug
make -j2
tests/run-all.sh
```

Repeat in a second clean tree with `./configure --enable-release`. Do not
change flags in a build full of old objects. Regenerate with `./autogen.sh`
when changing the Autotools inputs, not as a workaround for broken tracked
templates. In Codespaces put `/usr/bin` first in `PATH` and stage builds
under `/tmp`.

The suite runs serially. It includes the standalone Python checks, native
directory helper, Docker command-link test, real preview decoders and GUI
checks under private, local-only Xvfb displays. Allow several minutes, a
writable `/dev/shm` on a separate device, and at least 220,000 free inodes
for the search fixtures. Do not overlap GUI runs or compete with a build
when measuring responsiveness.

## Requirements

- Native build dependencies: see `debian/control` in the repository.
  On Ubuntu 24.04, `apt-get build-dep .` from the checkout reads this list.
  Use FOX 1.6 and libarchive with encrypted ZIP support.
- Bash, GNU make and coreutils, binutils (`objcopy`), Python 3, `tar`,
  `gzip`, `zip`, `unzip`, `rsvg-convert` (librsvg2-bin),
  `ffmpegthumbnailer`, `gio`, `lsblk` and `mcookie` (util-linux), `strace` with
  `--kill-on-exit`, Xvfb and `xvfb-run`, `xauth`, `xdotool`, `xprop`
  (x11-utils), libXtst, Openbox and fonts. ImageMagick `import`
  is needed for optional window captures outside the theme suite.
- `localedef`, the `de_DE` locale source and the UTF-8 charmap (the `locales`
  package on Debian/Ubuntu) for the private decimal-comma regression.
- Docker and a local image with `sh`, `g++` and coreutils. The command-link
  check uses the architecture's portable builder image by default. To use a
  different compiler image, e.g. in CI:

  ```sh
  docker pull gcc:13-bookworm
  export SWORDFISH_TEST_IMAGE=gcc:13-bookworm
  ```

  The helper runs as root **only inside the disposable container**, with
  networking off and the source mounted read-only.

An individual script returns 77 for a missing prerequisite, 2 for invalid
usage, and nonzero for a failure or timeout. `run-all.sh` fails on any
failed or unexpectedly skipped check. Its summary lists two optional
fixtures separately when not requested:

- `SWORDFISH_TEST_ROOT=1` enables the portable-profile root-window test.
  Use only in an attended session with `sudo -A` configured.
- `SWORDFISH_TEST_DEB=/absolute/path/to/package.deb` enables the portable
  Debian install/reinstall/removal test in Docker. That runner takes the
  `.deb` path **instead of** a build directory.

## CI verification

`ci-wait.sh` verifies the GitHub Actions run for one commit under the bounded
wait rule (`.clinerules` section 6). One invocation is one bounded check: it
counts the check in `/tmp/poll-<target>.count` **before** calling the API, makes
at most one API call (retried once only when the result is unobservable), and
refuses to run once the cap is reached.

```sh
CI_WAIT_WAIT=900 setsid nohup tests/ci-wait.sh <commit-sha> > /tmp/ci.log 2>&1 </dev/null &
timeout 960 bash -c 'until grep -q "^EXIT:" /tmp/ci.log; do sleep 15; done'
tail -20 /tmp/ci.log
```

`CI_WAIT_WAIT` is the deadline the script waits under, so a fresh run is waited for
**inside** one check and the check is never repeated across turns.

`<target>` defaults to the workflow name with spaces replaced by dashes, and
`<workflow>` defaults to `Native regressions`. The sha may be abbreviated; it is
resolved with `git rev-parse` first, because the API matches `head_sha` exactly and
a short sha finds nothing. A run counts as verified only when the API reports
`status: completed` and every job's `conclusion` is `success`.

Exit codes: `0` verified, `1` completed but a job failed, `2` invalid usage,
`3` poll cap reached and no check was made, `4` no run exists for that commit,
`5` still queued or in progress, `77` a prerequisite is missing or the API was
unreachable.

Environment: `CI_WAIT_MAX_CHECKS` (default 10), `CI_WAIT_WAIT` (seconds one check
waits for the run, default 0 = a single look), `CI_WAIT_INTERVAL` (seconds between
internal polls, default 60), `CI_WAIT_TIMEOUT` (seconds per API call, default 25),
`CI_WAIT_REPO` (`owner/repo`, default parsed from the `origin` remote),
`CI_WAIT_COUNT_DIR` (default `/tmp`), `CI_WAIT_API_BASE` (default
`https://api.github.com`; point it at a dead endpoint to exercise the retry path
offline), and `CI_WAIT_TOKEN` (falls back to `GITHUB_TOKEN` or `GH_TOKEN`). An
unauthenticated client is limited to 60 API calls per hour, which a wait can use up,
so set a token when you have one. It needs `curl` and `python3`, and it is not part
of `run-all.sh`.

## Individual runs

Use `tests/run-<name>-regression.sh [build-dir]` or
`tests/run-all.sh [build-dir]`. The default is the source root. For a
separate configured build, run the scripts from its own source checkout:

```sh
tests/run-file-copy-regression.sh /tmp/swordfish-build
tests/run-file-containment-regression.sh /tmp/swordfish-build
tests/run-folder-expansion-regression.sh /tmp/swordfish-build
tests/run-clipboard-regression.sh /tmp/swordfish-build
SWORDFISH_TEST_WM=1 tests/run-custom-actions-ui-regression.sh
SWORDFISH_TEST_DROPS_ONLY=1 tests/run-search-window-regression.sh
```

The runners use the selected Makefile's compiler, flags, libraries, object
list and generated defaults. They build what they link, enable assertions
in the test code even for release builds and use the checkout icons. No
installation is needed. Custom Actions UI accepts an optional second
argument for an alternate default theme. Only the individual preview
runner accepts `PREVIEW_TEST_WORKER` to substitute a decoder.

Scratch directories are created below `SWORDFISH_TEST_TMPDIR`, `TMPDIR`
or `/tmp` and removed on exit. The system-integration test builds there
but runs its temporary bundle in a private directory under the caller's
home. Helper discovery requires every parent to belong to the caller or
root and not be writable by group or others. The test reports unavailable
instead of omitting positive discovery on an unsuitable host.
`SWORDFISH_TEST_TIMEOUT_SCALE` (integer
1-999, default 1) scales runner limits and shared test deadlines for slow
machines or instrumented builds. It does not alter production timeouts.
Record the scale with the results; a scaled timing check is not evidence
of meeting the unscaled bound.

For the optional nested bind-mount containment cases, run
`SWORDFISH_TEST_BIND_MOUNTS=1 tests/run-file-containment-regression.sh`.
They require unprivileged user and mount namespaces and use a private mount
namespace; a failure to create it fails the requested run.

## GUI cases and captures

Set **one** of the following suffixes with the prefix `SWORDFISH_TEST_`
to `1` for an individual run. Some stop after the named check, including
its prerequisites. Others select a fresh scenario. The full runner refuses
these selectors, including the benchmark and internal restore modes.

| Runner | Suffixes |
| --- | --- |
| `custom-actions-ui` | `MAIN_TOOLBAR_ONLY`, `UNDO_REDO_ONLY`, `OVERFLOW_ONLY`, `APPEARANCE_ONLY`, `SCRIPTS_ONLY`, `ENVIRONMENT_ONLY`, `ZOOM_AREAS_ONLY`, `WHEEL_ONLY`, `DIALOG_LAYOUT_ONLY` |
| `theme-workflow` | `CHOOSER_ONLY`, `THEME_BOUNDARY_ONLY`, `PREFERENCES_CANCEL_ONLY`, `DIALOG_LAYOUT_ONLY`, `THEME_PERSISTENCE_ONLY`, `H43_FIFO_ONLY`, `THEME_REMOVE_ONLY`, `DIRECTORY_MODES_ONLY`, `MOUNT_TIMEOUT_ONLY`, `BINDING_CANCEL_ONLY`, `PROPERTIES_LIFECYCLE_ONLY`, `THEME_CURRENT_ONLY`, `THEME_SAVE_CANCEL_ONLY`, `PALETTE_INDEX_ONLY`, `NUMERIC_LOCALE_ONLY`, `GRAPHIC_REPLACE_ONLY`, `PALETTE_FILES_ONLY`, `COMMAND_DISMISS_ONLY`, `THEME_TIMING_ONLY` |
| `search-window` | `SEARCH_ONLY`, `ICON_SIZES_ONLY`, `CTRL_WHEEL_ONLY`, `INLINE_RENAME_ONLY`, `SEARCH_ACTIONS_ONLY`, `DELETE_ONLY`, `DROPS_ONLY`, `COLUMNS_ONLY`, `TAB_RESTORE_ONLY`, `SEARCH_LIMIT`, `SEARCH_PERF` |

`SWORDFISH_TEST_PREFERENCES_CANCEL_ONLY=1` checks Cancel, Escape and window
close on a reused Preferences dialog. Set it to `button`, `escape` or
`close` to isolate one route for a baseline control.

`SWORDFISH_TEST_DIRECTORY_MODES_ONLY=1` checks both applied directory
choices after Cancel and reopening. Set it to `newtab` to isolate the new-tab
assertion when running against an unfixed baseline.

`SWORDFISH_TEST_MOUNT_TIMEOUT_ONLY=1` checks that the mount-warning delay is
saved only by Apply or OK, including Cancel and reopening after Apply.

`SWORDFISH_TEST_BINDING_CANCEL_ONLY=1` checks key-editor Cancel, Escape and
window close, including reopening and Accept. Set it to `button`, `escape` or
`close` to isolate a dismissal route.

`SWORDFISH_TEST_PROPERTIES_LIFECYCLE_ONLY=1` checks Properties dismissal and
worker cleanup. Set it to `button`, `escape` or `close` to isolate a route.

`SWORDFISH_TEST_THEME_CURRENT_ONLY=1` checks Edit current after saving and
verifies that overwriting preserves the saved appearance.

`SWORDFISH_TEST_THEME_SAVE_CANCEL_ONLY=1` checks cancelled saves preserve
pending edits and undo/redo history, and successful saves retain undo.

`SWORDFISH_TEST_PALETTE_INDEX_ONLY=1` checks invalid shared palette indexes
cannot be overwritten, while valid shared and theme palettes still save.

`SWORDFISH_TEST_NUMERIC_LOCALE_ONLY=1` checks colour codes and gradient
round-trips in a private decimal-comma locale; it requires `localedef` and
the `de_DE` locale source and UTF-8 charmap.

`SWORDFISH_TEST_GRAPHIC_REPLACE_ONLY=1` injects a file-size write failure
while importing and replacing an image, texture and pattern.

`SWORDFISH_TEST_PALETTE_FILES_ONLY=1` checks palette file formats and
round-trip boundaries.

`SWORDFISH_TEST_COMMAND_DISMISS_ONLY=1` checks running-command dismissal,
explicit cancellation and completed-window cleanup.

`SWORDFISH_TEST_THEME_TIMING_ONLY=1` prints unchanged OK and changed Apply
durations for one and 108 synthetic custom themes; it is a diagnostic
measurement, not a timing pass/fail threshold or a real-profile benchmark.
Add `SWORDFISH_TEST_THEME_TIMING_PROPERTIES=1` to give each synthetic theme
1000 palette properties when investigating property-heavy libraries.

`SWORDFISH_TEST_THEME_BOUNDARY_ONLY=1` checks preservation of custom and
legacy themes with missing, invalid and entirely absent bundled theme files.
Set it to `missing`, `invalid` or `empty` to isolate a baseline case.

Without selectors the runners also exercise the launch environment, area
zoom, fine wheel zoom, both dialog layouts and the 200,000-result search
limit, each in a new profile. `SEARCH_PERF` is an opt-in benchmark.
`SWORDFISH_TEST_WM=1` adds Openbox to Custom Actions UI (used by the full
suite) or search-window. Portable profiles always use Openbox.
`SWORDFISH_TEST_DEBUG=1` runs native GUI tests under GDB.

For screenshots, set an existing output directory in
`SWORDFISH_THEME_SCREENSHOTS` or `SWORDFISH_TEST_` followed by
`CUSTOM_ACTIONS_SCREENSHOTS`, `UNDO_REDO_SCREENSHOTS`, `SCRIPT_SCREENSHOTS`,
`TRANSFER_SCREENSHOTS`, `MISSING_PATH_SCREENSHOTS` or `ICON_SIZE_SCREENSHOTS`.
`SWORDFISH_TEST_DELETE_DIALOG_SCREENSHOT` takes a **file** name. Use
`SWORDFISH_TEST_DIALOG_HOST_THEME=light` or `dark` for the theme dialog
checks; `SWORDFISH_TEST_LIGHT_PROGRESS` and `SWORDFISH_TEST_COLUMNS_DARK`
select alternate transfer/column palettes.

The theme dialog-layout case also sends Add to Archive's format commands
and checks the resulting path, selection and label contrast. With
`SWORDFISH_THEME_SCREENSHOTS` it captures all twelve formats at default
and narrow widths, a long path, a multi-file suggestion and the popup.

## Adding a regression

Use the shared build fragment and `TestDeadline` for bounded condition
waits. Exercise a real failure in a private fixture, not just the success
case. `lib/FailureFixtures.h` supplies a full device, inaccessible folders,
directory/FIFO collisions, link loops and a scoped file-size limit; use
the limit in an isolated child. For removal during a scan, see the barrier
in `search-engine-regression.cpp`. Register new checks in the default
sequence and `Makefile.am`, and check their failure and success exit codes.

The archive-folder runner uses `FailureFixtures::NoNewProcesses` to
temporarily lower its own soft `RLIMIT_NPROC` to zero. Run it as a normal
user: the index and extraction checks need the kernel to refuse a new
thread. The runner restores the limit before checking recovery. Its
link-time fixtures can also return `ARCHIVE_RETRY` between two real
headers and remove a staged folder just before timestamp restoration.

For archive publication, the runner simulates unavailable exclusive
rename support and creates a competing file immediately before the
fallback. It also pauses publication at a real completed item so FOX can
cancel before the next item or after the worker exits. Permission checks
use private unwritable folders. The search-window runner checks the
visible destination pane without its periodic refresh and records the
actual editor argument after Edit a Copy.
