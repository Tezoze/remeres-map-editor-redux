# Quest files, part 3: things, chests, doors and tiles

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 24 December 2026, approved (option B) and built: commit 95f25802.

**Goal:** a quest file can hold the steps outside the talks: using a thing, a chest, a door and a tile.

**Architecture:** `parse.rs` and `check.rs` learn four new kinds of steps. The quests that run give a table by place. The core asks that table first when something is used, and last when a player steps on a tile. Deciding which step fits is a function of its own, apart from doing it.

**Tech stack:** Rust, in the server worktree `/home/jessec/tfs-rust-quest-files`, branch `feature/quest-files`, on top of `30ec0fd4`. All paths below are relative to `crates/` there. `content/` means `tfs-rust-content/src/`, `core/` means `tfs-rust-core/src/`.

**Spec:** [quest files](../specs/2026-12-24-quest-files-design.md), sections "Kinds of steps", "What a step or an answer can hold", "Rules" and "How places work". Before it: [part 2](2026-12-24-quest-files-part-2.md).

## Global constraints

- "At the place" means directly on that tile. With a tool, this is asked of the thing it is used on. The tool may be anywhere.
- When nothing stands in the table for a place, everything goes on as today. 7.72 sends the same packets as before.
- A number that was never set is 0.
- A door and a chest own their place: the normal rules never run there.
- A step checks everything first and then does everything. When it cannot, no number changes and nothing is taken.
- A mistake in a quest file never stops the server or another quest. Its doors and chests stay shut, as far as their places can be read.
- Maps, map format, database and Lua functions stay as they are.
- `/home/jessec/TFS-RUST` is not touched. `data/quests/own/key.lua` stays out of every commit and is moved away for a full test run.
- No commit without the owner's word.
- The three CI commands: `cargo fmt --all -- --check`, `cargo clippy --workspace --all-targets --locked -- -D warnings`, `cargo test --workspace --locked`.

## Review focus

1. A full bag or too little capacity, with one or several rewards: the player is told so, keeps everything, and can come back. (Task 3)
2. The quest file is broken or deleted while the server runs: a broken one opens no door and empties no chest; a deleted one leaves nothing behind. (Task 4)
3. A walk step that sends the player to a place from which something sends them back: they are not sent around without end. (Task 5)
4. A step that gives something and can be repeated: the console warns before players find it. (Task 1)
5. Another thing at the place, the thing in a bag of somebody who stands there, or a rake used elsewhere: the usual rules. (Tasks 3 and 4)

## 1. Code audit

- **One door for every use.** Both ways to use something, alone and on something else, go through `fire_on_use_action` (`core/lua/scope.rs:258`), before scripts, doors, food and keys. That is the one place to ask. When a thing is used alone, `target_item` is the thing itself. `None` means that it was used on a creature or on nothing.
  `use_with_creature` (`core/receiving/objects.rs`) does not ask whether the used thing is a tool. So a client can use **the door itself on a creature**, and the door opens by the rules of the map.
- **One door for every step.** `fire_creature_step_events` (`core/lua/scope.rs:303`) runs twice: before the player leaves, and after they have landed. It returns early when no script listens, so the quest steps need a wrapper around it.
  The second call is made from a queue (`flush_step_events_after_announce`, `core/walk/mod.rs`) that runs until it is empty. A teleport inside a step adds to that queue. **Two places that send a player to each other would never end,** and a flag for "a step is running" would not see it.
