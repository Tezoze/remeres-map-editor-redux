# Quest window: the marked tile, places of script steps, where a step leads

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 26 December 2026, approved by the owner with option A, built natively on `feature/quest-go-to-place`.

**Goal:** after "Go to map" the tile that is meant has a frame, steps done by the script of an NPC can be gone to as well, and a step that moves the player can be followed to where it leads.

**Architecture:** what is decided (the places of a step, where it leads, where the frame stands on the screen) is free of wxWidgets and tested. The window, the map view and the drawer only show it.

**Tech stack:** C++23, wxWidgets, NanoVG, Catch2 v3. No new dependency.

**Spec:** gaps 1 to 3 of the list the owner accepted on 26 December 2026, repeated in the audit below. Gap 4, from the map to the quest, gets a plan of its own.

## Global constraints

- `source/quest/` stays free of wxWidgets and of `g_item_definitions`.
- The mark is no change to the map: nothing to undo, nothing to save, no tile is touched.
- Colours only from `Theme`. The mark builds no buffer or list per frame, and a map without a mark draws exactly as today.
- Which steps a quest has, their order, the walks and playing stay the same.
- No server content in this repository. The server folders are only read. The window is tried only on a copy of `data/` with a `config.lua` that holds only the version, on Xvfb.
- Branch `feature/quest-go-to-place`, cut from `feature/quest-missions-first`. Nothing is committed or pushed without the owner's word.
- Portable C++, `git clang-format` on changed lines only.

## Review focus

1. The map is zoomed far out, so a tile is one or two pixels: the frame can still be found. (Task 1)
2. The user changes the floor after the jump: the frame is not drawn on the wrong floor. (Task 1)
3. The quest window or the map tab is closed while a mark is there: no frame stays, no crash. (Task 2, by hand)
4. The NPC of a script is not on the open map: the button is grey and the panel says why. (Task 3)
5. A step leads to two places, one when it fits and one when it does not: both can be reached, and it is clear which is which. (Task 4)

## 1. Code audit and causes

1. **"Go to map" exists.** `QuestStepPanel::Jump`, a double click and Enter go to `Step::places`, one after the other. They end in `QuestWindow::jumpTo`, as do the findings and the edit window.
2. **The tile cannot be seen.** `jumpTo` only calls `MapWindow::SetScreenCenterPosition`. No drawer marks one tile. `MapCanvas::DrawOverlays` also returns early when no other overlay is there.
3. **Script steps never get a place.** `StepOfScript` leaves `Step::places` empty, although a step names its script, `book.npcs` knows which NPC comes from that file and `book.places.npcs` where the NPC stands. `quest_words.cpp` leaves out the sentence about a missing place for steps from a `FileRef`; talk steps of a quest file have it already.
4. **Where a step leads is only text.** `QuestDoes::teleport` and `QuestOtherwise::teleport` become "brings the player to ..." in `quest_file_words.cpp`. `Step` does not have them.

**Measured** with a throwaway test, with the quest files of 8.60 and a copy of the owner's converted 8.60 map:

| Quest | Script steps | of an NPC, all on the map | other scripts | Talk steps, all have a place | Steps that lead somewhere |
|---|---|---|---|---|---|
| Blood Brothers | 30 | 0 | 30 | 42 | 11, and 1 "else" |
| The Ice Islands | 34 | 27 | 7 | 0 | 0 |
| The Inquisition | 24 | 19 | 5 | 0 | 0 |
| In Service of Yalahar | 47 | 43 | 4 | 0 | 0 |
| The Shattered Isles | 6 | 4 | 2 | 54 | 18, and 4 "else" |
| **Together** | **141** | **93** | **48** | **96** | **29, and 5 "else"** |

"Steps that lead somewhere" counts each answer with a teleport.

**On `world/forgotten.otbm` the result is another one:** its spawn file has none of these NPCs, so none of the 93 script steps gets a place there, and only 4 of the 96 talk steps have one today. That is the map, not the editor.

**For the 48 others nothing can be read.** They name a library such as `scripts/lib/blood_brothers.lua`. No arm the editor reads in any script sets exactly what one of these steps sets. The libraries hold many positions, but nothing says which belongs to which step. A guess would send the user to a wrong tile.

## 2. Architecture

**Option A, targeted (recommended).** The mark, places for the 93 steps of NPC scripts, a plain sentence for the 48 others, and the button for the destination. Only this repository changes.

