# TFS-RUST maps Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The editor opens, edits and saves the two TFS-RUST maps (7.72 and 7.55, client ids, `items.ron`, refresh tiles) without losing anything.

**Architecture:** Option A of the spec. One mark on the map version (`MapDialect::TfsRust`), set from the client profile, gates every special rule. New rules live in new wx-free files with small hooks in existing code. An independent compare program is the judge of every save.

**Tech Stack:** C++23, wxWidgets 3.3+, OpenGL, pugixml (vendored), toml++, Catch2 3 + CTest, Python 3 standard library for generators.

**Spec:** [2026-12-23-tfs-rust-maps-design.md](../specs/2026-12-23-tfs-rust-maps-design.md)

## Global Constraints

- Read `AGENTS.md` first. Its hard rules apply to every task: no `TODO`/stubs, no commented-out code, delete orphaned symbols, undo through `Action`/`Change`, `Theme` for colours and fonts, `git clang-format` on modified lines only, never touch `ext/` and `source/ext/`.
- Work on branch `feature/tfs-rust-maps`, cut from `master`. One local commit per finished task (approved by the user, 2026-12-23), with the message format of `AGENTS.md`. Never push.
- Everything special is gated by `MapDialect::TfsRust`, never by a client name or version number. Maps with `MapDialect::Standard` load and save as before.
- A saved TFS-RUST map: OTBM header version 2 (`MAP_OTBM_3`), items major 2 minor 7, uncompressed. Map attributes 1, 11, 13. Tile attributes 3, 9. Tile children only item nodes (6). Item attributes 4, 5, 6, 7, 8, 10, 14, 15, 23 to 28, then a raw tail.
- Never write into `/home/jessec/TFS-RUST` or next to the real maps. Tests and tools work on copies in a temporary folder and check afterwards that the originals are unchanged.
- No client files, maps or parts of them in the repository. No counts from the real maps in tests: the maps still change.
- Every new `.h`/`.cpp` goes into `source/CMakeLists.txt` and every new test into `CMakeLists.txt`, also where a task does not repeat it. Small tests: `rme_add_catch2_test(name tests/name.cpp needed sources...)`. Tests marked "full editor": `rme_add_full_editor_test`, link `Catch2::Catch2WithMain`, `add_test`, and copy the two stubs from `tests/test_bulk_spawn_operations.cpp:20-26`.
- A task is finished only when a fresh read-only reviewer has checked its `git diff` against this plan and the checklist in `AGENTS.md` section 3.8 and answered APPROVED. Then report what was tested, measured and not verified.
- Code compiles with MSVC and GCC. Linux-only code sits behind `#ifdef`.
- A task that adds a reusable pattern adds a page under `docs/` in the four-part format of `AGENTS.md` (under 50 lines), and updates an existing page it makes wrong.
- “Run `test_x`” means `tools/arch/build.sh test_x && ctest --test-dir build-arch -R '^test_x$' --output-on-failure`, with the script and folder of Task 1. A step that says “see them fail” runs the tests of that task.

Real files for the opt-in tests, read only:

```
RME_TFS_DATA=/home/jessec/TFS-RUST/data
RME_TFS_CLIENT_772=/home/jessec/Desktop/772decomj
RME_TFS_CLIENT_755=/home/jessec/Desktop/tibiantis/Tibia755
```

## Review Focus

1. A server map copied out of the server folder: the editor asks which client it needs and warns when the choice does not fit, instead of misreading it. (Task 8, `asks_for_map_outside_server_folder`; Task 9, `warns_about_client_ids_in_standard_mode`)
2. A map in the operator's own folder with an item 50000 that uses `disguise`: opens with `own/item_changes.ron`, is drawn, saves id 50000. (Task 7, `own_folder_overlay_is_last`; Task 13, fixture F7)
3. The converter or another program rewrites the map while it is open: saving asks first. (Task 3, `changed_file_is_reported`)
4. `items.ron` has a typing error when the user reloads data files: the message names file and line, and the loaded catalog stays. (Task 4, `syntax_error_names_line`; Task 6, `failed_reload_keeps_catalog`)
5. Tiles pasted or imported from a map with another item list: refused, not taken over as other items. (Task 14, `paste_from_other_catalog_is_refused`; Task 9, `import_needs_the_same_catalog`)

## File map

| New file | Responsibility |
|---|---|
| `tools/arch/build.sh`, `tools/arch/conanfile.txt` | Build on this machine |
| `tools/map_diff/*` | Independent reader and comparison of maps, spawns, houses |
| `source/editor/persistence/save_guard.{h,cpp}` | When a save must be refused or confirmed |
| `source/item_definitions/formats/ron/ron_item_catalog.{h,cpp}` | Read `items.ron`, merge overlays |
| `source/item_definitions/formats/ron/ron_item_rows.{h,cpp}` | Catalog row to editor row |
| `source/io/tfs_rust_data.{h,cpp}` | Server folder, overlays, companion file names, client-id check |
| `source/game/spawn_entry.h`, `source/io/spawn_home_xml.{h,cpp}` | Creatures of a spawn and their file |
| `source/io/house_size.h`, `source/io/server_house_xml.{h,cpp}` | House size rule, house file |
| `source/game/map_text.{h,cpp}`, `source/game/liquids.{h,cpp}` | Server text encoding and liquid numbers |
| `source/rendering/drawers/overlays/zone_overlay_rules.h` | Flags to overlay bits and borders |
| `source/rendering/drawers/overlays/spawn_home_drawer.{h,cpp}` | Draw spawns with several creatures |
| `source/ui/properties/spawn_home_window.{h,cpp}` | Edit a spawn |
| `tools/tfs_rust/generate_brush_data.py`, `generate_creatures.py` | Client-id brush folders `data/tfs-772`, `data/tfs-755`, creature list |

---

# Milestone 1: open and save without loss (saving still switched off)

### Task 1: Build here and see a map

**Files:**
- Create: `tools/arch/conanfile.txt`, `tools/arch/build.sh`, `docs/build/arch-linux.md`
- Modify: `CMakeLists.txt`, `source/rendering/core/shared_geometry.cpp:1-21`, `docs/build/run-tests.md`

**Interfaces:**
- Produces: `tools/arch/build.sh [target ...]`, build folder `build-arch/` (already ignored by `/build*`), object library `rme_core`.

- [x] **Step 1: Write `tools/arch/conanfile.txt`.** Requires `glad/0.1.36`, `lua/5.4.6`, `sol2/3.5.0`, `cpr/1.11.2`, `nlohmann_json/3.11.3`, `catch2/3.8.1`; options `glad/*:gl_profile=core`, `glad/*:gl_version=4.6`; generators `CMakeDeps`, `CMakeToolchain`. All but Catch2 are in `~/.conan2` already. System Lua 5.5 cannot be used: sol2 3.5.0 refuses it.
- [x] **Step 2: Write `tools/arch/build.sh`** (`set -euo pipefail`). Once: Python venv in `build-arch/venv` with `conan>=2.5,<3`, then `conan install tools/arch --output-folder=build-arch/deps --build=missing -s build_type=Release -s compiler.cppstd=gnu20` (the prebuilt packages in the local cache). Always: configure with Ninja, that toolchain file, `CMAKE_BUILD_TYPE=Release` and ccache launchers, and prefix path `/usr/share/WebP/cmake`. Then `cmake --build build-arch --parallel "${JOBS:-$(nproc)}"` with the given targets, or all.
- [x] **Step 3: Compile the editor sources once.** In `CMakeLists.txt` add `add_library(rme_core OBJECT ...)` with `rme_H` and `rme_SRC` without `source/app/application.cpp`, carrying today's definitions, precompiled header, include folders and libraries as `PUBLIC`. `rme` becomes `application.cpp` plus `rme_core`; `rme_add_full_editor_test` becomes the test file plus `rme_core`. Add `find_package(nlohmann_json CONFIG REQUIRED)` and link it. New option `RME_LINK_DATA`, off by default and set by `build.sh`: configuring makes `data` beside the program a symbolic link to the repository's `data/`, instead of a copy after each build. Otherwise tilesets saved in the editor land in the copy, and the next build overwrites them.
- [x] **Step 4: Port the Wayland fix of commit `1ddd292c`.** `GetCurrentGLContext()` on Linux returns `eglGetCurrentContext()` when it is not `EGL_NO_CONTEXT`, else `glXGetCurrentContext()`. Link EGL on Linux. Leave out that commit's change to `MapDrawer::SetupGL`: a failed set-up crashes in `SpriteBatch::flush` before it could be tried again.
- [x] **Step 5: Build and test.** Run: `tools/arch/build.sh && ctest --test-dir build-arch --output-on-failure`. Expected: `100% tests passed` (53 tests today).
- [x] **Step 6: Look at it.** Start `build-arch/rme`, add the shipped 7.6 client with `RME_TFS_CLIENT_772`, open a new map, paint ground from the RAW palette. Expected: painted tiles are visible.
- [x] **Step 7: Write `docs/build/arch-linux.md`.**

### Task 2: A compare program that shares nothing with the editor

**Files:**
- Create: `tools/map_diff/otbm_meaning.{h,cpp}`, `tools/map_diff/map_xml_meaning.{h,cpp}`, `tools/map_diff/main.cpp`, `tests/support/otbm_builder.h`, `tests/test_map_diff.cpp`, `docs/build/map-diff.md`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Produces, namespace `rme::map_diff`:
```cpp
enum class DiffKind : uint8_t { Header, Tile, Flags, HouseId, Order, Item, Attribute, Contents, Town, Waypoint, Spawn, SpawnEntry, House };
struct Difference { DiffKind kind; std::string where; std::string before; std::string after; };
std::expected<std::vector<Difference>, std::string> CompareOtbm(std::span<const uint8_t> before, std::span<const uint8_t> after);
std::expected<std::vector<Difference>, std::string> CompareSpawnXml(std::string_view before, std::string_view after);
std::expected<std::vector<Difference>, std::string> CompareHouseXml(std::string_view before, std::string_view after);
```
- Produces, `tests/support/otbm_builder.h`: `class OtbmBuilder` writes a header version 2, items 2.7 map with escapes: `.tile(pos, flags, house_id)`, `.inlineItem(id)`, `.item(id, attribute_bytes, children)`, `.town(...)`, `.bytes()`.
- Command line: `map_diff BEFORE.otbm AFTER.otbm [--spawns A B] [--houses A B]`. Prints the count per kind and the first 20 of each. Exit 0 same meaning, 1 different, 2 unreadable.

