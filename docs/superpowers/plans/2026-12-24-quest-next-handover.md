# Quests: what comes next

Written on 24 December 2026, after steps 1 and 2; last updated on 25 December, after the server learned `wears` and `gives_experience`. **Start at "Next" under "Quest files: where they stand".** The Shattered Isles is a quest file on 8.60 now, with its quest log; 8.0 waits for NPCs and a map. For whoever starts the next piece of work.
How the finished parts were built, and every ruling, is in [the handover of steps 1 and 2](2026-12-24-quest-window-handover.md).

## Where things stand

- Map > Quests... lists the quests of a TFS-RUST server, shows each as a flow, checks them for mistakes and lets you play them as a pretend player.
- All of it is on `feature/tfs-rust-maps`, pushed to `origin`. There is no pull request. `feature/quest-window` is gone.
- The editor writes one file in the server folder, `data/editor/quests.json`: names and corrections. Playing and checking write nothing.
- All tests pass on Linux, with and without the real server files.

## Update, 24 and 25 December 2026

This section wins where the text below says something else.

- **The design of quest files is written:** [quest files](../specs/2026-12-24-quest-files-design.md). The owner approved it. It replaces part 4 below. A plain Lua table is decided. Parts 1 to 7 are built, see "Quest files: where they stand".
- **The map exists.** `/home/jessec/ausera-map-860/ausera.otbm` is converted to the ids of 8.60 and has Liberty Bay, the islands and all eight NPCs. Nobody has seen it in the game yet. 3289 of its 8440 item types are unknown to 8.0, so 8.0 needs a map of its own.
- **The Isles are finished as ordinary scripts for 8.60**, by another thread, on `private/860` in `/home/jessec/TFS-RUST-private` (`6beffb0e`). That thread goes on with other quests there: leave that folder alone, and take only its commits. Part 4 moved the first stretch, up to Meriana, into a quest file, and part 7 the rest.
- **The step 12184 = 2** is a rake (item 3452) used on a thread tree. It is in the quest file now. On the converted map the tree is item 26094 at 32421, 32770, 1. Models are `rake.lua` in `/mnt/storage2/AuseraServer-1.4`, also in its `canary-main`.

## Quest files: where they stand

Part 1, reading, checks, talks and reload, is finished: commit `26f9c9fb` on `feature/quest-files`, in the server worktree `/home/jessec/tfs-rust-quest-files`. All of `feature/quest-files` (parts 1 to 4 and 7) is part of `private/860` since the merge below, and pushed with it to the private repository. Where part 2, 3, 4 or 7 below says "not pushed", that was before. It started from `bb7895b0`, before the Isles thread had committed its work.

| Part | What | Where | State |
|---|---|---|---|
| 1 | Reading, checks, talks, `/reload quests`, `--check-data` | server | done, not yet tried in the game |
| 2 | Quest log for 8.0 and 8.60 | server | done, `30ec0fd4`, not yet tried in the game |
| 3 | Use, chest, door, walk | server | done after [its plan](2026-12-24-quest-files-part-3.md), `95f25802`, not yet tried in the game |
| 4 | "The Governor's Daughter", the errand and "peg leg", for 8.60 | server | built after [its plan](2026-12-24-quest-files-part-4.md) with option B: merge `9c7666ed` and `48aa57f2`, not yet tried in the game |
| 5 | The window shows, checks and plays quest files | editor | built after [its plan](2026-12-25-quest-files-part-5.md) with option B, `7f0da9b0` on `feature/quest-files-window`; not yet tried on a normal desktop |
| 6 | The window writes them, with undo | editor | built after [its plan](2026-12-25-quest-files-part-6.md) with option B on `feature/quest-files-writing`; not yet tried on a normal desktop |
| Extra | `wears` and `gives_experience`, quest logs of scripts, talks nobody can read | editor | built after [its plan](2026-12-25-quest-editor-new-fields-and-script-logs.md) with option A on `feature/quest-editor-script-logs`; compared with the server, see below |
| 7 | The rest of the Isles for 8.60 | server | built after [its plan](2026-12-25-quest-files-part-7.md) with option A, not yet tried in the game. 8.0 has no NPCs of the Isles and no map |

