# Quest files, part 5: the quest window shows, checks and plays them

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 25 December 2026, approved by the owner with option B, and built as `7f0da9b0` on `feature/quest-files-window`. Tried on Xvfb with a copy of the server; not yet tried on a normal desktop.

**Goal:** a quest file of the server is one quest in the quest window, with its names, its log texts and its mistakes, and it can be played like any other.

**Architecture:** the editor reads the file as text into typed data and refuses what the server refuses. Talks go before the rules of the NPC as on the server, so choosing, walking and playing stay as they are. Steps at places become a kind of step of their own.

**Tech stack:** C++23, Catch2 v3, wxWidgets only in the last code task. No new dependency.

**Spec:** [quest files](../specs/2026-12-24-quest-files-design.md), "Editor parts" and "How talks are put together". The format is `docs/QUEST_FILES.md` in the server worktree `/home/jessec/tfs-rust-quest-files`. The rules to follow are in `crates/tfs-rust-content/src/quest_files/` and `crates/tfs-rust-core/src/quest_steps/` there, at `48aa57f2`.

## Global constraints

- Nothing in the server folder is written, except `<data>/editor/quests.json` as today. No file is run.
- No server content in this repository. Tests use quests made up for them.
- `source/quest/` stays free of wxWidgets. Only `map_quest_places` knows the map, and only on the main thread.
- Without quest files, every version gives the same quests, walks and findings as before.
- A number that was never set is 0 in a quest file, also at a chest. There is no -1.
- Nothing is committed without the owner's word. The work goes on a branch `feature/quest-files-window`, cut from `feature/tfs-rust-maps`.
- Portable C++: exact case in includes, no compiler extensions, `git clang-format` on changed lines only.

## Review focus

1. A correction made in the window ("Rename", "Hide") groups again without reading again: the talks of the quest must not be put in twice. (Task 3)
2. A quest that somebody is still typing: one missing brace or unknown field hides that quest only, and the findings say where. (Task 2)
3. A script or NPC outside that sets a number of the file, as Hjaern does with 12185: it is shown in the quest, but does not pull its own quest in. (Task 5)
4. Two steps at one place, where the first one that fits wins: the second must not look possible. (Task 6)
5. An 8.60 quest looked at with the 7.72 map open: clear findings and no crash. (Task 8)

## 1. Code audit

- **The window does not know quest files at all.** `ListServerFiles` has no `quests` folder. Since part 4 moved the way to Meriana, that stretch is missing from the window.
- **Talks fit in well.** `NpcScript::rules` is a list in the order of the server, and `ChooseAnswer` already ends at the first `Select`. Quest answers put on top work without a change there. `QuestLoader::rebuild` hands the NPCs on to the next book, so putting them in must happen when reading, never when grouping.
- **Quests are guessed from shared numbers** (`BookBuilder::joinNumbers`). For a quest file this is wrong in both directions: Hjaern would join The Ice Islands to it, and `corrections_.apart` could tear it.
- **Every place outside the talks counts an unset number as -1** (`NeedsOf`, `useBranch`, `openChest`, `givenFor`). A place of a quest file therefore cannot pass as a script or chest of today.
- **A step that changes no number and no item is no step** (`addAnswers`, `Talks::changesQuest`). "Sail to Meriana" only takes gold and moves the player, so it would be invisible. The search for walks (`WalkOnce`, `WalkSearch::reaches`) also throws away a move that leads to a state it has seen, so such a step would end as a false "no way found".
- **`Step::door` can only say "number = value"**, because it is an index into the doors of the map. A door of a quest file can ask for "3 or more". This blocks a clean solution, so it is changed here (task 4).
- **The map counts doors and chests that now belong to a file.** Their old quest numbers and action ids would give false findings.
- **Quests are found by their lowest number** in the list and the findings. A quest file without any number is allowed on the server and has none.
- **The editor cannot open the converted 8.60 map yet:** `data/clients.toml` has TFS-RUST clients for 7.72 and 7.55 only. The check of places is therefore tested with small maps, and by hand only on the 7.72 map.

Seen on the way, not part of this: money is never counted when playing, so an answer for a player without gold is never reached. That is so for all NPCs today.

## 2. Architecture

