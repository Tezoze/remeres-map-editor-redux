# Quest editor: worn items nobody can wear

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: 25 December 2026, approved by the owner with option A, built natively on `feature/quest-worn-checks`.

**Goal:** the quest window names the four mistakes in `wears` that only the server finds today, before the file is saved.

**Architecture:** the background reader also reads the item files of the server (`items.ron` and its `item_changes.ron`) for the chosen version, with the reader the editor has already. A pure function compares `wears` with them. It is asked where the other mistakes of a quest are found, so the list of findings, the edit window and the refusal to save need nothing of their own.

**Tech stack:** C++23, Catch2 v3. No new dependency.

**Spec:** "Worn items" in `docs/QUEST_FILES.md` and `fn worn` in `crates/tfs-rust-content/src/quest_files/check.rs`, with `worn_slots` and `fills_both_hands` in `crates/tfs-rust-content/src/items.rs`, all in `/home/jessec/TFS-RUST-private` at `2adc8f59` (read only).

## Global constraints

- The words are those of the server: `there is no item 65000`, `nobody can wear the item 3031 (gold coin)`, `nobody can wear the item 3412 (wooden shield) and the item 3350 (bow) at once`.
- A quest with such a mistake is left out, as on the server, and cannot be saved.
- Without a readable item list nothing is claimed about an item.
- `source/quest/` stays free of wxWidgets and of `g_item_definitions`.
- Item files are only read. No server content in this repository: tests use made-up items.
- `/home/jessec/TFS-RUST-private` and `/home/jessec/TFS-RUST` are not changed. The window is tried only on a copy of `data/` with a `config.lua` that holds only the version.
- Branch `feature/quest-worn-checks`, cut from `feature/quest-editor-script-logs`. Nothing is committed or pushed without the owner's word.
- Portable C++, `git clang-format` on changed lines only.

## Review focus

