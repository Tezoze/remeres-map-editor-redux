# Honest Findings Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** "Mistakes" in the findings of the quest window holds what somebody should repair, all of it and nothing else. Of a quest file whose NPC cannot be read, "Cannot be read" says so once per NPC.

**Architecture:** A note about a quest file says whether something looks wrong or could only not be read; `quest_checks` sorts by that. The reader learns the short forms `NpcTalk.quest` and `NpcTalk.setQuest`, so that it finds the quest values written that way in the NPC's own file. A file that the server refuses becomes a mistake. The button counts mistakes only.

**Tech Stack:** C++23, Catch2 v3, wxWidgets 3.4 (one label).

**Spec:** The request of the owner ("plan the findings fix"), after their screenshot of 10 "mistakes" in The Shattered Isles that are none, and section 1 below.

**Status:** The owner chose option A. It is built, checked and reviewed.

## Global Constraints

- Branch `fix/quest-findings-groups`. Commit only when the owner says so, never push without asking.
- Only reading and wording. No change to maps, quest files, `editor/quests.json` or the server.
- What the server itself refuses stays as it is. Nothing here decides whether a quest can be saved.
- No text or data of a server in this repository; the real data are read only.

## Review Focus

1. A real mistake must never be missing from "Mistakes" and the number on the button: a quest file that is left out, a file with broken Lua, a misspelled NPC, a script that does not exist, a step players can repeat, a question nobody answers, a missing log text.
2. An NPC in two quest files: each quest shows it with "Only this quest".
3. An NPC written in two ways (`kevin`, `Kevin`) in one file is one NPC.
4. A number that such an NPC may set must become "cannot tell", not vanish from the list.
5. No mistakes, but other findings: the button must still be there and open the list.

## 1. Code Audit & Root Cause

Counted with the real 8.60 data and the map `forgotten.otbm`, without walks. The owner's map gives other sums.

- **Every note is a mistake.** `NoteFinder` (`quest_file_set.cpp`) writes all notes alike, and `BookCheck::checkQuestFiles` makes each a `Finding::Kind::QuestFile`, which `groupOf` puts under "Mistakes". 37 of the 131 mistakes only say that the own answers of an NPC cannot be read.
- **One line per step.** `checkTalk` runs for each talk step, so Julius stands there 20 times. The 37 lines are about 12 NPCs.
- "worn items were not checked" (`checkItemList`) is of the same kind: nothing is known to be wrong.
- "the NPC "x" was not found, but not every NPC file can be read" is **not**. The server refuses a quest with an unknown NPC, and with the 8.60 data the editor never says more than this, because of the seven files below. It stays a mistake, but once per NPC.
- **"no quest value in it" is wrong for hand-written NPCs.** `HidesQuestValue` (`lua_code.cpp`) looks for `questValue`, `setQuestValue`, `getStorageValue` and `setStorageValue`. The NPCs of 8.60 write `quest(…)` and `setQuest(…)` from `npc/lib/npc_talk.lua`. Tried with a throwaway change: 21 of the 35 lines "answers are made by a function, no quest value in it" do have one. Four "mistakes" are then "cannot tell": three times number 12403, which Chondur sets, and number 47 of a door.
- **A broken file is not under "Mistakes".** `ReadingGaps` gives the files with a mistake (`FileProblem`), also "This quest is left out.", and `GroupFindings` puts all of them under "Cannot be read". With a button that counts mistakes only they would be missing from the number. The data have none today.
- **Not every `FileProblem` is a mistake.** 7 lines say `no NpcType("name") in this file` (`barry.lua`, `bruce.lua`, `hal.lua`, `oliver.lua`, `peter.lua`, `reed.lua`, `tony.lua`). A library makes these NPCs, for example `YalaharTalk.guard("Barry", …)`; the server loads them. Every other `FileProblem` is one: the file cannot be opened, its Lua is broken, shared answers that return nothing, a quest that is left out.
- **The number on the button** (`QuestWindow::check`) adds up mistakes, "cannot tell" and "cannot be read". It says nothing about how much there is to repair.
- By the way, not part of this plan: on the owner's map most mistakes are chests of the scripts that the map does not have (281 lines about `scripts/actions/map/quests.lua` were seen). These are true, only many.

## 2. Proposed Architecture

### Option A (Targeted Refactor): sort them right — recommended

As described above. Mistakes go from 131 to 90 (37 lines move and become 12, 4 become "cannot tell"). No file of the data is refused today, so none is added.

