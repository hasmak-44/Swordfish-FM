# S9: Settings

Baseline: `69b03c20` (0.0.5 RC1). Started 14 December 2026, 19:45 UTC.
Audit only; no application, build, packaging or test changes.

## Coverage

- `src/Preferences.cpp` (6106 lines): top-to-bottom read, selector and
  registry comparisons, main-window, panel, execution and theme call sites.
  The main window constructs this dialog lazily and **reuses** it for both
  Preferences and System Integration (`src/XFileExplorer.cpp:6302-6320`).
- S0 null calls: neither is established on the shipped path. At `:745`,
  `settingLabels` walks non-null children and starts at the two indices
  `2*t`, `2*t+1` with `t < numChildren()/2` (`:741-765`). At `:3189` the
  icon list is constructed unconditionally (`:2147-2156`) before `show`
  schedules the preview timeout (`:802-809`); the destructor removes it
  (`:811-819`). Filtering repopulates the list and paths together.
- S0 complexity and shadowing: the inner `theme`, `id` and loop indices
  are local to their own blocks, not writes to the surrounding variables.
  No separate failure proved from shadowing. The duplicated column setup,
  unused association editor and interleaved persistence below are more
  concrete simplification targets than the scores alone.

## Findings

### S9-001 - A missing bundled theme makes Apply delete a user's custom theme

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/Preferences.cpp:1100-1114`, `:576-578`, `:4839`,
  `:5353`, `:5405-5427`; `src/Theme.h:9`
- **Evidence**: Ten rows including Current Theme plus sixteen files are
  expected (`:158-164`, `:1041-1098`). A file that fails to load is logged
  and skipped, not given a placeholder. With just one missing, the first
  custom theme occupies row 25 and its file is tracked. Saving starts at
  the fixed `NUM_DEFAULT_THEMES` (26). That file therefore has no entry
  in `savedFiles`; the removal loop rechecks its name, then **unlinks it**.
  OK and Apply both run the save even with no changes to Appearance.
- **Impact**: An incomplete installation can silently delete real user
  themes without a Remove command. The corresponding skipped legacy
  rows can also be lost when the `THEMES` section is cleared.
- **Suggested fix**: Classify by origin, not expected index. Pass the
  actual boundary to the editor too, and delete only files explicitly
  marked for removal. Test an incomplete bundle with a populated library.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: History 3.82, 3.84; `src/ThemeEditor.cpp:3518,3961-3970`;
  `tests/theme-workflow-regression.cpp:1056,1777-1778` uses a complete bundle.

### S9-002 - Saving unrelated settings rewrites even untouched theme files

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:166-220`, `:266-273`, `:4839`,
  `:5353-5403`; `src/Theme.cpp:383-404`, `src/Theme.h:44`
- **Evidence**: Even a deferred, unchanged theme is parsed again, its
  graphics validated/decoded and its file replaced. The reader accepts
  `#RRGGBBAA`; the writer calls `themeColorText` without `alpha=true`,
  producing `#RRGGBB`. Comments and unrecognized fields are also dropped.
  One unreadable asset in any saved theme aborts the whole Preferences save.
- **Impact**: Changing a general option can modify the contents of every
  theme in the library, discard alpha and incur synchronous image I/O
  even when the user never opened Appearance.
- **Suggested fix**: Keep unchanged tracked references as-is. Serialize
  only new or edited themes, retain non-opaque alpha on round trip and
  keep an explicit change list for removals.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-001; history 3.82, 3.85; `docs/manual/index.html:727`.

