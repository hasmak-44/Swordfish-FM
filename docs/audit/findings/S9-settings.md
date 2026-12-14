# S9: Settings

Baseline: `69b03c20` (0.0.5 RC1). Started 14 December 2026, 19:45 UTC.
Audit only; no application, build, packaging or test changes.

## Results

All ten files (9,608 lines) reviewed. **70 findings: 3 Critical, 5 High,
47 Medium, 15 Low.**

| Final severity | Findings requiring follow-up first |
|---|---|
| Critical | S9-001 and S9-018: unintended deletion of custom themes. S9-038: lossy registry writes for palettes and active themes. |
| High | S9-006: blocking theme read. S9-022: unreadable saved theme. S9-042: incomplete backups. S9-043: installed scripts with excluded names lost on restore. S9-048: pruning to an uncommitted count. |

Rule 4: an independent rubber-duck reviewer (model identifier unavailable)
checked all 15 initially Critical or High findings against the frozen code.
Five original ratings were confirmed (S9-001, S9-006, S9-018, S9-022,
S9-038); ten were downgraded (S9-039 through S9-048), none disputed.
The reviewer assessed the reported observations without rerunning the
probes. `Unverified` means no separate review was required, not that the
primary evidence was untested.

## Coverage

- `src/Preferences.cpp` (6,106 lines) and `src/Preferences.h` (537):
  top-to-bottom read, selector and registry comparisons, main-window,
  panel, execution and theme call sites.
  The main window constructs this dialog lazily and **reuses** it for both
  Preferences and System Integration (`src/XFileExplorer.cpp:6302-6320`).
- S0 null calls: neither is established on the shipped path. At
  `src/Preferences.cpp:741-765`, `settingLabels` walks non-null children
  and starts at the two indices `2*t`, `2*t+1` with `t < numChildren()/2`.
  The icon list used at `src/Preferences.cpp:3189` is constructed
  unconditionally (`src/Preferences.cpp:2147-2156`) before `show`
  schedules the preview timeout; the destructor removes it
  (`src/Preferences.cpp:802-819`). Filtering repopulates the list and
  paths together.
- S0 complexity and shadowing: the inner `theme`, `id` and loop indices
  are local to their own blocks, not writes to the surrounding variables.
  No separate failure proved from shadowing. The duplicated column setup,
  unused association editor and interleaved persistence below are more
  concrete simplification targets than the scores alone.
- Focused check: linked a temporary driver against the S7 ASan/UBSan
  objects after verifying the tracked C/C++ inputs against `69b03c20`.
  FOX 1.6.57, private Xvfb, disposable home/config/data and copies of
  synthetic user themes in `/tmp`. Used the regression fixture's friend
  access, FOX commands and modal callbacks; neither the user's settings
  nor the installed themes were modified. The driver exited 0. Probe
  results are primary evidence, not rule 4 independent verification.
- `src/KeyBindings.cpp` (1,122 lines) and `src/KeyBindings.h` (80):
  read in full. On Linux the editor and Restore have the same 74 keys
  and fallback strings (28 global, 36 Swordfish, 10 Write). Compared
  literal readers across the baseline and checked the variable-key
  consumers too (`src/FileSearch.cpp:410-428,1595-1603,1951-1954`,
  `src/XFileExplorer.cpp:909-927`). Checked the template separately;
  the compiled fallback is not necessarily the effective default.
- The isolated driver used the actual Preferences commands, binding lists
  and modal key capture. After creating the Preferences owner before the
  child dialog the run exited 0. UBSan repeated the already recorded
  S8-015/016 drawing warnings at `src/moderncontrols.cpp:209-211,1957,1959`.
  A row command on the first item did **not** trigger a header sort
  (`row command=0 changed-sort=0`); header clicks have their own forwarder
  at `src/IconList.cpp:2564-2568`. No separate shadowing failure found
  for the local `data` and `message` strings (S0 GCC warnings 320-338).
- Cross-stage note for consolidation: the default for Execute Command
  in S5-001 is `Ctrl-E`, not `Ctrl-R` (Refresh). See
  `src/XFileExplorer.cpp:2063-2067,2364-2368` and `swordfishrc.in:69,75`.
  This does not change the S5 finding. S5-028 already covers shortcuts
  that rely on toolbar registration.
- `src/KeyBindingsDialog.cpp` (84 lines) and `src/KeyBindingsDialog.h` (27): read in full,
  including command delivery to all three lists. Unlike the outer editor
  this dialog uses the inherited accept/cancel IDs and is explicitly
  deleted. The `icon` argument is for the prompt label, not an assignment
  to the inherited icon (`src/KeyBindingsDialog.cpp:23,41`; S0 GCC warning 339).
- Followed the theme-file size discrepancy into the **separate** active
  and shared registry paths. Checked physical file lengths as well as
  reloaded values with the same disposable FOX setup. Both the shortcut
  and palette checks completed with exit 0; the latter emitted FOX parse
  warnings, detailed in S9-038.
- `src/ProfileBackup.cpp` (597 lines): full read through `keepCount`,
  including lock and worker lifetimes, both root layouts, all three
  directory walkers, retention, staging, replacement and recovery. Read
  `tests/portable-profile-guard-regression.cpp:619-704` without rerunning
  the suite. History 3.143 confirms **settings-only** backups by design.
  `portable/AppRun:70-73`, `src/xfeutils.cpp:1496-1517` and
  `portable/README.md:707-721` distinguish the portable content folders
  from the installed scripts directory inside the configuration tree.
- The isolated backup check exited 0. It used fresh private settings and
  backup folders, real synchronous and background calls, synthetic files,
  and a bounded delayed writer. Restore checks called the API and the
  same before-restore copy sequence without launching a replacement app.
  Timer order was controlled explicitly; this tests possible interleavings,
  not their frequency.
- `src/ProfileBackup.h` (36 lines): all declarations have callers.
  Retention defaults to five and is bounded to 1-100; the safety copy
  deliberately passes `~0u` so the selected backup survives that step.
  Automatic backup excludes root and session restarts, not ordinary
  Restore-tabs launches (`src/XFileExplorer.cpp:3429,4066-4074,4134-4140`).
  Restore passes `SWORDFISH_SKIP_BACKUP` to a fresh process, strips the
  session-resume flag, and waits for window readiness before exiting
  (`src/XFileExplorer.cpp:582-591,620-632,660-707,4233-4242`; `src/main.cpp:670-688`).
  S0's `getpid()` casts at `src/ProfileBackup.cpp:365,410` are redundant
  on the build host, not evidence of a wrong PID.
- `src/FontDialog.cpp` (864 lines): full read, including all 16 message
  mappings, list rebuilding, preview ownership, streaming and the dialog
  wrapper. `owner` and `target` in S0's warnings at `src/FontDialog.cpp:812,823` are
  parameters forwarded to the base constructor and help button; neither
  is a mistaken assignment to an inherited member. The four successful
  `listFonts` paths free their arrays. The preview installs its replacement
  before deleting the old font, and the selector deletes the last one
  (`src/FontDialog.cpp:469-486,784-786`). S8-023 covers the separate lifetime
  of combo-box context menus.
- Font checks used the same isolated driver, actual list and filter
  commands, modal dialogs and a fresh process for registry reload.
  Geometry checks ran at 100, 300 and 400 DPI on a 1600x1100 display.
  All exited 0; the S8-015/016 drawing diagnostics recurred. Family
  names and available styles below describe this host, not an assumed
  installation-wide font inventory. Also ran `xgettext` to standard
  output on the frozen source with `po/Makevars:11` options.
- `src/FontDialog.h` (155 lines): full read, all callers and tests.
  Both programs build this chooser (`src/Makefile.am:50,116,207`).
  The four production paths use local dialogs and set the selection
  before `execute`. They use the base Accept/Cancel selectors; the
  rollback mismatch in S9-018/029 does not apply here. The theme test
  exercises layout and Help/Cancel (`tests/theme-workflow-regression.cpp:593-594,1272-1284`);
  its bold-font check builds a descriptor directly, not through the
  chooser (`tests/theme-workflow-regression.cpp:1551-1557,1783-1789`).
- The `sizeof(selected.face) + 1` arguments at `src/FontDialog.cpp:180,230,493`
  overstate the destination size by one (`src/xfeutils.cpp:1044-1064`).
  The actual default is `Sans` and list names come from the same-sized
  FOX face field. Use the array size as-is when consolidating the family
  logic in S9-057; no overlong source established on these paths.

## Findings

