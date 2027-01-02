# AGENTS.md

## Standard Operating Procedure (short focused sprints)

Work in **short, focused sprints**. Each sprint covers one issue or a
tightly-coupled group of issues, never a broad batch.

- **Per-fix rule**: at every verified and passed fix, immediately commit it
  locally, push the verified checkpoint to `origin/portable-layout`, and update
  the documentation — [docs/audit/FIX-LOG.md](docs/audit/FIX-LOG.md),
  [PROJECT-HISTORY.md](PROJECT-HISTORY.md),
  [docs/CODESPACE-HANDOVER.md](docs/CODESPACE-HANDOVER.md) and
  [docs/audit/STATUS.md](docs/audit/STATUS.md). Never batch documentation or
  commits to the end of a sprint. Local work and push verification are **separate
  claims** (`.clinerules` section 4): report them separately, and never write
  "verified" without naming which one. Every FIX-LOG entry carries a
  **Verification** line naming **local work**, **push** and **CI** separately.
- **End-of-sprint rule**: at the end of a sprint, all verified fixes are pushed
  to GitHub (`origin/portable-layout`). The push must be verified against the
  remote and that verification documented. Any failed CI run must be examined,
  corrected, re-verified, and pushed until the run is clean. A failed push is
  examined, corrected and re-verified, and the push must be **green** (remote head
  equal to local head) **before** any summary or conclusion is published. A fatal
  push-verification error is reported to the user **immediately**, never deferred
  to the summary.
- This SOP applies unless the user directs otherwise for a specific task.
- **Bounded waits rule (never poll in a loop)**: long builds, suites, container
  runs and CI checks are waited for with bounded commands only. Start the work
  detached (`setsid nohup <cmd> > /tmp/run.log 2>&1 </dev/null &`), then wait
  with one command that carries its own deadline
  (`timeout 240 bash -c 'until grep -q "^EXIT:" /tmp/run.log; do sleep 10; done'`).
  Cap the number of checks per target at 10 (count them in a file such as
  `/tmp/poll-<target>.count`); on reaching the cap, stop and report the state
  and the log path instead of continuing. A CI run counts as verified only when
  the API reports `status: completed` plus each job's `conclusion`.

## KISS, and leave working things alone

- **KISS - keep it simple, stupid.** When there is a choice of ways to do or reach
  something, always take the **simplest, most straightforward, shortest** path. Ask
  "what is the smallest change that satisfies what was actually asked?", and do that.
  This bounds the **implementation**, not the questions: `.clinerules` section 0.2
  still asks its design questions in full, and the answer chosen is the simplest one.
- **If it ain't broke, don't fix it.** Do not touch working code, build inputs,
  configuration or documents that the task does not require. No refactoring, no
  drive-by cleanups, no improvements offered or taken. This bounds the **scope of the
  task, not the quality of the work**: `.clinerules` section 1 still stands, and any
  defect the change touches or exposes is fixed as part of it.
- **A change of your own that turns out to be unnecessary is reverted, not kept** - your
  own work from the current session, never with a command that discards work
  (`.clinerules` section 4), and the revert is reported as its own line.
- **Do not invent.** No new file, script, helper, tool, abstraction or process unless
  the task requires one. Use what already exists. If nothing exists and the task does
  not ask for one, the answer is a sentence or rule text - not code.
- **No wild trips, tangents or wild goose chases.** When the answer to a question is an
  explanation, stop at the explanation. When the task is a rule change, change the rule.
  Do not escalate a fix into infrastructure, and never let one step invent the next.
- **Check the whole before each step.** Before every action ask "is this still the
  smallest thing that serves what was asked?" If it is not, stop and check in
  (`.clinerules` section 0.1). A remedy much bigger than the defect it addresses means
  the path is wrong.

## Session-start handover & Task Continuity

