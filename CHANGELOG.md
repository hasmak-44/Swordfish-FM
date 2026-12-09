# Swordfish FM portable changelog

## swordfish-0.0.5-rc1 — 9 December 2026

Release candidate 1 for 0.0.5. Portable ZIP, tar.gz and portable `.deb`
packages are provided for amd64, i386, armhf and arm64. Back up
`portable-data` before transferring settings. Release archives do not include
test profiles.

- Restored ordinary mouse-wheel scrolling in both file panels. The Ctrl+wheel
  zoom handler now forwards non-zoom wheel events to the existing scrolling
  handler instead of swallowing them.
- Added 16, 24 and 32 px icon sizes to the General, Tools and Panel toolbar
  grip context menus. The setting is shared across the three toolbars, and
  the Custom Toolbar keeps its own size.
- Fixed gaps between the main toolbar groups after reducing icon size.
  Changing size now resets stale dock positions so the groups pack together.
- File-pane zoom now uses smaller steps with Ctrl+wheel, menus and toolbar
  buttons, without changing the zoom limits or saved sizes.
- Added independent Ctrl+wheel zoom for Tree and Places and the built-in
  General, Tools and Panel toolbars. View → Zoom groups the controls by area;
  the Panel toolbar's existing zoom buttons still affect both file panes.

## swordfish-0.0.4 — 8 December 2026

Stable release. Portable ZIP, tar.gz and portable `.deb` packages are provided
for amd64, i386, armhf and arm64. Back up `portable-data` before transferring
settings. Release archives do not include test profiles.

- Replaced the old search window with an index-free, progressive filename
  search. It includes filters, excluded folders, saved searches and file actions
  on results. Searching file contents and result thumbnails are not included.
- File panel status bars now keep the theme's solid status colour when a
  background image is shown, so item counts and free space stay readable over
  light or busy images.
- Added a startup timing log, `startup.log` in the log folder, written at
  Normal logging or higher. Each launch records the time taken by the portable
  launcher, settings, icons, window construction, folders, restored tabs, theme
  and the first idle point, plus the first Ctrl+F search window.
- Restored GVFS tabs defer synchronous path-availability checks during startup
  restoration, avoiding repeated remote probes before the window is shown.
  Device Mount/Unmount actions retain an explicitly selected target when focus
  moves to a file pane. Inline rename fields now offer Cut, Copy, Paste, Cancel
  and Rename on right-click, and Ctrl+wheel again adjusts file-pane zoom.
- Added independent 16/24/32 px choices for Main Toolbars, File Panels, and
  Tree/Places in Preferences, plus size choices in file and Tree/Places context
  menus. File zoom remains relative to its selected baseline; Custom Toolbar
  sizing remains separate. New profiles use a 24 px baseline while legacy
  profiles preserve their prior visual size. Toolbar and Tree/Places icons fit
  the selected maximum dimension while retaining their source proportions.
- Appearance fixes: toolbar, layout and device icons are re-blended when the
  theme changes, so they no longer keep the previous theme's background; column
  sort arrows use the header text colour; tree lines stay visible on
  low-contrast themes; disabled single-colour icons such as Mount/Unmount are
  dimmed more clearly; the icon-theme source filter shows All, Built in, System
  and User.
- Added Undo and Redo buttons to the General Toolbar, left of Copy, and
  View > Equal Size Panels with a Panel Toolbar button. It is available when
  two file panels are shown and keeps the folder panel's width.
- Added Debian source packaging (`debian/`) so MX Linux can build Swordfish FM
  from source as one `swordfish-fm` package. This is a normal
  system install updated by apt; the portable build is unchanged. The source
  tarball now contains every file needed to build, keeps icon-theme links as
  links, and builds with LibRaw 0.20. Added man pages for the helper programs.
- Added session-only Undo/Redo for file renames and moves, including grouped
  bulk renames. Undo/Redo checks item identity and refuses occupied destinations;
  operations that overwrite an item cannot be undone. Trash operations,
  copies and permanent deletion are excluded. Ctrl-Z and Ctrl-Y are Undo and
  Redo; Deselect All and Synchronize Panels now default to Ctrl-Shift-A and
  Ctrl-Shift-Y. Existing custom shortcuts are preserved.
- Added settings backup and restore under Preferences > General > Backup,
  including optional startup backup and configurable retention (default five).
  Backups cover `config/swordfish`, not the complete portable profile.
- Added Never (default), Local Only and Always intermediate-file choices for
  copy/move. Cancel removes the unfinished direct or staged file; Local Only
  checks the destination, including copies from a phone. Always also stages
  MTP transfers. Cleanup failures and externally replaced outputs are reported.
  Never cannot restore an existing destination's overwritten contents.
  Destination symlinks are staged where supported. Successful, cancelled and skipped transfers
  without errors or warnings close their progress window after 750 ms.
- Improved remote-transfer progress and responsiveness, and made SMB
  credentials available when automatic login stalls. Real SMB testing,
  including 32-bit login and Pause/Cancel, remains outstanding.
- Fixed a Trash crash caused by a saved Date sort, enlarged Move to Trash
  progress, and avoided probing remote/FUSE Trash mounts.
- The Trash Size column now follows the Folder Sizes preference, calculating
  per-folder sizes and item counts in the background.