**Checked:** 3411 server tests, clippy and fmt. No own answer changes for any NPC of 7.4, 7.72, 8.0, 8.60 and 10.98 when no quest answer fits. `--check-data` gives the same as before for 7.72, 8.0 and 8.60. A reviewer approved the change.
**Not checked:** playing it with a client, and the LuaLS check of the CI (one small change in `reload.lua`).

**Decided while building, beyond the plan:**

- Items also have `charges`.
- `asks` does not go with `ends` or `teleport`.
- A bag is taken only when it is empty.
- One answer gives at most 500 things, with all that is in the bags.
- The same item cannot be in both `has` and `takes`.
- Taking is all or nothing. When it fails, the rest of the answer does not happen.

**Part 2, the quest log**, was built after [its plan](2026-12-24-quest-files-part-2.md) in the same worktree, on top of `26f9c9fb`. Its commit is `30ec0fd4`, not pushed.
Checked: 3421 server tests, clippy, fmt; `--check-data` finds nothing for 7.72, 8.0 and 8.60; a fresh reviewer approved it. Not checked: a real client. The limits of 49, 37 and 199 characters come from the 8.60 client and are assumed for 8.0.
With `data/quests/own/key.lua` in the folder, the test `shipped_quest_files_are_right` fails, because 7.72 has no Eleonore. Move the file away for a test run.

**Part 3, places** is commit `95f25802` in the same worktree, on top of `30ec0fd4`, not pushed. The code is in `core/src/quest_steps/` (which step, room and weight, doing it), `core/src/quest_place_checks.rs` (places against the map) and `content/src/quest_files/{places,shut}.rs`. `GameWorld::install_quest_files` sets the table of places.
Checked: 3467 server tests, clippy, fmt; `--check-data` finds nothing for 7.72, 8.0 and 8.60. A fresh reviewer found one real gap (a mistake such as forgotten braces opened the doors of the file) and some small ones; they are repaired, each with a test where one was possible. Not checked: a real client.
Decided while building:

- A tile whose step cannot run (no room, too heavy) sends the player back to where they came from.
- Rings that change when worn go into the bag first, as elsewhere in the server.
- Whatever the mistake in a file is, every door and chest that can be read in it stays shut.

Known and left: a teleporter that leads straight onto a barrier can leave a player standing on it. The guide says so.

**Part 4, the way to Meriana** is in the same worktree. The merge `9c7666ed` brings `private/860` up to `42b57660`, so **this branch now holds private 8.60 work and must not go to `origin`**, which is the public repository there. The move itself is `48aa57f2`. Neither is pushed.
The quest file is `data/versions/860/quests/the_shattered_isles.lua`. The old rules are deleted.
Checked: 3549 server tests, clippy, fmt. `--check-data` finds nothing for 7.72, 8.0 and 8.60 on the converted map, and on `forgotten.otbm` with 8.60 only that the tree is missing. 517 recorded talks are the same as with the scripts, except the 10 at Charlotta that the plan names. A fresh reviewer found one important gap, the second point below; it is repaired and the reviewer has approved. Not checked: a real client.
Found while building:

- The NPC libraries of 8.60 now need the script libraries. The tests of quest talks load them first, as the server does.
- The test world of 8.60 talked as before 8.2, one player at a time. `scripts_world` sets the codec now, and the old scripts were recorded again in that mode.
- `--check-data` on the converted map needs `useHouseAreaPrices = false`, because it has no `house-prices.ron` beside it.
- A release build warns about an unused import in `core/src/map_point.rs`. It was there before.

