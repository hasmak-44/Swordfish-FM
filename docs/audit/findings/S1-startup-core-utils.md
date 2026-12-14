# S1 findings: startup and core utilities

Baseline: `69b03c20`.

### S1-001 — StringList leaks removed and retained history nodes

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/StringList.cpp:149` (`StringList::removeItem`), `src/StringList.h:17` (`StringList`)
- **Evidence**: `removeItem` only relinks `first`, `last`, `prev` and `next`; it never deletes the detached `StringItem`. All removal helpers delegate to it. `StringList` has no destructor to release nodes still linked when the list object is destroyed. Both histories are allocated by `FileList::setDirectory` and `FileList::~FileList` deletes the two `StringList` objects, but not their nodes; history updates also call `forwardhist->removeAllItems()`. `FileSelector` uses the same removal operations.
- **Impact**: Navigation and history changes permanently retain each removed node and its `FXString` storage for the process lifetime. The back history also retains all navigated paths; deleting a `FileList` releases only the list object, not those nodes. A long-running session with frequent navigation can therefore accumulate memory without bound.
- **Suggested fix**: Delete each detached node in `removeItem` and add a `StringList` destructor that clears remaining nodes through the same safe removal path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 lead in `docs/audit/tools/S0-summary.md:241-243`
