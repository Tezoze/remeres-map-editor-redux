# Quest files, part 6: the quest window writes them, with undo

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 25 December 2026, approved by the owner with option B and ruling 1 as recommended. Built on `feature/quest-files-writing`; not yet tried on a normal desktop.

**Goal:** make a new quest file, or change one, in the quest window, with undo, a list of mistakes while you work, and no way to lose something quietly.

**Architecture:** the typed quest of part 5 (`QuestFile`) is what is edited. Every edit is a pure function that gives a new `QuestFile`; undo keeps the earlier ones. A writer turns it into text in one fixed layout, and the readers and checks of part 5 look at that text before it is saved. The dialog draws forms from a list of fields and decides nothing itself.

**Tech stack:** C++23, Catch2 v3, wxWidgets only in tasks 7 and 8. No new dependency.

**Spec:** [quest files](../specs/2026-12-24-quest-files-design.md), "Editor parts". The format is `docs/QUEST_FILES.md` in the server worktree `/home/jessec/tfs-rust-quest-files`, its reader `crates/tfs-rust-content/src/quest_files/table.rs`, at `48aa57f2`.

## Global constraints

- The window writes `<data>/editor/quests.json` as before, and the one quest file the user saves. Nothing else in the server folder, and nothing without "Save".
- No server content in this repository. Tests use quests made up for them.
- `source/quest/` stays free of wxWidgets.
- What is written must be read by the server the same way. Only what `table.rs` knows may be written.
- The undo of the map is not touched.
- Nothing is committed without the owner's word. The work goes on a branch `feature/quest-files-writing`, cut from `feature/quest-files-window`.
- Portable C++, `git clang-format` on changed lines only.

## Review focus

