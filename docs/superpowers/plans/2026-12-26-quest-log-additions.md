# Quest Log Additions Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The editor reads, checks, edits and writes the three additions to the quest log of a quest file (`starts` may be missing, `one_completes`, `{name}` in a text), and shows the log while a quest is played.

**Architecture:** `QuestLog::starts` becomes an `std::optional`, and `one_completes` a `bool` beside it. Everything about `{name}` (finding, counting, renaming, filling in) lives in one new file without wxWidgets, `log_text`. A second new file, `played_log`, works out what the quest log of a player says for the numbers of a game.

**Tech Stack:** C++23, Catch2 v3, wxWidgets 3.4.

**Spec:** `docs/860/QUEST_LOG_EDITOR_TASK.md` in `/home/jessec/TFS-RUST-private` (called "the task" here). Private: do not copy it into this repository.

**Status:** Option B was chosen and is built (2026-12-26), except for the last look at the committed files of the server: its side was not committed yet, so a copy of its working tree was used.

## Global Constraints

- Branch `feature/quest-log-additions`, cut from `feature/quest-outfit-and-counting`. Commit only when the owner says so, never push without asking.
- `/home/jessec/TFS-RUST-private` is read only (`GIT_OPTIONAL_LOCKS=0`). The window is tried on a copy. No server content in this repository.
- When this plan was written the server side was not committed, and its full check was still running. Before Task 1: read the task and `quest_files/parse.rs` again, compare with this plan, and note the commit here.
- Words of the mistakes: `"x" is neither in "numbers" nor in "uses"` and `a "{" in a text of the log needs a "}"`, both at the line of the text.
- A text has at most 199 characters. Each `{name}` counts as 10. The most characters of names do not change.
- Order when writing: `starts` (if there), `one_completes = true` (only when true), `missions`.
- Documents under `docs/editor/` stay at or under 50 lines each.

## Review Focus

1. A log without `starts` must not get one by opening, checking, undoing or saving.
2. Renaming a number must not change plain text that looks alike, and must never leave a `{name}` that means nothing or something else.
3. A text with a lone `{`, or an unknown name, can still be mended in the window: nothing crashes, and the characters left stay right while typing.
4. Playing: a number never set, or below 0, shows as 0 and starts no mission. Numbers above the last text keep the mission completed.
5. Quests that have no log, or whose log is in a script, look as they do today.

## 1. Code Audit & Root Cause

- `QuestReader::readLog` (`quest_file.cpp:517`) needs `starts` and refuses unknown fields, so the editor leaves out the three new files. The server had them in its working tree on 2026-12-26: `factions.lua`, `the_pits_of_inferno.lua`, `the_ultimate_challenges.lua`.
- `QuestLog::starts` (`quest_file.h:187`) is a plain pair. Number 0 already means "not filled in", so it cannot also mean "missing". It has to be an optional.
- `visitNumbers` (`quest_edits.cpp`) visits numbers, but `{name}` holds a **name**. Changing a number therefore needs nothing. Renaming (`WithNumberNamed`) and removing (`WithoutNumber`) would both break texts without a word.
- A name in a file can hold a `}` (`["a}b"]`), and `{a}b}` would mean `a`. So such a name cannot be used in a text, and a number that is used in one must not get such a name.
- `addText` in `quest_field_editors.cpp` counts characters itself. A `{name}` would count by its length and not as 10, so "Characters left" would disagree with the mistake.
- `WithLog` gives a new log `starts = { first number, 1 }`. The task says not to invent one.
- **Nothing in the editor shows the quest log of a player today.** `StateLines` lists bare numbers while playing, and the text of a step quotes the log text for a value that it sets. So "use `one_completes` wherever the editor plays a quest" and "show the value" have no place yet. This is what options A and B differ in.
- Not changed by this: which mission a step belongs to (`quest_missions`), the walks, the findings of script logs.
- By the way, not part of this plan: the server's guide lists the `{` message among the warnings, while its code reports a mistake. To be told to the server side.

