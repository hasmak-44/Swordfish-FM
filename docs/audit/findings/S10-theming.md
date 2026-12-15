# S10 - Theming

Baseline: `69b03c20` (0.0.5 RC1). Locations below refer to that commit.
Findings are recorded here, not fixed in the application.

## Results

**51 findings: 0 Critical, 3 High, 27 Medium, 21 Low.** The independent
rubber-duck reviewer checked all seven initially High findings against the
frozen code. Three remained High; S10-042 moved to Medium, and S10-012,
S10-018 and S10-027 moved to Low. None disputed. The model identifier
was unavailable. `Unverified` below means not independently re-reviewed;
individual Evidence fields distinguish runtime results from code inspection.

| High | Consequence | Evidence |
|---|---|---|
| S10-001 | Edit current can overwrite the newly saved design with its old appearance. | Reproduced by saving, editing again, overwriting and reading back the named file. |
| S10-011 | Middle-button paste of a native colour can terminate the application. | Ownership error confirmed by source review; no crash or malformed-input probe. |
| S10-025 | An equals sign in a gradient name can make the complete saved theme disappear from the library. | Overwrite succeeded; a fresh Preferences instance omitted the theme. The file remained on disk. |

## Coverage and validation

- Read all six `.cpp`/`.h` pairs (`ThemeEditor`, `ColorSelector`,
  `ColorTools`, `Theme`, `SystemIcons`, `BackgroundImage`) and
  `BackgroundEffect.h`: **13 files, 10,785 lines**. Followed the effect
  implementation in `IconList.cpp`, the editor/Preferences save and
  readback paths, live widget and companion-binary users, tests and S0
  leads. No separate `BackgroundEffect.cpp` is part of the baseline.
- Built frozen `swordfish` with the native Autotools/FOX 1.6.57 toolchain
  in a private scratch tree. Small Xvfb checks used disposable HOME/XDG
  directories, the bundled resources and the existing GUI regression's
  dialog-driving convention. Icon checks read the installed icon index
  and used the system converter; test assets and the generated locale
  stayed in scratch. The full regression suites were not rerun.
- The first editor check printed all five expected save/cancel transitions,
  then exited **139** on process teardown. The exact crash site was not
  established; [S5-008](S5-main-window.md) is related context, not a
  diagnosis. The final save/readback runs closed the editor and Preferences,
  printed `save checks passed; editor and preferences closed`, and exited
  **0** using the regression harness's explicit-exit convention. These
  runs establish persistence behaviour, **not** clean application teardown.
- The separate resource check initially exited 134 in its scratch PNG
  writer before testing import. With valid one-pixel PNG fixtures it exited 0;
  the isolated SVG check also exited 0. No user themes, icons or settings
  were modified. The S10 scratch tree was removed at handoff.

## Findings

### S10-001 - Edit current can reopen the old appearance under the newly saved theme's name

- **Severity**: High
- **Category**: Conflict
- **Location**: `src/ThemeEditor.cpp:3398-3401,3496-3528,3995-4003`; `src/Preferences.cpp:2501-2510`.
- **Evidence**: The editor copies `themes` into `choices`. Save updates the named row in both lists and Preferences also updates its special current row (`Themes[0]`). The editor does not update `choices[0]`. Its next Edit current resolves row zero, then takes the *name and overwrite index* from the newly active registry entry.
  An isolated frozen-source save/readback reported `after save: disk-marker=1 active-marker=1`, `edit current: saved-name=1 original-effect=1 saved-marker=0` and `after overwrite: disk-marker=0 disk-original-effect=1`. The overwrite changed a different property; the previously saved effect was lost from the named file.
- **Impact**: In the same editor session, a user can save a theme, choose Edit current to make one further change, and overwrite that very theme with the pre-save appearance plus the new change. Reopening the entire editor first avoids it. No loss is alleged on merely opening Edit current.
- **Suggested fix**: Refresh the editor's current row from the successfully activated theme, or have Edit current request the current appearance directly from Preferences.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed High (rubber-duck; model identifier unavailable). Ordinary editor commands reach the stale row and the overwrite writes the wrong design. The confirmation prompt does not resynchronise it.
- **Related**: `docs/manual/index.html:702,709`. Distinct from the library boundary issue S9-001.

### S10-002 - Cancelling Save silently applies pending edits to the mockup

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ThemeEditor.cpp:3564-3573,3864-3870,3958-3995,4027-4035`.
- **Evidence**: `save()` calls `applyDraft()` before the overwrite/copy question, name dialog, validation or persistence. It clears the pending and redo steps and copies draft to applied even if the user subsequently cancels. Discard pending then has equal draft/applied states to work with.
  The isolated editor reported `before cancel: pending=1` and `after cancel: pending=0 applied-marker=1`.
- **Impact**: Cancelling a save writes nothing to disk but changes the editor's undo/redo history and removes the documented Discard pending option.
- **Suggested fix**: Stage the candidate and retained history without mutating editor state; commit the state transition only after a successful save.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:708-709`.

### S10-003 - The first panel included in a mockup image can be unioned with uninitialised bounds

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/ThemeEditor.cpp:153-168,1236,1288-1294,1741-1745`.
- **Evidence**: The two region members have no initialisers. FOX 1.6's `FXRectangle()` has an empty body (`FXRectangle.h:46` in the installed headers). The first `includeRegion` tests `bounds.w` and `bounds.h` before assigning the first rectangle. A positive garbage extent takes the union branch, which also reads `bounds.x/y`; the all-panels region then copies the result.
- **Impact**: The editor has no defined starting bounds for positioning a file-panels or all-panels background. A zero-filled allocation can hide the problem. No crash is needed for the uninitialised read.
- **Suggested fix**: Initialise both members to `(0,0,0,0)` before including any visible panel.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/ThemeEditor.cpp:1541-1564` consumes the resulting region.

### S10-004 - Hide private names leaves some file-list names visible

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ThemeEditor.cpp:1517-1534`; `src/FileList.cpp:7216-7236,8157,8760-8767`.
- **Evidence**: The mockup replaces column zero with a placeholder; for every other column it replaces text only if it contains `/`. The file list supplies the owner, group and link target as separate configured columns. For example, a link target displayed as `-> notes.txt` has no slash, so it is painted verbatim.
- **Impact**: Someone sharing a mockup screenshot after enabling Hide private names and paths can still reveal a filename or account name in details view.
- **Suggested fix**: Mask sensitive columns by column ID, including relative link targets, rather than detecting paths by punctuation. Test with reordered columns and a single-component link target.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:705`; `tests/theme-workflow-regression.cpp:1352-1356` captures a private preview but does not check these fields.

