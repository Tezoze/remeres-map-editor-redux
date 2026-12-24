# Quest Window, Step 1 "See": Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A window "Quests" for TFS-RUST maps lists the quests of the server and shows each one as a flow of steps, with details and a jump to the map.

**Architecture:** The editor reads the server's own Lua files as text and never runs them. Files without wxWidgets in `source/quest/` turn them into steps, group the steps into quests and rows, and let a pretend player walk through to find the order. `source/ui/quests/` only draws the result.

**Tech Stack:** C++23, wxWidgets 3.3+, NanoVG, nlohmann json, Catch2 3 + CTest.

**Spec:** [2026-12-24-quest-flow-design.md](../specs/2026-12-24-quest-flow-design.md). It holds the code audit and options A and B. This plan builds step 1; the buttons to play and the checks are step 2.

## Global Constraints

- Read `AGENTS.md` first. Its hard rules apply to every task: no `TODO`/stubs, no commented-out code, no orphaned symbols, `Theme` for colours and fonts, `git clang-format` on modified lines only, never touch `ext/` and `source/ext/`.
- Work on branch `feature/quest-window`, cut from `feature/tfs-rust-maps`. The user approved the plan on 24 December 2026 and allowed one local commit per finished task. Never push.
- Never write into `/home/jessec/TFS-RUST`. Tests on real files work on copies in a temporary folder and check that the originals are unchanged. The finished editor writes exactly one file there: `<data>/editor/quests.json`.
- No server files, or counts taken from them, in the repository, except the quest numbers and results this plan names.
- Files in `source/quest/` include no wxWidgets, OpenGL or `g_gui`. Only `map_quest_places` knows `Map`.
- The window exists only where `map.isTfsRust()` is true.
- Read only `clientVersion` and `mechanicsVersion` from `config.lua`. That file holds the database password, so its content never goes into a log, message or test output.
- What the editor cannot read is shown as "see script" with file and line. It is never guessed and never dropped silently.
- Every new `.h`/`.cpp` goes into `source/CMakeLists.txt`, every test into `CMakeLists.txt`. Small tests: `rme_add_catch2_test(name tests/name.cpp needed sources...)`. "Full editor" tests: `rme_add_full_editor_test`, link `Catch2::Catch2WithMain`, `add_test`, copy the two stubs from `tests/test_bulk_spawn_operations.cpp:20-26`. Tests that use json link `nlohmann_json::nlohmann_json`. Tests on real files carry the tag `[real]` and are registered twice, `"~[real]"` and `"[real]"` with `SKIP_RETURN_CODE 4`, as at `CMakeLists.txt:540-542`.
- Code compiles with MSVC and GCC.
- The user chose native execution: one session does every task, and one fresh read-only reviewer checks the whole branch at the end against this plan and `AGENTS.md` section 3.8.
- After each task, update [2026-12-24-quest-window-handover.md](2026-12-24-quest-window-handover.md) in the same commit.
- "Run `test_x`" means `tools/arch/build.sh test_x && ctest --test-dir build-arch -R '^test_x$' --output-on-failure`. Every task starts by writing its tests and seeing them fail.

Real files for the opt-in tests, read only: `RME_TFS_DATA=/home/jessec/TFS-RUST/data`, `RME_TFS_CLIENT_772=/home/jessec/Downloads/Tibia772`.

## Review Focus

1. The server owner is in the middle of editing a script, so one file has a syntax error: every other quest is still shown, and the window names that file and line. (Task 3, `broken_file_is_named_and_others_stay`)
2. `quests.json` is damaged, comes from a newer editor, or was changed by `git pull` while the window is open: the editor does not overwrite it and says why. (Task 8, `damaged_file_is_not_overwritten`, `changed_file_is_reported`)
3. A quest can be repeated for ever, such as Olrik's dice or an answer that sets a number back and forth: the walk still ends. (Task 7, `endless_quest_ends`)
4. The map tab is closed, or another version chosen, while files are still being read: no crash, and no old result appears. (Task 7, `walk_stops_on_request`; Task 10, step 7)
5. An NPC stands at two places, or at none: the step is shown, jumping goes from one place to the next, and "not on this map" is said when there is none. (Task 5, `npc_at_two_places`; Task 9, `missing_place_is_said`)

## File map

| New file | Responsibility |
|---|---|
| `source/quest/lua_reader.{h,cpp}` | Lua text to tokens, and tables of plain values with their places |
| `source/quest/server_files.{h,cpp}` | Which files the server reads for a version |
| `source/quest/npc_dialogue.{h,cpp}` | NPC files and shared answers to rules |
| `source/quest/npc_answer.{h,cpp}` | Which answer an NPC picks, and what it does |
| `source/quest/quest_scripts.{h,cpp}` | Chest table, and quest values in other scripts |
| `source/quest/quest_places.h`, `map_quest_places.{h,cpp}` | NPCs, chests and doors on the map |
| `source/quest/quest_graph.{h,cpp}` | Steps, quests, rows |
| `source/quest/quest_walk.{h,cpp}` | The pretend player |
| `source/quest/quest_names.{h,cpp}` | `quests.json` |
| `source/quest/quest_flow.{h,cpp}` | Boxes, lanes, wording and layout |
| `source/ui/quests/quest_window.{h,cpp}`, `quest_flow_canvas.{h,cpp}`, `quest_step_panel.{h,cpp}` | The window |

Different from the table in the spec: `lua_reader` and `server_files` are shorter names for `lua_table_reader` and `quest_sources`. The choice of an answer gets its own file (`npc_answer`), because the NPC editor needs it without quests. `quest_flow` keeps wording and layout testable outside the window, and `quest_names` holds the corrections.

---

### Task 1: Read Lua as text

**Files:** Create `source/quest/lua_reader.{h,cpp}`, `tests/test_lua_reader.cpp`.

**Interfaces, namespace `rme::quest` (as in all tasks):**
```cpp
struct SourcePlace { uint32_t begin = 0; uint32_t end = 0; uint32_t line = 1; };	// bytes [begin, end)
struct ReadError { std::string message; uint32_t line = 1; };
struct LuaToken { enum class Kind : uint8_t { Name, Number, Text, Symbol, End }; Kind kind; std::string text; SourcePlace place; };
[[nodiscard]] std::expected<std::vector<LuaToken>, ReadError> ReadLuaTokens(std::string_view source);

struct LuaField;
struct LuaCode { std::string source; };	// anything that is not a plain value
struct LuaValue {
	std::variant<std::monostate, bool, int64_t, double, std::string, LuaCode, std::vector<LuaField>> data;
	SourcePlace place;
	[[nodiscard]] const LuaValue* find(std::string_view key) const;
	[[nodiscard]] const LuaValue* find(int64_t key) const;
};
struct LuaField { std::variant<int64_t, std::string> key; LuaValue value; };	// entries without a key count from 1
/// Reads one expression at tokens[at] and moves `at` behind it.
[[nodiscard]] std::expected<LuaValue, ReadError> ReadLuaValue(std::span<const LuaToken> tokens, size_t& at, std::string_view source);
```

