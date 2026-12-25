# Quest files, part 7: the rest of The Shattered Isles

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: approved by the owner on 25 December 2026 with option A, and built. Not yet tried in the game.

**Goal:** all missions of The Shattered Isles run on 8.60 from the one quest file, and the quest log shows them all.

**Architecture:** the same way as part 4. First record what the scripts say and do, then let the quest file take over, delete the old rules, and compare. What a quest file cannot say stays in a script, and a `script` step in the file names it. No new Rust code outside the tests.

**Tech stack:** Lua data and Rust tests in the server worktree `/home/jessec/tfs-rust-quest-files`, branch `feature/quest-files`, on top of `48aa57f2`. One Catch2 test in this repository. `core/` means `crates/tfs-rust-core/src/`, `860/` means `data/versions/860/`.

**Spec:** [quest files](../specs/2026-12-24-quest-files-design.md), section "Moving an existing quest", and the guide `docs/QUEST_FILES.md` in the server. Before it: [part 4](2026-12-24-quest-files-part-4.md).

**The draft** is `.superpowers/sdd/2026-12-25-quest-files-part-7/the_shattered_isles.lua` in the server worktree, which git ignores there. `draft.py` beside it writes it, and takes every existing text from the scripts, so that none is typed twice. It is not copied here, because server content does not belong into this repository.

## Global constraints

- 7.4, 7.72, 8.0 and 10.98 stay as they are. Everything lies under `860/`.
- The quest numbers 12175 to 12187, 86113 and 87300 to 87313 keep their meaning. Saved characters may have them.
- Texts, prices and rewards are those of today's scripts, word for word. What differs is in "What changes for players" and nowhere else.
- `/home/jessec/TFS-RUST` is the live server and `/home/jessec/TFS-RUST-private` belongs to the other thread. Neither is changed.
- **8.60 work is private.** In the worktree `origin` is the public repository. Nothing is pushed.
- Nothing is committed without the owner's word.
- `data/quests/own/key.lua` and `docs/860/BLOOD_BROTHERS_AS_QUEST_FILE.md` stay out of every commit. `key.lua` is moved away for a full test run and put back.
- The three CI commands: `cargo fmt --all -- --check`, `cargo clippy --workspace --all-targets --locked -- -D warnings`, `cargo test --workspace --locked`.

## Review focus

1. A player who is in the middle of any mission when the file takes over: every value the scripts could leave goes on. (Tasks 1 to 3)
2. The letter, the pillow, the poem, the spellbook or the egg is lost. The letter and the pillow come again, the others behave as today. (Tasks 1 and 3)
3. A teleporter of the map has its own destination. A player who may not pass must not be carried over by it. (Tasks 1 and 2)
4. "yes", "no" and "mission" said to Chondur, Ariella, Morgan and Duncan about their other talks: outfits, the stake, the cookie, the trade. (Tasks 1 to 3)
5. A dead chicken, rat or sheep that still has loot in it. Chondur must neither take the loot nor say that the player has no corpse. (Task 2)
6. A rule, function, number or file that stays behind without a caller. (Tasks 2 and 3)

## 1. Code audit

**Where the rest lives.** Rules in 10 NPC files (Raymond, Marina, Ocelus, Chondur, Ariella, Morgan, Duncan, Klaus, Vulturenose, Jack Fate on Goroma), four more NPCs in `860/npc/lib/shattered_isles.lua` (Elvith, Karl, Sandra, Eremo), and three script files (`actions`, `movements`, `globalevents`) with their rules in `860/scripts/lib/shattered_isles.lua` (246 lines).

**The root cause of "not reached" in the quest window:** these NPC files build their answers with functions, which the window cannot read. With the draft in place every one of these missions is walked.

**Six things a quest file cannot say.** They stay scripts:

| What | Why | Stays in |
|---|---|---|
| The storm on the way to Thais | chance | `npc/scripts/jack_fate.lua` |
| The four mushrooms under Ramoa | things on four other tiles, taken away | `scripts/movements/map/shattered_isles.lua` |
| Sailing to Nargor | a captain's trip: "ray 5 or duncan 3", and no player killers | `npc/scripts/sebastian.lua` |
| Burning a catapult | 13 catapults, 26 places, 8 item ids | `scripts/actions/map/shattered_isles.lua` |
| Vulturenose looks at the clothes | `wears`, which the other thread adds | `npc/scripts/vulturenose.lua` |
| The pirate outfit | no field gives an outfit | `npc/scripts/raymond_striker.lua` |

**What part 4 left open, answered:** Raymond's missions, "Access to Nargor" and the errands can be in the log, because each follows one number. Only the *reputation* in Sabrehaven cannot: it comes from five numbers at once. The pack has no texts for these missions, so they are ours.

**Two places where the obvious way is wrong:**

- The tavern door 5281 is no quest door for this server, and a `door` step with it leaves out the whole quest. A `use` step that says "It is locked." while the guard has not let the player in does the same.
- All six teleporters between the islands have their real destination on the map. Without `otherwise = { teleport = ... }` a refused player would be carried over.

**Two weak spots in `core/shattered_isles_860_tests.rs`:**

- `use_item` passes no target when a thing is used alone. The server passes the thing itself (`core/container/ui.rs`, `player_use_item_core`). Chests of quest files do not open that way.
- `step` does not move the clock. A place step runs once per `server_ms` and tile (`core/quest_steps/mod.rs`), so the second visit of a tile does nothing in a test. In the game the clock runs.

**Tried on a throwaway copy**, with the draft in place, the two repairs above, and the old corpse, nests, plans, tavern door, turtles, teleporters and barrier deleted. The old NPC rules were still there, but the quest file answers first:

- `--check-data` with the converted map: 0 errors, and no warning about the quest file.
- The 15 tests of the Isles: 14 pass, from the wreck to the pirate outfit, and the 517 recorded talks are the same. The 15th is the log, which is meant to change.
- A corpse with loot in it: Chondur asks to empty it, and takes nothing.
- The editor's real-data tests: 16 of 17 pass, and the file comes back from the writer byte by byte. The 17th counts the steps that are not reached, see task 5.

The reviewer of this plan also deleted the old NPC rules in a copy of their own and compared 109,836 talks of 13 NPCs, once after task 2 and once after task 3. One thing differs besides the corpse with loot: with wreck 1 and goroma 1, "wood" gets no answer from Jack Fate on Goroma. No script leaves a player in that state.

**The branches.** `private/860` in `/home/jessec/TFS-RUST-private` has moved on to `fe5e5673`, with a quest log in Lua. A trial merge with today's `feature/quest-files` has conflicts in four files: `quests.rs`, `quest_log.rs`, `OWN_CONTENT.md` and `860/scripts/actions/map/shattered_isles.lua`. Part 7 adds one more, `860/npc/lib/shattered_isles.lua`. Merging stays the job of the other thread.

**Only reported, not part of this:**

- In the quest window a `script` step that sets nothing reads "not reached". That is misleading, and a small change in the editor would repair it.
- The editor writes `numbers` on one line, which is 420 characters long here.
- Captain Waverider still takes everybody to the treasure island who says "map".

## 2. Architecture

**Option A, targeted (recommended).** Everything the format can say today moves. The six things above stay scripts, named by a `script` step with its numbers, so the quest is complete to read. No change to the format, the server code or the editor.

**Option B, deep.** The format also learns `gives_outfit` and several places in one `at`, and the server and the editor learn both (reading, checks, writing, form, undo, guide). Then only the storm, the captain and the mushrooms stay scripts. The outfit field would help other quests too. It costs about as much as part 3 and part 6 had for one field each, touches the same server code as the merge that is still open, and each field would have one user today.

**Why A:** B gains little for this quest, and it can be added later without redoing A. Vulturenose moves with a few lines when `wears` is in the server.

**8.0 is not part of either option.** It has no NPCs and monsters of the Isles, and there is no 8.0 map to try them on: the converted map uses 3289 item types that 8.0 does not know. When there is a map, the files move down to `versions/800/`.

### The quest file