**Option B, deep.** So too, and a `script` step of a quest file may say `at = { x, y, z }`. The edit window gets the field, the server must accept it, and somebody has to fill in up to 48 places from the notes of each quest. This changes the format of quest files and needs work in the private server repository, tested there first: a server that does not know the field may refuse the file. Nothing of A is thrown away when B comes later.

### What the user sees

| Now | Then |
|---|---|
| The map moves, and the user looks for the tile | A frame around the tile |
| "Report to Hjaern": grey button | Goes to Hjaern |
| "Take the blood crystal": grey button, no reason | Grey, and "the quest file does not say where" |
| "brings the player to 32100, 31200, 7" as text | Also a button "Go to where it leads" |

### Rulings

1. **The mark stays until** the next jump from the quest windows, a click on the map that selects, draws or opens the menu, or the end of the quest window. Moving the view, zooming and other floors keep it, so the user can look around. With the setting that switches the mouse buttons, the menu is on the middle button and the right one moves the view; the rule is the same.
2. **The mark is drawn only on its own floor**, also when lower floors shine through. A frame there would look like it belongs to the floor above.
3. **The frame is never smaller than `FromDIP(16)`**, around the middle of the tile. It is in `Accent` with a line of `TextOnAccent` around it, so it can be seen on bright and dark ground.
4. **Every jump of the quest windows marks**: steps, destinations, findings and the places in the edit window. They share `jumpTo`. Other jumps of the editor stay as they are.
5. **The mark belongs to the map view, not to the quest window.** `MapCanvas` keeps one optional position. Later uses, such as search results, can use it, but none is built now.
6. **A script step is at an NPC only when its script is the file of the NPC**, by the same path the server uses. One file with two NPCs gives the places of both. The shared `npc/lib/quest_yalahar.lua` belongs to seven guards and to no NPC file, so it is one of the 48.
7. **The words are "the quest file does not say where"**, not "the script does not say where" as offered before: the script often does, only not in a way the editor can read.
8. **The destination has its own button**, shown only for steps that lead somewhere. With an "else" it goes through both, as "Go to map" does, and says which comes next: "Go to where it leads" and "Go to where it leads (else)".
9. **Only quest files give a destination.** Teleports in scripts and in the old rules of NPCs are not read as places today; that stays.
10. **A double click and Enter stay as they are**: they go to the place of the step.
11. **Findings about the 93 steps get a place too**, because a finding takes the first place of its step. A double click on such a finding then goes to the map instead of the quest, as it does for talk steps today.

### Files

| File | Change |
|---|---|
| `source/rendering/core/place_mark.h` (new) | `PlaceMarkFrame`: where the frame stands on the screen |
| `source/rendering/drawers/overlays/place_mark_drawer.{h,cpp}` (new) | Draws it |
| `source/rendering/ui/map_display.{h,cpp}` | Keeps the mark, draws it, drops it after a click |
| `source/ui/map_window.{h,cpp}` | `ShowPlace`, `ClearPlaceMark` |
| `source/quest/quest_graph.cpp` | Places of script steps |
| `source/quest/quest_file_steps.{h,cpp}` | `NpcsOfScript`, `DestinationsOf` |
| `source/quest/quest_words.cpp` | The sentence for a step without a place |
| `source/ui/quests/quest_step_panel.{h,cpp}`, `quest_window.cpp` | The second button; `jumpTo` marks |
| `CMakeLists.txt`, `source/CMakeLists.txt` | The new files, one new test |

## 3. Unit tests

All decisions are tested with Catch2; each task names its tests and begins with a failing one. The frame on the map and the button are checked by hand, on Xvfb: Task 5.

## 4. Target and compatibility

No change to maps, OTBM or quest files, and none to the undo of the map. NanoVG and wxWidgets calls are those already in use, so Windows needs nothing special. Screenshots are taken before the overlays are drawn, so the mark is not in them.

## Tasks (option A)

### Task 1: Where the frame stands

**Files:** create `source/rendering/core/place_mark.h`, `tests/test_place_mark.cpp`; modify both CMake files (test as `test_lasso_geometry`, without other sources).

**Interfaces, consumes:** `MainMapViewMath::MapTileToScreenDIP`, `MainMapViewport`. **Produces:**

```cpp
namespace rme::rendering {
	struct PlaceMarkRect {
		float x = 0;
		float y = 0;
		float size = 0;
	};
	/// In DIP. Nothing on another floor and outside the view.
	[[nodiscard]] std::optional<PlaceMarkRect> PlaceMarkFrame(const Position& place, const MainMapViewport& viewport, float smallest);
}
```

