# Quest files, part 4: the way to Meriana as the first quest file

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 24 December 2026, approved by the owner with option B, and built. What was found on the way is in [the handover](2026-12-24-quest-next-handover.md).

**Goal:** Eleonore's ring, the errand and "peg leg" run on 8.60 from one quest file, and The Shattered Isles stand in the quest log.

**Architecture:** the finished scripts of the Isles come in with a merge. What they do on this stretch is recorded first. Then the quest file takes over, the old rules are deleted, and the recording shows what changed. No new Rust code outside the tests.

**Tech stack:** Lua data and Rust tests in the server worktree `/home/jessec/tfs-rust-quest-files`, branch `feature/quest-files`, on top of `95f25802`. `core/` means `crates/tfs-rust-core/src/`, `860/` means `data/versions/860/`.

**Spec:** [quest files](../specs/2026-12-24-quest-files-design.md), section "Moving an existing quest". Before it: [part 3](2026-12-24-quest-files-part-3.md).

**The draft of the quest file** is `.superpowers/sdd/2026-12-24-quest-files-part-4/the_shattered_isles.lua` in the server worktree, which git ignores there. It is not copied here, because server content does not belong into this repository. If it is lost, the table in "The quest file" and the old rules in `860/npc/scripts/` are enough to write it again.

## Global constraints

- 7.4, 7.72, 8.0 and 10.98 stay as they are. Everything lies under `860/`.
- The quest numbers 12175, 12181, 12184 and 12185 keep their meaning. Saved characters may have them.
- Texts, prices and rewards are those of today's scripts, word for word. What differs is in "What changes for players" and nowhere else.
- The other thread keeps working in `/home/jessec/TFS-RUST-private`, and `/home/jessec/TFS-RUST` is the live server. Neither is changed.
- **8.60 work is private.** In the worktree `origin` is the public repository. Nothing is pushed.
- `data/quests/own/key.lua` stays out of every commit and is moved away for a full test run.
- Apart from the merge in task 1, nothing is committed without the owner's word. The merge commit is part of what the owner approves with this plan.
- The three CI commands: `cargo fmt --all -- --check`, `cargo clippy --workspace --all-targets --locked -- -D warnings`, `cargo test --workspace --locked`.

## Review focus

1. A player who is in the middle of the quest when the file takes over: every value the scripts could leave goes on. (Task 3)
2. The ring gets lost, or the gold for Charlotta or the captain is spent: the player can still go on. (Task 3)
3. "yes", "no" and "gold" said to these three NPCs about something else, such as a spell or the trip to the treasure island, or by a player who only stands by. (Tasks 2 and 3)
4. A rule that stays in an NPC file and can never be reached any more, or a function without a caller. (Task 3)

## 1. Code audit

- **The Isles are finished as scripts.** Commit `6beffb0e` on `private/860` has everything from the shipwreck to the pirate outfit, with tests, written from TibiaWiki rev 318222. The design expected to add the raking of the tree; it is there already. So this part is a move, and the scripts are the "old" side.
- **Where this stretch lives today:** 12 rules in `860/npc/scripts/eleonore.lua`, 4 in `charlotta.lua`, 5 and a custom predicate in `captain_waverider.lua`, `ShatteredIsles.rake` in `860/scripts/lib/shattered_isles.lua` and its action in `860/scripts/actions/map/shattered_isles.lua`. These numbers are set in none of the other files, except 12175 by Jack Fate on Goroma and 12185 by Hjaern.
- **Two facts of the design were wrong.** The tree is item 26094, not 6094, and stands at 32421, 32770, 1. The number 86117 is not used by anything; 12175 says that the quest has begun.
- **Hjaern** in Svargrond has a stray copy of the errand. `860/npc/lib/shattered_isles.lua` keeps him quiet, and a test proves it. That stays, because his file is generated.
- **The branches differ.** `private/860` is 11 commits ahead of our base. A trial merge has conflicts in three files, all small:
  - `core/create_at_creature.rs`: they start the decay of a new thing in a body slot, where we moved the code to `put_in_body_slot`. The call belongs into that function.
  - `core/lib.rs`: both add modules. `core/tool_use.rs`: both change the imports.
- **`scripts_world` of the 8.60 tests reads no quest files** (`core/svargrond_860_tests.rs:105`). Without that, the test of the Isles would not see the new file.
- **`shipped_quest_files_are_right`** uses Eleonore's own file as its example of a number set twice. She sets none after the move.