- For: small, the list can be trusted. Numbers that these NPCs may set also count for `StepsOutOfReach` and for the free numbers of the edit window (`used_numbers`), which is right; to be compared with the 8.60 data in Task 4.
- Against: the own answers of these NPCs are still not shown or played.
- Known limits, they go into `quest-files.md`:
  - A quest value that only a helper of a library writes is not seen (`harlow`, `the_bone_master`, `the_dream_master`, `a_starving_dog`, `miles_the_guard`). So the text becomes "no quest value seen in it", which is true for them too.
  - Only whole numbers written in the NPC's own file become "cannot tell". A name from a library (`Isles.OUTFIT`) does not, so a "nothing sets it" about such a number can still be wrong.

### Option B (Deep Subsystem Rewrite): read the short forms

The reader follows `NpcTalk.rule`, `join`, `greetings`, `chat`, `trip`, `quest`, `setQuest`, `topic`, `has`, `take` and `give`, with the named numbers of the libraries (`Isles.OUTFIT`). The answers of about 35 NPCs are then shown, checked and played.

- For: removes the cause of most of these lines; "Play" knows these answers.
- Against: much bigger. The editor copies the meaning of a server library and must follow each change of it; numbers come from other files (`Isles`, `Quest`, `Inq`), so it needs constants across files. NPCs with loops or own functions stay unreadable, so option A is needed as well.

B can follow A at any time; nothing of A is lost then.

### What the user sees (option A)

| Today | Then |
|---|---|
| Mistakes: "Ray and the mermaid: the own answers of Raymond Striker cannot be read, only those of quest files are shown", 6 times | Cannot be read: "The Shattered Isles: Raymond Striker has more answers in a script that cannot be read, they are not shown", once |
| Mistakes: "Item list: worn items were not checked: …" | The same line under "Cannot be read" |
| Mistakes: "… the NPC "x" was not found, but not every NPC file can be read", for each step | Stays under "Mistakes", once per NPC, with the name of the quest |
| Cannot be read: "answers are made by a function, no quest value in it" for Raymond Striker | "answers are made by a function" |
| Cannot be read: "a condition cannot be read, no quest value in it" | "…, no quest value seen in it" |
| Cannot be read: a quest file with a mistake, "… This quest is left out." | The same line, first under "Mistakes" |
| Button "325 findings..." (all groups but the hints) | "90 mistakes...", "1 mistake...", and "Findings..." when there are none. " so far" as today, also "Findings so far..." |
| Edit window: the same note for each step | One note; a click still goes to the first step with that NPC |

### Rulings

- "Only this quest" keeps these lines, because the finding knows its quest. The general line about the NPC's script (`ReadingGap`) stays: it names the line in the script, this one the quest.
- They stand before the general lines in "Cannot be read". Files with a mistake stand first in "Mistakes": a whole quest or NPC is missing there.
- `no NpcType("name")` stays under "Cannot be read".
- `quest(` and `setQuest(` count in every file, not only where they come from `NpcTalk`. Being wrong there only turns "mistake" into "cannot tell". That is the safe side, and why number 47 moves too.
- A quest that talks with one of the seven NPCs a library makes would get a "not found" that is wrong. No quest file does today. A missed misspelling costs more, so it stays a mistake.
- A note does not get kinds of its own beyond "could not be read": one flag is enough for what the list needs.

### Files

| File | Change |
|---|---|
| `source/quest/quest_file_set.{h,cpp}` | `QuestFileNote::unread`; one note per NPC |
| `source/quest/quest_checks.{h,cpp}` | `Finding::Kind::NotRead`, `FindingsLabel` |
| `source/quest/server_files.h`, `source/quest/npc_dialogue.cpp` | `FileProblem::is_mistake` |
| `source/quest/quest_words.{h,cpp}` | `ReadingGap::is_mistake`, "no quest value seen in it" |
| `source/quest/lua_code.cpp` | the short forms, at all three places |
| `source/ui/quests/quest_window.cpp` | label of the button |
| `tests/test_quest_file_set.cpp`, `tests/test_quest_checks.cpp`, `tests/test_npc_dialogue.cpp`, `tests/test_quest_words.cpp`, `tests/test_quest_draft_checks.cpp` | tests |
| `docs/ui/quest-window.md`, `docs/editor/quest-files.md` | where a new check belongs |

## 3. Unit Testing Strategy