`LuaCode` covers calls, names, functions and arithmetic. The reader finds its end by counting brackets and `function`/`if`/`do`/`repeat` … `end`/`until`, up to the `,`, `;` or `}` of the table around it. `-5` is a number.

- [ ] **Step 1: Tests.**

| Test | Input | Expected |
|---|---|---|
| `reads_plain_values` | `{ a = 1, ["b"] = "x", [1232] = true, 0x10, -5, 1.5 }` | keys `a`, `b`, 1232, 1, 2, 3 with those values |
| `reads_escapes` | `"a\n\"\65\x41\z  b"`, `'x'`, `[[\n]]`, `[==[a]]b]==]` | the texts Lua gives |
| `skips_comments` | `-- x`, `--[[ } ]]`, `--[==[ ]] ]==]` between fields | same fields, right lines |
| `keeps_code` | `{ a = f({1}, function() if x then return 1 end end), b = 2 }` | `a` is `LuaCode` with that text, `b` is 2 |
| `knows_places` | a table over five lines, with `\n` and with `\r\n` | the place cuts exactly the value out of the source; same line numbers |
| `skips_byte_order_mark` | UTF-8 mark before the code | places still count from the start of the file |
| `reports_errors` | open string, open table, open comment | an error with the line where it began |
| `very_deep_table_is_an_error` | 100,000 times `{` | an error, no crash (limit 200 levels) |

- [ ] **Step 2: Implement. Run `test_lua_reader`.** Expected: PASS.

### Task 2: The files the server reads

**Files:** Create `source/quest/server_files.{h,cpp}`, `tests/test_server_files.cpp`. Modify `source/io/tfs_rust_data.{h,cpp}`.

**Interfaces:**
- Changes: `versionChain` of `tfs_rust_data.cpp:22` becomes the public `std::span<const uint32_t> rme::tfs_rust::VersionChain(uint32_t rules_version)`, least specific first.
- Produces:
```cpp
struct ServerFile { std::filesystem::path path; std::string relative; uint32_t layer = 0; };	// "npc/scripts/kevin.lua"; layer 0 is data/ itself
struct ServerFiles {
	uint32_t version = 772;
	std::vector<ServerFile> npcs;
	std::vector<ServerFile> scripts;
	std::map<std::string, ServerFile, std::less<>> catalogs;	// "guards-thais" for guards_thais.lua
};
[[nodiscard]] ServerFiles ListServerFiles(const std::filesystem::path& root, uint32_t version);
/// mechanicsVersion if set, else clientVersion, else 1098 as in the server.
[[nodiscard]] uint32_t ConfiguredVersion(std::string_view config_lua);
struct VersionChoice { uint32_t version; std::string_view name; bool exact; };
[[nodiscard]] std::span<const VersionChoice> VersionChoices();	// 7.4 no, 7.72 yes, 8.0 no, 8.60 yes
[[nodiscard]] uint32_t StartVersion(const std::filesystem::path& root);	// from <root>/../config.lua; 772 when missing or not a choice
```

Rules, as in the server's `data_paths.rs`: a file replaces the one with the same relative path in a lower layer. Files are sorted by relative path. Only `.lua`; names beginning with `#` are off. Subfolders count for `npc/scripts` and `scripts/{actions,movements,spells,talkactions,eventcallbacks,globalevents,lib}`, not for `npc/catalogs`, `scripts/{creaturescripts,weapons,chatchannels}` and `scripts` itself. `versions/<v>/removed.txt` has one path per line relative to `data/`, `#` starts a comment, a line ending in `/` is a folder. It removes files of the layers below, and a layer above can bring one back.

- [ ] **Step 1: Tests** on a small tree in a temporary folder.

| Test | Expected |
|---|---|
| `newer_layer_wins` | version 860 takes `versions/860/npc/scripts/kroox.lua`, then 800, then `data/`; 772 takes `data/`; 740 does not see 800 |
| `removed_file_is_gone` | a file, a folder line, a comment; a file listed in 800 that 860 brings back is there with layer 860 |
| `switched_off_and_subfolders` | `#old.lua` missing; `npc/scripts/a/b.lua` listed; `npc/catalogs/a/b.lua` missing |
| `catalog_names` | `gen_bank.lua` is found as `gen-bank` |
| `sorted_by_path` | order does not depend on the layer |
| `config_version` | `clientVersion = 860` gives 860; with `mechanicsVersion = 740` 740; with that line commented by `--` or `--[[ ]]` 860; an empty file 1098 |
| `start_version` | config 860 gives 860, 1098 gives 772, no file gives 772 |

- [ ] **Step 2: Implement. Run `test_server_files` and `test_tfs_rust_data`.** Expected: PASS.

### Task 3: What NPCs say

**Files:** Create `source/quest/npc_dialogue.{h,cpp}`, `tests/test_npc_dialogue.cpp`.

**Interfaces:**
```cpp
struct SourceRef { uint32_t file = 0; SourcePlace place; };	// index into NpcSet::files
enum class Compare : uint8_t { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
enum class SessionVar : uint8_t { Topic, Price, Amount, Type, Data };
struct Expr {
	enum class Kind : uint8_t { Literal, Session, SessionText, Capture, QuestValue, Count, CountMoney, Level, MagicLevel, Hp, Burning, Poison, Random, SpellKnown, SpellLevel, Discounted, Binary, Unknown };
	Kind kind = Kind::Unknown;
	int64_t first = 0;	// the number, slot or quest number; the lowest result of Random
	int64_t second = 0;	// the highest result of Random
	SessionVar var = SessionVar::Topic;
	char op = '+';	// + - *
	std::vector<Expr> parts;	// Count: item; Binary: both sides
	std::string source;	// Unknown
};
struct Condition {
	enum class Kind : uint8_t { Situation, Words, Select, Capture, Property, Test, Custom, Unknown };
	Kind kind = Kind::Unknown;
	std::vector<std::string> texts;	// words; or the one name of a situation, property or custom condition, in lower case
	uint8_t slot = 0;
	Expr left; Compare compare = Compare::Equal; Expr right;
};
struct NpcAction {
	enum class Kind : uint8_t { Say, Set, Idle, RepeatPrevious, Create, Delete, CreateMoney, DeleteMoney, SetQuestValue, Teleport, Other, Unknown };
	Kind kind = Kind::Unknown;
	std::string name;	// key in the file, such as "effectMe"
	std::string text;
	SessionVar var = SessionVar::Topic;
	Expr target;	// item or quest number
	Expr value;	// count, price or new value
};
struct NpcRule { SourceRef where; std::string catalog; std::vector<Condition> when; std::vector<NpcAction> actions; };
struct NpcScript { std::string name; uint32_t file = 0; std::vector<NpcRule> rules; std::vector<std::string> catalogs; std::vector<SourceRef> unreadable; };
struct FileProblem { uint32_t file = 0; ReadError error; };
struct NpcSet { std::vector<ServerFile> files; std::vector<NpcScript> npcs; std::vector<FileProblem> problems; };
[[nodiscard]] NpcSet ReadNpcs(const ServerFiles& files, const std::function<std::optional<std::string>(const std::filesystem::path&)>& read, std::stop_token stop);
```