`860/quests/the_shattered_isles.lua`, from 257 to about 1360 lines: 31 talks, 30 places, 6 `script` steps, 15 missions in the log.

`numbers` gains wreck 12176, mermaid 12177, goroma 12178, djinn 12179, laguna 12180, counterspell 12182, spellbook 12187, spellbook_found 87300, ramoa 87301, talahu 87302, malada 87303, ariella 87304, morgan 87305, duncan 87306, dolls 87307, ray 87308, plan_1 to plan_3 87309 to 87311 and egg_found 87312. `uses` is outfit 86113 and tavern 87313, which scripts set.

| Part | Talks | Places |
|---|---|---|
| Goroma | Jack Fate Goroma | |
| Laguna Islands | Raymond, Marina, Ocelus, Elvith | 8 turtles |
| Counterspell | Chondur | the corpse, 3 tiles of the barrier |
| Ramoa, Talahu, Malada | | 6 teleporters |
| Errands of Sabrehaven | Ariella, Karl, Morgan, Eremo, Duncan, Chondur | |
| Captain Striker | Raymond, Sandra, Duncan, Klaus | 7 nests, the tavern door, 3 plans |

The corpse and the nests are `chest` steps. So `860/scripts/globalevents/shattered_isles.lua`, which gave the corpse an action id, goes.

### The log

The eight missions of today stay, word for word. Seven are new, with our texts:

| Mission | Number | Texts for |
|---|---|---|
| Captain Striker's Missions | ray | 1 to 13 |
| Access to Nargor | ray | 5 |
| Food and Beer for Ariella | ariella | 1 to 4 |
| Morgan's Letter | morgan | 1, 2 |
| Duncan's Requests | duncan | 1 to 4 |
| Voodoo Dolls for Chondur | dolls | 1 to 6 |
| Shipwrecked | wreck | 1, 2 |

### What stays

- Greetings, farewells, trades, outfits, the stake, the cookie, Marina's yarn, the pirate hat and sabre, "striker" and "mermaid" at Eleonore, all trips of both Jack Fates and Sebastian, Raymond's hunting task.
- "no" at Jack Fate on Goroma and at Duncan: their own rule also ends the questions of the quest file, as with Eleonore.
- `860/npc/lib/shattered_isles.lua` keeps only the rule that quiets Hjaern. `private/860` has repaired Hjaern itself, so the file goes with the merge.
- `860/scripts/lib/shattered_isles.lua` keeps the numbers that scripts read, the storm chance, the altar, the catapults, the pirate set and `maySailToNargor`.

### What changes for players

- The quest is completed in the log only when all 15 missions are.
- Teleporters, turtles and the barrier show one effect, where the player steps on, and none at the arrival. A refused player sees none.
- A refused player always lands on the same tile beside the teleporter or turtle, not on the one they came from.
- The nests on Nargor say that they are empty to somebody without Duncan's mission. Today nothing happens.
- The corpse, the nests, the plans and the tavern door cannot be moved or turned.
- **Elvith, Karl, Sandra and Eremo want a greeting first** (found by the last review, after the approval). Today they answer about the quest without a "hi".
- **Only the seven nests on Nargor give the egg.** Today each of the 43 nests on the map does, while Duncan waits for one, and 25 of them lie near the Laguna Islands. Duncan asks for an egg "from Nargor".
- **Chondur does not take a corpse with something in it.** Today it goes with its loot. He says "There is still something in it, child. Empty it first.", which is our text.

## 3. Tasks

### Task 1: record what the scripts do

**Files:**
- Create: `core/talk_recording.rs` (tests only), `core/shattered_isles_860_missions_tests.rs`, `core/shattered_isles_860_mission_talks.txt`
- Modify: `core/shattered_isles_860_tests.rs`, `core/lib.rs`

**Interfaces, produced:**