### S9-001 - A missing bundled theme makes Apply delete a user's custom theme

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/Preferences.cpp:576-578,1100-1114,4839,5353,5405-5427`;
  `src/Theme.h:9`
- **Evidence**: Ten rows including Current Theme plus sixteen files are
  expected (`src/Preferences.cpp:158-164,1041-1098`). A file that fails to load is logged
  and skipped, not given a placeholder. With just one missing, the first
  custom theme occupies row 25 and its file is tracked. Saving starts at
  the fixed `NUM_DEFAULT_THEMES` (26). That file therefore has no entry
  in `savedFiles`; the removal loop rechecks its name, then **unlinks it**.
  OK and Apply both run the save even with no changes to Appearance.
  With only Porcelain Blue omitted from the test installation and two
  valid user themes, the driver printed `incomplete first-row=25 boundary=26`,
  `before-apply first=1 second=1 alpha-preserved=1` and
  `after-apply first=0 second=1 alpha-preserved=0`. With all bundled
  themes back, a fresh dialog reported `full first-row=-1 second-row=26`.
- **Impact**: An incomplete installation can silently delete real user
  themes without a Remove command. The corresponding skipped legacy
  rows can also be lost when the `THEMES` section is cleared.
- **Suggested fix**: Classify by origin, not expected index. Pass the
  actual boundary to the editor too, and delete only files explicitly
  marked for removal. Test an incomplete bundle with a populated library.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable).
  The normal bundle lists all 16 files (`Makefile.am:60-69`). A missing
  or unreadable one can expose the next custom theme to the same loss
  on each fresh launch followed by Apply.
- **Related**: History 3.82, 3.84; `src/ThemeEditor.cpp:3518,3961-3970`;
  `tests/theme-workflow-regression.cpp:1056,1777-1778` uses a complete bundle.

### S9-002 - Saving unrelated settings rewrites even untouched theme files

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:166-220,266-273,4839,5353-5403`;
  `src/Theme.cpp:383-404`, `src/Theme.h:44`
- **Evidence**: Even a deferred, unchanged theme is parsed again, its
  graphics validated/decoded and its file replaced. The reader accepts
  `#RRGGBBAA`; the writer calls `themeColorText` without `alpha=true`,
  producing `#RRGGBB`. Comments and unrecognized fields are also dropped.
  One unreadable asset in any saved theme aborts the whole Preferences save.
  The surviving file in S9-001 lost the alpha from `base=#11223344` on
  Apply; the reloaded base was `#112233`.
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
- **Location**: `src/Preferences.cpp:207,228-238,527,2621-2657,2954-2988,5381-5385`
- **Evidence**: Both dialogs check only empty and duplicate text. `A;B`
  can be written, but the loader rejects `;`. `.Blue` produces a hidden
  folder which discovery skips. The separate editor trims names and
  rejects semicolons (`src/ThemeEditor.cpp:3975-3981`) but also accepts
  the hidden-folder case. On rename, the previous file is removed once
  the new file has been written (`src/Preferences.cpp:5405-5424`).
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
- **Location**: `src/Preferences.cpp:3007-3021,3032-3051,4850-4861,4965-4972`
- **Evidence**: Selecting a custom theme loads `currTheme`. Remove erases
  the row and sets the preceding row current without notifying the selection
  handler or replacing `currTheme`. Apply checks the names only to rebase
  the asset folder, not before writing and applying `currTheme`.
  Probe: `remove row=Warm Parchment pending=S9 B`, then
  `remove-apply active-base=#112233 file=0`.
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
- **Location**: `src/Preferences.cpp:2616-2667,2949-3003`;
  `src/DialogBox.cpp:185-214,520-526`
- **Evidence**: Save As and Rename allocate a fresh `InputDialog` with
  `new` on every invocation. Neither deletes it on success, Cancel or
  validation errors. The modal handlers stop the loop and hide the top
  window; they do not destroy it. Export already uses a stack dialog
  (`src/Preferences.cpp:2702-2705`).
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
- **Location**: `src/Preferences.cpp:166-168,534-563,1114`;
  `src/xfeutils.cpp:2231-2254`
- **Evidence**: The alternate-name scan requires `xf_isfile`, but the
  preferred `theme.swordfish-theme` path needs only a successful `lstat`
  and a negative link test. A named pipe satisfies both. `loadThemeFile`
  opens it for reading with ordinary blocking `fopen` in the constructor,
  before the dialog can process events. In a private library with a FIFO
  at that name, a writer delayed by 800 ms connected to the reader; the
  constructor returned after 816-819 ms, only once the writer closed.
- **Impact**: A special entry in a copied theme folder can hang the GUI
  even when opening System Integration, without selecting that theme.
- **Suggested fix**: Require a regular file for the canonical path and
  all other load paths; open without waiting on a pipe and check the
  opened file's type before reading. Log and skip unsuitable entries.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable).
  A nonregular entry in a manually placed theme folder is uncommon. The
  probe measured a bounded wait; indefinite blocking without a writer
  follows from the open mode.
- **Related**: `src/XFileExplorer.cpp:6302-6319`; history 3.85.

### S9-007 - The comparator's file picker has no command mapping

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:928-939,1905-1911,3804-3806`
- **Evidence**: Whole-baseline `git grep` for `ID_BROWSE_FILECOMP` finds
  the button, the `onCmdBrowse` switch arm and `src/Preferences.h:372`,
  but no message-map entry. The surrounding program buttons each map
  their `SEL_COMMAND` explicitly. Dispatch through the real dialog
  returned `comparator handled=0`.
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
- **Location**: `src/Preferences.cpp:3822-3824,4650-4651`;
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
- **Location**: `src/Preferences.cpp:3750-3774,4630-4662,5231-5235,5323-5337`
- **Evidence**: Restore sets `restoreprogramsettings` and fills the
  editable controls with defaults. Apply then deletes the program keys
  **instead of** reading those fields; terminal saving is gated too.
  `rememberPreferences` clears the flag and treats the displayed values
  as the new baseline. After confirming Restore, changing the text editor
  and applying, the driver observed `editor=S9-test-editor stored-editor=(absent)`.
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
- **Location**: `src/Preferences.cpp:3646-3675,4630-4633,4940-4964`;
  `src/XFileExplorer.cpp:5194-5220`
- **Evidence**: Restore promises to clear both opening and editing
  associations. The program defaults are reset before the restart prompt,
  but `applyAssociationChanges` is **after** `ID_RESTART`. The normal
  restart saves the current registry, starts a child and exits the parent
  at `src/XFileExplorer.cpp:5219`, so the association sections are not
  cleared on this path.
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
- **Location**: `src/Preferences.h:90-117`;
  `src/Preferences.cpp:583-663,923-925,1875-1887,3453-3643,3678-3747`
- **Evidence**: Whole-tree searches for `associationlist`,
  `associationcommand`, `associationstatus` and the three `ID_ASSOCIATION_*`
  selectors show no widget construction or sender. All three pointers stay
  null. Restore's call at `src/Preferences.cpp:3773` returns at the guard in `loadAssociations`;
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
- **Location**: `src/Preferences.cpp:1276-1283,1394,1693-1708,4718,4739-4741,5710-5721`;
  `src/Execution.cpp:535-557`
- **Evidence**: The checkbox writes `confirm_execute`, then the same
  handler overwrites it with `script_action == 1`. The checkbox is enabled
  for both Ask and Always run. Whole-tree checks show execution consults
  `script_action`, not this checkbox; only Preferences reads the legacy
  `confirm_execute` and `no_script` options. With Ask selected, the
  driver observed `check=0 stored=1` after Apply.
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
- **Location**: `src/Preferences.cpp:1399,1443-1444,4720`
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
- **Location**: `src/Preferences.cpp:1247-1249,1454-1456,4722-4723,5026-5027,5231-5347`
- **Evidence**: `oldstartdirmode` and `oldnewtabdirmode` are assigned only
  during construction. Apply calls `rememberPreferences`, which captures
  neither. Cancel restores both from those original values. Reopening the
  cached dialog does not reread them; acceptance writes both unconditionally.
  Probe: `applied start=1 newtab=2`, `after-cancel start=0 newtab=0`,
  `reapply start=0 newtab=0` (enum values in `src/xfeutils.h:95-106`).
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
- **Location**: `src/Preferences.cpp:1410-1417,5029-5030,5051-5054,5663-5673`;
  `src/FileList.cpp:749`
- **Evidence**: On Linux the spinner's command writes `mount_timeout`
  and flushes the registry immediately. The snapshot and Cancel handlers
  cover the warning checkbox but not this value or spinner. Cancel itself
  writes the registry again at `src/Preferences.cpp:5119`. The driver set the spinner to 93;
  `mount_timeout=93` remained on disk after Cancel.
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
- **Location**: `src/Preferences.cpp:4565-4578,4614-4626,4676-4768,4839-4844,4960-4964,4985-5121`
- **Evidence**: The handler changes the live registry, logs
  `preferences-saved` at `src/Preferences.cpp:4733` and unconditionally
  calls `write` at `src/Preferences.cpp:4768` before attempting to save
  the theme library. Failure there
  returns with the dialog open. Cancel restores controls but does not
  reverse those persisted options. Only the final write is checked. With
  one tracked theme temporarily unavailable, changing copy verification,
  applying, acknowledging the save error and cancelling produced
  `failed-apply-cancel verify=0 on-disk=1` on a fresh read of `xferc`.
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
- **Location**: `src/Preferences.cpp:1733-1826,2231,4367-4383,4415-4440`;
  `src/Preferences.h:284`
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

### S9-018 - Escape or window close leaves a theme deletion pending for a later Apply

- **Severity**: Critical
- **Category**: Conflict
- **Location**: `src/Preferences.h:360-361`;
  `src/Preferences.cpp:907-909,3014,4985-4992,5218-5235,5419`;
  `src/DialogBox.h:53-62`; `src/DialogBox.cpp:20-24,167-180,201-213,491-493`
- **Evidence**: The Cancel button targets `PreferencesBox::ID_CANCEL`.
  Escape and window close dispatch **`DialogBox::ID_CANCEL`**, a different
  selector. The inherited nonvirtual handler just hides the dialog,
  bypassing the theme rollback in `PreferencesBox::onCmdCancel`. Reopening
  snapshots the reduced vector. In a complete installation the driver
  selected a synthetic custom theme, clicked Remove, then dispatched Escape:
  `remove-escape on-disk=1`, `remove-reopen row=-1 on-disk=1`.
  Changing just the copy suffix and applying then produced
  `remove-unrelated-apply on-disk=0`. A separate suffix edit reverted
  via the Cancel button but survived both `SEL_CLOSE` and Escape.
- **Impact**: Dismissing Preferences without accepting can cause permanent
  removal of a previously saved theme during a later unrelated save. Even
  the next Cancel now restores the wrong baseline.
- **Suggested fix**: Route the inherited cancel selector to the same
  rollback as the button. Test all three dismissal routes followed by
  reopen and Apply, including explicitly saved editor changes which must
  survive cancellation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable).
  A prior Remove is necessary. Restarting before another Apply would
  reload the still-present file; reopening the cached dialog does not.
- **Related**: S9-001, S9-014; `docs/manual/index.html:675-677`;
  `tests/theme-workflow-regression.cpp:1793,1803` calls the derived handler directly.

### S9-019 - An immediate restart can undo Restore tabs on startup

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:4768,4825,4835,4868,4946-4960`;
  `src/XFileExplorer.cpp:3365-3375,3421,5194-5199`