1. A comment that the writer cannot keep: the file is shown but not edited, and the window names the line. (Task 1)
2. The map, or the whole editor, is closed while a quest has unsaved changes: the user is asked and can cancel. (Task 8)
3. Another program, such as the text editor or git, changed the file in between: nothing is overwritten without asking. (Task 3)
4. A quest number is changed that steps, the log and other files use: all places in this file follow, and a clash with another file is named before saving. (Tasks 4 and 6)
5. Umlauts, quotes, line breaks and `\` in a text, and a file with Windows line ends: they come back as they were. (Task 2)

## 1. Code audit

- **There is no way back from `QuestFile` to text.** The reader (`quest_file.cpp`) turns names of numbers into the numbers themselves. That is no loss: `numbers` and `uses` keep the names, and two names for one number are a mistake.
- **Comments are dropped by the lexer** (`skipBlank` in `lua_reader.cpp`), so nobody could say today whether a file has some. This blocks a safe writer.
- **The rule of the design would lock the only shipped quest file.** It says that a file with comments anywhere but at its top is not edited. `the_shattered_isles.lua` has one such comment, `{ -- the ring got lost on the way`. So a decision is needed, see ruling 1.
- **`checkNpc` looks at the first rule of an NPC.** In the finished book the quest answers already stand before it (`JoinTalks`), so checking a draft against that book would look at the wrong rule. The draft needs the NPCs as they were before (task 6).
- **A quest that is left out is in no list** (`QuestFileSet::quests`), only in the findings. When only a comparison failed, such as a missing NPC, it could still be edited (ruling 6).
- **Closing a map cannot be stopped by the quest window.** `MapWindow::CloseQuestDialog` only detaches it. There are three places where a view closes: the cross of a tab (`MapTabbook::OnNotebookPageClose`, also for a second view of the same map, which closes without any question today), `EditorManager::CloseAllEditors`, and `MainFrame::DoQuerySave`. Each view has its own quest window.
- **`~MapTab` closes the quest window with `Close()`, which can be refused.** With a question about unsaved changes in `onClose`, that call must no longer be one the user can refuse (task 8).
- **`QuestNames` has the safe way to save** (a file beside it, then a rename, and `FileStamp`), but as a private function in `quest_names.cpp`. Both now need it, so it moves out.

Seen on the way, not part of this: that function gives the new file fresh permissions. The shared one keeps those of the old file, which repairs `quests.json` too.

## 2. Architecture

**Option A, targeted.** Change only texts: names, what is said, the log. The bytes of a text are replaced in the file, everything else stays as it is, with every comment. Small and safe. But steps, conditions, numbers and new quests are still made in a text editor, so the goal of the design is missed.

**Option B (recommended).** The whole quest can be edited and new ones made. The file is written anew in a fixed layout. More work, mostly in the forms. The layout below is the one The Shattered Isles already has, so saving it without a change gives the same bytes. The example of the guide, `key.lua`, only gets an empty line before `steps` and one before `log`.

### Files

| File in `source/quest/` | Job |
|---|---|
| `lua_reader`, `quest_file` | Comments: keep them, or say where one would be lost |
| `quest_file_writer.{h,cpp}` (new) | `QuestFile` to text, and which line belongs to what |
| `quest_file_store.{h,cpp}` (new) | Opens, makes and saves one quest file |
| `whole_file.{h,cpp}` (new) | Writes a file whole or not at all. Also used by `quest_names` |
| `quest_edits.{h,cpp}` (new) | Add, remove, move, rename: a new `QuestFile`, or why not |
| `quest_draft.{h,cpp}` (new) | The quest that is edited, with undo |
| `quest_form.{h,cpp}` (new) | The fields of a step, an answer or a mission, and setting one |
| `quest_draft_checks.{h,cpp}` (new) | The checks of part 5 for a draft; a free number; where a new file goes |

| File in `source/ui/quests/` | Job |
|---|---|
| `quest_edit_dialog.{h,cpp}` (new) | The window: tree, form, mistakes, buttons |
| `quest_field_editors.{h,cpp}` (new) | One control for each type of field |
| `quest_window` | "New quest...", "Edit...", reading again after a save |

### How it looks

"Edit..." opens a window beside the quest window, so the map stays usable. Left: a tree with the quest, its numbers, its steps with their answers, and the log with its missions. Right: the form for what is selected. Below: the mistakes; a click goes to the place. At the bottom: Undo, Redo, Save, Close. Ctrl+Z, Ctrl+Y and Ctrl+S work.

### Rulings

1. **Comments (please decide).** Recommended: besides those at the top, a comment is kept when it stands before a step, an answer or a mission, or right behind its opening brace. It moves with it. A comment anywhere else locks the file, as the design says. The strict rule of the design would lock The Shattered Isles until its comment is deleted.
2. **The first save gives a hand-written file the fixed layout.** The window says so beforehand when the text would differ although nothing was changed. What has no meaning goes away: `count = 1`, `premium = false`, empty tables other than `steps` and `answers`, a list with one text becomes a text.
3. **A quest with mistakes cannot be saved.** The server would leave it out, and the window could often not open it again. Warnings do not stop saving. A quest of another file that would be left out because of this one counts as a mistake. "Save" takes over the field that has the focus and checks at once; it never trusts an older result.
4. **A new quest** goes to `quests/own/`. The user chooses "every version" or one of the version folders that count for the version in the window; the version of the window is preselected, because an NPC of 8.60 is a mistake in 7.72. Its first number is the lowest free one from 50000 to 59999. Names and numbers of files are looked up in the folders of all versions, because a file of another version can hide the new one.
5. **A file stays where it is.** Moving, renaming and deleting files is not part of this.
6. **"Edit another file..."** lists every quest file of the version, also those that are left out. One that cannot be read at all is opened in the text editor instead.
7. **Changing a number** changes it everywhere in the file, and the window says that saved characters keep the old one. A number that is still used cannot be removed. It can move between `numbers` and `uses`, because that happens when a mission moves into the file (part 7).
8. **Renaming a question** renames the answers to it.
9. **Undo** goes back up to 200 changes and past a save. Typing in one field is one change until another field gets the focus.
10. **Playing** uses the saved file. After a save the window reads the files again and selects the quest. It also says that the server needs `/reload quests`.
11. **Other versions.** A file in `data/quests/` counts for several versions, and is checked only for the one in the window. Beside "Save" stands for which others it counts, such as "also counts for 7.72 and 8.0, not checked there". Reading the NPCs of all versions for each check would take too long.
12. **The server's own checks stay with the server:** kinds of items, 500 things at once, two files that answer the same word. The window says so beside "Save", once, as a line of text.

## 3. Tests

Tasks 1 to 6 are written test first, in Catch2 and without a map. Tasks 7 and 8 only draw and ask; their logic is in tasks 4 to 6. By hand: the list in task 9.

## 4. Target and compatibility

Windows, Linux and the CI build the same files. OTBM, the undo of the map and the format of `quests.json` do not change. A file with Windows line ends keeps them. Nothing is drawn or allocated in the map view. The checks of a draft run on the main thread, 300 ms after the last key; they read only the few quest files, and task 9 measures them on the real server.

## 5. Tasks

Every task ends with `tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure` without a failure. In each, first see the new tests fail. New files go into `source/CMakeLists.txt` and into `RME_QUEST_SOURCES` in the root `CMakeLists.txt` (`whole_file` too, because the loader reads with it; `quest_file_store` only where it is used, with `save_guard.cpp`). New tests are added with `rme_add_quest_test`.

### Task 1: comments

**Files:** modify `lua_reader.{h,cpp}`, `quest_file.{h,cpp}`, `tests/test_quest_file.cpp`, `tests/test_lua_reader.cpp`.

**Interfaces, produces:**

```cpp
// lua_reader.h
struct LuaComment { std::string text; SourcePlace place; };        // as written, with its dashes
[[nodiscard]] std::expected<std::vector<LuaComment>, ReadError> ReadLuaComments(std::string_view source);
// quest_file.h
// QuestStep, QuestAnswer, QuestMission: std::vector<std::string> comments;   // lines, each with "--"
// QuestFile: std::string head;                      // everything before `return`, with "\n" as line end; without a BOM
// QuestFile: std::vector<uint32_t> lost_comments;   // lines of those the writer cannot keep
// QuestFile and all its parts: bool operator==(...) const = default;
[[nodiscard]] QuestFile WithoutLines(QuestFile quest);             // every line, and `file`, 0: to compare two quests
```

- [x] Tests:
  - `comments_are_found`: `--` to the end of the line, `--[[ ]]` over two lines, `--` inside a text is none.
  - `keeps_the_comments_of_steps`: one on the lines before a step, an answer and a mission; one behind the brace, `{ -- lost on the way`; both together give two lines, those before the brace first. `lost_comments` is empty.
  - `names_comments_it_cannot_keep`: behind a field, `asks = "errand", -- goes on`; behind the brace of the step before, `}, -- end`; before `log`; after the table; a `--[[ ]]` before a step. Each gives its line.
  - `keeps_the_head`: two comment lines and an empty one before `return`, also with a BOM and with `\r\n`.
- [x] Write it. The lexer notes comments while it skips blanks, so there is one place that knows what a comment is. A comment belongs to the table whose brace is the next token when it is the first thing on its line, or to the one whose brace is the last thing before it on the same line. Only tables of steps, answers and missions take one.
- [x] Run the tests.

### Task 2: the writer

**Files:** create `source/quest/quest_file_writer.{h,cpp}`, `tests/test_quest_file_writer.cpp`.

**Interfaces, produces:**

```cpp
/// A part of a quest that has a form of its own.
struct QuestNode {
	enum class Kind : uint8_t { Quest, Numbers, Step, Answer, Log, Mission };
	Kind kind = Kind::Quest;
	uint32_t index = 0;    // of the step or mission
	uint32_t answer = 0;
	auto operator<=>(const QuestNode&) const = default;
};
struct WrittenQuest {
	std::string text;                                      // ends with "\n"
	std::vector<std::pair<uint32_t, QuestNode>> begins;    // the line where each part begins, ascending
};
[[nodiscard]] WrittenQuest WriteQuestFile(const QuestFile& quest);
[[nodiscard]] QuestNode NodeAt(const WrittenQuest& written, uint32_t line);
```

The layout:

- Tabs. The order of fields is `name, numbers, uses, steps, log`, with an empty line before `steps` and before `log`. A step: `name`, its kind, `answers` or `once, needs, level, premium, has, takes, takes_money, gives, gives_money, drops, says, effect, sets, teleport, otherwise`. An answer: `words, after, needs, level, premium, has, takes, takes_money, gives, gives_money, says, effect, sets, asks, ends, teleport`. An item: `id, count, key, fluid, charges, text, inside`. A place: `on` or `item`, `at`, `tool`.
- A step and a mission always take several lines, with a comma after the last field. An answer without a comment stands on one line when that has at most 120 columns, a tab counting 4 and the last comma included. A list of texts stands on one line when it fits in the same way, else each text on its own. `texts` with one entry stands on one line, with more each on its own. Everything else stands on one line, however long.
- `steps`, and the `answers` of a talk, are always written, also as `{}`. A fluid that is a number is written without quotes. `otherwise` is a text when it only says something, else a table with `says, teleport`.
- One text is written without a list. One comment on a part goes behind its brace; more go on the lines before it.
- A key that is no Lua name, or is a keyword, is written `["..."]`. In a text only `\\`, `\"`, `\n`, `\t`, `\r` and, for other control characters, `\ddd` with three digits are escaped.
- A need with equal ends is the number; else `{ min = , max = }` with only the ends that say something, and `{ min = 0 }` when none does.
- A number that the quest does not name is left out, so the reader reports the missing field.

- [x] Tests:
  - `writes_the_layout`: a quest with a talk, a chest, a door, a walk, a script and a log, compared with the whole text. It has an answer of exactly 120 columns and one of 121.
  - `every_field_comes_back`: the file of `reads_every_field`; `WithoutLines(read(write(q))) == WithoutLines(q)`, and writing it again gives the same text.
  - `strange_texts_come_back`: `"`, `\`, a line break, a tab, `\0`, `\1` followed by the digit 2, "ä", `]]`, `--`, and numbers named `end`, `my key` and `1a`.
  - `line_leads_to_its_part`: the line of the second answer of the third step, one inside a mission, the first line.
  - `empty_parts_are_left_out`: but a quest without steps and a talk without answers come back.
  - `fluid_and_otherwise_come_back`: `fluid = 3` and `fluid = "water"`; `otherwise` with a text, with a teleport, with both.
  - `unnamed_number_is_left_out`.
- [x] Write it.
- [x] Run the tests.

### Task 3: open and save

**Files:** create `source/quest/whole_file.{h,cpp}`, `source/quest/quest_file_store.{h,cpp}`, `tests/test_quest_file_store.cpp`; modify `quest_names.{h,cpp}`, `quest_loader.cpp`, `quest_window.cpp` (`correct`), `tests/test_quest_names.cpp`, the root `CMakeLists.txt` (`test_quest_names`).

**Interfaces, produces:**

```cpp
[[nodiscard]] std::optional<std::string> ReadWholeFile(const std::filesystem::path& file);      // was `readFile` in quest_loader.cpp
/// Writes a file beside it first, so a full disk cannot leave half a file. Keeps the permissions of the old one, and a link
/// stays a link: what it points to is written.
[[nodiscard]] bool WriteWholeFile(const std::filesystem::path& file, std::string_view text);    // both in whole_file.h

