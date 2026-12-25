# Quest editor: five things that make it easier

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 25 December 2026, approved by the owner with option A, built natively on `feature/quest-editor-easier`.

**Goal:** adding an item takes one step, mistakes speak plainly, a grey "Save" says why, answers with the same words can be told apart, and "Wears" offers only what can be worn.

**Architecture:** what is decided (titles, words of a mistake, the hint at "Save", what can be worn) goes into `source/quest/`, without wxWidgets, and is tested there. The dialogs only show it.

**Tech stack:** C++23, wxWidgets, Catch2 v3. No new dependency.

**Spec:** the five points the owner chose on 25 December 2026, repeated in the audit below.

## Global constraints

- `source/quest/` stays free of wxWidgets and of `g_item_definitions`.
- The findings window and the reader keep the words of the server. Only the edit window says them differently, and only for what is not filled in yet.
- What stops saving stays exactly the same.
- `FindItemDialog` stays as it is for its other callers.
- Colours only from `Theme`.
- No server content in this repository: tests use made-up quests and items. `/home/jessec/TFS-RUST-private` and `/home/jessec/TFS-RUST` are only read. The window is tried only on a copy of `data/` with a `config.lua` that holds only the version, on Xvfb.
- Branch `feature/quest-editor-easier`, cut from `feature/quest-worn-checks`. Nothing is committed or pushed without the owner's word.
- Portable C++, `git clang-format` on changed lines only.

## Review focus

1. "Cancel" in the item picker: nothing is added, nothing can be undone, the file does not count as changed. (Task 1, by hand)
2. An answer gets another condition while the tree is shown: its title and those of its twins change at once. (Task 3)
3. Two different items with the same name: the titles still differ. (Task 3)
4. The item files of the server cannot be read: "Wears" offers every item, not none. (Task 5)
5. "Saved..." is shown, then a mistake is typed and repaired: the hint comes and goes, and "Saved..." does not come back. (Task 4, by hand)

## 1. Code audit and causes

1. **Adding an item.** `QuestFieldEditor::addAdder` puts an empty item into the quest and only then lets the user choose. So the quest has a mistake in between, and undoing takes two steps. This is so in all three lists of items: `QuestItem`, `ItemId`, `QuestDrop`.
2. **Raw messages.** The draft is written as Lua and read again, so an empty row is reported as Lua: `"id" must be 1 to 65535, not 0`. Tried with every kind of new part, and it is not only items. A new "Use a thing" says `"x" must be...`, `"y" must be...`, `"on" must be...`; a new chest `"once" is missing, the number that says who had the chest`. `ReadError` holds only a text and a line, so nobody after the reader can know that a field is merely empty. Comparing texts would be a band-aid.
3. **Grey "Save".** `showButtons` disables it and says nothing. A tooltip is no answer: a disabled control shows none on every platform. The place is there: `status_` beside the button.
4. **Titles.** `titleOf` knows only the words and the question. In the two quests of 8.60 with talks, 150 of 282 answers share their title with another one of the same step.
   **The condition alone is not enough**, as I had suggested: both "mission" answers of "Wear a garlic necklace" need `state = 1`, and only one needs the necklace. So the title must show what differs.
5. **The picker** shows all items. Since `worn_items` the window knows which of them can be worn, for the version of the quest.

Seen on the way:

- `docs/editor/quest-files-writing.md` still says that all that needs the items of the server stays with `--check-data`. That is wrong since the worn items; repaired in Task 6.
- Not part of this: folding empty sections, a filter in the findings, missions before loose doors.

## 2. Architecture

**Option A, targeted (recommended).** The five points.

**Option B, deep.** The five, and a mistake is also marked where it is: a red frame around the field, and a red line in the tree. Every one of the about 40 reports of the reader and those of `quest_file_set` must then name its field, and a table must lead from the names in the file to `FieldId`. About twice the work. Task 2 lays the ground for it, so B can also come later without throwing anything away.

### What the user sees

| Now | Then |
|---|---|
| "+ Add an item", "Choose...", picker | "+ Add an item", picker |
| `Mistake: step "S": "words" is missing` | `Missing: step "S": what the player says` |
| `Mistake: "x" must be 1 to 65535, not 0` and the same for "y" | `Missing: the place on the map` |
| "Save" is grey | "Save" is grey, and beside it "2 things to fix before saving" |
| `mission`, `mission` | `mission [wears garlic necklace]`, `mission [otherwise]` |
| `yes (after "a cookie")` twice | `yes [state = 4, takes box of cookies] (after "a cookie")`, `yes [otherwise] (after "a cookie")` |