1. The user picks another version in the quest window than the one the map was opened with: the items of the picked version count. (Task 3)
2. The item files are missing or have a mistake: the quests are read as before, and one finding says that worn items were not checked. (Task 3)
3. An item the client has no picture for, but the server knows: it is no "there is no item". (Task 1, by reading the server's files)
4. The item files are changed while the window is open: "Read again" takes the new ones. (Task 3)
5. Typing in the edit window: the check runs again after a pause in typing and must stay under 0.1 s, so the item files are not read again for it. (Task 4)

## 1. Code audit and causes

- **The reader of quests has no item data.** That was a ruling of [the plan before](2026-12-25-quest-editor-new-fields-and-script-logs.md): "The slot is the server's business." `quest_file_set.h` says the same. The owner now wants the warnings.
- **The loaded item list of the editor is the wrong source.** `g_item_definitions` belongs to the version the map was opened with, while the window can read another one. It leaves out items without a picture (`resolveDatRon`), and it must not be read in the background. The slots are not in it either: `ToDefinitionRow` does not take `slot_type` and `weapon_type` from `items.ron`.
- **A right source is there.** `rme::ron::ParseCatalog` and `ApplyChanges` read those files without a client and without wxWidgets, and keep every field. `tfs_rust::ItemOverlays` lists the changes for a version. Tried on the files of 8.60: 12445 items, as many as the server counts, in 0.02 to 0.03 s.
- **Only the data folder and its `versions/` count.** `ItemDatabase::load_paths` on the server reads no `item_changes.ron` beside a map, so neither do we: `ItemOverlays({.root = root, .layer = root}, version)`. `QuestSource::root` is enough for that, and the window needs no change.
- Checked against the server with 58 small quests: these four mistakes are the only difference between both programs for `wears` and `gives_experience`.

Seen on the way, not part of option A: the server checks the other items of a quest too (see option B).

## 2. Architecture

**Option A, targeted (recommended).** Only `wears` is checked: the item exists, somebody can wear it, no two need the same slot, and nothing goes beside a weapon for both hands.

**Option B, deep.** All of the server's item rules, `fn item` and what calls it: also in `has`, `takes`, `gives`, `drops`, bags in bags, and the things that are used. Those are: the item exists, a key and its number, fluids, charges, what nobody can carry, what does not fit into a bag, and at most 500 things in one answer. Then the window finds nearly everything about items that `--check-data` finds. It is about three times the work, needs about ten more fields from `items.ron`, and every rule must follow the server for good. Tasks 1, 3 and 4 are the same, so B can also come later.

### Files

| File | Change |
|---|---|
| `source/quest/worn_items.{h,cpp}` (new) | What an item is to a player's body, reading that from the item files, and the comparison |
| `source/quest/quest_file_set.{h,cpp}` | Takes the items, reports the mistakes in `checkGoods` |
| `source/quest/quest_loader.{h,cpp}` | Reads the item files, keeps them through `rebuild` |
| `source/quest/quest_graph.h` | `QuestBook::items` |
| `source/quest/quest_checks.cpp` | The finding when they cannot be read |
| `source/quest/quest_draft_checks.{h,cpp}` | `DraftSource::items`, copied from the book |
| `CMakeLists.txt` | `worn_items.cpp` and `ron_item_catalog.cpp` in `RME_QUEST_SOURCES`, one new test |
| `source/CMakeLists.txt` | `worn_items.h` and `worn_items.cpp` for the program itself |

### Rulings

1. **A mistake, not a note.** The server leaves the whole quest out, so the window refuses to save it, as with every other such mistake. The file itself stays as it is and can be opened and repaired.
2. **The items come from the files, not from the client.** See the audit.
3. **An unknown slot or weapon word counts as none.** For a slot in quotes the server does the same, with a warning. A weapon or a slot without quotes that it does not know makes the server refuse its whole item file; that is not for the quest window to report, and it must not switch the check off here.
4. **No item list, no claim.** The finding appears only when a quest file uses `wears`; otherwise nothing is missing.
5. **The order of the messages is the server's**: kept and taken, worn twice, no such item, nobody can wear it, not both at once. After "worn twice", "there is no item" and "nobody can wear", no more is said about that item.
6. **Known limits.** An unknown item that is also in `takes` gets one message more from the server, because it checks `takes` too (option B). An item that only exists as the other half of a bed is "no such item" here and "nobody can wear it" there. In both cases both programs leave the quest out.

## 3. Unit tests

All decisions are in functions without a window and are tested with Catch2; each task names its tests. Tasks 1 to 4 begin with a failing test. The window itself does not change; Task 5 tries it on Xvfb.

## 4. Target and compatibility

No change to maps, OTBM, quest files or `items.ron`. No new control in the window. Windows: only standard C++ and paths through `<filesystem>`. Memory: one entry for each item, about 1 MB while the quest window is open, and once more while a quest is edited.

## Tasks (option A)

### Task 1: What a player can wear

**Files:** create `source/quest/worn_items.h`, `source/quest/worn_items.cpp`, `tests/test_worn_items.cpp`; modify `CMakeLists.txt` and `source/CMakeLists.txt`.

**Interfaces, produces** (namespace `rme::quest`):

```cpp
struct WornKind {
	std::string name;
	/// SLOTP_* bits of the slots in which it is worn and not only held. 0: nobody can wear it.
	uint32_t slots = 0;
	/// Worn in the hands, with no hand free beside it.
	bool both_hands = false;
};
/// What the item files of the server say.
struct ServerItems {
	std::map<uint32_t, WornKind> items;
	/// Why they could not be read, or empty.
	std::string error;
	/// False for a list that was never read, or not to its end.
	[[nodiscard]] bool isKnown() const { return !items.empty(); }
};
/// `files` is items.ron and then its changes, in the order in which they are applied.
[[nodiscard]] ServerItems ReadItemList(std::span<const std::filesystem::path> files, const ReadFile& read);
/// What is wrong with the items at `at` and those before it, in the words of the server. Empty when the list is not known.
[[nodiscard]] std::optional<std::string> WornMistake(std::span<const uint32_t> wears, size_t at, const ServerItems& items);
```

The bits come from `item_definitions/core/item_definition_types.h`, which includes no wxWidgets.

- [x] **Step 1: Write the tests** in `test_worn_items.cpp`, with rows made by `ParseCatalog`:
  - `slots_as_on_the_server`: Head, Necklace, Backpack, Body, Legs, Feet, Ring and `"ammo"` each give their one bit; `weapon_type: Sword` and `Shield` give `SLOTP_HAND`; `weapon_type: Ammunition` alone gives `SLOTP_AMMO`; `slot_type: "two-handed", weapon_type: Distance` gives `SLOTP_HAND` and `both_hands`; `"two-handed"` without a weapon, `"hand"`, `"nonsense"` and no field at all give 0; `" Two-Handed "` is read as `"two-handed"`.
  - `changes_of_a_version_count`: a base with item 200 and a change that adds 300 and makes 200 a ring; both are found, 200 with `SLOTP_RING`.
  - `item_files_with_a_mistake`: a file that cannot be read, and one with a missing bracket, give `isKnown() == false` and an `error` with the file name.
  - `mistakes_in_the_words_of_the_server`: with 10 "coin", 200 "necklace", 201 "boots", 202 "sword", 203 "shield", 204 "bow" (both hands), 205 "more boots", the last item of each list gives: `{9}` "there is no item 9"; `{10}` "nobody can wear the item 10 (coin)"; `{201, 205}` "nobody can wear the item 205 (more boots) and the item 201 (boots) at once"; `{204, 203}` "nobody can wear the item 203 (shield) and the item 204 (bow) at once"; `{203, 204}` the same with both turned round; `{202, 203, 206}` with 206 "axe": "nobody can wear the item 206 (axe) and the item 202 (sword) at once"; `{202, 202, 203}` "nobody can wear the item 203 (shield) and the item 202 (sword) at once". Nothing for `{202, 203, 200, 201}`, `{204, 200}`, and for any list when the items are not known.
- [x] **Step 2: Run them, see them fail** to build.
- [x] **Step 3: Write the code.** The rule for two items: they share a slot. It is allowed only when both are worn in the hands, fewer than two are there before, and none of them has `both_hands`. The first one before it that shares a slot is named. Items before it that do not exist are skipped; one that stands there twice counts twice, as on the server.
- [x] **Step 4: Run them, see them pass:** `ctest --test-dir build-arch -R test_worn_items --output-on-failure`

### Task 2: A quest with such a mistake is left out

**Files:** modify `source/quest/quest_file_set.{h,cpp}`, `source/quest/quest_graph.h`, `tests/support/quest_samples.h`; test `tests/test_quest_file_set.cpp`. The other callers of `ReadQuestFiles` pass an empty list for now: `quest_loader.cpp`, `quest_draft_checks.cpp`, `test_quest_checks.cpp`, `test_quest_draft_checks.cpp`, `test_quest_real.cpp`.

**Interfaces:** consumes `ServerItems` and `WornMistake`. Produces `ReadQuestFiles(const ServerFiles&, const ReadFile&, const NpcSet&, const ServerItems& items, std::stop_token)`. All callers are changed; there is no default, so none is forgotten. `samples::Server` gets `Server& items(ServerItems)`, and `questFiles()` passes it on. `QuestBook` gets `ServerItems items` here already, and `Sample::book()` fills it as it fills `script_logs`.

- [x] **Step 1: Write the tests.** `worn_items_are_compared_with_the_item_list`: the four mistakes, each in an answer and in a place, leave the quest out, and the message ends with "This quest is left out."; for the same item in `wears` twice only "is worn twice" is said; `{ id = 9 }` in `wears` and `takes` with 9 unknown gives both messages, "kept and taken" first. `unknown_item_list_claims_nothing`: the same quests run when the list is not known.
- [x] **Step 2: Run, see them fail.**
- [x] **Step 3: In `checkGoods`,** `MistakeFinder` gets the list. For each worn item: kept and taken, then worn twice, else `WornMistake`. Today "worn twice" hides "kept and taken" for the second one, and the server says both; follow the server.
- [x] **Step 4: Run all quest tests, see them pass:** `ctest --test-dir build-arch -R quest --output-on-failure`

### Task 3: The window reads the item files

**Files:** modify `source/quest/quest_loader.{h,cpp}`, `quest_checks.cpp`; tests `test_quest_loader.cpp`, `test_quest_checks.cpp`.

**Interfaces:** the loader fills `QuestBook::items`, as it does `script_logs`, and `FilesRead` carries it through `rebuild`.

- [x] **Step 1: Write the tests.** In `test_quest_loader.cpp`, with item files in the folder: `items_of_the_chosen_version` (item 300 only in `versions/860/item_changes.ron`; a quest that wants it worn is there for 860 and left out for 772); `items_are_read_again` (`readAgain` after a change adds the item: the quest is there); after `rebuild` the book still knows them (part of the same test); `unread_item_files_leave_the_quest_and_say_so`. In `test_quest_checks.cpp`: `unread_item_list_is_one_finding`: with an error and a quest that uses `wears`, one finding of `Kind::QuestFile`, with the place "Item list" and the text "worn items were not checked: ..."; none when no quest uses `wears`, and none when the list is known.
- [x] **Step 2: Run, see them fail.**
- [x] **Step 3: Write the code.** `work` reads `items/items.ron` below `source_.root` and then the files of `ItemOverlays({.root = source_.root, .layer = source_.root}, source_.version)`, before `ReadQuestFiles`.
- [x] **Step 4: Run, see them pass.**

### Task 4: The edit window says it while typing

**Files:** modify `source/quest/quest_draft_checks.{h,cpp}`; tests `test_quest_draft_checks.cpp`, `test_quest_real.cpp`.

**Interfaces:** `DraftSource` gets `ServerItems items`, which `MakeDraftSource` copies from the book. `readWith` passes it to `ReadQuestFiles`.

- [x] **Step 1: Write the tests.** `worn_items_stop_saving`: a draft with two pairs of boots gives one message that `stops`, at the right answer; `MarkDraftSaved` and a second check use the same list. `sourceOf` there puts the items into the book it builds. In `test_quest_real.cpp`, `RealServer` copies `items/items.ron` too and sets `book.items`; the test demands `isKnown()` first, so it cannot pass without a list: no shipped quest file is left out, and `quest_files_can_be_written` still demands less than 0.1 s for a check.
- [x] **Step 2: Run, see them fail. Step 3: Write the code. Step 4: Run all tests, see them pass**, also with the real files of `/home/jessec/TFS-RUST-private/data` and of the live server (read only).

### Task 5: Both programs once more, and the documentation

- [x] **Step 1:** Give the 58 small quests of 25 December to the editor and to `tfs-rust --check-data` again, on a copy, with more pairs of worn items: every slot with itself, shield and shield, sword and shield, a two-handed weapon and arrows, a backpack. Expected: the same quests are left out, with the same words but for the limits of ruling 6. Both also run over every item of 8.60 alone in `wears`; the numbers of items that can be worn must be equal.
- [x] **Step 2:** On Xvfb with a copy: add gold coins to "Wears", see the mistake, try to save, take a necklace instead, save. Pick 7.72 for a map of 8.60 and back.
- [x] **Step 3:** In `docs/editor/quest-files.md` rewrite the sentences about slots and items, and the example, which calls `ReadQuestFiles`; also the header of `quest_file_set.h`, and the handover. Search for orphans, `git clang-format`, then a fresh read-only reviewer on the whole diff.

## What the owner can try

On a copy of `data/`: open Blood Brothers, step "Wear a garlic necklace", add leather boots and boots of haste under "Wears". The mistake must appear below, and saving must be refused.
