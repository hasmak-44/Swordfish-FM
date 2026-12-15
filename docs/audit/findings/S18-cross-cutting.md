# S18 - Cross-cutting review

Baseline: `69b03c20` (0.0.5 RC1). References below are to the frozen tree.
This stage looks for work or state shared between components, not another
count of each symptom already reported in S1-S17.

### S18-001 - An unchanged bookmark sidebar does quadratic name lookups per refresh

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/DirPanel.cpp:755-779,1060-1070`; `src/Places.h:286-329,349-380`.
- **Evidence**: The 250 ms callback builds a signature before testing it for
  equality. For each bookmark row it looks up the path **and** icon by name.
  Each lookup starts at vector element zero. With B distinct names and one
  row per record, this parses `B * (B + 1)` names per pass, even when the
  signature matches. The model already has indexed access to both fields.
  An isolated FOX 1.6.57 fixture compiled the baseline getter bodies, counting
  the two comparisons and using identity path resolution. Both results matched
  the indexed getters on every row:

  ```
  bookmarks=1 name-comparisons=2
  bookmarks=32 name-comparisons=1056
  bookmarks=256 name-comparisons=65792
  bookmarks=1024 name-comparisons=1049600
  ```

- **Impact**: Large bookmark collections cost GUI-thread CPU even with fast
  local disks and no bookmark changes. These are comparison counts, not
  measured UI latency.
- **Suggested fix**: Iterate bookmark records by index when constructing the
  signature and its rows; keep name lookup for callers that only have a name.
  Preserve the displayed order and association after reorder/remove.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified independently; exact operation count checked
  with the isolated getter probe, not a running sidebar.
- **Related**: S6-003 covers the separate filesystem availability check in
  the same loop. Moving that I/O off-thread would not remove these lookups.

### S18-002 - One preview queue makes unrelated file lists revisit every row

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/Preview.cpp:57,99-129,243-284,305-306`;
  `src/FileList.cpp:393,5887-5901,5955-5980,6175-6197,6267-6299`.
- **Evidence**: Completion increments one process-wide version. A
  refresh-enabled list displaying previews compares that version with its
  own; on a change `refreshPreviews()` walks all its rows to find pending
  ones. Separately, on a local list's one-second timer, a nonempty global
  pending deque causes a reverse walk over **every** row to find visible
  pending items. Neither signal identifies a directory or interested list.
  Promoting an already queued visible item re-stats its path, hashes its
  identity, checks the output file and searches the deque again. The deque
  has a 128-job cap; the row walks do not.
- **Impact**: While one pane generates thumbnails, a second eligible pane
  with no pending rows of its own can still walk its entire listing. Several
  completions before one tick coalesce; this is not a claim of one full scan
  per decoded file or an unbounded queue.
- **Suggested fix**: Track pending rows per list, skip both passes when it
  has none, and promote only visible pending rows by their existing job key.
  Invalidate row references when the list is rebuilt or items are removed.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (static call trace; not timed).
- **Related**: S12-019 covers MIME sniffing on the GUI thread. This cost can
  occur even when the second pane has no candidate to sniff.

### S18-003 - The folder tree rereads the same mount table inside its node loop

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/DirList.cpp:31-39,1564-1612,1695-1712,1782-1826`;
  `src/FileList.cpp:413-415,1190-1231,7146-7155`; `src/xfedefs.h:427`.
- **Evidence**: On Linux each expanded local directory selected for a rescan
  calls `onMtdevicesRefresh` inside `DirList::scan`. With the window not
  minimized, that handler opens `/proc/mounts`, reads it to the end, rebuilds
  entries in the shared dictionaries, sweeps for removed entries and rearms
  its timer. When `counter == 0`, all stat-able expanded local directories
  qualify regardless of date. The normal tree tick is 1 s, modulo 30; the
  independent mount-table timer is 5 s. A file-list scan can also run its own
  copy of the mount refresh against those **same** dictionaries.
- **Impact**: With E qualifying expanded directories and M mount entries,
  one tree pass can parse E x M entries on the GUI thread before counting
  file-list or timer work. The mount table is not specific to a tree node.
- **Suggested fix**: Take one mount snapshot per refresh pass, outside the
  node loop. Reuse the same reader for forced file-list refresh and scheduled
  tree refresh; preserve immediate invalidation on a real mount change.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (static loop and timer bounds; not timed).
- **Related**: S3-003/S6-019 concern removing entries during iteration.
  S1-006 concerns the separate *responsiveness probe*, not reading the table.
