# Deferred issues register

Scope rule: [FIX-PLAN.md](FIX-PLAN.md) decision 6 (High packages plus tightly coupled
lower-rated issues; the rest of Medium/Low deferred until `0.0.5-rc2` is released).
Target for rc2: no known issue whose realistic trigger path destroys, truncates,
misattributes or silently loses user data, and no crash in a normal workflow.

**Method.** First-pass classification of every remaining Medium from the
summary tables in [REPORT.md](REPORT.md) section 11 (issue title, category, effort);
the per-finding detail in `findings/` was not re-read for every row, so a class is a
reading of the audit text, not a fresh verification. Lows and Info are not yet
classified (see *Coverage*).

| Code | Meaning |
|---|---|
| DL | data loss or corruption (files, settings, themes, backups, clipboard) |
| CR | crash, abort or unbounded resource use that ends the process |
| FRZ | GUI freeze or long blocking on the event thread |
| WR | wrong result or behaviour without data loss |
| SEC | privilege, injection or supply-chain exposure |
| COS | cosmetic or visual defect |
| CQ | code quality, stale or simplify |

Reachability: **normal** ordinary workflow; **precond** needs an unusual precondition;
**hostile** needs crafted input. `N` is the estimated now-cost in sessions if the issue
is fixed with the package that owns its file.

**Coverage.** 159 remaining Mediums classified: cosmetic 12, code quality 2, crash 19, data loss 42, GUI freeze 31, security 3, wrong result 50.
Approximately 176 Lows and 5 Info issues remain unclassified and deferred as a group;
they are picked up by the ride-along rule when a package re-opens their files.

## Promotion candidates (need the user's decision)

Data-loss or crash class, reachable in a normal workflow, or a fix pattern that already
exists in a fixed issue of this audit. Cost is the estimated now-cost in sessions.

### Tier 1 — rides on a pattern already written and verified (2.2 sessions)

*the sibling High is fixed, so the fix is a repeat of a reviewed change*

| ID | Class | Reach | Effort | N | Why it is a candidate |
|---|---|---|---|---|---|
| M-163 | CR | normal | M | 0.5 | unbounded command output -> OOM; sibling of fixed H-45 |
| M-173 | SEC | precondition | S | 0.3 | root launch builds a shell command from an unquoted path; sibling of fixed H-25 |
| M-176 | SEC | precondition | M | 0.3 | df through a shell with an unescaped mount path; sibling of H-25/H-27 |
| M-070 | FRZ | normal | S | 0.3 | theme tile validation blocks on a FIFO; sibling of fixed H-43 |
| M-045 | DL | normal | S | 0.3 | bookmark names with ";" break the bookmark file; sibling of fixed H-22 |
| M-208 | CR | normal | S | 0.5 | portable automounter runs host tools with the bundle library environment |

### Tier 2 — severe consequence in normal use, new work (3.2 sessions)

*crash or wrong ownership/config write; each needs its own design and test*

| ID | Class | Reach | Effort | N | Why it is a candidate |
|---|---|---|---|---|---|
| M-170 | DL | normal | S | 0.5 | Properties Accept chowns/chmods whatever is at the target name |
| M-168 | CR | normal | S | 0.5 | Enter in the multi-file Properties dialog crashes the application |
| M-172 | DL | normal | S | 0.3 | Properties falls back to uid/gid 32768 when a name is missing |
| M-181 | CR | normal | S | 0.5 | getFilenames never limits the file count (FXMAX for FXMIN) |
| M-210 | CR | precondition | S | 0.3 | a failed preview-loader cache stops the portable app from starting |
| M-192 | DL | normal | S | 0.3 | a new action named after a skipped folder overwrites its definition |
| M-048 | CR | normal | S | 0.5 | closing the password window kills a running root Swordfish mid-operation |
| M-185 | DL | normal | S | 0.3 | root launch ignores portable mode; root-owned files in the portable profile |

### Tier 3 — data placement or mis-target, medium confidence (4.1 sessions)

*needs the finding text re-read before promotion; defer unless the user wants them*

