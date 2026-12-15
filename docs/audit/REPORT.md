# Swordfish FM code audit: final report

Stage S19 of the [audit protocol](README.md). Baseline commit **`69b03c20`**
(Swordfish FM 0.0.5 RC1, branch `portable-layout`); every `path:line` refers
to that commit. Report date: 15 December 2026.

**Status: final baseline report.** The [agreed fix plan](FIX-PLAN.md)
records the decisions following the proposal in section 8.

## 1. Summary

- Stages S1–S18 recorded **501 findings**. After merging findings that
  describe the same defect, there are **470 consolidated issues**:
  **11 Critical, 46 High, 213 Medium,
  195 Low and 5 Info**.
- **Every one of the 57 Critical/High issues has
  an independent second-review verdict.** S19 supplied the verdicts missing
  for three S1 Highs and settled ten groups whose duplicates had different
  ratings (section 6).
- The most serious cluster is the **text editor (swfw)**: 6 of the
  11 Critical issues. One failed save does not stop closing
  (C-01). Saving truncates the only disk copy first (C-02).
  Dismissing the overwrite question allows Save As (C-03). Two replace
  defects corrupt text (C-04, C-05), and a partial load can be
  saved over the original (C-06). Together they make data loss
  possible in ordinary editing.
- The other Critical issues are external archive extraction overwriting
  files without asking (C-07), three theme-settings defects that can
  truncate or delete user themes (C-08, C-09, C-10), and
  package removal acting on a filename rather than a verified package
  identity (C-11).
- The High issues are mainly wrong results in copy, move, Trash, Restore,
  rename and permission operations (18), then fixed-size buffers and
  lifetime crashes (10), shell and credential boundaries (6), settings and
  backup persistence (6) and hangs or unbounded resource use (6).
- Most Medium and Low issues are incorrect behaviour with a workaround,
  blocking I/O on the GUI thread, settings conflicts, and dead or duplicated
  code. Section 7 groups them into themes.

## 2. How to read this report

- **Consolidated IDs** are `C-nn` (Critical), `H-nn` (High), `M-nnn`
  (Medium), `L-nnn` (Low) and `I-n` (Info). Critical and High issues are
  ranked; Medium, Low and Info issues are ordered by area. Each issue lists
  its source findings; their full text, evidence and line references stay
  in the stage files under [findings/](findings/).
- **One defect, one issue.** When several stages recorded the same defect,
  or parallel code repeats the same mistake (for example the file-panel and
  tree Restore commands), the issue lists every finding and entry point.
  Related defects with different causes or fixes stay separate (for example
  C-05 versus C-04, and S17-014 versus H-11). The 24
  merged groups follow the S17 comparison table and the S18 handoff;
  S19 also screened every cross-stage pair whose code locations were within
  three lines and found no further duplicates.
- **Severity** follows the protocol guide. A consolidated issue takes the
  highest rating that an independent reviewer accepted for any of its
  findings. Where reviewed ratings disagreed, S19 asked a separate
  reviewer to decide (section 6).
- **Verification** for Medium, Low and Info issues is as recorded by each
  stage (most are code-only). The protocol required independent review only
  for High and Critical ratings.

## 3. Numbers

### Findings by stage (as recorded)

| Stage | Critical | High | Medium | Low | Info | Total |
|---|---:|---:|---:|---:|---:|---:|
| [S1](findings/S1-startup-core-utils.md) | 0 | 3 | 6 | 17 | 0 | 26 |
| [S2](findings/S2-file-operations.md) | 0 | 5 | 8 | 5 | 0 | 18 |
| [S3](findings/S3-file-list.md) | 0 | 2 | 4 | 24 | 0 | 30 |
| [S4](findings/S4-file-panel.md) | 2 | 11 | 18 | 4 | 0 | 35 |
| [S5](findings/S5-main-window.md) | 0 | 1 | 9 | 18 | 0 | 28 |
| [S6](findings/S6-tree.md) | 0 | 4 | 16 | 5 | 0 | 25 |
| [S7](findings/S7-widgets.md) | 0 | 0 | 9 | 4 | 0 | 13 |
| [S8](findings/S8-fox-overrides.md) | 0 | 4 | 15 | 9 | 0 | 28 |
| [S9](findings/S9-settings.md) | 3 | 5 | 47 | 15 | 0 | 70 |
| [S10](findings/S10-theming.md) | 0 | 3 | 27 | 21 | 0 | 51 |
| [S11](findings/S11-dialogs.md) | 0 | 2 | 19 | 6 | 0 | 27 |
| [S12](findings/S12-search-text-commands.md) | 5 | 2 | 12 | 6 | 0 | 25 |
| [S13](findings/S13-places-network-integration.md) | 0 | 1 | 6 | 18 | 2 | 27 |
| [S14](findings/S14-custom-actions-packaging-build.md) | 0 | 1 | 8 | 30 | 1 | 40 |
| [S15](findings/S15-vendored-code.md) | 0 | 0 | 3 | 4 | 2 | 9 |
| [S16](findings/S16-tests.md) | 0 | 0 | 5 | 8 | 0 | 13 |
| [S17](findings/S17-data-loss.md) | 3 | 8 | 13 | 0 | 0 | 24 |
| [S18](findings/S18-cross-cutting.md) | 0 | 0 | 4 | 8 | 0 | 12 |
| **All** | **13** | **52** | **229** | **202** | **5** | **501** |

S0 produced tool leads, not findings ([tools/S0-summary.md](tools/S0-summary.md)).

### Consolidated issues by area

| Area | Critical | High | Medium | Low | Info | Total |
|---|---:|---:|---:|---:|---:|---:|
| Editor (swfw) | 6 | 2 | 5 | 3 | 0 | 16 |
| File operations | 0 | 8 | 10 | 5 | 0 | 23 |
| File list | 0 | 2 | 4 | 24 | 0 | 30 |
| File panel | 2 | 11 | 18 | 4 | 0 | 35 |
| Main window | 0 | 0 | 13 | 18 | 0 | 31 |
| Folder tree | 0 | 3 | 12 | 3 | 0 | 18 |
| Custom widgets | 0 | 0 | 9 | 5 | 0 | 14 |
| FOX overrides | 0 | 4 | 15 | 8 | 0 | 27 |
| Settings | 3 | 5 | 44 | 15 | 0 | 67 |
| Theming | 0 | 3 | 27 | 21 | 0 | 51 |
| Search, viewer, commands and previews | 0 | 0 | 10 | 7 | 0 | 17 |
| Dialogs | 0 | 3 | 19 | 5 | 0 | 27 |
| Places, network and desktop integration | 0 | 1 | 5 | 17 | 2 | 25 |
| Custom Actions | 0 | 0 | 2 | 16 | 1 | 19 |
| Startup and core utilities | 0 | 3 | 9 | 19 | 0 | 31 |
| Vendored code | 0 | 0 | 0 | 4 | 2 | 6 |
| Tests | 0 | 0 | 4 | 7 | 0 | 11 |
| Packaging, build and repository | 0 | 1 | 7 | 14 | 0 | 22 |
| **All** | **11** | **46** | **213** | **195** | **5** | **470** |

### Consolidated issues by category

| Category | Critical | High | Medium | Low | Info | Total |
|---|---:|---:|---:|---:|---:|---:|
| Broken | 9 | 24 | 116 | 60 | 0 | 209 |
| Stability | 0 | 16 | 22 | 28 | 0 | 66 |
| Speed | 0 | 0 | 31 | 17 | 0 | 48 |
| Conflict | 1 | 2 | 34 | 11 | 0 | 48 |
| Orphaned | 0 | 0 | 0 | 20 | 0 | 20 |
| Stale | 0 | 0 | 2 | 15 | 0 | 17 |
| Simplify | 0 | 0 | 2 | 12 | 1 | 15 |
| Security | 1 | 4 | 3 | 4 | 2 | 14 |
| Prune | 0 | 0 | 1 | 10 | 1 | 12 |
| Defect | 0 | 0 | 0 | 4 | 0 | 4 |
| Docs | 0 | 0 | 0 | 4 | 0 | 4 |
| UX | 0 | 0 | 0 | 2 | 1 | 3 |
| Leak | 0 | 0 | 1 | 1 | 0 | 2 |
| i18n | 0 | 0 | 1 | 1 | 0 | 2 |
| Portability | 0 | 0 | 0 | 2 | 0 | 2 |
| Race | 0 | 0 | 0 | 1 | 0 | 1 |
| Build | 0 | 0 | 0 | 1 | 0 | 1 |
| Packaging | 0 | 0 | 0 | 1 | 0 | 1 |
| Duplicate | 0 | 0 | 0 | 1 | 0 | 1 |

Categories are as recorded by each stage; a few stages used labels outside
the protocol list (for example Defect, UX, Leak), which are kept as written.

## 4. Critical issues

Ranked by how directly an ordinary workflow loses data. Items C-01
to C-06 share one editor and should be fixed and tested together.

#### C-01 — Failed saves do not veto closing or replacing an edited document

- **Findings**: [S12-002](findings/S12-search-text-commands.md) (Critical), [S17-020](findings/S17-data-loss.md) (Critical)
- **Area / category**: Editor (swfw) / Broken; effort S
- **Location**: `src/WriteWindow.cpp:1788-1827,1751-1768,1893-1905`
- **Also at**: S17-020: `src/WriteWindow.cpp:1788-1826,1893-1905,1750-1769`
- **Impact**: Closing after a failed save discards the only copy of unsaved edits; dropping another document can replace the buffer after the same error.
- **Suggested fix**: Return the save result and leave the current window and buffer intact on every failure.
- **Verification**: S12-002: Confirmed (independent code-review; model identifier unavailable); S17-020: Confirmed (by `claude-opus-5.5`)
- **Consolidation**: Same editor defect (S17 comparison table).

#### C-02 — Saving truncates the original before allocation and successful writing

- **Findings**: [S12-003](findings/S12-search-text-commands.md) (Critical), [S17-021](findings/S17-data-loss.md) (High)
- **Area / category**: Editor (swfw) / Broken; effort M
- **Location**: `src/WriteWindow.cpp:1258-1327`
- **Also at**: S17-021: `src/WriteWindow.cpp:1282-1326`
- **Impact**: Allocation failure, disk/quota exhaustion or a write error can destroy the previous on-disk document. The free-space precheck does not guarantee that the subsequent write succeeds.
- **Suggested fix**: Write and check a same-directory temporary file, preserve the intended permissions/link semantics, flush and close successfully, then publish it without discarding the old version on failure.
- **Verification**: S12-003: Confirmed (independent code-review; model identifier unavailable), raised from High to Critical: existing file contents are destroyed before the new version is safely written; S17-021: Downgraded (by `claude-opus-5.5`: Critical to High; detected write failures leave a modified buffer available for Save As unless S17-020 discards it. A late close error can still go unnoticed)
- **Consolidation**: Same editor save path. S19 adjudication: Critical (S17-021 had been lowered to High); keeping the buffer does not preserve the previous disk version, and C-01 can then discard the buffer.

#### C-03 — Closing the overwrite question authorizes Save As

- **Findings**: [S17-019](findings/S17-data-loss.md)
- **Area / category**: Editor (swfw) / Broken; effort S
- **Location**: `src/WriteWindow.cpp:1814-1823,1877-1885`
- **Impact**: Dismissing the question without choosing Yes can replace another document, both from Save As and while closing an untitled edit.
- **Suggested fix**: Require explicit Yes for both paths; keep the document open for every other response.
- **Verification**: S17-019: Confirmed (by `claude-opus-5.5`)

#### C-04 — Replace Next substitutes from a stale copy after the first edit

- **Findings**: [S12-005](findings/S12-search-text-commands.md) (Critical), [S17-023](findings/S17-data-loss.md) (Critical)
- **Area / category**: Editor (swfw) / Broken; effort S
- **Location**: `src/WriteWindow.cpp:2259-2343`
- **Also at**: S17-023: `src/WriteWindow.cpp:2274-2279,2292-2312,2317-2342`
- **Impact**: Repeated replacement with captured/matched text inserts wrong content; switching to Replace All within the same invocation also uses stale bytes and offsets, potentially reading beyond the original snapshot.
- **Suggested fix**: Refresh the snapshot and its length after each edit, or obtain every substitution span from the current editor text.
- **Verification**: S12-005: Confirmed (independent code-review; model identifier unavailable), raised from High to Critical for silent document corruption; S17-023: Confirmed (by `claude-opus-5.5`)
- **Consolidation**: Same Replace Next defect. S12-006 stays separate (S17 comparison).

#### C-05 — Replace All drops text following zero-width regex matches

- **Findings**: [S12-006](findings/S12-search-text-commands.md)
- **Area / category**: Editor (swfw) / Broken; effort S
- **Location**: `src/WriteWindow.cpp:2292-2312`
- **Impact**: A valid regex replacement silently removes unrelated document bytes. Advancing one byte can also split a UTF-8 character.
- **Suggested fix**: Keep separate search-progress and uncopied-text offsets; advance the search by a complete character without dropping its original bytes from the assembled result.
- **Verification**: S12-006: Confirmed (independent code-review; model identifier unavailable), raised from High to Critical for unintended deletion of text

#### C-06 — Large files can load as a silently truncated editable document

- **Findings**: [S12-004](findings/S12-search-text-commands.md) (Critical), [S17-022](findings/S17-data-loss.md) (High)
- **Area / category**: Editor (swfw) / Broken; effort M
- **Location**: `src/WriteWindow.cpp:1171-1249`
- **Also at**: S17-022: `src/WriteWindow.cpp:1172-1207,1224-1253,1831-1838`
- **Impact**: The user sees an apparently complete document; editing and saving overwrites the original with only the loaded prefix.
- **Suggested fix**: Reject sizes outside the widget's supported range before narrowing; perform checked reads and do not expose a partial load as success.
- **Verification**: S12-004: Confirmed (independent code-review; model identifier unavailable), raised from High to Critical: the apparently complete prefix can overwrite the original through normal Save; S17-022: Downgraded (by `claude-opus-5.5`: Critical to High; requires a short read or a size that wraps to a usable count, then a save)
- **Consolidation**: Same editor load path. S19 adjudication: Critical (S17-022 had been lowered to High); an ordinary edit and Save discards the unread suffix (`src/WriteWindow.cpp:1261,1303-1306`).

#### C-07 — Ordinary archive extraction can silently replace destination files

- **Findings**: [S4-016](findings/S4-file-panel.md) (Critical), [S17-015](findings/S17-data-loss.md) (High)
- **Area / category**: File panel / Broken; effort M
- **Location**: `src/FilePanel.cpp:7868` (`extractArchiveFromDrop`), `src/FilePanel.cpp:8229`, 8406, 8510 (menu counterparts)
- **Also at**: S17-015: `src/FilePanel.cpp:7866-7899,8227-8269,8348-8353,8404-8438,8508-8542`
- **Impact**: A like-named file already in the destination can be replaced without a collision prompt or backup. This concerns ordinary archives and the external-command extraction path, not libarchive's separate member-copy workflow.
- **Suggested fix**: Extract to private staging, then use the existing file-conflict policy when publishing; at minimum use no-clobber behavior and report skipped collisions.
- **Verification**: S4-016: Confirmed (rubber-duck; model identifier unavailable); S17-015: Downgraded (by `claude-opus-5.5`: Critical to High; silent loss of edits requires an existing file at an extractor output name)
- **Consolidation**: Same external extraction path. S19 adjudication: Critical (S17-015 had been lowered to High); a re-extracted ZIP silently overwrites local edits (`src/FilePanel.cpp:8227-8269`).

#### C-08 — A successful registry save truncates the active theme and shared palettes