A file is one of two shapes: `npc:dialogue(NpcDialogue({ policy = …, rules = { … } }))`, or `local rules = {}`, then `NpcAppendRules(rules, { … })` and `NpcAppendRules(rules, NpcCatalogs["gen-bank"])` in any order, then `NpcDialogue({ …, rules = rules })`. A catalog file is `return { … }`. Rules keep the order in which the server puts them together. The plain rules of a file are always kept. `unreadable` lists, with line, everything else: code that adds rules (a loop, a function call), a missing catalog, and each `Unknown` inside a rule. `actions = give` with a name instead of a table becomes one `Unknown` action holding that text.
Field names and spellings are those of the server's `npc_dialogue.rs`: names ignore upper and lower case, both `repeatPrevious` and `repeat` are accepted, `<>` means the same as `~=`, `delete` without a count takes the session's `amount`, `createMoney = true` uses the session's `price`.

- [ ] **Step 1: Tests** with small invented files.

| Test | Expected |
|---|---|
| `reads_a_whole_dialogue` | name, rule order, line of each rule, every condition and action kind once |
| `puts_shared_answers_in_place` | own rule, two of the catalog, own rule; the middle ones carry the catalog's name, file and line |
| `unknown_condition_is_kept` | `{ when = { { moonPhase = 2 } } }` gives `Unknown`, and the rule stays |
| `function_in_a_value` | `rhs = price(3)` gives an `Unknown` expression with that text |
| `code_in_a_rule_is_listed` | the shape of Henricus: `actions = give` and a name as `rhs` are `Unknown` and in `unreadable`; the other rules are read |
| `rules_from_a_loop_are_listed` | `for … do NpcAppendRules(…) end` in `unreadable`, plain rules read |
| `missing_catalog_is_listed` | in `unreadable`, no crash |
| `broken_file_is_named_and_others_stay` | three files, the second ends in the middle of a table: two NPCs, one problem with file and line |
| `spelling` | `ADDRESS`, `countmoney`, `<>`, `repeat = true` |

- [ ] **Step 2: Implement. Run `test_npc_dialogue`.** Expected: PASS.
- [ ] **Step 3: Opt-in `[real]` test** `every_npc_file_is_read` for 772 and 860: `problems` is empty; at 860 the NPCs with entries in `unreadable` are exactly Edala, Eremo, Henricus, Humphrey, Norf and Pydar, at 772 there are none. Print the time.

### Task 4: Which answer an NPC picks

**Files:** Create `source/quest/npc_answer.{h,cpp}`, `tests/test_npc_answer.cpp`.

**Interfaces:**
```cpp
[[nodiscard]] std::optional<size_t> FindWord(std::string_view pattern, std::string_view text);
[[nodiscard]] std::optional<size_t> FindNumber(int nth, std::string_view text);
struct Session { int64_t topic = 0, price = 0, amount = 0, type = 0, data = 0; auto operator<=>(const Session&) const = default; };
struct PlayState { std::map<uint32_t, int64_t> numbers; std::map<uint32_t, int64_t> items; auto operator<=>(const PlayState&) const = default; };
enum class Vocation : uint8_t { None, Knight, Paladin, Sorcerer, Druid };
/// Healthy, on an ordinary world (not pvp-enforced, not non-pvp), without a fight behind them, and knows no spell yet.
struct PlayerFacts { bool premium = true; bool promoted = true; bool male = true; Vocation vocation = Vocation::Knight; int64_t level = 200; int64_t magic_level = 100; };
/// Questions only the walker can answer. It returns one value and remembers that it was asked.
struct Unknowns {
	std::function<int64_t(int64_t low, int64_t high)> chance;
	std::function<int64_t(uint32_t number)> outside_number;	// a quest number that is not in PlayState
};
struct TalkWorld { const PlayState& state; const std::set<uint32_t>& quest_items; const PlayerFacts& facts; const Unknowns& unknowns; };
enum class Situation : uint8_t { Address, Default };
struct Answer { size_t rule = 0; std::array<int64_t, 2> captures{-1, -1}; bool certain = true; };
[[nodiscard]] std::optional<Answer> ChooseAnswer(const NpcScript& npc, Situation situation, std::string_view text, const Session& session, const TalkWorld& world);
struct NumberChange { uint32_t number = 0; int64_t before = 0; int64_t after = 0; };
struct ItemChange { uint32_t item = 0; int64_t count = 0; };	// negative: taken
struct AnswerEffect { Session session; PlayState state; std::vector<NumberChange> numbers; std::vector<ItemChange> items; std::vector<std::string> said; bool ended = false; };
[[nodiscard]] AnswerEffect RunAnswer(const NpcScript& npc, const Answer& answer, const Session& session, const TalkWorld& world);
```

`ChooseAnswer` follows `crates/tfs-rust-core/src/npc/match_rule.rs`: rules in order, conditions in order, stop at the first that fails. The search for the next word starts behind the last one, moved on by the full length of the pattern, `$` included. A `select` that is reached wins at once. Otherwise the rule with the most conditions wins, the first one when equal. An unreadable condition counts as not met. `certain` is false when the chosen rule holds something unreadable, or when a rule with an unreadable condition would have won if that condition were met. `RunAnswer` follows `react.rs`: the topic becomes 0 before the actions, and `repeatPrevious` runs the actions of the rule before it, again and again if that one repeats too. A quest number that is changed goes into the state, also one of another quest. `create` and `delete` without a count take the session's `amount`, and 1 when that is 0. Text is compared as Latin-1 bytes.

