# See the Marked Tile Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** After "Go to map" the user sees the marked tile, although the quest windows are bigger than what is left of the map.

**Architecture:** A jump hides the quest windows and shows a bar above the map with "Back to the quest". This needs no window positions, which a program does not get on Wayland. The arithmetic for the middle of the view becomes one tested function, so the middle stays the same tile when the bar comes and goes.

**Tech Stack:** C++23, wxWidgets 3.4 (GTK3), Catch2 v3.

**Spec:** The request of the owner ("plan the hidden mark fix") and section 1 below. Follows `2026-12-26-quest-go-to-place.md`.

**Status:** The owner chose option A. Built, reviewed, tried by the owner and committed.

## Global Constraints

- Branch `feature/quest-visible-mark`. Commit only when the owner says so, never push without asking.
- No change to maps, OTBM, quest files or `editor/quests.json`. The only thing saved is one setting of the editor.
- Colours only from `Theme`. No text or data of a server in this repository.
- Try the window only on Xvfb or in a KWin session of its own, with a copy of `data/`.

## Review Focus

1. Unsaved changes in the edit window while it is hidden: closing the map must show it again before it asks, also when that map is not the current tab.
2. Another map tab is chosen while the windows are hidden, and then the first one again: the bar is still there, and the quest window does not pop up beside it.
3. Two views of one map: a jump that moves a view nobody sees must not hide the window, because its bar would not be seen either.
4. "From the map" after coming back: it takes the tile that was in the middle before, also zoomed out and with an odd height of the canvas.
5. Map > Quests... while the windows are hidden brings them back; it must not do nothing.

## 1. Code Audit & Root Cause

- `quest_window.cpp:170-172`: the window is 1340 x 780 and in the middle of its parent. `MapWindow::ShowPlace` puts the tile in the middle of the canvas. So on a screen of 1920 x 1080 the window always lies on the tile. The findings (1000 x 600) and the edit window (1060 x 760) are in the middle too, and also call `jumpTo`.
- **Window positions are not known on Wayland.** Measured with a small wx program in an invisible KWin 1920 x 1080: `GetScreenPosition` of a dialog that is shown by itself is `0,0`; after `Move(100,560)` it is `100,560`, whatever the compositor did; after `SetSize` it is `0,0` again. Size, `Hide` and `Show` work, and the size is kept. The owner's desktop is KDE on Wayland. So these do not work there: opening at the side, remembering the place, and aiming at the part of the map that is free.
- **An older mistake in the middle of the view.** `MapWindow::Scroll(…, true)` subtracts `int(size * scale * zoom / 2)`, but `GetScreenCenterPosition` reads the tile at `size / 2`, scaled and zoomed after that. Counted for the 500 canvas sizes 400 to 899: at scale 1 all are right up to zoom 1, and 250 of 500 are one tile off at zoom 2, 3 and 16 (zoom above 1 is zoomed out). At scale 1.25, 124 are off at zoom 1. "From the map" in the edit window writes this tile into the quest file. The bar changes the height of the canvas, so it would make this appear and disappear. It blocks a clean fix and is part of it.
- `Scroll` takes the zoom of the *current* tab (`g_gui.GetCurrentZoom()`), also when it moves another view. Same lines, so it takes the zoom of its own canvas from now on.
- By the way, not part of this plan: the edit window stays visible when another map tab is chosen, and the findings do not come back with their tab.

## 2. Proposed Architecture

### Option A (Targeted Refactor): the windows step aside — recommended

A jump hides the quest window, the findings and the edit window, and shows a bar above the map. "Back to the quest" shows them again as they were. A checkbox in the quest window turns it off, for people with a second screen.

- For: works on Wayland, X11 and Windows alike; the whole map is free; works for all three windows; small.
- Against: one more click to come back. For several steps in a row that is one click each. On Wayland the windows come back where the compositor puts them, usually in the middle, with their size.

### Option B (Deep Subsystem Rewrite): the quest window becomes part of the map tab

`QuestWindow` becomes a panel below the map, with a bar between them to drag. Nothing overlaps, and the next step is one click away.

- For: map and quest are visible together, all the time.
- Against: the window needs 880 x 480 at least; with that, about half of the map is left on a screen of 1080 lines. Closing, Escape, Ctrl+Z, F2, focus and "may I close" are made for a dialog and are done again. The findings and the edit window stay dialogs, so they still hide the tile and need option A as well.

Not proposed: see-through windows (a tile below lists and text is hard to see), and a smaller window (the tile is still below it).

### What the user sees (option A)

| Situation | What happens |
|---|---|
| "Go to map", "Go to where it leads", double click on a box, a finding, the button beside a place in the edit window | The map goes there, the tile is marked, the quest windows are gone, the bar is above the map |
| The bar | "The quest window waits while you look at the map." and the button "Back to the quest" |
| "Back to the quest", or Map > Quests... | The windows that were open are there again. If the jump came from the findings or the edit window, that one is in front. The same step is selected, a game goes on, the mark stays |
| Scroll the map, go back to the edit window, "From the map" | Takes the tile in the middle of what was seen |
| Checkbox "Hide when going to the map" is off | As today: nothing is hidden, no bar |

