# S14 - Custom Actions, packaging and build system

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, from 11:12 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage

In progress. Reading order: `src/CustomActions.*`, `src/CustomActionsUI.*`,
`automount/`, `portable/`, `packaging/`, `debian/`, build system, desktop/man/
policy files, `swordfish-open`, `.github/`, repository-root strays.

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
- **Related**: S15 translations.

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