**Part 5, the quest window** is in this repository, on `feature/quest-files-window`, cut from `ef2efbac`: the code is `7f0da9b0`, its plan and this handover `32cb148c`. Neither is pushed. `origin` is public, and this handover names private folders and branches: ask the owner before pushing.
Checked: all tests on Linux. With the live data, which has no quest files, both reports are as before. With the worktree's data the way to Meriana can be played to its end. On Xvfb with a copy: playing, the locked menus, Hide and Show again, a file with a mistake and "Read again", the finding that the tree is not on the 7.72 map. Not checked: a normal desktop, the light theme, "Open file", and Windows.
`test_npc_dialogue_real` fails on the worktree's data, before this work too: 25 NPCs there cannot be read in full, and the list in the test names 9.
**Known gap: the window does not know what those NPCs do.** Functions build their answers, for example `setQuest(Isles.MERMAID, 1)` from `NpcTalk`, and the window only reads plain tables. The new ones are mostly NPCs of the Isles: Raymond Striker, Chondur, Ariella, Klaus, Morgan, Sebastian, Duncan, Vulturenose and both Jack Fates. The finding "answers are made by a function, no quest value in it" names such a file; it does not mean that the NPC has no part in a quest.
For the Isles the gap is closed: their missions are in the quest file since part 7, and the window walks the quest to its end. Other quests with such helpers still have it.

**Part 6, writing quest files** is on `feature/quest-files-writing`, cut from `feature/quest-files-window`, and not pushed. How it works: [writing quest files](../../editor/quest-files-writing.md).
Checked: all tests on Linux. Every quest file of the worktree comes back equal, The Shattered Isles byte by byte, and checking a draft takes about 1 ms there. The server read a file of the writer with every field. On Xvfb with a copy: editing, undo, saving, a new quest with a chest, a file changed by others, changing the version, closing the tab and quitting with unsaved changes. Not checked: a normal desktop, the light theme, scaling above 100 %, Windows, and opening a map for another client with unsaved changes.

