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
| 5 Chests, scripts and places | next |
| 6 Steps, quests and rows | open |
| 7 The pretend player, and the first look | open |
| 8 Names and corrections | open |
| 9 Boxes, words and places | open |
| 10 The window | open |

## How to run it

```sh
tools/arch/build.sh test_lua_reader && ctest --test-dir build-arch -R '^test_lua_reader$' --output-on-failure
```

Tests on the real files need `RME_TFS_DATA=/home/jessec/TFS-RUST/data`. That folder is only ever read.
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

## Notes for the next task

- `tests/support/quest_samples.h` holds a server folder in memory for tests.
- `SourceRef::place.line` is the line in the Lua file. The field `line = 114` inside a rule is the line of the old `.npc` file; the plan names Kevin's bones (114, 116, 119, 122) by that field.
- The reader never throws on broken files; `SourcePlace` counts bytes from the start of the file.