- **`on_use_quest` (`core/tool_use.rs`) checks weight and room for one object only,** and it mixes text, weight, making and storage in one function. Quest steps can give several things. `place_at_creature` can say "no room", but only after the first things are placed already, and on 8.60 they may have joined a stack and cannot be taken back.
- **Quest doors** (`core/doors.rs`): the door types are in `defs/doors.lua`, which only the core reads. An open quest or level door closes when its creature leaves (`close_on_separation`). An ordinary door does not. So a door step must name a closed quest door or level door. The door opens to its id + 1.
- **An open level door throws back** who has less than the level on the map (`doors::on_creature_step`). For a door of a quest file that rule must not run.
- **A quest chest of today is protected by its action id,** and only by that: from being carried away (`core/player/move_policy.rs`), from decay (`core/decay/apply.rs`) and from being smashed (`destroy_item` in `core/tool_use.rs`). The things of quest files have no action id.
  The common chest 2472 can be carried, turned (to 2482) and smashed (to 3137). Turning it once would end the quest for everybody. A desintegrate rune deletes it, a monster kicks it aside, a trade takes it, a rope pulls it up and a hole swallows it. None of these look at quest things at all.
- **Two functions carry the moves out of a tile:** `internal_move_item` (`core/game_world/item_move.rs`) and `move_tile_item_or_restore` (`core/refused.rs`). Players, trade, rope, holes, closing doors and scripts all end there. Only the clearing of a house takes things by itself (`house_clean_field` in `core/house/ownership.rs`): a chest in it would go to the owner's depot. Deleting has no such place, because spells, refreshes and scripts share it.
- **Monsters that kick things** take a tile with a movable blocker for free, in planning and in the step itself. If only the kick is refused, the monster walks into the chest.
- **Decay:** nothing on the map decays from the start, only after something has happened to it, such as a refresh of its sector. `stop_decay` on a thing that does not decay sets its remaining time to 0. So only things that really decay may be stopped, and only those resumed.
- **Taking money can need room:** `player_delete_money` gives change as new coins.
- `QuestSet::load` leaves a file with a mistake out whole. Which doors it had is lost then.

Seen on the way, not part of this: the quest door 5749 / 5748 of 8.60 opens to the lower id, which the server cannot do. It stays out of `doors.lua`, so a quest file that names it gets a message.

## 2. Architecture

**Option A, targeted.** At install, write action ids and door numbers onto the things on the map and let the old chest and door rules work. Little new code. But "3 or more" cannot be said at a door, several rewards cannot be checked, a rake would still need a script, and the map would hold values that no map file has.

**Option B, as decided in the design (recommended).** A table of its own, asked before the old rules. The old rules stay as they are.

| File | Job |
|---|---|
| `content/quest_files/mod.rs` | The new kinds of steps |
| `content/quest_files/parse.rs` | Reads them. The list `LATER` goes away |
| `content/quest_files/check.rs` | Their mistakes and warnings |
| `content/quest_files/places.rs` (new) | `QuestPlaces`: which steps stand at a place, and what is shut |
| `core/quest_steps/decide.rs` (new) | Pure: which step fits, and what is said when none does |
| `core/quest_steps/carry.rs` (new) | Whether a player can carry the rewards, and where each one goes |
| `core/quest_steps/run.rs` (new) | Does a step |
| `core/quest_steps/mod.rs` (new) | `on_use`, `on_walk`, `holds` |
| `core/quest_place_checks.rs` (new) | Compares the places with the map, at the start and for `--check-data` |
| `core/quest_items.rs` | Making the objects is split from placing them |
| `core/create_at_creature.rs` | Putting a thing into a body slot becomes a function of its own |
| `core/lua/scope.rs`, `core/doors.rs` | Ask the quest steps |
| `core/game_world/item_move.rs`, `core/refused.rs`, `core/trade.rs`, `core/tool_use.rs`, `core/game_world/player_rotate.rs`, `core/decay/apply.rs`, `core/rune/support_772.rs`, `core/spell/support_772.rs`, `core/house/ownership.rs`, `core/monster/{ai,push}.rs`, `core/walk/walk_tile.rs` | Ask whether a thing is held |
| `core/quest_files.rs` | Installs the table, and stops or resumes decay |

### The format

