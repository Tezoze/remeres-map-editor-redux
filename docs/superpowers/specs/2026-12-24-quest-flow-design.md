# Quests in the map editor: design

Status: direction chosen by the owner on 24 December 2026: quest files on the server are the goal, reached through the window that reads today's files.
This document is the approved design of steps 1 and 2. Step 3 gets its own plan.
Example quest: Postman. Server folder: `/home/jessec/TFS-RUST` (branch `feat/860-shard`).

## What you get

A window "Quests" for TFS-RUST maps. It lists the quests of the server and shows each one as a flow:
one row per part of the quest, one box per step, in the order a player does them. A box says who to talk to,
what to say, what is given or taken, and which quest number changes. Clicking it moves the map to that place.

It comes in four steps:

1. **See** (editor only). The list, the flow, the details of a step, jump to the map.
2. **Play and check** (editor only). Walk through a quest step by step as a pretend player. The editor names steps nobody can reach.
3. **Quest files** (server and editor, own plan). The server learns to read one file per quest. The window creates and edits these files. The first ones are those of The Shattered Isles.
4. **Move old quests** (one at a time, only when it pays off). Postman is a good first one. Until then an old quest stays as it is and is shown read-only.

Steps 1 and 2 change no game file. The NPC editor and the monster editor follow with their own plans and reuse the file reader of step 1.

## 1. Code audit and root cause

### The server has no quests, only numbers

A player has numbered quest values. NPCs, chests, doors and scripts read and change them.
Nothing says "these belong to the Postman quest", in which order they come, or what they are called. That is why a quest is hard to follow today.

Postman uses 227 to 251, spread over these places:

| Where | What it does | Example |
|---|---|---|
| `data/npc/scripts/*.lua` | 19 NPCs change a number | Kevin, after "member" and seven times "yes": 227 = 1 |
| `data/scripts/actions/map/quests.lua` | 3 chests give an item once | action id 1232 gives the present, sets 232 |
| `data/scripts/actions/tools/crowbar.lua` | the jammed mailbox | at 32013, 31562, 4: 228 goes from 1 to 2 |
| `data/scripts/actions/quests/letter_bag.lua` | Santa's mailbox | 244 = 2 |
| `forgotten.otbm` | quest doors | the door at 32569, 32023, 6 opens with 231 = 1; rank doors with 250 = 5 |

### It can be derived

NPC dialogue is data: each rule has conditions (`when`) and `actions`, with fixed names. Tried with throwaway scripts on the real files:

- Joining numbers that one conversation reads and writes gives 27 groups on the 7.72 files. 19 of them are a single number. The large ones are real quests: Postman with 24 of its 25 numbers,
  the Djinns, the Ape City, the Explorer Society. The missing number of Postman, 247, comes from a chest: its letter bag is what `letter_bag.lua` uses.
- On the 8.60 files the same method gives 22 groups. Henricus sells all blessings there and so joins five of them into one group. Grouping needs a way to correct it by hand.
- A program that talks to the NPCs like the server does walks Postman from start to Archpostman in 67 steps, on the 7.72 and the 8.60 files. It takes under a second.
  For this test the three chests, the two scripts and what must be done before them were typed in by hand.
- Those conditions matter. With every item in the bag and no closed doors the same program is Archpostman after 9 steps, because `letter_bag.lua` does not ask how far the player is.
  Two rules find them without typing: a quest door that touches a quest chest guards it (all 3 in Postman, 15 on the whole map), and an item that the quest itself gives must first be received.
- It also showed what a check is good for. Kevin line 90 asks for 232 = 6, but 232 never gets above 1, so "uniform" does nothing there.
  The original 7.72 file has the same mistake.

### What makes it harder

