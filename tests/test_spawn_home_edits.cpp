#include "app/application.h"
#include "app/settings.h"
#include "brushes/creature/monster_brush.h"
#include "brushes/creature/npc_brush.h"
#include "brushes/managers/brush_manager.h"
#include "brushes/spawn/spawn_brush.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/bulk_spawn_operations.h"
#include "editor/operations/draw_operations.h"
#include "editor/operations/search_query.h"
#include "editor/operations/selection_operations.h"
#include "editor/operations/spawn_home_edits.h"
#include "editor/operations/spawn_validator.h"
#include "game/creature.h"
#include "game/creatures.h"
#include "game/materials.h"
#include "game/spawn.h"
#include "io/map_xml_io.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/map_statistics.h"
#include "map/tile.h"
#include "map/tile_operations.h"
#include "rendering/ui/brush_selector.h"
#include "rendering/ui/selection_picker.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;
using Kind = SpawnEntry::Kind;

namespace {

	constexpr uint16_t kGrass = 100;
	constexpr uint16_t kWall = 200;
	const Position kHome(100, 100, 7);
	const Position kFree(110, 100, 7);
	const Position kOther(120, 100, 7);

	void addItem(uint16_t id, ItemGroup_t group, uint64_t flags) {
		ResolvedItemDefinitionRow row;
		row.server_id = id;
		row.client_id = id;
		row.group = group;
		row.flags = flags;
		g_item_definitions.append(std::move(row));
	}

	SpawnEntry monster(std::string name, int spawntime) {
		return SpawnEntry{.name = std::move(name), .dz = 0, .spawntime = spawntime};
	}

	SpawnEntry npc(std::string name, int spawntime, int direction) {
		return SpawnEntry{.kind = Kind::Npc, .name = std::move(name), .dz = 0, .spawntime = spawntime, .direction = direction};
	}

	struct GameData {
		GameData() {
			g_settings.setDefaults();
			g_settings.setInteger(Config::USE_AUTOMAGIC, 0);
			clear();
			addItem(kGrass, ITEM_GROUP_GROUND, 0);
			addItem(kWall, ITEM_GROUP_NONE, flagMask(ItemFlag::Unpassable));
			g_item_definitions.MajorVersion = 2;
			g_item_definitions.MinorVersion = 7;
		}
		~GameData() {
			g_brush_manager.SelectBrushInternal(nullptr);
			clear();
		}
		GameData(const GameData&) = delete;
		GameData& operator=(const GameData&) = delete;

		static void clear() {
			g_materials.clear();
			g_creatures.clear();
			g_item_definitions.clear();
		}
	};

	/// A map with a spawn of two rats and a shopkeeper at kHome, and grass at kFree and kOther.
	struct OpenMap {
		GameData data;
		MonsterBrush rat{g_creatures.addCreatureType("Rat", false, Outfit{})};
		NpcBrush sam{g_creatures.addCreatureType("Sam", true, Outfit{})};
		SpawnBrush spawns;
		CopyBuffer copybuffer;
		Editor editor;
		Map& map = editor.map;

		explicit OpenMap(MapDialect dialect = MapDialect::TfsRust) : editor(copybuffer, versionOf(dialect)) {
			g_brush_manager.SetSpawnTime(600);
			g_settings.setInteger(Config::CURRENT_SPAWN_RADIUS, 9);
			for (const Position& position : {kHome, kFree, kOther}) {
				map.getOrCreateTile(position)->ground = Item::Create(kGrass);
			}
			if (map.isTfsRust()) {
				Tile* home = map.getTile(kHome);
				home->spawn = std::make_unique<Spawn>(5);
				home->spawn->setEntries(startEntries());
				map.addSpawn(home);
			}
			map.clearChanges();
		}

		static MapVersion versionOf(MapDialect dialect) {
			MapVersion version(MAP_OTBM_3, CLIENT_VERSION_800);
			version.items_major = 2;
			version.dialect = dialect;
			return version;
		}

		static std::vector<SpawnEntry> startEntries() {
			return {monster("Rat", 60), monster("Rat", 60), npc("Sam", 60, NORTH)};
		}

		Spawn* spawnAt(const Position& position) {
			return map.getTile(position)->spawn.get();
		}

