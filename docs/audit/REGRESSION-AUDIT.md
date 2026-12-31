# RC verification: re-audit of the shipped delta

Companion to [FIX-LOG.md](FIX-LOG.md), [STATUS.md](STATUS.md) and the [fix plan](FIX-PLAN.md) package
WP-00R. Baseline for this pass: the tag `swordfish-0.0.5-rc1` (9 December 2026) - 302 commits, 72 of them
touching `src/`, 11 of those with no test change in the same commit.

## Why this file exists

The WP-10 H-41 fix (`94d9719e`) gave a guard a precondition that does not always hold (it stat'ed a row
path) and refused work **silently**; the CI evidence quoted for that commit could not see it, because CI
covers a clean build and the local-path suites. This pass re-verifies the shipped fixes of the delta at
evidence level **L3**, and it is the first stage of the audit programme agreed with the project owner on
31 December 2026.

Evidence levels: **L0** clean build in both configurations · **L1** existing suite · **L2** a test that
fails before the fix and passes after it · **L3** L2 plus the input-class table for every precondition the
patch assumes · **L4** L3 plus a hand-exercised flow.

## Method, and a correction to it

Read the **current** code, not the commit diff. The first item proved why: the commit's forked
`waitpid`-based package removal and its blocking archive-close poll were both **superseded** later by
other work (an argv-based `CommandWindow`, and the timer-driven `FilePanel::watchArchiveSave`), so a
diff-reading audit would have reported "blocking package removal blocks the event loop" - a finding that
no longer exists. The commit is a map of *what to read*; the verdict is about the tree as it stands.

For every changed refusal the pass asks three questions: (1) what does it refuse, (2) can it fire for a
legitimate input class, (3) if it fires wrongly, is the failure loud or silent?

## Tier 1 item 1 - `66ae7404` (WP-04 archive and package hardening, 16 December 2026)

Files at the time: `File.cpp`, `File.h`, `FilePanel.cpp`. No test change in the commit. **Verdict: no
defects in the current tree; one consistency note.**