**Tried on a copy:** the draft, with the data of `42b57660` and the server built from part 3. `--check-data` gives 0 errors and 0 warnings on the converted map. A reviewer compared its texts with the old files, character by character. With the tree one tile off it warns. On `forgotten.otbm`, which has no Isles, it warns once that the tree is missing.

Seen on the way, not part of this: Captain Waverider takes everybody to the treasure island who says "map".

## 2. Architecture

**Option A, targeted.** Only the three missions of this stretch, talks and log. The log then lists three missions and calls The Shattered Isles completed as soon as Eleonore has told about Ray, although most of the quest is still ahead.

**Option B (recommended).** The same move, and the log also has the five missions whose numbers the scripts already keep: "Access to Goroma", "A Poem for the Mermaid", "A Djinn in Love", "Access to Laguna Island" and "The Counterspell". The file only looks at these numbers (`uses`). The quest is then completed when these eight are. Ray's missions, "Access to Nargor" and the reputation in Sabrehaven follow with part 7, because the scripts count them in another way than the texts.

### The quest file

`860/quests/the_shattered_isles.lua`, with `numbers = { questline = 12175, ring = 12184, errand = 12185, meriana = 12181 }`.

| Step | Who or where | Needs | What happens |
|---|---|---|---|
| Eleonore lost her ring | Eleonore: ring, mission | ring 0 or 1 | asks for the ring, ring = 1 and questline = 1; later a reminder |
| Rake the ring out of the tree | rake 3452 on 26094 at 32421, 32770, 1 | ring 1 | crystal ring 6093, ring = 2 |
| Bring the ring back | Eleonore: ring, mission, yes | ring 2 | takes the ring, 150 gold, ring = 3. Without the ring other words and the same gold. Both lead on to the errand |
| A small errand | Eleonore: ring, mission, yes, yes | ring 3, errand 0 | 200 gold, errand = 1 |
| Bring Charlotta the gold | Charlotta: errand, gold, yes | errand 1 | takes 200 gold, errand = 2 |
| Tell the password | Eleonore: errand, peg leg, mission, yes | errand 2 or 3 | 5 gold and errand = 3, then the story of Ray, errand = 4 and meriana = 1 |
| Sail to Meriana | Captain Waverider: peg leg, yes | meriana 1 | takes 50 gold, to 32346, 32625, 7 |

The quest log starts with questline = 1. Its texts come from the catalog of the data pack, `025_the_shattered_isles.lua`. They all fit the limits of the client.

### What stays outside

- Greetings, farewells, "here", Ray and the mermaid at Eleonore, the spells of Charlotta, the treasure island of the captain, Hjaern.
- Eleonore's own "no" ("Then no."). It ends the questions of a quest file as well, a test of part 1 relies on that. A comment says so.

### What changes for players

| Today | With the quest file |
|---|---|
| The quest log knows nothing of the Isles | It lists them |
| The rake gives the ring without a word | "You have found a ring.", as in the data pack |
| Without room or strength the ring falls to the feet of the player | The player is told so and can rake again |
| "Your questlog has been updated." never comes on this quest | It comes at each step that the log shows, also at those that scripts still do |
| Any other word than "yes" to Charlotta's question gives "Then no." | "no" does. A word she knows gets its usual answer. To an unknown word she says nothing and the question stays open |
| The captain's effect 11 is seen on Meriana, and he says farewell to somebody who is gone | It is seen where the trip begins, and no farewell |
| In one sentence with two meanings, the NPC's own words come first: "yes, here is the gold" to Charlotta's price of a spell buys the spell, "bye" with "ring" ends the talk | The words of the quest come first, here "gold" and "ring" |

*Corrected after building:* this table also said that somebody who stands by could answer for another player. That is so only before 8.2. On 8.60 an NPC talks to each player apart, with the scripts as well as with the quest file.

Two things in the log look odd and are so in the data pack: "The Errand" is completed when Charlotta has the gold, though its last text sends the player back to Eleonore. And a player who only met Jack Fate on Goroma finds the quest in the log without a mission, until the ship is repaired.

## 3. Tasks

### Task 1: bring the branches together

**Files:** the three with conflicts; nothing else by hand.

