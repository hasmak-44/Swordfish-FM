# S3 findings: FileList

Baseline: `69b03c20`. Scope: `src/FileList.cpp` (8869 lines) and
`src/FileList.h` (782 lines).

### S3-001 — Header column menu in Trash edits the normal layout with Trash check marks

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FileList.cpp:1101-1118` (`FileList::showColumnMenu`), `src/FileList.cpp:1088-1099` (`FileList::onToggleColumn`), `src/FileList.cpp:952-1043` (`FileList::setColumnLayout`); caller `src/IconList.cpp:267-270,279` (`ColumnHeader::onMenu`)
- **Evidence**: A header right-click always reaches `showColumnMenu`; unlike header dragging (`ColumnHeader::movable`, `src/IconList.cpp:71-79`, which refuses Trash), nothing checks `inTrash`. The check marks come from `getHeaderIndex(id)`, which in Trash searches `idColTrash` (Name, Size, Type, Trashed On, Original Location). `onToggleColumn` instead edits `getColumnLayout()` (`idCol`, the normal pane layout): a column shown unchecked because Trash does not show it is erased from the normal layout if it was there. `setColumnLayout` also copies the current header widths (Trash widths when `inTrash`) into `normalColumnWidths` at lines 977-985, although `getColumnSizing` deliberately keeps Trash widths out of the folder sizing (lines 874-876).
- **Impact**: In Trash, ticking "Date" (shown unticked) removes Date from the pane's normal folder view; the Trash view itself does not change. Normal column widths can silently take Trash widths.
- **Suggested fix**: Disable the column menu in Trash (consistent with `movable`) or give Trash its own layout model; don't copy widths into `normalColumnWidths` while `inTrash`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: —

### S3-002 — Unused FOX hash macros and refresh-count constant

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/FileList.cpp:403-406`
- **Evidence**: `HASH1`, `HASH2` (copied from FOX `FXDict`) and `REFRESH_COUNT` have no uses; `REFRESH_COUNT` appears only inside the commented-out block at line 7776. `grep -n 'HASH1\|HASH2\|REFRESH_COUNT' src/FileList.cpp` lists only the definitions and that comment.
- **Impact**: Dead definitions suggest hashing/refresh logic that no longer exists.
- **Suggested fix**: Delete the three macros (and the commented block; see the later finding for line 7776).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: —

### S3-003 — `refreshMtdevices` removes dictionary entries while iterating it

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/FileList.cpp:1219-1227` (`FileList::refreshMtdevices`); same pattern at `src/DirList.cpp:1600-1606` (S6)
- **Evidence**: The loop `for (s = mtdevices->first(); s < mtdevices->size(); s = mtdevices->next(s))` calls `mtdevices->remove(mtdevices->key(s))` inside the loop. FOX 1.6 `FXDict::remove` may shrink (rehash) the table when it becomes sparse, after which slot index `s` no longer refers to the same position (FOX source not on this machine; based on FOX 1.6 `FXDict` behaviour, so confidence is Medium).
- **Impact**: After several mounts disappear at once, some stale mount points can survive one refresh cycle (they're removed on a later refresh). No crash expected because `remove` frees by slot, but the iteration result is undefined in order.
- **Suggested fix**: Collect keys to remove first, then remove them after the loop (one helper shared with `DirList`).
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: S6 (`DirList.cpp:1600-1606`)

### S3-004 — Orphaned FileList public API

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/FileList.cpp:5998` (`getCurrentFile`), `:6135` (`setMatchMode`), `:6572` (`showOnlyDirectories() const`), `:6649` (`isItemExecutable`), `:6748` (`getItemAssoc`), `:6773` (`setAssociations`); declarations in `src/FileList.h`
- **Evidence**: S0 `gc-unused-functions.txt:131-136` lists these as unreferenced; `git grep` over `src` and `tests` at the baseline finds no caller outside `FileList.cpp`/`.h` (`DirList` has its own same-named members). `setCurrentFile` and the `showOnlyDirectories(FXbool)` setter are used (by `FileDialog.cpp:1418,1679-1701`).
- **Impact**: Dead code kept compiling and maintained. `setAssociations` is also unsafe if ever used: it replaces the `FileDict` the constructor owns (`:610`) without deleting it, and the destructor (`:1277`) and `onCmdRefresh` (`:5769`) would then delete the caller's dictionary.
- **Suggested fix**: Remove the unused members.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 tools lead (`gc-unused-functions.txt`)