**The editor part of Blood Brothers** is on `feature/quest-editor-script-logs`, cut from `feature/quest-files-writing`, and not pushed. The window knows `wears` and `gives_experience`, shows the quest logs that scripts make, begins a talk with "hi" when the greeting of an NPC cannot be read, and accepts a `script` step in any file of `lib/`, `npc/` and `scripts/`.
Checked: all tests on Linux. The reports on the live data and on the worktree's data are as before; on a copy of `private/860` they gain the two script logs. With the excerpt of the write-up as a quest file there, Julius and Lisander are walked without a change to their files, and the old script log is named as "twice". On Xvfb with a copy: the logs in the list, searching, reading again with files added and removed, and adding, changing, removing, undoing and saving a worn item.
Not checked: a normal desktop, the light theme, "Open file", and Windows.
**Compared with the server** on 25 December, at `2adc8f59` on `private/860`, which knows both fields since `fb340394`. 58 small quests, right and wrong, each in an answer and in a place: both programs leave out the same ones and give the same reasons, except for 8. Those are four mistakes in `wears` that need the item list: no such item, nobody can wear it, two for one slot, something beside a two-handed weapon. The window names them too since [its plan](2026-12-25-quest-worn-item-checks.md) was built with option A on `feature/quest-worn-checks`, and does not save them. Checked again with every item of 8.60 alone and all pairs and triples of 16: 48,261 messages, the same in both programs. On Xvfb with a copy: gold coins and two pairs of boots are refused, a necklace with boots is saved. Commit `24514bbf`, not pushed.
**Easier editing**: [its plan](2026-12-25-quest-editor-easier.md) is built with option A on `feature/quest-editor-easier`, cut from there. "+ Add an item" opens the picker at once, "Wears" offers only what can be worn, empty fields are called "Missing: ...", a grey "Save" says how much there is to fix, and answers with the same words show what they ask for. Tried on Xvfb with a copy. "+ Add a number" begins with one that is not there yet (`fix/quest-add-number`).
The server takes what the editor writes, and all five quest files of 8.60 come back byte by byte. The 18 tests of `test_quest_real` pass with that data. `test_npc_dialogue_real` still fails on it: its list of NPCs that cannot be read in full is an older one, and seven NPC files there, such as `barry.lua`, have no `NpcType("name")`. Blood Brothers can be walked to its end. "Show Julius the blood crystal" has a version with "no way found", and that is right: it is for a player who already has a charged crystal, which takes `state` 12, so at 11 it can only come from another player. "The tear of A Fading Memory" had one too, and that was a mistake of the window: `has` in an answer that does nothing did not make its item one of the quest (fixed on `fix/quest-item-only-asked-for`).
**Missions first**: [its plan](2026-12-25-quest-missions-first.md) is built with option A on `feature/quest-missions-first`. A quest with a log is shown by its missions, with "Other steps" and "Also possible" folded at the end; a mistake has a red frame around its field, and a click on its message puts the cursor there; the findings have a box "Only this quest". Tried on Xvfb with a copy of `private/860`. Not checked: a normal desktop, the light theme and Windows.
**To the place of a step**: [its plan](2026-12-26-quest-go-to-place.md) is built with option A on `feature/quest-go-to-place`. A jump marks its tile, the 93 script steps of NPCs have a place, and "Go to where it leads" follows a teleport. 48 script steps name a library and have none; option B of the plan would let a quest file say it. The NPCs of 8.60 are only on the converted map, not on `forgotten.otbm`; for the window it must lie in the `world` folder of the data. Tried on Xvfb with copies. Not checked: a normal desktop, the light theme, Windows, high DPI.
**The live server in `/home/jessec/TFS-RUST` (`bb7895b0`) reads no quest files at all yet.** They take effect there only after an update to `private/860`.
Known limit: "Killing in the Name of..." makes its missions in a loop, so only the first is shown, with a line that there are more.
A fresh reviewer approved it. Two rare cases are left: when two script logs share one Lua table, a change made through the result of the first is not noted at the second, and two such logs in different branches of an `if` both get the last name.

**Part 7, the rest of The Shattered Isles** is `5fa897ec` in the server worktree on `feature/quest-files`, on top of `48aa57f2`, not pushed; here only the test `way_to_meriana_can_be_played` changed. The quest file has 31 talks, 30 places and 15 missions in the log. Six things stay scripts, each named by a `script` step: the storm, the mushrooms, the trip to Nargor, the catapults, Vulturenose and the pirate outfit. The table is in `docs/860/SHATTERED_ISLES_860.md` there.
Checked: 3556 server tests, clippy, fmt. `--check-data` is as before for 7.72, 8.0 and 8.60. 6124 talks with 15 NPCs were recorded with the old scripts and are the same with the quest file; each begins with "hi". Turtles, teleporters and the barrier lead to the same places. The window walks the quest to its end (87308 = 13). Not checked: a real client.
Players notice: Elvith, Karl, Sandra and Eremo speak about the quest only after a "hi", only the seven nests on Nargor give an egg, Chondur leaves a corpse with loot in it to the player, and the quest is completed in the log only with all 15 missions.
**The merge with `private/860` is done** (`a3b0391c`, by the other thread). It had to settle these six files:

- `crates/tfs-rust-content/src/quests.rs`, `crates/tfs-rust-core/src/quest_log.rs` and `docs/OWN_CONTENT.md`: as before part 7.
- `860/npc/lib/shattered_isles.lua`: delete it. Only the rule for Hjaern is left in it, and `private/860` has repaired Hjaern himself. Then `ERRAND` in `860/scripts/lib/shattered_isles.lua` has no reader left and goes too.
- `860/scripts/actions/map/shattered_isles.lua`: take the short file of part 7 and add `or BloodBrothers.burnTwines(player, target)` to the fire bug.
- `docs/860/SHATTERED_ISLES_860.md`: take the one of part 7, without the line about Hjaern.