### S10-005 - First colour and Fill colour edit the last selected gradient stop

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ThemeEditor.cpp:2468,2486,2532-2533,2730-2748`; `src/IconList.cpp:2252-2256,2298-2305`.
- **Evidence**: First colour, Fill colour and the selected gradient stop's Colour button all send `ID_STOP_COLOR`. The handler uses the current stop. Only Second colour sets a particular stop (index 1). Press Second colour, then First colour: both point to index 1. Solid fill is painted from stop zero.
- **Impact**: One pattern colour changes twice, or changing the apparent solid fill has no visible effect because a different stop was edited.
- **Suggested fix**: Give first/fill, second, and selected-stop edits distinct targets; do not use the gradient selection to identify the first fill colour.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:716-717`.

### S10-006 - Comparing with the original does not prevent hidden draft edits

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ThemeEditor.cpp:3593-3601,3687-3697,3847-3855,3892-3936,4027-4037`.
- **Evidence**: Compare switches the canvas to `original`, but the property sheet still reads `draft`. Edit is disabled while Inherit remains enabled (`onUpdate` defaults to enabled for that ID). Inherit and the reset commands change the draft without leaving Compare.
- **Impact**: The displayed preview and property sheet can disagree, and a user can change or save a draft override they cannot see until unchecking Compare.
- **Suggested fix**: Make comparison consistently read-only, including inheritance/reset, and show properties of the theme being displayed.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:707` tells users to uncheck Compare to continue editing.

### S10-007 - Off-screen gallery items keep an idle timer scanning the entire list

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/ThemeEditor.cpp:2223-2257,2585-2599,3026-3075`.
- **Evidence**: Both thumbnail loaders mark `remaining` for *any* unloaded item before testing visibility. They only decode visible items. If one item stays off screen, the timeout runs again in 100 ms and walks the preview vectors even with no change in viewport or content. The background editor scans both pattern and texture lists.
- **Impact**: A large gallery incurs repeated GUI-thread scans at rest, proportional to the number of entries rather than the visible tiles.
- **Suggested fix**: Stop when there is no visible pending work; schedule another bounded batch when scrolling, resizing, changing tabs or refreshing the gallery.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 did not benchmark gallery idle time; this is a code-path finding, not a measured CPU percentage.

### S10-008 - Readability can grade the wrong background for address text

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ThemeEditor.cpp:1583-1586,1843-1853,1884-1903,3604-3624`; `src/Theme.cpp:91-95`.
- **Evidence**: Without an explicit address background, both the preview field and the live field use `main.field`. The contrast routine instead seeds the address samples from `colorFor("address","background")`, a shaded bar colour, and does not add the solid field colour. The displayed grade and the black/white recommendation use that result.
- **Impact**: Dark text on an equally dark field can pass the advisor if the surrounding address bar is light. Changing only the inherited field colour does not correct the calculation.
- **Suggested fix**: Use the effective painted text surface for each node (including inherited field colours) in both sampling and cache invalidation.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/Theme.cpp:199-238` distinguishes the field and shaded background roles.

### S10-009 - Replacing an active background image at the same path leaves stale preview pixels

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ThemeEditor.cpp:1539-1565,1755-1760,3282-3322,3832-3840`.
- **Evidence**: `renderOverlay` caches by reference, mode, scope, region, opacity, asset root and window dimensions, not by file version. It saves the key even when loading fails. Replacing the currently selected library image keeps all these inputs unchanged; `setTheme` invalidates the canvas but not that cache.
- **Impact**: The gallery can show the new file while the mockup and its contrast sampling still use the old image, or no image after a previous read failure.
- **Suggested fix**: Invalidate the affected overlay and contrast samples on a successful replacement or explicit refresh; do not indefinitely cache failed loads.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: The gallery itself clears its icons at `src/ThemeEditor.cpp:3077-3087`.

### S10-010 - Reusing a gradient name leaves two contradictory presets in the open editor

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ThemeEditor.cpp:2504-2512,2940-2958,3842-3845`.
- **Evidence**: Saving a named gradient replaces one map entry (`gradient.<name>`) but unconditionally appends a visible label and effect. Saving the same name twice leaves two choices with different values; reconstructing the dialog shows only the last one.
- **Impact**: The same name can apply a different gradient depending on which duplicate row is clicked.
- **Suggested fix**: Update the existing named row, or reject duplicate names explicitly. Keep recent entries distinct.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:716`.

**Tool-lead dispositions (ThemeEditor):** `areaKeys` at line 3662 is indexed
from the tree-item data populated at lines 3447-3454: the outer loop is
bounded by the array length and each area's property list fits its 32-slot
stride. No out-of-bounds producer was found. The increment at line 2630 is
bounded and short-circuits before indexing past the items; the parallel
vectors are populated per item. The negative `numsortheader` check at line
1870 is dead (`FXuint`; `src/IconList.h:259,782-785`); there is no signed
"unsorted" sentinel in the setter. Remove that redundant comparison rather
than treating it as evidence of a negative index or crash.

### S10-011 - A native colour paste frees the colour value instead of the returned buffer

- **Severity**: High
- **Category**: Stability
- **Location**: `src/ColorSelector.cpp:595-615` (`ColorWell::onMiddleBtnRelease`).
- **Evidence**: The successful native-colour branch receives an allocated `pointer`, decodes its contents into the scalar `FXColor color`, then passes `&color` to `FXFREE`. FOX requires the address of the allocation pointer (`fxdefs.h:622-627`). The corresponding drop path at lines 327-332 frees `&pointer` correctly.
- **Impact**: An ordinary native-colour selection can cause an invalid free during middle-button paste and terminate the application. This is a static ownership finding, not a reported runtime crash or an exploit claim.
- **Suggested fix**: Release the returned buffer, preferably through the same validated decoder/owner as drag-and-drop.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed High (rubber-duck; model identifier unavailable). The ordinary native selection path is reachable; the release argument has the wrong type and ownership. No runtime crash test was required or performed.
- **Related**: `src/ColorSelector.cpp:413-430,685-700` supplies and advertises the native selection; no fault-injection probe.

