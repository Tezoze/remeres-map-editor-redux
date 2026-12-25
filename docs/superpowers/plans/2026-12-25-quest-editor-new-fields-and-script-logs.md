# Quest editor: worn items, experience, script logs and talks nobody can read

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 25 December 2026, approved by the owner with option A. Built natively on `feature/quest-editor-script-logs`; only the comparison with the server is open, because it does not know the two fields yet.

**Goal:** the quest window understands everything Blood Brothers needs as a quest file, and shows the quest logs that scripts make.

**Architecture:** the two new fields go the way of every field: read, check, write, form, talk or place, words. Script logs are a new read-only list beside the quests, read as text like all other Lua. A talk with an NPC nobody can read begins with a plain "hi".

**Tech stack:** C++23, Catch2 v3, wxWidgets only in tasks 2 and 6. No new dependency.

**Spec:** sections 3 and 6 of `/home/jessec/tfs-rust-quest-files/docs/860/BLOOD_BROTHERS_AS_QUEST_FILE.md` ("the write-up"), and [quest files](../specs/2026-12-24-quest-files-design.md). The server's log reader is `crates/tfs-rust-lua/src/quests.rs` in `/home/jessec/TFS-RUST-private` (read only).

## Global constraints

- `gives_experience`: a number from 1 to 2147483647, for answers and places, right after `gives_money`.
- `wears`: a list like `has`, but each entry has only `id`. All must be worn. The player keeps them. Right after `has`.
- Script logs are never changed by the editor.
- `source/quest/` stays free of wxWidgets. Server files are read as text, never run.
- No server content in this repository. Tests use quests made up for them.
- `/home/jessec/TFS-RUST-private` and `/home/jessec/TFS-RUST` are not changed. The window is tried only on a copy of `data/` with a `config.lua` that holds only the version.
- Work goes on `feature/quest-editor-script-logs`, cut from `feature/quest-files-writing` once part 6 is committed. Nothing is committed without the owner's word.
- Portable C++, `git clang-format` on changed lines only.

## Review focus

1. A script log with a syntax error: the file is named under "Cannot be read", the rest still works. (Task 5)
2. An NPC file with a real greeting that asks for something: its own greeting counts, not our "hi". (Task 4)
3. A number that only a script log uses, also inside one of its functions, is offered as "free" for a new quest: it must not be. (Task 5)
4. The user selects a script log and reads the files again, or renames a quest: the same log is shown again, and nothing when it is gone, never another one. (Task 6)
5. An empty row in "Wears", just added and without an item: a mistake is shown and the row stays. (Task 2)

## 1. Code audit and causes

- **Unknown fields make a file unusable.** `noMore` in `quest_file.cpp` reports them as mistakes, as the server does. So `wears` or `gives_experience` keep the whole quest out of the window. That strictness is right; the fields are missing.
- **`FieldValue` has no list of plain items.** `std::vector<QuestItem>` brings a count and "More..." along, and both are mistakes in `wears`. It needs its own type.
- **Two places decide what a door or an answer asks for** (`asksForMoreThanNumbers`, `onlyItemTaken` in `quest_file_steps.cpp`). Forgetting `wears` there would show a guarded door as open.
- **A conversation begins only with a rule for a greeting** (`Talks::greet` in `quest_moves.cpp`). An NPC built with `NpcTalk` has none that can be read, so none of its quest answers is ever reached.
- **`NoteFinder::checkScript` looks only in `ServerFiles::scripts`**, but the server takes any file of the data folder (`optional_file`).
- **`scripts/quests/` is in no list** of `server_files.cpp`, so `Game.createQuest` is never seen.
- **`FreeNumber` does not know numbers of script logs.** For quest files it takes every whole number of every version (`addNumbersIn` in `quest_draft_checks.cpp`), because a number too many does no harm.

Seen on the way, not part of this: with `Blood Brothers` in a quest file, "Killing in the Name of..." is the only script log left. It builds all its tasks in a loop, so option A can show its name, its first mission, and a line that says there are more.

## 2. Architecture