```lua
{ name = "Rake", use = { on = 6094, at = { 32422, 32770, 1 }, tool = 3452 }, needs = { ring = 1 },
  drops = { { id = 6093, at = { 32422, 32770, 1 } } }, says = "You have found a ring.", effect = 3, sets = { ring = 2 } },
{ name = "Chest", chest = { item = 2472, at = { 100, 100, 7 } }, once = "chest", gives = { { id = 3031, count = 50 } } },
{ name = "Door", door = { item = 1642, at = { 101, 100, 7 } }, needs = { ring = { min = 3 } }, otherwise = "It is sealed." },
{ name = "Barrier", walk = { at = { 102, 100, 7 } }, needs = { ring = 3 }, teleport = { 110, 100, 7 },
  otherwise = { says = "You cannot pass.", teleport = { 103, 100, 7 } } },
```

All four also take `level`, `premium`, `has`, `takes`, `takes_money`, `gives`, `gives_money`, `drops`, `sets`, `says`, `effect` and `otherwise`.

### Rules decided here, because the design leaves them open

- **Several steps at one place** are tried in the order of the files and steps. The first that fits runs. If none fits, the first `otherwise` among them is used.
- **A door or chest belongs to one file.** A second file with the same door or chest is left out, like a second file with the same number. Things that are used and tiles may stand in several files.
- One thing at one place is either a chest, a door or used alone. A tool may be used on any of them. A key used on a quest door, say, asks the `use` steps with that tool, and then goes the usual way.
- **A chest or door that is itself used on something else** does nothing. The player reads "You cannot use this object."
- **Held things:** a chest, a closed door and a thing that is used on, at their place, cannot be moved, turned, smashed, traded or deleted by a spell, and do not decay. For a monster they stand fast. A script cannot move them either, but it can delete or change them. A tool for which no step fits still does its usual work on a thing to use, such as cutting wheat. This also counts for the chests and doors of a file that was left out.
- **Chest:** `once` must be there, must be in `numbers` and cannot also be in `sets`. Without `says` the player reads "You have found ...", as today, with every thing named. When nothing fits: `otherwise`, or "The chest is empty." with the name of the thing, as today.
- **Door:** `teleport` does not go with it, because the player is put into the door as today. `otherwise.teleport` is possible. Without `otherwise` the text of the door type is said.
- **Walk:** without `otherwise` nothing happens to a player for whom no step fits. Each tile runs at most once for a player in one beat of the server. That ends every circle, also one over a teleport of the map or a script, and a second barrier still works.
- `teleport` and `otherwise.teleport` of any walk step may not lead onto a walk step, in whatever file. This is a mistake of the later file.
- `says` and `otherwise` are one text for the player alone, in the style of a chest message. The 255 characters and the `%` rules of talks do not count here: at most 255 characters, and `%` is a normal character.
- `effect` is shown at the place, not on the player.
- **Money** in `gives_money` counts as coins for weight and room.
- **Room is judged carefully:** taken things make weight free, but not places. Taken money makes neither free, and its change needs both. A reward does not join a stack that is there already, as it would on 8.60. So a full bag can be refused although it would just fit. The player is told and nothing is lost.
- **A place without ground:** a step that would drop something there or send the player there does not run. The player reads "Sorry, not possible.", nothing is taken, and the console names file, step and place. When `otherwise` leads to such a place, its text is still said. At a tile the player then goes back to where they came from, elsewhere they stay.
- `drops` is only for places. No talk needs it. Dropped things need not be portable. They count towards the 500 things of one step.
- **Repeating:** a warning, when a `use` or `walk` step gives or drops something, takes nothing, and none of its `sets` ends one of its own `needs`: "players can repeat this step and get its things every time".
- When a file is no readable table, or has no places that can be read, the message ends: "Its doors and chests follow the map."

## 3. Tasks

### Task 1: read and check the four kinds

**Files:** modify `content/quest_files/{mod,parse,check}.rs`; tests in `content/quest_files/tests.rs`. For the callers of `QuestSet::load`: `core/quest_files.rs`, `core/run_server.rs`, `core/check_data.rs`, `core/npc/reload.rs` and the tests that call `QuestFiles::read`.

