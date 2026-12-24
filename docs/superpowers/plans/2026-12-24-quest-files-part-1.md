# Quest files, part 1: reading, checks and talks

Plan for the server, written on 24 December 2026 against `private/860` at `bb7895b0`. Checked by a reviewer and approved by the owner on 24 December 2026.
**Built** on the same day: `26f9c9fb` on `feature/quest-files` in the server. The owner's test by hand is still open. What was decided beyond this plan is in the [handover](2026-12-24-quest-next-handover.md).
Design: [quest files](../specs/2026-12-24-quest-files-design.md), approved.

**After this part** a quest file with talks works in the game. A broken one is left out with a warning in the console. The quest log comes with part 2, chests, doors, items and tiles with part 3.

## Before the first line of code

- The Isles thread has finished and its work is committed. Look again at the places named below, since they may have moved.
- A branch `feature/quest-files` in a worktree of its own, cut from that commit. The live folder `/home/jessec/TFS-RUST` stays as it is.
- No commit without the owner's word.
- Run the tests as the CI does: `cargo fmt --all -- --check`, `cargo clippy --workspace --all-targets --locked -- -D warnings`, `cargo test --workspace --locked`.

## 1. Code audit

- `LuaRuntime::load_npc_definitions` (`lua/src/npc_loader.rs`) returns a finished `NpcDatabase`. About 15 tests and the parity runner call it. It stays as it is; quest files are added to its result.
- The database is used from two places only: `boot_lua` (`core/src/run_server.rs`), which `--check-data` also calls, and `npc_reload` (`core/src/npc/reload.rs`).
- `Count`, `Create` and `Delete` in a talk use `Npc->Data`, left over from the last trade, for keys and fluids. Items inside a second bag are counted with 0 instead (a 7.72 mistake kept on purpose, `player/inventory/util.rs`). So quest answers need their own way to count, take and give.
- `on_use_quest` (`core/src/tool_use.rs`) can already make an item with key number, fluid, text and content, but the code sits inside the chest function.
- The highest topic in any NPC file is 1303. Quest questions start at 1,000,000.
- `lua/src/instruction_budget.rs` stops endless loops only by switching LuaJIT off, per thread and not per Lua state. A second Lua world for quest files would need that solved again. That is why the table is read without Lua.

## 2. Architecture

**Option A, targeted:** quest files run in Lua and add their rules through the `NpcDialogue` tables. Fewer new types, but no line numbers in warnings, the leftover trade value stays, and one mistake breaks the whole NPC loading.

**Option B, chosen with the design:** typed quest files in Rust, added to the finished database.

```text
files --table.rs--> plain values --parse.rs--> QuestFile --check.rs--> QuestSet --talk.rs--> NpcDatabase
```

| File | Job |
|---|---|
| `content/src/quest_files/table.rs` | Text to plain values with line numbers |
| `content/src/quest_files/parse.rs` | Values to `QuestFile`, every unknown field is a mistake |
| `content/src/quest_files/check.rs` | Mistakes against items, NPCs and other files; warnings |
| `content/src/quest_files/talk.rs` | Quest answers to `DialogueRule`s, put before those of the NPC |
| `content/src/quest_files/mod.rs` | The types, and `QuestSet::load` |
| `core/src/quest_items.rs` | Count, take and give a `QuestItem` for a player |
| `core/src/quest_talk_checks.rs` | The two warnings that need the word search |

The types the other parts build on:

```rust
pub struct QuestSet { files: Vec<Arc<QuestFile>> }       // in the order of their paths
pub struct QuestFile { pub path: PathBuf, pub name: String, pub numbers: Vec<QuestNumber>, pub steps: Vec<QuestStep> }
pub struct QuestStep { pub name: String, pub line: u32, pub kind: StepKind }
pub enum StepKind { Talk { npc: String, answers: Vec<Answer> }, Script { file: PathBuf, needs: Needs, sets: Vec<(u32, i32)> } }
pub struct QuestItem { pub id: ItemTypeId, pub count: u16, pub key: Option<u16>, pub fluid: Option<u16>, pub text: Option<String>, pub inside: Vec<QuestItem> }
pub struct Problem { pub file: PathBuf, pub line: u32, pub step: Option<String>, pub text: String }

pub struct Loaded { pub quests: QuestSet, pub npcs: NpcDatabase, pub left_out: Vec<Problem>, pub warnings: Vec<Problem> }
impl QuestSet {
	/// `running`: a file with a mistake keeps its version from there.
	pub fn load(paths: &DataPaths, npcs: NpcDatabase, items: &ItemDatabase, running: Option<&QuestSet>) -> Loaded;
}
```

