# Quest window: handover

For whoever continues this work. Updated in the commit of every task.

## Read first

1. [AGENTS.md](../../../AGENTS.md): hard rules.
2. [The plan of step 1](2026-12-24-quest-window-step-1.md): ten tasks, with interfaces and tests. All done.
3. [The design](../specs/2026-12-24-quest-flow-design.md): why, and what comes after step 1.

## What the user decided

- 24 December 2026: design and plan approved. Native execution, one local commit per finished task, nothing pushed.
- One fresh reviewer at the end instead of one per task.
- Task 7 stopped: the user looked at the text reports before the window is built. Their answers, 24 December 2026:
  1. The side (278), the password (285) and the lamp word (218) **are part of the Djinn quest**. They were quests of their own.
  2. "Needs first" **says where a number comes from**, such as "327 = 1, from The Queen of the Banshees".
  3. The rows, one per quest number, are good as they are.

## Next step

Step 1 of the design, the quest window, is finished: ten tasks, reviewed, approved, committed locally, nothing pushed.

1. **The user tries the window** (Map > Quests...) on the real map and says what to change. The 34 quests of 7.72 have names in `data/editor/quests.json` of the server folder since 24 December 2026, and four of them were put together from parts, which leaves 25. The 8.60 ones from newer NPCs still have numbers.
   Still open: Windows, a normal desktop, scaling above 100 %, "Open file" with a real program.
2. **The user decides about the branch**: keep it, merge it into `feature/tfs-rust-maps`, or push it and open a pull request. Not answered yet. Do none of these unasked.
3. **Step 2, playing and checks, is finished**: [the plan](2026-12-24-quest-window-step-2.md) with eight tasks, reviewed, committed locally, nothing pushed. See "State of step 2". The user tries it next, as in point 1. The design is approved: rules 4 to 6 in [the design](../specs/2026-12-24-quest-flow-design.md). Its parts:
   - *Playing:* the user walks through a quest in the window, picks the branch and the result of a chance, and sees what is possible next. Nothing is written. `MoveFinder` (`quest_moves.h`) gives the possible moves for a state.
   - *Checks:* a condition no value can meet (Kevin asks for 232 = 6, which never gets above 1), a number read but never set, a chest or door on the map without an entry and the other way round, and, as a hint only, a needed item nobody gives.
     Where a script cannot be read, or `QuestWalks::complete` is false, a check says "cannot tell".
   - *Clearer "cannot be read" list* (asked for by the user, 24 December 2026, after seeing the 14 lines of 8.60). Each line says why, such as "the price is calculated",
     and lines that hide no quest value come last: the blessing prices of Edala, Eremo, Humphrey, Norf and Pydar, the trades of Ruprecht, `ceremonial_mask.lua`.
     Henricus hides quest values (his reward list and a named number), so he stays on top.
   - *Teleporters* (same request). `teleporters_772.lua` takes the quest number from its table: `quest = {259, 0}` at 33178, 32664, 15. Read such entries, so that this step appears in quest 259.
   - *Talks that go on after a step.* A move ends at the first answer that changes a quest value. The Riddler sets 212 = 1 and asks on in the same talk, so 33 steps of the Paradox Tower were shown as not reached although a player can do them.
     The pretend player must be able to keep talking. Joined with its rewards, the quest also says "search stopped".
4. **Later: step 3, quest files.** One file per quest that the server reads too. It changes the server, so it needs its own approved plan. See "Step 3 in outline" in the design.

## State

Branch `feature/quest-window`, cut from `feature/tfs-rust-maps` at `5ee696ae`. All of step 1 is done.