**Interfaces, produced:**

```rust
pub type Place = (u16, u16, u8);
pub enum StepKind { Talk {..}, Script {..}, Place(PlaceStep) }
/// `file` and `name` are for messages while the server runs.
pub struct PlaceStep { pub file: String, pub name: String, pub at: Place, pub what: PlaceKind, pub asks: Asks, pub does: Does, pub otherwise: Option<Otherwise> }
pub enum PlaceKind { Use { on: ItemTypeId, tool: Option<ItemTypeId> }, Chest { item: ItemTypeId, once: u32 }, Door { item: ItemTypeId }, Walk }
pub struct Asks { pub needs: Vec<Need>, pub level: Option<u16>, pub premium: bool, pub has: Vec<QuestItem> }
pub struct Does { pub takes: Vec<QuestItem>, pub takes_money: u32, pub gives: Vec<QuestItem>, pub gives_money: u32,
	pub drops: Vec<Drop>, pub sets: Vec<(u32, i32)>, pub says: Option<String>, pub effect: Option<u8>, pub teleport: Option<Place> }
pub struct Drop { pub item: QuestItem, pub at: Place }
pub struct Otherwise { pub says: Option<String>, pub teleport: Option<Place> }

/// What the files are compared with.
pub struct Known<'a> { pub npcs: &'a NpcDatabase, pub items: &'a ItemDatabase, pub closed_quest_doors: HashSet<u16> }
impl QuestSet { pub fn load(paths: &DataPaths, known: &Known<'_>, running: Option<&Self>) -> Loaded; }
```

`closed_quest_doors` is `closed_quest` and `closed_level` of `DoorIdTables` together. `run_server` and `check_data` call `load_tables` before `boot_lua` and pass the door table in, so it is read once and warns once; a reload takes `world.door_ids`. A chest's `once` is not put into `needs` or `sets`; tasks 2 and 3 know what it means.

- [ ] **Step 1: write the failing tests.**
  - `the_four_kinds_of_places`: the four steps of "The format" give exactly these values.
  - `mistakes_of_places`, each with message and line: two kinds in one step; `use` without `on`; `chest` without `once`; `once` that is only in `uses` or also in `sets`; `at` with two numbers; an item, tool, drop or reward that does not exist; `on`, chest item or door item of a type that can be carried away is fine, a door item that is no closed quest or level door is not (`the item 1629 (closed door) is no closed quest door or level door`); `teleport` at a door; `once` at something that is no chest; `otherwise` as a number or empty table; `says` as a list or with 256 characters; a key as reward without its number; 501 things with the drops; a walk step onto itself and onto a walk step of an earlier file; one place that is chest and door, or door and `use` without a tool; `drops` in an answer; a door of an earlier file.
  - `a_wrong_kind_of_value_is_named` gets every new field.
  - `warnings_of_places`: the repeat warning for `use` and `walk` with `gives`, `gives_money` or `drops`. None when it takes something, when `sets` ends its own `needs`, and for a chest. `ring = 1` set to 2 ends the need, `ring = { max = 5 }` set to 2 does not. The gap warning of the log also comes for `sets` and `once` of these steps, and the warning about characters for `says` and `otherwise`.
  - `no_file_can_stop_the_server` also runs over a file with the four kinds.
- [ ] **Step 2:** `cargo test -p tfs-rust-content quest_files` fails with "is not supported yet".
- [ ] **Step 3: implement.** The checks for items, `takes` against `has`, coins and the 500 things exist for answers. They become functions over the items and money, used by both, and not a second copy.
- [ ] **Step 4:** the same command passes, and `cargo check --workspace --all-targets --locked` is clean.

### Task 2: the table of places

**Files:** create `content/quest_files/places.rs`; modify `mod.rs`, `parse.rs`; tests in `tests.rs`.

**Interfaces, produced:**