- **Evidence**: The last unconditional early flush precedes `restore_tabs`.
  If neither the address mode nor DPI changes, the new value may still
  be in memory when Restart dispatches. `saveConfig(true)` rereads
  `restore_tabs` from disk, overwrites the live choice and saves it.
  With a saved 0, the driver enabled restore and toggled smooth scrolling.
  At the restart prompt it exercised the restart flag and `saveConfig(true)`
  without starting another process: `at-restart restore-tabs=1`,
  `after-saveConfig restore-tabs=0`.
- **Impact**: The immediate restart still restores the current session
  because `restarting` is true, masking the wrong choice for the next launch.
- **Suggested fix**: Commit all Preferences changes before requesting
  restart and avoid replacing a just-committed local preference with a
  separate stale read.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-010, S9-016; `src/XFileExplorer.cpp:4066-4073`.

### S9-020 - A cached dialog can overwrite newly synchronized preferences

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:1368,1428,4706,4714,5218,5252-5266,5291-5294`;
  `src/foxhacks.cpp:83-99,176-208,780`; `src/XFileExplorer.cpp:4604-4625,6312-6319`
- **Evidence**: The portable watcher merges changed preferences into
  the live registry. Not all controls reread it when reopening: e.g.
  verification and delete confirmation are initialized in the constructor,
  snapshotted from widgets and always written on Apply. In contrast,
  backup settings are reloaded. With a registry update between opens,
  the driver observed `refreshed registry verify=1 shown=0` followed by
  `reapply verify=0`. The probe exercised the post-merge state directly,
  not a second process.
- **Impact**: Applying unrelated changes in an older window can silently
  undo another window's settings, including whether to verify copies.
- **Suggested fix**: Refresh the edit model from committed state on
  entry, track fields the user actually changed and merge only those.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: History 3.137; S8-001; `src/File.cpp:1183`.

### S9-021 - Reopening after an empty search shows a page with no matching category

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/Preferences.cpp:706-712,751-788,802-808,5225-5226`
- **Evidence**: For no matches, `onFilter` hides all category buttons
  and the pages. `show` reapplies the retained query, then `execute`
  calls `selectCategory` unconditionally, showing the pages and resetting
  the title. Probe: `filter before-close shown=0`, then
  `filter reopened shown=1 query=no-such-setting-here`.
- **Impact**: The reopened dialog has an apparently matching page but
  no visible category button until the filter is edited.
- **Suggested fix**: Let `onFilter` make the final selection decision.
  Skip recursive label collection for empty queries.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/theme-workflow-regression.cpp:1099-1103` clears the
  filter before closing.

### S9-022 - Theme writer can report success for a library file its reader rejects

- **Severity**: High
- **Category**: Broken
- **Location**: `src/Preferences.cpp:182-189,207-219,270,5393-5403`;
  `src/Theme.cpp:247-255,272`; `src/ColorTools.cpp:553-563,647-669`
- **Evidence**: Theme palettes can be saved individually in the draft.
  The decoder permits 32768 bytes **per** palette or gradient. All entries
  are escaped and written on **one** `theme_details` line with no aggregate
  check. The file reader rejects any line longer than 65536 bytes. With
  three generated 900-colour palettes in the editor's entry format the
  driver reported `palette value=25089 encoded=96901 decoded=1`,
  `palette library-save=1`, then `palette fresh-index=-1`. This used the
  library save directly, not a registry round trip.
- **Impact**: A successful library save or export can produce an unusable
  theme. Overwriting a tracked file replaces the last readable version.
  The data is still in the file, but recovery requires manual intervention.
- **Suggested fix**: Share validation of the serialized representation
  across save/export/load. Reject unrepresentable drafts before replacing
  any file or support a compatible bounded multiline representation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable).
  Large palettes are reachable from the UI (`src/ColorTools.cpp:669,783-785`).
  Export and import use the same mismatched formats
  (`src/Preferences.cpp:2793,2879`). The content is recoverable manually.
- **Related**: S9-003; S10 palette and gradient editing; history 3.82.

### S9-023 - An unavailable translation or failed language save looks like a user choice

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:3235-3273,4603-4610`;
  `src/xfeutils.cpp:1531-1572`
- **Evidence**: If the saved language is absent from the discovered
  catalogues, `current` remains 0 (System default), while `oldlanguage`
  retains the saved code. Apply sees a difference and asks
  `xf_writelanguage` to unlink the language file, even without a user
  selection. That void helper checks neither deletion nor write/close
  success; Preferences logs the change and advances `oldlanguage` regardless.
- **Impact**: Temporarily missing translations can clear a preference on
  an unrelated save. A failed save can prompt a restart for a change
  that never reached disk.
- **Suggested fix**: Represent the unavailable saved code explicitly,
  persist only intentional changes and report failure before updating
  the snapshot or requesting restart.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/xfeutils.cpp:1601`.

### S9-024 - Obsolete selectors, data targets and test access obscure the live controls

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/Preferences.h:93-94,120,230-235,244,412`;
  `src/Preferences.cpp:1249,1456,1704,5026-5027,5269,5725-5755`
- **Evidence**: Baseline-wide symbol searches find `ID_SHOW_PATHLINK`,
  `associationapply`, `associationreset` and `ProgramSettingsSmokeTest`
  only in this header. `old_script_action` is assigned but not read;
  rollback uses `script_action_prev`. `startdirtarget` and `newtabdirtarget`
  are connected but never targeted: the radio buttons use the dialog's
  command and update handlers instead. The other regression friends have
  real callers in `tests/`.
- **Impact**: Several misleading apparent rollback and dispatch paths
  remain next to controls that really do rely on `FXDataTarget`.
- **Suggested fix**: Remove just the unreferenced declarations, assignments
  and connections; retain the command handlers and live regression friends.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-011, S9-012, S9-014.

### S9-025 - The two sidebar shortcuts are edited under keys the sidebar never reads

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:4043-4049,4284-4285`;
  `src/KeyBindings.cpp:235-241`; `src/DirPanel.cpp:1406-1438`
- **Evidence**: Show places and Show tree use `dirpanel_places` and
  `dirpanel_tree` in the editor and Restore. The two-tab sidebar registers
  `dirpanel_first_tab` and `dirpanel_second_tab` instead. Whole-baseline
  searches found no translation between these settings. The matching
  fallbacks `Ctrl-F9` and `Ctrl-F10` hide the difference.
- **Impact**: Editing or disabling either shortcut has no effect after
  restart. Restore does not reset an override of the keys actually read.
- **Suggested fix**: Use one pair of keys, migrate existing overrides with
  defined precedence, and check the tab accelerators after reopening.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-034; `src/DirPanel.cpp:1413-1420` identifies the tab order.

### S9-026 - Swordfish Write does not read the shortcuts saved for it

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/KeyBindings.cpp:113-125,228-251`; `src/main.cpp:388`;
  `src/foxhacks.cpp:904-909,928-938,989`; `src/XFileWrite.cpp:232-234,269-279,314-341`;
  `src/WriteWindow.cpp:809-825,864-874`; `src/xfedefs.h:289,299`
- **Evidence**: Accept writes all three groups to the file manager's
  `xfe` registry (`xferc`). Write uses `getApp()->reg()` with app name
  `xfw` (`swordfishrc` defaults followed by `xfwrc`). Its other registry
  uses `XFEAPPNAME`, here `"swordfish"`, and does not copy key bindings.
  After assigning F13 to Save on the Write tab and accepting, fresh
  registries using the two real app names gave `save disk xfe=F13 xfw=Ctrl-S`.
- **Impact**: Restarting as prompted cannot apply that edit in Write.
  The same split affects global shortcuts and the Restore button.
- **Suggested fix**: Define a common binding source for both programs,
  with explicit override/migration rules. Read it in Write before creating
  menus. Keep unrelated per-application settings separate.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-027, S9-035; S12 should check the other `reg_xfe` reads.

