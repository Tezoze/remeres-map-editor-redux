# Quest files, part 2: the quest log

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: approved by the owner on 24 December 2026, with option A. Checked by a reviewer.
**Built** on the same day: `30ec0fd4` on `feature/quest-files` in the server. The owner's test by hand is still open.

**Goal:** a quest file fills the quest log of 8.0 and 8.60 with its field `log`.

**Architecture:** `parse.rs` reads `log` into a typed `QuestLog`, and `check.rs` checks it. `QuestCatalog` keeps two lists, one from `quests.xml` and one from the quest files. A reload replaces only the second. Packets and window code stay as they are.

**Tech stack:** Rust, in the server worktree `/home/jessec/tfs-rust-quest-files`, branch `feature/quest-files`, on top of `26f9c9fb`. All paths below are relative to it.

**Spec:** [quest files](../specs/2026-12-24-quest-files-design.md), section "Quest log". Before it: [part 1](2026-12-24-quest-files-part-1.md).

## Global constraints

- The first text of a mission is its start, the last one its end. From the last value on it is completed, also when the number goes higher.
- `starts` needs a value of 1 or more.
- Quests of the files come after those of the XML.
- Only 8.0 and 8.60 show the log. 7.72 sends the same packets as before.
- `quests.xml` keeps its behaviour exactly.
- A mistake in a quest file never stops the server or another quest.
- The live folder `/home/jessec/TFS-RUST` is not touched. `data/quests/own/key.lua` stays out of every commit.
- No commit without the owner's word. So the tasks have no commit step.
- The three CI commands: `cargo fmt --all -- --check`, `cargo clippy --workspace --all-targets --locked -- -D warnings`, `cargo test --workspace --locked`.

## Review focus

1. Texts at `[1]` and `[2147483647]`: the log opens at once, the server does not stand still. (Task 1)
2. A number far above the last text: still listed, still completed, with the last text. (Task 1)
3. A text or name longer than the client shows, or very many missions: named as a mistake with its line, never a quest line the client cannot take. (Task 2)
4. A reload that is refused, or a file that is deleted: the log never shows something else than the talks do. (Task 3)
5. A quest listed in `quests.xml` as well: both stay, and a click on either opens the right one. (Task 1)

## 1. Code audit

- `crates/tfs-rust-content/src/quests.rs` holds what is needed: `QuestDef`, `MissionDef` with `ignore_end`, which is the wanted "completed from the last value on".
- **`MissionDef::description` tries every value from `end` down to `start`.** With the texts `[1]` and `[2147483647]` that is two thousand million steps, in the game thread, for every click. In a quest file anybody can write that by mistake. The lookup must go through the texts only.
- Ids are stored in each quest, counted from 1. With a second list they must count on. The place in the list is enough, a stored id is not needed.
- `world.quests` is set once in `run_server.rs`. `npc_reload` swaps `quest_files` after `npc_swap_database` has agreed. That is where the log belongs too.
- **The 8.60 client has room for 50 characters for a name and 200 for a description** (`docs/860/CLIENT_860_RECV.md`, `0xF0` and `0xF1`), with the end mark 49 and 199. It cuts the rest off. The server adds " (completed)" to a mission name, 12 characters.
- One packet holds at most 16382 bytes on 8.60 (`frame_coalesce.rs`). A larger one is sent as it is, and the client cannot take it.
- "Your questlog has been updated." comes from `is_quest_storage`, at most once per round. It works for new entries without change.

Seen on the way, not part of this:

- The message does not come when a number jumps over the last text, for instance from 2 to 5 when the last text is 3. It comes again when a number is set to the value it already has. Both are as in the original source, and quest files share it.
- `quests.xml` itself is still read at the start only.

## 2. Architecture

**Option A, targeted (recommended).** `QuestCatalog` gets a second list. Quest files are turned into the same `QuestDef`, so the window, the "(completed)" and the message have one rule for both sources. Little new code, and the XML stays as it is.

**Option B, deep.** One new model for the log, and the message comes exactly when the text a player can see has changed. This would also repair the two points above. But it changes how the XML behaves today, needs a comparison of the whole log on every change of a number, and gives the Isles nothing they need.