**Option A, targeted.** Translate every step into what exists: talks into `NpcRule`, places into `ScriptBranch` and `ScriptChest`. Fewer lines. But an unset number would count as -1, "first step that fits" and doors with a range cannot be said, and the quest stays guessed. The window would then say things that are not true in the game.

**Option B (recommended).** Quest files are a source of their own beside NPCs, scripts and the map, and places are a kind of step of their own. Only the talks use what exists, because the server does the same.

### Files

| File in `source/quest/` | Job |
|---|---|
| `quest_file.h`, `quest_file.cpp` (new) | The typed quest and reading one file |
| `quest_file_set.h`, `.cpp` (new) | All files of a version, compared with the NPCs and with each other |
| `quest_talk.h`, `.cpp` (new) | Puts answers before the rules of an NPC, as `talk.rs` does |
| `quest_place_checks.h`, `.cpp` (new) | Compares places with a map, through a function that looks at one tile |
| `server_files`, `quest_loader` | One more folder, one more thing to read |
| `quest_graph`, `quest_values`, `quest_moves`, `quest_play` | The new kind of step, the closed group of numbers, doors |
| `quest_words`, `quest_flow`, `quest_checks` | Texts, pictures, findings |
| `map_quest_places` | Looks at one tile of the map |

### Rulings

1. **What the server leaves out, the window leaves out,** and lists it under "Cannot be read" with file and line. The quest is not in the list then. The words of the messages may differ from the server's.
   These stay with the server's `--check-data`, because they need its items or all rules of an NPC: the *kind* of an item (a key, a bag, a closed quest door, can it be carried), the limit of 500 things for one answer, the warning that an NPC's own rule could take a "yes", and the one that two files can answer at the same time.
   On the server the doors and chests of such a file stay shut. In the window they follow the map; the finding says that the quest is left out.
2. **One file is one quest.** Its numbers are those of `numbers` and of the missions in its log, except numbers that another quest file owns. A number that two files only look at goes to the first of them. They form a closed group: nothing outside joins it, and "Join with", "Take apart" and rows made by hand do not touch it. For The Shattered Isles this shows all eight missions in one place, also those that scripts still do.
3. **Outside steps that set one of these numbers are shown in the quest.** That is how the owner sees what is still a script.
4. **Names come from the file.** The quest has its `name`, a row the name of the first mission with its number, else the name of the number. A box has the name of the step. In the window only "Hide" stays possible for such a quest; renaming comes with part 6.
5. **A box is an answer that does something:** sets, gives, takes, moves the player, or deals with money. If no answer of a step does, its first answer gets the box, so no step of the file is lost.
6. **A step that changes neither number nor item of the quest** can be done in a game at any time it fits. In the picture it stands under "also possible". For the search, being possible once is enough for it.
7. **`script` steps** say what they need and set, and the window believes the file. A branch of that same script is left out as a step when it sets something, and each number and value it sets is among those of the step. A value the script computes counts as the same.
8. **A file without any number** is not in the list, because nothing could name it. It is a finding; its talks still count. The same goes for a quest without any step to show, because its NPCs cannot be read.
9. **Known limits, written into the docs:**
   - Items are counted by their id, so two keys with different numbers look the same when playing.
   - The pretend player has premium and level 200, as for all NPCs. A step for a higher level is not reached.
   - The pretend player never loses an item. So the answer for a lost ring is not reached, and the finding "no way found" names it, as it does for NPCs today. The box says "only without ring", because an answer before it with the same words, question and `needs` takes the ring and asks for nothing else.
   - Behind a door that has several steps, or asks for more than numbers, a chest is marked as uncertain: "the door in front of it asks for more, see the quest file".

## 3. Tests

Written first in each task, all in Catch2 and without a map, except the last two of task 8. The talk cases follow `tfs-rust-core/src/npc/quest_talk_tests.rs`. By hand, because only wxWidgets is touched: see task 9.

## 4. Target and compatibility

Windows, Linux and the CI build the same files; `source/CMakeLists.txt` and the root `CMakeLists.txt` list the new ones. OTBM, undo and `quests.json` do not change. Nothing is drawn or allocated in the map view. Reading stays in the background; the main thread looks at a handful of tiles.

## 5. Tasks

Every task ends with `tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure` without a failure. In each, first see the new tests fail. New files go into both CMake lists, new tests are added with `rme_add_quest_test`.

### Task 1: read one quest file

