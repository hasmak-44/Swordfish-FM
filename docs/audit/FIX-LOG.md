# Swordfish FM audit fix log

The [report](REPORT.md) records the 470 issues at `69b03c20`. The
[fix plan](FIX-PLAN.md) defines scope, order and verification. A checkpoint
preserves work; it is not a claim that the package passed its closing checks.
T = behavioural test, B = build/static check, R = review only.

## WP-01 - Retire Swordfish Write

**Source checkpoint `f23ca6e2` pushed and verified on `origin/portable-layout`.
Package open for the full debug and release suite.**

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

### Verification still required at the source checkpoint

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
work (L-179); final R4/R8 results must come from
complete, serial runs without bypassing assertions. The optional root-window
test needs explicit opt-in. No portable `.deb` fixture was supplied; only a
tarball is built for manual testing. The Docker command-link test did run.

H-38, M-043, L-169 and M-108 remain assigned to WP-10, WP-09, WP-15 and
WP-15 respectively. M-205 is incremental: this removes the editor gap and
adds a real key-binding dialog test, not the remaining coverage.

## WP-02 - Verification foundation

**Build-input checkpoint `71562678` pushed and verified. Package open.**

| ID | Package | Class | Check | Baseline | Checkpoint | Commit | Independent review |
|----|---------|-------|-------|----------|------------|--------|--------------------|
| M-211 | WP-02 | B | Direct configure, build and stage-install | Missing `swfa.desktop.in.in`, exit 1 | Clean debug and release passed | 71562678 | Pending |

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

## Supplemental observations (outside the 470)

- **S19-FU-001, WP-16**: see the [layout evidence](findings/S19-post-report.md).
- **S19-FU-002, WP-23**: `linuxdeploy` could not locate package notices
  for the four locally built programs, LibRaw and libarchive via `dpkg-query`.
  The script installs the Swordfish and LibRaw notices separately. The
  portable check found no equivalent libarchive notice in `usr/share/doc`.
  Verify and include the pinned source-build notices before distribution.
- **S19-FU-003, WP-02**: removing the configured Makefiles from Git did not
  remove them from `make distdir`. The root manifest copied `config.h` and
  the entire icon tree, including five configured Makefiles with absolute
  build paths. Check the distribution manifest alongside the new runners.
- **S19-FU-004, WP-03**: including `<chrono>` before FOX in a GCC 13
  `-Wall` syntax check of `ThemeEditor.cpp` exposed `ThemeEditor::save(FXbool)`
  hiding `FXTopWindow::save(FXStream&) const`. The application does not
  normally include the headers in this order. Review the private method
  name with the theme writer, not by disabling compiler diagnostics.