| File | Change |
|---|---|
| `crates/tfs-rust-content/src/quests.rs` | Two lists, ids by place, lookup through the texts, `set_quest_files` |
| `crates/tfs-rust-content/src/quest_files/mod.rs` | `QuestLog`, `LogMission`, `QuestFile::log` |
| `crates/tfs-rust-content/src/quest_files/parse.rs` | Reads `log`, with the limits of lengths and missions; it leaves `LATER` |
| `crates/tfs-rust-content/src/quest_files/check.rs` | Two warnings |
| `crates/tfs-rust-core/src/quest_files.rs` | `GameWorld::install_quest_files`, the one place that sets quests and log |
| `crates/tfs-rust-core/src/run_server.rs`, `npc/reload.rs`, and the two test helpers that set `quest_files` by hand | Call it |
| `docs/QUEST_FILES.md`, `docs/OWN_CONTENT.md`, `docs/860/README.md` | The new field |

Decided here, because the design leaves it open:

- **Too long is a mistake, not a warning:** a quest name over 49, a mission name over 37 (49 without " (completed)"), a text over 199 characters, more than 60 missions. 60 full missions are 15124 bytes, so every quest line fits into one packet. The rule is the one `says` already has.
- **The same limits count for 8.0.** They were read from the 8.60 client only; nothing is known about 8.0.
- The list of quests has no limit of its own: it would take more than 300 begun quests with names of full length to fill a packet.
- `starts` names exactly one number, and `log` needs at least one mission.
- `starts` and `number` may name a number from `uses`. The log only looks.
- A mission with one text is completed as soon as it appears. That follows from the rule and stands in the guide.
- "A value without a text" is reported only between the first and the last text of the mission. Before it the mission has not begun, after it it is completed, and the next mission may use the same number.
- After a reload the ids can move. Somebody who has the window open sees another quest on the next click, until they open the log again. The client has no message to close it.

## 3. Tasks

### Task 1: the catalog takes quest files

**Files:** modify `crates/tfs-rust-content/src/quests.rs`, `quest_files/mod.rs`, `quest_files/parse.rs` and `crates/tfs-rust-core/src/npc/quest_talk_tests.rs` (`a_quest`), both only `log: None`; tests in `quests.rs`.

**Interfaces, produced:**

```rust
// quest_files/mod.rs; QuestFile gets `pub log: Option<QuestLog>`
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct QuestLog { pub line: u32, pub starts: (u32, i32), pub missions: Vec<LogMission> }
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LogMission { pub line: u32, pub name: String, pub number: u32, pub texts: BTreeMap<i32, String> }

// quests.rs
pub struct QuestCatalog { xml: QuestList, files: QuestList }   // QuestList: starts, missions, quests as today
impl QuestCatalog { pub fn set_quest_files(&mut self, quests: &QuestSet); }   // replaces `files`, keeps `xml`
```

- [x] **Step 1: write the failing tests** in `quests.rs`. A small helper builds a `QuestSet` with one log from `starts`, mission name, number and texts.
  - `a_quest_file_is_the_same_as_its_xml`: the XML list of a quest with `startvalue="1" endvalue="3" ignoreendvalue="true"` and three `missionstate` equals the file list of the same quest (`QuestList` derives `PartialEq`).
  - `the_log_of_a_quest_file`: number unset: not listed. 1: listed, not completed, text 1. 2 without a text: text 1. 3 and 900: completed, name ends with " (completed)", text 3.
  - `far_apart_texts_are_found_at_once`: texts 1 and `i32::MAX`, value `i32::MAX - 1` gives text 1.
  - `files_come_after_the_xml`: two XML quests and two files give the ids 1, 2, 3, 4; `quest_line(3)` is the first file, `quest_line(0)` and `quest_line(5)` are `None`. The same quest in both sources is listed twice, each id with its own missions. A second `set_quest_files` with an empty set leaves 1 and 2.
  - `the_message_comes_for_quest_files`: `is_quest_storage` is true for the start value and each value from first to last text, false for another number.
  - `xml_descriptions_as_before`: without `ignoreendvalue` a value without its own `missionstate` gives the error text; `startvalue` above `endvalue` does not panic.