- Archives open as read-only folders inside Swordfish, using a bundled
  libarchive instead of `archivemount`. Nothing is mounted, so other programs
  never see or change archive contents. ZIP, 7z, RAR/RAR5, tar variants (gz,
  bz2, xz, zst, lz4, ...), ISO, cpio, cab, `.deb` and `.rpm` are supported,
  including nested archives such as the `data.tar.xz` inside a `.deb`.
  Archives sort with folders. Their Size shows the file size until opened,
  then the uncompressed size. Folders inside an opened archive show their
  total size. Items can be copied or dragged out, never moved, linked, renamed
  or deleted inside; commands that need real files (Edit, Run, Scripts, Custom
  Actions, Extract Here) are dimmed. Name conflicts when copying out ask
  Replace, Rename, Skip or Merge like any other copy. There are no archive
  size or item limits; the target must have room for the unpacked size plus
  10% while keeping 512 MiB free. Unsafe names (`..`) are skipped and
  encrypted items are reported. An archive that can't be read reports an
  error and returns to its folder. Opening a file from an archive uses a
  read-only temporary copy. Add to Archive shows a progress window that
  closes itself on success and removes an unfinished new archive on Cancel;
  overwriting an existing archive now replaces it (zip, 7z and rar used to add
  to it), and the old archive is kept if creation fails. Properties shows the
  unpacked size of an opened archive. Preferences > File Operations > Archives
  turns archive folders off, chooses which formats open as folders and explains
  how they work. Existing
  archivemount folders are reported at startup and can be closed with Close
  Archive Mount; they are never unmounted automatically.
- Program launch error logs are no longer left in `/tmp`, and `&` in error
  messages (such as `>&2`) is shown instead of being dropped.
- Disabled menu items in drag-and-drop and other stand-alone popup menus now
  use the same readable dimmed colour as context menus, and disabled cascade
  entries (Move to, Link) are no longer drawn with blurred embossed text.
- Column width defaults apply only to new tabs in the selected pane; existing
  tabs retain their sizing choices. Fixed legacy Name-width resizing.
- Unmodified drag/drop moves within one filesystem and copies between
  filesystems; Ctrl, Shift and Ctrl+Shift keep their Copy, Move and Link choices.
  This also applies to drops directly onto tab labels, including inactive tabs.
  Confirmation and progress titles follow the chosen operation.
- Archive extraction from the context menu, search results and right-drag
  Extract Here now shows a progress window with Cancel, closes it 750 ms after
  success and refreshes panes or tabs showing the destination. Context-menu
  Extract Here also recognises upper-case extensions such as `.ZIP`.
- Fixed permanent-delete reselection when a refreshed remote list temporarily
  contains only its parent row. Real SMB deletion retesting remains required.
- Trash has its own column widths. Preferences > File List > Column widths
  offers Trash beside the left and right panels, listing only Trash's columns
  (Name, Size, Type, Original Location, Trashed On); resizing Trash columns no
  longer changes folder widths and vice versa.
- The Size column is left-aligned.
- Show Custom Toolbar moved from the Tools menu to View > Custom Toolbar.
- Menu check boxes and radio buttons stay visible after switching to a dark
  theme without restarting.
- Fixed "BadWindow" X error messages when another program requested the
  clipboard and closed before Swordfish answered.
- Retired the Xfe image viewer (`swfi`), archive browser (`swfa`) and package
  viewer (`swfp`). Images, archives and `.deb`/`.rpm` packages open in the
  desktop's own applications; the Swordfish Write editor (`swfw`) remains.
  View and Edit on a package no longer fail with "Program xfp not found".
  Saved settings that named a retired helper switch to the desktop default,
  and the Image tab is gone from the Key Bindings dialog.
- Icon themes are Freedesktop themes only. The bundled set is GNOME Colors
  (GNOME-Human, Brave, Dust, Wine, Wise) and elementary Xfce, trimmed to PNG
  icons at 16–48 px; a hidden `gnome` base fills GNOME Colors gaps. Installed
  system themes and your own Freedesktop folders (in `portable-data/icons` or
  `~/.config/swordfish/icons`) are read in place. The 17 converted themes, the
  Xfe GNOME/KDE/Xfce themes and the system-theme conversion are gone. A saved
  choice of a retired theme switches silently at startup to its GNOME Colors or
  installed system equivalent, otherwise to GNOME-Human; old-layout icon
  folders you added are no longer used.
- Icon theme aliases are installed as links instead of full copies, cutting
  the installed icon folder from about 137 MB to 48 MB.
- Disabled toolbar, menu and tab icons are now drawn as a grey copy of the
  icon instead of FOX's dark-pixel etching, so they stay visible on light and
  dark colour schemes; bright icons such as elementary Xfce's arrows no longer
  disappear when disabled.
- Theme icons with soft, semi-transparent edges now blend into the background
  instead of showing black outlines or boxes (for example `..` and text files
  in the file list with elementary Xfce).
- Default file associations no longer name specific programs; Open, View and
  Edit use the desktop's default application through `swordfish-open`. A stray
  quote in the `.mat` entry and duplicate JavaScript, Ruby, JSON, YAML and
  OpenType entries were removed.
- The Key Bindings tab "Xfw Key Bindings" is now "Swordfish Write Key
  Bindings", and the `swordfish` and `swfw` man pages describe Swordfish
  instead of Xfe (`man swfw` now finds its page).