### Files

| File | Change |
|---|---|
| `source/quest/lua_reader.h` | `ReadError::unfilled` |
| `source/quest/quest_file.cpp` | Sets it where a field is empty, 0 or not there |
| `source/quest/quest_draft_checks.{h,cpp}` | `DraftMessage::unfilled`, the plain words, `LineOf`, `SaveHint` |
| `source/quest/answer_titles.{h,cpp}` (new) | What tells the answers of a step apart |
| `source/quest/quest_form.{h,cpp}` | `NodeTitle` takes the items and uses it |
| `source/quest/worn_items.{h,cpp}` | `CanBeWorn` |
| `source/ui/quests/quest_field_editors.{h,cpp}` | Picker first; the limit for "Wears" |
| `source/ui/quests/quest_edit_dialog.{h,cpp}` | Shows titles, messages and the hint |
| `source/ui/find_item_window.{h,cpp}` | `KeepOnly` |
| `CMakeLists.txt`, `source/CMakeLists.txt` | The new files, one new test |

### Rulings

1. **Only answers with the same title get an addition.** The others stay short. What all of them ask for is left out, because it tells nothing apart. Conditions are compared by value, not by their text, and each row counts once: `{ A, A }` beside `{ A }` still shows one A.
2. **At most two conditions, then "...".** The tree is narrow. For the same reason the addition stands before "(after ...)".
   When the cut makes two titles equal that would differ without it, those are not cut.
3. **An answer that asks for nothing more than its twins share is "otherwise".** When that is so for all of them, none gets an addition.
4. **The titles only describe; they judge nothing.** They do not say that an answer is never reached because one before it always fits. That would need the rules of the server for words, counts and ranges, and a wrong claim is worse than none. So answers that ask for the same keep equal titles, also when only a "$" behind a word differs.
5. **Two items with one name get their numbers**: "has blood crystal (8453)". The shipped file has such a pair. A key, a fluid and so on stand behind the item, in the words of `DetailsOf`: "has key (key 3001)".
6. **Twins are answers of one step that look the same**: the title as it is today, so "ring$" and "ring" are twins. An answer without words gets no addition.
7. **"Wears" offers what can be worn at all**, also when it does not go with what is there already. Otherwise a second pair of boots would not be found and nobody would say why; now the message says it.
8. **Item names in titles come from the server's files** (`DraftSource::items`), as the version of the quest counts. Without them it says "item 8194".
9. **"Missing" is no weaker than "Mistake".** Both stop saving and count in the hint. A number that is wrong but not 0 stays a mistake with the words of the reader.

## 3. Unit tests

All decisions are tested with Catch2; each task names its tests and begins with a failing one. By hand, on Xvfb: Task 6.

## 4. Target and compatibility

No change to maps, OTBM or quest files: a saved file is the same byte by byte. Only standard C++ and wxWidgets calls that are in use already, so Windows needs nothing special. `FindItemDialog` gets one method that nobody else calls. The undo of the map has no part in it; the undo of the quest gets one step fewer for each added item.

## Tasks (option A)

### Task 1: The picker opens at once

**Files:** modify `source/ui/quests/quest_field_editors.{h,cpp}`.

**Interfaces, produces:** `[[nodiscard]] std::optional<uint32_t> QuestFieldEditor::chooseItem();` empty for "Cancel". `void addItemAdder(std::function<void(uint32_t)> add);` for "+ Add an item".

- [x] **Step 1:** Take the picker out of `addItem` into `chooseItem`, and use it there. The form could be made again while the picker is open (`redrawForm` waits for the next event), so `chooseItem` holds a `wxWeakRef` to the editor and gives nothing when it is gone; its callers then touch no member. Today's "Choose..." has that gap too.
- [x] **Step 2:** `addItemAdder` asks `chooseItem` first. Only with an item it calls `add` and tells `FieldChange::Added`. The three lists of items use it; a drop also gets `newPlace()`, as today. `addAdder` stays for the others.
- [x] **Step 3:** Build. No logic that could be tested without the window; tried in Task 6.

### Task 2: Plain words for what is not filled in