Items in `quest_items` are counted in `state.items`. Of every other item the player has as many as needed: exactly n where a test says `= n`, else 1,000,000.

- [ ] **Step 1: Tests.** The first two rows are the server's own cases from `npc/words.rs`.

| Test | Expected |
|---|---|
| `words_like_the_server` | `hi$`/"hi there" 0; `hi$`/"high" none; `hi`/"high" 0; `bye`/"say bye now" 4; `Hi$`/"HI" 0 |
| `numbers_like_the_server` | "bet 12 on 34": first 4, second 10, third none |
| `select_ends_the_search` | a one-condition rule with `select` beats a later one with three; not when the condition before `select` fails |
| `most_conditions_win` | three beat two, wherever they stand; the first of two equal ones wins |
| `words_in_order` | `present` then `kevin` fits "present for kevin", not "kevin present" |
| `quest_value_not_set_is_zero` | `questValue = 9`, `= 0` fits an empty state |
| `topic_is_cleared` | an answer that sets no topic leaves 0; one that reads the topic in its condition still sees the old one |
| `repeats_the_answer_before` | two repeats in a row run the actions of the third rule back, including its quest value |
| `takes_and_gives` | `delete` without count takes the session's amount; without an amount one; quest items are counted |
| `ordinary_items_are_there` | an item that is no quest item: `count = 1` fits, `count >= 5` fits, `count < 1` does not |
| `asks_for_a_chance_once` | `random = {1, 6}` in a condition calls `chance(1, 6)` once per evaluation, in file order |
| `unreadable_condition_is_uncertain` | the next fitting rule is taken, with `certain == false` |

- [ ] **Step 2: Implement. Run `test_npc_answer`.** Expected: PASS.

### Task 5: Chests, scripts and places

**Files:** Create `source/quest/quest_scripts.{h,cpp}`, `source/quest/quest_places.h`, `source/quest/map_quest_places.{h,cpp}`, `tests/test_quest_scripts.cpp`, `tests/test_map_quest_places.cpp` (full editor), `docs/editor/reading-server-files.md`.

**Interfaces:**
```cpp
struct ChestItem { uint32_t item = 0; int64_t count = 1; };
struct ScriptChest { uint32_t action_id = 0; uint32_t number = 0; std::vector<ChestItem> items; std::optional<Position> at; SourceRef where; bool certain = true; };	// main item first, then content
struct NumberTest { uint32_t number = 0; Compare compare = Compare::Equal; int64_t value = 0; };
struct ScriptTrigger { enum class Kind : uint8_t { ItemId, ActionId, UniqueId, Tile, Other }; Kind kind = Kind::Other; uint32_t id = 0; bool step_on = false; };
struct ScriptBranch {
	SourceRef where;
	std::vector<ScriptTrigger> triggers;
	std::optional<Position> at;
	std::vector<uint32_t> targets;	// item ids the item is used on
	std::vector<NumberTest> needs;
	std::vector<ChestItem> needs_items;
	std::vector<std::pair<uint32_t, std::optional<int64_t>>> sets;	// no value: computed
	std::vector<ChestItem> gives;
	std::vector<ChestItem> takes;
	bool certain = true;	// false: a condition could not be read
	bool separable = true;	// false: joins no numbers
};
struct ScriptSet { std::vector<ServerFile> files; std::vector<ScriptChest> chests; std::vector<ScriptBranch> branches; std::vector<SourceRef> unreadable; std::vector<FileProblem> problems; };
[[nodiscard]] ScriptSet ReadScripts(const ServerFiles& files, const std::function<std::optional<std::string>(const std::filesystem::path&)>& read, std::stop_token stop);

struct QuestPlaces {
	struct Npc { std::string name; Position at; };
	struct Chest { uint32_t action_id = 0; uint32_t item = 0; Position at; };	// every item with an action id
	struct Door { uint32_t number = 0; int64_t value = 0; Position at; };
	std::vector<Npc> npcs; std::vector<Chest> marked; std::vector<Door> doors;
};
[[nodiscard]] QuestPlaces FindQuestPlaces(const Map& map);
/// Same floor, one of the eight tiles around.
[[nodiscard]] inline bool Touches(const Position& a, const Position& b);	// in quest_places.h, so it links without Map
```

**Chests.** A chest is a table with `storageValue` and `item`, wherever it stands: in a table with action ids as keys (`[1232] = { storageValue = 232, item = {…}, content = {…} }`), or under a name that an arm hands to `onUseQuest(player, item, NAME)`. The second kind gets its action id and position from that arm, such as the four Annihilator chests (1203). A chest whose item id is code, or a named table no arm uses, stays with `certain == false`.

**Branches.** For everything else the reader follows `function`, `if`, `elseif`, `else`, `end` and makes one branch per arm that reads or sets a quest value.

- Read in an `and` chain: `X:getStorageValue(N)`, `math.max(X:getStorageValue(N), 0)` and `X:getItemCount(N)` with a comparison to a number; `target:getId()`, `item:getId()` and `item:getActionId()` `== N`; `toPosition` or `fromPosition` `.x/.y/.z == N`; `Game.isItemInPosition({x=…,y=…,z=…}, N)`. The tests of `item` narrow the triggers of the branch. Everything else makes the branch uncertain.
- Ignored, because it means nothing for a quest: `isItem()`, `isPlayer()`, `isCreature()`, `isPremium()`, and an early `if not target:isItem() then return … end`.
- An arm inside another needs the conditions of both. An inner arm that neither reads nor sets a quest value is part of the arm around it; when several such arms give the same item (as in `ice_pick.lua`), it counts once.
- `else` turns the one number test of the arm before it round; with more than one condition there it is uncertain.
- `sets` comes from `setStorageValue(N, V)`. `gives`: any item of `addItem(N, …)`, `Game.createItem(N, …)` and the N of `item:transform(N)`. `takes`: `removeItem(N, …)`, and the item of the trigger for `item:remove(…)` and `item:transform(…)`. Task 6 decides which of them matter.
- `Game.getStorageValue` belongs to the world, not to a player, and is skipped.
- A computed quest number goes into `unreadable` with its line. So does code outside any arm that sets a value after an early return with an unread condition; it is a branch too, but uncertain.
- `separable` is false when one arm joins several number tests by `or`.
- A trigger belongs to the latest `Action()` or `MoveEvent()` of that name, because many files declare `local moveevent` twice. Triggers registered in a loop are `Other`. `09` is the decimal number 9. A file whose blocks do not close is one `problem`.

- [ ] **Step 1: Tests for scripts**, with invented files in these shapes.