- Fixed file choosers closing Swordfish on Cancel, OK, Enter or window close
  with column settings saved by older versions. Saved column order and
  visibility are migrated, and closing a chooser no longer reads widths
  from absent columns.
- Invalid file-list header lookups now log an error and return safely instead
  of terminating the entire application.
- Application logs rotate at 2 MiB and keep one previous file. Trash discovery
  no longer logs expected permission denials on inaccessible mounts.
- Move to Trash on network shares and removable drives offers Cancel or
  Permanently Delete. Dragging between different GVFS shares defaults to Copy.
- Main Toolbar size changes now relayout the dock immediately, keeping buttons
  adjacent when shrinking after an increase. Appearance > Icon Sizes offers
  independent 16/24/32 px choices for Main Toolbars, File Panels, and
  Tree/Places; a new profile defaults to 24 px. Details and Icons views share
  the File Panels baseline and zoom, and non-square icons preserve their
  proportions within the selected footprint.
- Portable-data directories are owner-only (`0700`) in newly built bundles.
  AppRun also tightens existing managed directories without changing their
  contents or chmodding through symlinked paths.
- The portable `.deb` remains an installer for a user-owned copy, not an
  independent in-app updater. Apt upgrades the package by replacing the copied
  app files; removing the package deletes that copy and `portable-data`. Back
  up the data folder before removing the package.

## swordfish-0.0.4-beta2 — 24 November 2026

Second beta for testing. Portable ZIP, tar.gz and portable `.deb` packages
are supplied for amd64, i386, armhf and arm64. Back up `portable-data` before
trying the beta; at that time 0.0.3 was the latest stable release.

### Changes since 0.0.4 beta 1
- Windows fit small screens such as 1024x600 netbooks, and the main toolbar
  stays on one row, with a `>>` menu for buttons that do not fit.
- Local copies and moves check free space first and write to a temporary
  `.part` file, replacing the destination only when the copy is complete.
  Cancelling or an ordinary error removes the partial file.
- Several windows, including a root window, no longer conflict when saving
  settings; portable settings stay in step between windows.
- The Scripts menu runs scripts again, using the active pane's selection, and
  Tools → Scripts is available from the file context menu.
- Custom Action appearance conditions are corrected, and the custom toolbar
  gains a `>>` overflow menu while keeping its Settings button visible.
- Applications launched from Swordfish use the computer's normal settings and
  caches instead of the portable profile.
- Fixed-colour dialogs open at a usable size with their buttons visible.

### Known limitations
- A crash or power loss during a copy can leave a `.part` file behind;
  the previous destination file is kept.
- Physical USB removal, real phone transfers and external drag-and-drop
  interoperability still need further testing.
- Removing the portable `.deb` also removes the installed portable folder and
  its settings. Back up `portable-data` before uninstalling.

## swordfish-0.0.4-beta1 — 21 November 2026

Beta release for testing. Portable ZIP, tar.gz and portable `.deb` packages
are supplied for amd64, i386, armhf and arm64. Back up `portable-data` before
trying the beta; at that time 0.0.3 was the latest stable release.

### Changes since 0.0.3
- Copy and move operations have independent progress windows and continue
  after the main window closes. Destination panes refresh as items arrive.
  Overlapping transfers wait to avoid conflicting operations.
- The file context menu and Sort submenu are reorganized.
- Places labels wrap on narrow sidebars, and removed devices refresh.
- File-list columns can be fitted automatically or sized manually, with
  tab and bookmark settings retained.
- The Custom Actions tree is more compact and supports collapsing folders.
- Fixed-palette dialog outlines and scrollbars are easier to see.

### Known limitations
- Cancelling a copy or move may leave a partially copied file at the
  destination. Check and remove it manually if necessary. Completed items
  are not rolled back; a cross-device move keeps the source of a file whose
  copy did not finish.
- Physical USB removal, real phone transfers and external drag-and-drop
  interoperability still need further testing.
- Removing the portable `.deb` also removes the installed portable folder and
  its settings. Back up `portable-data` before uninstalling.

## swordfish-0.0.3 — 20 November 2026

Stable release. It replaces 0.0.2 as the recommended version and includes
everything from 0.0.3 beta 1 and beta 2. Extract into a new folder and launch
`AppRun`; back up existing `portable-data` before transferring settings.
Release archives contain no settings profile or test data.

### Added
- USB phones: Android (MTP) and iPhone/iPad (AFC) devices are listed under
  Devices and mounted through the desktop's GVFS service. A phone keeps one
  row while plugged in, dimmed when unmounted. Mounting waits until the phone
  is unlocked and access is allowed, then opens it automatically.
- Media server discovery also finds UPnP AV servers that announce themselves
  only with NOTIFY messages, on non-default ports or by specific device type,
  Jellyfin and Emby servers (including older versions) through their own
  discovery, and media servers found before.
- Right-button drag and drop: dropping opens Copy Here, Move Here, Link Here,
  Extract Here (one archive) and Create Archive Here.
- Optional MD5 verification of copied and moved files (Preferences > File
  operations > Copy and move). Off by default because it is slower; a damaged
  copy is reported and removed and the source is kept.
- Tab groups also save and restore the panel layout, orientation and splitter
  positions.