- **Findings**: [S9-038](findings/S9-settings.md)
- **Area / category**: Settings / Broken; effort M
- **Location**: `src/Preferences.cpp:2484-2499,4855-4861`; `src/Theme.cpp:247-255,272,358-359,373`; `src/ColorTools.cpp:553-580,610-612,645-650,687-707`; `src/foxhacks.cpp:928-938,1006-1021,1041,1064,1112-1128`
- **Impact**: The end of the shared palette is already missing from the saved file; without an export there need not be another copy. Reload can reject it or accept incomplete active properties. A separate named library theme may still be intact; this is not the library line limit.
- **Suggested fix**: Provide a lossless representation compatible with both the writer and reader (e.g. versioned, bounded chunks), and reject a save before replacement if a complete round trip cannot be guaranteed. Test colour values, names and count after restart, not just save status.
- **Verification**: S9-038: Confirmed (rubber-duck; model identifier unavailable)

#### C-09 — A missing bundled theme makes Apply delete a user's custom theme

- **Findings**: [S9-001](findings/S9-settings.md)
- **Area / category**: Settings / Broken; effort M
- **Location**: `src/Preferences.cpp:576-578,1100-1114,4839,5353,5405-5427`; `src/Theme.h:9`
- **Impact**: An incomplete installation can silently delete real user themes without a Remove command. The corresponding skipped legacy rows can also be lost when the `THEMES` section is cleared.
- **Suggested fix**: Classify by origin, not expected index. Pass the actual boundary to the editor too, and delete only files explicitly marked for removal. Test an incomplete bundle with a populated library.
- **Verification**: S9-001: Confirmed (rubber-duck; model identifier unavailable)

#### C-10 — Escape or window close leaves a theme deletion pending for a later Apply

- **Findings**: [S9-018](findings/S9-settings.md)
- **Area / category**: Settings / Conflict; effort S
- **Location**: `src/Preferences.h:360-361`; `src/Preferences.cpp:907-909,3014,4985-4992,5218-5235,5419`; `src/DialogBox.h:53-62`; `src/DialogBox.cpp:20-24,167-180,201-213,491-493`
- **Impact**: Dismissing Preferences without accepting can cause permanent removal of a previously saved theme during a later unrelated save. Even the next Cancel now restores the wrong baseline.
- **Suggested fix**: Route the inherited cancel selector to the same rollback as the button. Test all three dismissal routes followed by reopen and Apply, including explicitly saved editor changes which must survive cancellation.
- **Verification**: S9-018: Confirmed (rubber-duck; model identifier unavailable)

#### C-11 — Package removal trusts a filename rather than the package identity

- **Findings**: [S4-017](findings/S4-file-panel.md)
- **Area / category**: File panel / Security; effort M
- **Location**: `src/FilePanel.cpp:8622` (`onCmdPkgUninstall`)
- **Impact**: Legitimate hyphenated RPM names can target a different package. Shell interpretation of file-controlled text can execute unintended commands with the file manager's existing privileges, including in root mode.
- **Suggested fix**: Read and validate the package name from metadata, display the resolved identity for confirmation, and invoke the package manager with separate arguments rather than shell text.
- **Verification**: S4-017: Confirmed (rubber-duck; model identifier unavailable)

## 5. High issues

Grouped by kind and ranked within each group.

### Wrong result or loss in file operations (18)

#### H-01 — Replacing a containing folder can delete the input itself

- **Findings**: [S17-001](findings/S17-data-loss.md)
- **Area / category**: File operations / Broken; effort M
- **Location**: `src/File.cpp:1960-2015,1896-1924,2294-2389`
- **Impact**: Replace loses the original and cannot produce the promised replacement. This is not just loss of the previous destination.
- **Suggested fix**: Before destructive replacement, reject a destination directory that contains the source. Compare actual ancestor identities after resolving the final name; apply the same rule to link creation (`src/File.cpp:2549-2583`).
- **Verification**: S17-001: Downgraded (by `claude-opus-5.5`: Critical to High; unusual name and containment combination, with a deletion warning by default)

#### H-02 — Replace can write inside a linked folder instead of replacing the link

- **Findings**: [S17-002](findings/S17-data-loss.md)
- **Area / category**: File operations / Broken; effort S
- **Location**: `src/File.cpp:1891-1924,1194-1206,1225-1234,1352-1353`
- **Impact**: The link survives. An existing same-named file inside the linked folder can be overwritten without being the item approved for replacement. Staging still publishes to that child (`:1670-1683`).
- **Suggested fix**: Treat the `copyrec` destination as the final pathname in `copyfile`. Only the outer copy operation should expand a chosen destination folder.
- **Verification**: S17-002: Downgraded (by `claude-opus-5.5`: Critical to High; overwrite requires a same-named child, otherwise the copy is misplaced)

#### H-03 — Regular-file copies can write into special destinations

- **Findings**: [S2-001](findings/S2-file-operations.md)
- **Area / category**: File operations / Broken; effort M
- **Location**: `src/File.cpp:1225-1230,1352-1353,1903-1924`; `src/OverwriteBox.cpp:44-78`
- **Impact**: After the user explicitly chooses Replace, writing to a character or block device can corrupt that device's data; opening a FIFO can block. The operation also requires existing permission to write to the destination node.
- **Suggested fix**: Reject special-file destinations or safely replace the node itself; never pass them to the regular-file write path.
- **Verification**: S2-001: Downgraded (by independent rubber-duck reviewer; model identifier unavailable from task runtime: serious data-integrity hazard, but requires explicit Replace and existing permission, so Critical is not supported)

#### H-04 — A late output error can still authorize removal of the move source

- **Findings**: [S17-003](findings/S17-data-loss.md) (High), [S2-008](findings/S2-file-operations.md) (Medium)
- **Area / category**: File operations / Broken; effort M
- **Location**: `src/File.cpp:1537-1585,1669-1701,2473-2512`
- **Also at**: S2-008: `src/File.cpp:1553-1574`, `File::copyfile`
- **Impact**: On a filesystem reporting writeback failure at close, the only complete copy may be deleted. This does not require an overwrite.
- **Suggested fix**: Check the output close result once, preserve the error, and require successful output finalization before publication or source removal. Sync before destructive cross-filesystem moves.
- **Verification**: S17-003: Downgraded (by `claude-opus-5.5`: Critical to High; requires a write failure reported only at close, not during the write loop)
- **Consolidation**: S2-008's ignored close error followed through to source removal; rated by S17-003.

#### H-05 — Cross-filesystem directory copies can silently skip subtrees

- **Findings**: [S2-002](findings/S2-file-operations.md)
- **Area / category**: File operations / Broken; effort S
- **Location**: `src/File.h:35-39` (`inodelist`); `src/File.cpp:1723-1754` (`File::copydir`); `src/File.cpp:1884-1924` (`File::copyrec`)
- **Impact**: A directory copy can report success while omitting files and directories. Cross-filesystem moves can also leave a partially moved tree.
- **Suggested fix**: Track source directory identities as `(st_dev, st_ino)` pairs and compare those pairs when detecting recursion.
- **Verification**: S2-002: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)

#### H-06 — Directory-copy enumeration errors are treated as end of directory

- **Findings**: [S2-004](findings/S2-file-operations.md) (High), [S17-004](findings/S17-data-loss.md) (Medium)
- **Area / category**: File operations / Broken; effort S
- **Location**: `src/File.cpp:1755-1819` (`File::copydir`)
- **Also at**: S17-004: `src/File.cpp:1746-1819,1856-1879,596-618`
- **Impact**: A copy can report success with only part of a directory tree copied. A cross-filesystem move may leave a partially moved source tree.
- **Suggested fix**: Clear and check `errno` around enumeration, treat read/close failures as operation errors, and avoid returning success for a partial copy.
- **Verification**: S2-004: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)
- **Consolidation**: Same readdir error handling. S19 adjudication: High (S17-004 had been lowered to Medium); a copy can report success with children missing.

#### H-07 — Recursive Add and Clear replace unrelated permission bits

- **Findings**: [S17-007](findings/S17-data-loss.md)
- **Area / category**: Dialogs / Broken; effort M
- **Location**: `src/Properties.cpp:1557-1591,1772-1801`, `src/File.cpp:2695,2704-2801`
- **Impact**: Clearing one bit can also erase unrelated differences between children. For example, clearing group write on a `0775` folder can turn a `0600` child into `0755`. Only Set should assign an identical mode.
- **Suggested fix**: Pass the command and mask down and compute the result against each included item's own mode.
- **Verification**: S17-007: Confirmed (by `claude-opus-5.5`)

#### H-08 — Multi-file Properties applies the first file's mode and owner to every selected file even if nothing was changed

- **Findings**: [S11-003](findings/S11-dialogs.md)
- **Area / category**: Dialogs / Broken; effort M
- **Location**: `src/Properties.cpp:1637-1850` (`onCmdAcceptMult`, chown loop from ~1680, chmod from ~1765); constructor initialising `mode`/`cmd`.
- **Impact**: Opening Properties on a mixed selection and pressing Accept silently makes private files world-readable, makes data files executable, or removes the executable bit from scripts. As root, it also re-owns every file to the first file's owner. Non-owners get EPERM errors part-way through. The confirmation prompt describes it as "Apply permissions", so users reasonably expect nothing happens for unchanged controls.
- **Suggested fix**: Track which permission and owner controls the user changed and apply only those (as `ID_ADD`/`ID_CLEAR` semantics), or show a mixed state for the check boxes and skip chmod and chown when nothing changed.
- **Verification**: S11-003: Reproduced (mode); Confirmed High (rubber-duck; model identifier unavailable)

#### H-09 — A tab in a file name shifts the label fields, so operations target the wrong path

- **Findings**: [S3-006](findings/S3-file-list.md) (High), [S17-012](findings/S17-data-loss.md) (High)
- **Area / category**: File list / Broken; effort M
- **Location**: `src/FileList.cpp:8757-8766` (`FileList::listItems` label build), `src/FileList.cpp:6686` (`getItemFilename`), `src/FileList.cpp:6711` (`getItemPathname`), `src/FileList.cpp:6593-6606` (`fileequal`), `src/FileList.cpp:8193-8200` (old-item match); consumers such as `src/FilePanel.cpp:4934-4935,5039` (move to Trash) and `src/FilePanel.cpp:5407-5408,5550` (delete); the confirmation dialogs at `src/FilePanel.cpp:4872,5345` show the same resolved path
- **Also at**: S17-012: `src/FileList.cpp:8087,8113-8114,8757-8767,7246-7253,6691-6711`
- **Impact**: With `notes` and `notes<TAB>x` in one folder, selecting `notes<TAB>x` and choosing Delete or Move to Trash acts on `notes` (data loss on the wrong file). The confirmation dialog, on by default, shows the wrong path but does not prevent the operation once accepted; without a `notes` file, the operation fails on a non-existent path. The other columns are shifted one place right. Tabs in names are rare but legal and can come from archives, downloads or other tools.
- **Suggested fix**: Keep the real name (or path) in a `FileItem` member, as search results already do with `searchPath`, and use it in `getItemFilename`/`getItemPathname`/matching; also replace tabs in the displayed label.
- **Verification**: S3-006: Confirmed (by an independent rubber-duck reviewer; model identifier unavailable from task runtime); S17-012: Downgraded (by `claude-opus-5.5`: Critical to High; requires both a tab and an existing sibling named exactly like the prefix)
- **Consolidation**: Same tab-in-label parsing; S17 review matched S3's High.

#### H-10 — Inline rename reconstructs the wrong source for a drive Trash row

- **Findings**: [S4-008](findings/S4-file-panel.md)
- **Area / category**: File panel / Broken; effort M
- **Location**: `src/FilePanel.cpp:4724` (`onCmdInlineRename`)
- **Impact**: Renaming a drive item from the combined Trash fails if there is no corresponding home entry; if both have the same basename the home entry can be renamed instead.
- **Suggested fix**: Bind the edit to the stored source path at edit start, revalidate that identity before commit, and define the Trash rename policy in S4-023.
- **Verification**: S4-008: Confirmed (rubber-duck; model identifier unavailable)

#### H-11 — Paste without an operation header inherits the previous operation

- **Findings**: [S4-004](findings/S4-file-panel.md) (High), [S6-008](findings/S6-tree.md) (Medium)
- **Area / category**: File panel / Broken; effort S
- **Location**: `src/FilePanel.cpp:1812` (`onCmdPaste`)
- **Also at**: S6-008: `src/DirPanel.cpp:3887`, `onCmdPaste`
- **Impact**: A path list can move files when a copy was intended, or re-enter Paste rather than dispatch a transfer. Normal well-formed GNOME lists supply an explicit operation.
- **Suggested fix**: Parse into a fresh local result, reject missing/invalid operation headers or explicitly default to Copy; dispatch only a validated Copy or Move.
- **Verification**: S4-004: Confirmed (rubber-duck; model identifier unavailable)
- **Consolidation**: Same stale operation on headerless paste (S18 handoff). S17-014 is a separate trigger. S19 adjudication: High (S6-008 had been lowered to Medium); both panels dispatch Move instead of Copy.

#### H-12 — Single-stream compression ignores the chosen name and can remove the input

- **Findings**: [S4-015](findings/S4-file-panel.md) (High), [S17-016](findings/S17-data-loss.md) (Medium)
- **Area / category**: File panel / Broken; effort M
- **Location**: `src/FilePanel.cpp:8005` (`onCmdAddToArch`); decompression counterparts at 8209, 8386 and 8490
- **Also at**: S17-016: `src/FilePanel.cpp:7984-8017,8038-8070,8190-8225,8257-8269,8384-8403,8488-8507`
- **Impact**: “Add to Archive” can remove the original and report success without creating the chosen output. “Extract Here” can remove its input archive. The selected destination for extraction, when this handler is invoked with one, is not honored by these tools. This is not a claim that zstd deletes input by default.
- **Suggested fix**: For a single stream, preserve the source, write to the explicitly selected destination through a temporary file, and publish on success. Reject multiple sources for a single-stream output or offer a tar container.
- **Verification**: S4-015: Confirmed (rubber-duck; model identifier unavailable)
- **Consolidation**: Same single-stream command construction; zstd forced overwrite counted under S4-016. S19 adjudication: High (S17-016 had been lowered to Medium); the requested output is never produced.

#### H-13 — Restore passes its option as a byte count and changes the destination

- **Findings**: [S4-011](findings/S4-file-panel.md) (High), [S6-010](findings/S6-tree.md) (High), [S17-006](findings/S17-data-loss.md) (Medium)
- **Area / category**: File panel / Broken; effort S
- **Location**: `src/FilePanel.cpp:5238` (`onCmdFileRestore`)
- **Also at**: S6-010: `src/DirPanel.cpp:5114`, `onCmdDirRestore`; S17-006: `src/FilePanel.cpp:5238`, `src/DirPanel.cpp:5114`, `src/File.h:264-265`
- **Impact**: Restoring a deleted folder after its original folder has been recreated can put it *inside* the recreated folder instead of restoring/merging at the promised location.
- **Suggested fix**: Supply the restore flag in the correct argument position; prefer a named restore entry point so a boolean cannot silently bind to a size.
- **Verification**: S4-011: Confirmed (rubber-duck; model identifier unavailable); S6-010: Confirmed (by independent reviewer, model identifier unavailable)
- **Consolidation**: One argument error at two Restore call sites (S18 handoff). S19 adjudication: High (S17-006 had been lowered to Medium); the restored item lands at the wrong destination.

#### H-14 — Move to Trash proceeds even when restore metadata was not saved

- **Findings**: [S4-010](findings/S4-file-panel.md) (High), [S6-009](findings/S6-tree.md) (Medium), [S17-011](findings/S17-data-loss.md) (Medium), [S3-013](findings/S3-file-list.md) (Low)
- **Area / category**: File panel / Broken; effort M
- **Location**: `src/FilePanel.cpp:5007`, `src/FilePanel.cpp:5036` (`onCmdFileTrash`)
- **Also at**: S6-009: `src/DirPanel.cpp:4963`, `src/DirPanel.cpp:4998`, `onCmdDirTrash`; S17-011: `src/xfeutils.cpp:825-873`, `src/FilePanel.cpp:5003-5010,5032-5039`, `src/DirPanel.cpp:4959-4966,4994-5001`; S3-013: `src/FileList.cpp:2333-2346`, `src/FileList.cpp:2382-2395`
- **Impact**: An item can leave its original folder with no usable Restore information, or a failed move can leave orphan information. This is the ordinary Trash command, not just the drag fallback.
- **Suggested fix**: Reserve the name and persist a complete sidecar before moving. Abort on a metadata error; remove only the operation's sidecar if the payload did not move.
- **Verification**: S4-010: Confirmed (rubber-duck; model identifier unavailable)
- **Consolidation**: Shared Trash metadata writer and its callers (S17 comparison). S19 adjudication: High (S6-009 and S17-011 had been lowered to Medium); a Trash item without usable restore information is a wrong file-operation result.