- **Scripts are programs.** 82 script files use quest values. 152 calls name a plain number, 7 compute it. The editor can find the plain ones and often their place, but not always the condition.
- **Shared answers.** 64 NPCs of 7.72 and 72 of 8.60 take part of their rules from `npc/catalogs/`. Most of the Explorer Society is in `explorer.lua`, used by Angus and Mortimer. A change there changes every NPC that uses it.
- **Two sides, and quests that need another number.** A player can take only one side of the Djinn quest, and its NPCs talk only when 278 is 2 or 3. That is asked in the greeting, so 278 did not land in the group by itself. Since the user looked at the first reports, a number asked in greetings joins the quest of these NPCs when it is one quest for all of them.
- **Not yet set.** A number the player never had is 0 for NPCs and doors, but -1 for scripts. 17 scripts ask for -1.
- **Numbers without an NPC.** 26 numbers appear only in scripts, for example most of the Ankrahmun tombs.
- **Versions.** `config.lua` runs 8.60 now. There the server reads `versions/860/`, then `versions/800/`, then `data/`. 8.60 has its own Kroox, Lokur, Olrik and others, but uses the 7.72 Kevin.
  Changing Kroox in `data/` does nothing on your 8.60 server.
  The other way round, changing Kevin changes him for every version. 7.4 and 8.0 also change rules while loading (`shops_740.lua`, `spells_740.lua`, `busy_800.lua`), so their files are not exactly what the game plays.
- **Generated files.** All 337 NPCs and 22 catalogs of 7.72 say "Do not edit by hand", and so do most files for 8.60. Three programs write them: `import-npcs`, `build_npc_trades_860.py` and `build_blessings_860.py`.
  Running one again removes every edit without a word. The server test `npc_import_drift` also fails on an edited file when the original `.npc` files are there.
- **Six 8.60 NPCs** (Henricus, Pydar, Norf, Humphrey, Eremo, Edala) build rules with functions.
- **The editor knows NPCs only as pictures.** `tools/tfs_rust/generate_creatures.py` copies names and looks into `data/tfs-*/`; nothing in `source/` reads dialogue.

### What is already there

`rme::tfs_rust::FindDataRoot` finds the server folder of a map. Items keep their door and quest numbers (`game/server_numbers.h`), spawns their NPCs (`game/spawn_entry.h`).
`NanoVGCanvas` draws NPC and item pictures and scrolls up and down, so long rows wrap. `GUI::SetScreenCenterPosition` jumps to a place.
The server can check all its files without starting: `tfs-rust --check-data`.

## 2. Architecture: option A, option B and the way chosen

**Option A, targeted.** The editor reads the server's own files, derives the quests, and writes changes back into them. All existing quests appear at once and the server hardly changes.
Weak point: a quest stays in pieces, and a step inside a script can only be edited in a text editor.

**Option B, deep rewrite.** Quests become real on the server: one file per quest holds its name, its steps in order and its rewards, and NPCs, chests and doors take them from there.
Weak point: a large server change, and moving the old quests can change how they behave.

| | A | B |
|---|---|---|
| Work in the editor | reader, grouping, play, writer for NPC files, chest table and map | the same window, reader and writer for one simple quest file |
| Work on the server | small | large: the format, its loader, dialogue, chests, doors and item uses that take part in it |
| Existing quests | all appear at once | each one moved by hand and proven equal |
| Risk | a quest is grouped or ordered wrongly in the window; the game is not touched | a moved quest behaves differently from 7.72; each needs a server test that plays old and new |
| Editing | NPCs, chests and doors | every kind of step the format knows |

**Chosen: B as the goal, with the reading half of A first.**

- B is better for new quests: one file to write, read and repair. For the old quests it brings little until one of them is to change, so they move one at a time or never.
- Seeing all existing quests (step 1) shows which kinds of steps the format needs. Without that it would be a guess.
- Playing them (step 2) lets you compare the old and the new version of a moved quest step by step. The proof is a test on the server that plays both through its real dialogue, because the editor only follows the same rules.
- The writing half of A is dropped. No edit goes into the old NPC files or the shipped chest table from this window, so there are no two ways to edit a quest.

A web page beside the editor was also considered. It cannot jump to the map, place a chest or set a door, so it would be a second tool to keep up.