| ID | Class | Reach | Effort | N | Why it is a candidate |
|---|---|---|---|---|---|
| M-023 | DL | normal | S | 0.5 | paste targets the focused row instead of the selected destination |
| M-027 | DL | normal | S | 0.3 | filter shortcut splits one operation across two panes |
| M-030 | DL | precondition | S | 0.3 | bulk rename reports read failures as empty or partial input |
| M-169 | DL | normal | M | 0.5 | bulk rename accepts names with /, . or .. |
| M-183 | DL | normal | S | 0.3 | rename dialog removes the wrong span past the start |
| M-184 | DL | normal | S | 0.3 | rename dialog uses the byte length as overwrite width |
| M-019 | DL | normal | S | 0.3 | right-click adds an unselected item to the acted-on selection |
| M-064 | DL | normal | S | 0.5 | bulk selection assumes row zero is a parent folder |
| M-038 | CR | precondition | S | 0.5 | startup crashes when a shown toolbar is missing from every dock list |
| M-044 | DL | normal | S | 0.3 | Run command leaves cwd changed; later relative paths act elsewhere |
| M-189 | DL | normal | S | 0.3 | removing bookmarks reverts unsaved settings from the registry |

## Register by package

### WP-09 (10 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-043 | CR | normal | M | 0.5 | in rc2 scope | agreed option A; owns-PID registry; evidence from H-27 zombie |
| M-044 | DL | normal | S | 0.3 | candidate | Run command leaves cwd changed; later relative paths act elsewhere |
| M-048 | CR | normal | S | 0.5 | candidate | closing the password window kills a running root Swordfish mid-operation |
| M-162 | WR | normal | S | 0.3 | deferred | command stdin wired to its own output pipe |
| M-163 | CR | normal | M | 0.5 | candidate | unbounded command output -> OOM; sibling of fixed H-45 |
| M-173 | SEC | precondition | S | 0.3 | candidate | root launch builds a shell command from an unquoted path; sibling of fixed H-25 |
| M-174 | WR | normal | S | 0.3 | deferred | su root mode cannot work with the default command |
| M-176 | SEC | precondition | M | 0.3 | candidate | df through a shell with an unescaped mount path; sibling of H-25/H-27 |
| M-185 | DL | normal | S | 0.3 | candidate | root launch ignores portable mode; root-owned files in the portable profile |
| M-201 | DL | normal | S | 0.3 | in rc2 scope | agreed option A; root terminal deletes live archive cache |


### WP-10 (7 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-020 | CR | normal | S | 0.3 | in rc2 scope | panel destruction deletes non-owning links and an owned child |
| M-033 | CR | normal | S | 0.2 | in rc2 scope | context menu leaves its Folder Sizes submenu behind |
| M-051 | CR | normal | S | 0.2 | in rc2 scope | status label deleted twice on explicit panel destruction |
| M-053 | CR | normal | S | 0.3 | in rc2 scope | context-menu panes accumulate for the application lifetime |
| M-057 | CR | normal | M | 0.5 | in rc2 scope | tree API casts real items to an unrelated phantom class |
| M-190 | CR | normal | S | 0.3 | in rc2 scope | sidebar icon cache keyed by pointers to deleted icons |
| M-194 | CR | normal | S | 0.3 | in rc2 scope | StringList leaks removed and retained history nodes |


### WP-11 (9 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-111 | DL | normal | M | 0.5 | in rc2 scope | retention deletes the backup just reported as created |
| M-112 | DL | normal | S | 0.3 | in rc2 scope | retention deletes backups this installation refuses to restore |
| M-115 | DL | normal | M | 0.3 | in rc2 scope | a failed manual backup reports "Backup created." |
| M-116 | DL | normal | S | 0.3 | in rc2 scope | manual and pre-restore backups can miss current settings |
| M-117 | DL | normal | S | 0.3 | in rc2 scope | a failed safety copy is named as a saved recovery point |
| M-118 | DL | normal | M | 0.5 | in rc2 scope | lock does not cover a coherent snapshot or the restore swap |
| M-119 | WR | normal | S | 0.3 | in rc2 scope | metadata and cleanup failures vanish from the backup result |
| M-120 | CR | normal | M | 0.5 | in rc2 scope | background backup start/shutdown lifecycle incomplete |
| M-200 | DL | precondition | S | 0.3 | in rc2 scope | equal XDG homes put the destination inside its own input |


