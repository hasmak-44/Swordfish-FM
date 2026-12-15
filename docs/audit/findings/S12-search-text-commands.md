# S12 - Search, text and commands

Baseline: `69b03c20` (0.0.5 RC1). Started 15 December 2026, 10:20 UTC.
Audit only: no application, test, build or packaging changes.

## Coverage

- Read `FileSearch.cpp/.h` and `SearchEngine.cpp/.h` in full. Checked action
  delegation, navigation and folder-scan cancellation callers.
- In progress: `WriteWindow.cpp/.h`; remaining S12 files follow.
- All locations below refer to the frozen baseline. Source-only conclusions
  are distinguished from runtime reproductions.

## Findings

### S12-001 - Starting a background search still stats its root on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/SearchEngine.cpp:671-690`; `src/FileSearch.cpp:1220-1268`
- **Evidence**: `FileSearch::startSearch`, invoked directly by the 250 ms
  debounce timeout and Search button, calls `SearchEngine::start`. That
  function calls `stat(query.root)` before creating the worker. The worker
  repeats root metadata/path resolution at `SearchEngine.cpp:359-372`.
  No slow-filesystem runtime probe was run.
- **Impact**: A search rooted on a slow or unavailable mounted filesystem can
  block the UI before the cancellable background search starts. Merely
  changing search text repeats the synchronous metadata lookup.
- **Suggested fix**: Validate only the path syntax on the GUI thread and
  return root-validation errors through worker progress; keep filesystem
  metadata access in the worker.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified (source evidence)
- **Related**: S12 search responsiveness; S0 test passes do not simulate slow mounts.
