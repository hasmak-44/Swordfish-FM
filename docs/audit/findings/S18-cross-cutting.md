# S18 - Cross-cutting review

Baseline: `69b03c20` (0.0.5 RC1). References below are to the frozen tree.
This stage looks for work or state shared between components, not another
count of each symptom already reported in S1-S17.

**Result: 12 findings: 4 Medium, 8 Low; no High or Critical findings.**
The first three identify repeated work on the GUI thread; 005 identifies
unnecessary editor startup work. [The S19 handoff](#s19-handoff) separates
shared fixes from earlier defects and records leads that should not be counted.

### S18-001 - An unchanged bookmark sidebar does quadratic name lookups per refresh

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/DirPanel.cpp:755-779,1060-1070`; `src/Places.h:286-329,349-380`.
- **Evidence**: The 250 ms callback builds a signature before testing it for
  equality. For each bookmark row it looks up the path **and** icon by name.
  Each lookup starts at vector element zero. With B distinct names and one
  row per record, this parses `B * (B + 1)` names per pass, even when the
  signature matches. The model already has indexed access to both fields.
  An isolated FOX 1.6.57 fixture compiled the baseline getter bodies, counting
  the two comparisons and using identity path resolution. Both results matched
  the indexed getters on every row:

  ```
  bookmarks=1 name-comparisons=2
  bookmarks=32 name-comparisons=1056
  bookmarks=256 name-comparisons=65792
  bookmarks=1024 name-comparisons=1049600
  ```

- **Impact**: Large bookmark collections cost GUI-thread CPU even with fast
  local disks and no bookmark changes. These are comparison counts, not
  measured UI latency.
- **Suggested fix**: Iterate bookmark records by index when constructing the
  signature and its rows; keep name lookup for callers that only have a name.
  Preserve the displayed order and association after reorder/remove.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; exact operation count checked
  with the isolated getter probe, not a running sidebar.
- **Related**: S6-003 covers the separate filesystem availability check in
  the same loop. Moving that I/O off-thread would not remove these lookups.

### S18-002 - One preview queue makes unrelated file lists revisit every row

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/Preview.cpp:57,99-129,243-284,305-306`;
  `src/FileList.cpp:393,5887-5901,5955-5980,6175-6197,6267-6299`.
- **Evidence**: Completion increments one process-wide version. A
  refresh-enabled list displaying previews compares that version with its
  own; on a change `refreshPreviews()` walks all its rows to find pending
  ones. Separately, on a local list's one-second timer, a nonempty global
  pending deque causes a reverse walk over **every** row to find visible
  pending items. Neither signal identifies a directory or interested list.
  Promoting an already queued visible item re-stats its path, hashes its
  identity, checks the output file and searches the deque again. The deque
  has a 128-job cap; the row walks do not.
- **Impact**: While one pane generates thumbnails, a second eligible pane
  with no pending rows of its own can still walk its entire listing. Several
  completions before one tick coalesce; this is not a claim of one full scan
  per decoded file or an unbounded queue.
- **Suggested fix**: Track pending rows per list, skip both passes when it
  has none, and promote only visible pending rows by their existing job key.
  Invalidate row references when the list is rebuilt or items are removed.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (static call trace; not timed).
- **Related**: S12-019 covers MIME sniffing on the GUI thread. This cost can
  occur even when the second pane has no candidate to sniff.

### S18-003 - The folder tree rereads the same mount table inside its node loop

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/DirList.cpp:31-39,1564-1612,1695-1712,1782-1826`;
  `src/FileList.cpp:413-415,1190-1231,7146-7155`; `src/xfedefs.h:427`.
- **Evidence**: On Linux each expanded local directory selected for a rescan
  calls `onMtdevicesRefresh` inside `DirList::scan`. With the window not
  minimized, that handler opens `/proc/mounts`, reads it to the end, rebuilds
  entries in the shared dictionaries, sweeps for removed entries and rearms
  its timer. When `counter == 0`, all stat-able expanded local directories
  qualify regardless of date. The normal tree tick is 1 s, modulo 30; the
  independent mount-table timer is 5 s. A file-list scan can also run its own
  copy of the mount refresh against those **same** dictionaries.
- **Impact**: With E qualifying expanded directories and M mount entries,
  one tree pass can parse E x M entries on the GUI thread before counting
  file-list or timer work. The mount table is not specific to a tree node.
- **Suggested fix**: Take one mount snapshot per refresh pass, outside the
  node loop. Reuse the same reader for forced file-list refresh and scheduled
  tree refresh; preserve immediate invalidation on a real mount change.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (static loop and timer bounds; not timed).
- **Related**: S3-003/S6-019 concern removing entries during iteration.
  S1-006 concerns the separate *responsiveness probe*, not reading the table.

### S18-004 - The initial Linux mount filter depends on which widget starts first

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/FileList.cpp:413-415,709-729,742,1201`;
  `src/DirList.cpp:188-205,1580`; `src/xfeutils.cpp:3313-3328`.
- **Evidence**: Both constructors fill `mtdevices` only when it is null.
  The tree uses `xf_keepmount`; the file list has a private predicate that
  does not exclude `/run/other` on `tmpfs`, for example. Even the file
  list's own `updevices` initialization and later `refreshMtdevices` use the
  shared predicate that rejects it. The main window constructs the tree
  before its file panels (`src/XFileExplorer.cpp:1305,1339`;
  `src/DirPanel.cpp:1420,1454`). Write's chooser constructs a file list
  (`src/WriteWindow.cpp:1676`; `src/FileDialog.cpp:123,2367`).
- **Impact**: In a file-list-first process the initial mount-type cache
  has different membership from later snapshots. The file type/icon code
  consults that cache (`src/FileList.cpp:8694-8716`); a transient incorrect
  icon was **not** demonstrated.
- **Suggested fix**: Use `xf_keepmount` for the first load too. Test the
  same mount records with a file-list-first and tree-first initialization.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source predicates and construction paths).