| Task | State |
|---|---|
| 1 Read Lua as text | done: `test_lua_reader` |
| 2 The files the server reads | done: `test_server_files` |
| 3 What NPCs say | done: `test_lua_statements`, `test_npc_dialogue`, real files read without a problem (0.2 s) |
| 4 Which answer an NPC picks | done: `test_npc_answer` |
| 5 Chests, scripts and places | done: `test_quest_scripts`, `test_map_quest_places`; every quest value in the real scripts is accounted for |
| 6 Steps, quests and rows | done: `test_quest_graph` |
| 7 The pretend player, and the first look | done: `test_quest_walk`, `test_quest_real`. The user's answers are built in |
| 8 Names and corrections | done: `test_quest_names` |
| 9 Boxes, words and places | done: `test_quest_words`, `test_quest_flow`; the report shows the boxes of the real quests under "Flow" |
| 10 The window | done: `test_quest_loader`, more cases in `test_quest_flow` and `test_quest_words`; tried by hand on a copy of the server |

## State of step 2

[The plan](2026-12-24-quest-window-step-2.md), approved on 24 December 2026.

| Task | State |
|---|---|
| 1 Talks that go on after a step | done: `test_quest_walk`, `test_quest_flow`, `test_quest_words`, `riddler_talks_on` |
| 2 Named numbers and teleporter tables | done: `test_npc_dialogue`, `test_quest_scripts`, `teleporter_belongs_to_its_quest` |
| 3 Why something cannot be read | done: `test_npc_dialogue`, `test_quest_scripts`, `test_quest_words`; the lists of both versions are in the report |
| 4 Which values a number can have | done: `test_quest_values`, `test_quest_walk`, `test_quest_flow`, `test_quest_words`; the reports are the same as before |
| 5 The checks | done: `test_quest_checks`, `finds_the_known_mistakes`; both reports have a chapter "Findings" |
| 6 The list of findings | done: `test_quest_checks`, `test_quest_loader`; tried by hand, see below |
| 7 The game | done: `test_quest_play`, `test_quest_flow`, `every_walk_can_be_played`, `postman_can_be_played` |
| 8 Playing in the window | done: `test_quest_play`; tried by hand, see below |

## How to run it

```sh
tools/arch/build.sh test_lua_reader && ctest --test-dir build-arch -R '^test_lua_reader$' --output-on-failure
```

Tests on the real files need `RME_TFS_DATA=/home/jessec/TFS-RUST/data` and run with `ctest --test-dir build-arch -R _real`. Without it they are skipped. That folder is only ever read.
The look at all quests needs a client folder as well and writes `build-arch/quest-report/772.txt` and `860.txt` (never into git, they hold server data):

```sh
RME_TFS_DATA=/home/jessec/TFS-RUST/data RME_TFS_CLIENT_772=/home/jessec/Downloads/Tibia772 build-arch/test_quest_real "[real]"
```

The Python prototype of the plan's rules, made by the plan reviewer, is in `.superpowers/sdd/2026-12-24-quest-window-step-1/prototype/`
(not in git; `q.py` walks, `s2.py` reads scripts). It is a comparison, not a model for the code.

## Rulings: where the code differs from the plan, and why

