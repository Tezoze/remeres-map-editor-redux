# Quest window: missions first, marked fields, findings of one quest

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 25 December 2026, approved by the owner with option A, built natively on `feature/quest-missions-first`.

**Goal:** a quest is shown mission by mission, a mistake is marked at its field, and the findings can be limited to the quest that is selected.

**Architecture:** what is decided (the mission of a step, the field of a mistake, the findings of a quest) goes into `source/quest/`, without wxWidgets, and is tested there. The windows only show it.

**Tech stack:** C++23, wxWidgets, NanoVG, Catch2 v3. No new dependency.

**Spec:** the mock-up "Quest view: missions first" and points 1 and 3 of the list the owner accepted on 25 December 2026, repeated in the audit below.

## Global constraints

- `source/quest/` stays free of wxWidgets and of `g_item_definitions`.
- Quests without a quest log in a quest file look exactly as today.
- No step disappears: every box of today is in the new picture once, for each lane it has today.
- What stops saving, the words of the messages and the text of a saved file stay the same.
- Colours only from `Theme`. No allocation per frame in the drawing code that is not there today.
- No server content in this repository. The server folders are only read. The window is tried only on a copy of `data/` with a `config.lua` that holds only the version, on Xvfb.
- Branch `feature/quest-missions-first`, cut from `fix/quest-item-only-asked-for`. Nothing is committed or pushed without the owner's word.
- Portable C++, `git clang-format` on changed lines only.

## Review focus

1. A step in a folded group is selected again after "Read again" or after saving: the group opens. (Task 2, by hand)
2. While playing, a step becomes possible inside a folded group: its title says so. (Task 2)
3. Two answers on one line of the file, the second with the mistake: the right field of the right answer is marked. (Task 3)
4. A click on a message about the part that is already open: the field is still scrolled to and gets the cursor. (Task 4, by hand)
5. "Only this quest" is on and another quest, a script log or nothing is selected: the list follows, or shows everything with the box grey. (Task 5)

## 1. Code audit and causes

1. **One row holds all missions.** `BookBuilder::addRows` makes a row per quest number, and `rowOf` puts a step into the row of the number it asks for. `NameOfNumber` names the row after the mission with most texts. The main story of Blood Brothers has one number, `state`, so all ten missions stand in one row called "Mission 05: Into the Castle".
2. **Splitting that row would not be enough.** Tried with a throwaway program on the five quests of 8.60. In The Ice Islands nearly every step asks for `state`, which no mission uses, and *sets* the number of its mission beside it. By rows, 4 of its 12 missions would have got a step. So the mission must come from all numbers a step sets and needs.
3. **Loose steps come first.** `FlowBuilder` orders rows by their first move, so four doors stand above Mission 01.
4. **Mistakes know their part, not their field.** `DraftMessage::at` is a `QuestNode`. `ReadError` has a line, but `WriteQuestFile` puts a short answer on one line, so the line does not tell the field. `ReadError::unfilled` names the field only when it is empty.
5. **Findings.** `FindingLine::quest` already holds a number of the quest. Nothing filters by it. Lines of "Cannot be read" have none.

## 2. Architecture

**Option A, targeted (recommended).** The three points as below.

**Option B, deep.** So too, and every mission can be folded and stays so after a restart, titles can be reached with the keys, and the tree of the edit window marks the parts with a mistake in red. About half as much work again, mostly in the canvas. Nothing of A is thrown away when B comes later.

### The mission of a step

For each number the step **sets**, look at the missions of the quest log with this number; the best match wins:

1. a mission with a text for this value that is not its first one: the step goes on in it or ends it;
2. a mission with a text for this value: the step begins it;
3. the mission with the nearest text above the value;
4. the mission with the nearest text below it.

If it sets no number of a mission, the same with the values it **needs** (exactly, or at least): there 1 is "not its last text", because a mission that is over is not the one the player is in. A step that sets nothing and needs no such number goes to the mission of the last step before it in the file that has one. Every other step has no mission. Equal matches: the first in the log.

Result on the real files, by the throwaway program: The Inquisition 7 of 7 missions filled, In Service of Yalahar 10 of 10, Blood Brothers 10 of 10, The Ice Islands 12 of 12. In The Shattered Isles "Access to Goroma", "Laguna Island" and "Nargor" are not shown as missions: the steps that set them fit another mission better. "Access to Meriana" is.

**This differs from the mock-up in one way:** the cookies need `state = 4`, so they stand in Mission 02, and the places to mark stand in Mission 04. The groups "Side steps" and "Single steps" of the mock-up have little left, so they are one group, "Other steps".

### What the user sees