**Files:** create `source/quest/quest_file.{h,cpp}`, `tests/test_quest_file.cpp`.

**Interfaces, consumes:** `ReadLuaTokens`, `ReadLuaValue`. **Produces:**

```cpp
struct QuestItem { uint32_t line, id; int64_t count = 1; std::optional<uint32_t> key, charges; std::optional<std::string> fluid, text; std::vector<QuestItem> inside; };
struct QuestNeed { uint32_t number; int64_t min; int64_t max; };                 // max INT32_MAX: no upper end
struct QuestAsks { std::vector<QuestNeed> needs; std::optional<int64_t> level; bool premium = false; std::vector<QuestItem> has; };
struct QuestDrop { QuestItem item; Position at; };
struct QuestDoes { std::vector<QuestItem> takes, gives; int64_t takes_money = 0, gives_money = 0; std::vector<QuestDrop> drops;
                   std::vector<std::pair<uint32_t, int64_t>> sets; std::vector<std::string> says; std::optional<int64_t> effect; std::optional<Position> teleport; };
struct QuestAnswer { uint32_t line; std::vector<std::string> words; std::optional<std::string> after, asks_question; bool ends = false; QuestAsks asks; QuestDoes does; };
struct QuestTalk { std::string npc; std::vector<QuestAnswer> answers; };
struct QuestOtherwise { std::optional<std::string> says; std::optional<Position> teleport; };
struct QuestPlace { enum class Kind : uint8_t { Use, Chest, Door, Walk }; Kind kind; Position at; uint32_t item = 0; std::optional<uint32_t> tool, once;
                    QuestAsks asks; QuestDoes does; std::optional<QuestOtherwise> otherwise; };
struct QuestScript { std::string file; std::vector<QuestNeed> needs; std::vector<std::pair<uint32_t, int64_t>> sets; };
struct QuestStep { uint32_t line; std::string name; std::variant<QuestTalk, QuestPlace, QuestScript> what; };
struct QuestNumber { uint32_t line; std::string name; uint32_t number; };
struct QuestMission { uint32_t line; std::string name; uint32_t number; std::map<int64_t, std::string> texts; };
struct QuestLog { uint32_t line; std::pair<uint32_t, int64_t> starts; std::vector<QuestMission> missions; };
struct QuestFile { uint32_t file = 0; std::string name; std::vector<QuestNumber> numbers, uses; std::vector<QuestStep> steps; std::optional<QuestLog> log; };

/// The quest, or every mistake in it.
[[nodiscard]] std::expected<QuestFile, std::vector<ReadError>> ReadQuestFile(std::string_view text);
/// Nothing when it is no valid UTF-8.
[[nodiscard]] std::optional<size_t> CharacterCount(std::string_view text);
```

- [ ] Tests, each with a small file as text:
  - `reads_every_field`: one file with every field of `QUEST_FILES.md`, all of them compared, with the line of steps, answers and items. A single text and a list give the same for `words` and `says`.
  - `refuses_what_the_server_refuses`: a table of text, line and a part of the message, from the test `what_is_no_plain_table_is_refused` in `table.rs`. That includes `1.5`, `0x10`, `\x41` and `\u{41}` in a text, text that is no UTF-8, `nil`, a field that is there twice, and something after the table.
  - `reports_every_mistake`: an unknown field, a missing `name`, two kinds in one step, a name in neither `numbers` nor `uses`, `min` above `max`, `once` at a door, `teleport` at a door, `[0]` as a log value. All in one file, all reported, with their lines.
  - `limits_of_the_client`: 49 characters for the name of a quest with a log, 37 for a mission, 199 for its text, 60 missions, 255 for `says` and `otherwise` of a place, 500 for a count, 8 bags in each other. One more is a mistake each time. Counted in characters: 49 times "ä" is right.
- [ ] Write it after `parse.rs` and `table.rs`: same fields, same ranges. `LuaCode` anywhere is a mistake with its line. What our lexer allows and the server does not (`0x10`, `\x`, `\u`, `\a` and the like) is seen in the source text at the place of the value. The names of fluids are those of `parse_fluid_source`; `fluid` keeps the name or the number as text.
- [ ] Run the tests.

### Task 2: all files of a version