Ignored on purpose: grouping of tiles into areas, tile order, escape bytes, inline or node form of an item without attributes, order of attributes in one item, every description but the last, white space and block order in XML. A missing count differs from count 0, and a missing direction from direction 2.

Nothing else is ignored. The reader is as strict as the server (`crates/tfs-rust-content/src/otbm.rs`): properties after a child node, an unknown map or tile attribute, an unknown node, a child of an item that is not an item, or two tiles at one position give exit 2 with the file offset. An unknown item attribute is compared as bytes. The XML comparisons report every element and attribute, also unknown ones.

- [x] **Step 1: Write the failing tests.** Each row changes one thing and expects exactly one difference of that kind; "none" expects an empty list.

| Test | Change | Kind |
|---|---|---|
| `flag_change` | tile flags 32 to 0 | `Flags` |
| `lost_door_value` | attribute 24 removed from item 1628 | `Attribute` |
| `count_absent_is_not_zero` | attribute 15 value 0 added to item 2874 | `Attribute` |
| `lost_contents` | child 3031 removed from item 2546 | `Contents` |
| `order_only` | items 2156, 441 swapped | `Order` |
| `house_id_change` | house tile 7 to 8 | `HouseId` |
| `header_house_file` | attribute 13 text changed | `Header` |
| `spawn_radius`, `spawn_direction_added` | radius 50 to 30; direction="2" added | `Spawn`, `SpawnEntry` |
| `house_size` | size 687 to 288 | `House` |
| `regrouped_areas`, `inline_or_node`, `first_description` | layout only | none |
| `escaped_bytes` | id and position holding 0xFD, 0xFE, 0xFF | none against itself |
| `strict_reader_refuses` | one row for each refusal listed above | error, not a difference |
| `unknown_xml_attribute` | `note="x"` removed from a house, a spawn and a creature | `House`, `Spawn`, `SpawnEntry` |

- [x] **Step 2: Run `test_map_diff` and see it fail.** Expected: does not link (functions missing).
- [x] **Step 3: Implement the reader and comparison.** Keep position, file offset and a 64-bit hash per tile, and decode a tile again only when the hashes differ, so 8 million tiles fit in memory. No include from `source/` except `ext/pugixml.hpp`.
- [x] **Step 4: Run `test_map_diff` and see it pass.**
- [x] **Step 5: Prove it on the real loss of October.** In a temporary folder:
```
git -C /home/jessec/TFS-RUST show 8d80d90e~1:data/world/forgotten.otbm > a.otbm
git -C /home/jessec/TFS-RUST show 8d80d90e:data/world/forgotten.otbm > b.otbm
build-arch/map_diff a.otbm b.otbm; echo $?
```
Expected: exit 1. Lost attributes: 113 keyhole numbers (24), 58 door quests (25), 55 quest values (26), 47 door levels (27), 10 key numbers (23). Three contained items lost; one of them is key 2969, whose key number is the eleventh and is shown in its line under Contents. 72 tiles with another order, house file name changed in the header.

### Task 3: A save cannot destroy what was not loaded

**Files:**
- Create: `source/editor/persistence/save_guard.{h,cpp}`, `tests/test_save_guard.cpp`, `tests/test_disk_write_errors.cpp`
- Modify: `source/io/filehandle.cpp:583-603` and `filehandle.h`, `source/io/iomap_otbm.cpp:237-333` and `:714-720`, `source/io/map_xml_io.cpp:68-77`, `source/map/map.h`, `source/editor/persistence/editor_persistence.cpp:93-134` and `:380`, `source/editor/persistence/map_backup_service.{h,cpp}`, `source/app/application.cpp:268-325`, `source/editor/action_queue.cpp:98-101`

**Interfaces:**
- Produces:
```cpp
enum class CompanionState : uint8_t { Absent, Loaded, Unreadable };
struct FileStamp { std::filesystem::path path; bool existed = false; std::uintmax_t size = 0; std::filesystem::file_time_type time {}; };
struct CompanionFile { std::string label; std::string name; CompanionState state = CompanionState::Absent; };
[[nodiscard]] FileStamp StampFile(const std::filesystem::path& path);
[[nodiscard]] std::vector<std::filesystem::path> FilesChangedSince(std::span<const FileStamp> stamps, std::span<const std::filesystem::path> targets);
[[nodiscard]] bool IsInServerFolder(const std::filesystem::path& map_file);   // <x>/world/ with <x>/items/items.ron
[[nodiscard]] std::optional<std::string> WhySaveIsRefused(std::span<const CompanionFile> companions, const std::filesystem::path& opened_from, const std::filesystem::path& target);
```
- `Map` gains `std::vector<FileStamp> file_stamps;`, `std::vector<CompanionFile> companions;` and `std::filesystem::path opened_from;`. The loader stamps each file before it reads it; a save refreshes the stamps. `targets` is every file this save will write: one that exists without a stamp counts as changed.
- `WhySaveIsRefused` also refuses every map opened from a server folder, and every save into one, with "Saving TFS-RUST maps is switched off until the editor can do it without loss." This lock protects the real maps from Task 3 on. Task 9 extends it to the mark, and Task 16 removes it.

- [x] **Step 1: Write the failing tests.** `test_save_guard`: `changed_file_is_reported` (size or time differs, or the file vanished), `existing_target_without_stamp_is_reported`, `unreadable_companion_refuses` (the message contains the file name), `absent_companion_is_fine`, `server_folder_map_refuses`, `marker_of_running_editor_is_ignored`. `test_disk_write_errors`: `good_disk_stays_ok` (`isOk() == true` before and after `close()`); on Linux also `full_disk_reports_error_and_does_not_overrun` (200,000 bytes through `DiskNodeFileWriteHandle` to `/dev/full`: `error_code == FILE_WRITE_ERROR` after `close()`) and `full_disk_reports_error_for_xml`.
- [x] **Step 2: Run and see them fail.** Expected: the first does not link; the second crashes, or `error_code` is `FILE_NO_ERROR` after `close()`.
- [x] **Step 3: Fix the writers.** `renewCache()` always resets `local_write_index`, and the first error stays set. `close()` checks the last flush and `fclose` and keeps the error. `DiskNodeFileWriteHandle` overrides `isOk()` like the gzip handle (`error_code == FILE_NO_ERROR`), because the base version is false for every closed file. Then `saveMapToDisk` closes and checks the plain file as it does for gzip, before any companion file is written. `saveXMLFile` writes through its own stream (`doc.save(writer, ...)`), flushes, closes and checks both: pugixml does not check `fclose`, and `source/ext/` must not be changed.
- [x] **Step 4: Ask the guard** in `EditorPersistence::saveMap`, before the first rename, and in `MapBackupService::CreateSnapshot`, which writes a map without passing `saveMap`. Refused: show the message. Changed files: list them and ask "Overwrite", "Cancel" with Cancel as default. `loadAux` and the waypoint block behind it (`iomap_otbm.cpp:309-333`) record `Unreadable` when a file exists but does not parse, and add it to the map warnings, which the load already shows.
- [x] **Step 5: One crash marker per editor.** Name it `.saving-<process id>.txt`. At start look at every marker and skip those whose process still runs. Today a second editor started during a save reports a crash, and "Yes" deletes the file being written. Two windows are the way to edit both maps, so this matters here.
- [x] **Step 6: Looking is not editing.** `ActionQueue::addBatch` calls `editor.map.doChange()` only when `batch->getType() != ACTION_SELECT`. Add `selection_does_not_mark_map_changed` to `tests/test_bulk_spawn_operations.cpp`, where an `Editor` already exists.
- [x] **Step 7: Run all three tests and see them pass.**

### Task 4: Read `items.ron` and its overlays

**Files:**
- Create: `source/item_definitions/formats/ron/ron_item_catalog.{h,cpp}`, `tests/test_ron_item_catalog.cpp`
- Modify: `source/CMakeLists.txt`, `CMakeLists.txt`

**Interfaces:**
- Produces, namespace `rme::ron`, no wx include:
```cpp
struct Value {                         // one value as written
	std::variant<int64_t, bool, std::string, std::vector<Value>, std::map<std::string, Value, std::less<>>> data;
	std::string name;                  // identifier or record name: Ground, Field, Element
};
struct ItemRow {
	uint16_t id = 0;
	std::map<std::string, Value, std::less<>> fields;   // all but id and flags
	std::set<std::string, std::less<>> flags;
	[[nodiscard]] std::optional<int64_t> integer(std::string_view field) const;
	[[nodiscard]] std::string_view text(std::string_view field) const;   // string or identifier, "" when absent
	[[nodiscard]] bool isTrue(std::string_view field) const;
	[[nodiscard]] bool has(std::string_view flag) const;
};
using Catalog = std::map<uint16_t, ItemRow>;
[[nodiscard]] std::expected<Catalog, std::string> ParseCatalog(std::string_view text);
[[nodiscard]] std::expected<void, std::string> ApplyChanges(Catalog& catalog, std::string_view text);
```

The authority is `/home/jessec/TFS-RUST/crates/tfs-rust-content/src/items_ron.rs`. Order inside one `Change`: `unset`, `remove_flags`, `add_flags`, then the named fields. Unlike the server, an unknown field is kept and is no error, so a new server field does not lock the editor out. The tokenizer of `origin/feature/items-ron-refresh-and-spawns:source/item_definitions/formats/ron/ron_item_parser.cpp` (`RonCursor`) can be reused; its field code cannot, because it cannot express `unset`.

- [x] **Step 1: Write the failing tests.**

| Test | Assertion |
|---|---|
| `reads_every_value_form` | `weight: 1070`, `attack: -5`, `disguise: 4515`, `disguise: Some(4515)`, `force_use: true`, `vocations: ["knight"]`, `field: Field(kind: Fire, init_damage: 20)`, `name: "say \"hi\""`, `//` and `/* */` comments |
| `overlay_changes_only_named_fields` | base 3280 with attack 20 and Moveable; change `attack: 24, add_flags: [Stackable], remove_flags: [Moveable], unset: [vocations]` gives exactly that, all else kept |
| `overlay_adds_row` | `added: [Item(id: 50000, name: "vote token", disguise: 3031)]` |
| `change_to_unknown_id`, `id_changed_twice`, `added_id_taken`, `duplicate_id` | error text contains the id |
| `syntax_error_names_line` | a missing `)` on line 7 gives an error containing `line 7` or `line 8` |
| `unknown_field_is_kept` | `sparkle: 3` parses, `integer("sparkle") == 3` |