| Now | Then |
|---|---|
| Four doors, then one row "Mission 05: Into the Castle" | "Mission 01" to "Mission 10", each with its steps |
| A heading for each door and page | "Other steps (14)", folded |
| "also possible" at the end of a row | "Also possible (12)", folded |
| A list of mistakes; a click shows the part | Also a red frame around the field, and the click puts the cursor there |
| All findings of the server | A box "Only this quest" above the list |

### Rulings

1. **Missions stand in the order in which a player gets to them**, as rows do today. The log of The Shattered Isles is sorted by the alphabet, so its order would be wrong. Missions whose steps no walk reaches come after them, in the order of the log.
2. **The lanes "or", "needs first", "see script", "done by a script", "search stopped" and "not reached" stay**, each in its mission or in "Other steps".
3. **"Also possible" takes the steps that are possible beside the walks**, except those that set the number of a mission: they stay there, with today's label. The name says no more than is known; the mock-up said "at any time", but the castle gate needs `state` 14.
4. **Both groups start folded**, and stay as the user leaves them until the window is closed. A title counts its steps, and says "1 not reached" or, while playing, "2 possible", so that nothing important is hidden. "Not reached" counts only the lane of that name: where the search stopped, nothing is known.
5. **`Quest::rows` stays as it is.** It also serves joining, splitting and naming rows by hand. Only the picture is grouped anew. A mission is no row, so a right click on it has no menu; for quest files all its entries are grey already.
6. **Only what stops saving gets a frame.** A note is no mistake. A mistake about the numbers of the quest shows its page, as today.
7. **The check writes the draft with one field on each line**, so the line of a mistake tells its field. The saved file keeps its layout. `quest_file_set` reports the line of a whole step or answer; there the report names the field.
8. **"Only this quest" hides "Cannot be read"**, because nobody knows which quest such a file belongs to. It is off at the start.

### Files

| File | Change |
|---|---|
| `source/quest/quest_missions.{h,cpp}` (new) | `MissionsOfSteps` |
| `source/quest/quest_flow.{h,cpp}` | `FlowRow` by mission or group; folding in the layout; `TitleAt` |
| `source/ui/quests/quest_flow_canvas.{h,cpp}` | Draws and folds titles |
| `source/ui/quests/quest_window.{h,cpp}` | Row menu only for rows; tells the findings which quest is selected |
| `source/quest/lua_reader.h`, `source/quest/quest_file_set.cpp` | `ReadError::field` |
| `source/quest/quest_file_writer.{h,cpp}` | The layout for the check, `FieldAt` |
| `source/quest/quest_draft_checks.{h,cpp}` | `DraftMessage::field` |
| `source/ui/quests/quest_field_editors.{h,cpp}`, `quest_edit_dialog.{h,cpp}` | The frame, and the way to the field |
| `source/quest/quest_checks.{h,cpp}` | `FindingsOf` |
| `source/ui/quests/quest_findings_dialog.{h,cpp}` | "Only this quest" |
| `CMakeLists.txt`, `source/CMakeLists.txt` | The new files, one new test |

## 3. Unit tests

All decisions are tested with Catch2; each task names its tests and begins with a failing one. By hand, on Xvfb: Task 6.

## 4. Target and compatibility

No change to maps, OTBM or quest files; the undo of the map has no part in it. Only standard C++ and wxWidgets calls in use already, so Windows needs nothing special.

## Tasks (option A)

### Task 1: The mission of a step

**Files:** create `source/quest/quest_missions.{h,cpp}`, `tests/test_quest_missions.cpp`; modify both CMake files.

**Interfaces, produces:**

```cpp
/// For each step of the quest that belongs to a mission, its index into QuestLog::missions. Empty without a quest log.
[[nodiscard]] std::map<uint32_t, uint32_t> MissionsOfSteps(const QuestBook& book, const Quest& quest);
```

- [ ] **Step 1: Write the tests**, with one number `a` and missions M1 `[1] [2]`, M2 `[2] [3]`, M3 `[5]`: `value_belongs_to_the_mission_it_ends` (sets 2: M1; sets 3: M2); `need_belongs_to_the_mission_that_goes_on` (needs 2 and sets nothing of a mission: M2; needs 5: M3); `value_without_a_text` (sets 4: M3; sets 9: M3); `number_beside_the_state_counts` (needs and sets `s`, which no mission has, and sets `a` = 1: M1); `step_without_numbers_follows` (after a step of M1: M1; so too with a step without a mission between them; as the first step: none); `step_with_a_number_of_its_own_has_none`; `upper_end_alone_says_nothing` (needs `a` up to 2, as the first step: none); `no_log_no_missions`.
- [ ] **Step 2: Run, see them fail. Step 3: Write the code. Step 4: Run, see them pass.**