### Parts of steps 1 and 2

Everything in `source/quest/` is free of wxWidgets, OpenGL and `g_gui`, and tested alone.

| File | Job |
|---|---|
| `quest/lua_table_reader` | Reads Lua tables made of plain values and keeps where each one stands in the file. Runs no code. |
| `quest/npc_dialogue` | Turns such tables into rules, conditions and actions, with the shared answers in their place. Remembers the file and line of each rule. Keeps and shows what it does not know. |
| `quest/quest_sources` | Lists the NPC, catalog and script files the server would read for a version, `removed.txt` included, and who else uses a file. |
| `quest/quest_scripts` | Reads the chest table, and finds quest values, places and item ids in other scripts. |
| `quest/quest_graph` | Joins steps to quests, and steps to rows. A step here does not know from which kind of file it comes, so quest files can feed it later. |
| `quest/quest_walk` | Picks the answer of an NPC by the server's rules (`npc/match_rule.rs`), plays steps, runs the checks. |
| `quest/map_quest_places` | Finds NPCs, quest chests and quest doors on the open map. |
| `ui/quests/` | The window, the flow (`NanoVGCanvas`) and the step details. |

The files are read, not run: the window has to say in which file and line a step stands, and opening a map must never run code. The NPC editor will need the exact places too.

### Rules the work follows

1. **Groups and rows.** Numbers belong together when one conversation, or one branch of a script, needs one and changes another, or when a chest gives the item that such a branch uses. Whole script files do not count:
   `crowbar.lua` serves Postman and the Ape City. When the branches of a script cannot be told apart, it joins nothing. Everything else stays alone.
   A step goes into the row of the number it moves and also needs at a fixed value; without one, into the row of the first number it moves. A chest goes into the row of the quest door it touches.
   For Postman that gives about 15 rows, where a person would make 10: the advancements get their own row, and a few rows have one box. You join those by hand once.
   The first task prints groups and rows as text for Postman, the Djinns, the Ape City and the Explorer Society, for 7.72 and 8.60, and a list of all kinds of steps in all quests with their counts. You look at them before the window is built, and the list is what step 3 starts from.
   You can name quests and rows, join or split groups and rows, link a door to a chest, and hide a quest. That is kept in `data/editor/quests.json` in the server folder, so it is in git with your data. The server does not read it. Without a name a row is called "Number 227".
2. **Order.** Boxes follow the order in which the pretend player of rule 5 does them. `quest_walk` is therefore built in step 1; step 2 adds the buttons to play and the checks. 
   The walk begins with the greeting of an NPC and tries every result of a chance. When a step needs a number that no step of the quest sets, the window shows "needs first: 278 = 2" and takes it as given.
   When choices exclude each other, each is walked and shown as a branch of its own, such as the two sides of the Djinns. Only a step that no walk reaches stands at the end of its row, marked "not reached". Steps that are possible at the same time stand side by side with a "+". Repeats become one box, "Bring bones ×20". Long rows wrap.
3. **Version.** The window has a version choice. It starts with the version in `config.lua`. The editor reads only `clientVersion` and `mechanicsVersion` there, nothing else. 7.72 and 8.60 are exact; 7.4 and 8.0 are marked as approximate. The map stays the open one, with its own client; an NPC without a picture there is shown by name. The details name the file that counts for the chosen version, and the other NPCs that share it.
4. **Honest gaps.** A step from a script is marked, with a link to file and line. A condition the editor cannot read is shown as "see script", never guessed. The check says "cannot tell" when such a step is involved.
5. **Playing.** The pretend player has enough money, premium and every ordinary item. An item that a step of this quest gives must first be received, and handing it over takes it away.
   A quest chest that touches a quest door needs that door open. A door elsewhere is shown as "may be behind this door" until you link it. A number not yet set is 0 for NPCs and doors and -1 for scripts and chests.
   When you play yourself, you pick the result of a chance, such as Olrik's dice, and the branch. Nothing is written.