**Option A, targeted (recommended).** Read script logs as text, as everything else is read. What is written straight into the table is shown, everything else is named as worked out by a script. An unreadable NPC gets a plain "hi". Small, safe, and no foreign code runs.

**Option B, deep.** Put a Lua interpreter with stand-ins for the server's functions into the editor and run the log scripts and NPC files. Then every mission of "Killing in the Name of..." and every `NpcTalk` answer could be shown, and the gap named under part 5 in the handover would close. But it is a new dependency on Windows and Linux, it runs foreign code, the stand-ins must follow the server for good, and texts from functions still need a player. Too much for one log. If the Isles need it later, it deserves a design of its own.

Tasks 1, 2 and 3 are the same in both.

### Files

| File in `source/quest/` | Change |
|---|---|
| `quest_file`, `quest_file_writer`, `quest_file_set`, `quest_form` | The two fields |
| `quest_talk`, `quest_file_steps`, `quest_file_words` | What they mean when playing, and in words |
| `quest_moves` | A talk that begins with "hi" |
| `server_files` | Lists `scripts/quests/`, and the names of all Lua files a step may name |
| `script_logs.{h,cpp}` (new) | Reads `Game.createQuest` |
| `script_log_words.{h,cpp}` (new) | Says in words what a script log is |
| `quest_graph.h`, `quest_loader`, `quest_checks`, `quest_words`, `quest_draft_checks` | The logs in the book, a name that is there twice, files with a mistake, free numbers |

In `source/ui/quests/`: `quest_field_editors` (the new list), `quest_window` (the logs in the list).

### Rulings

1. **Worn means owned here.** The pretend player puts on what they have. An item that a step of the quest gives must be received first; any other they have, as with `has`.
2. **The slot is the server's business.** The quest reader has no item data. The editor reports the same `id` twice, and an `id` that is also in `takes`. That an item cannot be worn, or that two need one slot, only `--check-data` says.
3. **`wears` and `takes` with the same item is a mistake**, as with `has`: it would be kept and taken. The same item in `has` and `wears` is fine. The write-up says this now too, so both sides agree.
4. **Steps after our "hi" are not marked "see script".** The answer itself is known. What is not known, the NPC's own answers, already stands under "Cannot be read" with file and line.
5. **Script logs stand at the end of the list**, as "Quest log: NAME", because they have no steps to draw. The panel on the right shows their text, "Open file" opens the script.
6. **`Game.createQuest` counts only in `scripts/quests/`.** The server reports it elsewhere.
7. **Order with the server:** the editor may be built first. The fields are final only when the server has them, so task 7 checks against it. Until then nobody should save the new fields into a live file: a server that does not know them leaves the quest out.

### Left out

- Script logs are not joined to quests by their numbers, and give quests no names.
- No editing of script logs, and no new quest log format.
- A `script` step that names a file outside `npc/`, `scripts/` and `lib/`, such as one in `raids/`, is still reported as missing.

## 3. Tests

Everything except drawing is tested with Catch2 in the tests named below. By hand, on Xvfb with a copy: the "Wears" rows and the script logs in the list. The real tests run on a copy the tests make themselves.

## 4. Target and compatibility

Windows, Linux and the CI build the same files. OTBM, the undo of the map and `quests.json` do not change. A quest file without the new fields is written byte for byte as before. Nothing runs in the map view.

## 5. Tasks

Every task ends with `tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure` without a failure. In each, first see the new tests fail. New sources go into `source/CMakeLists.txt` and `RME_QUEST_SOURCES` in the root `CMakeLists.txt`, new tests are added with `rme_add_quest_test`. Commits only when the owner says so.

### Task 1: read, check and write both fields

**Files:** modify `source/quest/quest_file.{h,cpp}`, `quest_file_set.cpp`, `quest_file_writer.cpp`; tests `tests/support/quest_file_sample.h`, `test_quest_file.cpp`, `test_quest_file_set.cpp`, `test_quest_file_writer.cpp`.

**Produces:** `std::vector<uint32_t> QuestAsks::wears;` and `int64_t QuestDoes::gives_experience = 0;`