**Files:** modify `source/quest/lua_reader.h`, `source/quest/quest_file.cpp`, `source/quest/quest_draft_checks.{h,cpp}`; tests `test_quest_file.cpp`, `test_quest_draft_checks.cpp`.

**Interfaces, produces:**

```cpp
struct ReadError {
	std::string message;
	uint32_t line = 1;
	/// The field that is empty, 0 or not there, by its name in the format. Never a name that the user gave to a number.
	/// Empty for another mistake.
	std::string unfilled = {};
};
struct DraftMessage {
	std::string text;
	QuestNode at;
	bool stops = false;
	/// `text` names something that is not filled in yet.
	bool unfilled = false;
};
/// "Missing: ...", "Mistake: ..." or "Note: ...".
[[nodiscard]] std::string LineOf(const DraftMessage& message);
```

- [x] **Step 1: Write the tests.** `test_quest_file.cpp`, `unfilled_fields_have_a_name`: `words` not there, `words = {}`, `name = ''`, `id = 0` and `once` not there give the name; a 0 in the place of a step, of a drop, of `teleport` and of `otherwise` gives `at`, `drops`, `teleport` and `otherwise.teleport`; an empty text of `otherwise` gives `otherwise`; `starts = { id = 0 }` gives `starts`, not `id`; `id = 70000`, `npc = 5` and `sets = { a = -1 }` give none; the messages are as before. `test_quest_draft_checks.cpp`, `new_parts_say_what_is_missing`: for each `StepKind` with the name "S", a new log and an empty item row, the texts of the table below, none twice; every message still `stops` and leads to the same part as before. `two_empty_places_are_two_messages`: an empty `teleport` and an empty drop at one step whose own place is set. `empty_row_beside_a_word`: `{ 'a', '' }` is "the text in an empty row". `another_file_keeps_its_words`: a mistake in another file is told as today.
- [x] **Step 2: Run, see them fail.**
- [x] **Step 3: Write the code.** These set `unfilled`: `needed`; the "is empty" reports of `textOf` and `textsOf`; `idOf` for 0; the missing `once`; the empty `texts` and `missions`; `readStarts` for no number and for the value 0. `numberOf` does not, because `readNumbers` and `readStarts` give it names of the user. `placeOf` takes the name of the field its place belongs to, and uses it for a 0 in x or y. For its own file `CheckDraft` turns it into these words, with `step "S": ` in front when the step has a name, and says the same words only once for one part:

| Field | Words |
|---|---|
| `name` | the name of the quest / of the step / of the mission |
| `npc` | the NPC |
| `words` | what the player says; when another word is there: the text in an empty row |
| `at` | the place on the map |
| `teleport` | where the player is brought |
| `otherwise.teleport` | where the others are brought |
| `otherwise` | what the others are told |
| `drops` | where the item falls |
| `on` | the thing that is used |
| `item` | the thing at this place |
| `id` | the item in an empty row |
| `once` | the number of the chest |
| `number` | the number of the mission |
| `texts` | a text for the mission |
| `starts` | the number and the value the log starts with |
| `missions` | a mission for the log |
| `script` | the file of the script |
| `says` | the text in an empty row; for a place, which has only one text: the text |

  A field that is not in the table keeps the words of the reader, and is no "Missing".
- [x] **Step 4: Run all quest tests, see them pass.** `QuestEditDialog::showMessages` and the question in `save` use `LineOf`.

### Task 3: Titles that differ

**Files:** create `source/quest/answer_titles.{h,cpp}`, `tests/test_answer_titles.cpp`; modify `source/quest/quest_form.{h,cpp}`, `source/ui/quests/quest_edit_dialog.cpp`, both CMake files; tests `test_quest_form.cpp`, `test_quest_real.cpp`.

**Interfaces, produces:**

```cpp
/// The whole title of an answer, with what tells it apart from those of its step that look the same.
/// `quest` must be without lines, as a draft is.
[[nodiscard]] std::string AnswerTitle(const QuestFile& quest, uint32_t step, uint32_t answer, const ServerItems& items);
/// In quest_form.h
[[nodiscard]] std::string NodeTitle(const QuestFile& quest, const QuestNode& node, const ServerItems& items);
```

The conditions, in this order: the needs ("state = 1", "state 2 to 4", "state 5 or more"), "level 20", "premium", "has X", "wears X", "takes X", "takes 200 gold"; with a count "takes 30 x wood". Twins and every addition: rulings 1 to 6.