		const std::vector<SpawnEntry>& entriesAt(const Position& position) {
			REQUIRE(spawnAt(position));
			return spawnAt(position)->getEntries();
		}

		/// Clicks with a brush; a click with Ctrl erases.
		void click(Brush& brush, const Position& position, bool erase = false) {
			g_brush_manager.SelectBrushInternal(&brush);
			DrawOperations::draw(editor, position, false, !erase);
		}

		void drag(Brush& brush, const Position& position, bool erase = false) {
			g_brush_manager.SelectBrushInternal(&brush);
			DrawOperations::draw(editor, PositionVector{position}, false, !erase);
		}

		void selectSpawn(const Position& position) {
			Tile* tile = map.getTile(position);
			REQUIRE(tile->spawn);
			editor.selection.start();
			editor.selection.add(tile, tile->spawn.get());
			editor.selection.finish();
		}

		/// What a map file would hold of the spawns.
		std::string saved() {
			const fs::path root = fs::temp_directory_path() / std::format("rme-spawn-home-edits-{}", ::wxGetProcessId());
			fs::create_directories(root);
			map.setSpawnFilename("out.xml");
			const auto result = MapXMLIO::saveSpawns(map, FileName(wxString((root / "a.otbm").wstring())));
			INFO(result.error_or(""));
			REQUIRE(result);
			std::string text;
			{
				std::ifstream file(root / "out.xml", std::ios::binary);
				text = {std::istreambuf_iterator<char>(file), {}};
			}
			fs::remove_all(root);
			return text;
		}

		/// One edit is one step to undo, and both ways lead to the same file.
		void checkUndoAndRedo(std::string_view before) {
			const std::string after = saved();
			REQUIRE(after != before);
			editor.actionQueue->undo();
			CHECK(saved() == before);
			editor.actionQueue->redo();
			CHECK(saved() == after);
		}
	};

	std::vector<EditorOperations::SpawnIssue> issuesOf(const Map& map) {
		return EditorOperations::SpawnValidator::ScanMap(map, {});
	}

} // namespace

TEST_CASE("brush_adds_to_existing_spawn", "[spawn_home_edits]") {
	OpenMap open;
	g_settings.setInteger(Config::AUTO_CREATE_SPAWN, GENERATE(0, 1));
	const std::string before = open.saved();
	auto expected = OpenMap::startEntries();

	SECTION("a monster has no direction") {
		open.rat.setDirection(EAST);
		open.click(open.rat, kHome);
		expected.push_back(monster("Rat", 600));
	}
	SECTION("an NPC looks where the brush looks") {
		open.sam.setDirection(EAST);
		open.click(open.sam, kHome);
		expected.push_back(npc("Sam", 600, EAST));
	}
	CHECK(open.entriesAt(kHome) == expected);
	CHECK(open.spawnAt(kHome)->getSize() == 5);
	CHECK_FALSE(open.map.getTile(kHome)->creature);
	open.checkUndoAndRedo(before);
}

TEST_CASE("brush_creates_spawn", "[spawn_home_edits]") {
	OpenMap open;
	const std::string before = open.saved();
	open.click(open.rat, kFree);
	CHECK(open.entriesAt(kFree) == std::vector{monster("Rat", 600)});
	CHECK(open.spawnAt(kFree)->getSize() == 9);
	CHECK_FALSE(open.map.getTile(kFree)->creature);
	CHECK(open.map.spawns.size() == 2);
	open.checkUndoAndRedo(before);
}

TEST_CASE("no_spawn_is_created_when_that_is_turned_off", "[spawn_home_edits]") {
	OpenMap open;
	g_settings.setInteger(Config::AUTO_CREATE_SPAWN, 0);
	// Inside the radius of the spawn at kHome, but on another tile.
	const Position near(102, 100, 7);
	open.map.getOrCreateTile(near)->ground = Item::Create(kGrass);
	open.map.clearChanges();
	for (const Position& position : {near, kFree}) {
		CHECK(open.rat.checkPlacement(&open.map, position) == CreaturePlacement::Result::NoSpawn);
		open.click(open.rat, position);
		open.drag(open.rat, position);
		CHECK_FALSE(open.spawnAt(position));
	}
	CHECK_FALSE(open.map.hasChanged());
}