### WP-12 (25 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-026 | FRZ | normal | M | 0.5 | deferred | status updates walk and format the whole selection |
| M-031 | FRZ | normal | M | 0.5 | deferred | script submenus rescan directories on the UI thread |
| M-032 | FRZ | normal | M | 0.5 | deferred | network connection timeouts block the whole window |
| M-042 | FRZ | normal | M | 0.5 | deferred | startAutomounter blocks the GUI thread for up to 10 s |
| M-052 | FRZ | normal | M | 0.5 | deferred | 250 ms sidebar refresh probes every bookmark synchronously |
| M-060 | FRZ | normal | M | 0.5 | deferred | tree hover/navigation bypass the nonblocking remote loader |
| M-061 | FRZ | normal | S | 0.3 | deferred | unchanged bookmark sidebar does quadratic name lookups |
| M-062 | FRZ | normal | M | 0.5 | deferred | folder tree rereads the mount table inside its node loop |
| M-063 | FRZ | normal | M | 0.5 | deferred | every detailed-row repaint re-renders its icon |
| M-072 | FRZ | normal | M | 0.5 | deferred | idle portable windows wait on writers and rehash the profile |
| M-078 | FRZ | normal | M | 0.5 | deferred | list row and menu paints regenerate shared icon pixmaps |
| M-085 | FRZ | normal | M | 0.5 | deferred | exposing one tree row measures every preceding row |
| M-113 | FRZ | normal | S | 0.3 | deferred | backup list opens every marker while Preferences opens |
| M-121 | DL | precondition | M | 0.5 | deferred | restore does two copies and waits for restart on the GUI thread |
| M-153 | FRZ | normal | M | 0.5 | deferred | GUI waits for SVG conversion with no deadline |
| M-156 | FRZ | normal | M | 0.5 | deferred | 64-pixel thumbnail decodes the full original on the GUI thread |
| M-158 | FRZ | normal | M | 0.5 | deferred | background search stats its root on the GUI thread |
| M-160 | FRZ | normal | M | 0.5 | deferred | idle commands keep the GUI event loop busy |
| M-166 | FRZ | normal | M | 0.5 | deferred | preview eligibility reads source files on the GUI thread |
| M-167 | FRZ | normal | M | 0.5 | deferred | one preview queue makes unrelated lists revisit every row |
| M-178 | FRZ | normal | M | 0.5 | deferred | open/save dialog sidebar stats every location synchronously |
| M-191 | FRZ | normal | M | 0.5 | deferred | device list polls every second and can run lsblk on the GUI thread |
| M-193 | FRZ | normal | M | 0.5 | deferred | live custom-action button rescans the whole file list |
| M-195 | FRZ | normal | M | 0.5 | deferred | mount-timeout polling busy-spins on the GUI thread |
| M-196 | FRZ | normal | S | 0.3 | deferred | successful mount probe repeated without a timeout |


### WP-13 (16 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-011 | CR | normal | M | 0.5 | deferred | JAR classification reads an unbounded manifest synchronously |
| M-022 | WR | normal | M | 0.5 | deferred | single click does not implement archive-folder activation |
| M-023 | DL | normal | S | 0.5 | candidate | paste targets the focused row instead of the selected destination |
| M-027 | DL | normal | S | 0.3 | candidate | filter shortcut splits one operation across two panes |
| M-029 | WR | normal | M | 0.5 | deferred | mixed-association View discards resolved archive-member paths |
| M-030 | DL | precondition | S | 0.3 | candidate | bulk rename reports read failures as empty or partial input |
| M-034 | WR | normal | S | 0.3 | deferred | panel Refresh scans the wrong directory first |
| M-035 | COS | normal | S | 0.3 | deferred | Open With can leave the wait cursor active |
| M-036 | FRZ | normal | M | 0.5 | deferred | paste button updates fetch clipboard and stat paths repeatedly |
| M-037 | WR | normal | M | 0.5 | deferred | Compare Sizes traverses twice and hides read errors |
| M-055 | WR | normal | S | 0.3 | deferred | free-space display treats directory mtime as capacity |
| M-056 | WR | normal | S | 0.3 | deferred | tree-zoom commands are Linux-only definitions |
| M-169 | DL | normal | M | 0.5 | candidate | bulk rename accepts names with /, . or .. |
| M-180 | WR | normal | S | 0.3 | deferred | UTF-8 warning in BrowseInputDialog can never appear |
| M-183 | DL | normal | S | 0.3 | candidate | rename dialog removes the wrong span past the start |
| M-184 | DL | normal | S | 0.3 | candidate | rename dialog uses the byte length as overwrite width |


