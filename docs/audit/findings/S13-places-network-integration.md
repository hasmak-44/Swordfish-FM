# S13 - Places, network and desktop integration

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, from 10:36 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage

- In progress. Scope: `Places.cpp/.h`, `NetworkDiscovery.cpp`,
  `RemoteDirectory.cpp/.h`, `ConnectDialog.cpp/.h`,
  `SystemIntegration.cpp/.h` (8,957 lines).

## Findings

### S13-001 - Hostile HTTP chunk size makes `dechunk` loop forever and grow memory

- **Severity**: High
- **Category**: Stability / Security
- **Location**: `src/NetworkDiscovery.cpp:598-614`; callers `httpBody`
  `747-763`, `httpGet` `765`, `parseMetadataReply` `633`
- **Evidence**: `size` comes from `strtoul(..., 16)` without range checks.
  For a size near 2^64 the guard `position + size > body.size()` wraps and
  passes, `append` clamps to the remaining body, and `position += size + 2`
  wraps backwards. When the size is 2^64 minus the length of its own line
  plus the CRLFs, `position` lands on the same size line again, so the loop
  appends the rest of the body forever. A frozen-object probe ran each case
  in a forked child with a 512 MiB `RLIMIT_AS`, using the body
  `1\r\nA\r\nffffffffffffffec\r\n` + 1000 `x` + `\r\n0\r\n\r\n`:
  `control: returned 5 bytes`, `control: child exit 0 after 0.00 s`,
  `size=ffffffffffffffec: returned 0 bytes`,
  `size=ffffffffffffffec: child exit 0 after 0.00 s`,
  `terminate called after throwing an instance of 'std::bad_alloc'`,
  `  what():  std::bad_alloc`,
  `chunk 1 then size=ffffffffffffffec: child signal 6 after 0.55 s`.
  Reachability: `httpGet` fetches SSDP, Jellyfin and saved UPnP device
  descriptions in `describeDevice` (`1715-1781`) and media pages in
  `media::browse` (`2213-2260`). WSD metadata goes through `fetchMetadata`
  (`1171-1225`). `locationHost` (`1683-1698`) accepts the announcing peer or
  any host on the same IPv4 subnet, and the SSDP NOTIFY listener
  (`1863-1890`) accepts unsolicited announcements. Discovery runs when the
  sidebar Network group is expanded or refreshed, or the network changes
  while it is expanded (`src/DirPanel.cpp:1090-1093,1143,2311,2319-2330`).
  Saved media servers are re-described on every search
  (`describeKnownMedia` `2028-2035`). The work runs on a GTask worker thread
  (`runThread` `1316-1342`), so `std::bad_alloc` aborts the whole helper.
- **Impact**: Any host on the local subnet can make `swordfish-network`
  allocate memory until `bad_alloc` or the system OOM killer stops it.
  Discovery and media browsing then fail. The 12 s helper deadline
  (`DEADLINE_MS` `312`, `run` `2036-2055`) and the GUI's 15 s and 60 s
  timeouts limit only wall time, not the allocation rate, so the machine can
  still come under memory pressure.
- **Suggested fix**: Reject sizes with `size > body.size() - position` (no
  addition), require `position` to move forward each iteration, cap the
  decoded size at `MAX_REPLY`, and add hostile-size cases to
  `tests/network-discovery-regression.cpp`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: S13-002; `tests/network-discovery-regression.cpp:376-449`
  covers only valid chunked bodies.

### S13-002 - Media download trusts the chunk size: out-of-bounds read and unbounded buffering

- **Severity**: Medium
- **Category**: Stability / Security
- **Location**: `src/NetworkDiscovery.cpp:2402-2513` (chunk loop `2492-2510`)
- **Evidence**: `chunk = static_cast<gint64>(strtoull(..., 16))` at `2498`
  is unchecked. For `ffffffffffffffff` it becomes −1, so `chunk + 2` at
  `2506` is 1. For sizes near `INT64_MAX`, `chunk + 2` is signed overflow
  (undefined; negative in practice). Either way the length check passes and
  `store(buffer.data(), chunk)` at `2507` passes a huge `size_t` to
  `write()`, which reads past `buffer` until it faults. Large but valid
  sizes (for example 2^40) make `buffer` keep every received byte in memory
  until the chunk completes or the connection closes, instead of streaming
  to disk. Source evidence only; no runtime probe.