**Files:** create `source/quest/quest_file_set.{h,cpp}`, `tests/test_quest_file_set.cpp`; modify `server_files.{h,cpp}`, `npc_dialogue.{h,cpp}`, `tests/test_server_files.cpp`, `tests/test_npc_dialogue.cpp`, `tests/support/quest_samples.h`.

**Interfaces, produces:**

```cpp
// ServerFiles: std::vector<ServerFile> quests;   // "quests/", with subfolders, sorted by fs::path, part by part, as on the server
// NpcScript: bool has_dialogue = false;          // its file gives it a dialogue, even one without rules
struct QuestFileNote { uint32_t file; uint32_t line; std::string step; std::string text; };
struct QuestFileSet {
	std::vector<ServerFile> files;
	std::vector<QuestFile> quests;          // those that run, in the order of their files
	std::vector<FileProblem> problems;      // of those that are left out
	std::vector<QuestFileNote> notes;       // the quest runs, but this looks wrong
};
[[nodiscard]] QuestFileSet ReadQuestFiles(const ServerFiles& files, const ReadFile& read, const NpcSet& npcs, std::stop_token stop);
// samples::Server& quest(const std::string& name, std::string text);
```

- [ ] Tests:
  - `quest_files_follow_the_versions`: a file of `versions/860` counts for 8.60 only, one above replaces one below, `removed.txt` works, `quests/own/` is read, `README.lua` is not. `quests/own/key.lua` comes before `quests/own.lua`: the order decides which file has a number.
  - `mistake_leaves_out_one_quest`: of two files one lacks a brace. The other is read. The problem has file and line and ends in "This quest is left out."
  - `compared_with_others`: a number of an earlier file, a number that is only in `uses` and set, an NPC that the version does not have, an NPC without a talk (`has_dialogue` is false), one whose first rule is `repeatPrevious`, `after` without an `asks`, `asks` with `ends`, a word that starts with "ä", `%X` in a text, the same item in `has` and `takes`, coins next to `takes_money`, `text` in `takes`, a chest that another file has, a teleport onto a walk step. Each leaves the quest out, with a message.
  - `npc_that_cannot_be_read_stops_no_quest`: an NPC file with a mistake, answers made by a function, and an empty list of rules. The quest stays, the first two with a note. Nobody knows whose file has the mistake, so while any NPC file cannot be read, a missing NPC is a note and no mistake.
  - `notes_do_not_stop_a_quest`: a question nobody answers, a value between two log texts without its own, a step at a place that gives every time, a `script` that is not there, a character that the client cannot show, a file without numbers.
- [ ] Write it after `check.rs`, without the checks of ruling 1. The name of an NPC is compared without case.
- [ ] Run the tests.

### Task 3: talks

**Files:** create `source/quest/quest_talk.{h,cpp}`, `tests/test_quest_talk.cpp`; modify `npc_dialogue.h`, `quest_loader.{h,cpp}`, `quest_graph.{h,cpp}` (signature only), and all callers of `BuildQuestBook`: `tests/support/quest_samples.h`, `tests/test_quest_loader.cpp`, `tests/test_quest_checks.cpp`, `tests/test_quest_real.cpp`.

**Interfaces, produces:**

```cpp
inline constexpr int64_t FIRST_QUESTION = 1'000'000;
struct QuestStepRef { uint32_t quest = 0; uint32_t step = 0; };   // in npc_dialogue.h; into QuestFileSet::quests
// NpcRule: std::optional<QuestStepRef> of_file;
/// Puts the answers of all quests before the rules of their NPCs, and their files into `npcs.files`. Only once for a set.
void JoinTalks(NpcSet& npcs, const QuestFileSet& quests);
[[nodiscard]] QuestBook BuildQuestBook(NpcSet npcs, ScriptSet scripts, QuestFileSet quest_files, QuestPlaces places, const Corrections& corrections);
// QuestBook: QuestFileSet quest_files;
```

Conditions in the order of `talk.rs`: situation "default", words, topic, needs, level, premium, money, items, `Select`. Items of the same id in one list are added up into one `Count` test. What lies in a bag is given as often as the bag. Actions: takes, gives with what is inside, money, says, effect, sets, topic, teleport, `Idle` after a teleport or `ends`.

