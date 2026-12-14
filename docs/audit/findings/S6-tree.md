# S6: directory panel and tree

Baseline: `69b03c20` (0.0.5 RC1). Started 14 December 2026, 13:09 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage and verification

- Read `src/DirPanel.cpp` (6,737 lines) and `src/DirPanel.h` (493 lines)
  top to bottom. Checked shared move/trash helpers and normal shutdown.
- Read `src/DirList.cpp` (2,951 lines) and `src/DirList.h` (365 lines)
  top to bottom. Total scoped coverage: 10,546 lines.
- High findings await this stage's independent reviewer, including instances
  of defects already confirmed in other stages.
- The previous S0 build trees are not present in this Codespace. An attempted
  probe link exposed stale worktree objects (missing `xf_zoomiconsize` and
  `SidebarTree::clearIconCache`); that attempt produced no runtime evidence.
  A clean `git archive 69b03c20` copy in `/tmp` was configured with
  `-O0 -g1 -fsanitize=address -fno-omit-frame-pointer`, built with
  `make -j2 -C src swordfish`, and used for isolated probes. No compiler
  warnings/errors; no regression suite rerun or worktree build changes.
- Probes were focused callback/helper runs, not end-to-end GUI drives:
  URI decoding, mount-dictionary removal (64 keys, 52 removed, 12 left),
  popup retention, panel destruction, empty-folder refresh, null hover timer,
  symlink-cycle growth (2^depth nodes) and collapse through a real
  `DirPanel`. Direct `onCollapsed` calls were later found unreachable
  (S6-016).
- Independent review (rubber-duck subagent, model identifier unavailable)
  covered S6-001, 008, 009, 010, 016, 017, 024 and 025: confirmed 001, 010,
  017, 025; downgraded 008, 009, 024 to Medium; downgraded 016 from Critical
  to Low.
- **Final totals: 25 findings: 0 Critical, 4 High (001, 010, 017, 025),
  16 Medium, 5 Low.**
- Unconfirmed leads, not findings: sidebar item freed while a modal
  navigation error dialog is open (`DirPanel.cpp:1200`), retained tree state
  discarded when readdir order changes, DND icon not restored, per-item DND
  cancel leaks.

## Findings

### S6-001 - Places and Devices New Window interpolate an unquoted shell path

- **Severity**: High
- **Category**: Security
- **Location**: `src/DirPanel.cpp:1678`, `src/DirPanel.cpp:1788`
  (`onCmdOpenPlaceNewWindow`, `onCmdOpenMountNewWindow`)
- **Evidence**: Both handlers form `"swordfish " + directory + " &"` and pass
  it to `system`. The live sidebar context menu routes Place/Device New Window
  to these handlers (`1230`). Neither the directory nor the executable is
  quoted; only failure to start the shell (`ret < 0`) is checked. The bookmark
  counterpart already uses `xf_quote(execpath)` and a quoted directory (`1906`).
- **Impact**: A space in a place/mount path changes the arguments. Shell
  metacharacters in a directory name are interpreted as command syntax with
  the application's privileges. A portable executable not on PATH may also
  fail to launch without an error in the parent.
- **Suggested fix**: Reuse the normal application-launch path with explicit
  arguments, the running executable and reported launch failures; do not
  interpolate a filesystem path into shell syntax.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by independent reviewer, model identifier
  unavailable). Reachable from the sidebar menu (`1240`) and legacy menus
  (`3127`, `3184`). Trigger: an attacker-influenced place or mount path (for
  example a removable disk's label, decoded from `/proc/mounts` by
  `getmntent`, `Places.cpp:1384`) plus the user choosing New Window; High,
  not Critical, because of that user action.
- **Related**: S17 root-mode review.