```rust
/// A door or chest of a file that was left out.
pub struct Shut { pub at: Place, pub item: ItemTypeId, pub door: bool }
// QuestSet gets `pub shut: Vec<Shut>`
#[derive(Default)] pub struct QuestPlaces { .. }
impl QuestPlaces {
	pub fn new(quests: &QuestSet) -> Self;
	pub fn is_empty(&self) -> bool;
	/// Steps for using `item` at the place, alone or with `tool`, in the order in which they are tried.
	pub fn used(&self, at: Place, item: ItemTypeId, tool: Option<ItemTypeId>) -> &[Arc<PlaceStep>];
	pub fn walked(&self, at: Place) -> &[Arc<PlaceStep>];
	pub fn shut(&self, at: Place, item: ItemTypeId) -> Option<&Shut>;
	/// Whether a quest file has the door whose closed form is `item`.
	pub fn owns_door(&self, at: Place, item: ItemTypeId) -> bool;
	/// A chest, a closed door or a thing to use, of a file that runs or was left out.
	pub fn holds(&self, at: Place, item: ItemTypeId) -> bool;
	pub fn held_places(&self) -> impl Iterator<Item = (Place, ItemTypeId)>;
}
```

`StepKind::Place` holds an `Arc<PlaceStep>`, so that the table can share it and a step can run while the world changes.

- [ ] **Step 1: write the failing tests.** `the_table_of_places`: the order over two files; the tool must fit exactly, so a step with a tool is not found without it and the other way round; another item at the place gives nothing; chests are found by `used` without a tool; `holds` is true for chests, closed doors and used things, also for those in `shut`, and false for tiles. `a_broken_file_keeps_its_doors_shut`: a file with a door, a chest, and a mistake elsewhere gives both in `shut`; so does a file whose number is taken; a door without a readable `at` is missing there; a cut-off file gives none and the message about the map; with a running version nothing is shut, because that version runs on. When the running version no longer fits and the new file cannot be read, the doors and chests of the running version are shut. A door that another good file has is not shut.
- [ ] **Step 2:** the test fails to compile.
- [ ] **Step 3: implement.** The parser collects each door and chest as soon as its `item` and `at` are read, and gives them back beside the mistakes.
- [ ] **Step 4:** `cargo test -p tfs-rust-content quest_files` passes, and the workspace check is clean.

### Task 3: using a thing

**Files:** create `core/quest_steps/{mod,decide,carry,run}.rs` and `core/quest_steps/tests.rs`; modify `core/quest_items.rs`, `core/create_at_creature.rs`, `core/quest_files.rs`, `core/lua/scope.rs`, `core/lib.rs`, `core/game_world/mod.rs`.

**Interfaces, consumed:** task 2. **Produced:**

```rust
// decide.rs: no world
pub(crate) enum Decision<'s> { Run(&'s Arc<PlaceStep>), Refuse(Option<&'s Otherwise>) }
/// `fits` says whether the player has what the step asks for and takes.
pub(crate) fn decide<'s>(steps: &'s [Arc<PlaceStep>], fits: impl FnMut(&PlaceStep) -> bool) -> Decision<'s>;

// carry.rs
pub(crate) enum NoWay { TooHeavy, NoRoom }
pub(crate) struct Reward { pub slots: u16 }          // a bit for each empty body slot that takes it
pub(crate) enum Target { Slot(u8), Bag(usize) }
/// Where each reward goes: into a body slot of its own, one hand at most, or into a bag. `bags`:
/// the free places of each bag worn on the body. `None` when they do not all fit.
pub(crate) fn places_for(rewards: &[Reward], bags: &[usize]) -> Option<Vec<Target>>;

// mod.rs
/// Whether a quest file has dealt with it.
pub(crate) fn on_use(world: &mut GameWorld, cid: CreatureId, item: ItemId, target: Option<ItemId>) -> bool;

// quest_items.rs, split out of player_give_quest_item
pub(crate) fn make_quest_objects(&mut self, item: &QuestItem) -> Option<Vec<ItemId>>;   // belong to nobody yet
// find_quest_items there becomes pub(crate): carry.rs must know which worn bag is taken

// create_at_creature.rs, split out of create_in_empty_body_slot: slot, weight, packet, equip rule
pub(crate) fn put_in_body_slot(&mut self, cid: CreatureId, slot: u8, iid: ItemId) -> Result<(), ReturnValue>;

// GameWorld gets `quest_places: QuestPlaces`, set by install_quest_files
```