#### H-15 — A search result can be redirected to a file that was not renamed

- **Findings**: [S4-009](findings/S4-file-panel.md) (High), [S17-013](findings/S17-data-loss.md) (Medium)
- **Area / category**: File panel / Broken; effort M
- **Location**: `src/FilePanel.cpp:4761` (`onCmdInlineRename`)
- **Also at**: S17-013: `src/FileSearch.cpp:1827-1834`, `src/FilePanel.cpp:4724-4734,4759-4776`
- **Impact**: After a failed, skipped or auto-numbered rename, the search row can point to an existing unrelated file. Subsequent actions use the replacement `searchPath`, not the original file.
- **Suggested fix**: Return an explicit outcome including the actual destination. Retarget the row only after a completed rename; preserve it on skip, cancel or error.
- **Verification**: S4-009: Confirmed (rubber-duck; model identifier unavailable)
- **Consolidation**: Same search-row update after an ambiguous rename result. S19 adjudication: High (S17-013 had been lowered to Medium); the row already points at the wrong file without a later deletion.

#### H-16 — New File does not create exclusively

- **Findings**: [S4-013](findings/S4-file-panel.md) (High), [S11-022](findings/S11-dialogs.md) (Low)
- **Area / category**: File panel / Broken; effort S
- **Location**: `src/FilePanel.cpp:6341` (`onCmdNewFile`)
- **Also at**: S11-022: `src/FileDialog.cpp:1167-1200`
- **Impact**: A concurrent creator can win the name between check and open and have its file truncated by “New File”. The later permission change is not tied to the created file either.
- **Suggested fix**: Create atomically with `O_CREAT | O_EXCL` and mode `0666` filtered by the process umask; report `EEXIST` and avoid reopening/chmod by path.
- **Verification**: S4-013: Downgraded from Critical (rubber-duck; model identifier unavailable)
- **Consolidation**: Same non-exclusive New File sequence (S18 handoff).

#### H-17 — Archive publication fallback can overwrite a concurrently created name

- **Findings**: [S2-012](findings/S2-file-operations.md)
- **Area / category**: File operations / Broken; effort M
- **Location**: `src/ArchiveDirectory.cpp:1266-1272` (`runExtraction`)
- **Impact**: On filesystems that require the fallback, extraction can silently destroy a destination created after the existence check, violating the no-overwrite behavior.
- **Suggested fix**: Preserve atomic no-replace semantics on the fallback path, or fail safely and route the item through the normal conflict handling.
- **Verification**: S2-012: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)

#### H-18 — Download keeps row numbers across the destination dialog

- **Findings**: [S4-006](findings/S4-file-panel.md)
- **Area / category**: File panel / Stability; effort S
- **Location**: `src/FilePanel.cpp:3173` (`onCmdMediaDownload`)
- **Impact**: If the media listing changes while choosing a destination, a different file can be queued or an invalidated row can terminate the application. This is conditional on a list change, not a claim that every download refreshes it.
- **Suggested fix**: Snapshot stable media path/name pairs before the dialog. Resolve each stored path's stream address on acceptance, skipping explicitly if no longer available.
- **Verification**: S4-006: Confirmed (rubber-duck; model identifier unavailable)

### Settings, theme and backup persistence (6)

#### H-19 — A missing or incompletely read source can be published and restored as a complete backup

- **Findings**: [S9-042](findings/S9-settings.md)
- **Area / category**: Settings / Broken; effort M
- **Location**: `src/ProfileBackup.cpp:165-172,187-204,229-246,265-276,382-403,420-465,526-551`
- **Impact**: An empty snapshot can displace the last real one. Restore can clear a populated profile and report success. In the second check the separate safety copy was recoverable; it was not a validation step.
- **Suggested fix**: Fail closed on a missing expected root, incomplete enumeration or missing members. Verify a complete snapshot before publishing/pruning and before displacing live entries. Distinguish intentional first-run emptiness from a missing or interrupted source.
- **Verification**: S9-042: Downgraded from Critical (rubber-duck; model identifier unavailable)

#### H-20 — Applying housekeeping exclusions inside installed scripts can lose files on restore

- **Findings**: [S9-043](findings/S9-settings.md)
- **Area / category**: Settings / Broken; effort S
- **Location**: `src/ProfileBackup.cpp:46-63,188-194,238-245,431-465`; `src/xfeutils.cpp:1508-1517`; `src/xfedefs.h:263`; `src/Preferences.cpp:2332-2333`
- **Impact**: The ordinary script's new version was in the safety copy. The file named `scripts/xferc_report` was missing from both backups and the restored folder, with no warning. Portable scripts live elsewhere.
- **Suggested fix**: Limit housekeeping exclusions to actual top-level working files, including a numeric suffix check where applicable. Either preserve installed scripts outside the replacement set or explicitly document and test complete backup and restore of that subtree.
- **Verification**: S9-043: Downgraded from Critical (rubber-duck; model identifier unavailable)

#### H-21 — Back Up Now permanently prunes to an unapplied retention count

- **Findings**: [S9-048](findings/S9-settings.md)
- **Area / category**: Settings / Conflict; effort S
- **Location**: `src/Preferences.cpp:1570-1585,2262,4708-4709,5262-5264`; `src/ProfileBackup.cpp:348-352,402,471-476,594-597`
- **Impact**: The explicit backup action also deletes both existing recovery points without confirming a retention change. Cancel leaves the preference at five but cannot undo those deletions.
- **Suggested fix**: Prune with the committed count. If the current spinner is meant to apply immediately, explicitly confirm the count reduction and pending removals before performing them.
- **Verification**: S9-048: Downgraded from Critical (rubber-duck; model identifier unavailable)

#### H-22 — Theme writer can report success for a library file its reader rejects

- **Findings**: [S9-022](findings/S9-settings.md)
- **Area / category**: Settings / Broken; effort M
- **Location**: `src/Preferences.cpp:182-189,207-219,270,5393-5403`; `src/Theme.cpp:247-255,272`; `src/ColorTools.cpp:553-563,647-669`
- **Impact**: A successful library save or export can produce an unusable theme. Overwriting a tracked file replaces the last readable version. The data is still in the file, but recovery requires manual intervention.
- **Suggested fix**: Share validation of the serialized representation across save/export/load. Reject unrepresentable drafts before replacing any file or support a compatible bounded multiline representation.
- **Verification**: S9-022: Confirmed (rubber-duck; model identifier unavailable)

#### H-23 — An equals sign in a gradient name makes a successfully saved theme unreadable

- **Findings**: [S10-025](findings/S10-theming.md)
- **Area / category**: Theming / Broken; effort S
- **Location**: `src/Theme.cpp:247-272,357-364`; `src/ThemeEditor.cpp:2939-2949,3842-3845`; `src/Preferences.cpp:215-219,263-280,563-566,2395-2426,2476-2506`.
- **Impact**: One short, ordinary preset name replaces the last readable version. The next Preferences instance omits the entire theme. The file is still present and manually repairable; there is no claim it was deleted.
- **Suggested fix**: Use the decoder's key rules when creating presets, and round-trip validate the whole candidate before overwriting or activating it. Report which name is invalid while the user can still change it.
- **Verification**: S10-025: Confirmed High (rubber-duck; model identifier unavailable)

#### H-24 — Edit current can reopen the old appearance under the newly saved theme's name

- **Findings**: [S10-001](findings/S10-theming.md)
- **Area / category**: Theming / Conflict; effort S
- **Location**: `src/ThemeEditor.cpp:3398-3401,3496-3528,3995-4003`; `src/Preferences.cpp:2501-2510`.
- **Impact**: In the same editor session, a user can save a theme, choose Edit current to make one further change, and overwrite that very theme with the pre-save appearance plus the new change. Reopening the entire editor first avoids it. No loss is alleged on merely opening Edit current.
- **Suggested fix**: Refresh the editor's current row from the successfully activated theme, or have Edit current request the current appearance directly from Preferences.
- **Verification**: S10-001: Confirmed High (rubber-duck; model identifier unavailable)

### Security boundaries (6)

#### H-25 — Places and Devices New Window interpolate an unquoted shell path

- **Findings**: [S6-001](findings/S6-tree.md)
- **Area / category**: Folder tree / Security; effort S
- **Location**: `src/DirPanel.cpp:1678`, `src/DirPanel.cpp:1788` (`onCmdOpenPlaceNewWindow`, `onCmdOpenMountNewWindow`)
- **Impact**: A space in a place/mount path changes the arguments. Shell metacharacters in a directory name are interpreted as command syntax with the application's privileges. A portable executable not on PATH may also fail to launch without an error in the parent.
- **Suggested fix**: Reuse the normal application-launch path with explicit arguments, the running executable and reported launch failures; do not interpolate a filesystem path into shell syntax.
- **Verification**: S6-001: Confirmed (by independent reviewer, model identifier unavailable)

#### H-26 — Printing interpolates a filename as shell syntax

- **Findings**: [S12-007](findings/S12-search-text-commands.md)
- **Area / category**: Editor (swfw) / Security; effort M
- **Location**: `src/WriteWindow.cpp:1987-2028`
- **Impact**: Ordinary spaces break printing; shell metacharacters in a document's filename are interpreted as commands with the editor's privileges.
- **Suggested fix**: Feed document bytes to the configured print command over a pipe, without placing the document path in shell syntax.
- **Verification**: S12-007: Confirmed (independent code-review; model identifier unavailable)

#### H-27 — Network login puts the password in a process argument

- **Findings**: [S4-001](findings/S4-file-panel.md)
- **Area / category**: File panel / Security; effort M
- **Location**: `src/FilePanel.cpp:1011`, 1030 (`resolveNetworkPath`), `src/FilePanel.cpp:752` (`networkRun`)
- **Impact**: Process observers with permission to see those arguments can see the password during a connection attempt. No credentials were collected or tested.
- **Suggested fix**: Start the helper with argument vectors and feed the secret through a private stdin pipe, or use the GIO/keyring APIs directly.
- **Verification**: S4-001: Confirmed (rubber-duck; model identifier unavailable)

#### H-28 — The portable deb's root-run `chown` can be redirected by the install user

- **Findings**: [S14-030](findings/S14-custom-actions-packaging-build.md)
- **Area / category**: Packaging, build and repository / Security; effort S
- **Location**: `packaging/deb-portable/debian/postinst:193-227` (`install_copy`, race at `:203-204`), `:31-54` (`as_user`, `detect_user`), `:106-136` (`check_parent`), `:234-248` (upgrade path)
- **Impact**: When the install user is not already an administrator (for example, an administrator installs over root SSH or `su -` while a standard user has the active desktop session, or an administrator authenticates a narrowly authorised `pkexec` install), that user can turn a fresh install, or a later upgrade or reinstall of the recorded copy, into ownership of a root-owned file of their choice, for example `/etc/passwd`. A file-change watch on a folder the user can write to is enough to try; how often the race is won was not tested. When the owner is already an administrator, nothing is gained.
- **Suggested fix**: Create the staging folder and do every operation on the user's tree as `INSTALL_USER` (`as_user mktemp -d …`), so root never changes ownership in a user-writable folder. A separate `chown -h` plus `stat` check is not a complete fix on its own. Privileged `/opt` handling needs protected ancestor folders or descriptor-relative operations that do not follow links. Correct the README's `/opt` description.
- **Verification**: S14-030: Code reading and the `chown` default shown above; Independent review: confirmed with changes; recommended High (not Critical, because installing for a user who is not root-equivalent is not shown to be a common workflow)

#### H-29 — Hostile HTTP chunk size makes `dechunk` loop forever and grow memory

- **Findings**: [S13-001](findings/S13-places-network-integration.md)
- **Area / category**: Places, network and desktop integration / Stability; effort S
- **Location**: `src/NetworkDiscovery.cpp:598-614`; callers `httpBody` `747-763`, `httpGet` `765`, `parseMetadataReply` `633`
- **Impact**: Any host on the local subnet can make `swordfish-network` allocate memory until `bad_alloc` or the system OOM killer stops it. Discovery and media browsing then fail. The 12 s helper deadline (`DEADLINE_MS` `312`, `run` `2036-2055`) and the GUI's 15 s and 60 s timeouts limit only wall time, not the allocation rate, so the machine can still come under memory pressure.
- **Suggested fix**: Reject sizes with `size > body.size() - position` (no addition), require `position` to move forward each iteration, cap the decoded size at `MAX_REPLY`, and add hostile-size cases to `tests/network-discovery-regression.cpp`.
- **Verification**: S13-001: Confirmed (by independent code-review, model identifier unavailable; Claude family)

#### H-30 — Exported file URIs can name a different path in another application

- **Findings**: [S8-011](findings/S8-fox-overrides.md)
- **Area / category**: FOX overrides / Broken; effort M
- **Location**: `src/foxhacks.cpp:3925` (`FXURL::encode`), `:3935`, `:3946`; `src/xfeutils.cpp:1726` (`xf_filetouri`)
- **Impact**: A receiving application can resolve a different file or directory, not merely an invalid URI. If that prefix exists, the receiving operation can use it instead of the selected source.
- **Suggested fix**: Use a dedicated file-path-to-URI conversion at the export boundary that escapes path components exactly once. Keep the separate registry and Trash encodings compatible.
- **Verification**: S8-011: Confirmed (rubber-duck; model identifier unavailable)

### Memory safety and crashes (10)

#### H-31 — Recursive path sizing can overrun caller buffers

- **Findings**: [S1-011](findings/S1-startup-core-utils.md)
- **Area / category**: Startup and core utilities / Stability; effort M
- **Location**: `src/xfeutils.cpp:1162` (`xf_pathsize`); callers at `src/Properties.cpp:2227,2259` and `src/XFileExplorer.cpp:6724,6728`
- **Impact**: Sizing or copying a deeply nested directory can write past the stack buffer and corrupt memory.
- **Suggested fix**: Replace the mutable fixed buffer with a dynamically sized path, or pass and enforce its capacity through every recursive call.
- **Verification**: S1-011: Confirmed High (S19 independent rubber-duck review; model identifier unavailable)

#### H-32 — Case-insensitive replacement can overwrite FXString storage

- **Findings**: [S1-012](findings/S1-startup-core-utils.md)
- **Area / category**: Startup and core utilities / Stability; effort M
- **Location**: `src/xfeutils.cpp:3371` (`xf_replacestring`) and `src/xfeutils.cpp:3413` (`xf_substitutecase`)
- **Impact**: A longer replacement during case-insensitive bulk rename can write beyond the string's allocation, corrupting the heap or crashing the application.
- **Suggested fix**: Build the result in a mutable, resizable string and perform each replacement through an operation that maintains its capacity.
- **Verification**: S1-012: Confirmed High (S19 independent rubber-duck review; model identifier unavailable)

#### H-33 — History writes use input length as the destination capacity