- **Related**: S18-003; `tests/folder-expansion-regression.cpp:1011-1015`
  already documents the helper's expected `/run` policy.

### S18-005 - Write loads and validates icons belonging only to the file manager

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/XFileWrite.cpp:301-304,349-370`; `src/main.cpp:623`;
  `src/icons.cpp:758,818-1065`; `src/Makefile.am:18-76,92-126`.
- **Evidence**: Both programs call the same unconditional loader. Of 197
  direct assignments from literal PNG names, 59 globals have consumers in
  manager-only `.cpp` files and none in Write's translation units or shared
  headers outside the icon declarations. For example `bigcompareicon` is
  loaded at `src/icons.cpp:825` for `src/FilePanel.cpp:6030-6038`;
  `bigeditbookicon` at `src/icons.cpp:845` for `src/DirPanel.cpp:1946`.
  Each contributes to the same success flag. A missing file that makes the
  loader return null can trigger a full fallback pass and a modal warning
  in Write, even if all the editor's icons are present.
- **Impact**: Editor startup does unnecessary file lookups, image loads and
  allocations; its selected theme can be rejected for an asset it never
  displays. No elapsed startup time or percentage speedup was measured.
- **Suggested fix**: Keep one loader but distinguish common, editor and
  manager requirements. Include Write's shared file chooser and dialogs in
  the common set; validate only the sets the running program needs.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source-set inventory and fallback trace).
- **Related**: S12-022 (doing GUI work before parsing CLI options) and
  S1-022 (decoder error handling) have different causes.

### S18-006 - Eighteen mandatory global icon loads have no widget consumer in either application

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/icons.cpp:843-1042` (`loadAppIcons`);
  `src/icons.h` (extern declarations); `src/xfeutils.cpp:3176-3221`.