Repaired in the window afterwards: a `script` step that sets nothing says "done by a script" and is no finding any more, and a row has the name of the mission with the most texts for its number.
Seen on the way: the editor writes `numbers` on one line, 420 characters here.

**Next:**

1. The owner tries parts 1 to 4 together with an 8.60 client on the converted map: from Eleonore to Meriana, and the log at each step. The worktree has no `config.lua`. It needs one, made from `config.lua.dist`, with `clientVersion = 860`, a test database (never the live one) and `useHouseAreaPrices = false`. Start with `TFS_MAP_OTBM=/home/jessec/ausera-map-860/ausera.otbm`.
   `data/quests/own/key.lua` there is the example of the guide, left out of every commit on purpose. Move it away for a full test run.
2. The owner tries part 5 in the window, on a **copy** of the worktree's `data/` with a `config.lua` that holds only the version 8.60. What to try is at the end of [its plan](2026-12-25-quest-files-part-5.md).
3. The owner tries part 6 on the same copy. What to try is at the end of [its plan](2026-12-25-quest-files-part-6.md).
4. Done by the other thread on `private/860`: the merge, both fields, Blood Brothers as a quest file (`7de2a2da`), and quest logs for six more quests (`2adc8f59`). The Ice Islands, The Inquisition and In Service of Yalahar are quest files with a log, their talks still scripts. Nobody has seen any of it in a client.
5. The owner tries the worn items in the window, on the copy of point 2: add gold coins to "Wears" of an answer; the mistake is named and "Save" is grey.
6. The owner tries part 7 with a client. What to try is at the end of [its plan](2026-12-25-quest-files-part-7.md).

The page for people who write quests is `docs/QUEST_FILES.md` in the server. `.gitignore` there hides new files in `docs/` unless they are named in it.

## Read first

1. [AGENTS.md](../../../AGENTS.md): hard rules. No code before the user has approved a plan.
2. [The design](../specs/2026-12-24-quest-flow-design.md), above all "Step 3 in outline" and "Left out on purpose".
3. [Quest window](../../ui/quest-window.md) and [reading server files](../../editor/reading-server-files.md): how the code works.

## What the user decided

24 December 2026:

1. **The quest log of 8.0 and 8.60 is needed.** Quest files must fill it, so it is part of their design from the start.
2. **Next comes The Shattered Isles, for 8.0 and 8.60.** It takes the place of "a small new quest" as the first use of quest files.

## The Shattered Isles: what is there and what is missing

Looked up in `/home/jessec/TFS-RUST` at `bb7895b0`. The Isles came with 7.8, so both versions have them.

| Part | 8.60 | 8.0 |
|---|---|---|
| NPCs | there: Eleonore, Raymond Striker, Charlotta, Chondur, Marina, Ocelus, Hjaern, Jack Fate on Goroma and others, in `versions/860/npc/scripts/` | missing; 8.0 reads `versions/800/`, then `data/`, never `versions/860/` |
| Monsters, such as pirates and quara | there, in `versions/860/monster/` | missing, there is no `versions/800/monster/` |
| Map: Vandura with Liberty Bay, Meriana, Goroma and the other islands | converted, but not yet in the server folder or seen in the game | missing |
| Levers, chests, tiles and other steps outside the talks | missing: no script uses these quest numbers | the same |
| Quest log | the server can send it; `data/XML/quests.xml` holds only an example | the same |

What 8.60 has can move down to `versions/800/`, because 8.60 reads that folder too. Only what 8.60 changed stays in `versions/860/`.
The 8.60 NPCs are generated and hold things younger than 8.0, such as tasks for killing monsters. They cannot be copied as they are.

The NPCs already use these quest numbers, named in comments as `TheShatteredIsles.*`. Keep them, saved characters may have them:

| Number | Name | Number | Name |
|---|---|---|---|
| 12175 | Questline | 12181 | AccessToMeriana |
| 12176 | Shipwrecked | 12182 | TheCounterspell |
| 12177 | APoemForTheMermaid | 12184 | TheGovernorDaughter |
| 12178 | AccessToGoroma | 12185 | TheErrand |
| 12179 | ADjinnInLove | 12186 | WoodPiecesGiven |
| 12180 | AccessToLagunaIsland | 12187 | DragahsSpellbook |

86117 is DefaultStart. The findings of the quest window already show a gap: Eleonore asks for 12184 = 2, but nothing sets it. That step happens outside the talks and does not exist yet.
Use the window in 8.60 as the list of work: what it calls "never true", "nothing sets it" or "no way found" in the quests of 12175, 12177 and 12182 is what is missing. Since the scripts of the Isles came in, look in the NPC's file first: the window cannot read answers made by functions, see "Known gap" under part 5.

## What to do, in this order

For quest files, the table above counts instead of part 4 here.
Each part needs a design and a plan approved by the user before any code. Parts 3 to 5 change the server.

### 1. The user tries the quest window

Nobody has used it on a normal desktop yet, only on Xvfb. A quick look before building on it:

- Playing a quest they know well: does it match the game?
- Which findings are real, which are on purpose, which are wrong claims? A wrong claim is a bug of the editor.
- Scaling above 100 %, "Open file" with a real program.

### 2. The editor opens TFS-RUST maps with 8.0 and 8.60 items

Without this nobody can draw the Isles. `data/clients.toml` has TFS-RUST clients for 7.72 and 7.55 only. Its 8.00 and 8.60 entries are for other servers.
Needed: an entry for each, with rules versions 800 and 860, the picture files of these clients, and brush folders in client ids, made by `tools/tfs_rust/generate_brush_data.py` and `generate_creatures.py`. The first knows only the 7.72 and 7.55 clients today. The second already reads the folders of 8.0 and 8.60 when the client entry has that rules version.
Mind the numbers: map and scripts use 7.72 / 8.0 ids, and `versions/860/item_changes.ron` gives the 8.60 picture through `disguise` (`docs/860/ITEM_IDS_860.md` in the server).
See [items.ron mode](../../editor/items-ron-mode.md) and [client id brush data](../../editor/client-id-brush-data.md).

### 3. The map of the Isles

The largest piece. The 7.72 map must stay without the Isles, so 8.0 and 8.60 need a map of their own or another way to add the area; `mapName` in `config.lua` picks the map.
It needs the town with its temple, houses, spawns, NPC places and the boats there and back.

### 4. Quest files with the quest log (step 3 of the design)

One file per quest that the server and the editor both read. Design it on one mission of the Isles, best "The Governor's Daughter": it has talks and one step outside them, the missing 12184 = 2.

1. *Server:* load and check quest files, then merge their answers into those of the NPC. Normal talk must not change. This is the hardest part and its tests come first.
2. *Quest log:* a quest file names the quest, its missions and the text for each value. The server has the log itself: `crates/tfs-rust-content/src/quests.rs` reads the XML, `crates/tfs-rust-core/src/quest_log.rs` answers the client. Quest files feed the same `QuestCatalog`. 7.72 has no quest log and must not change.
3. *Editor, reading:* the window shows a quest file like any other quest, with its log texts. `quest_graph` does not ask where a step comes from, so flow, checks and playing should work with little change. New check: a value without a text in the log.
4. *Editor, writing:* creating and editing, with an undo of its own. Chests and doors on the map use the undo of the map.

The kinds of steps are counted at the end of `build-arch/quest-report/860.txt` (see "How to run it").

### 5. The quests of the Isles

Mission by mission, for 8.0 first where it is the same in both. Each one is done when the quest window plays it to its end without a gap in both versions, the quest log shows every stage, and `--check-data` is clean.

### Beside it