TEST_CASE("placing_works_with_auto_spawn_off", "[spawn_home_edits]") {
	OpenMap open;
	g_settings.setInteger(Config::AUTO_CREATE_SPAWN, 0);
	const std::string before = open.saved();
	open.click(open.spawns, kFree);
	open.click(open.rat, kFree);
	CHECK(open.entriesAt(kFree) == std::vector{monster("Rat", 600)});
	const std::string after = open.saved();
	open.editor.actionQueue->undo();
	open.editor.actionQueue->undo();
	CHECK(open.saved() == before);
	open.editor.actionQueue->redo();
	open.editor.actionQueue->redo();
	CHECK(open.saved() == after);
}

TEST_CASE("dragging_adds_one_creature_to_a_tile", "[spawn_home_edits]") {
	OpenMap open;
	const std::string before = open.saved();
	open.click(open.rat, kFree);
	for (const Position& position : {kOther, kFree, kOther, kHome}) {
		open.drag(open.rat, position);
	}
	CHECK(open.entriesAt(kFree).size() == 1);
	CHECK(open.entriesAt(kOther).size() == 1);
	CHECK(open.entriesAt(kHome) == OpenMap::startEntries());
	open.checkUndoAndRedo(before);
}

TEST_CASE("spawn_brush_places_radius_50", "[spawn_home_edits]") {
	OpenMap open;
	const int radius = GENERATE(50, 0, 65535);
	g_settings.setInteger(Config::CURRENT_SPAWN_RADIUS, radius);
	const std::string before = open.saved();
	open.click(open.spawns, kFree);
	REQUIRE(open.spawnAt(kFree));
	CHECK(open.spawnAt(kFree)->getSize() == radius);
	CHECK(open.entriesAt(kFree).empty());
	open.checkUndoAndRedo(before);

	// A spawn that is there keeps its creatures and its radius.
	const std::string placed = open.saved();
	CHECK_FALSE(open.spawns.canDraw(&open.map, kHome));
	open.click(open.spawns, kHome);
	CHECK(open.saved() == placed);
}

TEST_CASE("radius_range_depends_on_the_map", "[spawn_home_edits]") {
	using SpawnHomeEdits::RadiusRangeFor;
	using Range = SpawnHomeEdits::SpawnRadiusRange;
	OpenMap server;
	g_settings.setInteger(Config::MAX_SPAWN_RADIUS, 40);
	CHECK(RadiusRangeFor(server.map) == Range{0, 65535});
	CHECK(SpawnHomeEdits::NewSpawnRadius(server.map) == 9);
	g_settings.setInteger(Config::CURRENT_SPAWN_RADIUS, 70000);
	CHECK(SpawnHomeEdits::NewSpawnRadius(server.map) == 65535);
	const Map standard;
	CHECK(RadiusRangeFor(standard) == Range{1, 40});
	g_settings.setInteger(Config::MAX_SPAWN_RADIUS, 0);
	CHECK(RadiusRangeFor(standard) == Range{1, 1});
}

TEST_CASE("lua_adds_entry", "[spawn_home_edits]") {
	OpenMap open;
	Tile& home = *open.map.getTile(kHome);
	Tile& free = *open.map.getTile(kFree);
	auto expected = OpenMap::startEntries();

	SpawnHomeEdits::AddEntryOnMap(open.map, home, monster("Rat", 30), 3);
	expected.push_back(monster("Rat", 30));
	CHECK(open.entriesAt(kHome) == expected);
	SpawnHomeEdits::AddEntryOnMap(open.map, free, monster("Rat", 30), 3);
	CHECK(open.spawnAt(kFree)->getSize() == 3);
	CHECK(open.map.spawns.size() == 2);

	SpawnHomeEdits::SetRadiusOnMap(open.map, home, 80);
	CHECK(open.spawnAt(kHome)->getSize() == 80);
	CHECK(open.entriesAt(kHome) == expected);
	SpawnHomeEdits::SetRadiusOnMap(open.map, *open.map.getTile(kOther), 4);
	CHECK(open.spawnAt(kOther)->getSize() == 4);
	CHECK(open.map.spawns.size() == 3);

	SpawnHomeEdits::RemoveLastEntryOnMap(open.map, home);
	CHECK(open.entriesAt(kHome) == OpenMap::startEntries());
	SpawnHomeEdits::RemoveLastEntryOnMap(open.map, free);
	CHECK_FALSE(open.spawnAt(kFree));
	CHECK(open.map.spawns.size() == 2);
	// Saving refuses a spawn the map does not list.
	CHECK_FALSE(open.saved().empty());
}