### S9-003 - Save As and Rename accept names the library cannot reload

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:207`, `:228-238`, `:527`,
  `:2621-2657`, `:2954-2988`, `:5381-5385`
- **Evidence**: Both dialogs check only empty and duplicate text. `A;B`
  can be written, but the loader rejects `;`. `.Blue` produces a hidden
  folder which discovery skips. The separate editor trims names and
  rejects semicolons (`src/ThemeEditor.cpp:3975-3981`) but also accepts
  the hidden-folder case. On rename, the previous file is removed once
  the new file has been written (`:5405-5424`).
- **Impact**: A seemingly successful save or rename can leave the theme
  absent on reopening, recoverable by manually repairing the file or folder.
- **Suggested fix**: Use one trimmed-name validator for every entry point
  and generate a non-hidden folder irrespective of the display name.
  Check reloadability before retiring the original.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-001; `src/Preferences.cpp:2431-2435`.

### S9-004 - Remove changes the selected row but leaves the removed theme pending

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:3007-3021`, `:3032-3051`, `:4850-4861`,
  `:4965-4972`
- **Evidence**: Selecting a custom theme loads `currTheme`. Remove erases
  the row and sets the preceding row current without notifying the selection
  handler or replacing `currTheme`. Apply checks the names only to rebase
  the asset folder, not before writing and applying `currTheme`.
- **Impact**: Select an inactive custom theme, remove it, then Apply.
  The list shows a different theme but the removed one's appearance can
  be activated. If the preceding row is custom its presence also causes
  the removed name to be stored in `theme_name`.
- **Suggested fix**: Resolve and select a surviving row in one operation
  after removal, falling back to Current Theme if it cannot be loaded.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/Theme.cpp:149-155,367-381`.

### S9-005 - Theme naming dialogs accumulate after closing

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Preferences.cpp:2616-2667`, `:2949-3003`;
  `src/DialogBox.cpp:185-214,520-526`
- **Evidence**: Save As and Rename allocate a fresh `InputDialog` with
  `new` on every invocation. Neither deletes it on success, Cancel or
  validation errors. The modal handlers stop the loop and hide the top
  window; they do not destroy it. Export already uses a stack dialog
  (`:2702-2705`).
- **Impact**: Repeated use retains hidden windows and their widgets for
  the session.
- **Suggested fix**: Use local `InputDialog` objects as in Export.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S8-023 concerns separate combo-box menus.

### S9-006 - Opening Preferences can wait indefinitely on a non-file theme entry

- **Severity**: High
- **Category**: Stability
- **Location**: `src/Preferences.cpp:166-168`, `:534-563`, `:1114`;
  `src/xfeutils.cpp:2231-2254`
- **Evidence**: The alternate-name scan requires `xf_isfile`, but the
  preferred `theme.swordfish-theme` path needs only a successful `lstat`
  and a negative link test. A named pipe satisfies both. `loadThemeFile`
  opens it for reading with ordinary blocking `fopen` in the constructor,
  before the dialog can process events.
- **Impact**: A special entry in a copied theme folder can hang the GUI
  even when opening System Integration, without selecting that theme.
- **Suggested fix**: Require a regular file for the canonical path and
  all other load paths; open without waiting on a pipe and check the
  opened file's type before reading. Log and skip unsuitable entries.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/XFileExplorer.cpp:6302-6319`; history 3.85.

### S9-007 - The comparator's file picker has no command mapping

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:928-939`, `:1905-1911`, `:3804-3806`
- **Evidence**: Whole-baseline `git grep` for `ID_BROWSE_FILECOMP` finds
  the button, the `onCmdBrowse` switch arm and `src/Preferences.h:372`,
  but no message-map entry. The surrounding program buttons each map
  their `SEL_COMMAND` explicitly.
- **Impact**: The file/folder comparator's Select file button cannot open
  the picker. Typing a command still works.
- **Suggested fix**: Map that selector to `onCmdBrowse` and exercise the
  button via its target, not a direct handler call.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/theme-workflow-regression.cpp:706` calls the handler
  directly for another program.

