# S14 - Custom Actions, packaging and build system

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, 11:12-11:41 UTC.
Audit only: no application, test, build or packaging changes.
Final: **40 findings: 1 High, 8 Medium, 30 Low, 1 Info**.

## Coverage

Complete. Every scoped area was read: Custom Actions, `automount/`,
`portable/`, both Debian packagings, the build system, desktop, man and policy
files, `swordfish-open`, `.github/` and repository-root strays. The two
initially High findings were reviewed independently: S14-025 was lowered to
Medium and S14-030 was confirmed High.

- Read in full: `src/CustomActions.h/.cpp` and `src/CustomActionsUI.h/.cpp`
  (3,645 lines). Caller checks covered the model API, `loadError` and
  `iconWarning`, `refreshStorage`, `appendContextMenu` and `xf_quote`.
- Probes used a frozen `69b03c20` copy of `CustomActions.cpp` in
  `/tmp/audit-s14`, compiled with FOX 1.6. Results are quoted in S14-001,
  S14-002, S14-003, S14-005 and S14-011.
- Verified as sound: `run()` quotes the command with `xf_quote` and runs it
  through `/bin/sh`, matching the `sh -n` check. The file-panel context
  menu deletes its custom menu after the popup (`FilePanel.cpp:7556`).
  Skipped entries survive a save as leftovers. Duplicates that share a
  `storagePath` are handled by `owned` and `removedStoragePaths`.
- S0 leads triaged as noise:
  - `CustomActionsUI.cpp:46/51` `&` and `?:` precedence is as intended.
  - `CustomActionsUI.cpp:1566` (raw-pointer resources without a copy
    constructor): the class is only created with `new`
    (`XFileExplorer.cpp:2411`) and deleted (`:4316`), and never copied.
  - `automount/xfe-automount.cpp:498` (an inner `int ret` shadowing the
    outer one): it is used only inside its block, so this is harmless.
- Read in full: `automount/` (`Makefile.am`, `swf-automount.1`,
  `xfe-automount.cpp`), `portable/AppRun`, `build-portable.sh`,
  `build-portable-in-container`, `Dockerfile`,
  `network-discovery-diagnostic.py` and
  `.github/workflows/portable-release.yml`. Read the key sections of
  `portable/README.md`, plus `startAutomounter`
  (`XFileExplorer.cpp:4152-4214`) and the Preferences automount writes.
  Launch-site problems (`pgrep`/`killall`) are already covered in S5.
- Probes: ASan on the extracted automount `xf_strlcpy`; the `sh` error text
  for a missing command; a dummy-bundle copy of the baseline `AppRun` with
  stub `swordfish` and `gdk-pixbuf-query-loaders`; and a direct call of the
  frozen diagnostic's `wsd_metadata` (no network traffic). Results are
  quoted in S14-022, S14-023 and S14-026 to S14-028.
- Verified as sound: AppRun preserves existing `SWORDFISH_HOST_*` values,
  including empty ones, on nested launches. The diagnostic rejects DTDs,
  limits metadata to 1 MiB, accepts only same-host metadata URLs and
  refuses to run inside the portable environment. The workflow verifies
  the bonus-theme download by SHA-256, and it never packages
  `portable-data`. `linuxdeploy` is pinned by checksum per architecture.
- Read in full: `packaging/deb-portable/` (`build-deb.sh`, `control.in`,
  `templates`, `postinst`, `postrm`, desktop file, README) and `debian/`
  (`control`, `rules`, `source/format`, lintian overrides, `changelog`,
  `copyright`). The portable-deb README discloses its departures from
  Debian policy (files outside dpkg, `/usr/local/bin`, a single user,
  bundled libraries without security updates, settings removed on a plain
  remove), so they are design choices, not findings.
- Build system read in full: `configure.ac`, `Makefile.am`,
  `src/Makefile.am`, `automount/Makefile.am`, `autogen.sh`, `iconlinks.sh`,
  `install-swordfish-system.sh`, `po/POTFILES.in` and `po/Makevars`. Every
  `st/` and `libsn/` source file is listed in `src/Makefile.am`.
- Also read: `swordfish.desktop.in.in`, `swfw.desktop.in.in`,
  `org.swordfish.root.policy.in.in`, the man pages, `swordfish-open`,
  `swordfishrc.in` (header and file types), `BUGS`, `TODO`, `NEWS`,
  `README`, `INSTALL`, `RELEASE-NOTES.txt`, `.gitignore`, the root file
  listing and `.github/copilot-instructions.md`.
- Probes, on a clean `git archive 69b03c20` extraction: the tracked
  `configure` (S14-032); `autogen.sh` followed by an out-of-tree configure
  and policy build (S14-033); `desktop-file-validate` on the generated and
  portable desktop files (S14-036); and `xgettext` over source files missing
  from `POTFILES.in`, compared with `po/swordfish.pot` (S14-034).
- Verified as sound: `build-deb.sh` checks the archive name, `AppRun`, the
  top-level folder and the ELF architecture before packaging. `postrm` removes the command link only
  when it points at the recorded copy. `RELEASE-NOTES.txt` matches
  0.0.5 RC1. The design patch under `docs/` is documented as applying only
  to the tree it was written for. `banner.jpg` and `logo.jpg` are used by
  `README.md`.
- Not findings: `sfm_icons_official_3sets.zip` (3.7 MB, unreferenced) is
  kept in the root at the user's request. `ltmain.sh` is tracked although
  `configure.ac` has no `LT_INIT`, and `.gitignore` keeps a negation for
  `src/*.desktop.in.orig` files that no longer exist; both are covered by
  the generated-file cleanup in S14-032.

## Findings

### S14-001 - A `$` directly before a placeholder turns a quoted filename into shell code

- **Severity**: Low
- **Category**: Security
- **Location**: `src/CustomActions.cpp:1340-1342` (substitution check in
  `expand`), `:1415-1419` (value insertion), `:87-104` (`quoted`)