### S6-002 - Explicit panel destruction deletes the status label twice

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/DirPanel.cpp:1534` (`~DirPanel`)
- **Evidence**: `status` is a child of `statusbar` (`1497`). The destructor
  deletes `statusbar`, which owns its FOX descendants, then deletes `status`.
  `XFileExplorer::~XFileExplorer` also explicitly deletes the panel
  (`src/XFileExplorer.cpp:4340`).
- **Impact**: Explicit destruction of an initialized panel dereferences an
  already-destroyed widget. This is not evidence of a normal-Quit crash:
  `src/main.cpp:723` returns from the event loop without deleting the
  heap-allocated application/main window.
- **Suggested fix**: Let FOX destroy child widgets; delete only independently
  owned resources, and remove all panel timeouts before destruction.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (runtime reproduced: deleting an initialized
  panel in the isolated ASan build reported `heap-use-after-free` at
  `DirPanel.cpp:1535`, freed by `FXComposite::~FXComposite` from `1553`).
- **Related**: S4-002; S5 main-window teardown review.

### S6-003 - A 250 ms sidebar refresh synchronously probes every bookmark

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/DirPanel.cpp:767`, `src/DirPanel.cpp:1062`
  (`syncSidebar`, `onSidebarRefresh`)
- **Evidence**: Each timer calls `syncSidebar`; building the Bookmarks
  signature calls `ArchiveDirectory::exists(path)` for every bookmark before
  checking whether the signature changed. That helper calls `stat` on normal
  paths (`src/ArchiveDirectory.cpp:2003`). Rebuilding the group repeats the
  existence checks and reloads its custom icons (`903`). The refresh runs even
  when the Bookmarks group or Places view is hidden/collapsed.
- **Impact**: One slow/unresponsive mounted bookmark can hold the GUI thread;
  a large bookmark collection creates repeated filesystem work even while
  idle. A single availability change rebuilds all sibling entries and loses
  their expanded subtrees.
- **Suggested fix**: Separate model changes from availability polling; cache
  availability, perform slow checks off the GUI thread, and update changed
  entries without replacing the whole group.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S13 sidebar/model review; S18 synchronous filesystem polling.

### S6-004 - Context-menu panes accumulate for the lifetime of the application

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/DirPanel.cpp:2998`, `src/DirPanel.cpp:5678`
  (`onCmdPopupMenuDirList`, `appendTreeIconSizeMenu`)
- **Evidence**: The Tree popup allocates its menu and submenus with `new`,
  runs the modal popup, and never deletes them. Every Tree/Places context menu
  also allocates a separate icon-size pane owned by `this`, not by the local
  menu. The live sidebar's stack-allocated main menu (`1230`) therefore does
  not make that separate pane a stack-owned object.
- **Impact**: Reopening context menus retains additional menu widgets and
  associated resources until teardown, rather than reusing/releasing them.
  This is lifetime accumulation, not a claim that child widgets are ownerless.
- **Suggested fix**: Give each popup and its cascaded panes scoped lifetimes,
  or reuse one owned set of menus.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (runtime counted: with the real
  `appendTreeIconSizeMenu` and a stack main menu destroyed each pass, the
  application's window count went 50, 54, 58, 62: four retained windows per
  popup).
- **Related**: S0 popup ownership leads; S18 repeated popup implementations.

### S6-005 - Cancelling Create Archive leaves the process working directory changed

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:3450` (`onCmdAddToArch`)
- **Evidence**: The handler changes to the selected item's parent before
  showing the archive dialog. It changes back only inside the accepted,
  nonempty-name branch (`3551`). Cancel and an accepted empty name both bypass
  restoration.
- **Impact**: The process continues in a directory unrelated to its recorded
  `startlocation`; later relative operations inherit that directory. It can
  also keep a removable filesystem busy after a cancelled action.
- **Suggested fix**: Restore the previous working directory on every exit,
  preferably by avoiding a process-wide `chdir` for this operation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S18 process-wide working-directory management.

### S6-006 - Clipboard serialization mutates the shared payload across formats

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/DirPanel.cpp:3620` (`onClipboardRequest`)
- **Evidence**: A GNOME-format request prepends `copy\n`/`cut\n` to global
  `clipboard`. A later standard URI-list request returns that same string
  (`3676`). Header detection searches anywhere in the string, so a path ending
  in `copy` or `cut` followed by another path can suppress the real header.
  The KDE-flag branch sets data but falls through to the unhandled return.
- **Impact**: Request order changes the advertised clipboard formats, and
  consumers can receive an operation word where a URI is required.
- **Suggested fix**: Keep the operation separate from canonical paths and
  serialize each requested format into a local buffer; return handled once
  data is supplied.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-003; S0 redundant drag-type conditions; S6-008.

### S6-007 - Tree Copy truncates two characters when first requested as text

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:3722` (`onClipboardRequest`, UTF-8 branch)
- **Evidence**: `onCmdCopyCut` stores a URI without a trailing newline
  (`3788`). When the payload has no GNOME header, text conversion unconditionally
  takes `str.mid(0, str.length() - 2)`. These are filename characters, not
  delimiters. A previous GNOME-format request takes a different branch and
  avoids this truncation.