- [ ] **Step 1: write the failing tests.**
  - `decide`: the first that fits; none fits and the first `otherwise` of the list; none at all.
  - `places_for`: everything in the bag; two bags; one thing into a hand without a bag; two things and one free hand is `None`; two rings and one ring slot; a ring and a helmet with one place in the bag and a free ring slot puts the ring on and the helmet into the bag, in either order.
  - In the world, 8.60, with a tree, a rake and the step of the ring: the rake on the tree at 1 drops the ring, sets 2, says the text and shows the effect at the place. At 0 and at 2 it goes the usual way: the script of the rake runs when there is one. The same tree elsewhere, and a tree in the bag of a player who stands at the place, go the usual way. `otherwise` is said when it is there.
  - A step that takes and gives: with a full bag, too little capacity, and no money, each time nothing is taken, no number changes, nothing lies on the floor, no object is left over (`world.items` has the same length). The texts are "You have found ..., but you have no room to take it." and "You have found .... Weighing ... oz it is too heavy.", as at the chests. The weight of what is taken is free again: 100 oz for 100 oz fits, also into a hand of a player without a bag. Unlimited capacity counts as such.
  - Paying 1 gold from a crystal coin with one free place is refused, because the change needs two. An empty bag that is worn and taken is no room for the reward. With a full bag that holds 10 gold, a reward of 50 gold is refused.
  - A drop or a teleport to a place without a tile, and to a tile without ground: nothing is taken, no number changes, the player reads "Sorry, not possible."
  - A ring as a reward goes onto the finger: the client gets the slot and the new weight.
  - A tool that lies at the place and is used on a creature goes the usual way.
  - Several rewards with one place too few: nothing is given.
  - `level`, `premium`, `has`, `takes_money` each refuse on their own.
- [ ] **Step 2:** `cargo test -p tfs-rust-core quest_steps` fails.
- [ ] **Step 3: implement.** `fire_on_use_action` asks `quest_steps::on_use` first of all. Without a target item it returns at once. The place is that of the target, and only when its `parent` is the tile. A tool is given when target and thing are not the same object. The list of steps is cloned (`Arc`s) before `decide`, because looking for things changes the world. Chest and door steps are passed over until task 4.
  Order in `run`: look at the places of drops and teleport; make all rewards, with `gives_money` as coins, and all drops, belonging to nobody; compare weight and room; when it fails, delete them and tell the player. Then take the things, place each reward at its target, take the money, lay down the drops, set the numbers, text, effect, teleport.
  Money is taken after the rewards are placed, so that its change cannot use up a place that was counted. The change is worked out before with `calculate_change` and stands in the list as rewards that only fit into a bag; `player_delete_money` then makes it. Reward coins are booked with `economy::record_gold`, as `player_create_money` does.
  Weight: rewards and change against the free capacity and the weight of the things taken, once for all, with the two flags for unlimited capacity and for picking up nothing.
  `places_for` first gives body slots to the rewards that have the fewest, and the rest goes into the bags. Which empty slot takes a reward is asked with `player_query_add` and `CylinderFlags::NO_LIMIT`, because weight is judged apart. Bags are those worn on the body, as `create_in_body_container` uses them, without one that is taken.
  A reward is put exactly where the list says, with `put_in_body_slot` or `container_add_thing`, not through `place_at_creature`, which has an order of its own. If that should fail after all, it falls to the floor with a line in the log, so nothing is lost.
- [ ] **Step 4:** the tests pass, and `cargo test -p tfs-rust-core quest_items` too.

### Task 4: chests and doors