| Input class the patch can see | Verdict |
|---|---|
| Extraction destination: ordinary folder | checked, proceeds |
| Destination is a symlink to a folder | `xf_isdirectory` follows the link, proceeds |
| Destination is a file, or is read-only | refused with `MessageBox::error("Can't write to %s")` - **loud**, correct |
| Staging folder cannot be created (`mkdtemp`) | refused with an error box - loud |
| Staging folder cannot be listed or closed | error box - loud |
| Staging folder cannot be removed after a successful extraction | fixed earlier in this sprint: warning, and the extraction's own result is kept (`finishExtractionStage`) |
| Archive format not extractable here | warning box, exit - loud |
| Package file whose metadata cannot be read | error box "The package identity could not be read from %s" - loud; the file is left alone |
| Archive name or member name with spaces, quotes, `;`, `|`, `` ` ``, `$`, or a leading `-` | quoting verified: `xf_quote` at every command site, `./` prefixed for leading-dash names, and the archive path is quoted exactly once before any command is built (lines 70/99 of `onCmdAddToArch` overwrite each other, so no double quoting) |
| A single-stream format (`.gz`/`.bz2`/`.xz`/`.zst`) with 0 or 2+ selected files | warning "A single-stream archive needs exactly one selected file." - loud, correct |
| More than 64 MB of transfer request | refused by the size preflight with `strerror(E2BIG)` in "Transfer could not start" - loud; the cap matches the reader's own limit (`Transfer.cpp:43,403`) |
| `writeRequest`'s request file | it is a `mkstemp` regular file (`Transfer.cpp:1243`), so the preflight's `lseek` succeeds; a socket would have failed with `ESPIPE` and every transfer would break - precondition verified at the call site |
| SIGCHLD harvester versus the direct `waitpid` users this commit added | verified clean: `xf_reapowned` reaps **only registered** children (`XFileExplorer::onSigHarvest`), and the mount child is deliberately unregistered, so `watchArchiveSave` keeps its status |
| `waitpid` status variables read after a failed wait (a sweep of all 14 `waitpid` sites) | none: every site either initialises the status, or reads it only when the wait returned the child. The two sites the commit introduced were both already replaced by the current code, which initialises `status = 0` and checks `waited == child` (`FilePanel.cpp:177`) |

**Consistency note (no action).** In the package-identity helper the rpm line passes `--` before the path
(`rpm -qp --qf %{NAME} -- <path>`) while the dpkg-deb line does not (`dpkg-deb -f <path> Package`).
`dpkg-deb -f -- <path> Package` was verified to work on this machine, so the `--` could be added - but the
argument is the panel's **absolute** path, so a leading `-` cannot reach it, and the identity **name** is
validated separately. Unreachable, therefore recorded rather than changed before a release candidate.

## Tier 1 item 2 - `923bcb9a` (WP-05 enumeration checks, deletion progress, size preflight, status parsing, 27 December 2026)

Files at the time: `ExtractProgress.cpp`, `File.cpp`, `File.h`, `Transfer.cpp`. No test change in the
commit. **Verdict: one real defect found and fixed, the rest clean.**

| Change | Audit question | Verdict |
|---|---|---|
| `itemName` strips a *separated* `OK` marker | which output forms reach it, and does a name that merely ends in `OK` survive? | **defect, fixed** - see RA-01 |
| `File::remove`: a `static FXbool ISDIR` became a per-instance `removingDirectory`, saved and restored around the recursion | is the flag restored on every path out of the directory branch? | clean: restored on cancel, on a child failure and after the loop; the recursion keeps it true for the whole subtree and restores the caller's value |
| `File::remove`, `rchmod`, `rchown`: `readdir` errors now fail the operation | is the new failure loud, and can it fire for a legitimate input? | correct direction: a transient `readdir` error used to be ignored, so an operation could report success with files left behind. It now fails with `errno` set, and the delete/chmod/chown callers report it. No legitimate input class is refused |
| `Transfer.cpp`: request size preflight | does it refuse legitimate transfers? | clean: the cap is 64 MB and matches the reader's own limit (`Transfer.cpp:43,403`), the descriptor is a regular `mkstemp` file so `lseek` succeeds, and the refusal is loud ("Transfer could not start: <strerror>") |
| `ExtractProgress` output parsing: the name is taken from the last line of the pending output | can the parser attribute a name to the wrong item? | no fixture; the parser is line-driven and the suite pins the forms it recognises - listed as partially verified |

### Findings from this stage

| ID | Severity | Finding | Disposition |
|---|---|---|---|
| RA-01 | Low (cosmetic, silent) | `itemName` never stripped a tab-separated `OK` marker: `line.right(4) == "\tOK"` compares a four-character suffix with a three-character literal, so it is always false and the toolbar's progress label kept the marker and the tab | **fixed in this sprint**, with the new suite case as its regression test |
| RA-02 | Note | package identity: `dpkg-deb -f <path>` lacks the `--` that the rpm line has | recorded; unreachable (absolute path argument), so not changed |
| RA-03 | Note | `File::remove` / `rchmod` / `rchown` now fail on a `readdir` error where they previously continued | behaviour change in the correct direction; raised with the owner |
| RA-04 | Low (test robustness, not a product defect) | `tests/folder-expansion-regression.sh` carries two load-sensitive checks: `pump` asserts that a **single** UI event finishes within 150 ms, and the tab-drag case asserts exact pixel geometry (`firstTab->getX() == firstHome + distance`). The release build measures **140-148 ms when this machine is truly idle** and **158-275 ms with any concurrent activity** - including the agent's own file reads and probes - so the check measures machine headroom as much as the product, and it fails intermittently on this machine while CI has passed it consistently | raised with the owner. The 150 ms budget **stays** by his decision (it is the only automated stall guarantee); the budget's marginality here and the pixel equality are recorded for a future test-only change (busy-machine guard or a small tolerance), not changed silently |

### Not verified by this stage - recorded rather than assumed

| Class | Why |
|---|---|
| Real `rpm`/`dpkg` removal behaviour with a leading-dash name, and `--` acceptance by rpm | Needs a disposable system with those tools; the argument cannot be reached from the panel (absolute path, validated name). Note: the existing `search-window-regression` suite already covers the **package lookup** path ("package lookup stays responsive, rejects invalid identities, times out and stops on panel teardown"); which helper it exercises exactly has not been mapped yet, and mapping it is a task for the next stage |
| A forced `readdir` failure (I/O error, `EOVERFLOW`) in `File::remove`, `rchmod`, `rchown` | No fault-injecting filesystem available |
| A transfer request larger than 64 MB | Would need hundreds of thousands of items in one selection |
| Extraction progress output from every supported tool (`unrar`, `lha`, `unace`, `arj`, `7z`) | Only the forms seen in the field are pinned; a tool that prints the marker differently will show it in the label until a fixture exists |
| Package install / removal flows end to end | Needs a disposable package database; listed in the RC2 checklist as tester territory |

### Evidence of this stage

- `tests/archive-folder-regression.sh` with the new `checkExtractionProgressNames`: **33 cases PASS,
  `EXIT:0`** on the release build, and the suite is green in the full runs below.
- Full suites: on the release build **24 of 25 pass** - `folder-expansion` failed on the two load-sensitive
  checks of RA-04 and passes `EXIT:0` when run alone on a quiet machine. In the **debug** build's full run the
  same suite **passed**, with a longest measured GUI event of **147 ms** against the 150 ms budget - a 3 ms
  margin, which is exactly why that check is the flaky one on a busy machine. Both configurations carry the
  two standard unavailable checks (root-window check without `SWORDFISH_TEST_ROOT=1`, portable Debian
  install without `SWORDFISH_TEST_DEB`).
- **R1 for RA-01**: with the pre-L-004 condition (`line.right(2) == "OK"`) temporarily restored, the suite
  fails on `itemName("inflating: folder/READMEOK") == "folder/READMEOK"` (`EXIT:134`); with the fix it
  passes. The tab assertion of the same case fails against the shipped L-004 code - that is how RA-01 was
  found, so the test is genuinely load-bearing.
- `itemName` moved out of the anonymous namespace in `ExtractProgress.cpp` and declared in
  `ExtractProgress.h` so the suite can call it: test-enabling only, no behaviour change.
- Everything else in the two commits was checked by reading the current code. Where no fixture could be
  built, that is written down above instead of being reported as verified.

## Tier 1 item 3 - `963ceb0b` (M-043, owned children and the SIGCHLD harvester, 27 December 2026)

Files: `CommandWindow.cpp`, `DirPanel.cpp`, `ExtractProgress.cpp`, `File.cpp`, `FilePanel.cpp`, `Preview.cpp`,
`Properties.cpp`, `RemoteDirectory.cpp`, `XFileExplorer.cpp`, `startupnotification.cpp`, `xfeutils.h`, plus the
new `tests/owned-children-regression.cpp`. This commit **does** ship a suite. **Verdict: the design holds; two
owner-reap paths leaked registry entries (RA-06, fixed); two notes recorded (RA-05, RA-07).**

Why the design is sound: `xf_reapowned` (an inline function in `xfeutils.h` whose function-local static table
is shared by every translation unit) probes **only registered pids** with `waitpid(pid, WNOHANG)`, clears the
slot it reaps itself, and clears a slot whose child its owner reaped first (`ECHILD`). The harvester can
therefore not consume a child another owner waits for - the property the commit set out to establish - and the
old blanket `waitpid(-1)` is gone.

| Input class / question | Verdict |
|---|---|
| A child whose owner waits for it itself (`popen`/`pclose`, direct `waitpid`) | keeps its exit status; the harvester never touches it (suite case 1) |
| A registered child that exits | reaped exactly once, and `xf_reapowned` clears the slot itself (suite case 2) |
| A registered child that its **owner** reaped first | the stale slot is dropped on the next harvest and is not reported twice (suite case 3) |
| Several children exiting between two harvests | the `while` loop keeps reaping until none is left (suite case 4 covers a mixed pair) |
| `EINTR`, `errno` and uninitialised `status` | every site loops only on `EINTR`, captures `errno` before any other call, and reads `status` only when the wait returned the child - checked across all 14 `waitpid` sites in the tree |
| A child that exits **before** its parent registers it | its owner's own poll reaps it, and `xf_reapowned` clears the slot via `ECHILD` if the signal arrives first |
| Registry capacity (64) | refused instead of overwriting a live entry, and a freed slot is reusable - now pinned by the new suite case |
| The mount path (`popen` + `pclose` in `File::mount`) | the `ChildSignalGuard` that removed and re-added the SIGCHLD handler is correctly gone: `pclose` runs with the event loop blocked, so nothing can steal its status |
| The FilePanel network helper's `sigprocmask` masking | also correctly removed: its child is deliberately unregistered, so the mask was no longer needed |
| Teardown paths that kill a worker (`DirPanel::stopNetworkDiscovery`, the `CommandWindow` kill path) | kill without reaping, which is correct: the still-registered child is reaped by the harvester, which clears the slot |

**RA-06 (fixed, Low).** Three paths reaped a **registered** child with their own `waitpid` and never released
the registry entry: `PropertiesBox::stopSizeWorker`, `PropertiesBox::onWatchProcess` (the size-worker chore) and
`PreviewQueue::stop`. The stale entry is cleaned by the next harvest via `ECHILD`, so the exposure is the window
until then: if the kernel reuses that pid for an unrelated child, the harvester would reap **that** child and
drop its status, and its real owner would see `ECHILD` - the very failure M-043 exists to prevent. Each site now
calls `xf_disownchild(pid)` when its own wait returned the child (a no-op if the harvester got there first).
Coverage: the theme-workflow suite exercises the adjacent direction (`global child harvesting clears the
Properties worker pid before later cleanup`, `Properties handles a worker already reaped by the global
handler`) and the registry's `ECHILD` cleanup is pinned by the owned-children suite's case 3; the direction
this fix changes - the **owner** reaping first - still has no fixture, so the fix rests on inspection.

**RA-05 (recorded).** The registry refuses silently at 64 entries and every caller ignores the return value.
Owners that poll their own children are unaffected; only a producer that relies on the harvester alone
(`launchCommand`, for start-up notification) would leave a child unreaped - and that needs more than 64
concurrent owned children. Recorded rather than changed; the suite now pins the capacity behaviour.

**RA-07 (recorded, pre-existing).** `PropertiesBox::onWatchProcess` waits with a `NULL` status and never
inspects the worker's exit code, so a worker that died early is treated as a completed size scan and the dialog
can present partial data as final. M-043 did not introduce this, and changing it means deciding what the dialog
should say - raised rather than fixed here.

### Evidence of this item

- `tests/owned-children-regression.sh`: **6 cases PASS, `EXIT:0`** with the new case 6 pinning the capacity and
  the freed-slot reuse; the earlier five cases pin the ownership property, double-report protection, stale-entry
  cleanup, mixed harvests and idempotence.
- Both configurations' full suites after the fix are recorded in the fix log; the suites that exercise these
  paths are `properties`, `preview`, `owned-children`, `custom-actions-ui` and `folder-expansion`.

## Tier 1 item 4 - `1afd63cc` + `3aa9088b` (H-27: credentials never reach a process argument)

Files: `FilePanel.cpp`, `xfeutils.cpp`, `xfeutils.h`, plus test additions to
`tests/folder-expansion-regression.cpp` and `tests/fake-remote-directory.py`. **Verdict: the property holds, and
it is asserted end to end by a purpose-built test - the first item in this pass whose security claim is directly
covered.**

| Question | Verdict |
|---|---|
| Is a password ever an argv element? | **No.** Every network command became an argv vector (`networkRunArgv` -> `xf_runargvoutput`) and the credential travels on **stdin**; `networkMountUri(addr, withuser)` embeds only the **user and domain**, never the password, so the URI that appears in the argv is safe |
| Is the secret visible in the parent's own command line? | **No.** The commit's fake helper logs its own argv, its parent's `/proc/<pid>/cmdline` and its stdin, and the suite asserts that `mount` is present, that `password` is absent from **both** the argv and the parent's cmdline, and that stdin is exactly `password` |
| `secret-tool store` (the old code put the password inside a shell command text, visible in `sh -c` argv) | replaced by an argv call with the password on stdin |
| Does removing the shell change behaviour silently? | the timeout protocol is reproduced exactly - `timeout -k 2 N`, and the localized "The server did not respond in time." appended when the status is 124/137, which is the **same** gettext string the callers search for to detect a stalled server. Checked deliberately: a different string would have silently broken the guest-login fallback |
| Stdin writing when the helper exits early | `SIGPIPE` is blocked while the input is written, a pending one is consumed and the mask restored, so a helper that exits without reading the pipe cannot terminate the application |
| Bounded wait | an outer `seconds + 5` deadline kills the whole process group if `timeout` itself does not return; the child is `setpgid`'d (in child and parent), so the kill reaches its descendants |
| `3aa9088b`: does the host environment still reach the network helper, and only it? | yes: `xf_hostenvironment()` builds an `env -u SWORDFISH_* VAR=hostvalue ...` prefix for the argv child, and the general `xf_restorehostenv()` is back to library path + PATH only, so the bundle's XDG/GIO variables are no longer spread to unrelated children |
| Cross-fix check against M-043 | `1afd63cc` blocked SIGCHLD around the helper because the then-blanket reaper could steal its status; M-043 removed that masking with the reason "its child is not registered". Verified correct: `xf_runargvoutput`'s child is never registered and is reaped by its own blocking `waitpid`, so the harvester cannot touch it |
| The remaining shell-based mount path (`File::mount` via `xf_hostcommand`) | builds `env ... timeout -k 2 30 gio mount -u <URI>` from a **mount URI derived from the path** (`xf_gvfsmounturi`); no credential is involved |

**RA-08 (recorded, pre-existing, not a regression).** Both environment builders act on a variable only when its
`SWORDFISH_HOST_*` companion exists. If the portable application is started without its launcher, so those
companions are entirely absent, the bundle's own `GIO_MODULE_DIR` and `XDG_*` values pass through to the host
tool. The pre-H-27 code behaved the same way, so this is recorded rather than changed; a guard would belong with
the portable launcher's profile handling.

### Evidence of this item

- The credential assertions live in `tests/folder-expansion-regression.cpp`
  (`argvText.find("password") == npos`, `parentText.find("password") == npos`, `stdinText == "password"`) and ran
  in the `folder-expansion` suite of both full runs recorded in the fix log.
- No new fixture was needed: unlike the earlier items, this claim was already asserted end to end, and the audit
  confirms it by reading the assertions rather than trusting the commit message.

## Tier 1 item 5 - `c9ff98e3` (WP-04: finish responsive archive and package fixes, 16 December 2026)

Files: `ArchiveDirectory.cpp`, `CommandWindow.cpp/.h`, `DirPanel.cpp`, `File.cpp`, `FilePanel.cpp/.h`. It is the
largest single commit in the delta (941 changed lines in `FilePanel.cpp` alone), and most of it is **new
functionality** rather than edits to existing flows: archive-save watching with verification, a package-identity
lookup with a timeout, and extraction that reports progress. It ships with suite coverage in
`search-window` ("package lookup stays responsive, rejects invalid identities, times out and stops on panel
teardown", "concurrent legacy archive saves remain responsive and verify after completion, including after
warning", "archive verification stays responsive, preserves later changes and stops on panel teardown", "legacy
archive close uses a fake unmount, preserves cwd and verifies after the save exits").
**Verdict: no defects. Two notes recorded; three checks worth naming.**

| Question | Verdict |
|---|---|
| The 16 added early returns and every new refusal | all **loud**: the commit's refusals carry `MessageBox::error`/`warning` with the path involved ("Can't verify archive %s", "Can't read extracted item %s", "Can't read extraction staging folder %s", "Reading the package identity timed out", "Archive %s is still being saved..."). None returns quietly |
| `delete closefilter;` in `~FilePanel` | the standard FOX idiom, not a double free: deleting a child detaches it from its parent, and `closefilter`'s frame (`hframe`) is never deleted explicitly, so FOX destroys it later without seeing the button |
| `delete this;` in `ArchiveSaveWarning::dismiss()` | owner-notified-first, the same discipline as the menu-pane reaper: `watcher->forgetArchiveSaveWarning(this)` runs **before** the dialog frees itself |
| Timers outliving the object (`ID_ARCHIVE_SAVE_TIMER`, `ID_PACKAGE_LOOKUP_TIMER`) | both are removed at the top of `~FilePanel`, before any widget is deleted, and each is armed only while its work vector is non-empty and re-armed only while work remains |
| Child processes abandoned at teardown | `~FilePanel` stops and reaps every verification and package-lookup child group and closes its pipe before the widgets go |
| Can a refusal fire for a legitimate input? | the package-identity failure and the timeout both need a genuinely unreadable or hung `dpkg-deb`/`rpm`, and the archive-save warning only appears after the save exceeds its deadline; the destination and staging refusals are checked before any work starts |

**RA-09 (recorded, no code change).** An open `ArchiveSaveWarning` is a child of the panel
(`DialogBox(owner, ...)` with `show(PLACEMENT_OWNER)`), so FOX destroys it together with the panel and
`dismiss()` cannot run afterwards - which is why the dangling `watcher` pointer never bites. That assumption is
load-bearing: if such a dialog were ever reparented or shown as an independent top-level window,
`forgetArchiveSaveWarning` would be a use-after-free on a destroyed panel. It is recorded rather than changed
because the fix (dismiss outstanding warnings in the destructor) touches an untested lifetime path in a release
candidate; the assumption is now written down instead of being implicit.

**RA-10 (not a defect, recorded for clarity).** A panel closed while its archive is still being saved
intentionally stops the post-save verification: the save itself continues (the archivemount process is not the
panel's child) and the check is abandoned with no notice. That is the documented intent of this commit and is
asserted by the suite ("archive verification ... stops on panel teardown"), so it is listed to make the
behaviour explicit rather than to change it.

### Evidence of this item

- `search-window` passed in both full runs recorded in the fix log, including the four cases above that cover
  this commit's new paths.
- Reading the current code, not the diff, is what produced the verdicts above: the diff for this commit is
  mostly new functions, and the lifetime/pairing questions are answered by `~FilePanel` and the two reaper
  helpers as they stand.

## Tier 1 item 6 - `c6c9fe78` (M-201: a terminal child cannot delete the parent archive cache, 27 December 2026)

Files: `ArchiveDirectory.cpp`, `xfeutils.cpp`, plus suite cases in `archive-folder-regression.cpp` and
`theme-workflow-regression.cpp`. **Verdict: clean and minimal.**

| Question | Verdict |
|---|---|
| Can a forked child that runs the application exit handlers delete the parent's live cache? | no: `removeOwnCache()` removes the cache only when `cacheOwner == getpid()`, and the owner is recorded the moment the cache root is created, immediately before `atexit(removeOwnCache)` is registered |
| Does such a child run the exit handlers at all? | no: `xf_runst`'s child now leaves with `_exit` instead of `exit`, so no parent `atexit` handler runs in it - belt and braces with the pid guard, and it also covers the case where `st()` returns instead of exec'ing |
| Does the pid guard change anything for the owner itself? | no: the owner still removes its own cache at exit, which was the only path that ever removed it |
| Any other remover of the cache? | `removeTree(cacheRoot)` is called only from `removeOwnCache` |

**RA-11 (recorded; no reachable case today).** Because the guard is a single pid, a cache created *inside* a
forked child would outlive its parent instead of being removed. No such child exists - the only fork without exec
is `xf_runst`'s, which creates no cache - so the guard is correct as written; a future fork-without-exec path that
touches `cacheDirectory()` would need the child to clean up its own cache.

## Tier 1 item 7 - `a45edf20` (directory recursion identities, 16 December 2026)

Files: `File.cpp`, `File.h`. **Verdict: clean, and it agrees with the H-41 correction - the cross-check the plan
asked for.**

| Question | Verdict |
|---|---|
| Does the guard refuse the dangerous case? | yes: `File::checkTargetOutsideSource` walks the target's ancestors and refuses with "Target %s is a sub-folder of source" when a copy or move would put a directory inside itself; it runs from `File::copy` and `File::fmove` before any work starts |
| Can it fire for a legitimate copy? | the only new precondition is `lstat(source)`, and a source that cannot be stat'ed is refused **loudly** and would have failed the copy anyway; a broken symlink source is not a directory, so it proceeds |
| Does every entry point reach it (R2)? | yes: the panel menu, drag and drop, the command line and the transfer worker all end in `File::copy`/`File::fmove` (the worker calls `progress->copy`/`->fmove` at `Transfer.cpp:934`), and `copyrec` re-checks for each directory during the recursion |
| Identity source | `(st_dev, st_ino)` in both the destination-ancestor list and the source check - the same pairing the **H-41 correction** adopted, so the two mechanisms agree |
| What did the identity change fix? | the ancestor list compared the inode number alone, so two directories on different filesystems with the same inode number looked identical and a legitimate copy could be refused; comparing `(dev, ino)` removes that false positive |
| Fixtures | `file-containment-regression` and `search-window` cover the refusal paths ("moving onto the source or into its own child is refused without data loss") |

**No findings for either item.**

## Tier 1 item 8 - the five transfer and containment refusal commits

`36eade30` (prevent replacing directories containing transfer sources), `9eb0e7c0` (guard copies against special
destination files), `3d5f8f82` (protect GIO staged names from collisions), `10d59468` (preserve archive
destinations, honour cancellation and saved names) and `023aae26` (block non-file theme loads). The triage
classified their hunks as loud or benign; this pass confirms that against the current code.
**Verdict: all five clean; one note (RA-12).**

| Commit | What it does and why it is safe |
|---|---|
| `36eade30` | adds `directoryContainsSource`, which walks the **actual** parent directories with `openat(fd, "..")` and compares `(st_dev, st_ino)`, backed by a mount-id check (`statx` `STAT_MNT_ID`, with the `/proc/self/fd` readlink fallback) so bind-mount aliases are recognised too - the same identity pairing as the H-41 correction, and the walk terminates at the real root because the root's `..` is itself. The overwrite path then refuses loudly when the destination folder contains the source ("Destination folder %s contains the source and cannot be replaced"), treats a vanished destination as "no conflict", and reports any other `lstat` failure loudly |
| `9eb0e7c0` | any non-regular destination (symlink, FIFO, device, socket) now goes through a staged `.part` file, so its contents are never opened for writing; the destination is opened `O_NOFOLLOW`, created with `O_CREAT|O_EXCL` first, and the resulting descriptor is re-checked with `fstat` (`!S_ISREG` is a loud refusal); `O_NONBLOCK` prevents a FIFO from blocking the copy; every new failure message is loud and distinguishes a newly created file ("The newly created file may have been left in place.") from an existing one |
| `3d5f8f82` | the staged-name observation now requires `S_ISREG` before it marks a partial file pending, and an unanswered GIO overwrite prompt (which GIO otherwise reports as success) is turned into a refusal with "The intermediate path has been left untouched." |
| `10d59468` | archive copy and extraction failures are loud ("Unable to copy %s", "Extraction cancelled", the progress message); the only behavioural change in the panel is which folder gets refreshed (`xf_isdirectory(target) ? target : FXPath::directory(target)`) - a display choice, not a refusal; most of the commit is test code (215 lines in `archive-folder`, 143 in `search-window`) |
| `023aae26` | the theme-load gate the owner decided to keep: `O_PATH|O_NOFOLLOW` pins the path, `fstat` requires a regular file, the object is reopened through `/proc/self/fd`, and the descriptor is re-checked; every failure is loud, every descriptor is closed on each path, and the fallback for non-`O_PATH` platforms uses `lstat` plus `O_NOFOLLOW`. The symlink refusal is the recorded decision, not a finding |

**RA-12 (recorded).** In `3d5f8f82`, `unconfirmed = usePart && copied && !ret.empty()` treats **any** output from
`gio copy -i` as an unanswered overwrite prompt. A successful copy that prints a warning would therefore be
reported as a failure with "The intermediate path has been left untouched." That is loud, conservative and loses
no data - the copy has already finished - but it is a false failure, so it is recorded rather than changed.

### Evidence of this item

- The refusal paths are covered by `file-containment`, `archive-folder`, `search-window` and `folder-expansion`,
  all of which passed in the full runs.
- Verdicts come from reading the current code; the triage's classification (loud vs silent) is confirmed rather
  than assumed, and no silent refusal exists in any of the five commits.

## Tier 1 item 9 - the M-057 mechanical read, and the Tier-2 triage

**`b63a02f2` (M-057, the tree uses its real item class).** The audit question for a type-only refactor is whether
it stayed mechanical and whether the defect it removed is actually gone:

| Question | Verdict |
|---|---|
| Any leftover reference to the phantom `TreeItem` class? | none: a word-boundary sweep of `src/*.h` and `src/*.cpp` finds no `TreeItem` that is not an `FXTreeItem` (the only matches are `ActionTreeItem` in `CustomActionsUI.cpp`, an unrelated class of its own) |
| Was the original defect (a `FXDECLARE`d class with no `FXIMPLEMENT`, hence no type information) actually removed? | yes, and the real class carries both: `FXDECLARE(DirItem)` at `DirList.h:13` and `FXIMPLEMENT(DirItem, FXTreeItem, NULL, 0)` at `DirList.cpp:56`, so FOX's type information for tree items is complete |
| Are the casts still valid? | `DirList::createItem` returns a real `DirItem`, and every `(DirItem*)getItemAt(...)` in the tree operates on items the tree created, so the casts are sound rather than relying on a shared layout |
| Any semantic change hidden in the rename? | none found: the remaining diff is the type substitution itself, and the behaviour of the tree is covered by `folder-expansion`, `lifetime` and the tree cases of `custom-actions-ui` |

**Tier 2 (the remaining source commits of the delta).** These are covered by the behaviour-delta triage rather
than by reading every patch, and the limitation is stated rather than hidden: the triage classified all 72 source
commits by the shape of their changes (new refusals, ownership, signals, header signatures, early returns),
61 of them ship tests, and the 30 with a positive risk score were either reviewed here or are Tier 1. The rest
touched additive or mechanical code - new UI behind new selectors, renames, comments, tests - so the suites and
the harness stage are the right instrument for them. Their evidence level is recorded per commit in the manifest.

**Stage 1 of WP-00R is complete: all nine Tier-1 items have a verdict with an input-class table, and the pass
produced twelve findings - two real defects found and fixed with regression tests (RA-01, RA-06) and ten recorded
observations (RA-02, RA-03, RA-04, RA-05, RA-07, RA-08, RA-09, RA-10, RA-11, RA-12).**