TEST_CASE("erase_removes_one_then_spawn", "[spawn_home_edits]") {
	OpenMap open;
	auto expected = OpenMap::startEntries();
	while (!expected.empty()) {
		const std::string before = open.saved();
		// Releasing the mouse ends a step to undo.
		open.editor.actionQueue->resetTimer();
		open.click(open.rat, kHome, true);
		expected.pop_back();
		if (expected.empty()) {
			CHECK_FALSE(open.spawnAt(kHome));
			CHECK(open.map.spawns.empty());
		} else {
			CHECK(open.entriesAt(kHome) == expected);
		}
		open.checkUndoAndRedo(before);
	}
	open.map.clearChanges();
	open.click(open.rat, kHome, true);
	open.drag(open.rat, kHome, true);
	CHECK_FALSE(open.map.hasChanged());
}

TEST_CASE("erase_keeps_what_the_editor_does_not_know", "[spawn_home_edits]") {
	OpenMap open;
	const SpawnEntry note{.kind = Kind::Raw, .raw_xml = "<!-- his dog -->"};
	open.spawnAt(kHome)->setEntries({monster("Rat", 60), note});
	open.click(open.rat, kHome, true);
	CHECK(open.entriesAt(kHome) == std::vector{note});
	open.click(open.rat, kHome, true);
	CHECK(open.entriesAt(kHome) == std::vector{note});
}

TEST_CASE("bulk_timer_changes_all_monsters_not_npcs", "[spawn_home_edits]") {
	OpenMap open;
	const std::string before = open.saved();
	open.selectSpawn(kHome);
	const auto summary = EditorOperations::SummarizeSelectedSpawnsAndCreatures(open.editor.selection.getTiles());
	CHECK(summary.spawn_count == 1);
	CHECK(summary.monster_count == 2);
	CHECK(summary.common_monster_spawntime == 60);

	CHECK(EditorOperations::ApplyBulkMonsterSpawnTimer(open.editor, 400) == 2);
	CHECK(open.entriesAt(kHome) == std::vector{monster("Rat", 400), monster("Rat", 400), npc("Sam", 60, NORTH)});
	CHECK(EditorOperations::ApplyBulkMonsterSpawnTimer(open.editor, 400) == 0);
	open.checkUndoAndRedo(before);
}

TEST_CASE("bulk_radius_accepts_50", "[spawn_home_edits]") {
	OpenMap open;
	const std::string before = open.saved();
	open.selectSpawn(kHome);
	const int radius = GENERATE(50, 0);
	CHECK(EditorOperations::ApplyBulkSpawnSize(open.editor, radius) == 1);
	CHECK(open.spawnAt(kHome)->getSize() == radius);
	CHECK(open.entriesAt(kHome) == OpenMap::startEntries());
	open.checkUndoAndRedo(before);
}

TEST_CASE("bulk_radius_is_written_when_the_file_had_none", "[spawn_home_edits]") {
	OpenMap open;
	open.spawnAt(kHome)->clearRadius();
	open.selectSpawn(kHome);
	CHECK(EditorOperations::ApplyBulkSpawnSize(open.editor, 0) == 1);
	CHECK(open.spawnAt(kHome)->getRadius() == 0);
}

TEST_CASE("standard_creature_pasted_becomes_entry", "[spawn_home_edits]") {
	OpenMap open;
	const std::string before = open.saved();
	const bool with_ground = GENERATE(true, false);
	const Position target = GENERATE(kFree, kHome);
	{
		Editor standard(open.copybuffer, OpenMap::versionOf(MapDialect::Standard));
		Tile* source = standard.map.getOrCreateTile(kOther);
		if (with_ground) {
			source->ground = Item::Create(kGrass);
		}
		source->creature = std::make_unique<Creature>(open.rat.getType());
		source->creature->setSpawnTime(45);
		standard.selection.start();
		standard.selection.add(source);
		standard.selection.finish();
		open.copybuffer.copy(standard, 7);
	}
	open.copybuffer.paste(open.editor, target);
	CHECK_FALSE(open.map.getTile(target)->creature);
	CHECK(open.entriesAt(target).back() == monster("Rat", 45));
	if (target == kFree) {
		CHECK(open.spawnAt(target)->getSize() == 9);
		CHECK(open.map.spawns.size() == 2);
	}
	open.checkUndoAndRedo(before);
}