- Fourteen built-in colour themes, including red-green-accessible dark and
  light palettes; first-run settings use Ocean Depth.
- Separate Theme Editor under Preferences > Appearance > Theme, with a safe
  snapshot of the current view, supported element properties, live preview,
  undo/redo, comparison, scoped resets and privacy masking. Apply changes only
  the mockup; Save persists and activates all cumulative edits.
- Native colour tools include editable colour formats, alpha, named shared
  and theme palettes, image palette extraction, tints/shades, contrast checks
  and a magnified X11 eyedropper. File-list backgrounds have visual texture,
  pattern and positioned gradient-stop/midpoint editors.
- Experimental: themes can give the file list a gradient, procedural pattern
  or seamless texture background through an optional
  `list_background_effect` line in a `.swordfish-theme` file, for example
  `fill=gradient colors=#F8F2E7,#E9DDC8 texture=linen strength=45`.
  A collection of texture tiles is installed; your own PNG tiles are stored
  in `$XDG_DATA_HOME/swordfish/textures/` (or `portable-data/textures/` in a
  portable run). Text and selection stay solid colours.
- Import theme… can import several theme files at once. A theme's own
  `textures/` folder takes precedence over same-named shared or bundled
  textures; legacy textures in `~/.config/swordfish/textures/` remain readable.
- The texture gallery scans category subfolders and can filter and import
  textures by category, retaining those paths when themes are shared.
- Pattern PNGs can be imported and organized into categories in a separate
  library. They keep their own colours by default, or their lightness can
  blend the two chosen pattern colours; existing built-in shapes continue to
  work. Pattern and texture gallery thumbnails show each PNG in its true
  colours.
- A PNG or JPEG background image can be fitted, cropped to fill or tiled
  across the whole main window, the file panels, or all panels, as if the
  selected area were transparent over a desktop picture, with adjustable
  opacity. One image spans the selected panels; older themes with per-area
  images still use their first image for the whole window. The editor previews
  images without changing the live window until Save. The image can cover the
  whole window, only the file panels, or all panels including the sidebar.
- 21 additional categorized textures and 21 pattern images are bundled from
  CC0 Poly Haven assets, with source and author credits included.
- Custom themes are saved in per-theme folders under
  `$XDG_DATA_HOME/swordfish/themes/colors/` (or
  `portable-data/themes/colors/` in a portable run), with a theme file and
  copies of referenced textures, patterns and background images. Export creates the same
  self-contained folder layout for sharing.
- The bundled manual has a Theme Editor guide, accessible from the editor,
  background, colour, font, percentage and naming tools.
- `texture_colors=original` in `list_background_effect` shows a colour
  texture in its own colours instead of tinting it with the theme colour.

### Changed
- Panel layout shortcuts are now Alt+Shift+1–4 and Go to Trash is
  Alt+Shift+T, because Ctrl+F1–F4 and Ctrl+F8 switch workspaces on Xfce/MX.
  Profiles still using the old defaults are updated at startup.
- Dialog windows can be resized and scroll instead of being cut off; wheel
  scrolling moves by lines and continues to the enclosing page at the end of
  a list. Dialog scrollbar thumbs are visible, and tab frames have rounded
  upper corners.
- "Warn if running as root" can now be set by normal users; it still only
  applies when Swordfish runs as root.
- Theme Editor image, texture and pattern galleries open large folders
  immediately and fill in thumbnails as they load. The Theme Editor's file
  chooser keeps OK and Cancel visible without scrolling.
- Theme Editor media-folder imports show scanning activity, file progress and
  Cancel. Cancelling removes imported media and new folders, restoring any
  existing files replaced during a merge. A scrollable completion report
  lists successful imports, skipped files and errors, including clean imports.
- The custom-action icon chooser shows every matching icon on one scrollable
  page instead of 40-icon pages with Previous/Next. Icons decode lazily as
  they scroll into view; the filter field has a search icon.
- USB phone mounts wait for the phone to be unlocked and access allowed, with
  automatic opening when the GVFS folder becomes available. Cancel stops
  retries and attempts to undo a late successful mount; a warning is shown if
  the host backend cannot confirm cancellation.
- Portable custom-action image icons are copied into
  `portable-data/icons/custom-actions/` with movable references; accessible
  older image paths migrate on startup, including matching files in copied
  profiles. Missing or ambiguous images are reported.
- Pattern, texture and background-image choosers use a thumbnail grid like
  the file list: bordered tiles, category folders first, `..`/Up/Backspace
  navigation, and more columns when the editor is resized or maximized.
- Unused saved themes retain only list details in memory; their full settings
  are loaded when needed.
- The Network sidebar groups discovered devices under headings: Media
  servers, File servers (FTP/SFTP), Printers and Routers / access points.
- Preferences uses scrolling icon categories on the left and tabbed settings
  on the right, with a category filter, remembered navigation and
  OK/Cancel/Apply buttons. Existing settings are retained.
- Dialogs and child windows use fixed readable colours: background #29353B,
  fields #1E242D, borders/active tabs/selection #0F56D9 and text #FFFFFF.
  The main window and Theme Editor mockup remain themed.