enum class SaveResult : uint8_t { Saved, ChangedByOthers, Failed };     // moves here from QuestNames, into whole_file.h
class QuestFileStore {
public:
	struct Opened { QuestFileStore store; QuestFile quest; bool changes_layout = false; };
	/// The error says why the file cannot be edited, with a line when there is one.
	[[nodiscard]] static std::expected<Opened, std::string> Open(const std::filesystem::path& file);
	/// For a file that is not there yet. Its folder is made when it is saved.
	[[nodiscard]] static QuestFileStore New(const std::filesystem::path& file);
	[[nodiscard]] SaveResult save(const QuestFile& quest, bool overwrite_changes = false);
	[[nodiscard]] const std::filesystem::path& file() const;
};
```

- [x] Tests, in a temporary folder:
  - `saves_what_it_opened`: a file in the fixed layout is the same, byte by byte. `changes_layout` is false; with a different layout it is true.
  - `keeps_windows_line_ends`: every line ends with `\r\n` again, and a line break inside a text stays `\n` written as an escape.
  - `does_not_open_what_it_would_damage`: a comment behind a field ("line 7: this comment would be lost"), a file with a mistake, no file.
  - `sees_changes_of_others`: the file changed after opening, was deleted, or appeared where a new one should go: `ChangedByOthers`, and the file is as the other one left it. With `overwrite_changes` it is written.
  - `failed_save_leaves_the_old_file`: the file beside it cannot be made, because a folder has its name. The old text is there.
  - `link_stays_a_link`: the file it points to has the new text. Skipped where the system makes no links.
  - `new_file_makes_its_folder`: `quests/own/` is made. The data folder itself is not.
  - The tests of `quest_names` stay as they are, except for the name `SaveResult`.
- [x] Write it. `Open` also reads its own output and compares with `WithoutLines`; a difference is an error, never a silent loss. `New` checks at its first save that the file still does not exist.
- [x] Run the tests.

### Task 4: edits

**Files:** create `source/quest/quest_edits.{h,cpp}`, `tests/test_quest_edits.cpp`.

**Interfaces, produces:**

```cpp
using Edited = std::expected<QuestFile, std::string>;     // the error is a sentence for the user
enum class StepKind : uint8_t { Talk, Use, Chest, Door, Walk, Script };