## 2. Proposed Architecture

### Option A (Targeted): the fields only

Tasks 1, 2, 3, 4A and 5. The three files open, can be edited and are saved. While playing, the text of a step fills in its `{name}`s, and `one_completes` can be seen in the form only.

### Option B (with the log while playing) — recommended

Tasks 1, 2, 3, 4B and 5: while playing, the right side shows the quest log of the player as the client does. It stands below their numbers when no step is selected, and below the text of the step when one is, because the step stays selected after "Do this step":

```
The player now:
87400 = 2
87401 = 10

Quest log: The Ultimate Challenges
The Demon Oak: Strike each point ... Hits: bird 10, left ball 0, ...
```

A finished mission has "(completed)" behind its name, as in the game, and so has the quest. That is the only place where `one_completes` and a missing `starts` can be tried out, and it needs one pure function and a few lines in the window. The text of a step then stays as written, with `{bird}`, since the log below it has the value.

Neither option needs a rewrite of the subsystem: reading, editing and playing each have the place where this belongs.

### Decisions

- **Form of the log:** "Listed" is a choice, "with its first mission" or "from a value on". The second shows the number and value below it. "Completed" is a check box, "with any one of its missions".
- **A new log has no `starts`.** Its first mission starts with value 1 of the same number, so it is listed at the same moment as today.
- **The hint of "Texts"** says that `{name}` shows the value of a quest number. No button that inserts one.
- **`{name}` in the search, the step texts and the tree** stays as written (with option A the step texts are filled in while playing).

## 3. Files

| File | What |
|---|---|
| `source/quest/log_text.{h,cpp}` (new) | everything about `{name}` in a text |
| `source/quest/played_log.{h,cpp}` (new, Task 4B) | what the quest log says for a player |
| `source/quest/quest_file.{h,cpp}` | `optional` start, `one_completes`, mistakes of `{name}` |
| `source/quest/quest_file_writer.cpp` | writing both |
| `source/quest/quest_edits.cpp` | rename, remove, new log |
| `source/quest/quest_form.{h,cpp}`, `quest_draft_checks.cpp` | `FieldId::OneCompletes`, the hint, the names of the fields |
| `source/ui/quests/quest_field_editors.{h,cpp}` | the choice for `starts`, characters left |
| `source/quest/quest_words.{h,cpp}`, `source/ui/quests/quest_window.{h,cpp}` (4A or 4B) | lines of the log, or the filled texts of a step |
| `source/quest/quest_file_words.{h,cpp}` (4A) | the filled texts of a step |
| `tests/test_log_text.cpp`, `tests/test_played_log.cpp` (new) and the tests of the files above | |
| `CMakeLists.txt`, `source/CMakeLists.txt` | the new files |

## 4. Unit Testing & Compatibility

- Everything but the controls is tested with Catch2. The controls are tried by hand on Xvfb with a copy of the 8.60 data.
- OTBM and the map are not touched. Undo of the edit window works by whole quests, so each new edit is one step.
- Windows: only standard C++ and wxWidgets controls that are in use already. No colours but those of `Theme`.

---

### Task 1: Texts with `{name}`

**Files:** Create `source/quest/log_text.{h,cpp}`, `tests/test_log_text.cpp`. Modify both CMake lists.

**Interfaces (produces):**
```cpp
/// The names between braces, in order and as often as they stand there.
std::vector<std::string_view> NamesInLogText(std::string_view text);
/// A "{" without a "}".
bool HasOpenBrace(std::string_view text);
/// With the longest number for each {name}: what the client must have room for.
std::string LongestLogText(std::string_view text);
/// `value_of` is asked for each name. What it does not know, and what is below 0, is 0.
std::string FilledLogText(std::string_view text, const std::function<std::optional<int64_t>(std::string_view name)>& value_of);
/// {from} becomes {to}. Everything else stays byte for byte.
std::string WithNameInLogText(std::string_view text, std::string_view from, std::string_view to);
```
All five go through one private function that splits as `count_in` of the server does: up to the first `{`, then up to the first `}`. Without a `}` the server replaces all that follows by the number; `LongestLogText` does so too. `WithNameInLogText` keeps a lone `{` and what follows it.