- **Evidence**: The following global names occur in the entire tracked
  baseline only as an extern, a definition and an assignment checked for
  non-null. No widget, test or other target reads the pointer:

  ```
  bigbookmarkicon       bigsavefileicon       bigservericon
  bigfolderremoteicon   bignetdriveumticon    biglinkicon
  minifindagainicon     minifliplricon        miniflipudicon
  minirotatelefticon    minirotaterighticon   minizoomwinicon
  minifolderremoteicon  mininetdriveumticon   cmymodeicon
  dialmodeicon          hsvmodeicon           rgbmodeicon
  ```

- **Impact**: Successful loads still allocate/render icons, and a missing
  unused icon can count against a theme. This set is **disjoint** from
  the 59 manager-only globals in S18-005.
- **Suggested fix**: Retire the unused global loads and declarations.
  Do not infer that the corresponding *files* should be removed: themes,
  user choices and lookups by filename have a different contract.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; whole-baseline `git grep -I -w`
  on all 18 identifiers returned only `src/icons.cpp` and `src/icons.h`.
- **Related**: S18-005; not 18 separate defects.

### S18-007 - Preferences and the live theme disagree when the background effect is missing

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/Theme.cpp:99-103,336-345`; `src/IconList.cpp:1237-1238`;
  `src/Preferences.cpp:1026-1041,2649-2655`; `swordfishrc.in:27`.
- **Evidence**: `Theme::current` supplies an Ocean Depth gradient for an absent
  `list_background_effect`. The main window applies that value to list widgets
  (`src/XFileExplorer.cpp:4128`). Preferences *already has this Theme*, but
  rereads that key with an empty fallback when building “Current Theme”.
  Saving a copy uses `currTheme.effect`. A newly constructed icon list also
  reads an empty fallback before theme application.
- **Impact**: If the effective registry lacks the key, a saved copy of the
  current appearance can omit the displayed gradient. An explicitly empty
  setting is not the same case; the shipped defaults contain the key.
- **Suggested fix**: Copy `activeTheme.effect` into the Preferences snapshot
  and share the missing-key fallback with list initialization. Preserve an
  explicitly empty effect.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source data flow; no screenshot or claim
  that a normal installation lacks this key).
- **Related**: None; this concerns fallback policy, not rendering.

### S18-008 - Two settings are saved but never restored or consumed

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/XFileExplorer.cpp:3355-3356`; `src/DirPanel.h:488-491`;
  `src/WriteWindow.h:199`; `src/WriteWindow.cpp:1555-1556`.
- **Evidence**: The only occurrence of the `mounts_height` key is the
  `DIR PANEL` write. Its accessor returns the mounts-list height or 200.
  The only `"searchpath"` key is Write's `OPTIONS` write; its member has no
  assignment or other use. The file manager's `FileSearch::searchpath` and
  `FileItem::searchPath` are separate, live fields, not registry consumers.
- **Impact**: Profiles advertise restorable state the programs ignore;
  Write serializes an empty search path.
- **Suggested fix**: Stop emitting the dead keys and remove their private
  plumbing; leave existing profiles alone. Don't remove the active
  `treepanel_tree_pct` layout setting or either file-search field.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; exact keys and member names
  checked across the frozen tree, including tests and build files.
- **Related**: S9-013 is a different case (a warning preference with
  mismatched spellings), not a third instance here.

