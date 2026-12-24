# Quest Window, Step 2 "Play and check": Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In the quest window you can play a quest step by step as a pretend player, and see a list of what is wrong with the quests of the server.

**Architecture:** `MoveFinder` learns to go on in a talk that is still open. A new file works out which values a quest number can ever have; the search for walks and the checks both use it. Playing and checking are decided in `source/quest/`, without wxWidgets; `source/ui/quests/` draws and asks.

**Tech Stack:** C++23, wxWidgets 3.3+, NanoVG, Catch2 3 + CTest.

**Spec:** [2026-12-24-quest-flow-design.md](../specs/2026-12-24-quest-flow-design.md), rules 2 and 4 to 6, and the additions under "Next step" in the [handover](2026-12-24-quest-window-handover.md).

## Global Constraints

- Read `AGENTS.md` first. Its hard rules apply to every task: no `TODO`/stubs, no commented-out code, no orphaned symbols, no debug output, `Theme` for colours and fonts, `git clang-format` on modified lines only, never touch `ext/` and `source/ext/`.
- Work on branch `feature/quest-window`. One local commit per finished task. Never push.
- Never write into `/home/jessec/TFS-RUST`. Tests on real files work on copies in a temporary folder and check that the originals are unchanged. The finished editor writes exactly one file there: `<data>/editor/quests.json`. **Playing and checking write nothing at all.**
- No server files, or counts taken from them, in the repository, except the quest numbers and results this plan names.
- Files in `source/quest/` include no wxWidgets, OpenGL or `g_gui`. Only `map_quest_places` knows `Map`.
- Read only `clientVersion` and `mechanicsVersion` from `config.lua`. That file holds the database password, so its content never goes into a log, message or test output.
- What the editor cannot read is shown with its reason, file and line. It is never guessed and never dropped silently. A check that depends on it says "cannot tell".
- Every new `.h`/`.cpp` goes into `source/CMakeLists.txt`, and those of `source/quest/` also into `RME_QUEST_SOURCES` in `CMakeLists.txt`. Small tests: `rme_add_quest_test(name)`. Real tests stay in `tests/test_quest_real.cpp`, `test_npc_dialogue`, `test_quest_scripts`, tagged `[.][real]`.
- Code compiles with MSVC and GCC.
- All tests of step 1 stay as they are and stay green, unless a task names the change.
- After each task, update the handover in the same commit. Each `docs/` page has four parts and stays under 50 lines.
- "Run `test_x`" means `tools/arch/build.sh test_x && ctest --test-dir build-arch -R '^test_x$' --output-on-failure`. "Run the real tests" means `RME_TFS_DATA=/home/jessec/TFS-RUST/data RME_TFS_CLIENT_772=/home/jessec/Downloads/Tibia772 ctest --test-dir build-arch -R 'real' --output-on-failure`, with the two variables in the same command. Every task starts by writing its tests and seeing them fail.

## Review Focus

1. A name or door is changed, "Read again" is pressed or the version changes in the middle of playing: the book the game points to goes away. Playing ends first, nothing crashes. (Task 8, step 5)
2. You play into a dead end, because a script or a test is missing on the server: the window says what each step still needs, and "Undo" goes back. (Task 7, `says_what_is_missing`, `undo_goes_back`)
3. A number is set by Lua code inside an NPC file: the check must not claim that nothing sets it. (Task 5, `code_that_may_set_it_means_cannot_tell`)
4. The open map is not the map of the server, so half of the chests are missing: one finding with many places, not hundreds of lines. (Task 5, `chests_missing_on_the_map_are_one_finding`)
5. One quest is played for a very long time, such as Olrik's dice: possible steps do not vanish because a limit of the search is used up. (Task 7, `long_game_does_not_run_dry`)

---

## 1. Code audit and root cause

Measured on 24 December 2026 with throwaway code on the real files, removed again afterwards.

| Problem | Cause | Where |
|---|---|---|
| 35 steps of the Paradox Tower are "search stopped", though a player can do most of them | A `Move` ends at the first answer that changes a quest value, and the next one starts at the greeting. The Riddler sets 212 = 1 and asks on in the same talk. | `quest_moves.cpp`, `greet` |
| Steps a player could do at some point still say "not reached" | A walk never returns to a state it has seen. A wrong answer of the Riddler that leads back to such a state is therefore never made. | `quest_walk.cpp`, `WalkOnce` |
| 8.60 quests such as 12130 use up all 300 attempts after one or two walks | The search looks for ways to steps that nothing can open: 12130 = 26 is asked for, but nothing sets it | `quest_walk.cpp`, `WalkSearch` |
| The list "cannot be read" says the same sentence 14 times | `unreadable` keeps only the place, not the reason | `npc_dialogue.h:126`, `quest_scripts.h:78` |
| `questValue = INQUISITION_DONE` is unreadable | A name for a plain number at the top of the file is not looked up | `npc_dialogue.cpp`, `readExpr` |
| The teleporter that sets 259 to 0 is missing in its quest | Its number stands in a table of teleporters, `quest = {259, 0}` | `quest_scripts.cpp`, `readCode` |
| Numbers changed by Lua code in 8.60 NPC files (`cael.lua`, `chondur.lua` and others) are invisible | Only the answer tables of NPC files are read | `npc_dialogue.cpp` |