## 3. Work, each step with its test first

### Step 1: read a table (`table.rs`)

`return { ... }` with nested tables, names, `["text"]` and `[1]` as keys, texts in all three Lua forms with their escapes, whole numbers also below 0, `true` and `false`, both kinds of comments, `,` and `;`.
Everything else is a mistake with its line: a function, a variable, a calculation, a number with a point, the same key twice, a text without an end, something after the table.
At most 32 tables inside each other, so a strange file cannot overflow the stack.

*Tests:* each of these; a file cut off at every single byte gives a mistake or a table and never a panic.

### Step 2: read a quest (`parse.rs`)

Fields of this part: `name`, `numbers`, `uses`, `steps`; in a step `name`, `npc`, `answers`, `script`, `needs`, `sets`; in an answer `words`, `needs`, `level`, `premium`, `has`, `after`, `takes`, `takes_money`, `gives`, `gives_money`, `says`, `effect`, `teleport`, `sets`, `asks`, `ends`.
`log`, `use`, `chest`, `door` and `walk` say "not supported yet" until their part is done, so a quest never runs by half.
All mistakes of a file are collected, not only the first.

*Tests:* the talks of "The Governor's Daughter"; one test per field with a wrong kind of value; an unknown field names itself and its line; a number name that is not in `numbers` or `uses`.

### Step 3: check (`check.rs`)

A file is **left out** when:
- it cannot be read or parsed, or has no name,
- an NPC does not exist in this version, has no talk of its own, or starts with `repeatPrevious`,
- an item does not exist, `key` is on something that is no key, `fluid` on something that holds none, `inside` on something that is no bag, a key is given without its number, or a count is 0,
- `after` names a question that no answer of this NPC in this file asks,
- it changes a number that is only in `uses`, sets one to less than 0, or has two names for the same number,
- a text in `says` has more than 255 characters or a `%` that the server does not know; the server would drop it without a word,
- a word is empty or cannot be written in Latin-1,
- a place, an amount of money, an effect or a count is outside of what the server can hold,
- `takes` has the same item with and without `key` or `fluid`, or coins next to `takes_money`: both would count the same thing,
- `takes` or `has` name a `text` or `inside`, which nobody compares,
- an answer has both `teleport` and `asks`,
- an earlier file has already claimed one of its numbers.

Quest words with accents are compared in Latin-1, as the text of the player is, and with their length in Latin-1. The words of the NPC files keep the search they have, so none starts to match that never did.

A file that is left out claims nothing.

There is a **warning**, and the quest runs, when:
- a question is asked and never answered,
- two files have an answer for the same NPC with the same word, and their needs can be true at the same time,
- a question can be left without a fitting answer and an own rule of the NPC would take it (Captain Bluebear).

The last two need the word search of the talks, which is in `core/src/npc/words.rs`. So these two stand in `core/src/quest_talk_checks.rs`, after loading. Conditions nobody can know before, such as custom ones and chances, count as "may be true".

*Tests:* one per line above, each with the exact text of the message; one broken file between two good ones leaves the good ones alone.

### Step 4: put the talks together (`talk.rs`)

```rust
/// Quest answers first, then the NPC's own rules, unchanged and in order.
pub fn with_quest_answers(own: &DialogueProgram, answers: &[QuestAnswer<'_>]) -> DialogueProgram;
pub const FIRST_QUESTION: i32 = 1_000_000;
```

Each answer becomes: situation "default", its words, topic of `after`, numbers, level, premium, items, money, `select`.
Its actions run in this order: take items, take money, give items, give money, say, effect, set numbers, topic of `asks`, idle for `ends`, teleport. Taking comes first, so its place is free for what is given.
A teleport always ends the talk, and idle stands before it, as in the captains' files. The other way round the NPC would say its farewell for somebody who runs away.
The order alone is not enough without `says`, and on 8.60 the farewell looks at the talk of the player only. So a quest teleport ends that player's talk before the move. Captains stay as they are.

New in `npcs/dialogue.rs`: `DialogueExpr::CountQuestItem(QuestItem)`, `DialogueAction::TakeQuestItem` and `GiveQuestItem`. The compiler names every `match` that has to learn them. The NPC importer (`npc_import/emit.rs`) never meets them and reports an error if it does.
The new functions of `NpcActionHost` have no default, so `shared_world.rs` cannot forget to pass them on.
`NpcDatabase` gets `with_dialogue(name, program)`, next to `move_destinations`. It makes new definitions and leaves the running ones alone.

