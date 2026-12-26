# `gives_outfit` and `adds` Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The editor reads, checks, shows, plays, edits and writes the two new fields of quest files, before the first file uses them.

**Architecture:** Both fields live in `QuestDoes`. A counted number is an entry of `Step::sets` without a value, as with NPCs that count today, and `Step::adds` keeps the amount. The outfits of the server come from a small reader of their own beside `worn_items`, and travel with the items in one struct. A walk does not repeat a step when nothing in the quest could tell the result from a state it had before.

**Tech Stack:** C++23, Catch2 v3, wxWidgets 3.4, pugixml.

**Spec:** `docs/860/QUEST_FIELDS_EDITOR_TASK.md` in `/home/jessec/TFS-RUST-private` (called "the task" here), with `QUEST_FIELDS_OUTFIT_AND_COUNTING.md` beside it. Both are private: do not copy them into this repository.

**Status:** Built with option A on `feature/quest-outfit-and-counting`, all tasks done. Two things differ from the text below: `"looks" needs one or two outfits` has the line of `looks`, as in the server, and a warning leads to its field with a click but gets no red frame, as it does not stop saving.

## Global Constraints

- Branch `feature/quest-outfit-and-counting`. Commit only when the owner says so, never push without asking.
- `/home/jessec/TFS-RUST-private` is read only. The window is tried on a copy. No server content in this repository.
- The texts of section 2 of the task are used word for word. Amounts: 1 to 2147483647. Outfit numbers: 1 to 65535. Addons: 1 or 2, from version 7.80 on.
- Order when writing: `takes`, `takes_money`, `gives`, `gives_money`, `gives_experience`, `gives_outfit`, `drops`, `says`, `effect`, `sets`, `adds`, then `asks`, `ends`, `teleport`.
- Neither field in a `script` step.
- The five quest files of 8.60 come back byte by byte.

## Review Focus

1. A quest that counts must never be called broken when it is not: "28 is never true", "nothing sets it".
2. A number that only `adds` touches must follow renaming, renumbering and deleting.
3. A file with an outfit that is wrong or unknown can still be opened and mended; the form keeps the wrong number until somebody chooses another.
4. A list of outfits that cannot be read stops nobody from saving, and one finding says so.
5. An endless counter must not freeze the window, fill the picture with hundreds of repeats, or hide the steps after it.

## 1. Code Audit & Root Cause

- `quest_file.cpp` refuses a field it does not know, so the editor has to come first.
- NPC scripts that count are understood already: `computesReadably` (`quest_values.cpp`) lets the number have every value, and `RunAnswer` adds and stops at 2147483647. An answer with `adds` becomes the same action.
- **Places cannot count.** `QuestValues::add` calls every other value it does not know "unread", and `MoveFinder::moveOf` reads the value of each entry of `sets` without asking whether there is one: with `adds` that would be undefined behaviour.
- **An endless counter fills the walk.** Measured with a throwaway test and a Lua NPC that counts:

| Quest | Result today |
|---|---|
| Seven ingredients in any order, then the reward | 1 ms, 8 moves, all reached |
| The same, reward out of reach | 2 ms |
| A number that nothing stops | 500 moves, the limit of a walk |
| Count to 100, then a step | 0.4 ms, reached |
| Count to 1000, then a step | not reached, and "complete": the limit is hit without a word |

  So the many orders are no problem: a walk takes one order and never tries the others. The endless counter and the silent limit are.
- "Play" never searches ahead. It shows what is possible now, so it always ends. It is slower only when somebody makes thousands of moves.
- `ReadQuestFiles`, the book, the loader and the edit window each pass on `ServerItems` alone. The outfits are needed at the same four places.
- `MissionFinder` only looks at fixed values, so a step that only counts gets no mission at all: it has a number in `sets`, and none that fits.
- The real lists (14 and 48 outfits) have no number twice and none switched off. Only Norseman/Norsewoman and Nobleman/Noblewoman lack a partner of the same name.

## 2. Proposed Architecture

### Option A (Targeted Refactor): the task as it stands — recommended

