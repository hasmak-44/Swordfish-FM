# Swordfish FM code audit: protocol

A complete A-to-Z audit and code review of Swordfish FM, run in stages over
several sessions and Codespaces. **This file is the protocol. Read it in full
before every audit session.** The live position is in [STATUS.md](STATUS.md).

## Goal and outcome

- Find stale, orphaned, broken and stray code; possible conflicts; code to
  prune or trim; complex or convoluted code to streamline and simplify; and
  anything that can improve stability or speed. The list is not exhaustive:
  record any real defect or improvement found.
- **Report first, action plan second.** No source, build, test or packaging
  changes are made during the audit. This overrides the "fix immediately"
  part of the zero-error-tolerance policy until the final report is accepted
  (user decision, 13 December 2026). Defects are recorded, not fixed.
- After the final report, a separate action plan is agreed with the user
  before any fixes start.

## Baseline (code freeze)

- Baseline commit: **`69b03c20`** (Swordfish FM 0.0.5 RC1, branch
  `portable-layout`). Development is frozen during the audit.
- Every `path:line` reference means the file as of the baseline commit.
  Check with `git show 69b03c20:<path>`. Commits to `docs/audit/` and the
  handover notes don't move the baseline.

## Independence rules

The user chose "option 1 plus" (13 December 2026):

1. **Fresh context per stage.** Each stage starts in a new session. Don't
   carry over prior chat reasoning; use only these documents and the code.
2. **Code first, history second.** Read the code and form a view before
   consulting `PROJECT-HISTORY.md`. Use the history only to check whether a
   suspicious behaviour is intentional; then cite the section in the finding.
3. **Tool evidence counts independently.** Compiler warnings, cppcheck,
   sanitizer and test results from S0 are leads to confirm in each stage.
4. **Second-reviewer verification.** At the end of each stage, every
   High or Critical finding goes to a separate reviewer (a `code-review` or
   `rubber-duck` subagent, preferably a different model family) that gets only
   the finding text and the code, not the auditor's reasoning. Record the
   outcome (`Confirmed`, `Disputed` with reason, or `Downgraded`) and the
   reviewer model in the finding.
5. **Second full read of data-loss code (S17).** A different model than the
   one used for S2–S4 rereads the code that can lose user data: delete/trash,
   copy/move/paste, overwrite, archive create/extract, permissions and root
   mode. Its findings are recorded independently, then cross-referenced.

## Stage timing (Codespace stops automatically after 240 minutes)

- Budget each session at about **2 h 30 min of audit work**. Start wrapping up
  at 2 h 30 min; **hard stop at 2 h 45 min**.
- At session start, write the start time (UTC) in STATUS.md, commit and push.
- **Checkpoint**: after each reviewed file, and at least every 30 minutes,
  record findings, update the STATUS position, then commit and push. Work not
  pushed is assumed lost.
- If a stage won't fit, stop at a file boundary, record the exact resume
  point, and continue the same stage next session. Don't rush coverage.
- Reading stages run on a 2-core machine. S0 builds and tool runs use 4 cores.
- **Steps deliberately skipped** (user decision, 13 December 2026, to avoid
  unneeded work without weakening the audit):
  - Don't run the `portable-deb` or `command-link` test runners (they need a
    built `.deb` or the Docker builder image). S14 and S16 still read their
    code and packaging files.
  - Don't rerun the test suite in later stages; S0 showed every runnable
    test passes on the frozen baseline. A stage may run one targeted test or
    small probe only when needed to confirm a specific finding.
  - Kept on purpose: 2-core machines for reading stages, second-model
    verification of High/Critical findings, and the S17 second read.

## Provider "cybersecurity risk" blocks

S7 (14 December 2026, 17:50 UTC) and S8 (18:38 UTC) each stopped mid-stage
with `422 This content was flagged for possible cybersecurity risk` (error
code `cyber_policy`). Both times, the Auto model choice had picked an OpenAI
model (`gpt-6-astra` in S7, `gpt-6.3-astra` in S8). That provider screens the
whole conversation, not only the last message. At that point each session
contained probe code that resembles attack tooling, although it was only
there to test the frozen app:

- S7: the probe replaced the C library's `stat` with
  `dlsym(RTLD_NEXT, "stat")` to simulate slow file access.
- S8: the probe acted as a second X client. It took clipboard ownership with
  `XSetSelectionOwner` and sent the app hand-built `SelectionNotify` and INCR
  replies with `XSendEvent`.

The finding wording was not the cause; it was already neutral. To avoid a repeat:

1. **Choose the model.** Run audit stages on an explicitly selected Claude
   model, not Auto. After this block on an OpenAI model, Claude continued
   the same S8 session without a block.
2. **Keep probe code ordinary.** Drive the app through standard tools
   (`xclip`, `xsel`, `xdotool`) and real file conditions (FIFOs, permission
   bits, a full `tmpfs`, very large folders). Don't write raw X clients
   that send events into the app's windows. Don't replace C library
   functions through `dlsym(RTLD_NEXT)` or `LD_PRELOAD`. If a finding can only
   be shown that way, cite the exact code lines as Evidence. Say that no probe
   was run, and set Confidence to match.