- **Impact**: A hostile or broken media server that the user downloads from
  can make the helper copy heap bytes into the `.part` file. The file is then
  removed on the write error, so the bytes leak only locally. The same server
  can also make the helper buffer an unbounded amount of memory. A large
  legitimate single-chunk response is also held fully in RAM.
- **Suggested fix**: Parse the chunk size as unsigned with an explicit
  upper bound, stream partial chunk data to `store` as it arrives, and track
  the remaining chunk length separately from the buffer.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-001.

### S13-003 - Missing or commented XDG user-dir keys create bogus sidebar places

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Places.cpp:842-852`, used at `886-985`
- **Evidence**: `getXDGDirPath` adds the key length to `contents.find(key)`
  without checking for −1, so a missing key returns a slice from the start
  of the file. Only Desktop checks that the key exists, and only for
  `desktopDirectory`. All six entries (Desktop, Downloads, Documents, Music,
  Images via `XDG_PICTURES_DIR`, Videos) are inserted whenever the result
  differs from home and are shown by `src/DirPanel.cpp:874-883`. A
  frozen-object probe with a standard `xdg-user-dirs-update` header and only
  Desktop and Download keys printed:
  `getXDGDirPath(XDG_DESKTOP_DIR) = "/tmp/audit-s13/probes/fakehome/Desktop"`,
  `getXDGDirPath(XDG_DOWNLOAD_DIR) = "/tmp/audit-s13/probes/fakehome/Downloads"`,
  `getXDGDirPath(XDG_VIDEOS_DIR) = "written by xdg-user-dirs-updat"`,
  `getXDGDirPath(XDG_MUSIC_DIR) = " written by xdg-user-dirs-updat"`.
  The search also matches commented `#XDG_..._DIR` lines, ignores shell
  quoting and escapes, and reads a hard-coded `~/.config/user-dirs.dirs`
  (`892`) instead of `$XDG_CONFIG_HOME`. The `nread` value at `900-903` is
  dead (S0 lead).
- **Impact**: Users with a partial or hand-edited `user-dirs.dirs` see
  sidebar places named like their folders that point to nonsense relative
  paths. Users who relocate their config directory get no XDG places.
- **Suggested fix**: Parse the file line by line: skip comments, match
  `KEY=` at line start, unquote, expand `$HOME`, and skip missing keys. Read
  it from `xdgconfighome`.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: S0 dead-store lead at `Places.cpp:900-903`.