### S9-008 - Browsing for a PDF editor forces a program-specific argument

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:3822-3824`, `:4650-4651`;
  `src/Execution.cpp:445-448,474-487`
- **Evidence**: Selecting any PDF editor via Browse appends ` --draw`
  to the quoted executable. The launch path uses the stored command and
  appends the file; there is no check for which editor understands that
  option. The application list and manually entered commands do not add it.
- **Impact**: The same editor can work when typed but reject the option
  when configured through the picker.
- **Suggested fix**: Store just the quoted executable. Leave optional
  arguments to the selected application definition or the user.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/Preferences.cpp:3368-3399`.

### S9-009 - Restore System Defaults ignores subsequent preferred-tool edits

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:3750-3774`, `:4630-4662`, `:5231-5235`,
  `:5323-5337`
- **Evidence**: Restore sets `restoreprogramsettings` and fills the
  editable controls with defaults. Apply then deletes the program keys
  **instead of** reading those fields; terminal saving is gated too.
  `rememberPreferences` clears the flag and treats the displayed values
  as the new baseline.
- **Impact**: Restore, choose a different text editor and click Apply.
  The dialog can still display that editor while no override was saved.
  A subsequent unchanged OK does not correct it.
- **Suggested fix**: Reset first and then persist differences from the
  displayed defaults, including edits made after the reset.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-010; `src/Preferences.cpp:3434-3443`.

### S9-010 - Accepting an immediate restart skips the association reset

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:3646-3675`, `:4630-4633`, `:4940-4964`;
  `src/XFileExplorer.cpp:5194-5220`
- **Evidence**: Restore promises to clear both opening and editing
  associations. The program defaults are reset before the restart prompt,
  but `applyAssociationChanges` is **after** `ID_RESTART`. The normal
  restart saves the current registry, starts a child and exits the parent
  at `:5219`, so the association sections are not cleared on this path.
- **Impact**: Combining Restore with a restart-requiring option such as
  DPI and choosing Restart now preserves the file-type overrides. Deferring
  that same restart gives a different result.
- **Suggested fix**: Complete the reset, remember navigation and check the
  settings write before offering or dispatching restart.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-009; `src/Preferences.cpp:3752-3756`.

### S9-011 - An entire per-extension editor remains behind missing controls

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/Preferences.h:90-117`, `src/Preferences.cpp:583-663`,
  `:923-925`, `:1875-1887`, `:3453-3643`, `:3678-3747`
- **Evidence**: Whole-tree searches for `associationlist`,
  `associationcommand`, `associationstatus` and the three `ID_ASSOCIATION_*`
  selectors show no widget construction or sender. All three pointers stay
  null. Restore's call at `:3773` returns at the guard in `loadAssociations`;
  only the unconnected Apply/Reset handlers build row overrides. The
  extension-to-MIME scan feeds only this list.
- **Impact**: Hundreds of lines suggest an editable list exists, including
  S0's complexity-71 `loadAssociations`. The mapped handlers assume the
  missing controls exist, though no live dispatch to them was found.
- **Suggested fix**: Retire the row-only parser, controls, selectors and
  override staging. Preserve Open With, preferred-tool population, system
  default lookup and the live bulk reset of both association sections.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-010; `docs/audit/tools/clang-tidy-filtered.txt:571`.

### S9-012 - Confirm execute text files is overwritten on every save

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:1276-1283`, `:1394`, `:1693-1708`,
  `:4718`, `:4739-4741`, `:5710-5721`; `src/Execution.cpp:535-557`
- **Evidence**: The checkbox writes `confirm_execute`, then the same
  handler overwrites it with `script_action == 1`. The checkbox is enabled
  for both Ask and Always run. Whole-tree checks show execution consults
  `script_action`, not this checkbox; only Preferences reads the legacy
  `confirm_execute` and `no_script` options.
- **Impact**: Unchecking the box while Ask is selected has no effect;
  checking it while Always run is selected does not enable a prompt.