**Files:** modify `core/quest_steps/{mod,run}.rs`, `core/doors.rs`, `core/quest_files.rs`, and the files that ask whether a thing is held; tests in `core/quest_steps/tests.rs`, `core/npc_reload_tests.rs`.

**Interfaces, produced:**

```rust
// doors.rs, both split out of use_quest_door, which uses them too
pub(crate) fn open_and_enter(world: &mut GameWorld, cid: CreatureId, door: ItemId, door_type: ItemTypeId, at: Position);
pub(crate) fn sealed_text(world: &GameWorld, door_type: ItemTypeId) -> String;
// quest_steps/mod.rs
pub(crate) fn holds(world: &GameWorld, item: ItemId) -> bool;
```

- [ ] **Step 1: write the failing tests.**
  - Chest: gives, sets `once` to 1, says "You have found 50 gold coins."; a second time "The chest is empty.", and at a box "The box is empty."; `needs` not met gives `otherwise`, or "The chest is empty."; two chest steps at one place with two numbers; a full bag, and it can be opened later. A chest that is also a bag does not open its window.
  - Door: opens at 3 and at 4 with `min = 3`, puts the player into it, and closes when they leave. Otherwise the text of its type. A quest door without any number on the map stays shut for a new character. The same door type elsewhere follows the map as before.
  - A level door, 1646 with level 50 on the map, in a quest file: a player of level 8 for whom the step fits goes in and is not thrown back.
  - A door, a shut door and a chest, each used on a creature and on another thing: the door stays shut, no window opens, the player reads "You cannot use this object." and stays where they are.
  - Held, each on its own, with the chest 2472: it cannot be moved ("You cannot move this object." as today), turned, smashed with a sword or crowbar, or offered in a trade. A desintegrate rune leaves it and takes a common thing beside it. A rope does not pull it up. A trade offered before the quests were installed ends without moving anything of either side. A dead body to use cannot be raised as a monster, by rune or spell. The same chest at another place can still do all of this. A chest that is shut is held too. When a house changes hands, a quest chest in it stays with what is inside, and a common one goes to the depot.
  - A monster that kicks things does not move or delete the chest, does not plan a way through it and does not enter its tile. At another place it kicks it as before.
  - Decay: a held thing that was decaying stops, and goes on with its remaining time after `/reload quests` without that file. One that did not decay keeps its state and time in both cases. After a sector refresh the new thing at the place does not decay.
  - Reload: a quest door whose file breaks keeps its running version. At the start with a broken file it is shut for everybody, and the chest says it is empty. After the repair and `/reload quests` both work. After the file is deleted they follow the map.
- [ ] **Step 2:** the tests fail.
- [ ] **Step 3: implement.** `on_use` looks at `shut` when no step stands there. Before that, and before it returns for want of a target item, it refuses a chest or closed door, running or shut, that is itself used on something else.
  `holds` is asked here, and each place refuses as it does for a thing that cannot be moved:
  - moves: at the top of `internal_move_item` when the source is a tile, and of `move_tile_item_or_restore`;
  - trade: when it is offered, and before the first of the four moves, because a move that fails in the middle would leave the other side's thing on the floor;
  - deleting: `destroy_item`, `rune_cleanup_field`, and the corpse of `rune_raise_dead` and of the raising spell;
  - houses: `house_clean_field` leaves it where it is, with its contents;
  - turning: `player_rotate_item`; decay: `can_decay`;
  - monsters: a held thing counts as immovable in `monster_move_possible_planning`, `tile_query_add_monster`, `item_is_kickable_box` and `monster_blocked_by_avoid`. It is asked only after the thing was found to block and the monster kicks, so nothing gets slower for the others.
  `doors::on_creature_step` skips a door that `owns_door`.
  `install_quest_files` first sets the new table, because `can_decay` reads it. Then it resumes the things it had stopped itself and that are no longer held, and stops held ones whose state is `DecayState::True`. `GameWorld::quest_paused: Vec<ItemId>` remembers them.