6. **Checks.** A condition that no value can meet, a number that is read but never set, a chest or door on the map without an entry, an entry without its chest or door on the map, and a needed item nobody gives. The last is a hint only: many items come from monsters or shops.

### Step 3 in outline

Steps 1 and 2 decide the details, and the owner approves that plan before the server changes. It is written now: [quest files](2026-12-24-quest-files-design.md), approved. It wins over this outline:

- **Format.** One file per quest: name, steps in order, what each step needs, gives, takes and changes. Its kinds of steps come from the list that step 1 produces. At least: an NPC answer, a quest chest, a quest door, "use this item here", "step on this tile".
- **Dialogue.** The server picks the fitting answer with the most conditions, and the first one when several have the same number. An answer marked `select` wins at once, whatever follows; `repeatPrevious` repeats the answer just before it; and topic numbers belong to one NPC and can clash.
  Answers from a quest file must be merged into those of the NPC so that normal talk does not change. This is the hardest part and gets its tests first.
- **Around it.** `/reload`, `--check-data` and the version folders must know quest files.
- **Numbers.** New quests use 50000 to 59999, which the server keeps for the owner. The tests `edited_scripts.rs` and `quest_chests.rs` refuse them in shipped data and maps today and must accept those that a quest file names.
  The server protects quest chests from being carried away only for action ids 1000 to 2000; the new ones need the same.
- **Moved quests** keep their numbers, so saved characters stay valid. The generators of the NPC files must not bring moved answers back.
- **Quest log.** A quest file also feeds the quest log of 8.0 and 8.60: the name of the quest, its missions, and a text for each stage. `data/XML/quests.xml` holds only an example today.
- **Undo.** The window needs its own undo for quest files. A chest or door set on the map uses the undo of the map.

## 3. Tests

- Catch2 with small invented files: reading tables (comments, escapes, long strings, functions in between), the choice of an answer, topics, repeated answers, shared answers, groups, rows, order, numbers not yet set, items of the quest, doors before chests, chances, every check.
- The choice of an answer is tested with the same cases as the tests of the server.
- Opt-in on the real files with `RME_TFS_DATA`: every NPC file and catalog of 7.72 and 8.60 is read, or listed as not readable. Postman is one quest with 227 to 251, can be played to 250 = 5 for each smell with nothing typed in, and cannot be finished without the tour, the bones and the uniforms.
  These tests work on copies and check that the originals did not change.
- The same on the Djinns: both sides are reached, each in its own walk, from Melchior on.
- By hand: how the window looks in light and dark, scrolling, jumping to the map, both maps.

## 4. Target and compatibility

- C++ stays portable for the Windows build and the Linux CI. Written and tested here on CachyOS.
- The map format does not change. Maps of other servers do not get the window.
- Steps 1 and 2 need no change on the server. They write nothing but `data/editor/quests.json`, and that only when you name something.
- New pages in `docs/`: reading server files, and the quest window.
- Reading happens when the window opens, in the background, and never while the map is drawn.

## 5. Left out on purpose

- Editing the old quests where they stand today. The window opens the file instead. Normal NPC talk belongs to the NPC editor; its plan must also make the three generators and the drift test leave edited files alone.
- Showing the state of real characters from the database.
- Chests that belong to no quest: one list "Single chests", without a flow.

## 6. Decisions

1. **B as the goal, steps 1 and 2 first** (owner, 24 December 2026).
2. Design of steps 1 and 2 approved (owner, 24 December 2026).
3. **Quest files fill the quest log of 8.0 and 8.60** (owner, 24 December 2026). It was left out before.
4. **The first quest files are those of The Shattered Isles, for 8.0 and 8.60** (owner, 24 December 2026). See [what comes next](../plans/2026-12-24-quest-next-handover.md).

My choice, tell me if you want it different: names of quests and rows are kept in `data/editor/quests.json`. When a quest moves to a quest file, its name moves with it.
