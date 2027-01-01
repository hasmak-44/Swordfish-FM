# Copilot instructions for Swordfish FM

## Standard operating procedure (short focused sprints)

Work in **short, focused sprints**. Each sprint covers one issue or a
tightly-coupled group of issues, never a broad batch.

- **Per-fix rule**: at every verified and passed fix, immediately commit it
  locally, push the verified checkpoint to `origin/portable-layout`, and update
  the documentation (`docs/audit/FIX-LOG.md`, `PROJECT-HISTORY.md`,
  `docs/CODESPACE-HANDOVER.md` and `docs/audit/STATUS.md`). Never batch
  documentation or commits to the end of a sprint. Local work and push verification
  are **separate claims** (`.clinerules` section 4): report them separately, and never
  write "verified" without naming which one. Every FIX-LOG entry carries a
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

## Session-start handover

Every new task starts with the keyword `resume`. At the start of each Codespace
session, read [docs/CODESPACE-HANDOVER.md](../docs/CODESPACE-HANDOVER.md),
[docs/LESSONS.md](../docs/LESSONS.md) and the latest dated section of
[PROJECT-HISTORY.md](../PROJECT-HISTORY.md). Follow
its branch, worktree-preservation, build, test and handoff guidance.

Session planning: at the start of each continuation session, state an approximate
expected duration (normally 3–4 hours, not a hard limit) and the solid push point
for that session. Stop or prepare to stop after each issue/package stage at a
verified checkpoint, not only at the end of a long package. A solid checkpoint has
focused pass/fail evidence, a clean diff check, the intended source/tests/docs
committed, and a normal push to `origin/portable-layout`. Update the handover and
project history before ending, preserve generated `.gmo` and policy artifacts
unstaged, and leave a concise next-session target.

Scope check-in: at the start of each `resume` or new task, present a compact summary
of the scope and the issues to be addressed (issue IDs with one-line descriptions,
files affected, stage order, open alternatives) and pause for the user's approval, a
scope change or confirmation of the alternatives before editing any file. Derive it
from the handover documents rather than asking the user to re-explain context; in
Plan mode wait for the user to switch to Act mode.

**The code audit is complete and its fix plan is agreed** (see
[docs/audit/FIX-PLAN.md](../docs/audit/FIX-PLAN.md), [docs/audit/REPORT.md](../docs/audit/REPORT.md)
and [docs/audit/STATUS.md](../docs/audit/STATUS.md)). Follow the plan's
severity-first priority, subject to the user's explicit WP-03-first exception. Preserve
package boundaries and dependencies, work one package at a time, and check in
with the user before starting each package. Tightly coupled lower-rated issues
may be fixed with a higher-priority package; do not start lower-priority-only
packages ahead of the higher-priority queue. A new defect that is not in the
report goes into the fix log and is fixed with the package for the same file,
unless it blocks the current package. The user has set this exception to the
policy below.

## Zero error tolerance policy

Any error, bug, conflict, warning, failing or stale test, or other defect discovered during a session, no matter how small or harmless it seems, and whether or not it predates the session, must be addressed in that session unless the user says otherwise. Do not just note it as "pre-existing" or "unrelated" and move on: fix it, or, if a fix needs a decision from the user, raise it with them.

## Project overview

Swordfish FM is a fork of the XFE/X11 file manager, built as a native C++ app using the FOX toolkit and X11 desktop conventions. The main implementation lives under `src/`; packaging, icons, translations, and portable bundle logic live in the repo root, `icons/`, `po/`, `automount/`, and `portable/`.

Important references:
- `README.md` and `README` for project background and build/install notes
- `AGENTS.md` for repo-specific conventions
- `configure.ac` and `Makefile.am` for the autotools build
- `portable/README.md` for the portable Linux bundle

## Build, validation, and smoke checks

Use a clean source tree for each build. Run `./autogen.sh` when changing
Autotools inputs; the tracked `configure` must also work directly.

```sh
./configure
make
tests/run-all.sh
```

Common variants:

```sh
./configure --prefix=/usr/local
make
make install
```

Portable Linux bundle:

```sh
./portable/build-portable.sh
```

Validation guidance:
- See [tests/README.md](../tests/README.md) for prerequisites and focused runners. Run `tests/run-all.sh` on clean debug and release builds before closing each audit package. Check the exit status and list unavailable checks.
- For a focused smoke check after a change, rebuild the app and launch the binary from `src/` (for example `./src/swordfish`) in an X11 session, or use the portable bundle if the change is packaging-related.
- If you change build metadata, install metadata, resource links, or icon/theme assets, verify the related `Makefile.am`, generated build files, and any affected desktop/package integration files before concluding the change is safe.

## High-level architecture

The codebase is organized around an XFE-style single-application GUI rather than a modern multi-package service layout:

- `src/main.cpp` boots the app and initializes the FOX/X11 environment.
- `src/XFileExplorer.{h,cpp}` is the main window and top-level controller for menus, toolbars, tabs, window layout, bookmarks, and panel state.
- `src/FilePanel.{h,cpp}`, `src/DirPanel.{h,cpp}`, and `src/FileList.{h,cpp}` implement the file browsing panes and their behavior.
- `src/FileSearch.*`, `src/SearchEngine.*`, `src/TextWindow.*`, `src/CommandWindow.*`, and the dialog helpers under `src/` handle filename search, text viewing/editing, command execution, and other modal workflows.
- `icons/` and the top-level resource files provide default theme/icon assets and desktop metadata; `portable/` contains the relocatable Linux bundle and launcher logic.
- `automount/` and integration files around the repo handle desktop mount support and platform-specific behavior.

The important architectural pattern is that most behavior is implemented as a set of FOX widget classes that share app state rather than as separate services or frameworks. In practice, understanding the app usually requires reading the main window and the panel/dialog classes together.

## Key conventions

- Keep changes small and consistent with the existing XFE/Swordfish C++ style in `src/`.
- Prefer surgical edits over introducing new dependencies or large abstractions.
- Respect the project’s GPLv2 heritage and X11 desktop assumptions; do not rewrite the app around a non-X11 or non-FOX model unless the task explicitly requires it.
- Before changing APIs or class names, inspect the neighboring widget classes and existing event/message patterns in the same subsystem.
- Do not hand-edit generated autotools output such as `configure`, `config.h`, `Makefile.in`, `aclocal.m4`, and generated desktop/translation artifacts unless the task explicitly requires it; regenerate via the normal autotools flow instead.
- When changing resources, icons, package metadata, or install metadata, verify the related source and build logic together (`Makefile.am`, desktop files, `icons/`, `portable/`, and the generated output paths).
- Preserve existing behavior around window layout, file-panel synchronization, bookmarks, and root-mode integration; the project is highly GUI and workflow sensitive.

## Repo-specific guidance from existing docs

The repo already documents the same broad conventions in `AGENTS.md` and the project README:
- Use the repo root for normal builds.
- Prefer targeted, repo-native edits over broad refactors.
- Treat the application as an X11/FOX file manager rather than a web or cross-platform toolkit app.
- Validate packaging and desktop integration changes with the build flow, not just the source tree.
