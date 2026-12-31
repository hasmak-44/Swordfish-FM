# Local test build manifest - `0.0.5-rc1-fix1.<date>-<time>`

Scope: the whole delta between the tag `swordfish-0.0.5-rc1` (9 December 2026) and this build - 302 commits, of
which **72 touch `src/`**. This is a **local test build** handed to the project owner for his own testing. It is
not a tag and not a release.

## Evidence level per source commit

| Level | Meaning | Commits |
|---|---|---|
| **L3/L4** | re-verified in this pass (WP-00R Tier 1): an input-class table for every precondition the patch assumes, and - where the pass found a defect - a test that fails before and passes after | `66ae7404`, `923bcb9a`, `963ceb0b`, `1afd63cc`, `3aa9088b`, `c9ff98e3`, `c6c9fe78`, `a45edf20`, `36eade30`, `9eb0e7c0`, `3d5f8f82`, `10d59468`, `023aae26`, `b63a02f2` (14) |
| **L2** | ships a regression test in the same commit, and that suite passes in both configurations | the other source commits that carry tests (47 of the 61 test-carrying source commits) |
| **L1** | no test in the same commit; covered by the suites that exercise the same code, by the behaviour-delta triage, and - once it runs - by the harness stage. **These are the eleven commits the triage flagged as carrying no test; three of them are L3 above** | `71562678`, `2f5471b8`, `0f6d7c5b`, `cdbfed41`, `6af94da9`, `9270747d`, `876e7dd5`, `d0df890c` (8) |

**Nothing was deferred or reverted.** No commit in the delta was shown to be defective: the two defects this pass
found (RA-01 in `923bcb9a`'s work, RA-06 in M-043's) are fixed in this build, and every other Tier-1 item came out
clean. The commits above are present in the build in full.

## Known open High issues - **not** fixed in this build

| ID | Area | What it means for testing |
|---|---|---|
| **H-19** | backup: a missing or incompletely read source can be published as a complete backup | |
| **H-20** | backup: housekeeping exclusions applied inside installed scripts can lose files on restore | **treat Back Up Now and Restore as unreliable in this build** - do not rely on them for anything you cannot afford to lose |
| **H-21** | backup: Back Up Now prunes to a retention count that was never applied | |
| **H-38** | menu painting: an out-of-range stored scale can leave a zero divisor (crash class) | |
| **H-39** | combo-box context menus outlive their combo box (lifetime) | |
| **H-46** | thumbnails view leaks the FileItems it hides | |

These are **pre-existing audit findings, not regressions from this delta**; they are scheduled for the next local
build after the fixes.

## Known unverified classes

See [RC2-TEST-CHECKLIST.md](RC2-TEST-CHECKLIST.md) Part 2 - filesystems reporting inode 0, MTP and
`smb://`/`dlna://` listings, the archive staging cleanup path, themes reached through a symlink (refused by
decision), unusual child processes, keyring without a live session, filesystem error paths, trees larger than the
work budget, and second-window or session-restore edge cases. **Silence from this build is not evidence** about any
of them.

## Verification recorded for the build

Both configurations built clean with the label set; the full suites run; `swordfish --version` reports the label;
the commit that cuts the build is pushed and its CI run recorded. The evidence lives in
[FIX-LOG.md](FIX-LOG.md) under the build's date, and `build/` keeps the artifact and its bundle.