With the change of Tasks 1 and 4 in place, the throwaway code gave: the Paradox Tower keeps 5 steps without a way (`riddler.lua`) and has 30 that are "also possible"; the search for 12130 ends by itself; 12160, 15000 and the Paradox Tower still say "search stopped"; everything else in 7.72 stays as it was. All existing quest tests passed. Finding the possible steps took at most 0.033 s, so playing needs no background thread. All walks of one version take 2.3 s instead of 1.5 s.

What the checks will show, from the same run:

- 7.72: Kevin asks for 232 = 6, which nothing sets. Four doors can never open: 256 at 32644, 31615, 6; 252 at 32411, 32170, 6 and 32408, 32172, 6; 47 at 32542, 32143, 7. Every quest chest has its entry and the other way round.
- 8.60: many more, because the mission scripts of newer quests are not in the server yet. "A needed item nobody gives" would name most items, since they come from monsters. It is therefore one hint per quest, at the very end.

## 2. Architecture: option A and option B

**Option A, targeted.** Extend what step 1 built: an open talk travels from move to move, one new file knows the possible values, one the checks, one the game. The window gets a bar above the flow and one list of findings.

**Option B, deep rewrite.** Search all states of a quest at once (a graph of states) instead of single walks. Order, checks and playing would all read from it, and "not reached" would be a proof.
Weak point: the number of states explodes. Postman alone has 25 numbers, and an unlimited talk already needs limits today. The approved order of the boxes would have to be proven again.

**Recommended: A.** The proof B would give comes cheaply from the possible values (Task 4): a step whose number never gets the value cannot be reached, whatever the player does.

**Where things go in the window**
- *Play:* a bar above the flow with "Play", and while playing "Undo", "Start again", "Stop" and a line saying how many steps are done. The flow stays the same picture: possible boxes get an accent border and the word "possible", done ones say "done" or "done ×3", the others are dimmed. The panel on the right shows the results you can choose and the button "Do this step". A double click or Enter does it too.
- *Findings:* the button "N places cannot be read..." becomes "N findings...". It opens one list with everything: problems first, then "cannot tell", "cannot be read", hints. From a line you go to the map, the file or the quest.

**Order of the parts:** Riddler, reading, reasons, values, checks and their list, then playing. Playing comes last because it needs the open talk and is wrong wherever reading is wrong.

**Left out on purpose:** setting a quest number by hand while playing (to skip a gap); reading what monsters drop and shops sell, for the item hint; following the loop that fills Henricus' reward list (he stays first among what cannot be read); action ids of scripts, other than quest chests, that are not on the map; chests that are named by a position instead of an action id; "an entry without its door" from rule 6 of the spec, because the server has no entries for doors: the door itself holds its number.

### File map

| New file | Responsibility |
|---|---|
| `source/quest/quest_values.{h,cpp}` | Which values a quest number can have, and which steps are out of reach |
| `source/quest/quest_checks.{h,cpp}` | Findings |
| `source/quest/quest_play.{h,cpp}` | The game: possible steps, doing, undo |
| `source/ui/quests/quest_findings_dialog.{h,cpp}` | The list of findings |
| `source/ui/quests/quest_play_bar.{h,cpp}` | The bar above the flow |
| `tests/test_quest_values.cpp`, `test_quest_checks.cpp`, `test_quest_play.cpp` | Their tests |

## 3. Unit testing strategy

Every decision is tested in Catch2 with small invented servers (`tests/support/quest_samples.h`, `walked.h`). The strongest test uses the real files: every walk of every quest can be played, move by move. The window itself is tried by hand on a copy of the server (Tasks 6 and 8).

## 4. Target and compatibility

Windows, Linux, no change of the map format, no change on the server, nothing new in `quests.json`. Editor only; the menu entry stays where it is.

---

### Task 1: Talks that go on after a step

**Files:** Modify `source/quest/quest_moves.{h,cpp}`, `quest_walk.{h,cpp}`, `quest_flow.cpp`, `quest_words.cpp`. Test `tests/test_quest_walk.cpp`, `test_quest_flow.cpp`, `test_quest_words.cpp`, `test_quest_real.cpp`.

**Interfaces:**
```cpp
/// A conversation the NPC has not ended.
struct OpenTalk { size_t speaker = 0; Session session; auto operator<=>(const OpenTalk&) const = default; };
struct Move { /* as before */
	/// `said` goes on in the talk of the move before it, without a greeting.
	bool goes_on = false;
	std::optional<OpenTalk> talk;	// open after it
};
std::vector<Move> MoveFinder::find(const PlayState& state, const Given& given, const std::optional<OpenTalk>& talk = {});

struct QuestWalks { /* as before */
	/// Steps outside every walk that a player can do during one of them. Not in `not_reached`.
	std::map<uint32_t, Move> also_possible;
};
```

