# Quest Files in the Editor

## 1. Pattern & Key Files
A quest file is a Lua table of a TFS-RUST server that holds one whole quest. The editor reads it as text and shows, checks and plays it. How it writes them: [writing quest files](quest-files-writing.md). The format is `docs/QUEST_FILES.md` in the server. All in `source/quest/`:
- `quest_file.h`: one file to typed data, or its mistakes. `quest_file_set.h`: all files of a version, compared with the NPCs and with each other.
- `quest_talk.h`: `JoinTalks` puts the answers before the rules of the NPC, as the server does.
- `quest_file_steps.h`: what a file means for steps, quests, doors and scripts, and where a step leads (`DestinationsOf`). `quest_file_words.h`: what only a file knows about a step.
- `quest_missions.h`: which mission of the quest log a step belongs to. `quest_flow.h` groups the picture by it. `played_log.h`: what the log says for the numbers of a player, shown while playing.
- `server_lists.h`: the lists of the server that files are compared with: `worn_items.h` (items and where they are worn, for `wears`) and `server_outfits.h` (`outfits.xml`, for `gives_outfit`).
- `quest_place_checks.h`: compares the places with a map through `LookAt`; `LookAtTile` in `map_quest_places.h` is the real one.

## 2. When to Use It
Do:
- Follow the server: `quest_files/` and `quest_steps/` there. When its rules change, change them here and run the real tests, see [reading server files](reading-server-files.md).
- Ask `Quest::file` before anything is offered that would change a name, a row or a group.
- Ask `Step::isCertain()` whether everything about a step is known. `Step::certain` leaves out the door in front of it.
Don't:
- Don't call `JoinTalks` twice for one `NpcSet`. `QuestLoader` does it once after reading, and a correction only groups again.
- Don't treat an unset number as -1 here. It is 0 for quest files, also at a chest.

## 3. Minimal Usage
```cpp
NpcSet npcs = ReadNpcs(files, read_file, stop);
const ServerLists lists = ReadListsOf(root, version, read_file);
QuestFileSet quest_files = ReadQuestFiles(files, read_file, npcs, lists, stop);
JoinTalks(npcs, quest_files);
const QuestBook book = BuildQuestBook(std::move(npcs), std::move(scripts), std::move(quest_files), places, corrections);
const std::vector<Finding> findings = CheckPlaces(book, [&](const Position& at) { return LookAtTile(map, at); }, item_name);
```

## 4. Invariants & Pitfalls
- What the server leaves out is left out here, and stands first under "Mistakes" with file and line (`FileProblem::is_mistake`). Of what needs the server's lists only `wears` and `gives_outfit` are checked; the rest stays with its `--check-data`.
- One file is one quest with a closed group of numbers. Its names come from the file; the user can only hide it. Steps of others that set its numbers are shown in it.
- An answer that does something is a box. A step that changes no number and no item can be done whenever it fits (`Step::counts_always`).
- For a `script` step the window believes the file, and leaves out the arms of that script which set the same.
- A `script` step stands where its NPC stands, when the script is the file of an NPC (`NpcsOfScript`). For any other script nothing says where; its positions are not guessed.
- A file without a number, or without a step to show, is not in the list. It is a finding.
- What any answer of a talk asks for with `has` or `wears` counts as an item of the quest when a step gives it, also when that answer is no box.
- `wears` is kept, like `has`. The pretend player puts on what they have: an item of the quest must be given first. The same item twice, or also in `takes`, is a mistake. So is what nobody can wear, alone or together. That comes from `items.ron` and its changes, not from the item list of the map, which lacks items without a picture.
  When those files cannot be read, `wears` is not compared, and one finding says so. The same goes for `outfits.xml` and `gives_outfit`.
- `adds` counts: `Step::adds` has the amounts, and `Step::sets` the same numbers without a value. The search takes states that differ only in a counter nobody asks for as one (`AlikeStates`), and stops after 500 moves of one player, so an endless counter ends. A counter that nothing asks for is therefore shown once or twice, also when the log has texts for more values.
- A talk with an NPC whose own rules cannot be read begins with "hi", but only when a quest file speaks for it. The quest says so once per NPC, as a `QuestFileNote` with `unread`: no mistake.
  An NPC that is not found stays a mistake, also when it may be in a file nobody can read: the server refuses such a quest.
- A quest log that a quest file and a script both make under one name is a finding. The log of a file lists its quest from the value of `starts` on, or without `starts` as soon as one mission is shown. All missions complete it, or any one with `one_completes`. In its texts `{name}` is the value of a number, 0 when it was never set.
- A step belongs to the mission whose text fits a number that the step sets, else a number that it needs. A step that has neither follows the step before it in the file. What fits no mission stands in "Other steps", and what the walks do not need and sets no number of a mission in "Also possible"; both begin folded. `Quest::rows` is not changed by this, so a mission or group has no `FlowRow::row` and no row menu.
- Of several steps at one place the first that fits is done, also across files.
- Known limits: a quest value that only a helper of a library writes, or a function called by another one, is not seen in the script of an NPC. A number named by a library, such as `Isles.OUTFIT`, is not known either, so "nothing sets it" can be wrong there.
  Keys with different numbers look the same when playing. The pretend player is premium, has level 200 and never loses an item, so the answer for a lost one shows as "no way found".
  An answer that takes more than 1,000,000 gold is not reached. A step that takes the same item many times after it can no longer be got may show as not reached. Neither is a step that only runs because an earlier one at its place asks for a number of another quest.
  A chest behind a door that asks for more than numbers, or in several ways, is uncertain.