- [x] **Step 2: Run `test_ron_item_catalog` and see it fail.**
- [x] **Step 3: Implement both functions.**
- [x] **Step 4: Run and see them pass.**
- [x] **Step 5: Compare with the server's own merge.** Add `matches_server_tool`, tagged `[real]`, skipped unless `RME_TFS_DATA` and `RME_TFS_MERGED` are set. For each version it wraps the file `RME_TFS_MERGED/<version>.ron` in `ItemCatalog(items: [` and `])`, parses it and expects it to equal base plus overlays. Run:
```
export TMPDIR="${TMPDIR:-$(mktemp -d)}"
mkdir -p "$TMPDIR/merged" && for v in 772 740 800 860; do python3 /home/jessec/TFS-RUST/tools/items-860/item_catalog.py $v > "$TMPDIR/merged/$v.ron"; done
RME_TFS_MERGED="$TMPDIR/merged" build-arch/test_ron_item_catalog "[real]"
```
Expected: equal for all four. Chains: 740 is base+740, 800 is base+800, 860 is base+800+860.

### Task 5: Brush folders in client ids

**Files:**
- Create: `tools/tfs_rust/generate_brush_data.py`, `tools/tfs_rust/test_generate_brush_data.py`, `data/tfs-755/item_changes.ron`, generated `data/tfs-772/`, `data/tfs-755/`, `docs/editor/client-id-brush-data.md`

**Interfaces:**
- Folders are named `tfs-772` and `tfs-755`: the shipped standard client "7.55" already names `data/755`, and would load client-id brushes from a folder of that name.
- Produces: `python3 tools/tfs_rust/generate_brush_data.py --client 772|755 --items <items.ron> --dat <Tibia.dat> [--force]`. Writes a complete modular folder (`materials.xml` with its six sections, `borders`, `brushes`, `tilesets`, `creatures`, `palettes.xml`, `items/items.xml`), which the editor loads without translation.

Rules:
1. Translate through `data/760/items.otb`, for files from `data/740` too: the `items.otb` in `data/740` maps every id to itself. Reuse the OTB reader in `tools/tibia_data.py`.
2. Translate only `server_lookid`, `item`/`door`/`carpet` `id`, `borderitem` `item`, `ground_equivalent`, `replace_border` `with`, `replace_item` `id` and `with`, `match_item` `id`, tileset `id`/`fromid`/`toid`, creature `lookitem`. Never `lookid`, border ids or optional ids.
3. In brushes, first turn server ids 1487, 1488, 1489, 1490, 1491, 1497, 1499 into 1492, 1493, 1494, 1496, 1495, 1498, 2721.
4. Expand id ranges, translate, sort, compact again.
5. 772: everything from `data/760`. 755: `data/760` limited to client ids 100-4393 and 4597-4602. Ids 4394-4402 are a red carpet in 7.55 and rock in 7.72, hence the limit. Of `data/740` take only the brushes `grass` and `swamp`, in the place of the two that the limit empties, because friends are looked up while loading. They have one tile each and no border. Remove borders and brushes left empty and every reference to them (`border`, `optional`, `match_border`, `replace_border`, `to`, `friend`, tilesets). Drop a composite as a whole when one of its ids is outside the limit, or ships would be painted with holes.
6. Write no `<metaitem>`. Stop with an error on an id without a mapping, one missing from `items.ron`, or one whose drawn id is missing from the client. The drawn id is `disguise` when there is one, after `data/tfs-<client>/item_changes.ron` is applied.
7. Record a hash of every written file in `generated.json`. Refuse to overwrite a file whose hash changed, unless `--force`: the user may have saved tilesets. `creatures/creatures.xml` is written only when it does not exist, is not listed in `generated.json`, and `--force` leaves it alone: Task 20 owns it. The same holds for every file listed under Task 20's own name.

`data/tfs-755/item_changes.ron` is written by hand and never generated. It is the last overlay for this client and holds `Change(id: N, disguise: 618)` for N = 4597 to 4602, 4609 to 4614 and 4615 to 4620.

- [x] **Step 1: Write the failing unit tests** on small XML snippets: one per rule above, plus `changed_file_is_not_overwritten` and `unmapped_id_stops`.
- [x] **Step 2: Run and see them fail.** `python3 -m unittest tools/tfs_rust/test_generate_brush_data.py`
- [x] **Step 3: Implement the generator.**
- [x] **Step 4: Run and see them pass,** then generate both folders from the real files.
- [x] **Step 5: Check the result.** The script prints, and exits non-zero unless: 772 has 55 borders and 488 brush names (489 elements: `ice` is declared empty first and must stay so) with 0 unresolved ids; 755 has 0 ids outside its limit, no empty brush and no tileset entry without a brush; no id lies in two ground, wall, table or carpet brushes.

### Task 6: The `dat_ron` item mode

**Files:**
- Create: `source/item_definitions/formats/ron/ron_item_rows.{h,cpp}`, `source/item_definitions/core/item_definition_rows.h`, `tests/test_ron_item_rows.cpp`, `tests/test_dat_ron_catalog.cpp`
- Modify: `item_definition_types.h`, `item_definition_fragments.h`, `item_definition_recipe.{h,cpp}`, `item_definitions_loader.cpp`, `item_definition_resolver.{h,cpp}`, `asset_bundle.h`, `asset_bundle_loader.cpp` (all in `source/item_definitions/core/`), `source/app/managers/version_manager.{h,cpp}`, `source/ui/dialogs/missing_items_dialog.cpp`

**Interfaces:**
- Consumes: `rme::ron` (Task 4).
- Produces:
```cpp
// item_definition_types.h
enum class ItemDefinitionMode : uint8_t { DatOtb, DatOnly, DatSrv, ProtobufOtb, ProtobufOnly, DatRon };   // text "dat_ron"
[[nodiscard]] constexpr bool UsesItemsOtb(ItemDefinitionMode mode) noexcept;     // DatOtb, ProtobufOtb
[[nodiscard]] constexpr bool UsesItemsFile(ItemDefinitionMode mode) noexcept;    // those and DatRon: the client has an items database path
struct ItemCatalogSource { std::filesystem::path items_ron; std::vector<std::filesystem::path> overlays; bool operator==(const ItemCatalogSource&) const = default; };
// ron_item_rows.h
[[nodiscard]] ClientItemId DrawnClientId(const rme::ron::ItemRow& row);          // disguise, else own id
[[nodiscard]] ResolvedItemDefinitionRow ToDefinitionRow(const rme::ron::ItemRow& row, const DatItemFragment& drawn);
```
- `ItemDefinitionLoadInput`, `AssetLoadRequest` and `VersionManager::PrepareVersionLoad` carry an `ItemCatalogSource`; the loaded one is kept for "Reload Data Files".
- `item_definition_rows.h` takes the row structs out of `item_definition_fragments.h`, which includes it again. It must not include `app/client_version.h`, so the row tests need no wx.

`items.ron` alone decides group, type and rules:

| `items.ron` | Editor row |
|---|---|
| `name`, `description`, `editor_suffix` | the field of the same name |
| `group` Ground, Splash, Fluid | the matching `ITEM_GROUP_*`; it wins over the group that `type` would give |
| `group` Container | `ITEM_GROUP_CONTAINER`, and `ITEM_TYPE_CONTAINER` unless `type` is Depot. No row says `type: Container`, and the editor asks the type |
| `type` Depot, Mailbox, Trashholder, Bed | `ITEM_TYPE_*` |
| `type` Door, Teleport, Key | `ITEM_TYPE_*` and `ITEM_GROUP_*` |
| `field`, or `type` Magicfield | `ITEM_TYPE_MAGICFIELD`, `ITEM_GROUP_MAGICFIELD` |
| `type` Rune | `ITEM_GROUP_RUNE` |
| AlwaysOnTop / BlockPathFind, `block_path_find` / BlockProjectile, `block_projectile` / BlockSolid | `AlwaysOnBottom` / `BlockPathfinder` / `BlockMissiles` / `Unpassable` |
| Hangable / HasHeight / Horizontal / Vertical | `IsHangable` / `HasElevation` / `HookSouth` / `HookEast` |
| Moveable, Pickupable, Rotatable, Stackable, `replaceable`, `allow_dist_read` | flag of the same name (`allow_dist_read` is `AllowDistRead`; half of all signs depend on it) |
| Readable, `readable` / `writeable` / `write_once` / Useable, `force_use` | `CanReadText` / `CanWriteText` / both / `ForceUse` |
| `floor_change` Down, North, South, East, West, SouthAlt, EastAlt | `FloorChange` and the matching `FloorChange*` (Alt counts as its direction) |
| `speed`, `container_size`, `weight`/100, `attack`, `defense`, `armor`, `rotate_to`, `always_on_top_order`, `max_text_len` (65534 for a readable row without one), `charges` | the field of that meaning; `charges` also sets `ExtraChargeable` |
| `decay_to`, `duration` | through `ApplyItemDecayAttribute` |
| Light, Animation, all else | ignored; the client file has light and animation |

From the drawn id's client entry take only `FullTile`, `LensHelp`, `Corpse`, `MultiUse`, `FloorChange`, `Translucent`, `DontHide`, `TopEffect`, `NoMoveAnimation` and `passive_metadata_json`.

Rows with ids below 100 are skipped (fluid names). A row whose drawn id the client lacks is dropped and listed in the missing-item report. Rows are emitted by id, those drawn as themselves first, so `findByClientId` is stable.