### S10-012 - Colour transfers do not check their lengths or allocation results

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/ColorSelector.cpp:327-342,365-382,413-435,608-620`.
- **Evidence**: The receive paths decode a fixed record without checking the byte count returned by FOX. The text paths write a terminator after an unchecked resize; the outbound handlers also fill allocations without checking success.
- **Impact**: Incomplete interoperability data or an allocation failure can cause an invalid memory access rather than a rejected drop/paste. Separate from S10-011, which affects the normal ownership path.
- **Suggested fix**: Require a complete native record, validate lengths before conversion, check allocations and leave the well unchanged on transfer failure.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from High to Low (rubber-duck; model identifier unavailable). The checks are missing, but normal senders supply a complete record and the allocations are small. No harmful outcome on the conforming path was shown for this separate finding.
- **Related**: S10-011. Source inspection only; no malformed transfer was generated.

### S10-013 - Dropping a colour into a custom well does not save that well

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ColorSelector.cpp:327-346,837-853,979-982,1305-1334,1703-1730`; `src/ColorSelector.h:1045-1049`.
- **Evidence**: A successful drop calls `setRGBA(..., TRUE)`, which sends `SEL_COMMAND`. The custom-well command handler selects the colour but never writes `wellname[which]`. Only the `SEL_CHANGED` handler writes that key; the drop does not send it.
- **Impact**: The new swatch appears in the current dialog but reopening the picker reads the old swatch, contrary to its documented automatic persistence.
- **Suggested fix**: Persist a successful user assignment to the destination well, separately from clicking it to select its existing colour.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: A normal drop and a middle-button paste share the notification path.

### S10-014 - A drop onto the main well leaves the Picker fields and recent colour stale

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ColorSelector.cpp:327-346,977-978,1095-1097,1634-1663,1923-1934`; `src/ColorTools.cpp:423-450,478-490`.
- **Evidence**: The main well sends `SEL_COMMAND` after accepting a drop. `onCmdWell` forwards its colour to the outer target without synchronising `rgba`, `hsva` or `ColorTools`; only `onChgWell` performs that sync. Accept remembers the `ColorTools::current` value, whereas `getRGBA()` reads the well.
- **Impact**: The accepted colour can disagree with the After swatch, text fields and recent colour. A subsequent slider adjustment can start from the previous colour.
- **Suggested fix**: Synchronise from the actual well for either notification before notifying the outer target.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-013 (different destination and state).

### S10-015 - The picker constructs and maintains three hidden slider panels and a hidden wheel

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/ColorSelector.cpp:933-990,1100-1270,1419-1621,1810-1868`.
- **Evidence**: Picker and By name are the two selectable pages. A separate hidden frame still constructs the former wheel, RGB, HSV and CMY panels. Their message ranges, arrays of widgets and FOX streaming code remain in the selector. The visible picker uses `ColorTools`, not those sliders.
- **Impact**: Each dialog constructs unused controls and the implementation maintains two sets of conversion and synchronisation code.
- **Suggested fix**: Separate the small amount of still-shared colour state from the legacy widgets; retire the hidden controls and their wiring together, taking account of any required FOX stream compatibility.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: The comment at `src/ColorSelector.cpp:1104-1105` identifies this as transitional. This is not a request to bring the old pages back.

### S10-016 - The shared colour table is compiled separately into both of its consumers

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/ColorSelector.h:13-710`; `src/ColorSelector.cpp:1280-1282,1680`; `src/ColorTools.cpp:279-280`.
- **Evidence**: The large namespace-scope `const` array is defined in a header with internal linkage. Baseline-wide search found the two implementation files reading it. `nm -S` on their freshly built objects shows a local `fxcolornames` data symbol of size `0x2a80` (10,880 bytes) in **each**.
- **Impact**: There are two copies of the pointer/colour table, and consumers unrelated to named-colour lookup include hundreds of table entries through the widget header.
- **Suggested fix**: Define the table once and share its lookup/enumeration interface. Preserve the existing X11 names and values.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0's separate `ColorDialog::isOpaqueOnly` lead also holds: all baseline call sites of `isOpaqueOnly()` target the selector or the well, not the dialog wrapper (`src/ColorSelector.cpp:1969-1972`).

### S10-017 - The custom-well selector range has one more ID than there are wells

- **Severity**: Low
- **Category**: Conflict
- **Location**: `src/ColorSelector.h:904-910,956-958`; `src/ColorSelector.cpp:979-982,1033-1085,1703-1710`.
- **Evidence**: The map uses an inclusive range ending at `ID_CUSTOM_FIRST + 24`. The 24 controls use offsets 0 through 23; the changed handler asserts `which < 24` and indexes a 24-entry name table.
- **Impact**: The last mapped slot cannot denote a well. No shipped widget was found sending that slot; this is a maintenance trap, not an observed out-of-bounds event.
- **Suggested fix**: Express the inclusive end as first plus count minus one, and use that same count for the controls, keys and bounds check.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-013.

### S10-018 - Failed palette export can destroy the previous contents of the destination

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ColorTools.cpp:725-736` (`onPaletteFile`, export).
- **Evidence**: After overwrite confirmation the exporter opens the final path with `std::ofstream` (truncate), writes the header/entries, closes it, and only then tests the stream. There is no staged output or backup.
- **Impact**: If the disk fills or a write/close fails, the error is reported but the previously valid palette has already been replaced with an empty or partial file.
- **Suggested fix**: Write a temporary sibling, verify the stream including close, then rename it over the destination. On failure leave the original in place, as the theme-file writer already does.
- **Effort**: S
- **Confidence**: High
- **Verification**: Downgraded from High to Low (rubber-duck; model identifier unavailable). The user has approved replacement, a failure after successful open is required, the error is reported and the in-memory palette can be exported again. The old destination contents are not thereby restored.
- **Related**: `src/Preferences.cpp:250-279`. Distinct from S9-038 (registry truncation on a *successful* settings write).