- `find` first looks for moves from the greeting, exactly as today. What it remembers for an open talk is kept by state, speaker and `Session`. Then it searches on from the open talk and adds only moves whose step and state afterwards no other move has. So every text of step 1 stays the same. The search loop of `greet` becomes a function of its own that both use, with the limits of today.
- `WalkOnce` hands `talk` from move to move. A move without an open talk closes it.
- Every move that `find` offers during a kept walk is remembered, the first one per step. In the search, steps that were never offered come first, so that they get the attempts.
- `BuildFlow`: a lane "also possible" with `ordered = false`, before the lane "not reached". Its boxes have line and effect and count as reached. `DescribeStep` says "also possible" instead of "not reached".
- `SaidText` of a move that goes on: "go on: test, yes".

- [ ] **Step 1: Tests.**

| Test | Input | Expected |
|---|---|---|
| `talk_goes_on_after_a_step` | `hi`; "quest" sets 212 = 1 and topic 1; topic 1 + "red" sets 212 = 2 | one walk with both steps; the second move has `said == {"red"}` and `goes_on` |
| `greeting_is_preferred` | as above, but "red" needs no topic | the second move starts with "hi", `goes_on` is false |
| `idle_closes_the_talk` | first answer also has `idle` | the second step is not reached |
| `another_step_closes_the_talk` | "quest" also needs 212 = 0; Olrik needs 212 = 1 and sets 213 = 1; "red" also needs 213 = 1 | "red" is not reached |
| `wrong_answer_is_also_possible` | "a" (needs 212 = 0) sets 212 = 1; "quest" (needs 1) sets 2 and topic 1; topic 1 + "red" sets 3; topic 1 + "blue" sets 1 | one walk a, quest, red; "blue" in `also_possible`, not in `not_reached` |
| `also_possible_has_its_own_lane` (flow) | the same | lanes "", "also possible"; box with line and effect, `reached` |
| `going_on_is_said` (words) | the same | "go on: red" |
| `riddler_talks_on` (real, 7.72) | numbers 1, 41, 42, 43 joined by a `Corrections` in the test | at least 30 also possible, at most 5 not reached, all of those in `npc/scripts/riddler.lua` |

- [ ] **Step 2: Implement. Run `test_quest_walk`, `test_quest_flow`, `test_quest_words`, then the real tests.** Expected: PASS, those of step 1 unchanged.
- [ ] **Step 3: Compare `build-arch/quest-report/772.txt` before and after.** Expected: apart from the Riddler, only lanes "also possible" are new. Name every other difference in the handover.
- [ ] **Step 4: Commit** `feat(quest): go on in a talk after a step`.

### Task 2: Named numbers and teleporter tables

**Files:** Modify `source/quest/npc_dialogue.cpp`, `quest_scripts.cpp`. Test `tests/test_npc_dialogue.cpp`, `test_quest_scripts.cpp`, `test_quest_real.cpp`.

No interface changes. Rules:

- *Named numbers, NPC files.* `local NAME = 8200` at the top level, with a plain whole number, one declaration and no other assignment anywhere in the file. Wherever `readExpr` finds only this name, it reads the number.
- *Teleporter tables, scripts.* A top-level local table whose keys are calls with three whole numbers, `[key(33178, 32664, 15)] = {...}`, and a statement `X:setStorageValue(V.FIELD[1], V.FIELD[2])`. For each entry whose `FIELD` is a list of two whole numbers there is one `ScriptBranch`: `at` from the key, `sets` from the list, the triggers of the functions registered in the file, `where` the entry. The statement is then no longer unreadable. If no entry fits, it stays unreadable as today.
- `FIELD` can have any name. Two tables in one file that both have the field: unreadable, because nobody knows which one is meant.

- [ ] **Step 1: Tests.**

| Test | Expected |
|---|---|
| `named_number_is_read` | `local DONE = 8200` and `questValue = DONE` give 8200 and nothing unreadable |
| `changed_name_is_not_a_number` | with `DONE = 8201` later in the file, or in a function: unreadable |
| `teleporter_sets_a_number` | the example above with 259 and 0: one branch at 33178, 32664, 15 that sets 259 to 0, stepped on; the line of the entry |
| `teleporter_without_a_number` | entries without the field give no branch |
| `field_in_two_tables_is_unreadable` | listed, no branch |
| `teleporter_belongs_to_its_quest` (real, 7.72) | `QuestOf(book, 259)` has a step with that place |

