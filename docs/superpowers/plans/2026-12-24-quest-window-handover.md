# Quest window: handover

For whoever continues this work. Updated in the commit of every task.

## Read first

1. [AGENTS.md](../../../AGENTS.md): hard rules.
2. [The plan](2026-12-24-quest-window-step-1.md): ten tasks, with interfaces and tests.
3. [The design](../specs/2026-12-24-quest-flow-design.md): why, and what comes after step 1.

## What the user decided

- 24 December 2026: design and plan approved. Native execution, one local commit per finished task, nothing pushed.
- One fresh reviewer at the end instead of one per task.
- Task 7 stops: the user looks at the text reports before the window is built.

## State

Branch `feature/quest-window`, cut from `feature/tfs-rust-maps` at `5ee696ae`.

| Task | State |
|---|---|
| 1 Read Lua as text | done: `test_lua_reader` |
| 2 The files the server reads | done: `test_server_files` |
| 3 What NPCs say | done: `test_lua_statements`, `test_npc_dialogue`, real files read without a problem (0.2 s) |
| 4 Which answer an NPC picks | done: `test_npc_answer` |
| 5 Chests, scripts and places | done: `test_quest_scripts`, `test_map_quest_places`; every quest value in the real scripts is accounted for |
| 6 Steps, quests and rows | done: `test_quest_graph` |
| 7 The pretend player, and the first look | code done: `test_quest_walk`, `test_quest_real`. **The user has the reports and has not answered yet.** Do not start Task 8 before |
| 8 Names and corrections | open |
| 9 Boxes, words and places | open |
| 10 The window | open |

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

## Notes for the next task

- Quests are looked at one by one: a number another quest sets is "needs first". Nothing says yet which quest sets it.

- `tests/support/quest_samples.h` holds a server folder in memory for tests.
- `SourceRef::place.line` is the line in the Lua file. The field `line = 114` inside a rule is the line of the old `.npc` file; the plan names Kevin's bones (114, 116, 119, 122) by that field.
- The reader never throws on broken files; `SourcePlace` counts bytes from the start of the file.