### S10-019 - Palette export and import disagree on format and valid output

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ColorTools.cpp:646-656,719-736,780-814`.
- **Evidence**: The chooser offers Swordfish/GIMP extensions in both directions. Export always writes Swordfish `name=` / `color=` records, even to a `.gpl` file. Export also accepts an empty list that the same program's importer rejects (`!imported.empty()`). Editing/export have no entry cap; import tests `imported.size() > 1024` *before* processing the next line, so even the read boundary depends on whether another line follows.
- **Impact**: An apparently successful export can be unusable in GIMP or impossible to import back into Swordfish.
- **Suggested fix**: Advertise only supported output formats (or implement a real GPL writer); define shared read/write constraints and enforce them before touching the destination.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-018 concerns write failure rather than format compatibility.

### S10-020 - Taking brightness down to black loses the colour's hue and saturation

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ColorTools.cpp:177-182,425-435,492-506`; `src/ColorSelector.cpp:1748-1769`.
- **Evidence**: Each brightness event derives hue and saturation afresh from the last quantised RGB value, then publishes RGB again. At zero brightness, all input hues become `(0,0,0)`; converting that back yields zero saturation. The plane also overwrites its stored HSV on that round trip.
- **Impact**: Moving only the brightness slider down to zero and back up turns a saturated colour grey. Selecting hue/saturation while brightness is zero cannot recover the choice.
- **Suggested fix**: Retain the picker's continuous HSV state for slider and plane edits; convert to RGB for output, not as the sole input for the next HSV edit.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/ColorTools.cpp:219-234` (plane edits).

### S10-021 - Near a screen edge the magnifier outlines a different pixel from the one it reports

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/ColorTools.cpp:26,40,58-90`.
- **Evidence**: The sampling square is clamped to the screen. The text correctly indexes `(x-left,y-top)`, but the outline stays at the default `(4,4)`. Its only assignments to the adjusted coordinates are in the unsupported-visual branch immediately before a failure return.
- **Impact**: On a valid visual, at the top-left corner the text describes cell `(0,0)` while the outline highlights `(4,4)`.
- **Suggested fix**: Set the selected cell coordinates on every successful sample before painting the popup.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: This does not imply the accepted screen colour itself is wrong.

### S10-022 - An unreadable palette index leaves Save able to replace it with an incomplete index

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/ColorTools.cpp:590-617,659-698`.
- **Evidence**: An invalid stored shared-palette count clears the in-memory map and the chooser and returns; it neither disables Save nor clears previously displayed editable entries. The next Save inserts only the edited palette into that empty map, rewrites slot zero, and sets the count to one.
- **Impact**: After a corrupt count, an otherwise ordinary save can overwrite the first palette and hide the remaining recoverable slots. The invalid count is a prerequisite; this is not a normal-profile loss claim.
- **Suggested fix**: Mark the shared index unavailable for writing until successfully loaded or explicitly recovered. Clear stale fields on scope changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S9-038 concerns well-formed indexes with oversized individual values.

### S10-023 - Palette decoding repeatedly scans the complete entry string on the UI thread

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/ColorTools.cpp:564-580,619-634`.
- **Evidence**: Each iteration recounts all `|` separators in the same string, then uses `section('|', i)` to find the ith entry from the start. Loading a palette with many short names therefore takes quadratic work in the entry count before populating the list.
- **Impact**: The picker spends avoidable time parsing longer saved palettes when opened or switched.
- **Suggested fix**: Advance a single delimiter cursor; keep the existing all-or-nothing swap on successful parsing.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: The S0 `onPlane` dead-store lead at `src/ColorTools.cpp:495-505` is also genuine but cosmetic: every branch overwrites the initial `current` value.

### S10-024 - In a decimal-comma locale the picker rejects its own copied colour

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/ColorTools.h:26-28,50-51,73`; `src/ColorTools.cpp:282-306,440-446,511-528`; `src/main.cpp:421-424`.
- **Evidence**: The RGBA, HSV and CMYK display/copy fields use locale-sensitive decimal formatting. The parser counts commas as channel separators before calling `strtod`. The frozen picker and its parser reported `numeric=C display=rgba(23, 45, 67, 0.5020) accepted=1` and `numeric=de_DE.UTF-8 display=rgba(23, 45, 67, 0,5020) accepted=0` for the same colour. The second locale was generated privately; neither the host locale nor user settings were changed.
- **Impact**: Copy/paste of the displayed RGBA (also decimal HSV/CMYK) is not reliable across supported locales; an invalid field prevents Accept. HEX is a workaround.
- **Suggested fix**: Use one locale-independent grammar for both formatting and parsing transferable colour codes. Keep translated labels and explanatory text localised.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:713`. The header's six code/copy slots agree with the message ranges; `ID_PALETTE_COLOR` is inside the mapped Add-through-Save range. S0's three shadowed `error` locals at `ColorTools.cpp:564,626,781` are diagnostic strings, not accesses to the label pointer; no missing handler or invalid widget access established.

### S10-025 - An equals sign in a gradient name makes a successfully saved theme unreadable

- **Severity**: High
- **Category**: Broken
- **Location**: `src/Theme.cpp:247-272,357-364`; `src/ThemeEditor.cpp:2939-2949,3842-3845`; `src/Preferences.cpp:215-219,263-280,563-566,2395-2426,2476-2506`.
- **Evidence**: The editor rejects semicolons and newlines in preset names but accepts `North=South`. The encoder escapes the key; the decoder rejects `=` **after** unescaping it and rejects the whole property map. In a disposable profile the probe used the editor's preset setter and actual Overwrite on a previously readable named theme. Result: `gradient overwrite: save=1 file=1 read=0 fresh-listed=0`; direct readback reported `Cannot load theme "S10 scratch theme": Invalid theme properties`. Closing the editor also reported a cleanup warning.
- **Impact**: One short, ordinary preset name replaces the last readable version. The next Preferences instance omits the entire theme. The file is still present and manually repairable; there is no claim it was deleted.
- **Suggested fix**: Use the decoder's key rules when creating presets, and round-trip validate the whole candidate before overwriting or activating it. Report which name is invalid while the user can still change it.
- **Effort**: S
- **Confidence**: High
- **Verification**: Confirmed High (rubber-duck; model identifier unavailable). The normal save validates the old file, not the new representation. The overwritten file is manually repairable, but the library and active-property reader reject it.
- **Related**: S9-003 is about **theme/folder names**; S9-022 requires an oversized aggregate line. Neither prerequisite applies here.

### S10-026 - Resetting main shading appears to work until the active theme is read again

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Theme.cpp:186-196,226-232,357-382`; `src/ThemeEditor.cpp:3916-3925`; `src/XFileExplorer.cpp:4306-4309`.
- **Evidence**: Reset removes `main.shading`; without it, `colorFor` uses 7%. `writeActive` leaves the old `SETTINGS/bar_shading` in place when the property is absent. `current` reads that value back into the map. A real write/read with the old value 19 reported `reset: draft-shading-empty=1 reloaded-shading=19`.
- **Impact**: Bars in the saved draft and those themed on a later refresh or restart can differ even though the user requested inherited defaults.
- **Suggested fix**: Define one inherited shading value and synchronise or clear the legacy key when resetting. Distinguish an old-format profile from a newly saved explicit reset.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `docs/manual/index.html:711`. S9-069 separately covers precedence of the normal font; an absent font falling back to the app's normal font is not by itself a second defect.