The fields go through the places that `gives_experience` and `sets` go through. Refactors that it needs: one struct for what a quest file is compared with, and an end for counting in walks.

- In the form "Gives outfit" has two lists of outfits by name and a list for the addon. Choosing the first fills in its partner when that has the same name.

### Option B (Deep Subsystem Rewrite): with pictures of the outfits

As A, and a window to choose outfits by picture, with colours and addons, built from the parts of the outfit chooser for creatures.

- For: nobody needs to know names.
- Against: a new window with its own drawing, and the pictures depend on the client that is loaded. The task calls it "nice to have". It can follow A at any time.

### What the user sees (option A)

| Where | What |
|---|---|
| Edit window, "Does" | "Counts up", below "Sets": number "by" amount. "Gives outfit": list, list, "outfit only / first addon / second addon" |
| Step on the right | "adds 1 to 59001", "gives the outfit Norseman / Norsewoman", "gives the first addon of Norseman / Norsewoman" |
| Box while walking and playing | `59001: 0 → 1`, as for NPCs that count today |
| Findings | the texts of the task; "outfits were not checked: …" under "Cannot be read" |

### Rulings

- **The words "adds 1 to 59001" instead of `state: +1`.** The panel speaks of all numbers that way ("sets 59001 to 3").
- **A mistake or warning about a field marks it.** Notes have no field today, so `QuestFileNote` gets one, as `ReadError` has.
- **The two outfits are chosen one by one**, each from the whole list with sex and number: "Norseman, male (251)". So a wrong pair can be seen and mended, and the order in the file stays.
- **The end of counting** holds for all walks, also those of Lua NPCs. Two states are alike when they differ only in numbers above every value they are compared with, or in items beyond all that the quest can use. A step that was done is not done again when that leads to a state (and an open talk) like one the walk had. Steps that were never done are not touched by this. A number that is used in any other way than "compared with a fixed value" or "itself plus a fixed amount above 0" is always compared exactly.
- **A walk that hits the limit of 500 moves** says "the search stopped". That changes only the text: the search for other ways goes on as today.
- **Missions.** A counted number belongs to a mission through the value it reaches: from what the step needs of it (its least value, else its greatest) plus the amount. For an answer with `after` the needs of the question count too (`needs_before`). Without such a need it is the only mission with that number; with several, the step has no mission.
- The list of outfits follows `VersionChain`, as the item changes do.
- `always fits` of the server: the editor has no such check, so there is nothing to do.

### Files

| File | Change |
|---|---|
| new `source/quest/server_outfits.{h,cpp}` | reads `outfits.xml`; texts about outfits; names for steps and form |
| new `source/quest/server_lists.{h,cpp}` | `struct ServerLists { ServerItems items; ServerOutfits outfits; }` and `ReadListsOf` |
| `quest_file.{h,cpp}`, `quest_file_writer.cpp` | the fields |
| `quest_file_set.{h,cpp}`, `quest_checks.cpp` | mistakes, warnings and their field, the unread list |
| `quest_draft_checks.{h,cpp}`, `quest_edits.cpp` | red frames; numbers in `adds` |
| `quest_talk.cpp`, `quest_file_steps.cpp`, `quest_graph.{h,cpp}`, `quest_values.cpp`, `quest_moves.{h,cpp}`, `quest_walk.{h,cpp}` | walking and playing |
| `quest_missions.cpp`, `quest_words.cpp`, `quest_file_words.cpp` | showing |
| `quest_form.{h,cpp}`, `ui/quests/quest_field_editors.{h,cpp}`, `ui/quests/quest_edit_dialog.cpp` | editing |
| `quest_loader.{h,cpp}` | reads the lists |
| `CMakeLists.txt`, `source/CMakeLists.txt` | the new files; pugixml for the quest tests |
| `docs/editor/quest-files.md`, `quest-files-writing.md` | both fields |

## 3. Unit Testing Strategy

Everything but the controls is decided in `source/quest/` and tested there without wx. The reports of all quests of 7.72 and 8.60 are compared before and after: they may only differ where a Lua NPC counts without end (also in how the ways are split into walks) and where a walk hits the limit. By hand on Xvfb, on a copy: making a quest with both fields, saving, reading again, playing.

