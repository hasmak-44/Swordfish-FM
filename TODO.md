# Swordfish FM: open defects and fix tracker

This is the project's live list of reported and open defects, and it is the file to check first. It is
separate from the inherited upstream XFE `TODO` file, which lists upstream feature work (FOX XIM for
composed characters, threaded file operations, multiple plural forms).

**Status legend:** *fixed in build 2* = implemented and verified on the branch after the first local test
build `0.0.5-rc1-fix1.20261231-2009`; *in progress* = being fixed in the current sprint; *open* = not
started. The first local test build **does not** contain the High fixes below - that was the agreed plan
(cut a build for testing, then close the six Highs, then cut the second build).

**Waiting on the owner:** he is testing the second local test build `0.0.5-rc1-fix2.20261231-2337` - ask for his
report at the start of the next task, starting with the Thumbnails view, the preview pane and the Backup page.

## Open High issues

| ID | Where it shows | What happens | Status |
|---|---|---|---|
| **H-38** | View menu and every radio/check menu item | a stored screen resolution below 60 (hand-edited or older profile) rounds to a zero integer scale, and the menu painters divide by that scale, so opening a menu can terminate the process | **fixed and verified** (build 2): value repaired at startup, painters cannot divide by zero; fail-before was `Floating point exception` / `exit 136` |
| **H-39** | any combo box right-click (dialogs, address bars, filter fields) | every right-click built a new context menu and overwrote the pointer, keeping the menu and its X windows for the rest of the session; an application-wide refresh could then walk a menu item whose target had been freed with the dialog | **fixed and verified** (build 2): one menu per combo box, reused and freed with it; fail-before was the root window count growing `1301 -> 1316` over three right-clicks |
| **H-46** | Thumbnails view | every directory change leaked the items of all hidden (non-previewable) files, with their icon copies and X pixmaps, until the application exited | **fixed and verified** (build 2): chain items the array no longer owns are freed; fail-before was `4646216 bytes kept per directory change` with 400 hidden files |
| **H-19** | Preferences -> Backup -> "Restore..." | a missing or incompletely read source can be published as a complete backup, and restoring it can clear a populated profile while reporting success | **fixed and verified** (build 2): a missing or empty settings folder yields "nothing to back up" and publishes nothing, the copy is compared with its source before it is renamed into place, and a vanished entry or read error fails the copy |
| **H-20** | Preferences -> Backup -> "Back Up Now" / "Restore..." | an installed script such as `scripts/xferc_report` inside the settings folder is skipped by the working-file rule, so it is missing from the backups and from the restored profile, with no warning | **fixed and verified** (build 2): the rule now matches `xferc_<digits>` at the top level only, so the script is copied and restored; a new case proves it |
| **H-21** | Preferences -> Backup -> "Back Up Now" | the action prunes older backups using the unsaved spinner count, so recovery points can be deleted behind a Cancel that cannot undo it | **fixed and verified** (build 2): "Back Up Now" prunes with the stored count only; the spinner is a draft until the page is accepted |

**Back Up Now and Restore must not be relied on in the first local test build** - keep your own copy of
the settings folder (`portable-data/config/swordfish`, or `~/.config/swordfish`) before testing that page.

## Reported rendering issues (thumbnails and the preview pane)

Reported while testing build `0.0.5-rc1-fix1.20261231-2009`, with `current thumbs.png` and `old thumbs.png` in
`/media/Hassanein/Data/MegaSync/sfm/Error-screenshot/` as the comparison:

| ID | Where it shows | What happens | Status |
|---|---|---|---|
| **T-01** | file pane, Thumbnails view | thumbnails are much smaller than the cells they sit in since selectable icon sizes were added. `FileList::applyZoom` derives the thumbnail size from the **icon** size (`bigthumb_size = bigIconSize * 2` with `bigIconSize = level.iconSize * filepaneliconsize / 32`) and overwrites the stored value, so the existing View -> Thumbnail Size choice is discarded; separately `loadThumbnail` scales the cached preview **down only**, so a small source image never fills its cell | **fixed in build 2**: the thumbnail size no longer comes from the icon size, and the cached render is scaled to the cell in both directions |
| **T-02** | Thumbnails view | the agreed independent thumbnail-size setting (96, 128, 192, 256 px) is not implemented; the View -> Thumbnail Size menu still offers 64, 96, 128, 160, ... | **fixed in build 2** for the setting itself: the four sizes are offered in Preferences -> Appearance -> Thumbnails and the chosen one is the baseline the zoom scales. One part of the original claim was wrong and is corrected here: no menu item created the four sizes until T-04, which adds them to the View menu and the pane context menu |
| **T-03** | left-pane preview | the preview image is capped at roughly 130x145 px (`src/DirPanel.cpp:2839`), so it cannot cover the preview area and does not grow when the pane grows | **fixed and verified** (1 January 2027): `SidebarFrame::layout` capped the preview overlay at 190 px (`src/Places.cpp:806`), so the image stayed ~150-190 px whatever the pane size; the overlay is now `FXMIN(552, FXMAX(60, height - 120))`, so the image can reach its 512 px ceiling while the tree keeps at least 120 px. Fail-before: overlay 190 px (the regression test aborts at `lifetime-regression.cpp:758`); pass-after: 552 px. Commit `474b582d`. The owner's visual confirmation on the next build is still required |
| **T-04** | View menu and the file-pane context menu (Thumbnails view) | the agreed Thumbnail Size choice (96/128/192/256) is **not** offered in the View menu or in the Thumbnails-view context menu, although the agreed design and the build notes say it is; the four sizes are reachable only in Preferences -> Appearance -> "Icon Sizes" -> "Thumbnails" -> "Thumbnail size:". The View-menu cascade was never implemented, and the context-menu cascade was removed in `ff33180f` | **fixed and verified** (2 January 2027): the View menu now carries `Icon Sizes` (File Panes, Tree and Places, Main Toolbars, Custom Actions) and `Thumbnail Sizes`, both before `Zoom`, and the pane context menu carries `Thumbnail Size`; Preferences still offers the four sizes and its page is now titled "Icon and Thumbnails Sizes". The ids were renamed from the old 64/96/128/160 names to match the values they select. Fail-before: the id called `_96` selected 128 (`selector 0 selected 128, expected 96`, abort at `lifetime-regression.cpp:767`); pass-after: each selector picks the size it names and the baseline is global |