- [ ] Tests:
  - `EVERYTHING` gets `wears = { { id = 101 }, { id = 102 } }` after `has` and `gives_experience = 40` after `gives_money` in the first answer, and both in the step "Tree". `reads_every_field` checks `wears == {101, 102}` and `gives_experience == 40`.
  - `worn_items_have_only_an_id`: `count`, `key`, `fluid`, `charges`, `text` and `inside` are each a mistake that names the field. So is an entry without `id`, and `gives_experience = 0`.
  - In the mistakes of `test_quest_file_set.cpp`, for an answer and for a place: `wears` with 7 twice, "the item 7 is worn twice"; 7 in `wears` and `takes`, "the item 7 is kept and taken, it would count twice". Right: 7 in `has` and `wears`.
  - `use` that gives only experience and ends nothing: "players can repeat this step".
  - Writer: `every_field_comes_back` covers both. In `writes_the_layout` the order is `has, wears, takes` and `gives_money, gives_experience, drops`.
- [ ] Reader: `readWorn(const LuaValue*)` beside `readItems`, with `listOf`, `fieldsOf`, `idOf(needed(...))` and `noMore`. A missing id stays in the list as 0, as with `has`.
- [ ] `checkGoods` takes the whole `QuestAsks` instead of `has`. Its line for `wears` is that of the answer or step. An id of 0 is not compared.
- [ ] Run the tests.

### Task 2: edit both fields

**Files:** modify `source/quest/quest_form.{h,cpp}`, `source/ui/quests/quest_field_editors.{h,cpp}`; test `test_quest_form.cpp`, `test_quest_draft_checks.cpp`.

**Produces:** `FieldId::Wears` (after `Has`), `FieldId::GivesExperience` (after `GivesMoney`), and `std::vector<ItemId>` as one more type of `FieldValue`.

| Field | Label | Hint |
|---|---|---|
| `Wears` | "Wears" | "Items the player must have on, each in its own slot, and keeps" |
| `GivesExperience` | "Gives experience" | "Experience points for the player" |

- [ ] Tests:
  - `each_kind_has_its_fields`: both for an answer, a use, a chest, a door and a walk; neither for a script.
  - `every_field_can_be_set`: the helper returns `std::vector<ItemId>{{555}, {556}}` for the new type; the value survives writing and reading.
  - `empty_worn_item_is_a_mistake`: a row without an id stays in the form as an empty `ItemId`, and `CheckDraft` gives a message that stops saving, at that answer.
- [ ] `FormOf`, `WithField`: an id of 0 is an empty `ItemId`, as in `itemField`.
- [ ] `QuestFieldEditor::build(const std::vector<ItemId>&, const FormField&)`: a row for each with `addItem` and `addRemover`, then `addAdder("Add an item", ...)`. No count and no "More...".
- [ ] Run the tests.

### Task 3: play and explain both fields

**Files:** modify `source/quest/quest_talk.cpp`, `quest_file_steps.cpp`, `quest_file_words.cpp`; tests `test_quest_talk.cpp`, `test_quest_walk.cpp`, `test_quest_words.cpp`, `test_quest_graph.cpp`.

- [ ] Tests:
  - `every_condition_of_an_answer_counts` gets a line for `wears`: not chosen without the item, chosen with one.
  - `worn_item_must_be_received` (walk): a `use` gives item 5, a `walk` step asks `wears = { { id = 5 } }`. The second comes after the first, and is not possible before. Item 5 is still there at the end.
  - `an_answer_that_gives_only_experience_is_a_step` (graph): it is a box in the quest.
  - The same item in `has` and `wears`: "needs item 5" stands there once, with the larger count.
  - `door_that_asks_for_more` also with `wears`: `asks_more` is true.
  - The answer for a lost item: a first answer with `takes` and `wears` is not "only the item taken".
  - `describes_a_step_of_a_file`: the effects have "gives 40 experience" after "gives 150 gold"; the needs have "must wear item 5".