Every new task starts with the keyword **`resume`**. At the start of each task or
continuation session, or when the user prompt says `resume`:
1. Check `git status --short --branch` and `git log -1 --oneline` (treat live repository state as authoritative).
2. Read [docs/CODESPACE-HANDOVER.md](docs/CODESPACE-HANDOVER.md) and the latest dated section of [PROJECT-HISTORY.md](PROJECT-HISTORY.md).
3. Read [docs/audit/FIX-PLAN.md](docs/audit/FIX-PLAN.md) and [docs/audit/STATUS.md](docs/audit/STATUS.md) for the active Work Package specifications.
4. Immediately resume execution based on the documented handover without asking the user to re-explain context.
5. Before editing any file, present a compact summary of the scope and the issues to be addressed — package or task, issue IDs with one-line descriptions, files/areas affected, proposed stage order, and any open alternatives — then pause for the user's approval, a scope change or confirmation of the alternatives. Derive it from these documents; never ask the user to re-explain context. In Plan mode, wait for the user to toggle to Act mode.

Immediate Status Sync Rule:
As soon as any issue or checkpoint within a Work Package is verified, immediately document its technical evidence in [docs/audit/FIX-LOG.md](docs/audit/FIX-LOG.md), record it in [PROJECT-HISTORY.md](PROJECT-HISTORY.md), and update [docs/CODESPACE-HANDOVER.md](docs/CODESPACE-HANDOVER.md) and [docs/audit/STATUS.md](docs/audit/STATUS.md). Never defer documentation to the end of a package or session. Push verified commits promptly. When a mistake costs something - a fix that regressed, a defect that escaped to the owner, a correction of how the work was done, an unverified premise, a cost overrun - write its row in [docs/LESSONS.md](docs/LESSONS.md) **then**, not at the checkpoint. Any tally or count is recomputed from its source tables, never copied forward.

Session planning: at the start of each continuation session, state an approximate
expected duration (normally 3–4 hours, not a hard limit) and the solid push point
for that session. Stop or prepare to stop after each issue/package stage at a
verified checkpoint, not only at the end of a long package. A solid checkpoint has
focused pass/fail evidence, a clean diff check, the intended source/tests/docs
committed, and a normal push to `origin/portable-layout`. Update the handover and
project history before ending, preserve generated `.gmo` and policy artifacts
unstaged, and leave a concise next-session target.

**The code audit is complete and its fix plan is agreed** (see
[docs/audit/FIX-PLAN.md](docs/audit/FIX-PLAN.md), [docs/audit/REPORT.md](docs/audit/REPORT.md)
and [docs/audit/STATUS.md](docs/audit/STATUS.md)). Follow the plan's
severity-first priority, subject to the user's explicit WP-03-first exception. Preserve
package boundaries and dependencies, work one package at a time, and check in
with the user before starting each package. Tightly coupled lower-rated issues
may be fixed with a higher-priority package; do not start lower-priority-only
packages ahead of the higher-priority queue. A new defect that is not in the
report goes into the fix log and is fixed with the package for the same file,
unless it blocks the current package. The user has set this exception to the
policy below.

## Design-only mode for any new or changed function

Any request to add a **new function** or to **change an existing one** (UI or
behaviour) starts **design-only mode**: no code, edits, builds, commits or other
action until the user has approved every design parameter. Reading and searching
are allowed; writing is not. Ask exhaustive, structured questions about the reason
for the change, the desired outcome, how it should be achieved, the exact user
workflow (including error, cancel and interruption behaviour), the design of any
new or modified UI (window/dialog title, modality and size, element placement,
exact labels and button names and order, default and cancel actions, keyboard
access, enable/disable and validation states, messages, narrow-width and theme
appearance), settings/data/compatibility, non-goals, and how it will be accepted.
Present options and tradeoffs; never design on your own initiative, and never
assume. Provide text mock-ups, screenshots or flow diagrams when asked or when
they clarify the design. Stay in design-only mode even if Act mode is selected,
and exit only when the user explicitly approves the design; implementation then
follows the per-fix SOP. Use
[docs/design/DESIGN-QUESTIONNAIRE-TEMPLATE.md](docs/design/DESIGN-QUESTIONNAIRE-TEMPLATE.md)
as the question set. This mirrors `.clinerules` §0.2.

## Zero error tolerance policy