```rust
// talk_recording.rs
/// A new player for one talk.
pub(crate) struct Case {
    pub numbers: &'static [(u32, i32)],
    pub items: &'static [(u16, u32)],
    pub gold: i32,
}
// The worn outfit is no part of a case: `chondur_gives_the_staff_…` covers it.
/// Every line said, then the values of `watched`, the count of `things`, gold and place.
pub(crate) fn record(world: &mut GameWorld, case: &Case, npc: &str, words: &[&str], watched: &[u32], things: &[u16]) -> String;
/// Compares with the file, or writes it with UPDATE_TALKS=1.
pub(crate) fn assert_recorded(file: &Path, said: &str);
```

- [ ] `use_item`: pass `target.or(Some(item))` to `fire_on_use_action`. Run the 15 tests of the Isles. Expected: PASS, still with the old scripts.
- [ ] `Isles::step`: `self.world.clock.server_ms += 50;` before the step. Run them again. Expected: PASS, still with the old scripts.
- [ ] Take the comparison at the end of `the_way_to_meriana_word_by_word` out into `assert_recorded`, and make `struct Isles`, its `new`, `tile`, `quest`, `set`, `give`, `held`, `step`, `use_item` and `here` `pub(crate)`. Expected: PASS, the old recording is not changed.
- [ ] Write `the_missions_word_by_word`. It records each first word below in each case, followed by each of: nothing; "yes"; "yes, yes"; "no"; "yes, no"; "xyzzy, yes". Watched are all numbers of the draft and 3900, 3927, 12400, 12402, 12403, 15000, 86113, 86115 and 87313. In each case where something is asked for, once with it and once without. The corpses are empty here; a full one has its own test in task 2.

| NPC | Cases | First words |
|---|---|---|
| Jack Fate Goroma | wreck 0, 1 (30 and 29 of 5901), 2 with goroma 1 | wood, ship, wreck, passage, sail, name, bye |
| Raymond Striker | laguna 0 with mermaid 0 to 3 | eleonore, mission, mermaid |
| Raymond Striker | laguna 1, each ray 0 to 13; ray 1 with the four errands done, and with each one missing; ray 8 with all plans, and with each one missing; ray 11 with and without 6105 | mission, mermaid, outfit, task |
| Marina | mermaid 0 to 3; djinn 0 to 5; 12402 at 0 to 2 | raymond, date, silk, honey |
| Ocelus | mermaid 1 to 3 with djinn 0 to 5, with and without 5952 | eleonore, mermaid, love poem |
| Elvith, Karl | 200 or 199 gold; 80 or 79 gold | love poem; whisper beer, beer |
| Chondur | spellbook 0 and 1, with and without 6120; counterspell 0 to 4 with and without 4330, 3994, 4095; dolls 0 to 6 with laguna 0 and 1, with and without 5810; 15000 at 0 and 1; 12403 at 11 and 12 | mission, spellbook, counterspell, energy field, energy barrier, task, stake |
| Ariella | laguna 0; ariella 0 to 4 with and without 100 of 3600 and 6106; 3900 at 31; 86113 at 1 | mission, cookie, addon |
| Morgan | laguna 0; morgan 0 to 2 with and without 6113 | mission, addon, firebird |
| Duncan | laguna 0; duncan 0 to 4 with ray 0 and 4, with and without 6108 and 6125; 86115 at 0 and 1 | mission, task, eye patches |
| Eremo | morgan 0 to 2 with and without 6113 | letter, spell |
| Sandra | ray 1 to 3; the whole talk "fafnar", "yes", "your continued existence is payment enough", and "yes" and "no" in the place of the last | fafnar |
| Klaus | ray 8 to 12, with and without 6105 | mission |
| Vulturenose, Sebastian | tavern 0 and 1; ray 4 and 5, duncan 2 and 3 | enter; nargor, passage |

  Ocelus also gets the talk of four words, "eleonore, mermaid, date, yes", and "yes" at Karl after "beer" to see that he still sells beer.