### S9-027 - The conflict checker treats file-manager Undo and Redo as Write-only

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:3929-3931,4176-4200`;
  `src/KeyBindings.cpp:120-122,914-958,1026-1070`;
  `src/XFileExplorer.cpp:2063-2067,2144-2154`
- **Evidence**: Undo and Redo appear only in the Write dictionary. The
  main window actually reads those same keys for **file operations**.
  Swordfish-specific edits check only Global and Swordfish. The editor
  accepted `edited refresh=Ctrl-Z result=1` while file Undo still had
  Ctrl-Z. Both end up in the same accelerator table. Conversely the
  defaults themselves give both Global `new_file` and Write `new` Ctrl-N,
  a pairing the editor's global-vs-Write rule prohibits recreating.
- **Impact**: An edit described as Write-only changes the file manager;
  two distinct actions can claim one shortcut, or a legitimate pairing
  in distinct windows can be refused.
- **Suggested fix**: Describe bindings by the windows in which they are
  registered. Put Undo/Redo in the shared model if intended to be shared;
  detect conflicts where those contexts actually overlap.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-026, S9-030; history 3.149; `src/FileDialog.cpp:329-331`.

### S9-028 - A cached key editor can silently reverse Restore default key bindings

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:3908-3915,4177-4188,4223-4228,4321-4339`;
  `src/KeyBindings.cpp:160-205,224-251,1095-1121`
- **Evidence**: Preferences allocates dictionaries only once and uses
  `insert` each opening, which does not replace existing entries. Restore
  updates the registry but not the dictionaries. With Save set to F13,
  restoring defaults and postponing restart produced
  `restore registry=Ctrl-S row=F13`. Accepting a change to another
  shortcut rewrote every entry, including `save=F13`.
- **Impact**: The next edit can undo the whole reset, or overwrite changes
  made elsewhere since the first opening.
- **Suggested fix**: Rebuild a fresh dictionary from the registry each
  opening, snapshot that state and write only changed bindings.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-020, S9-029.

### S9-029 - Escape or Close bypasses the key editor's rollback

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/KeyBindings.h:30-31`; `src/KeyBindings.cpp:29-30,224-254,269-297,854-856,1095-1121`;
  `src/DialogBox.cpp:179,201-213,491-493`
- **Evidence**: Only the derived Cancel selector restores the dictionary
  snapshots and clears `changed`. Escape and window close instead target
  the inherited Cancel selector. The reused editor then snapshots the
  discarded values. After changing Open to F14 and pressing Escape:
  `escaped registry=Ctrl-O row=F14`. Reopen and Accept without another
  edit: `later accept open=F14 save=F13`. The actual Cancel button after
  a trial change to Refresh gave `cancelled refresh=Ctrl-R`.
- **Impact**: An apparently cancelled shortcut can become permanent.
- **Suggested fix**: Handle both selectors via one rollback path and
  initialize each edit session from committed values with `changed=false`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-018, S9-028. This is the outer editor, not its
  single-keystroke capture dialog.

### S9-030 - Comparing binding labels accepts duplicate keys and rejects unchanged ones

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/KeyBindings.cpp:781-846,913-958,1025-1070`;
  `src/xfeutils.cpp:270-309,368-370,675-677`;
  `src/Preferences.cpp:3913-3923,4160-4162`
- **Evidence**: All conflict loops use string equality including the row
  being edited. Accepting Go up unchanged produced `conflict go_up`.
  Pressing Backspace for Compare produced `edited compare=Back result=1`
  despite Go up being `Backspace`. The actual parser yielded
  `Back==Backspace 1`. Modifier order is also significant to the string
  comparison but not the parser (`swordfishrc.in:41,107`).
- **Impact**: A single physical shortcut can be assigned twice in the
  same window. Merely accepting the current label reports a conflict.
- **Suggested fix**: Compare parsed nonzero hotkeys, excluding the current
  action. Treat an unchanged result as a no-op.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-027; `src/XFileExplorer.cpp:1766-1770,2477-2479`.

### S9-031 - Both key-binding save paths prompt for restart without checking persistence

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/KeyBindings.cpp:250-263`; `src/Preferences.cpp:4332-4342`;
  `src/foxhacks.cpp:979-985,1006-1029`
- **Evidence**: Accept and Restore both discard the boolean result of
  `reg().write()` and proceed to the same restart question. Accept also
  clears `changed` and closes. Failures include a non-directory settings
  location and a failed rename. In contrast, the theme editor checks the
  result and restores the prior keys (`src/Preferences.cpp:2484-2499`).
- **Impact**: A failed save can appear complete and the user can be
  prompted to restart into the old bindings. A later flush may retry it.
- **Suggested fix**: Share a checked commit path, restore the registry
  snapshot on failure, preserve the draft and offer restart only on success.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-016, S8-002.

### S9-032 - Nine list rebuilds duplicate sorting but edits leave the sort out of date

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/KeyBindings.cpp:160-205,361-555,559-735,850-856,962-968,1074-1080`;
  `src/IconList.cpp:2784-2798`
- **Evidence**: Each of three columns in each of three lists has a
  separate clear/format/append/sort loop. The three edit handlers change
  the row text and dictionary without sorting. After sorting the Write
  tab in ascending shortcut order and assigning F13, the next row was
  still `after F13 next=Ctrl-Shift-U`.
- **Impact**: The sort arrow can be wrong until the next rebuild. The
  three copies of the conflict and edit flow also need parallel changes.
- **Suggested fix**: Sort existing rows on a header change, share one
  formatter and one edit handler parameterized by scope. Re-sort on a
  key edit if needed, keeping selection by registry key.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-030; S0 `docs/audit/tools/gcc-warnings-extra.txt:320-338`.

### S9-033 - No owner releases the three live binding dictionaries

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Preferences.h:348-351`; `src/Preferences.cpp:811-819,3908-3911,4026-4029,4177-4180,4223-4228`;
  `src/KeyBindings.cpp:59-62,150-152,209-217`
- **Evidence**: Preferences allocates three `FXStringDict` objects and
  passes raw pointers to the child. That destructor deletes only its
  three `_prev` dictionaries; the Preferences destructor releases icons
  and timers only. Whole-tree reference checks find no other release.
  These dictionaries are not FOX child widgets.
- **Impact**: Bounded retention of three dictionaries per Preferences
  instance that opened the editor, not a new leak on every opening.
- **Suggested fix**: Give the edit session value-owned dictionaries and
  limit the child dialog's lifetime to that session.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-028.

### S9-034 - Old shortcut defaults are still shipped and migrated on every launch

- **Severity**: Medium
- **Category**: Stale
- **Location**: `swordfishrc.in:51,57,72,79`; `src/XFileExplorer.cpp:909-926`;
  `src/Preferences.cpp:3957-3959,3973-3975,4096-4098,4112-4114,4136-4138`
- **Evidence**: The template retains Ctrl-Z and Ctrl-Y for Deselect All
  and Synchronize Panels. The constructor intentionally remaps these to
  Ctrl-Shift-A/Y before building menus. But this is not a one-time
  migration: even a **new** explicit choice of e.g. Ctrl-F1 for One
  panel is rewritten to Alt-Shift-1 on the next launch. Tree-wide searches
  also find `full_file_list` and `clear_location` only in the template;
  actual readers use `detailed_file_list` and `clear_address`.
- **Impact**: An accepted binding can revert on the very restart requested
  by the editor. The supplied customization examples include unused keys.
- **Suggested fix**: Update the template and perform the old-default
  migration once per existing profile, without rewriting later choices.
  Derive Restore and editor defaults from the same action definitions.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: History 3.149-3.150; `tests/custom-actions-ui-regression.cpp:3241-3245,3704-3708`
  exercises old values but not a later deliberate reassignment.

### S9-035 - Write registers the Cut and Paste accelerators against Copy

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:3937-3947`; `src/WriteWindow.cpp:880-896`;
  `src/foxhacks.cpp:4047-4058`; `src/xfedefs.h:407`
- **Evidence**: The menu constructor registers the shortcut from its
  tab-separated label. The subsequent explicit `addAccel` for each of
  Cut and Paste uses `mc`, still the Copy item, instead of `cutmc` and
  `pastemc`. In an isolated FOX menu following those registrations,
  `targetOfAccel` for Ctrl-X gave `Write pattern initial-cut=1` and then
  `Write pattern registration-copy=1`.
- **Impact**: The window accelerator route can dispatch Copy instead of
  Cut or Paste. This does not mean every keystroke follows that route:
  focused text widgets may handle standard keys themselves.
- **Suggested fix**: Register each command once with its own target and
  the common parser. Test a nonstandard binding as well as the defaults.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-026, S12 `WriteWindow`; the check isolated the menu
  registration sequence, not the entire Write application.

### S9-036 - A modifier press or an unrepresentable key can disable a shortcut

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/KeyBindingsDialog.cpp:44-49,60-81`, `src/KeyBindingsDialog.h:22-25`;
  `src/KeyBindings.cpp:775-783,907-915,1019-1027`;
  `src/xfeutils.cpp:394-398,722-734`
- **Evidence**: The label doubles as the model. An unsupported key returns
  an empty string, overwriting the old label; only the literal `Space` is
  documented as disabling a binding. Pressing just Control then Return
  gave `capture new_window=[]` and `edited new_window= result=1`.
  Reopening the disabled action and accepting its layout placeholder
  returned a single space. Separately, `edited view=Shift-# result=1`
  parsed as `Shift-# keysym=0` because `#` begins a hex key code.