3. **Don't repeat probe source.** Write a probe once, make small edits, and
   print only result lines. Never paste probe source into findings, STATUS,
   history or reviewer prompts.
4. **Reviewers get findings, not probes.** Rule 4 reviewers on another model
   family get only the finding text and baseline line references.
5. **Recovery.** The session is intact after a block, but resending the same
   request is refused again. Switch to a Claude model and ask it to continue
   from STATUS.md. Don't retry on the same model.

## Resume procedure (new session or another Codespace)

1. Read `AGENTS.md`, `docs/CODESPACE-HANDOVER.md`, this file and STATUS.md.
2. `git fetch && git status -sb && git log -1 --oneline`. Fast-forward
   `portable-layout` if behind. Never reset, clean or discard local changes.
3. Go to the "Current position" in STATUS.md, record the session start time,
   and continue from the exact file and line given.
4. If the previous session ended without a final checkpoint, compare the last
   pushed findings with the resume point and re-read the gap.

## Commit rules

- Stage only `docs/audit/` (plus history/handover notes at stage end):
  `git add docs/audit`. Never stage generated Autotools files, `.gmo` files or
  build output.
- Message: `Audit S<nn>: <what was covered>`, with the Copilot co-author
  trailer. Push to `origin portable-layout` immediately.
- Don't tag, release or build packages.

## Per-file checklist

Work through each file top to bottom, then check these:

- **Broken**: logic errors, wrong conditions, off-by-one, unchecked return
  values, error paths that leak or leave a half-done state, misuse of FOX
  APIs, wrong message/selector mapping (`FXMAPFUNC` IDs without handlers or
  handlers never mapped), missing `create()` on late widgets.
- **Stale**: Xfe leftovers no longer used (names, paths, settings keys),
  `#if 0` blocks, commented-out code, TODO/FIXME that are done or obsolete,
  docs or comments that no longer match the code.
- **Orphaned**: functions, members, message IDs, settings keys, icons,
  strings or files with no callers or readers. Prove it with a whole-tree
  `grep` (src, tests, build files) before recording.
- **Stray**: debug output, test hooks left in production paths, files in the
  repo that nothing builds, installs or documents.
- **Conflict**: duplicate message IDs, overlapping key bindings, two code
  paths that set the same state differently, settings keys read and written
  with different defaults or types, races between threads/timers/chores.
- **Prune/trim**: duplicated logic that can share one helper, oversized
  functions, unnecessary copies, dead branches.
- **Simplify**: convoluted control flow, deep nesting, flag soup, repeated
  ad-hoc parsing; propose a concrete simpler shape.
- **Stability**: memory ownership and leaks, use-after-free, buffer sizes
  (`sprintf`, `strcpy`, fixed arrays), integer overflow, null checks,
  fork/exec/signal handling, child-process cleanup, file-descriptor leaks,
  thread safety, behaviour on unreadable/network/huge directories.
- **Speed**: blocking I/O on the GUI thread (stat/readdir on network mounts),
  repeated work in loops or repaints, icon/image reloading, unneeded full
  refreshes, O(n²) list handling.
- **Security**: shell command construction with unescaped paths, temp-file
  races, root-mode privilege boundaries, unsafe permissions.

## Finding format

Append findings to the stage file in `findings/` as soon as they're found.
IDs are `S<nn>-<nnn>` and never reused; a withdrawn finding stays with
status `Withdrawn` and a reason.

```markdown
### S04-012 — <short title>

- **Severity**: Critical | High | Medium | Low | Info
- **Category**: Broken | Stale | Orphaned | Stray | Conflict | Prune |
  Simplify | Stability | Speed | Security | Docs
- **Location**: `src/FilePanel.cpp:1234` (function `FilePanel::onCmdX`)
- **Evidence**: what the code does, with the exact lines or command output.
- **Impact**: what the user or maintainer would see, and when.
- **Suggested fix**: concrete, minimal change.
- **Effort**: S | M | L
- **Confidence**: High | Medium | Low
- **Verification**: Unverified | Confirmed (by <model>) | Disputed (by
  <model>: reason) | Downgraded (by <model>: reason) | Withdrawn (reason)
- **Related**: other finding IDs, history section, tool lead.
```

Severity guide:

- **Critical**: data loss or corruption, security hole, crash in a common
  workflow.
- **High**: crash or hang in a less common workflow, wrong result in a file
  operation, serious resource leak.
- **Medium**: incorrect behaviour with a workaround, notable slowness,
  maintenance trap likely to cause future bugs.
- **Low**: minor defect, dead or stale code, small simplification.
- **Info**: observation or improvement idea with no defect.

## Files

- [STATUS.md](STATUS.md): stage plan, current position, session log.
- `findings/S<nn>-<topic>.md`: one file per stage.
- `tools/`: summarised S0 tool output (leads, not findings). Keep raw logs
  out of git unless small.
- `REPORT.md`: final consolidated report (S19).