- **Impact**: Copying a directory from Tree and pasting it into a text field
  can produce an incorrect path, dependent on other clipboard consumers.
  The dedicated Copy Path command does not take this branch.
- **Suggested fix**: Parse URI records and join their decoded paths with
  explicit separators; remove only delimiters actually present.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S6-006; S4-003.

### S6-008 - Headerless tree Paste inherits a stale Cut operation

- **Severity**: Medium (initially High; downgraded after review)
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:3887` (`onCmdPaste`)
- **Evidence**: The accepted headerless-GNOME fallback adds the first path but
  never sets a default `clipboard_type`. The switch at `3902` dispatches using
  that previous global value. If it is not Copy/Cut, the incoming Paste
  selector remains unchanged and is sent back to `handle`.
- **Impact**: A headerless list can move files after an earlier Cut when a
  copy was intended. The non-transfer-type case can redispatch Paste, although
  the normal Copy Path update state disables the menu. S6-006 can itself
  produce headerless data only for another Swordfish process; the stale value
  matters only when another process owns the clipboard (when Swordfish owns
  it, `clipboard_type` is current). With the default `ask_before_copy=true`
  (`4056`, `4249`) a confirmation dialog appears first.
- **Suggested fix**: Parse into a local operation with a validated header or
  an explicit Copy default; dispatch only a validated transfer selector.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded (by independent reviewer, model identifier
  unavailable: High to Medium; narrow cross-process trigger and default
  confirmation dialog).
- **Related**: S4-004; S6-006; S17.

### S6-009 - Tree Trash moves the payload even if its restore metadata failed

- **Severity**: Medium (initially High; downgraded after review)
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:4963`, `src/DirPanel.cpp:4998`
  (`onCmdDirTrash`; `fmove` follows at `4966`, `5001`)
- **Evidence**: Both branches ignore the return from `xf_create_trashinfo`
  and immediately call `fmove`. The shared writer can return an error creating
  the sidecar and does not check writes or close (`src/xfeutils.cpp:825`).
  Failed/cancelled moves do not roll back the newly created sidecar.
- **Impact**: A folder can disappear from its original location without
  usable Restore information, or an unsuccessful operation can leave orphan
  metadata. The issue also exists in the synchronous copy/move-to-Trash
  fallbacks within `onCmdDirMan`.
- **Suggested fix**: Require durable, successful metadata creation before
  moving; roll back only this operation's metadata when the payload did not
  move. Share the transactional path with the other Trash entry points.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by independent reviewer, model identifier
  unavailable: High to Medium; failure-path only, and the folder still reaches
  Trash so it can be recovered by hand).
- **Related**: S4-010; S3-013; S17.

### S6-010 - Tree Restore passes its restore flag as the source byte count

- **Severity**: High
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:5114` (`onCmdDirRestore`)
- **Evidence**: `fmove(pathname, origpathname, "", true)` binds `true` to
  argument four, `FXulong sourcesize`; `restore` is argument six and defaults
  to false (`src/File.h:264`). `File::fmove` consequently appends the Trash
  basename when the original destination is an existing directory
  (`src/File.cpp:2322`). The accidental nonzero size also enables a recursive
  source-size scan.
- **Impact**: Restoring a folder whose original location has been recreated
  puts it inside that folder instead of restoring/merging at the displayed
  original location.
- **Suggested fix**: Pass the sixth argument correctly; provide a named
  restore entry point to prevent a boolean binding to a byte count.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by independent reviewer, model identifier
  unavailable). Common trigger: a folder recreated at the original path, such
  as a configuration directory.
- **Related**: S4-011; S17.

### S6-011 - A previous Copy Path keeps tree Paste disabled for another owner

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:6457` (`onUpdPaste`)
- **Evidence**: The handler successfully reads a valid external URI list but
  still disables Paste when global `clipboard_type == COPYNAME_CLIPBOARD`.
  `onClipboardLost` (`3589`) does not clear that state.