### WP-14 (14 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-016 | WR | normal | S | 0.3 | deferred | Trash header column menu edits the normal layout |
| M-017 | WR | normal | S | 0.3 | deferred | minimise/restore detection uses shared function statics |
| M-018 | WR | normal | S | 0.3 | deferred | drop "restore directory" pollutes history and can navigate away |
| M-019 | DL | normal | S | 0.3 | candidate | right-click adds an unselected item to the acted-on selection |
| M-058 | WR | normal | S | 0.3 | deferred | emptied collapsed folder never regains its expand marker |
| M-064 | DL | normal | S | 0.5 | candidate | bulk selection assumes row zero is a parent folder |
| M-065 | WR | normal | M | 0.3 | deferred | type-to-find rejects non-ASCII input |
| M-066 | WR | normal | S | 0.3 | deferred | file-dialog Columns arrangement performs the Rows action |
| M-067 | WR | normal | S | 0.3 | deferred | sorting moves the item but not the selection anchor |
| M-068 | COS | normal | S | 0.3 | deferred | reused rows keep a stale symlink badge |
| M-069 | COS | normal | S | 0.3 | deferred | selectable labels do not implement Ctrl+C |
| M-070 | FRZ | normal | S | 0.3 | candidate | theme tile validation blocks on a FIFO; sibling of fixed H-43 |
| M-133 | COS | normal | S | 0.3 | deferred | Hide private names leaves some names visible |
| M-134 | WR | normal | S | 0.3 | deferred | first/Fill colour edit the last selected gradient stop |


### WP-15 (10 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-038 | CR | precondition | S | 0.5 | candidate | startup crashes when a shown toolbar is missing from every dock list |
| M-039 | CR | precondition | S | 0.5 | deferred | duplicate dock-list entries create a second toolbar and leak the first |
| M-040 | DL | precondition | M | 0.5 | deferred | toolbar galley save logic inconsistent between docks |
| M-041 | WR | normal | S | 0.3 | deferred | history menus use the de-duplicated index on raw history |
| M-045 | DL | normal | S | 0.3 | candidate | bookmark names with ";" break the bookmark file; sibling of fixed H-22 |
| M-047 | DL | precondition | M | 0.5 | deferred | window after a failed restart has inconsistent save behaviour |
| M-050 | COS | normal | S | 0.3 | deferred | root-window launch errors leave the busy cursor active |
| M-071 | COS | normal | S | 0.3 | deferred | theme refresh alternates tab font weights |
| M-108 | CQ | normal | M | 0.5 | deferred | old shortcut defaults shipped and migrated on every launch |
| M-199 | DL | normal | S | 0.3 | deferred | SMB scheme breadcrumb navigates to local root |


### WP-16 (24 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-090 | WR | normal | S | 0.3 | deferred | comparator file picker has no command mapping |
| M-091 | WR | normal | S | 0.3 | deferred | browsing for a PDF editor forces a program-specific argument |
| M-092 | DL | normal | S | 0.3 | deferred | Restore System Defaults ignores later preferred-tool edits |
| M-093 | WR | normal | S | 0.3 | deferred | immediate restart skips the association reset |
| M-094 | DL | normal | S | 0.3 | deferred | Confirm execute text files overwritten on every save |
| M-097 | DL | normal | M | 0.5 | deferred | failed Apply leaves earlier preferences saved and logs success |
| M-098 | DL | normal | S | 0.3 | deferred | immediate restart can undo Restore tabs |
| M-099 | DL | normal | M | 0.5 | deferred | cached dialog can overwrite newly synchronized preferences |
| M-100 | DL | normal | S | 0.3 | deferred | unavailable translation or failed language save looks like a choice |
| M-101 | WR | normal | S | 0.3 | deferred | sidebar shortcuts edited under keys the sidebar never reads |
| M-104 | DL | normal | S | 0.3 | deferred | cached key editor silently reverses restored bindings |
| M-106 | WR | normal | S | 0.3 | deferred | binding label comparison accepts duplicates, rejects unchanged |
| M-107 | WR | normal | S | 0.3 | deferred | save paths prompt for restart without checking persistence |
| M-110 | WR | normal | S | 0.3 | deferred | modifier press or unrepresentable key can disable a shortcut |
| M-114 | DL | normal | M | 0.5 | deferred | Restore does not check whether rollback restored the settings |
| M-122 | WR | normal | S | 0.3 | deferred | font chooser substitutes the first family for both defaults |
| M-123 | WR | normal | S | 0.3 | deferred | reopening an italic font resets it to regular |
| M-124 | WR | normal | S | 0.3 | deferred | valid custom size falls back to six points |
| M-125 | WR | normal | S | 0.3 | deferred | typed sizes disagree with the selected row and returned size |
| M-126 | WR | normal | S | 0.3 | deferred | filter with no matching fonts still accepts the previous face |
| M-127 | DL | normal | S | 0.3 | deferred | All Fonts changes the saved font format and drops attributes |
| M-128 | COS | normal | S | 0.3 | deferred | at high DPI the font list cannot display a whole row |
| M-129 | WR | normal | S | 0.3 | deferred | Select reopens the committed font instead of the pending edit |
| M-130 | DL | normal | M | 0.5 | deferred | saved theme font overrides a later Normal font change on restart |