### Task 2: The picture by missions

**Files:** modify `source/quest/quest_flow.{h,cpp}`, `source/ui/quests/quest_flow_canvas.{h,cpp}`, `source/ui/quests/quest_window.cpp`; tests `test_quest_flow.cpp`, `test_quest_real.cpp`.

**Interfaces, consumes:** `MissionsOfSteps`. **Produces:**

```cpp
struct FlowRow {
	/// Index into Quest::rows. Nothing for a mission and for a group of loose steps.
	std::optional<uint32_t> row;
	std::string name;
	std::vector<FlowLane> lanes;
	/// A group of loose steps, which the user can fold.
	bool folds = false;
	/// Only its title is shown.
	bool folded = false;
};
/// The name; for a group also how many steps it has, and which of them need a look.
[[nodiscard]] std::string TitleOf(const FlowRow& row);
/// The index of the row whose title is at this height.
[[nodiscard]] std::optional<size_t> TitleAt(const FlowPicture& picture, float y, const FlowSizes& sizes);
```

`LayOutFlow` keeps its signature: a folded row gets a top and a title, and no boxes.

- [ ] **Step 1: Write the tests.** `missions_come_first`: a door that is reached first stands in "Other steps", behind both missions. `missions_stand_in_the_order_of_the_walk`, with a log in the other order. `unreached_mission_is_last`. `loose_steps_share_a_group`, folded, one lane without an order. `possible_beside_the_walk_has_a_group`; one that sets the number of a mission stays in it with "also possible". `every_box_is_shown_once`: the steps in all rows are those of the quest. `quest_without_a_log_is_as_before`. `folded_row_has_only_a_title`: no boxes, and the next row begins right under it. `title_tells_what_is_inside`: "Other steps (3)", "Other steps (3, 1 not reached)", "Also possible (4, 2 possible)". `title_is_found_by_its_height`. In `test_quest_real`, `quests_are_shown_by_missions`: every quest of a file with a log shows each of its steps, and its first row is a mission.
- [ ] **Step 2: Run, see them fail.**
- [ ] **Step 3: Write the code.** `FlowBuilder` sorts steps by a section: a mission, "Other steps", "Also possible", or a row of the quest when there is no log. In "Other steps" the steps of all walks that need nothing first make one lane without an order, so it has no "or"; those that need something first or that no walk reaches keep their own lanes. The canvas keeps which groups are open, by name, and sets `folded` in `ShowFlow` and `UpdateFlow`. It draws titles by `row_tops` instead of by the first box, with an arrow for a group. The canvas makes the titles only in `ShowFlow` and `UpdateFlow` and keeps them, not in every frame. A click on the title of a group folds or opens it. `selected_` counts boxes of the picture, so it is found again by row, lane and box; when its box is hidden now, nothing is selected and `on_select` is told so. Apart from that such a click leaves the selection alone. `SelectStep` opens the group of its step. `on_row_menu` is called only for a row.
- [ ] **Step 4: Run, see them pass.** `NameOfNumber` stays: it names `Quest::rows`, and the search in the list of quests finds them by these names.

### Task 3: The field of a mistake

**Files:** modify `source/quest/lua_reader.h`, `source/quest/quest_file_set.cpp`, `source/quest/quest_file_writer.{h,cpp}`, `source/quest/quest_draft_checks.{h,cpp}`; tests `test_quest_file_writer.cpp`, `test_quest_draft_checks.cpp`.

**Interfaces, produces:**

```cpp
/// In ReadError. The field that is wrong, by its name in the format, when `line` is that of the whole part.
std::string field = {};

enum class QuestLayout : uint8_t { File, OneFieldPerLine };
/// In WrittenQuest: the line where each field of a part begins.
std::vector<std::pair<uint32_t, std::string>> fields;
[[nodiscard]] WrittenQuest WriteQuestFile(const QuestFile& quest, QuestLayout layout = QuestLayout::File);
/// The name of the field that a line belongs to. Empty when it is in none.
[[nodiscard]] std::string FieldAt(const WrittenQuest& written, uint32_t line);

/// In DraftMessage. Only for what stops saving, and only when it is one field of the form.
std::optional<FieldId> field;
```