Any error, bug, conflict, warning, failing or stale test, or other defect discovered during a session, no matter how small or harmless it seems, and whether or not it predates the session, must be addressed in that session unless the user says otherwise. Do not just note it as "pre-existing" or "unrelated" and move on: fix it, or, if a fix needs a decision from the user, raise it with them.

## Fix-verification rules (R11-R13)

Three rules close the gap that let M-025 (`add07b8f`, 28 December 2026) break Copy Path
for two test builds. They mirror `.clinerules` section 2.

- **R11 - fail-before applies to the fix too.** Every fix carries its **own** fail-before
  test. A fix is the highest-risk change in the tree; a fix touching shared or global
  state, ownership, or a framework callback is never accepted on review alone. Record the
  premise the fix relies on in the fix log. A premise recorded only in a **code comment**
  is not evidence: it reads like a checked fact, and a fix must not rest on one that no
  test has exercised.
- **R12 - repeat-state.** A regression test for state that survives an operation must
  perform the action **at least twice in one session** (and once after a restart where the
  state is persisted). "Works once, then stops" bugs are invisible to single-shot tests.
- **R13 - pin the framework contract.** When a fix relies on a framework callback, the
  test pins its actual firing conditions (when, how often, on which object) and the
  assumption is recorded in the fix log; if it cannot be pinned, the fix must not depend on
  the callback firing only in the assumed case.

**Counter-example:** M-025 added `clipboard_type = NO_CLIPBOARD;` to `onClipboardLost`
assuming the callback fires only for an external owner. FOX also fires it on a self
re-acquire, so every clipboard operation after the first served nothing until restart
(T-05).

## Project overview

Swordfish FM is a fork of the XFE/X11 file manager, with the main application code in `src/` and packaging/resources in the repo root, `icons/`, and `portable/`. Most of the project is built with autotools and a FOX/X11 toolchain.

- Main project docs: [README.md](README.md)
- Portable bundle notes: [portable/README.md](portable/README.md)
- Build/configuration logic: [configure.ac](configure.ac)
- Packaging metadata: [Makefile.am](Makefile.am)

## Repository conventions

- Keep changes small and consistent with the existing XFE/Swordfish C++ style in `src/`.
- Prefer surgical edits over introducing new dependencies or framework layers.
- Respect the project’s GPLv2 heritage and X11 desktop assumptions.
- Do not hand-edit generated autotools artifacts unless the task explicitly requires it. This includes files such as `configure`, `config.h`, `Makefile.in`, `aclocal.m4`, and generated desktop/translation artifacts.
- When changing resources, icon themes, or install metadata, verify the related `Makefile.am` and desktop/package files before assuming a build is unaffected.

## Build and validation

Use a clean source tree for each build. Run `./autogen.sh` when changing
Autotools inputs; the tracked `configure` must also work directly.

```sh
./configure
make
tests/run-all.sh
```

Useful variants:

```sh
./configure --prefix=/usr/local
make
make install
```

For the portable Linux bundle:

```sh
./portable/build-portable.sh
```

Every portable test build must include a plain-language tester guide inside the
bundle as `TEST-PROCEDURES.txt` (source: `docs/testing/TEST-PROCEDURE.txt`, or
the path given by `TEST_PROCEDURE=`). Write it for non-technical testers — no
issue codes, commit ids, file paths or audit vocabulary — with what to try, what
to look for, and how to report. Update it for every build; the build fails if
the file is missing or empty.

See [tests/README.md](tests/README.md) for prerequisites, individual
`tests/run-<name>-regression.sh [build-dir]` checks and optional fixtures.
Before closing an audit package, run the suite on both clean debug and
release builds. Check the exit status and record every unavailable check.

## Code layout

- `src/`: core application code and XFE-style widgets
- `icons/`: bundled icon/theme assets
- `po/`: translations and gettext templates
- `automount/`: desktop automount support
- `portable/`: relocatable build packaging and launcher assets

## Good default behavior for agents

- Start by checking the existing code patterns in the relevant file before changing APIs or class names.
- Keep GUI behavior, startup logic, and resource paths consistent with the rest of the application.
- For packaging or install-file changes, verify both the source file and the generated build flow.
- Favor precise, repo-native fixes over broad refactors.
