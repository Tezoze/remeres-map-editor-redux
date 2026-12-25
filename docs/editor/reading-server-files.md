# Reading the Files of a TFS-RUST Server

## 1. Pattern & Key Files
All in `source/quest/`, without wxWidgets. Nothing runs Lua: files are read as text, and every result knows its file and line.
- `server_files.h`: `ListServerFiles` gives the files the server reads for a version, with files of a version folder in place of the common ones. `StartVersion` reads only two version numbers from `config.lua`.
- `lua_reader.h`, `lua_statements.h`: text to tokens, tables of plain values, and statements as a tree.
- `npc_dialogue.h`, `npc_answer.h`: the rules of each NPC, and which answer it picks in a given state. Both follow `npc_dialogue.rs` and `npc/` of the server.
- `quest_scripts.h`, `script_condition.h`: quest chests, and every arm of a script that reads or sets a quest value.
- `quest_words.h`, `quest_flow.h`: every text about quests and steps, and the boxes with their places. The window and the text report share them.
- `quest_moves.h`, `quest_play.h`: which steps a player can do in a given state, and a game made of them.
- `quest_file.h` and others: quest files, see [quest files](quest-files.md).
- `script_logs.h`, `script_log_words.h`: quest logs that scripts make with `Game.createQuest`, below `scripts/quests/` only. They are shown, never changed.
- `quest_loader.h`: all of this in the background. See `docs/ui/quest-window.md`.
- `quest_places.h`, `map_quest_places.h`: NPCs, items with an action id and quest doors of the open map.

## 2. When to Use It
Do:
- Give every reader the file list and a `ReadFile` function. Tests hold a whole server in memory with `tests/support/quest_samples.h`.
- Show `problems`, `unreadable` and `certain == false` to the user. A gap that nobody sees is worse than a gap.
- Pass a `std::stop_token` when reading in the background. `FindQuestPlaces` needs the map and belongs to the main thread.
Don't:
- Don't write to the server folder from here. Only `QuestNames` (`quest_names.h`) does, and only `<data>/editor/quests.json`.
- Don't show or log the content of `config.lua`; it holds the database password.
- Don't include `map_quest_places.h` where `quest_places.h` is enough: it needs the whole editor.

## 3. Minimal Usage
```cpp
using namespace rme::quest;
const ServerFiles files = ListServerFiles(data_folder, 772);
const NpcSet npcs = ReadNpcs(files, read_file, stop);
const ScriptSet scripts = ReadScripts(files, read_file, stop);
const QuestPlaces places = FindQuestPlaces(editor.map);
```

## 4. Invariants & Pitfalls
- A quest value that was never set is 0 for NPCs, doors and quest files, but -1 for scripts.
- A script branch has the conditions of every arm around it, and the opposite of earlier arms and of an early `return` before it.
- `QuestWalks::complete` is false when a conversation or a search was cut short. Say so instead of "not reachable".
- Of a script log only what is written counts: numbers, texts, a `local` at the top that names a number or the table. Everything else is `computed`. `has_more` says that code may change the log later. Only what is known to be harmless leaves it false, such as `local quest = Game.createQuest(...)` and `quest:register()`; when in doubt it is true.
- `FreeNumber` takes every number in any quest file and script log of any version as used, also inside functions.
- An answer from a shared file such as `guards-thais` belongs to every NPC that uses that file.
- The readers follow the server. When its rules change, change them here too, and run the tests on the real files, which are skipped otherwise:
  `RME_TFS_DATA=<server>/data ctest --test-dir build-arch -R _real --output-on-failure`