- **Findings**: [S4-014](findings/S4-file-panel.md) (High), [S5-001](findings/S5-main-window.md) (High), [S5-002](findings/S5-main-window.md) (Medium), [S11-010](findings/S11-dialogs.md) (Medium), [S13-018](findings/S13-places-network-integration.md) (Medium)
- **Area / category**: File panel / Stability; effort S
- **Location**: `src/FilePanel.cpp:6933` (`onCmdOpenWith`), `src/FilePanel.cpp:7010` (`onCmdItemFilter`)
- **Also at**: S5-001: `src/XFileExplorer.cpp:6457`, `onCmdRun`, `RunHistory`; S5-002: `src/XFileExplorer.cpp:3687`, `create`; S11-010: `src/FileDialog.cpp:1321`, `1276`, `src/FileDialog.cpp:31`; S13-018: `src/ConnectDialog.cpp:243-280`, `263`, `276`
- **Impact**: A long command or filter can overwrite other history data or corrupt process memory. No overflow or exploit was exercised.
- **Suggested fix**: Bound each copy by the destination row size and handle overlength input explicitly, or store history as strings. Apply the same rule to history restoration in S5.
- **Verification**: S4-014: Confirmed (rubber-duck; model identifier unavailable); S5-001: Confirmed (rubber-duck; model identifier unavailable)
- **Consolidation**: One fixed-row history representation; entry points listed in S18 handoff. S13-027 stays separate. The S4 impact predates S13-018, whose Xvfb probe showed a 300-character server name overrunning its 256-byte row into the next row (`strlen(row0)=266`).

#### H-34 — A native colour paste frees the colour value instead of the returned buffer

- **Findings**: [S10-011](findings/S10-theming.md)
- **Area / category**: Theming / Stability; effort S
- **Location**: `src/ColorSelector.cpp:595-615` (`ColorWell::onMiddleBtnRelease`).
- **Impact**: An ordinary native-colour selection can cause an invalid free during middle-button paste and terminate the application. This is a static ownership finding, not a reported runtime crash or an exploit claim.
- **Suggested fix**: Release the returned buffer, preferably through the same validated decoder/owner as drag-and-drop.
- **Verification**: S10-011: Confirmed High (rubber-duck; model identifier unavailable)

#### H-35 — "Launch Swordfish as root" in a swfw file chooser dereferences a NULL main window

- **Findings**: [S11-001](findings/S11-dialogs.md) (High), [S17-018](findings/S17-data-loss.md) (Medium)
- **Area / category**: Dialogs / Broken; effort S
- **Location**: `src/MessageBox.cpp:384-413`; `src/XFileWrite.cpp:42`; `src/FileDialog.cpp:1108,1113,1179,1184,1198,1203`; `src/Makefile.am` (`swfw_SOURCES` contains both `MessageBox.cpp` and `FileDialog.cpp`).
- **Also at**: S17-018: `src/FileDialog.cpp:1102-1114,1175-1185`, `src/MessageBox.cpp:281-292,384-397`
- **Impact**: Any user of Swordfish Write who hits a permission error in the file chooser and clicks the root button kills the editor, and any unsaved text is lost. This corrects the S0 note that swfw never uses `BOX_OK_SU`.
- **Suggested fix**: In swfw, do not offer the root button (use `BOX_OK` when no `XFileExplorer` exists), or make `onCmdSu` fall back to the current directory when `mainWindow` is NULL.
- **Verification**: S11-001: Reproduced (gdb backtrace); Confirmed High (rubber-duck; model identifier unavailable)
- **Consolidation**: Same swfw chooser crash; S11-001 has the gdb reproduction. S19 adjudication: High (S17-018 had been lowered to Medium); the crash is reproduced.

#### H-36 — Closing the last startup-created editor leaves a dangling SIGCHLD target

- **Findings**: [S12-011](findings/S12-search-text-commands.md)
- **Area / category**: Editor (swfw) / Stability; effort S
- **Location**: `src/XFileWrite.cpp:379-423`; `src/WriteWindow.cpp:1129-1151,1655-1667,1893-1905`
- **Impact**: With another editor window still open, a later child exit can crash the editor and lose that window's unsaved edits.
- **Suggested fix**: Own the SIGCHLD handler on the application, whose lifetime encloses all document windows, rather than on a replaceable document.
- **Verification**: S12-011: Confirmed (independent code-review; model identifier unavailable)

#### H-37 — Drag-hover timeout dereferences an absent row

- **Findings**: [S6-017](findings/S6-tree.md)
- **Area / category**: Folder tree / Stability; effort S
- **Location**: `src/DirList.cpp:285` (`onExpandTimer`)
- **Impact**: A pending drag expansion that no longer has a row under the cursor crashes instead of cancelling. The probe deliberately exercises this callback state; it is not an end-to-end physical drag reproduction.
- **Suggested fix**: Validate the current hit before accessing it and stop the expansion timer when no eligible directory remains.
- **Verification**: S6-017: Confirmed (by independent reviewer, model identifier unavailable)

#### H-38 — Out-of-range stored scale can leave a zero divisor in menu painting

- **Findings**: [S8-019](findings/S8-fox-overrides.md)
- **Area / category**: FOX overrides / Stability; effort S
- **Location**: `src/moderncontrols.cpp:2682` (`FXMenuRadio::onPaint`), `:2840` (`FXMenuCheck::onPaint`); `src/main.cpp:581-582`, `src/XFileWrite.cpp:279-280`
- **Impact**: With an out-of-range profile, displaying a menu such as View (`src/XFileExplorer.cpp:2202`, `:2212`) can terminate the process. This is not a failure of the normal 60% minimum.
- **Suggested fix**: Validate the stored scale once at each startup using the same supported range, guarantee a positive integer scale and share the conversion with the worker (`src/Transfer.cpp:797`).
- **Verification**: S8-019: Confirmed (rubber-duck; model identifier unavailable)

#### H-39 — Combo box context menus outlive their combo box

- **Findings**: [S8-023](findings/S8-fox-overrides.md)
- **Area / category**: FOX overrides / Stability; effort S
- **Location**: `src/ComboBox.cpp:897-923` (`ComboBox::onCmdPopupMenu`), `:886-893` (destructor), `src/ComboBox.h:51`
- **Impact**: Each right-click leaks a menu and its X windows for the rest of the session. After a right-click in any closed dialog's combo field, the next application-wide forced refresh updates a menu command whose target is freed memory, which can crash the file manager during a later delete, overwrite prompt, delayed progress window or tab drag.
- **Suggested fix**: Allocate `popupmenu` only when it is null, reuse it for each popup, and delete it in the destructor. Deleting it in the destructor alone would still leak every overwritten menu. Separately, drop the dead `:902` call.
- **Verification**: S8-023: Confirmed (rubber-duck; model identifier unavailable)

#### H-40 — Worker-thread creation failures escape archive UI paths

- **Findings**: [S2-014](findings/S2-file-operations.md)
- **Area / category**: File operations / Stability; effort S
- **Location**: `src/ArchiveDirectory.cpp:858-869` (`startJob`); `1593-1605` (`ArchiveProgress::begin`)
- **Impact**: If the system cannot create a thread, the application can terminate; the extraction staging directory can also be left behind.
- **Suggested fix**: Catch thread-start failures, restore the archive state or remove the staging directory, and report the failure through the existing UI error path.
- **Verification**: S2-014: Confirmed (by independent rubber-duck reviewer; model identifier unavailable from task runtime)

### Hangs and unbounded resource use (6)

#### H-41 — Expand Tree follows symlink cycles with no visited-set or limit

- **Findings**: [S6-025](findings/S6-tree.md)
- **Area / category**: Folder tree / Stability; effort M
- **Location**: `src/DirPanel.cpp:3302`, `src/DirPanel.cpp:3329`, `src/DirPanel.cpp:3376` (`exploreUp`, `exploreDown`, `onExpandTree`); `src/DirList.cpp:2022-2032`, `2069-2073` (`listChildItems` symlink and folder-flag handling); `src/DirList.h:64` (new items default to `HASITEMS`)
- **Impact**: Expand Tree on a folder whose subtree contains such links freezes the whole application and exhausts memory. Reachable only through the explicit Expand Tree command.
- **Suggested fix**: Track visited `st_dev/st_ino` pairs (or skip symlinked folders), cap depth, and make the walk an explicit-worklist, cancellable or incremental operation.
- **Verification**: S6-025: Confirmed (by independent reviewer, model identifier unavailable)

#### H-42 — Closing a legacy archive mount can block the GUI for ten minutes

- **Findings**: [S4-018](findings/S4-file-panel.md)
- **Area / category**: File panel / Stability; effort M
- **Location**: `src/FilePanel.cpp:9217` (`onCmdArchiveClose`)
- **Impact**: While a legacy archive saves, both panes and the rest of the window can become unresponsive. The acceptance of legacy mounts is intentional; the synchronous wait is not required for save verification.
- **Suggested fix**: Use a FOX timeout to poll completion with a deadline, preserve the verification step, and avoid changing the parent's working directory.
- **Verification**: S4-018: Confirmed (rubber-duck; model identifier unavailable)

#### H-43 — Opening Preferences can wait indefinitely on a non-file theme entry

- **Findings**: [S9-006](findings/S9-settings.md)
- **Area / category**: Settings / Stability; effort S
- **Location**: `src/Preferences.cpp:166-168,534-563,1114`; `src/xfeutils.cpp:2231-2254`
- **Impact**: A special entry in a copied theme folder can hang the GUI even when opening System Integration, without selecting that theme.
- **Suggested fix**: Require a regular file for the canonical path and all other load paths; open without waiting on a pipe and check the opened file's type before reading. Log and skip unsuitable entries.
- **Verification**: S9-006: Confirmed (rubber-duck; model identifier unavailable)

#### H-44 — A stalled incremental clipboard transfer is accepted as a complete paste

- **Findings**: [S8-003](findings/S8-fox-overrides.md)
- **Area / category**: FOX overrides / Broken; effort M
- **Location**: `src/foxhacks.cpp:1817` (`fxrecvdata`), `:1753-1769`, `:1842-1877`, `:1904-1905`, `:1932`
- **Impact**: A large copy or cut from a busy external owner can dispatch a file operation on just the prefix of the selection, potentially including an incomplete last pathname. This is distinct from a timeout before any data arrives, or a same-process paste.
- **Suggested fix**: Track successful completion separately from the byte count. On timeout, read or allocation failure, discard the entire buffer, zero the length and report the failed transfer rather than dispatch it.
- **Verification**: S8-003: Confirmed (rubber-duck; model identifier unavailable)

#### H-45 — Captured command stderr can consume unbounded temporary storage

- **Findings**: [S1-019](findings/S1-startup-core-utils.md)
- **Area / category**: Startup and core utilities / Stability; effort M
- **Location**: `src/startupnotification.cpp:54-71,109-114`
- **Impact**: A noisy or long-running child can exhaust the temporary filesystem; subsequent launches and unrelated programs can fail for lack of space.
- **Suggested fix**: Capture stderr through a bounded, actively drained channel and discard or truncate output beyond the diagnostic limit; provide an explicit fallback if capture setup fails.
- **Verification**: S1-019: Confirmed High (S19 independent rubber-duck review; model identifier unavailable)

#### H-46 — Thumbnails view leaks the FileItems it hides

- **Findings**: [S3-007](findings/S3-file-list.md)
- **Area / category**: File list / Stability; effort S
- **Location**: `src/FileList.cpp:8807-8826` (`FileList::listItems` thumbnail filter), `src/FileList.cpp:6081-6082` (`setDirectory`), `src/FileList.cpp:1281-1282` (destructor); `src/IconList.cpp:6022-6038` (`IconList::clearItems`)
- **Impact**: In the Thumbnails view, every directory change leaks every hidden (non-previewable) file's item, icon copies and X pixmaps. Browsing large folders of non-image files in that view grows client and X server memory without limit until the app exits. Not measured.
- **Suggested fix**: Delete chain items that are not in `items[]` before `clearItems()` in `setDirectory` and in the destructor (or keep hidden items in a separate owned list).
- **Verification**: S3-007: Confirmed (by an independent rubber-duck reviewer; model identifier unavailable from task runtime)

## 6. Verification and rating reconciliation

### Verification status of every Critical and High issue

All 57 consolidated Critical/High issues have at least one independent
review verdict recorded in their stage file (`Confirmed`, `Downgraded` to the
current rating, or reproduced and confirmed). None is `Disputed`. Reviewer
model identifiers were mostly unavailable from the task runtime; S17 used
`claude-opus-5.5`. Isolated runtime probes or reproductions on the frozen
source back 19 of them: C-01, C-02, C-04, C-05,
C-06, C-08, C-10, H-08 (mode part), H-12 (command
semantics only), H-19, H-23, H-29, H-33 (through
S13-018), H-35, H-36, H-37, H-41, H-43 (bounded wait
only) and H-44. The others rest on code evidence checked by the
reviewer; H-26, for example, states that no shell probe was run.

S19 found one gap. The S1 session log reports that three Highs were kept
after review, but the S1 file recorded only the S1-013 downgrade. An
independent S19 review confirmed all three as High and corrected their line
references. The verdicts are now in
[S1-startup-core-utils.md](findings/S1-startup-core-utils.md):

| Issue | Finding | S19 verdict |
|---|---|---|
| H-31 | S1-011 | Confirmed High; the unchecked write is `src/xfeutils.cpp:1226`, before `lstat` can reject the path |
| H-32 | S1-012 | Confirmed High; reached by the live rename preview (`src/RenameDialog.cpp:1796-1806`) |
| H-45 | S1-019 | Confirmed High; reached by ordinary associated-file launches (`src/FilePanel.cpp:2410-2412`) |

### Reconciled ratings

S17 deliberately reread data-loss code without the earlier reports, so some
defects have two reviewed ratings. A separate S19 reviewer (rubber-duck;
model identifier unavailable) received only the finding texts and baseline
code and decided one rating per defect. In every group it kept the higher
rating; each defect was confirmed as real at the baseline.

| Issue | Findings and earlier ratings | S19 rating | Reason |
|---|---|---|---|
| C-07 | S4-016 Critical; S17-015 High | Critical | Re-extracting over edited files overwrites them (`unzip -o`, `src/FilePanel.cpp:8227-8269`) |
| C-02 | S12-003 Critical; S17-021 High | Critical | Retaining the buffer does not preserve the disk version, and C-01 can discard the buffer |
| C-06 | S12-004 Critical; S17-022 High | Critical | Edit and Save after a wrapped or short load discards the unread suffix |
| H-06 | S2-004 High; S17-004 Medium | High | Copy reports success with children missing |
| H-13 | S4-011, S6-010 High; S17-006 Medium | High | Wrong destination for a file operation, even though contents survive |
| H-15 | S4-009 High; S17-013 Medium | High | Row already points at the wrong file, without assuming a later delete |
| H-12 | S4-015 High; S17-016 Medium | High | The requested output is never produced |
| H-35 | S11-001 High; S17-018 Medium | High | Reproduced crash in a less common workflow |
| H-14 | S4-010 High; S6-009, S17-011 Medium | High | Trash item without usable restore information |
| H-11 | S4-004 High; S6-008 Medium | High | Both panels dispatch Move instead of Copy |

Stage files keep their original ratings and verdicts; this report is the
consolidated rating of record.

## 7. Themes across the codebase

These themes group issues that share a cause or would share a fix. They
are input for the action plan, not extra findings. Issue lists are
representative, not exhaustive; the tables in sections 11 and 12 are
complete.

1. **Editor save, load and replace are not failure-safe.** C-01,
   C-02, C-03, C-04, C-05, C-06, plus H-36,
   H-26, M-002, M-003 and M-197. Simpler shape: keep the
   original until the new content is fully written and closed, then replace
   it; refuse a load whose size cannot be represented or whose read is
   short; make a failed save veto close and replace; build replacements from
   the live text. No test executes the editor (M-205).
2. **File transfer ignores some errors and replaces the wrong object.**
   H-03, H-05, H-06, H-01, H-02, H-04, M-007,
   M-006, M-008, H-07, M-013. Shape: check every `readdir`,
   write and `close` result before reporting success or removing a source;
   resolve the replace target with `lstat` and refuse a target that
   contains the source.
3. **Trash and Restore are not transactions.** H-14, H-13,
   M-028, H-10, M-202, L-023, L-159, M-024. Shape: do not
   move an item unless its restore record was written and closed; give
   Restore a named entry point instead of positional booleans; read
   names and dates from the metadata, not from display suffixes.
4. **Archive commands are built as shell text and trust external tools.**
   C-07, H-12, C-11, H-17, H-40, H-42, M-159,
   M-012. Shape: extract into a staging folder and resolve conflicts
   through the existing conflict dialog; pass explicit output names; verify
   package identity from package metadata before removal.