| Test | Expected |
|---|---|
| `reads_the_chest_table` | action id, number, item and content; a chest with `keynumber` counts one; an item id that is code is uncertain |
| `reads_a_chest_by_position` | the shape of the Annihilator: two named tables, action id 1203, each with its position |
| `one_branch_per_arm` | the shape of `crowbar.lua`: 297 from -1 to 1, 1 to 2, 2 to 3, and 228 from 1 to 2 with its position, four branches that share nothing but the trigger |
| `used_item_is_taken` | the shape of `letter_bag.lua`: trigger item 3217, target 3221, sets 244 = 2, takes 3217, needs nothing, certain |
| `step_on_a_tile` | `MoveEvent` with `aid(3031)`: needs 220 < 1, sets 220 = 1, `step_on` |
| `else_is_turned_round` | `if get(259) == 4 … else set(259, 0)`: second branch needs 259 ~= 4 |
| `gives_an_item` | the shape of `ice_pick.lua`: one branch, needs 306 = 1 and 307 = -1, gives 4837 once, sets 307 = 1 |
| `needs_an_item` | `getItemCount(3236) >= 1` and `removeItem(3236, 1)`: needs and takes it |
| `turns_one_item_into_another` | `item:transform(4865)` takes the trigger item and gives 4865 |
| `arm_that_only_asks` | needs 5 = 1 and only transforms a lever: a branch without `sets` |
| `second_handler_of_a_name` | two `local moveevent`, each with its own `aid`: each branch has the right trigger |
| `unread_condition` | `and os.time() > x` gives `certain == false` with the readable tests kept |
| `computed_number_is_listed` | `setStorageValue(rule.quest[1], rule.quest[2])` in `unreadable` with its line |
| `computed_value_is_kept` | `setStorageValue(259, x and 1 or 0)`: a branch that sets 259 without a value |
| `world_value_is_skipped` | `Game.setStorageValue(…)` gives nothing |

- [ ] **Step 2: Tests for places**, on a small map: `npc_at_two_places` (a spawn with an offset, and a second spawn with the same name: two places, centre plus offset), `finds_doors` (attributes 25 and 26; a missing value counts as 0), `finds_marked_items`, `touches` (all eight tiles yes; the same tile, two tiles away and another floor no).
- [ ] **Step 3: Implement. Run `test_quest_scripts` and `test_map_quest_places`.** NPCs come from `map.spawns` and `spawn->getEntries()`, doors from `ServerNumbersOf(item)`. Expected: PASS.
- [ ] **Step 4: Opt-in `[real]` test** `scripts_are_accounted_for` for 772 and 860: every line of the listed scripts with `:getStorageValue(` or `:setStorageValue(` outside a comment lies in a branch, a chest table or an entry of `unreadable`.
- [ ] **Step 5: Write `docs/editor/reading-server-files.md`** (Tasks 1 to 5, four parts, under 50 lines).

### Task 6: Steps, quests and rows

**Files:** Create `source/quest/quest_graph.{h,cpp}`, `tests/test_quest_graph.cpp`, `tests/support/quest_samples.h` (builders for small NPC sets and script sets, used by Tasks 6 to 9).

**Interfaces:**
```cpp
struct AnswerRef { std::vector<std::pair<uint32_t, uint32_t>> at; };	// NPC and rule; several NPCs for a shared answer
struct ChestRef { uint32_t chest = 0; };
struct BranchRef { uint32_t branch = 0; };
struct NumberSet { uint32_t number = 0; std::optional<int64_t> value; };
struct Step {
	std::variant<AnswerRef, ChestRef, BranchRef> from;	// quest files add their own kind later
	std::vector<std::string> who;	// NPC names, or empty
	std::vector<NumberTest> needs;	// its own conditions
	std::vector<NumberTest> needs_before;	// those of the answers that lead to it, when all of them ask it
	std::vector<NumberSet> sets;
	std::vector<ChestItem> gives; std::vector<ChestItem> takes;
	std::vector<Position> places;
	std::optional<uint32_t> door;	// index into QuestPlaces::doors: must be open first
	std::vector<uint32_t> maybe_doors;	// doors of this quest that touch no chest and are not linked
	bool certain = true;
};
struct QuestRow { std::vector<uint32_t> numbers; std::vector<uint32_t> steps; std::string name; };
struct Quest { std::vector<uint32_t> numbers; std::vector<QuestRow> rows; std::vector<uint32_t> steps; std::vector<uint32_t> doors; std::set<uint32_t> items; std::string name; bool hidden = false; };
struct Corrections;	// Task 8 fills it; defined here
struct QuestBook { NpcSet npcs; ScriptSet scripts; QuestPlaces places; std::vector<Step> steps; std::vector<Quest> quests; std::vector<uint32_t> single_chests; std::map<std::string, std::vector<std::string>> catalog_users; };
[[nodiscard]] QuestBook BuildQuestBook(NpcSet npcs, ScriptSet scripts, QuestPlaces places, const Corrections& corrections);
[[nodiscard]] const Quest* QuestOf(const QuestBook& book, uint32_t number);

struct Corrections {
	struct QuestName { uint32_t number = 0; std::string name; bool hidden = false; };	// the quest that holds this number
	struct Row { std::vector<uint32_t> numbers; std::string name; };
	struct DoorLink { Position door; Position chest; };
	std::vector<QuestName> quests; std::vector<Row> rows;
	std::vector<std::vector<uint32_t>> together; std::vector<std::vector<uint32_t>> apart;
	std::vector<DoorLink> doors;	// of the open map
};
```

Rules (spec, rule 1):
- **Groups.** Numbers an answer changes belong together, and with every number asked in its own conditions or in those of an answer that leads to it. Answer A leads to B when A sets the topic to a number B asks for with `=`; follow this back until nothing new comes. A separable branch joins the numbers it needs and sets. A chest joins the number of its table entry with those of a separable branch that is triggered by one of its items.
- **Greetings** (decided by the user after Task 7). A number that NPCs ask for in their greeting joins the quest these NPCs work for, when it is alone in its group, something sets it, and it is one quest for all of them. So 218, 278 and 285 belong to the Djinns.
- **Items of an answer.** Most answers name the item as `{ session = "type" }`, set by an earlier answer. Follow the values of `type` along the topics that lead there and in the order of the actions, because one answer can take the old type and then set a new one.
- **What is a step.** An answer or branch that changes a number of the quest. Also one that only gives an item which a step of the quest takes, asks for or is triggered by, if it needs a number of the quest itself or through an answer leading to it; without that limit every shop selling crowbars would join Postman. A chest whose number is in a quest with more than itself; the others go into `single_chests`. The same rule of a shared answer is one step for all its NPCs.
- **Items of a quest.** `items` holds what steps of the quest give and other steps of it take, ask for or use.
- **Rows.** The row of a step is the first number it changes and also needs with `=`, else the first number it changes, else the first number it needs, first its own and then `needs_before`. A chest goes into the row of the quest door it touches or is linked to. Rows and quests are sorted by lowest number.
- **By hand.** `apart` first (each list becomes a group of its own), then `together`. A row entry with several numbers makes one row of them. Numbers unknown in this version are ignored, not deleted. Of two names for one quest the lower number wins.