- **Impact**: After Copy Path in Swordfish, copying files in another program
  can leave tree Paste unavailable. Copying an ordinary file in Swordfish
  resets the stale type.
- **Suggested fix**: Base external clipboard availability on the current
  owner's advertised data, not a previous internal operation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-019.

### S6-012 - The free-space display treats directory mtime as filesystem capacity

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:6642` (`onCmdDirsizeRefresh`)
- **Evidence**: `statvfs` runs only if the selected path or that directory's
  `st_mtime` changes. Writing an existing file, or consuming space elsewhere
  on the same filesystem, does not change that directory mtime. The cache is
  updated before `statvfs`, so a failed query is also cached.
- **Impact**: Free space can remain stale while disk usage changes, or remain
  blank after a transient failure, despite the one-second timer.
- **Suggested fix**: Refresh capacity on a bounded independent cadence and
  after successful file operations; do not cache failed queries as current.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S18 filesystem polling and cache invalidation.

### S6-013 - Unguarded tree-zoom commands have Linux-only definitions

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/DirPanel.cpp:5260`, `src/DirPanel.cpp:5678`
  (conditional compilation around mount and tree-appearance methods)
- **Evidence**: The Linux guard preceding `onCmdMount` remains open through
  the icon-size/zoom handlers, `setIconSize` and the removable-drive methods,
  ending at `6362`. The message map (`595`) and header declarations for
  icon-size/zoom operations are unconditional. The unconditional sidebar
  popup also calls `appendTreeIconSizeMenu`.
- **Impact**: A non-Linux build lacks definitions for those referenced
  methods. This is a static conditional-compilation defect; no non-Linux
  build has been run during S6.
- **Suggested fix**: Close the mount-specific guard before shared appearance
  methods and keep only platform-specific methods under the Linux guard.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S14 platform/build review.

### S6-014 - The header retains unused sidebar-era APIs and message IDs

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/DirPanel.h:130`, `src/DirPanel.h:160`,
  `src/DirPanel.h:319`, `src/DirPanel.cpp:5745`
- **Evidence**: Whole-repository searches find no callers for
  `unmountedDevices`; the S0 linker report also removes it. `onUpdStatus` and
  the DirPanel-specific `onKeyPress` have declarations but no implementation
  or message-map entries. `ID_COLLAPSEDIR` and the four `ID_POPUP_MENU_*`
  values occur only in the enum. `splitter` is initialized to null, never
  assigned and only deleted.
- **Impact**: The apparent interface overstates what the panel implements,
  and obsolete state/message IDs obscure the live sidebar implementation.
- **Suggested fix**: Remove proven-unused declarations/state/IDs and the
  unused device inventory wrapper, after checking compatibility requirements
  for any persisted selector values.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 `gc-unused-functions.txt`; S18 orphan consolidation.

### S6-015 - The tree API casts real items to an unrelated phantom sibling class

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/DirList.h:11`, `src/DirList.h:28`,
  `src/DirList.cpp:304` (`TreeItem`, `DirItem`, `createItem`)
- **Evidence**: `TreeItem` and `DirItem` both derive directly from
  `FXTreeItem`. `createItem` constructs a `DirItem` and casts it to
  `TreeItem*`; traversal, selection and panel operations continue casting
  through this unrelated type. A whole-tree search finds no construction or
  `FXIMPLEMENT` for `TreeItem`, despite `FXDECLARE(TreeItem)`. The S0 vptr
  sanitizer link failed on the missing type information.
- **Impact**: Ordinary tree operations rely on invalid downcasts that happen
  to share a base layout, and the whole application cannot be checked with
  vptr sanitization. This finding does not attribute the separately reproduced
  child-cache crashes to the casts.
- **Suggested fix**: Use the real `DirItem` type consistently, with legitimate
  base-to-derived conversions; remove the phantom sibling class.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 sanitizer lead; S18 type/ownership cleanup.

### S6-016 - The dormant collapse handler leaves a freed child cache

- **Severity**: Low (initially drafted as Critical; downgraded after review)
- **Category**: Stability
- **Location**: `src/DirList.cpp:1551`, `src/DirList.cpp:1925`,
  `src/DirList.cpp:1980` (`collapseDirTree`, `rescaleItems`, `listChildItems`)