- [x] **Step 2:** `cargo test -p tfs-rust-content quests::` fails, because `set_quest_files` does not exist.
- [x] **Step 3: implement.** `QuestDef::id` goes away; ids are the place in `xml` then `files`, from 1. `MissionDef::description` looks in `states` only: with `ignore_end` the last text at or below both the value and `end`, else the text at exactly the value, both not below `start`. A file's mission becomes `start` = first key, `end` = last key, `ignore_end` = true, `main_description` empty. A mission without texts is skipped, so nothing can panic.
- [x] **Step 4:** the same command passes, and so do the two old tests in `quests.rs`, unchanged. `cargo check --workspace --all-targets --locked` is clean.

### Task 2: read and check `log`

**Files:** modify `quest_files/parse.rs`, `quest_files/check.rs`; tests in `quest_files/tests.rs`.

**Interfaces, consumed:** `QuestLog`, `LogMission` of task 1. **Produced:** `QuestFile::log` is filled.

- [x] **Step 1: write the failing tests.**
  - `RING` gets, at its end, so that the line numbers of the old tests stay:

    ```lua
    log = {
    	starts = { questline = 1 },
    	missions = {
    		{ name = "The Governor's Daughter", number = "ring", texts = { [1] = "Find it.", [2] = "Return it.", [3] = "Returned." } },
    	},
    },
    ```

    `a_whole_quest` checks `starts == (12175, 1)`, the number 12184 and the three texts. `no_file_can_stop_the_server` then cuts and changes the log too; it also calls `set_quest_files` and asks for log and line of every quest.
  - `mistakes_of_the_log`, each with its message:

    | In the file | Message contains |
    |---|---|
    | `log = {}` | `"starts" is missing`, `"missions" is missing` |
    | `starts = {}` or two numbers | `"starts" needs exactly one number` |
    | `starts = { a = 0 }` | `"a" must be 1 to` |
    | `starts = { x = 1 }`, `number = "x"` | `"x" is neither in` |
    | `missions = {}` | `"missions" is empty` |
    | mission without `name`, `number`, `texts` | `"..." is missing` |
    | `texts = {}` | `"texts" is empty` |
    | `texts = { [0] = "a" }` | `a text needs a value from 1 to 2147483647, not 0` |
    | `texts = { a = "b" }` | `a text needs its value, such as [1]` |
    | `texts = { [1] = 5 }`, `[1] = ""` | `must be a text`, `is empty` |
    | an unknown field in `log` or in a mission | `there is no field` |
    | quest name of 50, mission name of 38, text of 200 characters | `the client shows at most 49` / `37` / `199` |
    | 61 missions | `at most 60 missions` |

    The same names and texts with 49, 37 and 199 characters, and 60 missions, are fine. A quest without `log` may have a longer name. Characters are counted, not bytes: 199 times "é" is fine.
    Each mistake also checks its line. A name or text that is too long has the line where it stands, too many missions the line of `missions`, a missing field the line of its table.
  - `mistakes_of_the_quest_as_a_whole` loses its line `log = {}`; `chest` still says "not supported yet".
  - `warnings_of_the_log`: a talk step and a script step that set `ring = 2` while only 1 and 3 have a text give one warning each, with their step: `the log has no text for "ring" = 2, in the mission "..."`. Values below the first and above the last text give none. A `…` in a quest name, mission name or text gives `the client cannot show "…"`; without `log` the quest name gives none.
- [x] **Step 2:** `cargo test -p tfs-rust-content quest_files` fails with `"log" is not supported yet`.
- [x] **Step 3: implement.** In `parse.rs`: `fn log(&mut self, node: &Node) -> Option<QuestLog>`, `fn log_mission(&mut self, node: &Node) -> Option<LogMission>`; `"log"` leaves `LATER`. `texts` written without keys count from 1, as in Lua. The limits are checked here (the length of the quest name in `quest`, when there is a `log`), because only here each text still has its own line: `LONGEST_LOG_NAME = 49`, `LONGEST_LOG_TEXT = 199`, `MOST_MISSIONS = 60`. In `check.rs` the warnings go into `warnings`: a missing text has the line of the step or answer that sets the value, a character the line of its mission, or of `log` for the quest name. The search for characters the client cannot show becomes one function for `says` and the log.
- [x] **Step 4:** the same command passes, and `cargo check --workspace --all-targets --locked` is clean.

### Task 3: start and reload