### S18-009 - Open With retains a second application-to-command mapping that is never filled

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/HistInputDialog.h:73-84,118-129,144-149`;
  `src/HistInputDialog.cpp:810-812,845-862,902-908`.
- **Evidence**: `appnames` and `appcommands` are default-empty. Their only
  uses are clearing both and searching one to index the other in `getText`.
  The actual picker populates `rowCommands` and puts the selected command
  directly in `input`. The nearby `contextPath` is assigned but never read;
  the `pathname` argument itself is still used to derive the MIME context.
- **Impact**: Two apparent sources for the accepted command obscure which
  path to change or test. No missed selection is attributed to the dead loop.
- **Suggested fix**: Return the input text directly, remove the two unused
  vectors and the stored path, and retain the live MIME/extension and row
  command handling.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; whole-tree identifier searches
  and selection-to-accept trace.
- **Related**: S8-025 and the S12 pruning lead, not S12-018's duplicate scan.

### S18-010 - The search progress API advertises an error channel that does not exist

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/SearchEngine.h:41-48,65-71`; `src/SearchEngine.cpp:671,732-759`;
  `src/FileSearch.cpp:1249-1261,1431-1452`.
- **Evidence**: The comment promises `SearchProgress::error` for an invalid
  query. `start(query, error)` reports that error synchronously and the UI
  returns before polling. `take()` constructs a fresh progress record and
  fills counters and flags but never sets `error`. Neither the UI nor the
  search regression consumers inspect that member.
- **Impact**: A caller following the progress contract can look in the wrong
  place for a validation failure. The current UI does show the start error.
- **Suggested fix**: Remove the unused field and document the existing
  synchronous error result separately from progress and unreadable folders.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; whole-tree type/consumer search
  including `tests/search-engine-regression.cpp:306,331,369` and
  `tests/search-window-regression.cpp:303`.
- **Related**: Unnumbered S12 `SearchProgress` lead.

### S18-011 - The unused text-window constructor duplicates the live Help layout

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/TextWindow.cpp:16-78`; `src/TextWindow.h:18-25`;
  `src/XFileExplorer.cpp:5471`.
- **Evidence**: Help constructs `TextWindow(getApp(), ...)`, selecting the
  `FXApp*` overload. The `FXWindow*` overload has no project caller; it
  repeats the close button, shortcut, text widget and focus setup. The window
  decorations differ (`DECOR_MINIMIZE` on the live path). Both buttons and
  accelerators use `DialogBox::ID_ACCEPT`; the derived `ID_CLOSE` has no map
  entry. S0 independently discarded the owner-taking constructor in every
  link that included it.
- **Impact**: Two widget layouts must be compared whenever Help changes,
  although only one ships as a reachable path.
- **Suggested fix**: Remove the unused overload and selector rather than
  extracting a common layout for a nonexistent second caller. Keep the FOX
  default constructor and the live window decorations.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; whole-tree search and
  [S0 linker evidence](../tools/gc-unused-functions.txt).
- **Related**: S12's text-window lead; S5-024 concerns the caller's font.

### S18-012 - Write blends icons before applying the palette it intends to use

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/XFileWrite.cpp:232-235,269-279,301-310`;
  `src/main.cpp:603-623`; `src/icons.cpp:811-825`; `src/xfeutils.cpp:3192-3209`.
- **Evidence**: The manager sets its base colour, then loads icons. Write
  initializes its own application (`xfw`), reads the manager registry into a
  different object, loads the icons, **then** sets the application's base
  colour from that registry. The loader captured the old base, blended PNG
  pixels with it and created the icons already. Write does not call
  `xf_reblendicons` after setting the new base.
- **Impact**: If the two base colours differ, icons and the editor's widget
  backgrounds start with different palettes. Identical colours mask the
  issue; no visual contrast or pixel difference was measured.
- **Suggested fix**: Apply Write's chosen base and border before calling
  `loadAppIcons`, as the manager does. Preserve the editor's own text colours.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source ordering; not a screenshot finding).
- **Related**: S18-005 is about *which* assets are loaded, not their colour.

## S19 handoff

### Duplicated operations: count the defect, list all entry points

An exact-line comparison of all 64 baseline `src/*.cpp` files found **53
cross-file runs of at least 18 lines** after trimming indentation and
excluding blank and full-line `//` comments. These are pairwise matches,
not independent defects or an estimate of removable lines. Spot-checking the
longest matches gives different decisions:

| Area | Evidence and disposition |
|---|---|
| Clipboard and drop | The panel clipboard handlers share a 96-line run (`src/FilePanel.cpp:1481`, `src/DirPanel.cpp:3598`); their paste-update handlers share 73 (`src/FilePanel.cpp:9918`, `src/DirPanel.cpp:6368`). Use one immutable paths/operation representation and one encoder per target; leave destination, archive and UI checks with the panel. Group S4-003/S6-006 (format mutation), S4-004/S6-008 (stale operation), S4-019/S6-011 (stale Paste enablement). Keep S6-007 distinct: only the tree removes the last two bytes of plain text (`src/DirPanel.cpp:3719`; contrast `src/FilePanel.cpp:1601`). S3-011/S6-020 concern the *incoming drop* parser, not clipboard ownership. |
| Trash and Restore | The two Restore commands call the same move API with the same argument in the wrong slot (`src/FilePanel.cpp:5238`, `src/DirPanel.cpp:5114`, `src/File.h:264-265`). Count S4-011/S6-010/S17-006 once, using S17's independent verdict. Give Restore a named entry point rather than another positional boolean. Track moving without metadata (S4-010/S6-009/S17-011) separately; that needs a transaction rule, not an argument fix. Presentation (S3-022/S6-022) should consume metadata, not infer dates/names from display suffixes. |
| New File | `src/FilePanel.cpp:6340-6368` and `src/FileDialog.cpp:1167-1194` implement the same check/create/change-mode sequence (S4-013/S11-022). One exclusive create operation should serve both; the widget still owns the prompt, error message and refresh. Do not count the editor chooser as a third implementation. |
| Histories | Main-window restore writes eight distinct fixed-row histories using source length (`src/XFileExplorer.cpp:3687-3862`); Write duplicates the filter case (`src/WriteWindow.cpp:1083`); interactive writers exist in the file chooser, panel and connection dialog (`src/FileDialog.cpp:1321`, `src/FilePanel.cpp:7010`, `src/ConnectDialog.cpp:263,276`). Scope S5-001/002/026, S11-010, the S12 history note and S13-018 to one bounded history representation. Preserve the differences between interactive input and loading existing profiles; S13-027's delimiter format is a separate defect. |
| Process working directory | Run and Create Archive change the parent's current directory *before* opening a modal dialog (`src/XFileExplorer.cpp:6359,6396,6465`; `src/DirPanel.cpp:3449,3474,3551`). S5-010/S6-005 have different branches but the same unsafe ownership. Pass the launch directory to the child; `src/ExtractProgress.cpp:183-188` already does the change there. A paired restore on the happy path does not isolate other callbacks during the dialog. |
| Popup lifetime | File Pane Icon Size explicitly registers its detached submenu and deletes it after the modal loop (`src/FilePanel.cpp:7250-7258,7549-7556`); Tree Icon Size does not (`src/DirPanel.cpp:5678-5685`). Apply the existing ownership pattern to S6-004 and the *Folder Sizes* submenu in S4-030. Do not label every menu a leak; S8-023 has a different owner/lifetime. |
| Idle scans | S4-020 and S14-004 independently walk selections for status and action buttons. Cache the selection snapshot, not each button's scan. Keep these separate from S18-001's bookmark lookups, S6-003's bookmark I/O, S18-002's global preview revision, and S8-021's row measurement during **paint**. They have different triggers and different ways to verify a fix. |
| Low-priority clones | The other 96-line match is cursor bitmap data (`src/main.cpp:221`, `src/XFileWrite.cpp:46`), used at `src/main.cpp:588-601` and `src/XFileWrite.cpp:286-299`. One cursor factory would suffice; no visible mismatch was found in the copied data. The 87-line match in `src/TextLabel.cpp:1453` and `src/foxhacks.cpp:1969` is key dispatch: share cursor/selection operations only, not the editing policy of the read-only label and editable field. Neither is another crash or performance finding. |