- [ ] Run it with `UPDATE_TALKS=1`, then without. Expected: PASS. Read the file once: every NPC but Elvith, Karl and Sebastian has at least one answer in it that sets a number, and these three take gold or answer the question about the passage.
- [ ] Write `every_turtle_and_teleporter_leads_where_it_should`: each case with a new `Isles`, because a second step from the same tile panics; a table of all 8 turtles (5756 with its unique id), the 6 teleporters and the 3 tiles of the barrier, with start, tile and arrival from the draft. The 1949 get their real destination with `Item::set_tele_dest`. After each step the test calls `world.apply_tile_creature_specials(player, here)`, as a real step does, and compares the place. For the turtle on Meriana, the three ways out and the barrier, once with the number and once without; the step starts on the tile to which a refused player goes back. Expected: PASS with the old scripts.
- [ ] Run fmt and clippy.

### Task 2: Goroma, the Laguna Islands, the counterspell and the three islands

**Files:**
- Modify: `860/quests/the_shattered_isles.lua`; `860/npc/scripts/{jack_fate_goroma,raymond_striker,marina,ocelus,chondur}.lua`; `860/npc/lib/shattered_isles.lua`; `860/scripts/{lib,actions/map,movements/map}/shattered_isles.lua`; `core/npc/quest_talk_tests.rs`
- Delete: `860/scripts/globalevents/shattered_isles.lua`

**Consumes:** the recording and the table of task 1.

- [ ] Copy the steps of the draft up to "Four mushrooms in the basins under Ramoa", with these new `numbers`: wreck, mermaid, goroma, djinn, laguna, counterspell, spellbook, spellbook_found, ramoa, talahu, malada. Those of them that stand in `uses` today leave it: mermaid, goroma, djinn, laguna, counterspell. `dolls` and Chondur's answers about them come in task 3. The log stays as it is.
- [ ] Delete from the scripts: the six rules in lines 35 to 58 of `jack_fate_goroma.lua` (his farewell, trip and "no" stay); the five rules of "eleonore", "mission" and "mermaid" at Raymond, for whoever is no friend of the rebels; three rules at Marina; the eight quest rules of Ocelus, lines 28 to 103, which leaves him his greetings; the spellbook, barrier and counterspell rules with the function `corpse` at Chondur, and his `no$` rule for topics from 41 (`chondur.lua:148`) that belongs to them; Elvith in `npc/lib`. Then every local that has no reader left in these files (such as `WOOD` in `jack_fate_goroma.lua` and `price` in `npc/lib` after task 3), and the header comments that name what is gone.
- [ ] Delete in `scripts/lib`: `corpse`, `barrier`, `hubs`, `teleporter`, `turtles`, `turtle`, `CORPSE_ACTION`, and every number without a reader. In `actions` the corpse, in `movements` all but the altar.
- [ ] `shipped_quest_files_are_right` uses Marina's 12179 as its example of a number set twice. Take 12402, which her file still sets, in the quest text and in the expected message.
- [ ] Add `a_corpse_with_something_in_it_stays_with_the_player` to `core/shattered_isles_860_tests.rs`: for (1, 4330), (2, 3994), (3, 4095) a player with a corpse that holds 5 of 3031 says "counterspell", "yes". The answer holds "Empty it first.", the number and the corpse stay as they are. Then without the coins: the number is one higher and the corpse is gone. The test finds the corpse through `world.items` and puts the coins in with `container_add_thing`, so nothing in `quest_items.rs` has to change. Expected before the copy: FAIL, after it: PASS.
- [ ] Run `the_missions_word_by_word`. Expected: PASS without recording again. Every difference is a mistake of the file and is repaired there. A difference that cannot be repaired is shown to the owner before anything is recorded again.
- [ ] Run `every_turtle_and_teleporter_leads_where_it_should`, the other tests of the Isles, `quest_talk_tests` and `hunting_tasks_860`. Expected: PASS, with no change to `a_poem_for_the_mermaid_…`, `chondur_makes_a_counterspell_…`, `an_island_opens_…` and `the_altar_wants_…` but the clock of task 1 and the call of `fire_on_startup`, which goes.
- [ ] Search `860/` and `core/` for each deleted name with its table, such as `Isles.corpse` and `ShatteredIsles.corpse`, and in the file itself for each deleted local. A bare word is no use: `sebastian.lua` has its own `trusted`. Expected: no hit.

### Task 3: the errands of Sabrehaven and Captain Striker