- **Impact**: An incomplete combination can clear a working binding;
  some apparently valid combinations cannot fire.
- **Suggested fix**: Keep a validated hotkey separate from the label,
  ignore modifier-only events, require a round-trippable key code before
  accepting and reserve a distinct action for disabling.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-030; S8-010 is a separate Caps Lock issue.

### S9-037 - The key capture dialog retains a redundant override and unused declaration

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/KeyBindingsDialog.h:6,19`; `src/KeyBindingsDialog.cpp:53-56,83`
- **Evidence**: `create()` only calls `DialogBox::create()`. Every case
  including `default` returns from `onCmdKeyPress` before its final
  `return 0`. A whole-baseline search for `XComApp` found only six
  forward declarations, no definition or use.
- **Impact**: Unnecessary code suggests special construction or a second
  key handling path where there is none.
- **Suggested fix**: Inherit `create`, drop the unused declaration and
  the unreachable return.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 `docs/audit/tools/cppcheck-filtered.txt:74`; S11 for
  the other header declarations.

### S9-038 - A successful registry save truncates the active theme and shared palettes

- **Severity**: Critical
- **Category**: Broken
- **Location**: `src/Preferences.cpp:2484-2499,4855-4861`;
  `src/Theme.cpp:247-255,272,358-359,373`; `src/ColorTools.cpp:553-580,610-612,645-650,687-707`;
  `src/foxhacks.cpp:928-938,1006-1021,1041,1064,1112-1128`
- **Evidence**: All active properties go into one `theme_details` entry;
  all colours of each shared palette go into one `N.colors` entry. The
  registry writes `enquote` output via a 2000-byte line array without
  checking round-trip completeness. With 90 named colours added and
  saved via the shared picker, a fresh registry produced
  `shared orig=2419 reload=1991 decode=0`. The **physical** value after
  `0.colors=` was only 1994 bytes. Putting the same palette in a theme
  and using `writeActive` produced a 1994-byte value on disk and
  `active save=1 load=1 encoded=3185 read=1986 decoded=1 palette-original=2419 palette-read=1494`.
  FOX printed `expected '=' to follow key.` but returned success.
- **Impact**: The end of the shared palette is already missing from the
  saved file; without an export there need not be another copy. Reload
  can reject it or accept incomplete active properties. A separate named
  library theme may still be intact; this is not the library line limit.
- **Suggested fix**: Provide a lossless representation compatible with
  both the writer and reader (e.g. versioned, bounded chunks), and reject
  a save before replacement if a complete round trip cannot be guaranteed.
  Test colour values, names and count after restart, not just save status.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (rubber-duck; model identifier unavailable).
  The reviewer also checked the installed FOX 1.6.57 write and read
  limits. The writer loses bytes before the next read; the shared
  palette's only saved copy can be affected.
- **Related**: S9-022, S10; `tests/theme-workflow-regression.cpp:1873-1891`
  saves a single colour and checks shared count/name.

### S9-039 - Retention can immediately delete the backup just reported as created

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ProfileBackup.cpp:279-287,348-365,391-403,497-511`;
  `src/ProfileBackup.h:14-18`; `src/Preferences.cpp:2295-2301`
- **Evidence**: Backup names use local time to the second and the first
  unused suffix. Retention sorts the **names** in reverse byte order.
  With keep=1 the second save gets `(2)` and removes the plain name.
  A third save in that second reuses the plain name, sorts behind `(2)`
  and removes itself. With three different settings versions the driver
  printed `sequence=2 create=1 present=1 same-second=1 retained-version=2`,
  then `sequence=3 create=1 present=0 same-second=1 retained-version=2`.
  `(10)` also sorts behind `(9)`; a clock rollback can reverse whole dates.
- **Impact**: The API returns success with a nonexistent destination and
  Preferences selects an older copy as though it were the new backup.
- **Suggested fix**: Keep a reliable creation order independent of display
  names, never prune the just-published copy, and select the result by
  its exact name. Exercise reuse after an earlier prune.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier
  unavailable). The UI disables the command during a backup, making
  three copies in one second unusual (`src/Preferences.cpp:2272-2276`).
  The live profile is unaffected. Creating the pre-restore safety copy
  skips pruning for that operation only (`src/Preferences.cpp:2331-2334`).
- **Related**: `tests/portable-profile-guard-regression.cpp:677-680` stops
  after three saves at keep=2, before reusing a pruned name.

### S9-040 - Retention deletes backups that this installation refuses to restore

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ProfileBackup.cpp:308-326,348-352,402,497-511,526-540`
- **Evidence**: Listing treats **any** nonempty marker as a backup. Prune
  uses that same list, whereas restore requires the current profile kind.
  With two old synthetic snapshots marked `portable` and `unknown` in an
  installed backup directory, `incompatible-list=2`. After an installed
  keep=1 backup: `cleanup unmarked=1 partial-notes=0 portable=0 unknown=0`.
  Both older settings copies had been removed.
- **Impact**: A copied backup from another installation, or one with an
  unrecognized format, can be deleted automatically despite being unusable
  for recovery in this installation. It can also displace a usable copy.
- **Suggested fix**: Restrict automatic pruning to positively identified
  snapshots of the active profile kind. Preserve unknown and foreign
  copies; show their status separately if they are listed.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from Critical (rubber-duck; model identifier
  unavailable). This needs a foreign copy in the app-managed folder.
  It is listed and counted against the documented limit, but the count
  overstates how many recovery points this installation can use.
- **Related**: S9-041; `tests/portable-profile-guard-regression.cpp:701-704`
  checks the restore rejection, not later pruning.

### S9-041 - Stale-work cleanup removes unrelated entries on a name prefix alone

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ProfileBackup.cpp:28-30,83-116,290-305,359-366,410-413`
- **Evidence**: Before creating a backup, `removeStalePartials` accepts
  every `.partial-` prefix. It does not check where `strtol` stopped or
  whether this is an app-created workspace. A nonnumeric suffix yields
  zero, classified as stale. The probe's unmarked `.partial-notes/text`
  disappeared while `unmarked/text` survived. This runs **before** the
  new backup succeeds, independently of retention. Restore also removes
  any existing `.restore-<current PID>` before staging.
- **Impact**: Even a backup with unlimited retention can recursively
  delete unrelated notes or work in progress. PID reuse can also affect
  the remains of an earlier restore.
- **Suggested fix**: Identify owned workspaces explicitly and check the
  entire expected name and state. Use unique staging directories; preserve
  ambiguous entries and any unrecovered old tree for manual resolution.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from Critical (rubber-duck; model identifier
  unavailable). The deletion is real but requires unrelated content
  with a hidden internal prefix in a fixed app-managed backup folder
  (`src/ProfileBackup.cpp:490-495`). Interrupted restore recovery is
  addressed separately in S9-045.
- **Related**: S9-040, S9-045; `tests/portable-profile-guard-regression.cpp:667-681`.

### S9-042 - A missing or incompletely read source can be published and restored as a complete backup

- **Severity**: High
- **Category**: Broken
- **Location**: `src/ProfileBackup.cpp:165-172,187-204,229-246,265-276,382-403,420-465,526-551`
- **Evidence**: A missing root is a successful empty `entries` result;
  a disappearing entry is success in `copyTree`. Both directory reads
  also treat a `readdir` error as end of input. A missing staged top-level
  member can fail a later restore rename, but omitted names and missing
  nested members have no such check. With an existing good backup and a
  temporarily absent configuration folder, the probe got
  `missing-root create=1 old=0 marker=1 has-settings=0` at keep=1.
  With the live folder returned, making a safety copy and restoring the
  empty snapshot gave `marker-only restore=1 live-settings=0 safety-settings=1`.
- **Impact**: An empty snapshot can displace the last real one. Restore
  can clear a populated profile and report success. In the second check
  the separate safety copy was recoverable; it was not a validation step.
- **Suggested fix**: Fail closed on a missing expected root, incomplete
  enumeration or missing members. Verify a complete snapshot before
  publishing/pruning and before displacing live entries. Distinguish
  intentional first-run emptiness from a missing or interrupted source.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from Critical (rubber-duck; model identifier
  unavailable). The demonstrated loss of the last good copy required
  keep=1, not the default five. A successful flush of a modified registry
  can recreate a missing directory (`src/foxhacks.cpp:956-977`), and the
  restore check retained its safety copy. The reported file operation
  still gave a wrong result.
- **Related**: S9-039; `src/foxhacks.cpp:351-360,385-391` checks enumeration
  errors; `src/Preferences.cpp:2331-2334` makes the safety copy.

### S9-043 - Applying housekeeping exclusions inside installed scripts can lose files on restore

- **Severity**: High
- **Category**: Broken
- **Location**: `src/ProfileBackup.cpp:46-63,188-194,238-245,431-465`;
  `src/xfeutils.cpp:1508-1517`; `src/xfedefs.h:263`; `src/Preferences.cpp:2332-2333`
- **Evidence**: The installed scripts folder is
  `$XDG_CONFIG_HOME/swordfish/scripts` (normally `~/.config/swordfish/scripts`).
  `skipped` ignores its relative-path parameter. Top-level housekeeping
  rules such as **any** `xferc_` prefix apply even to ordinary nested
  files. Restore moves the whole live scripts directory aside and deletes
  it after placing the saved version. Using two inert files and a real
  before-restore copy: `installed scripts live=1 safety-regular=1 safety-prefixed=0`;
  after restoring the first backup: `installed after-restore regular=old prefixed=0`.