- Copy/move conflicts show incoming and existing item names, locations, types,
  sizes and modification dates, with explicit Replace (or folder Merge),
  Rename, Skip and Cancel choices. Rename keeps both using numbered names
  such as `report (1).txt`. An "Apply to all similar conflicts" checkbox
  lasts for the current operation only; merging folders does not authorize
  replacing conflicting files inside. Skipped files remain at the source
  when moving merged folders, including between drives.
- To protect your data, ZIP archives are always opened read-only as folders.
  Saving changes back could rewrite a ZIP in another format that other
  programs can't open. A notice explains this and that files can still be
  browsed and copied or dragged out. Tar archives (.tar, .tar.gz, ...) can
  still be edited; other formats archivemount can't write stay read-only.
- Dragging a tab or movable column heading works like Firefox tabs: the
  tab or heading follows the pointer and its neighbours slide aside to show
  where it will land. Drag a tab out of the strip to drop it on Bookmarks or
  the other panel's tabs.
- The address bar pencil button switches only its own pane. Preferences sets
  the default mode; changing it resets both panes to the new default.
- The custom toolbar can show icons and titles, icons only, or titles only
  (Preferences → Appearance → Icon Sizes → Custom Tool Bar). Right-click the custom toolbar
  to change its display or icon size immediately. Built-in toolbars are
  unchanged.
- Network: after you have searched once, Swordfish searches again by itself
  when the network connection changes (Wi-Fi joined or switched, cable
  plugged in). Earlier results stay listed, greyed, until the new search
  finds them again. Hover the status line to see which networks were
  searched; interfaces without a link (such as an idle Docker bridge) are
  skipped.

### Fixed
- USB phones: the phone no longer appears ready before access is allowed, and
  mounting recovers when the phone's connection restarts after you allow
  access. Cancel no longer reports an error when that connection is already
  gone, and the following error message is no longer drawn blank. The waiting
  dialog has clear steps and keeps Cancel visible at every status.
  smears or streaks the image. The visible area is repainted while scrolling,
  so a manual refresh is no longer needed.
- Custom Actions no longer copy scripts into action folders or rewrite
  commands on save or startup. Scripts run from their own location, so relative
  paths keep working, and hand-edited `action.ini` commands persist after
  restart.
- Removing an action or group in the Custom Actions editor now deletes its
  folder, including any files in it, on save, so it no longer reappears after
  reload. A folder still used by a duplicated action is kept. Moving an action
  into, out of or between groups no longer leaves its old folder behind as a
  duplicate action.
- Fixed-colour dialog tabs now clear the previous highlight when another tab
  is selected.
- Removed the always-visible "Phone not listed? Check USB setup" hint from
  Devices; USB discovery errors still appear when reported.
- Portable windows now detect outside changes to their settings, including
  saves by another window, and block stale writes instead of overwriting copied
  settings. A warning offers restart, quit without saving, or continued use
  without settings saves. Interrupted save backups are reported on startup.
- Saving a theme removes unused PNG, JPEG, texture and pattern copies from
  that theme's own graphic folders while preserving graphics still referenced
  by the theme and its presets.
- Exporting a theme now lets you name the export folder, choose its parent,
  create a new destination folder, and retry with another name or location
  when the target already exists.
- Reset this element now removes its overrides and returns it to inherited
  defaults, including removing a saved background image.
- Importing a graphic with a name already in use now shows the incoming and
  existing images side by side, with Replace, Replace all, Skip, Skip all,
  Rename and Cancel choices.
- Pattern, texture and background-image file choosers now show image thumbnails
  for preview before import.
- Pattern, texture and background-image galleries can now import a folder
  recursively, preserving its subcategory structure and safely handling category
  conflicts.
- Pattern, texture and background-image galleries can now import multiple files
  at once, keeping their original filenames and reporting individual failures.
- Clicking anywhere inside the No texture or No image tile now removes the
  graphic; the pattern gallery also has a No pattern choice.
- A first run no longer shows black text on black: the default colours in
  the installed configuration were written in a form the toolkit could not
  read.
- The background image chooser no longer hides its Add image and Save in
  category controls when the dialog is short.
- Saving the custom theme library no longer removes unrecognized or duplicate
  theme files from folders that were not loaded into Preferences.
- Closing a writable archive folder (tar) now waits until the changes are
  saved, then checks the saved archive. If it is missing, empty, in another
  format or unreadable, the original archive is restored. The `.orig` backup
  is kept after a successful save.
- Tabs showing the combined Trash now say "Trash" instead of "files".
- Move to Trash on a USB stick or another drive now uses that drive's own
  Trash folder (`.Trash-UID`, as Caja and Thunar do), so it is instant
  instead of copying everything to Home. These items appear in the Trash
  view and restore normally. Read-only or unsuitable drives still use Home
  Trash.
- Faster file operations: copying many small files and moving between drives
  are about three times faster, and deleting a folder inside Trash is about
  seven times faster. The progress dialog now refreshes a few times a second
  instead of after every file, and Move to Trash no longer measures a
  folder's size before a same-drive move.
- Open as Folder failed with "permission denied" for ISO images without Unix
  ownership data (common for Windows media): archivemount showed every entry
  as root-only. Archives are now mounted as owned by the current user.
- Column heading right-click checkmarks and toggles were wrong when a normal
  pane showed exactly five columns (it was mistaken for the Trash layout).
