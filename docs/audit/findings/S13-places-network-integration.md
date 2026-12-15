# S13 - Places, network and desktop integration

Baseline: `69b03c20` (0.0.5 RC1). Session: 15 December 2026, 10:36-11:05 UTC.
Audit only: no application, test, build or packaging changes.
Final: **27 findings: 1 High, 6 Medium, 18 Low, 2 Info**.

## Coverage

- Read all scoped files in full: `Places.cpp/.h`, `NetworkDiscovery.cpp`,
  `RemoteDirectory.cpp/.h`, `ConnectDialog.cpp/.h` and
  `SystemIntegration.cpp/.h` (8,957 lines).
- Caller checks: the sidebar build, network refresh and bookmark commands in
  `DirPanel.cpp`; the bookmark manager and history save/load in
  `XFileExplorer.cpp`; registry read semantics in `foxhacks.cpp`; the
  Preferences System Integration page; the `swordfish-command-link` create
  path; and `ComboBox` history insertion.
- `swordfish-network` is installed in `bindir` (`src/Makefile.am:3`), next
  to `swordfish`. `helperPath()` in `RemoteDirectory.cpp` and `DirPanel.cpp`
  looks for it in the executable's folder, which matches.
- Probes ran on a frozen `69b03c20` build in `/tmp/audit-s13`, using linked
  objects and forked children with memory limits, and Xvfb for
  `ConnectDialog`. Results are quoted in the findings. Network discovery was
  not exercised against live hosts.
- S0 leads triaged as noise:
  - `NetworkDiscovery.cpp:200` `sizeof` comes from the `g_clear_object`
    macro.
  - `457` and `698` assign a `substr` prefix back to the same string, which
    is a correct idiom.
  - The `1752` shadowing is a local in a capture-less lambda.
  - `1515-1516` dangling temporaries were already a false positive in S0.
  - GLib casts through `void*` are macro style.
  - `RemoteDirectory.cpp:580` `count < 0` is redundant but correct.
  - The local `download` at `RemoteDirectory.cpp:764` shadows the function
    name harmlessly.
  - `SystemIntegration.cpp:241` widening is a constant `1024 * 1024`.
  - The `1501` cppcheck report is a false positive (cppcheck misparses the
    quoted helper path macro).
  - The `1781` repeated branch bodies are the same error-append pattern.
  - The `applySelection` complexity (`1661`) is noted in S13-022 and
    S13-024.
  - The `Places.cpp:900-903` dead store is part of S13-003.
- Independent review (`code-review` subagent, model identifier
  unavailable; Claude family) received the finding text and the code only.
  S13-001 was confirmed as High with line corrections. S13-002 was confirmed
  in part: the 64-bit out-of-bounds read was disputed, and the 32-bit
  over-read and unbounded buffering were confirmed. Medium was kept because
  32-bit builds are shipped.