### S13-004 - Removing bookmarks re-reads the registry and reverts unsaved settings

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Places.cpp:1942` (`removeItem`), `1961`
  (`removeAllItems`); `src/foxhacks.cpp:852-913`
- **Evidence**: Both functions call `getApp()->reg().read()` before
  rewriting the bookmarks section and calling `write()`. `FXRegistry::read`
  reloads the files with `mark=true`, overwriting in-memory values that have
  not been saved; keys absent on disk survive. A frozen-object probe printed:
  `after first read: tree_pan_zoom_step=1`,
  `after writeIntEntry (not saved): tree_pan_zoom_step=2 memory_only_key=7`,
  `after second read(): tree_pan_zoom_step=1 memory_only_key=7`.
  Settings that are written without an immediate `write()` include
  `tree_pan_zoom_step` (`src/DirPanel.cpp:5727`) and
  `main_toolbar_zoom_step` (`src/XFileExplorer.cpp:510`). Callers:
  `src/DirPanel.cpp:2008` (Remove bookmark) and `2066` (remove a missing
  bookmark on open).
- **Impact**: Zooming the sidebar or toolbar and then removing a bookmark
  silently reverts the zoom in the registry, and the following `write()`
  saves the old value. The same applies to any other setting that is
  pending in memory.
- **Suggested fix**: Drop the `read()` calls; delete the bookmark keys from
  the in-memory registry and write once.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: S13-007.

### S13-005 - Sidebar scaled-icon cache is keyed by pointers to icons that get deleted

- **Severity**: Medium
- **Category**: Stability / Leak
- **Location**: `src/Places.cpp:111-132`; `src/DirPanel.cpp:810-815,903-913,5736`
- **Evidence**: `sidebarScaledIcons` maps `(source FXIcon*, size)` to a
  scaled copy. It is cleared only by `SidebarTree::clearIconCache`, which is
  called only from `DirPanel::setIconSize` (`DirPanel.cpp:5736`). Every
  bookmark-group rebuild removes items and their owned custom icons
  (`810-815`) and loads new ones (`903-913`). When the allocator reuses an
  address, the cache returns the old scaled icon for a different bookmark.
  Otherwise the entries for deleted icons stay in the cache with their X
  pixmaps. The cache is used whenever the tree icon size is above 16; the
  first-run default is 24 (`src/main.cpp:571`). Source evidence only.
- **Impact**: After bookmarks with custom icons are edited, reordered or
  removed, the sidebar can show another bookmark's icon. The cache also
  grows on every rebuild, leaking server-side pixmaps.
- **Suggested fix**: Key the cache by icon path and size, or store the
  scaled icon on the `SidebarItem` and delete it with the item.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-007.

### S13-006 - Device list polls every second and can run `lsblk` synchronously on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/Places.cpp:1325-1354,1372-1505,1526-1546` (`MTAB_POLL_INTERVAL` `832`);
  `src/xfeutils.cpp:2796`
- **Evidence**: `onMountsRefresh` runs every second. It hashes the mount
  table and lists `/sys/class/block`, `/dev`, `/dev/mapper` and the gvfs
  directory. When anything changes, and also from `onUsbRead` DONE
  (`1263-1272`) and `forgetRemote`, `scan()` calls `xf_unmountedvolumes`,
  which runs `timeout -k 1 5 lsblk` and waits for it on the GUI thread (up
  to about 6 s). Source evidence only.
- **Impact**: Constant background wakeups. The UI freezes while `lsblk` is
  slow, for example with a hanging device or a busy udev at plug-in time.
- **Suggested fix**: Rely on the USB monitor helper and mount-table
  `poll()` events instead of the 1 s timer, and run `lsblk` asynchronously
  with the result delivered by a chore.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-010.

### S13-007 - Hidden BookmarksList creates and leaks custom FXIcons it never shows

- **Severity**: Low
- **Category**: Leak / Prune
- **Location**: `src/Places.cpp:1652-1662,1806-1817,1903-1912,1926,1965,1983-2050`
- **Evidence**: The constructor, `modifyBookmark` and `appendItem` load
  custom icons with `new` for list items. `moveUp` and `moveDown` reload
  every icon. FXList does not own item icons, and `removeItem`,
  `removeAllItems` and the reloads never delete them. The list is a hidden
  model (`src/DirPanel.cpp:652-657`); the sidebar loads its own copies
  (`src/DirPanel.cpp:903-913`). Source evidence only.
- **Impact**: Each bookmark edit or move leaks icons and their X pixmaps
  for no visible effect.
- **Suggested fix**: Stop loading icons into the model list; keep only the
  icon path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-005, S13-008.