### WP-17 (11 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-132 | CR | precondition | S | 0.5 | deferred | panel bounds unioned with uninitialised values in a mockup image |
| M-135 | DL | normal | S | 0.3 | deferred | comparing with the original does not prevent hidden draft edits |
| M-136 | FRZ | normal | M | 0.5 | deferred | off-screen gallery items keep an idle timer scanning the list |
| M-137 | COS | normal | S | 0.3 | deferred | readability grades the wrong background for address text |
| M-138 | WR | normal | S | 0.3 | deferred | replacing an active background at the same path leaves stale pixels |
| M-139 | DL | normal | S | 0.3 | deferred | dropping a colour into a custom well does not save that well |
| M-140 | WR | normal | S | 0.3 | deferred | drop onto the main well leaves the Picker fields stale |
| M-142 | WR | normal | S | 0.3 | deferred | brightness to black loses hue and saturation |
| M-145 | DL | normal | S | 0.3 | deferred | resetting main shading appears to work until the theme is re-read |
| M-147 | WR | normal | S | 0.3 | deferred | Picker contrast treats a transparent background as hidden RGB |
| M-155 | WR | normal | S | 0.3 | deferred | reapplying a live background keeps the old pixels |


### WP-18 (9 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-073 | DL | normal | S | 0.3 | deferred | only the watched registry checks for close errors |
| M-076 | WR | normal | S | 0.3 | deferred | extra mouse buttons reuse the last FOX event selector |
| M-077 | WR | normal | M | 0.5 | deferred | combo key workaround dispatches to every composite first child |
| M-079 | WR | normal | S | 0.3 | deferred | Caps Lock breaks shifted letter accelerators |
| M-081 | COS | normal | M | 0.5 | deferred | repainted icon can keep its old disabled image |
| M-082 | COS | normal | S | 0.3 | deferred | short scrollbar can have negative thumb travel |
| M-083 | COS | normal | M | 0.5 | deferred | indicator painting scales independently of row geometry |
| M-084 | COS | normal | M | 0.5 | deferred | scaling shifts root expand boxes off the left edge |
| M-086 | WR | normal | S | 0.3 | deferred | context menu Copy/Cut/Paste act on the whole field |


### WP-19 (10 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-164 | DL | precondition | M | 0.5 | deferred | desktop-entry parsing changes quoted arguments and file placement |
| M-165 | FRZ | normal | M | 0.5 | deferred | Open With rescans installed applications twice |
| M-168 | CR | normal | S | 0.5 | candidate | Enter in the multi-file Properties dialog crashes the application |
| M-170 | DL | normal | S | 0.5 | candidate | Properties Accept chowns/chmods whatever is at the target name |
| M-171 | WR | normal | S | 0.3 | deferred | Properties refuses to rename a read-only file in a writable folder |
| M-172 | DL | normal | S | 0.3 | candidate | Properties falls back to uid/gid 32768 when a name is missing |
| M-177 | WR | normal | M | 0.5 | deferred | Properties rename before later checks leaves a stale dialog |
| M-179 | FRZ | normal | S | 0.3 | deferred | multi-file owner change re-reads passwd/group per file |
| M-181 | CR | normal | S | 0.5 | candidate | getFilenames never limits the file count (FXMAX for FXMIN) |
| M-182 | FRZ | normal | S | 0.3 | deferred | selecting items rebuilds the whole file name field per event |