- [ ] **Step 1: Tests**, one invented case each: `conversation_joins_numbers` (asked in the first answer, changed in the third), `other_topic_joins_nothing`, `branches_of_one_script_stay_apart`, `unseparable_branch_joins_nothing`, `chest_joins_through_its_item`, `row_is_the_number_needed_and_changed`, `chest_is_in_the_row_of_its_door`, `answer_that_only_gives_the_item_is_a_step` (one that asks for a number of the quest; a shop with the same item is none), `item_from_the_session` (the second answer sets `type`, the third takes it), `takes_one_type_and_sets_another`, `shared_answer_is_one_step`, `needs_of_the_answer_before`, `chest_of_no_quest_is_single`, `together_and_apart`, `row_of_two_numbers`, `linked_door_guards_the_chest`, `unknown_numbers_are_ignored`, `catalog_users_are_named`.
- [ ] **Step 2: Implement. Run `test_quest_graph`.** Expected: PASS.

### Task 7: The pretend player, and the first look at the result

**Files:** Create `source/quest/quest_walk.{h,cpp}`, `tests/test_quest_walk.cpp`, `tests/test_quest_real.cpp` (full editor), `tests/support/quest_report.h`, `tests/support/real_client.h` (moved out of `tests/test_tfs_rust_roundtrip.cpp:540`, which then includes it).

**Interfaces:**
```cpp
struct Move {
	uint32_t step = 0;
	std::vector<std::string> said;	// from the greeting on
	std::vector<int64_t> chances;
	std::vector<uint32_t> possible;	// steps that were possible before this move
	std::vector<NumberChange> numbers; std::vector<ItemChange> items;
	PlayState after;
	bool certain = true;
};
struct Given { std::map<uint32_t, int64_t> numbers; PlayerFacts facts; };	// "needs first"
struct Walk { Given given; std::vector<Move> moves; size_t same_as_first = 0; };	// moves shared with the first walk
struct Avoid { std::set<uint32_t> steps; std::set<std::pair<uint32_t, std::vector<int64_t>>> results; };
struct QuestWalks { std::vector<Walk> walks; std::vector<uint32_t> not_reached; bool complete = true; };
[[nodiscard]] std::vector<Move> PossibleMoves(const QuestBook& book, const Quest& quest, const PlayState& state, const Given& given);
[[nodiscard]] Walk WalkOnce(const QuestBook& book, const Quest& quest, const Given& given, const Avoid& avoid, std::stop_token stop);
[[nodiscard]] QuestWalks WalkQuest(const QuestBook& book, const Quest& quest, std::stop_token stop);
```

**A move** is one step that changes a number of the quest or a quest item.
- A conversation starts with a greeting the NPC accepts in situation Address. Then it is searched breadth first over what was said, with every `Session` seen once, until an answer changes something. It ends at `idle`. If it ends there and has changed a number of another quest, the changed number stays and the player greets once more: Markwin calls his guards at the first greeting (222) and talks at the second. Both greetings are in `said`.
- Said are the words of rules that are a step, that lead to one by topic, or that set a session value one of them asks for. For each rule: the first word of each of its word conditions, without `$`, joined by spaces; plus `yes` and `no`. A rule that captures a number gets the numbers it is compared with, else 1.
- A chance tries every result. With more than 20 results it tries the lowest, the highest, and each number it is compared with together with its neighbours.
- A chest is possible when its number is not set and its door, if it has one, is open: the number of the door is exactly its value.
- A branch is possible when its `needs` and `needs_items` hold and the player has the triggering item, if that is a quest item. An uncertain branch is possible when its readable part holds. A branch that sets a computed value is never walked; it is shown as "see script", not as "not reached".
- Not set means 0 for NPCs and doors, -1 for branches and chests. Items that are not in `quest.items` are always there, as in Task 4.

**A walk** makes one move after another, only to states not seen in this walk, at most 500. A step that changes no quest number is made again in the same walk only while the player does not have the item it gives. Among the possible moves it prefers, in this order: one that lowers no number; a step not yet done in this walk; the row of the last move; the lowest number changed; the order of steps. Without the first two the Djinn walk swaps 287 between 1 and 2 for ever.

**All walks.** The first has nothing given. For every step not reached yet, more walks are tried until one reaches it:
1. For the NPC, the branch or the door of that step: every combination of values for the quest numbers it asks for that no step of the quest changes. A door asks for its number with exactly its value. The values are 0 and those that make each test true (`= v`: v, `> v`: v + 1, `~= v`: v + 1). At most 64 combinations. The same for sex, vocation and promotion where it asks for them.
2. Each earlier walk again, avoiding one step or one result of a chance that changed a number this step, or an answer leading to it, needs or sets.

New is a step no walk had before, or a step with another value for a number because of a chance, such as the second and third smell. For those, `Avoid::results` holds the results already walked. A walk with nothing new is dropped, and so is an earlier one when a later one has everything that was new in it. The kept walks are sorted: nothing given and nothing avoided first, then by most moves. At 300 walks for one quest it stops with `complete == false`; the window then says "search stopped" instead of "not reached".

- [ ] **Step 1: Tests**, invented quests.