### Rulings

- The checkbox is on at first. With one screen the window always lies on the tile; who has two turns it off once.
- No guess from positions on X11 and Windows, where they are known. Two behaviours would be hard to explain, and one could not be tested on the owner's desktop.
- `QuestWindow` decides which windows go and come back, because it owns them. `MapWindow` only shows and hides the bar and keeps the middle.
- The bar has no "x". The quest window would be open and nobody would see it.
- Hiding waits for the double-click time of the system. Else the second half of a double click on "Go to map" lands on the map and draws there (found by the reviewer of the code; first planned with `CallAfter`).
- Each view of a map has its own quest window, as today. While the one of view A is aside, view B shows no bar, and Map > Quests... there opens the window of B.
- Near the upper left edge of the map the view cannot scroll further, so the middle can move there by half of the height of the bar.

### Files

| File | Change |
|---|---|
| `source/rendering/core/map_view_math.{h,cpp}` | `MiddleOffset` |
| `tests/test_map_view_middle.cpp`, `CMakeLists.txt` | new test |
| `source/ui/quests/quest_return_bar.{h,cpp}`, `source/CMakeLists.txt` | new: the bar |
| `source/ui/map_window.{h,cpp}` | owns the bar, `ShowQuestReturnBar`, middle from `MiddleOffset` |
| `source/ui/quests/quest_window.{h,cpp}` | steps aside, comes back, checkbox |
| `source/app/settings.{h,cpp}` | `QUESTS_HIDE_FOR_MAP` |
| `docs/rendering/place-mark.md`, `docs/ui/quest-window.md` | the new pattern and its pitfalls |

## 3. Unit Testing Strategy

- Catch2: `MiddleOffset`, together with the existing `MainMapViewMath::ScreenToMap`, for sizes, zooms and scales, and with a canvas that gets lower and higher.
- Not in Catch2: hiding and showing windows is only wx. By hand on Xvfb, the list is in task 2. That the windows hide and come back on Wayland is checked in a KWin session of its own if the editor starts there; else the report says that it was not checked.

## 4. Target & Compatibility Impact

- Windows and Linux: only wx calls that both have. No file format changes. One new setting; older editors ignore it.
- `MiddleOffset` changes every jump that centres the view (Go to position, previous position, search results) by less than one tile: the tile that was asked for is now the one in the middle.
- No work per frame.

## Tasks (option A)

### Task 1: The middle of the view is the tile that was asked for

**Files:** Modify `source/rendering/core/map_view_math.{h,cpp}`, `source/ui/map_window.cpp`, `CMakeLists.txt`. Test: `tests/test_map_view_middle.cpp`.

**Interfaces:**
- Produces: `[[nodiscard]] static int MainMapViewMath::MiddleOffset(int logical_size, double scale_factor, double zoom)` — from the start of the view to its middle, in pixels of the map: `int(int((logical_size / 2) * scale_factor) * zoom)`, with the division in whole numbers. The same order as `GetScreenCenterPosition` with `ScreenToMapPixel`.

- [x] **Step 1: Write the failing tests** (`rme_add_catch2_test(test_map_view_middle tests/test_map_view_middle.cpp source/rendering/core/map_view_math.cpp)`)
  - `middle_offset_values`: `MiddleOffset(500, 1, 0.5) == 125`, `(501, 1, 2) == 500`, `(501, 1.25, 2) == 624`.
  - `middle_is_the_tile_that_was_asked_for`: for sizes 500 and 501, scales 1, 1.25, 1.5, 2 and zooms 0.5, 1, 2, 3, 16: with `view_scroll = 1000 * TILE_SIZE - MiddleOffset(…)` on floor 7, `ScreenToMap(size / 2, size / 2)` gives 1000, 1000.
  - `middle_stays_when_the_height_changes`: the same scales and zooms, start as above with height 864; after `start += MiddleOffset(864, …) - MiddleOffset(827, …)` the middle of a view of 827 is still tile 1000; back to 864 the start is the first one again.
- [x] **Step 2: Run them.** `ninja -C build-arch test_map_view_middle`. Expected: does not compile, `MiddleOffset` is missing. Then write it with the arithmetic of today (`int(int(logical_size * scale_factor) * zoom / 2.0)`) and run `ctest --test-dir build-arch -R test_map_view_middle --output-on-failure`. Expected: FAIL at zoom 2 with size 501.
- [x] **Step 3: Implement** `MiddleOffset` as above. `MapWindow::Scroll` with `center` uses it with `canvas->GetSize()`, `canvas->GetContentScaleFactor()` and `canvas->GetZoom()`.
- [x] **Step 4: Run** `ctest --test-dir build-arch --output-on-failure`. Expected: all pass.

