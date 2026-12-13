# S0 tool results (leads, not findings)

Baseline `69b03c20`. Everything here is a **lead** for the named stage to
confirm by reading the code. Line numbers are at the baseline.

## Environment and reproduction

- Clean copy: `git archive 69b03c20 | tar -x -C /tmp/audit-s0/src`.
- Extra packages installed in the setup Codespace (laughing-spoon):
  `clang-tidy` (18.1.3), `bear` (3.1.3), `libudisks2-dev`, `pkexec`,
  `libpolkit-gobject-1-dev`, `libnotify-dev`. Without the last four,
  `configure` silently disables the automounter, so `automount/` would not
  be compiled or checked.
- **PATH must put `/usr/bin` before `/opt/conda/bin`.** The Codespace's
  conda `msgfmt` lacks polkit ITS rules, so building
  `org.swordfish.root.policy` fails with "cannot locate ITS rules". The system
  `/usr/bin/msgfmt` works. This is an environment issue, not a code defect;
  S14 should still decide whether `configure` should check for the ITS rules.
- Tools: GCC 13.3.0, Cppcheck 2.13.0, clang-tidy 18.1.3.
- Sanitizer test harness: [`S0-run-tests.sh`](S0-run-tests.sh) (expects
  the sanitizer tree in `/tmp/audit-s0/asan`; writes logs to
  `/tmp/audit-s0/testlogs` and `/tmp/audit-s0/asanlogs`). For the default
  build, replace `asan` with `default` in its paths and drop the `SAN` flags.

## Default build (shipped flags `-O2 -Wall`)

- `./autogen.sh && ./configure && make -j4`: success, **0 warnings**.

## Warnings-max build

Flags: `-O2 -g -Wall -Wextra -Wshadow -Wformat=2 -Wcast-qual
-Wnull-dereference -Wduplicated-cond -Wlogical-op -Wuseless-cast
-Wno-unused-parameter` (C: `-Wall -Wextra`). Build succeeds. 1003 unique
warnings; 294 are inside FOX's own headers (`FXObject.h`, `fxdefs.h`) and
are ignored. The 637 project warnings are listed per file in
[gcc-warnings-extra.txt](gcc-warnings-extra.txt) (paths relative to the repo).

| Warning | Count | Assessment |
|---|---:|---|
| `-Wshadow` | 519 | 467 shadow a member (mostly FOX member names such as `error`, `width`); 47 shadow a previous local, 3 a parameter, 2 a global. Locals/parameters are the risky ones. |
| `-Wcast-qual` | 354 | Mostly `const` cast away for FOX APIs; check each in the owning stage only if writes follow. |
| `-Wuseless-cast` | 48 | Prune candidates; top: `xfeutils.cpp` (7). |
| `-Wunused-parameter` (C only) | 29 | Vendored `libsn`/`st`; S15. |
| `-Wsign-compare`, `-Wtype-limits` | 17 | Mostly vendored `st`; see leads. |
| `-Wnull-dereference` | 9 | Probably GCC flow-analysis noise; see leads. |
| `-Wimplicit-fallthrough` | 6 | Inspected: intentional FOX-style key and expose handling. |
| `-Wlogical-op` | 5 | Inspected: `EAGAIN`/`EWOULDBLOCK` are equal on Linux. Benign. |
| `-Wdeprecated-copy`, `-Wextra` copy-ctor, enum/int `?:` | 17 | FOX `FXRectangle` copy and `FXDECLARE` copy constructors; low value. |

### Leads by stage