- [ ] **Step 2: Implement. Run both tests and the real tests.** Two tests of step 1 change:
  - `code_in_a_rule_is_listed`: `questValue = DONE` and `rhs = DONE` are now 8200, and only `give` in line 8 stays unreadable.
  - `scripts_are_accounted_for`: a call `setStorageValue(NAME.FIELD[1], NAME.FIELD[2])` also counts as accounted for when the same file has a branch whose place is a table entry, without a `setStorageValue` inside it. Such branches are left out where the test counts the calls of a branch.
- [ ] **Step 3: Commit** `feat(quest): read named numbers and teleporter tables`.

### Task 3: Why something cannot be read

**Files:** Modify `source/quest/server_files.h`, `npc_dialogue.{h,cpp}`, `quest_scripts.{h,cpp}`, `quest_words.{h,cpp}`. Test `tests/test_npc_dialogue.cpp`, `test_quest_scripts.cpp`, `test_quest_words.cpp`.

**Interfaces:**
```cpp
// server_files.h
struct Unread {
	enum class Kind : uint8_t { Price, Value, Condition, Action, Answers, SharedAnswers, Number, AfterCondition };
	SourceRef where;
	Kind kind = Kind::Value;
	/// A quest value is part of it, or may be.
	bool hides_quest = false;
};
/// Code outside the answers or arms that sets a quest number. Without a value: it is computed.
struct UnreadSet { uint32_t number = 0; std::optional<int64_t> value; SourceRef where; };
// NpcScript::unreadable and ScriptSet::unreadable become std::vector<Unread>.
// NpcSet and ScriptSet get std::vector<UnreadSet> unread_sets.
// quest_words.h, instead of the list of strings:
struct ReadingGap { StepSource source; std::string text; bool hides_quest = false; };
[[nodiscard]] std::vector<ReadingGap> ReadingGaps(const QuestBook& book);
```

| Kind | Text |
|---|---|
| Price: value of `set` for `price`, or money | "the price is calculated" |
| Value: any other value | "a value is calculated" |
| Condition | "a condition cannot be read" |
| Action, also `actions = give` | "what the answer does cannot be read" |
| Answers: code instead of or around a list of rules | "answers are made by a function" |
| SharedAnswers: catalog that is not there | "the shared answers are missing" |
| Number: computed number of a quest value | "the quest number is calculated" |
| AfterCondition: a set after an unread condition | "it depends on a condition that cannot be read" |

- `hides_quest`: the unread piece itself contains `questValue`, `setQuestValue`, `getStorageValue` or `setStorageValue`; or it names something, and a statement that **defines or changes that name** contains one of these words. The dialogue itself does not count, nor `NpcAppendRules(...)`: it is one statement with every rule in it, and would make each blessing price suspicious. `Number` and `AfterCondition` hide one when they set a value; a script that only reads (`ceremonial_mask.lua`) does not.
- *May set* a value: an `Unread` of the kind Action, Answers, SharedAnswers or Number with `hides_quest`. Never Price, Value or Condition, and not AfterCondition, whose number is known and stands in its branch.
- Lua code of an NPC file, outside the answers: `setStorageValue(NUMBER, ...)` with a plain number gives an `UnreadSet`. With a computed number (`tereban.lua`, `curos.lua`) it gives an `Unread` of the kind Number that hides a quest value.
- For each `Unread` that may set a number nobody can name, `unread_sets` gets one entry without a value for every whole number from 1 to 4294967295 in that file.
- `ReadingGaps`: files with a mistake first, then those that hide a quest value, then the others; inside each by file and line. The text of the others ends with ", no quest value in it".

- [ ] **Step 1: Tests:** `price_is_calculated` (`value = blessingPrice(200, 2000, 20000)`: Price, hides nothing), `reward_list_filled_by_a_loop` (Henricus: Action, hides a quest value; `unread_sets` holds 101 to 105), `answers_made_by_a_function` (Ruprecht, without and with a quest value in the function), `missing_shared_answers`, `number_is_calculated` (setting hides one; only reading does not), `code_in_an_npc_file_sets_a_number` (literal value; computed value has none; computed number is listed), `price_beside_quest_answers_hides_nothing` (the price of a blessing in a dialogue that also has `setQuestValue`), `gaps_say_why_and_come_in_order`. `gaps_name_file_and_line` is adapted to the new type, and the exact list in the real test `every_npc_file_is_read` gets the files with a computed number.
- [ ] **Step 2: Implement.** `QuestWindow` shows `source`, `text` in its list dialog until Task 6. Run the three tests and the real tests.
- [ ] **Step 3: Look at the 8.60 list in the report.** Expected: Henricus' reward list comes before the prices of Edala, Eremo, Humphrey, Norf and Pydar, Ruprecht and `ceremonial_mask.lua`.
- [ ] **Step 4: Commit** `feat(quest): say why something cannot be read`.

### Task 4: Which values a number can have

**Files:** Create `source/quest/quest_values.{h,cpp}`, `tests/test_quest_values.cpp`. Modify `source/quest/quest_walk.cpp`, `quest_words.cpp`. Test also `tests/test_quest_walk.cpp`.