- **Impact**: The ordinary script's new version was in the safety copy.
  The file named `scripts/xferc_report` was missing from both backups
  and the restored folder, with no warning. Portable scripts live elsewhere.
- **Suggested fix**: Limit housekeeping exclusions to actual top-level
  working files, including a numeric suffix check where applicable.
  Either preserve installed scripts outside the replacement set or
  explicitly document and test complete backup and restore of that subtree.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from Critical (rubber-duck; model identifier
  unavailable). The loss is permanent and silent, but needs an installed
  file whose name collides with a housekeeping rule. The manual's exclusion
  of other user data does not describe what happens to installed scripts.
- **Related**: `src/foxhacks.cpp:362-365`; `docs/manual/index.html:669-670,753`.

### S9-044 - The backup list opens every marker synchronously while Preferences is opening

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/ProfileBackup.cpp:308-321,497-511,528-529`;
  `src/Preferences.cpp:1593,2243-2255,5264`
- **Evidence**: `backupKind` does an ordinary blocking open and read of
  `.swordfish-backup` without requiring a regular file. Preferences calls
  `list` in its constructor and again on each execution even for another
  category. With a FIFO marker and a writer delayed by 700 ms, the
  constructor returned only after the writer: `marker constructor-ms=710 rows=1`.
- **Impact**: With no writer this can block the GUI indefinitely. Even
  ordinary large or slow backup collections are scanned twice on first
  entry. A failed directory open looks exactly like an empty list.
- **Suggested fix**: Open and verify regular markers without waiting on
  special files. Report enumeration failures and defer listing until
  needed, with one refresh on entry to Backup.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier
  unavailable). Unlike a user-supplied theme, the marker is normally a
  regular file created by the app in its own folder. An externally
  introduced special marker is required (`src/ProfileBackup.cpp:62,224-225,385`).
- **Related**: S9-006; `src/XFileExplorer.cpp:6302-6319`.

### S9-045 - Restore does not check whether rollback put the old settings back

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/ProfileBackup.cpp:408-417,431-465`; `src/Preferences.cpp:2335-2344`
- **Evidence**: Forward renames are checked. If one fails, both rollback
  loops ignore **every** rename result, remove `new` without checking,
  and return just the original error. The old directory can still hold
  live entries. A retry in the same process starts by removing that same
  staging tree. Partial staging setup can also return without cleanup.
  Static failure-path check; no second filesystem failure was forced.
- **Impact**: A failed restore can leave a mixed or incomplete live
  profile without identifying what still needs recovery or where it is.
  The separate pre-restore backup reduces but does not remove this risk.
- **Suggested fix**: Check each reversal, keep any incomplete recovery
  tree under a unique name, and report both errors and recovery paths.
  Do not resume ordinary saves against a partially restored profile.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier
  unavailable). Incomplete rollback requires a second failure after
  the forward failure. The UI makes and names a separate safety copy
  before starting replacement.
- **Related**: S9-041, S9-042.

### S9-046 - A failed manual backup can display "Backup created."

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ProfileBackup.h:23-30`; `src/ProfileBackup.cpp:329-340,473-483,560-592`;
  `src/Preferences.cpp:2262-2308`; `src/XFileExplorer.cpp:4137-4140,4217-4229`
- **Evidence**: The worker clears `backupRunning` when it sets one shared
  `completed` flag. A new claim can erase that unread result. The 500 ms
  startup and 300 ms Preferences timers both consume the same one-shot
  `finished` result. If it is absent and `busy` is false, Preferences
  assumes success. With a regular file where the backup directory should
  be, the driver started a worker, then a manual backup after it was idle,
  and delivered the main-window check before the Preferences check:
  `failed-worker status=Backup created. list=0`. Even without a second
  consumer, completion can occur between the two separately locked queries.
- **Impact**: The user can be told they have a recovery copy when none
  was made. The error may only reach the log or be lost entirely.
- **Suggested fix**: Associate results with a request and one owner.
  Query running/completed/error atomically, never infer success from
  idleness, and do not overwrite an uncollected result.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier
  unavailable). This needs failure plus a particular timer ordering
  or a narrow interval between queries. The refreshed list lacks the
  new entry and a result consumed by the main window is logged.
- **Related**: S9-047, S9-053.

### S9-047 - Manual and pre-restore backups can miss current settings

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Preferences.cpp:2258-2268,2317-2334`;
  `src/ProfileBackup.cpp:265-276,371-380`; `src/foxhacks.cpp:1002-1029`
- **Evidence**: Back Up Now ignores failure of the registry flush.
  Restore skips it entirely (`getApp()->flush()` flushes the display,
  not `xferc`). Both copy files on disk. The driver made the temporary
  registry destination unavailable while leaving the old file readable:
  `flush-failure pending=1 live=1 saved=0 status=Backup created.` For a
  dirty registry, the same sequence as Restore gave
  `pre-restore dirty=1 live=1 safety=0`. The test used `verify_copy` as
  a marker; real unflushed writes include the tree icon size and toolbar
  zoom (`src/DirPanel.cpp:5688-5694`, `src/XFileExplorer.cpp:506-512`).
- **Impact**: A successful copy may contain older settings. Changes
  already applied in memory but absent from the safety copy are lost
  when Swordfish restarts after restore. These are not Preferences drafts.
- **Suggested fix**: Commit already-applied registry changes and check
  the result before either copy, without accepting Preferences drafts.
  On failure, report it and do not prune or replace the live profile.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from High (rubber-duck; model identifier
  unavailable). The routine unflushed examples concern appearance;
  `verify_copy` normally goes through Apply. Bookmark and tab-group
  changes normally flush immediately (`src/Places.cpp:1833`,
  `src/XFileExplorer.cpp:7796,7941,7962`). The manual-copy check forced
  a failed flush; it does not show loss of normally saved bookmarks.
- **Related**: S9-016, S9-046; `docs/manual/index.html:669-670`.

### S9-048 - Back Up Now permanently prunes to an unapplied retention count

- **Severity**: High
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:1570-1585,2262,4708-4709,5262-5264`;
  `src/ProfileBackup.cpp:348-352,402,471-476,594-597`
- **Evidence**: The manual command passes the live spinner, not the
  committed `keepCount`, to the worker. Starting with two earlier
  snapshots and a stored limit of five, the driver changed the spinner
  to one, used Back Up Now, then cancelled without applying:
  `draft before count=2 keep=5`, `draft after cancel count=1 keep=5`.
  The one remaining snapshot was the newly created one.
- **Impact**: The explicit backup action also deletes both existing
  recovery points without confirming a retention change. Cancel leaves
  the preference at five but cannot undo those deletions.
- **Suggested fix**: Prune with the committed count. If the current
  spinner is meant to apply immediately, explicitly confirm the count
  reduction and pending removals before performing them.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from Critical (rubber-duck; model identifier
  unavailable). Pruning is irreversible but follows a visible count
  reduction and an explicit Back Up Now. The live profile and new copy
  survived this check; the defect is applying a draft limit to old copies.
- **Related**: S9-039; `docs/manual/index.html:669,674-675`.

### S9-049 - A failed safety copy can be named as a saved recovery point

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ProfileBackup.cpp:71-80,355-371,396-403,514-524`;
  `src/Preferences.cpp:2331-2344`
- **Evidence**: `createClaimed` fills the output name before creating
  its working directory and leaves it set on failure. The restore
  error handler appends "Your settings from before the restore are saved
  as backup" if the name is nonempty. With a regular file at the Backup
  location, `makeFolders` accepts `EEXIST`, then creation fails:
  `safety create=0 has-name=1 saved=0 error=1`.
- **Impact**: Replacement is correctly skipped, but the error can point
  the user to a nonexistent backup precisely when recovery is in question.
- **Suggested fix**: Publish the name only on successful completion,
  track safety-copy success separately and verify existing directories.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-046, S9-047.

### S9-050 - The window left open after a failed restart has inconsistent save behavior

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/XFileExplorer.cpp:582-588,4233-4242`;
  `src/Preferences.cpp:2348-2357,4603-4610,4960-4976`;
  `src/foxhacks.cpp:838-843,952-953`; `src/xfeutils.cpp:1556-1572`
- **Evidence**: Restore intentionally blocks stale registry writes before
  restarting. On failure the user is warned that changes are no longer
  saved, but Preferences is still usable, `write()` reports true without
  writing, and direct file saves such as language bypass the block.
  With no launch arguments in the fixture, after a real restore:
  `restart launched=0 reason=The application launch command is unavailable.`
  Applying a language and verification change then produced
  `after blocked apply live=1 disk=0 language=en`.
- **Impact**: The stale dialog appears to accept settings it cannot save,
  yet can change part of the just-restored configuration on disk.
- **Suggested fix**: Preserve the protection against exit-time saves,
  but close or disable stale editing surfaces and offer restart retry
  or exit without saving instead of permitting partial commits.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-023; `tests/portable-profile-guard-regression.cpp:659-662`
  explicitly expects the blocked write to leave the restored file alone.

### S9-051 - The settings lock does not cover a coherent snapshot or the restore swap

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ProfileBackup.cpp:249-276,329-346,407-465,526-557`;
  `src/foxhacks.cpp:211-243,845-848,991-999`