- **S1** `src/xfeutils.cpp:553` and `:1650`: local `execpath` shadows a
  global of the same name. `src/xfeutils.cpp:3948` null-dereference warning
  in `xf_widgetcolors` (check callers can't pass NULL).
- **S2** `src/ArchiveDirectory.cpp:935`: local `start` shadows a parameter.
- **S7** `src/IconList.cpp:593`: local `h` shadows a parameter.
  `src/IconList.cpp:3440` `IconList::selectItem` calls `exit(EXIT_FAILURE)`
  on an out-of-range index (inherited from FOX's `fxerror`): an out-of-range
  call from any caller terminates the app without saving state.
  `src/TabButtons.h:138` `index >= 0` on an unsigned (always true);
  `src/TabButtons.h:130/151/162`, `src/TabButtons.cpp:1519` null-dereference
  warnings.
- **S8** `src/foxhacks.cpp:3619-3620` null-dereference warning on
  `property[0]` after `std::vector` sized from `width*height` (check for
  zero/overflow). `foxhacks.cpp` and `moderncontrols.cpp` are not compiled
  on their own: `main.cpp:31-32` and `XFileWrite.cpp:28-29` `#include` the
  `.cpp` files, so each is compiled twice into two binaries.
- **S9** `src/Preferences.cpp`: 10 locals shadow earlier locals (highest
  count in the tree).
- **S10** `src/ThemeEditor.cpp:1870`: `list->numsortheader < 0` is always
  false because `numsortheader` is `FXuint` (`IconList.h:259`), so this
  "no sort header" skip never happens. `ColorTools.cpp:564/626/781`: local
  `error` shadows the `ColorTools::error` label member.
- **S13** `src/NetworkDiscovery.cpp:1752`: local `source` shadows a
  parameter; 7 locals shadow earlier locals.
- **S14** `automount/xfe-automount.cpp:498`: `ret` shadows an earlier local.
- **S15** `st/` sign-compare and type-limits warnings, `st/config.h:182-185`
  missing initialisers, `libsn` unused parameters.

## Inventory: files nothing builds, installs, packages or documents

Every `.c`/`.cpp` file is compiled (directly or via `#include`) and every
header is included somewhere. Tracked files outside the source tree with no
reference from any build, packaging, script or user-doc file, after removing
standard Autotools/Debian/meta files:

- `sfm_icons_official_3sets.zip` (3.7 MB): old icon sources, **kept at the
  user's request** (PROJECT-HISTORY.md, old-icon-sources note near line
  5428). Info only; the same note covers `icons/desktop_menu_primary` and
  `icons/panel_tray_*`.
- `docs/design/archive-extract-compress-here.patch`: referenced by
  `docs/design/archive-workflow-ideas.md:179-181`, which says it applies with
  `git apply`. At the baseline it **no longer applies** (`src/File.h:3`,
  `src/File.cpp:29`). Stale design doc: S14.
- `RELEASE-NOTES.txt`: referenced only from `PROJECT-HISTORY.md`, not by any
  build, release workflow or package. S14 to decide whether it is needed.
- The tracked generated `configure` has `PACKAGE_VERSION='0.0.4-beta2'`
  while `configure.ac` says `0.0.5-rc1` (S14).

## Cppcheck 2.13

Command (from the warnings-build tree, using a `bear` compile database):
`cppcheck --project=compile_commands.json -j4 -D__LP64__ -D__linux__
-D__GNUC__=13 -D__GNUG__=13 --platform=unix64
--enable=warning,style,performance,portability --suppress=missingIncludeSystem
--suppress='*:/usr/include/*' --suppress=duplInheritedMember --std=c++17`.

**The platform `-D` options are essential.** Without them, FOX's `fxdefs.h`
hits `#error "FXlong and FXulong not defined"` and cppcheck silently skips
every FOX-based file (a first run reported only 167 results, all from
non-FOX files). `duplInheritedMember` is suppressed because every
`FXDECLARE` class triggers it.

2081 results: 6 error, 14 warning, 17 performance, 1 portability, 2043
style. Bulk style ids (`cstyleCast` 942, `missingOverride` 315, `const*`
~370, `variableScope` 171, `useStlAlgorithm` 93, `noExplicitConstructor`
21) are modernisation/trim candidates for S18, concentrated in `IconList`,
`FileList`, `DirPanel`, `DirList` and `FilePanel`. Everything else (150
lines) is in [cppcheck-filtered.txt](cppcheck-filtered.txt).

### Triaged during S0

- **False positives / tool artefacts**: `syntaxError` at
  `src/main.cpp:428`, `src/XFileWrite.cpp:263`,
  `src/SystemIntegration.cpp:1501` (cppcheck mis-parses the quoted
  `LOCALEDIR` / `SWORDFISH_COMMAND_LINK_HELPER` `-D` values);
  `danglingTemporaryLifetime` at `src/NetworkDiscovery.cpp:1515-1516` and
  `src/SystemIcons.cpp:215` (temporaries used within the same full
  expression); `uninitvar` at `src/IconList.cpp:3158/3187` (assigned in the
  `do` body before use).
- **S2** `src/File.cpp:1075`, `:1547`, `:1553`, `:1555`, `:1577`, `:2491`:
  `int` results compared with `true`/`false` (`ret == true` means
  `ret == 1`). Confirm what each callee can return (for example cancel or
  partial codes) and whether any value other than 0/1 is misclassified.
  `src/File.cpp:1089` value assigned to `ret` is never used.
- **S2** `src/Transfer.cpp:1309-1313`: `close_range` is guarded by
  `defined(linux)`, which is only defined in GNU language modes; `__linux__`
  is the portable spelling. With a strict `-std=c++17` build the fallback
  closes every descriptor up to `maxfd` in a loop.
- **S1** `src/xfeutils.cpp:3622`: cppcheck says
  `xf_trashselection(paths) == TrashSelection::Unavailable` is always false
  (the function may never return `Unavailable`); check the enum's callers.
  `src/xfeutils.cpp:1667` unread `p2`.
- **S3/S4** `src/FilePanel.cpp:1521/1551` and `src/DirPanel.cpp:3638/3668`
  "always true" drag-type checks; `src/FilePanel.cpp:9563` redundant
  `else if (num > 1)`; unused `f` at `src/FilePanel.cpp:3679/4809/5089/5297`
  and `src/Properties.cpp:1191`; `src/FileList.cpp:1770` unused `index`,
  `:2434` `waitcursor` overwritten before use.
- **S6** `src/DirPanel.cpp:2780` "`freshNetworkServices()==0` always
  false"; `src/DirList.cpp:381` redundant-null-check warning.
- **S7** `src/IconList.cpp:322/425/515` unused geometry variables;
  `:4532/4541` duplicate `break`; `src/IconList.h:463` virtual `recalc()`
  called from the destructor (`:6375`); `src/TextLabel.cpp:695` redundant
  conditional assignment.
- **S8** `src/ComboBox.cpp:581` current-item comparison after `moveItem` is
  always false (check whether the selection-change notification can fire).
- **S10** `src/ThemeEditor.cpp:3662` bounds warning on `areaKeys` (index
  derived from tree item data; check the encoding can't exceed 12 areas);
  `src/SystemIcons.cpp:553` same expression assigned to `minimum` and
  `maximum`; `src/ColorTools.cpp:496` redundant initialisation.
- **S12/S13** `src/RemoteDirectory.cpp:580` "`count<0` always true";
  `src/NetworkDiscovery.cpp:457/698` `substr` prefix self-assignment.
- **S14** `src/CustomActionsUI.cpp:1566` owns resources without copy
  constructor/assignment (check it is never copied);
  `src/CustomActionsUI.cpp:46/51` and `src/XFileExplorer.cpp:145/150`
  `&`/`?:` precedence.
- **S15** vendored `st/` and `libsn/` unsigned/always-true conditions.

## Sanitizer build (ASan + UBSan)

A full `-fsanitize=address,undefined` build **does not link**. UBSan's
`vptr` check emits references to the type information of every class used
in a checked cast, which exposes two structural problems:

- **S6 lead (UB / orphan class)**: `TreeItem` (`src/DirList.h:11-25`) has
  `FXDECLARE(TreeItem)` but no `FXIMPLEMENT(TreeItem)` anywhere, and is
  never constructed. `DirList::createItem` (`src/DirList.cpp:304-307`)
  creates a `DirItem`, a *sibling* class also derived directly from
  `FXTreeItem`, and C-casts it to `TreeItem*`. About 60 casts in
  `DirList.cpp` (31) and `DirPanel.cpp` (29) treat `DirItem` objects as
  `TreeItem`. This is undefined behaviour that works only because the
  layouts match; it also blocks vptr sanitizer checks for the whole app.
- **S18 lead (coupling)**: in the `swfw` editor binary, `MessageBox.o`
  references `FilePanel`, `XFileExplorer` and `DirPanel`, and `Theme.o`
  references `FilePanel`, none of which `swfw` links. Shared dialog and
  theme code depends on main-window classes (compare the existing rule that
  `FileList` code must not reference `FilePanel`). Example:
  `MessageBox::onCmdSu` (`src/MessageBox.cpp:384-413`) casts the global
  `mainWindow` to `XFileExplorer*`; in `swfw`, `mainWindow` is declared at
  `src/XFileWrite.cpp:42` and never assigned. `swfw` never uses
  `BOX_OK_SU`, so this is a latent trap, not a live crash (S11).
  `Theme.cpp:488-516` identifies classes by `getClassName()` strings
  before a `static_cast` (S10).

The sanitizer runs below therefore use `-fno-sanitize=vptr`.

### Regression runners under the sanitizer build

Built in `/tmp/audit-s0/asan` with `-O1 -g -fno-omit-frame-pointer
-fsanitize=address,undefined -fno-sanitize=vptr`, then run the regression
runners against it (`LSAN_OPTIONS=exitcode=0`, so leaks never fail a run).
Runners that failed under the sanitizers were rerun on the default build
(`/tmp/audit-s0/default`, shipped flags).

| Runner | Sanitizer build | Default build |
|---|---|---|
| custom-actions, search-engine, system-integration, network-discovery | pass | – |
| icon-links, native-directory-helper (`src/swordfish-network`), network-discovery-diagnostic, portable-launcher (Python) | pass | – |
| file-copy, archive-folder, launch-error, portable-profile | pass | – |
| search-window | runner timeout (180 s) | pass |
| custom-actions-ui (`SWORDFISH_TEST_WM=1`) | runner timeout (180/240 s) | pass |
| theme-workflow | runner timeout (90 s) | pass |
| folder-expansion | link failure: runner uses `Makefile` CXXFLAGS but not LDFLAGS | pass |
| preview | not run: runner hard-codes `g++ -std=gnu++11` with no flags | pass |
| command-link | not run: needs the Docker portable-builder image | – |
| portable-deb | not run: needs a built `.deb` | – |

Result: **every runnable test passes on the baseline.** The timeouts are
the runners' own fixed limits, which sanitizer slowdown exceeds; every
test that ran to completion under the sanitizers passed.

**AddressSanitizer reported no memory errors** (no overflows,
use-after-free or double free) in any run. **UBSan** reported only:

- `src/moderncontrols.cpp:209-211` (`drawGradientRectangle`): `dr << 16`
  etc. with negative deltas, about 160 reports. Left shift of a negative
  value is UB before C++20 (works on GCC). Low. **S8 lead.**
- `src/moderncontrols.cpp:1957/1959` (arrow sizing `hh << 1`) with a
  negative height on tiny widgets. Low. **S8 lead.**

**LeakSanitizer** (exit-time, grouped by first project frame; the bulk has
no project frame and is FOX/fontconfig/Xlib state at exit):

- `CommandWindow::create()` (`src/CommandWindow.cpp:143`): a new `FXFont`
  is created for every command window and never deleted, so it leaks one
  font (plus X server font) per Custom Action / command run. **S12 lead,
  likely real.**
- `disabledIcon` (`src/moderncontrols.cpp:127`): cache of up to 1024
  icons, cleared at the limit but never freed at exit. Bounded; exit-only.
  S8 note.
- `StringList::insertFirstItem/insertBeforeItem` (`src/StringList.cpp:15,41`):
  list nodes still live at exit; check who owns `StringList` instances and
  whether they are ever freed (history lists). **S1 lead.**
- `xf_toolbaricon`, `xf_layouticon`, `loadAppIcons` (`src/icons.cpp:593,694,925-980`):
  generated icons never freed; exit-only. S1 note.
- `XFApp` construction (`src/xfeutils.h:852`): FXApp-internal, exit-only.
- Test code leaks (`tests/search-window-regression.cpp:2993,3195`): test
  only. S16 note.

**S16 leads (test harness)**:
- `tests/run-folder-expansion-regression.sh:39-44` copies CXXFLAGS but not
  LDFLAGS, and `tests/run-preview-regression.sh:9` ignores the configured
  flags, so neither can run under sanitizers.
- `tests/run-folder-expansion-regression.sh:35` excludes stale Xfe object
  names (`XFileArchive.o`, `XFileImage.o`, `XFilePackage.o`) that no
  longer exist in `src/`.
- Fixed runner timeouts (90-240 s) can't be scaled for slow builds or
  machines.

## clang-tidy 18

Run with `run-clang-tidy-18 -p /tmp/audit-s0 -j 4` over the 56 project
translation units in `src/` (the vendored `st/` and `libsn/` were excluded;
headers are reported through the files that include them). Checks:
`bugprone-*`, `clang-analyzer-*`, `performance-*`,
`misc-redundant-expression`, `misc-unused-*`,
`readability-function-cognitive-complexity` (threshold 50); excluded as
bulk noise: `bugprone-easily-swappable-parameters`,
`bugprone-narrowing-conversions`, `bugprone-reserved-identifier`,
`clang-analyzer-optin.cplusplus.VirtualCall`. Paths in the outputs are
relative to `src/`.

1362 unique results. `bugprone-suspicious-enum-usage` (537) is FOX option
flags combined with `|` across enums, and is dropped as noise; the other
825 are in [`clang-tidy-filtered.txt`](clang-tidy-filtered.txt), sorted by
file and line. Counts: unused parameters 207, cognitive complexity 109,
pass-by-value 94, int-to-pointer 61 (FOX `void*` message data), switch
without default 60, assignment in `if` 44, branch clones 40, implicit
widening 38, enum size 32, incorrect rounding 28 (`(int)(x + 0.5)`),
GLib casts through `void*` 18, redundant expressions 13, analyzer 37.

Not triaged in S0 beyond the notes below; each stage reads its files' lines.

### Analyzer and high-signal results (leads by stage)

- **S1**: `main.cpp:31-32` and `XFileWrite.cpp:28-29` `#include` the
  `.cpp` files `foxhacks.cpp` and `moderncontrols.cpp` (each compiled twice;
  see inventory).
- **S2**: `File.cpp:1089` value stored to `ret` never read (an ignored
  result in a file operation?); `ArchiveDirectory.cpp:369-370`
  `strcasecmp` chain used as a boolean (correct but obscure).
- **S3**: `FileList.cpp:1516` `info.dirs + info.files` added as unsigned
  before widening to `FXlong`; `FileList.cpp:2062-2094` popup items
  "leaked" (FOX parent ownership, probably false positive); redundant
  `*p != '\0' && *p > '\t'` pattern at `FileList.cpp:4526-4707` (8×).
- **S4**: null-object calls `FilePanel.cpp:2794, 2828, 9031`; dead store
  `9224`; popup/cascade "leaks" `871, 7135-7453` (check ownership).
- **S5**: null-object call `XFileExplorer.cpp:416`; dead `btn` stores
  `1912-1936`; `5845` decrement inside a complex condition. The
  use-after-free reported through `FXWindow.h:331` (loop at
  `XFileExplorer.cpp:743-746`, `delete getFirst()`) is a **false
  positive**: deleting a FOX child unlinks it.
- **S6**: `DirList.cpp:2750` possible null `to` dereference in item
  removal; `DirList.cpp:730` popup "leaks"; dead stores
  `DirList.cpp:2213`, `DirPanel.cpp:3006, 3275`; redundant `'\0'` checks
  `DirList.cpp:328-386`.
- **S7**: `IconList.cpp:3175-4339` signed `char` to `int` conversions
  (6×; text with bytes ≥ 0x80).
- **S8**: `foxhacks.cpp:271` garbage value compared in
  `sameSettingsStat` (uninitialised `stat` on some path?).
- **S9**: null-object calls `Preferences.cpp:745, 3189`.
- **S10**: null-object call `Theme.cpp:515` (same code as the S0 coupling
  lead); dead store `ColorTools.cpp:495`; `BackgroundImage.cpp:32-33`
  `rewind` without error check (the "always true" expression there is a
  false positive: two `fgetc` calls); `ThemeEditor.cpp:2630` increment in
  a complex condition.
- **S11**: `RenameDialog.cpp:462` garbage left operand of `&` (`info`
  possibly uninitialised when `stat` fails?); `Properties.cpp:347, 812`
  "leaks"; dead store `FileDialog.cpp:295`.
- **S13**: `Places.cpp:903` dead `nread`; `NetworkDiscovery.cpp:200`
  `sizeof` of a pointer; GLib casts through `void*` (GLib macro style,
  noise).

### Cognitive complexity (simplification candidates)

109 functions exceed 50; 35 exceed 100. The full ranked list is in
[`cognitive-complexity.txt`](cognitive-complexity.txt). The top ones:

| Score | Function | Stage |
|---:|---|---|
| 964 | `FileList::listItems` (`FileList.cpp:7816`) | S3 |
| 471 | `File::copyfile` (`File.cpp:1129`) | S2 |
| 362 | `FilePanel::onCmdFileMan` (`FilePanel.cpp:3789`) | S4 |
| 313 | `XFileExplorer::saveConfig` (`XFileExplorer.cpp:2583`) | S5 |
| 241 | `DirPanel::onCmdDirMan` (`DirPanel.cpp:4049`) | S6 |
| 226 | `ArchInputDialog::onCmdOption` (`ArchInputDialog.cpp:162`) | S12 |
| 225 | `DirPanel::syncSidebar` (`DirPanel.cpp:716`) | S6 |
| 200 | `FileList::onDNDDrop` (`FileList.cpp:1961`) | S3 |
| 198 | `FileList::updateItems` (`FileList.cpp:7307`) | S3 |
| 192 | `XFileExplorer::create` (`XFileExplorer.cpp:3426`) | S5 |
| 187 | `XFileExplorer::XFileExplorer` (`XFileExplorer.cpp:901`) | S5 |
| 181 | `SearchEngine::walk` (`SearchEngine.cpp:337`) | S12 |
| 174 | `PropertiesBox::PropertiesBox` (`Properties.cpp:177`) | S11 |
| 174 | `FilePanel::onCmdEdit` (`FilePanel.cpp:5587`) | S4 |
| 167 | `xf_runTransferWorker` (`Transfer.cpp:761`) | S2 |

## Linker unused-section report (orphan candidates)

Built in `/tmp/audit-s0/gc` with `-O0 -ffunction-sections -fdata-sections`
and linked with `-Wl,--gc-sections,--print-gc-sections`. Each binary
(`swordfish`, `swfw`, `swordfish-network`, `swordfish-preview`,
`swordfish-command-link`, `swf-automount`) was relinked separately. A
function counts as unused only if it was removed from **every** binary that
links its object, and only strong symbols (`T`/`t` in `nm`) are counted,
so header inline and template copies are excluded. Virtual functions and
FOX handlers listed in a message map are kept by vtables or maps and can't
appear; any handler that does appear has no map entry.

Result: 206 functions in
[`gc-unused-functions.txt`](gc-unused-functions.txt) (object, function).
Per-file `rodata` copies of header constants (e.g. `DialogColors::*`) were
dropped as noise.

How to read it:
- `XFileWrite.o` entries (`xf_watchportablesettings`, `xf_locksettingsfile`,
  `xf_blocksettingswrites`, `findInterruptedSettingsSave`, …) are the
  second copy of `foxhacks.cpp` that `swfw` doesn't use; they are **not**
  orphans (consequence of the double `#include`, S8/S18).
- `libsn/` (42) and `st/x.o` `selclear_`: unused parts of vendored
  libraries; S15 decides whether trimming is worth diverging from upstream.
- `FileDialog` (35), `ComboBox` (29), `IconList` (29), `TextLabel` (6):
  mostly FOX-copied widget API never called (getters/setters). Prune
  candidates for S7/S11/S8; low risk, low value individually.
- Spot-checked as genuine orphans (no callers or map entry in `src/` or
  `tests/`):
  - **Handlers with no message-map entry**: `XFileExplorer::onCmdNewTab`
    (`XFileExplorer.cpp:5261`, S5) and `FilePanel::onUpdSelMult`
    (`FilePanel.cpp:10303`, S4).
  - `xf_strlcat` (`xfeutils.cpp:1084`), `xf_isgroupmember`
    (`xfeutils.cpp:2259`), `xf_hassubdirs`, `xf_isreadable`,
    `xf_mountroot` (S1).
  - `portableCustomActionIconReference` (`SystemIcons.cpp:1189`, S10).
- Other project functions to confirm in their stages: `StringList` (8
  unused list operations, S1); `DirList`/`FileList` association, match-mode
  and current-file API (S6/S3, likely XFE leftovers); `DirPanel::unmountedDevices`
  (S6); `DirHistBox` constructor/`box` (S5); `MessageBox::information/question/warning`
  static helpers (S11); `OverwriteBox` constructor overload (S2);
  `FileDict` constructor/icon path/`remove` (S2); `TextWindow`,
  `CommandWindow`, `WriteWindow::visitLine` (S12); `SearchEngine::matchName/running`
  (S12); `RemoteDirectory::downloadsPending` (S13); `CustomActions::save`
  (S14); `Theme::serialize` (S10); `ColorDialog::isOpaqueOnly`,
  `BrowseInputDialog::selectAll`, `PathLinker::unfocus`.
- Functions called only from tests would also appear here; check `tests/`
  before pruning.
