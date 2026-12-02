# Icon-theme recovery checkpoint: 2 December 2026

## Read this first

The user requested this checkpoint after repeated interrupted agent turns.
Resume from the actual committed source, not earlier conversational claims.
Do not restart the investigation from scratch or repeatedly rerun the same
already-passing resolver assertion. This work is partial, not release-ready.
The baseline before this checkpoint is e60d8af on portable-layout.

## Authoritative requirements

- Recognize Freedesktop icon names and theme structure; migrate/remap legacy
  Swordfish icon identities. Audit mappings rather than assuming generic
  substitutes are semantically correct.
- Use installed system themes directly from their directories, without
  extraction or generating/storing converted theme copies. Read conforming
  user-dropped folders under portable-data/icons directly as well. Fall back
  per icon to bundled defaults when needed. SVG display still needs rendering;
  audit the existing loader's disk cache behavior against this requirement.
- Initial target: six built-in themes: GNOME Human default, four additional
  color choices (blue, green, red, coffee/beige), and one symbolic set. Exact
  upstream choices remain unselected. Freely available licenses are accepted;
  verify redistribution terms and ship required notices, not a public-domain
  assumption. Aim for usability on both light and dark application themes.
- Six application-specific layout icons: one pane, one pane plus tree, two
  panes, two panes plus tree, vertical, horizontal. Design one consistent
  family in multiple sizes/colors and present it to the user for review
  before integration. The current one-pane fullscreen stand-in is wrong.
  Preserve Swordfish branding separately from generic theme artwork.
- Preferences > Appearance > Icons: resizable scrollable theme rows, name on
  left and at least five consistent true-color sample icons on right (home,
  downloads, images, archive, folder, etc.). Group Built in / System / User;
  top category filter All / Built in / System / User plus text search.
- No new size controls now. Preserve Custom Toolbar 16/24/32 choices and
  existing file zoom. Size controls for other elements are future work.
- Do not revive the rolled-back main-toolbar editor or change command order,
  overflow, docking, pointer behavior, or existing toolbar presentation.
- No push, new test package, release, or destructive cleanup without approval.