### S10-027 - Applying the same imported font can repeatedly allocate it and lose ownership

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/Theme.cpp:106-118,288,497-504`; `src/XFileExplorer.cpp:4278,4306-4309,4354`.
- **Evidence**: New fonts are keyed by the theme's input text. The next apply reconstructs the map using FOX's normalised `font->getFont()`. On one label, `DejaVu Sans,100` was reused; `DejaVu Sans,100,40` normalised to `DejaVu Sans,100,normal`. Three consecutive applies of that same numeric spelling produced three distinct objects. Across the six applies, the final result was `font input=DejaVu Sans,100,40 list=4 distinct=5 normalized=DejaVu Sans,100,normal`. The old duplicate-key pointer is dropped when the owner vector is rebuilt.
- **Impact**: With that valid imported font spelling, refreshing a themed subtree can leak a created FOX/X11 font each time, not just once per chosen face. Even canonical fonts no longer in use stay in the cache until main-window teardown.
- **Suggested fix**: Keep one owning entry per canonical descriptor, normalise before both insertion and lookup, and preserve ownership when applying partial subtrees. Release unused fonts only once no widget references them.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from High to Low (rubber-duck; model identifier unavailable). The leak is real but requires a noncanonical imported spelling and repeated theming; defaults and picker-produced descriptors are canonical. Lost wrappers are not a measured severe resource exhaustion or a use-after-free.
- **Related**: S5-024 concerns the Help window; S7-013 concerns tab font weight. Neither accounts for this owner-list loss.

### S10-028 - Shared widget theming introduces a file-manager-only dependency in the Write binary

- **Severity**: Medium
- **Category**: Conflict
- **Location**: `src/Theme.cpp:469-492,506-518`; `src/FilePanel.h:543-549`; `src/Makefile.am:92-126`.
- **Evidence**: Both executables link `Theme.cpp`; Write does not link `FilePanel.cpp`. The shared area resolver compares a class-name string then casts to `FilePanel` to consult three member pointers. S0's full vptr build exposed the unresolved `FilePanel` type information in `Theme.o`; the normal build in this stage succeeded. The shell's request dispatch at line 516 is a message, not that downcast.
- **Impact**: An otherwise useful sanitizer configuration cannot link the companion binary; the shared layer also knows the private widget layout of a class not present there.
- **Suggested fix**: Ask the owning container for an optional area via a small shared interface or FOX message, as with the image-owner policy. Leave companion windows on their existing fixed dialog palette.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 sanitizer/linker lead; S11/S18 also track `MessageBox.o`. S0's separate line-515 null-shell warning had no demonstrated null-producing caller among the dialog, menu and toolbar paths reviewed; not counted as a crash.

### S10-029 - Picker contrast treats a transparent background as its hidden RGB colour

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/Theme.cpp:414-432`; `src/ColorTools.cpp:398-403,452-454,534-536`; `src/ColorSelector.cpp:148-170,213-225`.
- **Evidence**: The contrast-background well accepts alpha and displays the colour over white and black. The grade and text suggestion composite only the *foreground*; the background luminance ignores alpha. White text over transparent black is therefore graded as white on black (21:1), even though white on the white half has 1:1 contrast.
- **Impact**: The picker can recommend white text and report an AAA pass without knowing the surface beneath a transparent background.
- **Suggested fix**: Require an opaque comparison background, or composite onto a named base and show the grade for that resulting colour. Do not issue an unqualified grade for an unknown backing surface.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-008 concerns which opaque surface the **editor** samples; this finding concerns the standalone picker.

### S10-030 - Reading a theme with many properties repeatedly rescans its whole metadata string

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/Theme.cpp:258-265`; `src/Preferences.cpp:182-189,215-219,562-566`.
- **Evidence**: For each property the loop counts all ampersands again and uses `section('&', i)` to find that record starting at the beginning. The library enumerator invokes this parser even when it ultimately retains only a deferred reference.
- **Impact**: Many short properties on one otherwise valid line take quadratic scanning work while opening Preferences. No wall-clock delay was extrapolated from the source.
- **Suggested fix**: Advance a single record cursor while preserving key/value validation, all-or-nothing commit and legacy migration.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-023 is a separate inner palette decoder; S9-022 concerns a size-limit mismatch, not parsing cost.

### S10-031 - The public theme serializer is not used by either persistence path

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/Theme.h:34-39`; `src/Theme.cpp:329-334,367-382`; `src/Preferences.cpp:263-270`.
- **Evidence**: A whole-baseline search for `serialize` found the `Theme` method only in its declaration and definition. Other calls are on `BackgroundEffect`. The unused method returns one semicolon-separated record; the library writes named lines and the active theme writes settings entries.
- **Impact**: There is a third, apparently supported theme representation which neither writer uses and which needlessly has to track format changes.
- **Suggested fix**: Remove the unused method after confirming there is no external API commitment. Keep `encodeProperties` and the separate, actively used effect serializer.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 unused sections. The header's fixed default-theme boundary already has a verified consequence in S9-001; not recounted here.