- [ ] `conditionsOf`: a count of at least 1 for each worn item, beside `has`, unless `has` asks for it already. `actionsOf`: `ActionKind::Other`, "addExperience", after the money. `StepAtPlace`: `needs_items` gets each with count 1, under the same condition. Both use one function in `quest_talk`, `std::vector<ChestItem> KeptItems(const QuestAsks&)`. `doesSomething`, `onlyItemTaken`, `asksForMoreThanNumbers` ask for the new fields too. `addAsked` takes `item_name`.
- [ ] Run the tests.

### Task 4: talks with NPCs nobody can read, and scripts anywhere

**Files:** modify `source/quest/quest_moves.cpp`, `server_files.{h,cpp}`, `quest_file_set.cpp`; tests `test_quest_walk.cpp`, `test_server_files.cpp`, `test_quest_file_set.cpp`, `tests/support/quest_samples.h`.

**Produces:**

```cpp
// ServerFiles
std::vector<ServerFile> script_logs;               // scripts/quests
std::set<std::string, std::less<>> lua_files;      // `relative` of every one in npc/, scripts/ and lib/, with all subfolders
```

- [ ] Tests:
  - `talk_begins_when_the_greeting_cannot_be_read` (walk): an NPC file whose rules come from a function call, and a quest file with two answers for it, the second after a question. Both steps are walked, `said` begins with "hi", every move is certain, nothing is in `not_reached`.
  - `own_greeting_is_used_when_it_can_be_read`: the same NPC with a readable greeting that needs number 9 = 1 beside code nobody can read. `said` begins with its word, and the walk needs 9 first.
  - `no_talk_without_a_greeting`: every rule can be read and none greets. Nothing is reached, as today.
  - `no_talk_for_an_unreadable_npc_without_a_quest_file`: as today.
  - `every_lua_file_is_known`: one each in `scripts/actions/map`, `scripts/creaturescripts/deep`, `scripts/quests`, `npc/scripts`, `npc/lib` and `lib/core`; not one that `removed.txt` takes away. `script_logs` holds only the one in `scripts/quests`, and `scripts` does not hold it.
  - A script step with `npc/scripts/kevin.lua` has no note; with `npc/scripts/nobody.lua` it has "there is no script npc/scripts/nobody.lua".
- [ ] `prepare`: when there is no greeting, `npc.unreadable` is not empty and one of its rules has `of_file`, the speaker is marked `greeting_is_unread`. `greet` then goes on with `listen` from a conversation that has said "hi" and changed nothing, instead of asking the rules. It works the same after the NPC has sent the player away.
- [ ] `checkScript` looks in `lua_files`. The `Server` of `quest_samples.h` fills it with every file it adds.
- [ ] Run the tests.

### Task 5: read script logs

**Files:** create `source/quest/script_logs.{h,cpp}`, `source/quest/script_log_words.{h,cpp}`, `tests/test_script_logs.cpp`; modify `quest_graph.h`, `quest_loader.{h,cpp}`, `quest_checks.cpp`, `quest_words.cpp`, `quest_draft_checks.{h,cpp}`, `server_files.{h,cpp}`; tests `test_server_files.cpp`, `test_quest_loader.cpp`, `test_quest_checks.cpp`, `test_quest_words.cpp`, `test_quest_draft_checks.cpp`, `tests/support/quest_samples.h` (`scriptLog(name, text)`).

**Produces:**