- [ ] **Step 1: Failing tests** in `test_log_text.cpp`:
  - Names: `"{a} of 3, {b}{b}"` → `a`, `b`, `b`. `"a } b"` → none. `"{}"` → one empty name. `"{a{b}"` → `a{b`. `"{ a }"` → `" a "`.
  - Open brace: `"{a} {b"` yes, `"}"` no, `""` no.
  - Longest: `"{a}x"` → `"2147483647x"`; `"x{a"` → `"x2147483647"`.
  - Filled with a = 2, b unknown, c = -1: `"{a} of 3, {b}{c}"` → `"2 of 3, 00"`.
  - Rename `a` to `bird`: `"a {a} {ab} {a}"` → `"a {bird} {ab} {bird}"`; `"{a} {a"` → `"{bird} {a"`. UTF-8 around the braces stays.
- [ ] **Step 2: Run, FAIL (no such file). Step 3: Implement. Step 4: `ctest --test-dir build-arch -R log_text` passes.**

### Task 2: Reading and writing

**Files:** Modify `quest_file.{h,cpp}`, `quest_file_writer.cpp`, `quest_form.cpp` and `quest_edits.cpp` (only what the new type needs to compile), `tests/support/quest_file_sample.h`, `tests/test_quest_file.cpp`, `tests/test_quest_file_writer.cpp`, `tests/test_quest_real.cpp`.

**Interfaces (produces):** `std::optional<QuestNumberValue> QuestLog::starts;` and `bool QuestLog::one_completes = false;`

- Tests that have to change, and to what: `test_quest_file_writer.cpp:231` (`QuestNumberValue{9, 1}`); the exact text of the log of the sample at `test_quest_file.cpp:168`. No other expectation may change here.
- The sample gets `one_completes = true`, and `[1] = "Find it, {key} of 3."`. Not `{chest}` or `{other}`: other tests remove those numbers.

- [ ] **Step 1: Failing tests:**
  - A log without `starts` reads as `std::nullopt` and without a mistake; `one_completes = true` reads as true, `false` and missing as false.
  - `starts = {}`, two numbers, value 0 and an unknown name are still the mistakes they are today, and then `starts` has a value (number 0), so that the window shows the field to mend.
  - `one_completes = 1`: the words that `premium = 1` gets, with the other name. Together with `starts = {}` before it and `missions = {}` after it: the messages come in the order `starts`, `one_completes`, `missions`.
  - `"{x} of 3"`: `"x" is neither in "numbers" nor in "uses"`, at the line of that text (texts on lines of their own). `"{a} {b"`: `a "{" in a text of the log needs a "}"`. `"{x} {x}"`: twice. A name from `uses` is fine. A `}` alone is fine.
  - 189 characters and `{a}` is right, 190 and `{a}` is `has 200 characters`; the start of the text in that message has the number in it, as at the server. 199 characters without a `{name}` are right, 200 wrong.
  - `{a}` in the name of a mission and in `says` is plain text.
  - Writer: nothing for a missing `starts`; `one_completes = true` before `missions`; nothing for false; both layouts come back equal; the sample has `one_completes = true` and a `{name}`.
- [ ] **Step 2: FAIL. Step 3: Implement.** `readLog` reads `starts`, `one_completes`, `missions`, as the server does. `readLogTexts` reports each unknown name in the order of the text, then a lone `{`, then the length of `LongestLogText`. **Step 4: all green.**

### Task 3: Editing

**Files:** Modify `quest_edits.cpp`, `quest_form.{h,cpp}`, `quest_draft_checks.cpp`, `quest_field_editors.{h,cpp}` and their tests.