TEST_CASE("rotating_turns_the_npcs_of_a_spawn", "[spawn_home_edits]") {
	OpenMap open;
	const std::string before = open.saved();
	open.selectSpawn(kHome);
	CHECK(SelectionOperations::rotateSelection(open.editor, true));
	CHECK(open.entriesAt(kHome) == std::vector{monster("Rat", 60), monster("Rat", 60), npc("Sam", 60, EAST)});
	open.checkUndoAndRedo(before);
}

TEST_CASE("search_counts_every_entry", "[spawn_home_edits]") {
	OpenMap open;
	SearchQuery query;
	query.categories = SearchCategory::Creature;
	const auto groups = SearchEngine::Execute(open.map, query);
	REQUIRE(groups.size() == 2);
	CHECK(groups[0].name == "Rat");
	CHECK(groups[0].brush == &open.rat);
	REQUIRE(groups[0].children.size() == 2);
	CHECK(groups[0].children[0].position == kHome);
	CHECK(groups[0].children[0].subtitle == "Monster | Spawn: 60s");
	CHECK(groups[1].name == "Sam");
	REQUIRE(groups[1].children.size() == 1);
	CHECK(groups[1].children[0].subtitle == "NPC | Spawn: 60s | Dir: North");

	SearchQuery only_sam;
	only_sam.specific_creature_brush = &open.sam;
	CHECK(SearchEngine::Execute(open.map, only_sam).size() == 1);

	open.spawnAt(kHome)->setEntries({monster("Rat", 60), SpawnEntry{.kind = Kind::Raw, .raw_xml = "<!-- a -->"}});
	const MapStatistics statistics = MapStatisticsCollector::Collect(&open.map);
	CHECK(statistics.creature_count == 1);
	CHECK(statistics.spawn_count == 1);
}

TEST_CASE("validator_accepts_entries_at_their_spawn", "[spawn_home_edits]") {
	OpenMap open;
	CHECK(issuesOf(open.map).empty());
	// Only the tile of the creature counts, not the rest of a large radius.
	open.spawnAt(kHome)->setSize(65535);
	// The server places a creature in a protection zone when its home is in one.
	open.map.getTile(kHome)->setMapFlags(TILESTATE_PROTECTIONZONE);
	CHECK(issuesOf(open.map).empty());
}

TEST_CASE("validator_finds_and_removes_bad_entries", "[spawn_home_edits]") {
	using Type = EditorOperations::SpawnIssueType;
	OpenMap open;
	SpawnEntry sam_as_monster = monster("Sam", 60);
	open.spawnAt(kHome)->setEntries({monster("Rat", 0), monster("Rat", 60), monster("Nobody", 60), sam_as_monster});
	const std::string before = open.saved();
	auto issues = issuesOf(open.map);
	REQUIRE(issues.size() == 3);
	CHECK(issues[0].type == Type::InvalidSpawntime);
	CHECK(issues[1].type == Type::UnknownCreature);
	CHECK(issues[1].name == "Nobody");
	CHECK(issues[1].pos == kHome);
	CHECK(issues[2].type == Type::KindMismatch);

	SECTION("one") {
		CHECK(EditorOperations::SpawnValidator::RemoveIssue(open.editor, issues[1]));
		CHECK(open.entriesAt(kHome) == std::vector{monster("Rat", 0), monster("Rat", 60), sam_as_monster});
		open.checkUndoAndRedo(before);
		// The list is out of date now.
		CHECK_FALSE(EditorOperations::SpawnValidator::RemoveIssue(open.editor, issues[1]));
	}
	SECTION("all") {
		CHECK(EditorOperations::SpawnValidator::RemoveAllIssues(open.editor, issues) == 3);
		CHECK(open.entriesAt(kHome) == std::vector{monster("Rat", 60)});
		open.checkUndoAndRedo(before);
	}
}