[[nodiscard]] QuestFile WithStep(QuestFile quest, uint32_t at, StepKind kind);        // the new one gets the index `at`
[[nodiscard]] QuestFile WithAnswer(QuestFile quest, uint32_t step, uint32_t at);
[[nodiscard]] QuestFile WithLog(QuestFile quest);                                      // starts with the first own number = 1
[[nodiscard]] QuestFile WithMission(QuestFile quest, uint32_t at);
[[nodiscard]] QuestFile Without(QuestFile quest, const QuestNode& node);               // a step, answer, mission or the log
[[nodiscard]] QuestFile Moved(QuestFile quest, const QuestNode& node, int by);         // among its neighbours; stays at the ends

[[nodiscard]] Edited WithNumber(QuestFile quest, std::string name, uint32_t number, bool own);
[[nodiscard]] Edited WithNumberNamed(QuestFile quest, uint32_t number, std::string name);
[[nodiscard]] Edited WithNumberChanged(QuestFile quest, uint32_t number, uint32_t to);
[[nodiscard]] Edited WithNumberOwned(QuestFile quest, uint32_t number, bool own);
[[nodiscard]] Edited WithoutNumber(QuestFile quest, uint32_t number);
[[nodiscard]] QuestFile WithQuestionNamed(QuestFile quest, uint32_t step, uint32_t answer, std::string name);
```

- [x] Tests:
  - `adds_moves_and_removes`: for each kind of node, with its comments moving along. A new talk has one empty answer.
  - `changed_number_follows_everywhere`: `needs`, `sets`, `once`, a script's `needs` and `sets`, `starts`, a mission. The old number is nowhere left.
  - `number_must_be_free`: a name or number that is there already, 0, an empty name: each is refused with a sentence.
  - `used_number_stays`: "ring is still used in the step \"Bring the ring back\"", or in the quest log.
  - `question_takes_a_name_that_is_there`: "errand 2" is renamed to "errand", which another answer asks. Both now ask the same, and all answers belong to it.
  - `question_without_a_name`: an empty name takes `asks` away. Its answers keep their `after`, so the check names them.
  - `question_is_renamed_with_its_answers`: also in another step of the same NPC, in another case of its name. Not with another NPC. When a second answer still asks the old name, the answers stay with that one.
- [x] Write it with one private function that visits every number of a quest, used by the last two rules.
- [x] Run the tests.

### Task 5: undo and forms

**Files:** create `source/quest/quest_draft.{h,cpp}`, `source/quest/quest_form.{h,cpp}`, `tests/test_quest_draft.cpp`, `tests/test_quest_form.cpp`.

**Interfaces, produces:**

```cpp
class QuestDraft {
public:
	QuestDraft(QuestFile quest, bool is_new);                      // a new one counts as unsaved
	[[nodiscard]] const QuestFile& quest() const;
	/// Changes with the same `typing` one after the other are one step of undo.
	void change(QuestFile quest, std::string_view typing = {});
	void endTyping();
	bool undo();
	bool redo();
	[[nodiscard]] bool canUndo() const;
	[[nodiscard]] bool canRedo() const;
	[[nodiscard]] bool isSaved() const;
	void markSaved();
};