### WP-20 (7 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-148 | WR | normal | S | 0.3 | deferred | installed icon index is truncated and valid icons are missed |
| M-149 | FRZ | normal | M | 0.5 | deferred | warm single-icon lookup reparses metadata and stats twice |
| M-150 | WR | normal | M | 0.5 | deferred | named-action icon chooser keeps deleted paths, misses additions |
| M-151 | WR | normal | S | 0.3 | deferred | same-second SVG edit keeps showing the old rendering |
| M-152 | WR | normal | S | 0.3 | deferred | SVG cache hit still requires a converter; discovery accepts non-executables |
| M-188 | WR | normal | S | 0.3 | deferred | missing or commented XDG user-dir keys create bogus places |
| M-189 | DL | normal | S | 0.3 | candidate | removing bookmarks reverts unsaved settings from the registry |


### WP-21 (1 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-192 | DL | normal | S | 0.3 | candidate | a new action named after a skipped folder overwrites its definition |


### WP-22 (3 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-198 | WR | precondition | M | 0.5 | deferred | interrupted command-link updates strand ownership state |
| M-207 | WR | normal | S | 0.3 | deferred | automounter mounts any newly added filesystem, removable or not |
| M-208 | CR | normal | S | 0.5 | candidate | portable automounter runs host tools with the bundle library environment |


### WP-23 (3 Mediums)

| ID | Class | Reach | Effort | N | Decision | Note |
|---|---|---|---|---|---|---|
| M-209 | SEC | normal | L | 1.0 | deferred | portable bundles ship end-of-life Debian 10 decoders; build-policy decision |
| M-210 | CR | precondition | S | 0.3 | candidate | a failed preview-loader cache stops the portable app from starting |
| M-212 | CQ | normal | S | 0.3 | deferred | ten source files missing from po/POTFILES.in; 429 messages untranslatable |

## rc2 risk statement

- Of 159 deferred Mediums, **42 are data-loss class** (M-019, M-023, M-027, M-030, M-040, M-044, M-045, M-047, M-064, M-073, M-092, M-094, M-097, M-098, M-099, M-100, M-104, M-111, M-112, M-114, M-115, M-116, M-117, M-118, M-121, M-127, M-130, M-135, M-139, M-145, M-164, M-169, M-170, M-172, M-183, M-184, M-185, M-189, M-192, M-199, M-200, M-201), **19 crash class** (M-011, M-020, M-033, M-038, M-039, M-043, M-048, M-051, M-053, M-057, M-120, M-132, M-163, M-168, M-181, M-190, M-194, M-208, M-210) and
  **3 security class** (M-173, M-176, M-209). **31 are GUI-freeze class** (M-026, M-031, M-032, M-036, M-042, M-052, M-060, M-061, M-062, M-063, M-070, M-072, M-078, M-085, M-113, M-136, M-149, M-153, M-156, M-158, M-160, M-165, M-166, M-167, M-178, M-179, M-182, M-191, M-193, M-195, M-196).
- 17 of the data-loss or crash items are already in rc2 scope (WP-10, WP-11 and the two kept
  WP-09 items); 22 more are promotion candidates, including the 2 security and 1 freeze items
  of Tier 1. The remaining 22 need an unusual precondition or a hostile input, or are
  settings-integrity issues that the WP-11 backup work is designed to contain.
- rc2 ships with no *known* data-loss defect reachable in a normal workflow **only if** the
  candidate tiers chosen by the user are fixed first; otherwise the release notes must list
  the remaining data-loss items above as known limitations.
- Every row is a reading of the audit text, not a fresh reproduction: an item marked deferred
  here still needs its own baseline/fixed evidence before it is closed.

## Verify before re-fixing

These candidates share a defect pattern that a closed package already fixed, so the first
step is to check whether the fix covers them (do not re-fix what is already fixed):

| ID | Fixed sibling | Check |
|---|---|---|
| M-163 | H-45 (bounded command output) | whether the bounded pipe covers the command-output capture path |
| M-173, M-176 | H-25 (unquoted shell path) | whether the quoting helper is used by the root launch and the Properties `df` call |
| M-070 | H-43 (non-file theme entry) | whether the FIFO gate covers theme tile validation |
| M-045 | H-22 (theme name with `;`) | whether the shared name validator covers bookmark names |
| M-208 | H-27 (`xf_restorehostenv`, `xf_hostenvironment`) | whether the automounter child uses the host environment |
| M-019 | WP-06 right-click selection fix | whether the context-menu selection case covers an unselected row |