Earlier notes are in the ignored build/icon theme.txt (the user's summary)
and build/retained notes - icon themes and archive folders.txt. This document
preserves the current decisions in tracked source so a fresh clone has them.

## Current implementation

- src/SystemIcons.{h,cpp}: new isFreedesktopIconTheme,
  resolveFreedesktopIcon and resolveMappedFreedesktopIcon. Reuses existing
  indexing, size selection and inheritance; four-theme in-memory index cache;
  map-file cache. Skips dangling assets and rechecks regular files on lookup.
  This has NOT been audited for complete Freedesktop specification compliance,
  cache invalidation, scale, symbolic colors, or all lookup precedence rules.
- src/xfeutils.cpp: xf_loadiconfile recognizes a Freedesktop directory, maps
  legacy icon filenames using icons/system-icon-map.txt, loads the selected
  asset through loadCustomActionIcon, and falls back to default-theme PNGs.
  It currently derives resource locations relative to execpath; verify native
  and installed/portable layouts and performance. FileDict/IconDict has its
  own loading path and still needs an end-to-end file-type integration audit.
- src/Preferences.cpp: installed themes now use SystemTheme::dir directly
  instead of systemThemeFolder conversion output; conversion progress/call
  removed from onCmdIconTheme. Existing dropdown remains: the requested new
  selector and full user-theme discovery have NOT been implemented.
- src/icons.cpp: portable path guard accepts valid Freedesktop themes,
  including installed paths outside the bundle. loadRedIcon now uses bundled
  minixferoot.png for Freedesktop themes; its old direct legacy lookup caused
  the sparse-theme startup modal. Review whether root mode should eventually
  use a standard themed icon with the existing red warning behavior.
- src/Makefile.am: four companion targets link SystemIcons.cpp because the
  shared xfeutils loader now calls it. Generated files were regenerated during
  the session. Preserve their existing search/transfer source-list updates.
- Tests added in custom-actions-ui-regression.cpp,
  theme-workflow-regression.cpp, portable-profile-ui-regression.py. Test
  formatting is rough in the new C++ fixture block; cleanup is still pending.

## Evidence and remaining immediate failure

The visible session transcript contains a successful full window-manager
Custom Actions UI regression, including direct raster/SVG size selection,
inheritance, mapping alternatives and existing toolbar size tests. Earlier
mapped-icon failures involved dangling first-choice assets and stale builds;
the actual successful output is stronger evidence than repeated chat claims.
Later Preferences/startup/root-icon changes followed that pass. No final
post-checkpoint full-suite validation has been established.

The sparse-theme portable test is
PortableProfileTests.test_freedesktop_icon_theme_is_used_in_place. It creates
a minimal theme under portable-data/icons/Fixture FDO, starts the real app,
quits and checks preference persistence and no converted theme folder.
Its modal startup failure was traced to the separate red root-icon loader,
not a dead terminal. The last reported run reached shutdown but failed its
folder-count assertion because startup creates icons/custom-actions. Inspect
the assertion and confirm this before adjusting it; preserve meaningful
no-conversion checks rather than simply weakening the test. The fixture was
also observed to omit system-icon-map.txt: ensure the test actually proves
themed pixels load, not just fallback and path persistence.

Suggested immediate commands from the repository root:

```sh
make -C src -j1
xvfb-run -a python3 tests/portable-profile-ui-regression.py "$PWD" PortableProfileTests.test_freedesktop_icon_theme_is_used_in_place
SWORDFISH_TEST_WM=1 bash tests/run-custom-actions-ui-regression.sh
bash tests/run-theme-workflow-regression.sh
```

Inspect the Python CLI first if the invocation changes: it pops the native
build directory from argv before unittest receives the test name. The harness
starts Openbox itself. Use a clean rebuild after header/layout changes due to
historical stale-object trouble. There is no ordinary DISPLAY in the shell;
launching ./src/swordfish directly failed to open :0.0. Use Xvfb for checks.

## Unfinished acceptance work

1. Finish and validate sparse-theme startup, fallback and restart tests.
2. Audit actual themed pixels, file-type loading, inheritance, name fallbacks,
   source formats, symbolic rendering, host roots and portable user roots.
3. Produce the complete mapping/size-coverage report. Earlier exploratory
   counts were 385 regular default PNGs and 350 map keys, with symlink aliases
   separate; independently verify these, not a compliance conclusion.
4. Build the requested categorized sample-row selector and persistence/Cancel
   checks. Keep preview samples consistent and lazily loaded if necessary.
5. Curate/license-audit/package six themes; do not remove legacy fallbacks
   before coverage and migration tests. Measure bundle/startup impact.
6. Present six layout icon designs for user review before integrating.
7. Test native/staged install/portable behavior and update manual/changelog.
   No portable build, acceptance, commit publication or release is claimed.

## Interruptions and environment

Repeated assistant replies promised commands without actually issuing them,
sometimes ended mid-sentence, and contradicted previous test results. A
shell prompt returning after a completed command is normal, not a crash.
Avoid claiming activity or success without an actual tool result. Use normal
synchronous one-shot commands with no artificial short timeout, bounded
output and regular concise progress updates. Do not silently stop after
announcing an edit or test.

Verified diagnostics on this date: remoteagent.log repeatedly recorded
extension-host SIGTERM followed by Unknown reconnection token errors. The
terminal host survived/reconnected. About 1 GB memory was available, no swap,
and multiple extension hosts were resident despite the user reporting only
one Codespace window. Cgroup oom/oom_kill counters were zero. Disk space was
adequate (about 12 GB workspace, 39 GB /tmp). One extension log contained a
Node navigator PendingMigrationError. None of this identifies the SIGTERM
sender or establishes a model-specific failure. Reload Window was tried and
did not resolve the repeated interrupted turns. Do not kill extension hosts
or alter the environment without user approval. An earlier diagnostic used
printf with a leading hyphen incorrectly; it did not affect source files.

## Moving to another Codespace safely

A local commit is saved ONLY in this Codespace. A new Codespace cloned from
GitHub will not see it or other unpushed commits. Do not delete the old
Codespace until transfer is verified. Push requires separate user approval.
Alternatively export a full git bundle and download it, then fetch it into
the new clone. A bundle preserves committed history, not ignored user assets,
untracked files or portable profiles. Keep this Codespace for those assets;
copy them separately if needed. The checkpoint intentionally excludes only
tests/__pycache__ generated Python bytecode. No user source is deleted.