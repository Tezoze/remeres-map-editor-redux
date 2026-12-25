# Quest files: design

Status: approved by the owner on 24 December 2026, with one change: a broken quest file does not stop the server. Each part still gets its own plan before any code.
This is step 3 of [the quest window design](2026-12-24-quest-flow-design.md). It covers the server and the editor.
Server facts were read in `/home/jessec/TFS-RUST`, branch `private/860` at `bb7895b0`. Nothing was changed there.

## What you get

One file holds one quest: its name, its numbers, its steps in order, and its texts in the quest log.
The server plays that file. The quest window shows it, checks it, plays it, and later writes it.
You no longer spread a quest over NPC files, the chest table, tool scripts, the map and `quests.xml`.

## The file

It is a plain Lua table, in `quests/` of the data folder. The Shattered Isles are one quest with many missions, so one file. This is its start, "The Governor's Daughter", with the talks shortened:

```lua
return {
	name = "The Shattered Isles",
	numbers = { questline = 12175, started = 86117, ring = 12184, errand = 12185, meriana = 12181 },
	uses = {},                           -- numbers of other quests that this one only looks at

	steps = {
		{
			name = "Eleonore lost her ring",
			npc = "Eleonore",
			answers = {
				{
					words = { "ring$", "mission$" },
					needs = { ring = 0 },
					says = { "A parrot stole my ring.", "You might need a rake to get it." },
					sets = { ring = 1, questline = 1, started = 1 },
				},
				{ words = { "ring$", "mission$" }, needs = { ring = 1 }, says = { "Have you found it?" } },
			},
		},
		{
			name = "Rake the ring out of the tree",
			use = { tool = 3452, on = 6094, at = { 32422, 32770, 1 } },
			needs = { ring = 1 },
			drops = { { id = 6093, at = { 32422, 32770, 1 } } },
			says = "You have found a ring.",
			effect = 3,
			sets = { ring = 2 },
		},
		{
			name = "Bring the ring back",
			npc = "Eleonore",
			answers = {
				{
					words = { "ring$", "mission$" },
					needs = { ring = 2 },
					says = { "Do you want to return it?" },
					asks = "return the ring",
				},
				{
					words = { "yes$" },
					after = "return the ring",
					needs = { ring = 2 },
					takes = { { id = 6093 } },
					says = { "Thank you so much! Would you run a small errand?" },
					gives_money = 150,
					sets = { ring = 3 },
					asks = "the errand",         -- the next mission goes on from here
				},
				{   -- the ring got lost on the way
					words = { "yes$" },
					after = "return the ring",
					needs = { ring = 2 },
					says = { "Somebody else brought it. Thanks anyway! Would you run a small errand?" },
					gives_money = 150,
					sets = { ring = 3 },
					asks = "the errand",
				},
			},
		},
		-- then the errand, and the other missions
	},

	log = {
		starts = { started = 1 },
		missions = {
			{
				name = "The Governor's Daughter",
				number = "ring",
				texts = {
					[1] = "Find Eleonore's ring. You might need a rake.",
					[2] = "You found the ring. Return it to Eleonore.",
					[3] = "You returned the ring to Eleonore.",
				},
			},
		},
	},
}
```

The place of the tree must still be looked up on the map: the models name only the place where the ring appears.

### Kinds of steps

| Kind | Written as | The server does it when |
|---|---|---|
| Talk | `npc`, `answers` | the player says the words to that NPC |
| Use an item, also with another one | `use = { on, at, tool }`; without `tool` the thing itself is used | that item is used at that place |
| Chest | `chest = { item, at }`, `once = "number"` | the chest is used and the number is still 0; then the number becomes 1 |
| Door | `door = { item, at }` | the closed door is used |
| Step on a tile | `walk = { at }` | a player steps there |
| In a script | `script = "scripts/actions/..."` | never by the quest file. It only tells the editor that the script does this step, with what it needs and sets |

### What a step or an answer can hold

- **Asks for:** `needs` (a number: exactly this value, or `{ min = 1, max = 4 }`), `level`, `premium`, `has` (items it does not take).
- **Does:** `takes`, `takes_money`, `gives`, `gives_money`, `drops` (an item on the ground), `sets`, `says`, `effect`, `teleport`.
- **Only talks:** `words`, `asks` (opens a question), `after` (answers that question), `ends` (the talk is over).
- **Only places:** `otherwise`, a text and if wanted a `teleport`, for a player who does not have what the step asks for. The energy barrier of the Isles needs this.
  A teleport may not lead onto another walk step, or a player could be sent around without end.