- **Windows.** `source/quest/` and `source/ui/quests/` were never compiled with MSVC, and the code uses C++23 ranges a lot. Build with `cmd /c build_ninja.bat` and run the tests. The CI builds Windows only for `master` and for pull requests.
  Its last build of `master` (23 December 2026, before this work was merged there) failed; look at why before blaming the quest code.
- **Real mistakes in the server files** that the findings show are repaired in the server repository. Most NPC files are generated: an edit is lost when the generator runs again, unless the first line is deleted.
  Kevin's 232 = 6 is in the original 7.72 file too.
- **Names** for the quests of the newer 8.60 NPCs. They still show numbers.
- Moving old quests into quest files (step 4 of the design) comes later, and only where it pays off.

### Where to look in the server

| What | Where |
|---|---|
| Which folder counts for which version | `crates/tfs-rust-common/src/data_paths.rs`, `docs/860/DATA_OVERLAYS.md` |
| How the 8.60 NPCs were made, and which quests stop partway | `docs/860/NPCS_860.md`, `tools/npcs-860/` |
| Which answer an NPC picks | `crates/tfs-rust-core/src/npc/match_rule.rs` |
| Numbers kept for the owner, 50000 to 59999 | `OWN_IDS` in `data_paths.rs`. The Isles do not need them |
| Tests that watch quest numbers and generated NPCs | `edited_scripts.rs`, `quest_chests.rs`, `npc_import_drift.rs` in `crates/*/tests/` |
| Checking all files without a start | `tfs-rust --check-data` |

## Questions for the user

1. **Does "create The Shattered Isles" mean the whole of it**, map area, NPCs, monsters and quests? This document assumes yes.
2. **Where does the map come from:** drawn anew, or taken from a map they have? This decides the size of part 3.
3. One map for 8.0 and 8.60 together, beside the 7.72 one? Recommended, because both have the Isles.
4. How true to the original: which missions and which rewards, and which source counts when sources differ? The server's rule for 8.60 is TibiaWiki as of 8.60 first.
5. Is a plain Lua table fine as the format of quest files? Recommended: the editor can already read those.
6. Which branch of the server is the work based on? It is on `private/860` now.

Answered since: 2 (the converted map), 5 (yes), 6 (`feature/quest-files`, which contains `private/860` up to `42b57660`).

## Known small faults

None of them shows in the real files as of today, except the last two. Details are in "The review of step 2" of the other handover.

- Calculated quest numbers such as `base + 3`, or a file that cannot be opened, can lead to a wrong "nothing sets it".
- Action ids registered from a table, or compared through a variable, can lead to a wrong "chest on the map without an entry".
- With two `NpcType` in one file, only the unreadable places of the second are looked at for quest values.
- A `setStorageValue` inside the condition of an `if` is not seen.
- The list of findings loses its selected line when the checking ends.
- After one talk that is too large, the status of a game says "There may be more" to its end.

## How to run it

```sh
tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure
```

The tests on the real files, which also write the two reports to `build-arch/quest-report/`:

```sh
RME_TFS_DATA=/home/jessec/TFS-RUST/data RME_TFS_CLIENT_772=/home/jessec/Downloads/Tibia772 \
  ctest --test-dir build-arch -R real --output-on-failure
```

## Pitfalls

- `feature/quest-files` holds private 8.60 work since the merge. Never push it to `origin` of that worktree, which is public.
- `/home/jessec/TFS-RUST` is the live server. `/mnt/storage2/TFS_RUST` is an older copy with other quest doors and chest ids.
- `config.lua` holds the database password. Read only the version numbers from it, and never print it.
- Try the window on a copy of `data/` with a `config.lua` that holds only the version, never on the real folder.
- No server content in this repository. The reports stay in `build-arch/`, which git ignores.
- `config.toml` in the root is the editor's own settings. It is ignored now; do not add it.
- `test_tfs_rust_real_maps` always says "Skipped", also before this work.