- All locations refer to the frozen baseline. "Reproduced" means a
  frozen-object probe; "source evidence" means code reading only.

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
  descriptions in `describeDevice` (`1717-1782`, worker via `runThread`
  `1735`). WSD metadata goes through `fetchMetadata` (`1168-1226`, started
  from `handleProbeMatch` with the replying peer's XAddrs, `1513-1526`); any
  LAN host can answer the multicast Probe. `locationHost` (`1685-1698`)
  accepts the announcing peer or any host on the same IPv4 subnet, and the
  SSDP UDP handler `serviceReadable` (`1806-1879`, call `1835`; NOTIFY
  socket from `listenSsdpNotify` `1883`) accepts unsolicited announcements.
  The separate `--media` helper (`3067`) also dechunks server replies:
  `media::browse` (`2196-2239`) uses `httpExchange` plus `httpBody`
  (`2216-2220`) and `media::list` uses `httpGet` (`2362`), both on the
  helper's main thread. `httpGet` still dechunks after a "reply too large"
  error (`771`); `MAX_REPLY` (`315`, `726`) bounds only the input, not the
  loop. Discovery runs when the
  sidebar Network group is expanded or refreshed, or the network changes
  while it is expanded (`src/DirPanel.cpp:1090-1093,1143,2311,2319-2330`).
  Saved media servers are re-described on every search
  (`describeKnownMedia` `2028-2035`). Discovery work runs on a GTask worker
  thread (`runThread` `1312-1339`), so `std::bad_alloc` aborts the whole
  helper. On 32-bit builds the same attack works with `ffffffec`.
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
- **Verification**: Confirmed (by independent code-review, model identifier
  unavailable; Claude family). The reviewer checked the wrap-around
  arithmetic, confirmed reachability and High severity (an unauthenticated
  LAN peer can crash the helper and exhaust memory; the GUI process
  survives), and corrected the line ranges and the media paths above.
- **Related**: S13-002; `tests/network-discovery-regression.cpp:376-449`
  covers only valid chunked bodies.

### S13-002 - Media download trusts the chunk size: heap over-read on 32-bit builds and unbounded buffering

- **Severity**: Medium
- **Category**: Stability / Security
- **Location**: `src/NetworkDiscovery.cpp:2402-2513` (`store` `2442-2459`,
  chunk loop `2492-2510`)
- **Evidence**: `chunk = static_cast<gint64>(strtoull(..., 16))` at `2498`
  is unchecked. For `ffffffffffffffff` it becomes −1, so `chunk + 2` at
  `2506` is 1. For sizes from `INT64_MAX - 1` up, `chunk + 2` is signed
  overflow (undefined; negative in practice). Either way the length check
  passes and `store(buffer.data(), chunk)` at `2507` converts `chunk` to
  `size_t` and passes it to `write()` (`2446`). On 64-bit builds that count
  is at least 2^63 − 2, so the kernel rejects it with `EFAULT` before
  copying anything; the download fails and the `.part` file is removed
  (`2532-2535`). On 32-bit builds `size_t` truncation can leave a small
  count: for example `8000000000001000` gives a negative `chunk` that passes
  `2506` and becomes a 4096-byte write from a shorter buffer, so heap bytes
  past `buffer` go into the `.part` file. `erase` at `2508` then clamps and
  the download can continue, so the file can be kept. i386 and armhf are
  shipped release targets (`README.md:19`,
  `.github/workflows/portable-release.yml:73-78`). Large but valid sizes
  (for example `7ffffffffffffff0`) make `buffer` keep every received byte in
  memory until the chunk completes or the connection closes, instead of
  streaming to disk; the 60 s socket timeout (`2429`) is per operation, not
  a total limit. Source evidence only; no runtime probe.
- **Impact**: On 32-bit builds a hostile or broken media server that the
  user downloads from can make the helper copy up to a few KiB of its own
  heap into the downloaded file (the helper holds little sensitive data).
  On all builds the same server can make the helper buffer an unbounded
  amount of memory, although it can already fill the disk with an endless
  unchunked reply (`2485-2490`). If the helper is then OOM-killed, the
  `.part` file is left behind, because cleanup runs only on SIGTERM/SIGINT.
  A large legitimate single-chunk response is also held fully in RAM.
- **Suggested fix**: Parse the chunk size as unsigned with an explicit
  upper bound, stream partial chunk data to `store` as it arrives, and track
  the remaining chunk length separately from the buffer.
- **Effort**: M
- **Confidence**: High
- **Verification**: Confirmed in part (by independent code-review, model
  identifier unavailable; Claude family). The reviewer disputed the
  out-of-bounds read on 64-bit builds (`write` fails with `EFAULT` first),
  confirmed the 32-bit over-read and the unbounded buffering, and rated it
  Low, or Medium if 32-bit builds are in scope. They are shipped, so Medium
  is kept; the text above is corrected.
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

### S13-010 - USB monitor restarts every 10 seconds forever when the helper is missing

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Places.cpp:1129-1172,1199-1240`
- **Evidence**: `startUsbMonitor` runs `sh -c "exec <exe dir>/swordfish-network --usb-monitor"`.
  If the helper is missing, the shell exits, `onUsbRead` sees end of output,
  logs `usb-monitor-stopped` (`1227`) and schedules `ID_USB_RESTART` in 10 s
  (`1230`). Start failures do the same (`1135-1137`, `1163-1166`). There is
  no retry limit or back-off. `stopUsbMonitor` (`1174-1197`) sends SIGTERM
  and leaves reaping to the global SIGCHLD harvester, which runs in the event
  loop (`src/main.cpp:647`, `src/XFileExplorer.cpp:4564-4580`), so there is
  no PID-reuse race. Source evidence only.
- **Impact**: In installs without `swordfish-network` (for example a partial
  package), the app forks a shell every 10 s and writes an error-log entry
  each time, for as long as it runs.
- **Suggested fix**: Back off exponentially and stop after repeated
  immediate failures, showing one status message.
- **Effort**: S
- **Confidence**: High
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
- **Location**: `src/NetworkDiscovery.cpp:2206-2239` (`2216-2218`, `2234-2237`; `BROWSE_TIMEOUT_S` `2062`)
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

### S13-018 - Connect to Server history copy overflows its fixed rows

- **Severity**: Medium
- **Category**: Stability / Security
- **Location**: `src/ConnectDialog.cpp:243-280` (`263`, `276`); `src/xfedefs.h:99-105`;
  `src/XFileExplorer.cpp:82-86,3300-3325`
- **Evidence**: `onUpdAccept` copies every combo-box item into the global
  `ServerHistory`/`ShareHistory` rows with
  `xf_strlcpy(row, str.text(), str.length() + 1)`, passing the source length
  as the capacity. Each row holds `MAX_SERVER_SIZE`/`MAX_SHARE_SIZE` (256)
  bytes. A typed name becomes an item when the field issues its command
  (`COMBOBOX_INSERT_LAST`, `src/ComboBox.cpp:238-271`), and the server and
  share fields have no length limit. A frozen-object Xvfb probe added a
  10-character and a 300-character server name through the field's command
  and then ran the update handler once:
  `items=2 row size=256`,
  `ServerNum=2 strlen(row0)=266 strlen(row1)=10`,
  `row0 tail="aaaaaazzz-server"`,
  `row1="zzz-server"`.
  Row 0 lost its terminator and now runs into row 1. A long enough entry at
  a late row writes past the end of the global array.
- **Impact**: A long pasted server or share name corrupts the history that
  is saved on exit (`XFileExplorer.cpp:3300-3325`), and can overwrite
  adjacent globals. Same mechanism as S5-001 and S11-010.
- **Suggested fix**: Pass `sizeof(ServerHistory[i])` (and the share
  equivalent), or keep the histories in `FXString` arrays.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: S5-001, S5-002 (history load), S11-010, S4-014.

### S13-019 - Connect to Server ignores the scheme and path of a pasted address

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ConnectDialog.cpp:195-231` (`200-213`, `222`)
- **Evidence**: The comment says pasted addresses such as `smb://server`
  are accepted. The code removes everything up to `://` and after the first
  `/`, then builds `scheme() + "://" + host + "/" + share` from the Type
  combo box. Pasting `sftp://host/folder` with the default type (SMB)
  therefore opens `smb://host/`. A host that contains `:` (an IPv6 literal
  or `user:password@host`) makes the Port field be ignored silently, and
  IPv6 literals are not bracketed. `DialogBox::onCmdAccept` closes the
  dialog before the address is resolved, so a failed connection does not
  return to the form. Source evidence only.
- **Impact**: Pasted addresses connect to the wrong service or the wrong
  folder without warning.
- **Suggested fix**: When the server text contains a scheme, set the Type
  and Share/Folder fields from it (or reject the mismatch). Bracket IPv6
  hosts and keep the dialog open on failure.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-018.

### S13-020 - Connect to Server rewrites and re-sorts its histories on every GUI update

- **Severity**: Low
- **Category**: Speed / Prune
- **Location**: `src/ConnectDialog.cpp:243-280`
- **Evidence**: `onUpdAccept` is the `SEL_UPDATE` handler of the Connect
  button, so it runs on every GUI update pass while the dialog is open. Each
  time it sets the sort function, sorts both combo lists and copies every
  item into the global arrays. Each field command appends the text again
  (`COMBOBOX_INSERT_LAST`) without removing duplicates, so the in-dialog
  history fills with repeats until the save step deduplicates it
  (`src/XFileExplorer.cpp:3300-3325`). Source evidence only.
- **Impact**: Wasted work on every update and duplicate history entries
  within a session.
- **Suggested fix**: Update the history once on accept, skipping duplicates.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-018.

### S13-021 - System Integration refuses any symlinked directory in HOME or XDG paths

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/SystemIntegration.cpp:144-215` (`openDirectory`), used by
  `openStateDirectory` (`381-430`), `desktopDirectory` (`662-735`) and
  `replaceDesktop` (`1049`)
- **Evidence**: `openDirectory` opens every path component with
  `O_NOFOLLOW | O_DIRECTORY`. A probe linked with the frozen
  `SystemIntegration.o` called `readSelection` with `XDG_CONFIG_HOME` set
  first to a real directory and then to a symlink to it:
  `config=/tmp/audit-s13/probes/ih/real-config readSelection=1 error=""`,
  `config=/tmp/audit-s13/probes/ih/home/.config readSelection=0 error="Cannot safely open directory /tmp/audit-s13/probes/ih/home/.config/swordfish: Not a directory"`.
- **Impact**: Users whose `~/.config`, `~/.local`, Desktop folder or home
  path contains a symlink (common with dotfile managers or relocated home
  folders) cannot read or change System Integration in Preferences. The
  error does not explain that the symlink is the cause.
- **Suggested fix**: Resolve the trusted base directories (`HOME`,
  `XDG_CONFIG_HOME`, `XDG_DATA_HOME`) with `realpath` once, check their
  ownership, and apply `O_NOFOLLOW` only below them. Name the symlink in
  the error.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (reproduced)
- **Related**: S9 (Preferences System Integration page).

### S13-022 - Unrelated integration changes re-run administrator authorization and block the GUI

- **Severity**: Low
- **Category**: Broken / Speed
- **Location**: `src/SystemIntegration.cpp:1172-1200` (`replaceLink`),
  `915-990` (`authorizeLink`), `1661-1819` (`applySelection`);
  `src/Preferences.cpp:4508-4560`
- **Evidence**: Preferences calls `applySelection` when any of the three
  check boxes changes. `applySelection` always calls `replaceLink` for a
  selected command link. For an existing root-owned link in a system
  directory, `replaceLink` calls `authorizeLink("create", ...)` even when
  the path and target are unchanged, and the helper accepts it as a no-op
  (`src/swordfish-command-link.cpp:176-197`). `authorizeLink` forks
  `pkexec` and waits for it with `waitpid` on the GUI thread. Source
  evidence only.
- **Impact**: Turning the desktop shortcut on or off asks for an
  administrator password for an unchanged command link. The main window
  does not repaint while the polkit prompt is open. Cancelling the prompt
  reports a failure, although the desktop change has already been made.
- **Suggested fix**: Skip `replaceLink` when the owned link already matches
  the requested path and target, and run `pkexec` asynchronously.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-021.

### S13-023 - Desktop entry Exec quoting is incomplete

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/SystemIntegration.cpp:749-761` (`execValue`), `795-825`
- **Evidence**: `execValue` escapes `\` and `"` once and doubles `%`.
  The Desktop Entry specification also requires `$` and backtick to be
  escaped inside a quoted argument. String-value unescaping runs before Exec
  unquoting, so a literal backslash needs four backslashes in the file.
  `executableTarget` rejects only control characters. Source evidence only.
- **Impact**: A launcher for an executable path that contains `$`, a
  backtick or a backslash may not start, or may start a different path,
  depending on the desktop's parser.
- **Suggested fix**: Escape `"`, `` ` ``, `$` and `\` for Exec quoting, then
  apply `desktopValue` string escaping to the result, or reject such paths
  with a clear message.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: None.

### S13-024 - Integration state and launchers are rewritten in place

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/SystemIntegration.cpp:464-509` (`487`), `1118-1160` (`1121`), `314-371`, `432-462`
- **Evidence**: `saveState` truncates and rewrites
  `system-integration.state` in place. `replaceDesktop` does the same for
  changed launchers. If the process is interrupted or the disk fills
  mid-write, the state file is incomplete, `parseState` rejects it, and
  `loadState` then refuses every change with "The System Integration
  ownership file is invalid; refusing to alter existing files." Source
  evidence only.
- **Impact**: A rare interruption leaves System Integration stuck until the
  user deletes the state file by hand.
- **Suggested fix**: Write a temporary file in the same directory, `fsync`
  it, and `renameat` it over the target.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-021.

### S13-025 - Command destinations include the working directory and package-managed folders

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/SystemIntegration.cpp:1531-1603` (`commandDestinations`),
  `1363-1400` (`inSearchPath`), `882-886` (`systemCommandDirectory`)
- **Evidence**: An empty PATH element (for example a trailing `:`) or `.`
  is resolved against the GUI process's working directory, so that folder
  can be offered as a "PATH" destination if it is writable.
  `systemCommandDirectory` also accepts `/usr/bin` and `/usr/sbin`, which
  belong to the package manager. A later package that installs
  `/usr/bin/swordfish` would replace the link, and the helper would then
  refuse to remove it. Source evidence only.
- **Impact**: The command link can land in an unexpected folder, or in a
  package-owned folder where it conflicts with later package installs.
- **Suggested fix**: Ignore empty and relative PATH elements, and offer only
  `/usr/local/bin` (and `~/.local/bin`) as system or user destinations.
- **Effort**: S
- **Confidence**: Medium
- **Verification**: Unverified (source evidence)
- **Related**: S13-022.

### S13-026 - Administrator authorization can run a user-owned helper as root

- **Severity**: Info
- **Category**: Security
- **Location**: `src/SystemIntegration.cpp:888-913` (`trustedHelper`), `1486-1510`
  (`commandLinkHelper`), `915-990`; `org.swordfish.root.policy.in.in:18`
- **Evidence**: For portable bundles, `commandLinkHelper` accepts a helper
  owned by the current user (`trustedHelper(bundled, true)`) and runs it
  through `pkexec`. The project's polkit policy covers only
  `@bindir@/swordfish`, so this uses the generic
  `org.freedesktop.policykit.exec` action. Source evidence only.
- **Impact**: The administrator password authorizes code that any process
  running as the user could have replaced. This is a common pattern for
  portable apps and needs no immediate change, but the trust boundary should
  be documented.
- **Suggested fix**: Prefer the root-owned installed helper, or document that
  portable command links in system folders trust the user-owned bundle.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-022.

### S13-027 - Server history is saved colon-separated, so `host:port` and pasted URLs split on reload

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/XFileExplorer.cpp:3302-3326` (save), `3776-3795` (load);
  `src/ConnectDialog.cpp:200-213`
- **Evidence**: Server and share histories are joined with `:` and loaded
  with `history.section(':', i)`, with no escaping. The Connect dialog
  accepts `server:2222` (it skips the Port field when the host contains `:`)
  and pasted addresses such as `smb://server`, and stores the typed text in
  the history. The duplicate check (`3306-3307`) matches `X:` only for
  `i == 1` and `:X:` otherwise, so repeats of the first entry are not
  detected. Source evidence only.
- **Impact**: After a restart, `server:2222` appears as two entries
  (`server` and `2222`), `smb://server` as `smb` and `//server`, and IPv6
  hosts as several fragments.
- **Suggested fix**: Store each history entry under its own registry key, or
  escape the separator.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S13-018, S13-019, S5-002.