**Interfaces:**
```cpp
enum class Possible : uint8_t { Yes, No, CannotTell };
class QuestValues {
public:
	explicit QuestValues(const QuestBook& book);
	/// `not_set`: 0 for NPCs and doors, -1 for scripts and chests.
	[[nodiscard]] Possible canHold(const NumberTest& test, int64_t not_set) const;
	/// By a step or by code that cannot be read.
	[[nodiscard]] bool isSet(uint32_t number) const;
	/// Those that are known, `not_set` left out.
	[[nodiscard]] std::set<int64_t> known(uint32_t number) const;
};
/// Steps of the quest that no player can do, because a number of this quest never gets the value they need.
[[nodiscard]] std::set<uint32_t> StepsOutOfReach(const QuestBook& book, const Quest& quest);
```

- An NPC answer that computes a value from readable parts (a counter such as 234 + 1): every value is possible, `Yes`. An answer whose value is not readable (`IsReadable`), a script that computes one, or an `UnreadSet` without a value: `CannotTell` unless a known value fits. An `UnreadSet` with a value counts as known.
- `StepsOutOfReach` starts with all steps of other quests, all `unread_sets` and "not set", and adds steps of the quest whose `needs` and `needs_before` can each hold, until nothing is added. What is left is out of reach. A test that `CannotTell` counts as possible. A number that no step of the quest sets is left aside, because it can be given first ("needs first"); without this rule `branch_with_the_same_needs_says_or` fails.
- `WalkSearch` makes no attempts for these steps. They stay in `not_reached` and are also listed in the new `std::set<uint32_t> QuestWalks::out_of_reach`; `complete` no longer suffers from them.
- They are always labelled "not reached", also when the search stopped; only the others are then "search stopped". `DescribeStep` says "not reached" and, as the next line, why: "nobody can get here: 12130 never becomes 26", or for a step behind such a one "nobody can get here: a step before it is out of reach".
- Two tests of step 1 change, because their step (232 = 6) is out of reach: `unreached_is_last` and `unreached_step_says_so` expect "not reached" also with `complete == false`, the second one the new line as well. "search stopped" is tested with a step that needs 232 = 1, which is set, but whose topic an `idle` closes before.

- [ ] **Step 1: Tests.**

| Test | Expected |
|---|---|
| `only_values_that_are_set` | 232 set to 1: `= 1` Yes, `= 6` No, `= 0` Yes, `> 1` No |
| `not_set_counts` | nothing sets 5: for NPCs `= 0` Yes and `= -1` No; for scripts the other way round |
| `counter_can_have_every_value` | NPC sets 234 to 234 + 1: `>= 20` Yes |
| `script_that_computes` | `= 6` CannotTell |
| `unread_value_of_an_answer` | `value = price(3)`: `= 6` CannotTell |
| `code_in_an_npc_file` | `setStorageValue(5, 6)`: `= 6` Yes, `= 7` No; with a computed value `= 7` CannotTell |
| `out_of_reach_spreads` | A sets 1, B needs 2 and sets 3, C needs 3: B and C |
| `number_from_outside_is_left_aside` | B needs 327 = 1, which no step of the quest sets: empty |
| `out_of_reach_costs_no_attempts` (walk) | a quest with 40 answers behind a value nobody sets: `complete` is true, all 40 in `not_reached` |

- [ ] **Step 2: Implement. Run `test_quest_values`, `test_quest_walk`, `test_quest_flow`, `test_quest_words` and the real tests.**
- [ ] **Step 3: Commit** `feat(quest): know which values a quest number can have`.

### Task 5: The checks

**Files:** Create `source/quest/quest_checks.{h,cpp}`, `tests/test_quest_checks.cpp`. Modify `source/quest/quest_scripts.{h,cpp}`, `tests/test_quest_real.cpp`.

**Interfaces:**
```cpp
// ScriptSet: every action id a script names with a plain number, registered or compared, with or without a quest value.
std::set<uint32_t> action_ids;

struct Finding {
	/// In the order of the list.
	enum class Kind : uint8_t { NeverTrue, NeverSet, ChestWithoutEntry, EntryWithoutChest, CannotTell, NoWayFound, NobodyGives };
	struct Place { std::string what; std::optional<StepSource> source; std::optional<Position> at; };
	Kind kind = Kind::NeverTrue;
	/// For NeverTrue, NeverSet and CannotTell.
	std::optional<NumberTest> test;
	std::set<int64_t> known;
	/// For NobodyGives.
	std::vector<uint32_t> items;
	/// A number of the quest it belongs to.
	std::optional<uint32_t> quest;
	std::vector<Place> places;
};
/// Everything that needs no walk. Can run in the background.
[[nodiscard]] std::vector<Finding> CheckBook(const QuestBook& book);
/// What the walks of one quest add.
[[nodiscard]] std::optional<Finding> CheckWalks(const QuestBook& book, const Quest& quest, const QuestWalks& walks);
[[nodiscard]] std::string FindingText(const Finding& finding, const ItemName& item_name);
```