### Task 2: The quest windows step aside

**Files:** Create `source/ui/quests/quest_return_bar.{h,cpp}`. Modify `source/ui/map_window.{h,cpp}`, `source/ui/quests/quest_window.{h,cpp}`, `source/app/settings.{h,cpp}`, `source/CMakeLists.txt`, both docs.

**Interfaces:**
- Consumes: `MainMapViewMath::MiddleOffset` from task 1.
- `class QuestReturnBar : public wxPanel` with `explicit QuestReturnBar(wxWindow* parent)` and `std::function<void()> on_back`. Surface and text from `Theme`, the text shortened at its end when there is no room.
- `void MapWindow::ShowQuestReturnBar(bool show)`: does nothing when it is so already; else shows or hides the bar, calls `Layout()`, and moves the view with `ScrollRelative(0, MiddleOffset(before) - MiddleOffset(after))` and ends with `canvas->RequestLocalRefresh()`, because `ScrollRelative` does not draw. It may hide the bar during the click on its button; `QuestPlayBar` does the same. The bar is made in the constructor, hidden, above the canvas and the scroll bars. `on_back` calls `ShowQuestDialog`.
- `bool QuestWindow::ComeBack()` (public): shows the windows again. False when they were not aside.
- `void QuestWindow::jumpTo(const Position& position, wxWindow* from)`: `ShowPlace`, then starts `aside_timer_` for `stepAside` when `QUESTS_HIDE_FOR_MAP` is on. It reads the setting, because each view of a map has a checkbox of its own. `jumped_from_` keeps `from` as a `wxWeakRef<wxWindow>`, since the edit window can be gone by then. `ComeBack` stops the timer. `from` is this window, `findings_` or the edit window.
- `void QuestWindow::stepAside()` (private): nothing without `editor_`, when it is aside already, or when the parent is not `IsShownOnScreen()`. Else it first fills `std::vector<wxWeakRef<wxWindow>> aside_` with the windows that are shown: the quest window, then the others, and `from` last if it is one of those. Only then it hides them (hiding the quest window also hides the findings), shows the bar and gives the focus to the canvas. `aside_` is empty when nothing is aside.
- `Config::QUESTS_HIDE_FOR_MAP`, `Bool(QUESTS_HIDE_FOR_MAP, true)`, beside `ADVANCED_ITEM_FINDER_WINDOW_HEIGHT`.

- [x] **Step 1:** Setting, and the checkbox "Hide when going to the map" below "Show hidden quests", with the tooltip "The quest windows make room, so that you see the marked tile. A button above the map brings them back." A click saves it.
- [x] **Step 2:** `QuestReturnBar` and `ShowQuestReturnBar`.
- [x] **Step 3:** `stepAside` and `ComeBack`. `ComeBack` takes the list out of `aside_` first and hides the bar. It shows the quest window first, because the others are its children, then the others in the order of the list, and raises the last one. The focus goes to the control that had it before, which is kept beside the list. When the map view is not `IsShownOnScreen()`, it shows only the edit window: the quest window comes with its tab, through `UpdateDialogs`, and the findings stay closed, as they do today after a change of the tab.
- [x] **Step 4:** The ways around it:
  - `QuestWindow::Show(true)` does nothing while aside, because `MapWindow::UpdateDialogs` calls it when the tab is chosen again.
  - `MapWindow::ShowQuestDialog` returns at once when `ComeBack` is true. Raising the quest window after it would put it above the findings.
  - `QuestWindow::MayClose` calls `ComeBack` first when an edit window is open.
  - `QuestWindow::startEditing` calls `ComeBack` first: a quest file can open late, after the book was read again, and may ask for a name before.
- [x] **Step 5: Build and run all tests.** `ninja -C build-arch` and `ctest --test-dir build-arch --output-on-failure`. Expected: no warning in the changed files, all pass.
- [x] **Step 6: By hand on Xvfb, with the copy of the 8.60 data:** a jump from each of the five places in the table; back with the button and with the menu; quest window and findings open, back shows both with the findings in front; while playing; edit window with unsaved changes, jump, close the map: the edit window is there and asks, "Cancel" keeps everything; two maps, the first one aside with unsaved changes and the second one current and without changes, open a map of another client version (this asks all tabs first), "Cancel": only the edit window lies above the second map, and the quest window is there when the first tab is chosen; the same two maps, close the program: the second map closes, then the first one is shown with its quest windows and asks; change the tab and return; two views of one map, jump in the one that is not seen; "From the map" after back at zoom 100 % and zoomed out twice; checkbox off, start the editor again, still off; close the map while aside.
- [x] **Step 7: Docs.** `place-mark.md`: a window that covers the map steps aside, and window positions are not known on Wayland. `quest-window.md`: `aside_`, and what must call `ComeBack`.
- [x] **Step 8:** `git clang-format` on the changed lines, search for names without callers, fresh reviewer, report. No commit before the owner says so.