- [ ] Look at `git log` and `git status` of `/home/jessec/TFS-RUST-private`. Take the newest commit of `private/860`, never uncommitted files.
- [ ] `git fetch /home/jessec/TFS-RUST-private private/860`, then `git merge --no-commit FETCH_HEAD`.
- [ ] Solve the conflicts as in the audit. In `put_in_body_slot`, `self.start_decay(iid)` comes after the notification, so rewards of quest files that go into a hand run out as well.
- [ ] Add a test to `core/quest_items_tests.rs`: a quest answer gives an item that runs out into an empty hand, and it decays. First watch it fail without the line.
- [ ] The three CI commands, with `key.lua` moved away. Expected: no failure.
- [ ] Commit the merge, without a push. It is a commit of its own, so that the move can be read alone.

### Task 2: record what the scripts do

**Files:**
- Modify: `core/svargrond_860_tests.rs` (`scripts_world`)
- Modify: `core/shattered_isles_860_tests.rs`
- Create: `core/shattered_isles_860_talks.txt`

**Interfaces:** `scripts_world()` keeps its signature. It now also runs `QuestFiles::read(&paths, &mut npcs, &items, &doors, None)`, asserts that `problems()` is empty, and calls `world.install_quest_files(read.report())`, as `world()` in `core/npc/quest_talk_tests.rs` does.

- [ ] Let `scripts_world` read the quest files. There are none yet, so all its tests pass as before.
- [ ] Write the test `the_way_to_meriana_word_by_word`. For each state below it holds each talk with a new player, and writes one block per talk: state, NPC, words, every line said, then ring, gold, the four numbers and the place. It compares the whole with the file. With `UPDATE_TALKS=1` it writes the file.
  - One world for all, because loading the scripts takes long. The player and the NPC are removed after each talk.
  - Rings are counted on the player with `player_get_item_type_count`, not with `held`, which counts the whole world.
  - The player is a druid: `vocation_id = 2`, and the world gets the vocations it needs. The test asserts that "light" asks for a price, so that the spells are really tried.
  - There is ground at 32346, 32625, 7 and at 32131, 32913, 7, or no trip happens at all.
  - States as (ring, errand, meriana; ring item; gold): (0,0,0; no; 0), (1,0,0; no; 0), (2,0,0; yes; 0), (2,0,0; no; 0), (3,0,0; no; 0), (3,1,0; no; 200), (3,1,0; no; 199), (3,2,0; no; 0), (3,3,0; no; 0), (3,4,1; no; 50), (3,4,1; no; 49).
  - Eleonore: each of ring, mission, errand, peg leg, here, mermaid, followed by nothing, by "no", by "yes" three times, and by "yes", "no".
  - Charlotta: each of errand, gold, light, food, followed by "yes", by "no", by "spell", and by the unknown word "xyzzy" and "yes". Also light and then "yes, here is the gold".
  - Captain Waverider: each of peg leg and passage, followed by "yes" and by "no"; and "yes" alone. Also "peg leg" and then "yes, peg leg". 200 gold more for passage.
- [ ] The recording does not see effects, farewells, a busy NPC and the rake. The rake has its own tests, a busy NPC gets one in task 3, and effects and farewells are looked at by hand.
- [ ] Record the scripts with `UPDATE_TALKS=1` and read the file through: it must show the course of the table above.
- [ ] Run it again without the variable. Expected: PASS. Change one text in `eleonore.lua` for a moment. Expected: FAIL. Undo that.

### Task 3: move the quest

**Files:**
- Create: `860/quests/the_shattered_isles.lua` from the draft
- Modify: `860/npc/scripts/{eleonore,charlotta,captain_waverider}.lua`, `860/scripts/lib/shattered_isles.lua`, `860/scripts/actions/map/shattered_isles.lua`
- Modify: `core/shattered_isles_860_tests.rs`, `core/npc/quest_talk_tests.rs`

- [ ] First the tests of what is new, in `core/shattered_isles_860_tests.rs`. Expected: FAIL.
  - `the_isles_stand_in_the_quest_log`: nothing before Eleonore's first request. Then the missions of this stretch step by step with their texts, taken from `world.quests` as in `the_example_of_the_documentation`. After `meriana = 1` the quest is not completed. With djinn 5, mermaid 3, goroma, laguna 1 and counterspell 4 it is.
  - `only_the_player_she_talks_to_is_heard`: a second player says "ring" and "yes" while Eleonore waits for the first one's answer about the ring. No number of theirs changes and they get no gold; the first player's "yes" still works. With the scripts of today this fails. *Built as `a_bystander_cannot_answer_for_somebody_else`, which passes with the scripts too: see the correction under the table. There is no busy NPC on 8.60.*
  - `the_rake_waits_for_a_player_with_room`: with no capacity left no ring, ring stays 1, and the player is told so. With capacity again it works. A rake on the same kind of tree elsewhere does nothing.