**Interfaces:**
- Consumes: Task 1 and 2.
- Produces: `FieldId::OneCompletes` (value `bool`). `FieldId::Starts` keeps `std::vector<QuestNumberValue>`: empty means no `starts`, else one entry. The form does not count characters: `addText` gets the counting function as a parameter, and the texts of the log pass `CharacterCount(LongestLogText(text))`.

- Tests that have to change, and to what: `test_quest_edits.cpp:90` (a new log has no `starts`); `test_quest_draft_checks.cpp:309` (sets `starts` to `{0, 1}` itself); `test_quest_form.cpp:133` (`Starts` and `OneCompletes`).

- [ ] **Step 1: Failing tests:**
  - `test_quest_edits`: `WithLog` has no `starts` and one mission; with no number at all nothing is missing but what the mission lacks. Renaming a number changes `{old}` in every text of every mission, and nothing else in them; the written file reads again. A new name with a `}` for a number that a text uses is refused: `A name in a text of the log cannot have a "}".` It is allowed when no text uses the number. Removing a number that only a text uses: `"x" is still used in the quest log.` Changing the number itself leaves the texts alone. Undoing each gives the quest before.
  - `test_quest_form`: `WithField(Starts, {})` removes it, one entry sets it; `OneCompletes` both ways; each field of the form can be set and read back.
  - `test_quest_draft_checks`: a draft without `starts` has no message; one with number 0 says "Missing: the number and the value the log starts with"; both mistakes of `{name}` lead to `FieldId::LogTexts` of their mission; `one_completes` is in the table of fields.
- [ ] **Step 2: FAIL. Step 3: Implement.** In the window the choice for `starts` is a `wxChoice` with `DisableMouseWheelOnDropdown`; "from a value on" begins with the first number and 1, or with number 0 and 1 when the quest has no number, which gives the "Missing: ..." message. The choice reports `FieldChange::Redraw`, as the row below it comes or goes. **Step 4: all green.**
- [ ] **Step 5: By hand on Xvfb:** the choice both ways, also in a quest without numbers, undo, the check box, characters left with `{name}`, a red frame at the text for an unknown name and for a lone `{`, a rename on the page of the numbers seen in the text.

### Task 4A: Filled texts of a step (option A only)

**Files:** Modify `quest_file_words.{h,cpp}`, `quest_words.{h,cpp}`, `quest_window.cpp`, `tests/test_quest_words.cpp`.