- Portable ZIP packaging materializes symbolic links for compatibility with
  newer 7-Zip, which rejects relative theme-icon links containing `../`.
  Icon installation now supplies the default-theme targets before creating
  fallback links, fixing broken Swordfish application-icon aliases.

## swordfish-0.0.3-beta2 — 10 November 2026

Published as **0.0.3 beta 2**, the latest release, after the user accepted
baseline test 7. This is beta software, not a declaration of final 0.0.3
stability. The stable 0.0.2 release remains available unchanged.

### Changed
- Custom Action Properties now has a single **Command** field (program plus
  arguments, as typed in a terminal). The separate Program/Parameters fields,
  the Advanced full-shell-command switch and the command preview were removed.
  Actions saved with Program/Parameters open as one equivalent command and stay
  unchanged unless edited.
- **Show on custom toolbar** for actions moved to the Appearance Conditions tab.
- Connected, unmounted USB drives and internal partitions, and remembered
  disconnected network shares, are dimmed with muted theme-aware text. The
  **(unmounted)** label is shown only if the theme cannot dim them legibly.
  They remain clickable for mounting or reconnection; normal text is retained
  if muting would make it harder to read.
- Mount, Unmount and Eject now use solid play, pause and eject symbols inside a
  square frame, with pixel-sharp edges,
  black on light backgrounds and white on dark ones, in device rows, device
  menus and the Tools menu/toolbar. Close Archive Folder keeps its icon.

### Added
- Network discovery also lists advertised **media servers** (UPnP/DLNA),
  **FTP** and **SFTP** servers, **printers** and **routers / access points**,
  each labelled with its kind. Devices are found only by what they announce
  (SSDP, Zeroconf, WS-Discovery); nothing is port-scanned.
- Media servers are browsed read-only like folders. Double-click a file to
  play it with the audio/video player set in Swordfish, else the desktop's
  default application for that file type, else the browser. Right-click a
  file for **Play**, **Play With** (the default application and installed
  players or viewers that accept a web address, the web browser, or
  **Other Application...** for the regular Open With dialog) and **Copy Stream
  Address**. **Download...** saves copies without
  overwriting existing files and shows a progress window (file, bytes, bar)
  with **Hide** and **Cancel Downloads**; cancelling removes the unfinished
  file. FTP/SFTP entries connect like the address bar;
  printers and routers open their settings page in the browser, and printers
  also offer the local printer settings.
- New built-in **MX Blues** color theme, listed right after Current Theme in
  Preferences > Appearance.
- The Trash view uses Caja's Name, Size, Type, Trashed On and Original
  Location columns, with **Restore Selected Items** and **Empty Trash**
  controls above the list. Restore returns selected items to their original
  locations.
- Preferences > Appearance > Icon Sizes > **Custom Tool Bar** sets the custom toolbar's icon
  size using **16 px**, **24 px** or **32 px** radio buttons, scaled for display
  DPI. Accept applies the change; Cancel discards it. Image and
  system icons are reloaded from their source at the new size, preserving their
  proportions; built-in fallback icons are enlarged. The built-in toolbars and
  menus are unchanged.

### Fixed
- FTP servers mounted from the address bar can now be unmounted; the GVFS
  mount URI lookup now recognizes FTP as well as SFTP.
- Trash now combines Home Trash with the current user's standard Trash folders
  on mounted drives, including items trashed by other file managers. Restore
  uses each item's own original location; Empty Trash and Trash Size cover the
  combined view. Same-named items on different drives remain distinct. Old
  private portable Trash contents are not migrated or deleted automatically.
- Dragging files from Swordfish into another program (browser upload, text
  editor) now offers Copy instead of Move, which most programs require. Drags
  inside Swordfish keep the Copy/Move/Link choice. The UI log records whether
  the other program accepted the drop (`drag-to-other-program`).
- A click with a slight mouse movement in a file list no longer shows a stop
  sign. The drag cursor now updates as soon as the drop target answers, and the
  Move/Copy choice is based on the folder being dragged from.
- A drag no longer ends when Swordfish is hidden mid-drag (switching desktops,
  or a panel/taskbar bringing another program forward), so files can be dropped
  into programs on other desktops or restored from the panel. This also applies
  to drags from the folder tree, which no longer cancel when hovering opens a
  folder.
- Saving unrelated preferences no longer reapplies System Integration or
  attempts to remove a modified launcher. Ownership errors preserve the recorded
  choices and disable only integration controls, allowing other settings to save.
- Reapplying unchanged desktop/menu launchers leaves their permissions and
  timestamps untouched instead of unnecessarily changing trust-related metadata.
  Previously every Preferences Accept rewrote both launchers, so desktops
  redrew them as if they had been recreated.
- Launchers that a desktop environment or older build reformatted are still
  recognised as Swordfish's own (marker comment or recorded Exec line), so the
  integration choices stay checked and changing other settings no longer shows
  "Refusing to remove a changed or unrelated desktop entry".
- Launching a portable copy from another Swordfish copy preserves the original
  host library, GIO module and desktop settings instead of recording the older
  bundle's private environment as the host environment.
- Startup no longer scans every installed icon theme when Custom Actions use
  system (`theme:`) icons.

## swordfish-0.0.3-beta1 — 6 November 2026

Published as **0.0.3 beta 1**, the latest release, following user acceptance of
Test 8. This is beta software, not a declaration of final 0.0.3 stability.
The stable 0.0.2 release remains available unchanged.