- [ ] Tests:
  - `first_fitting_answer_wins`: the lost ring, with and without the item.
  - `own_rules_stay_as_they_are`: with an answer that never fits put on top, every phrase of an NPC with greeting, topics, `select` and `repeatPrevious` gets the same answer as before, in both situations.
  - `never_in_a_greeting`: a quest word in the first line does not count.
  - `question_of_two_files`: the same name in two files gives two topics, from 1,000,000 on. The NPC's own "yes" for topic 1 does not answer it.
  - `teleport_ends_the_talk`.
  - In `test_quest_loader`: `talks_are_joined_once`. After `rebuild` the NPC has as many rules as before.
- [ ] Write `JoinTalks`. The loader reads NPCs, scripts and quest files, joins once, and carries the quest files through `rebuild`. An NPC that is not there is skipped: its answers get no box, and the note of task 2 says why. `Sample::book()` does the same.
- [ ] Run the tests.

### Task 4: doors that ask for more than one value

A refactoring that only prepares. No text and no walk changes.

**Files:** modify `quest_graph.{h,cpp}`, `quest_values.{h,cpp}`, `quest_moves.cpp`, `quest_play.{h,cpp}`, `quest_words.cpp`, `quest_window.cpp` (`chooseDoor`), `tests/support/quest_report.h`, `tests/test_quest_graph.cpp`, `tests/test_quest_play.cpp`.

**Interfaces, produces:**

```cpp
struct StepDoor { std::vector<NumberTest> needs; std::optional<uint32_t> on_map; };   // index into QuestPlaces::doors
// Step:    std::optional<StepDoor> door;          (was an index)
// Need:    bool door = false;                     (was an index)
// Missing: std::vector<Number> door;              (was optional)
```

- [ ] Save the reports of today: run the real tests and copy `build-arch/quest-report/` to the scratchpad.
- [ ] Change the types and all users. The tests of `door` in `test_quest_graph.cpp` compare `door->on_map` with the same values as before.
- [ ] Test `door_with_two_conditions` in `test_quest_play`: a chest behind a door with "at least 1" and "at most 3" names the one that is missing. The test puts the two needs into the finished book, because a door of the map has one value only.
- [ ] Run all tests and the real ones. The reports are the same, except for the times.

### Task 5: a file is a quest

**Files:** modify `quest_graph.{h,cpp}`, `quest_words.cpp` (`SourceOf`, `StepTitle`), `tests/support/quest_report.h` (it takes everything else for a branch), `tests/test_quest_graph.cpp`, `tests/test_quest_words.cpp`.

**Interfaces, produces:**

```cpp
struct FileRef { QuestStepRef at; };      // a place or a script of a quest file; talks stay AnswerRef
// Step: std::variant<AnswerRef, ChestRef, BranchRef, FileRef> from;
// Step: std::string title;               // of a quest file, else empty
// Step: bool counts_always = false;      // true for every step of a file but `script`: it counts even when no number
                                          // and no item of the quest changes
// Quest: std::optional<uint32_t> file;   // index into QuestFileSet::quests
```

- [ ] Tests:
  - `file_is_one_quest`: talks, a use, a chest, a door and a walk of a file, all in one quest with its name. The rows have the names of the missions, else of the numbers.
  - `mission_of_a_script_belongs_to_it`: a number from `uses` with a mission. The NPC rule that sets it is in the quest.
  - `outside_steps_do_not_join`: an NPC sets a number of the file and two of its own. Its step is in both quests, and the quests stay two. Two such numbers of its own stay together.
  - `corrections_leave_it_whole`: `together`, `apart`, `rows` and a name for it change nothing. `hidden` works. In a `together` that names other numbers too, those others are joined.
  - `box_for_what_does_something`: a question alone gets no box, a sail for gold gets one, a step that only talks gets one for its first answer. Without a number of its own, it stands in the row of the numbers asked before in the talk, else in the row of the step before it in the file, else in the first row.
  - `declared_script_counts_once`: a `script` step and the branch of that script give one step. Another arm of the same script that only gives an item stays a step of its own quest.
  - `number_that_two_files_look_at`: a mission in both with the same number from `uses`. The first file gets it.
  - `map_numbers_do_not_count_there`: a door with a quest number and a chest with an action id at a `door` or `chest` of the file are not in `book.places`. At a `use` they are, because the map still counts there when no step fits.
  - `chest_behind_a_door_of_a_file`: it gets the needs of the door. A door that needs the chest's own number is a way out and does not count. With two steps for the door, or a door that asks for an item, the chest gets no needs from it and `certain` is false.
  - `answer_for_a_lost_item`: `lacks_items` has the ring when an answer before it has the same words, question and `needs`, takes the ring and asks for nothing else (no other item, level or premium). With other `needs`, as for the next stage of a quest, `lacks_items` is empty.
