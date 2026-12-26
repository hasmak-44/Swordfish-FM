# Independent Architectural Review: Swordfish FM Rendering & Flicker

**Target Reviewer**: Claude 3 Opus / Senior C++ & X11/FOX Toolkit Architect  
**Subject**: Swordfish FM (fork of Xfe / X11 file manager using FOX Toolkit 1.6)  
**Branch**: `render-engine-overhaul` (stable baseline preserved on `portable-layout`)  
**Date**: 26 December 2026  

---

## 1. Executive Problem Statement

Swordfish FM exhibits visual instability, screen flicker, tearing, and strobing across several distinct interaction states:
1. **Flicker at Complete Rest (Idle)**: When sitting idle with no user input, mouse movement, or file operations, random file rows and toolbar buttons (specifically the upper-right Custom Actions wrench button) flicker/pulse periodically every ~1.0–1.5 seconds.
2. **Flicker During File Copy Operations**: During active file copy/transfer, file rows in both active and inactive panes strobe rapidly as transfer progress updates.
3. **Tearing and Strobing During Window Resizing & Splitter Dragging**: Moving the vertical splitter or resizing the outer window produces tearing across dual panes and custom background textures/wallpapers.
4. **Previous Failed Buffer Attempt**: Rendering `IconList::onPaint` into a client-side `FXImage` failed (fonts and icons failed to draw, the desktop window behind Swordfish punched through as transparent voids, and background textures were mis-tiled).

**Key Insight from Project Direction**:
> *"Swordfish's core features (dual panes, tabs, bookmarks, device mounting, custom actions, archive integration, transfer engine) work well and comprise ~90% of the codebase. But 99% of the user's visual attention is on the file list viewport (`IconList`). Modernizing the list viewport rendering will elevate the entire application."*

---

## 2. Concrete Evidence & Code Traces

### A. Idle / Rest Flicker (Every 1.0–1.5 Seconds)
- **Video Evidence**: `simplescreenrecorder-2026-12-26_20.33.28.mkv` (at rest).
- **Frame-by-Frame Diff Analysis**: In frames at $t = 16.5\text{s}$ and $t = 25\text{s}$, 32 pixels in the file list rows and 30 pixels in the upper-right toolbar change luminance concurrently.
- **Code Locations**:
  1. `src/CustomActionsUI.cpp:1581` & `:1756`:
     ```cpp
     owner->getApp()->addTimeout(this, ID_REFRESH, 1500); // 1.5s periodic timer
     ```
     `CustomActionsUI::handle` catches `ID_REFRESH` and calls `refreshStorage(true)`. If `.swordfish-known-actions` fingerprint check marks `changed`, it calls `rebuild()`, which executes:
     ```cpp
     owner->recalc(); // Invalidation queued every 1.5s while idle!
     ```
  2. `src/FileList.cpp:1252` & `:5980`:
     ```cpp
     getApp()->addTimeout(this, ID_REFRESH_TIMER, REFRESH_INTERVAL); // 1000 ms (1s timer)
     ```
     On every tick (`onCmdRefreshTimer`), `scan(false)` stats the directory. Every `REFRESH_FREQUENCY` (30 ticks) or on timestamp change, it calls `listItems(force)` $\rightarrow$ `recalc()`. In FOX, clearing or replacing items issues row-level repaint requests directly to X11.

### B. Transfer / Copy Operation Flicker
- **Video Evidence**: `simplescreenrecorder-copy.mkv`.
- **Frame-by-Frame Diff Analysis**: Rows in the left pane (e.g. `The Ancient World...`) flash and clear while copying to the right pane.
- **Code Locations**:
  1. `src/File.cpp:642`:
     ```cpp
     void File::processProgressEvents()
     {
         if (!cancelButton) return;
         FXWindow* modal = independent ? static_cast<FXWindow*>(this) : cancelButton;
         getApp()->runModalWhileEvents(modal);
         if (independent) getApp()->repaint(); // Forces global repaint on every chunk!
     }
     ```
  2. `src/File.cpp:652` (`notifyChange`) triggers `TransferManager::changed()`, which fires a 200 ms periodic timer calling `FileList::scan(true)` on **both** file lists, forcing repeated full list rescans and row redraws during active transfers.

