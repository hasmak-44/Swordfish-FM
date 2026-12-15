# Codespace Handover

This is the required session-start guide for continuing Swordfish FM work in a
new or resumed Codespace. Read it with the repository instructions and the
latest dated entry in `PROJECT-HISTORY.md`.

## Start of each session

1. Read `AGENTS.md`, `.github/copilot-instructions.md`, this file, and the latest
   dated `PROJECT-HISTORY.md` section.
2. Run `git status --short --branch`, `git log -1 --oneline`, and inspect the
   configured remotes. Treat the live repository state as authoritative; this
   document is a guide, not a substitute for checking the branch and worktree.
3. Preserve all user changes. Never use `git clean`, `git reset --hard`, or
   checkout/revert commands to discard work. Generated autotools files,
   translation catalogs, and untracked binaries may be present after builds;
   identify their origin and stage only intentional source, test, and docs files.
4. During audit fixes, keep `portable-layout` for that work only. Push each
   ready checkpoint to `origin/portable-layout` without asking each time.
   Check the outgoing commits first, use a normal fast-forward push and verify
   the remote commit. Report any work still local if blocked. Ask before
   changing the destination or dealing with divergent history; never force
   a routine push.
5. Do not create, move, or publish tags/releases unless the user explicitly
   asks. A test build is not a release.
6. Before ending a work session, update `PROJECT-HISTORY.md` with decisions,
   verified tests, unresolved issues, and commit/push/release status. Update this
   file only when the continuation procedure or active handoff state changes.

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

For a download, stage only the intended archive and checksum in a dedicated
`build/download/` directory, not the whole `build/` tree. Start a temporary
server bound to `0.0.0.0` on an unused port, then forward that port as **Private**
in the VS Code Ports view. Share the forwarded download URL and checksum with
the user. Do not make a port public unless the user explicitly requests public
access. Stop the server when the download window is over; the archive itself is
an untracked build artifact unless the user asks to store it elsewhere.

## Current work context

**WP-02 verification checkpoint (15 December 2026).** The tracked configure,
shared suite, CI and independent review corrections are pushed through
`8d2b357e`. Use the commands above; the first suite snapshot failed on both
builds. Check the [fix log](audit/FIX-LOG.md) for the corrected results
before closing either package. Do not confuse a successful push, passing
focused test or review verdict with a passing suite. M-205 remains
incremental across the affected packages.

**WP-01 source checkpoint (15 December 2026).** `f23ca6e2` retired `swfw`,
migrated saved editor commands on registry reads and peer updates and
protected Undo/Redo. Pushed and verified. See the [fix log](audit/FIX-LOG.md)
for independent review and baseline evidence. Do not close WP-01 until the
WP-02 verification work allows complete debug and release runs. The report
still describes `69b03c20`. S19-FU-001 (shortcut clipping) is in WP-16;
S19-FU-002 (library notices) in WP-23.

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