Everything but the label's place in the window is decided in `source/quest/` and tested there without wx. With the real data: the counts of this plan are checked once by hand with a throwaway test. By hand on Xvfb: the list with and without "Only this quest", the button, the notes in the edit window.

## 4. Target & Compatibility Impact

Plain C++ without platform calls. No file format, no setting, no change of what can be saved. No render path.

## Tasks (option A)

### Task 1: What cannot be read is no mistake

**Files:** Modify `source/quest/quest_file_set.{h,cpp}`, `source/quest/quest_checks.{h,cpp}`. Test: `tests/test_quest_file_set.cpp`, `tests/test_quest_checks.cpp`, `tests/test_quest_draft_checks.cpp`.

**Interfaces:**
- `bool QuestFileNote::unread = false;` — "Nothing looks wrong, but something could not be read."
- `Finding::Kind::NotRead`, behind `QuestFile`, with its text in `Finding::text`; `groupOf` gives `CannotBeRead`, `FindingText` gives `text`.
- `addAboutFile` gets the kind from the note. `checkItemList` uses `NotRead`.

- [ ] **Step 1: Write the failing tests**
  - `npc_that_cannot_be_read_stops_no_quest` (changed): both notes have an empty `step` and the line of the step; only the second has `unread`, its text is `kevin has more answers in a script that cannot be read, they are not shown`.
  - `unread_npc_is_noted_once`: a file with two talk steps for `kevin` and one for `Kevin`: one note, with the line of the first step.
  - `notes_do_not_stop_a_quest` (changed): none of its cases has `unread`.
  - `unknown_npc_is_a_mistake`: `brokenBook` with an NPC file `Guard.make("Barry")` and a quest with two talk steps for `Kevn`: of the lines with "was not found", one is under Mistakes and none under `CannotBeRead`. Other lines are right there and not compared.
  - `unread_npc_is_no_mistake`, with `questFile()` of `tests/support/quest_samples.h` (quest `Q`, NPC `Kevin`): `GroupFindings(CheckBook(book), …)` has no group Mistakes; the first line of `CannotBeRead` is `Q: Kevin has more answers in a script that cannot be read, they are not shown`, with the number of the quest, so `FindingsOf` keeps it.
  - `unread_npc_is_one_message` (`test_quest_draft_checks.cpp`): two talk steps with that NPC give one message that does not stop saving; its `at` is the first step.
  - `unread_item_list_is_one_finding` (changed): its helper keeps only findings of the kind `NotRead`, and `GroupFindings` puts the line under `CannotBeRead`.
- [ ] **Step 2: Run them.** `ninja -C build-arch test_quest_file_set test_quest_checks test_quest_draft_checks`. Expected: do not compile, `unread` and `Finding::Kind::NotRead` are missing. With only these two added: FAIL.
- [ ] **Step 3: Implement.** `NoteFinder` keeps the names it has noted, for both texts, and compares with the public `SameName`.
- [ ] **Step 4: Run** `ctest --test-dir build-arch --output-on-failure`. Expected: all pass.

### Task 2: A refused file is a mistake

**Files:** Modify `source/quest/server_files.h`, `source/quest/npc_dialogue.cpp`, `source/quest/quest_words.{h,cpp}`, `source/quest/quest_checks.cpp`. Test: `tests/test_quest_words.cpp`, `tests/test_quest_checks.cpp`.

**Interfaces:**
- `bool FileProblem::is_mistake = true;` — "Somebody should repair it." Only `no NpcType("name") in this file` sets it to false.
- `bool ReadingGap::is_mistake = false;` — filled from it in `ReadingGaps`. `GroupFindings` puts those lines first under Mistakes. The order of `ReadingGaps` stays.

- [ ] **Step 1: Write the failing tests**, with `brokenBook(sample)`, as `Sample::book()` fails on any file problem
  - `left_out_quest_is_a_mistake`: a book with a quest file that has a mistake: the group Mistakes has its line, ending in `This quest is left out.`, with the file and line, before the other mistakes; no group has it twice.
  - `broken_npc_file_is_a_mistake`: `Anna.lua` as in `broken_npc_file_means_cannot_tell`: its line is under Mistakes.
  - `npc_made_by_a_library_is_no_mistake`: a file with only `Guard.make("Barry")`: `no NpcType("name") in this file` is under `CannotBeRead`.