- **Evidence**: Collapse deletes all FOX children through
  `FXTreeList::removeItems(tree->first, tree->last)` but does not clear the
  same node's `DirItem::list` linked-list cache. Re-expansion reads that freed
  cache; icon-size changes recursively walk it as well. Isolated ASan probes
  using the real `onExpanded`/`onCollapsed` handlers reported
  `heap-use-after-free` at `DirList.cpp:2041` on re-expansion and at
  `DirList.cpp:1925` on zoom, immediately after
  `after-collapse-child=(none)`.
  **Reachability correction**: those probes called `onCollapsed` directly.
  In the application, `FXTreeList::collapseTree(item, true)` notifies the
  tree's target, `DirPanel`, which maps only `SEL_EXPANDED` for
  `ID_FILELIST` (`DirPanel.cpp:594`) and forwards that to `DirList`
  (`1621`, `1655`); no `SEL_COLLAPSED` is forwarded. `collapseDirTree` has no
  other caller, and Expand/Collapse Tree use the non-virtual FOX
  `collapseTree` (`DirPanel.cpp:3312`, `3344`, `3360`). A second probe through
  a real `DirPanel` (`expandTree`, `collapseTree(item, true)`, `expandTree`,
  `setIconSize(24)`) kept the child (`after-collapse-child=empty`) and
  completed with no sanitizer report.
- **Impact**: None in the current build: the handler is never reached.
  The memory-saving collapse design is dead, and it would become a
  use-after-free on re-expansion or zoom as soon as collapse forwarding is
  added.
- **Suggested fix**: Remove the dead handler and `collapseDirTree`, or clear
  the parent cache when deleting its children before wiring them up.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded (by independent reviewer, model identifier
  unavailable: collapse notification never reaches `DirList::onCollapsed`;
  Critical to Low). Auditor's second probe through the real panel agrees.
- **Related**: S0 missed by the existing expansion-only regressions; S16.

### S6-017 - Drag-hover timeout dereferences an absent row

- **Severity**: High
- **Category**: Stability
- **Location**: `src/DirList.cpp:285` (`onExpandTimer`)
- **Evidence**: The callback obtains a fresh `getItemAt(xx, yy)` result and
  reads `item->state` without checking for null. The 500 ms timer is scheduled
  while a row is under the pointer (`579`) and reschedules itself after
  expansion (`297`), but rows can disappear or the layout can change before
  it fires. A bounded ASan callback probe with an empty row position printed
  `hover-item=null`, then reported a SEGV at `DirList.cpp:287`.
- **Impact**: A pending drag expansion that no longer has a row under the
  cursor crashes instead of cancelling. The probe deliberately exercises
  this callback state; it is not an end-to-end physical drag reproduction.
- **Suggested fix**: Validate the current hit before accessing it and stop
  the expansion timer when no eligible directory remains.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed (by independent reviewer, model identifier
  unavailable). Narrowed trigger: the timer fires only when the pointer is held
  still over a row for 500 ms and the tree changes during that hover (for
  example a refresh removes the hovered folder or rows above it); every
  motion, leave and drop cancels the timer (`547`, `524`, `666`). Not
  reproduced end-to-end.
- **Related**: S6-016 (dormant); S16 missing hover/refresh coverage.

### S6-018 - A previously empty collapsed folder never regains its expand marker

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/DirList.cpp:2073`, `src/DirList.cpp:2317`
  (`listChildItems`)
- **Evidence**: Listing an empty folder clears `HASITEMS`. When a parent
  refresh later reuses that folder's item, the directory branch sets `FOLDER`
  but never restores `HASITEMS`; collapsed descendants are not scanned.
  A real-tree probe expanded/collapsed an empty folder, created a child,
  forced `scan(true)`, and printed `before-add-has-items=0`,
  `after-refresh-has-items=0`, `after-refresh-child-present=0`.
- **Impact**: New children of that folder are not discoverable through its
  expand control, even after a forced refresh. Recreating the tree item or
  directly navigating to the new child works around the stale state.
- **Suggested fix**: Track whether a collapsed folder's child knowledge is
  current; mark it expandable/unknown when its metadata changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (runtime reproduced). Note: the probe collapsed
  via `onCollapsed` (see S6-016), but the defect depends only on the reused
  item keeping `HASITEMS` cleared, not on children being deleted.
- **Related**: S16 empty-to-populated tree regression gap.

### S6-019 - Removing mount dictionary entries during iteration skips stale keys

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/DirList.cpp:1600`, `src/DirList.cpp:1677`
  (`onMtdevicesRefresh`, `onUpdevicesRefresh`)
