# Swordfish FM: open defects and fix tracker

This is the project's live list of reported and open defects, and it is the file to check first. It is
separate from the inherited upstream XFE `TODO` file, which lists upstream feature work (FOX XIM for
composed characters, threaded file operations, multiple plural forms).

**Status legend:** *fixed in build 2* = implemented and verified on the branch after the first local test
build `0.0.5-rc1-fix1.20261231-2009`; *in progress* = being fixed in the current sprint; *open* = not
started. The first local test build **does not** contain the High fixes below - that was the agreed plan
(cut a build for testing, then close the six Highs, then cut the second build).

## Open High issues

| ID | Where it shows | What happens | Status |
|---|---|---|---|
| **H-38** | View menu and every radio/check menu item | a stored screen resolution below 60 (hand-edited or older profile) rounds to a zero integer scale, and the menu painters divide by that scale, so opening a menu can terminate the process | **fixed in build 2** - startup repair of the stored value plus a non-zero divisor in the painters, with a regression case |
| **H-39** | any combo box right-click (dialogs, address bars, filter fields) | every right-click built a new context menu and overwrote the pointer, keeping the menu and its X windows for the rest of the session; an application-wide refresh could then walk a menu item whose target had been freed with the dialog | **fixed in build 2** - one menu per combo box, reused, freed with it, plus a regression case |
| **H-46** | Thumbnails view | every directory change leaked the items of all hidden (non-previewable) files, with their icon copies and X pixmaps, until the application exited | **fixed in build 2** - the chain items the item array no longer owns are freed, plus a regression case |
| **H-19** | Preferences -> Backup -> "Restore..." | a missing or incompletely read source can be published as a complete backup, and restoring it can clear a populated profile while reporting success | **in progress** (WP-11 rewrite, owner's specification) |
| **H-20** | Preferences -> Backup -> "Back Up Now" / "Restore..." | an installed script such as `scripts/xferc_report` inside the settings folder is skipped by the working-file rule, so it is missing from the backups and from the restored profile, with no warning | **in progress** (WP-11) |
| **H-21** | Preferences -> Backup -> "Back Up Now" | the action prunes older backups using the unsaved spinner count, so recovery points can be deleted behind a Cancel that cannot undo it | **in progress** (WP-11) |

**Back Up Now and Restore must not be relied on in the first local test build** - keep your own copy of
the settings folder (`portable-data/config/swordfish`, or `~/.config/swordfish`) before testing that page.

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

## Reporting a defect

Add it to this table with the build label you tested, what you did, and what you saw. Anything not already
listed is treated as a new finding and is fixed before the next local test build.