- [ ] Write it. The three places that join numbers use one helper, which leaves out the numbers of quest files. An unset `once` becomes the need "= 0" and the set 1. `needs` with equal ends is `Equal`, else `GreaterEqual` and `LessEqual`, each only when it says something. `drops` count as given.
- [ ] Run the tests.

### Task 6: walk and play

**Files:** modify `quest_moves.{h,cpp}`, `quest_walk.cpp`, `quest_values.cpp`, `quest_play.cpp`, `tests/test_quest_walk.cpp`, `tests/test_quest_play.cpp`.

- [ ] Tests:
  - `plays_a_quest_file`: talk, rake, talk, errand of an invented quest from the first word to its end, with the item given and taken. Undo leads back.
  - `unset_number_is_zero_at_a_place`: a use with `needs = { a = 0 }` is possible at the start, and so is a chest.
  - `first_step_at_a_place_wins`: two steps with the same place, thing and tool, both fit, only the first is possible. With another tool both are. The same for two files.
  - `chest_opens_once`.
  - `sail_can_be_done_again`: `counts_always` is possible in a game while it fits, and its count goes up. In the walks it is in `also_possible`, not in `not_reached`.
  - `steps_without_a_change_are_reached`: a step that only talks, a door without `sets`, and a reward that nobody else asks for. None is in `not_reached`.
  - `barriers_with_numbers_from_outside`: two walk steps that only move the player, each needing another number of `uses` that nothing in the quest sets. Both are in `also_possible`, and there is a start "needs first" for each of the two numbers.
  - `both_sides_get_a_walk`: two answers of a file set the same number to 1 and to 2, and a player can only choose once. Each has a walk of its own, and none is in `also_possible`.
  - `many_such_steps_do_not_stop_the_search`: 20 of them, and `complete` is true.
  - `no_start_with_zero`: a place that needs an outside number to be 0 offers no start with that number.
  - `question_and_step_in_one_answer`: an answer with only money and `asks` is a move, and the talk is searched further. One that also sets a number is a move that ends there, so that the next mission is a move of its own.
- [ ] Write `MoveFinder::usePlace` beside `useBranch` and `openChest`. In `NeedsOf` a `FileRef` counts like an NPC. In `Talks::hear` a step with `counts_always` is a move even when nothing changed; only then, and when the talk did not end, does the search go on behind it. `givenFor` counts an unset number of a `FileRef` as 0.
- [ ] In `WalkSearch`, only for a step with `counts_always`: an offered move that leaves the numbers and quest items as they are counts as reached. It is part of what is new in that walk, so that `keep` does not drop the walk later. `finish` leaves such a step in `also_possible`, unless a walk really does it. An offered move that changes something is treated as today.
- [ ] Run the tests.

### Task 7: texts, pictures and findings

**Files:** modify `quest_words.{h,cpp}`, `quest_flow.cpp`, `quest_checks.{h,cpp}`, `quest_play.{h,cpp}`, `tests/test_quest_words.cpp`, `tests/test_quest_flow.cpp`, `tests/test_quest_checks.cpp`.

**Interfaces, produces:** `Finding::Kind::QuestFile` with `std::string text`, in the group "Mistakes". `Missing` gets `bool door_asks_more = false`, for a chest behind a door as in ruling 9.

- [ ] Tests:
  - `describes_a_step_of_a_file`: the title is the step's name. The lines name the NPC or "at 100, 101, 7", what is said to the player, "gives 150 gold", "takes 50 gold", "brings the player to 110, 100, 7", "else: ..." for `otherwise`, and `quest log, The Errand: "..."` for each value it sets that has a text. The source is the quest file and its line.
  - `picture_of_a_place`: the NPC for a talk, the thing at the place for a use, chest or door, the first item given for a walk.
  - `search_finds_npc_and_step`: both the step's name and the NPC lead to the quest.
  - `left_out_file_is_a_gap`: `ReadingGaps` has it first.
  - `reward_of_a_place_is_given`: an item that a use gives or drops, and an NPC takes, is no `NobodyGives`.
  - `place_is_named_right`: a finding at a place has the name of the step, not "Script". A `script` step says nothing about the map.
  - `door_that_asks_for_more`: the text of ruling 9, and not "cannot be read, see script".
  - `needs_of_a_place_are_checked`: a value that nothing sets gives `NeverSet`, with the file and its line. The notes of task 2 are findings of kind `QuestFile` with their quest.
