# Lessons

One row per mistake that actually cost something, so a fresh session does not repeat
it. Read at the start of every session (`.clinerules` section 0.1), and a row is added
or updated at every checkpoint through the `Lesson:` field of the FIX-LOG
`Verification.` line.

**Keep it short.** At most about 20 rows. When a lesson's guard is in force and the
lesson is absorbed, move the detail to [PROJECT-HISTORY.md](../PROJECT-HISTORY.md) and
leave the row.

**The `Seen` column is the signal.** A lesson seen a second time means the **guard** is
wrong - not that the lesson needs restating. Strengthen the rule or add the test. Rows
whose `Seen` stays at 1 mean the guard is working.

**`Guarded by` must name a real rule or test.** A row with no guard is a gap to close,
not a record. The two-way link - every row named by a `Why:` line under a rule, and
every `Why:` line naming a row - is checked by `tests/run-all.sh`.

**Anyone may add a row**, dated and with its evidence. A correction from the owner
*is* the lesson, and is authoritative.

**A row is due when one of these happens:**

- a fix later regressed something;
- a defect escaped into a build, tarball or CI and was caught by the owner, not by us;
- the owner corrected **how** the work was done;
- a fix rested on a premise that was never verified;
- the work cost more than the defect warranted (time, resources, budget).

| # | Lesson - the mistake | What it cost | Guarded by | Seen | Evidence |
|---|---|---|---|---|---|
| **L-01** | A fix that rests on an **unverified premise** about a framework callback regresses working behaviour. The premise was written as a code comment, which reads like evidence but is not. | Copy Path served nothing for every operation after the first; shipped in two local test builds and found by the owner | R11, R13 | **2x** | `add07b8f` (28 Dec 2026) -> `fb712115` (1 Jan 2027); **again** 2 Jan 2027 - `TODO.md`'s T-02 row claimed the View menu offered the four thumbnail sizes and no menu item built them |
| **L-02** | A defect that appears only on the **second** use of a feature is invisible to single-shot tests, and a **silent** failure is invisible even to a test that runs it once. | The regression survived a full audit pass and two builds | R12 | 1x | `add07b8f` -> `fb712115` |
| **L-03** | Push verification and local work are **different claims**. Reporting them as one status hides an unverified work item behind a successful push. | "Push verified" was reported while the work itself was unverified, and a fatal verification error was deferred to the end-of-session summary | section 0, section 4 | 1x | 2 Jan 2027 |
| **L-04** | An **advisory** rule is not a rule. "Counted in a file *such as* `/tmp/poll-<target>.count`" was never counted, so a cap of ten could not fire. | Seven uncounted CI checks; the cap never armed | section 6 | 1x | 1 Jan 2027 |
| **L-05** | A check that produces **no observable result** is a *retry*, not a poll. Treating it as a poll multiplies checks the cap cannot see. | Six of the seven checks were retries | section 6 | 1x | 1 Jan 2027 |
| **L-06** | A **tracked generated file** drifts from the input it is generated from, so a change to that input silently does nothing. | `make dist` shipped a test tree that could not run; the same class recurred and made an `EXTRA_DIST` entry inert | section 4, the `EXTRA_DIST` sweep in `tests/run-all.sh` | **2x** | `7e9978d4` (31 Dec 2026), `225bf9e4` (2 Jan 2027) |
| **L-07** | Building a **mechanism** instead of fixing the rule, and offering a remedy far larger than the defect it addresses. | 1h 8m, 621 lines written then removed, a 304-line helper written and deleted, and the CI API budget spent | section 0.3 | 1x | 2 Jan 2027 |
| **L-08** | A ledger or tally **copied forward** instead of recomputed from its source. | "147 of 470 addressed, 340 remain" is wrong; the true remainder is 323 | section 0.1 | 1x | open |
| **L-09** | A **rename or relabel is a pattern sweep**, and the sweep must include the **test tree**: the suite asserts on labels, ids and page titles. | The first T-04 push failed **both** CI jobs - `tests/custom-actions-ui-regression.cpp` referenced the renamed ids and asserted the old labels and page title, while the local run exercised only the lifetime suite | R2 | 1x | 2 Jan 2027, CI run `114` |