## 4. Target & Compatibility Impact

Plain C++ and pugixml, which every platform has already. No map format. Quest files without the new fields are read and written as before. A file with them cannot be opened by an older editor. No render path.

## Tasks (option A)

Every task ends with `ctest --test-dir build-arch --output-on-failure`, all green. No commit before the owner says so.

### Task 1: Read and write

**Files:** Modify `quest_file.{h,cpp}`, `quest_file_writer.cpp`, `tests/support/quest_file_sample.h`. Test: `test_quest_file.cpp`, `test_quest_file_writer.cpp`.

**Interfaces:**
- `struct QuestOutfit { uint32_t line = 0; std::vector<uint32_t> looks; std::optional<int64_t> addon; bool operator==(…) const = default; };`
- `line` is that of `gives_outfit = {`; all texts from the comparison with the list have it. `WithoutLines` sets it to 0.
- `QuestDoes`: `std::optional<QuestOutfit> gives_outfit; std::vector<QuestNumberValue> adds;`
- `readNumberValues(const LuaValue*, std::string_view name, int64_t least)` replaces `readSets`.

- [ ] **Step 1: Failing tests**
  - `reads_every_field` of the sample: an answer with `gives_outfit = { looks = { 251, 252 }, addon = 1 }` and `adds = { a = 1 }`, a chest with `gives_outfit = { looks = { 289 } }`; the same for `use`, `door` and `walk`.
  - `outfit_and_adds_mistakes`: `"looks" is missing`; `looks = {}` and three looks: `"looks" needs one or two outfits`; `looks = { 0 }` and `{ 65536 }`: `"looks" must be 1 to 65535, not …`; `addon = 3`: `"addon" must be 1 to 2, not 3`; `adds = { a = 0 }`: `"a" must be 1 to 2147483647, not 0`; `adds = { z = 1 }`: the text that `sets` gives for an unknown name; both fields in a `script` step: `there is no field …`.
  - Writer: the order of the fields above, and reading what was written gives the same quest, in both layouts.
- [ ] **Step 2: Run** `ninja -C build-arch test_quest_file test_quest_file_writer`. Expected: does not compile.
- [ ] **Step 3: Implement.** An empty `looks` is `unfilled`, so that the edit window says "Missing: the outfit". **Step 4: all green**, also the real files byte by byte (`[real]`).

### Task 2: The outfits of the server

**Files:** Create `server_outfits.{h,cpp}`, `server_lists.{h,cpp}`, `tests/test_server_outfits.cpp`. Modify `quest_file_set.{h,cpp}`, `quest_graph.h`, `quest_loader.{h,cpp}`, `quest_draft_checks.{h,cpp}`, `quest_checks.cpp`, `quest_edit_dialog.cpp`, CMake, tests that pass items.

**Interfaces:**
- `struct OutfitKind { std::string name; bool male = false; bool enabled = true; };`
- `struct ServerOutfits { std::map<uint32_t, OutfitKind> outfits; std::string error; bool has_addons = true; bool isKnown() const; };`
- `ServerOutfits ReadOutfitList(std::string_view xml);` and `ServerOutfits ReadOutfitsOf(const std::filesystem::path& root, uint32_t version, const ReadFile& read);`
- `std::vector<std::string> OutfitMistakes(const QuestOutfit&, const ServerOutfits&);` and `std::optional<std::string> OutfitWarning(const QuestOutfit&, const ServerOutfits&);`
- `std::optional<uint32_t> PartnerOf(uint32_t look, const ServerOutfits&);` — enabled, other sex, same name.
- `std::string OutfitText(const QuestOutfit&, const ServerOutfits&);` — `gives the outfit Norseman / Norsewoman`; one name when both are the same; with an addon `gives the first addon of …` or `gives the second addon of …`. An outfit that is not in the list is its number: `gives the outfit 999`, `gives the first addon of 999`.
- `ReadQuestFiles(files, read, npcs, const ServerLists& lists, stop)`; `QuestBook::lists`, `DraftSource::lists` instead of `items`.