The view is `pixel_width / scale_factor` wide, and so on for the height. A frame that is partly in the view counts as in it; one that only touches the edge does not. Without `smallest` the frame is the tile; a smaller tile gets a frame of `smallest` around its middle.

- [x] **Step 1: Write the tests**, with `smallest` 16, a view of 800 x 600 pixels, scroll 3200, 3200, zoom 1, scale 1, floor 7 and tile 101, 102 unless said otherwise. Numbers are x, y, size:
  - `frame_is_the_tile`: 32, 64, 32.
  - `upper_floors_are_shifted`: tile 105, 106 on floor 5, view on floor 5: 96, 128, 32.
  - `zoomed_out_it_keeps_its_size`: zoom 16: -5, -3, 16. The tile is 2 wide with its middle at 3, 5.
  - `high_dpi_is_in_dip`: scale 2: 16, 32, 16.
  - `other_floor_has_none`: tile on floor 7, view on floor 6.
  - `outside_the_view_has_none`: tiles 99, 102 (it touches the left edge) and 101, 99 and 125, 102 (it touches the right edge) and 101, 119.
  - `partly_in_the_view_counts`: scroll 3210, 3200 and tile 100, 102: -10, 64, 32.
- [x] **Step 2: Run `ctest --test-dir build-arch -R test_place_mark`, see it fail. Step 3: Write the function. Step 4: Run, see it pass.**

### Task 2: The mark on the map

**Files:** create `source/rendering/drawers/overlays/place_mark_drawer.{h,cpp}`; modify `source/rendering/ui/map_display.{h,cpp}`, `source/ui/map_window.{h,cpp}`, `source/ui/quests/quest_window.cpp`, `source/CMakeLists.txt`.

**Interfaces, consumes:** `PlaceMarkFrame`. **Produces:**

```cpp
class PlaceMarkDrawer {
public:
	void draw(NVGcontext* vg, const rme::rendering::PlaceMarkRect& frame, float line_width) const;
};
/// MapCanvas. Nothing takes the mark away.
void MarkPlace(std::optional<Position> place);
/// MapWindow. Goes to the place and marks it.
void ShowPlace(const Position& place);
void ClearPlaceMark();
```

- [x] **Step 1: `MapCanvas`.** Private `std::optional<Position> marked_place_`. `MarkPlace` does nothing when nothing changes, else it calls `RequestLocalRefresh()`. `OnMouseActionClick` and `OnMousePropertiesClick` call `MarkPlace(std::nullopt)` right after `SetFocus()`, before the lasso can return early; `Reset` clears it too.
- [x] **Step 2: `DrawOverlays`.** Build the `MainMapViewport` once, for the lasso outline and the mark. The early return must let a visible mark through. The mark comes last; not while `options.ingame`. Line width `FromDIP(2)`, `smallest` `FromDIP(16)`.
- [x] **Step 3: `PlaceMarkDrawer`.** Two rectangles without a fill: `TextOnAccent` with twice the line width, then `Accent`.
- [x] **Step 4: `MapWindow` and `QuestWindow`.** `ShowPlace` calls `MarkPlace` and then `SetScreenCenterPosition`, which draws at once. `QuestWindow::jumpTo` calls `ShowPlace`. `ForgetQuestDialog` calls `ClearPlaceMark`; it runs only while the map window is alive, unlike `DetachQuestDialog`, which the destructor calls too.
- [x] **Step 5: Build, run all tests.** Expected: all pass.

### Task 3: Places of script steps

**Files:** modify `source/quest/quest_file_steps.{h,cpp}`, `source/quest/quest_graph.cpp`, `source/quest/quest_words.cpp`; tests `test_quest_graph.cpp`, `test_quest_words.cpp`, `test_quest_real.cpp`.

**Interfaces, produces:**

```cpp
/// The names of the NPCs that this script makes, each once. Empty for any other script.
[[nodiscard]] std::vector<std::string> NpcsOfScript(const NpcSet& npcs, const ScriptStep& script);
```

It compares `ScriptPath(script)` with `ServerFile::relative` of `NpcScript::file`. In `BookBuilder` the homes of the NPCs, now local to `addAnswers`, become a member that `addAnswers` and `addFileSteps` share. A step's own test sample names the file as the helper does: `Server::npc("Kevin", ...)` makes `npc/scripts/Kevin.lua`, and the comparison looks at the case, as the server on Linux does.

In `addState` of `quest_words.cpp`, for a step without a place: a script step of no NPC says "the quest file does not say where"; a script step of an NPC and every other step that belongs on the map say "not on this map"; "the script names no place" stays for the rest. The comment above that condition becomes false and goes.