- Task 1: `LuaField::key` can also be `LuaCode`, for `[SOME_NAME] = …`. Without it such a field would be dropped or taken for a name. Cost if wrong: none, nobody has to look at it.
- Task 3: new file `source/quest/lua_statements` (statements of a Lua file as a tree). NPC files need the order of their statements and scripts (Task 5) need the arms of `if`, so both use one parser. Cost if wrong: one more file.
- Task 3: `Expr::op` is an enum `Operator` with `Compare`, not a `char`, because the server also allows `<=` and others inside `binary`.
- Task 3: a file without `NpcType("name")` is a problem, so it does not vanish silently.
- Task 4: `EffectiveActions` is public. Grouping (Task 6) needs the actions of a rule with the repeated ones, exactly as the walker runs them.
- Task 4: a `custom` condition counts as unreadable and a `custom` action makes the answer uncertain, because both run Lua code.
- Task 4: the server takes nothing when a player has fewer items than `delete` asks for; so does `RunAnswer`. `items` lists every item, `state` only counts quest items.
- Task 5: `compare.h` holds the comparisons NPCs and scripts share; `SourceRef`, `FileProblem` and `ReadFile` moved to `server_files.h`. New file `script_condition` reads the condition of an `if`.
- Task 5: `ScriptTrigger` has no kind `Tile`, because no script registers a position.
- Task 5: `math.max(X, 0) ~= 0` is read as `X > 0` and `== 0` as `X <= 0`, because "not set" is -1 in a script.
- Task 5: a quest value read outside a condition makes its branch uncertain. An `else` turns round every arm before it when each is one test, and an early `return` behind one readable test counts as the opposite test for what follows. Cost if wrong: a branch shown with a condition too many.
- Task 5: `FindQuestPlaces` takes `Map&`, because a map cannot be walked through as const. It changes nothing.
- Task 5: tests on real files are tagged `[.][real]`, so they do not run by default, and are registered as `<test>_real`.
- Task 6: new file `npc_links`: what each rule asks and does, and which rule leads to which by topic. Task 7 needs it too.
- Task 6: no type `NumberSet`; `NumberAssignment` of the scripts says the same. `Step` also has `needs_items`.
- Task 6: `single_chests` holds steps, so a single chest can be shown like any other step. A chest whose number something else changes as well is part of a quest, even when the quest has only that number.
- Task 6: a door that asks for the number of the chest itself does not guard it: it can only open afterwards.
- Task 6: a number that is only asked for, and belongs to no quest that changes something, makes no quest. The checks of step 2 will list such numbers.
- Task 7: `quest_moves` (what is possible now) is a file of its own beside `quest_walk` (which walks to try). The class `MoveFinder` replaces the free function `PossibleMoves`, because it remembers what it worked out about the conversations. `possible` sits in `WalkedMove`, not in `Move`.
- Task 7: an answer that is no step continues a conversation, but the quest items it gives do not count; what it takes and the numbers of other quests do. Cost if wrong: a walk lacks an item that only such an answer gives.
- Task 7: when the 64 combinations are not enough, the numbers the step itself asks for vary first.
- Task 7: the search goes over the unreached steps again as long as that finds something. The plan had one pass, and missed steps that a later walk opens.
- Task 7: `Step::lacks_items`, items a player must have too few of. The pretend player never loses a quest item, so the "you lost it" answers stay in "no walk reaches"; now they say why.
- Task 7: the client folder in the older plan is gone. `/home/jessec/Downloads/Tibia772` has the same signatures and is only read.
- After the user's answers: a number that NPCs ask for **in their greeting** joins the quest these NPCs work for. Only when it is no quest with other numbers, something sets it, and all NPCs that greet by it and change something work for one quest. That brings 218, 278 and 285 to the Djinns without naming any number in the code. It also brings 222 (Markwin calls his guards) to Postman, which is the same thing as 218. Cost if wrong: one "take apart" by hand (Task 8).
- After the user's answers: a rule that only repeats the answer before it, to other words and under the same conditions ("hi" for "hello"), is one step with it (`IsOtherWording`). Otherwise every such pair gave a walk of its own.
- After the user's answers: an answer that only changes numbers no other step has to do with (`leavesOnlyAMark`) is made when nothing else is left. Otherwise Postman began with Markwin, only because 222 is the lowest number.
- Task 8: `nameQuest` and `hideQuest` take all numbers of the quest, not one. Joined quests can have several entries, and only the one that counts may be changed; otherwise a new name would have no effect or a hidden quest would come back. Cost if wrong: none for the file.
- Task 8: `takeApart` takes the numbers of the quest as well. Without them the rest of a joined quest would fall apart when the number that joined it is taken out.
- Task 8: `linkDoor` is keyed by the chest: one door per chest, several chests per door, "No door" without a door. That is what the menu of Task 10 asks for.
- Task 8: rejoining a part that was taken out keeps both wishes when only one side was taken out by hand. The result is right, and dropping "apart" could bring along numbers that were never joined. Cost if wrong: one list too many in the file.
- Task 8: a field of the wrong kind is an error that names the field (`quests[1].number`), like a damaged file. A file without `version` is refused too.
- Task 8: when the data folder is gone, saving fails. Only the folder `editor` is made.
- Task 9: new file `quest_words` for every text (titles, effects, details), beside `quest_flow` for boxes and layout. The text report uses both, so it shows what the window will show.
- Task 9: `FlowLane::ordered` is false for steps of no walk. They get lanes of their own at the end of the row, "see script", "not reached" or "search stopped", because an arrow to them would claim an order nobody knows.
- Task 9: a later walk shows a step again only when chance led it to another value, the same rule by which the search for walks counts something as new.
- Task 9: a step shared by more than two NPCs is titled "Angus or 2 others"; `StepText::shared_with` lists every NPC that uses the file.
- Task 9: a script that names no place says "the script names no place", not "not on this map": the item can be used anywhere.
- Task 9: `StepText` holds a `StepSource` with the full path for opening the file, and the name with its version folder for showing it.
- Task 10: new file `quest_loader` in `source/quest/` holds the thread. It stops and joins before it starts again, so no old result can appear and there are no run numbers.
- Task 10: a picture belongs to its `FlowBox` instead of a second list. `SingleChests`, `NextBox`, `RowAt`, `SearchText`, `ReadingGaps` and `DoorsByDistance` are outside the window and tested.
- Task 10: the search also looks at numbers, NPCs and rows, because quests have only numbers until the user names them.
- Task 10: jumping moves the view the window belongs to, not the one in front (`MapWindow::SetScreenCenterPosition`).
- Task 10: when `quests.json` was changed by others, "Read the file again" is preselected and also what Cancel does, so nothing of theirs is lost.

