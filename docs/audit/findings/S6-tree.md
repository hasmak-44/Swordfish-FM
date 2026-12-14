# S6: directory panel and tree

Baseline: `69b03c20` (0.0.5 RC1). Started 14 December 2026, 13:09 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage and verification

- Read `src/DirPanel.cpp` (6,737 lines) and `src/DirPanel.h` (493 lines)
  top to bottom. Checked shared move/trash helpers and normal shutdown.
- `src/DirList.cpp` and `src/DirList.h`: next.
- High findings await this stage's independent reviewer, including instances
  of defects already confirmed in other stages.
- The previous S0 build trees are not present in this Codespace. No build or
  regression suite has been rerun.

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
- **Verification**: Unverified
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
- **Verification**: Unverified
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
- **Verification**: Unverified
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

- **Severity**: High
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:3887` (`onCmdPaste`)
- **Evidence**: The accepted headerless-GNOME fallback adds the first path but
  never sets a default `clipboard_type`. The switch at `3902` dispatches using
  that previous global value. If it is not Copy/Cut, the incoming Paste
  selector remains unchanged and is sent back to `handle`.
- **Impact**: A headerless list can move files after an earlier Cut when a
  copy was intended. The non-transfer-type case can redispatch Paste, although
  the normal Copy Path update state disables the menu. S6-006 can itself
  produce headerless data; this is not limited to hostile external input.
- **Suggested fix**: Parse into a local operation with a validated header or
  an explicit Copy default; dispatch only a validated transfer selector.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S4-004; S6-006; S17.

### S6-009 - Tree Trash moves the payload even if its restore metadata failed

- **Severity**: High
- **Category**: Broken
- **Location**: `src/DirPanel.cpp:4968`, `src/DirPanel.cpp:5000`
  (`onCmdDirTrash`)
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
- **Verification**: Unverified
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
- **Verification**: Unverified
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