### S10-032 - A normal installed icon index is truncated and valid icons are missed

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/SystemIcons.cpp:149-169,358-378,386-409,999-1025`.
- **Evidence**: `fgets` chunks of 4,095 bytes are treated as whole lines. This host's `hicolor` `Directories=` line is 11,473 bytes excluding its newline: only 240 of 649 directory names fit completely; the next fragment is `48x`. The other 409 are not indexed from that list. Six distinct installed icon names occur only beyond the complete prefix. For `48x48/apps/gvim.png`, the frozen direct resolver reported `hicolor: installed=1 resolved=0`.
- **Impact**: Applications or file associations can display a fallback even though the selected/inherited theme has the requested icon. This is the freedesktop resolver, not the action chooser's recursive scan.
- **Suggested fix**: Read complete logical lines in the shared metadata reader; if imposing a limit, reject and diagnose an overlong line rather than silently accepting a prefix. Preserve directory order and scaled-directory support.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `tests/custom-actions-ui-regression.cpp:3296-3304,3392-3429` exercises sizes and inheritance with short directory lists.

### S10-033 - A warm single-icon lookup reparses metadata and stats every directory twice

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/SystemIcons.cpp:640-680,685-726,999-1010`; `src/icons.cpp:760`.
- **Evidence**: Outside a bulk batch, `indexedTheme` reparses the index, then builds fresh stamps. When they equal the cached vectors it immediately calls `stat` again on every path before returning the cached icon index. For R roots and D listed directories this is two passes over `1 + R*(1+D)` paths per cache hit, before checking the actual icon candidates.
- **Impact**: An individual lookup pays filesystem cost proportional to the entire theme even when nothing changed. This does **not** describe every icon at startup: the bulk loader deliberately uses a scoped snapshot.
- **Suggested fix**: Compare one newly collected stamp vector; reuse parsed directory metadata while its own stamp is unchanged. Keep snapshots short-lived and continue checking the chosen file.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0's `minimum` and `maximum` initialisation at `SystemIcons.cpp:551-571` is intentional: fixed, threshold and scalable types have different distance rules.

### S10-034 - Once built, the named-action icon chooser keeps deleted paths and misses additions

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/SystemIcons.cpp:821-836,875-886,917-918,1106-1113,1152-1186,1224-1230`.
- **Evidence**: Both positive and negative entries are scoped to the preferred theme name and root list, not their contents. The first full chooser scan can discover an earlier miss; after that, even reopening the chooser returns the old catalog. A disposable host theme gave `action icon: initial-miss=1 added-found=0 catalog-found=1 removed-still-resolves=1`. The returned path no longer existed.
- **Impact**: New icons need not appear and removed ones can still be offered; loading the latter returns no image rather than searching an inherited alternative. Changing themes or restarting rebuilds the catalog.
- **Suggested fix**: Retain the fast targeted startup cache, but provide invalidation on chooser refresh or a directory generation change and re-resolve vanished positives.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: History 3.40 and `tests/custom-actions-ui-regression.cpp:3606-3624` explicitly retain targeted misses until the first catalog build; the remedy need not reintroduce a full scan on startup.

### S10-035 - A same-second SVG edit can continue to display the old rendering

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/SystemIcons.cpp:1243-1258,1274-1285`; `src/xfeutils.cpp:3157-3163`.
- **Evidence**: The persistent PNG key contains only source path, whole-second mtime, byte count and target size. Two ordinary same-length SVGs with different nanosecond mtimes within one second produced `svg: before=#FF0000 cached-after-edit=#FF0000 uncached-after-edit=#0000FF` using the installed converter.
- **Impact**: A corrected or replaced SVG can keep its old pixels even across application restarts. Clearing the cached file makes the change visible.
- **Suggested fix**: Use a precise source generation (or a content digest) for rendered files, and retry once if a cached PNG cannot be decoded. Directory stamps at lines 654-677 also compare only whole seconds and size; the direct resolver's late-add regression explicitly changes the index size.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-034 concerns name-to-path resolution; here the path is correct but the pixels are stale.

### S10-036 - An SVG cache hit still requires a converter, and discovery accepts non-executables

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/SystemIcons.cpp:1086-1103,1231-1256`; `src/xfeutils.cpp:2230-2236`.
- **Evidence**: The loader returns early if converter discovery fails, before looking up an existing rendered PNG. With a populated private cache the probe reported `svg cache: converter-absent=1 warm-loaded=0`. Discovery uses existence by `lstat`, so a non-executable entry or dangling link beside the app also takes precedence over a usable converter on `PATH`.
- **Impact**: Previously rendered icons disappear or fall back unnecessarily; one unusable candidate also prevents first-time conversion using a later valid candidate.
- **Suggested fix**: Try a valid cache entry first. For conversion, require a regular executable and report failure distinctly from a missing icon.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/SystemIcons.h:38-39` describes only the bundled path, although the implementation searches `PATH` too.

### S10-037 - The GUI waits for SVG conversion without a deadline or an interrupted-wait retry

- **Severity**: Medium
- **Category**: Stability
- **Location**: `src/SystemIcons.cpp:601-616,1253-1271`; `src/CustomActionsUI.cpp:1629-1648`; `src/xfeutils.cpp:3157-3163`.
- **Evidence**: On a cache miss the icon loader spawns the converter and calls blocking `waitpid(pid, ..., 0)` once. No UI events are serviced during that wait; `EINTR` takes the same failure path as a permanent wait error even though the child may still be running.
- **Impact**: A slow conversion stalls its caller; an interrupted wait can incorrectly report failure and clean up output before conversion finishes. No hung converter was run and no permanent zombie is asserted.
- **Suggested fix**: Retry interrupted waits and ensure the child is reaped before removing its output. Bound uncached conversion or handle it outside the UI thread, preserving a fallback icon.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/CustomActions.cpp:1558` already retries an interrupted `waitpid`.

### S10-038 - Superseded SVG cache files are never reclaimed by the icon loader

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/SystemIcons.cpp:1237-1259,1278-1285`.
- **Evidence**: Each source revision and requested side can create a new filename; cleanup on this path is only for failed pending files. A frozen-tree search for the `action-icons` cache found no reader that removes superseded entries or enforces a size limit.
- **Impact**: Repeated SVG edits, theme switches and icon-size changes can accumulate unused PNGs in native or portable cache storage. Repeated reads of one unchanged icon do not by themselves create additional files.
- **Suggested fix**: Keep persistent reuse but prune unreferenced/old entries with a bounded policy, outside the paint path.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Not the in-memory device-symbol cache in S1-024.