- [ ] Put the draft in place. Run `shipped_quest_files_are_right`. Expected: FAIL with "the file of Eleonore sets 12184 as well" and the like for Charlotta. This proves that the guard works on real files.
- [ ] Delete the old side:
  - Eleonore: the rules for ring and mission, errand and peg leg, and all "yes$". "no$" stays, with its comment.
  - Charlotta: the errand rule with quest value 1, both "yes$" with topic 1, and the rule for any word with topic 1. "errand" and "gold" without the quest stay.
  - Captain Waverider: "peg leg" twice, "yes" and "no" with topic 1001, and `quest12181`.
  - `Isles.rake`, `RAKED_TREE`, the action of item 3452, the line about the rake in the list of files at the top of the library, and the constants `RING` and `MERIANA`. `ERRAND` stays for Hjaern. The list of numbers there says that these belong to the quest file.
- [ ] The first lines of the three NPC files name the quest file next to the script library.
- [ ] Search the whole repository for `Isles.rake`, `RAKED_TREE`, `quest12181`, `Isles.RING` and `Isles.MERIANA`. Expected: nothing left.
- [ ] In `shipped_quest_files_are_right`, the example of a number set twice becomes Marina with 12179, whose file sets it. The `npc` of that example becomes Marina as well.
- [ ] Run `the_ring_and_the_errand_open_meriana`, which is not changed. Expected: PASS.
- [ ] Run `the_way_to_meriana_word_by_word`. Expected: FAIL, and the only differences are at Charlotta: where "spell" or "xyzzy" follows her question, and where "yes, here is the gold" answers the price of a spell while errand is 1. Any other difference is a mistake of the quest file and is repaired there. Then record again; the diff of the text file shows the wanted differences.
- [ ] Run all tests of the Isles, of quest files and of 8.60 NPCs. Expected: PASS.

### Task 4: the guide and the whole

**Files:** `docs/860/SHATTERED_ISLES_860.md`, `docs/860/README.md`, `docs/QUEST_FILES.md`, `HANDOVER.md`, `CHANGELOG.md` of the server; the handover of this repository.

- [ ] `SHATTERED_ISLES_860.md`: the new file in its table, the rake out of the row of the actions, "the quest log" out of "Missing" except for Ray's missions and the reputation, and how to move the next mission: record, write, delete, compare.
- [ ] `HANDOVER.md`, "How to do a quest": one line that there are quest files now, with a link to the guide. The rest belongs to the other thread.
- [ ] `QUEST_FILES.md`: one sentence that names the file as a full example.
- [ ] `--check-data` for 8.60 with `TFS_MAP_OTBM=/home/jessec/ausera-map-860/ausera.otbm`: 0 errors, 0 warnings. For 7.72 and 8.0 the same as before. For 8.60 on `forgotten.otbm` exactly the one warning about the tree.
- [ ] The three CI commands, with `key.lua` moved away and put back.
- [ ] A fresh reviewer reads the change against this plan.
- [ ] Update the handover here. Leave everything after the merge uncommitted for the owner.

## 4. Target and compatibility

- **Saved characters:** the same numbers with the same values. Somebody halfway goes on where they were. 12175 is set for everybody whom Eleonore has asked, so the log finds them.
- **Client:** the log goes out in the same packets as in part 2. No 7.72 packet changes.
- **Maps:** no map is changed. On a map without the Isles, 8.60 gives one warning at the start. It is true, and it stops nothing.
- **Merging back:** `private/860` can take `feature/quest-files` at any time. Until it does, a change of the other thread to the three NPCs can conflict with the deletions.
- **Editor:** no C++ code changes, so no Windows or Linux build is touched. **Until part 5 the quest window does not see quest files.** On this branch it shows this stretch of the Isles no longer.

## Done when

- The stretch runs from the quest file alone, and the recording differs only where this plan says so.
- The log shows it, and is not completed too early.
- All tests, clippy, fmt and `--check-data` are as above, and the reviewer has approved.
- By hand, for the owner, with an 8.60 client on the converted map and a test database: the stretch from Eleonore to Meriana, and the log at each step.