- [x] **Step 1: Write the failing tests.** `test_ron_item_rows`: one case per table row, plus `disguised_row_uses_target_picture` (1099 with `disguise` N: `client_id == N`, `server_id == 1099`, group from the row) and `client_flags_do_not_leak` (drawn entry is Pickupable and Unpassable, row has neither: row flags have neither). `test_dat_ron_catalog` (full editor): `failed_reload_keeps_catalog` prepares a broken `items.ron` and expects an error naming file and line while `g_item_definitions` still answers for a known id.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement rows, resolver branch and recipe** (`Dat`, `Ron`).
- [x] **Step 4: Two questions, two functions.** `UsesItemsOtb` replaces the tests in `version_manager.cpp:140` and `:201`. Line 201 matters most: otherwise real floors 459, 460 and wall 1548 are drawn as STAIR, WALK and BLOCK markers. `UsesItemsFile` replaces those in `client_asset_resolver.cpp:671`, `saved_clients_store.cpp:445` and `client_config_dialog.cpp:240`: they clear `itemsDbFile`, which holds the `items.ron` path. The tests on `DataSourceKind` are changed in Task 7. `CheckModularClientData` requires `items.ron` and every overlay and names the missing one.
- [x] **Step 5: Reloading with a map open.** A successful reload while a TFS-RUST map is open compares old and new rows. If a row disappeared, or its group, type, Stackable or container size changed, the reload is refused with the ids and "Close the maps first". Saving asks the item list whether an item has a count, and copying a tile rebuilds items by type, so untouched tiles would change. Test `reload_that_changes_types_needs_closed_maps` in `test_dat_ron_catalog`.
- [x] **Step 6: Run and see them pass.** Then with real files (`[real]`, skipped without the variables): both clients load. 7.72 leaves out only ids below 100. For 7.55 the test prints the ids on a copy of `map750.otbm` that have no picture. On 23 December 2026 these are 4786, 4788, 4798 and 4800, on eight tiles: border pieces the converter took over from 7.72. They stay out of the item list, and Task 10 keeps the items unchanged.

### Task 7: Client entries for `items.ron`

**Files:**
- Create: `source/io/tfs_rust_data.{h,cpp}`, `tests/test_tfs_rust_data.cpp`
- Modify: `data/clients.toml`, `source/app/client_config/client_config_types.h`, `saved_clients_store.{h,cpp}`, `client_asset_resolver.cpp`, `source/app/client_version.{h,cpp}`, `source/ui/dialogs/client_config/client_config_dialog.cpp`, `client_detail_panel.cpp`, `CMakeLists.txt`
- Test: `tests/test_saved_clients_store.cpp`, `tests/test_client_asset_resolver.cpp`, `tests/test_dat_ron_catalog.cpp`

**Interfaces:**
- Consumes: `ItemCatalogSource` (Task 6).
- Produces:
```cpp
// tfs_rust_data.h, namespace rme::tfs_rust, wx-free
struct DataRoot { std::filesystem::path root; std::filesystem::path layer; bool own = false; };
[[nodiscard]] std::optional<DataRoot> FindDataRoot(const std::filesystem::path& map_file);
[[nodiscard]] std::vector<std::filesystem::path> ItemOverlays(const DataRoot& data, uint32_t rules_version);
// client_version.h
[[nodiscard]] ItemCatalogSource ClientVersion::getItemCatalogSource() const;                                // from itemsDbFile
[[nodiscard]] ItemCatalogSource ClientVersion::getItemCatalogSource(const rme::tfs_rust::DataRoot&) const;  // from the map's server folder
```
- `DataSourceKind::Ron = 4`. New fields in `ClientProfileRecord`, `ClientConfigDraft` and `ClientVersion`: `uint32_t rulesVersion` (0 = base) and `std::vector<std::string> serverMaps`. TOML keys `rulesVersion`, `serverMaps`. `itemsDbFile` holds the `items.ron` path for this mode and is used for new maps and maps outside a server folder.

Rules:
- `FindDataRoot`: the nearest folder named `world` above the map; its parent is the layer. The root is the layer if it holds `items/items.ron`; else the folder above `versions/<n>`; else `<ancestor>/data` with `items/items.ron`, and then `own = true`.
- `ItemOverlays`: `versions/<v>/item_changes.ron` for the chain 740: `740`; 800: `800`; 860: `800`, `860`; else none. Then `<layer>/item_changes.ron` when `own`. Only files that exist are listed.
- `getItemCatalogSource`: `items.ron`, then `ItemOverlays`, then the editor's `data/<dataDirectory>/item_changes.ron` if it exists. Without a server folder the root is the folder above the `items/` folder of `itemsDbFile`.

Two shipped entries, both `configType = 'dat_ron'`, `otbMajor = 2`, `otbId = 7`, `otbmVersions = [ 3 ]`, `extended = false`, `transparency = false`:

| name | version | dataDirectory | dat / spr signature | rulesVersion | serverMaps |
|---|---|---|---|---|---|
| `TFS-RUST 7.72` | 772 | tfs-772 | 439D5A33 / 439852BE | 0 | `forgotten` |
| `TFS-RUST 7.55` | 755 | tfs-755 | 437B2B8F / 434F9CDE | 740 | `map750` |

- [x] **Step 1: Write the failing tests.** `test_tfs_rust_data`, on temporary folder trees: `finds_data_root`, `finds_version_layer`, `finds_own_folder`, `none_outside_world`, `overlay_chain_860`, `own_folder_overlay_is_last`. `test_saved_clients_store` (define `RME_SOURCE_DIR` for it): `ron_fields_survive_toml_and_draft`, `shipped_catalog_has_both_entries`. `test_dat_ron_catalog`: `ron_fields_survive_clone_backup_restore`. `test_client_asset_resolver`: `ron_needs_no_items_otb` (a client with only `.dat`, `.spr` and `items.ron` is valid).
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Carry the fields through** `ParseRecordsArray`, `SerializeSavedClientsToToml`, `StageProfileRecordsFromDrafts`, `BuildClientVersionFromRecord`, `ToClientProfileRecord`, `backup`, `restore`, `clone`, `DraftFromClientVersion`, `ApplyDraftToClientVersion`, `DidLoadedAssetsChange`. A place that is missed silently drops the value at the next exit, because `saved_clients.toml` is rewritten then. `saved_clients.toml` is also saved right after a client is changed: the second editor window would otherwise overwrite it at its exit.
- [x] **Step 4: Dialog.** Fifth source button "RON"; raise the four clamps from 3 to 4 (`client_detail_panel.cpp:465, 513, 738, 1119`). RON keeps the items file row (`:421`) with a `*.ron` picker, and never derives an `items.otb` path (`:740`, `client_asset_resolver.cpp:416`). Fields "Rules version" and "Opens these maps" (names separated by commas). Applying a template never overwrites `otbMajor`/`otbId` of a RON client.
- [x] **Step 5: Run and see them pass. By eye:** both clients can be set up with only a client folder, and survive a restart.

### Task 8: Find the right client for a map

**Files:**
- Modify: `source/app/client_config/client_version_selector.{h,cpp}`, `source/app/client_version.cpp:123-141`, `source/editor/operations/map_version_changer.cpp:43-55`, `source/ui/map/map_properties_window.cpp:161-256`, `source/editor/persistence/map_load_decision.h`, `source/editor/managers/editor_manager.cpp:270-330` and `:514-608`, `source/app/managers/version_manager.{h,cpp}`, `source/ui/welcome_dialog.cpp`, `source/ui/welcome/startup_map_presentation.h`, `source/ui/welcome/startup_formatters.cpp`, `docs/ui/map-version-mismatch-handling.md`
- Test: `tests/test_client_version_selector.cpp`, `tests/test_map_load_decision.cpp`, `tests/test_startup_presentation.cpp`

**Interfaces:**
- Consumes: `FindDataRoot`, `getItemCatalogSource` (Task 7).
- Produces:
```cpp
// client_version_selector.h: ClientVersionCandidate gains  bool usesItemsRon = false; std::vector<std::string> serverMaps;
[[nodiscard]] std::optional<std::string> SelectServerMapProfileId(std::span<const ClientVersionCandidate> saved, std::string_view map_stem);
[[nodiscard]] bool MustAskForClient(bool in_server_folder, bool client_chosen, bool ron_client_configured, uint32_t raw_otbm, uint32_t items_major, uint32_t items_minor) noexcept;
```
- `StartupClientCandidate` gains `usesItemsRon`; `MapLoadDecisionInput` gains `ItemCatalogSource map_catalog, loaded_catalog`.

Rules:
- `SelectServerMapProfileId`: the client that lists the stem, else the only RON client, else `nullopt`: ask once with a list in which the loaded RON client is preselected, and add the stem to the chosen client.
- RON clients never take part in matching by item numbers, on the welcome screen either: it has its own candidate type and its own matching (`SelectStartupClientIndex`, `DoesClientMatchMap`). A server map never falls back to matching by numbers.
- A map outside a server folder with raw OTBM version 2 and items 2.7, opened without a chosen client while a RON client is configured: ask with a list of the RON clients and the client matched by numbers, with the loaded one preselected. Nothing in the file says which it is, and both choices are common here.
- If `map_catalog` and `loaded_catalog` differ, the result is `ProceedDirectly` with `requires_switch = true`, also when a client was chosen.
- "Force Load" is not offered for a server map, nor while a RON client is loaded.
- Every place that builds a `ClientVersionCandidate` fills both new fields. They use designated initializers, so a forgotten one compiles.

- [x] **Step 1: Write the failing tests:** `picks_client_by_map_name`, `never_matches_ron_client_by_numbers`, `asks_when_two_ron_clients_fit`, `asks_for_map_outside_server_folder`, `other_catalog_reloads_without_question`, `welcome_screen_skips_ron_client_for_standard_map`, `welcome_screen_picks_ron_client_for_server_map`.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement the pure functions; run and see them pass.**
- [x] **Step 4: Use them** in `EditorManager::LoadMap` right after `getVersionInfo`, and in the welcome screen. The map's `ItemCatalogSource` goes into `SwitchClientVersionForLoad`, `CheckModularClientData` and `PrepareVersionLoad`; the client's own source is used only when the map has none.
- [x] **Step 5: By eye.** Open copies of both maps inside a copied `data` folder, from the welcome screen, File > Open, recent files and the command line. Expected: no question, the right client, stairs and sand visible where items use `disguise`, 7.55 sea animated.

### Task 9: Mark the map and lock what would harm it

**Files:**
- Modify: `source/map/map_version_id.h`, `source/app/client_version.h`, `source/map/basemap.h:87`, `source/map/map.h:159`, `source/map/map_converter.cpp:12-28`, `source/editor/editor.cpp:58-66`, `source/editor/editor_factory.cpp:71-96`, `source/editor/persistence/editor_persistence.cpp:25-62` and `:582`, `source/editor/persistence/save_guard.{h,cpp}`, `source/editor/managers/editor_manager.cpp:460-512`, `source/io/iomap_otbm.cpp`, `source/ui/map/map_properties_window.cpp:208-378`, `source/ui/live_dialogs.cpp`
- Test: `tests/test_dat_ron_catalog.cpp`, `tests/test_save_guard.cpp`

