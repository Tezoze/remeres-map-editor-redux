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
| 3 What NPCs say | next |
| 4 Which answer an NPC picks | open |
| 5 Chests, scripts and places | open |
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

## Notes for the next task

None yet.