## Rulings of step 2

- Task 1: `Walk::offered` carries what was possible during a walk from `WalkOnce` to the search, which hands it on as `also_possible`.
- Task 1: `ResultText` of Task 7 is there already, because a box of the lane "also possible" shows the result of one move. It shares its sum with `EffectText`.
- Task 1, differences in the reports: the boxes of the four quests in them are the same. The fourth walk of the Djinns has two moves more, because Baa'leal can be asked on. The third walk of the Explorer Society is another one with the same new steps, because steps nobody was ever offered come first in the search. The quest of 1 says "search stopped".
- Task 2: names in the shared answers are read as well as in NPC files. A name counts as changed when it stands before a "=" as the key of a table, because the tokens look the same. Cost if wrong: a number shown as unreadable.
- Task 2: the step of a teleporter keeps the conditions around `setStorageValue`. The one at 33178, 32664, 15 is therefore "see script": only players, not items, set the number. An entry whose numbers cannot be read is listed when others can.
- Task 3: new file `lua_code` holds what can be said about Lua code without running it. It took the names of numbers from Task 2 out of `npc_dialogue.cpp`, and NPCs and scripts share it.
- Task 3: missing shared answers always count as hiding a quest value, because nobody can look into them.
- Task 3: a computed number that is only asked for says "but nothing is set" instead of "no quest value in it", which would be wrong: `ceremonial_mask.lua` asks for one.
- Task 3: a call that mentions a name counts as changing it, such as `table.insert(give, ...)`, or `on({...}, {...})` for the function `on` of Ruprecht. Cost if wrong: a line stands higher in the list than it has to.
- Task 4: the door in front of a chest counts as one of the tests of its step. A chest behind a door that never opens is therefore out of reach.
- Task 4: the search for 12130 still stops, unlike in the plan. A piece of code in `curos.lua` sets a number that comes out of a list, and 12130 stands in that file, so nobody can say that 12130 never becomes 26. The search of 12160 does skip its steps out of reach, but others use up the attempts.
- Task 4: steps where the search stopped have a lane of their own, "search stopped", before "not reached".
- Task 5: five findings of 8.60 were compared by hand with the files, and all are right. 12184 = 2 (`eleonore.lua`: only 1 and 3 are set), 45251 >= 10 (`luciuslight.lua`; code in `maris.lua` sets 1), 85002 >= 4 (`hjaern.lua`: only 1 is set) and 45300 = 6 (the guides set 1) are never true. For 30224 = 9 (`barry.lua`) nobody can tell, because code in the same file adds 1 to it.
- Task 5: a file with a mistake that has to do with quest values may set each number that stands in it, so such a number is "cannot tell" and never "nothing sets it".
- Task 5: `Finding::stopped` is new, because the text of NoWayFound needs it. The texts name the values a number gets in short, such as "0, 2 to 5 and 9".
- Task 5: a chest entry whose action id cannot be read is in neither list of chests. It is a step that says "see script".
- Task 6: `GroupFindings` does not take the book, because it needs nothing from it. A `FindingGroup` has a kind, so that the window knows which one holds the hints.
- Task 6: a line begins with what stands at its place, such as "Door: 252 is asked for, but nothing sets it". A hint has one line for the whole quest, not one for each place.
- Task 6: below the list stands the whole text of the selected line, because a list of items can be longer than the window is wide.
- Task 7: `Missing` says itself what each number is now. A value can come from the player, from what is given first or from nowhere, and only the game knows which. `MissingText` therefore needs neither the state nor the book.
- Task 7: a script asks for a number that nothing has set: "now not set" instead of -1.
- Task 7: `Missing::items` also names the item that is used on something, such as a key.
- Task 8: the texts of the bar and of the choice of results are `PlayStatus` and `ResultChoices` in `quest_words`, with tests. Two results that look the same also show what is said.
- Task 8: a click beside the boxes takes the selection away. This is the way to see what the player has.
- Task 8: a possible box that is selected has a thicker border, because both have the accent colour. The words "possible" and "done" stand below the picture.
- Task 8: renaming, joining and hiding end a game, because they build the book again. The game points into the old one.