- **An item** is `id`, and if wanted `count`, `key` (its number), `fluid`, `text`, and `inside` (what lies in the bag). The chests of today use all of these.

What an answer takes, it also asks for. Nobody has to write that twice.
A number that was never set is 0 everywhere in a quest file. There is no -1.
Every field that is not in this list is an error, so a typing mistake cannot pass quietly.

Already seen in the Isles, and added only when that quest is made: goods brought in parts (Jack Fate's 30 pieces of wood), giving an outfit (Raymond Striker), and "again after 24 hours" (a tortoise egg on Nargor).
Until then such a step stays in a script and is named with `script`.

### Rules

1. **Folders.** Quest files follow the version folders like all other files. In `data/quests/` a quest counts for every version, in `versions/800/quests/` for 8.0 and 8.60, in `versions/860/quests/` for 8.60 only. 7.72 sees no quest file of the Isles.
   A quest file that names an NPC the version does not have is left out, with a warning. So the Isles start in `versions/860/` and move to `versions/800/` when 8.0 has their NPCs.
2. **Places, not action ids.** A step names the item and its place on the map. The map needs no action id, no quest number on a door and no new save. Two scripts cannot fight over an item id either: today only one script can own the rake.
   The price: when the thing is moved on the map, the file must follow. `--check-data` and the window say so when the item is not there.
3. **Numbers.** Each number belongs to one quest file; when two files claim it, the second is left out. The Isles keep 12175 to 12187 and 86117. New quests of your own take 50000 to 59999 and go into `quests/own/`, so the server's tests can tell them from the shipped ones.
4. **Only a table.** The server reads the table itself and runs nothing, so a file can neither hang it nor do harm, and every warning can name the line. Functions, variables and calculations are refused. The editor reads it as text and runs nothing.

## 1. Code audit and root cause

What stands in the way today, in the server:

- **A quest has no home.** Its parts are in five kinds of files, and no code knows they belong together. That is the root cause of what the quest window has to guess.
- **An answer always stands inside an NPC file.** `npc_loader.rs` turns the rules of each NPC into one program in `drain_pending_npcs`. The finished NPCs are then swapped in as one `NpcDatabase`. Answers from outside can be added to that database before anybody uses it.
- **Rules without a situation fit every situation.** `match_rule.rs` tries "mission$" also while the NPC is greeted or busy; only the rules above it prevent that. An answer put on top must therefore name the situation "default" itself.
- **`select` wins at once,** also over a better earlier rule. A quest answer placed below the NPC's own could never be reached: Eleonore has `mission$` with `select` and `nop` at the end.
- **Topics are plain numbers of one NPC.** Scripts of NPCs also compare them with `<`, `<=`, `~=` and `>=` (17 such places for the first three).
- **Use scripts belong to an item id or an action id, never to a place** (`fire_on_use_action` in `lua/scope.rs`). A script for one rake step has to own every use of the rake.
- **A quest door** opens when a number is exactly equal to the value on the map item (`use_quest_door`). "3 or more" cannot be said.
- **Protection by number range.** Only things with action ids 1000 to 2000 cannot be carried away (`player/move_policy.rs`) or decay (`decay/apply.rs`).
- **The quest log is ready.** `QuestCatalog` in `content/src/quests.rs` holds quests, missions and texts, and `quest_log.rs` sends them for 8.0 and 8.60. It only knows XML as a source.
- **Reload covers NPCs, spells and talkactions,** not actions and not the log. `npc_reload` already swaps everything or nothing, which is what quest files need.

Seen on the way, not part of this: old scripts read an unset number as -1 and NPCs as 0.

## 2. Architecture: option A and option B

**Option A, targeted.** A Lua library on the server reads the quest files and calls what exists: `NpcAppendRules`, `Action()`, `MoveEvent()`.
Little new Rust. But the rake stays with one owner, places are compared in Lua, chests and tiles cannot be reloaded, and the log still needs Rust.

**Option B, a part of its own in Rust.** The server loads quest files into typed data, puts the talks into the NPC programs and asks that data when something is used or stepped on.
More work, all of it testable without a map or a client. Everything can be reloaded together.

**Recommended: B.** A would soon meet the limits that made quests hard to follow in the first place.

### Server parts

| Part | Job |
|---|---|
| `tfs-rust-content/src/quest_files/` | The typed quest, and all checks. No Lua, no world. |
| `tfs-rust-content/src/quest_files/talk.rs` | Puts the answers of all quests into the program of an NPC. A pure function. |
| `tfs-rust-content/src/quest_files/table.rs` | Reads a Lua table of plain values, with the line of each. The loader goes through the version folders. `quests` joins `READ_FOLDERS` in `data_paths.rs`, so that `removed.txt` works for it. |
| `tfs-rust-core/src/quest_steps/` | Decides which step fits at a place, separate from doing it. |
| `content/src/quests.rs` | `QuestCatalog` also takes the logs of quest files, after those of the XML. |

### How talks are put together

This is the hardest part, so here is the exact rule:

1. All quest answers for an NPC go **before** its own rules, in the order of the files and then of the steps.
2. Each one asks for the situation "default", its words, its question, its numbers and its items, and ends with `select`. So the first quest answer that fits wins.
3. When none fits, the NPC's own rules decide exactly as they do now. They keep their order and their neighbours, so `repeatPrevious` still repeats the right one.
   One exception: an NPC whose very first rule is `repeatPrevious`. It does nothing today, but would repeat a quest answer. A quest with answers for such an NPC is left out.
4. A question has a name in the file. The server gives it a topic number from 1,000,000 up, one per question and NPC, so it cannot equal a topic of the NPC.
   An own rule such as "no, when topic is 1 or more" still answers a quest question. That is wanted for Eleonore's "Then no.".
   It can also be wrong: Captain Bluebear answers "yes" to any open topic with "You don't have enough money". That happens when no quest answer fits the "yes", for example because the item is gone.
   So `--check-data` warns when a quest question can be left without a fitting answer and an own rule of that NPC would take it.
5. A reload closes open quest questions (their topic becomes 0). Otherwise "yes" could answer a different question than the one the player heard.
6. Keys and fluids are counted and given by what the quest file says. The talk rules of today use a value left over from the last trade, and quest answers must not.
7. When two quest **files** have answers for the same NPC and word that could fit at the same time, `--check-data` warns. Inside one file the order is the author's choice, as with the lost ring.

Moving a talk has one consequence: an answer in a quest file cannot open a question that is still in the NPC file. So a mission moves together with every talk it leads into, and with every talk of the same NPC that sets one of its numbers.

Greetings, prices of travel and trade are not changed by quest files in this version. The NPCs of the Isles need no quest number in a greeting.

### How places work

- Steps are kept in a table by position. When it is empty, or has nothing at that position, everything goes on as today.
- **At the place** means directly on that tile. The same item in a bag of somebody who stands there does not count. With a tool, this is asked of the thing it is used on, and the tool may be anywhere.
- **Use:** quest steps are asked first in `fire_on_use_action`. When a step fits, it runs and nothing else does. When the player lacks what the step asks for, `otherwise` is said; without `otherwise` the normal rules go on, so a rake or key keeps its other uses.
- **Walk:** after the existing tile rules, for players only, and only if the player still stands there.
- **Door and chest:** the step owns its place, and the normal rules never run there. They would open a door without a quest number for everybody, because an unset number is 0 and so is a missing one.
  A player who may not pass gets `otherwise`, or else the usual text: the door is sealed, the chest is empty. A door the step opened closes again like a quest door today.
- **All or nothing:** a use, chest or walk step first checks items, money, room and weight, and then does everything. If there is no room or it is too heavy, the player is told so and no number changes.
  Talks keep the way NPCs work today: one action after another, without going back.
- Chests and things used on cannot be carried away or decay while a quest file names them at that place.

### Loading, reload and checks

- **Start:** a quest file with a mistake is left out and the server starts without that quest. The console warns with file, step and reason. The other quests are not touched.
  Of two files that claim the same number, the second one is left out.
  A door must not open because its quest is missing. So the doors and chests of a file with a mistake stay shut, as far as their places can be read. When the file is no readable table at all, the console says that its doors and chests follow the map again.
- **`/reload npcs`** loads NPCs and quest files and swaps both with the log at once. A mistake in an NPC file changes nothing, as today. A quest file with a mistake keeps the version that is running, and the console warns. `/reload quests` is a second name for it, added to the script `reload.lua`.
- **`--check-data`** counts the quests, lists those left out, and warns about: an item that is not at its place on this map, a walk step on a place without ground, a value of a mission without a text, a question nobody answers, a question an own rule of the NPC could answer (talk rule 4), two files that can answer at the same time.
  A wrong place is a warning and no error, because a server can run another map.

### Quest log

The first text of a mission is its start and the last one its end. From the last value on it counts as completed, also when the number goes higher; the XML of today would hide it then.
`starts` needs a value of 1 or more, because the log treats a number that was never set as missing. Only 8.0 and 8.60 show the log.

### Editor parts

- **Reading.** `quest/quest_file` turns the table into the steps the window already knows. `lua_reader` reads such tables already. A quest file is one quest; nothing is guessed. Its rows are named after its missions.
  Talks are put together by the same rule as on the server and tested with the same cases, because the pretend player needs it.
- **New checks:** a value without a text in the log, an item not at its place on the open map, a place a player cannot stand next to.
- **Writing,** as a later part. The window writes the whole file in one fixed layout, to a second file first and then in its place, and asks when somebody else changed it.
  Comments at the top of the file stay, and so do those before or right behind the opening brace of a step, an answer or a mission (decided with part 6). A file with comments elsewhere, or with something the window does not know, is shown but not edited, and the window says why. Nothing is lost quietly.
- **Undo.** The window keeps earlier states of the open quest. The undo of the map is not touched, because quest files do not change the map.

### Moving an existing quest

1. Write the quest file with the same numbers.
2. Remove the old answers, chest entries and script branches. For a generated NPC this means taking it over by hand: delete the first line, as the server documents.
   A test fails when an NPC file sets a number that belongs to a quest file which has answers for the same NPC. It finds answers that a generator brought back.
3. A server test plays old and new side by side and compares what is said, given, taken and set.

The script version of the Isles that is being made now is the "old" side of that test. Finished missions move one by one, each with the talks named above: the ring, the errand and Eleonore's "peg leg" go together.
Differences that are wanted are listed in the test, such as an unset number that is 0 and no longer -1.

## 3. Tests

Written first, in this order:

1. **Talks** (the risky part). For every NPC of 7.72, 8.0 and 8.60, with a quest answer added that never fits: the same sentences get the same rule as before, in all five situations. Then: a key and a fluid right after a trade, the first fitting answer wins, never while greeted or busy, questions, topic numbers, the lost ring, `repeatPrevious`, also as first rule.
2. **Reading and checking:** every field, every mistake with its message, functions refused, the version folders, `removed.txt`.
3. **Quest log:** quest file and XML give the same catalog for the same content. 7.72 still sends nothing.
4. **Places:** each kind of step fitting and not fitting, no room, too heavy, two steps at one place, another item at the place, a monster on a walk step, an item that must not be carried away, the same item in a bag at that place, a door without a quest number on the map, a chest that is already empty.
5. **Mistakes and reload:** a broken file leaves out its quest only, its doors stay shut, a reload keeps the running version, an open question is closed. A test of the server's own files fails when a shipped quest file has a mistake.
6. **"The Governor's Daughter"** on the server, from the first word to 12184 = 3 and on into the errand, with and without the ring in the bag.
7. **Editor (Catch2):** the same talk cases as the server, reading and writing a file back without change, refusing to edit unknown content, undo, the new checks.

By hand: the quest and its log in a real 8.60 client, and the window in light and dark.

The tests `edited_scripts.rs` and `quest_chests.rs` need no change. They look at scripts and maps, and quest files put nothing there. A new test refuses 50000 to 59999 in all quest files outside `quests/own/`.
This replaces a sentence of the first design, which wanted to change those two tests.

## 4. Target and compatibility

- **7.72, 7.4 and 10.98** have no quest files, so they run as today. The tests of part 1 prove it for the talks.
- **Saved characters** keep their numbers. The database does not change.
- **Maps** do not change, and neither does the map format.
- **Speed:** one look into a table per use and per step of a player. Nothing is added to walking monsters or to drawing in the editor.
- The editor code stays portable for Windows and the Linux CI. No server content goes into the editor repository.
- Old Lua quests keep working beside quest files.

## Order of work

Each part ends with green tests and can be looked at alone.

| Part | What | Where |
|---|---|---|
| 1 | Reading, checks, talks, `--check-data`, reload | server |
| 2 | Quest log | server |
| 3 | Use, chest, door, walk | server |
| 4 | "The Governor's Daughter", the errand and "peg leg" as the first quest file, for 8.60 | server |
| 5 | The window shows, checks and plays quest files | editor |
| 6 | The window writes them, with undo | editor |
| 7 | The other missions of the Isles, and 8.0 when it has the NPCs and a map | server |

Part 1 changes files the Isles thread is also working in, so it starts when that thread is finished and committed.

## Left out on purpose

- Quest files that change greetings, prices, trade or monsters. Killing a monster as a step comes when a quest needs it.
- Functions inside quest files. What the format cannot say stays a script.
- Moving the old 7.72 quests.
- A map for 8.0, which is its own piece of work.

## Decisions

By the owner, 24 December 2026:

1. **Option B:** quest files are a part of the server itself.
2. **Places** on the map, not action ids.
3. **A mistake in a quest file does not stop the server.** It warns in the console and goes on without that quest.