- **Suggested fix**: Present one script choice, deriving any compatibility
  keys from it. Consult legacy keys only when migrating an absent modern
  setting.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/search-window-regression.cpp:3779-3813`.

### S9-013 - The search-folder warning option has two keys and no consumer

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/Preferences.cpp:1399`, `:1443-1444`, `:4720`
- **Evidence**: The checkbox reads `folderwarn` with a true default and
  writes `folder_warn`. A search of the entire baseline for both spellings
  finds no search-window reader of either key.
- **Impact**: Disabling the warning neither controls search nor survives
  construction of a fresh dialog.
- **Suggested fix**: Retire the stale checkbox and its stored state unless
  that warning is still required. Merely making the spellings agree would
  not give the setting an effect.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/Preferences.h:202,344`.

### S9-014 - Cancel can roll startup and new-tab choices back past Apply

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:1247-1249`, `:1454-1456`,
  `:4722-4723`, `:5026-5027`, `:5231-5347`
- **Evidence**: `oldstartdirmode` and `oldnewtabdirmode` are assigned only
  during construction. Apply calls `rememberPreferences`, which captures
  neither. Cancel restores both from those original values. Reopening the
  cached dialog does not reread them; acceptance writes both unconditionally.
- **Impact**: Apply a new directory choice, Cancel, reopen, then accept
  another option. The original directory choice replaces the applied one.
- **Suggested fix**: Snapshot both modes with the other settings on every
  successful Apply and at the start of each edit session.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:675`; `src/TabButtons.cpp:972-992`.

### S9-015 - The mount warning delay is committed even on Cancel

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:1410-1417`, `:5029-5030`,
  `:5051-5054`, `:5663-5673`; `src/FileList.cpp:749`
- **Evidence**: On Linux the spinner's command writes `mount_timeout`
  and flushes the registry immediately. The snapshot and Cancel handlers
  cover the warning checkbox but not this value or spinner. Cancel itself
  writes the registry again at `:5119`.
- **Impact**: A trial delay can remain effective in subsequent mount checks
  and future sessions even though the user declined the change.
- **Suggested fix**: Keep a pointer to the spinner, save only on Apply/OK
  and reload the committed value on Cancel or reopen.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:675`; `src/DirList.cpp:226,1647`.

### S9-016 - Failed Apply leaves earlier preferences saved and logs success

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:4565-4578`, `:4614-4626`,
  `:4676-4768`, `:4839-4844`, `:4960-4964`, `:4985-5121`
- **Evidence**: The handler changes the live registry, logs
  `preferences-saved` at `:4733` and unconditionally calls `write` at
  `:4768` before attempting to save the theme library. Failure there
  returns with the dialog open. Cancel restores controls but does not
  reverse those persisted options. Only the final write is checked.
- **Impact**: For example, a missing theme asset can produce a failed
  Apply while a changed verification or deletion preference remains saved.
  Retrying can also repeat expensive full-profile writes.
- **Suggested fix**: Validate the pending set first, stage settings, check
  one write before announcing success, and keep rollback state for any
  live changes that must precede it. Separate collection, persistence
  and restart from one another.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-002, S9-010; S0 `onCmdAccept` complexity 134.

### S9-017 - The column editor builds a legacy layout only to discard it

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/Preferences.cpp:1733-1826`, `:2231`, `:4367-4383`,
  `:4415-4440`; `src/Preferences.h:284`
- **Evidence**: Nine old visibility keys and nine absolute IDs are read,
  indexed directly into `colShown`, and used to populate the order list.
  `resetPaneColumns` then takes the actual panel layouts and rebuilds
  the controls before the user sees them. The main window has already
  normalized the IDs through `FileList::loadLegacyColumnLayout`
  (`src/XFileExplorer.cpp:1330`, `src/FileList.cpp:778-820`); no startup
  crash is inferred from this duplicate path.
- **Impact**: A second interpretation of legacy IDs, extra widget work
  and unnecessary shadowed counters in the constructor.
- **Suggested fix**: Leave Name checked and disabled; populate the other
  controls only from the two normalized panel layouts.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-030; S0 `PreferencesBox` constructor complexity 110.