```cpp
// script_logs.h
/// A number in the table of a log. Neither: it is not there.
struct LogNumber {
	std::optional<int64_t> value;
	bool computed = false;                  // code, so nobody can say what it is
};
/// A mission of a log that a script makes.
struct ScriptMission {
	enum class Text : uint8_t { Written, Computed };
	std::optional<std::string> name;        // nothing: computed
	LogNumber number;                       // `storageId`
	LogNumber from;                         // `startValue`. The server takes 0 when it is not there
	LogNumber to;                           // `endValue`
	bool completed_beyond = false;          // `ignoreEndValue = true`
	bool decides_itself = false;            // has `isStarted` or `isCompleted`, or `ignoreEndValue` is computed
	Text text = Text::Written;
	std::string fixed;                      // one text for every value
	std::map<int64_t, std::string> texts;   // or one from each value on
};
struct ScriptLog {
	SourceRef where;                        // into ScriptLogSet::files
	std::optional<std::string> name;        // nothing: computed
	LogNumber number;                       // `storageId`
	LogNumber from;                         // `storageValue`. The server takes 0 when it is not there
	bool decides_itself = false;            // has `isStarted`
	std::vector<ScriptMission> missions;
	bool has_more = false;                  // code may add or change missions
};
struct ScriptLogSet { std::vector<ServerFile> files; std::vector<ScriptLog> logs; std::vector<FileProblem> problems; };
[[nodiscard]] ScriptLogSet ReadScriptLogs(const ServerFiles& files, const ReadFile& read, std::stop_token stop);

// quest_graph.h, QuestBook: ScriptLogSet script_logs;   // set by QuestLoader after BuildQuestBook, and kept by `rebuild`

// script_log_words.h
[[nodiscard]] std::string ScriptLogTitle(const ScriptLog& log);           // "Quest log: NAME", or "Quest log: name worked out by a script"
[[nodiscard]] std::string SearchText(const ScriptLog& log);               // lower case: names of the log and its missions, and numbers
[[nodiscard]] StepText DescribeScriptLog(const QuestBook& book, size_t log);
```

How it reads a file: `ReadLuaFile`, then every `Game.createQuest(` in its tokens, then `ReadLuaValue` for both arguments. A number may be written or be one of `FindNamedNumbers`. When the quest or its `missions` is a plain name, the table of a top-level `local NAME = { ... }` is used.

`has_more` is true when one of these holds:

- The quest or `missions` is neither a table nor such a name, or one of the missions is no table.
- A followed name, or the variable that takes the result of `createQuest`, is used elsewhere. These uses do not count: its own `local`, the argument of `createQuest`, `missions = NAME` in the quest table, `NAME:register()`, a table key `NAME =`, and a field `x.NAME`.

The lines of `DescribeScriptLog`, in this order. `|` separates the choices:

```text
made by a script, only shown here
in the log from 70 = 1 on  |  in the log as soon as one of its missions is  |  a script decides when it is in the log
mission "Rats": RANGE      |  mission with a name worked out by a script: RANGE
    a script decides when it begins or ends
    "the fixed text"       |  5: "text", one line for each value  |  the text is worked out by a script
a script may add or change missions, which cannot be read here
```

| Case | RANGE |
|---|---|
| Both ends written | `71 from 5 to 9` |
| No end | `71 from 5 on` |
| `ignoreEndValue = true` with an end | `71 from 5 on, completed from 9 on` |
| No `storageId` | `without a quest number` |
| The number is computed | `its quest number is worked out by a script` |
| `from` or `to` is computed | `71, its values are worked out by a script` |

A log whose number or value is computed has the line "a script decides when it is in the log".

- [ ] Tests, in `test_script_logs.cpp`:
  - `reads_a_log`: written in full, with a fixed text, a table of texts, a function and `ignoreEndValue`; every field as written, `has_more` false.
  - `follows_a_local_table`: `local missions = { ... }` and `{ missions = missions }`: read, `has_more` false. With `missions[#missions + 1] = ...` in a loop: the first is read, `has_more` true.
  - `code_is_named_not_guessed`: `storageId = Hunt.STATE`, `endValue = Hunt.DONE`, a name made with `:format`, a quest from a function call. Each is `computed`, never missing, and the log is there. A mission without `storageId` is missing, not computed.
  - `sees_missions_added_later`: `local q = Game.createQuest(...)`, then `q.missions[2] = ...`: `has_more`. Only `q:register()` after it: not.
  - `keys_are_no_uses`: `local quest = { missions = missions }` given to `createQuest`, and a second log in the file with `missions = { ... }` written out: `has_more` is false for both.
  - `named_numbers_count`: `local STATE = 70` at the top.
  - `several_logs_in_one_file`, and a file without one: nothing, no problem.
  - `mistake_in_one_file_leaves_the_others`: one problem with its line, the other log is there. `ReadingGaps` names it.
  - `describes_a_log`: the whole text for `reads_a_log`, compared line by line, and each case of the table above.