### Added
- Custom Actions editor with nested folders, cascading context menus,
  separators, selection/pattern conditions, safe path placeholders,
  confirmation and terminal execution. A separate custom toolbar displays
  checked actions or folder dropdowns; its configuration stays separate from
  the built-in main toolbars.
- Custom-action file patterns accept `.ext` shorthand as well as `*.ext`,
  including compound endings such as `.tar.gz`. Folder actions also work on
  the current folder without a selection; an explicit background option remains.
- Top-level Custom Actions menu and Preferences page, context-menu editing
  access, and a Thunar-style action editor with Basic/Appearance Conditions
  tabs, command browsing, icon preview and prominent no-selection setting.
- Separate custom-action Program/Parameters fields and working directory,
  live preview, scrollable parameter legend, and non-executing Test Action
  checks. Existing full commands remain supported. Added selection-count,
  basename-without-extension and extension placeholders.
- Searchable installed-system-icon chooser for custom actions and groups,
  with a maximizable, categorized icon grid and a default/no-custom-icon option.
  Image Files opens the normal file chooser with a preview below its left sidebar.
  Host theme names remain usable in portable mode; previews stay bounded.
- Duplicate Action, explicit installed-program icon suggestions, and
  unsaved-change protection in the action editor and properties.
- Illustrated offline beginner User Manual, available from Help and the
  first-run welcome; the same HTML/images are suitable for online hosting.
- Optional System Integration tab: desktop shortcut, applications-menu entry
  and command link, all unchecked initially, with ownership checks. Command
  locations come from the existing host PATH; exact/shared destinations are
  confirmed, protected changes use system authorization, and PATH is never edited.
- Details column-heading checklist and live heading dragging, retaining
  Preferences controls. Visibility/order are per panel, shared by its tabs;
  Preferences selects Left/Top or Right/Bottom and applies without restarting.
  Column widths remain per-tab.
- Preferences shortcut at the far right of the menu bar and a first-run
  welcome for new personal settings profiles.

### Fixed
- Restored the original built-in toolbars, command order and theme icon sizes.
  Removed experimental toolbar editors, presentation/context menus, overflow
  controls and size/display overrides. Existing Custom Actions and their saved
  settings remain intact, with menu/context access and the separate custom toolbar.
- The icon chooser's Browse button opens an image-file dialog rather than a
  folder-only dialog; the selected file is listed and previewed automatically.
- Custom toolbar editing uses the main toolbar's Settings icon at the far right
  with an "Edit Custom Actions" tooltip and no text.
- Custom action and folder icons fit the toolbar instead of expanding it to
  their original image size. Successful custom actions launch without an
  output window by default; failures show output, with an explicit option
  to show successful command output too.
- Closing after changing Details column visibility no longer stops before
  saving tabs and window layout. Widths are saved from each pane's actual
  columns, including reordered search-result columns.
- Tabs retain independent column widths across switching, reordering and
  restored sessions. Failed-unmount tab restoration preserves these too.
- Unmounted device names retain readable theme text and add "(unmounted)"
  instead of using disabled/inverted text.
- Preferences pages scroll by readable line-sized increments instead of single
  pixels; nested lists retain their own scrolling.
- Open Archive as Folder stays visible for supported archives even without
  archivemount installed (including ISO images). Missing-tool guidance offers
  to open the upstream installation page, without installing software.
- Failed unmounts restore the tabs closed for that filesystem, including their
  order, active tab and view modes. Busy errors identify visible processes
  where possible and ask users to close applications using the device.
- File-panel and search-results context menus offer separate Rename and Bulk
  Rename entries, enabled for one and multiple selected items respectively.
- Built-in search runs system tools with the host library environment, avoiding
  the portable `libselinux.so.1` version warning from `find`.
- Search windows and dialogs use the Swordfish application icon in both legacy
  window-manager hints and the modern taskbar/dock icon property.

### Changed
- Context menus group editing and rename together, followed by copy/move/link
  actions. Copy Path replaces Copy Name and copies plain full paths; Other
  Pane commands use the destination pane's active tab.
- A selected folder offers Open in New Tab in the file-panel context menu,
  opening an active tab in the same pane without replacing the original tab.
- Devices have separate stop/go Mount/Unmount and Eject buttons. Disconnected
  SMB/SFTP shares remain remountable for the session; eject forgets their
  sidebar entry without touching credentials. USB eject unmounts all drive
  partitions first and aborts on failure, without forced unmounts.
- The automatic portable build now runs for `swordfish-<version>` release
  tags and attaches the same zip, tar.gz, source and SHA256SUMS files as the
  hand-made releases. It never replaces files already on a release, and it
  no longer overwrites the project website.

## swordfish-0.0.2 — Xfe-independent stable release

Changes since `swordfish-0.0.1`. Full details are in
[PROJECT-HISTORY.md](PROJECT-HISTORY.md), section 3.18.

### Changed
- Swordfish no longer reads Xfe's system settings (`/etc/xfe`,
  `/usr/share/xfe`, `/usr/local/share/xfe`, `xferc`). An installed Swordfish
  uses only its own `share/swordfish` folder and `~/.config/swordfish`, so it
  cannot pick up or disturb an installed Xfe.
