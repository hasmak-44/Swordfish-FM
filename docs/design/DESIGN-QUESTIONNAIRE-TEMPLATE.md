# Design questionnaire for a new or changed function

Use this whenever a request adds or changes a function (see `.clinerules` §0.2).
**Design-only mode:** ask these questions and take **no action** until the user
has approved every answer. Fill a copy per change; the answers are what gets
approved. Keep the questions in the user's own words, and adapt them — drop what
does not apply and add what the change needs.

## 0. Scope of the request
- One-line description of the change.
- New function, or a change to an existing one? Which screen or menu reaches it
  today (if any)?

## 1. Reason
- Why is this wanted? What problem does it solve, or what is frustrating today?
- Who uses it, and how often?
- What happens now, and what is wrong with that?

## 2. Desired outcome
- What does success look like, in plain words?
- What must NOT change?
- Any measurable target (speed, size, number of clicks or steps)?

## 3. Approach
- How should it work? Are there alternatives, and which do you prefer?
- Any constraints (must fit the existing layout, no new dependencies, must be
  reversible, performance limits)?
- Any related existing feature it should match or replace?

## 4. User workflow (step by step)
- The exact sequence the user follows, from start to finish.
- Where do they start (menu, toolbar, keyboard, context menu, drag-and-drop,
  command line)?
- Preconditions (selection required, folder type, permissions)?
- What happens on: success, cancel, Escape, error, no selection, wrong type,
  interrupted or partial completion?
- Is there an undo, or a confirmation prompt? What should it say?

## 5. UI design (only if a window, dialog or control changes)
- Window/dialog: title text; modal or modeless; fixed or resizable; initial size
  and position.
- Layout: controls in top-to-bottom / left-to-right order; groupings and frames.
- Labels: exact wording of every label and heading.
- Buttons: exact captions, left-to-right order, which is the default, which is
  the cancel/Escape action.
- Focus and keyboard: initial focus; tab order; accelerators; Enter/Escape.
- States: what is disabled, greyed or hidden when; validation rules and the exact
  error wording.
- Behaviour on resize; appearance at narrow widths; light and dark themes.
- Icons (which, and from where).

## 6. Settings, data and compatibility
- New settings keys: names, types and defaults.
- Migration for existing profiles; behaviour when the setting is missing.
- Persistence: saved on Apply, on OK, immediately, or for the session only?
- Effect on existing files/formats; back-compatibility.

## 7. Non-goals
- What is explicitly out of scope for this change?

## 8. Acceptance
- How will we both agree it is correct? Which checks, and which cases?
- Anything that must be screenshotted for review?

## Mock-ups / diagrams
- Attach or describe: text mock-up, screenshot, or flow diagram of the workflow.
- Ask the maintainer to produce one if it helps.

## Sign-off
- [ ] Every question above answered, or explicitly marked "not applicable".
- [ ] The user has approved the design.
- [ ] Only then: leave design-only mode and implement (per-fix SOP).