- [x] **Step 1: Write the tests.** `twins_show_what_differs`: necklace and none give "wears garlic necklace" and "otherwise", and the shared `state = 1` is not there. `lonely_answer_has_no_addition`. `equal_answers_stay_equal`: two that ask for the same have no addition; with a third that needs a necklace they are both "otherwise". `otherwise_stands_anywhere`: also for the first or the middle one of three. `long_differences_are_cut`: three conditions give two and "..."; not when two would then be equal. `dollar_makes_no_difference`: "ring$" with a necklace and "ring" without are twins with additions. `no_words_no_addition`. `items_with_one_name`: ends in "(8453)" and "(8225)". `keys_differ_by_number`. `items_that_are_not_known`: "has item 9". In `titles_of_the_tree` the place of the addition: `yes [otherwise] (after "a cookie")`; and with another condition, set by `WithField`, both twins have new titles. In `test_quest_real.cpp`, `shipped_answers_can_be_told_apart`: no step of a shipped quest file has two equal titles.
- [x] **Step 2: Run, see them fail. Step 3: Write the code. Step 4: Run, see them pass**, also on the real data. Tried before with a throwaway program: 282 answers, no equal titles with ruling 5, the longest addition has about 50 characters.

### Task 4: Why "Save" is grey

**Files:** modify `source/quest/quest_draft_checks.{h,cpp}`, `source/ui/quests/quest_edit_dialog.{h,cpp}`; test `test_quest_draft_checks.cpp`.

**Interfaces, produces:** `[[nodiscard]] std::string SaveHint(std::span<const DraftMessage> messages);`

- [x] **Step 1: Write the test** `hint_counts_what_stops`: nothing for no message and for notes only, "1 thing to fix before saving", "2 things to fix before saving" with a note between them.
- [x] **Step 2: Run, see it fail. Step 3: Write the code.** In the dialog `showButtons` sets text and colour of `status_`: the hint in `Theme::Role::Warning`, or else the last note ("Saved...") in `Role::Text`. The five places that empty the label today empty the note instead, and `save` sets the note before `showButtons`.
- [x] **Step 4: Run, see it pass.**

### Task 5: Only what can be worn

**Files:** modify `source/quest/worn_items.{h,cpp}`, `source/ui/find_item_window.{h,cpp}`, `source/ui/quests/quest_field_editors.{h,cpp}`, `source/ui/quests/quest_edit_dialog.cpp`; test `test_worn_items.cpp`.

**Interfaces, produces:** `[[nodiscard]] bool CanBeWorn(uint32_t id, const ServerItems& list);` true for every item when the list is not known. `void FindItemDialog::KeepOnly(const std::function<bool(uint32_t)>& wanted);` to call before `ShowModal`. `std::function<bool(uint32_t)> FieldContext::can_wear;`

- [x] **Step 1: Write the test** `what_can_be_worn`: boots, a sword and arrows yes; a coin and an unknown item no; everything with an unknown list.
- [x] **Step 2: Run, see it fail. Step 3: Write the code.** `WornMistake` stays the only place that knows the rule: `CanBeWorn` asks it. `KeepOnly` takes the other rows out of `catalog_` and calls `refreshResults`, because the views point into `catalog_`. The editor keeps its `FieldId`; `chooseItem` calls `KeepOnly` for `Wears`, with the title "Choose something to wear".
- [x] **Step 4: Run, see it pass.**

### Task 6: Try it and finish

- [x] **Step 1:** On Xvfb with a copy. Add and cancel in "Has", "Wears", "Gives", "Drops" and inside a bag; undo once. Add each kind of step and an answer, and read the messages. Change a condition and watch the titles. Save, make a mistake, repair it. Look for "gold coin" and for boots under "Wears", and for gold coins under "Has". Open the item picker from the menu "Search": as before. Compare a file saved without a change with the one before.
- [x] **Step 2:** The check of a draft still takes less than 0.1 s (`quest_files_can_be_written`), and writing a word in the largest quest shows no delay.
- [x] **Step 3:** `docs/editor/quest-files-writing.md`: the new functions, and the wrong sentence about the items; `2026-12-24-quest-next-handover.md`. Search for orphans, `git clang-format`, all tests, then a fresh read-only reviewer on the whole diff.