### S13-008 - Hidden model lists keep unreachable tooltip, drag-and-drop and popup handlers

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/Places.cpp:1030-1049,1559-1578,1620,2055-2212`;
  `src/DirPanel.cpp:560-580,1516-1518,1698-1890,3078-3290`
- **Evidence**: `PlacesList`, `MountsList` and `BookmarksList` live in a
  hidden frame (`src/DirPanel.cpp:652-657`), so they receive no pointer
  events. Their tooltip handlers, `BookmarksList` drag-and-drop handlers and
  `dropEnable` are unreachable. `BookmarksList::onDNDDrop` duplicates
  `SidebarTree::onDNDDrop` (`726-760`). DirPanel still maps right-click,
  click and update handlers for `ID_PLACES`, `ID_MOUNTS` and `ID_BOOKMARKS`
  (`560-580`). The only programmatic call found is
  `onCmdGotoBookmark` (`DirPanel.cpp:1197`; `XFileExplorer.cpp:5169`). No
  sender was found for `onCmdPopupMenuPlaces/Mounts/Bookmarks`
  (`3078-3290`) or `onCmdGotoPlace/Mount` (whole-tree grep).
- **Impact**: Several hundred lines that look live but are not, which
  mislead maintenance (for example S13-009).
- **Suggested fix**: Remove the dead handlers and map entries, or turn the
  models into plain non-widget data classes.
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-007, S13-009.

### S13-009 - Bookmark edits index the vector with an unchecked current item

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Places.cpp:1764-1862,1922-1930,1977-2050`; `src/Places.h:343-345`
- **Evidence**: `modifyBookmark`, `moveUp` and `moveDown` use
  `FXuint index = getCurrentItem()` as `bookmarks[index]`. `moveUp` checks
  only `index > 0`, which is also true for −1 stored as `UINT_MAX`.
  `removeItem(findItem(name))` can pass −1 to FXList. Current callers set
  the current item first: the sidebar menu (`src/DirPanel.cpp:1224`), and
  the bookmark manager's `bookmarkCommand` (`src/XFileExplorer.cpp:8024-8032`)
  with its buttons disabled by `onUpdMark` when nothing is selected. Source
  evidence only.
- **Impact**: No user-visible crash was found today. Any new caller that
  forgets `setBookmark` gets an out-of-bounds vector access.
- **Suggested fix**: Validate the index against `bookmarks.size()` in every
  entry point and return early.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-008.

### S13-010 - USB monitor restarts forever when the helper is missing, and stop races PID reuse

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Places.cpp:1129-1197`
- **Evidence**: `startUsbMonitor` schedules a retry every 10 s with no limit
  when the helper cannot be started or exits, and logs each failure.
  `stopUsbMonitor` sends SIGTERM and closes the pipe without waiting for the
  child, which leaves a small window in which the PID can be reused before
  the child is reaped. Source evidence only.
- **Impact**: Endless 10 s respawn and log noise in installs without
  `swordfish-network` (for example a partial package). The PID race is
  theoretical.
- **Suggested fix**: Back off and stop after repeated failures, and reap the
  child (`waitpid` with a short timeout, or a SIGCHLD path) when stopping.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-006.

### S13-011 - Minor sidebar and Places issues

- **Severity**: Low
- **Category**: Speed / Broken
- **Location**: `src/Places.cpp:566-638,1398,352,425,1675-1716`
- **Evidence**:
  - `SidebarTree::onExpandItem` lists folders with `FXDir` and
    `isDirectory` on the GUI thread. Collapsing deletes the children, so
    expanding again loses the expansion of grandchildren.
  - The network-mount check (`1398`) knows `cifs` and `nfs` but not `smb3`,
    so `mount -t smb3` shares get the local-drive icon.
  - `draw()` (`352`) and `hitItem()` (`425`) call `sidebarLines` on every
    paint and hit test, even though `wrappedLines()` (`245-261`) caches the
    same result.
  - Legacy bookmark migration (`1675-1716`) silently drops bookmarks whose
    folders do not exist at that moment (for example an unmounted drive),
    and then removes the legacy section.
  Source evidence only.
- **Impact**: Short UI stalls on slow mounts, an inconsistent icon, avoidable
  text measuring on every paint, and possible loss of old bookmarks during
  migration.
- **Suggested fix**: Expand asynchronously, add `smb3`, use `wrappedLines()`
  in `draw()` and `hitItem()`, and migrate every legacy bookmark (marked
  missing instead of dropped).
- **Effort**: M
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-003.

### S13-012 - Quitting drops queued remote downloads silently; `downloadsPending` is unused

- **Severity**: Low
- **Category**: Orphaned / Broken
- **Location**: `src/RemoteDirectory.cpp:967-1006`
- **Evidence**: `RemoteQueue::downloadsPending()` (`1003-1006`) has no
  caller (whole-tree grep). XFileExplorer's quit path does not ask about
  remote downloads, so queued downloads are discarded. Nothing signals the
  running `swordfish-network --download` child on exit (the global `queue`
  at `171` has no destructor). The helper ignores SIGPIPE
  (`src/NetworkDiscovery.cpp:3018`) and progress write errors (`2420-2427`),
  so it finishes the current file in the background. `cancelDownloads` is
  reached only from the progress dialog's Cancel button (`96-100`). Source
  evidence only.
- **Impact**: Users who quit during a media download lose the queue without
  warning, and an orphaned helper continues in the background.
- **Suggested fix**: Check `downloadsPending()` in the quit confirmation and
  cancel (SIGTERM, which the helper handles by removing `.part`) on quit.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-015.

### S13-013 - Remote mount labels decode only `%20`

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/RemoteDirectory.cpp:813-855` (`819`)
- **Evidence**: `mountLabel` and `mountField` take gvfs mount-directory
  fields and replace only `%20` with a space. gvfs also escapes characters
  such as `,`, `=` and `%`. Source evidence only.