- [ ] **Step 1: Failing tests**
  - Reading: the two lines of the task; `enabled="no"`, and without `enabled` it is on; broken XML, no outfit in it, a wrong number: an error that begins with `outfits.xml: `; the file of `versions/860` counts instead of the one of the data folder, and for 772 that of the data folder.
  - Each outfit text of the task with its line, and beside it what is right: 999; 251 switched off; 251 twice (only `is given twice`, not also "the same sex"); 251 with 268; 289 alone when 288 is switched off (no warning); an addon in 7.72 and in 8.00; 289 alone; 251 alone (no warning, as no name is the same); 289 with 288.
  - An unknown list: no outfit text at all but "given twice" and "this version has no addons".
  - `unread_outfit_list_is_one_finding`: `outfits were not checked: outfits.xml: …`, under "Cannot be read", only when a quest gives an outfit.
  - The message marks `FieldId::GivesOutfit` in the edit window (with Task 7; here `ReadError::field` is `gives_outfit`).
- [ ] **Step 2: Run them, FAIL. Step 3: Implement. Step 4: all green.**

### Task 3: Rules for `adds`

**Files:** Modify `quest_file_set.cpp`, `quest_edits.cpp`. Test: `test_quest_file_set.cpp`, `test_quest_edits.cpp`.

- [ ] **Step 1: Failing tests**
  - Each mistake and both warnings carry their field (`adds`, `gives_outfit`) and the line that the task names.
  - Mistakes: a number from `uses`; in `sets` and `adds`; in `once` and `adds`.
  - `nothing stops this from counting`: an answer and a `use` step without needs. It is gone with: `needs = { a = { max = 5 } }` for the counted number; a number that is asked for as 0 and set to 1; `takes`; `takes_money`; a chest. It stays with `needs = { a = { min = 1 } }`, and with a `max` for another number.
  - For an answer with `after`: gone when the one answer that asks needs `cactus = 0`; stays when a second answer asks the same without it.
  - `players can repeat this step`: `gives_outfit` alone is no reason; `gives_money` with `adds = { a = 1 }` and `needs = { a = { max = 5 } }` ends.
  - The log: no note for a value that `adds` may reach.
  - Edits: a number that stands only in `adds` is renamed, renumbered, and is not deleted while a step uses it.
- [ ] **Step 2: FAIL. Step 3: Implement** (one function `endsItself(asks, does, askers)` for both warnings where they agree). **Step 4: all green.**

### Task 4: Walk and play

**Files:** Modify `quest_talk.cpp`, `quest_file_steps.cpp`, `quest_graph.{h,cpp}`, `quest_values.cpp`, `quest_moves.cpp`. Test: `test_quest_talk.cpp`, `test_quest_graph.cpp`, `test_quest_values.cpp`, `test_quest_walk.cpp`, `test_quest_play.cpp`, `test_quest_checks.cpp`.

**Interfaces:** `Step::adds` (`std::vector<QuestNumberValue>`): "How much a step of a quest file adds. The numbers stand in `sets` too, without a value." Filled by `StepAtPlace` for places and by `addTalk` (`quest_graph.cpp`) for the answers of quest files.

- [ ] **Step 1: Failing tests**
  - `actionsOf`: the outfit is `ActionKind::Other` with the name `addOutfit`, after the experience and before the texts; `adds` is `SetQuestValue` with the number plus the amount, after `sets`.
  - An answer with only an outfit, and one with only `adds`, is a step.
  - `QuestValues`: a `use` step that adds: `canHold` is `Yes` for 28, and the number is set.
  - Walking: two ingredients in both orders of the file: `state` is 2, the reward is reached. Seven: 8 moves, everything reached, complete. A `use` step that adds: 0 → 1 → 2 and the step that needs 2 is reached. From 2147483647 it stays there.
  - Playing: the same `use` step three times gives 3, "Undo" gives 2.
  - No finding for a number that only `adds` changes.
- [ ] **Step 2: FAIL. Step 3: Implement.** `moveOf` first does what has a value, then `one.adds`, and stops at 2147483647. **Step 4: all green.**