- [ ] More tests:
  - `all_script_logs_of_all_versions` in `test_server_files.cpp`, like the one for quest files.
  - Loader: the logs are in the book, and still there after `rebuild`.
  - Checks: a quest file with a `log` and a script log with the same name give one finding of the kind `QuestFile` at the quest file: `the quest log has this quest twice, also in scripts/quests/a.lua`. Without a `log` there is none.
  - Draft: `FreeNumber` skips a number that stands only inside a function of a script log, one in a script log with a mistake, and one in the folder of another version.
- [ ] Write it. `AllQuestFiles` and the new `AllScriptLogs(root)` share their code; `DraftSource` gets `all_script_logs`, and `FreeNumber` runs `addNumbersIn` over it.
- [ ] Helpers that build a book without `QuestLoader` set `script_logs` themselves: `quest_samples.h`, `test_quest_checks.cpp`, `test_quest_draft_checks.cpp` and `test_quest_real.cpp`.
- [ ] Run the tests.

### Task 6: show script logs in the window

**Files:** modify `source/ui/quests/quest_window.{h,cpp}`.

- [ ] In `fillList`, after "Single chests": a row for each script log whose `SearchText` has what is searched for, with an empty cell for the steps. Its id is `FIRST_LOG + index`, with `FIRST_LOG = uint64_t(1) << 32`, above every quest number. `selectedQuest` gives nothing from `FIRST_LOG` on.
- [ ] The window remembers a chosen log by its file, its title and which one of that title it is there, in `selected_log_`. When a new book is there, `onNews` looks for it before `fillList` and sets `selected_` to its new id, or clears both when it is gone. Choosing anything else clears `selected_log_`, also `onQuestSaved`, which sets `selected_` itself. `fillList` selects the row of the log with `SelectById`, and no row when the log is gone, because the list keeps its old id otherwise.
- [ ] `selectedLog() const` gives the `const ScriptLog*`, or `nullptr` while nothing is listed or no log is selected. `showNoStep` shows it with `ShowStep(DescribeScriptLog(...), 0, false)` and sets `step_source_` for "Open file", so a click on the empty canvas keeps it. For a log `drawSelected` shows the message `This quest log is made by a script. It has no steps to draw.`, sets `drawn_` and calls `showNoStep`, so the text is back after every reading.
- [ ] By hand on Xvfb with a copy: select, search, "Open file", "Read again" unchanged, with another log file before it, and with the file deleted, hide a quest while a log is selected (each time the marked row is the log on the right), the menu on such a row (only the general entries), then a quest, "Play" and back. In "Edit...": add, change and remove a "Wears" row, undo, save.

### Task 7: the real files, docs and the final check

**Files:** modify `tests/test_quest_real.cpp`, `tests/support/quest_report.h`, `docs/editor/quest-files.md`, `docs/editor/quest-files-writing.md`, `docs/editor/reading-server-files.md`, `docs/ui/quest-window.md`, the handover.

- [ ] The report gets a part "Quest logs of scripts" with the lines of `DescribeScriptLog`; without one it does not change.
- [ ] Run the real tests on `/home/jessec/TFS-RUST/data`, on the worktree's data and on a copy of the private data. Compare the reports with those before this work: on the first nothing changes; elsewhere every difference is explained by tasks 4 and 5.
- [ ] Blood Brothers: on that copy with the excerpt of the write-up as `quests/blood_brothers.lua`, the steps of Julius and Lisander are walked without a change to the NPC files, and "Killing in the Name of..." is in the list with its first mission and the line about more.
- [ ] When the server knows both fields: write a file with each, for an answer and a place, and run its `--check-data` on a copy. Names, limits and mistakes are the same on both sides. If the server is not ready, say so in the report and in the handover.
- [ ] Docs, each under 50 lines for a pattern: the two fields and ruling 1 in `quest-files.md`; how script logs are read in `reading-server-files.md`; the rows in `quest-window.md`; the new type of `FieldValue` in `quest-files-writing.md`.
- [ ] `git clang-format`, a search for symbols without a caller, and a review of the whole diff by a fresh read-only reviewer until it says `APPROVED`.
- [ ] Report what was checked and what was not, and what the owner should try.