- **Evidence**: Both loops remove the current dictionary key while advancing
  through FOX slot indices. Removing entries can resize/reindex the table.
  The exact loop pattern over 64 synthetic mount keys in the installed FOX
  1.6 printed `mount-keys-before=64 removed=52 remaining=12`.
- **Impact**: Some disconnected mounts retain stale state until another
  refresh, affecting their icons and availability decisions.
- **Suggested fix**: Collect absent keys, then remove them after iteration;
  share that pattern with `FileList`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (runtime reproduced)
- **Related**: S3-003; this probe resolves that finding's dictionary-behavior
  uncertainty without changing its stage record.

### S6-020 - Tree Link Here uses an obsolete, undecoded URI parser

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/DirList.cpp:859` (`onDNDDrop`, per-item fallback)
- **Evidence**: The Copy/Move worker branch is bypassed for `DRAG_LINK`.
  The remaining parser stops only at `'\r'` and constructs the source with
  `FXURL::fileFromURL(url)` without `FXURL::decode`. A FOX probe printed
  `fileFromURL=/tmp/a%20b` versus `decoded=/tmp/a b`. The tree's own drag
  producer percent-encodes paths (`1128`). Advancing `q += 2` also assumes a
  CRLF pair and can step beyond the buffer for a lone terminal CR.
- **Impact**: Link Here for a normal filename containing a space or another
  encoded character can create a link to the wrong, nonexistent pathname.
  LF-only multi-item input is treated as one path; malformed CR endings can
  overrun the parser. Ordinary worker-based Copy/Move does not use this loop.
- **Suggested fix**: Reuse the length-bounded, decoded URI-list parser used
  by the transfer path for every drop action.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (FOX decoding behavior probed)
- **Related**: S3-011; S18 duplicated clipboard/drop parsing.

### S6-021 - Tree hover and navigation bypass the nonblocking remote loader

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/DirList.cpp:2928` (`onQueryTip`),
  `src/DirPanel.cpp:1641` (`onCmdDirectory`)
- **Evidence**: Tooltips are enabled by default (`DirList.cpp:249`). A tooltip
  calls `xf_dirsize(pathname)`, which opens the directory and `lstat`s its
  entries synchronously (`src/xfeutils.cpp:1101`). Clicking a tree item calls
  `xf_isreadexecutable` before switching panes, bypassing only archives, not
  remote paths. That helper performs stat/access (`xfeutils.cpp:2318`).
  By contrast, `listChildItems` uses `RemoteDirectory::entries` for remote
  folders and `FilePanel::navigatePane` bypasses local probes for them.
- **Impact**: Merely hovering or selecting an otherwise asynchronously loaded
  remote tree folder can block the GUI on slow/disconnected storage. A large
  local folder also incurs a new synchronous scan for its tooltip.
- **Suggested fix**: Use cached remote metadata for permissions and tooltips;
  schedule optional size calculation asynchronously with cancellation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S6-003; S13 remote loader; S18 blocking I/O.

### S6-022 - Trash tooltip dates are guessed from obsolete filename suffixes

- **Severity**: Low
- **Category**: Stale
- **Location**: `src/DirList.cpp:2215` (`listChildItems`)
- **Evidence**: For Home Trash children the code parses an integer between
  the final underscore and hyphen in the item name and formats it as an epoch
  deletion date. Current trash names preserve the original basename with an
  optional `_N` collision suffix (`src/xfeutils.cpp:794`); deletion time is
  stored in `.trashinfo` and read by `xf_readtrashinfo`. Drive Trash is not
  handled by this tooltip branch.
- **Impact**: Normal trashed folders have no deletion date in their tree
  tooltip, while a coincidentally matching original name can show a fabricated
  date unrelated to deletion.
- **Suggested fix**: Use the shared trash-location/metadata reader rather than
  interpreting names.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S1-014; S3-022; S18 Trash presentation consistency.