### Leads that change how prior reports should be read

- **Editor linkage:** `src/Makefile.am:92-126` links the editor with the
  chooser, file list, message box and theme, but not the manager or file
  panel. The chooser really does request `BOX_OK_SU` (`src/FileDialog.cpp:1108`);
  the button uses manager-only state (`src/MessageBox.cpp:281-288,397-413`).
  Retain S11-001's reproduced editor crash; S0's “latent” assessment is
  obsolete. S10-028 is a *separate* shared-theme/vptr link problem. The
  owner-message route at `src/FileList.cpp:5880-5883` is an existing way
  to avoid adding manager type dependencies. Do not solve either by
  linking the entire file manager into Write.
- **Vendoring versus double compilation:** S15-008's eight `libsn` sources
  do appear in both source lists (`src/Makefile.am:78-87,128-137`), but
  Automake gives both executables the **same object paths**
  (`src/Makefile.in:165-172,272,318`). That is one compilation per object
  in a normal combined build and two links, not two compilations. Vendoring
  and dependency questions remain. In contrast, the FOX `.cpp` overrides
  really are textually compiled into two different entry points (S8-013).
- **Orphans:** Cross-checking the 75 production `.c`/`.cpp` files under
  `src`, `st`, `libsn` and `automount` found none absent from both source
  lists and direct implementation includes. This is a build-input inventory,
  not proof that all methods execute. The three unused static file chooser
  helpers in S11-027 have declarations/definitions only; keep
  `getOpenDirectory` (`src/ThemeEditor.cpp:2824,3237`). S0's linker list
  alone is insufficient: `SearchEngine::matchName` is used at
  `tests/search-engine-regression.cpp:101,129`, and `RemoteDirectory::downloadsPending`
  at `tests/folder-expansion-regression.cpp:2511-2513,2532,2561`. Correct
  S13-012's “no caller” to **no production caller**; its quit-path concern
  remains. Similarly, the editor's discarded `xf_watchportablesettings` and
  `xf_locksettingsfile` have manager callers (`src/main.cpp:544`,
  `src/ProfileBackup.cpp:256`). Do not delete test APIs, FOX message-map
  entries, or vendored APIs on the strength of linker counts alone.
- **Resources/packaging:** S0's root inventory is not a deletion list.
  Baseline history explicitly retains the old icon source ZIP at the user's
  request (`PROJECT-HISTORY.md:5428`). The historical design patch has a
  documentation reference (`docs/design/archive-workflow-ideas.md:179-181`);
  S14 checked the release notes and generated-file drift. No new stray
  package or release artifact was established. Likewise, S14-021 is the
  automounter's host-environment problem; ordinary host commands already
  have a restore path (`portable/AppRun:58-73`, `src/xfeutils.cpp:2524-2564`,
  `swordfish-open:9-35`). Preserve empty saved library/module values.
- **Scope of simplification:** S0's complexity leaders (`FileList::listItems`,
  `File::copyfile`, the two file-operation command handlers) identify good
  places to test, not four more defects. Extract the operations above with
  behavior checks. Don't mass-replace casts, add `override` mechanically,
  or equate complexity scores with elapsed time. The demonstrated sibling
  type mismatch (S6) and bounded costs in 001-003 have stronger evidence.

### Validation and limits

Source inventories and comparisons used files matching the frozen revision;
orphan searches used `git grep` against that revision, including tests and build
files. Registry scans compared literal section/key readers and writers and
were followed through individual consumers: dynamic icon-size keys and FOX's
own colour keys were not declared dead merely for lacking a literal read.
S0 tool output and earlier reproductions are attributed above, not claimed
as new runs. The isolated bookmark getter probe was the only runtime probe;
its temporary executable was removed. No suite rerun, application build,
package, tag or release was needed. No new High/Critical rating requires
second review.