**Interfaces:**
- Produces:
```cpp
// map_version_id.h
enum class MapDialect : uint8_t { Standard, TfsRust };
// client_version.h: MapVersion gains   MapDialect dialect = MapDialect::Standard;
// basemap.h:  [[nodiscard]] virtual bool isTfsRust() const noexcept { return false; }   Map overrides it from mapVersion.dialect
// tfs_rust_data.h
[[nodiscard]] constexpr bool LooksLikeClientIds(uint64_t inline_items, uint64_t inline_not_ground) noexcept;  // over 1,000 and over 2%
```

Where the mark is set and kept. Each of these was wrong in the first draft of this plan, and every special rule depends on it:
- `EditorFactory` sets `mapVersion.dialect` in its three places: `TfsRust` when the loaded client's mode is `DatRon`.
- The file constructor of `Editor` ignores its `version` today. It calls `map.convert(version)` before `EditorPersistence::loadMap`, because `Map::open` reads with the map's own version.
- `MapPropertiesWindow::OnClickOK` starts from `MapVersion new_ver = old_ver;`, not from an empty one. `MapConverter::convert` keeps `map.mapVersion.dialect` once the map has tiles.
- `importMap` creates a fourth map. It gets the version of `editor.map` before `open()`. Into a TFS-RUST map only a file whose `FindDataRoot` and client give the loaded `ItemCatalogSource` is imported, or one outside a server folder after a question. A server map is not imported into a standard map.

- [x] **Step 1: Write the failing tests:** `opened_map_has_the_mark` (an `Editor` made from a file with a RON client), `map_properties_keep_the_mark` (`changeMapVersion` with the map's own version), `converting_keeps_the_mark` (default-built `MapVersion`), `marked_map_refuses_to_save` (`saveMap` and `CreateSnapshot`), `import_needs_the_same_catalog`, `warns_about_client_ids_in_standard_mode` (`LooksLikeClientIds`: (1000, 1000) false, (7777051, 0) false, (7525695, 60205) false, (7777051, 2154243) true).
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement the mark; run and see them pass.** `WhySaveIsRefused` gets the dialect and refuses `TfsRust` as well as server folders.
- [x] **Step 4: Warn about a misread map.** While reading in `Standard` dialect with items 2.7, count inline items (tile attribute 9) and those that are not ground. When `LooksLikeClientIds`, ask "This map seems to store client ids. Read with this client its items are wrong, and saving would damage it. Open anyway?" with No as default. Right lists give 0.0% and 0.8%, the 8.00 list 27.7% and 22.9%. `EditorPersistence::loadMap` throws the reader's error instead of returning silently.
- [x] **Step 5: Lock what the server cannot read.** For `isTfsRust()`: Map Properties disables OTBM version, client and compression; Save As offers only the uncompressed filter; `saveMapToDisk` always writes header version 2, items 2.7, uncompressed. For a standard map, `UpdateProtocolList` leaves out RON clients. Hosting a live session from these maps is refused, and so is joining one while a RON client is loaded: host and guest compare only the items number, which 8.00 shares. Map Properties marks the map as changed when a value changed.
- [x] **Step 6: By eye.** Open a copy of each map, change the description in Map Properties, press Save. Expected: refused, with the reason.

### Task 10: Items come back as they were

**Files:**
- Modify: `source/io/otbm/otbm_types.h`, `invalid_otbm_content.h`, `item_serialization_otbm.{h,cpp}`, `fast_otbm_reader.{h,cpp}`, `otbm_tile_item_applier.{h,cpp}`, `tile_serialization_otbm.cpp:199-276` and `:391-419`, `source/game/item.{h,cpp}`, `source/game/complexitem.{h,cpp}`, `source/map/tile.{h,cpp}`, `source/map/tile_operations.cpp:215-230`, `source/editor/operations/{copy,selection}_operations.cpp`, `source/live/live_socket.cpp:259` and `:358`, `docs/map/otbm-tile-item-placement.md`
- Create: `tests/test_tfs_rust_items.cpp` (full editor)

**Interfaces:**
- Consumes: `MapVersion::dialect` through `IOMap::version`; `OtbmBuilder`, `CompareOtbm` (Task 2).
- Produces:
```cpp
// otbm_types.h, OTBM_ItemAttribute: KEY_NUMBER 23, KEYHOLE_NUMBER 24, DOOR_QUEST_NUMBER 25, DOOR_QUEST_VALUE 26, DOOR_LEVEL 27, CHEST_QUEST_NUMBER 28
// item.h, integer keys in the attribute map, names as in the server (script_context.rs, remere_attr)
ATTR_KEY_NUMBER "keynumber", ATTR_KEYHOLE_NUMBER "keyholenumber", ATTR_DOOR_QUEST_NUMBER "doorquestnumber",
ATTR_DOOR_QUEST_VALUE "doorquestvalue", ATTR_DOOR_LEVEL "doorlevel", ATTR_CHEST_QUEST_NUMBER "chestquestnumber"
[[nodiscard]] virtual bool Item::carriesValues() const;   // attributes, raw tail; Container: contents; Door, Depot: number; Teleport: target
// invalid_otbm_content.h, InvalidOTBMItemData
std::vector<uint8_t> rawTail; bool countAbsent = false;
// item_serialization_otbm.h
static std::unique_ptr<Item> createFromNode(const IOMap& maphandle, FastOTBMNode& node);
// fast_otbm_reader.h, tile.h
[[nodiscard]] bool FastOTBMNode::hasChildNodes() const noexcept;
void Tile::appendFromFile(std::unique_ptr<Item> item);   // no sorting
```

Rules for `TfsRust` only:
- Read and write 23 to 28 as `uint16_t`. Write them by presence, in number order, between unique id and text. 23 and 24 mean something else in the map header, so never list both names in one switch.
- An attribute of known length that the item cannot hold (8, 10, 14, and 15 on an item that is neither stackable, splash nor fluid) is kept as its own bytes in `rawTail`, and reading goes on. At an unknown attribute number the rest of the item goes into `rawTail`. It is written last. This replaces the four `skip(n)` branches. `isInvalidOTBMItem()` becomes `kind != None`, so such an item is drawn, editable and safe from "clean invalid".
- A count missing in the file stays missing (`countAbsent`) until the user sets one.
- `createFromNode` returns a `Container` when the node has child nodes, whatever the item list says. `Container::deepCopy` must build a `Container` in that case too: today it rebuilds by type, and the first click on the tile would drop the contents.
- A ground that `carriesValues()` is written as a node, never as a bare id.
- Items keep file order: `ApplyOtbmTileItemPlacement` uses `appendFromFile` instead of the sorting `addChildItemFast`. Moving, copying and cutting a selection keep it too, and so does `merge` onto a tile without items.
- An unresolved inline item that is not the ground is written as an item node with its id. As raw bytes it could land behind a child node, where the server no longer reads tile attributes.
- `forEachChild` returns at once when the node is closed, and `capturePreserved` rewinds first. Today a failed container swallows the items behind it.

- [x] **Step 1: Write the failing tests:** build a map, load it, save it, `CompareOtbm` returns nothing. Fixtures: F3 door values 24; 25 with 26; 25 alone; 27; 28; key 23 followed by a text. F4 chest 2546, box 2543 and body 2550 with 15 children, two levels, one child with text and key number. F5 grounds 2555 and 2556 with contents, with and without an action id. F6 an ordinary bag with contents. F9 fluid without count, with 0, with 1; splash; 100 coins; rune 3155 with count 2, alone and with an action id. F10 teleport 1949 with a target and with 0,0,0; ground 516 without. F11 depot number, house door number. F12 text with Latin-1 bytes and line breaks. F13 order 2156, 441 with the border files loaded. F16 an unknown attribute 99 behind an action id. Then `copy_keeps_everything` (for each: `Tile` deep copy, select, move, cut, paste onto an empty tile, undo, redo) and `standard_map_is_unchanged` (attribute 24 in a standard map behaves as today).
- [x] **Step 2: Run `test_tfs_rust_items` and see it fail.**
- [x] **Step 3: Implement.** Merge the two copies of `readAttribute` (`BinaryNode`, `FastOTBMStream`) into one template first, so the lists cannot drift apart.
- [x] **Step 4: Run and see them pass, with all older tests.**

### Task 11: Spawns own their creatures

**Files:**
- Create: `source/game/spawn_entry.h`, `source/io/spawn_home_xml.{h,cpp}`, `tests/test_spawn_home_xml.cpp`, `tests/test_spawn_homes.cpp` (full editor), `docs/map/spawn-homes.md`
- Modify: `source/game/spawn.h`, `source/map/map.h`, `source/io/map_xml_io.cpp:60-66`, `:409` and `:562`, `source/map/map_spawn_manager.cpp:5-52`, `source/map/tile_operations.cpp:191-193`, `source/editor/persistence/editor_persistence.cpp:690-740`, `source/brushes/creature/creature_placement.h`, `source/brushes/creature/creature_brush.cpp`, `source/brushes/spawn/spawn_brush.cpp`, `source/ui/dialog_helper.cpp:52`, `source/ui/tile_properties/spawn_property_panel.cpp`, `source/ui/tile_context_actions.cpp`, `source/ui/dialogs/spawn_validator_window.cpp`, `source/lua/lua_api_tile.cpp:128-206`, `docs/editor/creature-placement.md`
- Test: `tests/test_creature_placement.cpp`

**Interfaces:**
- Produces:
```cpp
struct SpawnEntry {
	enum class Kind : uint8_t { Monster, Npc, Raw };
	Kind kind = Kind::Monster;
	std::string name;                       // as written in the file
	int dx = 0, dy = 0;
	std::optional<int> dz;                  // z attribute minus centre z; absent when the file has none
	std::optional<int> spawntime;           // absent means 60
	std::optional<int> direction;
	std::vector<std::pair<std::string, std::string>> extra;   // unknown attributes, in file order
	std::string raw_xml;                    // Kind::Raw: the node as text (<monsters>, comments)
	bool operator==(const SpawnEntry&) const = default;
};
// Spawn gains: std::vector<SpawnEntry> entries; uint32_t file_order = UINT32_MAX; std::vector<std::pair<std::string, std::string>> extra; all copied by deepCopy()
struct SpawnHome { uint32_t file_order = 0; Position centre; std::optional<int> radius; std::vector<std::pair<std::string, std::string>> extra; std::vector<SpawnEntry> entries; };
struct SpawnRawBlock { uint32_t file_order = 0; std::string xml; };   // a top-level node that is not an ordinary <spawn>
struct SpawnFile { std::vector<SpawnHome> homes; std::vector<SpawnRawBlock> raw; };
[[nodiscard]] std::expected<SpawnFile, std::string> ReadSpawnFile(const pugi::xml_document& doc);
void WriteSpawnFile(const SpawnFile& file, pugi::xml_document& doc);
// SpawnHome also carries file_order. Map gains std::vector<SpawnRawBlock> spawn_raw_blocks;
```

Rules for `TfsRust` only:
- The file is parsed with `pugi::parse_default | pugi::parse_comments`; the default drops comments. Tag names are compared without regard to case. Comments between blocks, `<tvpspawn>` and `<spawn>` with `amount` are kept as text in their place, because the server reads them. A missing radius stays missing (the server takes it as -1).
- Radius is stored as written: no limit, 0 allowed. `Tile::creature` stays empty; two copies of the truth would drift apart.
- Two blocks with one centre: join the entries, keep the larger radius, add a map warning.
- Write blocks ordered by `file_order`, then position. Attribute order: `name x y z spawntime direction`, then the unknown ones. Direction only when present.
- After writing, compare the number of entries written with the number on the map. Fail the save if they differ, or if any tile still has a `Tile::creature`; the message names the first such tile.
- `addSpawn` and `removeSpawnInternal` only insert into and erase from `map.spawns`. Today four spawns of radius 5000 create 6.2 million floor blocks, about 4.9 GB, while loading.
- `merge` of two tiles with spawns appends the entries, and so does `importSpawns`.
- Until Task 22 nothing may change a spawn on these maps except move, copy, paste and delete. Creature and spawn brushes do not draw. The spawn window, the radius field of the docked panel, the bulk radius and timer commands and "Validate Spawns" are disabled: they would cut radius 50 to 30. Lua `setSpawn` and `setCreature` raise an error.

- [x] **Step 1: Write the failing tests.** `test_spawn_home_xml`: `round_trip_is_byte_identical` on a text with 18 equal monsters, radius 0, 50, 99 and 5000, an NPC with and without direction, a comment in and between blocks, a `<monsters>` group, a `<tvpspawn>`, an entry without `spawntime`, an unknown attribute and blocks out of order. The same text also goes through `MapXMLIO::loadSpawns(Map&, const wxFileName&)`. `test_spawn_homes`: `loading_radius_5000_touches_no_tiles` (tile and floor count unchanged), `move_copy_paste_undo_keep_entries`, `paste_onto_spawn_joins_entries`, `old_spawn_tools_leave_radius_alone`, `leftover_creature_stops_save`, `standard_map_spawns_unchanged`.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement.** Branch at the top of `loadSpawns(Map&, pugi::xml_document&)` and `saveSpawns(...)`.
- [x] **Step 4: Run and see them pass.** Then with real files (`[real]`): copies of both spawn files come back byte for byte, apart from one newline at the end of `spawns.xml`.

### Task 12: Houses keep their size and their file

**Files:**
- Create: `source/io/house_size.h`, `source/io/server_house_xml.{h,cpp}`, `docs/map/tfs-rust-houses.md`, `tests/test_house_size.cpp`
- Modify: `source/io/tfs_rust_data.{h,cpp}`, `tests/test_tfs_rust_data.cpp`, `source/game/house.h`, `source/io/map_xml_io.cpp:617` and `:679`, `source/io/iomap_otbm.cpp:237-280`, `source/editor/persistence/editor_persistence.cpp:115-134`, `source/palette/house/edit_house_dialog.cpp`

**Interfaces:**
- Consumes: `CompanionState` (Task 3), `DataRoot` (Task 7).
- Produces, in `tfs_rust_data.h`:
```cpp
enum class Companion : uint8_t { Spawns, Houses };
[[nodiscard]] std::string CompanionNameFor(Companion kind, std::string_view stem);
[[nodiscard]] std::string CompanionName(Companion kind, std::string_view stem, std::string_view header_name, const std::function<bool(const std::string&)>& exists);
```
  The server's order. Spawns: `<stem>-spawn.xml`, then the header name. Houses: `<stem>-houses.xml`, `<stem>-house.xml`, header name. If none exists: `CompanionNameFor`, the first of these. (Changed while implementing: the server gave up the operator's own folders and now prefers the name of the map everywhere, so the parameter `own` is gone.)