enum class FieldId : uint8_t { Name, Npc, Words, After, Asks, Ends, Needs, Level, Premium, Has, Takes, TakesMoney, Gives, GivesMoney, Drops,
                               Says, Effect, Sets, Teleport, At, Thing, Tool, Once, OtherwiseSays, OtherwiseTeleport, Script, Starts, Number, LogTexts };
struct NumberName { std::optional<uint32_t> number; };              // one of the numbers of the quest
struct ItemId { std::optional<uint32_t> id; };
struct Question { std::optional<std::string> name; std::vector<std::string> choices; };   // those the NPC asks
using FieldValue = std::variant<std::string, std::vector<std::string>, std::optional<int64_t>, bool, std::optional<Position>, NumberName, ItemId,
                                Question, std::vector<QuestNeed>, std::vector<QuestNumberValue>, std::vector<QuestItem>, std::vector<QuestDrop>,
                                std::map<int64_t, std::string>>;
struct FormField { FieldId id; std::string label, hint; FieldValue value; bool needed = false; };
struct FormGroup { std::string title; std::vector<FormField> fields; };
/// Empty for Numbers, which has a page of its own.
[[nodiscard]] std::vector<FormGroup> FormOf(const QuestFile& quest, const QuestNode& node);
/// `Asks` goes through WithQuestionNamed.
[[nodiscard]] QuestFile WithField(QuestFile quest, const QuestNode& node, FieldId id, FieldValue value);
/// Whether a field is taken over only when it is finished, with Enter or when the focus leaves it. True for `Asks`:
/// a name that is half typed could be that of another question.
[[nodiscard]] bool IsTakenWhenFinished(FieldId id);
/// The line in the tree, such as "yes (after \"return the ring\")".
[[nodiscard]] std::string NodeTitle(const QuestFile& quest, const QuestNode& node);
```

- [x] Tests for the draft: `undo_goes_back_and_forth`; `typing_is_one_step`, and two after `endTyping`; `change_after_undo_forgets_what_was_undone`; `saved_state_is_found_again` by undo and by redo, and not when it was forgotten; `keeps_200_states`; `no_change_is_no_step`.
- [x] Tests for the form:
  - `each_kind_has_its_fields`: the ids for an answer, a use, a chest, a door, a walk, a script, a mission and the log, exactly those of `QUEST_FILES.md`. A door has no `Teleport`, only a chest has `Once`.
  - `every_field_can_be_set`: for every field of every kind, set a value, read the form again, get it back. Then write and read the file: it is still there.
  - `setting_one_field_leaves_the_others`, except that renaming a question changes its answers.
  - `otherwise_goes_away_when_empty`: both parts empty means no `otherwise`.
- [x] Write both. The groups of a form are "Who and what" or "Where", "Asks for", "Does" and "Then".
- [x] Run the tests.

### Task 6: checks of a draft, new quests

**Files:** create `source/quest/quest_draft_checks.{h,cpp}`, `tests/test_quest_draft_checks.cpp`; modify `quest_loader.{h,cpp}`, `quest_file_set.{h,cpp}`, `server_files.{h,cpp}`, `tests/test_quest_loader.cpp`.

**Interfaces, produces:**

```cpp
// QuestLoader: [[nodiscard]] const ServerFiles& files() const;     // there together with the book
// QuestLoader: void readAgain(Corrections corrections);            // the files, with the places of the last time
// server_files.h: void AddQuestFile(ServerFiles& files, ServerFile file);              // at its place in the order; replaces the same `relative`
// server_files.h: [[nodiscard]] std::vector<uint32_t> LayersOf(uint32_t version);      // 0 first
/// Every NPC with only its first own rule. Small enough to keep, and right for a book whose talks are joined.
[[nodiscard]] NpcSet FirstRules(const NpcSet& npcs);                 // in quest_file_set.h