- Removed the inherited Xfe Debian packaging (`debian/`), which still built a
  package named `xfe`, and Xfe's `.run` installer scripts (`buildrun`,
  `installrun`, `uninstall-xfe`), which install or delete `/usr/local/bin/xfe`
  and `/usr/local/share/xfe`.
- The automount helper is now `swf-automount` instead of `xfe-automount`.
  Installing Swordfish no longer overwrites Xfe's `/usr/bin/xfe-automount`,
  and starting Swordfish no longer stops (or starts) Xfe's automounter.
  The helper reads its "open a window" option from Swordfish's settings and
  opens new drives in Swordfish instead of Xfe.
- Credits to Xfe, the FOX Toolkit and X Win Commander are kept in AUTHORS.

### Fixed
- Automount "open a window" now works for drives whose names contain spaces.

## swordfish-0.0.1 — first stable release

Changes since `swordfish-portable-0.0.1-rc5`. Full details are in
[PROJECT-HISTORY.md](PROJECT-HISTORY.md), section 3.16.

### Added
- Visible device-row buttons: Eject (safely remove) for USB drives, Unmount
  for mounted internal partitions and network shares.
- Unmounted internal partitions and drives stay listed greyed out; click to
  mount (asks for the admin password where the system requires it).
- Connect to Server dialog with SMB/SFTP/FTP/FTPS/DAV/DAVS, port and optional
  share; credentials are requested only if the server needs them.
- Inline rename, drag selection with auto-scroll, path editor popup, and
  one-second tab hover switching while dragging.

### Fixed
- Clicking a discovered server browses it in the active tab instead of
  opening new tabs.
- Unmount closes every tab on the device in both panes first, cancels
  thumbnail previews and folder-size scans reading it, and retries once if
  the device is briefly busy. USB Eject/Unmount no longer report "busy".
- Mouse input is released to the desktop before mount, unmount or navigation
  starts, so a slow device cannot freeze the taskbar and dock.
- Root, Home and the filesystem containing Home cannot be unmounted;
  Mount/Unmount need an explicitly selected device.
- Unmounted volume inventory (`lsblk` argument conflict) and filesystem-type
  parsing, so unmounted devices no longer disappear.
- Existing network mounts are reused instead of mounted twice.
- Tab bars keep their geometry through hide/show and orientation changes.
- About shows the real version; About and Help link to the repository.

### Removed
- Thumbnail-size and common-address-bar settings.


## swordfish-portable-0.0.1-testing7

Changes since `swordfish-portable-0.0.1-testing6`.

### Added
- **Open Archive as Folder / Close Archive Folder** in the file context menu.
  Archives (tar and compressed tar, zip, 7z, rar, iso, cpio, lzh) are mounted
  read/write with `archivemount` (the host's copy; the entry is hidden if it is
  not installed). The menu adapts: an unopened archive offers Open, an open one
  or its mounted folder offers Close. Close moves panels out of the folder,
  saves the archive with a "Saving archive" dialog, and removes the empty
  `_archive` folder. Errors from `archivemount` / `fusermount` are shown.
- Mounted archive folders get the archive icon and the type "Archive Folder".

### Fixed
- Scripts, mounts and unmounts now trigger a forced rescan for a few seconds,
  so newly created or mounted folders appear without pressing Refresh.
- The new item created by a script or mount is selected, focused and scrolled
  into view, and stays selected across refreshes.
- Folders on FUSE mounts (archivemount, sshfs...) are rescanned every 3 seconds,
  because they do not update the folder date. Files added or moved into an
  opened archive folder now show up promptly instead of after ~30 seconds.

### Changed
- `File::mount` can return the command output and status to its caller.

## swordfish-portable-0.0.1-testing6

Changes since `swordfish-portable-0.0.1-testing5`.

### Added
- **System icon themes**: Settings → Appearance lists installed freedesktop icon
  themes as "Name (system)". Choosing one converts it once (SVG rasterized with a
  bundled `rsvg-convert`, resized to the Swordfish icon sizes) and caches it in
  the icons folder (`portable-data/icons/<id>-system`). Only theme names are
  scanned when Preferences opens. Missing icons fall back to the default theme.
  New files: `src/SystemIcons.{h,cpp}`, `icons/system-icon-map.txt`.
- Conversion progress dialog with message, progress bar and time remaining.
- **Language selector** in Settings → Appearance: "System default", English and
  every language found in the bundle's locale folder. The choice is stored in
  `config/swordfish/language`; a restart applies it.
- **Color theme export / import**: custom themes can be saved to and loaded from
  `*.swordfish-theme` text files via buttons or the theme context menu.
- Categorized application logs (application, ui, file-operations, settings,
  errors) written to `portable-data/logs` (`src/AppLogger.{h,cpp}`).

### Changed
- User-visible "Xfe / X File …" names replaced with Swordfish names (Settings,
  key bindings, Swordfish Image / Write / Archive / Package, automounter).
  About/Help attributions and copyright are unchanged.
- Portable build bundles `rsvg-convert` (`librsvg2-bin` added to the Dockerfile).
- Portable launcher, icon loading and file panel/list updates from the earlier
  portable tuning work.
- `portable/README.md` documents system icons and theme sharing.

### Fixed
- Choosing "System default" language after another language now restores the
  system locale instead of keeping the previous language after restart.