*Tests:*
- **Normal talk does not change.** For every NPC of 7.4, 7.72, 8.0, 8.60 and 10.98: add an answer that never fits, then compare the chosen rule, moved by the number of added answers, for each own word of that NPC, in all five situations, with topic 0 and with every topic its rules name.
  This runs through the real `match_dialogue_rule_with_custom`, so it stands in `core`. Custom conditions are tried once all true and once all false.
- The first fitting answer wins; none while greeted, queued, busy or leaving.
- Two questions on one NPC, and the same question name in two files, do not mix.
- `repeatPrevious` in the own rules repeats the same rule as before.
- An own "no" for topic 1 or more still answers a quest question.
- A teleport brings no farewell, on 7.72 and on 8.60, with and without `says`.

### Step 5: items (`core/src/quest_items.rs`)

- Counting looks at the key number or the fluid that the file names, in every bag, however deep. Without `key` or `fluid`, any will do.
- Something that does not stack counts as 1. For a vial `Item.count` is its fluid, so it must not be added up.
- Taking uses the same rule, and looks whether everything is there before it removes anything. Two entries for the same item in `takes` are added together before asking.
- Making **one** object moves out of `on_use_quest` into a function that both use. Around it comes what the chest does not know: one object for each of five swords, stacks of at most 100, and bags in bags.
- `place_at_creature` puts it on the player, or on the floor when there is no room, as NPCs do today. If even that fails, the object is removed again and the log says so.

*Tests:* right and wrong key; key in a bag in a bag; a fluid right after a trade set the leftover value; one vial counts as one; five swords; 250 coins; a bag in a bag; too few items take nothing; a letter with text; a filled bag; a full player; all existing tests of quest chests unchanged.

### Step 6: start, reload and check

- `quests` joins `READ_FOLDERS` in `data_paths.rs`, with subfolders, and the message there that lists what `removed.txt` can take away. Only files that end in `.lua` are read.
- `boot_lua` calls `QuestSet::load` after `load_npc_definitions` and keeps the set in `LuaBoot`; the world keeps it next to `npcs_db`. Each problem is one `tracing::warn!`, such as:
  `quests/shattered_isles.lua:14: step "Bring the ring back": there is no item 60930. This quest is left out.`
- The world keeps the `DataPaths` next to the quest set. Today only the Lua side has them, and a reload needs them.
- `npc_reload` loads both. The quest set is swapped only after `npc_swap_database` has said yes, because that can still refuse. An NPC mistake still changes nothing. A quest file with a mistake keeps its running version, if that still fits the new NPCs.
- The swap sets every topic from 1,000,000 up back to 0, in the NPC and in each player's own talk.
- `/reload quests` in `data/scripts/talkactions/god/reload.lua` does the same as `/reload npcs`.
- `--check-data` prints the number of quests. The warnings count as they do for other files; look in `rust-src/` how, before writing this.

*Tests:* **nothing stops the start:** a file cut off at every byte, one that cannot be opened and one that is no UTF-8 go through the whole `QuestSet::load`, which never panics and keeps the other quests. Start with a good and a broken file; the four ways of a reload (good, quest broken, NPC broken, quest file deleted); a "yes" after a reload answers nothing; a file in `versions/860/quests/` counts for 8.60 only, one in `versions/800/quests/` for both; `removed.txt`; the switched-off name with `#`.

### Step 7: tests on the server's own files, and pages

- Every shipped quest file loads without a problem in every version that reads it. There is none yet, so the test also loads one made for it.
- None outside `quests/own/` uses 50000 to 59999.
- No NPC file sets a number that belongs to a quest file with answers for that NPC.
- A talk from start to end in the real world with Eleonore: a test file with numbers of its own asks a question, takes a key, gives a filled bag and sets a number. Her normal talk is compared before and after.
- `docs/QUEST_FILES.md` in the server: every field of this part, one example, what the warnings mean. `docs/OWN_CONTENT.md` and `docs/860/DATA_OVERLAYS.md` get a line each.

## 4. Target and compatibility

- Without quest files the NPC database is the same as before: no rule is added and no NPC is copied.
- 7.72 sends the same packets. The parity runner does not load quest files.
- Database, map format, NPC files and the Lua functions of the server stay as they are.
- The checks run at start and reload only. In a talk there are a few more rules to look at, for NPCs with quests.

## Done when

- All steps are green with the three CI commands, and `--check-data` gives the same warnings as before for 7.72, 8.0 and 8.60.
- A fresh reviewer has read the whole change against this plan.
- By hand, by the owner: on a test copy of the server, a small quest file with Eleonore, a mistake in it, and `/reload quests`.