| Test | Expected |
|---|---|
| `walks_in_order` | three answers for 0 to 1, 1 to 2, 2 to 3, written backwards in the file: walked forwards, `said` begins with the greeting |
| `quest_item_must_be_received` | an NPC takes a letter: only after the step that gives it; it is gone afterwards |
| `door_guards_the_chest` | chest only after the number of the door is right, and not at a higher number |
| `not_set_is_minus_one_for_scripts` | a branch that needs -1 and an answer that needs 0 are both possible at the start |
| `every_chance_is_tried` | a step only after a 6 is reached; three smells give three walks that share their beginning |
| `greets_again_after_being_sent_away` | the first greeting sets 222 = 1 of another quest and ends with `idle`; the step behind the second greeting is reached |
| `goes_forward_first` | one answer sets 7 from 2 to 1, another needs 7 = 2 and sets 8: the walk does the second one |
| `shop_answer_is_not_repeated` | an answer of the quest that only gives an item: one move |
| `door_of_another_quest` | a chest behind a door 327 = 1 that no step of the quest sets: a walk with 327 = 1 given reaches it |
| `computed_value_is_not_walked` | in neither a walk nor `not_reached` |
| `needs_a_number_first` | the NPC talks only with 278 = 2 or 278 = 3: two walks, given exactly that, none with nothing given |
| `needs_a_vocation` | reached with the druid given |
| `choices_exclude_each_other` | "yes" sets 9 = 1, "no" sets 9 = 2, each with a step behind it: two walks, `same_as_first` at the fork |
| `unreachable_step_is_listed` | needs 232 = 6 where 232 never passes 1 |
| `endless_quest_ends` | 5 = 1, 5 = 0, 5 = 1 … stops; so does a counter without end, after 500 moves |
| `repeats_are_moves` | 20 times bones gives 20 moves of one step |
| `walk_stops_on_request` | a stop asked for beforehand returns at once |

- [ ] **Step 2: Implement. Run `test_quest_walk`.** Keep the moves found for an NPC until a number or item it asks for changes; the Explorer Society tests about 3 million rules per walk without that. Expected: PASS.
- [ ] **Step 3: Opt-in `[real]` tests** in `test_quest_real.cpp`, on a copy of `npc/`, `scripts/`, `versions/` and the files of `world/forgotten`, for 772 and 860.

| Test | Expected |
|---|---|
| `postman_is_one_quest` | the quest of 227 holds exactly 227 to 251, in the rows 227, 228, 229, 230, 231, 233, 234, 235, 242, 244, 245, 246, 248, 249, 250 |
| `postman_can_be_finished` | a walk ends with 250 = 5 for each of the three smells, with nothing given |
| `postman_needs_its_parts` | avoiding the tour, the bones or the uniforms (each its own case; the bones are all four answers of Kevin, lines 114, 116, 119 and 122), no walk reaches 250 = 5 |
| `both_djinn_sides_are_reached` | the quest of 280: one walk with 278 = 2 given reaches Gabel, another with 278 = 3 reaches Malor; no walk reaches both |
| `originals_are_unchanged` | size, time and content of every copied file |

- [ ] **Step 4: Write the report.** `quest_report.h` has `std::string QuestReport(const QuestBook&, std::span<const uint32_t> numbers)`: quest, rows, each walk move by move with file and line, steps not reached; then all kinds of steps in all quests with their count (NPC conditions and actions by name, script triggers, chests, doors). A `[real]` test writes `build-arch/quest-report/772.txt` and `860.txt` for 227 (Postman), 280 (Djinns), 293 (Ape City) and 300 (Explorer Society), with the time for reading and for walking all quests.
- [ ] **Step 5: Stop. Show both reports to the user and wait for their answer.** This is the check from the spec before the window is built. Changes they ask for go into Tasks 6 and 7 first.

### Task 8: Names and corrections

**Files:** Create `source/quest/quest_names.{h,cpp}`, `tests/test_quest_names.cpp`.

**Interfaces:**
```cpp
class QuestNames {
public:
	[[nodiscard]] static std::expected<QuestNames, std::string> Load(const std::filesystem::path& file);	// a missing file is an empty one
	[[nodiscard]] Corrections forMap(std::string_view map_file_name) const;
	void nameQuest(uint32_t number, std::string name);
	void hideQuest(uint32_t number, bool hidden);
	void nameRow(std::vector<uint32_t> numbers, std::string name);
	void joinQuests(uint32_t a, uint32_t b);
	void takeApart(std::vector<uint32_t> numbers);
	void joinRows(std::span<const uint32_t> a, std::span<const uint32_t> b);
	void splitRow(std::span<const uint32_t> numbers);	// back to one row per number
	void linkDoor(std::string_view map_file_name, const Position& door, std::optional<Position> chest);
	enum class SaveResult : uint8_t { Saved, ChangedByOthers, Failed };
	[[nodiscard]] SaveResult save(bool overwrite_changes = false);
};
```
```json
{ "version": 1,
  "quests": [ { "number": 227, "name": "Postman", "hidden": false } ],
  "rows": [ { "numbers": [248, 249, 250], "name": "Advancement" } ],
  "together": [ [280, 278] ], "apart": [ [101, 102, 103, 104, 105] ],
  "doors": { "forgotten.otbm": [ { "door": [32569, 32023, 6], "chest": [32569, 32024, 6] } ] } }
```

Fields it does not know stay in the file. Output is sorted and indented with tabs, so a change is a small diff in git. Saving writes a file beside it and renames it, creates the folder `editor` when needed, and compares with `StampFile`/`FilesChangedSince` of `save_guard.h` first.

- [ ] **Step 1: Tests:** `writes_and_reads_back`, `missing_file_is_empty_and_not_created`, `unknown_fields_stay`, `damaged_file_is_not_overwritten` (`Load` gives an error with the line, the file stays byte for byte), `newer_version_is_refused`, `changed_file_is_reported`, `join_after_apart` (the later wish wins, no contradiction is kept), `split_gives_single_rows`, `doors_belong_to_a_map`, `same_content_same_bytes`.
- [ ] **Step 2: Implement. Run `test_quest_names`.** Expected: PASS.

### Task 9: Boxes, words and places on the screen

**Files:** Create `source/quest/quest_flow.{h,cpp}`, `tests/test_quest_flow.cpp`.

**Interfaces:**
```cpp
struct FlowBox { uint32_t step = 0; uint32_t times = 1; std::string title; std::string line; std::string effect; bool beside = false; bool reached = true; bool certain = true; };
struct FlowLane { std::string label; std::vector<FlowBox> boxes; };	// "", "or", "needs first: 278 = 2"
struct FlowRow { uint32_t row = 0; std::string name; std::vector<FlowLane> lanes; };
using ItemName = std::function<std::string(uint32_t item)>;
[[nodiscard]] std::vector<FlowRow> BuildFlow(const QuestBook& book, const Quest& quest, const QuestWalks& walks, const ItemName& item_name);

struct StepText { std::string title; std::vector<std::string> lines; std::string file; uint32_t line = 0; std::vector<std::string> shared_with; };
[[nodiscard]] StepText DescribeStep(const QuestBook& book, const Quest& quest, const QuestWalks& walks, uint32_t step, const ItemName& item_name);
[[nodiscard]] std::string QuestTitle(const Quest& quest);	// the name, else "Numbers 227 to 251" or "Number 47"

struct FlowSizes { float box_width, box_height, gap, row_gap, title_height, label_height, margin; };
struct FlowArea { size_t row, lane, box; float x, y, width, height; };
struct FlowPicture { std::vector<FlowArea> boxes; std::vector<float> row_tops; float height = 0; };
[[nodiscard]] FlowPicture LayOutFlow(std::span<const FlowRow> rows, float width, const FlowSizes& sizes);
[[nodiscard]] const FlowArea* BoxAt(const FlowPicture& picture, float x, float y);
```