| Kind | When | Text |
|---|---|---|
| NeverTrue | a test of **any** rule (`FactsOfRules`), arm of a script or door, where `canHold` is `No` and something sets the number | "232 = 6 is never true: 232 only gets 0 and 1" |
| NeverSet | the same, but nothing sets the number; one finding per number | "252 is asked for, but nothing sets it" |
| ChestWithoutEntry | item on the map with an action id from 1000 to 2000, the ones the server keeps for quest chests, that is in no chest table and not in `ScriptSet::action_ids`; one finding | "chests on the map without an entry" |
| EntryWithoutChest | entry of a chest table whose action id is not on the map; one finding | "entries without a chest on the map" |
| CannotTell | `canHold` is `CannotTell` | "cannot tell whether 12141 = 11 can be true: code sets the number" |
| NoWayFound | per quest: steps in `not_reached` that are not in `out_of_reach` | "no way found to 2 steps", and when `complete` is false "no way found to 5 steps, the search stopped" |
| NobodyGives | per quest: items a step needs and no NPC, chest or script gives | "maybe from monsters or shops: voodoo doll, cookbook" |

- Kevin's test for 232 = 6 belongs to a rule that is no step, so the checks look at all rules. One place per file and line: a shared answer counts once.
- The same test at several places is one finding. A door with value 0 is open from the start and never a finding.
- A file with a mistake may hold a chest table. Then ChestWithoutEntry has the kind CannotTell and the text "cannot tell whether these chests have an entry: a script has a mistake".
- NoWayFound is no proof, so it never says "nobody can": a value may come from code the pretend player cannot run, or the search did not try the right order. The list shows it under "Cannot tell".
- Steps out of reach are not listed again: the finding about the number that never gets its value is the cause.

- [ ] **Step 1: Tests:** `asked_for_a_value_nobody_sets`, `asked_but_never_set`, `rule_that_is_no_step_is_checked`, `door_that_never_opens`, `door_with_zero_is_fine`, `shared_answer_is_one_place`, `chests_missing_on_the_map_are_one_finding`, `chest_on_the_map_without_an_entry` (999 and 2001 are none; one that starts a script is none), `broken_script_means_cannot_tell`, `code_that_may_set_it_means_cannot_tell`, `no_way_found_is_no_mistake` (a script sets 40 to a computed value and Kevin needs 40 = 1; and a free chest for 213 that must be opened before "quest" changes 212, so that "red" in the same talk is possible: both NoWayFound), `stopped_search_is_said`, `consequences_are_not_listed`, `item_nobody_gives_is_one_hint_per_quest`, `findings_have_texts` (each text of the table).
- [ ] **Step 2: Real test `finds_the_known_mistakes` (7.72):** NeverTrue 232 = 6 in `npc/scripts/kevin.lua`; NeverSet 252, 256 and 47 with the four doors of section 1; no ChestWithoutEntry, no EntryWithoutChest. The report gets a chapter "Findings" for both versions.
- [ ] **Step 3: Implement. Run `test_quest_checks` and the real tests.**
- [ ] **Step 4: Look at 8.60 in the report** and compare five findings by hand with the files, one of them a CannotTell. A wrong one is a bug of this task. Write the result into the handover, without counts.
- [ ] **Step 5: Commit** `feat(quest): check the quests for mistakes`.

### Task 6: The list of findings

**Files:** Create `source/ui/quests/quest_findings_dialog.{h,cpp}`. Modify `source/quest/quest_loader.{h,cpp}`, `source/quest/quest_checks.{h,cpp}`, `source/ui/quests/quest_window.{h,cpp}`, `docs/ui/quest-window.md`. Test `tests/test_quest_loader.cpp`, `test_quest_checks.cpp`.

**Interfaces:**
```cpp
/// QuestLoader: of CheckBook, there together with the book. Empty before.
[[nodiscard]] const std::vector<Finding>& findings() const;

// quest_checks.h: what the window shows, one line per place.
struct FindingLine { std::string text; std::string where; std::optional<StepSource> source; std::optional<Position> at; std::optional<uint32_t> quest; };
struct FindingGroup { std::string title; std::vector<FindingLine> lines; };
/// "Mistakes", "Cannot tell" (with NoWayFound), "Cannot be read", "Hints". Groups without lines are left out.
[[nodiscard]] std::vector<FindingGroup>
GroupFindings(const QuestBook& book, std::span<const Finding> findings, std::span<const ReadingGap> gaps, const ItemName& item_name);

class QuestFindingsDialog : public wxDialog {
public:
	explicit QuestFindingsDialog(wxWindow* parent);
	void ShowFindings(std::vector<rme::quest::FindingGroup> groups);
	std::function<void(const Position&)> on_jump;
	std::function<void(const rme::quest::StepSource&)> on_open_file;
	std::function<void(uint32_t number)> on_show_quest;
};
```