- [x] **Step 1: Write the tests.** Graph: `script_step_is_where_its_npc_stands` (script "npc/scripts/Kevin.lua", Kevin at two places: both, in the order of the map); `script_path_is_read_as_the_server_does` ("npc/scripts/../scripts/Kevin.lua": the same); `script_of_no_npc_has_no_place` ("scripts/rake.lua"); `npcs_of_one_script_count_once` (a file with two NPCs, and one that makes the same name twice); `place_changes_no_quest` (a quest file with a script step, and a chest from a script table that is part of a quest, not a single chest, with a free door of that quest, so that `maybe_doors` is not empty in either case, with Kevin beside the door and without Kevin on the map: the same quests, rows, `door` and `maybe_doors`). Words: `script_step_says_why_it_has_no_place` (Kevin on no map: "not on this map"; "scripts/rake.lua": "the quest file does not say where"; Kevin on the map: neither).
- [x] **Step 2: Run, see them fail. Step 3: Write the code. Step 4: Run, see them pass.**
- [x] **Step 5: Real files.** `script_steps_of_npcs_are_found` in `test_quest_real.cpp`: for version 860, every script step has exactly as many places as its NPCs have on the map. And `NpcsOfScript` is not empty for any script below `npc/scripts/`, because on `forgotten.otbm` all these counts are 0. Count the 93 once more by hand with a copy of the 8.60 map, by a throwaway change.

### Task 4: Where a step leads

**Files:** modify `source/quest/quest_file_steps.{h,cpp}`, `source/ui/quests/quest_step_panel.{h,cpp}`, `source/ui/quests/quest_window.cpp`; tests `test_quest_graph.cpp`.

**Interfaces, produces:**

```cpp
struct StepDestination {
	Position at;
	/// For a player for whom no step at the place fits.
	bool otherwise = false;
	bool operator==(const StepDestination&) const = default;
};
/// Where the step of a quest file brings the player: at most one of each kind, that of the step first.
[[nodiscard]] std::vector<StepDestination> DestinationsOf(const QuestBook& book, uint32_t step);

/// QuestStepPanel
void ShowStep(const rme::quest::StepText& text, size_t place_count, std::vector<rme::quest::StepDestination> destinations, bool has_door_choice);
std::function<void(const Position& to)> on_follow;
```

- [x] **Step 1: Write the tests**: `answer_leads_somewhere` (of two answers of one talk only the one with `teleport`); `place_leads_somewhere_or_else` (both: two, the step first); `only_else_leads_somewhere`; `step_without_teleport_leads_nowhere`; `script_step_leads_nowhere`; `step_of_no_quest_file_leads_nowhere`.
- [x] **Step 2: Run, see them fail. Step 3: Write `DestinationsOf`**, with the way to the answer or place that `DescribeFileStep` takes. **Step 4: Run, see them pass.**
- [x] **Step 5: The button**, below "Go to map", with `ICON_ANGLES_RIGHT`. Hidden without a destination, also in `ShowNothing`. It goes to the next destination and then shows the label of the one after it, as in ruling 8. `QuestWindow` passes `jumpTo` as `on_follow`. It works while playing too.

### Task 5: Try it, documents, review

- [x] **Step 1: By hand on Xvfb `:78`** with a fresh copy of `data/`, and a copy of the 8.60 map with its spawn and house files in the `world` folder of that copy. Look at: a jump to a chest, an NPC, a finding and a place in the edit window; the frame zoomed in, zoomed far out, on another floor and back; left click, right click, scrolling, closing the quest window, closing the tab with a mark; "Report to Hjaern" in The Ice Islands; a step of a library; a step with a destination, one with an "else", and both while playing; a finding about "Report to Hjaern" if there is one; two maps, and two views of one map. Then `forgotten.otbm`: "not on this map".
- [x] **Step 2: Documents.** `docs/ui/quest-window.md` (the mark, the second button), `docs/editor/quest-files.md` (places of script steps, `DestinationsOf`), new `docs/rendering/place-mark.md` in the four parts of AGENTS.md, and a paragraph in the handover.
- [x] **Step 3: Checks.** `ninja -C build-arch`, `ctest --test-dir build-arch --output-on-failure`, the real tests with both variables, `git diff --check`, `git clang-format` on changed lines.
- [x] **Step 4: Review** by a fresh reviewer that only reads, with this plan and the diff, until APPROVED. Then the report to the owner, with what was not checked.
