# Quests: what comes next

Written on 24 December 2026, after steps 1 and 2. For whoever starts the next piece of work.
How the finished parts were built, and every ruling, is in [the handover of steps 1 and 2](2026-12-24-quest-window-handover.md).

## Where things stand

- Map > Quests... lists the quests of a TFS-RUST server, shows each as a flow, checks them for mistakes and lets you play them as a pretend player.
- All of it is on `feature/tfs-rust-maps`, pushed to `origin`. There is no pull request. `feature/quest-window` is gone.
- The editor writes one file in the server folder, `data/editor/quests.json`: names and corrections. Playing and checking write nothing.
- All tests pass on Linux, with and without the real server files.

## Read first

1. [AGENTS.md](../../../AGENTS.md): hard rules. No code before the user has approved a plan.
2. [The design](../specs/2026-12-24-quest-flow-design.md), above all "Step 3 in outline" and "Left out on purpose".
3. [Quest window](../../ui/quest-window.md) and [reading server files](../../editor/reading-server-files.md): how the code works.

## What to do, in this order

### 1. The user tries the window

Nobody has used it on a normal desktop yet, only on Xvfb. What they say comes before anything new. To look at:

- Playing a quest they know well: does it match the game?
- The mistakes in "N findings...": which are real, which are on purpose, which are wrong claims? A wrong claim is a bug of the editor.
- Scaling above 100 %, "Open file" with a real program, a window manager.
- The newer NPCs of 8.60: their quests still have numbers instead of names.

### 2. Windows

`source/quest/` and `source/ui/quests/` were never compiled with MSVC. The code uses C++23 ranges a lot, so this is the likeliest place for a surprise.
Build it with `cmd /c build_ninja.bat` and run the tests. The CI builds Windows only for `master` and for pull requests, so pushing this branch checked nothing.
The last CI build of `master` (23 December 2026, before this work was merged anywhere) failed; look at why before blaming the quest code.

### 3. Real mistakes in the server files

The findings that the user calls real are repaired in the server repository, not here. Kevin's 232 = 6 is in the original 7.72 file too, so it may be left as it is.
Most NPC files are generated ("Do not edit by hand"): an edit is lost when the generator runs again.

### 4. Step 3: quest files

One file per quest that the server and the editor both read. **It changes the server, so it needs its own design and plan, approved by the user.** Nothing of it is started.

Suggested cut, each part useful by itself:

1. *Design.* The format and the answers to the questions below. The kinds of steps it needs are counted at the end of `build-arch/quest-report/772.txt` and `860.txt` (see "How to run it").
2. *Server.* Load and check quest files, then merge their answers into those of the NPC. The merge is the hardest part: normal talk must not change. Its tests come first.
3. *Editor, reading.* The window shows a quest file like any other quest. `quest_graph` does not ask where a step comes from, so flow, checks and playing should work with little change.
4. *Editor, writing.* Creating and editing, with an undo of its own. Chests and doors on the map use the undo of the map.
5. *A first new quest of the user*, small, from start to end.

Step 4 of the design, moving old quests, comes after that and only where it pays off.

Where to look in the server (`/home/jessec/TFS-RUST`):

| What | Where |
|---|---|
| Which answer an NPC picks | `crates/tfs-rust-core/src/npc/match_rule.rs` |
| Numbers kept for the owner, 50000 to 59999 | `OWN_IDS` in `crates/tfs-rust-common/src/data_paths.rs` |
| Tests that refuse those numbers in shipped data today | `edited_scripts.rs` and `quest_chests.rs` in `crates/*/tests/` |
| Test that fails on an edited generated NPC | `npc_import_drift.rs` in `crates/*/tests/` |
| Checking all files without a start | `tfs-rust --check-data`, `crates/tfs-rust-core/src/check_data.rs` |
| Reloading NPCs | `crates/tfs-rust-core/src/npc/reload.rs` |

## Questions for the user before step 3

1. Which quest is the first new one? A real example keeps the format small.
2. For which versions does a quest file count: all, or can it name them, like the folders in `data/versions/`?
3. Lua table, or another format? Lua fits the other data files and the editor can already read plain tables. Recommended, as long as it holds plain values only.
4. Does a quest file also fill the quest log of 8.0 and 8.60? It changes what players see.
5. Which branch of the server is the work based on?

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

- `/home/jessec/TFS-RUST` is the live server. `/mnt/storage2/TFS_RUST` is an older copy with other quest doors and chest ids.
- `config.lua` holds the database password. Read only the version numbers from it, and never print it.
- Try the window on a copy of `data/` with a `config.lua` that holds only the version, never on the real folder.
- No server content in this repository. The reports stay in `build-arch/`, which git ignores.
- `config.toml` in the root is the editor's own settings. It is ignored now; do not add it.
- `test_tfs_rust_real_maps` always says "Skipped", also before this work.