- **Evidence**: The mutex is process-local. A portable copy enumerates
  before locking and then acquires and releases a shared lock once for
  each top-level entry. Installed mode proceeds with no such lock.
  Restore moves live entries and then places saved entries with no
  settings-file lock at all. A peer can therefore observe the absence
  of `xferc` or save between phases. Static interleaving, not a claim of
  corruption in the documented single-window restore procedure.
- **Impact**: Concurrent saves can produce a mixed snapshot. The warning
  to close other windows reduces restore exposure but does not coordinate
  the automatic backups made at startup in separate windows.
- **Suggested fix**: Serialize publication/pruning per profile and use
  the same writer coordination for replacement. Capture a consistent
  source generation or detect changes and retry without committing it.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S8-001; `docs/manual/index.html:243,670`; history 3.137.

### S9-052 - Metadata and cleanup failures disappear from the backup result

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ProfileBackup.cpp:83-115,150-162,200-204,304-305,348-352,390-402,463-465`
- **Evidence**: Output close errors are checked, but `fchmod`, `futimens`,
  directory `chmod` and `utimensat` results are not. Stale cleanup, prune
  and final removal of the old settings tree discard `removeTree` failures.
  Its opening `lstat` can return false without setting the error text.
- **Impact**: A backup may lose executable mode or timestamps, exceed
  retention, or leave an entire hidden old tree behind with no indication.
- **Suggested fix**: Check required metadata, report unsupported optional
  attributes distinctly, and surface cleanup failures with their paths
  separately from the success or failure of the main copy.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-043, S9-045.

### S9-053 - Background backup start and shutdown have no complete lifecycle

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/ProfileBackup.cpp:468-487,560-585`; `src/ProfileBackup.h:23-30`;
  `src/Preferences.cpp:811-814,2262-2266`; `src/XFileExplorer.cpp:4134-4140,4585-4600,5194-5221`
- **Evidence**: The same false result means busy or thread-start failure.
  Startup silently skips either, while Preferences always reports busy.
  Only a later start or result collection joins the worker. Neither quit
  nor ordinary restart waits for backup completion. Whole-tree callers
  provide no shutdown operation; the worker object is retained for reuse.
- **Impact**: A quick exit can interrupt an accepted backup with no
  completion indication. Partial cleanup on a later run is not completion
  of the requested copy. This is not a per-run object leak claim.
- **Suggested fix**: Distinguish busy from start failure and provide a
  shutdown phase to finish or explicitly cancel and clean up pending work.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-041, S9-046.

### S9-054 - Equal installed XDG homes put the backup destination inside its own input

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/main.cpp:410-419`; `src/ProfileBackup.cpp:48-51,174-200,238-244,265-275,355-376,490-495`
- **Evidence**: With the same installed configuration and data home,
  the input is `swordfish` and the destination is `swordfish/Backup`.
  The partial directory is created before enumeration. Nothing excludes
  `Backup` or the partial from recursive copying, so the walker includes
  its own new output. Code trace only; no recursive copy was run.
- **Impact**: This layout cannot produce a bounded settings snapshot;
  copying can continue into earlier copies until a filesystem limit.
- **Suggested fix**: Check for overlapping resolved roots before creating
  any output. Require a disjoint destination or consistently exclude the
  backup tree from both copying and live replacement.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-055; normal portable paths are separate (`portable/AppRun:70-73`).

### S9-055 - The single settings root still carries unused multi-root machinery

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/ProfileBackup.cpp:1,32-51,60,192-194,242,273,372-381,547-555`;
  `src/ProfileBackup.h:6-12`
- **Evidence**: The sole root always has empty `sub`, empty `excluded`
  and `locked="*"`. The alternative target-creation branch, per-name
  lock choice and exclusion search cannot vary. A relative path is built
  on every descent but the only filter ignores it. The file heading
  still says settings and content.
- **Impact**: The apparent choices obscure what is actually copied and
  which level of the tree exclusions apply to.
- **Suggested fix**: Use the single configuration root directly and one
  explicit top-level selection policy. Keep backup location and profile
  kind separate. Drop the redundant PID casts identified in S0.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-043; history 3.143; `docs/audit/tools/gcc-warnings-extra.txt:406-407`.

### S9-056 - Restore performs two complete copies and waits for restart on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/Preferences.cpp:2258-2268,2326-2349`;
  `src/ProfileBackup.cpp:119-162,265-276,407-465,514-557`;
  `src/XFileExplorer.cpp:660-707,4233-4241`
- **Evidence**: Unlike Back Up Now, the Restore command repaints once,
  flushes the display and calls both synchronous APIs before returning
  to FOX. These copy the live tree to the safety backup and the selected
  tree to staging, swap entries and remove the old tree. The same handler
  then waits for replacement-window readiness with a 30-second deadline.
  Static path check; that deadline is not a measured launch delay or a
  bound on the file operations.
- **Impact**: Slow storage or a large installed scripts folder can leave
  the window unresponsive with only a fixed "Restoring..." message.
- **Suggested fix**: Run the two copy phases as one serialized job with
  progress, keep competing edits disabled, and handle launch readiness
  through the event loop. Keep the swap and recovery steps non-cancellable.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-043, S9-045, S9-046, S9-053.

### S9-057 - The font chooser substitutes the first family for both built-in defaults

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:202-232,688-724`;
  `src/xfedefs.h:23-31`; `src/Preferences.cpp:3858-3869,3884-3894`
- **Evidence**: The chooser compares the requested face byte-for-byte
  with the listed names, including their foundry suffixes. On a miss it
  selects row zero and overwrites `selected.face`. FOX successfully
  resolved both requested aliases before the chooser replaced them:
  `requested=Sans resolved=DejaVu Sans [PfEd] descriptor=Sans picked=C059 [UKWN] actual=C059 [UKWN] fixed=0`
  and `requested=Mono resolved=DejaVu Sans Mono [PfEd] descriptor=Mono picked=C059 [UKWN] actual=C059 [UKWN] fixed=0`.
- **Impact**: Simply opening Select and accepting, or changing just size,
  can change the family. The default text font even became proportional.
- **Suggested fix**: Match the resolved family and foundry when there is
  no exact match. Preserve the requested alias until the user chooses a
  different family. Make an unavailable face explicit rather than choosing
  the first row silently.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-061; `src/ThemeEditor.cpp:3743-3756`, `src/WriteWindow.cpp:1622-1636`.

### S9-058 - Reopening an italic font can reset it to regular

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:337-395,543-549,697-700,717-724`
- **Evidence**: The validation treats `ReverseOblique` as an upper bound.
  In FOX 1.6.57 `FXFont.h:188-192` it is **1**, below ReverseItalic (2),
  Straight (5), Italic (8) and Oblique (9). All four are changed to 1
  before the style list is built. If 1 is absent the first style wins.
  Selecting a listed italic face and passing the returned descriptor
  back in gave `family=C059 [UKWN] slant=8 label=italic roundtrip-slant=5 label=regular`.
- **Impact**: A size or weight edit can unintentionally remove italics
  even for an exact installed face with that style available.
- **Suggested fix**: Validate the actual supported enum values, including
  the unspecified case, and only fall back for an unavailable style.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-057, S9-059.

### S9-059 - A valid custom size falls back to six points when the size list is rebuilt

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:403-432,452-463,491-510,526-549,717-721`
- **Evidence**: Scalable faces offer 15 presets starting at 60 decipoints.
  The edit field accepts other values, but any list rebuild with no
  exact preset takes item zero and copies its value into the descriptor.
  The probe got `typed=13.5 shown=13.5 decipoints=135 highlighted=10.0`
  then `roundtrip-size=60 shown=6.0` on reloading the descriptor. Typing
  13.5 again and choosing another style gave `after-style-size=60 shown=6.0`.
- **Impact**: Reopening the chooser or changing an unrelated attribute can
  more than halve a valid font size. Accept then stores the smaller size.
- **Suggested fix**: Preserve a valid size for scalable fonts and insert
  its row or leave the presets unselected. Choose a supported strike
  explicitly for a bitmap-only font.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-060.

### S9-060 - Typed sizes can disagree with both the selected row and the returned size

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:89-94,515-539`; `src/FontDialog.h:20-21,31`
- **Evidence**: Text is parsed as a float, multiplied by ten, truncated
  to unsigned and stored in the descriptor's `FXushort` **before** the
  60-2400 clamp (FOX 1.6.57 `FXFont.h:118-125`, `FXString.h:711`).
  Neither the field nor the list is synchronized. The size command gave
  `typed=14 shown=14 decipoints=140 highlighted=10.0`,
  `typed=12.2 shown=12.2 decipoints=121 highlighted=10.0`,
  `typed=word shown=word decipoints=60 highlighted=10.0` and
  `typed=6566 shown=6566 decipoints=124 highlighted=10.0`.
- **Impact**: Even a valid decimal can lose a tenth of a point. Invalid
  or out-of-range values can produce plausible but unrelated results.
- **Suggested fix**: Validate a complete finite value and range before
  narrowing, round to decipoints, and update the field and list from the
  accepted value. Keep the last valid choice on an input error.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-059; `src/ThemeEditor.cpp:3773-3779` checks typed percentages.