**Files:**
- Modify: `860/quests/the_shattered_isles.lua`; `860/npc/scripts/{raymond_striker,chondur,ariella,morgan,duncan,klaus}.lua`; `860/npc/lib/shattered_isles.lua`; `860/scripts/{lib,actions/map}/shattered_isles.lua`; `core/shattered_isles_860_missions_tests.rs`

- [ ] Write `a_nest_gives_one_egg_and_only_for_duncan`: at all seven nests, duncan 2 gives nothing, duncan 3 gives one 6125 and sets 87312 to 1, a second nest gives nothing. And `the_tavern_and_its_plans`: tavern 0 leaves the door 5281 closed, tavern 1 opens it, a 5281 elsewhere follows the door rules; each plan sets its number once and only while ray is 8. Run them with the old scripts. Expected: PASS. Then add `a_nest_elsewhere_gives_no_egg`: duncan 3 and the nest at (32362, 32979, 7). Expected: FAIL, because the old script gives the egg there; PASS after the next steps.
- [ ] Copy the rest of the steps of the draft, and the last `numbers` and `uses`.
- [ ] Delete from the scripts: every "mission" rule of Raymond with the function `mission`, `trusted` and `studiedMaps`, so that he keeps his greetings and the outfit; the dolls of Chondur; the errands of Ariella, Morgan and Duncan with their "yes" and "no"; all of Klaus but the greetings (his file stays, a quest can join only an NPC with a talk); Karl, Sandra and Eremo in `npc/lib`, whose comment then says that only Hjaern is left and why. Then the locals without a reader and the header comments, as in task 2.
- [ ] Delete in `scripts/lib`: `isTrusted`, `plans`, `studyMap`, `studiedAllMaps`, `TAVERN_DOOR`, `tavernIsShut`, and every number and `RAY_*` without a reader. In `actions` the nest, the map and the door. The fire bug stays.
- [ ] Run both word-by-word tests, the three new tests and `the_missions_of_the_rebels_end_with_the_pirate_outfit`. Expected: PASS, the last one unchanged.
- [ ] Run `shipped_quest_files_are_right`. Expected: PASS, so no NPC file sets a number of the quest any more.
- [ ] Search `860/` and `core/` for each deleted name with its table, such as `Isles.corpse` and `ShatteredIsles.corpse`, and in the file itself for each deleted local. A bare word is no use: `sebastian.lua` has its own `trusted`. Expected: no hit.

### Task 4: the log, the guide and the whole server

**Files:** `860/quests/the_shattered_isles.lua`; `core/shattered_isles_860_tests.rs`; `docs/860/SHATTERED_ISLES_860.md`, `docs/QUEST_FILES.md`, `CHANGELOG.md`, `HANDOVER.md` of the server.

- [ ] Change the end of `the_isles_stand_in_the_quest_log`: it sets the numbers that are missing one by one, 12179 to 5, 12177 to 3, 12178 to 1, 12180 to 1, 12182 to 4, 12176 to 2, 87304 to 4, 87305 to 2, 87306 to 4, 87307 to 6 and 87308 to 13. Before each the quest is not completed, after the last it is, with 15 missions. Also: ray 4 does not list "Access to Nargor", ray 5 does; dolls 3 says "2 of the five". Expected: FAIL, 8 missions.
- [ ] Copy the seven missions of the draft. Expected: PASS.
- [ ] `SHATTERED_ISLES_860.md`: the table of files, the numbers that the quest file alone sets, the six things that stay scripts and why, the changes for players under "Different" and "Ours". "Missing" keeps the reputation only. The section about moving the next mission goes into `docs/QUEST_FILES.md` as "Moving an old quest", in the same four steps, because this quest is done.
- [ ] `--check-data` for 8.60 with `TFS_MAP_OTBM=/home/jessec/ausera-map-860/ausera.otbm` on a copy of `data/` with a `config.lua` that holds only the version. Expected: 0 errors, and the same warnings as before this part (today one, about the spawn of "Yalahari"). For 7.72 and 8.0 the same output as before.
- [ ] The three CI commands, with `key.lua` moved away and put back.
- [ ] `git merge-tree` with the head of `private/860` in `/home/jessec/TFS-RUST-private`, `fe5e5673` today. The `private/860` of the worktree's own repository is older (`bb7895b0`) and proves nothing. That folder is only read: `GIT_OPTIONAL_LOCKS=0`, its objects through `GIT_ALTERNATE_OBJECT_DIRECTORIES`, new objects through `GIT_OBJECT_DIRECTORY` into the scratchpad. Expected: conflicts in the four files above and in `860/npc/lib/shattered_isles.lua`, no others. Write into the handover how the two files of the Isles are resolved: the library goes, and the fire bug keeps the line that Blood Brothers added.
- [ ] A fresh reviewer reads the change against this plan.