TEST_CASE("validator_checks_the_tile_of_an_entry", "[spawn_home_edits]") {
	using Type = EditorOperations::SpawnIssueType;
	OpenMap open;
	open.spawnAt(kHome)->setEntries({monster("Rat", 60)});
	Tile& home = *open.map.getTile(kHome);
	SECTION("wall") {
		home.addItem(Item::Create(kWall));
		const auto issues = issuesOf(open.map);
		REQUIRE(issues.size() == 1);
		CHECK(issues[0].type == Type::BlockedTile);
	}
	SECTION("no ground") {
		home.ground.reset();
		const auto issues = issuesOf(open.map);
		REQUIRE(issues.size() == 1);
		CHECK(issues[0].type == Type::EmptyTile);
	}
}

TEST_CASE("npc_that_shares_the_name_of_a_monster_is_known", "[spawn_home_edits]") {
	OpenMap open;
	CHECK(g_creatures.knows("rat", false));
	CHECK_FALSE(g_creatures.knows("Rat", true));
	CHECK(g_creatures.brushOf("RAT", false) == &open.rat);
	CHECK(g_creatures.brushOf("Rat", true) == nullptr);
	CHECK(g_creatures.brushOf("Nobody", false) == nullptr);
	CHECK(BrushSelector::CreatureBrushOf(*open.map.getTile(kHome)) == &open.rat);
	CHECK(BrushSelector::CreatureBrushOf(*open.map.getTile(kFree)) == nullptr);
}

TEST_CASE("clicking_the_creature_selects_the_spawn", "[spawn_home_edits]") {
	OpenMap open;
	const auto pick = [&](const Position& position) { return SelectionPicker::Pick(open.editor, position, {}, SelectionMethod::Standard); };
	const bool show_spawns = GENERATE(true, false);
	const bool show_creatures = GENERATE(true, false);
	g_settings.setInteger(Config::SHOW_SPAWNS, show_spawns);
	g_settings.setInteger(Config::SHOW_CREATURES, show_creatures);
	const auto hit = pick(kHome);
	if (show_spawns || show_creatures) {
		CHECK(hit.kind == SelectionHitKind::Spawn);
		CHECK(hit.spawn == open.spawnAt(kHome));
	} else {
		CHECK(hit.kind == SelectionHitKind::Ground);
	}
	// Without a creature there is only the marker to click on.
	open.spawnAt(kHome)->setEntries({});
	CHECK((pick(kHome).kind == SelectionHitKind::Spawn) == show_spawns);
}

TEST_CASE("equal_neighbours_are_one_line", "[spawn_home_edits]") {
	const std::vector entries{monster("Rat", 60), monster("Rat", 60), npc("Sam", 60, 1), monster("Rat", 60), monster("Rat", 90)};
	const auto lines = SpawnHomeEdits::LinesOf(entries);
	const std::vector<SpawnHomeEdits::EntryLine>
		expected{{monster("Rat", 60), 2}, {npc("Sam", 60, 1), 1}, {monster("Rat", 60), 1}, {monster("Rat", 90), 1}};
	CHECK(lines == expected);
	CHECK(SpawnHomeEdits::EntriesOf(lines) == entries);
	CHECK(SpawnHomeEdits::LinesOf({}).empty());
}

TEST_CASE("standard_map_tools_stay_as_they_were", "[spawn_home_edits]") {
	OpenMap open(MapDialect::Standard);
	open.click(open.rat, kFree);
	const Tile& tile = *open.map.getTile(kFree);
	REQUIRE(tile.creature);
	REQUIRE(tile.spawn);
	CHECK(tile.spawn->getSize() == 1);
	CHECK(tile.spawn->getEntries().empty());
	// Clicking again replaces the creature.
	open.click(open.sam, kFree);
	CHECK(open.map.getTile(kFree)->creature->getName() == "Sam");
	open.click(open.sam, kFree, true);
	CHECK_FALSE(open.map.getTile(kFree)->creature);
	CHECK(open.map.getTile(kFree)->spawn);
	open.click(open.spawns, kOther);
	CHECK(open.spawnAt(kOther)->getSize() == 1);
}