### Task 5: An end for counting

**Files:** Modify `quest_moves.{h,cpp}`, `quest_walk.{h,cpp}`. Test: `test_quest_walk.cpp`.

**Interfaces:**
- `PlayState MoveFinder::alike(PlayState state) const;` — "The same for all states that nothing in the quest can tell apart." A number above the greatest fixed value it is compared with (at least 0) becomes that value plus 1. An item is counted up to the sum of all amounts that steps and rules take, plus the highest amount that anything asks for or compares, plus 1. Nothing else changes.
- What compares: every rule of the NPCs in the talks (greetings and rules that are no steps too), the needs, items and doors of the steps, script branches, and the steps before one at the same place (`before_`), also those of other quests.
- Compared exactly, never changed by `alike`: a number or item in any other expression. So `n = n - 1`, `n = n * 2`, `n = n + random`, `m = n` and `n > m` all keep `n` exact.
- `Walk::stopped` — "It has as many moves as a walk can have."

**In `WalkOnce`:** beside `seen` a set of `std::pair<PlayState, std::optional<OpenTalk>>`, with `alike(after)` and the talk that is open after each move. A step in `done` is left out when its pair is in the set. The talk belongs to it, so that asking a question again is not "nothing new". The start is in the set too. A repeat that takes an item of the quest and gives none is never left out: it uses up what the player has, so it ends by itself. Whether it takes is seen from the items before and after, not from `Step::takes`. Leaving out a repeat can lead to another way than today, never past the limit.

**In `WalkSearch`:** a member of its own remembers that any attempt was `stopped`. Only `finish()` reads it, for `QuestWalks::complete`. `complete_` stays as it is, as it would end the search for other ways.

- [ ] **Step 1: Failing tests**
  - `endless_quest_ends` (changed): at most 2 moves instead of 500, and `complete`.
  - `counting_ends_after_the_last_test`: a counter without end and a step that needs 5: reached, the counter is done at most 7 times.
  - `counter_that_is_reset_ends`: `Count` needs `n = 0` and adds 1 to it; `HandIn` needs `n = 1`, sets it to 0 and adds 1 to `total`: both reached, fewer than 10 moves, `complete`.
  - `counting_step_still_collects`: `use` gives one item and adds 1 to a number nobody asks for; the reward takes 10 of the item: reached, fewer than 50 moves.
  - `delivers_one_by_one`: a Lua NPC gives 3 of an item; another answer takes 1 and adds 1 to a number nobody asks for; a third needs less than 1 of the item: reached.
  - `compared_items_are_collected`: a step gives 1 and counts; a rule needs more than 3 of the item: reached.
  - `two_steps_take_the_same_item`: 20 ore at `s = 3`; digging takes 1 ore, gives 1 token and counts; X takes 10 tokens at `s = 3` and sets `s = 2`; Y takes 10 tokens at `s = 2`: Y is reached.
  - `counting_answer_opens_its_question_again`: answer A sets `p = 1`, adds 1 to `n` and asks; a `use` step needs `p = 1` and sets `s = 1`; answer B after the question needs `s = 1`: B is reached.
  - `counting_down_is_exact`: a Lua NPC sets `q` to 10, another answer takes 1 off, a third needs `q = 5`: reached.
  - `place_of_another_quest_counts`: quest A has a `use` step at X that needs `n` at most 9; quest B counts `n` and has a step at X without needs: reached.
  - `counted_number_compared_with_another`: `n > m` in a rule: 500 moves, `complete` is false, and a step that only another way leads to is still found.
  - `count_to_1000`: not reached, and `complete` is false.
  - `repeats_are_moves` stays at 20.
- [ ] **Step 2: FAIL** (those that are reached today may pass: they guard against a wrong end). **Step 3: Implement. Step 4: all green.**
- [ ] **Step 5: Compare the reports** of 7.72 and 8.60 (`writes_the_quest_report`) from before Task 1 and now, on one copy of the data. Expected: the same, but for counters without end (also in how the ways are split into walks) and walks that hit the limit. Explain each other line, and compare the times.