### Task 5: the editor's side

**Files:** `tests/test_quest_real.cpp`, `docs/superpowers/plans/2026-12-24-quest-next-handover.md`, this plan.

- [ ] `way_to_meriana_can_be_played` expects one step that is not reached, the ring that got lost. Expect these titles instead, compared as a sorted list: "Bring the ring back", "Morgan's letter", "The pillow" (the three things that a walked player never loses), and the five `script` steps that set nothing, "A storm wrecks the ship to Thais", "Four mushrooms in the basins under Ramoa", "Sail to Nargor", "The guard of the tavern" and "The pirate outfit". `lacks_items` stays checked for the ring.
- [ ] Add to the same test that some walk ends with 87308 = 13. That is the whole quest.
- [ ] Run the real-data tests with the worktree's data: `RME_TFS_DATA=/home/jessec/tfs-rust-quest-files/data RME_TFS_CLIENT_772=/home/jessec/Downloads/Tibia772 build-arch/test_quest_real "[real]"`. Expected: 17 of 17. With the live data: 14 pass and 3 skip, as before.
- [ ] Run `ctest --test-dir build-arch --output-on-failure`. Expected: PASS.
- [ ] Update the handover: part 7, what was found, what nobody has tried.

## 4. Testing strategy

| What | How |
|---|---|
| What every NPC says, takes, gives and sets | recorded with the old scripts, compared after each task (`the_missions_word_by_word`) |
| Turtles, teleporters, barrier | a table of start, tile and arrival, once with the old scripts and once with the file, with the map's own teleporters |
| Corpse, nests, plans, tavern door, full corpses | tests of their own, tasks 2 and 3 |
| The log | one number after the other, task 4 |
| Mistakes in the file, places that the map does not have | `--check-data` with the converted map |
| The quest as a whole, reading and writing it in the editor | the real-data tests of the editor, task 5 |
| What it looks like in the client | by hand, see "Done when" |

## 5. Target and compatibility

- **Saved characters:** the same numbers with the same values. Somebody halfway goes on where they were.
- **Quest log:** whoever had the eight missions sees the quest open again. The log of the Isles has not been on the live server yet, so nobody has.
- **Maps:** no map is changed. On a map without the Isles the server gives one warning for each of the places at the start. They are true and stop nothing. Today it is one.
- **Reading is all or nothing:** one mistake in the file leaves out the whole quest, no longer only the way to Meriana. `--check-data` and `/reload quests` find it before a player does, and a reload keeps the version that runs.
- **Order with the other thread:** part 7 can be built now, on `feature/quest-files`, or after their merge. Now is simpler if they have not begun to merge; then they merge once, with all of the Isles. If they have begun, part 7 waits for them.
- **Editor:** only a test changes, so Windows and Linux builds, OTBM and the user interface stay as they are.

## Done when

- The whole quest runs from the quest file and the six scripts that it names, and the recording is the same as before.
- The log shows 15 missions and is completed with the last.
- The quest window walks the quest to its end.
- All tests, clippy, fmt and `--check-data` are as above, and the reviewer has approved.
- By hand, for the owner, with an 8.60 client on the converted map and a test database: one trip each way with a turtle and with an island teleporter, the barrier before and after the counterspell, the corpse, a fresh and a looted chicken for Chondur, a nest, the tavern door and the plans, and the log after each mission.