**Interfaces:** `DescribeStep` and `DescribeFileStep` get a last parameter `const std::map<uint32_t, int64_t>* numbers` (the player's now; `nullptr` without a game). `std::map<uint32_t, int64_t> NumbersNow(const PlayState& state, const Given& given)` in `quest_words` is taken out of `StateLines`. `addLog` fills in each text with these numbers **after** the step: its `sets` with a value laid over them, then the amounts of `Step::adds` added. The entries of `Step::sets` without a value are skipped.

- [ ] **Step 1: Failing tests:** without a game the text keeps `{a}`; `bird = 0`, the step sets `bird = 10` and quotes `"Hits: {bird}"` → `Hits: 10`; a number that the step does not touch has the player's value; an `adds` of 2 on 3 → 5.
- [ ] **Step 2: FAIL. Step 3: Implement. Step 4: all green, and one step tried by hand.**

### Task 4B: The log while playing (option B only)

**Files:** Create `source/quest/played_log.{h,cpp}`, `tests/test_played_log.cpp`. Modify `quest_words.{h,cpp}`, `quest_window.{h,cpp}`, `tests/test_quest_words.cpp`, both CMake lists.

**Interfaces (produces):**
```cpp
struct PlayedMission { std::string name; std::string text; bool completed = false; };
struct PlayedLog { std::string name; bool completed = false; std::vector<PlayedMission> missions; };
/// Nothing when the quest has no log, or is not listed yet. `numbers`: a missing one was never set.
std::optional<PlayedLog> PlayedLogOf(const QuestFile& quest, const std::map<uint32_t, int64_t>& numbers);
/// In quest_words. One line for the quest, then one for each mission that is shown.
std::vector<std::string> LogLines(const PlayedLog& log);
/// In quest_words: what the player has now. What is given stays until something changes it.
std::map<uint32_t, int64_t> NumbersNow(const PlayState& state, const Given& given);
```
`NumbersNow` is taken out of `StateLines`, which uses it too. `LogLines` gives exactly:
```
Quest log: The cure (completed)
The cactus (completed): You brought it.
The herb: Bring 2 of 3.
```
A log that is listed without a mission has only the first line. A line break in a text stays.

Rules, as in `FileQuest` and `MissionDef` of the server: listed when the number of `starts` is set and at least its value, or, without `starts`, when any mission is shown. A mission is shown when its number is set and at least its first value, with the text of the greatest value that is not above the number, and is completed from the last value on. The quest is completed when all missions are, or any one with `one_completes`. A mission that is not shown is not completed.

- [ ] **Step 1: Failing tests** in `test_played_log.cpp`, with missions A (number 8, texts at 2 and 3) and B (number 9, text at 1):
  - Without `starts`: nothing set, or 8 = 1 and 9 = 0 → nothing. 8 = 2 → listed, A only, not completed. 8 = 3 → A completed, the quest only with `one_completes`. Both ended → completed either way.
  - With `starts = { 7, 1 }`: 8 = 3 but 7 not set → nothing; 7 = 1 and nothing else → listed without missions, not completed.
  - Texts at 2 and 4, value 3 → the text of 2; value 99 → the text of 4, completed.
  - `"{a} of 3, {b}{b}"` with b never set → `"2 of 3, 00"`; with b = 14 → `"2 of 3, 1414"`.
  - A quest without a log → nothing.
  - `LogLines` word for word, in `test_quest_words`; numbers given at the start count in `NumbersNow`.
- [ ] **Step 2: FAIL. Step 3: Implement.** One private function of the window, `std::string playedLogText() const`, gives the lines joined with line breaks: empty without a game, for a quest that is not from a file, and for a log that is not listed. `showNoStep` puts it below the numbers after an empty line. `showStep` adds it to the lines of the `StepText` as one entry, so `quest_step_panel` does not change. **Step 4: all green.**
- [ ] **Step 5: By hand:** play a small quest with `one_completes` and a counter. Do a step and leave it selected: the log below it changes at once. "Undo" takes it back. Click beside the boxes: the numbers and the log. Stop playing: no log.

### Task 5: Real files, documents, review

- [ ] **Step 1:** Only when the server side has committed the three new files (else say so to the owner, and use a copy of its working tree for now). The three new files and the five old ones, from a fresh copy: no mistakes, written again they mean the same, and byte for byte the same if the server's layout is the editor's. Their steps are boxes, their missions are the sections.
- [ ] **Step 2:** The other quests of the text reports for 7.72 and 8.60 are the same as before.
- [ ] **Step 3:** Compare with the server's own code as was done for `adds`: a few thousand small logs with right and wrong `starts`, `one_completes`, braces, lengths around 199, one mission and several; each message and line, and (option B) listed, completed and the filled texts for a range of values. In a copy, never in its folder. The length message has other words in the editor today; compare it without them.
- [ ] **Step 4:** `docs/editor/quest-files.md` (`played_log`, the rules above in one entry), `docs/editor/quest-files-writing.md` (`log_text`; a text holds names, not numbers), each at most 50 lines, so shorten where needed. `docs/ui/quest-window.md` only if a line there becomes false.
- [ ] **Step 5:** `git clang-format` on the changed lines, a search for names without callers, all tests, `[real]` tests. One fresh read-only reviewer until APPROVED.
- [ ] **Step 6:** Report to the owner, with a text for the server side: the commit, and the guide that calls the `{` message a warning.