- "Cannot be read" keeps the order of Task 3. A place "where" is file and line, or the position on the map.
- The list is a `NanoVGTableCtrl` with groups, "Hints" folded at the start, a search box, and the buttons "Go to map", "Open file" and "Show quest", enabled when the line has them. The dialog is not modal, belongs to the quest window and is made once.
- The button on the left says "N findings..." with the lines outside "Hints". It replaces `gaps_button_`. While quests are still being walked it says "N findings so far...". It is filled again when the book is read or grouped again, and once at the end of the walks.
- `openFile` and `jumpTo` of the window become functions that take the file and the position, so that both callers share them.

- [ ] **Step 1: Tests:** `groups_stand_in_order`, `one_line_per_place`, `group_without_lines_is_left_out` (checks); `findings_come_with_the_book`, `findings_are_new_after_a_correction` (loader).
- [ ] **Step 2: Implement. Run `test_quest_checks`, `test_quest_loader`, and build `rme`.**
- [ ] **Step 3: Try it** on Xvfb with a copy of `data` and `config.lua`: 7.72 and 8.60, jump to the door 32644, 31615, 6, "Show quest", "Open file", search, light and dark, "Read again" and closing the quest window with the list open. Save screenshots.
- [ ] **Step 4: Update `docs/ui/quest-window.md`. Commit** `feat(quest): list the findings in the quest window`.

### Task 7: The game

**Files:** Create `source/quest/quest_play.{h,cpp}`, `tests/test_quest_play.cpp`. Modify `source/quest/quest_flow.{h,cpp}`, `quest_words.{h,cpp}`. Test also `tests/test_quest_flow.cpp`, `test_quest_real.cpp`.

**Interfaces:**
```cpp
/// What a step still lacks.
struct Missing { std::vector<NumberTest> numbers; std::vector<ChestItem> items; std::vector<uint32_t> too_many; std::optional<uint32_t> door; bool script = false; [[nodiscard]] bool empty() const; };

/// The book and the quest must live as long as this.
class QuestPlay {
public:
	QuestPlay(const QuestBook& book, const Quest& quest, Given given);
	/// One for each step and result, those that begin with a greeting first.
	[[nodiscard]] const std::vector<Move>& possible() const;
	/// False: a talk had too many ways, so a step may be missing.
	[[nodiscard]] bool isComplete() const;
	void make(size_t index);
	/// False when nothing was done.
	bool undo();
	void restart();
	[[nodiscard]] const PlayState& state() const;
	[[nodiscard]] size_t movesMade() const;
	[[nodiscard]] uint32_t timesDone(uint32_t step) const;
	[[nodiscard]] Missing missingFor(uint32_t step) const;
};
/// What can be true from the start: nothing given first, then what the walks needed first.
[[nodiscard]] std::vector<Given> StartsOf(const QuestWalks& walks);

// quest_words.h
[[nodiscard]] std::string MissingText(const QuestBook& book, const Missing& missing, const PlayState& state, const ItemName& item_name);	// "needs 232 = 6, now 1; needs present"
[[nodiscard]] std::string ResultText(const Move& move, const ItemName& item_name);	// "235: 0 → 7, gives present"
[[nodiscard]] std::vector<std::string> StateLines(const PlayState& state, const Given& given, const ItemName& item_name);	// "227 = 3", "has present"

// quest_flow.h
enum class PlayMark : uint8_t { None, Possible, Done, Waiting };	// new in FlowBox: mark, and uint32_t done = 0
void MarkFlow(std::span<FlowRow> rows, const QuestPlay& play);
```

- It uses `MoveFinder::find` with the open talk of the last move, so it follows the rules of the walks. Two moves with the same step and the same state afterwards are one, the first.
- `undo` goes back to the state and the open talk before the last move, as often as moves were made.
- When `MoveFinder::isExhausted()` is true, `QuestPlay` makes a new finder and asks once more.
- `Possible` wins over `Done`; `done` counts in both cases. The other steps are `Waiting`.
- `missingFor` compares `needs`, `needs_before`, items, `lacks_items` and the door with the state. Numbers that are not set count as 0, for scripts and chests as -1. `script` is true when the step is uncertain: "see script". When nothing is missing and the step is still not possible, `MissingText` says "not possible now: it depends on the talk, on the player, or is already done".

- [ ] **Step 1: Tests.**