- [ ] **Step 4:** the tests pass, and all old door, chest, move, trade, monster and decay tests are unchanged and green, as well as `cargo test -p tfs-rust-parity`.

### Task 5: stepping on a tile

**Files:** modify `core/quest_steps/mod.rs`, `core/lua/scope.rs`, `core/game_world/{mod,lifecycle}.rs`; tests in `core/quest_steps/tests.rs`.

**Interfaces, produced:** `pub(crate) fn on_walk(world: &mut GameWorld, cid: CreatureId, from: Position, to: Position);` and `GameWorld::quest_walks: FxHashMap<CreatureId, (u64, Vec<Position>)>`, the tiles that ran for a player at that server time, removed with the creature like `questlog_toasted_round`.

- [ ] **Step 1: write the failing tests.** A player for whom the barrier fits is sent on, another one reads the text and is sent back. A monster and an NPC on the tile change nothing. The step off the tile does nothing. A tile whose own rule sends the player away first: the quest step does not run. A dead player: nothing. A login on the tile: nothing. A map teleport or script that sends the player back onto the tile: it ends, and the step has run once. Two barriers in one beat both run. An `otherwise` to a place without ground puts the player back. Walking onto it again later runs it again. A bare ground without any thing works.
- [ ] **Step 2:** the tests fail.
- [ ] **Step 3: implement.** Today's `fire_creature_step_events` becomes the inner function `fire_tile_rules`. The outer one calls it and then `on_walk`, which returns at once when the table is empty, when it is no player, or when the player does not stand at `to` alive.
- [ ] **Step 4:** the tests pass, and so do the parity scenarios (`cargo test -p tfs-rust-parity`).

### Task 6: check the map, the guide, and the whole

**Files:** create `core/quest_place_checks.rs` with its tests; modify `core/check_data.rs`, `core/run_server.rs`, `docs/QUEST_FILES.md`, `docs/OWN_CONTENT.md`; tests in `core/npc/quest_talk_tests.rs`.

- [ ] **Step 1: write the failing tests.** `places_that_the_map_does_not_have`: a thing, chest or door that is not at its place, a walk step, drop or teleport on a place without ground, each with file, line and step: `there is no item 6094 (tree) at 32422, 32770, 1 on this map`, `there is no ground at 1, 2, 7 on this map`. Good places give nothing. `shipped_quest_files_are_right` also looks at the numbers that `quests.lua` uses, so that a chest is not in both. The example of a chest in the guide loads without a mistake.
- [ ] **Step 2:** the tests fail.
- [ ] **Step 3: implement** `fn place_warnings(quests: &QuestSet, map: &Map, items: &SlotMap<ItemId, Item>, kinds: &ItemDatabase) -> Vec<Problem>`. `check_data` calls it on the map that it reads at the end, `run_server` after the quests are installed. A reload does not, because players and scripts may have changed the map by then. The guide gets a section "Things, chests, doors and tiles" with the four examples, every field, the rules of section 2, and the new messages. The sentence about what is not supported goes away.
- [ ] **Step 4:** the three CI commands are green, with `key.lua` moved away. `--check-data` finds nothing for 7.72, 8.0 and 8.60 without own quests.
- [ ] **Step 5:** a fresh reviewer reads the whole change against this plan. Then the [handover](2026-12-24-quest-next-handover.md) is brought up to date.

## 4. Target and compatibility

- Without quest files the table is empty. A use then costs one look at a flag, a step the same.
- The old chests, doors and scripts are not changed and not moved.
- The parity runner loads no quest files, so its scenarios do not change.
- An older character keeps its numbers. Nothing new is saved.
- Nothing changes in the editor. It learns the four kinds in part 5.

## Done when

- All tasks are green and the reviewer has approved.
- By hand, by the owner, in an 8.60 client on a test copy: a chest, a door, a used thing and a tile from one quest file; the chest with a full bag; `/reload quests` with a mistake in it.