- [ ] **Step 1: Write the tests.** `test_quest_file_writer.cpp`, `fields_have_their_lines`: for `everything()` in the second layout, every field name is found at its line, also inside a list of texts and in the second of two short answers; reading that text gives the same quest; the first layout is byte for byte as before. `test_quest_draft_checks.cpp`, `mistakes_know_their_field`: `words` not there gives `Words`; an empty item row in `gives` gives `Gives`, in `takes` `Takes`, in a drop `Drops`; the place gives `At`, the thing `Thing`, a tool that is wrong `Tool`; `otherwise` with and without a place gives `OtherwiseSays` and `OtherwiseTeleport`; an unknown NPC `Npc`; an `after` that nobody asks `After`; a word nobody can type `Words`; an item worn twice `Wears`; one kept and taken `Takes`; `asks` with `ends` `Asks`; a walk step whose own `teleport` or `otherwise` leads onto another gives `Teleport` or `OtherwiseTeleport`, and one that an earlier step leads onto gives `At`; two mistakes in two answers each point to their own answer. A note and a mistake in the numbers have none.
- [ ] **Step 2: Run, see them fail.**
- [ ] **Step 3: Write the code.** `CheckDraft` writes in the second layout. The field is `error.field`, else `error.unfilled` when that is a field of the form, else `FieldAt`. One table leads from the names of the format to `FieldId`; `on` and `item` are `Thing`. `report` in `MistakeFinder` takes the field: `npc`, `words`, `after`, `says`, `sets`, `once`, `asks`, `takes`, `wears`, and `at` for two steps at one place. `checkTeleports` tells who leads onto whom: `teleport` or `otherwise.teleport` when it is this step, `at` when it is the other one.
- [ ] **Step 4: Run all quest tests, see them pass.** No text changes. `unfilled_fields_lead_to_their_part` compares whole messages, so it gets the fields. An empty row in "Gives" and one in "Takes" are two messages now, because they are two places to repair; both halves of one place are still one.

### Task 4: The frame

**Files:** modify `source/ui/quests/quest_field_editors.{h,cpp}`, `source/ui/quests/quest_edit_dialog.{h,cpp}`.

**Interfaces, consumes:** `DraftMessage::field`. **Produces:** `void QuestFieldEditor::SetWrong(bool wrong);`

- [ ] **Step 1:** The editor keeps a border of 2 DIP free around its rows at all times, so nothing moves, and paints it in `Theme::Role::Error` when it is wrong.
- [ ] **Step 2:** The dialog marks the fields of the part that is shown after every check and whenever the form is made. While somebody types, the frame follows with the check, as the list does today.
- [ ] **Step 3:** A click on a message, and "Save" with a mistake, select the part, scroll to the field and put the cursor into its first text; a field without a text is only scrolled to. This happens after the event of the click, or the list would take the focus back; for "Save" after its message is closed.
- [ ] **Step 4:** Build. No logic that could be tested without the window; tried in Task 6.

### Task 5: Findings of one quest

**Files:** modify `source/quest/quest_checks.{h,cpp}`, `source/ui/quests/quest_findings_dialog.{h,cpp}`, `source/ui/quests/quest_window.{h,cpp}`; test `test_quest_checks.cpp`.

**Interfaces, produces:**

```cpp
/// The lines that belong to one of these numbers. Groups without lines are left out.
[[nodiscard]] std::vector<FindingGroup> FindingsOf(std::span<const FindingGroup> groups, std::span<const uint32_t> numbers);

/// In QuestFindingsDialog. The numbers of the quest that is selected; empty for none.
void ShowQuest(std::vector<uint32_t> numbers);
```

- [ ] **Step 1: Write the test** `findings_of_one_quest`: a line with the second number of the quest is kept, one of another quest and one without a quest are not, an empty group is gone, the order stays.
- [ ] **Step 2: Run, see it fail. Step 3: Write the code.** The box stands beside the search and works together with it. Without a quest it is grey and everything is shown. The groups that are shown are a member of their own, because rows of the list are indexes into them. `ShowQuest` fills the list again only when the box is on and the numbers are others: else "Show quest" would clear the line that was just used. The window calls `ShowQuest` when a quest is selected, when the dialog is made and when a new book is listed.
- [ ] **Step 4: Run, see it pass.**

### Task 6: Try it and finish

- [ ] **Step 1:** On Xvfb with a copy. Look at all five quests, one without a file and "Single chests". Fold and open both groups, change the quest and come back. Play Blood Brothers until a step in a folded group is possible. Select a step in such a group and "Read again". Select one, fold its group, and use the arrow keys and Enter; so too with a selected step below the group. Make one mistake of each kind of field, click its message, repair it. Turn "Only this quest" on and change the quest, choose a script log, search.
- [ ] **Step 2:** The check of a draft still takes less than 0.1 s, and scrolling through The Shattered Isles shows no delay.
- [ ] **Step 3:** `docs/editor/quest-files.md` (missions, the rule), `quest-files-writing.md` (the second layout, fields), `2026-12-24-quest-next-handover.md`. Search for orphans, `git clang-format`, all tests, also those with real data, then a fresh read-only reviewer on the whole diff.