| Test | Expected |
|---|---|
| `plays_a_quest_to_its_end` | three steps in a row: each time exactly one is possible; at the end the state of the walk |
| `you_choose_the_result` | dice from 1 to 3: three moves of one step; choosing 2 gives 2 |
| `you_choose_the_side` | two steps that exclude each other: both possible, after one the other is not, and `missingFor` says why |
| `item_must_be_received_first` | handing over is not possible, `missingFor` names the item; possible after the chest; gone afterwards |
| `door_guards_the_chest_while_playing` | the chest is possible only when the number of the door is reached |
| `talk_goes_on_while_playing` | the Riddler example of Task 1; after another step the talk is closed |
| `undo_goes_back` | state, possible steps and times done as before; the open talk too; false at the start |
| `restart_is_like_new` | the same possible steps as at the start |
| `starts_with_what_was_given` | `StartsOf` gives nothing first, then "327 = 1"; with it the step is possible |
| `says_what_is_missing` | "needs 232 = 6, now 1"; for an answer that needs an open talk, and for a chest already opened, the sentence above |
| `long_game_does_not_run_dry` | the six dice of `many_chances_end`, which cost 50,000 answers in every new state, at the same NPC as a counter step whose rule comes first; both ask 40 = 0, so they are one quest. After 25 times the counter step is still possible. Without the new finder the test fails |
| `boxes_are_marked` (flow) | possible, done ×2, waiting; the same step in two lanes has the same mark |
| `every_walk_can_be_played` (real, both versions) | for every walk of every quest: each move is among `possible()` with the same step, chances and state afterwards |
| `postman_can_be_played` (real, 7.72) | nothing given: 250 = 5 is reached by playing the first walk |

- [ ] **Step 2: Implement. Run `test_quest_play`, `test_quest_flow`, `test_quest_words` and the real tests.**
- [ ] **Step 3: Commit** `feat(quest): play a quest as a pretend player`.

### Task 8: Playing in the window

**Files:** Create `source/ui/quests/quest_play_bar.{h,cpp}`. Modify `source/ui/quests/quest_window.{h,cpp}`, `quest_flow_canvas.{h,cpp}`, `quest_step_panel.{h,cpp}`, `docs/ui/quest-window.md`, `docs/editor/reading-server-files.md`.

**Interfaces:**
```cpp
class QuestPlayBar : public wxPanel {
public:
	explicit QuestPlayBar(wxWindow* parent);
	void ShowReady(std::vector<std::string> starts);	// "Play"; a choice of starts when there are several
	void ShowPlaying(const std::string& status, bool can_undo);
	void ShowNothing();	// no quest, or not walked yet
	std::function<void(size_t start)> on_play;
	std::function<void()> on_undo, on_restart, on_stop;
};
// QuestFlowCanvas: new marks, same place and selection.
void UpdateFlow(std::vector<rme::quest::FlowRow> rows);
// QuestStepPanel: while playing, below the text. `missing` instead of the button when there are no results.
void ShowPlay(std::vector<std::string> results, const std::string& missing);
void HidePlay();
std::function<void(size_t result)> on_make;
```

- [ ] **Step 1: The bar.** Above the flow. Starts are named by `GivenText`, the first one "from the beginning". Status: "3 steps done, 2 possible"; with nothing possible "3 steps done. Nothing more is possible."; when `isComplete()` is false, " There may be more, the search stopped." is added.
- [ ] **Step 2: The flow.** Possible: accent border and the word "possible". Done: "done", "done ×3". Waiting: dimmed. Words and border, never colour alone. After each step the picture stays where it is, and the selected box stays selected.
- [ ] **Step 3: The panel.** Text of the step as before, then a choice of results when there are several, and "Do this step". A step that waits shows `MissingText`. Without a selected box it shows `StateLines`. Double click and Enter do the step when it has one result; with several they put the focus on the choice. Outside of playing they go to the map as today.
- [ ] **Step 4: Keys.** Ctrl+Z is "Undo" while playing. Escape ends playing first, and closes the window the second time.
- [ ] **Step 5: End of playing.** `forgetBook`, `selectQuest` and `DetachEditor` drop the `QuestPlay` before the book goes away. News of other quests that are still being walked do not disturb the game.
- [ ] **Step 6: Try it** on Xvfb with a copy of the server: Postman from the beginning with bones and dice; a Djinn side, undone, then the other; the Riddler, with a wrong answer and on again; The Explorer Society with its start; a quest of 8.60 that ends in a gap; renaming, hiding, "Read again", another version, another quest and closing the tab, each while playing; light and dark; 880 and 1340 wide. Check that no file of the copy has changed. Save screenshots for the user.
- [ ] **Step 7: Update both pages in `docs/`.**
- [ ] **Step 8: Run everything.** `tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure`, once without and once with the two folders. Expected: `100% tests passed`. `git -C /home/jessec/TFS-RUST status --short` is the same as before.
- [ ] **Step 9: Commit** `feat(quest): play quests in the quest window`. Then one fresh read-only reviewer checks the whole of step 2 against this plan and `AGENTS.md` section 3.8.

## What cannot be checked here

The Windows build, a real desktop with scaling above 100 %, and "Open file" with a real program. Whether a finding is a mistake or on purpose is for the owner of the server to say. The game follows the rules of the server as step 1 read them; the proof against the running server belongs to step 3.