**Files:** modify `crates/tfs-rust-core/src/quest_files.rs`, `run_server.rs`, `npc/reload.rs`; tests in `npc_reload_tests.rs`, `quest_log.rs`.

**Interfaces, consumed:** `QuestCatalog::set_quest_files`. **Produced:**

```rust
impl GameWorld {
	/// Make these the quests that run, in the talks' set and in the log.
	pub(crate) fn install_quest_files(&mut self, files: QuestFiles);
}
```

- [x] **Step 1: write the failing tests.**
  - `reload_quests` in `npc_reload_tests.rs`: `quest(text)` also gets a number, and a log whose text is `text`. `world.quests` starts with one XML quest. After each of the cases there (good edit, broken quest, broken NPC, missing NPC type, deleted file) the text in the log is the one the NPC says. The XML quest is there every time, with id 1.
  - `quest_log.rs`, `quest_files_in_the_window`: a quest file installed in a world, on 7.72, 8.0 and 8.60. The start number set to 1 brings "Your questlog has been updated." and exact `0xF0` and `0xF1` bytes on 8.0 and 8.60, and no packet at all on 7.72.
- [x] **Step 2:** `cargo test -p tfs-rust-core reload_reads_the_quest_files_too quest_files_in_the_window` (one run for each name) fails.
- [x] **Step 3: implement.** `run_server.rs` sets `world.quests = content.quests` first and then installs the quest files when `boot_lua` returned `Some`, also when no quest is in it. Otherwise a later `/reload quests` would find nothing to reload. `npc_reload` installs them where it sets `quest_files` today, after `npc_swap_database` has agreed. `world()` in `quest_talk_tests.rs` and `reload_quests` in `npc_reload_tests.rs` install them too, and no longer set the field.
- [x] **Step 4:** both tests pass.

### Task 4: the guide, and the whole

**Files:** modify `docs/QUEST_FILES.md`, `docs/OWN_CONTENT.md`, `docs/860/README.md` (line 88); test in `crates/tfs-rust-core/src/npc/quest_talk_tests.rs`.

- [x] **Step 1: write the failing test.** `the_example_of_the_documentation` plays the printed example in this order: ask about the parrot (the log lists the quest with its first text), say "yes" without the key ("But you do not have it."), ask again and get the same question, get the key, "yes" (bag received, the log says completed), ask once more (no quest answer fits, and she says nothing).
- [x] **Step 2:** `cargo test -p tfs-rust-core the_example_of_the_documentation` fails.
- [x] **Step 3: write the guide.** In the example the first answer gets `needs = { key = { max = 1 } }` and `sets = { key = 1 }`, so that a player can come back later. The answer that takes the key gets `needs = { key = 1 }` and `sets = { key = 2 }`. The log starts with `key = 1` and has one mission, "Eleonore's key", with the texts `[1] = "Eleonore lost the key of her chest. Find it."` and `[2] = "You brought Eleonore her key."`. A section "The quest log" has: every field, first and last text, the limits 49, 37, 199 and 60, one text means completed at once, only 8.0 and 8.60 show it, both new warnings, and that `quests.xml` is not read again by a reload. The sentence "So far a quest file can hold the talks" names what is still missing. `OWN_CONTENT.md` points to `log` in its row "Quest log, outfits".
- [x] **Step 4:** the test passes.
- [x] **Step 5:** the three CI commands are green. `--check-data` for 7.72, 8.0 and 8.60 gives the same warnings as at `26f9c9fb`, apart from the owner's own `key.lua`.
- [x] **Step 6:** a fresh reviewer reads the whole change against this plan. Then the [handover](2026-12-24-quest-next-handover.md) in the editor repository is brought up to date.

## 4. Target and compatibility

- 7.4, 7.72 and 10.98 read `log` and check it, but show nothing, because `caps.quest_log` is off there.
- Without quest files the catalog is the XML as today, with the same ids.
- Packets, database, map format and the Lua functions stay as they are. The parity runner is not touched.
- Speed: opening the log looks at each quest once. A change of a quest number looks through a slightly longer list.
- Nothing changes in the editor. It learns to read `log` in part 5.

## Done when

- All tasks are green and the reviewer has approved.
- By hand, by the owner, together with the test of part 1 that is still open: in an 8.60 client the quest of the guide appears in the log, changes, and is completed. After `/reload quests` with a new text, the log shows the new text.