- [ ] Write it. `notes` of the quest file set become findings in `CheckBook`, each with one place, also when it is about no step. `addGiven`, `placeOf` and `belongsOnTheMap` learn the new kind of step.
- [ ] Run the tests.

### Task 8: places on the open map, and the window

**Files:** create `source/quest/quest_place_checks.{h,cpp}`, `tests/test_quest_place_checks.cpp`; modify `map_quest_places.{h,cpp}`, `tests/test_map_quest_places.cpp`, `source/ui/quests/quest_window.cpp`.

**Interfaces, produces:**

```cpp
struct TileThings { bool ground = false; bool blocked = false; std::vector<uint32_t> items; };   // the ground is among the items
using LookAt = std::function<TileThings(const Position&)>;
[[nodiscard]] std::vector<Finding> CheckPlaces(const QuestBook& book, const LookAt& look, const ItemName& item_name);
[[nodiscard]] TileThings LookAtTile(const Map& map, const Position& at);                         // in map_quest_places.h
```

- [ ] Tests with an invented `look`:
  - `thing_is_not_there`: "there is no thread tree at 101, 100, 7 on this map".
  - `no_ground`: for a walk, a drop, a teleport and the teleport of `otherwise`. The same place is named once for a step.
  - `nobody_can_stand_there`: a use, chest or door where the eight tiles around and its own are blocked or without ground, and a walk step on a blocked tile.
  - `right_place_gives_nothing`.
- [ ] Tests with a small map: `looks_at_one_tile` with ground, a blocking item and an item in a bag, which does not count. An empty place and one outside the map give `TileThings{}`.
- [ ] The window: `check()` adds `CheckPlaces` with the open map. For a quest with a file, "Rename", "Join with", "Take numbers apart" and the menu of its rows are off, and "Join with" does not offer it to others. "Choose door" stays for chests of scripts.
- [ ] Run the tests.

### Task 9: the real quest, docs, and the final check

**Files:** modify `tests/test_quest_real.cpp`, `docs/ui/quest-window.md`, `docs/editor/reading-server-files.md`, the handover.

- [ ] The copy of the real server takes `quests/` too, when it is there. New real tests, skipped without the file of the Isles:
  - `isles_are_one_quest`: 8.60 has a quest with 12184 and 12177, named by its file, and no number of The Ice Islands (85018) in it.
  - `way_to_meriana_can_be_played`: a walk from nothing ends with 12184 = 3, 12185 = 4 and 12181 = 1, and "Sail to Meriana" can be done after it. Of the steps of the file only the answer for the lost ring is in `not_reached`, see ruling 9.
  - `no_talk_changes`: for every NPC of 7.72 and 8.60, an answer that never fits changes no choice for the words of its own rules.
- [ ] Run them twice, with `RME_TFS_DATA=/home/jessec/tfs-rust-quest-files/data` and with `/home/jessec/TFS-RUST/data`. With the second, which has no quest files, the reports equal those saved in task 4. Write down how long the quest of the Isles takes to walk.
- [ ] Both docs name the new files, the rulings 1 to 9 in short, and "never call `JoinTalks` twice". The handover says what is done and what comes next.
- [ ] `git clang-format`, a search for symbols without a caller, and the review of the whole diff by a fresh read-only reviewer, until it approves.
- [ ] Report what was checked and what the owner should try by hand, on a **copy** of the worktree's `data/` with a `config.lua` that holds only the version 8.60:
  1. Open the 7.72 map in it, Map > Quests..., choose 8.60: "The Shattered Isles" with its missions as rows.
  2. Play it from Eleonore to Meriana. Undo, "Start again".
  3. The finding that the tree is not on this map. "Open file" goes to the right line.
  4. Break the file, "Read again": the quest is gone and the findings name the line.
  5. The menus of this quest, "Hide" and "Show again". Light and dark.