- **Impact**: Share and server names with those characters appear with
  `%2C`-style escapes in sidebar labels and window titles.
- **Suggested fix**: Percent-decode the full field (for example
  `g_uri_unescape_string`).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: None.

### S13-014 - Modal dialogs inside the remote queue timer stall other listings

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/RemoteDirectory.cpp:354-511` (`399`, `443-461`, `510`), `515-629` (`623`)
- **Evidence**: `RemoteQueue::tick` re-arms its 50 ms timeout only at the
  end (`510`). The authentication dialog (`dialog.execute` at `461`) and
  `MessageBox::error` in `tickDownloads` (`623`) run modal loops inside the
  tick, so no other listing's pipe is drained while they are open. Only the
  prompting listing is exempt from the 60 s timeout (`399`). Source evidence
  only.
- **Impact**: Leaving a password prompt or download-error dialog open for a
  minute can make other listings fail with "Remote directory loading timed
  out". Their helpers may also block on full pipes.
- **Suggested fix**: Re-arm the timer before opening dialogs, or post the
  dialog through a chore outside the tick and restart the timeout clock of
  all listings after it closes.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: None.

### S13-015 - Cancelling a download can delete a `.part` file the helper did not create

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/RemoteDirectory.cpp:984-1000`; `src/NetworkDiscovery.cpp:2406-2408`
- **Evidence**: The helper creates `destination + ".part"` with `O_EXCL`
  and fails if it exists. `cancelDownloads` unlinks `destination.part` from
  the GUI regardless, including when the helper failed because the file
  already belonged to something else (or had not opened it yet). Source
  evidence only.
- **Impact**: Rare: a pre-existing unrelated `name.part` next to the
  destination can be deleted on cancel.
- **Suggested fix**: Leave removal to the helper's SIGTERM handler, or
  remove the file only after the helper reported that it created it.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-012.

### S13-016 - Media browse paging trusts server counts

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/NetworkDiscovery.cpp:2213-2260` (`2234-2237`)
- **Evidence**: `browse` stops when `returned == 0`, `start >= total` or
  `MAX_OBJECTS` is reached. A server that reports `NumberReturned > 0` and a
  huge `TotalMatches` but returns no `DIDL` items never reaches
  `MAX_OBJECTS`, so the helper keeps requesting pages. Each request has its
  own 15 s timeout, and the GUI kills the listing after 60 s. Source
  evidence only.
- **Impact**: A broken or hostile media server keeps the helper busy until
  the GUI times out, and the listing then fails.
- **Suggested fix**: Stop when a page adds no objects, and cap the number of
  pages.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-001.

### S13-017 - Network credentials are not wiped after use

- **Severity**: Info
- **Category**: Security
- **Location**: `src/RemoteDirectory.cpp:443-500`; `src/NetworkDiscovery.cpp:159-183`
- **Evidence**: The GUI keeps the entered password in `FXString` objects and
  frees it with `clear()`. The helper decodes it into a stack buffer that is
  not cleared. Source evidence only.
- **Impact**: Passwords can stay in freed memory of both processes. This is
  defence in depth only.
- **Suggested fix**: Overwrite credential buffers before releasing them
  (`memset_explicit` or similar).
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S4-001 (password in argv).
