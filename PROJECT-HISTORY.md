# Swordfish FM: project history and recovery guide

Last updated: 15 December 2026; the latest release remains 0.0.5 RC1 (section 3.186).
Latest release (marked Latest on GitHub): `swordfish-0.0.5-rc1`, a release candidate.
Latest stable release: `swordfish-0.0.4`.
Previous stable release: `swordfish-0.0.3`.

**Purpose:** preserve enough history, decisions, architecture and operational
knowledge to resume development if the chat, development machine or temporary
test artifacts are lost. Read this before starting another stage.

This is a reconstructed history, not a verbatim transcript. It uses repository
commits, release notes, saved conversation checkpoints and user test reports.
The earliest recoverable Swordfish commits here date to 2 October 2026.
Some experiments happened between commits, so their exact dates are not asserted.
Historical implementation details below do not override the current code.

## 1. Start here if the conversation is lost

1. Read this file, [README.md](README.md), [RELEASE-NOTES.txt](RELEASE-NOTES.txt),
   and [portable/README.md](portable/README.md). For the agreed extension
   direction, read [the extension discussion](docs/design/extensions.md).
2. Inspect the current branch, commit and both staged and unstaged changes.
   Do not reset or clean the worktree to make it look like a fresh checkout.
3. The latest published release is **0.0.5 RC1** (`swordfish-0.0.5-rc1`,
   section 3.186), marked Latest on GitHub at the user's request. The current
   published stable baseline is **0.0.4**:
   - Repository: <https://github.com/hasmak-44/Swordfish-FM>
   - Development/default branch used for this work: `portable-layout`
   - Release tag: `swordfish-0.0.4`, pointing to `1af7fc12da0a99791b2763abb31e8a06813c88f6`.
   - [Stable release](https://github.com/hasmak-44/Swordfish-FM/releases/tag/swordfish-0.0.4)
   - The previous stable release, `swordfish-0.0.3`, remains published.
   - The earlier [0.0.4 beta 2 prerelease](https://github.com/hasmak-44/Swordfish-FM/releases/tag/swordfish-0.0.4-beta2)
     is recorded in section 3.142.
     Beta 1 (section 3.128) remains published.
4. Treat published releases as locked. Do not move their tags, replace their
   assets, or present local test builds as a new stable release.
5. The **Network discovery section is intentionally hidden**, not accidentally
   missing. Mounted shares and Connect to Server remain available.
6. The native remote loader is a major verified improvement. Do not remove
   `swordfish-network` just because discovery is hidden: its `--list` mode
   provides the fast mounted-share loader.
7. User-confirmed fixes include the portable search warning, child-window
   icons, missing-archivemount guidance and the icon-startup fix (section 3.40).
   Distinguish those confirmations from later changes and the user's new
   reports and the fixes released in beta 2 in sections 3.129-3.142.
8. Before claiming a feature is implemented, distinguish code, automated
   validation, portable validation and the user's real-machine confirmation.
9. For the latest state, read sections 3.180-3.186. Older beta and RC notes are
   historical context, not the current local development status.

This guide was originally added after the frozen RC4 application commit and is
not part of the already-published RC4 source archive. It has since been updated.

## 2. Project identity and working principles

Swordfish FM is a fork of Roland Baudin's Xfe/X11 file manager, with X Win
Commander ancestry. It is a native C++ application using FOX 1.6 and X11,
not a web application. Preserve upstream copyright, attribution and GPLv2
heritage; [COPYING](COPYING) is the license reference.

The project aims for a fast, capable, customizable file manager that works
across desktop environments. The user prefers function over decoration,
careful diagnosis and incremental changes, with real testing between stages.

Important established direction:

- Two independently usable file panes plus a shared sidebar/tree, not a
  literal four-pane Q-Dir clone.
- Each pane has its own tabs, navigation and footer/status area.
- Separate address bars by default; an optional common address bar follows
  the active pane.
- Keep portable operation working throughout development.
- Prefer small repo-native C++ changes over framework rewrites.
- Do not replace working behavior based only on visual resemblance to another
  file manager.
- External desktop applications are the desired direction for content handling.
  Complete removal of the legacy companion applications has **not** happened.
- Long-term Wayland/cross-platform ambitions were discussed, but no such port
  has been delivered and Rust is not a requirement.
- Preserve the approved Open With design and user settings.
- The user has often requested discussion before a new test build. Confirm
  scope when requirements or release choices are ambiguous.
- Build-retention preferences changed with disk pressure: first retain
  comparison builds, later keep only the latest local bundle when necessary.
  Do not apply either instruction as blanket permission to delete artifacts.
- Test builds (from 3 December 2026): deliver only the portable `.tar.gz`
  (no `.deb` or `.zip`), name it by build date and time
  (`0.0.4+test.YYYYMMDD-HHMM`), not by commit hash, and offer it through a
  private forwarded Codespace port; VS Code Explorer downloads did not start.

## 3. Chronological history

### 3.1 Initial rebranding and recovery: 2-6 October

Early commits rebranded Xfe to Swordfish FM, changed application/config/help
names and desktop entries, added the logo/banner and credits, and introduced
the 0.0.1 version. Later icon/install experiments included a 0.0.2-labeled
attempt. That label is historical; it is not the current release progression.

The user reported breakage affecting both Xfe and Swordfish after earlier
changes. Development returned to a known working 0.0.1 baseline, associated
with the recovery branch `swordfish-0.0.1-fixed`. The portable work then moved
to `portable-layout`, which became the working/default branch.

Key surviving commits:

| Commit | Milestone |
|---|---|
| `bd3ed32` | Initial Xfe-to-Swordfish rebrand |
| `9a61c7f` | Version set to 0.0.1 |
| `aa8792b` | Restored fixed Swordfish 0.0.1 baseline |
| `3110b77` | Added isolated portable Linux bundle |

The reset/recovery predates the detailed retained chat checkpoints. Do not
invent a complete account of the failed experiments.

### 3.2 Portable distribution, small-screen UI and downloads

The portable package became a relocatable AppDir-style folder launched through
`AppRun`, with sidecar user data rather than a system-wide installation.

Early portability/UI work included:

- Scrollable Preferences and About text for small screens.
- Better dialog sizing while preserving full message-box text.
- Cleanup of user-visible Xfe branding without removing upstream credits.
- Correct `swordfish` launches for new windows/root windows.
- A GitHub Actions portable build workflow.
- Fixing output permissions by creating the host bind-mount directory before
  a non-root container writes into it.

The user wanted a normal browser download, not an installer requiring GitHub
CLI, Python/Tk or additional download tools. A CLI installer and a Python
download helper were tried, then superseded by browser instructions.

GitHub Pages was configured to publish a single portable ZIP rather than
uploading the entire AppDir tree as Pages content. The user confirmed the
download worked. Later numbered releases became the durable distribution
reference. A mutable Pages URL must not be assumed to identify a particular RC.

Representative commits: `103bede`, `ef468e6`, `6cf61fe`, `db5f290`, `8a5196a`.

### 3.3 Branding icons and Deepin portability

The user selected two branding masters:

- Dark-blue folder for launcher/general application branding.
- Blue circle for running-window, dock/panel/tray-style identification.

Masters are in [icons/branding/masters/](icons/branding/masters/). Raster
sizes from 16 through 1024 pixels and scalable hicolor entries were generated.
The scalable assets embed raster artwork; they are not newly drawn vectors.

FOX big/mini icons alone did not consistently identify running windows.
Investigation included `WM_CLASS`, `WM_HINTS` and `_NET_WM_ICON`. Publishing
the circular `_NET_WM_ICON` helped resolve the dynamic task/window-button
icon issue. The user confirmed the circle in the relevant MX panel modes.
Do not rename internal FOX identity merely to change an icon; that can affect
settings and window matching.

Deepin testing exposed:

1. Unquoted launcher exports failed when the extracted path contained spaces.
2. Directly running a bundled binary bypassed its environment setup and could
   fail on missing OpenGL libraries.

The launcher was quoted correctly. Generic GLVND dispatch libraries
`libOpenGL.so.0` and `libGLdispatch.so.0` were bundled, while host graphics
drivers remained external. Portable path-with-spaces checks passed.

Key commits: `c7d72a0`, `18f5748`, `715f57a`.

### 3.4 Root launches, application routing and persistent logs

Portable root launches initially authenticated but did not show a window.
The command was bypassing `AppRun`, and PolicyKit removed X display
authorization. Routing through `AppRun` and forwarding the needed X11
display/authorization variables fixed the tested pkexec path. That did not
prove every sudo or administrator path on every desktop.

Legacy executable names and companion-app defaults also caused failures.
Swordfish program names and Xfe compatibility aliases were added.

Application-opening behavior went through several experiments:

- Global system applications versus internal applications.
- A later three-way system/internal/custom preference.
- Investigation of apparently missing text associations.
- A registry fix to load bundled defaults before user overrides.
- Eventual movement toward system defaults plus explicit Swordfish-local
  overrides rather than global mode rewriting.

These stages are history, not instructions to reintroduce obsolete modes.

Persistent categorized logging replaced unreliable ad-hoc diagnostics.
Categories are application, UI, file operations, settings and errors.
The intended detail level is semantic actions, paths and outcomes, not raw
keystrokes, passwords or pointer movement. Logging is explicitly instrumented;
it is not automatic coverage of every action.

### 3.5 System icon themes, language and color-theme sharing

System icon support maps freedesktop theme names to Swordfish's internal icon
names using [icons/system-icon-map.txt](icons/system-icon-map.txt).
SVG icons are converted using bundled `rsvg-convert`, cached once per selected
theme, and displayed through the existing FOX image path.

An initially blank conversion dialog was replaced with a message, progress
bar and estimated time remaining. Coverage varied by theme; early tests found
strong coverage for Papirus and several other themes, not universal completeness.

The Language setting was added with a system-default choice and available
translations named in their own languages. A restart bug retained the previous
`LANGUAGE` value after choosing System default. Remembering/restoring the
original environment fixed that sequence.

Custom color themes became importable/exportable as `*.swordfish-theme`,
containing a name, tip and 12 color values. Imports validate fields and handle
name clashes. Upstream copyright/help attributions were retained.

Commit `4778969` records the icon/language/theme-sharing milestone.

### 3.6 Archive folders, FUSE refresh and context commands

The user supplied working archive-folder scripts using host `archivemount`.
Some apparent copy/move delays were actually stale file lists: FUSE mounts
did not change parent directory modification times as the scanner expected.

Changes included:

- Temporary boosted refresh after scripts/mount operations.
- More frequent FUSE rescans.
- Selecting/revealing newly created entries.
- Archive-folder icons and type labels.
- Built-in Open as Folder / Close Archive Folder context actions.
- Host command lookup/environment handling for `archivemount` and unmounting.
- Refusing to mount over a nonempty folder and using read-only mode when needed.
- Moving panes/tree out of an archive before unmount/save.

The user confirmed the archive-folder workflow. Commit `359eb4d` records
this stage. Archive editing remains dependent on host support and archive
format capabilities; do not promise every format is writable.

A child-signal bug in the mount-command wrapper was discovered and fixed much
later in Test5; see section 4.

### 3.7 Independent panes, expandable Details folders and bookmarks

Q-Dir screenshots informed discussion, but the user explicitly chose two panes
plus a tree. Each pane was treated as an independent asset.

Implemented:

- Expandable folders in Details view, indentation and hierarchical sorting.
- Right/Left keyboard expansion, directory symlinks and nested operation paths.
- Expansion memory across refresh and revisiting a directory.
- Correct containing-folder targets for drops on nested file rows.
- Cleanup of a definite drag/drop busy-cursor leak.
- Per-pane Back/history/Forward/Up, Home/Root/Desktop and address controls.
- Breadcrumb/editable-path toggle, Ctrl+L, Enter and Escape behavior.
- Per-pane scrolling tab bars, close/reorder controls and visible `+`.
- Blank tab-bar space actions and active-pane routing of global commands.
- Independent saved/restored left/right tabs, with migration of older shared tabs.
- Address -> tabs -> file list -> footer ordering.
- Optional common address bar, mutually exclusive with separate pane bars.
- Pencil placement to the left of the address, grouping separators and clearer
  pane/address borders and splitters.
- Left/Top and Right/Bottom menu terminology.
- Theme-derived bar shading.
- Bookmark management and named tab groups.
- Preserving pane/tab/active-state across preference restarts.

Early arrow logic probed every child for emptiness. That was later recognized
as a serious remote-performance problem and replaced with lazy detection.

### 3.8 Open With, file chooser and manual remote navigation

Open With first gained installed desktop applications alongside recent custom
commands. Shared desktop-entry handling covers localized names, command
placeholders, host XDG paths and filtering of unsuitable entries.

The browse dialog gained Recent, Places and Devices, including common
directories, bookmarks, recent host desktop locations and mounted storage.

Manual remote navigation/Connect to Server work is distinct from discovery.
SMB URI/share-picker workflows were developed using host GIO/GVFS. Already
mounted shares were visible under Devices even while server discovery failed.
Do not equate "Network discovery does not work" with "SMB browsing is absent."

The approved later Open With design uses a searchable grouped application
list, icons, custom command, keyboard filtering and an unchecked-by-default
option to remember a Swordfish-local extension association.

### 3.9 RC1, executable regressions and RC2

RC1 was published at `b041ce1`, then superseded after executable/application
and terminal regressions. Numerous `executable-fixN` bundles were intermediate
tests, not separate stable releases.

Important lessons and fixes:

- Executable programs must not be treated as ordinary text documents.
- Scripts must respect their shebang/interpreter rather than forcing Bash
  scripts through `sh`.
- No automatic chmod or automatic elevation after permission errors.
- Runnable JAR handling was tested with a standalone installer.
- A tinyMediaManager JAR failed outside Swordfish too; its supplied Bash launcher
  was required. This was not proof of a generic JAR-launching defect.
- Wine/MSI and managed Mono handling were considered in the shared classifier.
- Host applications need host libraries/XDG settings, while bundled tools must
  remain available where appropriate.
- Old-glibc containers must never link copied host object files.
- Terminal actions need the actual current directory and terminal-specific
  command argument syntax, not just a generic `-e`.
- Desktop-default terminal selection and explicit local overrides were added.
- Application errors and missing saved apps must remain visible.
- Settings Cancel must not commit pending choices.
- MIME discovery must not interpret absent bundled MIME metadata as proof
  that no desktop application is configured.

RC2 was committed as `40d7a37` and published after explicit user approval of
the tested intermediate implementation. The earlier roadmap contained later
agreements that were not all included in RC2. RC1 binary publication was
withdrawn during that process; its historical source tag remained.

### 3.10 RC3 and the corrected sidebar/view redesign

Commit `3889182` published RC3 with expanded-folder sorting corrections,
editable-address/tab preservation, Open With improvements and initial sidebar,
preview and discovery work.

Dragging from GTK archive managers initially failed because they used
`XdndDirectSave0`, not ordinary URI drops. Direct Save support was added to
file-list and tree targets, with destination/name validation. The user
confirmed File Roller and Engrampa drag-out worked.

Preferences had taken 45-60 seconds on the user's machine. Repeated per-MIME
subprocess queries were replaced with direct host XDG defaults parsing and
installed-app lookup. Focused local timing became milliseconds, which is not
the same as a full real-machine benchmark.

Slate Blue became the fresh-install fallback, preserving saved colors.

RC3's initial sidebar interpretation was wrong: the user wanted one ordinary
hierarchical Places tree, not stacked independently scrolling sections.
The corrected design retained Places and Tree tabs, used hidden existing
models for persistence/device polling, and added nested folder expansion,
shared scrollbars and remembered root collapse state.

Previews were corrected to use the actual selected pathname and became a
dismissible bottom overlay on either sidebar tab, with scrolling clearance.
Bounded text and regular-file/selection guards were included.

The final view agreement superseded big/small-icon and fourth-view proposals:

- **Details, Icons, Thumbnails** are three distinct per-tab views.
- Zoom is shared across both panes and all tabs, with bounded steps/reset.
- Zoom does not scale UI fonts or the sidebar tree.
- Icons use compact row-major cells without decorative unselected tiles.
- Thumbnails use equal cells, subtle shading and thin borders, proportional
  image fitting, folders first and ellipsized names/full-name tooltips.
- Files without usable previews are omitted from Thumbnails, not shown as
  placeholder tiles. Other views still show ordinary files.

### 3.11 Preview engines and host GIO isolation

The user approved images, SVG, PDF and video stills despite the larger bundle.
A separate asynchronous `swordfish-preview` process now generates bounded PNGs:

| Content | Engine |
|---|---|
| Raster images | GdkPixbuf |
| WebP | libwebp |
| SVG | librsvg |
| First PDF page | Poppler GLib/Cairo |
| Video still | ffmpegthumbnailer/FFmpeg |

FOX remains the GUI and displays generated PNGs; it is not the source decoder.
The queue/cache supports priority, invalidation and resource/time limits.
These limits are reliability controls, not an OS security sandbox.

Loading modern host GVFS modules into bundled older GIO caused ABI problems.
The portable GUI uses an isolated module directory; host commands restore
the host environment; the preview worker uses local VFS.

Discovery also gained a dedicated host-GIO helper. On an unmounted SMB browsing
root it attempts anonymous browsing-root activation and one retry, not mounting
user shares or collecting passwords. Lifecycle tests passed, but the user still
could not discover their network. Full discovery was not established.

### 3.12 Remote performance investigation and the Test1-Test5 sequence

The critical user report was a long freeze opening an already mounted SMB share,
sometimes apparently affecting the desktop/taskbar/dock. Details expansion
was suspected.

1. **Share Freeze Test1:** removed eager child-directory opening merely to draw
   expansion arrows. Released/flushed pointer grabs before slow navigation and
   expansion. This improved behavior but did not solve loading speed.
2. **Large Folder Test2:** reused metadata, avoided repeated stat calls and
   started busy feedback earlier. Local latency simulation improved, but the
   user's 793-folder directory still took about 19.3 seconds.
3. **Expansion Diagnostics Test3:** instrumented actual metadata/access timings,
   cached user/group names within listings, and covered more triangle cursor
   paths. Real logs showed roughly 20 seconds with about 9.7 seconds in lstat
   and 9.6 seconds in access, then about 10 seconds on later metadata-only scans.
4. Further user measurements were 31.84 seconds for expansion and 30.61 seconds
   for double-click, with busy feedback ending too early. Caja took 2.32 seconds
   for the comparison procedure.
5. The user supplied Caja source. Its async GIO enumeration, batches of 100,
   returned metadata, cancellation and queued UI updates informed the design.
   Swordfish did not import GTK/Caja architecture wholesale.
6. **Native Remote Test4:** added a host-GIO asynchronous helper, shared snapshots,
   progressive batches, cancellation and main-thread FOX updates across Details,
   Places and Tree. The user's first 31.14-second report was corrected: they
   had accidentally launched the old build. The actual new build appeared to
   load in under three seconds, then passed expansion and other-location tests.
7. User logs subsequently recorded the 793-entry native listing at **929 ms**,
   with later refreshes **219-358 ms**. These are logged loader times, not a
   claim of exact end-to-end UI timing or a controlled Caja benchmark.
8. Test4 later displayed idle timeout dialogs after archive-folder use.
   The separate lifecycle defect is explained next.
9. **Native Remote Test5:** fixed that lifecycle defect. The user confirmed
   fast browsing, archive open/close and over five minutes idle without warnings.

### 3.13 Post-RC4 SMB discovery research and diagnostic: 18 October

This work is after RC4 and does not change the frozen application. The rule
agreed with the user was to reuse proven approaches, cover Linux and **all
Windows versions**, solve discovery before mounting, and never mount
automatically, enable SMB1 or weaken authentication.

1. **Source study** of Caja, Thunar, Pnethood (Puppy) and Smb4K, both the
   installed 3.1.7 and a 4.0.80 development snapshot:
   - Caja and Thunar browse GVFS `network:///` and follow
     `standard::target-uri`. Swordfish's old helper enumerated only `smb://`.
   - Pnethood uses `nbtscan`, `smbclient -L` and `mount.cifs`.
   - Smb4K uses DNS-SD, optional WS-Discovery with a WS-Transfer metadata Get,
     and `mount.cifs` through a KAuth helper.
   - Smb4K allows a **named user with an explicitly empty password**, and uses
     guest only when the username is empty. The user's Windows 7 machines rely
     on this, so a blank password must not be treated as guest. This is
     relevant later, for mounting.
2. **Standalone diagnostic** `portable/network-discovery-diagnostic.py`, with
   offline tests in `tests/network-discovery-diagnostic-test.py`:
   - It runs three methods concurrently: host GVFS (`network:///`,
     `dns-sd://local/`, `smb:///`), IPv4 WS-Discovery and NetBIOS
     (`nmblookup`).
   - Follow-up checks: a WSD metadata Get on the replying address only, and a
     TCP-connect-only check of port 445.
   - Usage and safety limits are documented in
     [portable/README.md](portable/README.md).
3. **Live results** on the user's LAN (MX-RYZEN, 192.168.1.106, wlan0):

   | Machine | GVFS (Caja/Thunar) | NetBIOS | WS-Discovery | TCP 445 |
   |---|---|---|---|---|
   | MX-HP (Linux, 192.168.1.102) | yes | yes | no | open |
   | MX-RYZEN (this computer) | yes | yes | no | open |
   | DELL-740 (Windows 7, 192.168.1.104) | **no** | **no** | **yes** | open |

   - Windows 7 answered WS-Discovery in 2.06 s, on an old machine over a slow
     network, without needing the retry.
   - Its probe reply had no name. The metadata Get (0.24 s) returned
     `DELL-740/Workgroup:MAKHLOUF`.
   - This explains why Caja and Thunar miss Windows machines while Smb4K and
     Pnethood find them.
   - Windows 10/11 has **not** been tested yet.
4. A fixed bug: the GVFS DNS-SD scheme is `dns-sd`, not `dnssd`.

### 3.14 RC5, tester reports and the RC6 cycle: 18-23 October

**RC5** (`swordfish-portable-0.0.1-rc5`, commit `0dc2a35`, 18 October) shipped
the SMB share browsing and mount/unmount lifecycle described in section 9.
It still embedded version `0.0.1-rc4` because `configure.ac` was not bumped.

On 23 October a photographer tester's report arrived (tab drag to Bookmarks,
mount buttons, About version/links, duplicate shares, false `udisksctl`
error, stale device rows, long network labels, thumbnail sort headers, tabs
not restored, and folders listing only some of their files).

- **Incomplete listings:** fault injection showed that silent `lstat`
  failures drop entries and a `readdir` EIO yields a partial list without
  an error. The tester's folder could not be reproduced. A GitHub
  prerelease `swordfish-rc5-listing-diagnostic-1` (TEST ONLY; its
  `LISTING-DIAGNOSTIC.md` instructions ship in that archive) logs
  every entry when `SWORDFISH_LISTING_DIAGNOSTIC=1`. **Closed on
  25 October as a false alarm:** the tester had compared two folders with
  similar names but different contents. No listing bug was found. The
  trace code was later committed behind the log level setting (section 9.0).
- **Tabs not restored** (`bb7a3d4`): accepting Preferences re-read the
  registry before saving custom themes, discarding the dialog's changes, so
  users with custom themes could never enable "Restore tabs". `saveConfig`
  now re-reads `xferc`, not the `swordfishrc` defaults copy.

The user then gave a to-do list, grouped as: 1 tabs/bookmarks, 2 visibility,
3 network names, 4 file list, 5 settings/themes, 6 About/version,
7 big features. Commits on `portable-layout` (all by hasmak-44 with a
Copilot co-author trailer):

| Commit | Change |
|---|---|
| `4704b38` | Tab drops on sidebar Bookmarks from either pane and onto an empty folder; tab menu "Add to Bookmarks" / "Bookmark All Tabs as Group"; groups shown as "name (group)" with Open/Rename/Remove; drag tab onto tab to reorder; active tab tint and minimum width; hover dragged files over a tab for 2 s to switch, drop on a tab to copy/move/link. |
| `4011f35` | Accent strip on the active pane, bordered sidebar without the "Folders" row, sidebar highlights the active tab's folder (or nearest visible parent; `smb://` highlights its host). |
| `7671157` | Hide `ADMIN$`, `IPC$`, `PRINT$`, drive `C$` shares and Samba "nobody"; remember discovered computer names (`[NETWORK NAMES]`) and use them in tabs, labels, address bar and title. |
| `8649e77` | Version `0.0.1-rc6`; Swordfish FM copyright beside the retained Xfe notice; regenerated autotools output. |
| `dcb4650` | Type-to-find also matches rows inside expanded subfolders (it compared the stored `tv/Show` label). |
| `d913800` | Background folder sizes and item counts in Details; "Folder Sizes" panel submenu; status bar "X free of Y", selected folder size/counts, multi-selection totals. |
| `d03ea17` | Size on disk (allocated blocks, hard links once, other filesystems skipped); sorting by Size sorts folders by size or count depending on the display mode (still-counting folders last); mode also in Preferences > File List. |
| `05d8d80` | Panel path editor sometimes did not appear (path row not marked for layout); most visible in the top/left panel. |
| `5ea3bca` | Inline rename: F2, Rename menu, or slow second click on the only selected name; extension left unselected; Enter/click away renames, Escape cancels; multiple selections still use the dialog. |
| `d85ad73` | Icons view shows image previews while still listing every file (Preferences > File List > Previews option); Thumbnails view shows only previewable files and the status bar says how many are hidden; LibRaw extracts embedded previews of CR3, CR2, NEF, ARW, RAF, ORF, RW2, PEF, DNG, SRW with camera rotation; visible items jump the preview queue. The portable build compiles LibRaw 0.21.5 from a pinned tarball. |
| `7103fe4` | Thumbnail loading no longer jumps: full list and scrollbar appear at once, previews replace icons in place (visible first) instead of a full rescan every second, no scroll-to-top; pending files stay listed and are dropped from Thumbnails view only if their preview fails. |

Decisions recorded with the user:

- Folder size display options are None / Item count / Size on disk / Both.
  Sorting by size uses size whenever size is shown, otherwise item count.
- Thumbnail placeholders are deferred: the photographer tester warned that
  hiding RAW or sidecar files is risky (users move contents and delete the
  folder). Icons-view previews were chosen instead, keeping every file visible.
- When the user attaches the `AUTHORS` file with a message, ignore it.
- The user prefers short replies and plain-text questions (pop-up question
  forms cover their view).

### 3.15 Log level, RC6 bug list and the remount fix: 25 October

- `e72535f` recorded the listing false alarm. `2104a96` added the log level
  setting (section 9.0). Both are pushed. The exact committed tree builds with
  `./autogen.sh && ./configure && make`; building with the checked-in
  `src/Makefile.in` fails to link (`Preview::shutdown`) because that file is
  stale. This predates the log level work.
- The `swordfish-rc5-listing-diagnostic-1` prerelease and its tag were
  deleted at the user's request. The obsolete uncommitted
  `portable/LISTING-DIAGNOSTIC.md`, `portable/run-listing-diagnostic`, their
  two packaging lines and the README link were deleted on 25 October.
- Codespace disk was 91% full. Removed 9 old Copilot CLI versions from
  `~/.cache/copilot/pkg/linux-x64` (kept the 2 newest), the plain Debian
  Docker images (kept `swordfish-portable-builder`) and the cpptools cache;
  now about 85%. Memory is also tight (8 GB): several stale VS Code extension
  hosts stay alive after reconnects, so `make -j$(nproc)` gets killed. Use
  `make -j1` in scratch builds, or restart the codespace.
- The original long chat (session `1c1cc868…`, 38 checkpoints, about 690 MB
  of events) was too large to restore and was deleted on 25 October, after the
  user downloaded `Swordfish-before-detachment-backup.tar.gz` (the pre-detachment
  repository backup; sha256 `770aba97…16611`) and confirmed it extracts. Its 38
  checkpoint notes were kept in the current session folder:
  `~/.copilot/session-state/e0acc086-d9c4-4a30-a2ec-10767b8e7db5/files/old-chat-1c1cc868-checkpoints/`.

**RC6 bug list from the user** (`Bugs.txt`, 25 October). Agreed plan: fix
them in a bundle and build one test package at the end.

| # | Area | Report | Status |
|---|---|---|---|
| A1 | Devices | Mount/unmount buttons do nothing | **fixed** |
| A2 | Devices | Shares mounted twice or remounted at random | parked: not reproducible |
| A3 | Devices | Drive unmounted elsewhere stays in the sidebar until restart | **fixed** |
| A4 | Devices | Unmount fails: udisks `DeviceBusy`, "target is busy" | **fixed** |
| A5 | Devices | After unmounting in Swordfish and remounting in Thunar, the drive is listed but "Folder ... doesn't exist" until restart | **fixed** |
| B1 | Network | Windows server without a password not accessible (check how smb4k does it: guest first) | **fixed** |
| B2 | Network | Connect to Server button, Shift+F5 and File menu do nothing; reuse the discovery/address-bar method | **fixed** |
| B3 | Network | Sidebar and title bar show full paths; want `share@server` (tab label already done) | **fixed** |
| C1 | About/Help | About shows the wrong version; links in About/Help body text are not clickable (incl. GitHub Issues) | **fixed** |
| D1 | File list | Inline rename and panel-to-panel drag erratic (selection lost?) | **fixed** |
| D2 | File list | No auto-scroll when dragging to an item out of view | **fixed** |
| D3 | Tabs | Drag-hover tab switch: make it 1.5 s; the switched tab opens empty for about 2 s | **fixed** |
| E1 | Settings | Remove the thumbnail size setting (replaced by zoom) unless it still does something | **fixed** |
| E2 | Address bar | Right-click menu while editing lacks Copy/Paste | **fixed** |

User's scenario for the device bugs (USB HDD "My Passport 4", `/dev/sdc1`,
ntfs3, automounted by Thunar at `/media/Hassanein/My Passport 4`):

- Unmounted in **Thunar**: the drive disappears from both programs. Normal
  (Thunar also powers off/ejects it).
- Unmounted in **Swordfish**: it leaves the Swordfish list but stays greyed
  out in Thunar. Swordfish runs plain `umount` (`PROGS/unmount`, default
  `DEFAULT_UMOUNTCMD`), which bypasses udisks. After remounting from Thunar
  (same folder name), Swordfish listed it but said it doesn't exist until
  restarted.

**A5 cause and fix:** `xf_stat`/`xf_lstat` in `src/xfeutils.h` return -1
without calling `stat` for a mount point marked "down" in the global
`updevices`. When the folder vanished during the 5-second `mtdevices` window,
a check marked it "down", and `updevices` is only rebuilt every 300 s. The fix
drops the cached state when a mount point appears or disappears in
`DirList::onMtdevicesRefresh` and `FileList::refreshMtdevices`, and after any
mount/unmount command in `File::mount`. Changed: `src/DirList.cpp`,
`src/FileList.cpp`, `src/File.cpp`. Compiled in a scratch build; not yet
tested on the user's machine.

**Planned next for the device group:** unmount `/media` and `/run/media`
drives with `udisksctl unmount -b <device>` (and offer Eject / power off),
so Thunar stays in sync; move tabs and panels inside the drive to Home before
unmounting (avoids "target is busy"); then A1-A3.

**RC6 bug bundle (committed together, 25 October).** All items above are
fixed except A2 (parked: the user could not reproduce it).

- **Devices (A):** `/media` and `/run/media` drives unmount through
  `udisksctl` (Eject only for hotplug drives), panels inside a drive move to
  Home first, a busy message names the cause, the Mount/Unmount buttons work,
  and the sidebar drops drives unmounted elsewhere (`xf_hashfile` fix, see
  `tests/folder-expansion-regression.cpp`).
- **Settings/address bar (E, extra):** thumbnail size setting removed (zoom
  replaces it); right-click menu on the path editor (Cut/Copy/Paste, Paste and
  Go, Select All). The "common address bar" option and its code were removed
  at the user's request; Ctrl+L opens the panel path editor. The freed space
  is reserved for a future custom toolbar.
- **About/Help (C):** body links are clickable (`LinkText` in
  `MessageBox.cpp`) and readable on dark themes.
- **Tabs (D3):** drag-hover switch after 1.5 s, the list is redrawn at once.
- **File list (D1, D2):** slow-click rename no longer depends on list focus
  or `current`; it arms anywhere in the Name cell (list/mini-icon modes) and
  only in the active panel; `FileList::setDirectory` no longer resets the
  current item when the folder is unchanged. Drop targets restore the hovered
  folder's selection. A drop-scroll timer (`ID_DROP_SCROLL_TIMER`) scrolls the
  list while dragging near its top/bottom edge.
- **Network (B):** guest access tries anonymous, then user `guest` with an
  empty password (smb4k style) in both `resolveNetworkPath` and the share-list
  helper (`NetworkDiscovery.cpp`), before asking. Connect to Server was
  simplified at the user's request to Type (SMB, SFTP, FTP, FTPS, WebDAV,
  WebDAV HTTPS), Server, Port (0 = standard) and an optional share/folder; it
  builds the address and hands it to `FilePanel::resolveNetworkPath`, so the
  server asks for the login. SMB without a share opens the server tab. The
  login prompt leaves Domain blank; `WORKGROUP` is only sent internally.
  Window title and sidebar show `share@computer` / `user@host`
  (`RemoteDirectory::mountLabel`, `titlePath`).
- Not tested against a real server (no SMB/SSH in the codespace).
- Bundle committed as `5f0949d`. **RC6 Test 2** package
  (`Swordfish-RC6-Test2-Portable.tar.gz`, sha256 `f9631d43…49951`) was built
  with `./portable/build-portable.sh` from a clean `git archive` of
  `5f0949d`; it runs and reports `0.0.1-rc6`. It was **not** published on
  GitHub: the user downloaded it through a temporary codespace port link,
  which was then stopped and the copy deleted. Rebuild from `5f0949d` if needed.
- Clean-up the same night: deleted the uncommitted listing-diagnostic files
  (`b084062`); deleted the local RC5 release files from `build/` (all four are
  on the RC5 GitHub release) and `build/discovery-diagnostic`, keeping the
  user's notes `build/road map.txt` and
  `build/Swordfish-LinuxQuestions-announcement.txt`. Committed `AGENTS.md`,
  `.github/copilot-instructions.md` and the portable README device section
  (`96f0c80`). Still uncommitted on purpose: `.vscode/`, `install-swordfish.sh`
  (unreviewed), the downloaded repo zips and generated autotools/po files.

### 3.16 RC6 Test 2 feedback and network mount reuse: 26 October

The user downloaded and extracted the Test 2 portable bundle, then supplied
an updated `Bugs.txt` through MEGA on 26 October. The prior "fixed" statuses
describe implementation, not successful validation on the user's machine.
The new report reopens the following items:

- Mount is disabled and Unmount is unavailable for some mounts.
- SMB shares sometimes mount twice after entering a password; cancelling
  the prompt can leave a single usable connection. Guest versus cached
  account identity is unknown. Guest was configured read-only in Windows,
  but the user could edit and save a file. Do not infer authenticated
  identity from the displayed Unix permission bits.
- Unmounted internal partitions and USB drives should remain visible,
  greyed and remountable; Eject is missing for removable devices.
- Reduce tab drag-hover switching from 1.5 seconds to 1 second.
- Left tab bar disappeared once in vertical layout; restart fixed it and
  it has not recurred. Screenshots mentioned in the report were not included.

The user authorized investigating the duplicate-mount/login flow first.
The following changes form the RC6 Test 3 source bundle:

- `FilePanel::networkLocalPath` checks the actual SMB FUSE mount folders
  under `$XDG_RUNTIME_DIR/gvfs` (fallback `/run/user/UID/gvfs`), decoding
  attributes independently of their order. An unspecified login reuses an
  existing mount; explicit user/domain values must match. `gio info` fallback
  uses `LC_ALL=C` because its `local path:` line is otherwise localized.
- Recheck after guest attempts and before submitting credentials, including
  after a login dialog closes, to avoid a second mount when a connection
  has already appeared. Existing-mount notification explicitly mentions
  possible saved credentials; logs record the reused path without passwords.
- Tests simulate a successful mount invisible to `gio info` under the
  original login URI, a cached authenticated mount, and a different explicit
  user. They check returned paths and exact mount command counts. Existing
  test expectations were updated for last night's short sidebar labels and
  the anonymous-plus-guest timeout sequence.
- Validation: clean scratch autotools build, then
  `tests/run-folder-expansion-regression.sh` with staged installed icons;
  complete suite passes. No real Windows/SMB server was available, so this
  is a tested client-side correction, not confirmation of Windows account
  identity or of every reported network issue.

**Device follow-up (26 October, Test 3):**

- Found the inventory parser's core fault: searching for `TYPE="` matched
  inside `FSTYPE="`, then returned an empty result instead of continuing to
  the actual `TYPE` field. Consequently all unmounted volumes were discarded.
  Fixed the field-boundary search and added realistic `lsblk --pairs`
  regression data.
- Devices now includes unmounted internal filesystems as well as hotplug
  volumes. Previously mounted desktop volumes retain their label even when
  unprivileged `lsblk` omits FSTYPE. Blank unknown volumes, swap, encrypted
  containers and filesystem members remain excluded. Inventory command
  failures are logged.
- Unmounted device rows render grey but remain enabled/clickable; they do
  not offer directory expansion. Disconnected volumes leave the list.
- Mount/Unmount toolbar target selection respects a focused Devices entry,
  ignores the parent (`..`) row, and resolves GVFS roots and containing data
  mounts. Unmount does not depend on a nonempty file list. Root is protected.
  Desktop mounts use udisks even when also listed in fstab.
- Eject's enablement also works with focused Devices entries and the legacy
  mount menu. Hotplug volumes qualify; internal drives and network shares do
  not. Busy unmount remains an error, not a forced detach.
- Validation: scratch build and full folder-expansion regression suite pass.
  New mocked host-command tests cover internal/USB inventory, missing FSTYPE,
  removal, Mount/Unmount/Eject enablement, and the command sequence for mount,
  busy failure, unmount, remount and safe eject. Physical hardware and desktop
  authorization prompts still require user testing.

**Tab follow-up (26 October, Test 3):**

- Changed `TAB_HOVER_DELAY` in `TabButtons.cpp` from 1500 to 1000 ms.
  The existing immediate refresh on timeout is preserved.
- Could not reproduce the one-off disappearing left tab bar. Added an
  explicit parent `recalc()` when `FilePanel::showTabbar` changes visibility,
  following the same FOX layout pattern used by the path editor. Redundant
  show/hide calls return without dirtying layout.
- Tests switch panel orientation and resize six times while hiding/showing
  both tab bars; assert nonzero tab/scroll/bar geometry and no vertical
  clipping. Direct hover-timeout dispatch verifies that the inactive tab is
  selected and its folder list is immediately populated.
- Scratch build and the complete regression suite pass. An attempted
  in-process real-DND test did not negotiate FOX's drag state and was not
  retained. The configured 1000 ms is verified in source, but end-to-end
  pointer-hover timing still needs desktop testing. The original intermittent
  missing bar is not claimed definitively resolved.

**Visible Devices action buttons (26 October, Test 3):**

- User clarified that a visible button is required in the device list, not
  only a context-menu command. Confirmed behaviour: the USB row button does
  Eject / Safely Remove; USB Unmount remains in toolbar and context menu.
- Sidebar rows now draw a right-aligned action button: Eject for supported
  hotplug devices (mounted or unmounted), Unmount for mounted internal
  partitions and network shares; no button for root or unmounted internal
  partitions. Tooltips name the action. Device classification is cached in
  the row during sidebar synchronization, not queried during painting.
- Press/release handling consumes only button clicks, releases the pointer
  before running disk operations, and cancels if released outside the button.
  Sidebar rebuilds are suspended while an action runs, like context menus.
- Scratch build and full regression suite pass, including a visible-button
  hit-test and simulated click through the actual safe-eject command path.
  Hardware behaviour still needs user validation.

Remaining: test network/device changes, the 1-second hover, and the tab-bar
layout safeguard on the user's machine. On 26 October the user authorized
saving and pushing this bundle, building RC6 Test 3 from its clean committed
source and supplying a private temporary codespace download link. This is a
test build, not a stable release. Record the build result and checksum below
after validation. Do not mark the entire bug report resolved.

**RC6 Test 3 delivery (26 October):**

**WITHDRAWN after user testing at 09:04 UTC on 26 October. Do not reuse or
redistribute this build.** The user agreed to discard it; the temporary
download server was stopped.

- Unmount remains active with no device selected and attempts to unmount
  Home. This is an unsafe target-selection regression; fix it before another
  test package. Do not infer a data mount from the current Home directory.
- All unmounted devices still disappear, including a local partition.
  Mocked inventory regressions did not establish behaviour on the user's
  host; investigate actual host inventory output before claiming this fixed.
- The user reported the system frozen after local-partition unmount. Cause
  is unknown; do not attribute it to authorization or a specific operation
  without evidence. Further testing of this build was stopped.
- Network mounting did not ask for a password, consistent with shared
  desktop GVFS session credentials, not proof of Guest identity.
- Drag-hover tab switching was reported acceptable.

**RC6 Test 4 delivery (26 October):**

- Source commit `91fa0999706280fd95a07be23d9fb3bf386a695c`, pushed to
  `portable-layout`; clean exported source built using
  `JOBS=1 ./portable/build-portable.sh` (Debian Buster, glibc 2.28).
- Filename `Swordfish-RC6-Test4-Portable.tar.gz`, about 76 MiB.
  SHA-256: `40bae52c4fee837b290854c0bd325a88e4d0f9c6c522e28517ea03b48e09acaf`.
- Archive listing and isolated packaged GUI startup pass; executable reports
  `0.0.1-rc6`. Regression suite passed before packaging, including real
  host inventory and command-level Root/Home refusal.
- Temporary private codespace download, not a stable release. Stop its
  server after download/extraction confirmation. Test 3 remains withdrawn.
- Limited test only: no-selection toolbar state in Home, grey unmounted
  device visibility, then spare USB mount/unmount. No internal-partition
  unmount tests; freeze cause still unknown.

**Post-withdrawal corrections (26 October, Test 4 source bundle):**

- Reproduced the inventory failure using the real host command:
  `lsblk -l -P ...` exits 1 with "mutually exclusive arguments".
  Removed `-l`; `--pairs` alone provides the needed records. The mocked
  command now rejects this invalid combination, and the regression suite
  calls the production `xf_unmountedvolumes` against real host `lsblk`
  read-only, in addition to the fixture-based lifecycle tests.
- Removed the toolbar's inferred current-folder/containing-mount target.
  Mount/Unmount now require an explicit focused Devices entry or one selected
  exact mount point; no selection, multiple selections and `..` do not
  select the current folder. No-device Mount chooser fallback removed.
  Arbitrary files, descendants and symlinks are not promoted to mount roots.
- Added shared protection for Root, Home and filesystems containing Home
  in toolbar eligibility/dispatch, sidebar actions, context unmount and
  desktop-drive operations, plus a final low-level `File::mount` refusal.
  The no-selection handler displays a warning and launches no command.
- Scratch build and full regression suite pass, including real inventory,
  no-selection dispatch, and low-level tests proving Root/Home refusal does
  not execute a supplied marker-writing command. Existing device/network/tab
  and visible-button regressions also pass.
- User authorized a limited Test 4 build at 09:18 UTC. Disappearing devices have a reproduced
  command-level cause and correction, but need host validation. Freeze
  remains unexplained; do not assert that correcting these faults proves
  the freeze resolved.
- Test 4 scope: first check that no selection disables Mount/Unmount while
  viewing Home, then check grey unmounted-device visibility, then use only a
  spare USB drive with no important data for mount/unmount tests. Do not test
  internal-partition unmounting while the freeze remains unexplained.
- Test 4 paused before testing (26 Oct, 09:35 UTC). User observation: clicking
  a discovered server always opened a new tab, so several tabs could point to
  the same share; after unmounting, leftover tabs may try to read the missing
  target. During the Test 3 freeze the pointer moved, but taskbar, dock and
  Start menu ignored clicks, and the system eventually recovered. This matches
  an X11 pointer grab still held while Swordfish was blocked on I/O (the
  ungrab request can sit unsent in the Xlib buffer). Hypothesis, not proven.
- Test 5 corrections: server click browses in the active tab (no new tab);
  every Unmount through `File::mount` (local and GVFS) closes matching
  active/background tabs in both panes and moves the tree before the command
  runs (UDisks eject already did); `File::mount` and `navigatePane` flush the
  X connection before blocking work. Local unmounts previously never closed
  tabs. Regression tests updated/added; full suite passes (36 PASS).
  Trade-off: a failed unmount leaves the user outside the mount.
- Test 5 built from clean archive of `900fd8d` (`JOBS=1`, Debian Buster,
  glibc 2.28): `Swordfish-RC6-Test5-Portable.tar.gz`, 79,674,848 bytes,
  SHA-256 `80c64a9cb4594bf531645473bf2d78681a62ce22548a78c6d0a94a30712368b6`.
  Reports `0.0.1-rc6`; isolated Xvfb startup passes. Test 4 superseded and
  its download stopped. Same limited test scope: no internal-partition unmount.
- Test 5 results (10:24 UTC): repeated server clicks reuse one tab (pass);
  share open in 3 tabs, all closed on unmount (pass). USB HDD Unmount/Eject
  refused: UDisks DeviceBusy "target is busy" for /dev/sdc1. No other app had
  the drive open; `fuser`/`lsof` empty afterwards; unmount worked after a
  while. Cause found: the preview queue (up to 128 jobs, `swordfish-preview`
  child per file, 12 s limit) kept opening files on the drive after its tabs
  closed. Fix: `Preview::cancel(mount)` drops queued jobs and kills a running
  child under the mount; called from `onNetworkUnmounted` before every unmount
  command. Regression test added; full suite passes (36 PASS).
- Test 6 built from clean archive of `f0a90d8`:
  `Swordfish-RC6-Test6-Portable.tar.gz`, 79,674,499 bytes, SHA-256
  `6c2784fe2e4e295302d400b389674b9d154f2a0ac1c152781f16ddee6367e28a`.
  Reports `0.0.1-rc6`; Xvfb startup passes. Test 5 download stopped.
- Test 6 result (10:58 UTC): USB HDD still DeviceBusy; `fuser -vm` was empty
  even while the error dialog was open, so the hold was transient. Cause
  found: the in-process `folder-size` thread walks folders recursively to show
  sizes. Changing directory only bumps its serial (checked every 256 entries)
  without waiting, so it was still inside the drive when udisksctl ran
  milliseconds later. Fix: `FileList::stopFolderScans(3000)` resets all lists,
  bumps a global scan generation (checked per folder and every 32 entries) and
  waits until no scan is active; called from `onNetworkUnmounted`. UDisks
  unmount also retries once after 1.5 s on DeviceBusy. Tests: transient busy
  succeeds on retry, persistent busy reports after retry, deep-tree scan stops
  quickly. Full suite passes (36 PASS).
- Test 7 built from clean archive of `c327bb6`:
  `Swordfish-RC6-Test7-Portable.tar.gz`, 79,675,723 bytes, SHA-256
  `6848ef55051fe1d57106a2078de3103cb01472fceb6b7ee7c222386300e992c1`.
  Reports `0.0.1-rc6`; Xvfb startup passes. Test 6 download stopped.
- Test 7 result (11:17 UTC, user hardware): USB HDD Eject succeeds; Unmount
  also clean. USB busy problem resolved. Still untested: internal-partition
  unmount, and whether the desktop stays responsive (freeze hypothesis).
- Test 7 internal partition (11:19 UTC): Unmount asks for the admin password
  (polkit), unmounts, row stays listed greyed, click remounts. Taskbar, dock
  and Start menu stayed responsive throughout (user confirmed, no freeze).
- Test 7 network findings (11:56 UTC): left tab bar loss did not recur
  (treated as one-off). No password prompt for Windows (192.168.1.102,
  confirmed by user via ipconfig) or mx-hp.local. All GVFS mounts lack
  `user=` (Windows: data-1, x-recoverd, movies on dell, prog on dell), and
  the keyring has no Windows entry, so these are no-username (guest or
  anonymous) connections from Swordfish's guest-first attempt, not saved
  credentials. Windows still allows editing a text file although Guest is
  read-only in Advanced Sharing; effective Windows account not yet confirmed
  (`net session` pending). Likely Windows permissions (e.g. Everyone with
  Change, or NTFS), not a Swordfish bypass. Proposed option: stop automatic
  guest attempts and always ask for login with a Guest choice.
- User decision (12:00 UTC): keep guest-first SMB behaviour unchanged; it
  connects and disconnects smoothly. Write access is a Windows permission
  matter, not a Swordfish change.

### 3.17 Swordfish 0.0.1 stable release: 26 October

User approved Test 7 as the first stable release (12:06 UTC) and chose the
new tag `swordfish-0.0.1` (old tags `SwordFish-Portable-0.0.1`, `v0.0.2`,
`v1.0-swordfish-fixed` from early October kept untouched) and updating main.
- Release commit `7496f0701215c80bf5e0bdde7d724750db5bfcfe`: `configure.ac`
  version `0.0.1`, README download section and CHANGELOG entry.
- `main` fast-forwarded from `0a96502` to `7496f07`; annotated tag
  `swordfish-0.0.1` pushed.
- Clean `git archive` build, `JOBS=1`, Debian 10 / glibc 2.28. Packaged
  `AppRun --version` reports `swordfish version 0.0.1` (zip and tar.gz);
  Xvfb startup passes. Top-level folder `Swordfish-Portable-0.0.1`.
- GitHub release https://github.com/hasmak-44/Swordfish-FM/releases/tag/swordfish-0.0.1
  (not prerelease, marked Latest). Assets and SHA-256:
  - `Swordfish-Portable-0.0.1.zip` 84,806,047 `559d86cb9495781fc8469579ba4d184f45ddbc14e7a8b762dbd80971e4bdca88`
  - `Swordfish-Portable-0.0.1.tar.gz` 79,674,731 `a7d5adf3f27a45a0fb5e249ee53a740aeab0b7c41e1e3f02971eb88010f2a2d1`
  - `Swordfish-FM-0.0.1-source.tar.gz` 20,391,491 `e667b4f78d3b37f1cd946e04e91f3c4e85997733fe7d0d4297f156e5edc0f10d`
  - `Swordfish-0.0.1-SHA256SUMS`
  Downloaded back from GitHub and verified.
- The `portable-release.yml` workflow only runs for `swordfish-portable-*`
  tags, so no automatic `Swordfish-Portable.zip` was added and GitHub Pages
  still serves the older automatic build.
- Pitfall: this checkout has an `upstream` remote (roland65/xfe); always pass
  `-R hasmak-44/Swordfish-FM` to `gh release` commands.
- Test 2–7 download servers are all stopped.
  Fixes the Test 3 faults (no password prompt, row disappeared, freeze).

- Source commit: `f69940aa71fe0e451d9f2d5aee22576510a55892`, pushed to
  `portable-layout`. Unrelated staged files and generated build files excluded.
- Built from a clean archive of that commit using
  `JOBS=1 ./portable/build-portable.sh` (Debian Buster, glibc 2.28).
- Download filename: `Swordfish-RC6-Test3-Portable.tar.gz` (about 76 MiB).
  SHA-256: `66f06ec2614a0d8a07b0e08d10ed046b98b68f126bbc2a6fdf5abd277c088762`.
- Archive listing passes; packaged executable reports `0.0.1-rc6` and stays
  running in an isolated Xvfb smoke test without startup errors.
- Delivered through a temporary private codespace HTTP download link, not
  published as a GitHub release. Stop the download server after the user
  confirms successful download/extraction. The source remains on GitHub.
- Prioritize testing duplicate mounts/login prompts; USB safe-remove button
  versus toolbar/context Unmount; grey remountable internal/USB devices;
  network-share Unmount; 1-second tab hover and left tab-bar visibility.

### 3.18 Disengaging from Xfe: 26 October

User asked to fully disengage from Xfe while keeping the release safe and
published. GitHub never listed the repository as a fork; the only link was the
local `upstream` remote (roland65/xfe), now removed from the codespace checkout.
- `src/foxhacks.cpp`: non-portable installs no longer search `/etc/xfe`,
  `/usr/share/xfe`, `/usr/local/share/xfe` or `xfe` along PATH, and no longer
  parse a desktop-wide `xferc`. Order is now the executable's own
  `../share/swordfish`, then the first of `/etc`, `/usr/share`,
  `/usr/local/share` + `/swordfish`, then `~/.config/swordfish`. Portable
  mode is unchanged. Verified with strace under Xvfb against a temporary
  `/usr/share/xfe/xferc`: the old build opened it, the new build did not.
- Removed Xfe's Debian packaging (`debian/`, source package `xfe`) and Xfe's
  `.run` scripts (`buildrun`, `installrun`, `uninstall-xfe`) which install or
  delete `/usr/local/bin/xfe` and `/usr/local/share/xfe`. `Makefile.am`
  `EXTRA_DIST` also dropped the never-existing `uninstall-swordfish`;
  `Makefile.in` regenerated with `automake --gnu Makefile` (only those lines
  change).
- AUTHORS names Swordfish FM first and keeps the Xfe, FOX and X Win Commander
  credits (GPLv2 obligation). README configuration section and
  `swordfishrc.in` comments now describe Swordfish paths.
- Deliberately unchanged: the internal FOX application name is still `xfe`
  (`src/main.cpp`), so per-user settings live in `~/.config/swordfish/xferc`.
  That file is inside Swordfish's own folder; renaming would discard existing
  user settings, so it needs a migration if ever changed. Internal source
  names (`xfedefs.h`, `xfeutils`, `XFileExplorer`, `xfe*.png` icons, the
  source file `automount/xfe-automount.cpp`) are also unchanged.
- The unpublished local `install-swordfish.sh` (copies `/usr/bin/xfe` to
  `/usr/bin/swordfish`, forces `Icon=xfe`) was never committed; it explains how
  the user's very old system install became tangled with Xfe.
- Validation: clean archive build + `make install DESTDIR`, folder-expansion
  suite 36 PASS, preview suite PASS (one timing failure under build load,
  passed twice on rerun). The network-discovery `shareAuthentication`
  assertion also fails on the pre-change build (stale test after guest-first
  SMB decision) and is not caused by this change.
- No new binary release: the portable bundle behaves identically, so
  `swordfish-0.0.1` remains the current download.

Follow-up the same day (automounter), found while cleaning the user's machine:
- `dpkg -V xfe` on the user's machine showed `/usr/bin/xfe-automount`
  modified: Swordfish installed its helper under Xfe's name and overwrote it.
  At startup Swordfish also ran `pgrep xfe-automount` and, with automount off
  (the default), `killall -q xfe-automount`, so it stopped Xfe's automounter.
  The helper opened drives with `xfe` and read `~/.config/xfe/xferc`.
- Fix: program renamed to `swf-automount` (13 characters, under the 15-char
  process-name limit used by `pgrep`/`killall`); `pgrep -x -u user`,
  `killall -q -u user`; helper opens drives with `swordfish` and reads
  `~/.config/swordfish/xferc` (where Swordfish's `automount_open` is saved);
  paths are shell-quoted (spaces in drive names previously broke "open a
  window"). Portable build list and READMEs updated; `automount/Makefile.in`
  regenerated with `automake --gnu automount/Makefile`.
- Verified with UDisks2 dev headers installed in the codespace (a clean
  rebuild is required after re-running configure, otherwise
  `XFileExplorer.o` keeps the build without `XFE_AUTOMOUNTER`). With stand-in
  processes under Xvfb: `xfe-automount` survives Swordfish startup,
  `swf-automount` is stopped when automount is off. Quoting tested with spaces
  and `'; touch` injection. Folder suite 36 PASS, preview PASS.
- This changes portable behaviour (the bundle ships the helper), so it needs
  a new release to reach users.

User machine cleanup (26 October, guided step by step):
- Very old system install (Oct 5, `/usr`, plus leftovers in `/usr/local`):
  `/usr/bin/swordfish`, `swfa/swfi/swfp/swfw`, `/usr/share/swordfish`,
  5 desktop files, 5 man pages, `org.swordfish.root.policy` (both prefixes),
  Papirus/hicolor/pixmaps icons, `xfe.svg.swordfish-backup` (Papirus
  `xfe.svg` itself verified unmodified) and `swordfish.mo` translations
  (both prefixes) removed. No dpkg package owned them.
- Xfe purged and reinstalled from the user's .deb, upgraded from 0.11 to
  0.13; `dpkg -V xfe` OK; Xfe kept the user's `~/.config/xfe` settings.
- Kept: `~/.config/swordfish`, the user's menu entry
  `~/.local/share/applications/swordfish.desktop` (runs
  `~/Apps/Swordfish-Portable/AppRun`; its icon path points to the Projects
  drive) and two test entries. Swordfish starts from the menu.

### 3.19 Swordfish 0.0.2 release: 26 October

User tested `0.0.2-test1` (built from `1a4b335`, delivered by a temporary
codespace link the user started himself because the agent was denied
starting the server): About showed the version, folders/USB Eject/network
Unmount fine, Xfe kept working with Swordfish open, automount mounted a
drive and opened a Swordfish window. Desktop (Thunar/Xfce) automount raced
with Swordfish's; advice: enable only one automounter. Not a regression.
- Release commit `30a9a315476a9cf358560b5beba27f6c00a3fac7`: version 0.0.2,
  README banner/download section, CHANGELOG heading. main and
  portable-layout fast-forwarded; annotated tag `swordfish-0.0.2`.
- Clean `git archive` build, `JOBS=1`, Debian 10 / glibc 2.28.
  `AppRun --version` = `swordfish version 0.0.2`; Xvfb smoke passes.
  `portable-data` (created by the build script) removed before packaging,
  per the release rule; archives verified to contain no `portable-data`,
  to contain `usr/bin/swf-automount` and no `xfe-automount`.
- GitHub release https://github.com/hasmak-44/Swordfish-FM/releases/tag/swordfish-0.0.2
  (Latest, not prerelease). SHA-256:
  - `Swordfish-Portable-0.0.2.zip` 84,803,698 `e0b2a3a98ad0a3c781000761081c6a218579361fee09e4dbb83835515f4c03fb`
  - `Swordfish-Portable-0.0.2.tar.gz` 79,671,263 `d101ddda664f057bb3b96fab537c2a64c83171e029967dec64c87b9366f39a82`
  - `Swordfish-FM-0.0.2-source.tar.gz` 20,409,285 `c68484f8e16495c9fc16a8cdc53aacd758e3fb6333fb5fd4e77a0cd2a4c92061`
  - `Swordfish-0.0.2-SHA256SUMS`
  Downloaded back from GitHub and verified.
- 0.0.1 release stays published. Pages still serves the older automatic
  build (workflow only triggers on `swordfish-portable-*` tags).
- The `upstream` remote no longer exists; still pass `-R` to gh.

### 3.20 Automatic release build fixed: 26 October

`portable-release.yml` only triggered on `swordfish-portable-*` tags, so
0.0.1 and 0.0.2 were packaged by hand and its Pages step was stale (the
website is a legacy Pages build of the `portable-layout` README, which
links to the latest release). Commit `9d834f8`:
- Also triggers on `swordfish-[0-9]*` tags; such a tag must equal the
  `configure.ac` version. Manual "Run workflow" takes an existing tag.
- Builds in the Debian 10 container and packages the same four files as
  the hand-made releases (`Swordfish-Portable-<v>.zip`/`.tar.gz` with top
  folder `Swordfish-Portable-<v>`, `Swordfish-FM-<v>-source.tar.gz`,
  `Swordfish-<v>-SHA256SUMS`), with `portable-data` removed and checked.
- Creates the release if missing (notes = matching CHANGELOG section;
  rc/test/preview/beta/alpha become prereleases, not Latest). If the release
  already has any of the files, uploads nothing (no replacing, no mixing).
- Pages deploy steps removed so the README website is not overwritten.
- Tested: run 40336388846 on `swordfish-0.0.2` built all files and left the
  verified 0.0.2 release files unchanged. CI builds are not byte-identical
  to hand builds (timestamps), which is why existing files are never mixed.
- Future release: rename CHANGELOG `## Unreleased` to `## swordfish-<v> — ...`,
  set `configure.ac`, commit, push the annotated tag; the workflow publishes.

### 3.21 Local usability fixes and improvements-test3: 28 October

These changes are local and uncommitted after `8a09b64`. The user requested
a test build and history update, **not a push, release or stable-version bump**.
The application still reports 0.0.2; the archive name identifies the test.

- Search now restores the host library environment before running find/grep,
  fixing the bundled libselinux version warning. Child windows/dialogs receive
  the Swordfish taskbar icon. The user confirmed both fixes in bugfix-test1.
- File-panel and search context menus separate Rename (one selection) from
  Bulk Rename (multiple selections). F2 remains selection-aware and unchanged.
- Devices have independent stop/go and eject controls: red stop for Unmount,
  green go for Mount/Remount, and red eject matching the user's screenshot.
  Internal unmountable partitions have no eject control; Root/Home stay
  protected. USB eject releases all partitions before powering off the drive
  and aborts on failure. No forced unmount or application termination is used.
- Supported SMB/SFTP shares can be unmounted and remounted through the existing
  authentication flow. Their disconnected entries survive for the current
  session only. Eject disconnects/forgets the entry, never stored credentials.
- Busy failures identify processes visible through /proc where possible and
  say "Please close all applications using the device and try again."
  If the filesystem remains mounted, failed unmount restores affected tabs,
  including both panes' order, selected tabs and view modes. This work was
  paused at the user's request, then verified when preparing this test build.
- Open Archive as Folder remains available for supported archives, including
  ISO, when archivemount is absent. A consent prompt offers the upstream
  installation page in the host browser. Nothing is installed automatically;
  archivemount and privileged host FUSE support are not bundled.

Validation before packaging: full native make, search-window regression suite
(search environment, icons, rename guards, archive menu/browser consent), and
folder-expansion regression suite (device actions, remount authentication,
multi-partition eject, protected mounts, real busy-process identification,
and failed-unmount tab restoration) passed. The restored-folder cursor check
now waits up to three seconds for asynchronous loading rather than asserting
before the load completes. Earlier fixed-delay remote-loading checks have
occasionally failed under load; do not hide failures by assuming a pass.

Test archive: `build/Swordfish-Portable-0.0.2-improvements-test3.tar.gz`;
matching checksums: `build/Swordfish-Portable-0.0.2-improvements-test3-SHA256SUMS`.
Built with the Debian 10 portable builder (glibc 2.28). Docker initially had a
missing cached layer; rebuilding this image with `--no-cache` fixed packaging
without deleting shared Docker data. The package reports 0.0.2 and its visible
main window appeared and survived resizing under Xvfb. All 42 folder/device
checks and six search-window checks passed. Runtime `portable-data` is removed
before final packaging; it is recreated on launch. Real USB/share behavior and
button colours still need the user's test; automated fixtures are not acceptance.
The earlier devices-test2 archive does not include busy-tab restoration,
archive guidance or the button colours.

Delivery: served temporarily from the codespace on port 8765 (SHA256
`fada0a3733c2c2d850cf4272f2badadd4a587608c9996fd02c7aef745ff43d39`).
On 28 October the user downloaded, extracted and launched it successfully;
the server was then stopped. Real-machine testing is in progress. Next step:
wait for the user's Test 3 report (device colours, USB/share unmount, remount
and eject, busy-device message/tab restoration, rename entries, archive help).

Pending separately: beginner manual, then custom actions/custom toolbar;
native Wayland/cross-platform investigation. No port is claimed. Preserve
the saved local-change backup and user screenshots; do not reset the worktree.

### 3.22 Preferences scrolling and folder new-tab action: 29 October

Before starting the agreed beginner manual, the user requested two local
changes: Open in New Tab for a selected folder, and investigation of slow /
apparently incomplete Preferences scrolling (General and Appearance; the
theme list itself already scrolled).

- File-panel context menus now offer Open in New Tab for one selected folder.
  It activates a new tab in that pane, preserves the original tab and observes
  the existing tab limit. Files, multiple selections and the parent entry
  cannot invoke the action.
- Preferences page scrollbars previously used FOX's default one-pixel line
  increment. They now use font-sized increments. Regression checks at a
  reduced dialog height cover wheel movement, both ends of each overflowing
  page, visibility of the bottom control group, and independent nested-list
  scrolling. A separate range-truncation bug has not been reproduced.
- The regression runner uses the application's configured compiler flags,
  since Preferences has conditional fields that must match the linked object.

These are local source changes, not a new portable build or user acceptance.
The existing downloaded Test 3 archive is unchanged. No push or publication
was requested. Other discussion items remain pending; the future complete
customization engine is explicitly exploratory, not an implementation task.

### 3.23 Agreed Beta 1 usability, welcome and manual: 29 October

The user clarified that all agreed changes should be applied together, not
only the manual. The next local version is **0.0.3-beta1**; stable 0.0.2 and
the downloaded improvements-test3 archive remain unchanged. No commit, push
or publication is authorized by this implementation agreement.

Implemented locally:

- Unmounted device names use normal readable theme text with an
  `(unmounted)` suffix. The visible suffix is not part of the device's stable
  identity; the green Mount button remains available.
- Each tab remembers its own column widths, keyed by column identity rather
  than position. Widths follow switching, reordering, tab removal, restored
  sessions and failed-unmount tab restoration.
- A Preferences button at the right of the menu bar opens the existing
  dialog. The current theme supplies a tools/wrench image, not a new icon
  set or a complete UI customization engine.
- File and search context menus group edit/rename actions separately from
  copy/move/link actions, without new submenus. Copy Path replaces Copy Name
  and copies plain full paths, one per selected item. Other Pane commands
  use the destination pane's active tab; Link joins Copy and Move.
- The selected-folder new-tab command and readable Preferences scrolling
  from section 3.22 are included.
- Help / User Manual opens the bundled offline HTML in the host browser.
  The manual has 28 beginner chapters, real application screenshots, an
  annotated workspace and two explanatory drawings. It assumes no previous
  computer knowledge. Its HTML/images can also be hosted online; no online
  publication or separately maintained PDF is claimed.
- New personal settings profiles receive a welcome with Read User Manual,
  Next and Start Using choices. The next page offers Customize and System
  Integration. Existing settings suppress the welcome. Detection checks
  personal settings files, not just FOX's successful bundled-default read.
- Preferences has a separate System Integration page. Desktop shortcut,
  applications-menu entry and personal command link all start unchecked.
  Changes are per-user; portable shortcuts invoke AppRun. Ownership checks
  protect unrelated files, edits and symlinks. Removing a selection removes
  only an unchanged Swordfish-created item. Host PATH collisions are refused.
  Instructions explain desktop Allow Launching, PATH visibility and repairing
  links after moving a portable folder. Errors keep Preferences open.

Validation so far: full native autotools build, search/UI regressions (including
actual copy, move and link into the other pane's active tab), integration
ownership/collision tests, and manual link/image checks pass. An isolated
native first-run launch showed the welcome once and not on the next launch.
The folder/device suite subsequently passed in full with its strict 150 ms
single-event latency limit unchanged. Earlier runs hit that limit at 154-159 ms
on this shared development machine. Complete portable validation and the user's
real-machine acceptance must be recorded separately.

Future custom actions, toolbar customization and a hierarchical UI styling
engine remain discussions, not Beta 1 implementation.

### 3.24 PATH destinations and live Details columns: 29 October

The user approved implementation after discussion:

- Do not add a directory to PATH. Offer existing host PATH directories instead,
  preferring writable locations; create a missing personal `.local/bin` only
  when it is already listed in PATH. Show the full link path and whether it is
  personal/shared or needs administrator authorization before applying.
- Protected standard command destinations use explicit `pkexec` system
  authorization, never an application password box. A small non-setuid
  `swordfish-command-link` helper is installed in libexec and bundled for portable
  use. It restricts destinations and actions, validates targets, refuses
  unrelated links and keeps root-owned per-user ownership records. Protected
  removal requires authorization too. Cancel/error keeps Preferences open.
  Desktop and applications-menu entries remain per-user.
- Right-click a Details heading for a show/hide checklist. Drag the middle of
  one heading onto another to reorder immediately; widths follow their column.
  Name remains visible and first. Search retains Folder Name; Trash uses the
  fixed Caja-style Name, Size, Type, Trashed On and Original Location columns.
  Existing Preferences controls remain available.
- Tabs persist column order/visibility as well as widths, including reordering,
  closing and failed-unmount rollback. Changing column defaults in Preferences
  invalidates older saved tab layouts after restart so the Preferences controls
  continue to work rather than being silently overridden.
- Tab dragging already exists and is unchanged. The user had simply missed it.

The UI regression exercises actual header mouse events and the checklist,
field alignment and widths, search rows arriving after a layout change,
saved/restored tab layouts, and changed Preferences defaults. Integration tests
cover PATH alternatives, conflicts, ownership and helper discovery. Privileged
helper creation/removal checks run only inside an ephemeral network-isolated
Docker container, with the repository mounted read-only; they do not write
shared host directories or request a real password. Actual desktop authorization
interaction still needs real-machine acceptance. No commit/push/publication
was requested, and no new portable delivery is claimed by this section.

### 3.25 Local Beta 1 portable test build: 29 October

The user requested a tar.gz test build served through the Codespace, with its
download port opened. Built `Swordfish-Portable-0.0.3-beta1` from the current
uncommitted source, including section 3.24, using Debian 10/glibc 2.28.
The legacy Docker builder avoids the previously damaged BuildKit cache.

The actual portable binary reports 0.0.3-beta1. Xvfb launch checks passed for
the new-profile welcome, resizing, graceful shutdown, settings persistence
and no repeated welcome on the next launch. The package includes the offline
manual and non-setuid command-link helper. Fresh smoke-test portable-data is
removed before the final archive. Matching local source and SHA256 checksums
accompany the test build. Native UI/integration/device regression results
remain recorded above; real desktop authorization and user acceptance remain
pending. This is a local test delivery, not a published release or a commit.
Stable 0.0.2 and previous downloaded test archives are unchanged.

After the user confirmed downloading Beta 1, the port-8765 server was stopped.
At the user's low-disk-space request, expanded local test bundles, obsolete
Test 1/Test 2 archives, native compilation outputs and the autotools cache were
removed. The current Beta 1 binary/source/checksums, Test 3 rollback archive,
manual/UI references, user attachments and source/backups were retained.
Workspace free space increased from 2.8 GB to 3.9 GB; build/ shrank from 1.3 GB
to 173 MB. Future build scratch/staging should use the separate /tmp filesystem
where practical (38 GB free at cleanup), retaining only final deliverables in
the workspace. Docker data was left alone because it may be shared.

### 3.26 Tabs/layout not saved after changing visible columns: 29 October

The user reported that after changing columns through a heading's right-click
menu, reopening returned to one pane and a Home tab. The menu correctly changes
only the active tab; Preferences retains its separate default choices.

Reproduced the delivered Beta 1 shutdown failure:
`FileList::getHeaderSize: index out of range.` The legacy configuration saver
checked global default visibility before reading each pane's current column
width. A hidden column therefore returned index -1, causing process exit before
tabs, panel layout and the rest of the session were saved. This is an interrupted
save, not evidence that the settings file itself became corrupt.

The local fix shares width-saving logic across left, right and search panes,
checks actual column presence and preserves stored widths for absent columns.
Search Folder Name width is located by column identity, no longer fixed at
position 1. Added a regression invoking the real configuration saver after
column toggles/reordering in both panes and search, then launching a separate
process to verify both panes, tab paths/order/selection, views and column
layouts/widths restore. The full native build and expanded UI regression pass,
including that separate-process save/restore test. Validation builds use /tmp to avoid filling workspace
storage. This source fix has not yet been delivered as a replacement portable
archive; the original Beta 1 download remains unchanged.

### 3.27 Independent pane column preferences: 29 October

The user confirmed that visibility/order should be shared by all tabs in a
pane, with left/top and right/bottom independent. This replaces the earlier
per-tab visibility/order design; widths remain per-tab.

Preferences → File List now selects Left / Top Panel or Right / Bottom Panel,
initially selecting the active pane. It reads the live headings when opened,
retains pending edits while switching its selector, applies both pane choices
immediately on OK, and discards edits on Cancel. Heading-menu choices and
heading dragging affect the same pane-wide settings. Changing visibility in
Preferences preserves the relative order of columns that remain visible.

Each pane stores its stable column IDs under its own `column_layout` setting,
independently of tab restoration. Older Beta 1 settings migrate from that
pane's previously active tab. Tab changes and rollback/session restoration
no longer override pane column choices. Hidden column widths remain in tab
state and are restored from saved width entries. Sorting refreshes its field
indices from the pane being sorted, preventing the other pane's different
layout from changing the meaning of a field.

The native build and focused GUI suite pass, including actual Preferences
Cancel/OK, independent layouts/sorting, and real shutdown plus fresh-process
session restoration. The device/folder suite passed on retry without changing
assertions; its first run missed an expected simulated-unmount error message.
Build and test scratch remain on /tmp, not the workspace filesystem. Manual,
portable notes and changelog describe the new scope. No replacement portable
archive, commit, push or release has been made.

### 3.28 Test 2 delivered and confirmed working: 29 October

Built a replacement local portable test with the shutdown/session-saving fix
and independent per-pane column preferences. Build scratch and staging used
/tmp; the portable baseline remains Debian 10 / glibc 2.28. Actual portable
first-run welcome, resize, graceful shutdown, saved settings and reopening
without another welcome passed. Removed the smoke-test profile before packing.

Retained downloads in `build/beta1-test2-download/`:

- `Swordfish-Portable-0.0.3-beta1-test2.tar.gz` (80,179,793 bytes).
- `Swordfish-FM-0.0.3-beta1-test2-source.tar.gz`, matching current working-tree
  source rather than committed HEAD.
- `Swordfish-0.0.3-beta1-test2-SHA256SUMS`, verified against both archives.

Portable SHA256:
`6f03db4ee336ed2ee35fd184a836905e1e0ad46f3a107ade4f173afdb9776f09`.
Source SHA256:
`c175b136e48089dc709c92ac5557444b72c1aaa16f9d4878afc39ef918ba9e27`.

Served on port 8765 through the existing authenticated Codespaces endpoint.
The user downloaded it and reported **"tested, working"**, with further testing
to follow. At the user's request the download server was stopped; verified no
listener remains on port 8765. Temporary expanded bundles, native validation
build and smoke profile were cleaned. Retained downloadable archives,
checksums, diagnostic screenshots/logs, source and existing recovery backups.
The stable published release is unchanged; nothing was committed or pushed.

### 3.29 Cleanup and custom-action design approved: 6 November

At the user's low-disk-space request, removed three obsolete Copilot package
versions (retaining the two newest) and specifically identified obsolete
Swordfish Docker images/build-cache records. Kept the current portable builder,
all project downloads, source, notes, backups and chat history. Free workspace
space rose from 3.2 GB to 5.9 GB; the worktree status was unchanged.

The user approved implementing custom actions before the main toolbar editor:

- Thunar-style custom actions, with name, description, icon, command and
  selection/file-type conditions.
- Add Action, Add Folder and Add Separator. Folders support nested cascading
  groups rather than a flat list of actions.
- A Show on custom toolbar checkbox for actions and folders. Toolbar folders
  open dropdown menus; separators organize the toolbar.
- Keep the custom-actions toolbar separate from all existing main toolbars.
- Design shared toolbar-editing mechanisms where useful, but implement the
  main toolbar's built-in-command editor in a separate later step. Built-in
  commands must use their native handlers, not shell-command imitations.

Implementation was authorized with "agreed, go ahead". This does not authorize
a commit, push, release, or replacement of the user's downloaded Test 2.
Implemented locally: Tools → Custom Actions… opens the hierarchy editor;
Tools → Show Custom Toolbar toggles a separate toolbar with its own Edit
button. Actions support file/folder/count/glob conditions, automatically quoted
path/name/URI/current/other-pane placeholders, confirmation and terminal
execution. Context menus hide unavailable actions; toolbar buttons disable
them. Folder dropdowns expose descendants without duplicate top-level buttons.
Editor Apply changes its working copy; Save persists and Cancel discards.
Configuration uses Swordfish's own registry, with schema/hierarchy validation.
Limits are 256 entries and 16 nesting levels. PNG icons currently retain their
intrinsic dimensions; use small images. Complex shell syntax should be placed
in external scripts. Action shortcuts and main-toolbar editing are not shipped.

Full native build and install dry-run passed, as did five core and nine GUI
custom-action regression groups. Existing Beta 1 GUI regressions also passed,
including real shutdown and fresh-process tab/layout restoration. Core tests
execute hostile filenames through /bin/sh and verify quoting, conditions,
hierarchy operations and file-backed persistence. Terminal behavior was tested
with a fixture, not every terminal emulator. Existing global-window teardown
is excluded by the widget fixture; custom-controller teardown was verified.
Validation scratch/logs were moved out of the workspace to
`/tmp/swordfish-custom-actions-validation-20261106`. Manual, portable notes and
changelog updated. No new portable package or real-machine acceptance yet.

### 3.30 Custom-actions Test 3 delivery: 6 November

At the user's request, built `Swordfish-Portable-0.0.3-beta1-test3.tar.gz`
from an isolated snapshot of current uncommitted sources. Debian 10/glibc 2.28
baseline; packaged application reports 0.0.3-beta1. Actual portable first-run,
resize, graceful shutdown, settings persistence and reopening checks pass.
The new custom-action core/GUI and existing Beta 1 regression results are
recorded in section 3.29. Real-machine custom-action acceptance remains pending.

Final downloads are in `build/beta1-test3-download/`, with matching source
and verified SHA256SUMS. Portable archive: 80,353,352 bytes, SHA256
`03ea494c1294b16339efe42b1ea2576ebf4dfbcd15732837924f706a5686043d`.
Source SHA256:
`1dbcc47077ff44c3c3315fc3efa3c7b8a46111e0bf1377520c395d5caa7171b5`.
Smoke-profile data was removed before packing. Previous Test 2 is preserved.

Served only this download directory on port 8765 through the authenticated
Codespaces endpoint. Local HTTP archive response verified as 200; forwarded
endpoint responds with the sign-in redirect. Server handle:
`beta1-test3-download-server`. Stop it after download confirmation.
Temporary expanded portable/source staging and smoke profile were cleaned;
build logs retained on /tmp. No commit, push or release was made.

### 3.31 Test 3 feedback: custom icons and successful-launch output

The user's screenshots showed action/folder PNG icons expanding the toolbar
to the image's original dimensions, and a successful Firefox launch leaving
a command-output dialog. User confirmed the desired behavior: successful
normal launches without a window, failures with captured output, plus optional
Show output and Run in terminal controls.

Custom icons now fit the standard small toolbar icon height, preserving aspect
ratio. Added a persisted Show command output option, unchecked by default and
backward-compatible with existing action settings. Hidden command windows
collect output, delete themselves on successful completion, and show on failure.
Command child status is forwarded by the application harvester so consuming
SIGCHLD first does not misclassify success. Companion command-window consumers
retain their normal visible behavior and forward child status too.

Native clean rebuild and custom-action core/GUI tests pass, including a
2048-by-1024 action/folder PNG, silent success, explicit successful output,
visible failure and settings compatibility. Existing Beta 1 GUI regression
also passes, including shutdown and fresh-process session restore. Source and
manual changes are local; the already-downloaded Test 3 remains unchanged.
No replacement package, commit or release yet.

### 3.32 Custom-action navigation and Thunar-style layout agreement

The user supplied `build/thunar-custom-1.png`, `thunar-custom-2.png` and
`thunar-custom-3.png` as arrangement/workflow references and approved:

- A top-level Custom Actions menu listing configured actions/groups and Edit.
- Custom toolbar Edit separately at the far right; right-click toolbar offers
  editing. File/background Custom Actions submenus also include Edit.
- A Preferences Custom Actions tab, using the same editor/model.
- A large action/group list with compact side controls and action properties
  split into Basic and Appearance Conditions pages. Preserve nested folders,
  separators, icon selection and Show on custom toolbar for actions/folders.
- Make Show without selection prominent. Folders also enables actions on the
  current folder when no selection exists.
- One File Pattern field, no separate extensions field. `.jpg;.png;.tar.gz`
  means `*.jpg;*.png;*.tar.gz`. Explicit wildcard patterns remain supported.
  Range stays `*` (unrestricted); retain Show without selection.

Parent implemented and verified core shorthand matching, independent folder
eligibility and safely quoted current-folder placeholder expansion. Explicit
dotfile globs such as `.*` retain their meaning. Custom-action UI/navigation
integration is complete locally: top-level menu retains all configured actions,
disabling unavailable ones; context submenus always include Edit, including an
empty configuration. The separate toolbar anchors Edit at its far-right edge
and offers a right-click editing menu. Preferences opens the same editor.
Properties use Basic/Appearance Conditions tabs with command browsing, bounded
icon preview, placeholder help, prominent Show without selection, and preserved
Show on custom toolbar/output controls. Main editor retains the nested tree
with icon/name/description rows and compact side controls.

Clean native build and existing Beta 1 GUI suite passed. Six core regression
groups and thirteen custom-action GUI groups passed, including measured
far-right Edit geometry, menu availability, empty-configuration editing,
Preferences access, tabs, icon bounds, silent success and visible failure.
An initial toolbar alignment assertion caught a real positioning error; fixed
layout rather than weakening the assertion. Validation remains under /tmp.
Manual, portable notes and changelog updated. Downloaded Test 3 is unchanged.
No new package, commit, push or release is authorized by the design agreement.

### 3.33 Program/parameters and parameter legend agreement

The user supplied `build/caja-command.png` and `build/caja-legend.png` and
approved borrowing their command-entry features without replacing the agreed
Thunar-style arrangement:

- Separate Program and Parameters. Program accepts one executable name found
  on host PATH (`bash`, `thunar`, `mono`, `wine`) or a full executable path,
  typed or selected with Browse. Arguments go in Parameters.
- Working directory with Browse, defaulting to the active folder.
- Live command preview, without executing anything.
- Scrollable Parameter Legend.
- Additional placeholders for selection count, basename without extension,
  and extension, while retaining existing Swordfish placeholder meanings.

Existing full-command actions must remain compatible rather than being
silently split or reinterpreted. Paths with spaces must work safely.
Implemented locally. New actions use Program mode; existing commands retain
their original full-command mode without eager splitting. Optional fields
persist compatibly with older settings. Working directory accepts %p/%o/%d/%f
and %% as literal-path substitutions, defaults to the active directory, and
rejects missing/inaccessible directories. Programs resolve against host PATH
or a literal executable path. Preview never executes.

Added %c (actual selection count), %w/%W (basename without last extension),
%x/%X (last extension without dot). archive.tar.gz becomes archive.tar / gz;
.hidden has no extension. Empty extensions remain empty arguments; background
count remains zero even with current-folder fallback. Legend explains these.

User additionally approved Test Action: it shares preparation validation and
runs /bin/sh -n for syntax only, never executing the action. Reports Checks
Passed or clear errors; checks executable lookup in Program mode, placeholders
and directory validity. Explicitly does not promise application-option validity
or runtime success; legacy commands receive syntax checking, not arbitrary
shell-program resolution.

Native build, nine core regression groups, fourteen GUI groups and existing
Beta 1 session/UI regressions passed. Coverage includes legacy persistence,
hostile executable/cwd filenames, new placeholder quoting/edge cases, real
Program/Parameters/Browse fields, preview, scrollable legend and Test Action
success/failure dialogs. Side-effect marker tests prove checks do not run the
action. Validation remains under /tmp. Manual/portable notes/changelog updated.
No replacement package, commit, push or release requested.

### 3.34 System icons for custom actions: approved

The user supplied `build/icon choice.png` and `build/icon choice-2.png`:
custom-action icons should be selectable from installed system icons as well
as image files. Agreed implementation adds a searchable visual chooser with
system icons, Image Files and No Icon routes, preserving bounded toolbar
sizes. Portable resolution must use host icon data rather than only bundled
Swordfish assets.

Implemented locally. The chooser loads forty previews per page and supports
search, paging, Cancel, image selection and resetting to the default icon.
System selections persist `theme:NAME` and resolve host XDG themes, inheritance
and hicolor fallback; image selections persist absolute paths. PNG/JPEG/XPM
load natively; SVG uses the existing converter and cache. All sizes preserve
aspect ratio. Missing selected icons report an error.

Native build, sixteen custom-action GUI groups, nine core groups and existing
Beta 1 GUI/session regressions passed. Coverage includes synthetic host themes,
inherited/fallback names, portable host-vs-bundle lookup, image formats/bounds,
search/paging, cancellation and reset. Initial search-fixture failure targeted
the category combo's internal field rather than Search; corrected fixture
target selection while retaining the zero-results assertion. Manual, portable
notes and changelog updated. No replacement package or release yet.

### 3.35 Small editor improvements approved

The user approved prioritizing Duplicate Action, suggesting an installed
application's icon, and unsaved-change protection before another test build.
Implemented locally. Duplicate Action clones every field, assigns a new ID,
retains the parent, inserts beside its source and selects the copy.
Use Program Icon explicitly suggests an installed application's icon rather
than silently overwriting the user's choice. Editor and properties compare
meaningful fields and protect dirty Cancel/Escape/window-close routes with
Discard / Keep editing; unchanged dialogs close without a warning.
Native build, ten core and seventeen custom-action GUI regression groups,
and existing Beta 1 GUI/session regressions passed. Covers duplicate
selection/persistence, suggestion/overrides and dirty-close routes. Manual,
portable notes and changelog updated. No replacement package yet.
Import/export, action keyboard shortcuts and toolbar
icon-size/text options are deferred, not part of this implementation.

### 3.36 Custom-actions Test 4 delivery: 6 November

User requested a test build and download port. Built from an isolated snapshot
of current sources on /tmp, including sections 3.31-3.35. Debian 10/glibc 2.28
baseline; version remains 0.0.3-beta1. Actual packaged first-run welcome,
resize, graceful exit, settings persistence and restart smoke passed.
Removed portable-data before final packaging; archive exclusion verified.

Retained downloads: `build/beta1-test4-download/`, with matching source and
verified SHA256SUMS. Portable:
`Swordfish-Portable-0.0.3-beta1-test4.tar.gz`, 80,388,098 bytes.
SHA256 `11476c00223d9ed13cd6db41c12765434c35f00a90cfc1886077e174fd1c1d40`.
Matching source:
`Swordfish-FM-0.0.3-beta1-test4-source.tar.gz`.
SHA256 `31b3d9b1dcc2d2a7a376d57f4f9d470e4a65181a120ad465beed0abad4cc01d9`.

Stopped the Test 3 server and served only the Test 4 directory on port 8765,
handle `beta1-test4-download-server`. Local archive returned HTTP 200; forwarded
Codespaces endpoint responded with its sign-in redirect. Stop the server after
download confirmation. Previous test archives are preserved; temporary expanded
Test 4 source/bundle and smoke profile cleaned, build log retained on /tmp.
Real-machine testing remains pending. No commit, push or release.

### 3.37 Test 4 command-entry feedback and simplified modes

The user reported disabled/uneditable command fields and too many competing
entry boxes in `build/custom-action-config.png`. Cause: a legacy action showed
its editable full command alongside disabled Program/Parameters fields.
Agreed Caja-style simplification: show only Program/Parameters normally;
Advanced: full shell command replaces them with one editable Command field.
Working directory and preview stay visible. Preserve saved legacy command
bytes and mode; do not silently split shell commands.

Implemented locally, with reduced field minimum widths. Native build and all
seventeen action GUI groups pass; added explicit visibility assertions for
both modes alongside existing compatibility/editability checks. Manual and
portable notes updated. Downloaded Test 4 remains unchanged; no new archive.

### 3.38 Built-in toolbar editor and image-file previews

The user selected the previously agreed main-toolbar editor as the next item,
then requested previews for images in the custom-action icon chooser.

Added **View → Customize Main Toolbars…** for the General, Tools and Panel
toolbars. Each editor keeps its built-in commands on their original native
FOX targets/selectors and supports add/remove, reordering, separators and
restoring defaults. Configuration is stored separately from Custom Actions;
address, tab and custom-action toolbars are not included. Saved entries are
validated against the available command catalog before use.

The custom-action **Image Files** route now browses a selected folder, shows
image thumbnails and a larger preview for the selected image, and retains the
existing image validation and aspect-ratio handling.

Native build and all eighteen custom-action GUI regression groups passed.
Coverage includes a preconfigured startup toolbar, native target preservation,
editing/persistence, canceled and applied Restore Defaults, image thumbnails,
large preview and cancellation. Manual, portable notes and changelog updated.
No replacement package, commit or push requested.

### 3.39 Test 8 acceptance, toolbar rollback and 0.0.3 beta 1: 6 November

Tests 5-7 exposed toolbar regressions on the user's machine despite local
regressions passing: missing right-click menus, excess separators, ineffective
overflow controls and missing zoom access. Attempts to repair the presentation
layer were rejected in favor of restoring the working built-in toolbars.
Section 3.38 is historical: its built-in toolbar editor is no longer present.

The final rollback removes the toolbar editor, right-click presentation menus,
icon-size/display preferences, overflow controls, separator parking and special
toolbar mouse routing/application-dispatch workaround. Native General, Tools and
Panel toolbar commands and separators were compared directly with the original
source and match. Old customization registry entries are ignored, not migrated
into the retained interface. File-panel zoom remains; no toolbar icon-size
preference remains.

Retained and validated:

- Custom Actions creation/editing/duplication, folders/separators, conditions,
  placeholders, save/reload, confirmation, terminal and host-safe execution.
- Top-level Custom Actions, file/background contextual actions, Tools and
  Preferences access, plus the separate labeled custom toolbar and rightmost
  main Settings icon with the "Edit Custom Actions" tooltip.
- Maximizable system-icon chooser with a responsive labeled grid, categories
  from freedesktop Context metadata or standard directory names, and search.
- Image Files opens the normal file chooser with a bounded live preview below
  the left sidebar. Accept closes both choosers and applies the icon directly
  to Properties; cancel preserves the previous choice. No extra preview window.
- The manual, integration options, column preferences and other Beta 1 fixes
  documented in the changelog.

Test 8 was built on Debian 10/glibc 2.28. Model regressions, full local build,
GUI regressions with/without Fluxbox, real pointer image selection, actual
maximization, invalid-image errors, settings persistence and clean teardown
passed. The GUI suite also passed against Debian-built objects and packaged
theme icons. The actual portable launcher passed first-run, resize, clean exit
and restart checks. On 6 November the user reported "seems OK" and authorized
publication, then requested documentation first, commit/push/release second,
and safe disk cleanup last.

Release tag: `swordfish-0.0.3-beta1`; title: **Swordfish 0.0.3 beta 1**.
The user explicitly chose GitHub's Latest badge while retaining beta labeling;
GitHub cannot mark a prerelease as Latest, so this release is not marked with
the platform's prerelease flag. This is not a claim of final 0.0.3 stability.
The stable 0.0.2 release/tag/assets must remain unchanged.

Publish matching portable ZIP/tar.gz, source archive, offline-manual ZIP and
SHA256SUMS. Exclude portable-data, test profiles and build logs. Preserve manual
illustrations in source and packages; only obsolete test screenshots/downloads
and known temporary build products are cleanup candidates. Never use a broad
git reset/clean to perform this cleanup.

### 3.40 Beta 1 startup delay fixed locally: 7 November

The user reported that published 0.0.3 beta 1 started slowly. Their MX Linux
measurements (`build/measure-startup.py`, alternating 3-5 runs against Xfe)
isolated the delay to Custom Actions using `theme:` icons in `xferc`. Removing
only those icon lines restored normal startup. The cause was startup icon
resolution building the complete system-icon chooser catalog by scanning every
installed theme.

Fix, committed locally as `a62bc2e` on top of `64dfde3` (not pushed):
configured theme icon names are batched and resolved through a targeted,
cached lookup. The full catalog is built only when the icon chooser opens.
Theme precedence, raster/SVG/size selection and pixmaps fallback are preserved
and covered by expanded GUI regressions. Native build plus both Custom Actions
regression suites passed before and after the commit; the committed source
matched the delivered test build byte-for-byte.

The user's matched run on 7 November, using separate temporary copies of the
same `xferc` with four theme icons (medians: main window / Ctrl+F search ready):

| Build | Swordfish | Xfe in the same run |
|---|---:|---:|
| Published beta 1 | 4.07 s / 4.56 s | 0.62 s / 1.08 s |
| Icon-startup test build | 0.90 s / 1.51 s | 0.63 s / 1.08 s |

The user also confirmed the four icons, launching an action and the folder,
opening the editor and the icon chooser all work in the test build.

Test build: `Swordfish-0.0.3-beta1-icon-startup-test.tar.gz`, SHA256
`39bc69016ab617c214d2d94e7585a4ad6a81340773eab639a5d013e2fe6d2390`;
source SHA256
`34ecad8521c91c602082fa64324c68777c60661bd88bb81ac9ee2a9fed0b4621`.
Both remain in `build/` with their SHA256SUMS file. The user installed the
test build at `~/Applications/Swordfish-0.0.3-beta1-icon-startup-test` and will
retest it later. If it passes, work resumes on features and modifications.
Pushing or publishing the fix still requires explicit permission. The
published beta 1 and stable 0.0.2 releases are unchanged.

The user later retested this build and reported it working.

### 3.41 Custom Action Properties simplified to one Command field (uncommitted)

The user asked for the full shell command to be the only command-entry method.
Changes in `src/CustomActionsUI.cpp`:

- Program, Parameters, the **Advanced: full shell command** checkbox and the
  live command preview were removed. One **Command** field remains; its
  Browse inserts a quoted program/script path (with `%` escaped as `%%`).
- **Show on custom toolbar** moved to a **Toolbar** group at the top of the
  Appearance Conditions tab for actions. Folders have no Appearance tab, so
  their checkbox stays on Basic.
- Help labels, the Parameter Legend, Test Action messages and the tooltip were
  reworded for the single command. New actions use command mode
  (`programMode = false`).
- Compatibility: the data model is unchanged. Program-mode actions saved by
  earlier test builds open as one equivalent command via the new
  `CustomActions::commandText()` (quotes unusual program paths, doubles `%`).
  If the text is not edited, the action is kept exactly as stored, so no
  false unsaved-changes prompt appears. Edited text is saved as a normal
  command, clearing Program/Parameters. Execution of program mode is unchanged.
- Layout follow-up (user review of screenshots): the placeholder list has a
  fixed width with Insert beside it; Parameter Legend and Test Action moved to
  their own line below. The dialog can be maximized. The user chose to keep
  the text fields at their fixed width rather than stretching with the window.

Tests: the core suite now checks that a converted command (path with spaces, a
quote and `%`) produces identical output. The GUI suite checks the new field
layout, no preview/mode switch, the toolbar checkbox location, and that a
program-mode action opens as one command and closes without a prompt.
`make -C src`, `tests/run-custom-actions-regression.sh` and
`SWORDFISH_TEST_WM=1 tests/run-custom-actions-ui-regression.sh` all passed.
`portable/README.md`, `docs/manual/index.html` and `CHANGELOG.md` were updated.
Not committed, packaged or pushed.

### 3.42 Unmounted Devices labels use muted text (uncommitted)

The user clarified the first item in `build/for discussion.txt`: connected
unmounted USB drives and internal partitions, and disconnected network shares,
should be visibly muted until mounted/reconnected. A safely ejected USB drive
should disappear once the system removes it; ejecting a disconnected share
forgets its Devices entry.

`src/Places.cpp` now paints enabled unmounted device labels with a muted color
derived from the active theme's text and background, including the selected
colors. It preserves FOX's icon, label, focus and selection geometry. The
color keeps at least 4.5:1 contrast when possible; if further muting cannot
maintain that contrast, the theme's original foreground is retained. The
existing `(unmounted)` suffix still identifies the state in that case. Mounted
labels, actions, mount/eject controls and enabled/clickable behavior are
unchanged. Connected unmounted devices remain available to mount; remembered
GVFS shares remain reconnectable for the current session.

Validation: `make -C src -j2` passed. The focused
`tests/run-folder-expansion-regression.sh` passed with a staged icon prefix:
it checks light/dark and selected colors, contrast and FOX drawing geometry;
simulates USB/internal mount-unmount transitions and USB ejection; and checks
share disconnect, reconnect and eject. Its host `lsblk` query is read-only;
device and share actions in the regression use fixtures. No physical hardware
or real network share was tested. The user has not tested this change yet.
The portable README, manual and changelog were updated. No test package,
commit, push or release was made.

### 3.43 Flat play/pause/eject device icons (uncommitted)

The user asked for video-player-style device controls: play for Mount, pause
for Unmount (the mount is "still there ready to resume") and eject for Eject.
They must be flat line drawings, black on light backgrounds and white on dark
ones, everywhere except Close Archive Folder.

The reference sites could not be fetched, so the symbols are original
geometry defined once in `src/icons.cpp` (`deviceSymbolOutlines`).
`drawDeviceSymbol` draws them in sidebar device rows (`src/Places.cpp`),
replacing the bordered green play, red stop and red eject shapes; hit areas
are unchanged. `loadAppIcons` also generates antialiased
`minidevicemounticon`, `minideviceunmounticon` and `minideviceejecticon`,
sized like `minimount.png` and blended over the theme base color. These replace
the device Mount/Unmount/Eject icons in `DirPanel.cpp`, `FilePanel.cpp` and the
Tools menu/toolbar in `XFileExplorer.cpp`. `deviceSymbolColor` chooses black
or white by higher contrast with the actual background (including selected
rows). Close Archive Folder still uses `miniunmounticon`; theme PNGs are not
changed.

Review feedback: the first preview was fuzzy (strokes off the pixel grid) and
the user wanted solid pause bars. `deviceSymbolShapes` now maps the design
symmetrically onto whole pixels (stroke 2 px at 16-20 px sizes), pause is two
filled bars, and only diagonal edges are antialiased. The user also asked to
drop the `(unmounted)` suffix when dimming works: `drawUnmountedDevice` strips
the translated suffix from the drawn label whenever the muted color differs
from the theme text; the item text itself still carries the suffix, so the
fallback for undimmable themes is unchanged.

Validation: `make -C src -j2` and the folder-expansion regression (44 PASS,
tests updated for the suffix rule) passed with a staged icon prefix. A preview
was rendered from the real generated icon pixels via a temporary harness; the
user has not tested a build yet. No test package, commit, push or release.

### 3.44 Custom toolbar icon size (uncommitted)

The user requested a Preferences-only toolbar icon size (no context menu).
A first attempt also covered the General/Tools/Panel toolbars by swapping in
enlarged copies after construction. It started crashing with heap corruption
(valgrind: invalid writes in the `XFileExplorer` constructor). This was caused
by stale objects after a header change, and a clean `make -C src clean` rebuild
fixed it. However, the user recalled that main toolbar changes were what forced
the Beta 1 rollback (3.39) and chose **custom toolbar only**. The main toolbar
code was removed; `XFileExplorer.cpp` contains only the 3.43 icon swaps.

Implementation: `SETTINGS/customtoolbariconsize` (16/24/32, read via
`xf_toolbariconsize`). `CustomActionsUI::rebuild` gives toolbar buttons
separate icons: actions with an image or `theme:` icon are reloaded from the
source at the larger size (quality depends on the source); fallback/builtin icons use
`xf_toolbaricon` (24 = smooth, 32 = exact doubling; device symbols redrawn).
Menus keep normal icons. Preferences applies the change immediately by
rebuilding the custom toolbar. Note that the Makefile does not track header
dependencies reliably, so run a clean rebuild after header edits.

Follow-up preflight found that wide icons could shrink instead of grow because
the reload size used the icon's height rather than the standard toolbar size.
The loader now uses the standard size as its bounding box. The GUI regression
was updated for the new Preferences setting and checks wide file and system
icons, normal/medium/large sizes, disk persistence, Cancel, normal menu icons,
and unchanged main-toolbar icons.

Validation: clean build; launched under Xvfb at 16/24/32 with sample actions.
The native build and Custom Actions model and GUI regressions passed. The
folder-expansion and search-window regressions also passed when linked with
`-lXrandr`, required by the current local build configuration. The user has not
tested these local changes yet.

### 3.45 Discussion-list triage before a test build

On 8 November the user had about one hour and asked which discussion items
could be completed quickly and safely. The list still contains several items
that are already implemented: per-tab column widths, the always-visible
archive-folder action for supported archives with a missing-`archivemount`
message, the menu-bar Preferences button, Copy Path, and grouped Copy/Move/Link
actions including Other Pane. The user manual already exists as bundled offline
HTML. Online publication, version-numbering policy and the meaning of
"detailed representation of ui" still need discussion.

The dimmed device labels, play/pause/eject controls, simplified Custom Action
dialog and custom-toolbar icon-size setting are local changes awaiting user
testing. The wide-icon issue found during this preflight was fixed and tested
as recorded in section 3.44. The larger freedesktop multi-size icon/theme plan
is documented in `build/for discussion.txt` and should not be rushed into this
test build. No new test package, commit, push or release was made during this
triage.

### 3.46 Beta 1 updates test build (local, uncommitted)

The user approved a separate portable test build, not a release. It includes
the Custom Action dialog, dimmed unmounted devices, play/pause/eject controls
and custom-toolbar icon sizing described in sections 3.41-3.44. The larger
freedesktop icon/theme replacement remains deferred. No commit, push, published
release or change to the user's installed Beta 1 was made for these updates.

The x86-64 bundle was built from a frozen working-tree snapshot on Debian 10
(glibc 2.28). The local download directory is
`build/beta1-updates-test-download-20261108/`; it is ignored by Git and must
not be mistaken for a permanent release. The source archive matches the build
snapshot and predates this history entry:

| Archive | SHA-256 |
|---|---|
| `Swordfish-0.0.3-beta1-updates-test.tar.gz` | `544447ef8ee9015026a7b61f5c9eba9aa6d594876e4c5ffd93058e6d225eb3d4` |
| `Swordfish-FM-0.0.3-beta1-updates-test-source.tar.gz` | `ec633cbc217be94ed0f9e0f28c3e3374b0bbd3a8d98300e5f3c8b96204509f63` |

Both archive checksums were verified. The portable archive omits
`portable-data`; on normal launch it creates its own profile in the extracted
test folder. Existing Beta 1 settings may be **copied**, not moved, into the
test profile if the user wants their Custom Actions.

Validation used the extracted archive and a separate temporary HOME under
Xvfb with a window manager: first launch, resizing, clean exit, saved settings
and restart passed. The Custom Actions GUI regression also passed with the
portable-built object files and packaged default icons. Earlier native build,
Custom Actions, device and search regressions are recorded above. The user has
not yet tested this build and said they will test it later; no physical devices
were exercised in these checks. The user normally extracts the archive with
Archive Manager and runs `AppRun`; terminal commands are not required.

After delivery, the user asked to clean disk space. The verified temporary
source snapshot, build copies and extracted portable output were removed,
along with the unused `swordfish-portable-builder:debian-buster-slim` Docker
image. The next portable build will need to rebuild that image and may require
network access. The test binary and matching source archives, checksums,
earlier test and release files, and `build/for discussion.txt` were retained.
The private download server was left running, but its link depends on the
Codespace remaining available and may need to be restarted in a later session.

Package inspection also found 18 dangling Swordfish-named theme links created
by `iconlinks.sh`; the same links and absent targets are present in the
previous icon-startup test package. The application currently loads its window
icons by other names, and the hicolor application icons are present. This
pre-existing packaging issue was not changed during the time-limited test build.

### 3.47 Appearance Preferences usability feedback (pending)

The user initially could not find the toolbar icon-size setting. After its
location was explained, they supplied `build/appearance.png`, showing the
Appearance page with Large (2x) selected. This confirms initial UI inspection,
not successful testing of icon sizing or physical-device behavior.

The user asked to make a note, not implement another build: rename the section
to **Tool Bar Icon Size** and replace the dropdown with three clearly labeled
choices, **16**, **24**, and **32** pixels. Mutually exclusive radio buttons
are the suitable form of the requested radio-button/tick-box choice; keep the
Custom Actions toolbar scope explicit and leave main-toolbar sizing deferred.

The Appearance page construction also needs review. The screenshot shows
stretched controls and a partly obscured lower row in Custom Colors. Review
grouping, widths and resizing so controls remain visible and the size setting
is easy to find; the final page layout still needs discussion. This follow-up
is recorded in `build/for discussion.txt`. The screenshot and discussion file
are local, Git-ignored resources. No application code, test archive, commit,
push or release was changed for this note.

### 3.48 Nested portable launch breaks host networking (local fix)

The user reported that the updates test discovered only their own computer
and that unmounting an existing SMB share failed with "Containing mount does
not exist" (`build/error-unmount.png`). The earlier icon-startup test still
worked. They had launched the new test's `AppRun` from the older Swordfish.
Closing the test and starting it from Thunar restored operation, as confirmed
by the user. Switching file managers is a workaround, not the required UX.
The user also confirmed that launching through a Custom Action in the older
build works. Custom Actions already wraps execution with `xf_hostcommand`;
that clean launch route explains the difference from directly running the file.

Discovery, unmount code and build-helper logic are unchanged from Beta 1.
The two delivered test archives also contain identical launchers. The launcher
unconditionally overwrote `SWORDFISH_HOST_*`, recording the older portable
process's private PATH, libraries, XDG paths and GIO modules as the desktop
environment. Later host commands restored that contaminated environment.

`portable/AppRun` now preserves already-recorded original host settings,
including explicitly empty library/module values. First-launch capture,
separate portable profiles, preview-loader setup and companion launchers are
unchanged. The new `tests/portable-launcher-regression.py` reproduced the
nested-launch failures before the fix; it covers defaults, custom host paths,
inherited portable settings, empty host values, two-launcher chaining and
AppImage/companion profiles. No C++ or device-operation changes are required.
All six launcher regressions pass. A fixture using the actual older archived
`AppRun` also passes when chained into the corrected launcher.

The corrected package is `Swordfish-0.0.3-beta1-updates-test2`, stored in
`build/beta1-updates-test2-download-20261108/`. It reuses the verified updates
test's binaries and libraries, changing only `AppRun` and the root README;
checksums verified all 9,450 other regular runtime files were unchanged.
The matching source archive retains the original application sources and adds
the corrected launcher, its regression tests and updated documentation.

| Archive | SHA-256 |
|---|---|
| `Swordfish-0.0.3-beta1-updates-test2.tar.gz` | `37c25fa7927635a99b13035750b4e3a2cf8b20a08a43685083f69249bd4c8785` |
| `Swordfish-FM-0.0.3-beta1-updates-test2-source.tar.gz` | `96e36c52b6d5728c562a517982b2d540b813a994e9278366a88d6d56ebe44bc9` |

The extracted corrected archive passed first launch, saved settings, resizing,
clean shutdown and restart under Xvfb, both directly and through the actual
older archived launcher with a fixture application forwarding to the new app.
The real running process preserved the original host PATH, library path and
GIO module settings. The matching source archive predates this delivery entry.
The corrected archives and checksums are served separately on private forwarded
port 8766; the earlier download on 8765 was not replaced. Temporary extraction,
fixture and packaging copies were cleaned up after verification.

The user tested the corrected build and confirmed it is working. This confirms
the reported network discovery and share-unmount regression is resolved on
their setup; it does not validate unrelated physical-device operations. The
Appearance-page/radio-button request in section 3.47 remains pending.
No commit, push or published release was requested.

### 3.49 Framed device control icons (uncommitted)

After testing, the user asked for two changes to the flat device symbols from
section 3.43, to do next time:

- Draw the Mount (play) and Unmount (pause) symbols inside a square or circle.
- Fix the Eject symbol: it looks distorted. The user preferred the earlier eject
  design from before the pixel-grid adjustment in section 3.43.

The symbols are drawn in `src/icons.cpp` and `src/Places.cpp`. Check them at
real size on light and dark themes before the next test build.

The user supplied comparison screenshots `build/icons.png` (current flat black
symbols without frames) and `build/old icons.png` (earlier framed square
buttons with coloured symbols: red dot, green play, red eject with base bar).
The framed buttons and old eject shape are the preferred direction.
The user then rejected the red dot (ugly) and fixed red/green colours (they do
not work on all backgrounds). Plan: square frames and the old eject shape, with
play/pause/eject symbols and frames drawn in one contrast-chosen colour.

Implemented locally: `deviceSymbolShapes` now draws a thin square frame plus a
solid play triangle, two pause bars, or a solid eject triangle over a bar, all
pixel-aligned. Sidebar rows (`src/Places.cpp`) now use the same smoothed
`makeDeviceIcon` rendering through a per-background cache instead of separate
line drawing; `deviceSymbolColor` is internal. Validation: `make -C src`
without warnings; folder-expansion regression 44 PASS (needs `-lXrandr` locally);
preview `build/v3-icons-preview.png` rendered from the real code at 16/20/24/32
px on white, grey and dark backgrounds. No test build, commit or release.

User note: play/pause/eject exist in most freedesktop themes as
`media-playback-start`, `media-playback-pause` and `media-eject` (present in
Adwaita and Humanity, not in the bundled sets). Stage 3 should map to them when
a theme provides them, keeping the drawn symbols as fallback.

Further user notes for Stage 3 and later: most themes also provide device and
network-share icons (`drive-harddisk`, `drive-removable-media`, `media-optical`,
`computer`, `network-server`, `network-workgroup`, `folder-remote`), so sidebar
rows should map to them with bundled fallbacks. A future build could extend
network discovery to FTP, SSH/SFTP, media servers, WebDAV and NFS, each with a
distinct theme icon. Recorded only; not designed or implemented.

Test 2 feedback (8-9 Nov): the user confirmed network-share mount, unmount and
eject work. USB was initially unavailable; on 9 November the user reported that
the USB test passed.

Unmounting an internal partition asked for an administrator password
(`build/pw.png`: "mounted by another user"); `build/umerror.png` shows
`NotAuthorizedDismissed` after the prompt was cancelled. The user first reported
that Thunar and Caja did not ask, then corrected this: both also ask when
unmounting the same partition. Swordfish uses host `udisksctl unmount -b`, with
authorization handled by UDisks/Polkit. No code or system policy was changed.

### 3.50 Pre-modularization baseline and additional requests (discussion)

The user wants a stable, tested build that can be committed and pushed before
starting a modularization branch. Current source is not identical to updates
test 2: comparison of regular source/test/portable files found 137 matching
files and three changed icon-related files (`src/icons.cpp`, `src/icons.h`,
`src/Places.cpp`). The framed icon revision still needs testing in a portable
build. Documentation has also changed; generated build and translation changes
must be reviewed separately rather than committed indiscriminately.

The user proposed six further items on 9 November, not yet implemented:

- Put transparent PNG, JPG and alternative application icons in an `app-icon`
  folder inside the main folder. Confirm whether this means the extracted
  portable root beside `AppRun`. Existing folder and circular artwork is
  available; JPG cannot preserve transparency.
- Add three or four smaller zoom-out levels because increased DPI makes icons
  too large. Confirm which icon surfaces should change. Current file zoom has
  five steps and affects Details icons as well as Icons/Thumbnails; preserve
  existing saved zoom choices when extending it.
- Make the default address bar editable text with dropdown history. Current
  pane bars have a separate history arrow, breadcrumbs/read-only text and a
  temporary text editor. Clarify new-profile defaults versus existing choices.
- Make the root-launch toolbar icon red and root-window title bar/borders red.
  Native title-bar/border colours are generally window-manager controlled;
  an application-owned red warning/border is an alternative, not yet approved.
- Add Batch Rename to Tools, accepting a selected folder or multiple files.
  Reuse the existing `RenameDialog`; clarify whether selecting a folder means
  its contents or renaming the folder itself.
- Show the dragged column/tab and its drop position, like Firefox. Existing
  column and tab reordering lacks that feedback; preserve resizing, tab state,
  file dropping and hover-to-switch behaviour.

These are requests for scope discussion, not all purely cosmetic changes.

Implementation (9 November, uncommitted, not yet user-tested). The user chose
"do any items that can be done safely":

- `app-icon/`: folder and circle artwork as transparent 256/512 PNGs and white
  512 JPGs, plus 256/512 shield JPGs from `logo.jpg`. Installed to
  `share/swordfish/app-icon`; the portable root gets an `app-icon` symlink.
- Zoom: three extra zoom-out steps (icons 24/20/16, Details rows 14/12/10).
  Saved steps 0-4 remain valid.
- Address bar: text mode is the default; local folders use a permanently
  editable path field. The existing history arrow beside Back is the dropdown.
  Fixed Preferences reading/writing `showpathlinker` while panels used
  `show_pathlinker`.
- Root: the root toolbar icon is tinted red in every theme; a root window has a
  red menu bar with white text. Title bar/border colours stay WM-controlled.
- Tools > Bulk Rename... (reusing the existing translated label). Multiple items
  work as before; one selected folder renames its direct contents, sorted
  naturally, including hidden files only when shown. An empty folder shows an
  information message.
- Drag preview for columns/tabs: not attempted; deferred as riskier.

Validation: clean `src` build; Custom Actions regression and UI regression
(including new zoom-out test); portable launcher regression; staged
`make install`; folder-expansion regression 44/44 (run from a copy with
`-lXrandr`, a pre-existing link omission in the repository script). Xvfb
screenshots confirmed the editable path field and navigation, red root menu
bar and icon, Bulk Rename dialog listing a folder's contents, an actual rename
on disk, and the empty-folder message.

Baseline test build (9 November, user-approved): built from a frozen snapshot
on Debian 10 / glibc 2.28 as `Swordfish-0.0.3-beta1-baseline-test.tar.gz`
(SHA-256 `d63edd1e72444789ca0ca51db7527fc9d8733ce223a85f10708c908b8b8658fc`)
with matching source archive (SHA-256
`c735d20e7c7e198ca641ec64df5ec65523c1747441e29803e749f8484507e208`) in
`build/baseline-test-download-20261109/`. It also contains the untested framed
device icons. The portable first-launch smoke test passed. Awaiting user
testing; no commit, push or branch was made.

User feedback on that build: no visible history arrow and no way to switch to
breadcrumbs. Fix: the Folder History arrow moved from beside Back to the right
end of the address field, dropping its list down below the arrow (it stays
greyed out until there is history). The pencil button now toggles
`show_pathlinker` (text/breadcrumbs) for both panels, saved immediately;
Ctrl+L still focuses/edits the path. Preferences re-reads the setting each
time it opens so it cannot overwrite the toggle. Verified in Xvfb (history
list, toggle, persistence after restart) and with the Custom Actions, UI,
portable launcher and folder-expansion regressions. Rebuilt as
`Swordfish-0.0.3-beta1-baseline-test2.tar.gz` (SHA-256
`dc2eb9f9e316f6da07d68a3d763adfcb98c372da69b4e64bf1cb26e5d95f21e2`) in
`build/baseline-test2-download-20261109/`; smoke test passed.

The user confirmed the old builds' path-linker preference did not work and
found its wording ambiguous. Following their suggestion, the working-tree
preference is now labelled **Default address bar mode**, with **Text** and
**Breadcrumbs** choices. It uses the same saved setting as the address-bar
switch. Fixed the text field remaining visible alongside breadcrumbs when a
Preferences change refreshes the panes without an immediate restart.
A clean source build and the UI regression passed; isolated Xvfb checks
confirmed that each choice survives an application restart. This change is
not included in baseline test 2, and no new portable build was made.

Follow-up (9 November): the user asked to keep things simple — make the
existing history buttons clearer and the mode setting clearer. The setting is
now two radio buttons in a **Default address bar mode** group: **Button mode
(breadcrumbs)** and **Edit mode (text)** (same `show_pathlinker` key). The
pane Folder History arrow returned beside Back (its original position); it and
the top toolbar's Back/Forward history arrows now share `xf_historybutton()`:
raised, thick-framed, larger arrow scaled by `screenres`. The pane list drops
down from the arrow's left edge, clamped to the screen; the toolbar lists open
below their buttons instead of at fixed offsets. Clean `src` build; Custom
Actions regression and the GUI regression (6 consecutive runs) passed,
covering both panes, both modes, empty/populated history and selection.
Not yet in a portable build.

Trash bug (9 November, all builds): Places → Trash showed "Folder
~/.local/share/Trash/files doesn't exist", and trashed files were invisible to
Thunar/Caja (`trash:///`). Cause: portable `AppRun` redirects `XDG_DATA_HOME`
into the bundle, so every trash path built from `xdgdatahome` pointed at a
private trash inside the bundle, while Places hard-coded the real
`~/.local/share/Trash/files`, which does not exist until something is trashed.
Fix: new `xf_trashdatahome()` (prefers `SWORDFISH_HOST_XDG_DATA_HOME`, then an
absolute `XDG_DATA_HOME`, then `$HOME/.local/share`) is used for all trash
paths including Places; `DirPanel::onCmdGotoPlace` and `FilePanel::navigatePane`
create the trash `files`/`info` folders (0700) on demand. Verified under a
portable-like environment that startup creates the host trash and no bundle
trash; both regressions pass. Note: items trashed by older portable builds
remain in the bundle's private `data/Trash` and will not appear in the new view.
This fixed Home Trash only, not the combined mounted-drive view provided by
desktop file managers; see section 3.51.

Trash controls (9 November): the user found no visible way to empty the trash
(the existing Trash menu / Ctrl-Del was overlooked). Added, Caja-style, a
**Trash** bar above the file list (`FilePanel::trashbar`, toggled in
`onUpdStatus`) shown only while that panel displays the trash, with
**Restore Selected Items** (activates that panel, then restores to each item's
original location) and **Empty Trash**; plus **Empty Trash** in the sidebar
right-click menu of the Trash can place (`DirPanel::onSidebarPopup`). Trash
columns now match Caja's Name, Size, Type, Trashed On and Original Location
order. The bar's Empty button forwards via
`ID_TRASHBAR_EMPTY` because `mainWindow` is still NULL while panels are
constructed. Verified in Xvfb: bar shows/hides, Restore enables on selection
and restores, both Empty paths confirm and empty `files`/`info`.

Integration / toolbar-size follow-up: the user reported repeated launcher
creation and an error when changing toolbar size, even though integration
appeared unchecked. The screenshot showed refusal to remove a modified desktop
entry. Ownership verification failure had cleared the displayed choices, and
every Preferences Accept reapplied integration, including unrelated saves.
Recorded choices now remain visible on verification failure; only integration
controls are disabled with an explicit warning. Other preferences still save.
Integration is applied only when its choices or enabled command destination
change. Reapplying unchanged desktop/menu entries no longer calls `fchmod`
unnecessarily, preserving inode, mtime and ctime when permissions already match.
Strict refusal to overwrite or delete changed/unrelated launchers is retained.
Pure launch-only recreation has not been reproduced; no startup integration
apply call was found.

The specific request in section 3.47 is now implemented locally:
**Tool Bar Icon Size**, with **16 px**, **24 px**, **32 px** radio buttons.
This changes only the custom toolbar, retains DPI scaling, applies on Accept
and discards on Cancel. Broader Appearance-page redesign remains deferred.
A clean source build, System Integration regression and window-manager GUI
regression passed. Coverage includes radio exclusivity/layout, unchanged
launcher/state metadata across size saves, saving with a modified desktop
entry, and intentional integration removal versus Cancel.
Manual, portable notes and changelog updated. No new portable package,
commit or push; the baseline-test2 download remains unchanged.

Follow-up verification (9 November): the "launchers recreated" symptom is
caused by Preferences Accept, not startup. With inotify watching the launcher
folders, baseline test 2 produced ATTRIB/CLOSE_WRITE on both launchers and the
state file on every Accept with no changes; the current build produced none,
and three portable starts produced no events and identical checksums with
either build. Ownership is now recognised by the Swordfish marker comment or
the recorded Exec line, so a desktop-reformatted launcher keeps the choices
checked and enabled; only truly unrelated files lock the integration controls.
Unchanged launchers are opened read-only. Verified in Xvfb with the portable
bundle: modified launcher, select 32 px, Accept, no error dialog, launchers
unchanged, `customtoolbariconsize=32` saved.

Drag fixes (9 November): dragging to Chrome or a text editor failed because
Swordfish offered Move, which copy-only targets reject. When the pointer is
outside Swordfish, Move now becomes Copy (`xf_dragaction`), and the UI log
records `drag-to-other-program` accepted/rejected. The user also reported a
stop sign on clicking items in a writable MegaSync folder. Cause: a click with
slight movement starts a drag, and the cursor was chosen before the target's
XDND status reply arrived, so the first frame always showed stop and stayed
until the pointer moved again. `FXApp::dispatchEvent` in `foxhacks.cpp` now
updates the drag cursor when the status arrives. `FileList::onDragged` also
used `orgdirectory` (set only on DND enter, so empty on the first drag and
stale afterwards) for the read-only source check; it now uses the list's own
folder. Verified in Xvfb: short drags show the move cursor, a read-only target
folder still shows stop, and both regression suites pass.

The user then found that drags fail when the target is on another desktop
(FeatherPad on desktop 2, Chrome restored from the panel): the pointer becomes
normal and the file is lost, while Caja works. Cause: X releases a pointer grab
when the grab window becomes unviewable, and FOX grabs on the source widget.
`xf_keepdraggrab()` (called from `FileList`/`DirList::onBeginDrag`) moves the
active grab to a 1x1 override-redirect window at -10,-10 that is mapped with
`XMapRaised` (FOX `show()` does nothing because shells start with FLAG_SHOWN).
FOX still routes events to `mouseGrabWindow`, and `ungrab()` releases it.
Verified in Xvfb with fluxbox: drag, switch desktop, drop into FeatherPad
(file opened, log "accepted"); drag, minimize Swordfish, grab kept, released
on button up.

Pre-build checks: Escape cancels a drag and releases the grab; internal drops
still show Copy/Move/Link; two back-to-back cross-desktop drags both reach
FeatherPad. The Places sidebar has never supported dragging. Tree-tab drags still
failed: hovering over a folder during the drag expands it, and
`DirList::onExpanded` called `ungrab()`, which also released the helper's grab.
It now skips the ungrab while `isDragging()`. Verified: tree folder dragged
to a copy-only target on desktop 2 arrived (`file:///go`). The
folder-expansion regression passes; its script needs `-lXrandr` added to the
link line (missing before this work).

Baseline test 3 (9 November, end of day): built with
`./portable/build-portable.sh build/Swordfish-0.0.3-beta1-baseline-test3`
(Debian 10, glibc 2.28) and served from
`build/baseline-test3-download-20261109/` on port 8766 (test 2 remains on
8765). SHA-256 of the portable tarball:
`722b906645878ff68042c3e9e2b8177471a233eea2f316712d9d5d4b51f497a8`. Smoke
test of the extracted package: started normally, and a file dragged to a
program on another desktop arrived ("accepted" in `ui.log`). It contains the
trash bar and sidebar Empty Trash, clearer history arrows, address-mode radio
buttons, the launcher/toolbar-size fixes, and all drag fixes above.

Plan: the user tests test 3 the next day (cross-desktop and panel drags to
Chrome/FeatherPad, Tree-tab drags, plain clicks, internal Copy/Move/Link menu,
toolbar size, launchers after restart, trash buttons, address bar). If all
pass, commit and push as the stable baseline, then branch for
modularization. Nothing is committed yet. Disk clean-up removed superseded
test packages (icon-startup, beta1-updates 1 and 2, baseline test 1) and
temporary test folders; kept are `release-beta1`, baseline tests 2 and 3, and
the user's notes and screenshots in `build/`.

### 3.51. Combined Home and mounted-drive Trash (10 November 2026)

The user tested baseline test 3 from a fresh extraction. Places -> Trash opened
the correct host Home Trash. A disposable file trashed directly from Home in
Caja appeared in both programs, but items from a mounted Projects drive were
missing in Swordfish. The previous host-path fix was necessary but incomplete:
Caja combines Home Trash and per-volume Trash; Swordfish listed Home only.

The user approved a combined view, Restore to each item's original location,
and Empty Trash applying to Home plus mounted drives after confirmation.
Older private portable Trash must not be migrated or deleted automatically.

Implementation:

- Shared helpers discover the user's `.Trash-<uid>` and sticky `.Trash/<uid>`
  layouts from mounted filesystems, reject symlink/foreign-owned roots and
  deduplicate directories. They do not create per-volume Trash folders.
- The Home Trash listing includes mounted-drive items, keeping each row's real
  backing path and independent identity even when filenames match. Hidden
  trashed items remain visible. Periodic refresh detects other-drive changes
  and unmounts. The address bar retains the Home Trash navigation anchor.
- Metadata parsing accepts either field order, decodes percent escapes once,
  resolves volume-relative paths against their mount point and rejects
  relative paths escaping that mount. Properties and both restore routes use
  the same reader. New metadata is percent-encoded, including literal percent
  signs; creating missing Trash directories no longer skips writing metadata.
- Restore, clipboard, file operations, Properties, archive inputs and selected
  size commands use physical item paths rather than joining a displayed name
  onto Home Trash. Metadata cleanup requires the source to have actually
  disappeared; successful File operations cover mounted-drive paths too.
- Empty Trash confirms its combined scope, checks each folder, stops on
  failure/cancellation, preserves metadata for remaining items, and recreates
  removed files/info directories privately. Trash Size uses the same discovered
  locations. Unmounted drives and legacy private portable Trash are untouched.
- Ordinary folder listings and file operations avoid mounted-Trash discovery
  unless their paths could be inside Trash. Read/discovery errors are logged.

Validation uses disposable Home/volume fixtures and the existing mount-table
interposition, never real desktop Trash. Added checks cover both volume
layouts, duplicate names and selection after refresh, hidden folders,
percent-encoded and unordered metadata, descendant paths, invalid escape/NUL
paths, first-use metadata creation, symlink decoys, mount disappearance,
actual clipboard/Properties, actual Restore, Empty confirmation cancellation,
and a simulated deletion error preserving the remaining restore metadata.

Clean native rebuild and the full folder/device regression passed, as did
the Custom Actions model and window-manager GUI regressions. One initial
folder/device run hit its existing 150ms UI timing assertion later in unrelated
share-reconnection checks; subsequent complete runs passed without relaxing
the threshold. The folder runner now links Xrandr only when the configured
build uses it, matching the GUI runner's convention.

Independent re-verification (clean `make -C src` rebuild, real tmpfs drive
mounted at `/media/sftestvol`, disposable Home Trash, app driven on Xvfb):
both Home and drive items listed with correct original locations (including a
`%20`-encoded name); Restore moved the drive item back to
`/media/sftestvol/projects/sfm/drive note.txt` and removed its record; Empty
Trash counted both locations, Cancel kept everything, OK emptied both; with the
drive remounted read-only, Home was emptied, the drive item and its record were
kept, errors were shown and the app stayed running; unmounting the drive left
a working Home-only Trash view. Custom Actions model and GUI regressions
passed. Known cosmetic point: the read-only case shows two error boxes (file,
then folder).

Baseline test 4 (10 November, morning): built with
`JOBS=2 ./portable/build-portable.sh build/Swordfish-0.0.3-beta1-baseline-test4`
(Debian 10, glibc 2.28, about 6 minutes). It adds the multi-volume Trash fix to
test 3. Downloads, source (working-tree, non-ignored files) and `SHA256SUMS`
are in `build/baseline-test4-download-20261110/`, served on port 8767.
Portable SHA-256:
`ba579821736adc9b841f2aa27c667c89cf4af27e617049c84ee9f8793b4b3e3d`.
Smoke test: the extracted package started normally and showed the welcome
window.

Updated the changelog, portable notes and manual. No commit, push or branch
was made; baseline test 3 downloads remain unchanged.

User test (10 November, 11:10 UTC): the user downloaded and tested test 4 on
their machine and reported "trash fix passed".

### 3.52. MX Blues built-in theme (10 November 2026)

The user supplied `build/MX Blue.swordfish-theme` (named "MX Blues" inside)
and asked for it as a built-in theme called MX Blues, right after Current
Theme (index 1). Added to `PreferencesBox` before Swordfish with the file's
exact colors; `NUM_DEFAULT_THEMES` raised from 14 to 15 (custom themes are
stored separately as `THEMES/themeN`, so they are unaffected). Verified on
Xvfb after a clean rebuild: the list shows Current Theme, MX Blues, Swordfish,
...; selecting MX Blues and Accept saved basecolor `#29353b`, backcolor
`#1e242d`, listbackcolor `#0f3540`, highlightcolor `#113d48`. Not in test 4.

### 3.53. FTP unmount URI lookup (10 November 2026)

A tester reported that mounting an FTP server from the address bar worked,
but Unmount showed "Can't determine the network mount URI". The uploaded
screenshot and uploaded logs confirmed an FTP GVFS mount was opened and
browsed. `xf_gvfsmounturi()` handled SMB, SFTP and MTP but omitted FTP.

Added FTP to the existing host/user/port URI conversion, preserving encoded
usernames and targeting the mount root even from a nested directory. This
shared helper also supplies sidebar network-mount recognition. No mount,
authentication or unmount-command behavior was otherwise changed.

Incremental native build and the complete folder/network regression passed.
New assertions cover plain FTP, encoded login/custom port, nested paths and
missing host; real `File::mount()` calls with the fixture host `gio` verify
the two expected FTP unmount commands are executed. This is local fixture
verification, not a connection to the tester's server; real-server retesting
is pending. Not included in test 4; no new package, commit or push.

### 3.54. Network devices and read-only DLNA browsing (10 November 2026)

The user asked to extend discovery to FTP, SSH, media servers, printers and
network infrastructure, all before the baseline. Agreed scope: media is
read-only browsing (folders and server categories in the file pane, files
streamed to a player or the browser, Download saves copies); infrastructure
is advertised devices only, no port scanning; no "Send to TV".

Helper (`src/NetworkDiscovery.cpp`): SSDP M-SEARCH, mDNS (legacy unicast)
and WS-Discovery printers emit `SERVICE<TAB>kind<TAB>key<TAB>address<TAB>name
<TAB>url<TAB>sources` (kinds ftp, sftp, media, printer, router); local and
non-IPv4 addresses are skipped. Web pages are only accepted on the same host
(`sameHostPage`). New `--media LOCATION dlna://host:port/path` (SOAP Browse
with paging, read-only GVariant rows whose link is the stream URL) and
`--download URL FILE` (writes `FILE.part` with O_EXCL, links into place, never
overwrites, prints DONE).

GUI: `RemoteDirectory` treats `dlna://` as a server path (all share read-only
guards apply), keeps a media-server registry (persisted in `NETWORK MEDIA`),
and runs a sequential download queue with one "Download failed" summary.
`DirPanel` lists services as `SidebarItem::SERVICE` rows ("Name (kind)") and
opens them (media: pane; ftp/sftp: `resolveNetworkPath`; others: host
xdg-open). FilePanel streams/downloads; tabs are labelled with the server
name. Streaming via xdg-open disables startup notification, which otherwise
left a busy cursor (caught by the GUI regression).

Verified: clean native build without warnings; network-discovery, full
folder-expansion GUI (new device, media, stream and download checks),
custom-actions and custom-actions UI regressions. A real minidlna in the
codespace was browsed, downloaded from (byte-identical, no overwrite) and
discovered over SSDP from a Docker container; an Xvfb smoke of the patched
test-4 bundle opened its folders from the address bar. Not tested on a real
LAN, FTP/SFTP servers, printers or routers. No commit or push.

Baseline test 5 (10 November, 12:28 UTC): built with
`JOBS=2 ./portable/build-portable.sh build/Swordfish-0.0.3-beta1-baseline-test5`
(Debian 10, glibc 2.28). Adds network devices/DLNA browsing (this section),
MX Blues (3.52) and the FTP unmount fix (3.53) to test 4. Downloads, source and
`SHA256SUMS` are in `build/baseline-test5-download-20261110/`, served on port
8767. Portable SHA-256:
`033ffc65a44124c1160de3431b541ce80639bf8e13ce3ed147d02f28ba999b05`.
Smoke test: the extracted package started and exited cleanly; its
`swordfish-network` includes the `--media`/`--download` modes.

### 3.55. Media play choices and download progress (10 November 2026)

The user tested test 5 with Kodi and Jellyfin: double-click always went to
the browser (only Swordfish's own player setting was consulted, and the stream
is an http address), and downloads gave no feedback.

- Double-click order is now: the Swordfish audio/video player, then the
  desktop's default application for the file's MIME type (guessed from the
  name with GIO, looked up with `xf_defaultApplications`), then the browser
  through host `xdg-open`. Desktop applications run through `xf_hostcommand`
  with the stream URL appended.
- The media file context menu (one file selected) has **Play**, **Play With**
  (installed applications whose `MimeType` includes the type, the default
  first, plus **Web Browser**), **Copy Stream Address** (text clipboard) and
  **Download...**. Folders keep **Open / Download... / Refresh**.
- The helper's `--download` prints `PROGRESS <bytes> <total|-1>` lines
  (throttled to 250 ms) before `DONE`, and removes its `.part` file and exits
  130 on SIGTERM/SIGINT.
- `RemoteDirectory::download` now takes an owner window. The queue parses the
  progress lines and shows a non-modal **Media Download** window after 0.5 s
  (so quick downloads don't flash it): "Downloading N of M: name", a bar
  (bytes when the size is known, else files) and the byte count. **Hide**
  keeps it hidden until the batch ends; **Cancel Downloads**
  (`RemoteDirectory::cancelDownloads`) terminates the helper, removes the
  `.part` file, drops the queue and reports no error.

Verified: clean native build without warnings; network-discovery (new
progress, sized and SIGTERM cleanup checks), full folder-expansion GUI (menu
contents, clipboard, default application, Play With, browser, progress
window, Hide, Cancel), custom-actions and custom-actions UI regressions. The
GUI test now isolates system application folders. Not yet tested with real
Kodi/Jellyfin or a real player. No commit or push.

Baseline test 6 (10 November, 13:16 UTC): built with
`JOBS=2 ./portable/build-portable.sh build/Swordfish-0.0.3-beta1-baseline-test6`
(Debian 10, glibc 2.28). Test 5 plus this section. Downloads, source and
`SHA256SUMS` are in `build/baseline-test6-download-20261110/`, served on port
8767 (test 5 server stopped). Portable SHA-256:
`0c9dedcf720431204215f3f6cd390fae29eada3fab6c663202f8e456b11890b0`.
Smoke test: the extracted package started under Xvfb and kept running; its
binaries contain the new menu items and the helper's PROGRESS output.

Feedback on test 6: **Play With** listed applications that cannot play the
file (it took every application whose `MimeType` includes the type, such as
editors), and offered no way to reach the regular Open With dialog. Changes:

- `DesktopApplication` gained `acceptsUrls` (Exec has `%u`/`%U`). Besides the
  desktop default, Play With lists only applications that accept URLs and
  have a `Player`, `TV` or `Viewer` category, excluding `WebBrowser` ones
  (covered by **Web Browser**).
- **Other Application...** opens the regular Open With dialog.
  `HistInputDialog::setOpenWithContext` takes an optional known MIME type,
  because `file` cannot inspect a stream. "Remember" saves a Swordfish
  association for the extension.
- Double-click now also honours a Swordfish association that is a real
  command; `<placeholder>` associations still only map to the audio/video
  player settings. Commands outside the bundle (`swordfish-open`, `swf*`,
  `xfw`) run through `xf_hostcommand`, like the regular Open With.

Verified: clean rebuild without warnings; all four suites pass. The GUI test
adds an editor and a `%F`-only player that must not appear, plus Other
Application with and without Remember. No commit or push.

Baseline test 7 (10 November, 13:40 UTC): built with
`JOBS=2 ./portable/build-portable.sh build/Swordfish-0.0.3-beta1-baseline-test7`
(Debian 10, glibc 2.28). Test 6 plus the Play With filtering and Other
Application. Downloads, source and `SHA256SUMS` are in
`build/baseline-test7-download-20261110/`, served on port 8767 (test 6 server
stopped). Portable SHA-256:
`9185071f2574da1d19cb9a4374f10d9fdb452307c0cc053f430cd978359bc20d`.
Smoke test: the extracted package started under Xvfb and kept running.

### 3.56. Swordfish 0.0.3 beta 2 released (10 November 2026)

The user tested baseline test 7 ("all done") and asked to commit, push and
publish beta 2. `configure.ac` and `configure` now say `0.0.3-beta2`; README,
portable/README, the manual, RELEASE-NOTES and the CHANGELOG heading were
updated. Release tag: `swordfish-0.0.3-beta2`; title **Swordfish 0.0.3 beta
2**. As with beta 1 (3.39), it carries GitHub's Latest badge and is not
flagged as a pre-release; 0.0.2 stays the stable fallback, unchanged.

Files: portable ZIP and tar.gz and the source archive from the tag workflow,
plus `Swordfish-User-Manual-0.0.3-beta2.zip` added by hand, with
`Swordfish-0.0.3-beta2-SHA256SUMS` covering all four. The commit also carries
regenerated autotools/gettext files (`aclocal.m4`, `Makefile.in`, `po/*.po`);
the release container regenerates them with `autoreconf -fi` regardless.

### 3.57. Beta 2 ZIP extraction compatibility (12 November 2026)

The user reported the GitHub ZIP as corrupt and supplied extraction output
showing "Dangerous link path was ignored" for theme-icon links pointing to
`../default-theme/`. A fresh GitHub download matched the published SHA256
and passed `unzip -tq`. However, current official 7-Zip 26.06 reproduced the
exact error (258 rejected links, exit 2); 7-Zip 23.01 extracted successfully.
Compressed-data tests alone did not catch the compatibility failure.

The user authorized replacing or removing the affected ZIP. Repackaged the
original published contents with `zip -qr` instead of `zip -qry`, so ZIP
entries are ordinary files/directories, not symbolic links. Supplied six
missing default-theme application-icon targets, repairing 18 broken fallback
links before packaging. The `app-icon` directory link is materialized too.
Every original regular file and resolvable file-link payload was verified
byte-for-byte; application binaries and executable modes are unchanged.
No portable-data is included.

The corrected ZIP passes `unzip -tq` and actual 7-Zip 26.06 extraction with
no errors. The 7-Zip-extracted app reports `0.0.3-beta2` and displays both the
main window and first-run welcome under Xvfb without output/errors.
Corrected ZIP SHA256:
`e776d792de10704086d5b2d9f1e9245f9f134f3b5dafe5dbb82be404eadfc293`.

Future packaging uses the dereferencing ZIP command and tests compressed
data in the release workflow. `iconlinks.sh` now supplies default-theme
targets from the source before linking other themes; its focused regression
checks fresh install, repair/reinstall and preservation of theme overrides.
These source changes are local, not committed or pushed.

Only the portable ZIP and its line in SHA256SUMS were replaced on the
beta 2 release, with a dated explanation on the release page. A fresh GitHub
download matched the new checksum and extracted successfully with 7-Zip
26.06; GitHub's other three asset digests stayed unchanged. The tar.gz,
source and manual assets, binaries, tag and earlier releases stay unchanged.

### 3.58. Beta 2 feedback to investigate (12 November 2026)

The user reported:

- Random slow startup and restart.
- The address-mode toggle affects both panes; it should be independently
  usable per pane. The current handler explicitly writes one shared setting
  and refreshes both panes; this is confirmed current behavior.
- Column-menu checks disagree with Preferences and visible columns.
  Initial inspection found `getHeaderIndex()` infers Trash from the number
  of columns alone; ordinary five-column layouts need reproduction.
- Restore Icons / Title / Both settings for the custom toolbar, and add a
  custom-toolbar-only context menu for size and presentation. Do not bring
  back the rolled-back main-toolbar customization.
- Open Archive as Folder fails with permission denied unless running root.
  Exact archive path, format and error/logs are still needed; do not solve
  this by automatically elevating or changing permissions.
- Slow archive operations, especially copy/move out of archive folders;
  investigate 7-Zip or another faster approach.
- Slow Move to Trash / Empty Trash and copy/move compared with Caja/Thunar;
  consider Ultracopier, but do not switch engines before measurement and
  agreement on behavior/dependencies.

Archive folders currently use host `archivemount` (FUSE); extraction commands
select host tar/unzip/7z and other tools by format. Root can bypass permission
restrictions, but the report alone does not identify which permission failed.
The remaining feedback is not implemented or validated by the ZIP repair.

### 3.59. Interface feedback fixes (12 November 2026)

The user chose the interface items first and said the archive permission
error happens only with `.iso` files (not yet investigated).

- **Column checklist:** `FileList::getHeaderIndex()` and the sort/header
  update handlers now use `inTrash` instead of "5 columns means Trash".
  Before, an ordinary pane with exactly five columns used the Trash column
  list, so heading right-click checkmarks, toggles and sort arrows were wrong.
  `search-window-regression` checks a normal five-column layout.
- **Address bar per pane:** the pencil button now switches only its own pane,
  saving `show_pathlinker` in that pane's `LEFT PANEL`/`RIGHT PANEL` registry
  section. Panes without their own entry follow the Preferences default
  (`SETTINGS/show_pathlinker`). Changing the default in Preferences deletes
  both pane entries, so both panes follow the new default.
- **Custom toolbar display:** `SETTINGS/customtoolbarstyle` (0 icons and
  titles, the previous look and default; 1 icons; 2 titles). Preferences →
  Appearance → **Custom Tool Bar** has Icon size and Show rows. Right-clicking
  the custom toolbar (empty space, an action/folder button or the Settings
  button) opens a menu for display, size, Edit Custom Actions and Show Custom
  Toolbar. Menu choices apply immediately; the rebuild runs as a chore because
  the right-clicked button itself is replaced. The built-in toolbars are
  unchanged. The old beta 1 keys (`CUSTOM ACTIONS UI/display_mode`,
  `icon_size`) stay ignored.
- Tests: `custom-actions-ui-regression` covers the per-pane switch, default
  reset, the right-click menu on all three targets and the Preferences Show
  row. Its `mouseClick()` flushes X requests first, because freshly rebuilt
  buttons may not yet exist on the X server. `run-search-window-regression.sh`
  now links `-lXrandr` when configured, like the UI runner.
- **ISO Open as Folder permission error:** reproduced with an ISO built
  without Rock Ridge (`bsdtar --options '!rockridge,joliet'`). libarchive
  then reports entries as `root:root` with modes 0400/0500, so a normal user
  could not enter folders; root could. Linux ISOs with Rock Ridge were fine.
  `onCmdArchiveOpen` now passes `-o uid=<uid>,gid=<gid>` to archivemount for
  every archive (mode bits are unchanged; only displayed ownership).
  `search-window-regression` mounts such an ISO for real when archivemount,
  FUSE and bsdtar exist; it must register SIGCHLD like `main.cpp`, otherwise
  FOX crashes in `File::mount()`. Verified the check fails without the fix.
  The user confirmed the ISO now opens.

### 3.60. File operation speed (12 November 2026)

Measured with a test harness that runs the real `File` copy/delete/move code
under Xvfb (10,000 × 4 KiB files in 100 folders; 2 × 500 MiB files). Caja
and Thunar are not installed here, so `cp`/`rm`/`mv` were the baseline.

| Operation | Before | After | Command line |
|---|---|---|---|
| Copy 10,000 small files | 0.90 s | 0.33 s | `cp -a` 0.24 s |
| Copy 2 large files | 1.9 s | 2.0 s | `cp -a` 1.9 s |
| Delete a folder in Trash (10,000 files) | 1.5 s | 0.20 s | plain delete 0.15 s |
| Move 10,000 files to another drive | 1.08 s | 0.36 s | `mv` 0.40 s |

- **Copy/move/delete progress:** each file or 1 MiB block updated the
  progress labels, ran `runModalWhileEvents` and called `repaint()`, about 13
  X server round trips per file. `File::uiUpdateDue()` limits this to about
  ten times a second, also in `computeSourceSize`. Cancel still responds.
- **Delete inside Trash:** `xf_cleanuptrashinfo` ran `xf_trashlocation` (reads
  the mount table and checks each mount's trash) for every deleted file. It
  now returns first unless the parent folder is named `files`, because only
  top-level Trash items have restore information. Slower still with many or
  network mounts.
- **Move to Trash:** `fmove` scanned a whole folder's size before trying a
  same-drive `rename`, only to feed a progress total. It now skips the scan
  when no total was given (Move to Trash passes none).
- Not changed yet: archive-folder copies still read through
  archivemount/FUSE. (Trash on other drives: see 3.61.)

### 3.61. Move to Trash on USB and other drives (12 November 2026)

Before, Move to Trash always used Home Trash, so trashing from a USB stick or
another partition copied the whole item to Home and deleted the original:
slow, and it filled the Home drive. Caja and Thunar use the drive's own trash.

- `xf_trashfor(path, files, info, topdir)` in `xfeutils.cpp` picks the trash
  can per item, following the freedesktop Trash spec. It uses the drive's
  own trash when the item's folder is on another device from Home Trash. It
  finds the drive's top folder with the deepest mount-table entry on the
  same device, the same table `xf_trashlocations()` reads, so the combined
  Trash view, Restore, Trash Size and Empty Trash find these items. It
  prefers a sticky, non-symlink `$top/.Trash/$uid`, otherwise
  `$top/.Trash-$uid` (mode 0700). Each folder must be a real folder owned by
  the user on that device. It falls back to Home Trash for read-only mounts,
  unsafe/symlinked trash, or if the folders can't be created (for example
  `/` without permission).
- `xf_create_trashinfo` takes an optional `topdir`; drive trash stores
  `Path=` relative to the drive, so restore still works if the drive mounts
  elsewhere later (`xf_readtrashinfo` already resolved relative paths).
- Used by the three Move to Trash commands: FilePanel, DirPanel (folder tree)
  and SearchPanel. Drag/paste *into* the Trash folder still targets Home Trash.
- Regression in `folder-expansion-regression.cpp`: a simulated drive on
  `/dev/shm` (a real second device). The real Move to Trash command keeps the
  inode (a rename, not a copy), writes a relative path, and Restore puts the
  item back. An unsafe (symlink) drive trash and same-device items use Home
  Trash. It skips if `/dev/shm` is on the same device as the test folder.

### 3.62. Archivemount alternative test (12 November 2026)

Compared the installed `archivemount 0.8.7` with a privately extracted Debian
`archivemount-ng 1c-1` and FUSE 3.18.3. Neither Swordfish nor the alternative
was built or installed system-wide. The standalone FUSE mounts used Swordfish's
`uid`/`gid` options. Each result is the median of two alternating warm-cache
runs, copying with 1 MiB reads/writes and verifying the resulting contents.
The 32 MiB inputs were synthetic random data; the ZIP small-file test used
300 files of 4,000 bytes each.

| Copy out of archive | archivemount 0.8.7 | archivemount-ng 1c-1 |
|---|---:|---:|
| 32 MiB ZIP | 2.733 s | 0.114 s |
| 32 MiB tar.gz | 1.247 s | 0.065 s |
| ZIP with 300 small files | 0.516 s | 0.540 s |

This is a backend benchmark, not a Swordfish GUI or cold-cache test. In an
isolated writable ZIP test, 1c preserved ZIP format and correctly saved shorter
overwrites; the earlier 1b release did not truncate overwrites. Both the
existing tool and 1c stored a new entry with a leading `/`: reopening through
archivemount worked, but `unzip` warned and returned status 1 when extracting
it. The 1c write test also emitted nonfatal ownership warnings for entries
reported as root-owned. The existing 0.8.7 rewrote the modified ZIP as a tar
archive while retaining its `.zip` extension. The `.orig` backup was verified
in the 1c test. Do not switch implementations without further archive-format,
write, and Swordfish integration testing.

### 3.63. Archive workflow decision and design notes (12 November 2026)

After the archivemount comparison in 3.62, the user decided that data
integrity matters more than speed. The new archive-folder workflow is **not**
being implemented yet. The only shipped change: ZIP archives (by extension or
file signature) always open read-only as folders, with a "ZIP archive opened
read-only" notice saying this protects the user's data, because archivemount
0.8.7 can rewrite a saved ZIP as a tar archive. Tar archives stay read/write;
formats archivemount can't write stay read-only as before. The regression in
`search-window-regression.cpp` checks the notice and that writes fail.

All the ideas, workarounds and possible solutions from the discussion are in
[docs/design/archive-workflow-ideas.md](docs/design/archive-workflow-ideas.md):
what `archiveVerifySave` does and doesn't catch, alternative FUSE backends,
extracting with 7-Zip or libarchive instead of archivemount, an
archive-manager-style virtual folder that saves by writing and testing a new
archive before replacing the original, disk-space checks (including
`fallocate` reservation), and drop-menu Extract Here / Compress Here.

A draft of the disk-space checks and the drop-menu entries was written,
syntax-checked but never built, then removed at the user's request. It is kept
as [docs/design/archive-extract-compress-here.patch](docs/design/archive-extract-compress-here.patch).

Test build (12 November 2026): building revealed that `archiveVerifySave` and
`archiveMountProcess` were defined but never called, so closing a writable
tar archive neither waited for archivemount to finish saving nor checked the
result. `onCmdArchiveClose` now finds the archivemount process before
unmounting, waits up to 10 minutes for it to exit (warning if it is still
saving), then runs `archiveVerifySave`, which restores the `.orig` backup if
the saved archive is missing, empty, in another format or unreadable. A new
regression edits a mounted `.tar.gz`, closes it and lists the archive
immediately. The generic read-only notice for ISO/7z/RAR was dropped; only
ZIP shows a notice. Regressions passed: search-window, folder-expansion,
custom-actions (+UI), preview, command-link, network-discovery, icon-links,
portable-launcher, native-directory-helper. system-integration fails on
unchanged files ("modified owned desktop entry must report a verification
error"); not investigated.

Tab and column drag were redone after the user compared them with Firefox. A
tooltip that trailed the cursor plus an insertion line did not look right.
Observed Firefox behaviour: the grabbed tab stays in the strip at its grab
offset and its neighbours slide into the gap, with no marker. The Library's
column headers only draw a drop line. Swordfish now uses the tab behaviour
for both. `TabDragButton` moves the real tab frames while the pointer stays
within the strip (half a strip height of slack). XDND starts only once the
pointer leaves the strip, when the tooltip preview appears for drops on
Bookmarks or the other panel; returning cancels XDND and resumes sliding.
`ColumnHeader` paints the header itself during a drag: the other headings
shift and the grabbed one is drawn at the pointer in the selection colour.
`FXHeaderItem::draw` is protected and is reached via `HeaderItemPainter`.
Leaving the header cancels the drag. A folder-expansion regression checks the
tab slide, cancel and drop; the search-window column test no longer expects
a tooltip.

### 3.64. Accepted drag feedback, local test bundle and cleanup (12 November 2026)

The user confirmed that archive-as-folder testing passed, then that tab and
column reordering passed after the Firefox-style rework. They explicitly
requested keeping archivemount's `.orig` backup after successful archive-save
verification; this is intentional, not pending automatic cleanup.

Built the current working tree with `portable/build-portable.sh` against
Debian 10 / glibc 2.28 for Linux x86_64. The test bundle still reports
`0.0.3-beta2`; it is an unreleased test build, not a new published release.
The downloadable `Swordfish-Portable-test-20261112.tar.gz` contained no
`portable-data` profile. Validation checked required files, archive paths,
internal symlinks, extraction, `AppRun --version`, and a visible GUI using
an isolated profile and Xvfb. All six portable-launcher regressions passed.
The complete HTTP download matched the packaged checksum:

```text
610a85a6b54bface62fe550537fe1a66d5ff050184a7e280be539e44f538f6a4  Swordfish-Portable-test-20261112.tar.gz
```

The archive was 81,241,947 bytes and was served through private Codespaces
port 8765. The user confirmed downloading and opening it, requested closing
that port, and will test locally later. Opening the local bundle is confirmed;
further local testing remains pending.

At the user's request, the download server was stopped and generated package
archives, expanded application payloads, compiled binaries/objects, and
temporary drag-test assets were cleaned up. Discussion documents, reference
images, themes and saved portable settings were retained rather than treated
as disposable build output. Source changes remain uncommitted and were
preserved; no release was published. The separate noVNC desktop on port 6080
was left running.

Cleanup reduced `build/` from about 2 GiB to 2 MiB and reclaimed about 2 GiB
on the workspace filesystem, leaving 5.3 GiB available. A content-and-mode
comparison of 8,300 source/resource files confirmed no changes apart from
this intentional history update. Port 8765 was verified closed and the
retained noVNC desktop remained responsive.

### 3.65. Clearer copy/move conflicts and numbered Rename (13 November 2026)

During the theoretical texture-folder discussion, the user requested clearer
general file-operation conflicts and explicitly approved implementing them.
They chose automatic unique names for Rename, including Apply to all, and
specified numeric suffixes rather than requiring a typed name for each item.
The gradient/texture ideas themselves remain unimplemented.

Copy/move conflicts now identify the incoming source and existing destination
with names, scrollable/copyable locations, types, sizes and modification dates.
Folder contents are explicitly not counted for the size display, avoiding
recursive scans just to show a prompt. Actions are Replace (or Merge for two
real folders), Rename, Skip and Cancel. Rename keeps both using unused names
such as `report (1).txt`, preserving compound tar extensions and skipping
occupied names, including dangling symbolic links.

The unchecked-by-default Apply to all checkbox remembers the action only for
the current operation and matching source/destination item types. Merge All
does not authorize replacing conflicting files inside. Nested conflicts are
handled individually or by their own remembered choice. Merged moves process
children separately and remove source folders only when empty, preserving
skipped source files on both same-drive and cross-device paths. Cancel stops
remaining work without promising to undo completed transfers.

Rename/link commands use the same conflict resolver where applicable. Existing
delete/Trash confirmations and the overwrite-confirmation preference remain
unchanged. The changelog and beginner's manual describe the new behavior.

Validation passed: a clean native build, the search-window suite with new
actual-dialog/file-operation cases (including simulated EXDEV fallback), and
the folder-expansion suite covering Trash/restore, archive commands and tab
dragging. No new portable bundle was produced; the user's previously
downloaded bundle is unchanged. These changes remain local and uncommitted,
with real-user acceptance of the new conflict dialogs still pending.

### 3.66. Experimental file-list gradients, patterns and textures (13 November 2026)

The user asked to test gradients, textures and patterns in the Codespace build
with example themes and high-resolution screenshots. The prototype is limited
to the file-list (IconList) background; text, selection fills, the tree,
Places, headers and other widgets keep solid colours.

One optional theme key drives it, `list_background_effect`, a space-separated
`key=value` list: `fill=solid|gradient|pattern`, `colors=#RRGGBB,...`,
`direction=vertical|horizontal|diagonal|radial`, `pattern=stripes|
vertical-stripes|diagonal-stripes|checks|grid|dots|diamonds|crosshatch`,
`size=4..256`, `texture=NAME`, `strength=0..100` and `rows=on|off`. Textures
are greyscale tiles whose luminance modulates the colours underneath. Bundled
tiles (`<prefix>/share/swordfish/textures`, generated reproducibly by
`textures/generate-textures.py`) win over user tiles in
`~/.config/swordfish/textures`; missing names are ignored. Theme export/import,
saved custom themes and Accept carry the key; a theme change still restarts.

Rendering builds server-side images lazily per widget size: plain, alternate
row (adds `highlight - list_background`), sorted column and both. The effect is
fixed to the window, so scrolling repaints the viewport instead of blitting.
Big-icon thumbnail tiles stay solid. The agreed texture palette, user-folder
name-clash message ("Texture name already exists. Please use another name.")
and bundling PNGs with exported themes are not implemented.

Validation: clean native build; 13 example themes rendered at 2560x1440 under
Xvfb with detail and big-icon panes, selection and scrolled checks; the
search-window and folder-expansion suites passed. The preview package lives in
`build/theme-effects-preview/`. Nothing was committed; user review is pending.

### 3.67. Theme editor workflow agreed (13 November 2026)

The user described a separate Theme Editor with startup choices to edit the
current theme, create a new theme from the built-in Swordfish default, or
duplicate an existing theme. The mockup's appearance follows the chosen theme,
but its folders, files and layout always come from the user's current view.
The mockup is display-only for file operations and uses selectable editable
areas, property sheets and appropriate colour, texture/pattern and font tools.

The user approved the other proposed workflow improvements: hover/highlight
and an editable-area outline toggle; an element tree; preview states;
immediate mockup feedback with Apply/Cancel and cumulative changes;
inherited values; multi-step undo/redo; scoped resets, distinct Restore
Original and Restore Defaults actions; before/after comparison; readability
warnings; Save/Save As and unsaved-change warnings; bundling custom textures
with exported themes; an extensible user texture palette and the agreed
duplicate-name message; and fit-to-window/zoom.

The intended scope is all themeable interface areas. Delivery may be phased
(file list, tree/Places, tabs/headers, then toolbars/controls and remaining
areas) without reducing that goal. The mockup should update without restart;
any properties that still require restarting the main application must be
identified clearly. Full design and implementation notes are in
`docs/design/theme-editor-workflow.md`. This is a design agreement only; no
theme-editor code has been implemented.

The user then chose keshavbhatt/ColorPicker as the colour-picker model, with
all features. It and its successor ColorSmith are Qt apps (MIT archived and
GPLv3 respectively), so the agreed approach is a native FOX picker extending
`src/ColorSelector.*` with ColorPicker/ColorSmith-style features (design §6).

The user clarified that Apply changes only the mockup, without saving or
restarting. Save applies all cumulative changes to the running file manager and
restarts it if needed. An element's property sheet offers only supported
properties/effects; unsupported ones are hidden or disabled. Transparency
should be supported wherever possible. When saving edits to an existing theme,
ask each time whether to overwrite it or save a copy. Copy textures selected
from other folders into Swordfish's user texture folder; texture files should
be PNG only and at most 1024 x 1024 pixels. Colour palettes should include
both shared and theme-specific palettes, with optional names for individual
colours and gradients and a list of recent choices. If the screen eyedropper
is unavailable, explain this and allow manual colour selection. Readability
warnings should use WCAG AA, show the stricter AAA rating and offer an optional
fix rather than changing colours silently. An optional mockup privacy switch
can mask file and folder names and paths while sharing the screen. Textures
combined with colours or gradients can use the theme's colours or their PNG's
original colours, with a preview for each option. Gradient-stop changes remain
separately undoable even when several are made before the same Apply.

### 3.68. Preferences layout agreed (13 November 2026)

The user asked to replace Preferences' ten-tab row with a left category panel
and tabbed pages on the right, giving Double Commander and JDownloader 2 as
references. Agreed: a JDownloader-style left panel with large icons, a filter
box, a page title bar, OK/Cancel/Apply buttons, and reopening on the last page.
The existing settings are regrouped into General, Panels & Tabs, File List, File
Operations, Appearance, Language, Programs, Key Bindings, Custom Actions and
System. Theme colour editing moves to the Theme Editor; Preferences only manages
the theme list. Details are in `docs/design/preferences-layout.md`. Not yet
implemented. All dialogs and child windows, including file lists inside them,
will use a fixed palette instead of the theme. It will be built together with
the Preferences redesign. The palette is background #29353B, fields #1E242D,
borders, active tab and selection #0F56D9, and text #FFFFFF.

### 3.69. Importable test theme packs (13 November 2026)

The user wanted several generated full themes to test with the next build,
as importable packs rather than built-ins. An image model drafted 14 concept
sheets; they were turned into `.swordfish-theme` files (Arctic Aurora,
Autumn Leaves, Carbon Fiber, Desert Canyon, Desert Dusk, Forest Mist,
Graphite Copper, Indigo Weave, Linen Sage, Midnight Tide, Ocean Depth,
Porcelain Blue, Rose Quartz, Warm Parchment). Every list text/selection pair
meets WCAG AA (4.5:1). Four use new custom textures (autumn-leaves,
canyon-strata, marble, carbon-fiber). Generators, screenshots and a README are
in `build/swordfish-test-themes/` (git-ignored, not installed).

Code changes so the pack imports cleanly:

- `texture_colors=original` in `list_background_effect` draws a colour or
  RGBA texture in its own colours (mixed over the fill by strength and alpha)
  instead of tinting it by luminance.
- Import theme… accepts several files at once (`importThemeFile`).
- `importThemeTexture` copies a custom texture from `<theme dir>/textures/` or
  the theme's own folder into `$XDG_CONFIG_HOME/swordfish/textures/`. Built-in
  names are skipped; PNGs are checked (signature, at most 1024×1024). A missing
  texture only warns. A different file with the same name blocks that theme
  with "Texture name already exists" so another theme's texture is never
  overwritten. Verified in Xvfb, including the name clash.

The portable test archive carries the pack as `test-themes/`.

Validation: the multi-import and texture-name collision were exercised in
Xvfb; all 14 themes were imported, and the portable bundle rendered Autumn
Leaves with its custom texture. Full-size screenshots and a contact sheet are
in the pack. `tests/run-search-window-regression.sh` and
`tests/run-folder-expansion-regression.sh` both passed. The portable test
archive is `build/Swordfish-Portable-test-20261113.tar.gz`; the standalone
theme archives are `build/swordfish-test-themes.zip` and
`build/swordfish-test-themes.tar.gz`. The user will test these and provide
feedback later. That archive predates the fixed dialog colours and editor
implemented in section 3.70.

The portable build initially failed due to a corrupt Docker build cache.
`docker builder prune -af` allowed it to complete. After delivery, temporary
build products and Docker images/cache were removed to address the user's
low-disk warning; approximately 2 GB was freed. The portable bundle can be
rebuilt with `./portable/build-portable.sh`.

### 3.70. Theme Editor, Preferences and fixed child-window palette

After learning that the earlier build contained the theme-effects prototype,
not the designed editor, the user explicitly requested implementation of the
Theme Editor, Preferences redesign and fixed dialog colours.

Implemented locally:

- Preferences now has the ten scrolling icon categories, filter below them,
  category header, right-side tabbooks, remembered navigation and
  OK/Cancel/Apply. The approved SVG/PNG icon set is installed with the app.
- **Preferences > Appearance > Theme > Edit / New theme / Duplicate and edit**
  opens the separate Theme Editor. Its display-only snapshot copies current
  panes, visible files, columns, tabs, tree, icons, fonts and column mappings;
  it contains no operational file panels.
- Supported main-window areas expose their supported properties only.
  File lists support solid/gradient/pattern/texture backgrounds, positioned
  RGBA stops and movable midpoints. Fonts, inheritance, supported transparency,
  zoom, privacy masking, comparison, state previews and readability warnings
  are available. Window opacity requires an X11 compositor.
- Apply affects only the cumulative mockup. Undo/redo, separate gradient
  changes, resets and restores are supported. Save includes pending and
  previously applied edits, persists the theme and activates it live.
  Cancelling Preferences does not undo an explicit editor Save.
- Native FOX colour tools add format parsing/copying, alpha, palettes,
  tints/shades, contrast suggestions, random colours, image palette extraction
  and a magnified X11 picker, without a new library dependency.
- Dialogs, choosers, operation/progress windows and companion child windows
  use background #29353B, fields #1E242D, borders/active tabs/selection
  #0F56D9 and white text. Main-window popups retain their theme. Shared
  modern-control colour caches were removed so per-window palettes and
  live theme changes actually paint correctly.

Validation: the native `make` build passed, as did
`bash tests/run-theme-workflow-regression.sh`, the search and folder-expansion
regressions, the Custom Actions model regression, and
`SWORDFISH_TEST_WM=1 bash tests/run-custom-actions-ui-regression.sh`.
The new workflow harness checks actual preview/button pixels, native gradient
controls, preview isolation, separate undo, disk-persisted cumulative Save,
Preferences Apply/Cancel, late popups, fixed choosers and palette scope.
An isolated `DESTDIR` data install also verified the ten category SVGs,
twenty normal/selected category PNGs and ten bundled textures. The manual's
Preferences instructions and screenshot now match the new layout.
Like the existing GUI harnesses it exits without directly deleting the main
window; it does not claim to validate the pre-existing destructor cleanup.

These are local build/Xvfb results. Real-compositor opacity and interactive
screen picking still need desktop acceptance, as do the remaining manual
palette/texture import-export paths. No commit, push or release was made for
this work.

Portable delivery (13 November 2026): `./portable/build-portable.sh` built
`build/Swordfish-Portable-Theme-Editor-20261113.tar.gz` (Debian 10 / glibc
2.28 baseline, 96 MB, SHA-256
`241b1dca3b7ae7022e2c674728df57e50f3b21ab78117f6f4a8c0a5a73da58cf`). It
includes the 14 sample themes and their 4 textures under `test-themes/`, plus
updated portable README instructions. The extracted archive launched under
Xvfb. The user downloaded it and will test later; feedback is pending.
Afterwards, the superseded `Swordfish-Portable-test-20261113.tar.gz`, the
extracted bundle folder, and this build's Docker image and cache were removed
to free disk space (about 2.3 GB). Keep the new archive and its `.sha256`
until the user finishes testing.

### 3.71. Fixed dialog rules and built-in themes (16 November 2026)

The user supplied a new master task list and requested related work be grouped,
tested locally and committed one group at a time. The baseline and shortcut
work are recorded in the preceding commits; desktop confirmation of the
shortcuts is still pending.

**Fixed-dialog rules** (local commit `9ca0552`):

- Fixed-palette dialogs are resizable, maximizable and wrapped in a scroll
  area so their contents remain reachable in small windows.
- Checkboxes and radio buttons have larger controls inside a framed,
  hover-highlighted clickable area. Active tabs use the accent fill.
- Buttons use the field colour; sibling buttons and check/radio controls
  receive equalized widths without fixed sizing.
- The Theme Workflow regression checks the decorations, scroll wrapper,
  control size and equal button widths. Theme Workflow, Custom Actions and
  folder-expansion regressions passed. Dialog hover and maximize still require
  desktop confirmation.

**Built-in themes** (local commit `0367f77`):

- Removed the Swordfish, GNOME, KDE, XFCE and Gray On Blue colour themes.
- Promoted the 14 previously importable sample themes to built-ins, including
  Ocean Depth, Autumn Leaves and Desert Canyon, and added dark/light
  red-green-accessible palettes. New themes and custom texture PNGs install
  under `share/swordfish/themes` and `share/swordfish/textures`.
- Ocean Depth is the first-run colour and list-background default. Existing
  per-user settings remain authoritative.
- Built-in entries are protected from rename/remove; the default theme editor
  basis and whole-theme reset now use Ocean Depth.
- Theme Workflow regression checks the full built-in set, removed names,
  Ocean Depth defaults and built-in protection. All theme text/selection
  pairs exceed WCAG AA contrast; the regression, native build and staged
  install passed.

These are local codespace checks. The group-3 commit and subsequent groups are
not pushed or released. Themes were tested through the Theme Workflow harness;
real desktop visual acceptance remains pending.

### 3.72. Tab groups restore complete panel layout (16 November 2026)

Local commit `2913124` extends the existing Bookmarks > Tab Groups snapshot.
Saving a group now includes the panel layout (tree with one/two panels), panel
orientation and the four splitter proportions, in addition to the already
saved pane tabs and each tab's path, view type, column widths and selected tab.
Opening a group restores the layout first, then both panes' tab states and
active pane. Groups saved by older builds lack layout metadata and continue to
open using the current layout. Invalid orientation, panel modes and splitter
ratios are logged and do not replace the current values.

The Theme Workflow regression saved and reopened a group after changing from
one horizontal pane to a vertical tree-plus-two-panel layout. It verified the
restored layout, orientation, both panes' tab paths, selected tabs and
per-tab Details/Icons modes. The native build and regression passed. No
desktop acceptance has been performed.

### 3.73. Rounded upper tab corners (16 November 2026)

The tab strip's outer frame now has rounded upper corners, with its existing
size, spacing, themed background and border color preserved. The Theme
Workflow regression checks the corner background and the border at the end of
the rounded edge. The native build and regression passed, and the captured
codespace screenshot shows the updated tab shape. Real desktop acceptance is
still pending.

### 3.74. Right-button drag-and-drop menu (16 November 2026)

Right-clicking an unselected file now adds it to the selection without
clearing other selected items. Releasing the right button without dragging
continues to open the normal context menu. Dropping a right-button drag opens
a Copy Here / Move Here / Link Here menu, with Extract Here for one recognized
archive and Create Archive Here for the dragged items. New archives default to
`.tar.gz`; supported output formats are tar variants, zip, 7z and rar. The
archive actions are dispatched to the active file panel, while normal
copy/move/link drops continue through the existing file-list path.

The native build passed. The folder-expansion regression passed, including its
right-click multi-selection assertion, and the Theme Workflow regression
passed. The automated checks do not exercise a real native right-button
drag/drop or archive operation; desktop interaction testing remains pending.

### 3.75. Optional copy/move checksum verification (16 November 2026)

Preferences > File operations > Copy and move (renamed from Copy suffix) has a
new option, off by default because it slows operations: "Verify copied and
moved files with MD5 checksums (slower)" (`OPTIONS/verify_copy`). When enabled,
each copied file's MD5 is computed while it is read; the new copy is flushed to
storage, its cached pages are dropped and it is read back and compared. MTP
copies made through `gio copy` hash both files afterwards. Same-drive moves
are renames and need no check; cross-device moves are verified before the
source is deleted. A mismatch is logged and reported, the damaged copy is
removed, the source is kept and date preservation is skipped. Cancel works
during verification.

The search-window regression interposes `fdatasync` to corrupt a copy on
demand. It checks that verification is skipped when disabled, that verified
multi-megabyte copies and cross-device moves succeed, and that damaged copies
and moves are reported once, removed and never replace their source. The
native clean build and Theme Workflow regression passed. The search-window
runner's later Preferences wheel-scrolling assertion also fails on the
previous commit and was not changed here. Desktop testing remains pending.

### 3.76. Readable dialog scrolling and Firefox-style wheel chaining (16 November 2026)

Long-standing complaint (most visible on the old Appearance page): in fixed-colour
dialogs the page barely moved with the wheel, and a nested list grabbed the wheel
even at its end, so the page around it never scrolled.

- Cause of the slow page: `DialogScroller` (the scroll window wrapped around every
  fixed-colour dialog) kept FOX's 1-pixel scroll line, so one wheel notch moved
  about 5 px. New `xf_readablescrolling()` sets font-height/width line steps; it is
  used by `DialogScroller`, the Custom Actions editor, the Font dialog preview and
  the Theme Editor view/sheet. Preferences pages already had readable steps.
- Wheel chaining (user choice: "chain", like Firefox): the application object is
  now `XFApp` (main app plus the archive, image and package helpers). For an
  unmodified wheel press with no mouse button held and no grab,
  `xf_wheeltarget()` finds the innermost scroll area under the pointer; if it is
  already at its top/bottom in that direction, the wheel goes to the nearest
  enclosing scroll area in the same window that can still move. Spinners,
  sliders, dials, combo and list boxes keep the wheel (they use it to change
  their value); Ctrl/Shift wheel behaviour is unchanged.
- Test: `tests/search-window-regression.cpp` `checkWheelChaining` dispatches real
  X wheel events: a list at its top passes the wheel to the page, a list that can
  still move keeps it, and spinners are never bypassed.

Desktop acceptance pending: wheel over Preferences/Theme Editor lists and pages.

### 3.77. USB MTP discovery (16 November 2026)

The Devices list previously discovered MTP devices only after another desktop
application had mounted them. Unlike USB disks, MTP phones are not block
devices, so `lsblk` cannot find them. A host-side GIO volume monitor now reports
advertised MTP volumes asynchronously, including phones that are not mounted.
Opening such an entry mounts it with host `gio` and opens its GVFS FUSE path.
Existing mounted MTP entries and ordinary disk handling remain in place.

The monitor runs through `swordfish-network` with the host's GIO environment,
restarts after failure, and stops when Swordfish exits. Incomplete or invalid
inventory snapshots do not erase the previous inventory. The host GVFS MTP
backend itself uses libmtp; no competing direct USB mount is created. GVFS
MTP, its volume monitor, FUSE, a desktop session bus and the phone's USB file
transfer permission remain necessary. Other protocols such as iOS AFC are
not covered by this change.

Validation in the codespace: native build, folder-expansion/device integration
regression (mocked MTP connect/disconnect, duplicate names, malformed snapshots,
sidebar activation, mount failure and success), network helper regression and
portable launcher regression. The real helper starts, but no USB device or
desktop session is available here. Physical Android testing, including unlock,
plug/unplug, mount/unmount and comparison with Thunar/Caja, remains pending.

### 3.78. iOS AFC device discovery (16 November 2026)

The host GVFS volume monitor now reports supported AFC volumes alongside MTP
devices. Swordfish lists the host-provided device name, opens and unmounts AFC
mounts through host `gio`, and keeps a connected device available after
unmounting. Mounted AFC volumes are represented by their GVFS path rather than
duplicated as an unmounted activation entry; AFC is not treated as an ejectable
USB disk.

This depends on the host's GVFS AFC/libimobiledevice support, a trusted and
unlocked iOS device, and GVFS FUSE. AFC exposes only the content made available
by iOS and the host backend (typically app file-sharing documents), not the
general iOS filesystem. Physical iPhone/iPad acceptance remains pending.

Validation in the codespace: clean native build and folder/device integration
regression covering AFC inventory, mounted/unmounted transitions, mount error
and success flows, sidebar behavior, and GVFS URI reconstruction.

### 3.79. USB phone discovery diagnostics (16 November 2026)

The Devices sidebar now gives setup guidance when no MTP/AFC phone is detected.
Host backend warnings and monitor failures are surfaced as a notice with
details on hover, in addition to the existing application log. Phone mount
failures continue to show an error dialog and are logged. This does not claim
that a connected phone was detected when its host backend does not advertise
it.

Validation in the codespace: clean native build and folder/device integration
regression covering the no-device hint, visible AFC backend warning, inventory
recovery, and MTP/AFC mount flows. Physical device validation remains pending.

### 3.80. Network discovery refresh clarity (16 November 2026)

Discovery protocols, record formats and click behavior are unchanged; the user
asked that existing network discovery must not break. Additions only:

- `swordfish-network --discover` skips interfaces that are up but have no link
  (`IFF_RUNNING` unset, e.g. an idle `docker0`) and prints `INTERFACE name
  address` records. Bridges with a link (VMs/containers) are still searched.
- Hovering the Network status line lists the searched interfaces.
- Refresh keeps earlier entries, greyed (`SidebarItem::muted`, same dimmed
  drawing as unmounted devices), until the new search confirms them. Only a
  complete, successful search (DONE, exit 0) removes unconfirmed entries; a
  stopped, timed-out or failed search leaves them greyed with a tooltip.
- The sidebar timer compares the IPv4 interface list every two seconds. A
  change stable for one more check starts a new search only if the user
  already searched this session and Network is expanded; disconnecting (no
  interfaces) never searches. Nothing new runs at startup.

IPv6 discovery was deliberately not added: SMB/FTP/DLNA/browser paths would all
need bracketed-literal handling and link-local addresses rarely work in URIs.

Validation in the codespace: clean native build, network-discovery regression
(interface rule) and folder/device integration regression (interfaces tooltip,
greyed results after Stop, settled-change auto-search, no search on
disconnect). Real Wi-Fi switching remains to be checked on a desktop.

### 3.81. Network device headings (16 November 2026)

Display-only change; discovery, records and clicks are unchanged.

- Other devices are sorted by kind, then name, under inert NOTICE headings:
  Media servers, File servers (FTP/SFTP), Printers, Routers / access points.
  FTP and SFTP entries for the same host now sit together.
- A "Computers sharing files" heading appears only when other devices are
  also listed, so a computers-only Network list looks exactly as before.
- Clicking a heading does nothing; its context menu offers Refresh like the
  status line.

Validation in the codespace: native build, network-discovery regression and
folder/device integration regression (heading order and texts, inert heading
click, computers-only list without headings).

### 3.82. Persistent custom theme library (16 November 2026)

- Custom themes are saved as `theme.swordfish-theme` in per-theme folders under
  `$XDG_DATA_HOME/swordfish/themes/colors/`; portable runs use
  `portable-data/themes/colors/`. Referenced textures are copied alongside
  each theme.
- Export creates a folder containing the theme file and texture assets. Imports
  and the Theme Editor now use the user data texture directory, while retaining
  fallback lookup for textures in the legacy config directory.
- Existing custom themes stored in the settings registry are loaded for
  migration and saved to the file library; subsequent loads use the files.

Validation in the codespace: native build and theme workflow regression,
including custom-theme save and reload.

### 3.83. Theme Editor user manual (16 November 2026)

- Added a beginner-oriented Theme Editor guide to the bundled offline manual,
  covering the mockup, edits and saving, colour tools, background effects,
  storage and sharing. It identifies bundled texture locations and explains
  that patterns are generated in code and category subfolders are not yet
  scanned.
- User Manual buttons in the editor, file-list background dialog and colour
  dialogs opened from the editor reach this guide from every tab. The main
  Help menu continues to open the beginning of the manual.

Validation in the codespace: clean native rebuild, manual anchor check and
theme workflow regression with a fake browser launcher checking both the
theme guide and the original manual URL. Desktop browser behavior remains
to be checked.

### 3.84. Protect unrecognized theme folders

The first file-library implementation could remove a theme file merely
because it was not in the current list, including invalid or duplicate files
that were deliberately skipped while loading. Saving now removes only files
that this Preferences instance actually loaded or saved and that still match
the expected theme name. It does not follow symlinked theme folders. A save
failure explicitly warns that the library may have been partially written.
The theme workflow regression checks that unrecognized and duplicate files
survive removal of a loaded theme.

### 3.85. Independent theme textures

Each loaded theme now resolves its own texture copies to absolute paths at
runtime before consulting shared or bundled textures. The saved setting
records only the library folder name, so portable data can move between
machines. A copied theme folder may contain either `theme.swordfish-theme` or
one other `.swordfish-theme` file. Import validates textures without replacing
shared files; saves avoid adopting unrecognized folders and following links.

Validation in the codespace: clean native rebuild and theme workflow regression
covering same-named textures, live rendering, imports, copied folders, portable
relocation and linked destinations. Desktop acceptance remains pending.

### 3.86. Categorized theme textures

The texture gallery scans nested category folders and can import tiles into
them. References preserve spaces and non-ASCII names safely, distinguish
same-named tiles in different categories, and reject traversal. Saving and
exporting a theme retains the category hierarchy with its local graphics.
Export now asks for a parent directory and creates a theme-named folder.

Validation in the codespace: native rebuild and theme workflow regression
covering rendered thumbnails, live backgrounds, reload, export, category
collisions, unsafe paths and symbolic links. Desktop acceptance remains pending.
Categories for patterns and background images remain separate future work.

### 3.87. Help in Theme Editor property dialogs

The font, percentage, theme-name, texture-name and editor decision dialogs now
offer the same User Manual link as the editor and its background and colour
tools. The button is optional in shared dialogs, so other callers retain their
existing layout.

Validation in the codespace: clean native rebuild and theme workflow regression
exercising the links from each dialog type. Desktop acceptance remains pending.

### 3.88. Categorized pattern graphics

The existing procedural patterns remain compatible. The Pattern gallery can
also import PNG masks into a separate categorized user library; lightness and
transparency blend the two selected pattern colours. Referenced PNGs, including
those in named presets, are copied into theme folders and exports, with
theme-local copies taking precedence over shared files.

Validation in the codespace: native rebuild and theme workflow regression,
including pixel-level mask rendering, visible gallery samples, category
filtering and import, collisions, links, reload and sharing. Additional
public-domain samples and background images remain future work; desktop
acceptance remains pending.

### 3.89. Public-domain theme samples

The bundled galleries include 21 additional patterns and 21 additional
textures adapted from Poly Haven's CC0 assets. Category folders are preserved
on installation, and source, author and transformation details are installed
with the application. The original downloads were checked against Poly
Haven's metadata; thumbnails were checked for visibility.

Validation in the codespace: the theme workflow regression and a staged
installation passed, with 21 pattern PNGs and 35 texture PNGs installed.
Desktop acceptance and the portable build remain pending. Background-image
support remains future work.

### 3.90. Theme background images

The Theme Editor can import categorized PNG and JPEG backgrounds and preview
Fit, Fill and Tile for file lists, the tree, Places, tabs and toolbars. Active
tabs and selections remain visible; fixed-colour dialogs are not themed.
Themes and exports carry referenced images in their own `images/` folders.
Image dimensions and file size are bounded, theme-local paths take priority,
and graphics are loaded on demand rather than retaining decoded source images.

Validation in the codespace: clean native build and theme workflow regression,
including compositing pixels, gallery import, preview and cancel, active tabs,
resize, theme-local paths, reload, sharing and portable-data relocation.
Desktop acceptance and the portable build remain pending.

### 3.91. Load saved themes when needed

The custom theme list retains only names, tips and folder references for
unused saved themes. Full settings are loaded as needed for selection, editing
and library operations, then released; unsaved edits remain in memory until
saved or cancelled. Files that disappear, change their theme name or become
symlinks are reported instead of silently opening another theme.

Validation in the codespace: clean native rebuild and theme workflow regression
covering switching, duplication, cancellation, stale files and save rollback.
Desktop acceptance and the portable build remain pending.

### 3.92. True-colour pattern and texture thumbnails

User review found that gallery thumbnails looked monochrome or dark rather
than like the PNGs in an image viewer. Textures had been previewed through the
greyscale tint, and bundled patterns had been converted to greyscale masks.
Thumbnails are now area-averaged reductions of the original PNG over a
transparency checkerboard. Bundled patterns were restored from the verified
Poly Haven colour maps. PNG patterns keep their own colours by default
(`pattern_colors=original`); clearing the option recolours them with the two
pattern colours by lightness. Built-in shapes are unchanged.

Validation in the codespace: clean native rebuild and theme workflow regression,
including a true-colour comparison against the source PNG. Desktop acceptance
and the portable build remain pending.

### 3.93. Thumbnail-grid theme graphic choosers

User review asked for the pattern, texture and background-image choosers to
match the file list's thumbnail view (`texture-grid.png`). A shared
`ThemeGallery` (an `FXIconList` in big-icon column mode) draws file-list tile
borders and stretches its cell width so the grid fills the view, including when
maximized. Category drop-downs were replaced by folder navigation: folders
first, a `..` tile, an Up button, Backspace, and a Location label. Clicks and
Enter open folders; arrow keys only move the cursor. FOX's browse-mode
auto-selection of the first folder is cleared so only the applied graphic is
highlighted. The chooser opens in the applied graphic's folder, and "Save in
category" follows the current folder.

Validation in the codespace: clean native rebuild and theme workflow regression
(folder order, grid fill and resize, keyboard and Up navigation, imports into
the current folder). Desktop acceptance and the portable build remain pending.

### 3.94. 16 November task list closed for desktop testing

The 16 November feedback and task list superseded the earlier
discussion and road-map documents. Every error, user-feedback item and task in
it is now done and committed locally (sections 3.70-3.93), apart from four
open items: shred/encrypt in the context menu (needs discussion of
implications), periodic update checks, tray options, and the .deb installer
(after desktop testing). The obsolete `build/for discussion.txt` and
`build/road map.txt` were removed. Their icon-theme plan (multi-size icons,
bundled FOSS themes, device-control icons) and archive-as-folder notes were
kept in `build/retained notes - icon themes and archive folders.txt`, as the
task list requires. A single portable test build of this state was made for
desktop acceptance of the keyboard shortcuts, USB/network discovery and theme
work.

### 3.95. Startup colours, chooser fit and a window-wide background image

The first test build started with black text on black. `swordfishrc.in`
stored colours as decimal integers, which FOX's `readColorEntry` cannot parse;
they loaded as 0 and were saved back as `None`. The defaults are now
`#RRGGBB` values from Ocean Depth. (Users of that build should delete
`portable-data`, or the `None` colour lines in `xferc`.)

The background image chooser created its Add image / Refresh / Save in
category row after the gallery, so a short dialog cut it off; it is now packed
at the bottom first and the gallery takes the remaining space.

Desktop feedback showed per-area images repeated in each file panel. The user
asked for the whole UI to look transparent over one picture. The image is
now a single `main.background_image` (with `image_mode` and a new
`image_opacity`, 5-100% in the chooser). `BackgroundImage::setWindowBackground`
renders one straight-alpha overlay at the main window size; packers, frames,
labels, headers, toolbar buttons, tree rows, tab frames and the file list
blend their window-space slice over their own colour. Packers draw it only in
the gaps between their shown children, so nested containers do not repaint
the same area repeatedly. Window origins are computed client-side; a moved
but not resized child gets no expose, so origin changes are tracked and its
descendants are repainted. Dialogs are separate shells and keep solid colours.
Legacy per-area images migrate to the window on load. A regression applies a
horizontal colour ramp and checks that the left and right panels show their
own window positions of a single image, plus opacity and migration.

### 3.96. Removing theme graphics (17 November 2026)

The user reported that the No pattern, No texture and No background choices
did not remove graphics. The bordered No texture and No image tiles had no
icons, and FOX accepted clicks only on their text, not the empty tile. All
gallery tiles now respond across their bordered area. The pattern gallery had
no No pattern choice; it now has one. Removing an active pattern switches its
fill to Solid, without removing a texture; an existing gradient is preserved.

The theme workflow regression checks pointer clicks on the empty tile areas,
keyboard selection, pattern/texture independence, cancellation, undo/redo,
preview isolation and saving, reloading and applying a theme with all three
graphics removed. Desktop confirmation is pending.

### 3.97. Importing multiple theme graphics (17 November 2026)

The user requested selecting multiple files when adding patterns, textures and
background images, preserving each source filename. All three Add flows now
accept multiple selections and keep each selected file's name. They continue
after an individual failure and report which files could not be imported; the
first successful import becomes the active graphic. Selecting one file retains
the existing name prompt.

The theme workflow regression selects two files in each chooser and verifies
the imported names and active selection. It also checks that the original
single-file naming and cancellation flows still work. The native build and
theme workflow regression passed.

### 3.98. Importing graphic folders (17 November 2026)

The user requested folder import for patterns, textures and background images.
The selected folder becomes a category at the gallery root; nested folders
become subcategories, and supported images are imported recursively. Unsupported
files and individual import failures are reported without stopping other files.

If the destination category already exists, the user can merge non-conflicting
files, rename the imported category, or enter a parent category under which to
save it. Existing files are not overwritten. Regression coverage imports nested
PNG/JPEG structures in all three galleries and exercises each category-conflict
choice, including unsupported files.
The native build and theme workflow regression passed.

### 3.99. Previewing files before theme import (17 November 2026)

The user clarified that Add files should show previews in the chooser, without
a separate review dialog, for patterns, textures and background images. Those
choosers now open in thumbnail mode, which loads image previews in the file
list. Regression checks verify that thumbnail display and preview loading are
enabled in each Add flow, and that files remain selectable when a thumbnail
cannot be generated.

### 3.100. Resolving graphic import name conflicts (17 November 2026)

The user requested side-by-side comparison for name conflicts while importing
pattern, texture and background graphics. The new dialog previews both files
and provides Replace, Replace all, Skip, Skip all, Rename (keeping the file
extension) and Cancel. It is used by single-file, multi-file and folder imports;
category-folder conflicts retain their existing Merge, Rename, Save under
another folder and Cancel choices. Delete actions were omitted at the user's
request.

The import APIs now allow explicit replacement only when the conflicting file
is the writable user asset, leaving built-in and theme-owned graphics
protected. Regression coverage exercises replacement, renaming, skipping all
remaining conflicts and folder merges.

### 3.101. Resetting an element to inherited defaults (17 November 2026)

Reset this element now removes all overrides for the selected element instead
of restoring overrides present when the editor opened. This lets users remove
a saved background image and return that element to inherited defaults without
changing other elements. The manual and theme workflow regression cover the
behavior.

### 3.102. Choosing a theme export folder (17 November 2026)

Theme export now prompts for an export-folder name and parent location, widens
the directory chooser so its controls are visible, and returns to the choices
after an existing-folder conflict is declined. This allows exporting under a
different name or location without manually creating the destination first.
Regression coverage exports categorized assets and retries an existing name
with a new folder name.

### 3.103. Removing obsolete saved-theme graphics (17 November 2026)

The supplied My theme archive contained four old background images although
its theme file referenced none. On successful Theme Editor save, unused PNG
and JPEG copies are removed from that theme's graphics folders; referenced
effects and presets remain. Shared libraries and original imports are not
cleaned. Symbolic links are not followed, and cleanup is skipped with a warning
if another theme file shares the folder. Graphics needed by the editor's undo
history or original snapshot remain available until the editor closes.

### 3.104. Portable custom-action image icons (17 November 2026)

Portable custom-action definitions are stored in `config/swordfish/xferc`.
Selected image icons are copied into `icons/custom-actions/` and stored with
movable references; the image chooser starts there when no image is selected.
Accessible old absolute image references are migrated on startup. Missing
old paths are also matched to the same relative location in a copied portable
profile, as approved by the user. Missing or ambiguous images and copy failures
are reported without discarding the old references; failed saves remove only
newly created copies. System icon names, external programs and absolute command
paths still depend on the target host.

The native build, model, launcher and GUI regressions passed. Xvfb smoke tests
also launched the native application through `AppRun` in isolated test AppDirs.
They ran an action before and after moving a profile, and recovered and ran
actions from older moved directory and AppImage-style profiles after the old
icon paths became unavailable. The subsequent running-destination reproduction
is documented in section 3.105. No new portable bundle has been built for this
change.

### 3.105. Portable settings changed while a window is open (17 November 2026)

The user reported copied Custom Actions disappearing and later clarified that
at least one portable copy was open during copying; whether the destination
was open was uncertain. A local reproduction showed that an open destination
could keep its old settings in memory and overwrite the copied `xferc` on exit.
This is a demonstrated failure mode, not confirmation of the user's exact
sequence.

The user approved detecting external settings changes, blocking stale reads and
writes, and offering restart, quit without saving, or continued use without
saving. A later clarification established that Swordfish instances sharing a
profile should synchronize shared preferences, while each window keeps its own
browsing and layout state. Peer saves are now distinguished from external
changes, serialized, and merged: unsaved local edits are retained during a save,
and the last saved value wins for a preference changed in both instances.
Immediately applied settings refresh in open peers; settings already marked
restart-required keep that behavior. Portable settings saves use an atomic
replacement or a no-replace fallback that preserves competing versions;
unsupported primitives and I/O failures are reported instead of silently
overwriting. Restart waits for the replacement window to be created and reports
failures without closing the old window.
Startup reports leftover settings versions after an interrupted save and no
longer rewrites already-migrated bookmarks unnecessarily.

Native model and Xvfb GUI regressions cover external edits, saves from another
window, replacement races, fallback filesystem operations, modal editors,
quit and restart. A disposable FAT filesystem also passed a real self-save
and external-copy check. The existing Custom Actions GUI suite passed in
isolation after one concurrent run failed an image-chooser assertion.
AppImage-style launch behavior was simulated, not tested with a real AppImage
runtime. This is local automated validation, not a new
portable bundle or user confirmation. Closing all source and destination
windows remains the reliable way to copy the entire profile; this guard covers
the main settings file, not a whole-profile snapshot, and older builds lack it.

### 3.106. Current handoff and pending reports (17 November 2026)

The user wants a copied `portable-data` folder to reproduce the original
portable profile and wants users to be able to add content by dropping it into
the appropriate folders. Portable built-ins belong to the bundle's own
`usr/share/swordfish/`, not the host's `/usr/share/swordfish/`; writable user
content belongs under `portable-data/`. Exact shared-asset name collisions
currently prefer bundled items, as the user chose; theme-local graphics retain
their own precedence. Do not treat this goal as fully verified: external
programs, saved paths, named host icons, desktop integration and host Trash can
depend on the machine. Discuss any requested change to those behaviors first.

Custom-action icon relocation (`974bc12`) and running-profile copy protection
(`b60ad0b`) are committed locally. Their automated checks passed, but no new
portable bundle has been built and the reported scenario has not been confirmed
on the user's machine.

Reports not yet addressed at the time from the user's 18 November feedback
list are recorded here so they are not lost:

- A connected Android phone may disappear from Devices when clicked to mount
  or after unmounting, while Caja can still mount it. The user wants it to
  remain muted and remountable, and asked whether safe removal is possible.
  Diagnose and confirm this with a physical device; earlier mocked MTP work is
  in section 3.77.
- The list asks to remove Wi-Fi Android phone discovery. This needs discussion:
  the earlier network-discovery direction differed, and existing discovery must
  not be changed on an assumption.
- Fixed-colour dialogs and child windows reportedly leave old tabs highlighted
  after another tab is selected. This still needs investigation and desktop
  confirmation.

Continue one item at a time: clarify anything unclear, fix and test it, then
commit locally. Do not assume which report the user wants next, build a new
portable bundle, or push without asking.

### 3.107. Portable profile follow-up and test build (18 November 2026)

The portable-profile and Custom Actions follow-up was committed locally in
`9501af6` and `f75cf90`. User content has separate portable-data folders;
bookmarks, tab groups, file associations and preferences remain in config.
The profile-copy safeguards do not replace closing both copies before copying.

The user chose not to add separate Wi-Fi phone discovery or wireless debugging
support. Existing FTP/SFTP and other network discovery and USB phone support
remain in place. The always-present USB setup hint was removed, while actual
USB discovery errors remain visible. In fixed-colour dialogs, switching tabs
now repaints the previous tab as well as the selected one. These changes and
the reset-property regression were committed locally as `19d6368`; signing
failed and the user approved an unsigned commit for that commit only.

A clean native build, the theme workflow regression and the folder/device
regression passed. They cover tab repainting, a selected-property reset, the
phone notice, and existing multiple-file graphic imports and chooser previews.
These are automated checks; USB behavior still needs a physical-phone test.

At the user's request, a Linux x86_64 portable test bundle was built against
Debian 10 (glibc 2.28), extracted and smoke-launched under Xvfb. The portable
launcher regression passed and the archive checksum was verified. The archive
is `build/test-download-20261118/download/Swordfish-Portable-Test.tar.gz`
(SHA-256 `c8b349c3506d443ba7e2347ff9a8375890c59fcee6a56798cd8b14c60aa0b781`).
The user downloaded and opened it; feature and desktop acceptance testing
remain to be done. The temporary download server was stopped, and the
extracted build and its dedicated builder image and large cache layer were
removed; the archive and checksum were retained.

Casting selected media to network TVs/renderers is an idea for a future
version, not an implemented feature.

### 3.108. USB phone permission wait (19 November 2026)

The Android phone screenshot showed GIO reporting a local GVFS path that was
not yet accessible while the phone awaited permission. The USB phone mount
flow now shows an unlock/allow dialog, retries temporary failures and opens
the phone when its folder becomes accessible. Ordinary USB drives and network
discovery are unchanged.

GVFS can cancel a client call without stopping the backend mount. Cancel
therefore stops retries and waits for an in-flight host request, undoing a
late mount only if this request created it. If the result cannot be confirmed
in time, a warning is shown and the helper continues the cleanup. This is
best-effort cancellation, not a guarantee that every host backend can abort
immediately. A real Android phone is still needed to verify the reported
permission flow and device-list behavior. The simulated-device regression now
also checks that a successful phone can be unmounted and mounted again through
the same connected-device URI, after both a failed attempt and an earlier
successful mount.

### 3.109. Custom Action scripts are no longer copied (19 November 2026)

Feedback: script actions broke after copying into action folders, because
copied scripts lost their relative paths. Hand-edited `action.ini` fixes only
lasted for one session; startup re-copied the script and rewrote the command.
The script copying and command-rewriting code has been removed from both editor
save and the startup migration, along with its hidden settings backups.
Commands, programs and working directories are saved exactly as entered.
Manual `%a` and `%r` references remain supported for scripts deliberately
kept with the portable profile. Earlier script copies are left untouched and
are not reverted automatically; the user edits those commands. A moved script or
Swordfish install now produces the normal script-not-found or command-not-found
error.

Removing an action or group in the editor did not delete its folder. Save
builds a staging copy and keeps unclaimed folders as user content, so the
removed entry's folder was copied back and reloaded. The model now records
removed storage paths; save omits them unless a remaining entry (such as a
duplicate sharing the folder) still uses that path. The confirmation states
that the folder and its files are deleted on save.

An audit of the other editor commands (new, edit/rename, move up/down,
duplicate, group rename) found one more stale-path use: Move to Folder. A group
only skipped folders of its current children, so an action moved out of a group
(or from the top level into one) was copied to its new place and its old folder
was kept, reloading as a duplicate. Save now skips every folder owned by a
current or removed entry, wherever it now lives.

### 3.110. Icon chooser without pages (19 November 2026)

Feedback: the custom-action icon chooser showed only 40 icons per page. The
Previous/Next paging was removed; all icons matching the filter are listed in
one scrollable `FXIconList`. To keep large host themes responsive, icons are
decoded lazily: a timer loads up to 24 visible, not-yet-loaded items per tick
(`FXIconList::isItemVisible`), polling every 100 ms for scrolling once idle.
The filter row shows the mini search icon beside the text field. The Custom
Actions UI regression checks more than 50 icons on one page, no paging
buttons, the filter icon, and that scrolling decodes more icons.

### 3.111. Media-folder import progress, cancellation and status (19 November 2026)

Theme Editor folder imports for patterns, textures and background images now
share a modal progress dialog. It displays "Importing your folder, This may
take some time depending on the size of your folder", scanning activity, the
current file and a file-count progress bar, with Cancel as its only button.
Events are serviced while scanning and between files; an in-progress file
finishes before cancellation cleanup.

Cancel during scanning, copying or a file-conflict prompt rolls back the
whole folder import. Newly copied files and newly created category folders
are removed. During a merge, existing graphics are kept in temporary hidden
backups beside their destinations until the import completes; cancellation
restores replaced originals without deleting unrelated content. A failed
individual import also restores its original, and cleanup failures are
reported rather than silently discarded.

Every completed import opens a scrollable Import status dialog listing
successes, skipped files and errors, even when everything succeeded.
Cancellation also reports its cleanup result. The theme workflow regression
covers successful pattern/image imports, mixed successes and invalid files,
scan/copy cancellation, nested-folder cleanup and restoration after a
cancelled merge. `make -C src -j4 swordfish` and
`bash tests/run-theme-workflow-regression.sh` passed.

### 3.112. Background image distortion while scrolling (19 November 2026)

The user reported that a theme background image smeared after horizontal
scrolling and streaked after vertical scrolling in file panels; Refresh
cleared it. Scroll areas reused on-screen pixels by blitting them by the
scroll offset and repainted only the newly exposed strip. The image is fixed to
the main window, so blitted pixels carried parts of it to the wrong positions.

`IconList::moveContents` already repainted for list background effects; it
now also repaints whenever a window image overlay is visible. Trees and other
plain FOX scroll areas use a `FXScrollArea::moveContents` override in
`moderncontrols.cpp`, which repaints when `showsBackgroundImage()` reports
that the widget paints the image, and otherwise keeps FOX's original blit.
`showsBackgroundImage()` respects `BackgroundImageOwner` exclusions, such as
the active tab. `FXText` keeps its own scrolling.

The theme workflow regression adds a 256×256 gradient image without a list
effect, scrolls the file list horizontally and the folder tree vertically, and
compares the scrolled screen with a full repaint. Both checks failed with the
old code and pass with the fix.

### 3.113. Background-image display scope

The Theme Editor's Background image dialog now offers three scopes: Whole UI
(the backward-compatible default), File panels, and All panels. File-panels
scope shares one image across both file panels. All-panels scope shares it
across the sidebar/tree and both file panels. In both scoped modes the image
is fitted, filled or tiled against the combined panel bounds, rather than
restarting separately in each panel. Existing themes without an
`image_scope` property continue to use Whole UI; supported values are `window`,
`files` and `panels`.

The mockup preview uses the same selected scope. The theme workflow regression
checks scope serialization/validation, editor selection, the shared image
across both file panels, inclusion of the tree/sidebar only in All panels,
exclusion of the toolbar from both panel scopes, and unchanged Whole UI
coverage. `make -C src -j4 swordfish` and
`bash tests/run-theme-workflow-regression.sh` passed.

### 3.114. Background-scopes portable test build and cleanup (19 November 2026)

Committed the scope work locally as `3a64628` (not pushed) and built
`build/Swordfish-Portable-Background-Scopes-20261119.tar.gz` (Debian 10 /
glibc 2.28 baseline; SHA256 `6da53239cd3f27441e4bb808e3928d15677d52655b4074f26aa94295c43f1c60`). The first build attempt hit a transient
Docker build-cache lease error and succeeded on retry. A 5-second Xvfb launch
of the bundled AppRun ran without crashing. Visual scope testing is left to the user.

Serving through Codespaces port 8765 was too slow (about 20 minutes for 83 MB),
so the archive and checksum were also uploaded to a **draft** GitHub release
(untagged, visible only to collaborators, title "TEST ONLY — Background image
scopes (20261119)"). Drafts are a faster delivery option for large test builds.
Delete the draft when it is no longer needed and never publish it as a release.

After the user confirmed the download, the port-8765 server was stopped and its
forwarding set back to private. Cleanup removed the extracted bundle,
the superseded 20261113 Theme Editor archive, `test-download-20261118`, the
duplicate `swordfish-test-themes.zip`, and screenshots of fixed bugs. Docker
builder images and the Docker build cache were pruned (about 1.9 GB). The
next portable build re-downloads the Debian base image. Design references,
user-supplied themes and images, notes and the current archive were kept.

### 3.115. Phone recovery, media discovery and 0.0.3 stable release (20 November 2026)

After the background-scopes build, four changes were tested on real hardware:
theme galleries load thumbnails progressively and the Theme Editor file
chooser keeps its buttons visible (`ca18cd3`); phone mounts wait for readable
storage (`1870a22`); UPnP AV discovery also accepts NOTIFY-only, non-default
port and device-type announcements, plus Jellyfin and Emby discovery
(`86733ea`); and the phone helper recovers when allowing access restarts the
GVFS MTP backend (`58c134c`). That last change treats vanished mounts and
D-Bus `SERVICE_UNKNOWN`/`NAME_HAS_NO_OWNER` as cancelled or remountable, stops
the waiting dialog's EOF loop that left the error dialog blank, and redesigns
the waiting dialog (heading, numbered steps, fixed-width status, Cancel always
visible, minimum size equal to its default size). The user tested the build
and asked to publish it as stable **0.0.3**.

Release changes: `configure.ac` version 0.0.3; README, portable README,
manual, RELEASE-NOTES and CHANGELOG updated, the CHANGELOG backfilled with
features committed since beta 2 without entries. The release workflow's
changelog extraction now matches the whole tag heading, so `swordfish-0.0.3`
no longer also matches `swordfish-0.0.3-beta2`. The user manual ZIP is added
to the release by hand and SHA256SUMS regenerated to cover all four assets,
as for beta 2.

### 3.116. Concept .deb wrapping the portable build (20 November 2026)

To present the idea to MX Linux moderators, `packaging/deb-portable/` builds
`swordfish-portable_<ver>-<rev>_amd64.deb` from a released portable tarball
(`build-deb.sh [-r REV] [-o OUTDIR] Swordfish-Portable-VER.tar.gz`). The
package ships the tarball in `/usr/lib/swordfish-portable/`, a menu entry and
icons. `postinst` finds the desktop user (SUDO_USER, PKEXEC_UID or the active
loginctl session), asks for a parent folder with yad/zenity (debconf fallback,
default `~/Applications`), refuses system folders, folders the user cannot
write to and foreign `Swordfish-Portable` folders, then extracts a
user-owned copy (AppRun needs writable `portable-data`), writes a marker and
links `/usr/local/bin/swordfish-portable`. Upgrade reuses the location and
keeps settings; `dpkg-reconfigure` moves it; remove/purge deletes only a
marked folder. Debconf messages must stay on one line (multi-line REASON hung
the Teletype frontend); GUI messages use explicit line breaks so `--fixed`
yad dialogs stay narrow. Verified in a Debian 12 container: 30 functional
checks plus GUI screenshots at 1366x768 and 1024x600. Committed locally as
`a372b85`, not pushed until the user tests it. The README lists the policy
questions for reviewers (files outside dpkg, `/usr/local/bin`, interactive
postinst, bundled libraries without security updates).

### 3.117. Portable .deb staging safety follow-up (21 November 2026)

Before publication, an isolated Debian test showed that the revision 1
installer unconditionally deleted an existing `.Swordfish-Portable.installing`
folder, which could contain user data. The installer now creates a uniquely
named staging folder instead. The regression in
`tests/run-portable-deb-regression.sh` fails with the original package and
passes for the revised package, checking installation, reinstallation,
removal and preservation of existing staging data. A separate container test
upgraded revision 1 to revision 2 and preserved both settings and staging data.

The original downloadable .deb was removed from the workspace during the
previous cleanup without checking whether the user wanted it retained; the
user's downloaded copy and the 0.0.3 release remain untouched. The package
was rebuilt from the verified official 0.0.3 portable tarball as
`swordfish-portable_0.0.3-2_amd64.deb` (SHA-256
`6c253a87ea849e33783bccb24656bcac3247110429110416a7eb07ebc2872cec`).
The desktop-entry source, accidentally excluded from the earlier local commit
by the `*.desktop` ignore rule, is now included.

The user tested revision 2 and approved publication. The exact tested .deb was
added to the existing `swordfish-0.0.3` release, along with
`Swordfish-Portable-deb-0.0.3-2-source.tar.gz` and a separate
`Swordfish-0.0.3-deb-SHA256SUMS`. The packaging source rebuilds to identical
control scripts and payload files. The published downloads were retrieved and
their checksums verified; the .deb is byte-identical to the tested file.
Existing release archives, the original checksum file and the tag were not
replaced. The release notes identify the installer as a concept and warn that
removal deletes the portable folder and settings. The packaging commits remain
local; their source is available in the new release asset.

The temporary port-8765 server was stopped and its forwarding set to private.
The local test package is retained in `/tmp/swordfish-deb-publish.RT3YVb/`;
the published release is its durable copy.

### 3.118. File context menus and sorting (21 November 2026)

The user approved a shorter selected-item menu and requested a Sort submenu
in the folder menu. Copy to and Move to now group Other Pane, Home, Desktop
and Choose Folder; Link groups Other Pane and Choose Folder. Existing archive,
execution, script and panel commands remain available. Direct Home/Desktop
destinations are checked before a transfer, so a missing Desktop cannot be
mistaken for a new filename. Other Pane commands remain disabled when only one
pane is visible.

Sorting choices and their existing handlers are grouped under Sort both for
blank folder space and under the selected-item Panel submenu. Folder Sizes
remains separate. Cascades open left at the screen edge and preserve their
direction for nested menus. Menu-local contrast adjustments make disabled
text and unchecked indicators readable in dark themes. Existing translations
are reused for Copy to, Move to and Rename; new labels fall back to English
until the translation catalogs are updated. The manual and its context-menu
illustration were updated.

Validation used a clean staged build under `/tmp` and the window-manager
Custom Actions UI regression. It checks sort state and ordering, screen-edge
placement, contrast, single-pane availability, direct Home/Desktop transfers
and a missing Desktop.
Xvfb previews covered dark/light themes, changed sort states, German long
labels and the application's minimum supported window width. An independent
visual review passed after fixing contrast and recapturing the manual image;
the disabled Other Pane choices in one-pane mode were also reviewed.
The user approved the selected-item menu preview but has not tested this code.
No new portable test package or release was made.

At this point the other requested fixes were still open.

### 3.119. Places wrapping and unplugged-device refresh (21 November 2026)

Long sidebar labels now wrap at UTF-8 character boundaries and reflow when
the sidebar is resized. Selection, hit testing and device controls follow the
wrapped row. In a narrow sidebar, the mount/unmount and eject controls move
below the label so they do not squeeze the text into single characters;
a small gap separates those controls from the next row. Names also wrap at
hyphens, underscores and slashes when possible.

A simulated eject/unplug sequence reproduced a stale device: the kernel
topology changed before udev removed the device node and `lsblk` updated its
inventory, so no later scan was guaranteed. Device refresh also observes
`/dev` and `/dev/mapper` and omits missing nodes. The last successful
inventory is retained if `lsblk` fails, without listing a cached unmounted
device that is already mounted.
Testing with the user's physical USB device is still needed.

Validation used a clean staged build in `/tmp` and the folder-expansion
regression, including selection and scrolled device actions, narrow resizing,
UTF-8, delayed device-node removal and reconnect, and inventory failures.
An earlier run exceeded the UI-latency limit under concurrent load; repeated
synchronous inventory retries were removed, and the final full regression
passed. Xvfb previews cover light and dark themes, wide and narrow sidebars,
and selected and unselected mounted/unmounted devices.

The separate-process transfers and sorted target updates were still open at
this point; they are covered in the next section.

### 3.120. Independent transfers and destination refresh (21 November 2026)

Regular copy and move actions now start a separate Swordfish worker with its
own progress window, including file panels, the folder tree, search results,
paste and URI drops. The worker continues if the main window closes. Pause,
Resume and Cancel remain available during transfer; completed, cancelled and
skipped operations show a status for three seconds before closing. Errors and
warnings remain visible. Cancellation does not undo completed items and may
leave an incomplete destination file.

Active panes refresh as items arrive, retaining their current sort order;
inactive tabs refresh when selected. Overlapping transfers wait for one
another, and queued sources and destination folders are checked before use.
Cross-drive moves keep and report a source changed during copying. Newly
added folder contents remain at the source and are reported as skipped;
selected hard links remain movable without hiding subsequent changes.
These checks are best effort and cannot prevent every concurrent filesystem
change. URI drag moves acknowledge a copy to prevent external applications
from deleting sources before the worker finishes.

Validation used a clean build staged in `/tmp`, the search-window transfer
regression in dark and light configurations and again without screenshots,
and the folder-expansion/device regression. Tests cover three-second
completion, pause/cancel, main-window exit, sorted refresh, conflicts, hard
links, changed sources, GIO errors and simulated device unplug/reconnect.
Default and narrow Xvfb screenshots were reviewed for transfer states in both
theme configurations. The new warning also uses short lines so its button
remains visible at narrow widths. The user manual and translation extraction
inputs were updated. The fixes were committed locally as `d4a7ccd`.

The generated source archive contains the new transfer files, but the
pre-existing archive omits `swordfish-open`, so a clean root build fails until
that tracked script is supplied. With the script supplied, the archive built
and installed in a temporary prefix. `make distcheck` also fails when the
existing dist hook makes the translation template newer than the compiled
catalogs in its read-only source tree; a separate out-of-tree build hits
existing literal `*.png` icon targets. These packaging issues were not
changed. Real USB eject/unplug and external GTK/Qt drag interoperability
still need physical testing. No new portable build was published.

### 3.121. Optional automatic fitting and persistent manual column widths

Preferences now has a File List / Column widths page for each panel. One
optional checkbox fits every displayed Details column to its widest heading
or item, including the Name icon and expanded-folder indentation. Automatic
fitting updates when rows change and caches measurements between updates.
Clearing the checkbox enables nine pixel-width fields with sensible defaults.
Manual sizing is not overridden by relative window resizing. Disabled fields,
borders and spinner arrows are visibly muted.

Apply and OK change the selected panel's current tab and defaults for new
tabs, without overwriting other tabs or existing bookmarks. Each tab carries
its own sizing mode and semantic-column widths through switching, reordering,
closing, tab-group snapshots and startup restoration. Existing saved tabs
retain the legacy sizing policy until explicitly changed.

New bookmarks capture the source tab's sizing snapshot, including an inactive
tab bookmarked from its context menu or dragged to the sidebar. Opening a
bookmark in the current tab, a new tab or a new window restores its snapshot;
rename/reorder preserve it and removal cleans it up. The new-window route uses
the quoted executable, bookmark name and folder, with a documented
`--bookmark name` option. Old bookmarks without sizing metadata keep their
previous behavior.

A clean native build staged in `/tmp` and the full search-window regression
passed. Focused tests cover widest-item fitting, shrinking after removal,
exclusive controls, Cancel, manual resize/reorder/hidden columns, independent
tabs, new-tab defaults, bookmark restore/rename/removal and fresh-process
startup. A follow-up check confirms that a bookmark saved before Preferences
changed still restores its own auto-fit setting afterwards. Default and narrow auto/manual screenshots were captured under
Clearlooks and Dark; Preferences intentionally retains its existing fixed
dialog palette under both themes. An independent visual review prompted the
disabled-state contrast improvement; final screenshots also verify access to
all fields and action buttons through the existing narrow-dialog scroller.
The user manual and command-line help were updated. This work is local and
unreleased; no portable build was published.

### 3.122. Brighter fixed-palette outlines and scrollbar thumbs

The fixed dialog palette gains `DialogColors::outline` (RGB 86,148,255) for
field and frame borders, fixed toggle and tab edges, the enabled column-width
field edge and the colour-picker selection. The scrollbar thumb changes from
RGB 102,111,115 to 140,150,156. Contrast against the dialog background rises
from 2.0:1 to 4.3:1 for outlines and from 2.5:1 to 4.2:1 for thumbs. Fills,
text and disabled text are unchanged because they were already readable.
A clean staged build passed the full search-window regression under Clearlooks
and Dark; before/after screenshots of Preferences, transfer progress, conflict
and error windows were reviewed and approved by the user. Local, unreleased.

### 3.123. Collapsible, compact Custom Actions tree

The Custom Actions editor list used 42 px two-line rows with 32 px icons and
faint dotted lines. Top-level folders had no expand box, and every edit
re-expanded all folders. Rows now show one line: a 16 px icon, the name and a
dimmed description. A small `ActionTree` subclass paints solid grey connector
lines and 11 px expand boxes, including on root folders. Collapsed folders
stay collapsed after add, edit, move and duplicate; the selected item's
parents are expanded so it stays visible. Left/Right keys and box clicks
collapse and expand; double-click still edits. The UI regression also now
waits for the asynchronous copy/move introduced in 3.120 (it had been failing
since then). Its new assertions cover root box hits, real-click collapse,
preserved collapse state and compact row height. Default and narrow
screenshots passed an independent review. Local, unreleased.

### 3.124. Extension model and cloud-first direction (21 November 2026)

The extension brainstorm is recorded in
[docs/design/extensions.md](docs/design/extensions.md), including the original
cloud/email/casting candidates, host API ideas, provider setup, authentication,
portability, updates and unresolved decisions. This is planning, not an
implemented extension system.

The user confirmed separate downloads, language-independent modules and one
self-contained portable folder per extension. All dependencies and all
extension-owned data nest under that folder. rclone ships with the Cloud
extension, not with Swordfish. The earlier separate `extension-data/cloud/`
proposal is superseded. Updates must preserve nested user data.

Cloud integration is the first priority: an rclone front end with a separate
left-pane Cloud tab for many accounts. Start with provider presets and account
configuration, including backend-specific login and 2FA; full synchronization
is deferred. Writable mounts can still have pending uploads, which must not
be confused with a completed local copy. Credentials, the exact manifest and
API, host prerequisites and safe update/unmount behavior remain to be designed.
Casting as the first proof of concept was reconsidered in favor of a small
test extension exercising cloud-facing APIs. Casting and email remain ideas.

### 3.125. Four-architecture portable build support (21 November 2026)

Local commit `dbbadcb` adds amd64, i386, armhf and arm64 targets to the portable
scripts and release workflow, architecture-specific linuxdeploy downloads and
checksums, generalized multiarch library paths, and `.deb` architecture
metadata/ELF checks. Required 32-bit FOX numeric-conversion fixes are included.
The workflow builds each architecture separately and publishes only after
all build jobs succeed, without replacing an already-populated release.
Related portable/package documentation was updated.

Initial checks covered shell syntax, YAML parsing and whitespace only because
the shared workspace volume was nearly full. The commit is local; it was not
pushed, and no release or tag was published. Build targets in a matrix are not
proof of runtime validation on all four architectures.

### 3.126. Downloaded amd64 test build and cleanup (21 November 2026)

The user requested a test build from `dbbadcb`. Source, compilation and
packaging were staged under `/tmp/swordfish-test-20261121-dbbadcb`, preserving
earlier workspace builds and archives. A Debian 10 root was exported and
prepared in temporary storage to avoid installing a large Docker builder on
the nearly-full workspace volume. Initial user-namespace package setup hit
ownership limitations; setup was completed through an isolated container/chroot.
The unchanged portable build entry point then compiled the amd64 bundle
against glibc 2.28.

The archive is
`Swordfish-Portable-0.0.3-test-20261121-dbbadcb-amd64.tar.gz` (87,157,726 bytes),
with SHA-256
`ea5fba2e57df10dfa77228c42939a3144d3714aa23372983b8b082532ab4f62d`.
It excludes `portable-data`. An extracted copy opened visible GUI windows
under Xvfb and remained running. Seven portable-launcher tests passed;
amd64 `.deb` metadata and rejection of an arm64 label on amd64 programs passed.
The `.deb` was checked locally, not offered as an installed-package validation.

The first search/transfer test combined Debian-compiled objects with the host
test harness. Its slow-stat fixture could not intercept the older `__lxstat`
symbol and failed a marker assertion. A fresh native build with matching
headers/compiler passed all 51 search/transfer checks; the folder/sidebar/device
suite passed 61 checks. The search harness emitted missing-helper and X11
BadWindow warnings despite passing. i386, armhf and arm64 were not built or
runtime-tested in this delivery; physical USB and external drag testing remain
outstanding.

The portable archive and checksum were served privately on port 8765. A full
local HTTP download matched the checksum. The user confirmed downloading it,
not yet completing real-machine testing, and requested port closure. The
server was stopped and the forwarded port disappeared.

Cleanup removed five identified, inactive Swordfish Docker build-cache records
(about 1.0 GB), the temporary Debian image, and three unopened, regenerable
IntelliSense cache files (about 338 MiB). The shared workspace's reported free
space increased from about 1.8 to 2.2 GiB (94% to 93% used); Docker's reclaimed
cache size is not added to that filesystem measurement. Working builds,
download archives, nested user data and session history were preserved.
Named temporary apt-index and autotools metadata caches were also removed;
the test archive's checksum was rechecked after cleanup.

A verified follow-up pass confirmed nothing was listening on port 8765 and the
port was no longer forwarded. It cleared the regenerable Go, pip and npm caches
and the remaining Docker build cache, which freed a further 72 MiB on the
workspace disk; 2.3 GB was then free. It also removed about 1.2 GB of scratch
from the `/tmp` test build: the exported Debian build root, source snapshot
and smoke-test extraction. The downloaded archive and checksum, built bundle,
test `.deb` and logs remain in `/tmp/swordfish-test-20261121-dbbadcb`. The
active Copilot package cache was kept. Most of the space in use on the
workspace disk lies outside this repository (about 0.5 GB) and the user's
home folder (about 3 GB).

Later the user removed Firefox, and the C/C++ VS Code extension was
uninstalled. Generated previews, older test builds and archives, user
screenshots, test themes and the `My theme` archive were deleted from `build/`
with the user's approval. About 3.2 GB was then free; `build/` holds only
notes, logs and `MX Blue.swordfish-theme`.

### 3.127. Cancel cleanup deferred for 0.0.4 beta 1 (21 November 2026)

The user reported that Cancel can leave a partial destination file and
requested removing that file while retaining the source of an unfinished
move. A local implementation and regression were committed as `22fa864`.
Review then found that pathname-based cleanup could remove a replacement made
by another program, and that cleanup errors were not surfaced. The MTP
cleanup was not tested on a real phone.

The user asked to omit this change and release the previously tested version.
The commit is reversed without rewriting history. Cancellation may therefore
leave a partial destination file, which is documented in the beta notes.
The four-architecture workflow will stage beta releases as drafts for review
and check the version and Debian install, reinstall and removal per target.

The first beta build succeeded for amd64, i386 and arm64, including those
checks, but armhf failed to verify a download certificate under x86 QEMU; a
retry failed the same way. An ARM64 runner with ARM32 emulation is being
tried without disabling TLS verification, but it failed in the same way.
Diagnostics showed curl using the certificate directory while the Debian
certificate bundle was present and readable. The builder now explicitly
uses that bundle for its verified downloads; the result remains to be tested.
The original source-archive step also included stale generated autotools
files. The release workflow now
regenerates them from the tagged source before archiving; a locally regenerated
archive configured and built successfully, reporting 0.0.4-beta1.

### 3.128. Swordfish 0.0.4 beta 1 release (22 November 2026)

With the user's permission, the unpublished beta tag was moved to the
corrected source. Explicitly selecting Debian's CA bundle resolved the
armhf download failure without disabling TLS or checksum verification.
All four architecture jobs then built portable ZIPs, tarballs and Debian
packages and passed their version and package install/reinstall/removal
checks; armhf ran under QEMU. The tagged application source matches the
previously tested `dbbadcb` code, with the cancelled-file cleanup omitted.

The regenerated source archive configured and built locally; the native
search/transfer regression passed 51 checks and the folder/device regression
passed 61. The final amd64 binary matched the executable smoke-tested with
a visible Xvfb window. Physical i386, armhf and arm64 desktop testing, real
phones and external drag interoperability remain outstanding.

GitHub renamed `~` in Debian asset filenames to `.` on upload. Before
publication, the draft checksum manifest was corrected to match the actual
asset names, re-downloaded and checked against all 13 server asset digests.
All 14 uploaded asset digests matched their locally downloaded copies. The
workflow was updated afterward to normalize package names before computing
checksums for future releases.

The 0.0.4 beta 1 prerelease was published with all 14 assets; 0.0.3 remains
the latest stable release. Its notes warn that Cancel can leave an incomplete
destination file and that removing the portable Debian package deletes its
installed folder and settings.

### 3.129. Beta feedback (23 November 2026)

The user reported the following in the 23 November beta feedback;
these are reports and requests; the Scripts work is recorded in section 3.130:

- Scripts are present but greyed out, although they run from
  Custom Actions or a terminal. Once fixed, add a script context-menu action.
- Custom Action appearance conditions do not work as expected; check all of
  them. The toolbar needs an overflow button while keeping Configure visible.
- Multiple instances, including a root window, produce a settings-save
  conflict. The user identifies a regression between the 16 and 19 November
  portable test builds.
- Fixed-colour windows and dialogs open undersized and have inconsistent button
  placement. Startup takes over five seconds.
- Unrelated applications place their caches and settings under portable-data.
  Auto-sizing the Name column exceeds the width needed for the name.

### 3.130. Scripts menu (23 November 2026)

The user clarified that a script may accept one file, one folder, multiple
selections or no selection, and requested its context action under Tools.
The main Scripts menu now rebuilds before sizing, targets the active pane and
passes the selected paths. The file-pane context menu offers Tools → Scripts
for both selected items and blank space. Search scripts receive full result
paths, and an unavailable working folder produces an error without executing
the script elsewhere. Script submenus are cleaned up when rebuilt or closed;
low-contrast selected text in these menus is corrected without changing
already-readable theme colours.

A clean native build staged in `/tmp` and focused Xvfb tests verified actual
menu clicks, both panes, nested scripts, file/folder/mixed or empty selections,
special-character paths, menu refresh, search results and working-folder
errors. The staged theme workflow regression also passed. Light/dark and
normal/narrow screenshots were independently reviewed; a highlighted-text
contrast problem found in that review was corrected.
This is local work, not part of the published beta; portable and real-machine
testing remain outstanding. The broader Custom Actions GUI regression reaches
an existing tree-collapse assertion that also fails without the Scripts test.

### 3.131. Custom Action appearance conditions (23 November 2026)

The reported folder-only, single-selection action was eligible without any
selection because checking Folders bypassed the separate Show without selection
checkbox. That checkbox is now authoritative. Folders still permits selected
folders and, when Show without selection is also checked, supplies the current
folder to selected-path placeholders.

The user chose to keep inapplicable toolbar and main-menu entries visible but
greyed out; context menus continue to filter them. No toolbar overflow or
unrelated layout changes are included. The properties help and manual describe
the corrected conditions.

The model regression passes, and a clean native build staged in `/tmp` passes
a focused GUI matrix covering all 32 combinations of file, folder, single,
multiple and no-selection flags across eight selections in both panes. These
checks cover mixed types, a nonmatching file among matching files, nested group
enablement and filtered context menus. The focused mode avoids the previously
reported failures elsewhere in the broader GUI suite. This fix is local and
not part of the published beta.

Independent screenshot review confirmed the toolbar's enabled/disabled states,
long labels and Settings button at normal/narrow sizes in light/dark themes.
The initial review incorrectly classified the Details-view background-click
gutters as redraw artifacts. Duplicated panes and black blocks in some captures
were investigated after the user challenged leaving them unresolved. The
screenshot helper had pumped nonblocking events without allowing FOX's idle
layout to finish. It now runs a bounded real event loop before capture, and the
regression checks that pane geometry matches X11 and stays within its parent.
All 16 corrected captures passed independent review. The intentional gutters
remain, and no application repaint code was changed.

### 3.132. Custom toolbar overflow (local work)

The custom toolbar now reserves its far-right Settings/Configure button and
places a `>>` overflow button immediately before it when the actions do not all
fit. Excess actions and nested groups appear in their original order in the
popup, with clean separator boundaries. Widening the window restores buttons
and removes `>>` once everything fits. Applicability still follows the active
pane, with inapplicable entries disabled rather than removed.

A clean native build staged in `/tmp` and focused GUI regressions pass all nine
display-style/icon-size combinations, the exact one-pixel fit threshold,
shrinking and widening, Configure bounds, overflow order and real nested-action
clicks in both panes. The same focused checks pass with Fluxbox, including opening
the editor through the pinned Configure button. The existing 512-case appearance
matrix also passes. Popup checks verify every displayed row is mapped, contiguous
and within a shrink-wrapped menu; these checks caught missing first rows and
unused popup space during implementation.

All 14 normal/narrow, light/dark, long-label, selected/background and
no-overflow screenshots pass independent review. Captures park the pointer
outside the application to prevent hover popups from occluding it. The focused
mode is `SWORDFISH_TEST_OVERFLOW_ONLY=1` on the existing Custom Actions GUI
runner; the overflow checks also run in its default mode.

This is local work, not part of the published beta. Portable and
real-machine testing remain outstanding; no full GUI-suite pass is claimed.

### 3.133. Keep launched applications out of portable profile (local work)

The portable launcher now records the host cache and state directories as well
as config and data. External commands launched through the shared command
runner, command output windows, search windows, custom scripts, background
commands, custom actions, and `swordfish-open` receive the host XDG directories
and host library/module environment. Swordfish and its bundled companion
programs retain the portable profile. The portable README documents this
boundary.

The portable-launcher regression covers host XDG capture, nested launches and
`swordfish-open` restoration. A focused Custom Actions GUI regression exercises
an external launch and verifies that a bundled helper still receives portable
settings. This is local work, not part of the published beta; a packaged
portable build has not been tested.

### 3.134. Fixed-colour dialog sizing and persistent actions (local work)

Reproduced the sizing fault: a dialog opened at 240 by 120 while its natural
content required 954 by 123. The shared wrapper also put its action buttons
inside the scrolling area. Dialogs now fit their natural content on initial
creation, preserve larger requested sizes, and stay within the display.
Later user resizing is preserved. Space for a necessary scrollbar is included.

Footer rows use `DialogButtonBox`. The wrapper lifts those rows out of nested
selectors as well as direct dialog children, leaving only the body scrollable.
This covers the input, file/font/colour, Preferences, properties, rename,
connection, key-binding, message, conflict, command/text/progress, Theme Editor
and Custom Actions dialogs, including the FOX search/replace/input dialogs.
Help/options stay left; Cancel precedes the primary action at the right.
Preferences uses Cancel, Apply, OK. Narrow footers wrap without overlapping or
hiding actions; long action labels do not force every button to the same width.
Event targets, confirmation defaults and saved file selections are preserved.

Focused geometry checks cover natural initial sizing, screen-constrained
content, narrow windows, long status/action text, nested selectors and
Preferences/Theme Editor footers. The full theme workflow and focused
column/preferences regression passed in an isolated clean native build.
The focused Custom Actions dialog workflow passed, including icon/legend
dialogs, Apply, Save/disk reload and unchanged Cancel. Both dialog runners
support `SWORDFISH_TEST_DIALOG_LAYOUT_ONLY=1`. All 44 default/narrow,
long-status and display-constrained screenshots were independently reviewed
in light/dark host environments; the review's Preferences ordering issue
was corrected and re-reviewed.

The full Custom Actions suite still fails its Scripts-menu popup assertion
after the overflow/appearance sequence. The same failure was reproduced in a
clean build of unchanged HEAD; the focused Scripts check passes. No full
Custom Actions-suite pass is claimed. The manual describes the layout.
This is local work, not part of the published beta; packaged portable and
real-machine checks remain outstanding.

**Follow-up findings and deferred independent audit:** the user requests a full
independent audit and design review by a specialist AI model of every screen,
window, box and dialog, but only once all functions are stable. Do not start
that full audit now. Inventory all UI surfaces and states at that point, and
review alignment, sizing, spacing, contrast, typography, icons, action
placement, narrow layouts and menu positioning. Earlier focused screenshot
passes are not a substitute for this full audit.

The subsequent review of `build/Image 1.png` identified unreadable sidebar
headings, oversized buttons in that screenshot, poor selected-file icon
legibility, and inconsistent bottom-row alignment: File Name and File Filter
have different field widths and left/right edges, and the filter's right edge
does not align with the action row. These observations remain follow-up items;
the shared footer fix is not a claim that every control's layout is correct.

The nested Custom Actions overflow submenu positioning report was addressed
separately below; it does not bring forward the deferred full UI audit.

### 3.135. Overflow submenus choose an available side (local work)

The shared popup override previously clamped a right-opening submenu to the
screen boundary, covering its parent. Parent-owned menu panes now choose a
side before clamping: open right when there is room, otherwise fully left
when that side fits. Deeper cascades continue left after their parent has
opened left, while space permits. Non-menu popups, vertical positioning,
grabbing and focus behavior are unchanged. If neither side fits, the existing
screen-clamping fallback remains.

The focused overflow regression reproduced the parent overlap before the fix.
It now covers both screen edges, deeper nesting, an exact right-side fit and
a one-pixel shortage, in light and dark themes. It passes with and without
Fluxbox, including real nested action clicks in both active panes, menu
dismissal, and the pinned Configure button opening the editor. The focused
Scripts regression also passes. Light/dark screenshots of both edge cascades
were inspected for on-screen placement and no parent-body overlap.

Validated in an isolated clean native build. No full GUI-suite pass, packaged
portable check or real-machine check is claimed. The specialist audit and the
file-chooser alignment/contrast findings above remain deferred.

### 3.136. Downloaded amd64 test build of local commits (23 November 2026)

The user requested a test build containing all local commits through
`56999f1` (Scripts menu, portable settings sync, appearance conditions,
toolbar overflow, host environment for launched applications, dialog sizing
and submenu side selection). A `git archive` snapshot was built in
`/tmp/swordfish-test-20261123-56999f1` with the unchanged
`portable/build-portable.sh` for amd64 in the Debian 10 container (glibc 2.28).

The archive is
`Swordfish-Portable-0.0.4-beta1-test-20261123-56999f1-amd64.tar.gz`
(87,450,928 bytes, SHA-256
`ed17b0b9add08d19b0d0c713a34137f0e8d118f7e897f0e7c4ea6aabb6aabf55`).
As in releases, `portable-data` was excluded. The bundle reported
`0.0.4-beta1` and stayed running under Xvfb until the smoke timeout. It was
served privately on port 8765, checksum-verified over HTTP, downloaded by the
user, and the port was closed. No `.deb` was built, and full regression suites
were not rerun on the bundle.

The workspace volume (which also holds Docker data) dropped to 1.4 GB free
during the build. Unused builder images, Docker build cache, the source
snapshot and package caches were removed afterwards; builder images are
rebuilt automatically by the portable build script when needed. The downloaded
archive and its checksum remain under `/tmp` on the separate large volume.

### 3.137. Remaining multi-window settings conflicts (24 November 2026)

The user confirmed that the `56999f1` test build still shows "Portable settings
changed" when using multiple instances or a root window. The supplied
screenshot identified the "changed outside this window" branch.
They identified `Swordfish-Portable-Test-20261116b` as working and the later
`Swordfish-Portable-Test.tar.gz` as the first affected build.

The original two archives were not available locally, so the comparison used
the retained source history across those dates and the user-provided Xfe
2.1.11 source. The earlier Swordfish and Xfe writers used a temporary file
and atomic rename without the portable guard. Commit `b60ad0b` introduced
that guard on 17 November; `0845c15` later added peer merging based on an
X-root-window property. A full rollback would also remove unrelated fixes,
so only the settings-saving mechanism is corrected:

- Startup now takes the same lock as writers before inspecting temporary
  saves or loading the registry. A focused reproduction previously mistook
  another window's active, locked save for an interrupted one.
- Peer recognition uses an atomically replaced `xferc.saved` record under the
  existing lock, not an X-server property. Its token binds the saved content
  digest to the file identity and metadata, so copied records do not authorize
  a different file. Peer saves work before an X display is available or across
  separate displays. A new no-display two-process check failed before this fix.
- Metadata or inode changes alone do not block saving when the settings
  contents are unchanged.
- Root saves retain the existing settings owner and permissions. An actual
  root-process check with umask 077 reproduced a root-owned replacement before
  this correction. The save record remains readable across user IDs.

Shared-preference merging, per-window browsing state, external-copy protection,
interrupted-save recovery and the safe filesystem fallbacks remain in place.
No theme, gallery, phone, transfer, toolbar, dialog or other later feature code
was rolled back. Close all older windows before using an updated build; old
and new peer-recognition protocols must not share a live profile.

Validation in a clean native build staged under `/tmp`: 27 core profile checks,
20 real-window profile checks under Xvfb (including the opt-in sudo root
process), and eight portable-launcher checks passed. Coverage includes three
simultaneous writers retaining all their changes, startup during a save, peer
preference updates, restrictive root saves, copied profiles, modal-editor
protection, persistence, portable relocation, restart and injected save races
and failures. Four pre-existing GUI fixture failures were traced to the fixture
disallowing no-selection actions after section 3.131; the fixture now explicitly
allows its intended no-selection invocation. Manual and portable notes updated.
These are local automated results, not desktop acceptance. No replacement
portable package, commit or push was made for this fix.

### 3.138. Safer local copy and cross-filesystem move (24 November 2026)

The user accepted the recommendation to check free space, reserve space where
supported, stage unfinished files under a `.part` name, retain the previous
destination until the replacement completes, and remove temporary files on
ordinary failures. This is a focused change to regular-file transfers on local
Linux filesystems; MTP and recognized network/FUSE filesystems keep the prior
copy path.

- Before a transfer starts, estimate its data size and check available space
  for each destination filesystem. Same-filesystem moves are excluded because
  they use rename and need no copy space. Reservation is performed per file
  with `posix_fallocate` when supported; unsupported filesystems fall back to
  normal writes, while real allocation errors stop the copy.
- Regular files are written to `destination.part`, synced, and renamed into
  place only after copy and optional checksum verification succeed. Existing
  non-directory destinations remain in place through copy and cancellation.
  Cross-filesystem moves remove the source only after the staged copy succeeds.
- Normal copy errors and cancellation remove the partial. A process crash or
  power loss can leave a `.part` file, but the prior destination is not
  replaced until the rename.
- Existing transfer directory locks remain in effect. They coordinate
  Swordfish transfers, not unrelated programs; free-space estimates cannot
  prevent other applications from consuming space afterward.

Validation: clean native `make` in `/tmp` and the focused Xvfb copy regression
passed. The regression checks successful staging, preservation of an existing
file during replacement, and cleanup/preservation after cancellation for both
regular-file and symlink destinations. It does not simulate a full disk or
verify device/network filesystem behavior. The user-facing manual now
documents temporary files and the supported-filesystem limits. No package
was built or pushed.

### 3.139. Small screens and minimum window size (24 November 2026)

User feedback on 0.0.4 beta 1 (32-bit build): the main window could not be
made smaller than about 1080x440, which does not fit 1024x600 netbook screens.

Cause: the main window was created with `DECOR_STRETCHABLE` but not
`DECOR_SHRINKABLE`. FOX then publishes the content's default width and height
as the window-manager minimum size. That default is the sum of the menu bar,
toolbar row and panel splitter widths, so it grows with panel mode, toolbars,
font size and translation length.

- The main window now uses `DECOR_RESIZE`, so it publishes no minimum size.
  Toolbars already collapse into their overflow buttons when narrow.
- New `xf_fitwindowtoscreen` limits the restored or default size, and the
  saved position, to the screen. New `xf_maximizeifscreensized` then
  maximizes a window that fills the screen so the window manager fits it to
  the work area, including the title bar and panels. This applies to the main
  window, text editor, image viewer, archive viewer and package viewer, which
  all defaulted to 1024x768.
- Known limit: the FOX 1.6 menu bar does not wrap. At default fonts it needs
  about 640 px, so menus to the right are clipped only below that width.
- A second AI review of the report reached the same diagnosis. Its
  suggestions for a narrow Custom Actions toolbar width, shrinkable path
  fields and toolbar wrapping were already in place.
- Stopgap for 0.0.4 beta 1 users before this fix ships: scale the desktop
  with `xrandr --output <output> --mode 1024x600 --panning 1152x675 --scale
  1.125x1.125`, using the output name shown by `xrandr` (often `LVDS1`).
- Deferred polish for the layout audit: at about 800 px the right-hand
  status-bar free-space text is clipped, and long Places names wrap
  mid-word, such as "Application / s".

Validation: clean native build in `/tmp`; Xvfb plus Openbox checks at
1024x600, 800x480 and 1920x1080. Fresh profiles open maximized on small
screens with nothing offscreen; a saved 900x500 window is kept; an offscreen
saved position is moved back on screen; large screens keep 1024x768. The
theme workflow regression passed. The custom-actions UI regression fails at
its Utilities overflow-button assertion both before and after this change.
No package was built or pushed.

### 3.140. Downloaded amd64 and i386 test builds (24 November 2026)

The user requested a test build of all local commits through `85e87a7`
(settings conflicts between windows and root windows, local copy and move
safety, and small-screen window fitting). A `git archive` snapshot was built
in `/tmp/swordfish-test-20261124-85e87a7` with the unchanged
`portable/build-portable.sh` for amd64 and i386, since the 1024x600 reporter
uses the 32-bit build. `portable-data` was excluded from both archives.

| Archive | Bytes | SHA-256 |
|---|---:|---|
| `Swordfish-Portable-0.0.4-beta1-test-20261124-85e87a7-amd64.tar.gz` | 86,812,464 | `1aaf6ae103f4ab6b7bc2b3778ccbd46063b195f63288ff988399266d3ae020d0` |
| `Swordfish-Portable-0.0.4-beta1-test-20261124-85e87a7-i386.tar.gz` | 87,014,796 | `4ea3006be07939571a3e877a0941cc09fff7eb74de8393cbc1ae21d8695a371f` |

Smoke checks on Xvfb 1024x600 with Openbox: both main windows opened
maximized at 1024x581 with no published minimum size. The host cannot run
i386 programs fully (no 32-bit zlib), so the i386 bundle ran as a normal user
in a `linux/386` Debian 10 container. That container needed the libraries
bundles always take from the system: fontconfig, X11/X11-xcb, libGL, ALSA,
libdrm, FriBidi and HarfBuzz. Its settings warnings came only from the
container user lacking write access to the host-owned bundle folder.

Both archives were served privately on port 8765, checksum-verified over HTTP,
downloaded by the user, and the port was closed. Full regression suites were
not rerun on the bundles, no `.deb` was built, and real Eee PC testing is
outstanding. Afterwards the builder and container images, the Docker build
cache and the build tree were removed; the archives and checksums remain under
`/tmp/swordfish-test-20261124-85e87a7/download/`.

### 3.141. One-row main toolbar with overflow (local work)

The user confirmed that a fresh test build still used the expected Ocean Depth
default theme, but its General/Tools/Panel toolbar groups wrapped onto two rows
at about 1024 pixels wide. This became visible after removing the old large
minimum window size (section 3.139). The user requested one row with overflow
instead; the separate Custom Actions toolbar is intentionally unchanged.

The ordinary toolbar groups now negotiate their horizontal widths, overflowing
later groups first rather than wrapping. Each group's `>>` menu exposes its
hidden commands in original order with their existing targets, enabled states,
icons and panel/view radio selections. Widening restores the original buttons.
Saved horizontal row breaks are cleared on startup, while vertical docking and
floating remain available. History popups anchor to the invoking overflow entry
instead of a hidden toolbar arrow. Radio backgrounds follow the menu theme so
their selected state remains visible in dark themes. No default theme changed.

A clean native build staged in `/tmp` passed. The focused existing GUI runner
passes with and without Fluxbox:

```sh
SWORDFISH_TEST_MAIN_TOOLBAR_ONLY=1 bash tests/run-custom-actions-ui-regression.sh /path/to/native-tree
SWORDFISH_TEST_WM=1 SWORDFISH_TEST_MAIN_TOOLBAR_ONLY=1 bash tests/run-custom-actions-ui-regression.sh /path/to/native-tree
```

Checks cover exact fit and a one-pixel shortage, shrinking to 640 pixels and
widening again, command/menu order and separator boundaries, saved row-break
recovery, View-menu toolbar toggles, vertical/floating/redocking behavior,
real overflow clicks, active-pane view changes, radio state, and history popup
ownership/enabled state. All 14 wide/narrow, light/dark, popup, long-label and
left/right selected-view screenshots passed independent visual review.
The isolated fixture reports its missing optional network helper; this work
does not claim network validation or a full GUI-suite pass.

The manual is updated. This remains local work: no portable package, release
or real-machine acceptance is claimed.

### 3.142. Swordfish 0.0.4 beta 2 release (24 November 2026)

The user downloaded and tested the amd64/i386 bundles containing the one-row
toolbar, then asked to commit, push and publish beta 2. The toolbar change was
committed as `689dcbf`; `7e91f1a` set the version to `0.0.4-beta2` and added
its `CHANGELOG.md` notes, covering the fixes in sections 3.130-3.141.
Tag `swordfish-0.0.4-beta2` points to `7e91f1a`.

The tag-triggered workflow built amd64, i386, arm64 and armhf (under QEMU);
every architecture passed its version and Debian install/reinstall/removal
checks, and the workflow created a draft prerelease with 14 assets. All
downloaded assets matched both the checksum manifest and GitHub's server
digests. The released amd64 tarball contained no `portable-data`, reported
`swordfish version 0.0.4-beta2`, and opened at 1024x600 under Openbox with
the Ocean Depth default and a one-row toolbar ending in `>>`.

The release was published as a prerelease, not marked latest; 0.0.3 remains
the latest stable release. Physical i386, armhf and arm64 desktop testing,
real phones and external drag interoperability remain outstanding.

Afterwards, at the user's request, the 14 experimental generated themes
(six image themes in two variants each, plus Material Light/Dark) were attached
to the beta 2 release as a separate download, `Swordfish-Bonus-Themes.tar.gz`,
with a `.sha256` file (`5a38a7c2…5851`). It contains a short install README and
`colors/<theme>/` folders, each with its own `CREDITS.txt`; the themes are not
in the repository or the built-in set. The release notes gained a Bonus themes
section. Editing the notes cleared the prerelease flag, which was restored;
0.0.3 remains marked latest.

The six-panel `build/generated-image-40e053e5aa27.png` was a generated design
concept, not screenshots of the published themes. The first bonus pack contains
themes with those six names in two variants, but their artwork and appearance
do not exactly match the concept. Coral Reef B uses a separately generated
recreation of the concept's coral artwork; the other image variants use
public-domain or CC0 photographs, as documented in their individual credits.

### 3.143. Post-beta-2 fixes and local testing (26 November 2026)

The user reported slow SMB transfers, Pause/Cancel hangs, crashes around Trash,
32-bit SMB login timeouts, column widths and an undersized Trash dialog. Local
commits since beta 2 include:

- `d293f74`: fix Trash crashes with a saved Date sort; the reported `xferc`
  crashed a control build without the fix but not the current build.
- `61de3ce` and `e7a3a3d`: fix truncated 32-bit timeout values and offer SMB
  credentials when automatic login stalls.
- `8187545` and `cf1c0f5`: remote-transfer progress and responsiveness,
  intermediate-file choices (Never by default), 750 ms completion, symlink
  replacement safety and wider Move to Trash progress dialogs. Existing
  remote/FUSE Trash folders are not listed; items trashed from these mounts
  go to Home Trash.
- `0504740`: settings-only backups under Preferences > General > Backup,
  optional at startup, with retention defaulting to five and restore/restart.
  The scope is `config/swordfish`, not the full portable profile.
- `15f905e`, `4a560d5`, `1f4ec38` and `bcf3d4d`: per-pane column defaults
  apply to new tabs only; existing tab modes and widths are retained, and
  legacy Name autosizing updates its cached resize proportion.

Focused copy, backup and full search-window regressions passed on the staged
native build, including simulated GIO pause/resume/cancel and tab restoration.
Real SMB copy speed, Pause/Cancel and 32-bit credential prompting remain
unverified. No new release or push has been made.

The user downloaded amd64 and i386 portable test bundles built from `1786840`
against Debian 10 / glibc 2.28. Both extracted bundles displayed a window
under Xvfb; i386 ran in a 32-bit container. Eight portable-launcher tests
passed, archive contents and checksums were verified, and downloads were
verified over HTTP. The user confirmed downloading them, not real-machine
acceptance. The private download server and port 8765 were then closed.
Archives, matching source, checksums and build logs were retained for testing;
later cleanup left only the i386 archive and checksum manifest in the ignored
`build/test-download-20261126-1786840/` directory. This is not a published
release. Real SMB and 32-bit authentication testing remain pending.

### 3.144. Artisan theme collection (26 November 2026)

While the post-beta-2 build remains under user testing, with i386 results
pending, the user requested ten more impressive themes with eye comfort and
readability as their only constraints. A collaborating designer created five
light/warm and five dark themes with original procedural artwork: Aurora
Atelier, Celadon Kiln, Atlas of Quiet, Saffron Horizon, Nocturne Glass, Fern
Conservatory, Eclipse Observatory, Opal Reverie, Blue Hour Sound and Copper
Lacquer. Each portable folder contains its theme file, its own background and
CC0 credits. File-panel backgrounds leave the rest of the UI solid; fonts,
window opacity and fixed-dialog behavior are unchanged.

Independent checks scanned every decoded artwork pixel and normal/selected
text pair; the lowest measured contrast is 7.35:1. Actual wide, narrow and
open-menu screenshots were captured using the `1786840` amd64 test build.
An independent visual review prompted stronger artwork for Saffron Horizon,
Opal Reverie and Blue Hour Sound; their updated captures passed re-review.
Contrast and screenshot review do not guarantee individual eye comfort.

The deliverable is `build/Swordfish-Artisan-Themes-20261126.zip` with its
`.sha256` file. It contains all ten themes, actual-application and artwork
galleries, thirty screenshots, installation instructions, readability
measurements and reproducible source. All thirty theme/credit/artwork files
reproduce byte-for-byte from the bundled generator. ZIP extraction and all
content checksums passed. Built-in themes are unchanged.

The user reviewed the screenshots and approved the collection. The archive
(unchanged, SHA-256 `d2641559...4b04e63`) was uploaded to the existing
`swordfish-0.0.4-beta2` GitHub release as `Swordfish-Bonus-Themes-2.zip`, with
its own `Swordfish-Bonus-Themes-2.zip.sha256`; the release's main SHA256SUMS
manifest and the first bonus pack were left untouched. A "Bonus themes 2
(optional)" release-notes section lists the themes and explains installation:
with Swordfish closed, copy the folders from the archive's `colors/` into
`portable-data/themes/colors/` (or `~/.local/share/swordfish/themes/colors/`),
keeping each theme's `images/` folder. The published asset was downloaded
back and its checksum verified. No commit was made for this collection.

Disk cleanup after publication (root disk 596 MB free -> 3.9 GB): removed both
`swordfish-portable-builder` Docker images and all BuildKit cache (about
2 GB each; `build-portable.sh` rebuilds them), the expanded theme folder (its
contents are in the ZIP), the amd64 and source test tarballs from
`build/test-download-20261126-1786840/` (already downloaded by the user;
rebuildable from `1786840`), Copilot logs older than two days and the apt
cache. Later cleanup removed the build logs; the directory retains only the
i386 tarball and original SHA256SUMS while i386 results are pending.

### 3.145. November 26 bug report: critical fixes (29 November 2026, local work)

The user supplied a new beta-2 bug list: incorrect drag/drop defaults, copy/move
titles, incomplete files after cancellation and a network-folder delete crash,
plus the improvements listed below. The user explicitly chose to retain
Never / Local Only / Always staging rather than require `.part` in Never.
These fixes are committed locally but unpublished and not yet in a portable bundle.

- File-list, tree and tab-label drops choose Move when all selected sources and the
  hovered destination are on the same filesystem, otherwise Copy. Explicit
  Ctrl/Shift/link choices are preserved; the drag cursor follows the accepted
  action. Failed filesystem checks are logged and conservatively choose Copy.
- Direct and staged copies remove their unfinished output on cancellation or
  failure, checking device/inode identity before cleanup. Externally replaced
  paths are left untouched and reported, as are failed cleanup attempts.
  Local Only now uses destination locality even for phone sources. Always
  stages GIO/MTP copies and publishes them through a final GIO move.
  Never cannot restore bytes already overwritten in an existing destination;
  cancellation does not undo completed items. Concurrent-change checks,
  particularly GIO output observation, are best effort, not a transaction.
- Permanent deletion now clamps its post-refresh selection to the current
  item count. The supplied delete logs ended after remote
  deletion with a parent-only listing. A stale-list regression reproduced
  `FileList::enableItem: index out of range.` before the fix and passes after.
  This does not establish that every real SMB crash has been fixed.
- Existing Copy/Move titles already followed the actual operation; incorrect
  default Move explained the reproduced drag/drop title behavior. Fixed the
  missing space in the single-item drop confirmation.

A clean native export was built under `/tmp/swordfish-bugs-20261129/native`.
Focused copy regressions passed for each staging choice, direct/staged
cancellation, simulated GIO, actual cross-device move cancellation, preserved
external replacements and visibly reported permission-denied cleanup.
Real XTest mouse drops verified same-device Move, cross-device Copy,
Ctrl Copy, Shift Move and Ctrl+Shift Link, accepted actions and progress titles.
The complete search/transfer regression passed, including spawned-worker
cancellation and Copy/Move windows. Its known absent optional network helper
and X BadWindow diagnostics remain visible in the log; exit status was zero.
No new dependencies were installed. Real SMB deletion/transfers, physical
phone behavior and i386 authentication still require user-machine retesting.

A further focused check reproduced cross-filesystem drops onto a tab label
incorrectly moving the source. Tab labels now use the same filesystem-aware
default as the file list, and forward the accepted action to the transfer
handler rather than reverting to the source's requested Move. The new XTest
regression failed before this fix and passes after it: same/cross-device drops,
Ctrl/Shift/link overrides and Copy/Move confirmations on inactive tabs, plus
same/cross-device drops after hover activates the target tab. A clean native
rebuild and the complete search/transfer and file-copy regressions passed.
Improvements remain paused.

Extract Here was then fixed. `File::extract` previously opened a non-modal
CommandWindow and returned immediately, so the caller's refresh ran before
extraction and only on the source panel. The new modal `ExtractProgress`
dialog (`src/ExtractProgress.*`) runs the extractor in its own process group
via `xf_hostcommand`, estimates progress from the extractor's archive file
position in `/proc/<pid>/fdinfo` (sequential readers such as tar/gzip/unzip),
shows the current item, cancels with SIGTERM then SIGKILL, and closes 750 ms
after success; failures show the extractor output. `XFileExplorer::onSigHarvest`
forwards reaped children to `ExtractProgress::harvest`. All callers (right-drag
Extract Here, context-menu Extract Here / Extract to folder / Extract to...,
search-results Extract) use it and then rescan whichever panel shows the
target. Context-menu Extract Here also lowercases extensions again (`.ZIP` had
fallen through to tar). `ExtractProgress.cpp` is in every program's source list
that builds `File.cpp`. An XTest regression covers right-drag onto a pane and
a tab label plus context-menu Extract Here on `BUNDLE.ZIP`; it fails with the
extension bug restored. A 300 MB archive showed smooth progress, and Cancel left
no extractor processes. Single-file decompressors (`.gz`, `.bz2`, ...) still
write beside their source, as before, and were not retested. These fixes
were committed locally (not pushed) on 29 November 2026.

### 3.146. Trash widths, Size alignment and Custom Toolbar menu (29 November 2026, local work)

Three small improvements from the same report were then finished:

- Trash column widths are independent. Preferences > File List > Column widths
  has a third pane choice, Trash, showing only Name, Size, Type, Original
  Location and Trashed On, stored in the `TRASH COLUMNS` registry section with
  its own automatic/manual mode (`FileList::trashColumnSizing`,
  `trashSizingMode`). `getColumnSizing`/`setColumnSizing` ignore headers while
  a list shows Trash, so folder widths and Trash widths no longer leak into
  each other when a tab enters Trash or Preferences re-applies folder widths.
- `IconList::drawDetails` no longer right-justifies the Size column.
- The Custom Toolbar toggle moved from the Tools menu to View, under Panel
  Toolbar; it still targets `CustomActionsUI::ID_TOGGLE`, whose update handler
  sets the checkmark. The toolbar's own right-click menu keeps its toggle.

Tests: `checkTrashColumnWidths` in `tests/search-window-regression.cpp` (also
in the `SWORDFISH_TEST_COLUMNS_ONLY` fast path) fails if either Trash guard
in `getColumnSizing`/`setColumnSizing` is removed; `checkViewCustomToolbar`
in `tests/custom-actions-ui-regression.cpp` runs right after startup and fails
with the old Tools-menu placement. The later parts of the custom-actions UI
suite already failed before this work (script-menu popup at
`checkScriptMenus`, then the zoom-button toolbar check); those were fixed in
3.148. Light/dark default/narrow screenshots passed an independent review.

### 3.147. Live-theme menu marks and vanished clipboard requestors (29 November 2026, local work)

Two issues found during 3.146 were fixed:

- Menu check boxes and radio discs now follow a live theme switch. FOX captures
  `FXMenuCheck` box and `FXMenuRadio` disc colours when menus are created and
  draws the marks in the text colour, so after switching to a dark theme the
  boxes stayed white and the light marks vanished until restart.
  `xf_widgetcolors` now sets them to the area field colour, and
  `Theme.cpp apply()` runs `themeImproveMenuContrast` on every themed menu
  pane so the shadow-coloured outlines of unchecked boxes and rings keep at
  least 3:1 contrast (context menus already did this).
- The 12 `BadWindow` X errors (SendEvent/ChangeProperty) in the full
  search-window suite came from `SelectionRequest` replies: a child Swordfish
  process asked the test app for the clipboard and exited before the busy app
  answered. Any real client can do the same. `FXApp::dispatchEvent` in
  `foxhacks.cpp` now traps only `BadWindow` errors for that requestor while
  replying, syncs, and restores the previous handler; only the outermost of
  nested requests swaps handlers.

Tests: `checkViewCustomToolbar` asserts box/disc colour, mark contrast and
outline contrast after live dark and light switches; its narrow screenshots
show Custom Toolbar unchecked. `checkVanishedSelectionRequestor` in the
search-window suite requests the clipboard from a second connection whose
windows are already destroyed, drains the event queue and asserts no
`BadWindow` reaches the previous handler and that the handler is restored.
Both fail without their fix. The full search-window suite now prints no X
errors. `tests/run-theme-workflow-regression.sh` already failed at HEAD
before this work: a stale Preferences filter assertion expects "copy suffix"
to select File operations (that page was renamed in 3.75), and with it skipped
a later background-image pixel check fails identically with and without these
changes; both were fixed in 3.148.

### 3.148. Theme-workflow and custom-actions UI suites green again (29 November 2026, local work)

Both suites had failed since before 3.146. Every cause was in the tests; no
application code changed:

- Theme workflow: the Preferences filter check now searches "suffix used for
  file copying" and expects the File operations category with the "Copy and
  move" tab. The background-image check now samples the first shown
  `ThemeToolBar` larger than 1×1 (`findShownClass`); the first one in widget
  order is a hidden toolbar of this fixture.
- Custom-actions UI:
  - The Scripts menu-title click and the editor's expand-box clicks arrive
    through xdotool after a fixed 100–150 ms pump, so those checks now wait
    with `waitFor`.
  - The zoom-button check widens the window to 1240 px first, because the
    panel toolbar moves trailing buttons into its `>>` overflow (commit
    `689dcbf`) at the test's width.
  - The pane-history checks call `app.forceRefresh()` first.
    `XFileExplorer::onUpdShowPanels` rescales the tree and panel widths in the
    idle GUI-update pass after a window width change, and the non-blocking
    test pump could leave that pending, moving the history button 45 px after
    its menu was placed.
  - `folderButtons()` excludes the custom toolbar's "More Custom Actions"
    overflow button from the folder-button style checks.
- Both runners now install `tests/fake-swordfish-network.sh` next to the test
  binary, since the app starts the helper from its own executable's folder.
  The fake is a USB monitor that reports no devices and prints `DONE` every
  10 s, which satisfies the 35 s watchdog. Other modes fail loudly. This
  removed the `swordfish-network: No such file or directory` noise and keeps
  host volumes out of these tests.

`bash tests/run-theme-workflow-regression.sh` (25 PASS) and
`SWORDFISH_TEST_WM=1 bash tests/run-custom-actions-ui-regression.sh` (42 PASS,
three consecutive runs) now pass with no stray output. The search-window
suite still prints the helper message; it is left for the planned
search-module replacement.

Requested improvements remain pending:

- Archive-folder extraction performance. Earlier work is preserved in
  [archive-workflow-ideas.md](docs/design/archive-workflow-ideas.md):
  archivemount-ng benchmarks were faster, but write integrity/packaging blocked
  adoption; direct selected-entry extraction is the proposed longer-term path.
  No archive backend replacement has been made.

### 3.149. Session Undo/Redo for file renames and moves (29 November 2026, local work)

Undo/Redo was implemented in Edit for successful file renames and moves. The
history lasts only for the current application session; bulk renames form one
history step. Undo and redo verify the recorded item's identity and refuse to
overwrite an occupied destination. Operations that overwrite an existing item
are marked non-undoable, and Trash moves/restores are excluded.

Ctrl-Z and Ctrl-Y are Undo and Redo. Deselect All moved to Ctrl-Shift-A and
Synchronize Panels to Ctrl-Shift-Y; only the exact old default bindings are
migrated, so user-customized bindings remain unchanged. Permanent deletion and
arbitrary external actions are not part of this history.

The focused checks are in `tests/run-custom-actions-ui-regression.sh` (shortcut
migration, grouped rename, asynchronous move, conflicts and overwrite barriers)
and `tests/run-file-copy-regression.sh` (copy/move worker behavior). Both passed
against the staged clean build.

### 3.150. Downloaded 64-bit test build and cleanup (29 November 2026)

Undo/Redo and its tests were committed locally as `cf126c5`. An amd64 portable
test bundle was built from that clean commit using Debian 10 / glibc 2.28.
The extracted binary reported `0.0.4-beta2` and showed a window under Xvfb;
all eight portable-launcher regression tests passed. The archive's SHA-256 was
`72b5fe251d58e2130f22635eaf015a8899f202ad145b5ff2da5184f622871695`.
The user confirmed downloading it, not desktop feature acceptance. The 32-bit
build was stopped at the user's request and was not delivered. The private
port was closed; task-created staging and duplicate downloads were cleaned.
Nothing was pushed or released.

The downloaded bundle's manual still lists the old Deselect All and Synchronize
Panels shortcuts; the source manual and changelog were corrected after download.
Actual defaults are Ctrl-Z/Ctrl-Y for Undo/Redo, Ctrl-Shift-A for Deselect All
and Ctrl-Shift-Y for Synchronize Panels. A later build is needed to include the
documentation correction.

At the user's request, old uploaded troubleshooting screenshots, logs and
feedback text files were removed after their relevant history was recorded.
A 20 November report also noted Custom Actions becoming disabled while connected
to a DLNA server until switching tabs; its current status has not been verified.
Archive-folder redesign remains deferred for a separate discussion, and the
user plans to replace the search module. Real SMB, phone and other desktop
behavior still needs user testing.

### 3.151. Startup regression investigation (1 December 2026, open)

The user ran `build/measure-startup.py` on MX Linux against the downloaded
Undo/Redo portable build (`cf126c5`). Medians, main window / Ctrl+F search
window: Swordfish 1.97 s / 2.71 s; Xfe 0.56 s / 0.86 s. The first Swordfish
run took 3.54 s. After the 7 November fix (section 3.40), Swordfish took
0.90 s / 1.51 s. The user chose to investigate.

These were measured in the Codespace with a native `-O2 -g` build of `HEAD`
under Xvfb in portable mode. They did not reproduce the slowdown: the app
reached its main window in about 0.3-0.7 s with:
- a fresh profile;
- the Sea and Ocean B theme with a 2400x1600 background image (verified by
  screenshot);
- two mounted removable ext4 devices;
- the user's uploaded `xferc` (`build/corupt-xferc.tar.gz`) using
  `bundle:icons/gnome-human`, four restored tabs and a 4,000-file folder in a
  background tab.

Findings: before the window appears, startup runs `dpkg --version` and one
`lsblk` device inventory through the host-command wrapper, about 85 ms here.
Per-device `lsblk -o HOTPLUG` checks, phone and network discovery, and the USB
monitor run after the window appears. Background tabs are not listed at startup.
The sidebar refreshes every 250 ms, but rebuilds only when its signature changes.
Since `a62bc2e`, the main binary's linked libraries and the portable packaging
are unchanged apart from the folder list and architecture selection.
Custom Actions still use the batched `theme:` icon lookup.
`AppRun` runs `gdk-pixbuf-query-loaders` on every launch, but this predates the
7 November fix. On the host it took about 350 ms cold and 30-40 ms warm, so it
does not explain consistent warm runs at about 2 s.

Unresolved: the cause is in the portable bundle or the user's host
environment, not reproduced here. A portable build in the Codespace was skipped
because Docker uses the nearly full `/workspaces` volume. A decisive next step
is to run the 7 November build (`~/Applications/Swordfish-0.0.3-beta1-icon-startup-test`)
and the current build in the same measurement run. If the old build is now
also about 2 s, the change is in the environment; otherwise, compare the two
bundles.

Follow-up (committed locally, not built into a bundle): every build now writes a
startup timing log so later reports locate the slow step directly. `AppRun`
exports `SWORDFISH_STARTUP_T0` and the start and end of the pixbuf-loader query
(`date +%s%N`). `appStartupBegin()` in `src/AppLogger.cpp` uses
`SWORDFISH_STARTUP_T0` as the time origin, or the process start if it is absent
or invalid, and removes the variables so child programs and restarts cannot
reuse them. Marks in `main.cpp` and `XFileExplorer` are buffered in memory. A
one-shot `ID_STARTUP_IDLE` chore, added after `create()`, flushes X and writes
the block with `ready-for-input`. The first Ctrl+F appends
`first-search-window-shown`. The log follows the Normal log level and rolls to
`startup.log.1` above 128 KB. Under Xvfb with Openbox, a fresh profile reached
`ready-for-input` in 280-340 ms and the search window was logged; Logging Off
wrote nothing. The Search regression runner now installs
`tests/fake-swordfish-network.sh` and that helper sets its own PATH. This
removes `env: ... swordfish-network: No such file` noise from the missing
helper.

### 3.152. New filename search (local work)

The user chose search before icon-theme and archive-folder management, asking
for a new feature rather than repairs to the old search module. The approved
standalone layout uses fixed dialog colours and shows the containing folder for
each result. Searching inside files and result thumbnails are deferred.

Ctrl+F now opens a new index-free search window. A background worker walks the
chosen folder tree, reports results progressively and can be stopped. Filters
cover file type, modified date, size, hidden files, case, regular expressions,
links and filesystem boundaries. Searches and excluded folders can be saved;
unreadable folders are reported and the search stops at 200,000 results.
Results keep their exact paths separately from display text and use the shared
file actions. Right-clicking an unselected item adds it to the selection.
The folder column can be resized or fitted to reveal long paths. The old
SearchPanel/SearchWindow implementation was removed.

The staged native build and focused search-engine, search-window and
folder-expansion regressions passed. A real 200,003-file search verified that
the worker and window both stop at 200,000, rather than allowing an unbounded
result queue. Additional cases cover case-insensitive matching of non-UTF-8
filenames, system folders reached through symlinks, and accurate unreadable
folder counts above the retained path-list limit. The remote-tree regression's
fixed wait was replaced with a bounded completion wait after it proved flaky
under concurrent test load. Related action, preview, network,
theme, file-copy, launcher and system-integration checks also passed. The
privileged command-link checks passed in an isolated existing Docker image with
read-only host tools and temporary writable directories; no portable builder
image was needed. An isolated 30,000-result Xvfb run measured first result
32.6 ms, longest GUI event 13.5 ms, column-sort event 14.1 ms and Stop 12.5 ms
on this machine. These are local measurements, not guarantees on other systems.

The manual and translation inputs were updated. No new portable bundle or
release was made, and real-machine acceptance and the startup comparison
remain pending.

### 3.153. Vivid themes, solid status bar and search test build (1 December 2026)

The user asked where the six themes in a concept mockup
(`build/generated-image-40e053e5aa27.png`) were. They were never shipped: the
image was a mockup, and the first bonus pack only shares the theme names. Six
new themes were made instead, each with an original generated wallpaper and
coordinated colours for every area: Coral Reef, Sunset, Sky & Clouds, Beach,
Sea & Ocean and Waves, all with a "Vivid" suffix so they coexist with earlier
packs. Sunset and Sea & Ocean keep the horizon low, with sky in the upper two
thirds. They use the image at 100% opacity, Fill, over both file panels. An
earlier attempt darkened or lightened every image pixel to guarantee 7:1 text
contrast; the user rejected it as washed out, so the images stay saturated and
readability comes from the list row colours. The pack is the gitignored
`build/Swordfish-Vivid-Themes.zip`, not committed and not published.

Single-panel previews showed the image painted behind the file panel status
bar, which made its text unreadable on Beach and hard to read on others. The
user chose a solid status bar: `FilePanel` is now a `BackgroundImageOwner` that
refuses the image for its status bar and children (`ed523f1`). This applies in
every image scope. The theme-workflow regression passed.

A Debian 10 / glibc 2.28 amd64 portable bundle was built from `ed523f1` and
downloaded by the user with the theme pack. Under Xvfb it opened its window in
about 1.04 s, opened the new search window with Ctrl+F and wrote
`portable-data/logs/startup.log`. Archive SHA-256:
`6e92f40ab22e716e90d14d961ca10531a1e98f0c9832df4148e2dc717aa0c047`. The
download was confirmed; desktop acceptance of search and the startup
comparison remain pending. The manual and changelog were updated after the
build, so the bundled manual still says the image covers the status bar. Next
session: icon-theme management.

### 3.154. Icon-theme management handoff (2 December 2026)

**This section is the complete handoff for icon-theme management. Read this
file alone to resume the work.** It supersedes the older five-theme and
system-theme-conversion proposals where they conflict. The source work is
partial and must not be described as Freedesktop-compliant or release-ready.

#### User-approved requirements

- Recognize the Freedesktop icon-theme structure and standard icon names;
  audit and remap legacy Swordfish names. Prefer semantically correct FDO
  icons and retain per-icon fallback to Swordfish's bundled default assets.
- Read installed system icon themes directly from their original theme
  directories. Do not extract them, convert them into a local Swordfish set,
  or persist generated theme copies. Also read valid user-provided theme
  folders dropped into `portable-data/icons/` directly. SVG may need to be
  decoded/rendered to display; this is not permission to create a converted
  theme cache. Verify the current loader's actual disk-cache behavior.
- Bundle five GNOME Colors themes: GNOME Human as the default, plus Brave,
  Wise, Wine and Dust. The symbolic set is deferred. Verify redistribution
  terms, include required notices, and keep the themes usable with light and
  dark application themes.
- Create a consistent family of six Swordfish-specific layout icons: one
  pane; one pane plus tree; two panes; two panes plus tree; vertical; and
  horizontal. The current one-pane fullscreen stand-in is wrong. Develop the
  family in multiple sizes and colors, show it to the user for review before
  integrating it, and keep Swordfish branding distinct from generic icons.
  The user approved an Xfe 2.1.1-inspired version with filled toolbar areas,
  outlined panes, no internal dashes and no folder overlay. Retain the
  Swordfish-specific new-window and red root-window icons with multiple sizes
  as well; do not map them to generic Freedesktop icons.
- Preferences > Appearance > Icons should provide a resizable, scrollable
  theme selector. Each row has the theme name on the left and at least five
  consistent, true-color preview icons on the right (for example Home,
  Downloads, Images, archive and folder). Group Built in, System and User;
  provide an All/Built in/System/User category selector and a search field.
- Add no new size controls at this stage. Preserve the existing Custom
  Toolbar 16/24/32 px choice and current file zoom. Size choices for other
  interface elements are future work.
- Do not revive the rolled-back main-toolbar editor or change existing
  toolbar command order, overflow, docking, pointer behavior or presentation.
- Do not push, publish a test package/release, or destructively clean assets
  without the user's separate approval.

Older source notes remain in the ignored `build/icon theme.txt` (the user's
summary) and `build/retained notes - icon themes and archive folders.txt`
(the earlier staged plan). They are background references, not the current
source of truth where their five-theme or conversion choices conflict above.

#### Current partial implementation

- `src/SystemIcons.h` and `src/SystemIcons.cpp` add
  `isFreedesktopIconTheme`, `resolveFreedesktopIcon` and
  `resolveMappedFreedesktopIcon`. They reuse existing theme indexing,
  inheritance traversal and size selection, with a four-theme in-memory
  index cache and a map-file cache. Lookup skips dangling assets. The resolver
  still needs a full FDO audit for scale/threshold edge cases, symbolic colors
  and complete lookup precedence.
  The local follow-up also searches split theme directories across host roots,
  falls back to hicolor, accepts themes that declare only
  `ScaledDirectories`, and invalidates its index when theme metadata or
  directories change; targeted fixtures check those paths and root precedence.
- `icons/system-icon-map.txt` is the current per-name mapping report. Of 389
  regular PNGs in `icons/default-theme`, 345 have mappings and 44 retain the
  original Swordfish fallback. These include the six layout controls,
  panel switch/synchronization and layout modes, branding and sized launch
  assets, docking controls, status indicators, and line-number/wrap states.
  Compare, tree expand/collapse and archive-close retain their own artwork
  rather than receiving misleading generic mappings. Invert selection,
  lowercase, color picker, file dialog, close-filter, Bugs and BitTorrent file
  icons now have specific or suitable mappings. Character-device, FIFO,
  socket and removable ZIP media use corresponding icon names. The mapping
  and supported-size behavior still require a complete semantic audit.
  PNG dimensions in the fallback set are: 8x8 (6), 16x16 (201), 17x14 (2),
  17x17 (1), 18x16 (10), 18x18 (1), 18x19 (1), 18x20 (1), 20x16 (1),
  20x17 (2), 20x20 (4), 26x21 (2), 32x32 (134), 34x28 (2), 36x30 (7),
  36x35 (1), 36x36 (1), 40x20 (5), 40x24 (1) and 48x48 (6). These are asset
  dimensions, not a claim that FDO scale and threshold matching is complete.
- `src/xfeutils.cpp` teaches `xf_loadiconfile` to recognize a FDO theme path,
  map a legacy icon filename through `icons/system-icon-map.txt`, load the
  selected source asset via the existing custom-action image loader, and
  fall back to `icons/default-theme` per icon. Direct-theme SVG rendering uses
  a private temporary directory and removes its PNG after loading; it does not
  use the persistent Custom Action icon cache. `FileDict::IconDict` now routes
  FDO paths through this loader while retaining its existing image-source
  behavior for other theme formats. A regression verifies that a mapped file
  association selects a distinctive wide FDO asset. Resource paths remain
  derived from `execpath`; broader installed/native layout and file-type
  coverage still needs auditing.
- `src/Preferences.cpp` now records installed `SystemTheme::dir` directly
  instead of a `systemThemeFolder()` conversion output; the conversion
  progress dialog/call was removed from selection. The replacement selector
  supports category and search filters, resizable rows, five lazily loaded
  true-color previews and pending selection across filters. It extends
  folder discovery to valid Freedesktop themes under `portable-data/icons/`
  and elsewhere, without copying them; the Theme Workflow regression verifies
  selection of a dropped fixture and rejection of an invalid folder.
- `icons/GNOME-Human`, `GNOME-Brave`, `GNOME-Wise`, `GNOME-Wine` and
  `GNOME-Dust` bundle the selected GNOME Colors themes. The shared
  `gnome-colors-common` base is included for inheritance but filtered from the
  selector because it declares `Hidden=true`; upstream attribution and GPL
  notices are included. `icons/Makefile.am` installs their nested assets, and
  `swordfishrc.in` selects GNOME Human for fresh configurations. The Theme
  Workflow test checks the default selection, hidden base and resolution of
  an icon inherited from the shared theme; portable fixtures keep bundled
  theme metadata inside their mock bundle so path-containment checks match
  real installations.
- `src/icons.cpp` accepts valid FDO theme paths in portable startup even when
  outside the bundle. Six generated layout icons follow the approved design;
  the Swordfish new-window and red root-window launch icons are retained with
  1x, 1.5x and 2x artwork (17x14, 26x21 and 34x28 pixels).
- `src/Makefile.am` adds `SystemIcons.cpp` to companion targets because the
  shared icon loader in `xfeutils.cpp` references it. Generated autotools
  files were regenerated; preserve existing source-list changes for current
  search/transfer code when reviewing them.
- Tests were changed in `tests/custom-actions-ui-regression.cpp`,
  `tests/theme-workflow-regression.cpp` and
  `tests/portable-profile-ui-regression.py`. The sparse portable-theme fixture
  now includes the legacy icon map and a scalable `folder.svg`; it traces the
  actual SVG open and verifies that no persistent converted-icon cache is
  created. The GUI runners seed a private default configuration and suppress
  startup warnings so automated runs do not wait on modal dialogs.

#### Verification and unresolved test

The current source clean-built with `make -C src clean && make -C src -j2`.
The following checks passed:

```sh
bash tests/run-custom-actions-regression.sh
bash tests/run-custom-actions-ui-regression.sh
bash tests/run-theme-workflow-regression.sh
SWORDFISH_TEST_DIALOG_HOST_THEME=light bash tests/run-theme-workflow-regression.sh
xvfb-run -a python3 tests/portable-profile-ui-regression.py "$PWD"
```

The GNOME Colors install manifest was exercised with a temporary staged
`install-nobase_dist_iconDATA`; all 11,252 files across the five variants and
shared base, including license notices, were installed. The theme trees
occupy about 25.5 MiB; no package or portable build was produced. Selector
screenshots for default, narrow, long-name and empty-filter views were inspected
in dark and light app themes. The portable test verifies that a sparse user theme's
SVG is opened from its original profile folder, its selection persists, and
no `action-icons` conversion cache is created. These results validate the
focused paths, not full FDO compliance or every build/install layout. The
portable suite passed all 21 cases, with the explicit sudo root-window case
skipped by default.
The Custom Actions UI regression also covers system-root precedence, mapped
icon selection for file associations, and preserved launch/root-window icons
at 1x, 1.5x and 2x.

These focused checks can be repeated from the repository root:

```sh
make -C src -j1 swordfish
xvfb-run -a python3 tests/portable-profile-ui-regression.py "$PWD" PortableProfileTests.test_freedesktop_icon_theme_is_used_in_place
SWORDFISH_TEST_WM=1 bash tests/run-custom-actions-ui-regression.sh
bash tests/run-theme-workflow-regression.sh
```

The portable test uses the runner arguments shown above. The GUI harness
starts its own window manager. `DISPLAY` is unset in this Codespace,
so `./src/swordfish` fails to open `:0.0`; use Xvfb for GUI checks. Do not
use short terminal timeouts for builds/tests: report the actual command
result, and distinguish command completion from a terminal crash.

For the later local selector/layout and resolver changes, a staged native
rebuild, the Custom Actions GUI regression, and the light and dark Theme
Workflow regressions passed. The independent visual review found that two
layout icons were hard to distinguish; the vertical icon was revised to show
two separate outlined panes. These checks do not complete the bundled-theme
or FDO audits below.

The resolver follow-up also passes the expanded Custom Actions regression,
including scaled-only themes and bounded test-window cleanup.

#### Remaining work, in order

1. Finish the semantic audit and supported-size coverage report. The verified
   inventory is 389 regular default-theme PNG files: 345 mapped keys and 44
   intentional Swordfish-specific or otherwise unmapped assets. Current
   regressions cover representative mapping alternatives, inheritance,
   missing/dangling assets, PNG/SVG/XPM, system-root precedence, portable user
   roots, file associations and no persistent SVG cache. Keep the report
   current as mappings change; do not claim full compliance yet.
2. Verify remaining root-mode behavior and cache/no-write paths beyond the
   covered startup icons, named associations and temporary SVG rendering.
3. Selector screenshot states and light/dark app views have been reviewed;
   complete visual review of the generated toolbar icons at supported sizes.
4. The five GNOME Colors themes and required notices are now bundled; the
   symbolic theme remains deferred. Do not build a test package or publish
   without separate approval.
5. Verify the approved layout icons and retained launch icons at supported
   sizes in the running interface.
6. Validate additional installed/native layouts and retain the legacy fallback
   until broader coverage and migration checks pass.

Bundled-theme source: GNOME Colors upstream revision
`8689d1d730df846d5ca3a5989c17ba30b9811c58` contains Shiki-Human, Brave,
Wise, Wine and Dust variants plus their shared inherited theme. Its README
identifies the package as GPL-2.0 and its AUTHORS file credits GNOME, Tango,
Elementary and other sources, noting some original icons are public domain.
The bundled source includes the upstream AUTHORS, COPYING, COPYRIGHT and
README notices. The symbolic theme and its coloring remain deferred; broader
installed/native layout and migration checks remain open.

#### Session interruptions and Codespace transfer

Repeated assistant turns announced work without issuing commands, ended
mid-task, or contradicted earlier results. Some commands completed and returned
to the prompt normally; that alone is not a terminal failure. Use actual tool
results as the source of truth and avoid repeating already verified steps.

Diagnostics on 2 December found repeated extension-host exits logged with
`SIGTERM`, followed by “Unknown reconnection token”; the terminal host survived
and reconnected. Memory was constrained (about 1 GB available, no swap, several
extension hosts resident), but cgroup `oom`/`oom_kill` counters were zero. Disk
space was adequate (about 12 GB free on `/workspaces`, 39 GB on `/tmp`). One
extension log had a Node `PendingMigrationError` concerning `navigator`.
These observations do not identify who sent `SIGTERM` or establish a
model-specific failure. Do not kill extension hosts or change the Codespace
without the user's approval.

The baseline before this partial work was `e60d8af` on `portable-layout`.
On 2 December the user explicitly authorized pushing all local commits on
`portable-layout` so a new Codespace can resume the work. Immediately before
this history update, the branch was 26 commits ahead of
`origin/portable-layout`; this update adds one more commit. The resulting
branch push carries the complete 27-commit range, including the responsive
search redesign and its tests, post-beta fixes, and the partial icon-theme
work. The local generated `tests/__pycache__/` directory is not committed.

This is a branch push, not a release publication. The checked-in
`.github/workflows/portable-release.yml` runs for matching version/portable
tags or manual dispatch, not ordinary branch pushes. No release tag is being
created or moved, and no release assets are being uploaded. The user
understands that commits pushed to this repository become visible on the
remote branch. Do not push any additional changes without approval.

For handoff, create the new Codespace from the `portable-layout` branch, verify
its checkout with `git log -1 --oneline` and `git status -sb`, then read this
`PROJECT-HISTORY.md`, especially section 3.154. Do not start from `main` and
assume it contains these commits. Keep the old Codespace until the new one has
confirmed the branch and read the checkpoint. Git does not transfer ignored
or untracked assets, so the ignored `build/` notes and any needed portable
profiles must be copied separately. This section is intended to make
`PROJECT-HISTORY.md` itself sufficient for the code handoff.

### 3.155. Legacy cleanup decisions and helper retirement (3 December 2026)

The user's objective, confirmed in discussion: Swordfish uses Freedesktop
icon themes only. Built-in themes are Freedesktop themes, installed system
themes are read directly, and users may add Freedesktop theme folders. From
this version, existing users get the new look; old-format imported icon sets
are no longer used. Decisions so far (discussed one point at a time in chat;
the user does not want the ask_user form for these):

- Remove the 17 converted legacy themes, the Xfe `gnome-theme`, `kde-theme`
  and `xfce-theme` folders, and the system-theme conversion code. Keep
  `default-theme` as the hidden per-icon fallback (not selectable).
- Keep GNOME Colors with all five variants. Measured: three variants would
  save only about 3.2 MB installed / 0.43 MB download.
- Still open: bundling a trimmed (16–48 px, ~2.4 MB download) hidden
  `gnome` base theme to fill GNOME Colors gaps (158 of 345 mappings fall back
  without it); optional small extra themes (elementary-xfce leads; it is
  PNG-only, so no SVG conversion cost); migration of saved `iconpath` values
  that point to removed themes.

Helper programs (implemented, committed locally): the user retired the Xfe
image viewer `swfi`, archive browser `swfa` and package viewer `swfp`.
Images, archives and packages open in the desktop's applications through
`swordfish-open`. `swfw` stays until editing as root through
`swordfish-open` has been tested; that test is still to do.

- The default `.rpm`/`.deb` associations named `xfp` since the Xfe import.
  Double-click was unaffected (program mode always replaces the open command
  with `swordfish-open`), but View and Edit failed with "Program xfp not
  found". They now use `swordfish-open` for all three commands.
- `FileDict::migrateRetiredHelpers`, called at startup in `main.cpp`,
  rewrites saved FILETYPES fields naming `swfa/swfi/swfp/xfa/xfi/xfp` to
  `swordfish-open`, clears such fields in USER_ASSOCIATIONS (deleting entries
  that become empty), deletes such EDIT_ASSOCIATIONS and resets such PROGS
  to `swordfish-open`. Covered in `tests/theme-workflow-regression.cpp`.
- Removed: the three programs' sources, desktop files, man pages, app icons,
  `xfa/xfi/xfp.png` theme icons, the Image tab in Key Bindings and its
  default bindings, the portable `run-swfa/swfi/swfp` launchers and
  `xfa/xfi/xfp` aliases, and the stale `swfbrc` install touch.

### 3.156. Freedesktop-only icon themes, bundled themes and cleanup (3 December 2026)

Implemented the 3.155 decisions (local commit on `portable-layout`, pushed;
no tag or release):

- Bundled `icons/gnome` (gnome-icon-theme 3.12.0, GPL-2+, `Hidden=true`) and
  `icons/elementary-xfce` (0.19, GPL-2+ with some CC-BY-SA-2.0/LGPL-2+ files),
  both from Ubuntu noble debs, trimmed to 16/22/24/32/48 px PNGs with no
  symbolic/SVG/animation/emote directories and no dangling links. Each has
  `COPYING`, the Debian `COPYRIGHT` and a provenance `README`.
- Deleted the 17 converted themes and `gnome-theme`/`kde-theme`/`xfce-theme`;
  `iconlinks.sh` now only fills the `default-theme` fallback.
- `icons/Makefile.am` installs whole theme trees with tar so the ~14,000 alias
  symlinks stay links (automake DATA installed each one as a copy: 137 MB →
  48 MB installed). Themes are distributed through `EXTRA_DIST` directories.
- Removed `convertSystemTheme` and related helpers. `userIconThemeDirectory()`
  is `portable-data/icons` or `$XDG_CONFIG_HOME/swordfish/icons`. The
  selector lists visible Freedesktop themes only, named from `index.theme`.
  `portable-data/themes` is still scanned for icon themes as before.
- `migrateRetiredIconTheme` (start of `loadAppIcons`, so main, `swfw` and
  transfer windows) silently replaces retired/old-format/hidden selections:
  gnome-human/brave/dust → GNOME-Human/Brave/Dust; other converted names →
  same-named installed system theme; otherwise `defaultIconThemePath()`
  (GNOME-Human). Unknown missing paths keep the existing warning. Logged as
  `icon-theme-migrated` in `settings.log`.
- Fixed the older items: Key Bindings tab label "Swordfish W&rite Key
  Bindings"; rebranded man pages and renamed `swordfish-write.1` to `swfw.1`;
  `swordfishrc.in` defaults use `swordfish-open` instead of 101 hard-coded
  programs, with the `.mat` quote and dead duplicate keys fixed.

Validation: all regression runners pass, including theme-workflow (new
bundled-theme and migration checks), custom-actions and its UI test,
portable-profile with the `SWORDFISH_TEST_ROOT=1` root check, folder
expansion, file copy, preview, search, system integration, network
discovery, icon links, portable launcher and the native directory helper.
A staged `make install` and Xvfb smoke run confirmed silent migration from
`bundle:icons/gnome-theme`, the selector (elementary Xfce listed, `gnome`
hidden), switching to elementary Xfce, and the renamed tab with Alt+R.

Follow-up fixes:
- Disabled icons: FOX's `drawIconSunken` etches only pixels darker than the
  icon's median, so bright icons (elementary's `go-next`) vanished and dark
  schemes hid most disabled icons. The existing override in
  `src/moderncontrols.cpp` (which also read the red channel three times) was
  replaced: it renders the icon over black and white to recover its shape,
  converts it to grey, keeps three quarters of the contrast against the
  widget's background, and caches the result per icon and background.
- Black icon edges: `loadCustomActionIcon` created themed icons without
  `IMAGE_KEEP`, so FOX freed their pixels and every later `blend()` (toolbar
  loading, file-list rows, menus) did nothing; semi-transparent edges were
  drawn as raw black. Pixels are now kept and `xf_loadiconfile` re-renders
  after blending. Elementary icons therefore look lighter than before, as
  designed. The theme-workflow test checks the soft edges are blended.
- Verified by Xvfb screenshots of the toolbar, Edit menu and `swfw` in a light
  scheme with elementary Xfce and the default dark scheme with GNOME-Human, an
  independent screenshot review, and all regression suites.

Packaging guard (`93f3dca`): a hand-packaged `.deb` first failed the reinstall
regression because its payload still contained the empty `portable-data`
that `build-portable.sh` creates; postinst's `mv` then nested the user's
settings inside it. The release workflow already strips that folder.
`packaging/deb-portable/build-deb.sh` now refuses such payloads.

Test build (3 December 2026): `Swordfish-Portable-0.0.4+test.eba01d1-amd64.tar.gz`
built from `eba01d1` with the Debian 10 builder (glibc 2.28), 87 MB, SHA256
`af59bfc349848c3e066531f061202b8a3b749d36cada13e1e7abfe6cbefa4057`.
Command-link and portable-deb regressions pass. Delivered through a private
forwarded port; the user downloaded it and the server was stopped. Not a
release, no tag.

Open:
- User testing of this build, especially root mode and upgrading an existing
  install with its settings kept.
- Root-mode editing through `swordfish-open` must still be tested before
  `swfw` can be retired.
- `po/*.pot` still has the old "Xf&w Key Bindings" msgid until the next
  `update-po`; translations are deferred to the next release.
- Old icon sources (`sfm_icons_official_3sets.zip`, `icons/desktop_menu_primary`,
  `icons/panel_tray_*`) remain in the repo, unused by the build, at the user's
  request.
- Portable builds print linuxdeploy "Could not find copyright files" warnings
  for Swordfish's own binaries and the locally built LibRaw. Licences are
  installed separately, so they are harmless; the user has not yet decided
  whether to silence them.
- Local branch `copy-move-force-close` (`905653a`) is unfinished and unpushed.

### 3.157. December 3 bug report and file-chooser exit fix (6 December 2026, local work)

The user supplied the December 3 test report and `chooser-crash-logs.tar.gz`.
The logs contain launches without normal shutdown records, but no crash
backtrace; they also contain permission errors reading system MIME defaults
and probing Trash on inaccessible mounts. These errors do not establish the
cause of the chooser exit.

Confirmed chooser defect: adding `IconList::ID_REDUCE_SELECTION` in the
December 1 search rewrite shifted `FileList::ID_COL_NAME` and the other column
IDs by one. Older profiles persist the raw IDs in `SETTINGS/id_col_*`.
The chooser interpreted them as current IDs, lost a column, then its
destructor called `getHeaderSize(-1)` because the global visibility flag still
said that column existed. `IconList::getHeaderSize` deliberately exits on an
invalid index, taking the whole application down. A regression reproduces
the exit with `FileList::getHeaderSize: index out of range`. The user's logs
also show root mode (`pkexec`) aborting with `ColumnHeader::getItemSize: index
out of range`: the same stale IDs read by the main window, also fixed here.

Local fix (committed and pushed to `portable-layout`, no release or tag):
- `FileList::loadLegacyColumnLayout` interprets the saved order relative to
  the first column (always Name), preserves named visibility flags and valid
  order, fills missing visible columns, and normalizes the saved IDs.
  Migration and invalid entries are logged. Both the main window and file
  chooser use this shared reader instead of indexing arrays by unchecked
  saved IDs.
- The chooser saves widths only for headers that actually exist, rather
  than assuming global visibility flags match its current list.
- Clean native build in `/tmp`, focused chooser tests, full theme/dialog
  workflow and search-window regressions pass. Tests cover Cancel, OK, Enter
  and window close with pre-search IDs, Open With and Preferences executable
  browsing, and reordered/hidden columns whose widths remain intact.
- User verification on the affected machine and a new portable test build
  remain pending. No release or tag was made. Without the source fix the new
  chooser test aborts with the reported error; with it the suite passes.

The user's proposal to run all child windows in separate processes is a
separate architectural decision, not implemented by this fix. Normal chooser
Cancel/Accept stops its modal dialog; it does not intentionally close SFM.

### 3.158. Recovering in-process from invalid list columns (6 December 2026, local work)

Following the user's choice to harden the current in-process design before
discussing process isolation, `IconList` and `FileList` header accessors now
validate indices before calling FOX. Invalid header IDs/sizes are logged;
getters return a safe zero value and setters leave the list unchanged rather
than calling `exit(EXIT_FAILURE)` or reaching FOX's fatal `FXHeader` accessor.
The theme-workflow regression exercises negative and out-of-range indices on
both the base list and file-list APIs. A clean isolated build and the full
theme-workflow regression pass. The fix is committed and pushed on
`portable-layout`; no release or tag.

Remaining reported bugs (not yet reproduced or fixed in this stage):
- Remote-share Delete/Move to Trash can fail erratically. Requested behavior:
  on remote shares and removable USB devices, Move to Trash warns and offers
  Cancel or Permanent Delete; Delete permanently deletes rather than looking
  for a remote/device Trash.
- Drag/drop between two remote shares on the same server defaults to Move;
  it should default to Copy rather than treating the server as one partition.
- Trash does not display folder sizes.
- The icon-theme category dropdown only has All; it should also offer Built
  In, System and User.
- The six layout icons and other toolbar icons do not adapt to light themes;
  sidebar expansion indicators and indent lines do not adapt to light/dark
  themes.
- Mount/Unmount icons are not disabled/greyed without an applicable selection.
- Archive mounts remain visible to other file managers, writable and mounted
  after SFM closes; external unmount can write changes without SFM's `.orig`
  backup. This is a reported data-integrity risk, not a verified corruption
  diagnosis. Prior read-only/write-back safeguards must be checked against
  the user's observed behavior.

Proposed archive replacement (discussion, not implemented):
- Replace filesystem archive mounts with an SFM-only archive view backed by
  7-Zip or similar. Phase 1 is read-only: allow copying/dragging items out for
  extraction, but no moving out or insertion.
- Phase 2 allows editing a working view, but saves only to a new archive name.
  Offer Save As or Cancel/Discard when changing/closing tabs or exiting SFM;
  refuse overwrite and preserve the original archive.
- Preferences: View Archives as Folders; Allow Editing Archive Folders is
  enabled only when viewing is enabled.
- Archive rows retain their archive icon and support expansion/collapse,
  double-click into the same tab and Open in New Tab.
- Decisions still needed: display compressed or uncompressed archive size;
  sort archive rows with folders or with files. The implementation and
  process-isolation scope must be agreed before this redesign starts.

### 3.159. Bounded logs, remote Trash and cross-share drops (6 December 2026, local work)

Application category logs rotate before exceeding 2 MiB; startup timing
keeps its 128 KiB limit. Both retain one previous file. A log already over its
limit is retained as the first `.1` backup, not truncated. Inaccessible
system mount paths no longer generate expected permission-denied errors
during Trash discovery.

Move to Trash on recognized network shares and removable devices offers
Cancel (the default) or Permanently Delete. Mixed selections and mount points
are blocked; a change in the selected paths or their mount status while the
confirmation is open also cancels the operation. Local Trash and the direct
Delete preference are unchanged. Default drops between different GVFS shares
copy even when the shares are on the same server and report the same device.
Within one share the normal move default still applies.

An isolated native build and install passed, as did the file-copy,
folder-expansion and search-window regressions. Mount regressions use simulated
SMB and USB devices. Verify these operations on the affected machine before
closing the user's live report.
Icon-theme categorization and contrast, Mount/Unmount dimming, process
isolation and the proposed archive view remain separate work.

Follow-up: Trash folders now show background sizes. The Trash Size column
follows the Folder Sizes preference (none, item count, size, size plus count)
for Home and volume Trash without making Trash folders expandable. Auto Fit
re-measures when results arrive, so labels are not cut to the `...`
placeholder width. Covered by the folder-expansion regression; a 16-image
light/dark, 780/1100 px, four-mode screenshot matrix passed independent review.

### 3.160. Archive folders without mounts: agreed design (6 December 2026, decisions only)

Read-only archivemount is not enough: the mount remains visible to other
file managers. Archive folders will become a private, mount-free view inside
Swordfish. Phase 1 is implemented in section 3.161.

- Backend: libarchive (7-Zip is not required). The portable bundle ships its
  own current libarchive; Debian 10's 3.3.3 lacks RAR5. Coverage includes
  ZIP, 7z, tar variants, RAR/RAR5 (read), ISO9660, cpio, cab, `.deb`, `.rpm`.
  AppImage, Snap and Flatpak are not required.
- Extraction must be as fast as an external archiver. External-tool timings
  were exploratory only; benchmark the real Swordfish path before claiming it.
- Phase 1 is read-only: browse and copy/drag out; no move in or out.
- Size column: uncompressed size.
- Sorting: archive folders sort with folders.
- Nested archives (e.g. `data.tar.xz` inside a `.deb`): browsable as nested
  read-only folders, avoiding temporary files where possible.
- Legacy archivemount folders: detect the user's `fuse.archivemount` mounts at
  startup and show a notice; provide a Close Archive Mount command that uses
  the existing safe unmount and integrity check. Never unmount automatically.
  This migration code is temporary and will be removed in a later release.
- Safety requirements: exact entry identity (newline and duplicate names), no
  path traversal or escaping symlinks, no implicit overwrite, explicit handling
  of encrypted/unsupported entries, batched selected extraction.

### 3.161. Archive folders phase 1: read-only, libarchive, no mounts (6 December 2026, local work)

Implements the design in 3.160. The Trash folder-size fix (`8bdc9d1`) was
committed first and is pushed with this work; nothing is published.

- `src/ArchiveDirectory.{h,cpp}` indexes an archive with libarchive (>= 3.4,
  checked by `configure.ac`) and serves listings to `FileList`/`DirList`
  under virtual paths `ARCHIVE/inner/path`. Nested archives (a `.deb`'s
  `data.tar.xz`) are browsed as nested folders. Indexes are cached and evicted;
  uncompressed sizes are remembered for the session (`knownSize`).
- Names are sanitised like bsdtar: `..` entries are dropped, leading slashes
  stripped. Symlinks are listed as links; escaping links are never followed.
- Extraction streams into a hidden staging folder inside the destination
  (`O_EXCL|O_NOFOLLOW`, umask applied, set-id bits dropped, symlinks last),
  then moves items into place with `renameat2(RENAME_NOREPLACE)`. Existing
  names are never overwritten: the user renames or skips. Cancel and failure
  remove the staging folder. Encrypted entries report an error.
- Plain text and mtree text are not treated as archives (libarchive would
  accept them).
- Inside an archive, Cut, Paste, Rename, Trash, Delete, Move and Link are
  disabled; Copy, drag-copy and Open in New Tab work. Opening a file uses a
  read-only (0444) temporary copy. Edit, Edit With, Run, Scripts, Compare,
  Packages Query and the drop menu's Extract Here / Create Archive Here are
  dimmed. Custom Actions treat an archive pane as non-local (no actions match,
  and an archive opposite pane is not passed), so virtual paths never reach
  commands. Folders inside an opened archive show their total size
  (`ArchiveDirectory::folderTotals`). After the "Archive folder loading
  failed" error, the pane returns to the folder holding the archive
  (`FileList` posts a chore and forwards `SEL_CHORE` with its message ID, so
  `swfw`, which links `FileList` without `FilePanel`, still builds).
  Breadcrumbs inside an archive ignored clicks: `PathLinker::onUpdPath`
  treated folders inside an archive as missing, so every GUI update rebuilt
  the buttons and cancelled any press. It now accepts paths handled by
  `ArchiveDirectory`.
- Preferences > General > View archives as folders (default on). Turning it
  off returns archive tabs to their real folder.
- Legacy archivemount mounts are reported once at startup (logged as
  `legacy-archive-mounts`) and keep the Close Archive Mount command. The old
  Open Archive as Folder command and archivemount prompts were removed.
- Related fixes found during smoke tests: disabled `FXMenuCascade` entries were
  drawn embossed; `moderncontrols.cpp` mixed colour channels (`FXREDVAL`),
  which changes the scrollbar grip shade in autumn-leaves, desert-canyon and
  red-green-accessible-light; stand-alone popup menus (drop menu) now get
  `themeImproveMenuContrast` through `xf_windowcolors`; the progress window no
  longer covers questions.
- Launch error logs (`/tmp/swordfish-launch-*`) leaked when Swordfish was
  killed or crashed before the child was reaped. The file is now unlinked
  right after `mkstemp` and kept as a close-on-exec fd that is read with
  `pread` and closed on exit. `MessageBox` label text now
  escapes `&`, which FOX treated as a hotkey marker (`>&2` showed as `>2`).
  New `tests/run-launch-error-regression.sh` covers both; it failed before the
  fix. The archive regression now creates its fixtures under the runner's
  `TMPDIR`, so a failed assertion no longer leaves folders in `/tmp`.
- The app and GUI test runners that link libarchive add `-pthread`
  (`ARCHIVE_LIBS`); linking failed without it.
- Benchmark (1.1 GB, 9,746 files): tar.gz 5.3 s (plus about 4 s indexing on
  first open) against bsdtar 5.2-7.0 s and GNU tar 7.2-7.9 s; zip 6.5 s
  against bsdtar 6.6-7.5 s and unzip 10.0 s. Extraction is as fast as external
  archivers.
- Tests: `tests/run-archive-folder-regression.sh` (traversal, links, umask,
  set-id, no-overwrite, rename, text rejection, 7z, nested `.deb`, encrypted
  zip, preference off). `tests/search-window-regression.cpp` was updated for
  the removed archivemount commands; `tests/custom-actions-ui-regression.cpp`
  checks that Custom Actions never receive archive paths, that archive
  breadcrumbs keep their forward crumbs, and that an unreadable archive
  returns the pane to its folder (all fail without the fixes). Seven GUI test runners now link gio-2.0 and libarchive. All
  regressions pass.
- Portable: the container builds libarchive 3.8.11 (sha256-pinned) without
  writer tools, ACLs, xattrs, libxml2 or crypto libraries. Debian 10's zstd 1.3.8
  is too old for libarchive 3.8, so zstd 1.6.0 (sha256-pinned) is built static
  and linked into libarchive, keeping `.tar.zst` and zstd `.deb` support.

### 3.162. Transfer lock cleanup and archive command-line startup (6 December 2026)

- Transfer lock files are now removed after use only when the lock can safely
  be upgraded to exclusive and the filename still references the locked
  inode. Acquisition verifies that same inode relationship after locking and
  retries if another transfer removed/replaced the file, avoiding the
  `flock`/unlink race. Cleanup failures are logged. Existing accumulated lock
  files were left untouched.
- Passing an archive path such as `swordfish file.zip` now opens it as a folder
  when View archives as folders is enabled; with the preference disabled it
  continues to open through the associated application.
- `tests/run-file-copy-regression.sh` checks that the lock files for a completed
  copy are removed.

### 3.163. Password-protected archive handling (6 December 2026)

- Encrypted ZIP contents now prompt for a password when copied or opened.
  Passwords remain in process memory only; incorrect passwords can be retried,
  and failed attempts do not place partial files. Encrypted 7z/RAR archives
  offer to open with the configured external archiver.
- The portable libarchive build now enables Nettle so AES-encrypted ZIP files
  are supported, in addition to classic ZipCrypto. Portable archive behavior is
  documented in `portable/README.md`.
- The archive-folder regression checks successful password retry and confirms
  that a failed attempt leaves no partial output.

### 3.164. On-demand self-extracting archive access (6 December 2026)

- Unknown-extension files now have **Open as Archive** and
  **Extract as Archive...** context actions. Both use libarchive directly, so a
  self-extractor's stub is never run; ordinary Run and default-app actions are
  unchanged.
- Direct extraction uses the archive folder's safe staging and no-overwrite
  behavior. The archive-folder regression covers listing and extracting a
  self-extracting ZIP fixture.

Open questions and observations for the user:

- The default 100 px Size column truncates long sizes; list rows stop short of
  the right edge and add a horizontal scrollbar; at 780 px the sidebar
  free-space text loses its unit; the status bar counts `..` as a folder.
- `.tar.xz` is labelled "XZip Archive" by the existing file associations.
- Real-machine verification of the remote Trash work (3.159) is still pending.
- Previously accumulated files in `/tmp/swordfish-transfer-<uid>` remain and
  can be removed separately if desired.
- An unreadable archive still shows a folder expander until it is opened
  (its contents are only read on demand).

### 3.165. Archive-folder resource limits (6 December 2026)

- Limit archive files to 2 GiB, individual members to 1 GiB, declared expanded
  contents to 8 GiB, and header/index entry counts to 100,000.
- Check destination space before extraction, including multiple output copies
  of a hard-linked member, and preserve the user's requested 512 MiB reserve.
- Recheck available space and actual output sizes during writing. Safety
  failures discard staging rather than publishing a partial extraction.
- Oversized files explain that an external archiver is required; insufficient
  space and excessive entry counts have distinct messages.
- **Edit a Copy...** lets users save an archive member to a regular file before
  launching the configured editor. The first ordinary open warns that it uses
  a temporary copy and that edits are not saved to the archive.
- The user selected option C for split archives: offer an external archiver
  for numbered, modern/old RAR and spanned ZIP volumes. Native folder indexing
  refuses recognized sets rather than displaying incomplete contents.
- Missing entry volumes are reported. Ordinary file operations continue to
  affect only the selected physical volume. A `.rNN`/`.zNN` file without its
  `.rar`/`.zip` entry volume is treated as an ordinary file, not a split set.
- A clean native build and archive-folder regressions passed, including exact
  size/count boundaries, underestimated actual output, free-space checks
  before/during writing, and multipart handoff errors.
- Xvfb verified an actual external-launch callback and cancellation, with
  normal/narrow dialog screenshots checked against dark/light application
  settings. No portable bundle, commit or publication was made in this step.

### 3.166. Standalone compressed files and archive drag-and-drop

- Standalone compressed files appear as folders containing one file named
  without the compression suffix. Compressed tar archives still show their
  contents. Regression tests cover empty streams, invalid input, and truncated
  archives that must not publish incomplete files.
- Archive-member drags are copy-only and use a Swordfish-specific drag type.
  To drop a member into another application, extract it to a real file first.
  Drops into a fresh Swordfish window can copy members without opening the
  archive in that window first.

### 3.167. Missing bookmark and saved-tab recovery

- Bookmarks to unavailable filesystem or archive folders remain in place and
  are dimmed. The Bookmarks menu exposes the missing path in its tooltip;
  clicking an unavailable sidebar bookmark explains the missing path and
  offers to remove it. The sidebar context menu also continues to offer
  removal.
- Saved tabs whose folders or archives disappeared while Swordfish was closed
  are retained as dimmed tabs. Their tooltip says **Path not found**; selecting
  one offers **Remove Tab** or **Cancel** without navigating away. Startup
  selects the nearest available saved tab, or adds the pane's current folder if
  all saved tabs are unavailable. Renames and archive moves are not inferred.
- Archive-folder bookmarks and tabs use virtual archive path availability,
  including detection of an archive file moved or removed while Swordfish was
  closed. A clean native build and archive-folder regression suite passed,
  including checks for existing archive paths, missing members and a moved
  outer archive. GUI screenshot review remains outstanding.

#### Test build handoff (6 December 2026)

- Built `Swordfish-Portable-0.0.4+test.20261206-2031-amd64.tar.gz` from
  `42863a2b` on `portable-layout`, targeting Debian 10/glibc 2.28. Only the
  portable tarball was built; no release was published.
- SHA-256: `979a873d00c4e1bdb04433d5926cac96eb9d99c578931ef4e709ad9fa4299777`.
  Archive integrity passed and the extracted launcher reported `0.0.4-beta2`.
- The user confirmed the download. Private Codespaces port 8765 was closed.
  The server copy, temporary build files, and this build's Docker image and
  cache were removed. User-supplied diagnostic archives and screenshots were
  retained.
- Next validation: check the missing-tab and missing-bookmark dialogs in the
  downloaded build at default and narrow sizes, with long paths, in light
  and dark themes.

#### To discuss next session: low-priority archive-folder items

- Legacy filename encodings in older archives.
- Filename search inside archives.
- Showing compressed and uncompressed sizes in Properties.
- Indexing performance on slow or remote storage.

These are deferred for discussion, not approved for implementation.

### 3.168. Desktop bookmark recovery feedback (7 December 2026, local fix)

- The user confirmed that missing saved tabs are dimmed and show the
  **Path not found** / **Remove Tab** / **Cancel** prompt. The neighbouring
  valid tab remains active; its contents are not assigned to the missing tab.
- The grey, non-clickable bookmark-menu entry and the visible sidebar bookmark
  did not match: the sidebar entry was neither dimmed nor offering removal.
  The earlier regression called the hidden bookmark-list handler, not the
  visible sidebar handler, so it missed this defect.
- Missing sidebar bookmarks now use the existing muted-but-clickable rendering
  and a missing-path tooltip. Sidebar synchronization tracks availability
  changes so a restored or removed folder updates its bookmark's appearance.
  Activating a missing bookmark routes through the existing removal prompt;
  Cancel and Remove leave the active file panel unchanged.
- The Bookmarks menu now matches: unavailable entries remain enabled but are
  dimmed, show the missing path in their tooltip/help text, and offer the same
  Remove Bookmark / Cancel prompt. Their normal theme color returns when the
  folder becomes available again.
- Regression coverage now uses the visible sidebar activation handler and
  checks both menu and sidebar dimming, folder reappearance, Cancel, and
  bookmark removal. The clean native build and full search-window regression
  passed. Desktop visual confirmation of the corrected menu and sidebar
  remains pending.
  This is local source work, not a replacement test build or publication.

### 3.169. Desktop feedback triage (7 December 2026, discussion backlog)

Feedback concerns the downloaded `20261206-2031` test build. The user chose
**group and document only; discuss the proposed order** for this short session.
No fixes, builds, commits, pushes, or publication are authorized by that choice.
The reports below are not yet reproduced or diagnosed unless explicitly noted.

#### 1. First implementation batch: responsiveness and basic correctness

1. **Slow startup and restart.** Diagnostic archive:
   `build/startup-delay-log.tar.gz`. The sampled startup records reach
   `ready-for-input` after approximately 4.3-7.6 seconds. Icon loading accounts
   for approximately 1.7-4.6 seconds; custom-action construction accounts for
   approximately 0.85 seconds. Investigate these stages first and measure cold
   and repeated starts before selecting a fix. The user's proposal is to cache
   the current icon theme and custom actions, updating the caches on changes;
   this is a candidate, not an established root cause or approved design.
   Slow/remote archive indexing remains an investigation item in this group.
2. **Tab close buttons.** Tabs opened from sidebar Places, Bookmarks, and
   Devices, including remote shares, do not close using their X button.
   Context-menu and File-menu closure still work. Reproduce all opening paths
   together and fix the shared event/state problem if one is found.
3. **Remote destination refresh.** Copying between remote shares on the same
   server does not refresh the destination tab. Preserve the correct active
   or inactive tab and reuse the existing transfer refresh mechanism.

#### 2. Second implementation batch: archive operations and safety

Done in section 3.172.

1. **Extraction conflicts.** Dragging members out of an archive into a folder
   with matching items does not offer Replace, Rename, Skip, and the existing
   related conflict choices. Reuse Swordfish's working transfer/conflict flow,
   rather than introduce another conflict implementation.
2. **Add to Archive progress.** The operation reportedly has no progress
   dialog and does not self-close. The user refers to a screenshot; no new
   screenshot was attached to this feedback. Confirm which window remains
   open and reuse the existing archive/transfer progress lifecycle.
3. **Archive-folder limits.** The user requests removal of archive item-count
   and size limits, while retaining a target free-space check against unpacked
   size with a safety buffer for underreported sizes. Establish which listing,
   extraction, nested-archive, and temporary-cache limits this affects before
   changing them. The buffer policy and handling of unknown/incorrect sizes
   need discussion; a metadata estimate alone cannot guarantee sufficient
   space. Preserve explicit out-of-space reporting and safe cleanup.
4. **Properties sizes, only if small.** Show both stored archive size and
   unpacked content size when readily available. Properties currently has no
   archive-specific size display; `ArchiveDirectory::knownSize()` exposes a
   cached unpacked total. Establish root-archive versus member/folder semantics
   and display unknown values honestly. Do not add blocking archive scans or
   invent per-member compressed sizes. Defer if it is not a small change.
5. **Archive-folder preference information.** Explain supported types,
   limitations, ordering/display, and interaction; unsupported formats remain
   files. Discuss a separate preferences tab and per-format checkboxes rather
   than assuming either design is approved.

#### 3. Third implementation batch: appearance and existing controls (done, §3.173)

- **Theme adaptation:** all toolbar icons, including the six layout icons,
  must remain visible in light and dark themes. Column sort arrows are
  reportedly always black. Tree/Places expansion icons and indentation lines
  also fail to adapt. Check these together, without assuming every icon should
  be recolored identically.
- **Mount/unmount action state:** icons are not dimmed without an appropriate
  selection; this is a repeated unresolved report.
- **Icon-theme source filter:** the reported dropdown offers only All; the
  requested choices are All, Built-in, System, and User. This is a source
  filter, distinct from icon-name categories in Choose an Icon.
- **Undo/Redo toolbar buttons:** place both immediately to the left of Copy.
  Connect them to the existing actions and enabled-state handling.
- **Equal-size panes:** add a View-menu action and a button with the layout
  controls. Enable it only in two-pane and tree-plus-two-pane layouts.

#### 4. Separate packaging discussion: Debian/MX source builds

- MX maintainers report that `debuild` cannot build the source because there
  is no `debian/` packaging directory. They suggest adapting XFE's Debian
  packaging. Add a normal source-build workflow only after examining the
  relevant XFE packaging and Swordfish's dependencies/install metadata.
- The user wants to retain the portable payload and requests a fixed
  `~/applications/swordfish` installation without a location prompt, to allow
  automatic updates.
- Standard Debian source packaging is feasible, but a `debian/` directory
  alone does not establish MX acceptance. Bundled libraries and build-time
  downloads must be reviewed against the target repository's requirements.
  A normal system package should not install into a guessed user's home.
  Discuss either a conventional native package or a system-managed portable
  payload with a separate per-user deployment/update mechanism.
- Clarify ownership, multiple users, handling existing portable settings,
  removal, and package-versus-application update authority before implementing
  the home-directory deployment. Do not silently enable system-wide automatic
  APT updates.

#### Ignored by user request

- Legacy filename encodings in archives.
- Filename search inside archives through the Ctrl+F search module.

These replace the pending discussion status of those two items in section
3.167. The other issues remain recorded for subsequent focused work, not
implemented or verified by this triage session.

### 3.170. Startup, tab close and remote-copy refresh (7 December 2026)

- Startup repeatedly read Freedesktop icon metadata and rechecked theme
  directories for each icon and fallback name. Application icon loading now
  shares an in-memory theme lookup for that bulk load only. It still reads
  installed icons in place and does not persist converted theme files.
  Across three paired native Xvfb launches with GNOME Human, median icon load
  fell from 751 ms to 238 ms and time to input readiness from 1.17 s to 0.60 s.
  Custom Actions took about 1.5 ms in the isolated profile; the delay reported
  with the user's portable profile remains to be measured there. No portable
  launcher changes or new disk cache were made.
- The tab strip no longer changes the X button's pressed state when applying
  active-tab styling. A shaded tab could otherwise reset a mouse press before
  release, preventing the close command from running. The same X11 pointer
  click left the tab open on the baseline and closed it on the fixed build.
- Copy and move completion re-enumerate watched GVFS destination folders (and
  source folders for moves), not unrelated remote tabs. If a listing is
  already running, it queues one follow-up to pick up changes the first
  listing may have missed. The simulated GVFS regression checks that this
  follow-up shows the copied file without losing the existing selection.
- This batch is local source work. Real SMB and startup with the user's
  portable profile still need confirmation. The archive, appearance and
  Debian/MX backlog items in section 3.169 are unchanged.

### 3.171. Startup speed second batch (7 December 2026)

The user's startup log showed about 4.3 s to input: icons 1.71 s, Custom
Actions 0.86 s, tabs 0.48 s, Places 0.30 s. The user approved all five
proposals below. Option 2 for icons supersedes the "no persistent converted
cache" rule in sections 3.154 and 3.170 and the regression checks noted there.

- Theme SVG icons use the existing rendered-PNG cache
  (`$XDG_CACHE_HOME/swordfish/action-icons`, keyed by path, mtime, size and
  pixel side; the portable bundle keeps it under its own `cache/`). Only the
  sizes actually used are stored; themes are still read in place.
- The Custom Actions folder fingerprint no longer reads files over 64 KiB. For
  them it uses size, mtime, ctime and inode, so in-place and rename-based
  rewrites are still detected. It was hashing bundled extension binaries
  twice at startup and every 1.5 s.
- Restored tabs are lazy: only each pane's active tab is listed at startup,
  others load when first opened. Tab switches no longer reapply an unchanged
  view mode, which rescanned the folder a second time.
- The Places device list (`lsblk`, GVFS) is scanned in an idle chore after
  the window is created. The automounter check (`udisksctl status`, up to
  10 s) runs after the app is ready for input.
- Isolated Xvfb profile, GNOME Human, 11 tabs, `/usr/bin` visible, warm icon
  cache: icons 303 → 112 ms, tabs 1.36 s → 0.43 s, ready for input
  1.91 s → 0.78 s. The first launch after a theme change renders the icons
  once. Confirmation with the user's portable profile is still needed.
- Passing: Custom Actions (new large-file fingerprint test) and its UI
  regression, folder expansion, search window (includes startup tab restore),
  theme workflow, and portable profile (now asserts the PNG cache is created
  and the theme folder stays untouched). Committed and pushed as `c0270c84`
  and `b01a040d` (the latter restores the accidentally committed generated
  `src/Makefile.in`).

### 3.172. Archive batch (7 December 2026)

- **Conflicts reuse the normal copy question.** Extraction still stages into
  `.swordfish-extract-*` and publishes with `RENAME_NOREPLACE`. Items whose
  names already exist are no longer skipped: after the run, `moveConflicts`
  moves each into the target with `File::fmove`, so the usual OverwriteBox
  (Cancel, Skip, Rename, Replace/Merge, apply to all) decides.
  `File::setSourceDisplay` makes the box show the archive path instead of the
  staging folder. The up-front "already exist" questions were removed.
- **Add to Archive progress.** `ExtractProgress` also creates archives: item
  count progress (`7z a -bb1` prints items), self-closing on success, Cancel
  removes a new archive. `File::archive` uses it instead of `CommandWindow`.
- **Overwrite really replaces.** With the user's approval, an overwritten
  archive is built under `.swordfish-new-<pid>-<n>-<name>` (same suffix, so
  the format is unchanged) and renamed over the old one only on success. zip,
  7z and rar previously added into the old archive. Note: `File` has its own
  `rename` member, so the system call must be `::rename`.
- **No limits.** The archive, member, total and entry-count limits are gone.
  Before extracting, the target needs unpacked size + 10% while keeping the
  512 MiB reserve; every written block is rechecked, so understated sizes
  still can't fill the drive.
- **Properties** shows "Unpacked: X" under Size for an archive opened in this
  session, otherwise "shown after the archive is opened". No blocking scans.
- **Preferences > File Operations > Archives** (approved design): the "View
  archives as folders" switch moved here from General, eight format-group
  checkboxes (`OPTIONS/archive_folder_formats` bit mask, default all; greyed
  when the switch is off) and an explanation of display, sorting, use, limits
  and unticked formats. `isArchiveName` uses the first (longest) matching
  suffix, so `.tar.gz` follows the Tar group, not single compressed files.
  Panels inside an archive whose format is turned off return to its folder.
- `tests/run-archive-folder-regression.sh` passes, with new cases for former
  limits, conflict Cancel/Merge+Skip/Replace/Rename, format groups, and
  overwrite success/failure. The Archives page was checked on Xvfb (dark
  theme, switch on and off). CHANGELOG, `portable/README.md` and manual
  section 20 updated. Not yet committed or built for testing.

### 3.173. Appearance batch (7 December 2026)

- **Icons follow live theme changes.** Global icons are blended once against
  the base/back colour at load. `icons.cpp` now records, only while
  `loadAppIcons` runs, each icon's unblended pixels (or a painter for the
  generated layout/device symbols, whose ink depends on the background);
  `xf_reblendicons` re-blends them from `XFileExplorer::applyTheme`.
  `xf_loadiconfile` registers through `xf_rememberblend`. Icons made outside
  `loadAppIcons` (custom-toolbar copies, device symbol cache) are not recorded.
- **Sort arrow.** FOX draws it in the header hilite/shadow colours, which are
  also the FRAME_THICK bevels, so `ColumnHeader::onPaint` repaints the triangle
  in the text colour with FOX's own geometry (skipped while dragging).
- **Tree lines** fall back to a field/foreground blend when the border colour
  has under 2.5:1 contrast with the field.
- **Mount/Unmount** update handlers were already correct; `disabledIcon()` kept
  75% contrast, so single-colour symbols looked enabled. Unsaturated icons now
  keep 50%.
- **Icon-theme filter** had all four items, but FXListBox shows one row unless
  `setNumVisible` is set. Fixed with 4.
- **Undo/Redo buttons** left of Copy use `ID_FILE_UNDO/REDO`;
  `onUpdUndoRedoFileOperation` mirrors the menu command state to the button.
- **Equal Size Panels** (`ID_EQUAL_PANELS`, View menu and Panel Toolbar,
  `LAYOUT_EQUAL` icon) sets the left panel to half of both file panels' size;
  the size percentages update from the widths as usual. Enabled only when the
  right panel is shown. No default key binding.
- Theme workflow regression passes, with new re-blend checks. Light/dark
  screenshots checked on Xvfb. Committed as `9d5890b8`.

### 3.174. Debian source packaging for MX Linux (7 December 2026)

- **Why.** MX maintainers build from a standard `debian/` source package with
  `debuild`; the old `packaging/deb-portable` wrapper (copies the portable
  bundle into the user's home) cannot be built that way and breaks Debian
  policy. Agreed compromise ("option 1"): ship both formats. The portable
  `.tar.gz` stays fully self-contained and unchanged; the MX package is a
  normal system install that apt updates.
- **MX package layout.** Programs in `/usr/bin`, the command-link helper in
  `/usr/libexec`, read-only assets in `/usr/share/swordfish`. Per-user data
  uses XDG folders: settings `~/.config/swordfish` (FOX key `xfe`, so the
  file is `xferc`), colour themes `~/.local/share/swordfish/themes/colors`,
  custom actions `~/.local/share/swordfish/custom-actions`, logs
  `~/.local/state/swordfish/logs`, previews `~/.cache/swordfish/previews`.
  Same code as the portable build; portable mode is only switched on by
  `AppRun`'s environment.
- **`debian/`.** Source `swordfish-fm`, debhelper 13, `3.0 (quilt)`,
  `--enable-minimalflags` so Debian's hardening flags apply. One binary
  package, `swordfish-fm`, holds programs and data; a separate
  `swordfish-fm-data` was tried but merged back at the user's request for
  simplicity (lintian `arch-dep-package-has-big-usr-share` overridden).
  Depends add `ffmpegthumbnailer` (configure requires it), `procps` and
  `psmisc` (`pgrep`/`killall` for the automounter at startup). DEP-5
  `copyright` lists the Expat `libsn/` and `automount/xfe-automount.cpp`, the
  GPL icon themes and the CC0 textures. Lintian overrides cover the in-app
  manual, theme licence files kept inside their theme folders, the internal
  libexec helper, and MX's lack of ITP bugs. No `debian/watch`: release tags
  are not consistent yet.
- **Upstream `make dist` fixes found by the source build.** Missing
  `ArchiveDirectory.h`, `ExtractProgress.h`, `ProfileBackup.h`,
  `swordfish-open`, `README.md`, `CHANGELOG.md`; `tar-pax` instead of v7 tar
  (long icon paths were silently dropped); `am__tar` overridden in
  `Makefile.am` without `-h` so the 14,000 icon-theme alias symlinks stay
  symlinks instead of hardlinked copies. LibRaw 0.20 (bookworm) fallback in
  `PreviewWorker.cpp`. New man pages for `swordfish-open`,
  `swordfish-network`, `swordfish-preview` and `swf-automount`;
  `po/Makevars` gets the issues URL as `MSGID_BUGS_ADDRESS`; "refered"
  spelling fixed in `FilePanel.cpp` and every `.po`.
- **Verified.** `dpkg-buildpackage` in a clean bookworm container from the
  `make dist` tarball; lintian clean except the watch-file note; packages
  install in a fresh bookworm container and the app runs under Xvfb.
  Test set `20261207-1844`: portable `.tar.gz`, the `.deb` and the source
  package (`.dsc`, `.orig.tar.gz`, `.debian.tar.xz`). The portable bundle was
  built before the spelling fix.
- Committed as `48e1de6b` and `eddbcc0e` (single package); not published.
  Test set downloaded by the user. `packaging/deb-portable` kept as is.

### 3.175. Startup, mount actions, inline rename and icon sizes (8 December 2026)

- The user's `build/startup.log` entries at 11:43:06 show two launcher starts
  stalled in `tabs-restored` for 25.7 s and 40.9 s. Icon loading took 148 ms
  and 192 ms, respectively; Custom Actions took 0.96 s and 1.09 s. Restored
  GVFS tabs now defer synchronous path-availability probes during restore. The
  focused tab-restore regression passes. Later process-origin starts in the
  same log still spend 1.98-3.18 s loading icons and about 0.94 s building
  Custom Actions; this separate restart cost remains unresolved.
- Mount/Unmount target selection now follows an explicitly selected device row
  when focus moves to a file pane, while no-selection and protected-root cases
  remain disabled. Inline rename now offers Cut, Copy, Paste, Cancel and Rename
  on right-click; Ctrl+wheel again adjusts file-pane zoom.
- Appearance preferences now set Main Toolbars, File Panels, and Tree/Places
  independently to 16, 24 or 32 px. Custom Toolbar sizing remains separate.
  File-pane zoom is relative to its selected baseline and Reset returns to that
  baseline. New profiles use 24 px; legacy profiles retain their prior visual
  size through a 32 px baseline. File-pane and Tree/Places context menus expose
  the same size choices and update their checked states.
- Passing: full search-window regression (exit 0), focused icon-size and
  context-menu checks, Main Toolbar UI regression, Theme Workflow (29 checks),
  and folder/device regression (66 checks). Native `swordfish` target reports
  no warnings/errors. A combined folder/device and toolbar wrapper exceeded its
  time limit; both suites passed when run separately.
- Startup timing with the user's portable profile still needs confirmation.
  The process-origin icon delay is open, as is a true empty-profile UI test of
  the 24 px startup defaults; the current portable first-launch test pre-seeds
  settings to bypass the welcome flow.
- Feature changes were committed and pushed to `origin/portable-layout` as
  `b95a1e2a652bf5595744d0dab6cbdf9310e31e95`. The amd64 portable test bundle
  built successfully from that commit as
  `build/Swordfish-Portable-test.20261208-b95a1e2a-amd64.tar.gz` (88,297,441
  bytes; SHA-256
  `f50a9cae58868c848c72e7f5ebbb1537fb12ac19d74cae0259691328ce38a56d`). The
  archive and checksum are staged in `build/download/` and were served on
  private Codespaces port 8765. The build artifacts and forwarded port are
  workspace-local and are not part of the repository commit. No tag or release
  was created.

### 3.176. Normalize preference-sized icon footprints (8 December 2026)

- The user's screenshots showed inconsistent visual footprints at the selected
  icon sizes. Source assets such as the default folder icon are 18x16 while
  action icons are 16x16; scaling both by `size / 16` made a 24 px folder icon
  27x24 and left it 18 px wide at the 16 px setting. The shared toolbar/tree
  icon scaler now fits each asset's longest side to the selected 16/24/32 px
  value and preserves its aspect ratio. File-list icons already use this
  longest-side rule.
- Regression coverage checks square and non-square sources at all three sizes,
  tree footprints, and Preferences/menu behavior. The full search-window suite
  passes 66 checks; toolbar UI passes; Theme Workflow passes 29 checks; focused
  tab restore passes without fake-helper warnings. The native app target builds
  cleanly. The Search Actions test now manually pumps the CommandWindow output
  chore, matching the neighboring Custom Actions regression and avoiding an
  intermittent placeholder-only assertion.
- This follow-up is local work on `portable-layout` after `b95a1e2a`/`28773a3f`.
  The correction is committed and pushed as `7d00bec3b86c3309ec8583b565af7e1c82171e81`.
  Its amd64 portable test bundle is
  `build/Swordfish-Portable-test.20261208-7d00bec3-amd64.tar.gz` (88,296,903
  bytes; SHA-256
  `53df77038d73e288a60d1574ec7c4d1a9ab3ef2ef316cda9c8567d7e37538397`). The
  archive and checksum are served from `build/download/icon-fix-7d00bec3/` on
  private Codespaces port 8765. No new tag or release was created.

### 3.177. File-panel Details icons follow the shared baseline (8 December 2026, local work)

- The user's screenshot showed that the File Panels preference affected Icons
  view but left Details icons at the compact 16 px baseline. Details now uses an
  internal baseline coupled to the same File Panels preference; it is not a
  second user-facing setting. A new profile defaults both views to 24 px, and
  relative zoom applies to both. Legacy profiles derive their initial Details
  baseline from the saved mini-icon size and zoom step.
- The focused icon-size regression checks the 24 px default, the shared 16/24/32
  setting in both panes and view modes, Preferences and context-menu updates,
  and relative zoom. With
  `SWORDFISH_TEST_ICON_SIZE_SCREENSHOTS=/tmp/swordfish-file-icons`, it captures
  six UI screenshots; inspected captures show the expected 16/24/32 px growth
  in both Details and Icons views. Copies are in
  `build/icon-size-validation-7d00bec3/`. The focused test passes.
- The Details-baseline and screenshot-test changes were committed and pushed as
  `bbe9bbf47bb24b91ccabbec4907d7a3f54b3e02e`. The updated amd64 portable test
  bundle is `build/Swordfish-Portable-test.20261208-bbe9bbf-amd64.tar.gz`
  (88,290,921 bytes; SHA-256
  `e1c1471670a44e6d11452b4d0c1759b75f0fb45297516b9529eb24e11a0e2e77`). It is
  served with its checksum from `build/download/details-24-bbe9bbf/` on private
  Codespaces port 8765. No tag or release was created.
- Renamed the Appearance tab from **Toolbar** to **Icon Sizes** and updated the
  manual, portable notes, design map and changelog navigation paths; the Custom
  Tool Bar group remains a separate setting within that tab.

### 3.178. Portable data permissions and self-update ownership review (8 December 2026)

- The generated portable AppDir had `portable-data` directories at mode 0777:
  both the clean bundle builder and `AppRun` used plain `mkdir -p` under the
  inherited umask. They now create managed data directories with mode 0700;
  `AppRun` also tightens existing managed directories to 0700 without changing
  files or chmodding through symlinked data paths. `tests/portable-launcher-regression.py`
  forces umask 000 and verifies new and legacy directories are private, existing
  content survives, and external symlink targets keep their modes. Ten launcher
  tests pass.
- Current ownership: the ZIP/AppDir is built as the invoking user. The portable
  wrapper `.deb` keeps its payload and integration files dpkg-owned, then its
  `postinst` extracts a user-owned copy; `/opt` as a parent is still root-owned.
  The current `postrm` deletes that copy and its portable data. The already-built
  `bbe9bbf` artifact still has mode 0777; no replacement bundle was built while
  waiting for the user's remaining feedback.
- A safe independent self-update design needs a user-owned, writable app copy,
  signed update metadata, staging/rollback, and a separate portable-data
  directory. The current wrapper must stop overwriting the app copy on apt
  upgrade and must not remove it/data on package removal. Full proposal and
  limitations were provided in the conversation; no updater or packaging
  redesign is implemented here.
- The permission fix was committed and pushed as `b501a8f5`; no replacement
  bundle has been built yet, in keeping with the user's request to wait for the
  remaining feedback before building.

### 3.179. Main toolbar icon-size reflow (8 December 2026)

- The user reports that increasing then reducing the Main Toolbars icon size
  leaves gaps between controls instead of returning them to adjacent positions.
  `XFileExplorer::setMainToolbarIconSize` now recalculates and lays out the top
  dock and main window after applying the three toolbar sizes.
- The Main Toolbar UI regression now changes 32, 16, 24, 16 and the saved size
  through Preferences, accepting each change and checking control adjacency.
  The built-in toolbar context menu remains docking-only; sizing stays in
  Preferences > Appearance > Icon Sizes.
- Source-level diagnostics, the focused Main Toolbar UI regression, and native
  build passed. The fix is committed and pushed as `d9f22cdf0a188e629d9d1791a165e90236001ab7`.
  Its test archive and checksum were served privately; the user downloaded it
  and the temporary port was closed.

### 3.180. Stable 0.0.4 release (8 December 2026)

- The user requested publishing 0.0.4 as the latest stable release. `configure.ac`
  and `debian/changelog` are set to 0.0.4; README, portable instructions,
  release notes, and `CHANGELOG.md` now describe the release. The release
  workflow validates `swordfish-0.0.4`, builds ZIP/tar.gz/portable `.deb`
  packages for amd64, i386, armhf and arm64, a source archive, and SHA-256 sums.
- Local checks so far: autoreconf/configure/native `make -j2` passed;
  `./src/swordfish --version` prints 0.0.4; portable launcher regression passes
  10 tests; focused Main Toolbar regression passes 6 checks; release-note
  extraction matches the workflow. A root system `.deb` was not built locally.
- Release metadata was committed as `1af7fc12`, tagged `swordfish-0.0.4` and
  pushed. GitHub Actions run 48142457792 succeeded for all four architectures
  and published the release. GitHub's Latest endpoint confirms 0.0.4 is stable,
  not draft or prerelease. The workflow published 14 assets: ZIP, tar.gz and
  portable `.deb` for each architecture, plus source and SHA-256 sums. The
  armhf job used QEMU and took about 30 minutes. No native system `.deb` is
  among these release assets.
- At the user's request the two previously published bonus theme packs and
  their individual `.sha256` files were added to 0.0.4 without replacing any
  original release assets. Their digests match the beta-2 originals. The original
  0.0.4 SHA256SUMS predates these additions; verify them with their own checksum
  files. Future release workflows fetch and verify both pinned packs before
  creating the main release checksum manifest. The separate Vivid test pack
  was not previously published and was not added to the release.
- The run emitted Node.js 20 deprecation warnings for checkout and artifact
  actions. Checkout was updated to v5 in later branch commit `8a33c3c5`; the
  published tag was not moved. Review artifact actions before the next release.

### 3.181. File-panel mouse-wheel scrolling (9 December 2026)

The user reported that ordinary mouse-wheel scrolling stopped working in both
file panels in 0.0.4, suspecting the Ctrl+wheel zoom change. Confirmed:
`FileList::onMouseWheel` intercepted the event and returned zero for non-zoom
input, but FOX does not automatically invoke the inherited handler afterward.
It now explicitly forwards non-zoom events to `FXScrollArea::onVMouseWheel`,
preserving the existing scrolling implementation and Ctrl+wheel zoom.

Added a focused case to the existing Custom Actions UI regression harness.
It fails with the released handler and passes with the fix: both left and
right panels scroll down and up in Details and Icons views without changing
zoom, while Ctrl+wheel zooms both panes in and out. Validation command:
`SWORDFISH_TEST_WHEEL_ONLY=1 bash tests/run-custom-actions-ui-regression.sh`
against the rebuilt application staged in `/tmp/swordfish-wheel-build`.
The application build and focused regression passed with no compiler warnings.
The missing libarchive development files were extracted under
`/tmp/swordfish-build-deps/root`; no system packages were installed.

This fix and the toolbar context-menu fix in section 3.182 are delivered
together on `portable-layout`. Desktop acceptance remains pending.

### 3.182. Main toolbar icon sizes in the context menu (9 December 2026)

Right-clicking the grip of the General, Tools or Panel toolbar now shows
16, 24 and 32 px below the existing docking commands. The checked value and
saved setting are shared with Preferences > Appearance > Icon Sizes. A choice
resizes and relayouts all three built-in toolbars immediately, including the
Panel buttons whose overflow entries are text-only radio items. The Custom
Toolbar keeps its separate menu and size.

The native `swordfish` and `swfw` targets built without warnings. The focused
Main Toolbar UI regression exercised all three menus with X11 clicks, verified
the checked and saved values and measured each built-in button icon. It also
passed the existing overflow, reflow and docking checks. An independent review
of six light/dark screenshots passed at normal and narrow widths, including a
long caption and all three selected sizes. The manual and changelog are
updated. The user requested a branch push only, without a new tag or release.
No portable build was made.

### 3.183. Toolbar groups realign after icon-size reduction (9 December 2026)

The user supplied `build/toolbars (edited).png`, showing gaps between the
General, Tools and Panel toolbars after changing from 16 to 32 px and back.
The earlier reflow fix in section 3.179 recalculated the dock but did not clear
its remembered toolbar positions. FOX deliberately preserves these coordinates,
so shrinking the bars alone could leave gaps. The previous regression checked
button adjacency within each bar but only non-overlap between bars.

On an actual icon-size change, docked main toolbars now reset their position
along the docking axis before the existing dock relayout. This packs groups
together without changing their order or docking side. Initial setup, floating
bars and reapplying an unchanged size retain their positions. The Custom
Toolbar remains independent.

The strengthened adjacency assertion failed against the previous implementation
and passed with the fix. Native `swordfish` and `swfw` builds passed without
warnings. The focused Main Toolbar UI runner passed with Fluxbox, including
Preferences and real context-menu size changes, 16/32/16 sequences, same-size
manual-position preservation, overflow, narrow widths, hide/show, vertical
docking and floating/redocking, including size changes while vertical or
floating. An independent visual review passed all twelve light/dark screenshots
at 1240 and 800 px for each step of 16/32/16, plus long-label menu checks.
Initial captures had transient black rectangles; moving the pointer clear
before capture, as the existing screenshot cases do, eliminated them.

Validation used `/tmp/swordfish-wheel-build` and the existing extracted
libarchive development files, with no system package changes. The user
requested delivery on `portable-layout` only, without a new tag or release.
No portable build was made. User-machine acceptance remains pending.

### 3.184. Fine-grained file-pane zoom (9 December 2026)

Ctrl+wheel and the shared menu/toolbar zoom commands now use 22 levels instead
of eight. Icons view on a 24 px baseline goes 24, 27, 30, 33, 36 px rather than
24 directly to 36. Details view uses smaller increments. The previous sizes
anchor the intermediate levels, so legacy profiles migrate to `file_zoom_level`
without a visual jump. Zoom limits, both-pane synchronization, plain-wheel
scrolling and resetting to the chosen baseline remain unchanged.

The old implementation failed the first intermediate-size check. The native
`swordfish` and `swfw` builds, focused wheel and search-window icon-size/wheel
checks, and full Custom Actions UI suite passed. The full suite and a toolbar
subset each had a transient popup assertion on the first run but passed on
rerun. Independent review of normal and narrow light/dark captures passed
the new intermediate levels; the existing Details background-click gutters
were left intact. The manual and changelog are updated. The user requested
delivery on `portable-layout` only, without a new tag or release.

### 3.185. Independent Tree/Places and toolbar zoom (9 December 2026)

Following agreement on the controls, Ctrl+wheel over the directory tree or
Places sidebar now changes their shared icon scale independently from the file
panes. Ctrl+wheel over a General, Tools or Panel toolbar button changes the
shared scale of all three built-in toolbars. View → Zoom groups Zoom Out,
Zoom In and Reset Zoom beneath File Panes, Tree and Places, and Main Toolbars.
The existing three Panel toolbar zoom buttons remain file-pane-only. Plain
wheel scrolling is preserved. The right-click and Preferences 16/24/32 choices
remain each area's icon-size baseline; zoom levels use a bounded +/-3 range and
are persisted separately per area.

The native `swordfish` and `swfw` builds passed. A focused GUI regression
dispatches Ctrl+wheel events through the FOX handlers for both sidebar trees
and built-in toolbar buttons and checks the independent settings. Physical
X11 wheel input was not verified: xdotool button-4 synthesis in Xvfb did not
reach FOX's mouse-wheel handlers. The complete custom-actions UI suite passes.
The manual and changelog are updated. Committed and pushed as `7213469e` on
`portable-layout`; no tag or release was published.

Test build handoff: `Swordfish-Portable-0.0.4+test.20261209-2105-amd64.tar.gz`
(88,293,780 bytes, SHA-256
`5a632ed688c33529fd66f5b2287d0aeb0a1066b335b373ed3852c919ea043ad2`), built
for Debian 10/glibc 2.28 after pruning a corrupt Docker build cache. The
private Codespaces port 8765 download failed at about 30 KB/s and the port was
closed. The tarball is attached to an untagged draft release
`test-20261209-2105`, which the user asked to keep. GitHub downloads were also
slow for the user although other hosts were fast. The tarball remains in
`build/`. The user downloaded and opened it and confirmed in a real X11
session that plain wheel scrolling works in both file panes and the tree, and
that Ctrl+wheel zoom works in the file panes, Tree/Places and main toolbars.
The user then also confirmed: shared Tree/Places zoom, each View → Zoom
submenu affecting only its area, zoom limits and reset, zoom persistence
across restart, Panel toolbar buttons affecting only the file panes, toolbar
icon-size changes returning to the left with no gap, toolbar zoom combined
with icon-size changes, fine-grained file-pane zoom, and dark theme and narrow
window layouts. All passed.

### 3.186. Swordfish 0.0.5 RC1 release (9 December 2026)

- After the user confirmed the `0.0.4+test.20261209-2105` build (section
  3.185), they asked to publish 0.0.5 RC1 as the latest release, check the
  About version, remove the test draft, clean up builds and update all
  documentation.
- `configure.ac` is `0.0.5-rc1`; `debian/changelog` is `0.0.5~rc1-1`.
  CHANGELOG, RELEASE-NOTES, README, `portable/README.md`, the portable `.deb`
  README and the user manual header (previously still saying 0.0.3 beta) now
  describe 0.0.5 RC1. The changelog section covers sections 3.181-3.185.
- A local build reported `swordfish version 0.0.5-rc1`, and Help > About
  showed "SwordFish Version 0.0.5-rc1" in an Xvfb screenshot.
- The tag-triggered workflow treats `rc` versions as draft prereleases. GitHub
  cannot mark a prerelease as Latest, so after the workflow finished the
  release was published as a normal (non-prerelease) release marked Latest,
  with the title "Swordfish 0.0.5 RC1". 0.0.4 remains the previous stable
  release.

### 3.187. Complete code audit started (13 December 2026)

- The user asked for a complete A-to-Z audit and code review: stale,
  orphaned, broken and stray code, conflicts, pruning, simplification,
  stability and speed. An earlier draft of this plan existed only in the
  `friendly-winner` Codespace, which won't start, so it was lost; this plan
  replaces it.
- Decisions: report first, then a separate action plan; development frozen at
  `69b03c20` (0.0.5 RC1); no code changes during the audit (overrides
  fix-immediately until the report is accepted); documents live in
  `docs/audit/` on `portable-layout` (public is fine); independence
  "option 1 plus" (fresh context per stage, code before history, a second
  model verifies High/Critical findings, and a second full read of
  data-loss code by a different model); stages of about 2 h 30 min with a
  2 h 45 min hard stop because the Codespace stops after 240 minutes; 2-core
  machines for reading stages, 4-core for S0 tool runs.
- Protocol: `docs/audit/README.md`. Stage plan, resume point and session log:
  `docs/audit/STATUS.md`. 20 stages (S0-S19).
- S0 (baseline and tooling) finished the same evening: all tool output and
  per-stage leads are in `docs/audit/tools/` (`S0-summary.md` first). Every
  runnable regression test passes on the baseline; no ASan memory errors.
  Next: S1 in a fresh session on a 2-core machine ("start audit S1").
- Still open for later sessions: `friendly-winner` Codespace is left
  untouched (won't start; don't delete without asking); S17 needs the user
  to switch to a different model family; `command-link` and `portable-deb`
  runners are deliberately skipped for the audit (user decision; see docs/audit/README.md).
- Audit build trees live in `/tmp/audit-s0` and are lost on machine change;
  nothing there is needed, as the results are in `docs/audit/tools/`.

### 3.188. Code audit S2 completed (14 December 2026)

- S2 reviewed `File.cpp`/`.h`, `Transfer.cpp`/`.h`, `FileDict.cpp`/`.h`,
  `Execution.cpp`/`.h`, `OverwriteBox.cpp`/`.h`, `ExtractProgress.cpp`/`.h`,
  and `ArchiveDirectory.cpp`/`.h`. Findings S2-001–S2-018 are recorded in
  `docs/audit/findings/S2-file-operations.md`.
- The independent second review downgraded S2-001 from Critical to High and
  confirmed S2-002, S2-004, S2-012 and S2-014. The reviewer was a rubber-duck
  agent; the runtime did not expose its model identifier.
- The audit remains frozen at `69b03c20`; no source changes, builds or tests
  were made. The findings and status checkpoints were pushed to
  `portable-layout` as `c76b2bc3` and `6ee0b74e`.
- Generated Autotools files and `.gmo` catalogs changed by earlier audit
  setup work remain untouched and unstaged. Continue with S3 in a fresh
  session at `src/FileList.cpp:1`; `docs/audit/STATUS.md` is authoritative.

### 3.189. Code audit S3 completed (14 December 2026)

- S3 reviewed `src/FileList.cpp` and `src/FileList.h` top to bottom.
  Findings S3-001–S3-030 are recorded in `docs/audit/findings/S3-file-list.md`.
- The two High findings were confirmed by the independent second review:
  S3-006 (a tab in a file name makes delete/trash act on a different file)
  and S3-007 (the Thumbnails view leaks the items it hides on every
  directory change). The reviewer was a rubber-duck agent; the runtime did
  not expose its model identifier. Its line-citation corrections were applied.
- Medium findings: S3-001 (Trash header column menu edits the normal layout),
  S3-008 (shared static minimise state stops auto-refresh in other lists),
  S3-009 (drag-and-drop restore adds duplicate history entries) and S3-010
  (right-click adds to the selection the context menu acts on; intentional per
  §3.74, needs a user decision).
- The audit remains frozen at `69b03c20`; no source changes, builds or tests
  were made. Checkpoints were pushed to `portable-layout` as `8b6881bc`,
  `9351dd5b`, `e6bcb685` and the handoff commit.
- Generated Autotools files and `.gmo` catalogs remain modified and unstaged.
  Continue with S4 (`FilePanel`) in a fresh session at `src/FilePanel.cpp:1`;
  `docs/audit/STATUS.md` is authoritative.

### 3.190. Code audit S4: file panels (14 December 2026)

- Reviewed all 10,425 lines of `src/FilePanel.cpp` and 799 lines of
  `src/FilePanel.h` against the `69b03c20` freeze. The stage record is
  [S4-file-panel.md](docs/audit/findings/S4-file-panel.md); it distinguishes
  the panel's clipboard, rename, Trash and external archive actions from the
  core file-operation and libarchive paths reviewed in S2 and S3.
- One disposable command probe checked single-stream archive behavior: gzip
  and gunzip both returned zero, removed their respective inputs, and wrote
  beside the source rather than to the chosen destination. No UI test,
  suite rerun, build, package, tag or release was needed. No application or
  test code changed.
- The start, implementation and header checkpoints were pushed to
  `portable-layout` as `4dcd42ff`, `3d983eba` and `0c5e9241`, followed
  by coverage checkpoint `366a593d` and the S4 handoff commit. Pre-existing
  generated Autotools and translation changes were left unstaged; an
  unrestricted whitespace check flags generated icon Makefiles, not S4 docs.
- Independent second review retained 12 of the 16 original High/Critical
  ratings. S4-002, S4-007 and S4-023 dropped to Medium; S4-013 dropped to
  High. Final: 2 Critical, 11 High, 18 Medium, 4 Low. The Critical findings
  are unprompted replacement of existing files during external archive
  extraction and shell interpretation of the filename during package removal.
- S4 is complete. Resume S5 at `src/XFileExplorer.cpp:1` in a fresh session;
  [STATUS.md](docs/audit/STATUS.md) is authoritative.

### 3.191. Code audit S5: main window (14 December 2026)

- Reviewed `src/XFileExplorer.cpp` (8,221 lines), `XFileExplorer.h`,
  `DirHistBox.*` and `BookmarkDialog.*` against the `69b03c20` freeze. The
  stage record is [S5-main-window.md](docs/audit/findings/S5-main-window.md).
- Final: 28 findings, 1 High, 9 Medium, 18 Low. The High finding is that the
  Run dialog history copy uses the source length as capacity, overflowing the
  256-byte `RunHistory` rows for commands of 256 characters or more; an
  independent rubber-duck review confirmed it. Other themes: toolbar start-up
  null dereference, Back/Forward dropdown index mismatch, `;` accepted in
  bookmark names, a never-called trash-size update handler and a blocking
  automounter start. The S0 `MainToolBar::onCommand` null-object lead was a
  false positive.
- One tiny probe confirmed `FXPath::name("/")` is empty. No build, suite run,
  application or test change. Generated Autotools and translation changes were
  left unstaged. S5 is complete; resume S6 at `src/DirPanel.cpp:1`
  ([STATUS.md](docs/audit/STATUS.md) is authoritative).

### 3.192. Code audit S6: directory panel and tree (14 December 2026)

- Reviewed `src/DirPanel.cpp` (6,737 lines), `DirPanel.h`, `src/DirList.cpp`
  (2,951 lines) and `DirList.h` against the `69b03c20` freeze. The stage
  record is [S6-tree.md](docs/audit/findings/S6-tree.md).
- Final: 25 findings, 0 Critical, 4 High, 16 Medium, 5 Low. High: unquoted
  shell path in Places/Devices New Window (S6-001), Restore passing its flag
  as the byte count (S6-010), null dereference in the drag-hover timer
  (S6-017) and Expand Tree following symlink cycles without limit (S6-025).
- An independent rubber-duck review confirmed four, downgraded three to
  Medium and disputed the drafted Critical (S6-016): collapse notifications
  never reach `DirList::onCollapsed`, so the freed-cache use-after-free direct-call probes reproduced is dormant (now Low). A second probe through
  a real `DirPanel` confirmed no fault in the application path.
- Probes used a clean ASan build of the frozen source in `/tmp`; no suite
  rerun and no application, test, build or packaging change. Generated
  Autotools and translation changes were left unstaged. S6 is complete;
  resume S7 at `src/IconList.cpp:1` ([STATUS.md](docs/audit/STATUS.md) is
  authoritative).

### 3.193. Code audit S7: custom widgets (14 December 2026)

- Reviewed `IconList.cpp/.h`, `TextLabel.cpp/.h`, and `TabButtons.cpp/.h`
  against frozen baseline `69b03c20`; completed caller searches and focused
  probes. Thirteen findings are recorded in
  [S7-widgets.md](docs/audit/findings/S7-widgets.md): 0 Critical, 0 High,
  9 Medium, 4 Low.
- The two initially High findings (empty-list bulk selection and FIFO tile
  validation) were downgraded to Medium by independent code reviewers; model
  identifiers were unavailable. Focused probes also confirmed the theme
  refresh font-weight toggle in TabButtons. No full test suite rerun.
- The isolated probe needed the expected executable-relative
  `share/swordfish/icons` layout and an initialized test home. Deleting its
  XFileExplorer test window triggered the already-recorded S5 destructor
  use-after-free; no source changes were made to work around that code defect.
- The S7 audit checkpoint was pushed to `portable-layout`; generated
  Autotools and `.gmo` changes were preserved unstaged. S7 is complete; begin
  S8 in a fresh session at `src/foxhacks.cpp:1`. [STATUS.md](docs/audit/STATUS.md)
  remains authoritative.

### 3.194. Code audit S8: FOX overrides (14 December 2026)

- Reviewed `foxhacks.cpp`, `moderncontrols.cpp` and `ComboBox.cpp/.h` against
  frozen baseline `69b03c20`; completed caller searches and isolated
  frozen-source Xvfb probes. Twenty-eight findings are recorded in
  [S8-fox-overrides.md](docs/audit/findings/S8-fox-overrides.md): 0 Critical,
  4 High, 15 Medium, 9 Low.
- Independent reviewers confirmed all four High findings: a stalled
  incremental clipboard transfer accepted as a complete paste (S8-003),
  exported file URIs that another application can resolve to a different
  path (S8-011), a zero divisor from an out-of-range stored scale (S8-019),
  and combo box context menus that outlive their combo box, so a later
  application-wide refresh can crash after a temporary dialog closes
  (S8-023). Model identifiers were unavailable.
- Twice, in S7 at 17:50 and in S8 at 18:38, the provider stopped an
  Auto-selected OpenAI model with "422 This content was flagged for possible
  cybersecurity risk". The audit text was neutral; the trigger was low-level
  probe techniques in the conversation. The protocol now has a provider-block
  section (select a Claude model explicitly, prefer standard tools and code
  citations for such evidence, give reviewers only finding text), and the
  handover points to it (`3e5920e5`).
- No application, test, build or packaging changes; generated Autotools and
  `.gmo` changes were preserved unstaged. S8 is complete; begin S9 in a fresh
  session at `src/Preferences.cpp:1`. [STATUS.md](docs/audit/STATUS.md)
  remains authoritative.

### 3.195. Code audit S9: settings (14 December 2026)

- Reviewed the ten `Preferences`, `KeyBindings`, `KeyBindingsDialog`,
  `ProfileBackup` and `FontDialog` source and header files (9,608 lines)
  against `69b03c20`, including their callers and persistence paths.
  [S9-settings.md](docs/audit/findings/S9-settings.md) records 70 findings:
  3 Critical, 5 High, 47 Medium, 15 Low.
- All three Critical findings were reproduced. Applying unrelated settings
  can delete a custom theme if a bundled theme is missing (S9-001), or if
  Remove was followed by Escape or window close instead of Cancel (S9-018).
  A successful registry write can truncate shared palettes and active theme
  data on disk (S9-038).
- Independent review of all 15 initially Critical or High findings confirmed
  five ratings and downgraded ten; none were disputed. The reviewer model
  identifier was unavailable. Three backup findings remain High: incomplete
  snapshots accepted as complete (S9-042), loss of installed scripts whose
  names match housekeeping exclusions (S9-043), and deletion of older backups
  using an unapplied retention limit (S9-048).
- Isolated FOX/Xvfb checks used the frozen S7 ASan/UBSan objects and
  disposable profiles. They covered Preferences, shortcuts, themes, backup
  and restore, and font selection, reload and layout at 100, 300 and 400 DPI.
  The S8-015/016 drawing diagnostics recurred. No full suite rerun.
- S9 checkpoints were pushed to `portable-layout`. No application, test,
  build or packaging changes; existing generated Autotools and `.gmo`
  changes remain unstaged. S9 is complete. Start S10 in a fresh session
  at `src/ThemeEditor.cpp:1` per [STATUS.md](docs/audit/STATUS.md).

### 3.196. Code audit S10: theming (15 December 2026)

- Reviewed all 13 theming files (10,785 lines) at `69b03c20`, including
  effect implementation and theme persistence callers.
  [S10-theming.md](docs/audit/findings/S10-theming.md) records 51 findings:
  **0 Critical, 3 High, 27 Medium, 21 Low**. Independent review of all
  seven initially High findings confirmed three and downgraded four.
- Two High findings were reproduced in a disposable theme library:
  Edit current can overwrite a newly saved design with its old appearance
  (S10-001), and an equals sign in a gradient name can make a successfully
  saved theme disappear from the library, although its file remains on
  disk (S10-025). The third High, an invalid release on native colour
  paste (S10-011), was independently confirmed from source, not crash-tested.
- Built frozen `swordfish` in `/tmp` and ran targeted Xvfb checks for
  saves, locales, font ownership, icon resolution and live image replacement.
  An early editor driver exited 139 after its readbacks; later runs closed
  both dialogs and used the regression harness's explicit exit. Full
  application teardown was not verified. No full-suite rerun or package.
- S10 checkpoints were pushed to `portable-layout`. Only audit and
  history documents changed; existing generated build/translation edits
  remain unstaged. The S10 scratch directory was removed. Next: **S11**
  in a fresh session at `src/FileDialog.cpp:1`, per
  [STATUS.md](docs/audit/STATUS.md). The source freeze remains in effect.

### 3.197. Code audit S11: dialogs (15 December 2026)

- Reviewed all eight dialog files at `69b03c20`.
  [S11-dialogs.md](docs/audit/findings/S11-dialogs.md) records 27 findings:
  **0 Critical, 2 High, 19 Medium, 6 Low**. Independent review of the four
  initially High findings confirmed two and downgraded two.
- Reproduced on a frozen build: the root button in a Swordfish Write file
  chooser error crashes the editor (NULL `mainWindow`, S11-001); Accept on a
  multi-file Properties dialog resets all files to the first file's mode
  (S11-003); Enter in that dialog terminates the application (S11-002); a
  bulk-rename replacement of `../zz` moves a file out of its folder
  (S11-004); Properties refuses to rename a read-only file in a writable
  folder (S11-006).
- Documentation only; generated build/translation edits remain unstaged and
  the scratch tree was removed. Next: **S12** in a fresh session at
  `src/FileSearch.cpp:1`, per [STATUS.md](docs/audit/STATUS.md). The source
  freeze remains in effect.

### 3.198. Code audit S12: search, text and commands (15 December 2026)

- Reviewed all 20 scoped files (10,204 lines) at `69b03c20`, including callers.
  [S12-search-text-commands.md](docs/audit/findings/S12-search-text-commands.md)
  records **25 findings: 5 Critical, 2 High, 12 Medium, 6 Low**.
  Independent review confirmed all seven initially High/Critical findings;
  four were raised to Critical for data loss/corruption. Reviewer model
  identifier unavailable.
- Frozen-source probes reproduced failed saves permitting document disposal,
  destructive partial writes, a 4 GiB + 3 byte file loading as three bytes,
  stale-buffer and zero-width regex replacement corruption, and a SIGCHLD
  crash after closing the registered editor window while another survives.
  The print command's unquoted filename is independently source-confirmed;
  no shell-injection probe was run.
- Other evidence covers excessive command-window polling, hidden rather than
  deleted command windows, incorrect archive suffix switching and altered
  desktop-entry arguments. The isolated editor build succeeded; the general
  regression suite was not rerun, per protocol.
- All audit checkpoints were committed and pushed to `origin/portable-layout`;
  no application, test, build or packaging source changed. Existing generated
  Autotools/translation changes remain unstaged. Probe processes finished and
  the S12 scratch tree was removed. No package, tag or release was created.
- Next: **S13**, fresh session at `src/Places.cpp:1`, per
  [STATUS.md](docs/audit/STATUS.md). S17 should also reread the editor's
  data-loss paths. Fixes remain deferred until the final report and an agreed
  action plan.

### 3.199. Code audit S13: places, network and integration (15 December 2026)

- Reviewed all scoped files (`Places`, `NetworkDiscovery`, `RemoteDirectory`,
  `ConnectDialog`, `SystemIntegration`; 8,957 lines) at `69b03c20`, with
  callers in `DirPanel`, `XFileExplorer`, `foxhacks`, Preferences,
  `swordfish-command-link` and `ComboBox`.
  [S13-places-network-integration.md](docs/audit/findings/S13-places-network-integration.md)
  records **27 findings: 1 High, 6 Medium, 18 Low, 2 Info**.
- Independent review confirmed the High (S13-001: a hostile HTTP chunk size
  from any LAN peer makes `swordfish-network`'s `dechunk` loop forever and
  grow memory) with line corrections. It confirmed S13-002 in part: the
  64-bit out-of-bounds read was disputed, and the 32-bit over-read and
  unbounded buffering were confirmed. Medium was kept because i386 and armhf
  are shipped. Reviewer model identifier unavailable.
- Frozen-object probes reproduced the `dechunk` loop ending in `bad_alloc`
  under a 512 MiB limit, and bogus sidebar places from missing XDG user-dir
  keys. They also reproduced removing a bookmark reloading the registry and
  reverting unsaved settings, and a ConnectDialog history overflow that
  writes a 266-byte string into 256-byte rows. Finally, they reproduced
  System Integration refusing a symlinked `~/.config/swordfish`. Network
  discovery was not exercised against live hosts.
- All audit checkpoints were committed and pushed to `origin/portable-layout`;
  no application, test, build or packaging source changed. Existing generated
  Autotools/translation changes remain unstaged. The S13 scratch tree was
  removed. No package, tag or release was created.
- Next: **S14**, fresh session at `src/CustomActions.cpp:1`, per
  [STATUS.md](docs/audit/STATUS.md). Fixes remain deferred until the final
  report and an agreed action plan.

### 3.200. Code audit S14: Custom Actions, packaging and build (15 December 2026)

- Reviewed Custom Actions (`CustomActions`, `CustomActionsUI`; 3,645
  lines), `automount/`, `portable/`, `packaging/deb-portable/`, `debian/`,
  the build system, desktop, man and policy files, `swordfish-open`,
  `.github/` and repository-root strays at `69b03c20`.
  [S14-custom-actions-packaging-build.md](docs/audit/findings/S14-custom-actions-packaging-build.md)
  records **40 findings: 1 High, 8 Medium, 30 Low, 1 Info**.
- Independent review confirmed the High (S14-030: the portable deb's
  `postinst` runs `mktemp -d` and then a separate, link-following `chown`
  as root in a folder the install user can write to) with corrections to
  the upgrade, `dpkg-reconfigure` and `/opt` conditions. It lowered S14-025
  (end-of-life Debian 10 decoders in the portable bundle) from High to
  Medium. Reviewer model identifier unavailable.
- Probes on frozen copies reproduced the Custom Actions quoting, parsing
  and 256-entry issues, the AppRun loader-cache stop and the network
  diagnostic's port error. On a clean `git archive` extraction, the tracked
  `configure` failed (`cannot find input file: 'swfa.desktop.in.in'`), the
  out-of-tree policy build failed, and `xgettext` found 429 marked messages
  missing from `po/swordfish.pot` because ten files are absent from
  `POTFILES.in`.
- All audit checkpoints were committed and pushed to `origin/portable-layout`;
  no application, test, build or packaging source changed. Existing generated
  Autotools/translation changes remain unstaged. The S14 scratch tree was
  removed. No package, tag or release was created.
- Next: **S15** (vendored `st/` and `libsn/`), fresh session, per
  [STATUS.md](docs/audit/STATUS.md). Fixes remain deferred until the final
  report and an agreed action plan.

### 3.201. Code audit S15: vendored code (15 December 2026)

- Reviewed the vendored `st/` (suckless st 0.9.2 as modified by Xfe) and
  `libsn/` (startup-notification 0.12) at `69b03c20`. Both were diffed
  against their upstream releases and later history, and their callers and
  build integration were traced.
  [S15-vendored-code.md](docs/audit/findings/S15-vendored-code.md)
  records **9 findings: 0 Critical, 0 High, 3 Medium, 4 Low, 2 Info**.
- Independent review lowered S15-001 from High to Medium. `xf_runst` forks
  and calls `st()` without exec, so closing the sudo/su password terminal or
  failing authentication runs the inherited `atexit(removeOwnCache)` and
  deletes the running Swordfish's archive cache. The deleted copies are
  read-only snapshots, so no edits are lost. Reviewer model identifier
  unavailable.
- Other findings: the portable sudo command lacks `-b`, so closing the
  terminal hangs up root Swordfish (S15-002). The dialog root button
  ignores portable mode (S15-003). Upstream st fixes since 0.9.2 are
  missing (S15-004). `TERM=Xfe` has no terminfo entry (S15-005). Others
  cover `getdpi()` (S15-006), `selclear_` (S15-007), libsn replaceable by
  the system library (S15-008) and `st` needed only for a password prompt
  (S15-009).
- All audit checkpoints were committed and pushed to `origin/portable-layout`;
  no application, test, build or packaging source changed. Existing generated
  Autotools/translation changes remain unstaged. The S15 scratch tree was
  removed. No package, tag or release was created.
- Next: **S16** (tests), fresh session, per
  [STATUS.md](docs/audit/STATUS.md). Fixes remain deferred until the final
  report and an agreed action plan.

### 3.202. Code audit S16: tests (15 December 2026)

- Reviewed `tests/` at `69b03c20` (35 files, 24,011 lines). All 15 runners,
  the nine smaller C++ programs and the Python scripts were read in full, and
  the four large GUI programs by structure. Test coverage was compared with
  the `src/` modules and with every S1-S15 Critical and High finding.
  [S16-tests.md](docs/audit/findings/S16-tests.md) records **13 findings:
  0 Critical, 0 High, 5 Medium, 8 Low**, so no independent review was needed.
- Medium findings:
  - With `--enable-release`, six runners compile out every `assert` and still
    report PASS (S16-001).
  - GUI runners link whatever `src/*.o` exist, without building or checking
    them (S16-002).
  - The link recipe is copied into eight runners and has drifted (S16-003).
  - The swfw editor, package commands, settings backup and restore, custom
    theme removal, multi-file Properties and several dialogs have no tests,
    including every S12 Critical area. CI runs only the portable-deb check
    (S16-011).
  - About 510 lines of GUI checks run only behind undocumented
    `SWORDFISH_TEST_*` switches, which the default runs never set (S16-012).
- Low findings:
  - Runner flags for folder-expansion (S16-004) and preview (S16-007).
  - Inconsistent runner interfaces and 78 undocumented test variables
    (S16-005).
  - A stale libselinux `find` fixture (S16-006).
  - Timing and deadline problems (S16-008).
  - Unchecked host tools, including `lsblk` (S16-009).
  - The custom-actions UI Xvfb listens on TCP (S16-010).
  - Transfer locks use a fixed `/tmp/swordfish-transfer-<uid>` folder that
    tests leave behind and another local user can block (S16-013).
- On a clean debug build, the theme-workflow, search-window and
  folder-expansion runners passed with no compiler warnings, and their PASS
  output was compared with the source.
- All audit checkpoints were committed and pushed to `origin/portable-layout`;
  no application, test, build or packaging source changed. Existing generated
  Autotools/translation changes remain unstaged. The S16 scratch tree was
  removed. No package, tag or release was created.
- Next: **S17** (independent second read of data-loss code by a different
  model), fresh session, per [STATUS.md](docs/audit/STATUS.md). Fixes remain
  deferred until the final report and an agreed action plan.

### 3.203. Code audit S17: independent data-loss review (15 December 2026)

- At `69b03c20`, independently traced copy, move, paste, conflicts, Undo,
  deletion, Trash and Restore, permissions, archives, root-window actions
  and swfw load, save and replacement. The first pass was committed through
  `84f0de07` before comparison with prior reports.
- [S17-data-loss.md](docs/audit/findings/S17-data-loss.md) records
  **24 findings: 3 Critical, 8 High, 13 Medium**. Independent review by
  `claude-opus-5.5` of all 22 initial Critical/High findings confirmed
  four ratings, lowered 18 and disputed none, counted by individual verdict.
- All three Critical findings concern swfw. Dismissing the overwrite
  question can allow Save As without Yes (019). A failed save need not
  prevent closing or replacing the buffer (020), and Replace Next followed
  by Replace All can corrupt unrelated text (023). The last two match
  S12-002 and S12-005; keep S12-006 separate.
- Other cases include replacing a folder containing the input (001),
  copying into a linked folder instead of replacing the link (002), and
  recursive Add/Clear changing unrelated permission bits (007). S17-003
  follows S2-008's missed close error through cross-filesystem source
  removal. The report maps overlaps and rating differences for S19.
- Evidence was static except for an isolated FOX 1.6/Xvfb check: clearing
  Recursively left Files only disabled but checked (008). This tested
  widget state, not permission changes. Scratch removed. Checked finding
  IDs, verdicts, links, baseline references and documentation diffs.
- Audit checkpoints committed and pushed to `origin/portable-layout`.
  No application, test, build or packaging changes, suite rerun, tag or
  release. Existing generated Autotools and translation changes remain
  unstaged. Next: **S18** in a fresh session per
  [STATUS.md](docs/audit/STATUS.md). Fixes remain deferred until the final
  report and an agreed action plan.

### 3.204. Code audit S18: cross-cutting review (15 December 2026)

- [S18-cross-cutting.md](docs/audit/findings/S18-cross-cutting.md) records
  **12 findings: 4 Medium, 8 Low; no High or Critical** at `69b03c20`.
  The report distinguishes new findings from shared causes already recorded
  under individual panels, dialogs or the editor.
- An isolated FOX 1.6.57 probe counted **1,049,600 name comparisons** for
  1,024 bookmarks in one sidebar signature pass; indexed access returned
  identical paths and icons. Static traces also identified repeated mount
  table reads inside the tree scan and whole-list work across preview panes.
  Of 197 literal global PNG loads, 59 have only manager-side consumers and
  a separate 18 have no widget consumer. No startup or GUI timing is inferred.
- For S19: the editor chooser root-button crash is live (S11-001); some
  apparent linker orphans have test callers; `libsn` objects are linked
  into two executables, not normally compiled twice. The S18 handoff maps
  overlapping clipboard, Restore, history, New File and popup findings.
- Isolated probe scratch removed. Checked the finding IDs, required fields,
  severity totals, prior finding references and baseline line anchors.
  Documentation checkpoints committed and pushed to `origin/portable-layout`;
  no application, test, build or packaging changes, suite rerun, tag or
  release. Existing generated changes remain unstaged. Next: **S19** in a
  fresh session; no fixes before the final report and agreed action plan.

### 3.205. Code audit S19: final consolidated report (15 December 2026)

- [REPORT.md](docs/audit/REPORT.md) consolidates all 501 S1-S18 findings
  at `69b03c20` into **470 issues: 11 Critical, 46 High, 213 Medium,
  195 Low, 5 Info**. Following the S17 comparison and S18 handoff, 55
  findings were merged into 24 groups (one issue per defect, listing every
  entry point). A screen of cross-stage pairs with code locations within
  three lines found no further duplicates.
- Six Critical issues are in the editor (failed save does not veto close,
  truncate-before-write, overwrite question, two replace defects, partial
  load). The others are archive extraction overwrite, package removal
  identity, and three theme registry defects.
- Every Critical/High issue now has an independent verdict. S1-011, S1-012
  and S1-019 had no recorded verdict; an S19 review confirmed all three as
  High, recorded in the S1 file. A separate reviewer settled ten groups
  whose duplicates had different reviewed ratings (for example S4-016
  Critical vs S17-015 High) and kept the higher rating each time.
- The report adds themes, a proposed action-plan order (test-harness
  reliability first, then Critical issues, editor first) and corrections to
  earlier reports. Report links, table rows and ID counts were checked by
  script.
- Documentation only; no application, test, build or packaging changes,
  suite rerun, tag or release. Existing generated Autotools and translation
  changes remain unstaged. Next: **agree the action plan with the user**;
  no fixes until then.

### 3.206. Root-window editing test for retiring `swfw` (15 December 2026)

- The project owner tested a fresh RC1 install on their own machine. The
  root window's Edit action opened the default editor, FeatherPad; the save
  kept owner and mode. Pluma (Open With) and Mousepad (Edit With) also saved
  the root-owned test file. The tester saw a red root warning with Mousepad.
  After Mousepad saved, Pluma offered to reload and showed the new text.
  Geany (Edit With) saved edit 6 while both Pluma and Mousepad had the
  file open; each detected the change and offered to reload. The tester
  confirmed that all four editors preserved the file's `root` owner on save.
  This meets the §3.155/§3.156 condition for retiring `swfw`;
  `swfw` itself was not run.
- FeatherPad opened a second Edit of the same file read-only. `ps` showed a
  single root FeatherPad process, and FeatherPad's source marks a second
  copy of an already-open file read-only, so this is the editor's own
  behaviour, not a Swordfish defect.
- In the root window Preferences > Programs showed "Not configured" while
  Edit still found an editor. Recorded as a candidate Low issue pending a
  check of root's `xdg-mime` defaults.
- On the owner's RC1 system, `x-terminal-emulator -e nano` in Edit With
  opened the selected file in nano. Only opening was confirmed for this test.
  In the Codespace, nano saved in a terminal, but launching bare `nano`
  from Edit With under Xvfb failed without a terminal. With no saved edit
  command for `.txt`, F4 required `xdg-mime` and fell back to Edit With
  after a file-type error, even though GIO reported `vim.desktop` as the
  default. The separate `gio` and `xdg-open` checks tested terminal launch
  arguments, not the full Swordfish Edit path.
- Details in [S19-root-edit-test.md](docs/audit/S19-root-edit-test.md).
  Documentation only; code remains frozen at `69b03c20`. Retiring or fixing
  `swfw` is a decision for the action plan.

### 3.207. Retire Swordfish Write (15 December 2026)

- The project owner approved retiring `swfw` after confirming root-owned file
  saves with FeatherPad, Pluma, Mousepad and Geany, and confirming that
  `x-terminal-emulator -e nano` opens the selected file. Nano saving and
  ownership were not tested.
- The change removes the `swfw` executable, source, desktop
  entry, man page, Swordfish Write icons and keybindings UI. Portable launcher
  and packaging references are removed. Saved `swfw` and legacy `xfw`
  commands migrate to `swordfish-open`; the XDG desktop default is not
  rewritten.
- `PATH=/usr/bin:$PATH ./configure` and `make -C src clean && make -j2`
  passed without compiler warnings. The theme-workflow regression passed
  after confirming associations migrate and empty legacy command overrides
  are removed. The custom-actions UI regression and all 10
  `tests/portable-launcher-regression.py` tests passed. A staged install and
  generated source distribution contained no retired executable, sources,
  desktop/man entries or app icons.
- The audit findings and rating remain tied to baseline `69b03c20`; the
  broader action plan is still open. Narrow Key Bindings screenshot clipping
  was recorded separately as S19-FU-001 and deferred. No commit, push or
  release has been made.
- Xvfb screenshots confirmed the Preferences page and both remaining
  keybinding tabs. Narrowing the resizable Key Bindings dialog to 620x460
  clips the shortcut column; recorded separately as supplemental finding
  S19-FU-001 and deferred because the approved scope is editor retirement.

### 3.208. Deferred: retire the remaining Xfe traces (15 December 2026)

- The user asked to retire every remaining Xfe trace that can be retired
  safely, then decided to delay it until after the review fixes so the code
  audit and review are not disturbed. No source, build or data file was
  changed; this section is the inventory for later. Nothing is committed
  for it, and the uncommitted `swfw` retirement has not been committed
  either.
- **Names agreed:** short prefix `swf` (`swfutils.h`, `swfdefs.h`,
  `swf_hostcommand()`), matching `swf-automount`, `swfa` and `swfp`; main
  window class `SwordfishWindow` instead of `XFileExplorer`.
- **Keep as attribution (GPL credit, not traces):** `AUTHORS`,
  `debian/copyright` (Expat notice for the automount helper), `ChangeLog`,
  historical entries in `CHANGELOG.md`, `PROJECT-HISTORY.md` and the audit
  files, source licence headers, and "Based on Xfe by Roland Baudin" in the
  About dialog and `src/help.h`. Statements that Swordfish is a fork of Xfe
  in `README.md`, `debian/control` and the packaging control file stay.
- **Retire without behaviour change:**
  - Wording: comments and messages that say "Xfe", for example in
    `DirPanel.cpp`, `FilePanel.cpp`, `KeyBindings.cpp`, `Preferences.cpp`,
    `XFileExplorer.cpp`, `main.cpp`, `RenameDialog.*` and the
    `swordfishrc.in` description "Xfe Configuration".
  - Unused definitions: `XFEAPPNAME` and `XFEVDRNAME` in `src/xfedefs.h`, the
    `xfwrc` file type left by the retired editor, and `po/xfe.pot` (nothing
    references it).
  - Macros and variables: `XFE_AUTOMOUNTER` (`configure.ac`, `Preferences.*`,
    `XFileExplorer.cpp`), `XFECONFIGPATH`, `XFECONFIGNAME`, `xfelistType`
    (`DirPanel.*`, `FilePanel.*`, `RenameDialog.*`), `ID_XFE_*` and
    `xfeBindingsList` in `KeyBindings.*`, the `xfeicon`, `xfedockicon`,
    `minixfeicon` and `minixferooticon` globals.
  - Files: `src/xfeutils.{h,cpp}`, `src/xfedefs.h`,
    `automount/xfe-automount.cpp` (the binary is already `swf-automount`).
  - Larger mechanical renames: the `xf_` function prefix (145 functions,
    about 2,570 uses in `src/`, `tests/` and `automount/`) and
    `XFileExplorer` (about 670 uses in 30 files). Both are compile-checked
    but touch almost every source file.
- **Needs its own decision before changing (user data or theme layout):**
  - Settings file `xferc` (also `xferc.lock`, `xferc.saved*`, `xferc_*`,
    `xferc.guard-*`) and the FOX application name `"xfe"` in
    `src/main.cpp`, `src/Transfer.cpp`, `src/foxhacks.cpp`,
    `src/ProfileBackup.cpp`, `automount/xfe-automount.cpp`, the portable
    documentation and the profile tests. Renaming needs a one-time migration
    of normal and portable profiles and care with the peer-sync and guard
    files.
  - Theme icon file names `minixfe*.png`, `minixferoot*.png`, `xfe.png`,
    `xfe-dock.png`; `xfw.png` is kept for saved association icons. A custom
    icon theme that supplies the old names would stop matching.
  - Refreshing `po/*.po` and `po/swordfish.pot`, which still hold stale
    "X File Explorer", "X File Write" and "for Xfe" strings, would be a large
    generated diff in 25 languages.
- **Affects the audit:** renaming files changes paths cited in
  `docs/audit/REPORT.md`, the stage findings and the tool outputs. Add an
  old-to-new path and symbol map to `docs/audit/` when the renames are done,
  and run `make -C src clean` after the header renames.
- **Affects saved memory:** several remembered facts cite `src/xfeutils.cpp`
  and `xf_*` names; update them after the renames.

### 3.209. Audit fix plan, agreed (15 December 2026)

- The user agreed that the `swfw` retirement is part of the audit fixes
  (it closes 22 of the 470 issues, including six of the eleven Critical
  ones), and asked for a fix plan.
- [docs/audit/FIX-PLAN.md](docs/audit/FIX-PLAN.md) assigns every issue to one of
  23 work packages: WP-01 retire `swfw`, WP-02 verification foundation,
  WP-03 to WP-04 the remaining Critical issues, WP-05 to WP-07 High
  file-operation issues, WP-08 to WP-10 High safety issues, WP-11 backups,
  WP-12 blocking work, and WP-13 to WP-23 Medium/Low/Info sweeps by file
  group. The totals are checked mechanically: 470 issues, each in one package.
- The rules for every fix: the test must fail on a baseline build of
  `69b03c20` and pass on the fix; failure injection (`/dev/full`,
  `RLIMIT_FSIZE`, read-only directories) without `LD_PRELOAD`; suite on both
  debug and `--enable-release` builds; no stale objects or hidden checks in the
  runners; independent review; screenshots for UI changes; a check-in with the
  user after each package.
- The user agreed the plan as written. Decisions: keep the tracked
  `configure` and make it work (M-211); add a CI job running the suite on
  debug and release builds; closing a Medium or Low issue as "by design" needs
  approval each time; the branch practice is to be decided before the first
  commit. `AGENTS.md` and `.github/copilot-instructions.md` now point to the
  plan instead of the "record defects, do not fix them" exception. No fix
  other than the already implemented `swfw` retirement has started, and
  nothing has been committed or pushed.

### 3.210. Audit checkpoints on portable-layout (15 December 2026)

- The user chose to keep `portable-layout` for audit fixes only. For
  Swordfish FM, push ready checkpoints promptly to `origin/portable-layout`
  without asking each time, then verify the remote commit. This avoids
  relying on a single Codespace for recovery. Report any push failure and
  what remains local. Ask before changing the destination, reconciling
  divergent history or publishing tags or releases.
- This documentation checkpoint records the [agreed plan](docs/audit/FIX-PLAN.md)
  and the branch decision. Checked the 23 package lists: 470 distinct issue
  IDs, with matching severity, phase and effort totals. The WP-01 retirement
  source changes remain local pending cleanup and review. No package was
  closed, and no tag or release was created.

### 3.211. WP-01 editor retirement checkpoint (15 December 2026)

- The user authorised uninterrupted work through the agreed plan for three
  hours from 17:27 UTC. This is not a permanent waiver of package check-ins.
  Pushed the plan `a21cc74a` and reviewed WP-01 source `f23ca6e2` to
  `origin/portable-layout` and verified both remote commits.
- Retired Swordfish Write, including packaging and its unused space query.
  M-103 required a separate correction: Undo/Redo are still file-manager
  commands and must not be available for conflicting assignments. Review
  also caught a bootstrap reread that undid command migration and three
  orphaned shortcuts. Reproduced both, checked peer saves too, corrected
  them and obtained independent follow-up review.
- See [FIX-LOG.md](docs/audit/FIX-LOG.md) for per-issue evidence. Native
  debug and release builds, staged installs, source distribution, focused
  profile and GUI checks passed. Earlier overlapping whole-suite attempts
  did not. Keep WP-01 open for both full runs while WP-02 addresses the
  runners. WP-16 retains the key column clipping, including after widening.
  No tag, release or broader Xfe rename.

### 3.212. Reviewed portable build and tracked configure (15 December 2026)

- Pushed WP-01 evidence `830a6329` and WP-02 build repair `71562678`.
  Verified both on `origin/portable-layout`. The [fix log](docs/audit/FIX-LOG.md)
  records the reviewed 17:57 UTC test tarball and its checksum. The
  extracted launcher passed both upgrade regressions including the
  previously missed bootstrap reread and synchronized peer update.
- The original configure failed on a removed desktop input. Regenerated
  controlled templates from the reviewed source and untracked the local
  configured icon Makefiles without changing their contents. Fresh debug
  and release exports built and staged successfully with the tracked
  configure. An independent minimal-flags native build also passed.
- Neither package is closed. The first unified debug attempt caught a
  wrapped cancellation message, a 174 ms folder event against the 150 ms
  limit and an as-yet-unposted Scripts submenu. Keep the actual failure
  results and verify corrected runners on both builds before closing.
  No tag or release.

### 3.213. WP-02 reviewed runners and CI (15 December 2026)

- Pushed and verified the unified runner `0d511ec3`, native debug and
  release matrix `85efbdd5` and review corrections `8d2b357e` on
  `origin/portable-layout`. Use [the test guide](tests/README.md).
  The original serial attempt failed (15/18 debug, 16/18 release);
  release also exposed an early Custom Toolbar popup responder.
- [FIX-LOG.md](docs/audit/FIX-LOG.md) records all 13 WP-02 rows, real
  failure controls, source-distribution checks and six review findings.
  Fixed the required tools, stale generated header, compiler query,
  positive helper discovery, queued-source and startup overlap cases.
  Independent follow-up found no significant issues. Both packages
  remain open for complete verification. No tag or release.

### 3.214. Editor retirement and verification foundation accepted (15 December 2026)

- `abbe83e1` replaced the unstable Fluxbox test setup with Openbox and
  bounded SVG failure output. The second serial pair still failed (17/18
  debug, 16/18 release). `f229a7cc` waits for the real deferred toolbar
  rebuild and prints the folder-event peak without raising the 150 ms
  limit. Independent review found no significant issues after correction.
- Pushed and verified through `479a04c6` on `origin/portable-layout`.
  The final serial runs and [CI](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49625235578)
  passed all 18 groups in debug and release at scale 1. Local peaks 100/94
  ms, CI 40/36 ms. Only the attended root check and optional Debian
  install fixture were unavailable. The earlier timing failures remain
  recorded, not diagnosed as a production fix.
- [Phase 0 evidence](docs/audit/FIX-LOG.md#verification-at-f229a7cc):
  WP-01 closed (22), WP-02 foundation complete (12), M-205 incremental.
  The user authorised continuing the agreed plan unattended for three
  hours this session; this does not remove future package check-ins.
  WP-04 precedes WP-03. No tag, release or public upload.

### 3.215. Archive worker recovery and index freshness (15 December 2026)

- Pushed `86749ba0` and verified the exact remote commit on `portable-layout`.
  H-40, M-012 and L-005 to L-007: worker start failures are recoverable,
  stale and incomplete indexes are rejected, and folder date failures
  are reported. A metadata change alone can now require a refresh.
- [Evidence](docs/audit/FIX-LOG.md#archive-workers-and-indexes): seven
  separate baseline failures, 25 archive PASS markers per build, targeted
  shadow warning removed, independent code and screenshot review passed.
  WP-04 is still open. Publication and editor conflict handling are the
  next checkpoint. No tag or release.

### 3.216. Archive publication and editor conflict checkpoint (15 December 2026)

- Pushed the worker evidence `7a02f6d3`. The hosted matrix on
  `86749ba0` passed all 18 groups in debug and release, with 28/36 ms
  peak folder dispatches and matching archive markers. This result is
  for the worker checkpoint only.
- Pushed `10d59468` and verified the exact remote hash. The in-process
  archive paths protect a competing destination, stop after cancellation,
  report partial output and cleanup failures, and pass only a successfully
  saved copy to the editor. [Evidence](docs/audit/FIX-LOG.md#archive-publication-and-edit-a-copy):
  archive, search actions and file-copy runners passed in both builds.
  [CI](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49638581958)
  started. No package closure, tag or release.
- [Separate baseline controls](docs/audit/FIX-LOG.md#ordinary-extraction-and-single-streams---baseline-only)
  confirmed silent ZIP replacement in four ordinary extract handlers,
  and source removal and wrong output paths with gzip, bzip2 and xz. These workflows
  are **not** covered by the archive-folder corrections. C-07 and H-12
  remain open, as do C-11 and H-42.

### 3.217. Archive format selection and contrast (15 December 2026)

- Pushed and verified `0f469de8` on `origin/portable-layout`. A shared
  longest-suffix rule preserves basenames and aliases. Tests caught a
  broken multi-file suggestion in the first correction and unreadable
  selector text on light hosts. The popup now follows the dialog palette.
- [M-159 and S19-FU-005 evidence](docs/audit/FIX-LOG.md#add-to-archive-format-selection):
  debug and release dialog checks passed. Independent code and UI
  review passed after adding full host-window screenshots. The
  [new matrix](https://github.com/hasmak-44/Swordfish-FM/actions/runs/49639188815)
  is not yet verified. Six WP-04 issues counted; three more at `10d59468`
  await independent sign-off. No tag or release.

### 3.218. Publication review handoff (15 December 2026)

- The independent publication reviewer found no blockers on the three
  reported behaviours, but raised filesystem compatibility, long-path
  wrapping and verification follow-ups. These and the review's limits
  are recorded in the [fix log](docs/audit/FIX-LOG.md#archive-publication-and-edit-a-copy).
  They need assessment before counting the three issues as addressed.
- The combined archive runner passed 31 checks in each local build. The
  publication and selector GitHub matrices were both still in progress
  at 20:32 UTC; inspect their complete logs when available. WP-04 remains
  open. No tag or release.

### 3.219. Archive checkpoint CI results (15 December 2026)

- The publication `10d59468` and selector `0f469de8` matrices each
  passed all 18 groups in debug and release. Complete logs were checked:
  all 31 archive results match local focused runs, and the selector
  check ran in both selector jobs. Folder-event peaks were 57/53 ms and
  36/43 ms respectively (debug/release; limit 150 ms). The attended
  root-window and optional Debian install fixtures were unavailable.
- [Evidence and review follow-ups](docs/audit/FIX-LOG.md#archive-publication-and-edit-a-copy).
  The three publication issues remain uncounted pending assessment of
  those follow-ups. WP-04 remains open; no tag or release.

### 3.220. Codespace stop handoff (15 December 2026)

- CI evidence was committed at `23e2e91d` and verified on
  `origin/portable-layout`. Preserve the generated and untracked worktree
  files listed in the [handover](docs/CODESPACE-HANDOVER.md#current-work-context).
- The temporary test tarball, screenshots, native exports and raw logs
  are not backed up by Git and may not survive Codespace replacement or
  cleanup. The 17:57 test tarball predates WP-04. The CI results and
  continuation steps are recorded in the repository; GitHub workflow
  logs remain subject to GitHub retention.

### 3.222. WP-04 completion (16 December 2026)

- Final debug and release suites each passed 18/18, exit 0, scale 1. The
  attended root-window and optional Debian-install fixtures were unavailable.
  Independent code and visual reviews passed. The user accepted pushing
  without baseline test runs for package identity and legacy close; see the
  [fix log](docs/audit/FIX-LOG.md#wp-04-completion-16-december-2026).
- Package lookup and archive-save verification run asynchronously to keep
  the GUI responsive. A transfer-engine race was logged for WP-05.
  Preserve the modified generated catalogs and untracked policy files.
  No tag, release or package was published. WP-03 awaits user check-in.

### 3.221. WP-04 continuation (16 December 2026)

- The user prioritized a fast, responsive interface for the rare legacy
  archive-mount case; warnings must not block it. A modeless warning and
  its automatic dismissal passed focused debug checks. The user accepted
  that other operations are not blocked while the archive is being saved.
- Review found that the subsequent integrity check could itself stall the
  GUI. Asynchronous verification and its slow-tool regression are local
  work in progress, not yet accepted. Failed screenshot captures remain
  invalid. Full debug and release suites and independent review remain.
- WP-04 remains open. `66ae7404` is the latest committed checkpoint;
  subsequent source and test changes are local and have not been pushed.
  Preserve the pre-existing generated catalogs and untracked policy files.
- The earlier clean debug suite passed 18/18, but it predates the latest
  staging and polling changes. The latest focused debug runner passed;
  the old polling interval failed the new queued-chore control. Release and
  final full-suite validation remain outstanding.
- Independent review identified remaining legacy archive-close and
  verification gaps. The attempted screenshot evidence was invalid and
  did not pass review. See the [fix log](docs/audit/FIX-LOG.md#wp-04-continuation-not-yet-closed-16-december-2026)
  before continuing; do not close, commit or push this work as passed yet.
- Temporary builds and logs under `/tmp` may disappear with the Codespace.
  No tag, release or package was published.

### 3.223. WP-03 H-23 parser checkpoint (17 December 2026)

- `Theme::decodeProperties` now accepts encoded equals signs in named
  gradient and palette keys while continuing to reject them in other key
  areas. The theme-workflow regression saves and reloads a theme with
  `gradient.sunset=warm`.
- The new persisted-theme regression failed on the frozen `69b03c20`
  baseline because Preferences skipped the saved theme. Focused theme
  workflow runs passed on clean debug and configured release builds; the
  independent code review found no significant issue.
- Checkpoint `d5b8bb3e` is pushed to and verified on `origin/portable-layout`.
- This is a checkpoint, not WP-03 closure: the package's other 20 issues
  and full debug/release suites remain. Generated catalogs and the untracked
  root policy files predate this change and must be preserved.

### 3.224. Safe WP-03 continuation: C-10 checkpoint (17 December 2026)

- The user chose to retain H-23, continue safely and finish at a durable
  checkpoint without rushing closure. Reverting H-23 is unnecessary: the
  plan explicitly orders packages, not every issue within WP-03. Its push
  records are committed and verified on the remote at `82f683d0`.
- C-10 is a one-line Preferences message-map correction: Escape and window
  close now use the same rollback as Cancel. The regression uses the cached
  modal dialog, stages deletion, saves another design explicitly, dismisses,
  reopens and applies, then checks that deliberate removal still works.
- The identical fixture on `69b03c20` passes the Cancel-button control and
  fails Escape/close at theme-file survival (exit 134). Separate clean debug
  and release builds passed both theme-workflow cases, including H-23 and
  all dismissal routes, at timeout scale 1. No warnings/skips were reported.
  Independent review found no significant issue.
- WP-03 remains open with 19 issues, including C-08/C-09. Full debug/release
  application suites and a package-closing portable test build have not been
  run for this checkpoint. No release or tag. The original generated catalogs
  and policy files are preserved and excluded from checkpoint commits.
- C-10 checkpoint `fdd89404` is pushed and verified on `origin/portable-layout`.

### 3.225. C-09 missing-bundle preservation checkpoint (17 December 2026)

- The user allowed up to 90 minutes for another durable checkpoint, not
  package closure. Preferences and Theme Editor now share the actual loaded
  built-in boundary instead of assuming 26 rows. All persistence/action
  consumers were updated and the fixed macro removed.
- A private regression with a missing built-in, an invalid built-in and an
  empty theme bundle fails on `69b03c20` at user-file survival after unrelated
  Apply (exit 134 in each case). With the fix, files and legacy migration
  survive; actual custom editor overwrite and rename work, while built-in
  removal stays blocked. No user themes or repository assets were changed.
- Clean debug/release builds passed both theme-workflow cases, including
  C-09/H-23/C-10, at timeout scale 1. No warnings/skips. Independent review
  found no significant issue. An initial missing editor-owner creation in
  the test was corrected before the final baseline/fix runs.
- WP-03 remains open: 18 issues, including C-08 registry truncation. Full
  application suites and a portable test build remain package-closure work.
  Fresh native objects are required after the header changes. Preserve the
  original generated catalogs/policy files; no tag or release.
- C-09 checkpoint `458f24da` is pushed and verified on `origin/portable-layout`.

### 3.226. C-08 active-theme registry checkpoint (18 December 2026)

- Active theme properties no longer depend on one oversized `theme_details` registry value. They are chunked into bounded `theme_details_NNN` entries, with legacy fallback and a 128,000-byte safety limit.
- FOX registry serialization no longer uses a fixed 2,000-byte quoting buffer for registry values.
- Preferences save rollback snapshots and restores both legacy and chunked theme-detail keys; oversized properties are rejected before registry mutation.
- A dedicated C-08 regression passed in clean debug and release builds for both `default` and `DIALOG_LAYOUT_ONLY` cases. It verifies a 3,000-character palette property through the active registry and separate disk registry read.
- Independent review requested and confirmed corrections for rollback and disk-reload coverage.
- This is a C-08 checkpoint, not WP-03 closure. The remaining WP-03 issues, full debug/release suites and portable closure are outstanding. No tag or release.

### 3.227. Theme Editor redesign deferral (18 December 2026)

- The complete Theme Editor redesign is planned for the next release. H-24,
  M-131, M-141, M-143, M-144, M-154 and M-157 are deferred to re-audit against
  that redesigned module. This is a scope deferral, not a fix or verification result.
- The shared persistence/library findings H-22, M-087, M-088, H-43 and L-096
  remain active now, because they affect saved themes and Preferences outside
  the old editor implementation.
- M-095, M-096, M-105, M-161 and M-175 remain active as non-Theme-Editor WP-03
  settings or lifecycle work.
- Estimated effort for the required shared items is 8–17 hours, usually 2–4
  3–4-hour sessions depending on baseline and suite work. Stop at verified issue
  or package checkpoints and push normally to `origin/portable-layout`.

### 3.228. H-22/M-087/M-088/L-096 shared-persistence checkpoint (20 December 2026)

- Theme names now share one validator across library Save As, Rename, import,
  legacy registry loading and the Theme Editor. Leading-dot names, semicolons
  and newlines are rejected instead of creating hidden or unreadable entries.
- Theme library writes validate their full representation, write to a temporary
  file, re-read and round-trip compare it before atomic replacement. Oversized
  or unreadable themes no longer replace an existing readable file.
- Library loading applies the same validation, and unrelated Preferences saves
  skip unchanged custom-theme files instead of rewriting them.
- The orphaned `Theme::serialize` semicolon representation was removed. The
  active-property and named-file serializers remain in use.
- Independent review found and corrected library-load validation and validation
  before graphic-copy gaps.
- Clean debug/release focused persistence and dialog-layout theme runs passed.
  Full package suites and portable closure remain outstanding; no tag or release.

### 3.229. H-43 non-file theme entry checkpoint (20 December 2026)

- Theme-file loading rejects non-regular entries before opening a theme stream.
  Linux paths use an `O_PATH|O_NOFOLLOW` pin and verify the pinned inode before
  reopening `/proc/self/fd`; fallback paths use lstat, no-follow/nonblocking
  open and fstat.
- The baseline FIFO constructor fixture timed out; fixed clean debug and release
  fixtures passed with the same canonical FIFO theme entry.
- Independent review found no significant issues. This closes H-43 only;
  M-095, M-096, M-105, M-161, M-175 and the deferred Theme Editor findings remain.
- Count reconciliation across the fix log and agreed packages: WP-01's 22
  issues, WP-02's 12 completed issues, WP-04's 13 issues and WP-03's nine
  checkpointed issues total 56 addressed. Thus 414 of the frozen 470 remain;
  WP-03 has five active and seven redesign-deferred issues, and M-205 remains
  incremental rather than closed. The remaining 414 are 401 across WP-05–WP-23,
  12 unclosed in WP-03 and M-205. This is the frozen-baseline audit inventory,
  not a count of all historical project bugs or fixes.

### 3.230. Fix plan reprioritized by severity (20 December 2026)

- The user requested the fix plan be revised by Critical, High and Medium
  severity, then chose severity-first execution rather than a severity index
  that preserves the old package order.
- [FIX-PLAN.md](docs/audit/FIX-PLAN.md) now records all 11 Critical issues as
  checkpointed, 36 remaining High issues (including deferred H-24), 192
  remaining Medium, 181 Low and 5 Info. WP-05 through WP-11 are the next
  High-priority package group; WP-03's five active Medium issues follow.
  H-24 and six WP-03 Medium findings remain deferred to the Theme Editor
  redesign re-audit.
- Package boundaries, dependencies and check-in before starting each package
  remain unchanged. The status, handover, AGENTS.md and Copilot instructions
  were aligned with the revised priority. Documentation only; no package
  started. Generated catalogs and policy artifacts remain unstaged.

### 3.231. WP-03 continuation and theme-removal checkpoint (22 December 2026)

- The user chose to finish WP-03, including the seven previously deferred
  Theme Editor findings, before the remaining High issues. WP-05 then WP-06
  are next for common-use file operations. Design decisions for the separate
  Theme Editor redesign still require discussion.
- User reports: removing a selected inactive theme then clicking OK applies
  the deleted theme; unchanged OK and theme Apply take about ten seconds on
  0.0.5 RC1. The affected portable profile has 108 custom themes occupying
  172.1 MB. See the [fix log](docs/audit/FIX-LOG.md#user-reports-under-investigation-22-december-2026).
- The removal fix restores the previous current-theme selection rather than
  applying the deleted theme. The actual-appearance test fails on regenerated
  frozen RC1 (exit 134) and passes on clean fixed debug and release builds.
  Existing debug Cancel/Escape/close checks pass; independent review found no
  significant issue. Follow-up review matched the report to existing finding
  M-089 (S9-004), not a supplemental issue; M-089 moved from WP-16 to WP-03.
  The fix checkpoint is `6f4fde61`. This brings the audit roll-up to 57/470
  addressed and 413 remaining.
- A synthetic 108-theme benchmark did not reproduce the delay; its small
  definitions do not represent the user's 172.1 MB profile. Performance is
  still under investigation. WP-03 remains open; package suites and portable
  closure are outstanding. No release or tag.

### 3.232. M-095 directory choices checkpoint (22 December 2026)

- Apply now snapshots startup and new-tab folder choices, so later Cancel
  cannot restore the choices from before Apply. The regression changes both
  choices after Apply, cancels, reopens the same dialog and accepts.
- Independent frozen RC1 controls failed separately for the startup and
  new-tab choices; clean fixed debug and release checks passed. Independent
  review found no significant issue. WP-03 remains open; full package suites
  and portable closure are still outstanding.
- Audit progress is 58/470 addressed, 412 remaining. The next active WP-03
  issue is M-096, alongside the still-unexplained theme-Apply delay.

### 3.233. M-096 mount-warning delay checkpoint (22 December 2026)

- The Linux mount-warning delay is staged until Preferences Apply or OK.
  Cancel restores the last applied value, including when the dialog is reused.
- The frozen RC1 control failed after Cancel; focused debug and release tests
  passed, including registry persistence, Apply/Cancel, reopening and OK.
- The full debug theme-workflow check exposed and then passed after two stale
  fixtures were corrected: an invalid long palette and unsafe-asset checks
  that had stopped exercising the copy path for unchanged themes.
- Audit progress is 59/470 addressed, 411 remaining. WP-03 remains open;
  M-105 and the reported theme-Apply delay are among the next targets.
  Full package suites and portable closure remain outstanding.

### 3.234. M-105 key-editor dismissal checkpoint (22 December 2026)

- Escape and window close now roll back pending shortcut edits like Cancel;
  the next edit session starts with a clear changed flag.
- Frozen RC1 failed the Escape and close controls; Cancel passed. Focused
  debug and release checks passed all dismissal routes and verified a real
  save followed by a cancelled edit. M-104 remains a separate issue.
- Audit progress is 60/470 addressed, 410 remaining. Continue WP-03 with
  M-161 or another remaining issue; the theme-Apply delay remains unresolved.

### 3.235. M-175 Properties lifecycle checkpoint (22 December 2026)

- Properties close now deletes the dialog, stops its size worker, closes
  descriptors and frees selection arrays. Global SIGCHLD harvesting clears
  the owning dialog's PID before it can become stale; cleanup is nonblocking.
- Frozen RC1 failed window-close destruction and Cancel descriptor controls.
  Clean debug/release lifecycle checks and the debug folder-expansion
  integration runner passed, including child harvesting and Accept paths.
- Audit progress is 61/470 addressed, 409 remaining. M-161 requires a user
  choice about running-command dismissal; the seven Theme Editor findings and
  the reported theme-Apply delay also remain. WP-03 is still open.

### 3.236. H-24 current-theme refresh checkpoint (22 December 2026)

- Saving in Theme Editor now refreshes its current-theme snapshot, so Edit
  current cannot reopen and overwrite a previous appearance under the saved
  theme's name.
- Frozen RC1 failed the stale-effect control. Focused clean debug and release
  checks passed saving, reopening, modifying, overwriting and reloading.
- Audit progress is 62/470 addressed, 408 remaining. M-131 is the next Theme
  Editor target; M-161 still needs a running-command dismissal decision, and
  the reported theme-Apply delay remains unresolved. WP-03 remains open.

### 3.237. M-131 cancelled Theme Editor save checkpoint (22 December 2026)

- Pending edits and undo/redo history now remain unchanged when Save is
  cancelled or rejected; successful saves retain the existing undo behavior.
  Pending history's graphic references survive save-time cleanup.
- Frozen RC1 failed the cancelled-overwrite control. Focused debug/release
  checks passed cancellation, invalid-name and failed-save paths, discard,
  and successful save/undo. The complete debug theme workflow passed,
  including pending graphic removal and undo.
- One initial H-24 test command accidentally built in the main worktree; the
  tracked generated outputs remained in their prior unstaged state. Subsequent
  builds and regression checks used the isolated `/tmp` exports.
- Audit progress is 63/470 addressed, 407 remaining. Continue with the five
  remaining Theme Editor findings; M-161 still needs a decision, and the
  reported theme-Apply delay remains unresolved. WP-03 remains open.

### 3.238. M-143 shared palette index checkpoint (22 December 2026)

- Invalid shared palette counts now block shared saves with an explicit error,
  rather than replacing recoverable entries. Switching scopes clears stale
  palette fields; valid theme palettes and restored shared indexes still work.
- Frozen RC1 overwrote the first slot and count. Clean debug and release
  focused checks passed negative, oversized and nonnumeric indexes and verified
  preserved entries and recovery.
- Audit progress is 64/470 addressed, 406 remaining. Continue the four
  remaining Theme Editor findings; M-161 still needs a decision, and the
  reported theme-Apply delay remains unresolved. WP-03 remains open.

### 3.239. M-144 / M-157 numeric locale checkpoint (22 December 2026)

- Copied colour values and saved gradient positions, midpoints and angles
  now use a locale-independent dot-decimal format and parser.
- Separate frozen RC1 controls failed for copied colours and gradient
  round-trips in a private decimal-comma locale. Clean debug/release focused
  checks and the complete debug theme workflow passed. CI and test
  requirements now include locale source data for the private fixture.
- Audit progress is 66/470 addressed, 404 remaining. M-141 (palette
  import/export), M-154 (graphic replacement) and M-161 (running-command
  dismissal decision) remain. The reported theme-Apply delay is unresolved.
  WP-03 is still open.

### 3.240. M-154 graphic replacement checkpoint (22 December 2026)

- Graphic replacements now stage and close the copy before replacing the
  original. Direct new imports also detect failed writes and remove partial
  files; frozen FOX returned success on the injected write error.
- Frozen RC1 lost the old image under a file-size write limit. Clean
  debug/release checks covered failure and retry for new and replacement
  images, textures and patterns; the full debug theme workflow passed,
  including folder-import rollback.
- Audit progress is 67/470 addressed, 403 remaining. M-141 and M-161 remain
  in WP-03; the latter needs a dismissal decision. The reported theme-Apply
  delay is unresolved. Full package and portable validation are outstanding.

### 3.241. M-141 / L-091 palette file checkpoint (22 December 2026)

- `.gpl` exports now use GIMP format, while Swordfish format retains alpha.
  Export and import enforce valid names and 1–1024 colours. Staged writes
  protect existing files from write and close failures.
- Frozen RC1 exported a Swordfish header to `.gpl`. Focused clean debug and
  release tests passed format round-trips, bounds and injected write failure;
  the complete debug theme-workflow runner passed.
- L-091 moved from WP-17 as tightly coupled work. Audit progress is 69/470;
  401 remain. WP-03 still needs M-161, the real-profile delay investigation,
  independent review, clean full debug/release suites and portable checks.
  Ask the user about running-command dismissal before implementing M-161.

### 3.242. M-161 command-window dismissal checkpoint (22 December 2026)

- The user chose to keep running command windows open when Escape, Enter or
  window close is used; Cancel explicitly stops the command. Completed
  windows now delete themselves through every dismissal route.
- Frozen RC1 hid a running window on Escape. Focused debug and release tests
  passed running and completed dismissal routes and cancellation; the complete
  debug theme-workflow runner passed.
- All 23 WP-03 findings now have tested fixes. Audit progress is 70/470;
  400 remain. WP-03 remains open for the real-profile delay investigation,
  independent review, clean full debug/release suites and portable checks.

### 3.243. L-095 theme-property performance checkpoint (22 December 2026)

- Theme metadata records are parsed in one pass without changing validation,
  all-or-nothing updates or legacy migration. L-095 moved from WP-16 because
  it is directly connected to the user's theme-performance investigation.
- A synthetic debug/Xvfb 108-theme library with 1000 palette properties per
  theme took 9572/9470 ms for unchanged OK/changed Apply before the fix and
  846/1000 ms after it. Release after the fix took 579/813 ms. This is not a
  reproduction of the user's profile; its content and cause remain unconfirmed.
- Complete debug/release theme workflows passed, but a brief baseline control
  overlapped the release run; repeat it serially during package validation.
- The user reports both Apply and OK are slow, the folder is on a local disk
  and contains no backups. They are testing the same profile on an older build.
  Audit progress is 71/470; 399 remain. WP-03 review, complete debug/release
  suites and portable checks remain outstanding.

### 3.244. WP-03 review and validation in progress (22 December 2026)

- Independent package review reported no significant findings, with portable,
  real-profile performance and full cross-package lifecycle validation outside
  its completed review. Its accidental main-worktree parallel test builds
  collided on dependency files; tracked status was unchanged.
- An environment restart erased temporary builds and incomplete logs. Fresh
  `2160d05d` debug suite passed 18/18; release passed 17/18 after a 157 ms
  folder UI event exceeded the 150 ms limit. The isolated retry passed at
  75 ms, but the original failure remains recorded.
- Both suites revealed an enum-mismatch warning in the new command-window
  regression. It is corrected; focused debug/release runs pass without the
  warning. Full suites must be repeated on the corrected checkpoint. Root
  window and Debian package fixtures were unavailable. Portable validation,
  same-profile performance comparison and WP-03 closure remain outstanding.

### 3.245. WP-03 suite and Theme Editor follow-up (22 December 2026)

- The user tested the same profile in the older, previously fast build and
  saw the same delay. The whole profile is 1.3 GB with many images, themes
  and icon sets; the precise cause remains unknown.
- Clean debug/release suites on `31b2c58b` passed 18/18 at scale 1 with
  longest folder events 81/73 ms and no compiler warnings. Root-window and
  Debian install fixtures were unavailable. A clean amd64 Debian 10 portable
  build and AppRun/Xvfb smoke passed. Its known missing libarchive source
  notice means it must not be distributed.
- Renamed the private Theme Editor save method to resolve S19-FU-004. Clean
  debug/release rebuilds and focused saved-theme and cancelled-save tests pass.
  The separately enabled `-Woverloaded-virtual` check also reports the older
  shared `DialogBox::show` overload; review that API separately. Full package
  suites remain to be rerun after the private rename.

### 3.246. Interrupted WP-03 validation (22 December 2026)

- At `32f9ed1d`, debug passed 17/18 full suites; the Custom Actions UI
  expand/collapse click assertion failed and the isolated rerun passed.
  Release validation was interrupted by another Codespace restart and
  `/tmp` builds and logs were lost. Repeat both complete suites with logs
  in persistent session storage. Do not count the standalone rerun as a
  passing full suite.
- Source checkpoint `32f9ed1d` was pushed to `origin/portable-layout`.
  The user's profile remains slow on both old and new builds; its cause is
  not yet established. WP-03 remains open; stop at the next hard stop and
  do not start WP-05 without checking in.

### 3.247. WP-03 release validation checkpoint (22 December 2026)

- Clean release `36555b5d` passed 18/18 suites at timeout scale 1;
  longest folder event was 80 ms and no compiler warnings were found.
  The attended root-window and Debian installation fixtures were unavailable.
- The user requested immediate pushes and to hold at the next hard stop.
  Repeat clean debug validation, then assess the remaining real-profile
  performance and portable-notice limitations before closing WP-03.

### 3.248. WP-03 debug validation checkpoint (22 December 2026)

- Clean debug `d2ec7de5` passed 18/18 suites at timeout scale 1; longest
  folder event was 84 ms and no compiler warnings were found. The attended
  root-window and Debian installation fixtures were unavailable.
- Release `36555b5d` passed 18/18; the commits differ only in documentation.
  The portable smoke was on `31b2c58b`, before the private Theme Editor rename.
  The actual-profile delay and known missing libarchive notice remain open.
  Ask whether to close WP-03 with those limitations tracked separately.

### 3.249. WP-03 closed with accepted limitations (22 December 2026)

- The user approved closing WP-03 after all 24 audit findings had tested
  fixes and clean debug/release suites each passed 18/18. Independent package
  review found no significant issues, with cross-package lifecycle review
  outside its completed scope.
- Track the unexplained real-profile delay separately. The portable build is
  not distributable until the known libarchive licence notice is fixed;
  its smoke test preceded the final private-method rename. Root-window and
  Debian install fixtures were unavailable. No release or tag was created.
- Audit progress remains 71/470 addressed, 399 remaining. Stop here and
  check in with the user before starting WP-05.

### 3.250. Codespace stop handoff (22 December 2026)

- The user is stopping after WP-03 closure. On resume, restore context and
  wait for instructions before starting WP-05; WP-06 follows it.
- All 11 Critical audit issues have tested, pushed fixes. Audit progress is
  71/470 addressed, 399 remaining. The real-profile delay and missing
  portable libarchive licence notice remain separately tracked; do not
  distribute the smoke-test bundle.
- Preserve the 25 modified `.gmo` files and two untracked policy artifacts.
  No tag or release was created.

### 3.251. Libarchive notice and portable test build (23 December 2026)

- The user authorized resolving S19-FU-002 before delivering a portable test
  build and a separate printable procedure guide. Commit `4b95f014` was pushed
  to `origin/portable-layout`; it copies the hash-pinned libarchive 3.8.11
  source `COPYING` into `usr/share/doc/libarchive/COPYING`. The guide is also
  installed in the bundle as `TEST-PROCEDURES.txt`.
- Built a clean amd64 Debian 10 portable bundle from commit `0c378eaa`
  (including the corrected test guide):
  `Swordfish-Portable-0.0.5-rc1+test.20261223-1110.tar.gz` (84 MiB).
  Verified the archive includes the libarchive notice and test guide and that
  its SHA-256 checksum passes. AppRun displayed the main window and exited
  normally under Xvfb/Openbox after Alt+F4. Direct `xdotool windowclose` is
  not a valid WM-close test; it destroys the X window and triggered FOX's
  guard as expected. The normal WM-close smoke is the passing result.
- Staged the final archive, relative-path checksum and matching separate printable
  `TEST-PROCEDURES.txt` in ignored `build/download/`; served through private
  Codespaces port 8765 during this session. An unauthenticated request
  received HTTP 401, as expected for the private port. The direct URL was
  shared in the session, not recorded in this public repository. This is a
  test build, not a release.
- The guide covers the 71 completed audit fixes through WP-01–WP-04 and marks
  M-205 as incremental. Clean debug and release suites had already passed
  18/18 at scale 1 on the final WP-03 source; this notice-only packaging
  checkpoint did not rerun those full suites. The user's real-profile Apply/OK
  delay and unchanged-OK rewrite remain unconfirmed follow-ups. No release or
  tag was created; preserve the generated translations and policy artifacts.

### 3.252. Test build downloaded; testing handoff (23 December 2026)

- The user confirmed downloading the portable test build and printable
  procedure guide. The private server logged successful GETs for both files.
  Stopped the server and verified port 8765 is no longer forwarded or serving
  content; it was never made public.
- The ignored `build/download/` copy remains in the workspace, but the user
  has the downloaded files. Source branch `portable-layout` and
  `origin/portable-layout` are both at `9fa241f1`; 25 generated `.gmo` files
  and the two untracked policy artifacts remain untouched and unstaged.
- The user is beginning testing and will return with `resume` and results.
  No user testing results have been received yet. In particular, the Apply/OK
  delay and unchanged-OK rewrite on the 1.3 GB profile remain unconfirmed.
  Wait for the user's findings and instructions; do not start WP-05.

### 3.253. User test feedback and rendering trace (25 December 2026)

- The user reports the fixes tested in portable build
  `0.0.5-rc1+test.20261223-1110` passed. A loaded profile takes approximately
  three seconds subjectively for theme Apply/OK, compared with reasonable
  responsiveness on a clean profile; the cause is not confirmed.
- New feedback covers clipped Preferences/dialog sizing, flicker during resize
  and copying with solid, textured and image themes, and small thumbnails and
  left-pane previews. The user requests 96/128/192/256-pixel thumbnail sizes
  separately from icon sizes and better resizing quality.
- The user supplied recordings and screenshots in ignored `build/`, including
  Caja and Double Commander resize comparisons. They prefer updates during
  resize rather than a static display until resize completes. The recordings
  are local evidence, not committed artifacts; do not assume they survive
  Codespace replacement.
- Agreed to a short rendering root-cause investigation before WP-05 and
  WP-06, and to commit and push each verified step promptly. The first
  [code trace and measurement plan](docs/audit/FIX-LOG.md#user-test-feedback-and-rendering-investigation-25-december-2026)
  records candidate paint, image-rebuild and copy-event paths; no cause or
  performance target has been verified and no fix has been implemented.
  Preserve the 25 modified `.gmo` files and two untracked policy artifacts.

### 3.254. Rendering investigation: image-overlay CPU cost (25 December 2026)

- Added a reproducible synthetic benchmark of the existing image-overlay
  calculation. At 1600 x 900, three release-optimized runs measured Fit/Fill
  medians of roughly 32–34 ms and Tile roughly 5.7 ms on the shared Codespace.
  Each output was checked against its equal-size opaque input. The
  [fix log](docs/audit/FIX-LOG.md#rendering-investigation-isolated-image-overlay-measurement)
  records the per-run ranges, build command and limitations.
- These are component elapsed times, not display frame times or proof of the
  flicker root cause; no-image flicker needs a separate explanation. The user
  videos are not controlled equal-workload or high-refresh comparisons.
  No application fix or package closure is claimed.

### 3.255. Rendering investigation: solid splitter repaint probe (25 December 2026)

- A clean release source export with temporary paint instrumentation was
  exercised under Xvfb/Openbox. Three scripted solid-background divider drags
  produced 73–76 list paint calls each; most damage rectangles covered an
  entire list, while three idle controls produced none. The
  [fix log](docs/audit/FIX-LOG.md#rendering-investigation-solid-background-splitter-probe)
  records geometry, limitations, the instrumentation patch and driver.
- These are not display frames and do not prove redundant work or visible
  flicker. The probe does not establish the invalidation source or measure
  scroll/copy.

### 3.256. Rendering investigation: layout invalidation ablation (25 December 2026)

- A temporary, disposable-build-only ablation of the unconditional update in
  `IconList::layout()` reduced paint-handler counts during the synthetic
  splitter drag; restoring the call brought them back. The
  [fix log](docs/audit/FIX-LOG.md#rendering-investigation-layout-invalidation-ablation)
  records the three runs per condition and the reproducible diagnostic patch.
- This implicates a contributor to repaint activity, not a proven flicker
  cause or a safe fix. Different resize event coalescing, logging overhead,
  drawing correctness, images, scroll, copy and real-display presentation
  remain limitations. The repository application source was not modified.
  Check in before starting a rendering fix or WP-05.

### 3.257. Rendering investigation: scroll paths (25 December 2026)

- The user noted that the measured 32–34 ms image-overlay calculation is
  slower than the provisional 16.7 ms 60 Hz frame budget. The calculation is
  synchronous, but its component timings are not presented frame times.
- A controlled Xvfb scroll probe compared a solid list with a window-fixed
  gradient. Solid damage rectangles were small; the gradient path typically
  repainted at least 85% of the list widget on each paint. The
  [fix log](docs/audit/FIX-LOG.md#rendering-investigation-solid-versus-gradient-scrolling)
  records three runs per condition and the reproducible instrumentation.
  Background-fixed scrolling intentionally avoids smearing, and the result
  does not measure real-display flicker or prove the effect path is faulty.
- No rendering fix or new audit package has been started.

### 3.258. Rendering investigation: independent-copy refreshes (25 December 2026)

- A controlled 256 MiB local copy showed three main-process transfer refresh
  callbacks per run, each followed within 50 ms by full paints in both lists
  in three runs. Three idle controls had no callbacks or full-list paints.
  Neither pane displayed the destination. The [fix log](docs/audit/FIX-LOG.md#rendering-investigation-independent-copy-refresh-trace)
  records reproduction, process identity checks and limitations.
- The worker has its own `FXApp`, so its `repaint()` does not directly
  repaint the main application's windows. Change notifications cause the
  main manager to force-scan both lists, a more concrete repaint lead.
  Real-display flicker and other copy paths remain unconfirmed; preserve timely
  file-list updates. Review findings with the user before starting a rendering
  fix or WP-05.

### 3.259. WP-05: containing-destination checkpoint (25 December 2026)

- The user directed WP-05, then WP-06, with each verified step pushed promptly.
  Copy, move and link now reject an existing destination directory containing
  the source, including symlinked paths and nested bind-mount aliases. An
  uncheckable parent path is reported instead of proceeding.
- The [fix log](docs/audit/FIX-LOG.md#wp-05-h-01-containment-checkpoint-25-december-2026)
  records baseline failures, 33 passing focused debug cases and the existing
  file-copy regression. The concurrent transfer race remains open; package
  review and clean debug/release full suites are still required. The audit
  count has not changed yet. Continue WP-05 with H-02 and destination types.
- Rendering remains an investigation, not a production fix. Preserve timely
  refreshes, the uploaded visual evidence and the existing generated worktree
  artifacts. No tag or release was made.

### 3.260. WP-05: directory-symlink replacement checkpoint (25 December 2026)

- Copy and cross-device move now replace the selected directory symlink
  itself instead of writing to a same-named file inside the linked directory.
  Directory merges follow the same corrected path.
- Eight cases failed on the frozen baseline by overwriting that linked file;
  they passed on the fixed debug build, including `.part` collision checks.
  See the [fix log](docs/audit/FIX-LOG.md#wp-05-h-02-directory-symlink-checkpoint-25-december-2026).
  Continue with H-03; the concurrent race and WP-05 package checks remain open.

### 3.261. WP-05: special-destination safeguard (25 December 2026)

- Existing FIFO, socket and other nonregular destinations now use staged
  replacement. Native direct writes check the opened type before truncation,
  and report failures without truncating an existing file. The focused debug
  transfer suite passed 34 cases, including baseline-failing FIFO, socket,
  substitution, stat and truncate probes; the containment suite passed 33.
- H-03 remains open: with GIO and staging set to Never, a concurrent
  substitution after the type check can still direct data into a special
  file. The [fix log](docs/audit/FIX-LOG.md#wp-05-h-03-special-destination-checkpoint-25-december-2026)
  records this and the lack of a real-device test. Continue WP-05 with H-04
  and the concurrent-publication work; full package verification remains.

### 3.262. WP-05: native output finalization (25 December 2026)

- Native copy output-close failures are now reported before success or staged
  publication. Native cross-filesystem moves also sync data before source
  removal. Five focused failure cases failed on baseline; the three move cases
  removed their sources. Two staged-sync controls passed before and after.
- After a clean header-dependent debug rebuild, the transfer runner passed
  41 cases and the containment runner passed 33. See the
  [fix log](docs/audit/FIX-LOG.md#wp-05-h-04-native-output-finalization-checkpoint-25-december-2026).
  GIO/MTP move finalization and the transfer races remain open; the package
  has not had its closing review or full debug/release suites.

### 3.263. WP-05: GIO move finalization (25 December 2026)

- GIO cross-filesystem moves now check and sync the copied regular file before
  deleting the source, failing safely if the backend cannot support it. The
  focused debug transfer suite passed 55 cases, including fourteen fake-GIO
  cases that failed at baseline. Actual MTP testing remains unavailable.
- See the [fix log](docs/audit/FIX-LOG.md#wp-05-h-04-gio-move-finalization-checkpoint-25-december-2026).
  H-03's GIO substitution race and the broader publication race remain open.
  Continue with H-05; package closure checks and counts are unchanged.

### 3.264. WP-05: directory identity and aliased self-copy (25 December 2026)

- Directory recursion now uses device and inode together. The two injected
  cross-device collisions omitted a subtree at baseline; both preserve it in
  the debug regression. A separately discovered symlink-parent self-copy
  created a partial destination and reported success at baseline. Copy and
  move now reject such targets before changing either tree and report an
  ancestor-check failure.
- The clean-rebuilt debug file-copy and containment runners passed 62 and 33
  cases respectively, including bind mounts, ordinary same-folder directory
  copies and symlink-copy compatibility. See the
  [fix log](docs/audit/FIX-LOG.md#wp-05-h-05-directory-identity-checkpoint-25-december-2026).
  Next: H-06 and remaining WP-05 transfer races. Package closure checks and
  issue counts are unchanged.

### 3.265. WP-05: directory enumeration errors (25 December 2026)

- Directory copy/move now report read and close failures rather than treating
  them as successful end-of-directory. Six injected failure cases failed on
  baseline; two stale-`errno` controls passed both before and after.
- The debug file-copy and containment runners passed 70 and 33 cases,
  respectively, including bind mounts. Cross-filesystem moves are incremental,
  so children moved before an error are not rolled back. See the
  [fix log](docs/audit/FIX-LOG.md#wp-05-h-06-directory-enumeration-checkpoint-25-december-2026).
  Next: remaining WP-05 issues and transfer races; package closure checks and
  issue counts are unchanged.

### 3.266. WP-05: GIO exact-target checkpoint (25 December 2026)

- Fixed a newly reproduced GIO staged-copy failure: real `gio move` rejects
  the previous `-f` option. Both copy and staged publication now use `-T` so
  GIO does not reinterpret the final target as a directory. Staging choices
  are unchanged. Two controlled directory-substitution cases and a real-GIO
  staged replacement pass; the preceding checkpoint failed all three.
- Debug transfer and containment runners passed 73 and 33 cases respectively.
  The substitute tests use a mock; real GIO was tested on a local filesystem,
  not an MTP device. See the
  [fix log](docs/audit/FIX-LOG.md#wp-05-gio-exact-target-checkpoint-25-december-2026).
  H-03's special-file race and the wider publication race remain open.
- Further local-GIO probes found that `gio copy -T` can block on a FIFO
  without a reader, and `gio copy -i -T` reports exit zero when an overwrite
  is declined at EOF. This makes its exit status alone unsuitable as proof
  of an exclusive copy; neither probe tests an actual MTP backend.

### 3.267. WP-05: GIO staged-name collisions (25 December 2026)

- The user authorized safety staging on MTP even when Never is selected.
  It is not enabled yet: staged-output ownership and publication still need
  protection against later path substitution.
- GIO staged copies now request no-overwrite behavior and do not trust a
  zero exit accompanied by command output. Existing or late regular/FIFO
  `.part` collisions are preserved, and a nonregular observed output is not
  published. The debug transfer and containment runners passed 79 and 33
  cases. See the
  [fix log](docs/audit/FIX-LOG.md#wp-05-gio-staged-name-collision-checkpoint-25-december-2026).
  Direct GIO and broader transfer races and actual MTP verification remain open.
- Local `gio save -c` was also evaluated as an exclusive stream-creation
  alternative. Unlike `gio copy`, it did not preserve the test source's mode
  or modification time, so it is not a safe drop-in without metadata handling.

### 3.268. WP-05: directory-mode restoration (25 December 2026)

- Newly created copied directories now restore source permission and special
  mode bits after recursive population. An injected `chmod` failure is reported
  instead of claiming success. Existing destination directories in merge
  operations keep their existing modes.
- A focused frozen-baseline worktree failed the mode assertion at
  `69b03c20`; the fixed focused run passed. The debug file-copy runner passed
  79 cases and the containment runner passed 33. Independent diff review found
  no significant issues.
- Preserve the 25 modified `.gmo` files and untracked policy artifacts outside
  checkpoints. H-03, actual MTP behavior, broader transfer races and package
  closure remain open.

### 3.269. WP-05: MTP H-03 staged-output completion (25 December 2026)

- MTP/GIO regular copies now stage output even when the local staging preference
  is Never, preventing a direct external-GIO write from following a substituted
  destination. Local Never behavior remains unchanged.
- A frozen-baseline focused control failed and the fixed control passed. The
  complete file-copy regression passed, and independent diff review found no
  significant issues.
- Actual MTP hardware, backend publication races and full package closure remain
  open. Preserve generated `.gmo` and policy artifacts unstaged.

### 3.270. WP-05: M-007 symlink replacement (25 December 2026)

- Replacing a file or symlink now creates a bounded sibling temporary symlink
  first, verifies it, and atomically renames it over the old destination.
  Temporary symlink or rename failures preserve the existing destination.
- Frozen baseline `69b03c20` failed the injected failure control; the fixed
  isolated control passed. The containment runner fixture was corrected so
  the M-007 case runs once with a unique root.
- Full WP-05 package and cross-platform directory replacement validation remain
  open. Preserve `.gmo` and policy artifacts unstaged.

### 3.272. Render engine: viewport double-buffering and idle-refresh decoupling (27 December 2026)

- Scope: independent root-cause analysis and implementation on the
  `render-engine-overhaul` branch addressing idle flicker, copy strobing, and
  gutter text clipping.
- Empirical findings from user log analysis (`ui.log`, `listing-diagnostic.log`):
  1. Idle flicker was caused by FUSE directory polling (`fuse-rescan`) every 3 s
     and periodic rescans (`counter-zero`) every 30 s calling `recalc()`
     unconditionally in `FileList::listItems()` despite 0 item changes, triggering
     complete expose events on the unbuffered X11 window.
  2. Gutter text flashing was caused by `IconItem::drawDetails` calling
     `dc.clearClipRectangle()`, stripping the gutter protection clip during
     repaints and allowing filename/date text to leak into the gutter.
  3. Copy strobing was caused by unthrottled 200 ms progress notifications in
     `TransferManager::changed()` issuing `scan(true)` to both panes.
- Changes implemented:
  - `src/FileList.cpp`: track `itemsChanged` during `listItems()`; only call
    `recalc()` if items were actually added, removed, or changed.
  - `src/IconList.cpp`: restore viewport clipping bounds instead of clearing
    clipping in `IconItem::drawDetails`.
  - `src/IconList.cpp` & `src/IconList.h`: add native off-screen double-buffering
    via `FXImage` backbuffer in `IconList::onPaint()`, blitting completed frames
    atomically via `screenDc.drawArea()`.
  - `src/Transfer.cpp`: throttle transfer refresh notifications from 200 ms to
    1000 ms.
- Test verification:
  - User live test of build `Swordfish-Portable-0.0.5-rc1+test.20261227-0018-doublebuf-amd64`
    confirmed: **no flicker at rest (idle flicker completely eliminated)**,
    gutter text leak resolved, and resize tearing significantly dampened.
  - New defect reported during narrow-pane resize: shrinking a pane to very narrow
    width causes a horizontal scrollbar to appear at the top and vertically
    compresses the tab buttons / labels (recorded in screenshot `scrolbar.png`).
  - Slight residual flicker noted in the active copy target pane due to ongoing
    `scan(true)` calls during file chunk progress.
- Status: changes committed to `render-engine-overhaul` (`cdbfed41`). Ready for
  next session to address the narrow-pane scrollbar layout bug and copy target
  refresh isolation.


### 3.273. Render engine: narrow-pane tab bar layout and copy-target refresh isolation (27 December 2026)

- Scope: resolving narrow-pane tab bar horizontal scrollbar compression bug and
  isolating file transfer progress refreshes to destination panels.
- Issues addressed:
  1. *Narrow-pane tab bar compression & top scrollbar*:
     In `FilePanel.cpp`, `tabscroll` was instantiated with `VSCROLLER_NEVER` but without
     `HSCROLLER_NEVER`. When shrinking a pane so that tab buttons overflowed horizontally,
     `FXScrollArea::layout()` activated its horizontal scrollbar, subtracting scrollbar height
     from the viewport and placing the chunky scrollbar over the tab buttons / headers.
     Fixed by adding `HSCROLLER_NEVER`, sizing `tabscroll` to clean button height, and
     adding automatic scroll-into-view for the selected tab in `TabButtons::setCurrentTab()`.
  2. *Copy refresh isolation*:
     In `Transfer.cpp`, `TransferManager::onRefresh()` previously unconditionally forced
     `scan(true)` on both file panels, triggering list rescans on the source panel and any
     unrelated pane. `TransferWatch` now tracks destination parent directories, and
     `TransferManager::onRefresh()` only refreshes panels displaying those active destinations.
- Verification:
  - Clean compilation with zero warnings.
  - Portable AppDir bundle built successfully:
    `build/Swordfish-Portable-0.0.5-rc1+test.20261227-1425-narrowtabs-amd64.tar.gz`.
- Status: staged and committed to `render-engine-overhaul`.


### 3.274. WP-05: M-008, M-009, M-010 and L-004 error-handling and safety checkpoints (27 December 2026)

- Scope: addressing remaining File operations error-handling and safety findings in `File.cpp`, `Transfer.cpp`, and `ExtractProgress.cpp`.
- Issues addressed:
  1. *M-008 (Recursive ownership/permission enumeration errors)*:
     In `File::rchmod` and `File::rchown`, `readdir` loop termination did not distinguish
     normal end-of-directory from a read error. Now tracks `errno` on null return and
     propagates `-1` when a directory read fails, preventing false success.
  2. *M-009 (File deletion progress suppression / cancellation lock)*:
     In `File::remove`, replaced the static `ISDIR` boolean flag with an instance member
     `removingDirectory` scoped with RAII/saved state per recursive directory removal.
     Single-file and top-level removals now correctly update progress and check cancellation.
     Also added `errno` verification to `File::remove`'s directory enumeration.
  3. *M-010 (Transfer request serialization pre-flight bounds)*:
     In `Transfer.cpp::writeRequest()`, added per-item buffer size checking before writing
     to the temporary file to fail with `E2BIG` before exceeding `maxRequestSize` (64 MiB).
  4. *L-004 (Archive progress parsing truncates filenames ending in OK)*:
     In `ExtractProgress.cpp::itemName()`, changed the suffix check from naked `"OK"` to
     `" OK"` or `"\tOK"`, preventing truncation of valid filenames like `BOOK` or `reportOK`.
- Verification:
  - Clean compilation with zero warnings.
  - Portable AppDir bundle built successfully:
    `build/Swordfish-Portable-0.0.5-rc1+test.20261227-1448-wp05batch-amd64.tar.gz`.
- Status: staged and committed to `render-engine-overhaul`.

### 3.276. Tab bar geometry & scrollbar contrast refinements (27 December 2026)

- Scope: user feedback on tab strip height, tab label separation padding, rounded tab corner radius, and scrollbar slider/track contrast.
- Issues addressed:
  1. *Tab button vertical height (`tab-hight.png`)*:
     Restored `tabscroll` height in `FilePanel.cpp` to the original full baseline formula:
     `fontHeight + 12 + tabscroll->horizontalScrollBar()->getDefaultHeight()`. This completely resolves lower label clipping (such as descenders on letters `p`, `g`, `y`) while retaining `HSCROLLER_NEVER | VSCROLLER_NEVER`.
  2. *Tab label separation padding*:
     In `TabButtons.cpp`, increased horizontal spacing between tab frames (`hspacing`) from 2 to 3 pixels for distinct visual separation between tabs.
  3. *Rounded corner radius*:
     In `TabButtons.cpp` (`TabFrame::onPaint`), increased corner radius from 4 to 5 and updated corner point rendering to draw a smoother, slightly larger rounded upper corner profile.
  4. *Scrollbar slider, track, and grip contrast*:
     In `moderncontrols.cpp` (`FXScrollBar::onPaint` and `drawGradientScrollButton`), addressed low contrast between the slider thumb, trough track, and grab handle dashes:
     - Track: dark themes use a recessed, darkened trough (`0.70x–0.75x`), and light themes use a sunken, dimmed trough (`0.92x–0.95x`).
     - Thumb: elevated with distinct gradient contrast (`1.35x` to `1.10x` on dark themes, `0.82x` to `0.72x` on light themes) and clear border framing.
     - Grab handle (3 dashes): drawn as a paired highlight and shadow emboss for tactile clarity across all color themes.
  5. *Follow-up To-Do for Next Build (`scrolbar-color-1.png`)*:
     In dark themes with medium/light custom scrollbar color configurations (e.g. `Gray-Blue` with `#9CBACD`), determine dark/light environment from `getApp()->getBaseColor()` rather than `backColor`. Recess the trough track to match the surrounding dark container (`0.80 * baseColor` ~ `RGB(28, 38, 48)`), allowing the light thumb slider (`RGB(156, 186, 205)`) to stand out boldly with a distinct 4.5:1 contrast ratio. Scheduled for implementation with the next test build.
- Verification:
  - Clean compilation with zero compiler warnings under `-Wall -g -DDEBUG`.
  - All non-GUI regression test suites passed (icon links, network discovery, portable launcher, custom actions).
  - Portable AppDir package generated:
    `build/Swordfish-Portable-0.0.5-rc1+test.20261227-1821-tab-and-scrollbar-fixes-amd64.tar.gz`.
- Status: staged and committed to `render-engine-overhaul`.



### 3.275. Render engine & file ops: tab bar height restoration, inactive pane tab activation, and remote copy chmod error handling (27 December 2026)

- Scope: addressing user test feedback on squished tab buttons, inactive pane tab clicks, and remote SMB share chmod errors during copying.
- Issues addressed:
  1. *Tab button vertical squish (`tab-lable-error.png`)*:
     In `FilePanel.cpp`, `tabscroll` height was previously reduced to `fontHeight + 12` (~26px),
     which clipped the tab labels and buttons vertically because `TabButtons` and `TabFrame`
     have vertical padding and borders. Restored `tabscroll` height to `fontHeight + 20` (~36px)
     while retaining `HSCROLLER_NEVER | VSCROLLER_NEVER`.
  2. *Clicking tab in inactive pane*:
     In `TabButtons.cpp` (`TabDragButton::onLeftBtnPress`), clicking on any tab button in an
     inactive pane now immediately activates that pane (`filepanel->setActive()`).
  3. *Remote share permission error during copy (`copy-permission-errorr-2.png`)*:
     In `File.cpp` (`File::copydir`), copying directories to remote mounts (Samba/CIFS over GVFS,
     MTP, etc.) failed with "Operation not supported" because remote servers do not support POSIX
     `chmod(2)`. Now ignores `EOPNOTSUPP` / `ENOTSUP` (and `EPERM` / `EACCES` on remote filesystems
     or under `/gvfs/`), allowing folder copies to complete without false error dialogs.
- Verification:
  - Clean compilation with zero warnings.
  - Portable AppDir bundle built successfully:
    `build/Swordfish-Portable-0.0.5-rc1+test.20261227-1650-feedbackfixes-amd64.tar.gz`.
- Status: staged and committed to `render-engine-overhaul`.


### 3.290. WP-08: fixed buffers and in-place C string edits (29 December 2026)

- Delivered H-31: `xf_pathsize` appended into the caller's fixed path buffer; it
  now takes `const char*` and builds each child path in an `FXString`.
- Delivered H-32: `xf_substitutecase` now builds the result in a growable
  `FXString`; the unsafe in-place `xf_replacestring` is removed (no other caller).
- Delivered H-33: every history-row `xf_strlcpy` passes the row size
  (`MAX_COMMAND_SIZE`, `MAX_PATTERN_SIZE`, `MAX_FIND_SIZE`, `MAX_SERVER_SIZE`,
  `MAX_SHARE_SIZE`, `MAX_DOMAIN_SIZE`, `MAX_USER_SIZE`) instead of the source
  length, across `XFileExplorer.cpp`, `FilePanel.cpp`, `FileDialog.cpp` and
  `ConnectDialog.cpp`; two same-shape `buf` copies use `sizeof(buf)`.
- Delivered H-34: `ColorWell::onMiddleBtnRelease` frees `pointer`, not `color`.
- Delivered M-080: `FXString::vformat` sizes exactly with `vsnprintf`/`va_copy`.
- Delivered M-187: the chunked media download parses an unsigned bounded chunk
  size and streams each chunk instead of buffering it.
- Tests: new `tests/buffer-safety-regression.cpp` and
  `run-buffer-safety-regression.sh`, wired into `tests/run-all.sh`. R1: the test
  aborts on frozen baseline `69b03c20` (H-31 canary; H-32 inside
  `xf_substitutecase`; M-080 inside `format`) and passes on the fix on clean debug
  and release builds (0 warnings). Issue counts: 114 of 470 addressed, 356 remain.
  WP-08 closure (full container suites, H-33/H-34/M-187 focused tests,
  independent review, check-in) remains; preserve generated `.gmo` and policy
  artifacts unstaged.


### 3.289. WP-07: Properties recursive permission bits and unchanged multi Accept (29 December 2026)

- Delivered H-07 (S17-007): a recursive Add or Clear replaced unrelated
  permission bits because `File::chmod`/`rchmod` applied one absolute mode to
  every child, precomputed by the caller from the top item's mode. `File.h` now
  defines `ChmodOp` (`SET`/`ADD`/`CLEAR`); `File::chmod`/`rchmod` take the
  operation plus the marked mask and compute the result against each item's own
  mode (`chmodApply`). Only Set assigns an identical mode to all. Both Properties
  accept paths pass the operation.
- Delivered H-08 (S11-003): `onCmdAcceptMult` re-owned and re-applied the first
  file's mode to every selected file even when nothing was changed. The multi
  constructor records `oldusr`/`oldgrp`; Accept now runs chown only when the
  owner/group changed or recursively, and chmod only when
  `(mode != orig_mode) || recursive`.
- Tests: new `tests/properties-regression.cpp` and `run-properties-regression.sh`,
  wired into `tests/run-all.sh`. R1: the exact test aborts on frozen baseline
  `69b03c20` at `clearChild == 0600`; a variant prints `clearChild=0755` (want
  `0600`), `addChild=0775` (want `0620`) and aborts at `twoPath == 0666`. The fix
  passes on clean debug and release builds (4 PASS + OK, exit 0 each).
- R6 independent review found no defect beyond the H-34 verification limitation.
- Package closure (29 December 2026): fresh exports at `980be8ff` plus the updated
  tests; the full suite reproduced in the `swf-ci-deps` container passed **21/21
  on both debug and release** (2 container-only unavailabilities:
  `system-integration`, `command-link`), and GitHub *Native regressions* run
  `52590494898` on `a3fad9c7` completed with `regressions (debug)` and
  `regressions (release)` both `success`. H-33 and M-187 are R1-verified; H-34 is
  verified by review (a runtime reproduction needs a native colour selection).
  WP-08 is closed. Issue counts: 117 of 470 addressed, 353 remain. Next: WP-09
  (Shell, credential and process boundaries), after the user's check-in. Preserve
  generated `.gmo` and policy artifacts unstaged.


### 3.288. WP-06 closure (29 December 2026)

- **Package closed.** All 23 WP-06 issues (Trash, Restore, rename, New File,
  clipboard) are addressed and verified: H-09 H-10 H-11 H-13 H-14 H-15 H-16
  H-18 H-30 H-44 M-021 M-024 M-025 M-028 M-046 M-049 M-054 M-059 M-074 M-075
  M-202 L-023 L-159. **109 of 470 addressed, 361 remain** (unchanged, closure
  adds no issue). Stage evidence is in the fix log per-issue sections.
- **Clean builds (R4/R9).** Fresh `git archive HEAD` (`a734f468`) exports under
  `/tmp`: `--enable-debug` `make -C src clean` + build **EXIT 0, 0 warnings**
  (92 s); `--enable-release` the same **EXIT 0, 0 warnings** (123 s). Only
  `swordfish-preview` is skipped on this host (no `librsvg-2.0`/`poppler-glib`/
  `libraw_r` dev files), a known accepted local limitation.
- **Full suite, both configurations (R4/R8).** The workflow's *Native
  regressions* job was reproduced in the `swf-ci-deps` container (Ubuntu 24.04,
  workflow packages, all dev libs, `openbox`/`rsvg-convert`/`ffmpegthumbnailer`),
  run as unprivileged uid 1000 with `--shm-size=2g`. Debug and release each:
  configure/build **0**, `tests/run-all.sh` **19 suites passed, 2 unavailable**,
  timeout scale 1. The two unavailabilities are container-only and exit 77:
  `system-integration` (private-directory-chain) and `command-link` (no Docker
  daemon). GitHub CI runs `52540810123` (`9f405670`, H-18 code) and
  `52530026022` (`64a221d6`, H-09/H-15/H-16/test-only) both passed
  `regressions (debug)` and `regressions (release)`; `a734f468` is documentation
  only after `9f405670`.
- **Local-host note.** A non-container `tests/run-all.sh` on the clean debug
  tree gave 14 passed / 7 failed, all environmental: `preview`,
  `portable-profile`, `custom-actions-ui` (missing `ffmpegthumbnailer`/
  `openbox`/`rsvg-convert`), `system-integration`, and `archive-folder` /
  `theme-workflow` (assertions reproduced on the stashed baseline), plus
  `folder-expansion` (responsiveness test 154–167 ms against the fixed 150 ms
  limit while the owner's desktop run — a portable Swordfish and a mounted SMB
  share — was active). The same `folder-expansion` passed at scale 1 in the
  container. Recorded; the container and CI runs are authoritative.
- **Independent review (R6).** The whole WP-06 diff (`860a0889..HEAD`, 25
  files, +1312/−353) was reviewed against the issue text: no defects. Both
  panels' clipboard paths, all rename callers (inline, bulk, context menu,
  `DirPanel::onCmdDirMan`), all `file://` producers and both New File entry
  points were checked; `getItemFullPathname` keeps its fallback and `labels[]`
  is `NMAX_COLS + 3`, so the new loops are in range. One cosmetic note (a
  redundant brace block in `DirList::onDNDDrop`). WP-06 changes are non-visual,
  so no screenshot set was produced.
- **Check-in / next.** WP-06 is closed. The next package is WP-07 (Properties,
  H-07/H-08), to start after the user's check-in (R10). Preserve generated
  `.gmo` and policy artifacts unstaged.


### 3.287. WP-06: Stage 3 H-18 media download row identity (29 December 2026)

- Delivered H-18 (S4-006): `FilePanel::onCmdMediaDownload` saved the selected
  media rows as integer indices and, after the modal Download destination
  dialog, re-read `getItemFilename(index)`/`getItemPathname(index)` from the
  then-current list. A media listing rebuilt while the dialog was open could
  queue the wrong file, and an out-of-range index aborted the process
  (`FileList::getItemFilename` -> `exit(EXIT_FAILURE)`).
  1. `src/FilePanel.cpp` (`onCmdMediaDownload`): the selection is snapshotted
     before the dialog as stable `(name, pathname)` pairs. After the dialog each
     stored path is resolved with `RemoteDirectory::mediaLink(path)` (which
     re-resolves the stream address from the current listing) and skipped
     explicitly when the file is no longer listed. No post-dialog row number is
     used. `<utility>` was added to the includes.
- Tests: `tests/folder-expansion-regression.cpp` adds an H-18 block. It browses
  the fake DLNA server's `Music` folder, selects `Song One.mp3`, and while the
  destination dialog is open rebuilds the rows so the saved number no longer
  exists (`MediaDownloadRebuild`); it asserts the app survives and downloads the
  chosen file.
- Test-harness robustness: the folder-expansion fixture's interposed
  `fopen`/`setmntent`/`unlink` called `FXString::empty()` (reads `str[-1]`).
  libselinux's dynamic initializer opens `/proc/filesystems` through the
  interposed `fopen` before the static `FXString`s are constructed, so the suite
  aborted with SIGSEGV on this host. The wrappers now test `text()` (a pointer
  read) first, which is safe during dynamic init and inert elsewhere.
- R1: on frozen baseline `69b03c20` the same H-18 block aborts with
  `FileList::getItemFilename: index out of range.` (exit 1); the fixed build
  prints the new PASS line.
- Verification: clean debug rebuild after `make -C src clean`; the
  folder-expansion suite passes (exit 0, longest GUI event 143 ms), and
  `filename-identity`, `clipboard` and `search-window` pass on the same build.
- Issue counts: 109 of 470 addressed, 361 remain. WP-06 Stage 3 is complete;
  package closure remains.
- Committed as `9f405670` and pushed to `origin/portable-layout` (verified:
  `origin/portable-layout` == `9f405670`). CI *Native regressions* run
  `52540810123` on `9f405670` completed with `regressions (debug)` and
  `regressions (release)` both `success`.



### 3.286. WP-06 Stage 3: CI clean on 64a221d6 (29 December 2026)

- The release failure on `ce4a75e3` was the same test-only wording check: with
  the release build and the longer nested fixture path, FOX breaks the
  MessageBox label *inside* the word (`"… race.txt already e\nxists"`), so
  collapsing whitespace to one space still missed. Reproduced in the
  `swf-ci-deps` release container with `tests/run-all.sh` (19 suites passed,
  only `filename-identity` failed; `command-link` unavailable for lack of a
  Docker daemon).
- Fix: `squashSpaces()` removes all whitespace before comparing
  (`"alreadyexists"`), for the existing-name and race cases. No product change.
  Verified in the release container at the failing path depth and in the local
  debug build.
- **GitHub run `52530026022` (commit `64a221d6`)**: `regressions (debug)` and
  `regressions (release)` both `success`. This run contains H-09 (`e3148168`),
  H-16 (`44df3bab`), H-15 (`553e97a4`) and both test-only corrections
  (`ce4a75e3`, `64a221d6`), so Stage 3 is CI-clean.
- Issue counts: 108 of 470 addressed, 362 remain. WP-06 Stage 3 still has H-18
  open; package closure (full debug and release suites, independent review,
  check-in) also remains.
- Committed as `64a221d6` and pushed to `origin/portable-layout` (verified).


### 3.285. Safeguard: bounded waits, poll cap, no open-ended polling (29 December 2026)

- The user asked for a hard safeguard after a session spent roughly an hour
  polling a Docker container that was running a full release suite: each
  `sleep` in the agent terminal was cut short when the next command started, so
  the poll cycle advanced only seconds per round trip and looked like an endless
  loop. A loop counter or timer requested earlier had not been implemented.
- Added a standing **bounded waits** rule to `.clinerules` (new section 6),
  `AGENTS.md` and `.github/copilot-instructions.md`:
  1. Long builds, suites, container runs and CI checks are started detached
     (`setsid nohup <cmd> > /tmp/run.log 2>&1 </dev/null &`).
  2. Waiting is done with one command that carries its own deadline, e.g.
     `timeout 240 bash -c 'until grep -q "^EXIT:" /tmp/run.log; do sleep 10; done'`.
  3. **Poll cap:** at most 10 checks per target, counted in a file such as
     `/tmp/poll-<target>.count`; on reaching the cap the agent stops and reports
     the state and log path instead of continuing.
  4. A GitHub run counts as verified only when the API reports
     `status: completed` plus each job's `conclusion`; job logs need
     authentication, so a failure is reproduced in the `swf-ci-deps` container
     (Ubuntu 24.04 with the workflow's packages, unprivileged `runner` user) and
     that is stated in the fix log.
- Applied in this same session: `/tmp/poll-ci-rel.count` capped the release
  container wait, which finished on the first bounded check and reproduced the
  release failure of the new suite.


### 3.284. WP-06 Stage 3: CI correction for the new suite (29 December 2026)

- GitHub *Native regressions* run `52508847967` failed both jobs on the H-16
  commit `44df3bab`; the build step passed and `tests/run-all.sh` failed.
- Cause: a test-only assertion. The new suite required the error box text to
  contain `"already exists"`, but under `run-all.sh` the fixture path is longer
  (the suite's temporary directory is nested inside the run-all one), the
  MessageBox wraps the message, and the collected label text reads
  `"… already \nexists"`. The product refused the name and kept the file.
- Reproduction: `swf-ci-deps` (Ubuntu 24.04 with the workflow's packages) ran
  `tests/run-all.sh` on `44df3bab`: 19 suites passed, `filename-identity` failed
  on the wrapped text, `command-link` unavailable inside the container (no
  Docker daemon).
- Fix: `collapseSpaces()` normalises runs of whitespace before the comparison in
  the existing-name and race cases; no product change. Verified in the same
  container against the current code with a long `SWORDFISH_TEST_TMPDIR`:
  the whole `filename-identity` suite passes.
- Committed as `ce4a75e3` and pushed to `origin/portable-layout`.


### 3.283. WP-06: Stage 3 H-15 rename outcome and search row retarget (29 December 2026)

- Delivered H-15 (S4-009, S17-013): `File::rename` returned `true` for Skip and
  for a numbered conflict rename, so `FilePanel::onCmdInlineRename` published the
  requested target to the search row after a failed, skipped or numbered rename;
  the row then pointed at an existing unrelated file.
  1. `src/File.h`/`.cpp`: `rename()` gained an optional `FXString* resolvedTarget`
     (same convention as `fmove`/`frestore`): on a true result it is empty for
     Skip and holds the destination actually used otherwise.
  2. `src/FilePanel.cpp`: `onCmdInlineRename` retargets the search row only when
     a destination came back, selects that destination, and updates the trash
     sidecar for the actual destination. `bulkRename` and the context-menu
     rename pass the out-parameter and only clean the trash sidecar when a
     destination was produced.
  3. `src/DirPanel.cpp`: `onCmdDirMan` rename does the same for the tree.
- Tests: three cases in `tests/filename-identity-regression.cpp` drive a real
  search `FileList` through `FilePanel::onCmdInlineRename` (Skip, Cancel,
  Rename) and assert the row path and the files on disk.
- R1: on frozen baseline `69b03c20` the Skip case leaves the row at
  `.../search/taken.txt` (exit 134 at the assertion); the fixed build keeps
  `.../search/original.txt` and points the numbered case at
  `.../search/taken (1).txt`. The baseline-only copy of the test had the earlier
  H-16 race assertions replaced by prints and the H-09 block removed so the
  later cases could run.
- Verification: clean debug rebuild after `make -C src clean`, no warnings;
  `filename-identity`, `clipboard` and `search-window` pass.
- Issue counts: 108 of 470 addressed, 362 remain. H-18 remains in Stage 3.
- Committed as `553e97a4` and pushed to `origin/portable-layout` (verified).


### 3.282. WP-06: Stage 3 H-16 exclusive New File (29 December 2026)

- Delivered H-16 (S4-013, S11-022): both New File commands checked existence and
  then used a truncating `fopen("w+")`, with a later `chmod` by pathname, so a
  concurrent creator could be truncated and the mode change was not tied to the
  created file.
  1. `src/xfeutils.{h,cpp}`: new `xf_createnewfile(path, errcode)` creates the
     file with `open(O_RDWR | O_CREAT | O_EXCL, 0666)`; the kernel applies the
     process umask, so no `chmod` is needed; an occupied name yields `EEXIST`
     and no existing file is opened or truncated.
  2. `src/FilePanel.cpp` (`onCmdNewFile`) and `src/FileDialog.cpp`
     (`FileSelector::onCmdNewFile`) use the helper; the duplicate existence
     pre-check and the `chmod` block are gone. `FileDialog.cpp` gained the
     missing `<errno.h>`.
- Tests: `tests/filename-identity-regression.cpp` adds four New File cases
  (umask create, existing name, simulated concurrent creator through
  `-Wl,--wrap=open`/`--wrap=fopen`, and the same in a real `FileSelector`), and
  `tests/lib/regression.mk` adds those wrap flags for the suite. The H-16 block
  runs before the H-09 block so a frozen baseline run reaches it.
- R1: the frozen baseline `69b03c20` export aborts (exit 134) at
  `readFile(raceTarget) == "concurrent\n"` because its `fopen("w+")` truncated
  the concurrent file. The fixed build passes all cases and reports
  `already exists`.
- Verification: clean debug rebuild, no warnings; `filename-identity`,
  `clipboard` and `search-window` pass. CI *Native regressions* run
  `52506548130` for the H-09 commit `e3148168` passed both debug and release.
- Issue counts: 107 of 470 addressed, 363 remain. H-15 and H-18 remain in Stage 3.
- Committed as `44df3bab` and pushed to `origin/portable-layout` (verified).


### 3.281. WP-06: Stage 3 H-09 exact row identity (29 December 2026)

- Delivered H-09 (S3-006, S17-012): a file name containing a tab shifted the
  displayed label columns and made `getItemFilename`/`getItemPathname` rebuild
  `notes` for both `notes` and `notes<TAB>x`, so Delete and Move to Trash could
  act on the unselected sibling.
  1. `src/FileList.h`: `FileItem` keeps the exact `itemName` and `itemPath`; the
     search-only `searchPath` was renamed to `itemPath` (search rows already
     kept their exact path there).
  2. `src/FileList.cpp`: `listItems` fills both members, matches an old row by
     exact identity (removing the tab-stopping `fileequal` helper), and
     substitutes tabs in every displayed field. `getItemFilename`,
     `getItemPathname` and `getItemFullPathname` read the exact members;
     `setSearchResultPath`/`appendSearchResults` sanitize their displayed
     fields; the search-list label loop bound was off by one and now includes
     the pathname column.
  3. `src/IconList.h`/`.cpp`: new overridable `inlineItemName(index)` identity
     hook used by `placeInlineEditor` and `startInlineEdit`; `FileList`
     overrides it with `getItemFilename`.
  4. `src/FilePanel.cpp`: `bulkRenameFolderItem` and `onCmdPkgInstall` read the
     name with `getItemFilename` instead of parsing the label.
- Tests: new `tests/filename-identity-regression.cpp` and
  `tests/run-filename-identity-regression.sh`, wired into `tests/run-all.sh`.
- R1: a clean export of frozen baseline `69b03c20` (built under
  `/tmp/swf-baseline` with the debug configuration and the preview/ffmpeg
  configure workarounds this host needs) aborts in the new suite with both rows
  reporting `notes` and `.../dir/notes` (exit 134). The fixed build passes the
  suite, including the delete assertion that the same-prefix sibling survives.
- Verification: clean debug rebuild after `make -C src clean`, no warnings;
  `filename-identity`, `clipboard` and `search-window` pass. The local host
  lacks `librsvg-2.0`, `poppler-glib`, `libraw_r` development files,
  `rsvg-convert`, `ffmpegthumbnailer` and `openbox`, so the preview/portable
  targets and their suites remain unavailable locally.
- Issue counts: 106 of 470 addressed, 364 remain. H-15, H-16 and H-18 remain in
  Stage 3.
- Committed as `e3148168` and pushed to `origin/portable-layout` (verified).


### 3.286. S20-001: icon theme choice on a new machine (30 December 2026)

- New defect outside the 470, reported by the user and fixed with explicit
  approval; assigned to the icon/theme area (WP-20 owns `src/icons.cpp` and
  `src/SystemIcons.cpp`). The audit totals are unchanged.
- The agreed rule: Swordfish ships its own icon themes for a uniform UI on any X11
  desktop. A fresh profile starts on the built-in default (GNOME-Human); an upgrade
  keeps the saved choice; a profile copied to another machine keeps the saved choice
  when that machine has it (including an installed theme recorded by the old
  portable profile as `<name>-system`) and otherwise adopts the built-in default
  while keeping the saved value, so the choice returns if the theme becomes
  available again. A retired built-in name is never replaced by an installed theme
  that merely shares its name.
- Defect: `migrateRetiredIconTheme` ran its installed-theme name match for every
  retired or unavailable reference, not only for the recorded installed-theme form.
  Measured on this host: `/usr/share/swordfish/icons/Obsidian-Aqua` became
  `/usr/share/icons/Obsidian-Aqua`, and `portable:icons/Papirus-system` became
  `/usr/share/icons/Papirus`. `themeRoots()` also always appends
  `/usr/local/share/icons` and `/usr/share/icons` (`src/SystemIcons.cpp:143-144`),
  so the host's themes are always in the scan set.
- Fix: the name match is restricted to the `-system` form; everything else resolves
  to the built-in successor or `defaultIconThemePath()`. The unavailable-theme
  message is split by severity — a new non-modal, self-closing notice
  (`XFileExplorer::showNotice` with a small `NoticeWindow`/`FXTopWindow` subclass)
  replaces the error box, while `ICONPATH_MISSING_ICONS` and
  `DEFAULTICONPATH_NOT_FOUND` keep their modal errors. The notice names the theme
  that was configured, because `main.cpp` reads `SETTINGS/iconpath` before
  `loadAppIcons` rewrites an unavailable value. `migrateRetiredIconTheme`
  now documents the three scenarios (fresh, upgrade, copied profile).
- Tests: `tests/theme-workflow-regression.cpp` keeps the six retired-name cases
  (they now hold even when a same-named installed theme exists — the fixture injects
  one under a private `XDG_DATA_DIRS`) and adds the recorded installed-theme case
  that must be kept; `tests/portable-profile-ui-regression.py` splits the portable
  case into an absent name (built-in fallback) and a present fixture theme (kept).
  Both suites pass locally (`EXIT:0`); builds are clean with 0 warnings after
  `make -C src clean`.
- The two local suite failures recorded in section 3.285 are resolved by this change
  plus the fixture updates; only the `folder-expansion` event-timing overrun remains.


### 3.285. Local test environment completed and first full local suite (30 December 2026)

- The user installed the remaining host packages, so the local host now matches the
  project's build and test requirements: `librsvg2-dev`, `librsvg2-bin`
  (`rsvg-convert`), `libpoppler-glib-dev`, `libraw-dev`, `ffmpegthumbnailer`,
  `openbox`, `libarchive-dev`, `valgrind`, `clang-tidy`, `cppcheck`, `ccache`,
  `lhasa` (the provider of `lha`), `unace`, `arj`, `ncompress` (`compress`),
  `lzip`, `lz4`, `devscripts` and `lintian`, plus the `debian:bookworm-slim`
  Docker image.
- Host fixes applied: `~` was mode 777 and is now 700 (this also removes a local
  security hole and lets `system-integration` run its private-directory-chain
  check); `strace` 6.8 was built from source into `~/.local/bin` because the
  distribution's 6.1 build has no `--kill-on-exit` (its `configure` also needs
  `--enable-mpers=no` on this host), which `portable-profile` requires.
- `libarchive-dev` makes the `/tmp/swordfish-build-deps` staging and
  `/tmp/swf-env.sh` unnecessary: a clean `./configure --enable-debug && make`
  without them built both `src/swordfish` and `src/swordfish-preview` (real
  librsvg/poppler/libraw worker) with 0 warnings.
- First full local `tests/run-all.sh` on a quiet host: **20 of 23 suites passed**,
  including `preview` (previously impossible locally), `system-integration`,
  `archive-folder` and `portable-profile`'s `strace` cases. The three remaining
  failures are host-specific, not product regressions (CI run `52748787391` and
  the `swf-ci-deps` container pass all three):
  1. `folder-expansion`: `pump(): Assertion 'elapsed < limit' failed` with
     `UI event took 167 ms (limit 150 ms)` — the documented local event-timing
     overrun.
  2. `portable-profile`: `test_retired_icon_themes_are_replaced_silently` — the
     profile ended with `iconpath=/usr/share/icons/Papirus` because this host has
     87 system icon themes and the migration prefers an installed theme of the
     same name over the bundled fallback.
  3. `theme-workflow`: `theme-workflow-regression.cpp:2292`, the same migration
     block (`migrateRetiredIconTheme`, `src/icons.cpp:377`) with `gnome-human`,
     `gnome-brave`, `gnome-dust`, `Obsidian-Aqua` and `Papirus*` installed.
- Items 2 and 3 are environment-sensitive test expectations rather than product
  defects; whether to make those fixtures host-independent is left to the user's
  decision.
- No source, test or packaging file changed in this step; only the documentation
  was updated.


### 3.284. WP-09 Stage A complete: H-45 bounded launch error capture (30 December 2026)

- *H-45 (captured command stderr)*: `launchCommand` in
  `src/startupnotification.cpp` gave the child an unlinked `mkstemp` file as its
  standard error and read it only after the child exited, so a noisy or
  long-running child wrote every byte into the temporary filesystem while
  `handleCommandExit` kept only the first 8192 bytes.
- The child's stderr now goes to a bounded pipe (capacity reduced to
  `MAX_LAUNCH_ERROR`, 8192, where the kernel allows) whose read end is drained when
  the command is harvested and whose write end is non-blocking, so a flooding
  child neither blocks on a full pipe nor accumulates temporary storage;
  `handleCommandExit` reports the retained text. No event source is registered
  with the application. When the channel cannot be created or prepared, the child
  inherits stderr instead (explicit fallback) and no diagnostic is captured.
- CI failure and correction: the first implementation (`451f41d2`) drained the
  pipe with a `LaunchErrorLog` FOX input handler, and *Native regressions* run
  `52741697765` failed on both jobs. Reproduced in the `swf-ci-deps` container:
  `folder-expansion` (`folder-expansion-regression.cpp:3399`), `search-window`
  (`search-window-regression.cpp:3078`) and `theme-workflow`
  (`theme-workflow-regression.cpp:2753`) each aborted with exit 134, in isolation
  and in the full suite, while the same three suites passed on the pre-WP-09 tree
  `f2b464d7` in the same container. The extra registered input handler changed how
  those suites' event pumping processed synthetic drag/motion and rendering
  events. `7fc16de7` removes the event source and the same three suites passed in
  the container.
- R1 mechanism probe: the baseline mechanism retained 400,400 bytes for a child
  that wrote 400 KB to stderr; the fixed mechanism drained the same 400,400 bytes
  through a pipe and the application retains at most 8192.
- Tests: `tests/launch-error-regression.cpp` adds a flooding-child case that
  writes 400 KB to stderr and exits 4, pumping the event loop while it runs (a pipe
  without an active drain would block the child and the case would never finish),
  then asserting `Exit status: 4`, retained text under 10000 characters and no
  `/tmp/swordfish-launch-*` file. Focused debug run (`-Wall -g -DDEBUG`):
  `launch-error` passes all four cases, 0 warnings.
- Issue counts: **120 of 470 addressed, 350 remain.** WP-09 Stage A (H-25, H-29,
  H-45) is complete; Stage B (H-27, H-28) is next.
- Committed as `451f41d2` with the correction `7fc16de7` and pushed to
  `origin/portable-layout`; the remote head was verified equal to the local head
  after each push. *Native regressions* run `52748787391` on `7fc16de7` completed
  with the `regressions (debug)` and `regressions (release)` jobs both `success`. The earlier H-25 commit `d0df890c`
  (*Native regressions* run `52739854617`) completed with the `regressions (debug)`
  and `regressions (release)` jobs both `success`.


### 3.283. WP-09 Stage A: H-25 New Window launch path (30 December 2026)

- *H-25 (unquoted shell path in the New Window commands)*:
  `DirPanel::onCmdOpenPlaceNewWindow` and `onCmdOpenMountNewWindow` built
  `"swordfish " + directory + " &"` and ran it with `system`, so a folder name with
  a space changed the arguments and one with shell metacharacters was executed with
  the application's privileges. The bookmark handler quoted the path but still used
  a shell string and the `swordfish` name from `PATH`;
  `XFileExplorer::onCmdNewWindow` did the same.
- New `xf_newwindowcommand(program, directory, bookmark)` in
  `src/xfeutils.{h,cpp}` quotes the program and the folder once for `/bin/sh` and
  adds `--bookmark <name>` when one is given. The places, mounts and bookmark
  handlers in `src/DirPanel.cpp` share one `openSwordfishWindow` helper that
  launches the running `execpath` through `runcmd`, and
  `XFileExplorer::onCmdNewWindow` uses the same command; a failed start is now
  reported through the existing launch-error path.
- R1 probe: with a stub `swordfish` that records its arguments,
  `sh -c 'swordfish /tmp/h25-probe/place dir;touch /tmp/h25-probe/pwned &'`
  recorded two arguments (`/tmp/h25-probe/place`, `dir`) and created
  `/tmp/h25-probe/pwned`, i.e. the injected command ran; the fixed command passes
  the folder as one argument and creates no marker.
- Tests: `tests/launch-error-regression.cpp` adds the hostile-name case and the
  bookmark-argument case. Focused debug run (`-Wall -g -DDEBUG`): `launch-error`
  passes both, 0 warnings. The R2 sweep covers the four New Window entry points
  (places, mounts, bookmarks, main window).
- Issue counts: **119 of 470 addressed, 351 remain.** H-45 remains in Stage A;
  H-27 and H-28 follow in Stage B.
- Committed as `b8be1b6c` (helper and panel handlers) and `d0df890c` (main
  window), pushed to `origin/portable-layout`; the remote head was verified equal
  to the local head after each push.


### 3.282. WP-09 Stage A: H-29 chunked HTTP decoder checkpoint (30 December 2026)

- Package WP-09 (Shell, credential and process boundaries; 16 issues) started
  after the user's R10 check-in. The user's decisions for the process-boundary
  items were recorded before any edit: **M-043 option A** (an owned-PID registry
  the SIGCHLD harvester reaps from, replacing `waitpid(-1)` and the global
  `ChildSignalGuard`) and **M-201 option A** (a creating-PID guard in
  `removeOwnCache` plus `_exit()` in the `xf_runst` fallback, with no vendored
  `st/` edit).
- *H-29 (hostile chunk size, `src/NetworkDiscovery.cpp`)*: the decoder for
  complete HTTP replies (`dechunk`, used by `parseMetadataReply` and `httpBody`)
  trusted the chunk size line. It passed the digits straight to `strtoul`, tested
  `position + size > body.size()` (that addition itself can overflow for a hostile
  64-bit size) and never bounded the decoded total, so a hostile LAN host
  controlled the allocation through the finding's unbounded-growth/OOM path. A
  failed decode also returned an empty string that `httpBody` reported as success.
- The fix gives `dechunk` a status and an out-parameter result: the size line is
  limited to 16 hexadecimal digits with chunk extensions after `;` ignored, the
  remaining bytes are compared without adding to the offset
  (`size > body.size() - position`), the offset always advances, every chunk must
  be followed by CRLF, and the decoded total is capped at `MAX_REPLY`.
  `parseMetadataReply` reports `invalid chunked metadata reply` and `httpBody`
  reports `invalid chunked reply` instead of silently decoding an empty body.
- Tests: `tests/network-discovery-regression.cpp` adds `hostileChunkSizes()` with
  nine cases (64-bit size, size past the body, overflowing size, non-hex size
  line, missing terminator, chunk data without CRLF, decoded total beyond
  `MAX_REPLY`, a legal chunk extension and the ordinary two-chunk reply); a
  decoder that throws on a size counts as "accepted" so the check cannot pass by
  crashing.
- R1: the frozen baseline `69b03c20` with the same test file aborts at the
  `MAX_REPLY` case (`network-discovery-regression.cpp:1053`, exit 134) because the
  baseline accepts a decoded body larger than `MAX_REPLY`; the fixed tree passes
  the whole suite (`EXIT:0`), including the new
  `PASS: hostile and malformed chunk sizes are rejected, legal chunk extensions
  still decode (H-29)`. Focused run: the configured debug tree in the worktree
  (`-Wall -g -DDEBUG`), 0 warnings.
- Evidence limits: the hostile-size cases are the reachable ones (a LAN host
  controls the size line); the `MAX_REPLY` cap is defence in depth because the
  socket reader already caps a raw reply at `MAX_REPLY`. The baseline's
  wrap-and-grow loop was deliberately not driven to OOM on this host; the
  arithmetic is recorded in the fix log. Full debug/release suites, the container
  run, the independent review and the package closure remain.
- Issue counts: **118 of 470 addressed, 352 remain.** H-25 and H-45 remain in
  Stage A; H-27 and H-28 follow in Stage B.
- Committed as `6fe1be0a` and pushed to `origin/portable-layout`; the remote head
  was verified equal to the local head. The *Native regressions* workflow
  triggered by that commit is run `52737929443`, which completed with the
  `regressions (debug)` and `regressions (release)` jobs both `success`.


### 3.281. Scope check-in rule at the start of each resume or task (30 December 2026)

- The user added a standing rule: at the beginning of every `resume` or new task,
  present a compact summary of the scope and the issues to be addressed — package
  or task, each issue ID with a one-line description, the files/areas affected,
  the proposed stage order, and any alternative choices that need a decision —
  then pause for the user's approval, a change of scope or order, or confirmation
  of an alternative before editing any file. The summary is derived from the
  handover documents; the user is never asked to re-explain context. In Plan mode
  the work waits for the user to switch to Act mode.
- Recorded in `.clinerules` (§0.1, with R10 now cross-referencing it),
  `AGENTS.md` (Session-start item 5), `.github/copilot-instructions.md` and
  `docs/CODESPACE-HANDOVER.md` ("Start of each session", new item 4 with the
  following items renumbered).
- Committed as `f2b464d7` and pushed to `origin/portable-layout`; the remote head
  was verified equal to the local head. `.clinerules`, `AGENTS.md` and
  `.github/copilot-instructions.md` are not in the workflow's `paths-ignore`, so
  the commit triggered *Native regressions* run `52737113203`, which completed
  with the `regressions (debug)` and `regressions (release)` jobs both
  `success`. `gh` is not installed in this environment, so runs are
  verified through the REST API with bounded polls.


### 3.280. Standard operating procedure: short focused sprints (29 December 2026)
- The user set a standing standard operating procedure (SOP) for all tasks,
  unless directed otherwise for a specific task:
  1. Work in short, focused sprints (one issue or a tightly-coupled group).
  2. At every verified and passed fix, immediately commit it locally, push the
     verified checkpoint to `origin/portable-layout`, and update the
     documentation (`docs/audit/FIX-LOG.md`, `PROJECT-HISTORY.md`,
     `docs/CODESPACE-HANDOVER.md`, `docs/audit/STATUS.md`); never batch these to
     the end of a sprint.
  3. At the end of a sprint, push all verified fixes to GitHub, verify the push
     against the remote, and examine any CI runs; a failed run must be examined,
     corrected, re-verified and pushed until clean.
  4. Every new task starts with the keyword `resume` to review the previous task
     and pick up where it stopped.
- Documented in `.clinerules`, `AGENTS.md`, `docs/CODESPACE-HANDOVER.md` and
  `.github/copilot-instructions.md`.
- Committed as `0fbbd970` and pushed to `origin/portable-layout`; the push was
  verified against the remote (`origin/portable-layout` == `0fbbd970`). The
  *Native regressions* workflow triggered by `0fbbd970` (run `52496136009`)
  passed both the `debug` and `release` jobs with conclusion `success`; no run
  needed correction. The `PROJECT-HISTORY.md` record was then committed as
  `9122d94d` and pushed (that path is in the workflow's `paths-ignore`, so it
  does not re-trigger CI).



### 3.279. WP-06: Stage 2 Clipboard & Selection Encoding checkpoint (28 December 2026)

- Delivered Stage 2 of WP-06 (Trash, Restore, rename, New File, clipboard), addressing 11 issues:
  1. *H-30 (exported file URIs)*: `src/xfeutils.cpp` (`xf_filetouri`) now returns
     `"file://" + xf_encodeuripath(file)`, escaping `#`, `?`, space, `%` and
     non-ASCII exactly once. The five producers that wrapped it in `FXURL::encode(...)`
     (`FilePanel.cpp`, `DirPanel.cpp`, `FileList.cpp`, `DirList.cpp`, `RenameDialog.cpp`)
     now call it directly. `FXURL::encode` is unchanged so the Places bookmark and Trash
     `.trashinfo` encodings stay compatible.
  2. *H-11 (headerless paste inherits the previous operation)*: `FilePanel::onCmdPaste`
     and `DirPanel::onCmdPaste` resolve a fresh local operation defaulting to Copy, so a
     list with no `copy`/`cut` header cannot dispatch Move.
  3. *M-021 / M-046 (one format request changes another)*: added `xf_clipboardlist(uris, cut)`;
     `onClipboardRequest` in both panels serializes the GNOME header into a local buffer
     instead of mutating the shared `clipboard` string, and the KDE flag branch returns handled.
  4. *M-025 (Copy Path keeps Paste disabled)*: added the `NO_CLIPBOARD` sentinel; `onClipboardLost`
     in both panels clears the internal operation when another application takes the clipboard.
  5. *M-049 (adding a cut selection turns a Copy into Move)*: `onCmdCopyCut` in both panels keeps
     the established operation when adding to a non-empty clipboard.
  6. *M-054 (tree Copy truncates two characters)*: removed the plain-text `mid(0, length - 2)`
     slice from `DirPanel::onClipboardRequest`.
  7. *M-059 (Tree Link Here obsolete URI parser)*: `DirList::onDNDDrop` now parses the dropped
     list line by line (LF or CRLF), trims `\r`, skips comment/empty lines and decodes each entry
     with the new `xf_uritopath`.
  8. *H-44 (stalled incremental transfer accepted as complete)*: `src/foxhacks.cpp` `fxrecvdata`
     tracks completion separately and discards a timed-out or allocation-failed transfer;
     `fxrecvprop` reports read/allocation failure.
  9. *M-074 (selection waits consume the wrong reply)*: `fxsendrequest` matches the outstanding
     selection and target and treats a `None` property as the owner's refusal.
  10. *M-075 (late selection-clear drops the new owner's types)*: `FXApp::dispatchEvent` retires
      the offered type list with the ownership before the loss callback.
- Tests: new `tests/clipboard-regression.cpp` and `tests/run-clipboard-regression.sh`, wired into
  `tests/run-all.sh`; `search-window` and `folder-expansion` fixtures updated for the single-encoding
  contract (they previously double-encoded `FXURL::encode(xf_filetouri(...))`).
- Verification: clean debug build with zero warnings; `clipboard` and `search-window` (both cases)
  pass; the local suite reported 13 passed and 7 failed, all environment-limited (missing
  `rsvg-convert`/`openbox`/`ffmpegthumbnailer`, the libselinux static-init crash in the
  `folder-expansion` fixture, and the libarchive truncated-tar case). `archive-folder` and
  `theme-workflow` were reproduced on the stashed baseline and are not caused by this change.
- Issue counts: 105 of 470 addressed, 365 remain.
- Next: WP-06 Stage 3 (Item Label & Filename Delimiters: H-09, H-15, H-16, H-18).
- Committed as `add07b8f` and pushed to `origin/portable-layout`; the *Native
  regressions* workflow (run `52380204862`) passed both the debug and release
  jobs.


### 3.278. CI regression fixes after the WP-06 Stage 1 push (28 December 2026)

- Both native regression jobs failed on `1c445c49`. Three defects were found:
  1. *Product regression (destination refresh)*: `TransferManager::start` recorded
     only `FXPath::directory(target)` in `targetParents`. When the target is the
     destination folder itself (the ordinary "copy into this folder" case), that
     parent is one level too high, so `TransferManager::onRefresh` skipped the panel
     displaying the destination and the new file never appeared. `targetParents`
     now keeps the stored target and its parent, and does not absolutise a
     URI-style target. Found by `checkIndependentTransfers` in `search-window`.
  2. *Test fixture (folder-expansion)*: the new M-202/M-028 assertions used an
     unregistered `fresh-trash` folder, which `xf_trashlocation()` correctly
     refuses, aborting the runner (exit 134). The fixtures now use `homeTrash`,
     re-resolve the location for the metadata readback, and delete their duplicates
     so later Trash listing counts remain unchanged.
  3. *Test fixture (search-window)*: the `gio` stand-in did not accept the staged
     MTP commands (`gio copy -T -i`, `gio move -T`) and printed a diagnostic that the
     staged path treats as an unconfirmed copy. It now strips leading options,
     handles `copy` and `move`, and stays silent.
- Verification: a GitHub-like container (Ubuntu 24.04, the workflow's apt packages,
  unprivileged user, `SWORDFISH_TEST_IMAGE=gcc:13-bookworm`) ran `tests/run-all.sh`
  with 18 suites passed and 1 unavailable (`command-link`: that container's Docker
  client API 1.52 cannot talk to the host daemon API 1.41; the GitHub runner has
  matching client and daemon). No test was skipped.
- Commits use `hasmak-44 <336807243+hasmak-44@users.noreply.github.com>`; no GPG key
  exists in this environment, as recorded above.
- Issue counts are unchanged: 94 of 470 addressed, 376 remain.


### 3.277. WP-06: Stage 1 Trash & Restore transactions checkpoint (28 December 2026)

- Delivered Stage 1 of WP-06 (Trash, Restore, rename, New File, clipboard), addressing 8 issues:
  1. *H-14 (Atomic/Transactional Trash Metadata)*:
     In `src/xfeutils.cpp` (`xf_create_trashinfo`), checked all `fprintf` writes, added explicit `fflush(fp)` and `fsync(fileno(fp))`, and checked `fclose(fp)`. Any write or flush failure unlinks the partial `.trashinfo` sidecar and fails closed. In `FilePanel.cpp` (`onCmdFileTrash`) and `DirPanel.cpp` (`onCmdDirTrash`), moving to trash is now gated on successful sidecar creation; on payload move failure or cancel, `xf_cleanuptrashinfo(trashpathname)` cleans up the written sidecar.
  2. *H-13 (Explicit Restore Entry Point)*:
     Added `File::frestore(source, target, resolvedTarget)` in `src/File.h` which explicitly passes `restore = true` to `fmove`. Replaced ambiguous positional boolean calls `fmove(pathname, origpathname, "", true)` in `FilePanel.cpp:onCmdFileRestore` and `DirPanel.cpp:onCmdDirRestore`. Restoring a directory when the destination directory already exists now targets the original path directly rather than nesting the restored directory inside.
  3. *H-10 (Drive Trash Inline Rename Source Binding)*:
     In `FilePanel.cpp` (`onCmdInlineRename`), when renaming within trash (`l->isInTrash()`), source is resolved via `l->getItemPathname(index)` rather than joining the displayed name to the panel directory, preserving drive-relative trash paths and preventing name collisions on non-home trash rows.
  4. *M-024 (Restore Cancellation Refresh Retention)*:
     In `FilePanel.cpp` (`onCmdFileRestore`), if the user cancels the initial restore confirmation dialog, `list->setAllowRefresh(true)` is explicitly restored before returning, preventing the pane from remaining stuck with periodic updates disabled.
  5. *M-028 (Trash Item Rename Metadata Preservation)*:
     Added `xf_renametrashinfo(source, destination)` in `src/xfeutils.cpp` and `src/xfeutils.h`. When renaming an item in Trash, the corresponding `.trashinfo` sidecar is renamed in the info directory to match the new basename instead of being removed as an orphan. Updated `File::rename`, `FilePanel::onCmdInlineRename`, and `DirPanel::onCmdDirMan`.
  6. *M-202 & L-023 (Trash Suffix Stripping & Unique Path Generation)*:
     In `src/xfeutils.cpp` (`xf_create_trashpathname`), duplicate name generation now separates basename from directory before appending `_N`, preventing directory path truncation when parent paths contain underscores. In `FileList.cpp` (`listItems`), replaced unreachable string checks with `xf_trashlocation` volume checks and stripped trailing `_N` collision suffixes on basenames to restore original extensions and file associations.
  7. *L-159 (Trash Deletion Timestamp Timezone Round-trip)*:
     In `src/xfeutils.cpp` (`xf_deltime`), removed the hard-coded `- 1` hour offset and set `tm_isdst = -1` so `mktime` correctly determines local daylight saving time and accurately round-trips ISO 8601 deletion timestamps. In `DirList.cpp` (`listChildItems`), updated tree item tooltip deletion dates to read from `.trashinfo` metadata via `xf_readtrashinfo`.
- Verification:
  - Clean C++ compilation with zero warnings.
  - Added regression checks to `tests/folder-expansion-regression.cpp` covering duplicate trash pathname collision, trash item rename metadata preservation, deletion timestamp round-trip, and folder restore conflict resolution.
- Total audit progress updated to **94 of 470 addressed, 376 remain** (27 High, 169 Medium, 175 Low, 5 Info).
- Status: staged and committed to `portable-layout`.



### 3.273. WP-05 closure (27 December 2026)

- Work Package WP-05 (Transfer engine, `File.cpp`) is closed with all 15 assigned issues resolved and checkpointed:
  - High (6): H-01, H-02, H-03, H-04, H-05, H-06
  - Medium (7): M-006, M-007, M-008, M-009, M-010, M-014, M-186
  - Low (2): L-004, L-008
- Total audit inventory updated to **86 of 470 addressed, 384 remain** (29 High, 173 Medium, 177 Low, 5 Info).
- User-accepted environment limitation: physical MTP hardware testing remains unavailable.
- Next priority package: **WP-06** (Trash, Restore, rename, New File, clipboard).


### 3.272. WP-05: M-014, M-186, L-008 and scrollbar contrast refinement (27 December 2026)

- Delivered transfer engine audit fixes and dark theme scrollbar contrast refinement:
  1. *M-014 (Conflict rename undo blocking)*:
     In `File::rename`, after conflict resolution selects a numbered destination, `overwritten = true` was previously set unconditionally. Now sets `overwritten = (destination == target)`. In `Transfer.cpp`, worker moves now record `finalTarget` (the actual renamed target) rather than the conflicting original target, allowing Undo to succeed when keeping both files.
  2. *M-186 (Properties recursion filter)*:
     In `File::chmod` and `File::chown`, non-recursive operations (`rec == false`) previously checked `!fileonly` and unexpectedly fell into recursive descent (`rchmod`/`rchown`) if a disabled `fileonly` filter remained set. Now strictly gates on `rec == false`. In `Properties.cpp`, recursive filter flags (`dironly`, `fileonly`) are only forwarded when `isRecursive` is true.
  3. *L-008 (Transfer lock isolation)*:
     Replaced hard-coded `/tmp/swordfish-transfer-<uid>` lock directory with `xf_transferLockRoot()` (defined in `Transfer.cpp`/`Transfer.h`), prioritizing `$XDG_RUNTIME_DIR/swordfish-transfer` and `/run/user/<uid>/swordfish-transfer` over world-writable `/tmp`. Updated tests in `file-copy-regression.cpp` and `search-window-regression.cpp`.
  4. *Scrollbar contrast refinement*:
     In `moderncontrols.cpp` (`FXScrollBar::onPaint`), theme darkness is now determined using `getApp()->getBaseColor()` rather than `backColor`/`scrollbarcolor`. In dark themes such as `Gray-Blue` where `scrollbarcolor` is a medium/light slate blue (`#9CBACD`), the trough track is properly recessed (`0.80 * baseColor`), yielding a crisp 4.5:1 contrast ratio against the thumb.
- Verification:
  - Clean C++ compilation with zero warnings.
  - Regression test suites (`custom-actions`, `icon-links-regression`, `network-discovery-diagnostic-test`, `portable-launcher-regression`) passing cleanly.
- Status: staged and committed to `portable-layout`.



### 3.271. Next-session discussion handoff (25 December 2026)

- The user will start the next session with `resume` and wants discussion
  before work begins. Discuss delegating an independent investigation of
  flicker, tearing and rendering root causes to Claude Opus or similar;
  no investigation or implementation is authorized merely by resuming.
- No MTP hardware is available. Actual-device verification remains unavailable
  and must be recorded as a limitation; WP-05 has not closed.

## 4. The archive-command / false idle-timeout bug

This is important enough to preserve separately.

The logs showed successful 30-second refresh cycles, followed by four cached
remote paths timing out at exactly about 60 seconds while the app was idle.
The user confirmed no sleep/network interruption, and new folders still opened
quickly. The screenshot alone had not established a network fault.

Root cause: [File::mount](src/File.cpp) temporarily removed `SIGCHLD` handling
so the global reaper would not consume `popen`'s child before `pclose`.
It then mistakenly restored `SIGINT`, not `SIGCHLD`.

Archive-folder open/save uses this wrapper. Remote helpers could finish, but
their exit status was never delivered to the remote queue; the queue correctly
waited for exit plus pipe completion, then eventually reported a timeout.

The fix restores `SIGCHLD` through a local scope guard on every return path,
restores immediately after `pclose`, and dispatches harvesting for children
that finished while signal handling was temporarily disabled.

A regression using a harmless archive-style command and the real application
signal handler failed before the fix and passed afterward. A manual test pump
that called `waitpid` itself would have hidden this defect, so the regression
intentionally does not rely on that pump for this sequence.

Do not "fix" a recurrence by merely hiding errors or increasing the timeout.

## 5. RC4 freeze and implementation boundary at the time

After Test5 acceptance the user asked to lock/release before another stage,
and to hide discovery only if working remote access would be preserved.
They approved **0.0.1 RC4**, not final 0.0.1.

Changes for the freeze:

- Create only Places, Bookmarks and Devices visible roots.
- Skip the absent discovery root during synchronization.
- Safely ignore the old toggle command when its root does not exist.
- Keep discovery code/helper, mounted Devices shares and Connect to Server.
- Update actual application version and user-facing release documentation.

The root-visibility and legacy-toggle regression passed with the complete
remote/archive tests. Full native and Debian 10 portable builds passed.

Only relevant application, test, dependency/build and documentation paths were
committed. Existing staged editor/customization files, source ZIPs, generated
autotools churn and translation churn were deliberately not swept in.

The first push was rejected because the new commit used a private author email.
With explicit permission, only the unpublished commit's author metadata was
corrected and its local unpublished tag recreated. Source-tree equality was
verified. No published release tag was rewritten.

The portable binaries came from a clean export of the identical source tree.
GitHub asset digests were checked against local checksums before publishing.
The release is a public **prerelease**, with older releases untouched.

### RC4 artifacts

| Asset | Bytes | SHA-256 |
|---|---:|---|
| `Swordfish-Portable-0.0.1-RC4.zip` | 84,035,751 | `f6ebf6497fdc0c961d178b012633175753ff9b54ce9e1da3ec909bc58111cc2e` |
| `Swordfish-Portable-0.0.1-RC4.tar.gz` | 79,081,003 | `adeb47b6db7c118390f1a8d7439ebc2f493cf2591c660a4d92ce1b56d660e0f7` |
| `Swordfish-FM-0.0.1-RC4-source.tar.gz` | 20,294,729 | `063f75045f5bf771c3906daad8f6d014648a9160c2c68439cb357133245e4d5e` |

`SHA256SUMS` accompanies these assets on the release page.
The full portable archives contain `Swordfish-Portable/` and seven executables:
`swordfish`, `swfa`, `swfi`, `swfp`, `swfw`, `swordfish-preview`,
`swordfish-network`. The first five/compatibility names have legacy origins.

## 6. Architecture map for the next developer/session

| Area | Main files |
|---|---|
| Startup, environment, signal registration | [src/main.cpp](src/main.cpp) |
| Main window, menus, shared state, child harvesting | [src/XFileExplorer.cpp](src/XFileExplorer.cpp) |
| File panes, navigation, opening, archive actions | [src/FilePanel.cpp](src/FilePanel.cpp) |
| Listings, metadata, Details expansion, views | [src/FileList.cpp](src/FileList.cpp) |
| Drawing, layout, tooltips and grid mechanics | [src/IconList.cpp](src/IconList.cpp) |
| Sidebar controller and backing-model synchronization | [src/DirPanel.cpp](src/DirPanel.cpp) |
| Places tree, bookmark/device models | [src/Places.cpp](src/Places.cpp) |
| Legacy directory Tree tab | [src/DirList.cpp](src/DirList.cpp) |
| Native remote queue, snapshots and subscriptions | [src/RemoteDirectory.cpp](src/RemoteDirectory.cpp) |
| Host-GIO listing and retained discovery helper | [src/NetworkDiscovery.cpp](src/NetworkDiscovery.cpp) |
| Preview queue/cache and decoder | [src/Preview.cpp](src/Preview.cpp), [src/PreviewWorker.cpp](src/PreviewWorker.cpp) |
| Preferences and installed-program choices | [src/Preferences.cpp](src/Preferences.cpp) |
| Associations, executable policies and launching | [src/FileDict.cpp](src/FileDict.cpp), [src/Execution.cpp](src/Execution.cpp), [src/xfeutils.cpp](src/xfeutils.cpp) |
| Open With and other command dialogs | [src/HistInputDialog.cpp](src/HistInputDialog.cpp) |
| File-selection sidebar | [src/FileDialog.cpp](src/FileDialog.cpp) |
| Archive/mount command wrapper | [src/File.cpp](src/File.cpp) |
| Categorized diagnostics | [src/AppLogger.cpp](src/AppLogger.cpp) |
| Portable launcher and container build | [portable/](portable/) |

### Remote-loader contracts to preserve

- New native handling targets descendants of `/run/user/<numeric uid>/gvfs/`.
  It is not a claim that NFS, CIFS kernel mounts or every FUSE path is async.
- The helper uses host GIO/GVFS to resolve a native remote URI and enumerate
  asynchronously in batches of 100.
- It returns names, type/mode, size, times, ownership where supplied, symlink
  information and access attributes. Missing ownership is not called "root."
- No serial per-entry FUSE stat/access/readlink in the native listing path.
- A shared queue serves multiple widget subscribers, preserves selection and
  existing rows during refresh, and updates FOX only on the GUI thread.
- Navigation, collapse and destruction release subscriptions. A shared job
  survives while another view needs it.
- Completion needs protocol completion, pipe EOF and valid child exit handling.
  The application harvester and all relevant companions dispatch helper exits.
- Active cached listings refresh about every 30 seconds or explicitly.
  This is polling, not a complete native filesystem monitor implementation.
- A 60-second helper deadline reports a failure; no silent slow-FUSE fallback.
- Paths and records must remain validated. Special filenames use an encoded
  transport rather than unsafe line splitting or shell interpolation.
- Host-only `swordfish-network` must not acquire bundle RUNPATH or load bundled
  old GIO alongside incompatible host modules.

Preview metadata/source sniffing and some other operations can still touch a
remote filesystem synchronously. Do not claim all application filesystem I/O
became asynchronous because listing did.

## 7. Build and validation recipes

Normal source build from the repository root:

```sh
./autogen.sh
./configure
make -j2
```

Focused rebuild during development:

```sh
make -C src -j2
```

Portable Linux x86_64 build:

```sh
DOCKER_BUILDKIT=0 JOBS=2 ./portable/build-portable.sh
```

The legacy-builder environment variable was used after a local BuildKit cache
problem; it is an environment workaround, not an application dependency.
The portable baseline is Debian 10 / glibc 2.28, not the Debian 12 baseline
used during earlier experiments.

Follow [portable/README.md](portable/README.md) for dependency and packaging
details. Do not hand-edit generated `configure`, `Makefile.in`, `aclocal.m4`
or `config.h`; regenerate them. Do not automatically commit unrelated generated
or translation changes.

### Checked-in regressions

Run the [complete suite](tests/README.md) on debug and release builds.
Targeted checks are also available:

```sh
tests/run-all.sh
tests/run-folder-expansion-regression.sh
python3 tests/native-directory-helper-regression.py ./src/swordfish-network
tests/run-network-discovery-regression.sh
tests/run-preview-regression.sh
/usr/bin/python3 tests/network-discovery-diagnostic-test.py
```

They require the development toolchain and appropriate Xvfb/decoder tools.
The runners build the objects they link. The folder test uses a private
prefix with the checkout theme; its optional argument selects a configured
build directory, not installed icons.

Coverage includes:

- 793 nested folders, local stat/access counts and no collapsed-child reads.
- Progressive delayed remote batches and bounded event-loop responsiveness.
- Selection/row retention during refresh and suspended interaction updates.
- Busy-cursor lifetime and release of desktop pointer grabs.
- Expansion/collapse/navigation cancellation, shared subscribers and stale callbacks.
- Native metadata, unusual newline/quote names and symlink/broken-link behavior.
- Helper failures, malformed records and EOF/exit ordering.
- Sidebar Network root behavior: no startup search, start on expand/title click,
  progressive server updates, stop/refresh and sorted "this computer" placement.
- Legacy tree deep-path synchronization.
- Real archive-style command followed by real signal-driven remote completion.
- Preview codecs, cache/invalidation, failed decoding, deadlines and child cleanup.
- Mocked discovery-record parsing/merging behavior; real LAN discovery was
  validated separately with the standalone diagnostic.

Additional view/zoom/sidebar/tooltip/association/terminal harnesses were run
from session artifacts during development. They are evidence of those tests,
but are not all checked in or guaranteed available in a new checkout.

### Debian source package (MX)

```sh
./autogen.sh && ./configure && make dist      # swordfish-<version>.tar.gz
mv swordfish-*.tar.gz swordfish-fm_<debian-upstream-version>.orig.tar.gz
tar -xzf swordfish-fm_*.orig.tar.gz && cp -a debian swordfish-<version>/
cd swordfish-<version> && dpkg-buildpackage -us -uc && lintian ../*.changes
```

The upstream version in `debian/changelog` must match the `.orig` name. Build
in a clean bookworm container with `mk-build-deps -i debian/control`; MX
rebuilds from the `.dsc` with `dpkg-source -x` and `debuild`.

### Important build/test lessons

- Never reuse host `.o` files in an old-glibc portable container. This produced
  real GLIBC symbol failures; the container script removes stale objects.
- In the Codespace, Docker and containerd share the small `/workspaces` disk.
  Run the builder image manually with `/tmp` mounted as the container's `/tmp`
  and its output directory, then tar the result in `/tmp`. Aborted BuildKit
  builds left about 9 GB of containerd snapshots held by stale leases that
  `docker system df` did not show; `docker builder prune -af` plus
  `ctr -n moby leases delete` for old leases reclaimed it.
- Build releases from a clean committed export, not a dirty shared worktree.
- Do not edit sources while a portable source-copy tar is running.
- After shared C++ layouts change, stale objects can cause deceptive crashes;
  rebuild the relevant dependency graph rather than patching symptoms.
- Use the repository's GNU C++ conventions in GUI harnesses. Earlier strict
  language-mode changes affected platform macros and selector IDs.
- Run GUI checks in an isolated HOME/config and X11/Xvfb session.
- Some tests bypass global teardown because a pre-existing teardown problem
  is outside their scope. Passing them does not establish clean app destruction.
- One fixed-duration startup check was too short; bounded readiness polling
  correctly verified the window. Check readiness, not just a sleep.
- The preview video test has intermittently missed its readiness deadline
  under concurrent heavy builds and passed standalone. Preserve that caveat;
  do not hide a persistent failure by repeatedly rerunning it.
- `make -j4` can be killed for lack of memory on the 2-core/8 GB Codespace;
  use `-j2`. Dependency tracking is disabled, so run `make clean` after
  changing a header that alters a class layout (for example `FileItem`).
- If the portable build fails with "parent snapshot ... does not exist",
  the Docker BuildKit cache is corrupt: run `docker builder prune -f` (or use
  `DOCKER_BUILDKIT=0`) and rebuild.
- The Codespace root disk (32 GB, shared with Docker) can fill up during a
  portable build. `/tmp` is a separate, larger disk. After the builder image
  exists, run the container directly with `--volume /tmp/<scratch>:/tmp` added
  to the `docker run` line from `build-portable.sh` so compilation uses `/tmp`;
  `docker builder prune -f` reclaims stale build cache.
- Between builds, the two builder images plus BuildKit cache use about 4 GB
  of that disk. When space is low, remove them with `docker rmi` and
  `docker builder prune -af`; the next portable build recreates them.
  Copilot session state under `~/.copilot/session-state/` (about 1 GB) is
  conversation history, not build output; do not delete it without asking.
- The portable build downloads and checks LibRaw 0.21.5 by SHA-256; it needs
  network access to `www.libraw.org`. The container runs as the invoking
  (non-root) user, so LibRaw is installed into `/tmp/libraw-prefix` and found
  through `PKG_CONFIG_PATH`/`LD_LIBRARY_PATH`; installing into `/usr/local`
  failed with "Permission denied" in the first real container build.
- To exclude uncommitted work from a test build, export the commit first:
  `git archive HEAD | tar -x -C /tmp/<dir>` and run
  `portable/build-portable.sh` from that copy.

## 8. Portable operation, diagnostics and download recovery

Always launch **AppRun**, not `usr/bin/swordfish` directly. The launcher sets
libraries and isolated data paths while saving host settings for host commands.
The real HOME remains the user's home.

`portable-data` is intentionally absent from release archives and created on
first launch. Missing it immediately after extraction is not corruption.
An actual archive-manager error still requires checking download integrity.
Back up existing user data before replacing an installation.

Diagnostics have used more than one path over the project's lifetime:

- With `SWORDFISH_PORTABLE_DATA`, the current logger selects
  `<portable-data>/logs/`.
- With `XDG_STATE_HOME` and no portable override, it selects
  `<state-home>/swordfish/logs/`; uploaded user reports also came from
  `portable-data/state/swordfish/logs/`.
- Native fallback: `~/.local/state/swordfish/logs/`.

If uncertain, inspect the launched environment and locate `application.log`,
`file-operations.log` and `errors.log` rather than insisting on one historical
path. Other categories are `ui.log` and `settings.log`. Logs can include private
filesystem paths; review them before public posting.

Useful remote events include `remote-list-completed`, `remote-list-failed`,
`slow-directory-listing`, `slow-sidebar-expansion` and
`slow-tree-synchronization`. Distinguish loader durations from end-to-end time.

Temporary download service during development:

- Python HTTP server serving only the repository `build/` directory on port 8765.
- Codespaces forwarded hostname was
  `friendly-winner-jr7p6g7vvqj4fjpvr-8765.app.github.dev`.
- This address/process is temporary, not release infrastructure.
- Private visibility caused 401; a stopped server caused 502.
- Changing visibility to public required explicit user approval. The user
  changed it through the Codespaces Ports UI because CLI credentials lacked
  permission.
- Firefox intercepted Ctrl+Shift+P. Opening the Codespace editor's View menu
  and Command Palette with the mouse exposed the Ports view.
- Public access was verified after restarting the server. Return visibility
  to Private when no longer needed; do not expose unrelated files.

Prefer durable explicit GitHub release/tag links. `/releases/latest` skips
prereleases and must not be assumed to select RC4.

## 9. Unfinished work and agreements not to mistake for completed features

The following retains historical handoff notes and discussions; dates and
superseding sections matter. See sections 3.128-3.138 for the latest release
and feedback rather than assuming these notes describe the current worktree.

### 9.0 Historical position (26 October 2026)

- **Superseded by sections 3.40-3.42:** 0.0.3 beta 1 is published; its
  startup fix is committed locally as `a62bc2e`, tested by the user and
  unpushed. Subsequent dialog and device-label changes are uncommitted and
  await real-machine testing. The items below are kept as history.
- **Latest:** Test 2 feedback reopened several bugs; see section 3.16.
  Test 4 is now built from `91fa099` for limited no-selection/inventory/spare
  USB testing; delivery details and checksum are in section 3.16.
  **Test 3 is withdrawn:** unsafe Unmount targeting, disappearing unmounted
  devices and a reported system freeze. User will discard it. Download server
  stopped. Prioritize explicit safe Unmount targeting and investigate host
  volume inventory before building again; freeze cause remains unknown.
  Network, device controls, visible device-row actions and tab corrections
  pass the regression suite and form the RC6 Test 3 bundle. The user authorized
  its commit/push and clean portable build; real-network/hardware validation
  remains pending. See the delivery record in section 3.16.
- **Previous delivery:** the RC6 bug list in section 3.15 was implemented and committed as one
  bundle; the user will test the RC6 Test 2 package on 26 October with the
  checklist below. Group 4 below is paused until the test results are in.
  A2 (double mounts) has now recurred and is under investigation.
- Test checklist: USB mount/unmount/eject and unmount-in-Thunar; internal
  partition remount and the Mount/Unmount buttons; no Thumbnails setting and
  zoom works; path-editor right-click menu and Ctrl+L; About/Help links;
  tab drag-hover at 1.5 s; slow-click rename anywhere in the Name cell; drag
  auto-scroll and drop selection; Windows server without password, Connect to
  Server (type + server only, then with a share), `share@computer` names.
- Branch `portable-layout`, all work pushed (latest commit is this history
  update, after `96f0c80`). Version string
  `0.0.1-rc6`, but **RC6 is not released**. Build RC6 only when the user asks.
- **RC6 Test 1** is a TEST ONLY GitHub prerelease (`swordfish-rc6-test1`)
  built from a clean export of the application source at `7103fe4`, with the
  portable build-script fix committed right after it, so the user and tester
  can check the section 3.14 work. RC5 and the listing diagnostic prerelease
  stay unchanged.
- Commit `d85ad73` accidentally added two packaging lines for the
  uncommitted listing-diagnostic launcher to `build-portable-in-container`;
  they were removed from the committed script. The working copy still has
  them for diagnostic builds.
- To-do groups 1, 2, 3 and 6 are done. Group 4 (file list) is in progress.
  Remaining in group 4, in order:
  1. Auto-size columns (double-click the header divider; item 14).
  2. Column show/hide right-click menu on the header (item 19).
  3. Draggable (reorderable) columns (item 20).
  4. Remember view settings per folder.
  5. Thumbnail placeholders: deferred by the user.
- Then group 5 (settings/themes) and group 7 (big features).
- The incomplete-listing report was closed on 25 October as a false alarm
  (the tester compared two similarly named folders). Its trace code was then
  kept and committed behind a new **log level** setting (Preferences >
  Settings > Logging: Off / Errors only / Normal / Detailed / Debug, stored as
  `OPTIONS/log_level`, default Normal, applied immediately and inherited by
  child programs through `SWORDFISH_LOG_LEVEL`). Detailed writes per-folder
  summaries and Debug writes every entry to `listing-diagnostic.log`;
  `SWORDFISH_LISTING_DIAGNOSTIC=1` still forces Debug. The separate
  listing-diagnostic test package (`portable/LISTING-DIAGNOSTIC.md`,
  `portable/run-listing-diagnostic` and its two packaging lines) was never
  committed and was deleted on 25 October.
- Open items: discovery of unplugged or
  unmounted volumes; the uncommitted device/automount hunks (in
  `src/Places.cpp`, `src/XFileExplorer.cpp`, `src/xfeutils.*` and the
  "Local devices and automount" section of `portable/README.md`) await approval.
- The local `configure`/`config.h` in the main checkout are stale (no `PACKAGE`
  define), so `make` there fails in `Preferences.cpp`. Validate in a scratch
  copy using the committed `configure`, `aclocal.m4` and `src/Makefile.in`.
- Uncommitted but deliberately left alone: regenerated `configure`,
  `aclocal.m4`, `src/Makefile.in`, `tests/folder-expansion-regression.cpp`,
  and many staged generated/translation files. Never `git add -A`, reset or
  clean. Commit explicit paths (or explicit hunks through a temporary index).

Development test loop used in this cycle: an extracted RC5 bundle at
`/tmp/tabrepro/rcu/Swordfish-Portable-0.0.1-RC5` (temporary, may be gone),
`src/swordfish` copied into its `usr/bin/`, launched under Xvfb display `:91`
with Fluxbox, driven with `xdotool`/`wmctrl` and checked with screenshots.
Clear `<bundle>/portable-data/cache/swordfish/previews` for fresh preview tests.

### Discovery and network management

RC4 kept discovery hidden, but the next-cycle implementation now exposes a
Network root in the sidebar and runs `swordfish-network --discover` on demand:
expand the root, click the Network title, or click Refresh. It does not run at
startup. Records are progressive (`SERVER/STATUS/DONE`), merged, sorted and
validated before UI display. Discovery itself never mounts or prompts.

Current validated scope:
- Linux/Samba hosts from host GVFS (`network:///` and `dns-sd://local/`).
- Windows hosts from WS-Discovery + metadata Get + TCP 445 open check.
- Only file-sharing machines (port 445 open) are shown.
- Printers, media servers, FTP/SFTP servers and routers are listed under
  separate headings (section 3.81).
- Local machine is labelled "(this computer)" and listed last.
- Sidebar tooltips include address, workgroup (when available) and discovery
  source(s).

Still pending by design:
- Real LAN validation of the new share-tab and selected-share mounting flow.
- Windows 10/11 confirmation on real LAN runs.

Network Test 1 found all three computers on the user's LAN, but connecting
through the legacy Connect dialog failed with
`gio: undefined symbol: g_unix_mount_get_root_path`. Its host `gio` process
inherited the portable bundle's older GLib libraries. The dialog's SMB/SSH
mount and keyring commands now use `xf_hostcommand` around the entire shell
pipeline, restoring host library, GIO and desktop settings. This corrects the
reported loader failure; successful LAN mounting still needs user validation.

The user then approved a different browsing workflow: single-click a computer
to list its shares in a normal tab, double-click one share to mount/open only
that share. Share listing uses asynchronous host GIO, with anonymous access
first and an authentication dialog only when requested by the server. Named
users can submit blank passwords. A server tab is a virtual, read-only list,
not a local filesystem directory; destructive actions and drag/drop are blocked
until a share is opened. Server tabs participate in tab switching and history.
Typed `smb://server/` addresses also use this flow rather than a share chooser.
Focused tests cover anonymous listing without any share mount, credential
requests/cancellation, blank passwords and exactly one selected-share mount.

Network Test 2 LAN report: remote Linux shares listed and opened (already
mounted or stored credentials); Windows asked for a login. Opening a share on
"this computer" left a permanent busy cursor and froze the window. Mounting
ran synchronous `gio` commands on the GUI thread, and `gio mount` can keep
re-asking for credentials on a closed stdin. Every share-mount command in
`FilePanel::resolveNetworkPath` (`gio info`, guest/authenticated `gio mount`,
`secret-tool search`) now runs through `networkRun`, bounded by host
`timeout` (10 s info/guest, 20 s authenticated mount). A timeout reports
"The server did not respond in time." in the credentials dialog instead of
hanging. A regression (fake `gio` hanging for `hang.test`) checks this. This
is a bounded freeze, not a fully asynchronous mount.

Network Test 3 built successfully and passed the GUI regression, including
the hanging-mount timeout test, and a packaged launch smoke check. The user
confirmed that opening Data on this computer displays the login dialog after
roughly 20 seconds, then mounts and opens successfully with domain MAKHLOUF
and the user's Samba credentials. Opening an already-mounted share also works.
The remaining connection UX work is to reduce the pre-login delay and keep
the window responsive while connecting.

Windows login testing is explicitly deferred at the user's request until
Windows shares are reviewed/configured, possibly on Windows 10 or 11.
It is not a prerequisite for continuing the Linux connection UX work.

The next LAN report exposed a separate unmount problem: Swordfish reported
"successfully unmounted" while the share remained mounted in both Swordfish
and Thunar. The file pane used the configured ordinary `umount` command for
GVFS paths, and `File::mount` ignored nonzero command exit codes when displaying
success. The shared runner now recognizes GVFS roots (including descendants),
uses host `gio mount -u` with a 30-second timeout, checks command status and
requires the GVFS entry to disappear. Ordinary mounts retain the configured
commands. Failed operations no longer navigate away or display success.
Successful network unmounts redirect affected active/inactive tabs in both
panes, and the directory tree, to the home folder before the success message.
The shared command runner remains linkable by the companion applications.
Regression coverage includes command failure with informational messages
disabled, a zero-exit command leaving the mount present, host environment
restoration, URI reconstruction and active/inactive tab cleanup.
The full native build and GUI regression passed. Network Test 4 was built
against Debian 10 on temporary storage and passed packaged help/GUI launch
checks; real LAN unmount validation is still pending. No source changes have
been committed.

Separately, unmounting through Thunar produced an error in Swordfish even with
warning messages disabled. External-unmount handling has not yet been changed;
the exact error still needs inspection. The pre-login delay is also unchanged.

Network Test 4 LAN validation confirmed that unmounting in Swordfish succeeds
and removes the share from Thunar. Swordfish, however, retained multiple stale
5TB Devices entries while only 4TB remained mounted; refresh did not remove
them, but restarting did. Mount-list rebuilds now clear all old rows rather
than removing rows by dictionary label, preventing accumulated stale entries.
Permission/read errors do not masquerade as an empty mount list.

The user approved closing tabs for unmounted shares rather than redirecting
each tab Home. Both panes now close affected active/inactive tabs and subfolder
tabs, retain unrelated tabs, and keep one Home tab only if no tabs survive.
Devices snapshot removals trigger the same cleanup for external unmounts.
A remote-list error caused by a vanished mount invokes cleanup instead of
showing the expected disappearance as a folder-loading failure. Opening an
already-mounted share reports "Share is already mounted at ..." with its
local path, reusing the existing mount without a new mount command.
The native build and GUI regression passed, including external removal,
repeated mount/unmount cycles, tab closure/Home fallback, existing-mount
notification and the earlier failure/status tests. Pre-login delay and
Windows testing remain unchanged/deferred.
Network Test 5 was packaged against Debian 10 using temporary storage, passed
packaged help/GUI launch and runtime-path checks, and is available as
`build/Swordfish-Portable-Network-Test5.tar.gz`. The user reported successful
LAN testing of Network Test 5 on 2026-10-18.
All changes remain uncommitted.

About and Help now provide a clickable project repository URL, opening
`https://github.com/hasmak-44/Swordfish-FM` through host `xdg-open` rather
than inheriting portable libraries. The duplicated plain URL in About was
removed; existing copyright and licence notices are unchanged. The native
build and GUI regression passed, including activating both links with a
fake host opener. This addition is not in the already-built Network Test 5
archive and will need packaging before publication.

The user approved attribution as Hassanein Makhlouf (hasmak-44), with
AI-assisted development, without asserting joint copyright in upstream work.
About, Help and the README now carry this credit while retaining existing
copyright/licence notices and acknowledging Xfe's contributors. Project
communications use GitHub Issues; no personal email is added.

Publication approved on 2026-10-18: commit the post-RC4 networking,
unmount/tab lifecycle, attribution and project-link changes on portable-layout,
then publish a separate Network Preview 1 prerelease. The frozen RC4 tag and
assets must remain unchanged. Preview limitations include the pre-login delay
and Windows validation deferred until the user's Windows shares are ready.

### Theme editor, Preferences and fixed dialog colours

Implemented locally in section 3.70, with the agreed palette and Preferences
layout. The newer portable test build is recorded in section 3.107. The user
has opened it; desktop feature testing and feedback (including opacity,
eyedropper and palette/texture import-export) remain outstanding.

### Display scaling (discussion; not implemented)

Users with large, high-resolution monitors have reported that the interface
can be too small to read or use comfortably. The proposed direction is to
separate detected display information from an independently adjustable UI
scale, initially 100%. Scaling should cover text, icons, menus, toolbars and
other controls together; file-pane zoom controls are explicitly out of scope
and should remain unchanged.

Do not treat pixel resolution alone as physical DPI: monitors with different
physical sizes can have the same resolution. First audit the current scaling
pipeline and what reliable display-density or desktop-scaling information is
available. The existing `SETTINGS/screenres` value is a percentage despite
the current "Screen DPI" UI, and `main.cpp` rounds it to an integer scale.
Any replacement must preserve existing users' effective UI size and account
for all consumers, including fonts, icons, cursors, spacing and dialogs.

This is a substantial, cross-cutting change and should be planned in stages:
audit and settle detection/fallback behavior; design settings and migration;
implement scale propagation; then validate several scales (including a
fractional scale), restart and monitor changes, and unchanged pane zoom.
No implementation or testing commitment has been made yet.

### Background-image scope (implemented)

The user accepted three selectable scopes: the existing whole UI, both file
panels together, or the tree/sidebar plus both file panels together. The
background image change is recorded in section 3.113. Fit and Fill preserve
aspect ratio; Fit shows the whole image and Fill crops to cover the selected
scope. Tile retains original-size repetition.

### Application and executable UX

Earlier discussion proposed removing the legacy content-app suite entirely,
text-only generic Edit, a simplified two-choice executable-text policy and
system-first fallback behavior. Parts of the broader opening/settings redesign
were implemented, but not all of that final simplification.

RC4 still builds the legacy companions and currently retains the three
Always run / Ask / Don't run script choices. Do not describe their proposed
replacement as shipped. Reconfirm the intended next-stage behavior and trace
all panes/search/menu entry points before changing it.

### Broader roadmap

Discussed, not blanket implementation claims:

- Separately downloaded, self-contained extensions, with cloud integration
  first; see [the recorded extension design](docs/design/extensions.md).
- Persistent context menus and deliberate right-button drag/drop semantics.
- Customizable menus and well-scoped custom actions.
- Operation centre/queues, conflict handling and clearer progress.
- Honest, limited undo rather than unsafe promises.
- Bulk rename previews.
- Pane comparison and search results as useful working views.
- Checksums and small navigation improvements.
- Longer-term separation of toolkit-independent behavior from FOX.

Avoid speculative automatic synchronization, a large plugin framework or a new
application suite without renewed requirements.

## 10. Release and continuity discipline
At the end of an earlier session, unrelated staged files still existed, including
editor/customization files, source ZIPs, generated autotools files and
translation changes. Some paths had both staged and unstaged edits.
That is not permission to commit, delete or reset them.

For another release:

1. Agree scope/version and inspect the worktree.
2. Validate the actual change and directly related behavior.
3. Commit only intended paths, preserving unrelated staged content.
4. Check author privacy and signing availability before attempting publication.
5. Build from the exact committed tree or a verified identical tree.
6. Verify version, GUI readiness, helper linkage, archive contents and checksums.
7. Exclude user settings/cache/logs from binaries.
8. Include matching source and required third-party notices.
9. Verify uploaded digests before publishing.
10. Record user acceptance separately from local automated tests.
11. Update this guide when decisions, limitations or the stable baseline change.

During that earlier release, the local GPG signing key was unavailable.
Per-command signing overrides were used rather than changing global
configuration. GitHub email privacy rejected
new private-address commits; metadata-only amendments required explicit approval.
Do not amend published commits/tags as an automatic workaround.

### Durable starting point

0.0.3 is the latest stable release; 0.0.4 beta 2 is the latest published
prerelease (section 3.142). It includes the fixes reported after beta 1
(sections 3.129-3.141), including safer `.part` copies in place of the
cancellation cleanup deferred from beta 1 (sections 3.127 and 3.138). Generated
autotools files may remain modified after local builds and must not be included
in feature commits. Inspect the current branch and worktree rather than relying
on an old experimental ZIP, roadmap or handoff. Do not publish local work
without the user's permission.

## 11. WP-09 Stage B checkpoint: SMB credentials off the process argument list (30 December 2026)

`FilePanel::resolveNetworkPath` used to build every GVFS and keyring helper as a
shell string and run it through `popen`: the mount used
`printf '%s\n' <password> | gio mount <uri>` and the keyring store used
`printf '%s' <password> | secret-tool store ...`. The password was therefore part of
the parent `/bin/sh -c "<string>"` command line and any local user could read it from
`ps` or `/proc/<pid>/cmdline` for as long as the mount ran (up to
`NETWORK_MOUNT_TIMEOUT`); the same string also passed the server, share, domain and
user names through the shell.

H-27 is fixed with `xf_runargvoutput(argv, input, seconds)` in
`src/xfeutils.{h,cpp}`: a program is started from an explicit argument vector with no
shell (`timeout -k 2 N` keeps the existing time limit), the caller's `input` is
written to a private pipe that becomes the child's standard input, and standard output
plus standard error are captured. All six helpers in `resolveNetworkPath` use it
(`gio info`, `gio mount -a`, the guest `gio mount`, the `secret-tool search`, the
password `gio mount` and the `secret-tool store`). The child applies
`xf_restorehostenv()`, which was extended to restore the whole host environment
(`LD_LIBRARY_PATH`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`,
`XDG_STATE_HOME`, `XDG_CONFIG_DIRS`, `XDG_DATA_DIRS`, `GIO_MODULE_DIR`) and to clear
the bundle's own `SWORDFISH_*` variables, matching what `xf_hostcommand()` does for
shell children.

Two process-boundary details matter for later work:

- `SIGPIPE` is blocked while the credential is written and a pending signal is
  discarded, because a helper that exits without reading its input would otherwise
  terminate the application (the GUI does not ignore `SIGPIPE`).
- `SIGCHLD` is blocked for the duration of each helper so the application's harvester
  cannot reap the child before its exit status is read. The deferred signal reaches the
  harvester when the mask is restored. A rejected alternative — re-registering the FOX
  harvest target with `removeSignal`/`addSignal`, as `File::mount` does — crashed inside
  `FX::FXApp::removeSignal` (backtrace:
  `removeSignal ← networkRunArgv ← networkLocalPath ← resolveNetworkPath`).

While diagnosing a first version that restored only the library path (the bundle's
`GIO_MODULE_DIR` leaked into the helper), a helper's grandchild stayed a zombie for the
rest of the run: with `waitpid(-1, WNOHANG)` one SIGCHLD reaps one child and the
coalesced signal for the second exit was already consumed. That is concrete evidence
for the owned-PID registry agreed for M-043 in Stage C.

Verification: the `gio` stand-in (`tests/fake-remote-directory.py`) now records its own
arguments, its standard input and its parent's command line, and the
`folder-expansion` case for `smb://bob:password@...` asserts the password is in neither
argument list while still arriving on standard input. The R1 probe shows the baseline
parent command line containing the secret and the fixed one not. Local
`tests/run-folder-expansion-regression.sh` passes with `EXIT:0`, all cases PASS and the
longest GUI event at 141 ms (limit 150 ms), 0 warnings.

## 12. WP-09 Stage B complete: H-27 corrected and H-28 fixed (30 December 2026)

The H-27 checkpoint had to be corrected after its first pushed version failed *Native
regressions* run `52788879742` in both jobs. That version also restored the whole host
environment inside `xf_restorehostenv()`, which removed the bundle's `XDG_CONFIG_HOME`,
`SWORDFISH_PORTABLE` and `SWORDFISH_PORTABLE_DATA` from commands the bundle launches:
`custom-actions-ui` aborts in `checkLaunchEnvironment`
(`tests/custom-actions-ui-regression.cpp:173`). The corrected design leaves
`xf_restorehostenv()` untouched and gives the host environment only to the network
helper, through the new file-static `xf_hostenvironment()`, which builds the `env`
argument list that `xf_hostcommand()` used to build as a string. The reproduction in the
`swf-ci-deps` container showed the same assertion before the correction and passes
`custom-actions-ui` (`CAUI_EXIT:0`) after it.

H-28 (`packaging/deb-portable/debian/postinst`, finding S14-030) is fixed in the same
sprint. `install_copy` created its staging folder as root with `mktemp -d` followed by a
separate `chown`, inside a folder the install user can write to (any location outside
`/opt`), so that user could replace the empty folder with a symbolic link and have root
change the ownership of the link's target, for example `/etc/passwd`; upgrades and
`dpkg-reconfigure` reuse the recorded owner and could be raced the same way. Now:

- the staging folder is created by the install user (`as_user mktemp -d …`) whenever
  they can write to the parent, so root neither creates a folder nor changes ownership
  in a tree that user can modify;
- under a parent only root can write (for example `/opt`), where the user cannot replace
  the folder, root creates it and hands it over with `chown -h` and the result must be a
  real directory;
- the rename into place and the removal of an older copy run as the install user when
  their parent allows it (new `user_writable` and `remove_tree` helpers), so root only
  touches system paths such as `/usr/local/bin` and `/var/lib/swordfish-portable`;
- the `/opt` description in `packaging/deb-portable/README.md` now says that root
  creates the `Swordfish-Portable` folder there and gives that folder to the user,
  because `/opt` itself stays root-owned.

`tests/run-portable-deb-regression.sh` wraps `chown` and `mktemp` inside its
`debian:bookworm-slim` container, installs the package again and asserts that root never
runs `chown` with a path inside the user's folder, that the staging folder was created
by the install user, and that no installed file is owned by anyone else. R1 used two
packages built from the same payload: the baseline `postinst` fails the check
(`FAIL: root changed ownership inside a folder the user can write to (H-28)`, exit 1)
and the fixed one passes the whole suite (exit 0), including the pre-existing install,
reinstall and removal checks.

With H-27 and H-28 verified, **WP-09 Stage B is complete**; Stage C (M-043 option A,
M-044, M-048, M-162, M-163, M-201 option A) is next. Audit totals: **122 of 470
addressed, 348 remain**.

Committed as `3aa9088b` (the H-27 correction) and `e113c76b` (H-28), pushed to
`origin/portable-layout` with the remote head verified equal to the local head.
*Native regressions* run `52796780005` completed with the `regressions (debug)` and
`regressions (release)` jobs both `success`.

## 13. High-first scope for 0.0.5-rc2 and the deferred register (30 December 2026)

On 30 December 2026 the user set the scope for the run to `0.0.5-rc2`: only High
issues and the Medium/Low issues tightly coupled to them are fixed before rc2, and the
rest of Medium/Low is deferred until rc2 is released. rc2 is a test build for the
user's own evaluation and is published as rc2 only if approved. Its target is a build
with no known data-loss defect reachable in a normal workflow and no crash in a normal
workflow, with items discovered during testing evaluated against that target and
discussed rather than left open-ended.

The coupling judgement is written down rather than felt. An issue joins a package only
if it shares the High's function or class, the same failure mode and fixture, a
verification dependency, or the ownership/lifetime of the object the High changes; a
new fixture or harness, a file outside the package, a product decision, a user-visible
change beyond the High, or a larger effort than the High all exclude it. Each inclusion
is recorded with the shared file and function, so "while I'm here" cannot creep in.

`docs/audit/DEFERRED.md` is the register. It classifies all 159 remaining Mediums by
consequence (42 data-loss, 19 crash, 3 security, 31 GUI-freeze, 50 wrong-result, 12
cosmetic, 2 code-quality), reachability (normal, precondition, hostile) and now-cost,
and marks 25 promotion candidates in three tiers: Tier 1 rides on a pattern already
written and verified in a fixed High (about 2.2 sessions), Tier 2 is a severe
consequence in normal use with new work (about 3.2 sessions), Tier 3 is data placement
or mis-target at medium confidence (about 4.1 sessions). About 176 Lows and 5 Info stay
deferred as a group and are picked up by the ride-along rule, which pulls deferred
items in when a later package has to visit their files anyway. The register also lists
which candidates must first be checked against a closed package's fix, so already-fixed
work is not repeated.

Committed rc2 scope: WP-09 Stage C (M-043, M-201) first — the owned-PID registry
replaces the `waitpid(-1)` harvester that every child-spawning test in the later
packages exercises, so doing it first avoids redoing the workaround the H-45 and H-27
sprints had to build — then WP-10 (H-37, H-38, H-39, H-41, H-46 with seven coupled
Mediums) and WP-11 (H-19, H-20, H-21 with nine Mediums and two Lows). The version bump
to `0.0.5-rc2` is a single commit made when the artifact is cut, not during
development; local test builds for the user are produced under `build/` with a
descriptive name and checksums without touching the tree version; no tag or release is
created without the user's instruction.

Audit totals at this decision: **122 of 470 addressed, 348 remain** — 8 High and 340
Medium/Low/Info.

## 14. WP-09 Stage C: the SIGCHLD harvester reaps only owned children (30 December 2026)

M-043 (option A) is fixed. `XFileExplorer::onSigHarvest` reaped with
`waitpid(-1, &status, WNOHANG)` and then offered each status to a fixed chain of
components, so any child the application owned was consumed by the harvester first —
including children whose owner waits for them itself: `popen`/`pclose` in `File::mount`
(which needed a global `ChildSignalGuard` that unregistered SIGCHLD and re-armed it),
the helpers in `xf_runargvoutput` and `xf_runst`, and the direct `waitpid` calls in
`CustomActions`, `SystemIntegration`, `Properties`, `Preview` and `ExtractProgress`. The
owner then saw `ECHILD` and lost the status: `ExtractProgress::onPoll` records "Reaped
elsewhere without a status" and assumes success, and `CommandWindow::onWatchProcess`
reports "Unable to obtain command status". Two children exiting in quick succession also
left one unreaped, because one coalesced SIGCHLD reaps one child — the evidence that
surfaced while fixing H-27.

The fix is a bounded registry of owned PIDs in `src/xfeutils.h` (`xf_ownchild`,
`xf_disownchild`, `xf_isownchild`, `xf_reapowned`), implemented as inline functions over
one function-local static table: a fixed array the harvester can read from a signal
context (no allocation, no locks, one word per slot), shared by every translation unit
without adding an object to the small `swordfish-preview` link. `onSigHarvest` reaps with
`xf_reapowned` instead of `waitpid(-1)`, so only registered children are harvested and
every other child keeps its exit status with its owner. The seven components whose
statuses the harvest chain consumes register their child right after `fork()` and release
it when they reap it themselves — 22 call sites across `CommandWindow`,
`ExtractProgress`, `Properties`, `Preview`, `RemoteDirectory`, `DirPanel` and
`startupnotification`. An entry whose owner reaped the child first is dropped on
`ECHILD`, so the two paths cannot double-report.

Two workarounds are deleted with the defect: `File::mount`'s global `ChildSignalGuard`
and the SIGCHLD masking H-27 had added to `networkRunArgv`.

Verification: new `tests/owned-children-regression.cpp` (+
`run-owned-children-regression.sh`, wired into `run-all.sh`) covers the kept status
across a harvest, the single reap, the stale entry, a mixed harvest and the registry
bounds; its registry cases compile only when `XF_OWNED_CHILDREN_API` is defined, so the
same file also runs on a pre-fix tree. R1: the frozen tree `36e3d309` aborts at
`owned-children-regression.cpp:85: Assertion 'reaped == child' failed` (exit 134); the
fixed tree passes all five cases with 0 warnings, and `preview` (including its
"centralized child harvesting ... leave no zombies" case), `launch-error`, `properties`
and `archive-folder` pass locally. Audit totals: **123 of 470 addressed, 347 remain**.

The M-043 checkpoint needed one CI correction. The first push (`963ceb0b`) failed
*Native regressions* run `52823794201` in both jobs: `theme-workflow` simulates a
Properties worker by assigning `box->pid` directly instead of forking through the
component, so the registry-based harvester no longer reaped it. The test now registers
that simulated child with `xf_ownchild`, the same contract the component follows, and
`theme-workflow` passes locally.

## 15. WP-09 Stage C closed: M-201 and the terminal child (30 December 2026)

M-201 (option A) is fixed. `cacheDirectory()` registers `removeOwnCache` with `atexit`,
and `removeOwnCache` deleted whatever `cacheRoot` named. `xf_runst` forks a child that
runs the internal `st` terminal in-process and then called `exit()`, so that child ran
the application exit handlers and removed `<cache>/swordfish/archives/<pid>` — the live
cache of the running parent, including nested-archive copies and opened files; the
vendored terminal's own `exit()` paths did the same.

The fix records the creating PID in `cacheOwner` and removes the cache only when
`cacheOwner == getpid()`, so a forked child's handlers are inert, and the `xf_runst`
child now uses `_exit(EXIT_SUCCESS)` so it never runs the handlers at all. No vendored
`st/` file is edited.

Verification: `tests/archive-folder-regression.cpp` adds `checkCacheOwnership`, which
creates the cache by listing an archive, forks a child that exits normally (the real
defect path) and asserts the live cache survived and is still usable. R1: the frozen
tree `963ceb0b` aborts at
`archive-folder-regression.cpp:689: void checkCacheOwnership(...): Assertion
'stat(cache.c_str(), &info) == 0 && S_ISDIR(info.st_mode)' failed` (exit 134); the fixed
tree passes the whole suite with 0 warnings.

With M-043 and M-201 verified, **WP-09 is complete** (Stages A, B and C). The remaining
rc2 scope is WP-10 and WP-11. Audit totals: **124 of 470 addressed, 346 remain**.
`963ceb0b` (M-043), its CI correction and M-201 in `c6c9fe78`, and the documentation
commit `25c411c3` are pushed to `origin/portable-layout` with the remote head verified;
*Native regressions* run `52830600432` completed with the `regressions (debug)` and
`regressions (release)` jobs both `success`.

## 16. WP-10 Stage A: the tree hover expansion cancels without a row (31 December 2026)

WP-10 ("Lifetime and crash fixes": H-37 H-38 H-39 H-41 H-46 with M-020 M-033 M-051 M-053
M-057 M-190 M-194) is the first of the two remaining rc2 packages. It is worked in four
sprints: **Stage A** the tree/sidebar lifetime and crash group (H-37, M-051, M-053, M-057,
M-190), Stage B the FOX override crash pair (H-38, H-39), Stage C the file-list/panel
lifetime group (H-46, M-020, M-033, M-194) and Stage D the Expand Tree symlink cycle (H-41).

H-37 is fixed. `DirList::onDNDMotion` arms `ID_EXPAND_TIMER` (500 ms) while a folder row is
under the drop position, and `DirList::onExpandTimer` re-armed it after each expansion. The
callback took `item = (DirItem*)getItemAt(xx, yy)` and read `item->state` with no null
check, so a pending expansion whose row had gone (a refresh, a collapsed branch, a navigate
away) crashed instead of cancelling. The callback now returns 0 — and therefore leaves no
timer — when the hit test finds no row or the row is not a directory.

Verification: new `tests/lifetime-regression.cpp` (+ `tests/run-lifetime-regression.sh`,
wired into `tests/run-all.sh`) makes the folder tree the visible side panel
(`dirpanel_mode` 2), warps the real pointer into a visible directory row with
`FXWindow::setCursorPosition` so the callback's own `getCursorPosition`/`getItemAt` pair
finds it, lets the callback expand that row and re-arm the pending timer, removes the row
and dispatches the pending expansion through the real timeout path
(`FXApp::handleTimeouts`). The R2 sweep traced every other `getItemAt` result in the tree
code (all guarded) and all four timer entry points. R1: frozen `32e7c5b3` segfaults (exit
139) after the positive case passes; the fixed debug tree passes with 0 warnings. Audit
totals: **125 of 470 addressed, 345 remain**. `cacc2b0c` is pushed to
`origin/portable-layout` with the remote head verified, and *Native regressions* run
`52931519492` completed with the `regressions (debug)` and `regressions (release)` jobs
both `success`.

Also recorded, not fixed (outside the 470): `Makefile.am` `EXTRA_DIST` omits every test
suite added since WP-02 (`file-containment`, `launch-error`, `buffer-safety`, `clipboard`,
`filename-identity`, `properties`, `owned-children` and `lifetime`), so `make dist` ships a
test tree whose `run-all.sh` references absent files; correcting it needs an `automake`
regeneration of the tracked `Makefile.in`, so it waits for a user decision (suggested id
S20-002).

## 17. WP-10 Stage A: explicit panel destruction frees the status label once (31 December 2026)

M-051 is fixed. `DirPanel::create()` creates the status label as a child of the status bar
(`status = new FXLabel(statusbar, ...)`) and `DirPanel::~DirPanel` deleted the bar and then
the label, so an explicit teardown of an initialized panel freed the label twice. FOX
destroys a composite's children with it, so the destructor now deletes only the bar; the
objects the panel owns separately (the directory list, the four dialogs, the three lists,
the splitter, the preview image and the tab book) are still released, and both panel
timeouts are still removed first. `xf_shadebar` only assigns colours, so the ownership
assumption was verified rather than assumed. The same shape exists in `FilePanel`, which is
M-020 in Stage C.

Verification: `tests/lifetime-regression.cpp` gains `checkPanelTeardown`, which locates the
status label through the panel (its target is the panel and its selector is
`DirPanel::ID_TITLE`), asserts that the label's parent is a composite inside the panel, and
then tears the initialized panel down. R1: frozen `cacc2b0c` (H-37 fixed, M-051 not) passes
the H-37 cases and the ownership case and then segfaults on the teardown (exit 139); the
fixed debug tree passes with 0 warnings. `2ab3e0a5` is pushed with the remote head verified,
and *Native regressions* run `52933212168` completed with the `regressions (debug)` and
`regressions (release)` jobs both `success`. Audit totals: **126 of 470 addressed, 344 remain**
at that checkpoint.

## 19. WP-10 Stage A: context menus free their menu panes (31 December 2026)

M-053 is fixed. The folder panel's Tree (`onCmdPopupMenuDirList`), Places, Mounts and Bookmarks
context menus created their `FXMenuPane`s with `new`, ran the modal popup and never freed them,
and `appendTreeIconSizeMenu` created the icon-size pane with the panel as owner and returned
`void`, so nobody could free it either: every reopened menu (including the sidebar's) retained
its pane, its items and their X windows until the application exited.

`appendTreeIconSizeMenu` now returns the pane it creates. The four list popups delete their menu
after `runModalWhileShown`, and a file-scope `MenuPaneReaper` in `src/DirPanel.cpp` frees the
cascaded panes once the pane holding their cascade has gone — a cascade's destructor clears its
popup reference, so freeing the cascaded pane first would leave the live cascade pointing at
freed memory. The sidebar popup's menu became a heap pane so the reaper runs after it.

Verification: `tests/lifetime-regression.cpp` gains `checkContextMenuPanes`, which warps the
pointer onto a visible directory row, opens and dismisses the directory-list menu three times
and asserts the application's window count is unchanged (the panes are FOX children of the root
window). R1: frozen `cacc2b0c` reports `window count grew from 1286 to 1385 over three
directory-list menus` and aborts (exit 134); the fixed debug tree passes with all five cases and
0 warnings after a clean `make -C src clean` rebuild. The whole-tree sweep of `new FXMenuPane`
also recorded the same pattern in files owned by deferred packages as **S20-003** (`Preferences`
WP-16, `RenameDialog` WP-19, `TabButtons` WP-14, `XFileExplorer` WP-15) for the user's decision.
*(Correction, 31 December 2026: that record was wrong for the first three — they free their pane with
`delete(menu);`, which the sweep's pattern missed. What remains is the one-time `XFileExplorer`
startup panes, deferred to WP-15 and not in rc2 scope; see the
[S20-003 correction](docs/audit/FIX-LOG.md#s20-003-xfileexplorers-startup-menus-keep-their-cascaded-panes-31-december-2026)
in the fix log.)*
Audit totals: **127 of 470 addressed, 343 remain**. `04d847e1`.

## 20. WP-10 Stage A: the tree stops casting its items to a phantom class (31 December 2026)

M-057 is fixed. `src/DirList.h` declared a second tree-item class, `class TreeItem : public
FXTreeItem`, with `FXDECLARE` but no `FXIMPLEMENT` and no construction anywhere. `createItem`
built a `DirItem` and cast it to `TreeItem*`, and the whole tree API then passed items around as
that unrelated sibling: traversal, expansion, removal, the path/name helpers, `prevSelItem` and
`DirPanel`'s handlers — 95 uses. Because both classes begin with the same `FXTreeItem` layout the
casts appeared to work, and the audit's S0 attempt at vptr-sanitized linking failed on the
missing type information.

The phantom class is gone and the tree API uses `DirItem`, the class it actually constructs and
traverses; `createItem` now returns the `DirItem` directly. No behaviour change: the item objects
and their layout are unchanged.

Verification (class B): `grep -rw TreeItem src tests` names nothing now (95 uses before); a clean
`make -C src clean` debug rebuild is `EXIT:0` with 0 warnings and 0 errors;
`tests/run-lifetime-regression.sh` passes all five cases and
`SWORDFISH_TEST_WM=1 tests/run-custom-actions-ui-regression.sh` passes (`CAUI_EXIT:0`), covering
the tree zoom and the panel's item casts. Audit totals: **128 of 470 addressed, 342 remain**.
`b63a02f2`.

## 21. WP-10 Stage A complete: the sidebar icon cache follows its rows (31 December 2026)

M-190 is fixed, and with it WP-10 Stage A (H-37, M-051, M-053, M-057, M-190).

`sidebarScaledIcons` in `src/Places.cpp` is a shared map from `(source FXIcon*, size)` to the
scaled copy the sidebar rows draw, and it was emptied only by `DirPanel::setIconSize`. Every
sidebar rebuild (`DirPanel::syncSidebar`, driven by the panel's own 250 ms refresh) replaces the
rows of a changed group — and with them the custom icon a bookmark owns — so the entries keyed
by the destroyed icons stayed: when the allocator reused such an address the sidebar could draw
another row's icon, and the scaled copies with their X pixmaps were retained for the session.
`syncSidebar` now clears the shared cache when it replaces a group's rows, before the removal
loop, so no entry can outlive the icons it was keyed by; sharing within one row generation is
unchanged.

Verification: `tests/lifetime-regression.cpp` gains `checkSidebarIconCache`, which sets
`treepaniconsize` to 24 (the cache is used above the 16 px default), walks every row through
`SidebarItem::getWidth`/`getHeight` — the layout path that fills the cache — adds a bookmark so
the panel's own refresh has a changed row set, and asserts the cache is empty afterwards. R1: a
tree at `222351ab` carrying only the diagnostics accessor reports `4 entries` and aborts on the
assertion (exit 134); the fixed debug tree passes all six cases with 0 warnings after a clean
rebuild. `SidebarTree::scaledIconCacheSize()` was added as a documented diagnostics accessor.
Audit totals: **129 of 470 addressed, 341 remain**. `1fe29ccb`.

## 22. WP-10 Stage D: Expand Tree bounds its walk (31 December 2026)

H-41 is fixed, and with it the last High of the folder-tree group; WP-10 Stage D is complete.

`DirPanel::onExpandTree` walked the subtree under the clicked row with two mutually recursive
helpers (`exploreUp`/`exploreDown`) that expanded every child with no visited set, no depth limit
and no cancellation, while `DirList::listChildItems` follows a symlinked directory and marks it as a
folder. A directory holding links that point back into it — the report's probe used `a -> .` and
`b -> .` — therefore doubled its subtree at every level (2, 4, 8 … nodes) and never returned; the
window froze and memory grew until it ran out.

The walk now carries a `std::set` of visited `(st_dev, st_ino)` pairs and a depth. `exploreDirectory`
resolves a row's pathname, stats it and refuses a directory this walk has already expanded, so a
cycle stops at the second visit; the clicked row is always expanded and its identity is seeded
before the walk starts, so a link pointing back at it is refused while the row itself still opens.
`EXPLORE_MAX_DEPTH` (128) is a second bound for a pathological hierarchy. Nothing else changes: a
normal subtree still expands to its leaves, symlinked folders stay expandable and the Collapse Tree
walk is untouched. The two helpers had exactly two callers (the Expand and Collapse handlers) plus
their mutual recursion, and `ID_EXPANDTREE`'s two menu entry points share the handler.

Verification: `tests/lifetime-regression.cpp` gains `checkExpandTreeCycle`, which builds `h41loop`
(a directory whose `a` and `b` links point at it) and `h41normal/one/two` inside the suite's own
fixture, lists the fixture so both rows exist, runs Expand Tree on each row under a 20 s `alarm` and
a 512 MB `RLIMIT_AS`, and asserts the walk returns and that the plain subtree reaches its leaves. R1:
the pre-fix tree at `11b323d5` segfaults on the cyclic directory (exit 139, the walk exhausted the
limit); the fixed debug tree returns in 1 ms and passes all eight cases with 0 warnings after a clean
rebuild. Two designs were rejected along the way and are recorded in the fix log: a forked child
crashed the suite with an X fatal error (shared X resource ID space), and the first fixture sat
outside the suite's scratch directory and collided with earlier leftovers. Audit totals:
**130 of 470 addressed, 340 remain**. `94d9719e`.

## 18. S20-002: the distribution tarball ships every regression suite (31 December 2026)

A defect outside the 470, found while documenting the WP-10 H-37 checkpoint and taken into
WP-10 Stage A with the user's approval. `Makefile.am`'s `EXTRA_DIST` still listed only the
suites that existed at `0d511ec3` (WP-02), so every suite added since — `clipboard`,
`filename-identity`, `properties`, `buffer-safety`, `file-containment`, `owned-children` and
the new `lifetime` suite (14 files with their runners) — was absent from `make dist`. A
tarball built from the tree therefore shipped a `tests/run-all.sh` that references files it
does not contain, and none of those suites could be built or run from a release archive.

`Makefile.am` now lists all 14 files and `Makefile.in` is the regenerated output of
`./autogen.sh`. The local toolchain matches the committed generated headers (automake 1.16.5,
autoconf 2.71), so the regeneration is exactly the seven added `EXTRA_DIST` lines:
`configure` and `aclocal.m4` were regenerated byte-identical, which keeps the tracked
`configure` valid (M-211).

Verification: the missing-file sweep of `tests/*` against `Makefile.am` listed all 14 files
before the fix and is empty after it; `make dist` produces `swordfish-0.0.5-rc1.tar.gz`
(24,726,687 bytes) whose listing has 59 `tests/` entries including each previously missing
suite; the extracted tarball configures and builds in a clean `/tmp/swf-dist-check` tree
(`./configure --enable-debug && make`: `EXIT:0`, 0 warnings); and
`tests/run-lifetime-regression.sh` runs inside that distributed tree (`EXIT:0`, four cases
PASS). The tarball is a build artifact and is not committed. Fixed in `7e9978d4`; the 470
totals are unchanged (**126 of 470 addressed, 344 remain**).

## 19. WP-10 H-41 correction: the walk takes a directory identity from the row (31 December 2026)

The H-41 fix in `94d9719e` gave itself an unstated precondition: it resolved each row's pathname and
called `xf_stat` on it before deciding whether that directory had already been expanded. A row whose
path cannot be stat'ed was then refused **silently**, and on a filesystem that reports inode 0 for its
directories every row carries the identity `(0,0)`, so the walk would refuse the second such directory.

I first reported this to the project owner as "Expand Tree is a no-op on `smb://`/`dlna://` tree rows on
a remote location". Checking reachability before writing this correction shows that is not reachable:
the folders tree builds rows only from the `/` root (`DirList.cpp:1876`) and from the children
`listChildItems` appends to those rows, so every row is a filesystem path - GVfs FUSE paths included,
and those stat normally - and `getPathnameItem` cannot match a URL. **The severity I reported was
overstated.** The fix log records the correction beside the defect. What remains true is why the design
was wrong: a guard that must stat a path in order to decide whether to walk a row can refuse work it
should do, and it silently did.

The identity now travels with the row. `DirItem` carries `identityDev`/`identityIno`, filled by
`DirList::listChildItems` from the `info` it already holds (a link contributes its target's identity)
and by `listRootItems` for the `/` row. `DirPanel::exploreDirectory` stats nothing; a row without an
identity is never refused, and two new bounds join the depth cap - `EXPLORE_MAX_ROWS` (20000) and
`EXPLORE_MAX_MILLISECONDS` (3000) - so an enormous but valid tree ends in a status-bar message rather
than an unresponsive window. The walk also stops building a pathname and calling a syscall per row.

Verification: clean `make -C src clean && make -C src -j8` (`EXIT:0`, 0 warnings);
`tests/run-lifetime-regression.sh` 9 cases PASS, `EXIT:0`; the cycle case now asserts the identity guard
is what stopped the walk; the new `checkExpandTreeRowIdentity` gives two distinct directories' rows one
identity and asserts exactly one is expanded, and **fails** (`EXIT:134`) when the stat-based rule is
restored temporarily - the fail-before/pass-after evidence for this correction.

Two spot checks from the same review: `finishExtractionStage` no longer turns a successful extraction
into a failure when only its temporary staging folder cannot be removed (warning instead of error, with
the extraction's own result kept, verified by inspection only), and the theme loader's refusal of
symlinked theme files was raised with the owner, since the theme-library removal path distrusts
symlinked theme files by design. **Owner decision, 31 December 2026: keep refusing symlinked theme
files.** No code change; the behaviour is recorded as intended in the RC2 test checklist.

rc2 packaging: [docs/audit/RC2-TEST-CHECKLIST.md](docs/audit/RC2-TEST-CHECKLIST.md) carries the tester
checklist for the delta since `swordfish-0.0.5-rc1` (302 commits, 72 touching `src/`) plus the
known-unverified list - MTP, `smb://`/`dlna://`, keyring, root-owned and read-only targets, filesystem
error paths and inode-0 filesystems - so that silence from a test round is not read as safety.
Audit totals are unchanged: **130 of 470 addressed, 340 remain**.

Release verification and CI: `./configure --enable-release` builds with 0 warnings and its lifetime suite
passes 9/9. The release `tests/run-all.sh` passed 24 of 25 suites; the exception was `folder-expansion`,
which trips its own 150 ms single-event stall check on a loaded machine (170 ms observed while this
machine was also being polled; the suite passes 67/67 when re-run alone). That is a limitation of the test,
not of the product, and it was **kept by the owner's decision on 31 December 2026**, because the check exists to
catch real UI stalls. The pushed commit `21b64a9f` passed the *Native regressions* run `52972245394` with
both jobs `success`.

## 20. WP-00R stage 1: RC verification of the shipped delta (31 December 2026)

The H-41 miss earlier the same day raised the question of the whole delta since `swordfish-0.0.5-rc1`
(302 commits, 72 of them touching `src/`). The user approved a re-verification package - WP-00R, added to
the fix plan - and chose to ship the corrected candidate first, so stage 1 covered the two commits in the
delta that add refusals or error branches **and carry no test in the commit**: `66ae7404` (WP-04 archive and
package hardening) and `923bcb9a` (WP-05 enumeration checks, deletion progress, transfer size preflight,
archive status parsing). Verdicts, input-class tables and the classes that stay unverified are in
`docs/audit/REGRESSION-AUDIT.md`.

`66ae7404` came out clean: every refusal it added is loud, the archive path is quoted exactly once before
any command is built, a leading-dash member name is prefixed with `./`, the transfer size preflight's
precondition holds (the request is written to a seekable `mkstemp` file, not to the protocol socket), and a
sweep of all fourteen `waitpid` call sites found no status read after a failed wait. Two of its hunks had
already been superseded by later work - the forked package removal became an argv-based `CommandWindow`, and
the blocking archive-close poll became the timer-driven `watchArchiveSave` - which is why **the audit target
is the current code and the commit is only a map**: a diff-reading audit would have reported a UI stall that
no longer exists. The SIGCHLD harvester reaps only registered children, so the direct `waitpid` users keep
their status.

`923bcb9a` yielded one real defect: `ExtractProgress::itemName` compared `line.right(4)` with the
three-character literal `"\tOK"`, a comparison that can never be true, so a tool that separates its `OK`
marker with a tab left the marker and the tab in the name shown in the extraction progress label. The new
`checkExtractionProgressNames` case in `tests/archive-folder-regression.cpp` found it and now pins the
accepted forms (a separated marker is stripped; a name that merely ends in the letters OK keeps them): 33
cases PASS, `EXIT:0`, and R1 - with the pre-L-004 condition temporarily restored the suite fails at
`itemName("inflating: folder/READMEOK")` with `EXIT:134`. `itemName` moved out of the anonymous namespace in
`ExtractProgress.cpp` and is declared in `ExtractProgress.h` so the suite can call it.

Two items are recorded rather than changed: the rpm identity line passes `--` where the `dpkg-deb` line does
not (verified that `dpkg-deb -f -- <path>` works, but the argument is the panel's absolute path, so a leading
dash cannot reach it), and `File::remove`, `rchmod` and `rchown` now fail when `readdir` reports an error
where they previously continued - the correct direction, raised with the owner because it changes behaviour.
Audit totals are unchanged: **130 of 470 addressed, 340 remain**, with the `RA-` findings counted outside
them.

Verification of this stage: the release configuration's full suite came in at **24 of 25** - `folder-expansion`
failed twice, on two of its own load-sensitive checks (a single UI event taking 170 ms against the suite's
150 ms budget, and an exact tab-drag geometry equality `firstTab->getX() == firstHome + distance`), and it
is `EXIT:0` when run alone on a quiet machine with a longest measured event of 140 ms. Neither check can be
affected by this stage's change; the 150 ms budget stays by the owner's decision of the same day, and the
pixel equality is test precision, recommended for a small tolerance. Recorded as **RA-04**.

## 21. WP-00R stage 1, item 3: the owned-child registry re-verified, and RA-06 fixed (31 December 2026)

M-043 (`963ceb0b`, 27 December) replaced the application's blanket `waitpid(-1)` harvester with a registry of
owned children, so that a child another owner waits for keeps its exit status. Its blast radius was the widest
of the delta - eleven files - so it was the third Tier-1 item.

The design holds. `xf_reapowned` probes **only registered** pids, clears the slot it reaps itself, and drops a
slot whose child its owner reaped first (`ECHILD`), which is what makes the ownership property hold in the
long run; the two workarounds that the old blanket reaper had forced - the `ChildSignalGuard` that removed and
re-added the SIGCHLD handler around `popen`/`pclose` in `File::mount`, and the `sigprocmask` masking in the
FilePanel network helper - are correctly gone. All fourteen `waitpid` sites in the tree were re-checked for the
`EINTR`/`errno`/uninitialised-status pattern; none reads a status after a failed wait.

One real gap was found and fixed (**RA-06**): three paths reaped a *registered* child themselves and never
released its registry entry - `PropertiesBox::stopSizeWorker`, `PropertiesBox::onWatchProcess` (the size-worker
chore) and `PreviewQueue::stop`. The next harvest clears such an entry via `ECHILD`, so the exposure is the
window until then, and in that window a reused pid could be reaped by the harvester instead of its real owner,
dropping its status. Each site now calls `xf_disownchild(pid)` when its own wait returned the child; the fix is
verified by inspection, because those paths need the Properties dialog or the preview queue to be driven and no
fixture does that. Two further observations are recorded rather than changed: the registry refuses **silently**
at its 64 entries (only a producer relying on the harvester alone could be affected, and that needs more than
64 concurrent owned children - **RA-05**), and the Properties size chore discards the worker's exit status, so a
worker that died early can be presented as a completed scan (**RA-07**, pre-existing).

`tests/owned-children-regression.cpp` gains a sixth case that pins the registry's capacity: a registration
beyond it is refused instead of overwriting a live entry, and a freed slot becomes reusable. The suite reports
six cases PASS with `EXIT:0`. Audit totals are unchanged: **130 of 470 addressed, 340 remain**, with the `RA-`
findings counted outside them.

## 22. WP-00R stage 1, item 4: H-27 credentials re-verified (31 December 2026)

The fourth Tier-1 item was the pair `1afd63cc` + `3aa9088b`, which stopped SMB and keyring credentials from
reaching a process argument. It is the one item of this pass whose claim is asserted end to end: the commit's fake
network helper logs its own arguments, its parent's `/proc/<pid>/cmdline` and its standard input, and the suite
asserts that `password` appears in neither argument list while stdin is exactly the password.

The audit confirms that property in the current code. Every network command was converted to an explicit argument
vector through the new `xf_runargvoutput`; the credential is written to the child's stdin; and
`networkMountUri(addr, withuser)` embeds only the user and domain - never the password - so the URI that does
appear in the arguments is safe. `secret-tool store`, which used to carry the password inside a shell command
text (and therefore in the argv of `sh -c`), now passes it on stdin as well.

The regression hypothesis worth testing was that dropping the shell would silently change behaviour: the callers
decide that a server has stalled by searching the helper's output for the localized string "The server did not
respond in time.", which the old shell wrapper appended for exit status 124/137. `xf_runargvoutput` appends that
same gettext string for the same statuses, so the guest-login fallback still detects a stalled server; it also
blocks SIGPIPE while feeding stdin (a helper that exits without reading cannot kill the application) and bounds
the wait with an outer `seconds + 5` deadline that kills the process group. The second commit gives the host
environment to the network helper alone, through an `env -u SWORDFISH_* VAR=hostvalue` prefix, with
`xf_restorehostenv()` back to library path and PATH.

One cross-fix check: the SIGCHLD masking that `1afd63cc` wrapped around the helper was removed by M-043 with the
reason "its child is not registered", which is correct because `xf_runargvoutput` reaps its own child with a
blocking `waitpid` and never registers it. One observation is recorded rather than changed (**RA-08**): both
environment builders act only on variables that have a `SWORDFISH_HOST_*` companion, so an application started
from the bundle without its launcher would pass the bundle's own `GIO_MODULE_DIR`/`XDG_*` values to host tools -
the pre-H-27 code behaved identically, and a guard belongs with the portable launcher's profile handling.

Audit totals are unchanged: **130 of 470 addressed, 340 remain**, with the `RA-` findings counted outside them.

## 23. WP-00R Stage 1 closed and the local test build 0.0.5-rc1-fix1.20261231-2009 (31 December 2026)

The reduced RC audit the owner asked for is complete through Stage 1. Items 6 to 9 were verified by reading the
current code, not the diffs. **Item 6** (`c6c9fe78`, M-201) removes the archive cache only in the process that
created it - the pid is recorded as the cache root is created, immediately before `atexit` - and `xf_runst`'s child
now leaves with `_exit`, so a terminal child can no longer delete the live cache of its parent (**RA-11**: the
guard is a single pid, and no fork-without-exec child creates a cache today). **Item 7** (`a45edf20`) refuses a copy
or move that would put a directory inside itself, loudly, and every entry point reaches it - panel menu, drag and
drop, command line and the transfer worker all end in `File::copy`/`File::fmove` - matching on `(st_dev, st_ino)`,
the same pairing the H-41 correction adopted; that change also removes an old inode-only false positive across
filesystems. **Item 8** (the five transfer and containment refusals) was confirmed loud and leak-free, with
**RA-12** recording that `3d5f8f82`'s "unconfirmed" heuristic treats any GIO output as an unanswered overwrite
prompt, which is conservative but can report an already completed copy as failed. **Item 9** (`b63a02f2`, M-057)
was confirmed mechanical, with no `TreeItem` left that is not an `FXTreeItem` and `DirItem` carrying both
`FXDECLARE` and `FXIMPLEMENT`, which is the type information the removed phantom class lacked. Stage 1 produced
twelve findings in total: **RA-01** and **RA-06** fixed with regression tests, and RA-02 to RA-05 and RA-07 to
RA-12 recorded.

**The local test build.** `configure.ac` carries `AC_INIT([swordfish],[0.0.5-rc1-fix1])`, so `swordfish --version`
prints `swordfish version 0.0.5-rc1-fix1` (commit `aa240627`, regenerated with autoconf 2.71 / automake 1.16.5).
The release configuration built with **0 warnings**, and `portable/build-portable.sh` produced
**`build/Swordfish-Portable-0.0.5-rc1-fix1.20261231-2009-amd64.tar.gz`** inside Debian GNU/Linux 10 (buster, glibc
2.28), 86,927,682 bytes, SHA-256 `b1c16d71bb261671edced0145a57cb44dd27bd0cb09241b558cc98b56d25f319`, beside a
tester-facing notes file that warns plainly that **backup and restore are unreliable in this build** while H-19,
H-20 and H-21 are open. The debug configuration suite passed 25 of 25; the release configuration suite passed 24 of
25, the single exception being `folder-expansion`'s own 150 ms single-event assertion, which measures 140-148 ms
with this machine idle and 158-275 ms with any concurrent activity (**RA-04**; the budget is unchanged by the
owner's decision, and CI passes it consistently). CI for the label commit: run `53015532622`, with **both jobs
completed and successful** - `regressions (release)` and `regressions (debug)`; CI's release job ran the same
suites, timing assertion included, and passed them.

This is a **local test build, not a tag and not a release**. [RC-MANIFEST.md](docs/audit/RC-MANIFEST.md) records the
evidence level of every source commit in the delta (14 at L3/L4, 47 at L2, 8 at L1), that nothing was deferred or
reverted, and the known-unverified classes.


## 24. The six Highs closed and the second local test build (31 December 2026)

WP-10 Stage B/C (H-38, H-39, H-46), WP-11 (the settings backup and restore rewritten to the owner's four steps: copy, number, prune the oldest of ours, restore over the settings) and T-01 to T-03 (the Thumbnails view's own size setting with the zoom scaling it, thumbnails filling their cells, and the preview pane following the pane) are fixed, verified and pushed. The full suite caught a segfault in the first H-46 fix, which was reworked so the list owns its hidden items, and an obsolete custom-actions-ui thumbnails expectation, which was corrected and now passes. The second local test build `0.0.5-rc1-fix2.20261231-2337` was cut from that state: release build 0 warnings, Debian 10 buster (glibc 2.28) bundle, 86,931,359 bytes, SHA-256 `e9713d9f...`, not a tag and not a release.

## 25. T-04 recorded: the Thumbnail Size choice is missing from the View and context menus (1 January 2027)

While writing the build-2 test procedure I checked the menus the T-01/T-02 notes describe and found that the agreed Thumbnail Size choice (96/128/192/256) is **not** offered in the View menu or in the Thumbnails-view context menu; it is reachable only in **Preferences -> Appearance -> "Icon Sizes" -> "Thumbnails" -> "Thumbnail size:"**. The owner confirmed on 1 January 2027 that the menu entries were intended, so the missing entries are recorded as a defect rather than a documentation error.

Evidence: `git show <rev>:src/XFileExplorer.cpp | grep -c ID_THUMB_SIZE_64` is 0 at every commit (the View-menu cascade was never implemented); `src/FilePanel.cpp` carried a `"Thumbnail Si&ze"` cascade (labels 64/96/128/160) from `3889182a` until `ff33180f` removed it; the handlers (`FileList::ID_THUMB_SIZE_64/96/128/160`, `onCmdThumbnailSize`, `onUpdThumbnailSize`, `thumbnailPresetSize()`) exist but no menu creates the items; and the shipped build-2 binary contains `"Thumbnail size:"` once and `"Thumbnail Si"` zero times.

Impact is usability only. Recorded as **T-04**; the code fix (a Thumbnail Size cascade in the View menu and in the Thumbnails-view context menu, reusing `FileList::ID_THUMB_SIZE_*`) is deferred and is no longer claimed as part of the build-2 label. `TODO.md`, `docs/audit/FIX-LOG.md` and `docs/audit/STATUS.md` carry the record.

## 26. Every portable test build ships a plain-language tester guide (1 January 2027)

The owner asked that every local test build include a detailed testing procedure written for non-technical testers, shipped inside the `.tar.gz`, saying what to try and what to look for. The build already installed a guide as `TEST-PROCEDURES.txt`, but it was a single static file (`docs/testing/PUSHED-FIXES-TEST-PROCEDURES.txt`) of RC1-era text that was never updated per build, so the `0.0.5-rc1-fix2` bundle carried the wrong guide.

`portable/build-portable.sh` and `portable/build-portable-in-container` now install the guide from `docs/testing/TEST-PROCEDURE.txt` (renamed and rewritten in plain language), overridable with `TEST_PROCEDURE=<path in the source tree>`, and the build **fails fast** if the guide is missing or empty. `docs/testing/TEST-PROCEDURE-TEMPLATE.txt` is the authoring starting point, and the rule is recorded in `.clinerules` section 4, `AGENTS.md`, `docs/CODESPACE-HANDOVER.md`, `docs/audit/FIX-PLAN.md` section 7 and `portable/README.md`. The guide is written for people with no coding knowledge and contains no issue codes, commit ids, file paths or audit vocabulary; developer evidence stays in the build notes and the fix log. `docs/testing` was added to `Makefile.am` `EXTRA_DIST` and `Makefile.in` regenerated with `./autogen.sh`.

Verification: `bash -n` clean on both scripts; a missing guide fails fast (exit 1) before Docker runs; a real portable build into `build/swf-testproc-check` produced a tarball whose `TEST-PROCEDURES.txt` is byte-identical to `docs/testing/TEST-PROCEDURE.txt`, and the build logged `Tester guide bundled as TEST-PROCEDURES.txt from docs/testing/TEST-PROCEDURE.txt`. For the already-distributed `0.0.5-rc1-fix2` bundle, which was not re-cut, the plain-language guide was placed beside the tarball as `build/Swordfish-Portable-0.0.5-rc1-fix2.20261231-2337-amd64-TESTING-GUIDE.txt`. Committed as `c80a2251`; *Native regressions* run `97` on that commit is `completed`/`success`, and the earlier T-04 documentation commit `ccfaa4ab` passed run `96` (`completed`/`success`).

## 27. Design-only mode is the SOP for any new or changed function (1 January 2027)

The owner set a standing rule: any request to add a new function or to change an existing one (UI or behaviour) starts **design-only mode**, with no code, edits, builds, commits or other action until the owner has approved every design parameter. In that mode the agent reads, searches and asks, but does not write and does not design on its own initiative. It must ask exhaustive, structured questions covering the reason for the change, the desired outcome, the approach, the exact user workflow (including error, cancel and interruption behaviour), the design of any new or modified UI (window or dialog title, modality, size, element placement, exact labels and button names and their order, default and cancel actions, keyboard access, enable/disable and validation states, messages, narrow-width and theme appearance), settings/data/compatibility, non-goals and acceptance; it presents options and tradeoffs, and may be asked for text mock-ups, screenshots or flow diagrams. Design-only mode holds even when Act mode is selected and ends only on the owner's explicit approval; implementation then follows the per-fix SOP.

Recorded in `.clinerules` §0.2, `AGENTS.md`, `docs/CODESPACE-HANDOVER.md` (session start) and `docs/audit/FIX-PLAN.md` §8, with the reusable question set in `docs/design/DESIGN-QUESTIONNAIRE-TEMPLATE.md`. The purpose, in the owner's words, is to keep the agent from jumping the gun and designing on its own. Committed as `32ab3fd1`; *Native regressions* run `98` on that commit is `completed`/`success`.

## 28. Build-2 test feedback recorded: T-03 not effective, T-05 Copy Path, T-06 startup (1 January 2027)

The owner's test report for `0.0.5-rc1-fix2.20261231-2337` (`build/feedback on 0.0.5-rc1-fix 2.txt`) raised four items: the missing Thumbnail Size menus (already recorded as T-04), the left-pane preview not filling or resizing (T-03 reported not working), the file-pane "Copy Path" not copying (new, T-05), and very slow, erratic, progressively worse startup up to 47+ s (new, T-06).

Root causes identified while recording: the preview is pinned to ~150-190 px because `SidebarFrame::layout` caps the overlay at 190 px (`src/Places.cpp:806`), which defeats the T-03 change; and the startup cost is dominated by `custom-actions-built` (`CustomActionsUI` constructor, `src/XFileExplorer.cpp:2413`) and `tabs-restored` (`TabButtons::restoreTabs`, `src/TabButtons.cpp:1664`), with the owner's `startup.log` recording a worst run of `tabs-restored +40,727 ms` and `ready-for-input 47,644 ms`. The Copy Path cause is not confirmed and needs a live reproduction; candidate hypotheses are recorded in the fix log.

All four are recorded in `TODO.md`, `docs/audit/FIX-LOG.md` and `docs/audit/STATUS.md`. **No fix has been started** - the owner will set the order. Committed as `ce9beda0`; *Native regressions* run `99` on that commit is `completed`/`success` in both jobs.

## 29. T-05 fixed: the clipboard operation type survives a second copy (1 January 2027)

The owner's build-2 feedback reported that Copy Path worked only once per session: the first copy served the path and every later copy served nothing until the application restarted. The report was corrected to note that the defect is present in **both** fix versions, so it is not a regression.

Root cause: `clipboard_type` is a single global and every clipboard handler set it **before** `acquireClipboard()`. FOX's `FXWindow::acquireClipboard()` first calls `onClipboardLost()` on the window that currently owns the clipboard - the same panel on a second operation - and `FilePanel::onClipboardLost`/`DirPanel::onClipboardLost` reset `clipboard_type = NO_CLIPBOARD` (the M-025 fix), so the type set moments earlier was wiped and `onClipboardRequest` stopped serving the data. The first copy worked because there was no previous owner. This also affected Copy/Cut: a second Cut was served as a Copy.

Fix: set `clipboard_type` after `acquireClipboard()` succeeds in all six sites - `FilePanel::onCmdCopyName`, `FilePanel::onCmdCopyCut`, `FilePanel::onCmdMediaCopyAddress`, `DirPanel::onCmdCopyName`, `DirPanel::onCmdCopyCut` and `RenameDialog::onCmdCopyName`. The Copy/Cut handlers compute the operation kind before the call, so the M-049 additive rule and the `copy\n`/`cut\n` header are unchanged. `TextLabel::onCmdCopySel` was already correct.

Evidence: reproduced with the fix2 bundle under Xvfb using a copy of the owner's profile (the first Copy Path served the path; the second offered `UTF8_STRING` but returned no data); after the fix both serve the path. The search-window suite aborts on the pre-fix tree at its new assertion `search-window-regression.cpp:5676` (`Assertion 'clipboard == folder && clipboard_type == COPYNAME_CLIPBOARD' failed`, `Aborted`) and passes with the fix. The release build is 0 warnings, and the release full suite passed 24 of 25 (only the known RA-04 `folder-expansion` timing check). The debug full suite passed 23 of 25 - the same RA-04 check plus a load-sensitive `search-window` transfer assertion (`search-window-regression.cpp:5754`) that passes on a re-run alone. Committed as `fb712115`; *Native regressions* run `100` on that commit is `completed`/`success` in both jobs.

## 30. The T-05 regression traced, and three new verification rules (1 January 2027)

The owner asked when and what broke Copy Path, since it worked in the last stable 0.0.4. The answer is commit `add07b8f` (28 December 2026, "WP-06: Stage 2 Clipboard & Selection Encoding"), the fix for M-025: it added `clipboard_type = NO_CLIPBOARD;` to both `FilePanel::onClipboardLost` and `DirPanel::onClipboardLost` on the premise stated in its own comment that "an external owner now holds the clipboard". FOX's `FXWindow::acquireClipboard()` also calls `onClipboardLost()` on a window that is re-acquiring the clipboard itself, so the second Copy Path (or Copy/Cut) wiped the type the handler had just set and `onClipboardRequest` served nothing. `add07b8f` is not an ancestor of `swordfish-0.0.4` or `swordfish-0.0.5-rc1`, so both are clean; the regression shipped in the `-fix1` and `-fix2` test builds.

Three process gaps let it through: the fix's premise was never verified; the fix had no fail-before test of its own (the checkpoint's *Tests* paragraph names H-30, M-046, M-021 and M-059, and no test exercises `onClipboardLost`); and no test performed a clipboard action twice in one session, which is the only way this defect shows. Three rules close the gap and are now in `.clinerules` section 2, `AGENTS.md` and `FIX-PLAN.md` section 2: **R11** (fail-before applies to the fix, not only the defect), **R12** (repeat-state - a test for state that survives an operation must perform it at least twice in one session and once after a restart), and **R13** (pin the framework contract - a fix that relies on a callback must pin when it fires, and must not depend on it firing only in the assumed case). The full analysis is in `docs/audit/FIX-LOG.md` under T-05. Committed as `779af5cc`; *Native regressions* run `102` on that commit is `completed`/`success` in both jobs.

## 31. The preview pane fills its area again (T-03) (1 January 2027)

The owner reported in his build-2 test that the left-pane preview still did not fill the area and did not resize with the pane width. The cause was `SidebarFrame::layout`, which sized the preview overlay with `FXMIN(190, FXMAX(60, height / 2))` (`src/Places.cpp:806`); the image label lives inside that overlay and `DirPanel::showImagePreview` derives its size limit from the label, so the 512 px ceiling could never be reached and the preview stayed near 150 px. The overlay is now `FXMIN(552, FXMAX(60, height - 120))`: 552 px hosts the 512 px image plus the header row and padding, and the tree keeps at least 120 px. A narrow pane still bounds the preview by its width, and widening the pane grows the preview up to the ceiling.

Following the new R11/R12 rules, the fix carries its own fail-before test: `checkPreviewOverlayHeight` in `tests/lifetime-regression.cpp` lays the sidebar out at 900 px, asserts the overlay can host the ceiling, then shrinks it to 300 px and grows it back. With the fix reverted the overlay is 190 px and the assertion aborts at `lifetime-regression.cpp:758`; with the fix it is 552 px. Debug and release full suites are 24/25 with 0 build warnings, the single failure in each being the known RA-04 `folder-expansion` 150 ms timing flake, which passes on a re-run alone (146 ms). Committed as `474b582d` (fix) and `25651b7e` (docs); *Native regressions* run `104` on `25651b7e` is `completed`/`success` in both jobs. T-03 is a UI change, so the owner's visual confirmation on the next build is still required.

## 32. The bounded-wait safeguard is made mechanical: `tests/ci-wait.sh` (1 January 2027)

The owner asked why the standing bounded-wait safeguard (section 6 of `.clinerules`, added on 29 December 2026 after an hour-long container poll loop - section 3.285) did not stop the CI polling loop of the T-03 session. The session's own evidence answered it: seven CI checks were made for the T-03 target and **no `/tmp/poll-t03*.count` file was ever created**, so the cap of ten had nothing to count and could never fire; two pairs of checks repeated the same commit with the same result; six of the seven were retries after the terminal reported "command completion could not be observed", not polls for a changed target; the final check was unnecessary (a Markdown-only commit whose source a green run already covered) and was abandoned without being reported; and the rule's four copies (`.clinerules`, `AGENTS.md`, `.github/copilot-instructions.md` and the handover) had already drifted in wording. In short the safeguard was **advisory text, not a mechanism**: it could work only if the agent remembered to count, which is exactly what failed in December.

Four changes close the gap. (1) `tests/ci-wait.sh` owns the counter: it creates `/tmp/poll-<target>.count` before the first check of a target and increments it **before** the API call, so a check that dies half way still counts, and it refuses to run past the cap (exit `3`) with the counter and log paths in the report. (2) A retry after an unobservable result is re-issued **once**, does not consume a second count, and a second failure is reported as a tool failure (exit `77`) instead of being re-issued again. (3) Two identical results end the target, and a documentation-only commit already covered by a green run needs no check at all - that is recorded in the fix log instead. (4) The normative text lives once in `.clinerules` section 6; `AGENTS.md`, `.github/copilot-instructions.md` and `docs/CODESPACE-HANDOVER.md` now point at it. One invocation is one bounded check, and the documented pattern is a detached run plus one bounded wait for its `EXIT:` line, so agent-side repetition becomes structurally impossible rather than merely forbidden.

Evidence: the counter file was absent before the script's first run and held `1` after it; invoked twice in one session for the same commit the counter went `1` then `2` and both runs reported *Native regressions* run `104` with both jobs `completed`/`success`; with `CI_WAIT_MAX_CHECKS=1` the second invocation exited `3` and wrote no new API log; an unknown commit exited `4` after one bounded check; and a dead API endpoint (`CI_WAIT_API_BASE=http://127.0.0.1:9`) retried once, exited `77` and left the counter at exactly `1`. The script is documented in `tests/README.md`, listed in `Makefile.am` `EXTRA_DIST`, and is deliberately not part of `run-all.sh` because it needs the network. This section records a defect in the project's own working rules - the same class as section 3.285 - and is the first of those safeguards enforced by code rather than by habit.