### S6-023 - The bespoke item-removal function is not used by actual tree deletion

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/DirList.cpp:2719`, `src/DirList.h:166`
  (`removeItems`, `getitem`)
- **Evidence**: The copied removal function takes `TreeItem*`, while FOX's
  nonvirtual `removeItems` takes `FXTreeItem*`. It is not an override.
  Collapse explicitly calls the FOX implementation (`1551`); normal
  `removeItem` and `clearItems` also use FOX's implementation. Whole-tree
  searches find no caller of this overload, and S0 removes its symbol.
  `getitem(char*)` is separately declared without implementation/callers.
- **Impact**: The long copied deletion algorithm and its advertised
  "go back to parent" customization are not the path used by live deletions.
  The analyzer's possible-null-`to` report therefore does not establish a
  reachable production crash.
- **Suggested fix**: Remove the unused overload/declaration, or explicitly
  implement and test the intended selection behavior at the live removal
  entry point rather than maintaining an inert FOX copy.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 `removeItems` null-dereference and unused-symbol leads;
  S6-015; S18 copied FOX APIs.

### S6-024 - Renaming a top-level trashed folder discards its restore metadata

- **Severity**: Medium (initially High; downgraded after review)
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:4452` (`onCmdDirMan`, Rename branch)
- **Evidence**: Tree Rename is offered in Trash and its update handler does
  not disable it. The handler calls `File::rename(source, target)`, whose
  successful filesystem-rename path calls `xf_cleanuptrashinfo(source)`
  (`src/File.cpp:2272`). The old payload no longer exists, so its sidecar is
  deleted; neither layer transfers the metadata to the new Trash basename.
- **Impact**: Renaming a trashed folder leaves its data in Trash but removes
  the original-path information needed by Restore.
- **Suggested fix**: Either disable renaming top-level Trash entries or
  transactionally rename the payload and sidecar while preserving the stored
  original path.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded (by independent reviewer, model identifier
  unavailable: High to Medium; renaming items inside Trash is an uncommon
  workflow and the folder stays in Trash). Reviewer also noted that
  `onCmdDirMan` itself calls `xf_cleanuptrashinfo(source)` after a successful
  Trash rename (`4454-4460`), in addition to `File::rename`
  (`File.cpp:2272`); removing the sidecar is deliberate, the defect is that it
  is never moved to the new name.
- **Related**: S4-023; S17.

### S6-025 - Expand Tree follows symlink cycles with no visited-set or limit

- **Severity**: High
- **Category**: Stability
- **Location**: `src/DirPanel.cpp:3302`, `src/DirPanel.cpp:3329`, `src/DirPanel.cpp:3376`
  (`exploreUp`, `exploreDown`, `onExpandTree`); `src/DirList.cpp:2022-2032`,
  `2069-2073` (`listChildItems` symlink and folder-flag handling);
  `src/DirList.h:64` (new items default to `HASITEMS`)
- **Evidence**: Expand Tree recursively expands every child on the GUI thread
  with only a wait cursor. `listChildItems` follows a folder symlink to its
  target and lists it as a folder. Nothing records visited devices/inodes or
  caps depth. Probe on the clean ASan build of the frozen source: a folder
  containing two symlinks to `.` (`a -> .`, `b -> .`), manually expanded
  breadth-first, gave `depth=1..10 nodes=2,4,8,16,32,64,128,256,512,1024`.
  `onExpandTree` on the same folder had not returned after 12 s (timeout; no
  crash). The walk is bounded only by the kernel's limit of about 40 link
  traversals per path (`xf_stat` then fails, `2029-2031`), which is
  effectively unbounded with two or more cyclic links, or one link to a large
  ancestor (for example a Wine `dosdevices/z: -> /`). A single `a -> .` link
  is linear and finishes. `exploreUp`/`exploreDown` also call each other per
  node, so stack depth grows with nodes visited (not verified).
- **Impact**: Expand Tree on a folder whose subtree contains such links
  freezes the whole application and exhausts memory.
  Reachable only through the explicit Expand Tree command.
- **Suggested fix**: Track visited `st_dev/st_ino` pairs (or skip symlinked
  folders), cap depth, and make the walk an explicit-worklist, cancellable or
  incremental operation.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed (by independent reviewer, model identifier
  unavailable).
- **Related**: S6-016 (expand/collapse model); S18 synchronous GUI-thread work.