- [ ] **Step 2: Run them.** Expected: the first two FAIL, the third passes already and guards the flag.
- [ ] **Step 3: Implement. Step 4: Run all tests.** Expected: all pass.

### Task 3: The short forms of quest values

**Files:** Modify `source/quest/lua_code.cpp`, `source/quest/quest_words.cpp` (the text). Test: `tests/test_npc_dialogue.cpp`, `tests/test_quest_checks.cpp`, `tests/test_quest_words.cpp`.

**Interfaces:** `isQuestWord(std::span<const LuaToken> tokens, size_t at)`: the four words as today, or `quest` / `setQuest` with `(` behind it or `NpcTalk` `.` before it. `HidesQuestValue` keeps its signature. `AddPossibleSets(const FileProblem&, …)` looks at plain text, as such a file may have no tokens: its `WORDS` gets `setQuest` and `quest(`.

- [ ] **Step 1: Write the failing tests**
  - `short_forms_hide_quest_values`: rules made by `NpcTalk.join({ rule({ quest(X, 1) }, { "a" }) })`, by `setQuest(X, 1)`, by `NpcTalk.setQuest(X, 1)`, and by a list `local more = { rule({ quest(X, 1) }, {}) }` that is only named in the rules: `hides_quest` is true. With `rule({ "a" }, { "b" })` and with a text `"quest"` it is false, also with `local quest = NpcTalk.quest` at the top that the rules do not name.
  - In the same test: with `local rule, quest = NpcTalk.rule, NpcTalk.quest` and rules that name only `rule` it is true. That is meant: the names are not told apart, and "may hide" is the safe side.
  - `short_form_means_cannot_tell`: Kevin asks for 252 = 1; the rules of Cael are made by a function, with `local X = 252` and `setQuest(X, 1)`: the finding is `CannotTell`, not `NeverSet`.
  - `broken_file_with_short_forms_means_cannot_tell`, beside `broken_npc_file_means_cannot_tell`: the broken `Anna.lua` has `setQuest(252, 1)` instead of `setStorageValue`; the same with `quest(252, 1)`.
  - `gaps_say_why_and_come_in_order` and the test before `nearest_door_comes_first` (changed): "no quest value seen in it".
- [ ] **Step 2: Run them.** Expected: FAIL.
- [ ] **Step 3: Implement**, at all three places that know the words.
- [ ] **Step 4: Run all tests.** Expected: all pass, also `build-arch/test_quest_real "[real]"` with both `RME_TFS_DATA` and `RME_TFS_CLIENT_772` set; without them it skips and proves nothing.

### Task 4: The button and the documents

**Files:** Modify `source/quest/quest_checks.{h,cpp}`, `source/ui/quests/quest_window.cpp`, both docs. Test: `tests/test_quest_checks.cpp`.

**Interfaces:** `[[nodiscard]] std::string FindingsLabel(std::span<const FindingGroup> groups, bool all_checked);`

- [ ] **Step 1: Write the failing test** `label_counts_mistakes`: 2 mistakes and 3 hints: `2 mistakes...`, not all checked `2 mistakes so far...`; 1 mistake: `1 mistake...`; only hints: `Findings...` and `Findings so far...`.
- [ ] **Step 2: Run it.** Expected: does not compile. **Step 3: Implement**, and use it in `QuestWindow::check`; the tooltip stays.
- [ ] **Step 4: Count with the real data** (throwaway test, taken out again): version 860 has 90 mistakes, 43 "cannot tell", 167 "cannot be read" and 29 hints; version 772 has 5 mistakes and 1 "cannot be read" as before. None of the mistakes is a refused file. Compare the steps out of reach before and after, and explain each difference in the report.
- [ ] **Step 5: By hand on Xvfb** with the copy of the 8.60 data: The Shattered Isles with "Only this quest" shows no mistakes and 4 NPCs under "Cannot be read"; "Open file" there opens the quest file; the notes of the edit window.
- [ ] **Step 6: Docs.** `quest-window.md`: replace the lines "N findings..." (now "N mistakes...") and "its kind is `CannotTell`" (`CannotTell` when nobody can say whether it is wrong, `NotRead` when nothing looks wrong but something was not read). `quest-files.md`: replace the line that a file left out stands under "Cannot be read" (now "Mistakes"), add notes with `unread` and the two known limits. Both stay within 50 lines.
- [ ] **Step 7:** `git clang-format` on the changed lines, search for names without callers, fresh reviewer, report. No commit before the owner says so.