/// `all_quests`: the quest files in the folders of every version, also those that do not count here.
struct DraftSource { std::filesystem::path root; ServerFiles files; std::vector<ServerFile> all_quests; NpcSet npcs; ReadFile read; };
[[nodiscard]] std::vector<ServerFile> AllQuestFiles(const std::filesystem::path& root);              // in server_files.h
/// The other versions of VersionChoices() that read this file, or would once it is saved: from its layer, what lies above it and `removed.txt`.
[[nodiscard]] std::vector<uint32_t> OtherVersionsOf(const std::filesystem::path& root, const ServerFile& file, uint32_t version);  // there too
struct DraftMessage { std::string text; QuestNode at; bool stops = false; };
[[nodiscard]] std::vector<DraftMessage> CheckDraft(const DraftSource& source, const ServerFile& file, const QuestFile& quest);
/// From 50000 to 59999, neither in the book nor in any quest file of any version.
[[nodiscard]] std::optional<uint32_t> FreeNumber(const QuestBook& book, const DraftSource& source);
/// Or why the name cannot be used.
[[nodiscard]] std::expected<ServerFile, std::string> PlaceOfNewQuest(const DraftSource& source, uint32_t layer, std::string_view name);
[[nodiscard]] QuestFile NewQuest(std::string name, uint32_t number);
```

- [x] Tests:
  - `message_leads_to_its_part`: an empty NPC name leads to the step, a word with "ä" to the answer, a long text to the mission. All with `stops`.
  - `note_does_not_stop`: a question nobody answers.
  - `joined_talks_do_not_confuse`: with the NPCs of a finished book, a quest whose NPC starts with `repeatPrevious` is refused, and its neighbour without it is not.
  - `other_quest_that_would_fall_out`: the draft takes the number of a later file. One message with `stops` names that quest. A file that was left out before gives no message.
  - `free_number`: 50000 is in a quest file that is left out, 50001 in an NPC, 50002 in a script, 50003 in a quest file of another version: 50004. None free: nothing.
  - `file_name_of_a_new_quest`: "The lost key" gives `quests/own/the_lost_key.lua`, "Äpfel & Birnen" `quests/own/aepfel_birnen.lua`; only letters from a to z, digits and `_`. Refused: nothing left of it, a name that starts with `readme`, a file with that name in the folder of any version.
  - `other_versions_are_named`: a file in `data/quests` counts for all, one in `versions/860` for 8.60 only, and one that a file above replaces not there. The same for a file that is not saved yet.
  - `new_quest_can_be_saved`: `NewQuest` gives a quest with one number called `state` and no step; `CheckDraft` has nothing that stops.
  - In `test_quest_loader`: `read_again_sees_a_new_file`.
- [x] Write it. `CheckDraft` writes the draft, gives `ReadQuestFiles` a reader that returns this text for its file, and turns lines into parts with `NodeAt`. It leaves out ". This quest is left out." from the messages.
- [x] Run the tests.

### Task 7: the dialog

**Files:** create `source/ui/quests/quest_field_editors.{h,cpp}`, `source/ui/quests/quest_edit_dialog.{h,cpp}`; modify `source/CMakeLists.txt`.

**Interfaces, produces:**

```cpp
class QuestEditDialog : public wxDialog {
public:
	QuestEditDialog(wxWindow* parent, rme::quest::QuestFileStore store, rme::quest::QuestDraft draft, rme::quest::ServerFile file,
	                rme::quest::DraftSource source);
	/// Asks when there are unsaved changes: "Save", "Discard" or "Cancel". False for Cancel, and when saving did not work.
	/// It changes nothing but the file, so the draft is still there when the map stays open after all.
	[[nodiscard]] bool MayClose();
	std::function<void(uint32_t number)> on_saved;                       // a number of the quest, or 0
	std::function<std::optional<Position>()> on_ask_place;               // the middle of the map view
	std::function<std::vector<uint32_t>(const Position&)> on_look;       // the items on a tile
	std::function<void(const Position&)> on_jump;
};
```

- [x] `quest_field_editors`: `wxWindow* MakeFieldEditor(wxWindow* parent, const FormField& field, const FieldContext& context, std::function<void(FieldValue, bool typing)> on_change)`, with one control per type of `FieldValue`:
  - texts: one box for each, with "+" and "-", and the number of characters left;
  - needs, sets, log texts: rows with a choice of the number and one or two values;
  - items: rows with the picture, the name and count, "Choose..." (`FindItemDialog`, `ConfirmOnly`), and "More..." for key, fluid, charges, text and what lies inside;
  - a place: three `NumberTextCtrl` with `BindPositionPaste`, "From the map" and "Go to";
  - the thing at a place: "Choose..." and "What lies there..." with the items on that tile;
  - an NPC: a `wxComboBox` with the names of the version.
- [x] `quest_edit_dialog`: `wxTreeCtrl` left, a `wxScrolledWindow` with a `SectionBox` for each group right, the messages below, the buttons. Colours and sizes from `Theme` and `FromDIP`; `DisableMouseWheelOnDropdown` for every choice. The menu of the tree has "Add step", "Add answer", "Add mission", "Add quest log", "Move up", "Move down" and "Remove". The page of the numbers has name, number, "belongs to this quest", "Add" and "Remove".
  - The form is made anew when another part is selected and after undo and redo. While typing, only the messages and the title in the tree change, so the cursor stays.
  - Names and values of numbers, and the fields of `IsTakenWhenFinished`, are taken over with Enter or when the focus leaves them, from the value they had before. All others while typing.
  - "Save" is off while a message stops it. Saving first takes over the field with the focus, runs `CheckDraft`, and writes only when nothing stops it; so does "Save" in `MayClose`. `ChangedByOthers` asks: "Overwrite the file" or "Go on editing". `Failed` says that nothing was written.
- [x] Build it, and open it on Xvfb with a copy of the server.

### Task 8: the quest window, and closing

**Files:** modify `quest_window.{h,cpp}`, `map_window.{h,cpp}`, `editor_tabs.cpp`, `editor_manager.cpp`, `main_frame.cpp`.

- [x] `QuestWindow`: a button "New quest..." under the list; in the menu of a quest with a file "Edit..." and, for every quest, "Edit another file...". A double click in the list also edits a quest with a file. Only one edit window at a time: asking for the same file raises it; asking for another file closes it after `MayClose()` and opens the new one, and on Cancel the old one stays. The menu "Rename..." and F2 of such a quest open it at its name.
- [x] When a file cannot be edited, the reason is shown with "Open file".
- [x] After a save: `loader_.readAgain`, and the quest with that number is selected again. The edit window has copies of all it needs, so reading again or choosing another quest does not touch it. When the version changes, an open edit window is closed after `MayClose()`; when the user cancels, the version stays.
- [x] `bool QuestWindow::MayClose()` asks the edit window. It is called by `onClose`, only when `event.CanVeto()`, and by the new `bool MapWindow::MayCloseQuestDialog()`. That one is called before anything is asked about the map: in `OnNotebookPageClose` for `AllowNativeClose` and `CloseThroughManager`, in the first pass of `CloseAllEditors` for every tab, before it skips a second view, and in `MainFrame::DoQuerySave(bool)` for the current tab.
- [x] `MapWindow::CloseQuestDialog` closes with `Close(true)`: the question was asked before, and the map is going away.
- [x] Try on Xvfb: close the tab, close one of two views of a map, open another map with another client, and quit the editor, each with unsaved changes; Cancel keeps everything open. (Not tried: opening a map with another client.)

### Task 9: the real files, docs, and the final check

**Files:** modify `tests/test_quest_real.cpp`, `docs/editor/quest-files.md`, `docs/ui/quest-window.md`, the design (ruling 1), the handover.

- [x] Real tests, on the copy they already make:
  - `quest_files_can_be_written`: every quest file of the server comes back equal after writing and reading.
  - `shipped_layout_stays`: `the_shattered_isles.lua` opens with `changes_layout` false and is the same after a save, byte by byte.
- [x] Run them with `RME_TFS_DATA=/home/jessec/tfs-rust-quest-files/data` and with `/home/jessec/TFS-RUST/data`. Both reports are as before. (The report of the live server was not compared; it has no quest files.) Measure `CheckDraft` on the first.
- [x] Ask the server: write a quest with every field in a copy of the worktree's data, and run its `tfs-rust --check-data` on it. It reads the file, and only names what is really wrong in that copy.
- [x] Docs: how to add a field (reader, writer, form), "write only through `QuestFileStore`", the kept comments. `quest-window.md` says that quest files are written too.
- [x] `git clang-format`, a search for symbols without a caller, and the review of the whole diff by a fresh read-only reviewer, until it approves.
- [x] Report what was checked, and what the owner should try, on a **copy** of the worktree's `data/`:
  1. Edit The Shattered Isles, change a text, undo it, save: `diff` shows nothing.
  2. Make a new quest with a talk, a chest and a log, save it, and play it.
  3. Change the file in a text editor while it is open here, then save.
  4. Close the map with unsaved changes. Light, dark, and scaling above 100 %.