## What was tried by hand (step 7)

On Xvfb with a copy of the server: Postman and Djinns as in their reports; jump to Kevin; 7.72 and 8.60; dark and light; 880 and 1340 wide; rename, join, hide, door, and open again; closing the tab, changing the version and quitting while it reads; half a `kevin.lua`; a damaged `quests.json`, and one changed by others; `map750.otbm`; a map outside a server folder; an ordinary map (entry is grey). Not tried: Windows, a real desktop with a window manager, scaling above 100 %, "Open file" with a real program.
Seen and left alone: on Linux the shared `NanoVGTableCtrl` draws its last column below its scroll bar. The count of steps is therefore aligned to the left.

## What was tried by hand (step 2)

On Xvfb with a copy of the server and a `config.lua` that holds only the version.

The findings: 7.72, 8.00 and 8.60; dark and light; searching "door" and going to 32644, 31615, 6; "Open file" with a stand-in for the program, which got the right path; "Show quest"; folding a group; "Read again" and another version with the list open; Escape; closing the quest window and the tab with the list open. No file of the copy changed.

Playing, in 8.60 unless it says otherwise: Postman from the beginning to its end, 68 steps, with the bones one by one and a choice of the dice, until "Nothing more is possible."; one Djinn side, undone with Ctrl+Z, then the other; the Riddler with a wrong answer, and once more; The Explorer Society with a choice of starts, after 327 was taken out of the quest in the copy, because the user has joined it; the quest of 12130, which ends in a gap; "Read again", another version (8.0 and 7.72), another quest, renaming, hiding and closing the tab, each during a game; Enter, a double click and the button; Escape twice; dark and light; 1340 and 880 wide. Only `quests.json` of the copy changed, by renaming and hiding. Seen and corrected: at 880 the status had no room beside the buttons, so it has its own line now.