- Produces: `[[nodiscard]] constexpr int32_t HouseSizeToWrite(std::optional<int32_t> file_size, int32_t tiles_at_load, int32_t tiles_now) noexcept;` returns the file size unchanged (also 0) when the tile counts are equal, else `max(1, file_size + tiles_now - tiles_at_load)`, or `tiles_now` without a file size. Both counts are all tiles of the house (`getTiles().size()`), not `House::size()`: that skips blocked tiles, so a new wall or chest would change the rent. `House` gains `std::optional<int32_t> file_size; int32_t tiles_at_load = 0;`.
- On TFS-RUST maps a row without tiles on the map is kept and written back, a missing `townid` means 0 and removes nothing, and unknown attributes are kept in file order.

- [x] **Step 1: Write the failing tests:** `(687, 565, 565) == 687`, `(687, 565, 560) == 682`, `(3, 10, 1) == 1`, `(0, 4, 4) == 0`, `(nullopt, 0, 12) == 12`; in `test_tfs_rust_data` `houses_prefer_plural_name` (header `forgotten-house.xml`, only `forgotten-houses.xml` exists), `spawns_prefer_the_name_of_the_map`. In `tests/test_spawn_homes.cpp`: `houses_load_from_plural_file` (header names a missing file; after a save the header names the real one and no second house file exists) `house_file_round_trip` (`CompareHouseXml` returns nothing, with a row without tiles, one without `townid` and one unknown attribute) and `furniture_does_not_change_house_size`.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement.** `loadAux` asks `CompanionName` for TFS-RUST maps and stores the result as the map's companion name. "Save as", and the first save of a new map, write `<stem>-spawn.xml` and `<stem>-houses.xml` and leave other files alone.
- [x] **Step 4: House dialog:** show and edit the size with the hint "The server computes the rent from this". A changed name shows "house-prices.ron finds houses by name".
- [x] **Step 5: Run and see them pass.**

### Task 13: The gate

**Files:**
- Create: `tests/test_tfs_rust_roundtrip.cpp` (full editor), `docs/map/tfs-rust-maps.md`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Consumes: Tasks 2 to 12. Loads through `IOMapOTBM` directly; `Editor` and `EditorPersistence` open dialogs.

- [x] **Step 1: Write the tests.** `fixtures_round_trip`: one map holding every fixture of Task 10 plus F1 flags 1, 8, 32, 33, 40 with and without a house; F2 flags without items; F7 an item 50000 with `disguise`; F8 an id that is not in the item list: inline behind a known inline item, inline above a ground with an action id, and as a node with children; F15 bytes 0xFD to 0xFF in ids, positions and texts; F17 size 65000x65000 and two descriptions; F18 a town with an apostrophe. Once without and once with `data/tfs-772` materials loaded. `saving_twice_is_identical` (bytes). `one_edit_changes_one_tile`. `only_known_files_are_written`. `import_keeps_values_and_spawns`: a map with a door level, a filled chest, a spawn of radius 0 with three equal monsters and a house is imported, and all are there.
- [x] **Step 2: Add `real_maps_round_trip`,** tagged `[real]`, registered with `SKIP_RETURN_CODE 4`: copy a map with its companions to a temporary folder, load with the real client, `items.ron`, overlays and materials, save, compare all three files.
- [x] **Step 3: Run with real files.** Expected for both maps: no difference, except the house file name in the header of `forgotten.otbm`, which now names the real file. Note load time, save time and peak memory in the report.
- [x] **Step 4: Ask the server.** Only with the user's consent, because it builds in their repository: point `TFS_MAP_OTBM` at the saved copy and run `cargo run --release -- --check-data`. Expected: the same output as for the original. *Done on 2026-12-24 with the user's consent: the output was the same for the original and the saved copies of both maps, 0 errors, 0 warnings.*
- [x] **Step 5: Write `docs/map/tfs-rust-maps.md`:** the file contract, the mark, how to add a client. Saving stays switched off until Task 16.

---

# Milestone 2: edit without surprises

### Task 14: Editing never throws values away

**Files:**
- Modify: `source/brushes/wall/wall_border_calculator.cpp:101`, `source/brushes/ground/ground_border_calculator.cpp:133-150`, `source/map/tile_operations.cpp:176-178`, `source/ui/tile_properties/*_property_panel.cpp` and `map_flags_panel.cpp:73`, `source/editor/copybuffer.{h,cpp}`, `source/editor/operations/copy_operations.cpp:41-45`, `:98-105` and `:160`, `source/editor/operations/selection_operations.cpp`, `source/editor/operations/draw_operations.cpp:156`, `:676` and `:699`, `source/brushes/managers/autoborder_preview_manager.cpp:143`, `source/editor/operations/unreachable_cleaner.cpp:541`
- Create: `tests/test_edit_keeps_values.cpp` (full editor)

- [x] **Step 1: Write the failing tests.**

| Test | Assertion |
|---|---|
| `wall_reshape_keeps_numbered_door` | a door with a house number, level or action id between walls of another brush is still the same item after `wallize` |
| `wall_reshape_still_replaces_plain_wall` | a wall without values is replaced as today |
| `borders_stay_on_unknown_ground` | TFS-RUST map, the tile or one of its eight neighbours has a ground item that belongs to no brush: `borderize` changes nothing |
| `borders_to_nothing_still_work` | TFS-RUST map, known ground next to a missing tile or a tile without ground: same borders as on a standard map |
| `eraser_keeps_borders_beside_unknown_ground` | erasing an item through `DrawOperations::draw` leaves the borders |
| `merge_keeps_all_flags` | source 40, target 1: result 41 |
| `refresh_without_ground_survives_copy_and_move` | a tile with flag 32, one item and no ground: flag 32 arrives, and is gone from the old place after a move |
| `paste_from_other_catalog_is_refused` | buffer filled under one item list, pasted under another: nothing pasted, one message |
| `panel_ignores_other_map` | a panel holding a tile of map A does not write while map B is active |
| `cleaning_unreachable_tiles_keeps_spawns` | a tile with a spawn is skipped and counted in the result |

- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement.** Walls: an item with `carriesValues()` is treated like `WALL_UNTOUCHABLE` (all maps). Borders (TFS-RUST only): one function `bool KeepsBorders(const BaseMap& map, const Tile& tile, MapDialect dialect)`, true when a ground item without a brush is involved; a missing tile or one without ground does not count. The calculator asks it before it erases anything, and so does every `cleanBorders` call before drawing or erasing: those delete the borders first and rely on the calculator to put them back. The preview passes the dialect of the edited map. Merge: add all zone flags of the source (all maps). Copy, cut and move also take the flags of a tile without ground when all its items are selected (TFS-RUST only). Panels: return when `current_map != &editor->map`, as `teleport_property_panel.cpp:127` does. Copy buffer: store the `ItemCatalogSource` and client id it was filled under; paste compares them.
- [x] **Step 4: Run and see them pass.**

### Task 15: Text and liquids speak the server's language

**Files:**
- Create: `source/game/map_text.{h,cpp}`, `source/game/liquids.{h,cpp}`, `tests/test_map_text.cpp`, `tests/test_liquids.cpp`
- Modify: `source/ui/properties/writable_properties_window.cpp:54` and `:86`, `source/ui/tile_properties/item_property_panel.cpp:92-95`, `:144`, `:253`, `:266`, `source/ui/properties/splash_properties_window.cpp:46-50`, `source/rendering/utilities/pattern_calculator.h:55`, `source/util/nvg_utils.h:34`, `source/rendering/drawers/overlays/map_overlay_collector.cpp:59`, `source/editor/operations/search_query.cpp:53`

**Interfaces:**
```cpp
[[nodiscard]] std::u32string DecodeMapText(std::string_view bytes, MapDialect dialect);                    // TfsRust: one byte is one Latin-1 character
[[nodiscard]] std::expected<std::string, char32_t> EncodeMapText(std::u32string_view text, MapDialect dialect);  // the first character that does not fit
struct Liquid { uint16_t number; std::string_view name; uint8_t sprite_pattern; };
[[nodiscard]] std::span<const Liquid> LiquidsOf(MapDialect dialect) noexcept;
[[nodiscard]] uint8_t LiquidPattern(uint16_t number, MapDialect dialect) noexcept;
```
Server numbers and colours (pattern): 0 empty (0), 1 water (1), 2 wine (7), 3 beer (3), 4 mud (3), 5 blood (2), 6 slime (4), 7 oil (3), 8 urine (5), 9 milk (6), 10 manafluid (7), 11 lifefluid (2), 12 lemonade (5). `Standard` returns today's table unchanged.

The drawing code has no map at hand. Only one item list can be loaded at a time, so it reads the dialect from the loaded client through one accessor beside `g_item_definitions`, set in `CommitPreparedVersion`.

- [x] **Step 1: Write the failing tests:** the 13 rows above; `latin1_round_trip` for all 256 bytes; `rejects_euro_sign` (U+20AC is returned); `unchanged_text_is_not_rewritten`.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement.** The text windows write back only when the text was changed, and name the character that does not fit. The tooltip and the text search use the decoded text too.
- [x] **Step 4: Run and see them pass. By eye:** a blood pool on `forgotten.otbm` is red, and a sign with accented letters shows its text.

### Task 16: Switch saving on

**Files:**
- Modify: `source/editor/persistence/save_guard.{h,cpp}`, `tests/test_save_guard.cpp`, `docs/map/tfs-rust-maps.md`
- In `/home/jessec/TFS-RUST` (left uncommitted there unless the user asks for a commit): `crates/tfs-rust-content/src/bin/convert_sector_map.rs`, `crates/tfs-rust-content/tests/map_door_values.rs:1-3`

- [x] **Step 1: Run the gate again** (Task 13, Step 3). Expected: still no difference.
- [x] **Step 2: Keep the converter off the edited map** (decided by the user, 2026-12-23). Its help text names `data/world/map750-converted.otbm` as the output, and it stops when the output file exists, unless `--force` is given. Test: `refuses_to_overwrite`. Correct the comment in `map_door_values.rs` that recommends "Remere's Map Editor": name this fork instead. Check `git status` there first, because other sessions work in that repository, and touch only these files.
- [x] **Step 3: Remove the lock** from `WhySaveIsRefused` (server folder and mark). The refusal for unreadable companion files stays.
- [ ] **Step 4: Hand over.** The user opens both real maps, presses OK in Map Properties without a change, saves, and runs `git status` in the server repository. Expected: changed are the two `.otbm` files and `spawns.xml` (one newline at its end), and `map_diff` against `git show HEAD:...` reports nothing beyond Task 13, Step 3. The bytes of `map750.otbm` move once, because the editor groups tiles differently.

### Task 17: Refresh tiles: see them

**Files:**
- Create: `source/rendering/drawers/overlays/zone_overlay_rules.h`, `tests/test_zone_overlay_rules.cpp`
- Modify: the places in the table; `docs/rendering/tile-indicator-overlay.md`

**Interfaces:**
```cpp
inline constexpr uint32_t ZONE_FLAG_REFRESH = 1u << 30;   // zone_flags.h; September's bit 18 is taken by the badge
// zone_overlay_rules.h: mask bits 1 PZ, 2 no-PvP, 4 no-logout, 8 PvP, 16 refresh
[[nodiscard]] constexpr uint8_t ZoneMaskOf(uint32_t map_flags, bool show_special, bool show_refresh) noexcept;
[[nodiscard]] constexpr uint32_t OverlayBits(uint8_t mask) noexcept;
[[nodiscard]] constexpr uint32_t BorderBits(uint8_t mask, uint8_t north, uint8_t south, uint8_t west, uint8_t east) noexcept;
```
Borders compare per kind: the four old flags with each other, refresh only with refresh. With one shared mask, 17% of today's zone outlines on the 7.72 map would vanish.

| Place | Change |
|---|---|
| `zone_shader.h:14-22, 183-202, 286` | uniform `uRefreshWash`; mask `60u` also takes bit 30. `activeWashes` stays at 4: refresh is added only while there is room, so it fills the tile alone and takes a half or a third beside other flags |
| `sprite_batch_shader.h` (`SetSpriteBatchOverlayUniforms`), `map_drawer.cpp:191-202` | pass the colour; the overlay runs when special tiles or refresh tiles are shown |
| `zone_overlay_drawer.cpp:102-216, 258` | use the three rule functions; refresh-only tiles never enter `visible_zone_tiles_`, so there is no badge |
| `preview_drawer.cpp:75` | paste preview |
| `tile_color_calculator.cpp:23` | tint in "show only colours" |
| `drawing_options.{h,cpp}`, `settings.{h,cpp}` | `show_refresh_tiles` (on), colour, blend mode; new keys go before `LAST` |
| `overlay_defaults.h`, `preferences_dialog.{h,cpp}` | row "Refresh Tiles", default colour 0, 240, 255 with alpha 100 (cyan, since 2026-12-24; the first one, yellow-green, was lost on jungle grass, and orange is the colour of no-logout zones); both arrays grow from 9 to 10 |
| `main_menubar.h`, `menubar_action_manager.cpp`, `view_settings_handler.cpp`, `data/menubar.xml` | "Show refresh tiles", Shift+R |

- [x] **Step 1: Write the failing tests:** `ZoneMaskOf(33, true, true) == 17`, `ZoneMaskOf(33, false, true) == 16`, `ZoneMaskOf(40, true, false) == 4`; `refresh_bit_is_free` (no overlap with any other `ZONE_FLAG_*`); `pz_border_stays_next_to_refresh`; `refresh_has_no_border_inside`.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement along the table.**
- [x] **Step 4: Run and see them pass. By eye,** on `forgotten.otbm`: colour readable on grass and sand; the toggle works alone and with "Show special"; a refresh tile inside a protection zone shows both; frame rate at 10% zoom over the wilderness does not drop noticeably. *The frame rate on a real graphics card is still to be checked by the user.*

### Task 18: Refresh tiles: paint them

**Files:**
- Create: `source/assets/png/refresh_zone.png`, `source/assets/png/refresh_zone_small.png` (from `origin/feature/items-ron-refresh-and-spawns`)
- Modify: the places in the table
- Test: `tests/test_edit_keeps_values.cpp`

| Place | Change |
|---|---|
| `flag_brush.cpp:21-62`, `brush.cpp:105`, `brush_manager.{h,cpp}` | brush "Refresh brush (0x20)". For refresh, a tile with items but no ground can be painted too: 14,082 refresh tiles are like that |
| `brush_overlay_drawer.cpp` (`getZoneFlagForBrush`) | cursor |
| `sprites.h`, `image_manager.h`, `editor_icon_registry.cpp`, `gui_ids.h`, `brush_toolbar.cpp`, `tool_options_surface.cpp:639` | icon, button, tool |
| `map_flags_panel.{h,cpp}`, `browse_tile_window.cpp:184` | checkbox and text. Use `addMapFlags`: September's `setMapFlags` would wipe the other flags |
| `map_statistics.{h,cpp}`, `map_statistics_dialog.cpp` | tiles per flag |

- [x] **Step 1: Write the failing tests:** `refresh_brush_keeps_other_flags`, `refresh_brush_paints_items_without_ground`, `refresh_brush_undo`.
- [x] **Step 2: Run and see them fail; implement along the table; run and see them pass.**
- [x] **Step 3: By eye:** paint, erase and undo; the toolbar button is visible with an old settings file too.

### Task 19: Door, key and quest numbers in the windows

**Files:**
- Modify: `source/ui/properties/item_properties_window.{h,cpp}` (`createDoorFields:139`, `OnClickOK:192`), `container_properties_window.cpp:64`, `:115` and `:166`, `property_applier.{h,cpp}`, `source/ui/tile_properties/door_property_panel.cpp`, `item_property_panel.cpp:48`, `container_property_panel.cpp:32`, `container_grid_canvas.cpp:68`, `:93` and `:261`, `source/rendering/drawers/overlays/map_overlay_collector.cpp:56-86`, `source/rendering/ui/tooltip_drawer.{h,cpp}`, `source/rendering/utilities/tile_describer.cpp`, `source/game/item.cpp` (`isLocked`), `source/editor/operations/search_query.{h,cpp}`
- Test: `tests/test_tfs_rust_items.cpp`