5. **Settings, theme and backup files are written without round-trip
   checks.** C-08, C-09, C-10, H-22, H-23, H-24,
   M-088, M-087, M-141, M-143, M-154, M-157,
   M-144; backups H-19, H-20, H-21, M-111, M-112,
   M-115, M-116, M-117, M-118. Shape: one theme serializer
   (the public one is unused, L-096), write to a temporary file and
   rename, then re-read and compare before reporting success; prune backups
   only after the new one is verified.
6. **Close, Escape and Cancel bypass rollback.** C-10, M-095,
   M-096, M-105, M-004, M-161, M-175, M-131,
   M-001. Shape: route window-manager close and Escape through the
   dialog's own cancel path in `DialogBox`.
7. **Fixed-size buffers and in-place C string edits.** H-31, H-32,
   H-33 (eight restored histories plus the interactive history writers), M-080,
   M-187. Shape: `FXString` or bounded copies that use the destination
   size; one bounded history type.
8. **Shell strings, credentials and privilege boundaries.** H-25,
   H-26, M-173, M-176, H-27, C-11, H-28,
   H-29, M-201, M-048, M-185, M-174, L-136. Shape:
   execute argument vectors without a shell, keep secrets out of `argv`,
   and do root-owned file work only on paths the installer created.
9. **Shared clipboard state is duplicated between panel and tree.**
   M-021, H-11, M-025, M-054, M-049, H-44, M-074,
   M-075, H-30, M-059. Shape (S18 handoff): one immutable
   paths-plus-operation value and one encoder per target, shared by both
   panels.
10. **Blocking work and repeated scans on the GUI thread.** M-195,
    M-196, M-042, M-031, M-032, M-052, M-060, M-178,
    M-158, M-166, M-191, M-113, M-121, M-153,
    M-156; repeated work M-061, M-167, M-062, M-026,
    M-193, M-063, M-078, M-085, M-160, M-072. Only the
    bookmark lookup count (M-061) and a few bounded waits were measured;
    no timing claims are made for the rest.
11. **Widget and object lifetime.** H-39, M-053, M-033, M-020,
    M-051, H-37, M-190, H-46, M-194, M-057. Shape: the
    existing registered-and-deleted popup pattern in the file pane (S18
    handoff) and explicit ownership for detached menus.
12. **Child processes and signals.** M-043, H-36, M-044,
    M-162, M-163, H-45. Shape: reap only owned children, pass
    the working directory to the child instead of changing the parent's,
    and drain captured output through bounded pipes.
13. **Duplicated code and the editor link boundary.** The S18 handoff lists
    53 cross-file clone runs of 18+ lines. The panel and tree clipboard,
    Restore, New File and history code should share one implementation each
    (M-046). The editor links dialog code that assumes the file manager
    (H-35, M-146); use owner messages, not more linked code.
14. **Tests and build reliability.** M-213 (release configure disables
    assertions while runners still pass), M-203 (runners link stale
    objects), M-205 (no tests for the editor, package commands, backup
    and several dialogs), M-204, M-206, M-211 (tracked
    `configure` fails on a fresh checkout), M-212 (429 untranslatable
    messages).

## 8. Proposed order for the action plan

A proposal for discussion; the plan itself must be agreed with the user
before any fix starts.

0. **Make verification trustworthy first** (small): M-203, M-213,
   M-211. Without them a fix can be "verified" against stale objects or
   with assertions compiled out.
1. **All Critical issues**, editor first: C-01 to C-06 as one
   change with new editor regression tests, then C-07, C-11, and
   C-08/C-09/C-10 together in the theme registry.
2. **High file-operation issues** (section 5, first group), grouped by
   themes 2-4 so that `File.cpp`, Trash and archive changes each get one
   review and one regression pass.
3. **High memory-safety, crash and security issues** (themes 7, 8, 11).
4. **High persistence, hang and resource issues.**
5. **Medium issues by theme**, starting with themes 6, 9 and 10, which
   remove the most duplicated or blocking code at once.
6. **Low and Info issues** as file-by-file cleanup batches, done in the
   same pass as larger changes to the same file where possible.

Each step should follow the existing project rules: surgical changes,
`make -C src clean` after header changes, a focused regression for each
fixed defect, and screenshot review for UI changes.