**Agreed design (31 December 2026, owner-confirmed):**

- The chosen size (96/128/192/256) is the **100% baseline** for the Thumbnails view, for the cell and for the image.
- The size is chosen in **Preferences -> Appearance -> "Icon Sizes" -> "Thumbnails" -> "Thumbnail size:"**, and **should also** be offered in the **View** menu and in the **Thumbnails-view context menu** — those two entries are missing and recorded as **T-04**.
- **Zoom is a multiplier on that baseline**, and it keeps its factor when the size changes: at 1.25x with 128, picking 192 gives 240. "Reset zoom" returns to 100% of the current baseline.
- The baseline is its own setting, independent of the file-pane icon size, the DPI setting and the tree/Places icon size.
- Computed values are quantised to the nearest 8 px, and the **same** value drives the cell, the request and the cache entry, so a cell is never half empty and the cache stays bounded; the baseline itself is exact at 100%.
- The **preview pane follows the pane size continuously** (the owner's "infinitely variable"): it rescales on each configure event of the preview area, throttled while the divider is being dragged, with one background request for a sharper render when the pane outgrows what was fetched. It has no zoom of its own.
- The preview worker clamps a request to 32..512 px (`src/Preview.cpp:259`), so 256 at 200% (512) is the present ceiling.




## Defects reported while testing build 2 (1 January 2027)

Reported in `build/feedback on 0.0.5-rc1-fix 2.txt`. Not yet fixed; the order is to be set by the owner.

| ID | Where it shows | What happens | Status |
|---|---|---|---|
| **T-05** | file pane, context menu -> "Copy Path" | Copy Path worked only **once per session**: every copy after the first served nothing until the app was restarted. Root cause: `clipboard_type` was set **before** `acquireClipboard()`, and FOX calls `onClipboardLost()` on the current clipboard owner (the same panel on a second copy), which reset it to `NO_CLIPBOARD` | **fixed and verified**: the type is set after the acquire in all six handlers; fail-before was the second Copy Path serving nothing (the regression test aborts at `search-window-regression.cpp:5676`); commit `fb712115` |
| **T-06** | startup and restart | startup is very slow and erratic, up to 47+ seconds to be ready for input, and getting progressively worse. The logs show two dominant stages: building the Custom Actions tree (`custom-actions-built`, 1.1-4.5 s) and restoring saved tabs (`tabs-restored`, 0.18-40.7 s; the worst run was 40.7 s). Expected: ready for input in milliseconds | **open** - needs a systematic root-cause investigation and a complete fix, not a patch of symptoms |

## Medium and Low defects still open

The audit keeps them by package: [docs/audit/FIX-PLAN.md](docs/audit/FIX-PLAN.md) lists the twelve work
packages and their issue IDs, and [docs/audit/STATUS.md](docs/audit/STATUS.md) holds the issue tables and
history. WP-11's coupled Mediums and Lows (M-111, M-112, M-115-M-120, M-200, L-080, L-081) are fixed with
H-19, H-20 and H-21 in the same rewrite.

## Classes no test has reached

[RC2-TEST-CHECKLIST.md](docs/audit/RC2-TEST-CHECKLIST.md) Part 2 lists them (filesystems reporting inode 0,
MTP and `smb://`/`dlna://` listings, archive staging cleanup, themes reached through a symlink, unusual
child processes, keyring without a live session, filesystem error paths, trees larger than the work budget,
second-window and session-restore edge cases). Silence in your testing is not evidence about them.

## Found by the regression suite (not yet fixed)

| ID | Where it shows | What happens | Status |
|---|---|---|---|
| **S20-004** | file-pane context menu | opening it three times grows the root window count from **1315 to 1330**. Measured both with the new T-04 Thumbnail Size cascade and with it removed, so T-04 does not cause it. The menu does free what it creates - `delete menu` and the `ownedPanes` loop at the end of `FilePanel::onCmdPopupMenu` - so the growth is something else that menu builds | **open** (2 January 2027) - needs a diagnosis of what the 15 windows are, then a fix. The lifetime suite measures and reports it without asserting on it, so the suite stays green until it is fixed |

## Reporting a defect

Add it to this table with the build label you tested, what you did, and what you saw. Anything not already
listed is treated as a new finding and is fixed before the next local test build.