**Interfaces:** `static void PropertyApplier::applyValue(Item* item, const std::string& key, int value);` sets the key above 0 and erases it at 0.

| Item | Fields |
|---|---|
| Door | Keyhole number, Door level, Quest number, Quest value |
| Key | Key number |
| Container, or any item with contents | Chest quest number |
| Any item that already has one of the six | that field |

- [x] **Step 1: Write the failing tests:** `zero_erases_value`, `value_change_is_undoable`, `door_with_keyhole_is_locked`, `search_finds_keyhole_number`.
- [x] **Step 2: Run and see them fail.**
- [x] **Step 3: Implement.** Fields appear on TFS-RUST maps only. Range 0 to 65535. Tooltip and status bar name the value ("Keyhole 4501", "Level 25", "Quest 311, value 1"). Items with contents beyond their size show all of them: slot count is `max(volume, contents)`. The Charges field is disabled on these maps: with items 2.7 charges are never written.
- [x] **Step 4: Run and see them pass. By eye:** the door at 32804,31583,2 shows level 25; the chest at 32477,31900,1 on the 7.55 map shows its contents.

---

# Milestone 3: monsters and NPCs

### Task 20: The server's creatures

**Files:**
- Create: `tools/tfs_rust/generate_creatures.py`, `tools/tfs_rust/test_generate_creatures.py`, and in both `data/tfs-772/` and `data/tfs-755/`, generated: `creatures/creatures.xml`, `tilesets/creatures/NPCs.xml`, `tilesets/creatures/Other Monsters.xml` and their entries under the Creature palette in `palettes.xml`
- Modify: `source/ui/main_frame.cpp:392`

**Interfaces:** `python3 tools/tfs_rust/generate_creatures.py --server-data <data> --out <data/tfs-...>`. Reads `monster/**/*.lua` (`name`, `outfit = { look_type, look_head, look_body, look_legs, look_feet }`) and `npc/scripts/**/*.lua` (`NpcType("…")`, `npc:appearance({ lookType, lookHead, lookBody, lookLegs, lookFeet, lookTypeEx })`). `lookTypeEx` becomes `lookitem`.

Every creature must stand in a tileset, because only then does the editor make a brush for it. Names in no 7.6 tileset go to the two new files, and names the server does not have are removed. The script records the hashes of its files in `generated.json` under its own name.

- [x] **Step 1: Write the failing tests:** one monster, one NPC, one NPC with `lookTypeEx`, a monster without a look (written with `lookitem` 2118 so it can be seen), a name used by a monster and an NPC (monster kept, NPC listed on the output), a file without a name (error with its path), every name in exactly one creature tileset.
- [x] **Step 2: Run and see them fail; implement; run and see them pass.**
- [x] **Step 3: Generate both folders from the real data.** The script exits non-zero unless every name in both spawn files is covered. The script reads like the server: `versions/<v>/monster`, `npc/scripts` and `removed.txt` of the rules version lie over the base. The rules version comes from the entry in `clients.toml` that uses the folder. Today 7.4 changes no names or looks, so both folders hold the same creatures.
- [x] **Step 4:** On TFS-RUST maps skip the "import missing creatures" question: the server keeps its creatures in Lua, so it could never be answered.

### Task 21: See the spawns

**Files:**
- Create: `source/rendering/drawers/overlays/spawn_home_drawer.{h,cpp}`, `tests/test_spawn_label.cpp`
- Modify: `source/game/spawn.h`, `source/rendering/drawers/map_layer_drawer.{h,cpp}` (both drawing paths, `:216-228` and `:262-283`), `source/rendering/map_drawer.cpp`, `source/rendering/drawers/entities/creature_name_drawer.{h,cpp}`, `source/rendering/drawers/cursors/drag_shadow_drawer.cpp:94`, `source/rendering/drawers/overlays/preview_drawer.cpp:139`, `source/rendering/drawers/overlays/zone_overlay_drawer.cpp:262`, `source/rendering/utilities/tile_describer.cpp`, `source/ui/tile_properties/spawn_creature_panel.cpp`

**Interfaces:**
- Produces: `[[nodiscard]] std::string SpawnLabel(std::span<const SpawnEntry> entries);` in `spawn_entry.h`: `"Valkyrie x2"`, `"Rat x3, Wolf"`, `""` for no entries. Stored in `Spawn` when the entries change, so drawing allocates nothing.

- [x] **Step 1: Write the failing tests** for the three labels above and for order (first appearance).
- [x] **Step 2: Run and see them fail; implement `SpawnLabel`; run and see them pass.**
- [x] **Step 3: Drawer.** For every spawn in view, taken from `map.spawns` by floor: outfit of the first entry at centre plus offset through `CreatureDrawer`, then the label. Follows "Show creatures". Entries of kind `Raw` are skipped. `CreatureNameDrawer::addLabel` gets an overload with name, spawn time and kind, because it reads a `Creature` today. The drag shadow and the paste preview draw spawns the same way.
- [x] **Step 4: Radius.** On TFS-RUST maps the square is drawn only for selected or hovered spawns, as an outline; the centre marker for all. Ten overlapping washes per screen are unreadable.
- [x] **Step 5: By eye:** monsters and NPCs with their outfits and labels, Thais depot and a cave; status bar "Valkyrie x2, 600 s, radius 50"; no drop in frame rate at 10% zoom. Seen on copies of both maps. Thais at 12% zoom with software OpenGL: outfits cost under 0.5 ms of a 100 ms frame, the names about 8 ms. The frame rate on a real graphics card is still to be checked by the user.

Changes made while implementing:
- The entries of a `Spawn` are read with `getEntries()` and set with `setEntries()`, which renews the label.
- `ZoneOverlayDrawer` leaves the spawns of TFS-RUST maps to `SpawnHomeDrawer`, which also draws marker and outline. The marker lies under the creature, because both stand on the centre and it hid the outfit.
- An NPC with the name of a monster (today Cobra and Demon Skeleton) has its own look: `generate_creatures.py` writes it last into `creatures.xml`, and `g_creatures.lookOf(name, is_npc)` finds it. It still has no brush.

### Task 22: Edit the spawns

**Files:**
- Create: `source/ui/properties/spawn_home_window.{h,cpp}`, `source/editor/operations/spawn_home_edits.{h,cpp}`, `tests/test_spawn_home_edits.cpp`
- Modify: `source/ui/dialog_helper.cpp`, `source/brushes/creature/{creature,monster,npc}_brush.cpp`, `source/brushes/spawn/spawn_brush.cpp`, `source/ui/tool_options_surface.cpp:219` and `:423`, `source/rendering/ui/drawing_controller.cpp:323`, `selection_picker.cpp`, `selection_controller.cpp:139`, `:203` and `:320`, `source/ui/gui.cpp:92-98`, `source/editor/operations/draw_operations.cpp`, `source/rendering/drawers/overlays/brush_overlay_drawer.cpp`, `source/ui/properties/spawn_properties_window.{h,cpp}`, `source/ui/tile_properties/spawn_property_panel.cpp`, `source/ui/dialogs/spawn_validator_window.cpp`, `source/lua/lua_api_tile.cpp`, `source/brushes/creature/creature_placement.h`, `docs/editor/creature-placement.md`, `source/ui/map_popup_menu.cpp`, `source/ui/tile_context_actions.cpp:77`, `source/editor/operations/{bulk_spawn_operations,search_query,spawn_validator}.cpp`, `source/map/map_statistics.cpp`, `source/map/tile_operations.cpp`, `source/ingame_preview/ingame_preview_renderer.cpp`

**Interfaces:**
```cpp
void AddEntry(Tile& tile, SpawnEntry entry, int radius);   // creates the spawn when there is none
void RemoveLastEntry(Tile& tile);                          // removes the spawn when it becomes empty
struct SpawnRadiusRange { int min; int max; };
[[nodiscard]] SpawnRadiusRange RadiusRangeFor(const BaseMap& map) noexcept;   // TFS-RUST: 0..65535, else today's 1..MAX_SPAWN_RADIUS
```

- [x] **Step 1: Write the failing tests:** `brush_adds_to_existing_spawn`, `brush_creates_spawn` (radius and time from the tool options), `spawn_brush_places_radius_50`, `placing_works_with_auto_spawn_off`, `lua_adds_entry`, `erase_removes_one_then_spawn`, `bulk_timer_changes_all_monsters_not_npcs`, `bulk_radius_accepts_50`, `standard_creature_pasted_becomes_entry`, `search_counts_every_entry`, `validator_accepts_entries_at_their_spawn`, each with undo and redo.
- [x] **Step 2: Run and see them fail; implement; run and see them pass.** Remove the locks of Task 11.
  - Replace every radius limit by `RadiusRangeFor`: `tool_options_surface.cpp:219` and `:423`, `tile_context_actions.cpp:77`, `bulk_spawn_operations.cpp:100`, `drawing_controller.cpp:323`, `spawn_property_panel.cpp:23`, `spawn_properties_window.cpp:27`.
  - On TFS-RUST maps the radius of a new spawn is its own value, read from `CURRENT_SPAWN_RADIUS`, not the brush size: `NormalizeBrushAxisValue` cuts that to 15, and `gui.cpp:97` writes the cut value back. The cursor draws one rectangle, not one quad per tile.
  - `inside_spawn` in `creature_placement.h` means here that the tile itself has a spawn. The validator checks the tile of each entry, never the square: four squares have 100 million tiles each.
- [x] **Step 3: The window.** Radius, then a list with kind, name, count, spawn time and direction, with add, remove and change. Equal neighbours are shown as one line with a count and written as single entries. It edits a copy of the tile and commits one `Change`.
- [x] **Step 4: Picking.** A click on the drawn outfit selects the spawn, so spawn and creatures always move together, also when "Show spawns" is off but "Show creatures" is on. `selection_controller.cpp` and `dialog_helper.cpp:52` use the same test.
- [x] **Step 5: Run the gate again** (Task 13, Step 3). Expected: still no difference. Then change one spawn in the window, save, and run `map_diff`: exactly that spawn differs.