### S10-039 - Named-action cache hits compute the same filesystem roots twice

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/SystemIcons.cpp:101-145,785-802,821-836,1165-1171`; `src/CustomActionsUI.cpp:1637-1648`.
- **Evidence**: `actionIconCache` builds and canonicalises the roots, then `preferredActionTheme` builds exactly those roots again to classify the selected directory. This happens before the ready/miss checks, including individual loads immediately following prefetch.
- **Impact**: Cached lookups still repeat directory checks and canonicalisation unnecessarily for each configured action.
- **Suggested fix**: Pass the already-built roots to `preferredActionTheme`; preserve detection of host-root and GTK setting changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-033 addresses the different freedesktop metadata-index cache.

### S10-040 - A first read failure is cached as an empty icon mapping for the process

- **Severity**: Low
- **Category**: Broken
- **Location**: `src/SystemIcons.h:31-33`; `src/SystemIcons.cpp:1029-1065`; `src/xfeutils.cpp:1393-1409,3155-3173`.
- **Evidence**: The map-file resolver inserts its new map regardless of whether `fopen` succeeded or the read finished without error. Future lookups at the same resolved path do not reopen it or check its version.
- **Impact**: Repairing an unreadable or incomplete mapping file in place does not restore themed icons until restart; the default artwork masks the missing mappings.
- **Suggested fix**: Cache only a successfully read map, associate it with the file's generation and distinguish an unreadable map from an intentionally unmapped name.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: This concerns the shared legacy-to-freedesktop **mapping file**, not S10-034's named-action catalog.

### S10-041 - The legacy portable-action icon encoder has no callers; the decoder still does

- **Severity**: Low
- **Category**: Orphaned
- **Location**: `src/SystemIcons.h:59-61`; `src/SystemIcons.cpp:1189-1228`; `src/CustomActionsUI.cpp:1503-1510`.
- **Evidence**: Whole-baseline search found `portableCustomActionIconReference` only in its declaration and definition. Legacy `portable-action:` strings are still resolved by `customActionIconPath` during migration and loading; the migration regression includes an old reference.
- **Impact**: An obsolete writer is advertised next to a still-required reader, making removal of the wrong half of the compatibility path more likely.
- **Suggested fix**: Remove just the unused encoder and label the decoder as legacy-compatible. Also update the header's SVG-cache advice: the actual direct-theme load at `src/xfeutils.cpp:3161` requests caching.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S0 unused sections; `tests/custom-actions-ui-regression.cpp:4821`.

### S10-042 - Replacing an individual library graphic discards the old file before the copy completes

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/BackgroundImage.cpp:274-295`; `src/IconList.cpp:2084-2109`; `src/ThemeEditor.cpp:987-991,1022-1029,1059-1066,1091-1096,2889-2892,3293-3295`.
- **Evidence**: Direct image, pattern and texture replacements use `FXFile::copyFiles(..., true)` against the live destination. The source is checked first and the UI skips the same inode, but neither stages the write. Tracing a **successful** replacement of two different one-pixel PNGs in a disposable library showed FOX unlinking `S10-probe.png`, then opening that same name with `O_CREAT|O_TRUNC`.
- **Impact**: A later create, copy or write failure can leave a previously valid user graphic missing or partial. Only a user asset selected for replacement is at issue; built-ins are protected. The trace establishes the ordering, not a simulated disk failure.
- **Suggested fix**: Stage and fully close a replacement beside its destination, then rename it into place. Preserve folder-import rollback for cancellation and keep the existing same-file and protected-asset checks.
- **Effort**: M
- **Confidence**: High
- **Verification**: Downgraded from High to Medium (rubber-duck; model identifier unavailable). The direct-copy ordering is confirmed. Loss requires an I/O failure following an approved replacement; the source remains available to retry, but a saved theme can lose its working library graphic in the meantime.
- **Related**: Folder imports explicitly supply `FolderImportChanges` and keep backups (`ThemeEditor.cpp:897-959,1074,1094-1095`); individual and multiple **file** imports do not. History 3.100 and 3.111.

### S10-043 - Reapplying a live background can keep the old pixels after a successful replacement

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/BackgroundImage.cpp:385-408,412-454`; `src/XFileExplorer.cpp:4275-4278`.
- **Evidence**: The live layer returns early when its settings and widget pointers match. It keeps the decoded source of smaller images until the reference or asset root changes. A real user-library import and overlay readback gave `live image: before=#FF0000 disk=#0000FF same-reference=#FF0000 reselected=#0000FF`. The failed-load flag likewise suppresses retries while the layer configuration is unchanged.
- **Impact**: Reapplying the same settings after correcting a background image need not update the main window. Toggling to a different reference and back reloads it.
- **Suggested fix**: Give asset changes an explicit generation/invalidation signal that clears both decoded source and rendered overlay and allows a failed load to retry.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-009 is the editor's **separate** mockup cache. The live panel union starts with `(0,0,0,0)` at line 198 and does not have the uninitialised bounds of S10-003.

### S10-044 - A 64-pixel gallery thumbnail decodes the full original on the GUI thread

- **Severity**: Medium
- **Category**: Speed
- **Location**: `src/BackgroundImage.cpp:20-27,247-263,367-376`; `src/ThemeEditor.cpp:3045-3056`.
- **Evidence**: `preview` calls the full-size PNG/JPEG loader with `IMAGE_KEEP`, then scales/composites into a 64-pixel tile. The input limit permits 32 million pixels (128 MB of four-byte pixels for one decoded original). The gallery loads up to four visible previews sequentially in one timeout.
- **Impact**: Browsing a folder of valid large photographs can require full decodes and substantial temporary memory to paint a handful of thumbnails. The bound is per decode, not four originals necessarily resident at once.
- **Suggested fix**: Bound decode work for thumbnails separately from full-size validation/import; use a thumbnail decoder or worker and publish only completed small images on the UI thread.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-007 concerns idle scanning when **nothing** is decoded. S0's JPEG marker warning is not evidence that all JPEGs fail: the two `fgetc` calls at line 33 consume distinct bytes. A checked seek instead of `rewind` would make a seek failure explicit.