- **Evidence**: `expand` rejects `` ` ``, `$(` and `${` only when they appear
  literally in the template. When a template character `$` is followed by
  a placeholder, the value goes straight after the `$`. Inside double
  quotes, `quoted` escapes `"`, `\`, `$` and backtick **within** the value
  but not the `(` that now follows the template's `$`. A frozen-source
  probe expanded `echo "$%n"` for a selected file named `(date +%Y)`:
  `expand ok=1 command=[echo "$(date +%Y)"]`, and `sh -c` printed `2026`.
  A filename such as `HOME` expands `$HOME` the same way. Unquoted, the
  value becomes `$'…'` (ANSI-C quoting in bash, which changes backslashes).
- **Impact**: Only a template that puts `$` directly before a placeholder
  is affected. Such a template runs command substitution chosen by
  whoever named the file, which breaks the dialog's promise that
  "Filenames are quoted automatically".
- **Suggested fix**: Reject a `$` immediately followed by `%` (except `%%`)
  in `expand`, and have `check()` report it like the existing
  substitution message.
- **Effort**: S
- **Confidence**: High
- **Verification**: Frozen-source probe (output above); benign filename.
- **Related**: `src/CustomActionsUI.cpp:660` help text.

### S14-002 - A new action with the name of a skipped folder overwrites that folder's definition

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/CustomActions.cpp:889-913` (`usedNames` built from
  model items only), `:975-984` (non-owned leftovers copied into the
  stage), `:990` (`makeDirectories` accepts the existing folder),
  `:1057-1059` (`writeItemFile`)
- **Evidence**: Folders skipped at load (an unreadable or invalid
  `action.ini`, a missing icon, a failed validation) are not model items.
  Save copies them into the snapshot as leftovers, but the name
  de-duplication considers only model items. A probe loaded a root whose
  `Tool/action.ini` had `Command=./run.sh %F` and `Toolbar=yes`:
  `load ok=1 items=0 warnings=[Tool/action.ini: invalid boolean or order value]`.
  It then added a new action named `Tool` and saved:
  `save ok=1 error=[] warnings=[]`, `Tool/action.ini: Command=echo new %F`,
  `Tool/action.ini: Toolbar=0`, `Tool/run.sh present=1`.
- **Impact**: A user whose action vanished (see S14-011) and who
  recreates it under the same name silently loses the original
  definition. The new action is merged into the old folder's scripts and
  icons. No warning is shown.
- **Suggested fix**: Seed `usedNames` with the names of leftover folders
  at each level so new or renamed entries get a `(2)` suffix, or refuse
  the save with a clear message.
- **Effort**: S
- **Confidence**: High
- **Verification**: Frozen-source probe (output above).
- **Related**: S14-011.

### S14-003 - Nested folders can load more than 256 entries, after which every save is refused

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/CustomActions.cpp:258-262` (per-level cap),
  `:1108` (`validate` total cap)
- **Evidence**: The cap counts `result.items` plus the current level's
  pending `entries`. While recursing into a subfolder, the parent level's
  pending siblings are not yet in `result.items`, so they are not counted.
  A probe with 300 actions in folder `A` and 25 top-level actions loaded:
  `load ok=1 items=281 warning_lines=1 first=[Only the first 256 custom-action entries are loaded.]`,
  then `validate=0 error=[At most 256 custom action entries are supported.]`.
- **Impact**: With a large nested tree, the editor's saves fail until
  the user deletes entries, even though the load claims to have kept
  only the first 256.
- **Suggested fix**: Pass a shared remaining-count into the recursion (or
  count pending parent entries) so the load stops at exactly
  `MAX_ITEMS`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Frozen-source probe (output above).
- **Related**: none

### S14-004 - Every GUI update of a live custom-action button rescans the whole file list

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/CustomActionsUI.cpp:1254-1266`
  (`CustomActionMenu::handle`), `:1716-1734` (`context`)
- **Evidence**: For a live menu (the toolbar buttons and toolbar menu),
  each `SEL_UPDATE` builds a fresh context. That loops over every item of
  the current `FileList` with `isItemSelected`, copies every selected
  path, and then runs `visible()` (`fnmatch` per path and pattern). FOX
  sends `SEL_UPDATE` to every enabled toolbar widget on each GUI-update
  pass.
- **Impact**: The cost per pass is buttons × directory items. In large
  folders, especially with many selected files, this repeats continuously
  while the window is idle or receiving events. It also repeats the copy
  for each button.
- **Suggested fix**: Compute the context once per update pass, or cache it
  and invalidate on selection or directory changes. Only `SEL_COMMAND`
  needs a fresh copy.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Code evidence; not timed.
- **Related**: S3 FileList selection scans.

### S14-005 - The 1.5 s storage poll hashes every action file on the GUI thread

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/CustomActionsUI.cpp:1581`, `:1750-1757` (timer),
  `:1325-1331` (`refreshStorage`); `src/CustomActions.cpp:435-506`
  (`digestNode`), `:842-860`
- **Evidence**: Each tick calls `xf_portablesettingschanged` and
  `directoryFingerprint`. That lstat-walks the entire storage tree and
  reads and hashes every regular file up to 64 KiB. A probe with 256
  actions, each with a 60,000-byte icon on local Codespace disk, measured
  `fingerprint run=0 ms=37.5 ok=1`, `fingerprint run=1 ms=34.6 ok=1` and
  `fingerprint run=2 ms=37.3 ok=1`.
- **Impact**: There is a periodic GUI stall that scales with the number
  and size of action files. It is worse on slow or USB storage, which is
  the portable bundle's typical medium.
- **Suggested fix**: Fingerprint with metadata (size, mtime, inode) and
  read file contents only when the metadata changes, or watch the tree
  with inotify.
- **Effort**: M
- **Confidence**: High
- **Verification**: Frozen-source timing probe (output above).
- **Related**: S8-001 (idle polling).

### S14-006 - Legacy load-error and icon-warning paths can no longer be reached

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/CustomActionsUI.cpp:217` (`showIconWarning`),
  `:1582-1583`, `:1588-1590`, `:1764-1775`, `:1836-1843`;
  `src/CustomActionsUI.h` members `loadError` and `iconWarning`
- **Evidence**: A baseline-wide search finds no assignment to
  `loadError` or `iconWarning`. Their chores, the "Invalid Saved Custom
  Actions" question and `showIconWarning` are therefore dead.
  `tests/custom-actions-ui-regression.cpp:4759` only asserts that the
  chore is absent. `refreshStorage(bool notify)` is always called with
  `true`, so the parameter is dead too.
- **Impact**: Misleading code and translatable strings that are never
  shown.
- **Suggested fix**: Remove the members, chores, dialog and parameter.
- **Effort**: S
- **Confidence**: High
- **Verification**: Baseline `git grep`.
- **Related**: S14-007.

### S14-007 - The legacy registry `save` is kept only for tests

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/CustomActions.cpp:1200-1221`
- **Evidence**: Only regression tests call `CustomActions::save(FXSettings&)`
  (S0 lead confirmed). `load(FXSettings&)` is still needed for the one-time
  migration (`src/CustomActionsUI.cpp:1484`).
- **Impact**: Maintenance surface for a format the application no longer
  writes.
- **Suggested fix**: Move the writer into the test helpers, or document it
  as a test fixture.
- **Effort**: S
- **Confidence**: High
- **Verification**: Baseline `git grep`.
- **Related**: S14-018.

### S14-008 - Custom Actions validation and save errors are never translated

- **Severity**: Low
- **Category**: i18n
- **Location**: `src/CustomActions.cpp` (all `error =` messages, for example
  `:37`, `:1108`, `:1342`, `:1414`); `po/POTFILES.in`
- **Evidence**: `CustomActions.cpp` contains no `_()` and is not listed in
  `po/POTFILES.in`. The UI shows these errors with `"%s"` inside
  otherwise translated dialogs.
- **Impact**: Non-English users see English validation, test and save
  errors.
- **Suggested fix**: Wrap the user-facing messages with `_()` (the file
  links into both binaries, which include `i18n.h`) and add the file to
  `POTFILES.in`.
- **Effort**: M
- **Confidence**: High
- **Verification**: Baseline `git grep`.
- **Related**: S14-034.

### S14-009 - Includes sit in the middle of `CustomActions.cpp`, and `readString` cannot fail

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/CustomActions.cpp:44-48`, `:163-167`
- **Evidence**: `<fnmatch.h>`, `<string>`, `<ctime>`, `<cstdlib>` and
  `<sys/wait.h>` are included after `CustomActions::duplicate()`, which
  was evidently inserted above them. `readString` always returns `true`,
  but callers treat it as fallible.
- **Impact**: Readability only.
- **Suggested fix**: Move the includes to the top and make `readString`
  `void`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: none

### S14-010 - The atomic swap guard uses `linux`, so the regression build tests only the fallback

- **Severity**: Low
- **Category**: Portability
- **Location**: `src/CustomActions.cpp:16-18`, `:790`;
  `tests/run-custom-actions-regression.sh:8`
- **Evidence**: The default `g++` dialect defines both `linux` and
  `__linux__`, so the application build uses `renameat2(RENAME_EXCHANGE)`.
  Under `-std=c++17` only `__linux__` is defined. The Custom Actions
  regression runner compiles with `-std=c++11`, so it exercises the
  non-atomic rename fallback instead of the code path that ships.
- **Impact**: The shipping swap path is untested, and a strict-standard
  build would silently lose atomic replacement.
- **Suggested fix**: Use `__linux__` (project-wide, as S3-026 already
  proposes).
- **Effort**: S
- **Confidence**: High
- **Verification**: `g++ -dM -E` with and without `-std=c++17`.
- **Related**: S3-026.

### S14-011 - A missing icon file or a hand-edited boolean hides the whole action

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/CustomActions.cpp:138-146` (`readIniBoolean` accepts
  only `0`/`1`), `:307-318` and `:325-333` (action dropped), `:370-380`
  (a group keeps loading with its icon cleared)
- **Evidence**: An action whose relative icon is missing is skipped with
  "referenced icon is missing", while a group in the same situation only
  loses its icon. The S14-002 probe showed that `Toolbar=yes` drops the
  action with "invalid boolean or order value".
- **Impact**: Deleting an icon, or a minor hand edit, makes a working
  action disappear from menus. Recreating it then triggers S14-002.
- **Suggested fix**: Treat a missing icon as a warning and clear it, as
  groups already do. Accept common boolean spellings, or warn and use the
  default instead of dropping the entry.
- **Effort**: S
- **Confidence**: High
- **Verification**: Frozen-source probe for the boolean; code reading for
  the icon.
- **Related**: S14-002.

### S14-012 - An interrupted fallback swap leaves all actions apparently deleted

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/CustomActions.cpp:801-830`
  (`renameDirectoryExchange` fallback), `:870` (`loadDirectory` treats a
  missing root as empty), `:965-972`
- **Evidence**: The fallback moves the root to `custom-actions.previous-*`
  and then moves the stage into place. A crash or power loss between the
  two renames leaves no root. The next start creates an empty root, loads
  nothing and offers no recovery from the `previous-*` folder.
  `*.stage-*` and `*.previous-*` siblings left by crashes are never
  cleaned. If `removeTree(backup)` fails after a successful install, the
  save is reported as failed even though the new tree is in place.
- **Impact**: Actions appear lost after a badly timed crash on
  filesystems without `RENAME_EXCHANGE` (for example some FUSE and
  network mounts, and the regression build). Temporary siblings
  accumulate.
- **Suggested fix**: At startup, adopt the newest `previous-*` when the
  root is missing and prune stale siblings. Report a cleanup failure as a
  warning, not as a save failure.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Code reading; no crash was injected.
- **Related**: S14-010.

### S14-013 - Loading copies the whole model and re-validates it for every entry

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/CustomActions.cpp:385-392`
- **Evidence**: Each loaded entry builds `candidate = result` (a copy of
  every item) and calls `candidate.validate()`, which walks all items and
  prepares every action.
- **Impact**: Loading is O(n²) in copies and prepare calls, up to 256
  entries. It runs on every storage change and at startup.
- **Suggested fix**: Validate only the new entry (name, command syntax and
  parent), then validate the whole set once.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: S14-005.

### S14-014 - Changes made during a reload are marked as already seen

- **Severity**: Low
- **Category**: Race
- **Location**: `src/CustomActionsUI.cpp:1330-1331`, `:1345`,
  `:1394-1395`
- **Evidence**: `refreshStorage` fingerprints, loads, possibly rewrites
  `.swordfish-known-actions`, and then stores a **new** fingerprint taken
  after the load. An external edit between the load and the second
  fingerprint is included in the stored value but not in the model.
- **Impact**: The external change is not shown until something else
  changes the tree. A save can then overwrite it because its expected
  fingerprint matches.
- **Suggested fix**: Keep the pre-load fingerprint, or re-fingerprint and
  reload until the value is stable (excluding the known-actions file from
  the digest).
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code reading.
- **Related**: S14-005.

### S14-015 - Move to Folder reorders the entry and offers invalid targets

- **Severity**: Low
- **Category**: UX
- **Location**: `src/CustomActions.cpp:1230-1243` (`move`);
  `src/CustomActionsUI.cpp:1092-1112`
- **Evidence**: `move` always erases the entry and appends it after its
  new siblings, even when the chosen folder is the current parent. The
  folder list includes the selected folder itself and its descendants,
  which `validate` then rejects.
- **Impact**: Pressing Move with the current folder sends the entry to
  the bottom. Offering targets that cannot be used produces an avoidable
  error.
- **Suggested fix**: Do nothing when the parent is unchanged, and leave
  the entry and its descendants out of the list.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: none

### S14-016 - The editor's inline placeholder help omits five placeholders

- **Severity**: Low
- **Category**: Docs
- **Location**: `src/CustomActionsUI.cpp:656-662`
- **Evidence**: The help label lists `%f %F %n %N %d %D %u %U %p %o %%
  %a %r`. `%c`, `%w`, `%W`, `%x` and `%X` are supported (`expand`,
  `src/CustomActions.cpp:1414`) and appear in the full legend at `:172`.
- **Impact**: Users of the inline help don't learn about the count,
  basename and extension placeholders.
- **Suggested fix**: Add the missing placeholders, or point the label to
  the legend.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: none

### S14-017 - Copied icons without an extension get a trailing dot

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/CustomActions.cpp:769`, `:782`
- **Evidence**: The collision candidate is
  `title + " (N)." + extension`, and the unsafe-name fallback is
  `"icon." + extension`. With no extension, these produce `name (2).`
  and `icon.`.
- **Impact**: Cosmetic odd filenames inside the action folder.
- **Suggested fix**: Add the dot only when an extension exists.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: none

### S14-018 - Deleting the actions folder brings back migrated registry actions

- **Severity**: Info
- **Category**: UX
- **Location**: `src/CustomActionsUI.cpp:1468-1484`
- **Evidence**: Migration runs whenever `.swordfish-storage` is absent.
  The legacy `CUSTOM ACTIONS` registry section is never deleted after a
  successful migration (no `deleteSection` in the baseline).
- **Impact**: Removing the custom-actions folder to start fresh restores
  the pre-migration actions on the next launch.
- **Suggested fix**: After a successful migration, delete the legacy
  section or record a "migrated" flag in the registry.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: S14-007.

### S14-019 - A failed save still leaves sanitised names in the model

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/CustomActions.cpp:889-915`
- **Evidence**: `saveDirectory` renames entries in place (slashes and
  control characters replaced, duplicates suffixed) before `validate`,
  the fingerprint check and the swap. Every later failure returns
  without restoring the names.
- **Impact**: After a failed save (for example "changed on disk"), the
  editor's model shows names the user did not type.
- **Suggested fix**: Sanitise a copy and commit it only on success.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: none

### S14-020 - The automounter mounts any newly added filesystem, removable or not

- **Severity**: Medium
- **Category**: Broken
- **Location**: `automount/xfe-automount.cpp:315-332` (`on_object_added`,
  `on_interface_added`), `:589-591`; compare `:350`
- **Evidence**: At startup, `mount_unmounted_filesystems` mounts only
  filesystems that are unmounted and pass the `lsblk` RM/HOTPLUG test
  (`result.mountable`). The event handlers call
  `mount_and_add_filesystem` for every block object that has a
  filesystem, without checking `mountable` or the existing mount points.
  `interface-added` sends **every** interface addition on any block object
  through the same path. Neither path consults the UDisks
  `HintAuto`/`HintIgnore` hints that desktops use to decide what to
  automount.
- **Impact**: Internal partitions that gain a filesystem (formatting, a
  LUKS unlock, a loop device or `partprobe`) are mounted whenever polkit
  allows it without interaction. Already-mounted filesystems get repeated
  mount calls that only log errors. The man page promises removable media
  only.
- **Suggested fix**: Apply the same checks in the event path as at
  startup (removable, not mounted, `HintAuto` set and `HintIgnore` unset),
  and ignore `interface-added` unless the added interface is
  `Filesystem`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading; UDisks is not available in the
  Codespace.
- **Related**: `automount/swf-automount.1` DESCRIPTION.

### S14-021 - In the portable bundle the automounter runs host tools with the bundle's library environment

- **Severity**: Medium
- **Category**: Broken
- **Location**: `automount/xfe-automount.cpp:175-198` (`getcommandoutput`),
  `:228`, `:387`, `:453`; `portable/AppRun:87-90`;
  `portable/build-portable-in-container:131`
- **Evidence**: The bundle ships `swf-automount`. Swordfish starts it with
  `system("swf-automount &")`, so it inherits AppRun's `LD_LIBRARY_PATH`
  (bundle first) and `GIO_MODULE_DIR` (the bundle's empty
  `gio-modules`). It then runs host `lsblk`, `gio mount -li` and
  `gio mount` through `popen`. Unlike `xf_hostcommand`
  (`src/xfeutils.cpp:2524`), it does not restore the
  `SWORDFISH_HOST_*` values. GIO loads modules only from
  `GIO_MODULE_DIR` when it is set, so the gvfs remote volume monitor that
  provides `GProxyVolumeMonitorMTP` is never loaded.
- **Impact**: MTP automounting cannot work from the portable bundle.
  Host `lsblk` may also fail against the bundle's older libraries, and
  S14-022 then treats its error text as "removable".
- **Suggested fix**: In the automounter, restore the host environment
  for child commands (or reuse the `xf_hostcommand` approach), or have
  AppRun start it with the host environment.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code and GIO's documented `GIO_MODULE_DIR`
  behaviour. No bundle was built and no MTP device was attached.
- **Related**: S14-022; S13 MTP handling in `Places`.

### S14-022 - Any error output containing `1` makes a filesystem count as removable

- **Severity**: Low
- **Category**: Broken
- **Location**: `automount/xfe-automount.cpp:226-235`
- **Evidence**: `getcommandoutput` appends `2>&1`, and the check is
  `ret.find("1") != npos`. When `lsblk` is missing, `sh` reports
  `sh: 1: lsblk-missing: not found` (verified with a missing command
  name), which contains `1`. A library error that names `libmount.so.1`
  does too. The device path is also passed to the shell unquoted.
- **Impact**: When `lsblk` fails, every filesystem counts as removable,
  so the startup scan tries to mount internal partitions.
- **Suggested fix**: Read `udisks_drive_get_removable` /
  `MediaRemovable` from UDisks instead of running `lsblk`. Otherwise,
  run `lsblk` without a shell and parse only stdout, then require
  exactly `1` in a column.
- **Effort**: S
- **Confidence**: High
- **Verification**: Shell error text shown above; code reading.
- **Related**: S14-020, S14-021.

### S14-023 - MTP name bookkeeping can overflow its buffer and crash on an unreadable mount folder

- **Severity**: Low
- **Category**: Stability
- **Location**: `automount/xfe-automount.cpp:88-122` (`xf_strlcpy`),
  `:426`, `:366-380` (`mtp_get_index`), `:467-486`
- **Evidence**: The copy passes `strlen(src) + 1` as the size instead
  of `sizeof(name)` (1024). An ASan probe of the frozen helper with a
  1,100-character name reported
  `ERROR: AddressSanitizer: stack-buffer-overflow` /
  `WRITE of size 1`. `mtp_get_index` compares only `strlen(name)` bytes,
  so a name matches a stored name it is a prefix of. `closedir(dirp)` runs
  even when `opendir` returned `NULL`.
- **Impact**: The overflow needs an MTP host name over 1,023 bytes. udev
  normally keeps device serials much shorter, so this is latent. A
  failed `opendir` on an existing gvfs folder crashes the daemon.
- **Suggested fix**: Store names in `std::string` (drop `xf_strlcpy`),
  compare whole names, and close the directory only when it was opened.
- **Effort**: S
- **Confidence**: High
- **Verification**: ASan probe of the extracted baseline function; the
  rest is code reading.
- **Related**: none

### S14-024 - MTP polling spawns two processes every second and retries a failed mount forever

- **Severity**: Low
- **Category**: Speed
- **Location**: `automount/xfe-automount.cpp:384-531`, `:594`;
  `src/xfedefs.h:216-217` (`MTP_CHECK_INTERVAL` 1000 ms)
- **Evidence**: While the daemon runs, it executes `sh -c "gio mount -li
  2>&1"` every second, even with no MTP device present. It decides
  "already mounted" from the hard-coded
  `/run/user/<uid>/gvfs/mtp:host=…` path. Without `gvfs-fuse` (or with
  a different `XDG_RUNTIME_DIR`) that folder never exists, so an
  attached phone gets `gio mount` every second and logs "Failed to
  mount" every second. The `gio mount` URI is also passed to the shell
  unquoted, although `shellquote` exists. Removal events also run
  `lsblk` on a device that is already gone.
- **Impact**: Permanent background process churn and log spam on
  systems without gvfs FUSE.
- **Suggested fix**: Use `GVolumeMonitor` signals (as `Places` does) or
  a longer interval, honour `XDG_RUNTIME_DIR`, treat "already mounted" as
  success, and quote or `exec` arguments directly.
- **Effort**: M
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: S14-021.

### S14-025 - Portable bundles ship file decoders from end-of-life Debian 10

- **Severity**: Medium
- **Category**: Security
- **Location**: `portable/Dockerfile:1-15`, `:18-62`;
  `portable/build-portable.sh:9`;
  `portable/build-portable-in-container:60-110`, `:130-170`;
  `.github/workflows/portable-release.yml:95-98`, `:135-138`;
  `src/FileList.cpp:6175-6195`, `:8675-8676`;
  `src/PreviewWorker.cpp:166-186`, `:193-222`, `:235`, `:243-267`, `:272`;
  `portable/README.md:13-20`
- **Evidence**: The release workflow does not override the default
  `debian:buster-slim` image, and it checks the result with the
  `debian-buster-slim` builder image. The Dockerfile points apt at
  `archive.debian.org`; Debian 10 LTS ended on 30 June 2024. The build
  installs that release's `ffmpegthumbnailer` (with FFmpeg), Poppler,
  librsvg, GdkPixbuf with its loaders, libjpeg, libwebp, libpng and
  lcms2, and deploys the preview worker, the thumbnailer and the loader
  modules with their libraries. The only libraries built from
  checksum-pinned source releases are LibRaw 0.21.5, libarchive 3.8.11
  and zstd 1.6.0. Showing a folder in Thumbnails view, or in Icons view
  with previews on (the default), requests previews for its files
  without any further user action. The worker then parses PDFs, SVGs,
  WebP, raster images and videos with those libraries. The worker is a
  separate process with 512 MiB address-space, 8-second CPU, 16 MiB
  output and 12-second wall-clock limits (`src/Preview.cpp:144-148`,
  `:181-197`). `portable/README.md:537-540` says these are reliability
  limits, not a sandbox. The portable README explains the glibc 2.28
  choice but does not say that these libraries no longer get security
  updates. Only the deb concept README (`packaging/deb-portable/README.md:77-78`)
  says so.
- **Impact**: Untrusted files in a browsed folder reach parsers that are
  outside regular Debian security maintenance. Any vulnerability found
  in them from now on will not be fixed in the bundle. The bundle's
  exposure therefore grows over time, and users are not told.
- **Suggested fix**: Decide on the trade-off with the user. Options: build
  the decoder libraries from pinned current sources (as for LibRaw and
  libarchive), move to a supported base (raising the glibc minimum), or
  confine the preview worker. In any case, document the exposure in
  `portable/README.md`.
- **Effort**: L
- **Confidence**: Medium
- **Verification**: Build-script and code reading. No published bundle was
  inspected, and no specific CVE was matched against the archived package
  versions. Independent review (reviewer model identifier unavailable):
  confirmed with changes. Severity lowered from High to Medium because
  end of life alone does not demonstrate a reachable unfixed
  vulnerability. FreeType was dropped from the inventory (fonts come from
  the host), the previews trigger was cited precisely, and the worker's
  resource limits were added.
- **Related**: S2/S3 preview pipeline.

### S14-026 - A failed preview-loader cache stops the portable app from starting

- **Severity**: Medium
- **Category**: Broken
- **Location**: `portable/AppRun:2`, `:89-99`
- **Evidence**: AppRun runs under `set -eu` and regenerates
  `portable-data/cache/pixbuf-loaders.cache` on every launch with a plain
  redirect. A dummy bundle whose `gdk-pixbuf-query-loaders` exits with 3
  printed `loader query failed` and `exit=3`, and `swordfish` was never
  started. With the helper returning 0 it printed
  `launched swordfish` / `exit=0`. A full medium makes the redirect fail
  the same way. Concurrent launches truncate and rewrite the same shared
  cache file.
- **Impact**: An optional preview cache failure (disk full, broken
  loader) blocks the whole application with no Swordfish error message.
  Every launch pays for the query.
- **Suggested fix**: Write to a temporary file, rename it on success, keep
  the old cache (or run without previews) on failure, and regenerate only
  when the bundle changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Dummy-bundle probe of baseline `AppRun` (output
  above).
- **Related**: S14-027.

### S14-027 - AppRun refuses to start when `HOME` is unset

- **Severity**: Low
- **Category**: Broken
- **Location**: `portable/AppRun:2`, `:62-65`
- **Evidence**: The `SWORDFISH_HOST_XDG_*` defaults expand `$HOME` under
  `set -u`. With `HOME` and `XDG_CONFIG_HOME` unset, the probe printed
  `apprun/AppRun: 62: HOME: parameter not set` and `exit=2`.
- **Impact**: Launches from minimal environments (some service units or
  `env -i` wrappers) fail before the app can report anything.
- **Suggested fix**: Use `${HOME:-}` with a fallback from `getent
  passwd`, or skip host defaults that cannot be derived.
- **Effort**: S
- **Confidence**: High
- **Verification**: Dummy-bundle probe (output above).
- **Related**: S14-026.

### S14-028 - The network diagnostic crashes on an advertised URL with an invalid port

- **Severity**: Low
- **Category**: Broken
- **Location**: `portable/network-discovery-diagnostic.py:258`, `:311-314`
- **Evidence**: `parts.port` is evaluated outside the `try` block. The
  frozen script's `wsd_metadata` with `http://10.0.0.1:99999/wsd` raised
  `ValueError: Port out of range 0-65535`. The worker future re-raises
  that error in `verify_candidates`, and `main` does not catch it.
- **Impact**: One misbehaving WSD responder aborts the whole report with
  a traceback.
- **Suggested fix**: Move the port parsing into the `try` block, or
  validate it during the same-host check.
- **Effort**: S
- **Confidence**: High
- **Verification**: Frozen-script call (output above); no network
  traffic was sent.
- **Related**: S13 network discovery.

### S14-029 - The release workflow grants default token permissions and checks some tag versions late

- **Severity**: Low
- **Category**: Security
- **Location**: `.github/workflows/portable-release.yml:20-31`, `:48-57`,
  `:65-98`, `:139`, `:143-162`
- **Evidence**: Only `publish` declares `permissions`. The `prepare` and
  `build-portable` jobs (which run Docker builds that download external
  sources) get the repository's default `GITHUB_TOKEN` scope. Actions
  are pinned to moving major tags (`@v5`, `@v4`, `@v3`), not commit
  SHAs. The version-equality check runs in `prepare` only for
  `swordfish-<n>` tags. For `Swordfish-Portable-*` and
  `swordfish-portable-*` tags, a mismatch is caught only at step `:139`,
  after the builds (armhf is emulated with a 340-minute limit).
- **Impact**: A wider token than the build needs, supply-chain exposure
  to retagged actions, and slow failure on a mistyped tag.
- **Suggested fix**: Add top-level `permissions: contents: read`, pin
  actions by SHA, and compare the version for every tag form in
  `prepare`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Workflow reading.
- **Related**: none

### S14-030 - The portable deb's root-run `chown` can be redirected by the install user

- **Severity**: High
- **Category**: Security
- **Location**: `packaging/deb-portable/debian/postinst:193-227`
  (`install_copy`, race at `:203-204`), `:31-54` (`as_user`,
  `detect_user`), `:106-136` (`check_parent`), `:234-248` (upgrade path)
- **Evidence**: `postinst` runs as root. For any folder outside `/opt`,
  `check_parent` only accepts a location whose nearest existing folder the
  install user can write to. `install_copy` then runs, as root,
  `mktemp -d "$parent/.Swordfish-Portable.installing.XXXXXX"` followed by
  a separate `chown "$INSTALL_USER:<group>" "$staging"`. GNU `chown`
  follows symbolic links by default (`chown --help`: "--dereference
  affect the referent of each symbolic link (this is the default)"). The
  new folder is empty and its parent is writable by the user, so between
  the two commands the user can `rmdir` or rename it and put a symbolic
  link with the same name in its place. Root ownership and mode 0700 of the
  staging folder do not prevent this, and `fs.protected_symlinks` only
  covers sticky, world-writable folders. Root then gives that user
  ownership of whatever the link points to. The install user is the `sudo`
  or `pkexec` caller or, failing that, the owner of the active graphical
  session. Upgrades and reinstalls reuse the recorded `OWNER` without
  asking and without `check_parent`, when the recorded copy still carries
  the marker, the account exists and no reconfiguration is requested.
  `dpkg-reconfigure` detects the current user first and falls back to the
  recorded owner. Under `/opt` the root-created parent is not writable by
  the user, so this race needs a user-writable folder below it. The
  README's statement that `/opt` is created and "hands to the user"
  (`README.md:32-34`) is inaccurate: only the staging folder is given to
  the user.
- **Impact**: When the install user is not already an administrator (for
  example, an administrator installs over root SSH or `su -` while a
  standard user has the active desktop session, or an administrator
  authenticates a narrowly authorised `pkexec` install), that user can
  turn a fresh install, or a later upgrade or reinstall of the recorded
  copy, into ownership of a root-owned file of their choice, for example
  `/etc/passwd`. A file-change watch on a folder the user can write to is
  enough to try; how often the race is won was not tested. When the owner
  is already an administrator, nothing is gained.
- **Suggested fix**: Create the staging folder and do every operation on
  the user's tree as `INSTALL_USER` (`as_user mktemp -d …`), so root never
  changes ownership in a user-writable folder. A separate `chown -h` plus
  `stat` check is not a complete fix on its own. Privileged `/opt`
  handling needs protected ancestor folders or descriptor-relative
  operations that do not follow links. Correct the README's `/opt`
  description.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Code reading and the `chown` default shown above. No
  race was exercised. Independent review: **confirmed with changes;
  recommended High** (not Critical, because installing for a user who is
  not root-equivalent is not shown to be a common workflow). The reviewer
  corrected the upgrade and `dpkg-reconfigure` conditions, the `/opt`
  assumption and the location range (`install_copy` ends at `:227`), and
  rejected the partial `chown -h` fix. It found the other root operations
  narrower: GNU `rm -rf` removes symbolic links rather than their
  targets, so replacing `Swordfish-Portable` with a link to `/etc` does
  not erase `/etc`. The root fallback `mv` (`:212-213`) and the final
  `mv` (`:217`, no `-T`) act on user-controlled paths, but the review did
  not show they can overwrite arbitrary files. `ln -sfn` (`:220`) does not
  follow its destination link. Reviewer model identifier unavailable.
- **Related**: S14-031.

### S14-031 - Smaller portable-deb issues: a foreign command link is replaced and the README shows a wrong version

- **Severity**: Low
- **Category**: Broken
- **Location**: `packaging/deb-portable/debian/postinst:218-223`;
  `packaging/deb-portable/README.md:9`, `:56`;
  `packaging/deb-portable/build-deb.sh:47`
- **Evidence**: `install_copy` replaces `/usr/local/bin/swordfish-portable`
  whenever it is a symbolic link, wherever it points, although it refuses
  to touch a regular file. `postrm` correctly removes the link only when
  it points at the recorded copy. The README's install example names
  `swordfish-portable_0.0.5.rc1-1_amd64.deb`. `build-deb.sh` produces
  `0.0.5~rc1-1`, which the same README uses at `:56`.
- **Impact**: An administrator's own link (for example to another
  portable copy) is silently retargeted. Users copying the example command
  get "file not found".
- **Suggested fix**: Replace the link only when it is missing or already
  points at a copy this package recorded. Correct the example file name.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: S14-030.

### S14-032 - On a fresh checkout, the tracked `configure` fails, and the docs tell users to run it

- **Severity**: Medium
- **Category**: Broken
- **Location**: `configure:611`, `:13897`; `src/Makefile.in`;
  `icons/Makefile:277`, `:305-306` (and `icons/apps`, `icons/apps-scalable`,
  `icons/default-theme` `Makefile`); `install-swordfish-system.sh:4-8`;
  `README:75-84`; `INSTALL:15`; `.gitignore` (`Makefile`)
- **Evidence**: The baseline tracks generated Autotools output from an
  older tree. `configure` reports `PACKAGE_VERSION='0.0.4-beta2'` and still
  lists `swfa.desktop.in`, `swfi.desktop.in`, `swfp.desktop.in` and
  removed icon-theme Makefiles. `src/Makefile.in` lacks the
  `$(ARCHIVE_LIBS)` link added in `src/Makefile.am`. Four configure
  *outputs* (`icons/**/Makefile`) are tracked, although `.gitignore` lists
  `Makefile`, and contain `abs_top_builddir = /workspaces/Swordfish-FM`.
  `ltmain.sh` (180 KB) is tracked although `configure.ac` has no
  `LT_INIT`, and `.gitignore` keeps a negation for `src/*.desktop.in.orig`
  files that no longer exist.
  In a clean `git archive 69b03c20` extraction, `./configure` stopped with
  `config.status: error: cannot find input file: `swfa.desktop.in.in'`
  (`configure exit=1`). After `sh autogen.sh` it succeeded
  (`configure exit=0`, `PACKAGE_VERSION = 0.0.5-rc1`). The legacy `README`
  "Install from sources" section and `INSTALL` say to run `./configure`
  directly. `install-swordfish-system.sh` runs `autogen.sh` only when
  `configure` is missing, so it always uses the stale one. The portable
  and Debian builds are unaffected because they run `autoreconf -fi`.
- **Impact**: Building from a clone or GitHub's generated source archive
  by the documented steps fails, and the install script fails the same
  way. Every local build also rewrites these tracked files, which keeps
  the worktree permanently dirty (the handover has to warn about it).
- **Suggested fix**: Stop tracking generated Autotools files and configure
  outputs (or regenerate and commit them at each release, but not both
  ways). Make the install script always run `autogen.sh`, and point the
  legacy README at the `autogen.sh`, `configure`, `make` sequence.
- **Effort**: S
- **Confidence**: High
- **Verification**: Clean-extraction configure probe (output above).
- **Related**: S14-033.

### S14-033 - Out-of-tree builds fail at the polkit policy, which is also installed twice

- **Severity**: Low
- **Category**: Broken
- **Location**: `Makefile.am:121-140`, `:147-162`
- **Evidence**: The rule for `org.swordfish.root.policy.in` reads
  `org.swordfish.root.policy.in.in` by a bare relative name instead of
  `$<`/`$(srcdir)`. In a regenerated baseline configured from a separate
  `b/` folder (pkexec found: `checking for pkexec >= 0.102... 124 found`),
  `make org.swordfish.root.policy` printed
  `/bin/bash: line 1: org.swordfish.root.policy.in.in: No such file or directory`
  and `make: *** [Makefile:1534: org.swordfish.root.policy.in] Error 1`.
  The policy is installed once through `polkit_action_DATA` into
  `$(datadir)/polkit-1/actions` and again by `install-data-hook` with
  `cp` into `$(prefix)/share/polkit-1/actions`. `uninstall-hook` removes
  only the second copy. `dist-hook` runs `update-po` in the source tree, so
  `make dist` rewrites tracked `.po` files and cannot run from a read-only
  tree (`distcheck`).
- **Impact**: VPATH builds and `make distcheck` fail whenever pkexec is
  installed. With a non-default `--datadir`, two policy copies are
  installed and one is left behind on uninstall.
- **Suggested fix**: Use `$(srcdir)/org.swordfish.root.policy.in.in` (or
  `$<`), drop the hook copy in favour of `polkit_action_DATA`, and do not
  update translations from `dist-hook`.
- **Effort**: S
- **Confidence**: High
- **Verification**: VPATH probe (output above); `Makefile.am` reading.
- **Related**: S14-032, S14-035.

### S14-034 - Ten source files are missing from `po/POTFILES.in`, so 429 messages cannot be translated

- **Severity**: Medium
- **Category**: i18n
- **Location**: `po/POTFILES.in`; `src/ThemeEditor.cpp`,
  `src/ArchiveDirectory.cpp`, `src/ColorTools.cpp`,
  `src/ProfileBackup.cpp`, `src/Execution.cpp`,
  `src/RemoteDirectory.cpp`, `src/BackgroundImage.cpp`,
  `src/ExtractProgress.cpp`, `src/FileDict.cpp`, `src/moderncontrols.cpp`;
  `po/swordfish.pot:11`
- **Evidence**: These files contain marked `_("…")` strings but are not
  listed. Running `xgettext` with the project's `Makevars` keywords over
  them found
  `messages in the 10 files: 460 absent from swordfish.pot: 429`. The
  template is dated `POT-Creation-Date: 2026-10-02 16:50+0000`. The Theme
  Editor alone has 284 marked calls. `POTFILES.in` also lists
  `swordfish.desktop.in` and `swfw.desktop.in`, which exist only after
  configure, so `update-po` depends on a configured tree.
- **Impact**: The Theme Editor, archive folders, settings backups,
  remote folders, colour tools and launch errors stay English in every
  language, however complete the translations are.
- **Suggested fix**: Add the files to `POTFILES.in` (and a check that
  every source file containing `_(` is listed), then refresh the
  template and catalogues.
- **Effort**: S
- **Confidence**: High
- **Verification**: Baseline `xgettext` comparison (output above).
- **Related**: S14-008, S9-064.

### S14-035 - `configure` requires an unused library but not the `msgfmt` support the build needs

- **Severity**: Low
- **Category**: Build
- **Location**: `configure.ac:205-224`; `Makefile.am:125-137`;
  `debian/control:19`, `:32`
- **Evidence**: When `pkexec` is found on the *build* machine,
  `configure` requires `polkit-gobject-1`, but no Makefile uses
  `POLKIT_CFLAGS` or `POLKIT_LIBS`. Its only effect is that the `-dev`
  package also ships `/usr/share/gettext/its/polkit.its`, which
  `msgfmt --xml` needs to build the policy. `configure` never checks that
  the chosen `msgfmt` can find those rules. With conda's `msgfmt` first in
  `PATH` the build fails at `make` ("cannot locate ITS rules"). Whether
  the policy is installed at all depends on the build host's `pkexec`, so
  the Debian package lists `pkexec` as a build dependency.
- **Impact**: Confusing dependency requirements and late build failures
  that depend on the host.
- **Suggested fix**: Replace the library check with a test that
  `$(MSGFMT) --xml` can process the policy template. Make policy
  installation an explicit `--enable`/`--disable` option.
- **Effort**: S
- **Confidence**: High
- **Verification**: Baseline search for `POLKIT_`; `dpkg -S` showed
  `libpolkit-gobject-1-dev: /usr/share/gettext/its/polkit.its`;
  `docs/audit/tools/S0-summary.md` records the conda failure.
- **Related**: S14-033.

### S14-036 - The system menu entry cannot receive folders and uses an inconsistent name

- **Severity**: Low
- **Category**: UX
- **Location**: `swordfish.desktop.in.in:2-6`;
  `packaging/deb-portable/swordfish-portable.desktop:3`, `:7`;
  `src/main.cpp:531-535`
- **Evidence**: `main` accepts folders and `file://` URIs, and the portable
  entry passes `%U`. The installed `swordfish.desktop` has
  `Exec=swordfish` with no field code and no
  `MimeType=inode/directory;`, so desktops cannot open a folder with it or
  offer it as the folder handler. It is named `SwordFish`, while the
  portable entry and the README say "Swordfish FM". `desktop-file-validate`
  reports only a category hint for both entries.
- **Impact**: The system-wide install cannot be set as the default file
  manager, and "Open With" cannot pass it a folder.
- **Suggested fix**: Use `Exec=swordfish %U`, add
  `MimeType=inode/directory;`, and use the same product name in all entries.
- **Effort**: S
- **Confidence**: High
- **Verification**: Built desktop files from the regenerated baseline;
  `desktop-file-validate`.
- **Related**: S13 desktop integration.

### S14-037 - `swordfish-open` stops at the first file that fails and its man page is incomplete

- **Severity**: Low
- **Category**: Docs
- **Location**: `swordfish-open:2`, `:38-53`; `swordfish-open.1`
- **Evidence**: Under `set -e`, a failing `xdg-open`/`gio open` ends the
  loop, so later files are not opened. The man page says the script uses
  `xdg-open` and returns 2 without arguments. It does not mention the
  `gio` fallback, exit status 127 when neither exists, or that the exit
  status of the first failing opener is returned.
- **Impact**: Opening several files stops at the first one that has no
  handler, and the documentation does not describe the behaviour.
- **Suggested fix**: Continue the loop and report a combined status, then
  document the fallback and exit codes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: none

### S14-038 - `debian/copyright` attributes the MIT-licensed `st/` code to Xfe under GPL

- **Severity**: Low
- **Category**: Packaging
- **Location**: `debian/copyright:6-9`; `st/x.c:4-35`; `st/st.c:1`
- **Evidence**: The vendored terminal code carries the MIT/X Consortium
  licence with its own copyright holders. `debian/copyright` has no
  `Files: st/*` stanza, so `Files: *` assigns it to Roland Baudin, the Xfe
  contributors and the Swordfish FM contributors under GPL-2+.
- **Impact**: The package's licence information is inaccurate.
- **Suggested fix**: Add an `st/*` stanza with the holders and MIT text
  from `st/x.c`.
- **Effort**: S
- **Confidence**: High
- **Verification**: File reading.
- **Related**: S15 (`st/` provenance).

### S14-039 - Inherited and agent-facing documents give stale instructions

- **Severity**: Low
- **Category**: Docs
- **Location**: `BUGS:1-7`; `TODO`; `README:65-92`;
  `.github/copilot-instructions.md:25`, `:50`; `AGENTS.md:55`
- **Evidence**: `BUGS` tells users to report bugs to the Xfe SourceForge
  project or to its author's personal e-mail. `TODO` and the legacy
  `README` describe Xfe and Xfw. `.github/copilot-instructions.md` says
  "there is no dedicated unit-test or lint harness" and "There is no
  repo-defined `test` or `lint` target". AGENTS.md says the repository
  "does not appear to include a dedicated automated test harness".
  `tests/` contains 35 files, including the regression runners that
  `Makefile.am` ships.
- **Impact**: Users report Swordfish problems to the Xfe author, and
  agents skip existing regression runners.
- **Suggested fix**: Point `BUGS` at this repository's issues, mark or
  trim the Xfe-only documents, and list the regression runners in the
  agent instructions.
- **Effort**: S
- **Confidence**: High
- **Verification**: File reading.
- **Related**: S16 (tests).

### S14-040 - The automounter reads its setting with `grep` and sends untranslated notifications

- **Severity**: Low
- **Category**: Broken
- **Location**: `automount/xfe-automount.cpp:128-140`, `:546-565`
- **Evidence**: The "open a window" option is read once at startup by
  running `grep automount_open` on the user's `xferc` and comparing the
  whole output with `"automount_open=1\n"`. The system `swordfishrc`
  default is ignored. Any second matching line, or a value written with
  spaces, makes the option false. An empty `XDG_CONFIG_HOME` is used as
  `/swordfish/xferc`. `send_notification` calls `notify_init` for every
  mount and formats `"Device mounted on %s"` without translation.
- **Impact**: The setting can silently fail to apply, and notifications
  are English in every locale.
- **Suggested fix**: Read the setting through the same registry rules as
  the application, or pass it on the command line. Call `notify_init`
  once and translate the message.
- **Effort**: S
- **Confidence**: High
- **Verification**: Code reading.
- **Related**: S14-020.