Not tried: Windows, a real desktop, scaling above 100 %, "Open file" with a real program.

## The review of the whole branch

One fresh reader, after task 10, and a second one for the fixes. None of the findings came up with the files of the server as they were. Fixed, each with a test that failed before unless noted:

- A mistake inside `npc:dialogue(...)` or `NpcAppendRules(...)`, such as a missing comma, threw and left the window empty. It is now a problem with file and line, and the NPC is left out, as on the server. The same mistake in a table outside a call was already found by the statement reader.
- `followNeeds` never ended when an answer led back to its own topic under the same test.
- A conversation could go on for ever ("more" adds 1 to the amount). Limits: 50,000 answers and 40 phrases in a conversation, 1,000,000 answers in a quest. The real files need at most 12,000, 11 and 120,000. Past a limit `QuestWalks::complete` is false. A stop also ends a conversation.
- `elseif` did not say that the arms before it must not have run. It now has their opposite as a need, or is uncertain when that is more than one test. In the real files this changes one script, `magician_hat_puzzle.lua`, where the first arm is a matter of luck. An arm is also uncertain when its script has set the number it asks for before, and a test of `target:getStorageValue` counts as unreadable, because that is another player.
- News of the old book could fill the list while the message about a damaged `quests.json` was open. `QuestWindow::read` now asks everything first and forgets the old book last; `QuestLoader::clear` is for a map that left its server folder. Tried by hand, no automated test for the window itself.
- Smaller: `splitRow` keeps the name when one number of another version is left; numbers in NPC files are cut to 32 bits as on the server; `README*` and `LICENSE*` are skipped as on the server, and a folder without permission no longer ends the listing (not tested; as on the server, nothing says that it was skipped).
- Left as it is: taking away the link of a chest to its door also removes unknown fields of that link. There is nothing left they could belong to.
- Known and left: after a set with a computed number, later tests still count as certain. The computed call itself is listed as unreadable.

Verdict after the fixes: approved.

## The review of step 2

A fresh reviewer read `c97bb8f6..ce28f326` and found no crash and no lifetime or thread bug. Corrected afterwards, each with a test that failed before:
- `setStorageValue(100 + i, 1)` was read as number 100. It is a calculated number now, and listed (`number_that_is_added_to_is_computed`).
- Answers that get lost, because a shared file does not return them or because `npc:dialogue(d)` takes them from a variable, led to "nothing sets it". It is "cannot tell" now, and the variable is listed (`lost_answers_mean_cannot_tell`, `dialogue_from_a_variable_is_listed`).
- The list of findings stayed open when another map tab hid the quest window. Tried by hand, before and after.

The reports of the real files are the same as before. Known and left alone, because none of it is in the real files or it is small:
- A calculated number can only be one of the whole numbers in its file, as the plan says. `base + 3` with `base = 100`, a number from another file, or a file that cannot be opened, can still give a wrong "nothing sets it". The calculation itself is listed under "Cannot be read".
- Action ids that are registered from a table, or compared through a variable, give a wrong "chest on the map without an entry".
- With two `NpcType` in one file, only the second one's unreadable places are looked at for quest values. A `setStorageValue` inside the condition of an `if` is not seen.
- When all quests are checked, the list is filled again and loses its selected line.
- After one talk that is too large, the status of a game says "There may be more" to its end.

## Notes for what comes next

- `docs/ui/quest-window.md` says how the window works.
- `tools/arch/build.sh` output: look at the exit code, not only for the word "error".
- `tests/support/quest_samples.h` holds a server folder in memory for tests.
- `SourceRef::place.line` is the line in the Lua file. The field `line = 114` inside a rule is the line of the old `.npc` file; the plan names Kevin's bones (114, 116, 119, 122) by that field.
- The reader never throws on broken files; `SourcePlace` counts bytes from the start of the file.