### S10-045 - Panel-only backgrounds reserve and clear a full-window pixel buffer

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/BackgroundImage.cpp:194-203,307-321,426-450`.
- **Evidence**: Although the renderer clips the work to `region`, it first allocates/zeroes `w*h` pixels, where callers pass the whole anchor's width and height. A 3840 by 2160 window requires 33,177,600 bytes of pixel storage even if the image is limited to one small panel.
- **Impact**: The scoped mode saves some sampling work but not the backing storage or initialisation on resize. The byte count is calculated, not a measured RSS result.
- **Suggested fix**: Store a region-sized overlay with an explicit origin and translate in `blend`, preserving window-fixed alignment and transparent fit margins.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-043 concerns freshness, not the allocation size.

### S10-046 - A cached background still creates a fresh display image for each exposed gap

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/BackgroundImage.cpp:488-502,505-539`; `src/moderncontrols.cpp:2358-2368`.
- **Evidence**: After finding the overlay, every `drawBackgroundImage` allocates and fills a pixel buffer, blends the overlay, creates a FOX image, draws it, and destroys it. The packer calls that path separately for each visible gap, with another overlay/scope lookup each time.
- **Impact**: Small, frequent exposed regions repeatedly allocate client and display resources despite unchanged background pixels. No frame-rate claim is made.
- **Suggested fix**: Reuse bounded paint storage or cache composited surfaces by overlay generation and base colour; pass the already resolved overlay/origin through a single paint.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: Keep the existing gap clipping; this is not a recommendation to redraw child-covered regions.

### S10-047 - Background movement tracking retains entries for destroyed widgets

- **Severity**: Low
- **Category**: Stability
- **Location**: `src/BackgroundImage.cpp:146-160,405-409,455-471`; `src/moderncontrols.cpp:2362-2368`.
- **Evidence**: Each painted packer's address is used as a key in the process-wide origins map. Entries are cleared on layer changes or overlay rebuild, not on widget destruction. Moving to a new address adds a new entry; reuse of an old address consults its previous coordinates.
- **Impact**: Creating/removing panel widgets while the same overlay stays active can retain stale entries and trigger needless descendant updates. The key itself is not dereferenced as a destroyed widget.
- **Suggested fix**: Tie the last origin to the live widget or unregister it on destruction; retain invalidation on layer changes.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `trackBackgroundOrigin` has one production caller, the packer paint override.

### S10-048 - Three widget classes advertise an image policy identical to having no policy

- **Severity**: Low
- **Category**: Prune
- **Location**: `src/BackgroundImage.h:30-36,51-59`; `src/DirList.h:135`; `src/Places.h:54`; `src/BackgroundImage.cpp:474-480`; `src/ThemeEditor.cpp:1399-1401`.
- **Evidence**: The default `BackgroundImageOwner` answer is always true. `ThemeToolBar`, `DirList` and `SidebarTree` inherit it unchanged. Both whole-tree consumers only test for a veto: a window with no such base has exactly the same outcome. `FilePanel` and `TabButtons`, by contrast, implement real exclusions.
- **Impact**: These three classes and their shared companion build carry an additional polymorphic base without changing live painting or preview policy.
- **Suggested fix**: Keep the veto interface on widgets that implement a policy; drop redundant bases if layout/ABI permits. Keep `ThemeToolBar`'s paint override, not just its former marker role.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/FilePanel.h:551-554`, `src/TabButtons.cpp:622-628`. `BackgroundImage::composite` is **not** an orphan (`src/ThemeEditor.cpp:633`); the sole production `BackgroundImage::preview` size is 64.

### S10-049 - Decimal-comma locales silently lose gradient stop positions and midpoints

- **Severity**: Medium
- **Category**: Broken
- **Location**: `src/BackgroundEffect.h:10-15,25-26`; `src/IconList.cpp:1649-1688,1835-1854,2217-2222,2282-2291`; `src/ThemeEditor.cpp:2127-2147`.
- **Evidence**: The effect writer joins floating-point values with commas but also uses locale-dependent `%f`. The reader first splits on commas and only then parses each number. For the same three-colour gradient, actual serialize/parse returned `effect numeric=C stops=3 positions=3 midpoints=2` and `effect numeric=de_DE.UTF-8 stops=3 positions=0 midpoints=0`.
- **Impact**: Colours survive, but the file-list renderer substitutes evenly spaced stops and loses the custom midpoints. A saved/shared gradient can change shape without a parse error.
- **Suggested fix**: Use a locale-independent persisted number format and parser, including angles. Test the actual effect round trip, not just individual float conversions, in dot and comma locales.
- **Effort**: S
- **Confidence**: High
- **Verification**: Unverified
- **Related**: S10-024 is a separate clipboard/display grammar: the picker rejects the text, whereas the effect reader accepts it with missing values.

### S10-050 - Gradient rasterisation searches for the stop from the start for every pixel

- **Severity**: Low
- **Category**: Speed
- **Location**: `src/IconList.cpp:1627-1643,2248-2256,2278-2291`; `src/ThemeEditor.cpp:2688-2694`.
- **Evidence**: Inside the height-by-width loop each pixel starts at stop zero and scans until it reaches its interval. Even for a vertical gradient, all pixels in one row repeat the identical search, interpolation and midpoint calculation. The editor's Add button limits authored gradients to 16 stops; the specification reader does not impose that UI cap.
- **Impact**: Rebuilding the effect can take work proportional to pixels times stops rather than pixels, especially on resize. It is not necessarily rebuilt on every paint.
- **Suggested fix**: For axis-aligned gradients compute each row/column sample once. For other orientations use a sorted interval lookup or an appropriate ramp while preserving midpoint and alpha behaviour.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: `src/IconList.cpp:2411-2424` caches the rendered layers.

### S10-051 - Built-in pattern thumbnails construct a file-list widget just to obtain pixels

- **Severity**: Low
- **Category**: Simplify
- **Location**: `src/BackgroundEffect.h:41-42`; `src/IconList.cpp:1184-1225,2394-2408`; `src/ThemeEditor.cpp:2317-2342`.
- **Evidence**: Each `preview` attaches and hides a temporary `IconList`, sets the spec, builds the full effect, then duplicates its pixel buffer into an icon. Opening the top-level pattern gallery does this in a loop for the eight built-ins.
- **Impact**: A small graphic preview depends on file-list construction, parent-child lifecycle and a redundant pixel copy, even though no list contents are needed.
- **Suggested fix**: Separate effect rasterisation into a function writing pixels for a size/spec/source palette. Use it for both live lists and previews to keep their output identical.
- **Effort**: M
- **Confidence**: High
- **Verification**: Unverified
- **Related**: There is a second small duplication here: `parseEffectColor`/the effect writer (`IconList.cpp:1591-1609,1827-1833`) repeat the hex conversion in `Theme.cpp:385-406`. The tile FIFO validation finding is already S7-012; the independent file replacement risk is S10-042.