- Rows stand in the order of their first move, steps nobody reached at the end of their row. The first lane is the first walk that has boxes in the row; another walk gets a lane only for boxes not shown yet.
- Moves of one step that follow each other in a row become one box with `times`, and the effect from first to last value: "234: 0 → 20".
- `beside` is true when the box was already possible before the box to its left.
- Wording: title "Kevin", "Chest", "Use crowbar", "Step on a tile"; line "say: hi, mission, yes"; effect "227: 4 → 5, gives present". Details add its needs ("needs 227 = 4"), those before it ("earlier in the talk: 227 = 4"), all NPCs of a shared answer, "see script", "not reached", "search stopped", "may be behind this door: 250 = 5", and "not on this map".

- [ ] **Step 1: Tests:** `repeats_become_one_box`, `branch_gets_its_own_lane`, `needs_first_is_named`, `possible_at_once_stands_beside`, `unreached_is_last`, `missing_place_is_said`, `shared_answer_names_the_others`, `uncertain_says_see_script`, `rows_wrap` (five boxes of 100 with gap 10 in a width of 350 give 3 + 2, and the height grows), `one_box_wider_than_the_window` (still one per line, no endless loop), `finds_the_box_under_the_pointer`.
- [ ] **Step 2: Implement. Run `test_quest_flow`.** Expected: PASS.

### Task 10: The window

**Files:** Create `source/ui/quests/quest_window.{h,cpp}`, `quest_flow_canvas.{h,cpp}`, `quest_step_panel.{h,cpp}`, `docs/ui/quest-window.md`. Modify `source/ui/map_window.{h,cpp}`, `source/ui/map_tab.cpp:64`, `source/ui/main_menubar.h:106`, `source/ui/main_menubar.cpp:514`, `source/ui/menubar/menubar_action_manager.cpp:104,303`, `source/ui/menubar/map_actions_handler.{h,cpp}`, `data/menubar.xml:119`.

**Interfaces:**
```cpp
class QuestWindow : public wxDialog { public: QuestWindow(wxWindow* parent, Editor* editor); ~QuestWindow() override; void DetachEditor(); };
struct QuestPicture { std::string npc; uint32_t item = 0; };	// both empty: no picture
class QuestFlowCanvas : public NanoVGCanvas {
public:
	void ShowFlow(std::vector<FlowRow> rows, std::vector<QuestPicture> pictures);	// one picture per box, in the order of the boxes
	void SelectStep(std::optional<uint32_t> step);
	std::function<void(uint32_t step)> on_select, on_jump;
	std::function<void(size_t row, wxPoint)> on_row_menu;
};
class QuestStepPanel : public wxPanel { public: void ShowStep(const StepText& text, size_t place_count); std::function<void()> on_jump, on_open_file; };
```

- [ ] **Step 1: Menu and life of the window.** Action `MAP_QUESTS`, "Quests..." in the menu "Map" under "Validate Spawns...", enabled when a map is open and `isTfsRust()`. `MapWindow` owns it in the same way as the spawn validator (Show, Close, Detach, Forget, deleter), and `~MapTab` closes it.
- [ ] **Step 2: Reading in the background.** On opening, version change and "Read again": `FindQuestPlaces` on the main thread with the loading bar, because the map is not safe to read from another thread. Then one `std::jthread` does `ListServerFiles`, `ReadNpcs`, `ReadScripts` and `BuildQuestBook`, puts the book into a slot guarded by a `std::mutex` and calls `CallAfter` with the run number only (it copies its function, so it cannot carry a `unique_ptr`). Then it does the same with the result of `WalkQuest` for each quest. The window owns the book in a `std::unique_ptr<const QuestBook>` and joins the thread before it replaces the book or closes. A call with an old run number is ignored. A correction by hand builds the book again from the files already read.
- [ ] **Step 3: Left side.** Search box, version choice ("8.60", "7.4 (approximate)"), list of quests by `QuestTitle` with the count of steps, "Single chests" as the last entry, a check box "Show hidden". Below it, how many files could not be read; a click lists them with file and line. A map outside a server folder shows one sentence that says so.
- [ ] **Step 4: Flow.** `LayOutFlow` for the current width, boxes with picture, title, line and effect, "×20", "+" between boxes that stand beside each other, arrows otherwise. Colours only from `Theme::Get`; not reached and uncertain differ by border and text, not by colour alone. While a quest is still being walked its place says "Reading...". Arrow keys move between boxes, Enter jumps. Item names come from `g_item_definitions`, NPC looks from `g_creatures.lookOf`; an NPC the creature list does not know has its name only.
- [ ] **Step 5: Details and jump.** Text of `DescribeStep`. "Go to map" uses `g_gui.SetScreenCenterPosition` and goes on to the next place with each click ("1 of 2"). "Open file" opens it with `wxLaunchDefaultApplication`; file and line can be selected and copied.
- [ ] **Step 6: Names and corrections.** Menu on a quest: Rename (also F2), Join with..., Take numbers apart..., Hide. Menu on a row: Rename, Join with row..., Split. In the details of a chest: "Behind this door..." with the quest doors, nearest first, and "No door". Each saves at once. `ChangedByOthers` asks "Read again" or "Overwrite"; `Failed` and a file that cannot be read are said and leave the file alone.
- [ ] **Step 7: Try it.** Start `build-arch/rme` with a copy of the server's `data` folder and `config.lua`, open `world/forgotten.otbm`, and check: Postman looks like its report; jump to Kevin (32569, 32018, 6); 7.72 and 8.60; light and dark theme; narrow and wide window; naming, joining and hiding, then opening again; closing the tab and changing the version while it still reads; a `.lua` file cut in half; `map750.otbm`; an ordinary map (menu entry is grey). Save screenshots for the user.
- [ ] **Step 8: Write `docs/ui/quest-window.md`** (four parts, under 50 lines).
- [ ] **Step 9: Run everything.** `tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure`, once without and once with the real folders. Expected: `100% tests passed`. Check with `git -C /home/jessec/TFS-RUST status --short` that the server folder looks as before.

## What cannot be checked here

The Windows build runs only in the CI after a push. How the window feels to use is for the user to judge. Whether a grouping matches the real quest can only be judged by someone who knows it; that is why Task 7 stops for the user.