### S9-061 - A filter with no matching fonts still accepts the previous face

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:208-233,245-248,335-340,413-420,585-595,729-732,816-820`;
  `src/DialogBox.cpp:185-196`
- **Evidence**: The queries clear the lists and fields first, but only
  replace the previous descriptor on a match. The handler previews it
  regardless, and the button goes straight to base Accept. Selecting
  Ultra condensed left zero families, styles and sizes on this host.
  In the modal text-font picker, using its Accept target then produced
  `empty families=0 enabled=1 accepted=C059 [UKWN],100,normal,regular,ultracondensed`.
- **Impact**: The picker returns a combination it just found unavailable.
  The preview or next launch can use a substitute without explaining why.
- **Suggested fix**: Represent no match explicitly, clear the stale preview
  and disable Accept until a valid choice exists. Offer to clear filters.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-057; `src/ComboBox.cpp:442-464`.

### S9-062 - All Fonts changes the saved font format and drops attributes

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/FontDialog.cpp:161-164,660-683,714-715`;
  `src/Preferences.cpp:3866-3869,3891-3894`; `src/ThemeEditor.cpp:3753-3755`;
  `src/WriteWindow.cpp:1558-1560,1631-1638`
- **Evidence**: All Fonts puts `FXFont::X11` into the **returned** flags.
  This is the raw font string flag (FOX 1.6.57 `FXFont.h:180`), not
  just a list filter. The normal `getFont()` serialization and parsing
  sequence on a 14-point oblique selection produced
  `serialized=DejaVu Sans Mono [PfEd] size=140->0 slant=9->0`.
  Feeding the descriptor directly back into the picker instead clears
  the flag unconditionally, even on Linux (`flags=256` to `flags=0`).
- **Impact**: A seemingly broader font search can cause size and style
  to disappear when the selection is saved as text.
- **Suggested fix**: Keep enumeration options separate from the selected
  descriptor. Use raw mode only for an actual raw X11 specification and
  check the serialized selection for equivalent size, face and style.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-058, S9-059.

### S9-063 - At high DPI the font list cannot display a whole row

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:53-65,71-94`; `src/Preferences.cpp:2121-2128`
- **Evidence**: The family, weight, style and size matrix fixes its height
  to 160 pixels, including labels and text fields. With the normal 10-point
  Sans font, measured family-list viewport/row heights were 110/21 at
  100 DPI, 46/53 at 300 and 12/70 at 400. At 400 DPI, resizing the dialog
  from 1580x548 to 1560x1050 left `matrix=160 viewport=12 row=70`.
  All three DPI values are inside the offered 60-800 range.
- **Impact**: The outer dialog can scroll and resize but the family list
  still clips every item, making the font controls hard to use precisely
  when larger UI text is needed.
- **Suggested fix**: Size the matrix from its labels, fields and a minimum
  number of measured visible rows. Let the outer scroller handle overflow.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/theme-workflow-regression.cpp:593-594` checks the
  dialog actions, not visible chooser rows.

### S9-064 - Weight and style choices never reach the translation catalogue

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FontDialog.cpp:256-301,347-376`; `po/POTFILES.in:17`; `po/Makevars:11`
- **Evidence**: The switch arms assign unmarked literals. Only `_(wgt)`
  and `_(slt)` are marked, too late for extraction. `xgettext` found
  50 messages in this file but none of the 14 distinct lower-case
  weight/style names. A baseline search of all PO and POT files found
  no matching message IDs either. `Normal` for width is a different key.
- **Impact**: The controls can be translated while choices such as
  "extra light", "regular" and "italic" remain English.
- **Suggested fix**: Mark the literal alternatives with `N_()` and keep
  translation at display time, or translate the literals directly.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/ConnectDialog.cpp:26-31` uses extractable labels.

### S9-065 - Each font dialog opening builds all four lists twice

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/FontDialog.cpp:191-198,210,247,337,416,717-724,847-850`;
  `src/DialogBox.cpp:394-398,520-525`
- **Evidence**: `setFontSelection` queries faces, weights, slants and
  sizes, fills all four lists and creates the preview. `execute` then
  creates the window, and the selector's `create` repeats all four
  queries and rebuilds. Each filter handler also repeats the same
  four-step sequence (`src/FontDialog.cpp:561-571,585-595,608-618,632-646,660-674`).
- **Impact**: Eight synchronous font queries instead of four before
  interaction; more work on machines with large font collections. No
  timing threshold or measured latency is inferred.
- **Suggested fix**: Retain the requested descriptor until first create,
  then use one refresh routine for the lists and preview. Refresh a
  realized selector only when a selection or filter changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/Preferences.cpp:3863-3864,3888-3889`;
  `src/ThemeEditor.cpp:3750-3751`; `src/WriteWindow.cpp:1628-1629`.

### S9-066 - The style text command has no sender or implementation

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/FontDialog.h:7,50,69`; `src/FontDialog.cpp:20,81-86,543-557`
- **Evidence**: The style field is read-only with no target; the list
  sends `ID_STYLE`. Whole-baseline searches for `ID_STYLE_TEXT` and
  `onCmdStyleText` find only the declarations, map entry and handler
  that returns 1. The header forward-declares the class immediately
  before defining it. Comments at `src/FontDialog.cpp:515,525,542,811`
  describe directory navigation or a separator, not these font operations.
- **Impact**: The interface suggests there is another way to set style
  that maintainers need to support or validate.
- **Suggested fix**: Remove the unused selector, handler, map entry,
  redundant declaration and misleading comments. Keep editable size input.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-060.

### S9-067 - The stream interface omits the font selection itself

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/FontDialog.h:29-35,106-110,136-140`;
  `src/FontDialog.cpp:729-780,830-843`
- **Evidence**: `FontSelector` saves and reloads its controls and preview
  font but not `selected`, which is what the getter and list builders
  use. The protected constructor does not initialize this descriptor.
  The dialog streams only the selector after its base. A repository-wide
  check of the types and stream calls found no application or regression
  path serializing these dialogs.
- **Impact**: A stream round trip does not preserve the selection. This
  is an unused interface, not a defect in ordinary registry loading.
- **Suggested fix**: Remove the unused custom stream overrides if not
  supported, or initialize and serialize the descriptor and regenerate
  the controls from that one source of truth.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-065.

### S9-068 - Select reopens the committed font instead of the pending edit

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:949-950,2168-2181,3852-3898,4613-4627,5114-5116,5343-5345`
- **Evidence**: Both editable fields hold pending font descriptions, but
  the two Select commands always initialize the chooser from the registry.
  With a pending 14-point Serif choice and a saved 10-point font, each
  modal chooser opened at 100 decipoints. For the normal font the probe
  returned `picker=C059 [UKWN],100 cancel=DejaVu Serif,140,normal,regular`
  then `picker=C059 [UKWN],100 accept=C059 [UKWN],100,normal,regular`.
  The text-font result was identical. S9-057 explains the family change,
  not the stale size.
- **Impact**: Selecting a font, then reopening Select to refine it before
  Apply, can undo the first choice. Cancel inside the picker keeps it.
- **Suggested fix**: Initialize one shared chooser helper from the target
  field's current validated text. Keep the committed snapshots for
  Preferences Cancel only.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/ThemeEditor.cpp:3743-3756` already uses the current draft.

### S9-069 - A saved theme font can override a later Normal font change on restart

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Preferences.cpp:2484-2486,2511-2513,4613-4619,4855-4861,4940-4954`;
  `src/Theme.cpp:357-364,367-380`; `src/main.cpp:626-633`;
  `src/XFileExplorer.cpp:4128,4266-4273`
- **Evidence**: Activating a theme with `main.font` writes it both to
  `theme_details` and to `SETTINGS/font`. Changing Normal font alone
  writes only the latter. The driver applied 14-point Serif over an
  active 10-point Sans theme and deferred the restart. A fresh process
  loaded the same private registry and set the application font as in
  `main`: `reload registry=DejaVu Serif,140,normal,regular before=DejaVu Serif,140,normal,regular`.
  Creating the real main window then gave
  `after create=DejaVu Sans,100,normal,regular main=DejaVu Sans,100,normal,regular`.
  If a new theme is selected in the same Apply, its later `writeActive`
  can replace the direct setting in that save too.
- **Impact**: The restart prompt and the value shown in Preferences
  promise a change that does not take effect in the main window.
- **Suggested fix**: Define a single active normal font, synchronize
  the active theme property when explicitly editing it and reflect
  theme selection in the field. Do not rewrite the named library theme
  without an explicit theme save.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10; `tests/theme-workflow-regression.cpp:1551-1557,1783-1789`
  verifies theme activation but not a subsequent Normal font change.

### S9-070 - Cancelling Write's font chooser still saves the window configuration

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/WriteWindow.cpp:545,974,1405-1412,1510-1576,1622-1639,1893-1905`
- **Evidence**: Write seeds the chooser from the actual editor and only
  replaces its font after Accept. But `saveConfig()` is outside that
  branch. Even Cancel writes this window's font, geometry, colours,
  wrapping and history to the shared Write registry and ignores the
  write result. Static caller check, not a full Write process test.
- **Impact**: With two Write windows using different fonts, opening and
  cancelling the chooser in the older one can overwrite the preference
  just saved from the newer one before either is closed.
- **Suggested fix**: Return without saving on cancellation. Persist a
  changed font explicitly on acceptance and check the write; leave the
  general window save to its normal lifecycle.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-026; S12 `WriteWindow`. Its `OPTIONS/textfont` is
  distinct from the manager's `SETTINGS/textfont`.