### C. Resize & Splitter Dragging (Tearing vs. Strobing)
- **Video Evidence**: `simplescreenrecorder-2026-12-26_18.12.00.mkv` and `simplescreenrecorder-2026-12-26_19.11.40.mkv`.
- **Discovery in `IconList::create()`**:
  - In FOX 1.6 on X11, windows default to X server background clearing before expose events run.
  - Adding `XSetWindowBackgroundPixmap((Display*)getApp()->getDisplay(), xid, None);` in `IconList::create()` successfully **eliminated the white/dark background strobe**, confirming that X11 server blanking was the primary cause of flashing on resize.
- **The Invalidation Dilemma in `IconList::layout()`**:
  - `IconList::layout()` originally called `update()` unconditionally on every 1-pixel mouse drag, causing 70+ full-window repaints during a single splitter drag.
  - Suppressing `update()` eliminated resize flicker, but broke directory and tab switching because `FileList::setDirectory` repopulates rows and relies on `layout()`'s `update()` to paint new folder contents.

### D. The Theming Coordinate System
- `src/BackgroundImage.cpp` (`windowBackground`):
  Wallpapers and window-spanning overlays compute coordinates relative to the root `XFileExplorer` window (`x += window->getX()`).
- `src/IconList.cpp` (`getEffectLayer` / `fillBackground`):
  Procedural gradient/texture backgrounds (`list_background_effect`) construct full-viewport textures matching `effectWidth` and `effectHeight`.
- Any offscreen buffer must preserve or properly transform these absolute coordinate assumptions.

---

## 3. Key Source Files for Review

| File | Purpose | Critical Sections |
| :--- | :--- | :--- |
| `src/IconList.h` & `src/IconList.cpp` | Core 6,000-line viewport widget | `create()`, `layout()`, `onPaint()`, `fillBackground()`, `getEffectLayer()` |
| `src/FileList.h` & `src/FileList.cpp` | Derived file list widget | `setDirectory()`, `scan()`, `listItems()`, `onCmdRefreshTimer()` |
| `src/File.cpp` | File operation worker & progress | `processProgressEvents()`, `notifyChange()` |
| `src/CustomActionsUI.cpp` | Custom Actions toolbar & menu | `handle()` (ID_REFRESH timer), `refreshStorage()`, `rebuild()` |
| `src/BackgroundImage.cpp` | Window-spanning wallpaper & overlay | `windowBackground()`, `BackgroundOverlay::render()` |

---

## 4. Questions for the Architectural Review

Please provide an independent, in-depth architectural evaluation addressing the following questions:

### Question 1: Decoupling Background Polling from Visual Repaints
How should the idle timers (`CustomActionsUI` 1.5s timer, `FileList` 1.0s stat timer, `TransferManager` 200ms progress timer) be redesigned so that background checks never trigger unsolicited redraws of unchanged rows or toolbars when the user is at rest or copying files?

### Question 2: Tear-Free and Flicker-Free Rendering in FOX 1.6 / X11
Given that `XSetWindowBackgroundPixmap(dpy, xid, None)` successfully suppressed the X11 server blanking strobe:
- What is the correct, permanent way to eliminate the remaining tearing during resize and splitter dragging?
- How should double-buffering be implemented in FOX 1.6 without breaking the absolute-coordinate math of `BackgroundImage` and `BackgroundEffect`? (e.g. X11 server-side `Pixmap` with `XCopyArea` vs. client-side buffers vs. Xdbe).

### Question 3: Refactoring `IconList` vs. In-Tree Viewport Modernization
Given that 90% of Swordfish is stable and the defects are concentrated in `IconList`:
- **Option A (Refactor in-place)**: Keep the 6,000-line legacy `IconList.cpp` and implement native X11 double buffering and event throttling within it.
- **Option B (In-Tree Viewport Replacement)**: Implement a clean, modern, virtualized viewport widget (e.g. `ModernIconList`) inheriting from `FXScrollArea` that cleanly replaces `IconList`, baking double-buffering and damage-delta painting into line 1 while preserving the exact API contract expected by `FileList`.

What are the specific technical risks, performance ceilings, and long-term maintainability tradeoffs between Option A and Option B? What concrete implementation steps do you recommend?