**Decision approved: retire the editor.** The retirement condition in
`PROJECT-HISTORY.md` (root-mode editing through
`swordfish-open` tested first) was met on the tested RC1 system with
FeatherPad as the default. Pluma, Mousepad and Geany also saved the file
when selected explicitly. The file remained owned by `root` after saves
with each graphical editor. Duplicate-tab and reload behaviour belonged
to the editors, not Swordfish FM. The **Edit With** custom command
`x-terminal-emulator -e nano` also opened the file in nano; a save was not
reported for that test. See the [root-edit results](S19-root-edit-test.md#results).
Retiring `swfw` removes C-01 to C-06, H-26, H-35, H-36 and its Medium and
Low issues by deleting the audited editor code. The required saved-setting
migration and build, UI and documentation cleanup are part of the approved
retirement work. This report continues to rate the frozen audit baseline;
the findings remain accurate for that revision.

## 9. Corrections to earlier reports

- **S1 verification gap:** S1-011, S1-012 and S1-019 now record their
  independent verdicts (section 6).
- **Reconciled ratings:** where S17 and an earlier stage rated the same
  defect differently, section 6 is the rating of record.
- **swfw root button:** the S0 note that the editor never uses
  `BOX_OK_SU` is obsolete; H-35 reproduced the crash (S18 handoff).
- **S13-012:** `downloadsPending` has **no production caller**, not no
  caller; tests use it (`tests/folder-expansion-regression.cpp:2511-2513`).
  The quit-path finding stands.
- **S15-008:** the eight `libsn` objects are compiled once and linked into
  two executables, not compiled twice (`src/Makefile.in:165-172`, S18
  handoff). The vendoring and dependency points stand.
- **S0 linker and root-file inventories are leads, not deletion lists.**
  `SearchEngine::matchName` is used by tests, and the old icon source ZIP
  is kept at the user's request (`PROJECT-HISTORY.md:5428`).

## 10. Evidence limits

- Most findings are from reading code. Runtime evidence was limited to
  isolated probes on the frozen source, listed in each finding; S0 ran
  every runnable regression runner once on the baseline, and later stages
  did not rerun the suite (protocol decision).
- The `portable-deb` and `command-link` runners were not run (protocol
  decision); S14 and S16 read their code.
- After provider blocks in S7 and S8, later probes avoided `LD_PRELOAD`
  and raw X clients; findings that needed those techniques cite code
  lines instead (protocol section on provider blocks).
- Reviewer model identifiers were mostly unavailable from the task runtime.
- No performance timing was measured in the GUI; Speed findings state
  costs as operation counts or code paths.
- Line references are to `69b03c20`; some findings' reviewers corrected
  line numbers, recorded in the finding text.
- A supplemental Low finding, [S19-FU-001](findings/S19-post-report.md),
  was recorded after consolidation from narrow-window screenshot testing.
  It is separate from the 470 baseline-issue totals and assigned to WP-16
  in the [fix plan](FIX-PLAN.md).

## 11. Medium issues (213)


#### Editor (swfw) (5)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-001 | Cancelling Write's font chooser still saves the window configuration | [S9-070](findings/S9-settings.md) | Broken | S |
| M-002 | Print ignores unsaved edits and has no useful job failure reporting | [S12-008](findings/S12-search-text-commands.md) | Broken | M |
| M-003 | Undo memory accounting omits inserted text | [S12-009](findings/S12-search-text-commands.md) | Stability | S |
| M-004 | Closing Write Preferences with the title-bar X bypasses rollback | [S12-021](findings/S12-search-text-commands.md) | Broken | S |
| M-005 | Write loads and validates icons belonging only to the file manager | [S18-005](findings/S18-cross-cutting.md) | Speed | M |

#### File operations (10)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-006 | Copying a directory leaves an added owner-write permission | [S2-003](findings/S2-file-operations.md) | Broken | S |
| M-007 | Symlink replacement deletes the old destination before creating the link | [S2-005](findings/S2-file-operations.md) | Broken | M |
| M-008 | Recursive ownership and permission changes hide enumeration errors | [S2-006](findings/S2-file-operations.md) | Broken | S |
| M-009 | File deletion keeps directory-mode progress suppression globally | [S2-007](findings/S2-file-operations.md) (Low), [S17-005](findings/S17-data-loss.md) (Medium) | Broken | S |
| M-010 | Transfer request size is checked after serialization | [S2-009](findings/S2-file-operations.md) | Stability | S |
| M-011 | JAR classification captures an unbounded manifest synchronously | [S2-010](findings/S2-file-operations.md) | Stability | M |
| M-012 | Archive freshness checks miss same-size rewrites with restored mtime | [S2-013](findings/S2-file-operations.md) | Broken | S |
| M-013 | Cancellation does not stop archive publication or conflict handling | [S2-015](findings/S2-file-operations.md) | Broken | M |
| M-014 | Choosing Rename to keep both still blocks Undo | [S17-009](findings/S17-data-loss.md) | Broken | M |
| M-015 | Edit a Copy can open the pre-existing file after Cancel | [S17-017](findings/S17-data-loss.md) | Broken | M |

#### File list (4)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-016 | Header column menu in Trash edits the normal layout with Trash check marks | [S3-001](findings/S3-file-list.md) | Broken | S |
| M-017 | Minimise/restore detection uses function statics shared by every file list | [S3-008](findings/S3-file-list.md) | Broken | S |
| M-018 | Drag-and-drop "restore directory" pollutes history and can navigate a server listing away | [S3-009](findings/S3-file-list.md) | Broken | S |
| M-019 | Right-clicking an unselected item adds it to the selection the context menu acts on | [S3-010](findings/S3-file-list.md) | Conflict | S |

#### File panel (18)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-020 | Panel destruction deletes non-owning links and an already-owned child | [S4-002](findings/S4-file-panel.md) | Stability | S |
| M-021 | Requesting one clipboard format changes what other formats return | [S4-003](findings/S4-file-panel.md) (Medium), [S6-006](findings/S6-tree.md) (Medium) | Conflict | S |
| M-022 | Single click does not implement archive-folder activation | [S4-005](findings/S4-file-panel.md) | Conflict | M |
| M-023 | Paste chooses the focused row instead of the selected destination | [S4-007](findings/S4-file-panel.md) | Broken | S |
| M-024 | Cancelling Restore can leave periodic refresh disabled | [S4-012](findings/S4-file-panel.md) | Broken | S |
| M-025 | Copy Path can leave Paste disabled after another app copies files | [S4-019](findings/S4-file-panel.md) (Medium), [S6-011](findings/S6-tree.md) (Medium) | Conflict | S |
| M-026 | Status updates repeatedly walk and format the entire selection | [S4-020](findings/S4-file-panel.md) | Speed | M |
| M-027 | The filter shortcut splits one operation across two panes | [S4-022](findings/S4-file-panel.md) | Broken | S |
| M-028 | Renaming a top-level item in Trash loses its restore information | [S4-023](findings/S4-file-panel.md) (Medium), [S6-024](findings/S6-tree.md) (Medium) | Broken | M |
| M-029 | Mixed-association View discards the resolved archive-member paths | [S4-025](findings/S4-file-panel.md) | Broken | M |
| M-030 | Bulk rename reports directory read failures as empty or partial input | [S4-026](findings/S4-file-panel.md) | Broken | S |
| M-031 | Script submenus recursively rescan directories on the UI thread | [S4-027](findings/S4-file-panel.md) | Speed | M |
| M-032 | Network connection timeouts still block the whole window | [S4-028](findings/S4-file-panel.md) | Speed | M |
| M-033 | Each local context menu leaves its Folder Sizes submenu behind | [S4-030](findings/S4-file-panel.md) | Stability | S |
| M-034 | Panel Refresh scans the wrong directory first and does nothing at root | [S4-031](findings/S4-file-panel.md) | Broken | S |
| M-035 | Open With can leave the wait cursor active after opening an archive member | [S4-032](findings/S4-file-panel.md) | Broken | S |
| M-036 | Paste button updates fetch clipboard contents and stat paths repeatedly | [S4-033](findings/S4-file-panel.md) | Speed | M |
| M-037 | Compare Sizes traverses selected directories twice and hides read errors | [S4-034](findings/S4-file-panel.md) | Speed | M |

#### Main window (13)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-038 | Startup crashes when a shown toolbar is missing from every dock list | [S5-003](findings/S5-main-window.md) | Broken | S |
| M-039 | Duplicate dock-list entries create a second toolbar and leak the first | [S5-004](findings/S5-main-window.md) | Broken | S |
| M-040 | Toolbar galley save logic is inconsistent between docks | [S5-005](findings/S5-main-window.md) | Broken | M |
| M-041 | Back/Forward history menus use the de-duplicated index on the raw history | [S5-006](findings/S5-main-window.md) | Broken | S |
| M-042 | startAutomounter blocks the GUI thread for up to 10 seconds | [S5-007](findings/S5-main-window.md) | Speed | M |
| M-043 | SIGCHLD harvest reaps with `waitpid(-1)` | [S5-009](findings/S5-main-window.md) | Conflict | M |
| M-044 | Run command changes the process working directory and can leave it changed | [S5-010](findings/S5-main-window.md) (Low), [S6-005](findings/S6-tree.md) (Medium) | Broken | S |
| M-045 | Bookmark add accepts names and icon paths containing `;` | [S5-022](findings/S5-main-window.md) | Broken | S |
| M-046 | Repeated code to collapse (sort functions, toolbars, history) | [S5-026](findings/S5-main-window.md) | Simplify | M |
| M-047 | The window left open after a failed restart has inconsistent save behavior | [S9-050](findings/S9-settings.md) | Conflict | M |
| M-048 | Portable sudo keeps the root session inside the password window; closing it kills root Swordfish | [S15-002](findings/S15-vendored-code.md) | Broken | S |
| M-049 | Adding a cut selection can turn a prior Copy into Move | [S17-014](findings/S17-data-loss.md) | Conflict | M |
| M-050 | Root-window launch errors leave the busy cursor active | [S17-024](findings/S17-data-loss.md) (Medium), [S11-014](findings/S11-dialogs.md) (Medium), [S5-011](findings/S5-main-window.md) (Low) | Broken | S |

#### Folder tree (12)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-051 | Explicit panel destruction deletes the status label twice | [S6-002](findings/S6-tree.md) | Stability | S |
| M-052 | A 250 ms sidebar refresh synchronously probes every bookmark | [S6-003](findings/S6-tree.md) | Speed | M |
| M-053 | Context-menu panes accumulate for the lifetime of the application | [S6-004](findings/S6-tree.md) | Stability | S |
| M-054 | Tree Copy truncates two characters when first requested as text | [S6-007](findings/S6-tree.md) | Broken | S |
| M-055 | The free-space display treats directory mtime as filesystem capacity | [S6-012](findings/S6-tree.md) | Broken | S |
| M-056 | Unguarded tree-zoom commands have Linux-only definitions | [S6-013](findings/S6-tree.md) | Conflict | S |
| M-057 | The tree API casts real items to an unrelated phantom sibling class | [S6-015](findings/S6-tree.md) | Stability | M |
| M-058 | A previously empty collapsed folder never regains its expand marker | [S6-018](findings/S6-tree.md) | Broken | S |
| M-059 | Tree Link Here uses an obsolete, undecoded URI parser | [S6-020](findings/S6-tree.md) | Broken | S |
| M-060 | Tree hover and navigation bypass the nonblocking remote loader | [S6-021](findings/S6-tree.md) | Speed | M |
| M-061 | An unchanged bookmark sidebar does quadratic name lookups per refresh | [S18-001](findings/S18-cross-cutting.md) | Speed | S |
| M-062 | The folder tree rereads the same mount table inside its node loop | [S18-003](findings/S18-cross-cutting.md) | Speed | M |

#### Custom widgets (9)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-063 | Every detailed-row repaint re-renders its icon | [S7-003](findings/S7-widgets.md) | Speed | M |
| M-064 | Bulk selection assumes row zero is always a parent folder | [S7-004](findings/S7-widgets.md) | Broken | S |
| M-065 | Type-to-find rejects non-ASCII input | [S7-005](findings/S7-widgets.md) | Broken | M |
| M-066 | File-dialog Columns arrangement performs the Rows action | [S7-006](findings/S7-widgets.md) | Broken | S |
| M-067 | Sorting moves the current item but not the selection anchor | [S7-007](findings/S7-widgets.md) | Broken | S |
| M-068 | Reused rows keep a stale symbolic-link badge | [S7-008](findings/S7-widgets.md) | Broken | S |
| M-069 | Selectable labels do not implement Ctrl+C | [S7-011](findings/S7-widgets.md) | Broken | S |
| M-070 | Theme tile validation can block indefinitely on a FIFO | [S7-012](findings/S7-widgets.md) | Stability | S |
| M-071 | Theme refresh alternates tab font weights when tab zero is active | [S7-013](findings/S7-widgets.md) | Broken | S |

#### FOX overrides (15)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-072 | Idle portable windows wait on writers and rehash the profile every second | [S8-001](findings/S8-fox-overrides.md) | Speed | M |
| M-073 | Only the watched registry checks for close errors | [S8-002](findings/S8-fox-overrides.md) | Broken | S |
| M-074 | Selection waits can consume the wrong reply or an unrelated window update | [S8-004](findings/S8-fox-overrides.md) | Conflict | M |
| M-075 | A late selection-clear event drops the new owner's offered types | [S8-005](findings/S8-fox-overrides.md) | Conflict | S |
| M-076 | Extra mouse buttons reuse the last FOX event selector | [S8-006](findings/S8-fox-overrides.md) | Broken | S |
| M-077 | The combo-list key workaround dispatches to every composite's first child | [S8-007](findings/S8-fox-overrides.md) | Conflict | M |
| M-078 | List row and menu paints regenerate shared icon pixmaps | [S8-008](findings/S8-fox-overrides.md) | Speed | M |
| M-079 | Caps Lock breaks shifted letter accelerators | [S8-010](findings/S8-fox-overrides.md) | Broken | S |
| M-080 | Formatted strings use a fixed 8 KiB margin instead of sizing the output | [S8-012](findings/S8-fox-overrides.md) | Simplify | S |
| M-081 | A repainted icon can keep its old disabled image | [S8-014](findings/S8-fox-overrides.md) | Conflict | M |
| M-082 | A short scrollbar can have negative thumb travel | [S8-017](findings/S8-fox-overrides.md) | Broken | S |
| M-083 | Indicator painting scales independently of label and row geometry | [S8-018](findings/S8-fox-overrides.md) | Broken | M |
| M-084 | Scaling shifts root expand boxes off the left edge | [S8-020](findings/S8-fox-overrides.md) | Broken | M |
| M-085 | Exposing one tree row measures every preceding row | [S8-021](findings/S8-fox-overrides.md) | Speed | M |
| M-086 | Context menu Copy, Cut and Paste act on the whole field | [S8-024](findings/S8-fox-overrides.md) | Broken | S |

#### Settings (44)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-087 | Saving unrelated settings rewrites even untouched theme files | [S9-002](findings/S9-settings.md) | Conflict | M |
| M-088 | Save As and Rename accept names the library cannot reload | [S9-003](findings/S9-settings.md) | Broken | S |
| M-089 | Remove changes the selected row but leaves the removed theme pending | [S9-004](findings/S9-settings.md) | Conflict | S |
| M-090 | The comparator's file picker has no command mapping | [S9-007](findings/S9-settings.md) | Broken | S |
| M-091 | Browsing for a PDF editor forces a program-specific argument | [S9-008](findings/S9-settings.md) | Broken | S |
| M-092 | Restore System Defaults ignores subsequent preferred-tool edits | [S9-009](findings/S9-settings.md) | Conflict | S |
| M-093 | Accepting an immediate restart skips the association reset | [S9-010](findings/S9-settings.md) | Broken | S |
| M-094 | Confirm execute text files is overwritten on every save | [S9-012](findings/S9-settings.md) | Conflict | S |
| M-095 | Cancel can roll startup and new-tab choices back past Apply | [S9-014](findings/S9-settings.md) | Broken | S |
| M-096 | The mount warning delay is committed even on Cancel | [S9-015](findings/S9-settings.md) | Broken | S |
| M-097 | Failed Apply leaves earlier preferences saved and logs success | [S9-016](findings/S9-settings.md) | Broken | M |
| M-098 | An immediate restart can undo Restore tabs on startup | [S9-019](findings/S9-settings.md) | Conflict | S |
| M-099 | A cached dialog can overwrite newly synchronized preferences | [S9-020](findings/S9-settings.md) | Conflict | M |
| M-100 | An unavailable translation or failed language save looks like a user choice | [S9-023](findings/S9-settings.md) | Broken | S |
| M-101 | The two sidebar shortcuts are edited under keys the sidebar never reads | [S9-025](findings/S9-settings.md) | Conflict | S |
| M-102 | Swordfish Write does not read the shortcuts saved for it | [S9-026](findings/S9-settings.md) | Broken | M |
| M-103 | The conflict checker treats file-manager Undo and Redo as Write-only | [S9-027](findings/S9-settings.md) | Conflict | M |
| M-104 | A cached key editor can silently reverse Restore default key bindings | [S9-028](findings/S9-settings.md) | Conflict | S |
| M-105 | Escape or Close bypasses the key editor's rollback | [S9-029](findings/S9-settings.md) | Broken | S |
| M-106 | Comparing binding labels accepts duplicate keys and rejects unchanged ones | [S9-030](findings/S9-settings.md) | Broken | S |
| M-107 | Both key-binding save paths prompt for restart without checking persistence | [S9-031](findings/S9-settings.md) | Broken | S |
| M-108 | Old shortcut defaults are still shipped and migrated on every launch | [S9-034](findings/S9-settings.md) | Stale | M |
| M-109 | Write registers the Cut and Paste accelerators against Copy | [S9-035](findings/S9-settings.md) | Broken | S |
| M-110 | A modifier press or an unrepresentable key can disable a shortcut | [S9-036](findings/S9-settings.md) | Broken | S |
| M-111 | Retention can immediately delete the backup just reported as created | [S9-039](findings/S9-settings.md) | Broken | M |
| M-112 | Retention deletes backups that this installation refuses to restore | [S9-040](findings/S9-settings.md) | Conflict | S |
| M-113 | The backup list opens every marker synchronously while Preferences is opening | [S9-044](findings/S9-settings.md) | Stability | S |
| M-114 | Restore does not check whether rollback put the old settings back | [S9-045](findings/S9-settings.md) | Stability | M |
| M-115 | A failed manual backup can display "Backup created." | [S9-046](findings/S9-settings.md) | Conflict | M |
| M-116 | Manual and pre-restore backups can miss current settings | [S9-047](findings/S9-settings.md) | Broken | S |
| M-117 | A failed safety copy can be named as a saved recovery point | [S9-049](findings/S9-settings.md) | Broken | S |
| M-118 | The settings lock does not cover a coherent snapshot or the restore swap | [S9-051](findings/S9-settings.md) | Conflict | M |
| M-119 | Metadata and cleanup failures disappear from the backup result | [S9-052](findings/S9-settings.md) | Broken | S |
| M-120 | Background backup start and shutdown have no complete lifecycle | [S9-053](findings/S9-settings.md) | Stability | M |
| M-121 | Restore performs two complete copies and waits for restart on the GUI thread | [S9-056](findings/S9-settings.md) | Speed | M |
| M-122 | The font chooser substitutes the first family for both built-in defaults | [S9-057](findings/S9-settings.md) | Broken | S |
| M-123 | Reopening an italic font can reset it to regular | [S9-058](findings/S9-settings.md) | Broken | S |
| M-124 | A valid custom size falls back to six points when the size list is rebuilt | [S9-059](findings/S9-settings.md) | Broken | S |
| M-125 | Typed sizes can disagree with both the selected row and the returned size | [S9-060](findings/S9-settings.md) | Broken | S |
| M-126 | A filter with no matching fonts still accepts the previous face | [S9-061](findings/S9-settings.md) | Broken | S |
| M-127 | All Fonts changes the saved font format and drops attributes | [S9-062](findings/S9-settings.md) | Conflict | S |
| M-128 | At high DPI the font list cannot display a whole row | [S9-063](findings/S9-settings.md) | Broken | S |
| M-129 | Select reopens the committed font instead of the pending edit | [S9-068](findings/S9-settings.md) | Conflict | S |
| M-130 | A saved theme font can override a later Normal font change on restart | [S9-069](findings/S9-settings.md) | Conflict | M |

#### Theming (27)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-131 | Cancelling Save silently applies pending edits to the mockup | [S10-002](findings/S10-theming.md) | Broken | S |
| M-132 | The first panel included in a mockup image can be unioned with uninitialised bounds | [S10-003](findings/S10-theming.md) | Stability | S |
| M-133 | Hide private names leaves some file-list names visible | [S10-004](findings/S10-theming.md) | Broken | S |
| M-134 | First colour and Fill colour edit the last selected gradient stop | [S10-005](findings/S10-theming.md) | Broken | S |
| M-135 | Comparing with the original does not prevent hidden draft edits | [S10-006](findings/S10-theming.md) | Conflict | S |
| M-136 | Off-screen gallery items keep an idle timer scanning the entire list | [S10-007](findings/S10-theming.md) | Speed | M |
| M-137 | Readability can grade the wrong background for address text | [S10-008](findings/S10-theming.md) | Broken | S |
| M-138 | Replacing an active background image at the same path leaves stale preview pixels | [S10-009](findings/S10-theming.md) | Broken | S |
| M-139 | Dropping a colour into a custom well does not save that well | [S10-013](findings/S10-theming.md) | Broken | S |
| M-140 | A drop onto the main well leaves the Picker fields and recent colour stale | [S10-014](findings/S10-theming.md) | Conflict | S |
| M-141 | Palette export and import disagree on format and valid output | [S10-019](findings/S10-theming.md) | Conflict | S |
| M-142 | Taking brightness down to black loses the colour's hue and saturation | [S10-020](findings/S10-theming.md) | Broken | S |
| M-143 | An unreadable palette index leaves Save able to replace it with an incomplete index | [S10-022](findings/S10-theming.md) | Broken | S |
| M-144 | In a decimal-comma locale the picker rejects its own copied colour | [S10-024](findings/S10-theming.md) | Conflict | S |
| M-145 | Resetting main shading appears to work until the active theme is read again | [S10-026](findings/S10-theming.md) | Conflict | S |
| M-146 | Shared widget theming introduces a file-manager-only dependency in the Write binary | [S10-028](findings/S10-theming.md) | Conflict | M |
| M-147 | Picker contrast treats a transparent background as its hidden RGB colour | [S10-029](findings/S10-theming.md) | Broken | S |
| M-148 | A normal installed icon index is truncated and valid icons are missed | [S10-032](findings/S10-theming.md) | Broken | S |
| M-149 | A warm single-icon lookup reparses metadata and stats every directory twice | [S10-033](findings/S10-theming.md) | Speed | M |
| M-150 | Once built, the named-action icon chooser keeps deleted paths and misses additions | [S10-034](findings/S10-theming.md) | Broken | M |
| M-151 | A same-second SVG edit can continue to display the old rendering | [S10-035](findings/S10-theming.md) | Broken | S |
| M-152 | An SVG cache hit still requires a converter, and discovery accepts non-executables | [S10-036](findings/S10-theming.md) | Broken | S |
| M-153 | The GUI waits for SVG conversion without a deadline or an interrupted-wait retry | [S10-037](findings/S10-theming.md) | Stability | M |
| M-154 | Replacing an individual library graphic discards the old file before the copy completes | [S10-042](findings/S10-theming.md) | Broken | M |
| M-155 | Reapplying a live background can keep the old pixels after a successful replacement | [S10-043](findings/S10-theming.md) | Broken | S |
| M-156 | A 64-pixel gallery thumbnail decodes the full original on the GUI thread | [S10-044](findings/S10-theming.md) | Speed | M |
| M-157 | Decimal-comma locales silently lose gradient stop positions and midpoints | [S10-049](findings/S10-theming.md) | Broken | S |

#### Search, viewer, commands and previews (10)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-158 | Starting a background search still stats its root on the GUI thread | [S12-001](findings/S12-search-text-commands.md) | Speed | M |
| M-159 | Archive format switching damages bz2/zst names and mishandles tar.xz | [S12-010](findings/S12-search-text-commands.md) | Broken | M |
| M-160 | Idle commands keep the GUI event loop busy | [S12-012](findings/S12-search-text-commands.md) | Speed | M |
| M-161 | Window-manager close, Escape and Enter hide self-owned command windows | [S12-013](findings/S12-search-text-commands.md) | Stability | S |
| M-162 | Command stdin is connected to its own output pipe | [S12-015](findings/S12-search-text-commands.md) | Broken | S |
| M-163 | Captured command output has no memory or per-dispatch bound | [S12-016](findings/S12-search-text-commands.md) | Stability | M |
| M-164 | Desktop-entry parsing changes quoted arguments and file placement | [S12-017](findings/S12-search-text-commands.md) | Broken | M |
| M-165 | Open With synchronously rescans installed applications twice | [S12-018](findings/S12-search-text-commands.md) | Speed | M |
| M-166 | Preview eligibility still reads source files on the GUI thread | [S12-019](findings/S12-search-text-commands.md) | Speed | M |
| M-167 | One preview queue makes unrelated file lists revisit every row | [S18-002](findings/S18-cross-cutting.md) | Speed | M |

#### Dialogs (19)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-168 | Pressing Enter in the multi-file Properties dialog crashes the whole application | [S11-002](findings/S11-dialogs.md) | Broken | S |
| M-169 | Bulk rename accepts target names containing `/`, `.`/`..` or colliding names | [S11-004](findings/S11-dialogs.md) | Broken | M |
| M-170 | Properties single-file Accept ignores the result of the rename and then changes the owner and mode of whatever is at the target name | [S11-005](findings/S11-dialogs.md) | Broken | S |
| M-171 | Properties refuses to rename a read-only file in a writable folder | [S11-006](findings/S11-dialogs.md) | Broken | S |
| M-172 | Properties falls back to uid/gid 32768 when an owner or group has no name | [S11-007](findings/S11-dialogs.md) | Broken | S |
| M-173 | "Launch Swordfish as root" builds its command from an unquoted path | [S11-008](findings/S11-dialogs.md) | Security | S |
| M-174 | `su` root mode can never work with the default command | [S11-009](findings/S11-dialogs.md) | Broken | S |
| M-175 | Closing the Properties window with the window manager leaks the dialog, child process, pipes and arrays | [S11-011](findings/S11-dialogs.md) | Leak | M |
| M-176 | Properties on a mount point runs `df` through a shell with an unescaped path, and blocks the UI | [S11-012](findings/S11-dialogs.md) | Security | M |
| M-177 | Properties rename happens before the remaining checks, leaving a stale dialog after a later cancel or failure | [S11-013](findings/S11-dialogs.md) | Broken | M |
| M-178 | Open/save dialog sidebar stats every location synchronously (stale mounts freeze the dialog) | [S11-015](findings/S11-dialogs.md) | Speed | M |
| M-179 | The multi-file owner change re-reads the whole passwd and group databases for every file | [S11-016](findings/S11-dialogs.md) | Speed | S |
| M-180 | The "file name is not UTF-8" warning in BrowseInputDialog can never appear | [S11-017](findings/S11-dialogs.md) | Broken | S |
| M-181 | `getFilenames` never limits the number of files (`FXMAX` instead of `FXMIN`) | [S11-018](findings/S11-dialogs.md) | Broken | S |
| M-182 | Selecting items in the file chooser rebuilds the whole file name field on every event | [S11-019](findings/S11-dialogs.md) | Speed | S |
| M-183 | Rename dialog "Remove text ... from end" removes the wrong span when it runs past the start | [S11-020](findings/S11-dialogs.md) | Broken | S |
| M-184 | Rename dialog "Insert/Overwrite" uses the byte length of the raw pattern as the overwrite width | [S11-021](findings/S11-dialogs.md) | Broken | S |
| M-185 | The "Launch as root" button in dialogs ignores portable mode | [S15-003](findings/S15-vendored-code.md) | Broken | S |
| M-186 | A disabled Files only filter can still cause recursion | [S17-008](findings/S17-data-loss.md) | Broken | S |

#### Places, network and desktop integration (5)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-187 | Media download trusts the chunk size: heap over-read on 32-bit builds and unbounded buffering | [S13-002](findings/S13-places-network-integration.md) | Stability | M |
| M-188 | Missing or commented XDG user-dir keys create bogus sidebar places | [S13-003](findings/S13-places-network-integration.md) | Broken | S |
| M-189 | Removing bookmarks re-reads the registry and reverts unsaved settings | [S13-004](findings/S13-places-network-integration.md) | Conflict | S |
| M-190 | Sidebar scaled-icon cache is keyed by pointers to icons that get deleted | [S13-005](findings/S13-places-network-integration.md) | Stability | S |
| M-191 | Device list polls every second and can run `lsblk` synchronously on the GUI thread | [S13-006](findings/S13-places-network-integration.md) | Speed | M |

#### Custom Actions (2)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-192 | A new action with the name of a skipped folder overwrites that folder's definition | [S14-002](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| M-193 | Every GUI update of a live custom-action button rescans the whole file list | [S14-004](findings/S14-custom-actions-packaging-build.md) | Speed | M |

#### Startup and core utilities (9)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-194 | StringList leaks removed and retained history nodes | [S1-001](findings/S1-startup-core-utils.md) | Stability | S |
| M-195 | Mount-timeout polling busy-spins on the GUI thread | [S1-006](findings/S1-startup-core-utils.md) | Speed | M |
| M-196 | A successful mount probe is repeated without a timeout | [S1-007](findings/S1-startup-core-utils.md) | Broken | S |
| M-197 | Save-time free-space checks can block indefinitely on remote mounts | [S1-013](findings/S1-startup-core-utils.md) | Speed | M |
| M-198 | Interrupted command-link updates can strand ownership state | [S1-025](findings/S1-startup-core-utils.md) | Stability | M |
| M-199 | The SMB scheme breadcrumb navigates to local root | [S1-026](findings/S1-startup-core-utils.md) | Broken | S |
| M-200 | Equal installed XDG homes put the backup destination inside its own input | [S9-054](findings/S9-settings.md) | Broken | S |
| M-201 | The password terminal runs Swordfish's exit cleanup and deletes the live archive cache | [S15-001](findings/S15-vendored-code.md) | Broken | S |
| M-202 | A duplicate Trash name can change the destination directory | [S17-010](findings/S17-data-loss.md) | Broken | S |

#### Tests (4)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-203 | GUI runners link whatever `src/*.o` files exist, without building or checking them | [S16-002](findings/S16-tests.md) | Stability | M |
| M-204 | The application link recipe is copied into eight runners and has drifted | [S16-003](findings/S16-tests.md) | Prune | M |
| M-205 | The text editor, package commands, settings backup and several dialogs have no tests, including every area with a Critical finding in S12 | [S16-011](findings/S16-tests.md) | Stability | L |
| M-206 | Several GUI checks run only behind an undocumented switch, so the default runs never execute them | [S16-012](findings/S16-tests.md) | Stale | S |

#### Packaging, build and repository (7)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| M-207 | The automounter mounts any newly added filesystem, removable or not | [S14-020](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| M-208 | In the portable bundle the automounter runs host tools with the bundle's library environment | [S14-021](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| M-209 | Portable bundles ship file decoders from end-of-life Debian 10 | [S14-025](findings/S14-custom-actions-packaging-build.md) | Security | L |
| M-210 | A failed preview-loader cache stops the portable app from starting | [S14-026](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| M-211 | On a fresh checkout, the tracked `configure` fails, and the docs tell users to run it | [S14-032](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| M-212 | Ten source files are missing from `po/POTFILES.in`, so 429 messages cannot be translated | [S14-034](findings/S14-custom-actions-packaging-build.md) | i18n | S |
| M-213 | With `--enable-release`, six runners compile out every assertion and still report PASS | [S16-001](findings/S16-tests.md) | Broken | S |

## 12. Low and Info issues (195 Low, 5 Info)

### Low

#### Editor (swfw) (3)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-001 | swfw help and version require a display and full GUI initialization | [S12-022](findings/S12-search-text-commands.md) | Broken | S |
| L-002 | WriteWindow exposes unimplemented, unused editor APIs | [S12-024](findings/S12-search-text-commands.md) | Orphaned | S |
| L-003 | Write blends icons before applying the palette it intends to use | [S18-012](findings/S18-cross-cutting.md) | Conflict | S |

#### File operations (5)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-004 | Archive progress parsing truncates filenames ending in OK | [S2-011](findings/S2-file-operations.md) | Broken | S |
| L-005 | ARCHIVE_RETRY can publish an incomplete archive index as ready | [S2-016](findings/S2-file-operations.md) | Broken | S |
| L-006 | Directory timestamp restoration errors are ignored | [S2-017](findings/S2-file-operations.md) | Broken | S |
| L-007 | Archive path traversal variable shadows its parameter | [S2-018](findings/S2-file-operations.md) | Simplify | S |
| L-008 | Transfer locks use a fixed `/tmp` folder that tests share with the user's session and another local user can block | [S16-013](findings/S16-tests.md) | Security | S |

#### File list (24)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-009 | Unused FOX hash macros and refresh-count constant | [S3-002](findings/S3-file-list.md) | Stale | S |
| L-010 | `refreshMtdevices` removes dictionary entries while iterating it | [S3-003](findings/S3-file-list.md) (Low), [S6-019](findings/S6-tree.md) (Low) | Stability | S |
| L-011 | Orphaned FileList public API | [S3-004](findings/S3-file-list.md) | Orphaned | S |
| L-012 | Folder-size poll timer can keep running after the size cache is cleared | [S3-005](findings/S3-file-list.md) | Speed | S |
| L-013 | Legacy per-file drop path has prompt, cleanup and parsing defects | [S3-011](findings/S3-file-list.md) | Broken | S |
| L-014 | Right-drag with drop confirmation off asks twice | [S3-012](findings/S3-file-list.md) | Conflict | S |
| L-015 | Archive drop-menu actions never call `dropFinished` | [S3-014](findings/S3-file-list.md) | Broken | S |
| L-016 | Stale comment on an empty drag-request branch | [S3-015](findings/S3-file-list.md) | Stale | S |
| L-017 | Every drag motion checks whether the current folder is writable | [S3-016](findings/S3-file-list.md) | Speed | S |
| L-018 | Original Location sort variants are handled inconsistently | [S3-017](findings/S3-file-list.md) | Broken | S |
| L-019 | Date comparators truncate a 64-bit time difference to `int` | [S3-018](findings/S3-file-list.md) | Broken | S |
| L-020 | Size sort mixes computed folder sizes with inode sizes | [S3-019](findings/S3-file-list.md) | Broken | S |
| L-021 | Sorting by a column missing from the header is inconsistent | [S3-020](findings/S3-file-list.md) | Broken | S |
| L-022 | Every string comparison converts both full labels to wide strings | [S3-021](findings/S3-file-list.md) | Speed | M |
| L-023 | Trash-root suffix stripping is unreachable | [S3-022](findings/S3-file-list.md) (Low), [S6-022](findings/S6-tree.md) (Low) | Broken | S |
| L-024 | Sort column indices are statics shared by all file lists | [S3-023](findings/S3-file-list.md) | Simplify | M |
| L-025 | Sort state is spread over 60-branch if-chains | [S3-024](findings/S3-file-list.md) | Simplify | L |
| L-026 | Misplaced comments | [S3-025](findings/S3-file-list.md) | Docs | S |
| L-027 | Non-portable `linux` macro guards | [S3-026](findings/S3-file-list.md) | Portability | S |
| L-028 | Compiler and analyser hygiene leads confirmed | [S3-027](findings/S3-file-list.md) | Simplify | S |
| L-029 | Search-list metadata code is a drifted copy of the folder-list code | [S3-028](findings/S3-file-list.md) | Duplicate | M |
| L-030 | Drop hover leaves a generic, unscaled icon on the hovered folder | [S3-029](findings/S3-file-list.md) | Broken | S |
| L-031 | Sort menu enable state follows frozen legacy column keys, not the list's columns | [S3-030](findings/S3-file-list.md) | Broken | S |
| L-032 | The initial Linux mount filter depends on which widget starts first | [S18-004](findings/S18-cross-cutting.md) | Conflict | S |

#### File panel (4)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-033 | An unmapped update handler is the only reader of `selmult` | [S4-021](findings/S4-file-panel.md) | Orphaned | S |
| L-034 | Trash status uses a frozen count and assumes a fixed column order | [S4-024](findings/S4-file-panel.md) | Broken | S |
| L-035 | Unused panel selector IDs, handler declaration and flag | [S4-029](findings/S4-file-panel.md) | Orphaned | S |
| L-036 | Different archive entry points disagree on the same suffix | [S4-035](findings/S4-file-panel.md) | Simplify | M |

#### Main window (18)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-037 | `~XFileExplorer` never runs and would double-delete if it did | [S5-008](findings/S5-main-window.md) | Stale | S |
| L-038 | openFiles reports "Command not found" when none of the URIs is a file | [S5-012](findings/S5-main-window.md) | Broken | S |
| L-039 | History save de-duplication is a substring test and misses element 0 | [S5-013](findings/S5-main-window.md) | Broken | S |
| L-040 | Late config bootstrap in `create()` is stale and fragile | [S5-014](findings/S5-main-window.md) | Stale | M |
| L-041 | onKeyPress: Shift-Tab branch is shadowed and the comment disagrees with the code | [S5-015](findings/S5-main-window.md) | Broken | S |
| L-042 | onNetworkUnmounted waits up to 3 s on the GUI thread | [S5-016](findings/S5-main-window.md) | Speed | M |
| L-043 | "Keep Running" stops portable-settings conflict watching | [S5-017](findings/S5-main-window.md) | Broken | S |
| L-044 | Back/Forward commands do not check for a missing history item | [S5-018](findings/S5-main-window.md) | Broken | S |
| L-045 | `onUpdTrashSize` is never called | [S5-019](findings/S5-main-window.md) | Conflict | S |
| L-046 | Removing a tab group leaves its layout section in the registry | [S5-020](findings/S5-main-window.md) | Stale | S |
| L-047 | saveConfig re-reads bookmarks from disk and stops at the first gap | [S5-021](findings/S5-main-window.md) | Conflict | S |
| L-048 | BookmarkDialog icon browse passes the file as the directory and leaks icons | [S5-023](findings/S5-main-window.md) | Broken | S |
| L-049 | Help window creates a new font on every open | [S5-024](findings/S5-main-window.md) | Speed | S |
| L-050 | Update handlers mutate layout, menu titles and panel state | [S5-025](findings/S5-main-window.md) | Simplify | M |
| L-051 | Dead code and stale comments in the main window | [S5-027](findings/S5-main-window.md) | Prune | S |
| L-052 | Script menu and tab-group menu rough edges | [S5-028](findings/S5-main-window.md) | Broken | S |
| L-053 | Server history is saved colon-separated, so `host:port` and pasted URLs split on reload | [S13-027](findings/S13-places-network-integration.md) | Broken | S |
| L-054 | Two settings are saved but never restored or consumed | [S18-008](findings/S18-cross-cutting.md) | Orphaned | S |

#### Folder tree (3)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-055 | The header retains unused sidebar-era APIs and message IDs | [S6-014](findings/S6-tree.md) | Orphaned | S |
| L-056 | The dormant collapse handler leaves a freed child cache | [S6-016](findings/S6-tree.md) | Stability | S |
| L-057 | The bespoke item-removal function is not used by actual tree deletion | [S6-023](findings/S6-tree.md) | Orphaned | S |

#### Custom widgets (5)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-058 | Detailed-view icons use icon height instead of row height | [S7-001](findings/S7-widgets.md) | Broken | S |
| L-059 | Detailed-column ellipsizing splits UTF-8 characters | [S7-002](findings/S7-widgets.md) | Broken | S |
| L-060 | Unused item replacement copies ownership flags | [S7-009](findings/S7-widgets.md) | Stability | S |
| L-061 | Unused moveItem double-adjusts adjacent tracked indices | [S7-010](findings/S7-widgets.md) | Broken | S |
| L-062 | Gradient rasterisation searches for the stop from the start for every pixel | [S10-050](findings/S10-theming.md) | Speed | M |

#### FOX overrides (8)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-063 | Unused FOX internals travel with the event override | [S8-009](findings/S8-fox-overrides.md) | Prune | S |
| L-064 | Descending gradients shift negative channel deltas | [S8-015](findings/S8-fox-overrides.md) | Stability | S |
| L-065 | Tiny arrow buttons calculate negative glyph geometry | [S8-016](findings/S8-fox-overrides.md) | Stability | S |
| L-066 | Repeated painters obscure which visual differences are intended | [S8-022](findings/S8-fox-overrides.md) | Simplify | M |
| L-067 | Clearing the history list also erases the typed text | [S8-025](findings/S8-fox-overrides.md) | Broken | S |
| L-068 | The address-bar Paste and Open path is unreachable | [S8-026](findings/S8-fox-overrides.md) | Orphaned | S |
| L-069 | Most of the ComboBox API has no caller | [S8-027](findings/S8-fox-overrides.md) | Prune | M |
| L-070 | The ComboBox header describes behaviour it does not have | [S8-028](findings/S8-fox-overrides.md) | Stale | S |

#### Settings (15)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-071 | Theme naming dialogs accumulate after closing | [S9-005](findings/S9-settings.md) | Stability | S |
| L-072 | An entire per-extension editor remains behind missing controls | [S9-011](findings/S9-settings.md) | Orphaned | M |
| L-073 | The search-folder warning option has two keys and no consumer | [S9-013](findings/S9-settings.md) | Stale | S |
| L-074 | The column editor builds a legacy layout only to discard it | [S9-017](findings/S9-settings.md) | Prune | S |
| L-075 | Reopening after an empty search shows a page with no matching category | [S9-021](findings/S9-settings.md) | Broken | S |
| L-076 | Obsolete selectors, data targets and test access obscure the live controls | [S9-024](findings/S9-settings.md) | Prune | S |
| L-077 | Nine list rebuilds duplicate sorting but edits leave the sort out of date | [S9-032](findings/S9-settings.md) | Simplify | M |
| L-078 | No owner releases the three live binding dictionaries | [S9-033](findings/S9-settings.md) | Stability | S |
| L-079 | The key capture dialog retains a redundant override and unused declaration | [S9-037](findings/S9-settings.md) | Prune | S |
| L-080 | Stale-work cleanup removes unrelated entries on a name prefix alone | [S9-041](findings/S9-settings.md) | Broken | M |
| L-081 | The single settings root still carries unused multi-root machinery | [S9-055](findings/S9-settings.md) | Simplify | S |
| L-082 | Weight and style choices never reach the translation catalogue | [S9-064](findings/S9-settings.md) | Broken | S |
| L-083 | Each font dialog opening builds all four lists twice | [S9-065](findings/S9-settings.md) | Speed | S |
| L-084 | The style text command has no sender or implementation | [S9-066](findings/S9-settings.md) | Orphaned | S |
| L-085 | The stream interface omits the font selection itself | [S9-067](findings/S9-settings.md) | Stale | S |

#### Theming (21)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-086 | Reusing a gradient name leaves two contradictory presets in the open editor | [S10-010](findings/S10-theming.md) | Broken | S |
| L-087 | Colour transfers do not check their lengths or allocation results | [S10-012](findings/S10-theming.md) | Stability | S |
| L-088 | The picker constructs and maintains three hidden slider panels and a hidden wheel | [S10-015](findings/S10-theming.md) | Prune | M |
| L-089 | The shared colour table is compiled separately into both of its consumers | [S10-016](findings/S10-theming.md) | Prune | S |
| L-090 | The custom-well selector range has one more ID than there are wells | [S10-017](findings/S10-theming.md) | Conflict | S |
| L-091 | Failed palette export can destroy the previous contents of the destination | [S10-018](findings/S10-theming.md) | Broken | S |
| L-092 | Near a screen edge the magnifier outlines a different pixel from the one it reports | [S10-021](findings/S10-theming.md) | Broken | S |
| L-093 | Palette decoding repeatedly scans the complete entry string on the UI thread | [S10-023](findings/S10-theming.md) | Speed | S |
| L-094 | Applying the same imported font can repeatedly allocate it and lose ownership | [S10-027](findings/S10-theming.md) | Stability | M |
| L-095 | Reading a theme with many properties repeatedly rescans its whole metadata string | [S10-030](findings/S10-theming.md) | Speed | S |
| L-096 | The public theme serializer is not used by either persistence path | [S10-031](findings/S10-theming.md) | Orphaned | S |
| L-097 | Superseded SVG cache files are never reclaimed by the icon loader | [S10-038](findings/S10-theming.md) | Stability | S |
| L-098 | Named-action cache hits compute the same filesystem roots twice | [S10-039](findings/S10-theming.md) | Speed | S |
| L-099 | A first read failure is cached as an empty icon mapping for the process | [S10-040](findings/S10-theming.md) | Broken | S |
| L-100 | The legacy portable-action icon encoder has no callers; the decoder still does | [S10-041](findings/S10-theming.md) | Orphaned | S |
| L-101 | Panel-only backgrounds reserve and clear a full-window pixel buffer | [S10-045](findings/S10-theming.md) | Speed | M |
| L-102 | A cached background still creates a fresh display image for each exposed gap | [S10-046](findings/S10-theming.md) | Speed | M |
| L-103 | Background movement tracking retains entries for destroyed widgets | [S10-047](findings/S10-theming.md) | Stability | S |
| L-104 | Three widget classes advertise an image policy identical to having no policy | [S10-048](findings/S10-theming.md) | Prune | S |
| L-105 | Built-in pattern thumbnails construct a file-list widget just to obtain pixels | [S10-051](findings/S10-theming.md) | Simplify | M |
| L-106 | Preferences and the live theme disagree when the background effect is missing | [S18-007](findings/S18-cross-cutting.md) | Conflict | S |

#### Search, viewer, commands and previews (7)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-107 | Command-window fonts are never released | [S12-014](findings/S12-search-text-commands.md) | Stability | S |
| L-108 | Preview cache cleanup leaves abandoned temporary outputs | [S12-020](findings/S12-search-text-commands.md) | Stability | M |
| L-109 | Removed compress formats retain unreachable archive-dialog branches | [S12-023](findings/S12-search-text-commands.md) | Stale | S |
| L-110 | Drag previews can still extend beyond the screen | [S12-025](findings/S12-search-text-commands.md) | Broken | S |
| L-111 | Open With retains a second application-to-command mapping that is never filled | [S18-009](findings/S18-cross-cutting.md) | Orphaned | S |
| L-112 | The search progress API advertises an error channel that does not exist | [S18-010](findings/S18-cross-cutting.md) | Stale | S |
| L-113 | The unused text-window constructor duplicates the live Help layout | [S18-011](findings/S18-cross-cutting.md) | Prune | S |

#### Dialogs (5)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-114 | Properties constructor leaves a half-built dialog after an `lstat` failure, and keeps a dangling `files` pointer | [S11-023](findings/S11-dialogs.md) | Defect | S |
| L-115 | `BrowseInputDialog`, `InputDialog` and `FileSelector` accept with Enter even when Cancel has the focus | [S11-024](findings/S11-dialogs.md) | Defect | S |
| L-116 | `&` in dialog text is swallowed or doubled inconsistently | [S11-025](findings/S11-dialogs.md) | Defect | S |
| L-117 | Smaller defects in `MessageBox`, `FileDialog` and `RenameDialog` | [S11-026](findings/S11-dialogs.md) | Defect | S |
| L-118 | Unused `FileDialog` API (orphaned code) | [S11-027](findings/S11-dialogs.md) | Orphaned | S |

#### Places, network and desktop integration (17)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-119 | Hidden BookmarksList creates and leaks custom FXIcons it never shows | [S13-007](findings/S13-places-network-integration.md) | Leak | S |
| L-120 | Hidden model lists keep unreachable tooltip, drag-and-drop and popup handlers | [S13-008](findings/S13-places-network-integration.md) | Orphaned | M |
| L-121 | Bookmark edits index the vector with an unchecked current item | [S13-009](findings/S13-places-network-integration.md) | Stability | S |
| L-122 | USB monitor restarts every 10 seconds forever when the helper is missing | [S13-010](findings/S13-places-network-integration.md) | Stability | S |
| L-123 | Minor sidebar and Places issues | [S13-011](findings/S13-places-network-integration.md) | Speed | M |
| L-124 | Quitting drops queued remote downloads silently; `downloadsPending` is unused | [S13-012](findings/S13-places-network-integration.md) | Orphaned | S |
| L-125 | Remote mount labels decode only `%20` | [S13-013](findings/S13-places-network-integration.md) | Broken | S |
| L-126 | Modal dialogs inside the remote queue timer stall other listings | [S13-014](findings/S13-places-network-integration.md) | Stability | S |
| L-127 | Cancelling a download can delete a `.part` file the helper did not create | [S13-015](findings/S13-places-network-integration.md) | Conflict | S |
| L-128 | Media browse paging trusts server counts | [S13-016](findings/S13-places-network-integration.md) | Stability | S |
| L-129 | Connect to Server ignores the scheme and path of a pasted address | [S13-019](findings/S13-places-network-integration.md) | Broken | S |
| L-130 | Connect to Server rewrites and re-sorts its histories on every GUI update | [S13-020](findings/S13-places-network-integration.md) | Speed | S |
| L-131 | System Integration refuses any symlinked directory in HOME or XDG paths | [S13-021](findings/S13-places-network-integration.md) | Broken | S |
| L-132 | Unrelated integration changes re-run administrator authorization and block the GUI | [S13-022](findings/S13-places-network-integration.md) | Broken | S |
| L-133 | Desktop entry Exec quoting is incomplete | [S13-023](findings/S13-places-network-integration.md) | Broken | S |
| L-134 | Integration state and launchers are rewritten in place | [S13-024](findings/S13-places-network-integration.md) | Stability | S |
| L-135 | Command destinations include the working directory and package-managed folders | [S13-025](findings/S13-places-network-integration.md) | Conflict | S |

#### Custom Actions (16)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-136 | A `$` directly before a placeholder turns a quoted filename into shell code | [S14-001](findings/S14-custom-actions-packaging-build.md) | Security | S |
| L-137 | Nested folders can load more than 256 entries, after which every save is refused | [S14-003](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-138 | The 1.5 s storage poll hashes every action file on the GUI thread | [S14-005](findings/S14-custom-actions-packaging-build.md) | Speed | M |
| L-139 | Legacy load-error and icon-warning paths can no longer be reached | [S14-006](findings/S14-custom-actions-packaging-build.md) | Orphaned | S |
| L-140 | The legacy registry `save` is kept only for tests | [S14-007](findings/S14-custom-actions-packaging-build.md) | Orphaned | S |
| L-141 | Custom Actions validation and save errors are never translated | [S14-008](findings/S14-custom-actions-packaging-build.md) | i18n | M |
| L-142 | Includes sit in the middle of `CustomActions.cpp`, and `readString` cannot fail | [S14-009](findings/S14-custom-actions-packaging-build.md) | Simplify | S |
| L-143 | The atomic swap guard uses `linux`, so the regression build tests only the fallback | [S14-010](findings/S14-custom-actions-packaging-build.md) | Portability | S |
| L-144 | A missing icon file or a hand-edited boolean hides the whole action | [S14-011](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-145 | An interrupted fallback swap leaves all actions apparently deleted | [S14-012](findings/S14-custom-actions-packaging-build.md) | Stability | M |
| L-146 | Loading copies the whole model and re-validates it for every entry | [S14-013](findings/S14-custom-actions-packaging-build.md) | Speed | S |
| L-147 | Changes made during a reload are marked as already seen | [S14-014](findings/S14-custom-actions-packaging-build.md) | Race | S |
| L-148 | Move to Folder reorders the entry and offers invalid targets | [S14-015](findings/S14-custom-actions-packaging-build.md) | UX | S |
| L-149 | The editor's inline placeholder help omits five placeholders | [S14-016](findings/S14-custom-actions-packaging-build.md) | Docs | S |
| L-150 | Copied icons without an extension get a trailing dot | [S14-017](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-151 | A failed save still leaves sanitised names in the model | [S14-019](findings/S14-custom-actions-packaging-build.md) | Broken | S |

#### Startup and core utilities (19)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-152 | Startup notification wait-cursor accounting is unbalanced | [S1-002](findings/S1-startup-core-utils.md) | Broken | M |
| L-153 | Invalid panel-mode text is silently parsed as mode zero | [S1-003](findings/S1-startup-core-utils.md) | Broken | S |
| L-154 | Unused startup locals remain in `main` | [S1-004](findings/S1-startup-core-utils.md) | Stale | S |
| L-155 | Unused startup-simulation macro remains | [S1-005](findings/S1-startup-core-utils.md) | Stale | S |
| L-156 | A startup timeout can leave a mount-probe child unreaped | [S1-008](findings/S1-startup-core-utils.md) | Stability | M |
| L-157 | Cached-down stat wrappers leave `errno` stale | [S1-009](findings/S1-startup-core-utils.md) | Broken | S |
| L-158 | Natural sorting passes signed filename bytes to ctype | [S1-010](findings/S1-startup-core-utils.md) | Stability | S |
| L-159 | Trash deletion dates are adjusted by a fixed hour | [S1-014](findings/S1-startup-core-utils.md) | Broken | S |
| L-160 | Unreferenced core utility helpers remain | [S1-015](findings/S1-startup-core-utils.md) | Orphaned | S |
| L-161 | Non-Linux executable-path lookup assumes `argv[0]` contains a slash | [S1-016](findings/S1-startup-core-utils.md) | Broken | S |
| L-162 | Empty paths are indexed before their first character | [S1-017](findings/S1-startup-core-utils.md) | Stability | S |
| L-163 | Enabling logging after startup can write an orphan timing line | [S1-018](findings/S1-startup-core-utils.md) | Broken | S |
| L-164 | Launch-error capture loses stderr when the parent starts without it | [S1-020](findings/S1-startup-core-utils.md) | Broken | S |
| L-165 | icons.h is not self-contained | [S1-021](findings/S1-startup-core-utils.md) | Broken | S |
| L-166 | Failed PNG decoding is treated as a successful icon load | [S1-022](findings/S1-startup-core-utils.md) | Broken | S |
| L-167 | Custom bookmark icons are not reblended after theme changes | [S1-023](findings/S1-startup-core-utils.md) | Broken | M |
| L-168 | Device-symbol icon cache grows for every new theme color | [S1-024](findings/S1-startup-core-utils.md) | Stability | S |
| L-169 | Both entry points depend on a specific order of included implementation files | [S8-013](findings/S8-fox-overrides.md) | Simplify | M |
| L-170 | Eighteen mandatory global icon loads have no widget consumer in either application | [S18-006](findings/S18-cross-cutting.md) | Orphaned | S |

#### Vendored code (4)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-171 | Vendored st lacks the upstream fixes made since 0.9.2 | [S15-004](findings/S15-vendored-code.md) | Stability | M |
| L-172 | `TERM=Xfe` names a terminal type that doesn't exist and is passed to root Swordfish | [S15-005](findings/S15-vendored-code.md) | Stale | S |
| L-173 | `getdpi()` opens an unchecked second display connection, and the font size can be read uninitialised | [S15-006](findings/S15-vendored-code.md) | Stability | S |
| L-174 | `selclear_` became an unused global, and the Xfe change note says it was removed | [S15-007](findings/S15-vendored-code.md) | Stale | S |

#### Tests (7)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-175 | The folder-expansion runner builds its test without the configured flags and needs an installed prefix | [S16-004](findings/S16-tests.md) | Broken | S |
| L-176 | Runner interfaces are inconsistent and there is no single entry point | [S16-005](findings/S16-tests.md) | Conflict | S |
| L-177 | The search-window libselinux fixture tests a `find` launch that no longer exists and needs a specific host `find` | [S16-006](findings/S16-tests.md) | Stale | S |
| L-178 | The preview runner rebuilds in the source tree and compiles its test without the configured flags | [S16-007](findings/S16-tests.md) | Conflict | S |
| L-179 | Several checks depend on timing margins or wait without a deadline | [S16-008](findings/S16-tests.md) | Stability | S |
| L-180 | Runners don't check or list the host tools the tests need | [S16-009](findings/S16-tests.md) | Stability | S |
| L-181 | The Custom Actions UI runner opens its test display on every network interface | [S16-010](findings/S16-tests.md) | Security | S |

#### Packaging, build and repository (14)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| L-182 | Any error output containing `1` makes a filesystem count as removable | [S14-022](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-183 | MTP name bookkeeping can overflow its buffer and crash on an unreadable mount folder | [S14-023](findings/S14-custom-actions-packaging-build.md) | Stability | S |
| L-184 | MTP polling spawns two processes every second and retries a failed mount forever | [S14-024](findings/S14-custom-actions-packaging-build.md) | Speed | M |
| L-185 | AppRun refuses to start when `HOME` is unset | [S14-027](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-186 | The network diagnostic crashes on an advertised URL with an invalid port | [S14-028](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-187 | The release workflow grants default token permissions and checks some tag versions late | [S14-029](findings/S14-custom-actions-packaging-build.md) | Security | S |
| L-188 | Smaller portable-deb issues: a foreign command link is replaced and the README shows a wrong version | [S14-031](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-189 | Out-of-tree builds fail at the polkit policy, which is also installed twice | [S14-033](findings/S14-custom-actions-packaging-build.md) | Broken | S |
| L-190 | `configure` requires an unused library but not the `msgfmt` support the build needs | [S14-035](findings/S14-custom-actions-packaging-build.md) | Build | S |
| L-191 | The system menu entry cannot receive folders and uses an inconsistent name | [S14-036](findings/S14-custom-actions-packaging-build.md) | UX | S |
| L-192 | `swordfish-open` stops at the first file that fails and its man page is incomplete | [S14-037](findings/S14-custom-actions-packaging-build.md) | Docs | S |
| L-193 | `debian/copyright` attributes the MIT-licensed `st/` code to Xfe under GPL | [S14-038](findings/S14-custom-actions-packaging-build.md) | Packaging | S |
| L-194 | Inherited and agent-facing documents give stale instructions | [S14-039](findings/S14-custom-actions-packaging-build.md) | Docs | S |
| L-195 | The automounter reads its setting with `grep` and sends untranslated notifications | [S14-040](findings/S14-custom-actions-packaging-build.md) | Broken | S |

### Info

#### Places, network and desktop integration (2)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| I-1 | Network credentials are not wiped after use | [S13-017](findings/S13-places-network-integration.md) | Security | S |
| I-2 | Administrator authorization can run a user-owned helper as root | [S13-026](findings/S13-places-network-integration.md) | Security | S |

#### Custom Actions (1)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| I-3 | Deleting the actions folder brings back migrated registry actions | [S14-018](findings/S14-custom-actions-packaging-build.md) | UX | S |

#### Vendored code (2)

| ID | Issue | Findings | Category | Effort |
|---|---|---|---|---|
| I-4 | Vendored libsn is stock 0.12 and could come from the system | [S15-008](findings/S15-vendored-code.md) | Prune | M |
| I-5 | st exists only to show a sudo/su password prompt | [S15-009](findings/S15-vendored-code.md) | Simplify | M |