### S3-005 — Folder-size poll timer can keep running after the size cache is cleared

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/FileList.cpp:1307-1309,1325-1328` (`folderSizeLabel`), `src/FileList.cpp:1428-1433,1499-1502` (`onFolderSizeTimer`)
- **Evidence**: When `foldersizes` exceeds 20000 entries it is cleared, but `foldersizepending` is not reset and the queued jobs are not cancelled. Results for cleared paths are later dropped without decrementing `foldersizepending`, so the 200 ms timer keeps re-arming until something calls `resetFolderSizes()` (directory change/refresh paths at lines 5773, 6079).
- **Impact**: In a list that has seen over 20000 folders, an idle 5 Hz timer and wasted folder walks may continue until the next navigation.
- **Suggested fix**: Use `resetFolderSizes()` (which bumps the serial and zeroes the counter) instead of a bare `clear()`.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: —


### S3-006 — A tab in a file name shifts the label fields, so operations target the wrong path

- **Severity**: High
- **Category**: Broken
- **Location**: `src/FileList.cpp:8757-8766` (`FileList::listItems` label build), `src/FileList.cpp:6686` (`getItemFilename`), `src/FileList.cpp:6711` (`getItemPathname`), `src/FileList.cpp:6593-6606` (`fileequal`), `src/FileList.cpp:8193-8200` (old-item match); consumers such as `src/FilePanel.cpp:4934-4935,5039` (move to Trash) and `src/FilePanel.cpp:5407-5408,5550` (delete); the confirmation dialogs at `src/FilePanel.cpp:4872,5345` show the same resolved path
- **Evidence**: An item label is the tab-joined column texts, with the name as field 0 and the full path as the last field. `listItems` passes `relname` straight into `setItemLabels` and `item->label.format("%s\t%s…")` without replacing tabs; only the search-list path in `updateItems` does `labels[i].substitute('\t', ' ')` (line 7754), and `appendSearchResults` keeps the exact path separately because "a filename can itself contain a tab" (lines 7806-7809). Outside Trash and search lists, `getItemFilename` returns `label.section('\t', 0)` and `getItemPathname` returns `FXPath::absolute(directory, label.section('\t', 0))`, so for a file named `notes<TAB>x` they return `notes` and `<directory>/notes`. `fileequal` stops at the first tab in either string, so `notes` and `notes<TAB>x` also match the same old item during a rescan. A repository-wide search finds no other tab sanitising in `FileList`.
- **Impact**: With `notes` and `notes<TAB>x` in one folder, selecting `notes<TAB>x` and choosing Delete or Move to Trash acts on `notes` (data loss on the wrong file). The confirmation dialog, on by default, shows the wrong path but does not prevent the operation once accepted; without a `notes` file, the operation fails on a non-existent path. The other columns are shifted one place right. Tabs in names are rare but legal and can come from archives, downloads or other tools.
- **Suggested fix**: Keep the real name (or path) in a `FileItem` member, as search results already do with `searchPath`, and use it in `getItemFilename`/`getItemPathname`/matching; also replace tabs in the displayed label.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (by an independent rubber-duck reviewer; model identifier unavailable from task runtime). The reviewer corrected the `getItemPathname` result and the FilePanel line citations; both corrections are applied above.
- **Related**: S3-007 (other `listItems` defect)

### S3-007 — Thumbnails view leaks the FileItems it hides

- **Severity**: High
- **Category**: Stability
- **Location**: `src/FileList.cpp:8807-8826` (`FileList::listItems` thumbnail filter), `src/FileList.cpp:6081-6082` (`setDirectory`), `src/FileList.cpp:1281-1282` (destructor); `src/IconList.cpp:6022-6038` (`IconList::clearItems`)
- **Evidence**: `FileList` keeps every item in its own `list` chain (`item->link`) as well as in `items[]`. When the Thumbnails view hides files without a preview (`keepFilesWithoutThumbnails` is false, the default at `FileList.h:191`, and the main panel's `setViewMode(VIEW_THUMBNAILS)` path at `src/FilePanel.cpp:8718` never sets it), `listItems` removes them only from `items[]` with `items.erase(i)`; they stay in `newlist`, which becomes `list` (line 8850). Inside one folder they are reused by the next `listItems`, but `setDirectory` runs `clearItems(); list = NULL;`, and `IconList::clearItems` deletes only `items[]`. The destructor likewise ends with `list = (FileItem*)-1L` without walking the chain. A hidden item usually also owns scaled icon copies (`scaleItemIcons`, line 8775; `sizedIcon`, lines 363-389, returns NULL when the icon already has the right size) and, once the list is created, their X server pixmaps (`item->create()`, lines 8779-8782).
- **Impact**: In the Thumbnails view, every directory change leaks every hidden (non-previewable) file's item, icon copies and X pixmaps. Browsing large folders of non-image files in that view grows client and X server memory without limit until the app exits. Not measured.
- **Suggested fix**: Delete chain items that are not in `items[]` before `clearItems()` in `setDirectory` and in the destructor (or keep hidden items in a separate owned list).
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by an independent rubber-duck reviewer; model identifier unavailable from task runtime). The reviewer noted that owned icon copies and pixmaps are conditional; the evidence above reflects this.
- **Related**: S3-006

### S3-008 — Minimise/restore detection uses function statics shared by every file list

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FileList.cpp:7039-7060` (`FileList::onUpdRefreshTimer`), `src/FileList.cpp:5902-5906` (`onCmdRefreshTimer`); same pattern in `src/DirList.cpp:2689-2713` (S6)
- **Evidence**: `onUpdRefreshTimer` stores the previous and current state in `static FXbool prevMinimized`/`minimized`, shared by all `FileList` objects (both panels, every tab's list, search lists and file dialogs). The names are also inverted: `minimized = false` when the window *is* minimised. `onCmdRefreshTimer` returns without re-adding its timeout while the window is minimised (lines 5902-5906), so each list depends on seeing the "restored" transition to restart its timer. After a restore, the first list whose update handler runs sees the transition and restarts its timer, and the statics are then equal, so the other lists never see it. In the other direction, a list in a different, non-minimised window (a search or file dialog) next to a minimised main window flips the statics on every GUI update pass and calls `onCmdRefreshTimer` each time.
- **Impact**: After minimising and restoring the main window, usually only one file list resumes automatic refresh; the other panel and hidden tabs stop showing external changes until navigated or refreshed manually (a list's timer is re-armed only in `create`, line 1252, and by `onCmdRefreshTimer` itself, lines 5899 and 5980, which returns early while minimised). A non-minimised secondary list can refresh on every update pass while the main window is minimised.
- **Suggested fix**: Make the state per-object members (named for what they mean), or re-arm every list's timer on the top window's restore event.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: S6 (`DirList.cpp:2689-2713`)

### S3-009 — Drag-and-drop "restore directory" pollutes history and can navigate a server listing away

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/FileList.cpp:1743-1761` (`onDNDLeave`), `src/FileList.cpp:2108` (`onDNDDrop`), `src/FileList.cpp:1632` (`onOpenTimer`), `src/FileList.cpp:1726-1736` (`onDNDEnter`), `src/FileList.cpp:6014-6031` (`setDirectory` history)
- **Evidence**: `onDNDLeave` and `onDNDDrop` always call `setDirectory(orgdirectory)` with the default `histupdate = true` (`FileList.h:595`). `setDirectory` then inserts the current directory at the front of `backhist` and clears `forwardhist` before it checks whether the directory changes (lines 6026-6031). `StringList` does not de-duplicate, and `XFileExplorer::onCmdDirBack` (`src/XFileExplorer.cpp:4677-4697`) does not skip equal entries. `onOpenTimer` (spring-loaded folder open while dragging) also navigates with history. Separately, `onDNDEnter` returns early for a `RemoteDirectory::isServer(directory)` listing without setting `orgdirectory` (whose initial value is `ROOTDIR`, line 557, and which is otherwise only set at 1953). A later leave then calls `setDirectory` with a stale `orgdirectory`. This assumes FOX delivers `SEL_DND_LEAVE` even when the enter handler returned 0, which wasn't checked in FOX source.
- **Impact**: Dragging anything across a panel and out again adds a duplicate Back entry for the current folder (Back must be clicked twice) and discards Forward history. A drop does the same. A spring-loaded open during a drag leaves the intermediate folders in history. A drag across a server listing (network places) can navigate that panel to `/` or to a folder from an earlier drag.
- **Suggested fix**: Restore with `histupdate = false` and only when the directory changed during the drag; skip the restore when `onDNDEnter` refused the drag; record history in `setDirectory` only on an actual change.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: —

### S3-010 — Right-clicking an unselected item adds it to the selection the context menu acts on

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/FileList.cpp:1897-1924` (`FileList::onRightBtnPress`); `src/FilePanel.cpp:7111-7225` (`FilePanel::onCmdPopupMenu`)
- **Evidence**: `onRightBtnPress` calls `selectItem(index, true)` for an unselected item without deselecting the others ("Add an unselected item so it can be included in a right-button drag"). When the button is released without dragging, the normal context menu opens and its commands act on the whole selection. PROJECT-HISTORY §3.74 records this as intended for right-button drags.
- **Impact**: Most file managers make a right-click on an unselected item select only that item. Here, with files A and B selected, right-clicking C and choosing Delete or Move to Trash acts on A, B and C, which the user may not expect. This trades drag convenience against a risk of acting on the wrong files and needs a decision.
- **Suggested fix**: Decision needed: either select only the clicked item on right-click (and add it to the selection only once a drag actually starts) or keep the behaviour and show the number of affected items in the menu.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: PROJECT-HISTORY §3.74

### S3-011 — Legacy per-file drop path has prompt, cleanup and parsing defects

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:2193-2447` (`FileList::onDNDDrop`, path used for links or when no transfer starter is registered)
- **Evidence**: (1) The single-item prompt is `message = title + source` (lines 2275, 2289, 2301), e.g. "Copy/home/u/a", with no separator or "from"/"to" wording. (2) For a link drop of more than one item no `message` is set, so the dialog's message is empty. (3) Cancelling the prompt does `delete f; return 0;` (lines 2314-2318) without `FXFREE(&data)` (a leak of the drop buffer) and without `dropFinished`. (4) The URI loop scans to `'\r'` (line 2253) and then skips two bytes (`q += 2`, line 2429); a list separated only by `'\n'` is parsed as one long path, and a list ending in a lone `'\r'` skips past the terminating NUL and reads one byte beyond it. The right-drop parser at lines 2023-2034 handles both separators. (5) `data` is resized and NUL-terminated twice (lines 2016-2017 and 2155-2156).
- **Impact**: Confusing prompts, a small leak per cancelled drop, and failed or out-of-bounds parsing for non-CRLF URI lists from non-conforming sources. The main copy/move path uses the transfer starter and is unaffected.
- **Suggested fix**: Reuse the right-drop URI parser, free `data` and call `dropFinished(DRAG_REJECT)` on cancel, and build the prompt with a proper format string.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-012, S3-013

### S3-012 — Right-drag with drop confirmation off asks twice

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/FileList.cpp:2042` (menu condition), `src/FileList.cpp:2186` (transfer `confirm`), `src/FileList.cpp:2263` (legacy prompt)
- **Evidence**: The Copy/Move/Link menu is shown for every right-button drop (`rightdnd || (confirm_dnd && !ctrlshiftkey)`). The later copy/move confirmation is `(!confirm_dnd || ctrlshiftkey) && ask_before_copy && showdialog`, which ignores `rightdnd`.
- **Impact**: With "Confirm drag and drop" off and "Ask before copy/move" on (both are read at lines 1971-1972 and default to on), a right-drag shows the action menu and then a second copy/move dialog for the action just chosen.
- **Suggested fix**: Treat a menu choice as the confirmation (skip the second prompt when `rightdnd`).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-011

### S3-013 — Dropping into Trash files creates the trashinfo before the move or copy

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/FileList.cpp:2333-2346` (move), `src/FileList.cpp:2382-2395` (copy)
- **Evidence**: In the legacy drop path, a drop whose target directory is the Trash files folder calls `xf_create_trashinfo` and then `f->fmove`/`f->copy`. On failure or cancel the loop `break`s without removing the trashinfo.
- **Impact**: A failed or cancelled drop into Trash leaves an orphan `.trashinfo` file. The transfer-starter path is not affected here.
- **Suggested fix**: Write the trashinfo after a successful operation, or remove it on failure.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-011

### S3-014 — Archive drop-menu actions never call `dropFinished`

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:2110-2131` (`onDNDDrop`, `dropMenuAction` branch)
- **Evidence**: Every other completed or rejected drop path calls `dropFinished(...)` (for example lines 2176 and 2190). The "Create Archive Here"/"Extract Here" branch frees `data` and returns 1 without it.
- **Impact**: The drag source receives no XdndFinished for these drops. FOX sources may wait for it or time out; the effect on other applications was not checked.
- **Suggested fix**: Call `dropFinished(DRAG_COPY)` (or `DRAG_REJECT` on failure) in that branch.
- **Effort**: S
- **Confidence**: Low
- **Verification**: Unverified
- **Related**: —

### S3-015 — Stale comment on an empty drag-request branch

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/FileList.cpp:2483` (`FileList::onDNDRequest`)
- **Evidence**: The comment "Delete selected files" sits on a branch that does nothing.
- **Impact**: Misleads readers into thinking a move-drag deletes the sources here.
- **Suggested fix**: Remove the branch or correct the comment.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: —

### S3-016 — Every drag motion checks whether the current folder is writable

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/FileList.cpp:2581` (`FileList::onDragged`)
- **Evidence**: `onDragged` calls `xf_iswritable(getDirectory())` on each motion event.
- **Impact**: A filesystem access per mouse motion during a drag; noticeable only on slow or network folders. Not measured.
- **Suggested fix**: Compute it once when the drag starts.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: —

### S3-017 — Original Location sort variants are handled inconsistently

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:3594-3608` (`onCmdSortReverse`), `src/FileList.cpp:7983-7995` (`listItems` on leaving Trash), `src/FileList.cpp:3741-3761` (`onUpdSortReverse`)
- **Evidence**: `onCmdSortReverse` handles only `ascendingOrigpathCase`/`…CaseMix` and `descendingOrigpathCase`/`…CaseMix`, not the non-Case `ascendingOrigpath`/`…Mix` and `descendingOrigpath`/`…Mix` that `onUpdSortReverse` recognises. Leaving Trash resets only the non-Case Origpath variants to name order.
- **Impact**: In Trash, Reverse does nothing while sorted case-sensitively by Original Location. After leaving Trash with a case-insensitive Original Location sort, normal folders keep that sort function with no visible column (index -1), no header arrow and no checked sort item; the order falls back to names.
- **Suggested fix**: Handle all eight Origpath variants in both places (see S3-024 for a table-driven replacement).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-020, S3-024

### S3-018 — Date comparators truncate a 64-bit time difference to `int`

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:5107-5110,5140-5143,5248-5251,5281-5284,5546-5549,5579-5582,5686-5689,5719-5722`
- **Evidence**: The Date and Trashed On comparators return a difference of `FXTime` (`long`, `fox-1.6/fxdefs.h:401`) values converted to `int`.
- **Impact**: When two times are more than about 68 years (2^31 s) apart, e.g. a file with a zero or far-future timestamp, the sign can flip and that item sorts on the wrong side.
- **Suggested fix**: Return `(a > b) - (a < b)`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: —

### S3-019 — Size sort mixes computed folder sizes with inode sizes

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:4991-5011` (`ascendingSize`), `src/FileList.cpp:5425-5440` (`descendingSize`), `src/FileList.cpp:1523-1530` (`compareFolderSizes`)
- **Evidence**: Archives are grouped with folders by `isFolderLike()`, but computed folder sizes are used only when both items are `isDirectory()`. Folder-to-folder comparisons use the computed size; archive-to-folder comparisons use the folder's inode size.
- **Impact**: With folder sizes shown, the order of archives among folders can be non-transitive (A<B by folder size, B<C and C<A by inode size), so sorting by Size gives an unstable or odd order. No crash: `IconList::sortItems` is a shell sort.
- **Suggested fix**: Compare one "display size" value for every folder-like item.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: —

### S3-020 — Sorting by a column missing from the header is inconsistent

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:4516,4558-4573` (`compare_nolocale`), `src/FileList.cpp:4635,4677-4690` (`compare_locale`), `src/FileList.cpp:4838-4856` (`compareFlat` fallback), `src/FileList.cpp:7957-7962` (entering Trash)
- **Evidence**: A sort column that is not in the header has index -1. `compare_locale` takes `int jmp`, walks to the end of both labels, compares two empty strings and falls back to the name order. `compare_nolocale`, used when a label is not valid multibyte text, takes `FXuint jmp`, treats it as invalid and returns 0 with `errno = EINVAL`. Entering Trash maps only Date sorts to Trashed On; sorts by Extension, User, Group, Permissions, Link or Folder (columns Trash doesn't show) stay active with index -1, as does S3-017's leftover sort. When the sort falls back to names, it uses the locale comparison regardless of the case setting.
- **Impact**: Items with names that are not valid in the current locale compare "equal" to everything and land in arbitrary places; other items sort by name. The UI shows no sort column.
- **Suggested fix**: When the sort column is not displayed, reset the sort function (as `setColumnLayout` already does at lines 1025-1026) on every layout switch, including entering and leaving Trash.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: S3-017

### S3-021 — Every string comparison converts both full labels to wide strings

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/FileList.cpp:4836-4878` (`FileList::compareFlat`)
- **Evidence**: Each comparison calls `mbstowcs` twice per label (to size and convert) and `calloc`/`free` two buffers holding the whole label (all 12 fields), only to compare one field.
- **Impact**: Sorting n items does O(n log n) heap allocations and conversions of full labels; noticeable on large folders. Not measured.
- **Suggested fix**: Compare the relevant field in place (e.g. with `mbrtowc` or a UTF-8-aware natural compare), or cache a sort key per item.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Unverified
- **Related**: S3-024

### S3-022 — Trash-root suffix stripping is unreachable

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:8317-8319` (extension), `src/FileList.cpp:8500-8510` (association), `src/FileList.cpp:7893-7897,8008,8025,8034` (`dirname` values); cross-stage: `src/xfeutils.cpp:794-818` (`xf_create_trashpathname`, baseline)
- **Evidence**: Both branches test `dirname == trashfileslocation`. In `listItems`, `dirname` always comes from a job directory that ends in `/` (`directory + "/"`, or `files + "/"`), while `trashfileslocation` (`xf_trashdatahome() + "/Trash/files"`, line 768) has no trailing slash, so the test is never true. Even if it were reachable, it would be wrong: it applies `rbefore('_')` to the *full path*, so any underscore in the name (`data.v2_final.csv` → extension `v2`) or in the home path would be cut. `xf_create_trashpathname` has the matching problem when it adds `_N` to a name that already exists: it replaces everything after the last `_`, so a second `my_file.txt` is trashed as `my_1`, losing its name and extension.
- **Impact**: Duplicate names trashed as `file.txt_1` show extension `txt_1` and a generic type/icon instead of the text-file type. The `xf_create_trashpathname` part changes the stored file name of duplicates with underscores (the original name is still recorded in the `.trashinfo`, so restore works; S5 should confirm).
- **Suggested fix**: Strip a trailing `_<digits>` from the name only (not the path), comparing `FXPath::directory(pathname)` with `trashfileslocation`; make `xf_create_trashpathname` append `_N` to the original name instead of replacing after the last `_`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S5 (`xfeutils.cpp` trash helpers)

### S3-023 — Sort column indices are statics shared by all file lists

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/FileList.cpp:420-431` (statics), `src/FileList.cpp:6446-6460` (`prepareSortColumns`), `src/FileList.cpp:1014-1024` (`setColumnLayout`)
- **Evidence**: The comparators are static functions, so the column positions (`name_index`, `size_index`, …) are file statics shared by every `FileList`. Every `onCmdSortBy*`/`onUpdSortBy*` handler also writes them for whichever list it serves (e.g. lines 2814, 2847, 2910). Today this is safe only because `sortItems` and `onSearchSortTimer` call `prepareSortColumns()` immediately before sorting.
- **Impact**: A maintenance trap: any new sort call that forgets `prepareSortColumns()` sorts one list using another list's column layout.
- **Suggested fix**: Pass the column index to the comparator (e.g. via a per-sort context or a comparator object).
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-024

### S3-024 — Sort state is spread over 60-branch if-chains

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/FileList.cpp:3384-3630` (`onCmdSortReverse`), `:3773` (`onCmdSortCase`), `:4035` (`onCmdDirsFirst`), `:4345` (`onUpdHeader`), the `onUpdSort*` handlers, and the ~70 comparators at `:4880-5760`
- **Evidence**: Each sort is a separate function pointer (column × ascending/descending × case × dirs-first), and every handler maps between them with long if-chains (S0 cognitive complexity 60-123 each). S3-017 is a direct consequence: the chains have drifted apart.
- **Impact**: Adding or fixing one sort option needs consistent edits in about six places.
- **Suggested fix**: Represent the sort as a small descriptor (column, ascending, case-sensitive, dirs-first) with one comparator that reads it.
- **Effort**: L
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-017, S3-023

### S3-025 — Misplaced comments

- **Severity**: Low
- **Category**: Docs
- **Location**: `src/FileList.h:597`, `src/FileList.cpp:6839`
- **Evidence**: "Return current directory" sits above `isInTrash()`. "Update refresh timer if the window is unminimized" sits directly above the `toggleExpand` comment, far from `onUpdRefreshTimer`.
- **Impact**: Misleading to readers.
- **Suggested fix**: Correct or delete them.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: —

### S3-026 — Non-portable `linux` macro guards

- **Severity**: Low
- **Category**: Portability
- **Location**: `src/FileList.cpp:15,24,412,664,1187,7120,7150,7707,8694`, `src/FileList.h:772`; unguarded `statfs` at `src/FileList.cpp:110`
- **Evidence**: Linux-only code is guarded with `#if defined(linux)`. `linux` is a GNU extension macro that strict standard modes (`-std=c++17` rather than `gnu++17`) don't define; `__linux__` is the portable spelling. `statfs` at line 110 is used without any guard.
- **Impact**: Building in a strict standard mode silently drops mount-device handling; building on a non-Linux system fails at line 110 anyway.
- **Suggested fix**: Use `__linux__` consistently (project-wide; see the S0 summary).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 project-wide `linux` macro lead

### S3-027 — Compiler and analyser hygiene leads confirmed

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/FileList.cpp:1770,2434,7971-7972,4526-4707,4540-4549,4809-4812`
- **Evidence**: The S0 tool leads are real but harmless: the `-1` initialiser of `index` at 1770 is overwritten before use; `waitcursor = false` at 2434 is overwritten by the next iteration or read at 2437 (redundant store only); locals `origpath`/`deldate` at 7971-7972 shadow function-scope variables (lines 7845, 7859) of different types; `*p != '\0' && *p > '\t'` repeats a redundant test eight times; the comparators write temporary NULs into `const FXString` label buffers through casts and restore them afterwards.
- **Impact**: Noise in warnings; the const-cast writes are a correctness trap if labels ever become shared or read concurrently.
- **Suggested fix**: Remove the redundancies and rename the shadowing locals; compare fields by length instead of writing NULs.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 tool leads (`docs/audit/tools`)

### S3-028 — Search-list metadata code is a drifted copy of the folder-list code

- **Severity**: Low
- **Category**: Duplicate
- **Location**: `src/FileList.cpp:7307-7792` (`FileList::updateItems`, search lists) versus `src/FileList.cpp:8263-8780` (`FileList::listItems`)
- **Evidence**: `updateItems` repeats the stat, type, association, icon and label logic of `listItems`, and the copies differ: (1) the Date column uses a hard-coded `FXSystem::time("%x %X", …)` (line 7405) instead of the `SETTINGS/time_format` value `listItems` reads (lines 7862, 8286); (2) for an executable with an association whose description is empty, `updateItems` sets the type to that empty string (line 7579), while `listItems` keeps "Executable" (`fileassoc->extension != ""` test, lines 8526-8528); (3) `updateItems` never calls `scaleItemIcons`, which `listItems` (line 8775) and `refreshPreviews` (line 6282) use to fit icons to the zoom and icon-size settings, and `IconItem::drawBigIcon`/`drawMiniIcon` draw icons at their own size (`src/IconList.cpp:402-450`).
- **Impact**: Search results show dates in a different format from the panels, can show a blank Type for some executables, and show non-preview icons at the theme's size rather than the configured size. Every later fix to one copy must be repeated in the other.
- **Suggested fix**: Extract one "fill item from stat" helper used by both paths.
- **Effort**: M
- **Confidence**: Medium (the icon-size effect is from code reading, not observed)
- **Verification**: Unverified
- **Related**: S3-006

### S3-029 — Drop hover leaves a generic, unscaled icon on the hovered folder

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:1641-1663` (`FileList::clearDropHover`), `src/FileList.cpp:1821-1822` (`onDNDMotion`)
- **Evidence**: While a drag hovers over a folder, `onDNDMotion` sets the shared `minifolderopenicon`/`bigfolderopenicon`; `clearDropHover` then always sets `minifoldericon`/`bigfoldericon` (or the folder-link pair). Neither goes through `scaleItemIcons` (used by `listItems` at line 8775 to fit icons to the zoom and icon-size settings), and the restore ignores the item's real icon (locked folder, mount point, association or archive icon). `listItems` rebuilds an item's icons only when forced or when its times change (lines 8257-8259), and restoring the original directory after the drag doesn't rescan when the directory is unchanged (`setDirectory`, lines 6045-6085).
- **Impact**: After a drag passes over a folder, that folder can show at a different icon size, or with a plain folder icon instead of its locked/mount/custom icon, until it changes or the list is fully refreshed.
- **Suggested fix**: Save the item's icons when the hover starts and restore them, and scale the hover icon with `sizedIcon`.
- **Effort**: S
- **Confidence**: Medium (from code reading; not observed)
- **Verification**: Unverified
- **Related**: S3-009

### S3-030 — Sort menu enable state follows frozen legacy column keys, not the list's columns

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/FileList.cpp:2937,2982,3027,3173,3218,3263,3308,3368` (`onUpdSortByType` … `onUpdSortByLink`); `src/XFileExplorer.cpp:1330-1336,2590-2600` (baseline)
- **Evidence**: Each `onUpdSortBy*` handler enables or disables its menu item from the global registry key `SETTINGS/view_col_<column>`. These handlers serve every "Sort by" menu: the main window's (`src/XFileExplorer.cpp:2306-2340`), the panel context menu (`src/FilePanel.cpp:7094-7097`) and the file dialog's (`src/FileDialog.cpp:1841-1844`). The columns a list actually shows come from its own layout (`setColumnLayout`, saved per pane as `column_layout`, lines 1034-1042; set from the header menu, Preferences `src/Preferences.cpp:4909-4910` and tabs `src/TabButtons.cpp:1085`). The `view_col_*` keys are written only by `XFileExplorer::saveConfig` from `colShown`, which is filled once at startup from `loadLegacyColumnLayout` (line 1335, its only assignment) and never updated, so they keep their legacy values. The `onCmdSortBy*` handlers don't check that the column exists either.
- **Impact**: "Sort by User" (etc.) can be disabled while that column is shown in the pane, or enabled while it is hidden; choosing it then sorts by a column that isn't displayed (index -1, see S3-020) with no header arrow. Search lists and file dialogs use the same global keys although they have their own columns.
- **Suggested fix**: Enable each item when `getHeaderIndex(ID_COL_…) >= 0` for this list, and retire the `view_col_*` writes once migration no longer needs them.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S3-020, S9 (`Preferences.cpp:1739-1802` reads the same frozen keys)

## Leads checked, no finding

- `loadLegacyColumnLayout` bounds: `keys[]` has 9 entries and `NMAX_COLS` is 9 (`src/xfedefs.h:152`).
- S0 lead `FileList.cpp:1516` (`info.dirs + info.files` summed as unsigned before widening): overflow needs more than 4 billion entries; impractical.
- Constructor mount probe (line 753): already covered by S1-006/S1-007/S1-008.
- Sort-by command handlers (2810-3384): the ascending/descending toggles are consistent for every column (their enable state is S3-030), and `setColumnLayout` resets a sort whose column is hidden (1025-1026).
- Zoom: `getZoomStep` clamps (6366-6369) and every `zoomLevel` caller (2681, 2694, 6375) is in range; the S0 `+ 0.5` rounding leads (6379-6383) only see positive values.
- `labels[NMAX_COLS + 2]` is in bounds (`FileList.h:481` declares `labels[NMAX_COLS + 3]`).
- `onCmdRefresh` deletes and recreates `associations` (5767-5770), freeing its icons: safe, because `scan(true)` → `listItems(true)` synchronously resets every reused item's icons or deletes it, and `sizedIcon` keeps no pointer cache. `createdicons` in `updateItems` (7325) is a local set.
- `onSearchSortTimer` calls `prepareSortColumns()` itself (6525), so delayed search sorts don't use another list's indices.
- S0 clang-analyzer "leaks" of drop-menu items (2062-2094): FOX menu children are owned and deleted by their `FXMenuPane` parent; false positive.
- Destructor poison values (`associations = (FileDict*)-1`, `list = (FileItem*)-1L`, 1281-1282): deliberate FOX idiom; the leak there is S3-007.
- `scanFolderSize` does not check `errno` after `readdir`: it only feeds a displayed size estimate.
- Drop-hover bookkeeping: `prevIndex` starts at -1 (line 618), and `clearDropHover` checks the index range and the remembered name before touching an item, so a rescan during a drag cannot restore the wrong item.
- `updateItems` removes vanished search results with `removeItem(u, true)` and adjusts `u`/`last`; search lists never populate the `list` chain (`scan` calls only `updateItems` for them, line 7081), so this deletes nothing still referenced.