### Task 6: Show it

**Files:** Modify `quest_missions.cpp`, `quest_words.cpp`, `quest_file_words.{h,cpp}`. Test: `test_quest_missions.cpp`, `test_quest_words.cpp`.

- [ ] **Step 1: Failing tests**
  - `adds 1 to 59001`; `gives the outfit Norseman / Norsewoman`; `gives the outfit Citizen`; `gives the first addon of …`, `gives the second addon of …`; `gives the outfit 999`. The panel does not also say "changes 59001".
  - A step that only adds to the number of the only mission belongs to it. With the missions "1 to 3" and "4 to 9" for one number: a step with `needs = { state = { min = 4, max = 8 } }` belongs to the second, also when the need stands only at the question; without a need it has none.
- [ ] **Step 2: FAIL. Step 3: Implement. Step 4: all green.**

### Task 7: Edit it

**Files:** Modify `quest_form.{h,cpp}`, `quest_draft_checks.cpp`, `quest_field_editors.{h,cpp}`, `quest_edit_dialog.cpp`. Test: `test_quest_form.cpp`, `test_quest_draft_checks.cpp`.

**Interfaces:**
- `FieldId::GivesOutfit`, `FieldId::Adds`; `std::optional<QuestOutfit>` in `FieldValue`.
- `FormField::taken` (`std::vector<uint32_t>`): numbers that the field beside it has. `FirstUnused(numbers, rows, taken)`.
- `FieldContext::outfits` (`const ServerOutfits*`).
- `std::vector<uint32_t> OutfitChoices(const ServerOutfits&, std::optional<uint32_t> now);` — by name, then sex; a number that is not in the list stands at the end. `std::string OutfitLabel(uint32_t, const ServerOutfits&);` — `Norseman, male (251)`, or `999, not in the list`.
- `QuestOutfit WithLook(QuestOutfit, size_t at, std::optional<uint32_t> look, const ServerOutfits&);` — the first one brings its partner when the second is empty; taking the second away leaves the first.

- [ ] **Step 1: Failing tests** for each of these, `WithField` for both fields in an answer and a place, no field for a script step, the red frame of each mistake (`DraftMessage::field`), "Missing: the outfit" for an empty `looks`, and that "Sets" and "Counts up" begin a new row with a number that is in neither.
- [ ] **Step 2: FAIL. Step 3: Implement.** The controls only call these functions. A row of "Counts up" reads "by" and begins with 1. Without an outfit there is only "+ Add an outfit". **Step 4: all green.**
- [ ] **Step 5: By hand on Xvfb** with a copy of the 8.60 data: make the quest of section 1 of the task, save, compare the file with the task, read again, play both orders; an outfit without partner; a wrong pair; an outfit that is not in the list; undo; an endless counter; the list of outfits made unreadable.

### Task 8: Documents, review, report

- [ ] `quest-files.md`: both fields, the end of counting (a counter that nothing asks for is shown once or twice, even when the log has texts for more), the limit of 500 moves, and that a step that takes the same item many times after the collecting has ended may be shown as not reached. `quest-files-writing.md`: an outfit is a `FieldValue`; what is compared with the server. Both at most 50 lines: shorten what is there.
- [ ] `build-arch/test_quest_real "[real]"` with `RME_TFS_DATA` and `RME_TFS_CLIENT_772`, on a fixed copy, as the other thread is changing the data. The same for `test_npc_dialogue_real` and `test_quest_scripts_real` compared with before: one list there is known to be out of date.
- [ ] `git clang-format` on the changed lines, search for names without callers, fresh reviewer.
- [ ] **Compare with the server.** It has both fields in its working copy. A set of small quests, one for each text of the task and its right neighbour, is read by the editor and, in a copy of the server outside of its folder, by the server. The texts and lines must be equal, but for the line of `"looks" needs one or two outfits` (see the report).
- [ ] **Report for the server** (section 7 of the task): the commit, the texts used as they stand, what was hard to show or edit, and that the server gives `"looks" needs one or two outfits` the line of `looks`, not of `gives_outfit` as the task says.
