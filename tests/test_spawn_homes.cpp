#include "app/application.h"
#include "app/settings.h"
#include "brushes/creature/monster_brush.h"
#include "brushes/creature/npc_brush.h"
#include "brushes/spawn/spawn_brush.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/bulk_spawn_operations.h"
#include "editor/operations/selection_operations.h"
#include "editor/persistence/crash_marker.h"
#include "editor/persistence/editor_persistence.h"
#include "game/creature.h"
#include "game/creatures.h"
#include "game/house.h"
#include "game/materials.h"
#include "game/spawn.h"
#include "game/town.h"
#include "io/iomap_otbm.h"
#include "io/map_xml_io.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/map_region.h"
#include "map/tile.h"
#include "map/tile_operations.h"
#include "rendering/utilities/tile_describer.h"
#include "map_diff/map_xml_meaning.h"
#include "support/dialog_answers.h"
#include "support/real_files.h"
#include "support/spawn_sample.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <string_view>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;

namespace {

	constexpr uint16_t kGrass = 100;

	FileName fileName(const fs::path& path) {
		return FileName(wxString(path.wstring()));
	}

	void write(const fs::path& path, std::string_view content) {
		std::ofstream(path, std::ios::binary) << content;
	}

	std::string read(const fs::path& path) {
		std::ifstream file(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	}

	MapVersion versionOf(MapDialect dialect) {
		MapVersion version(MAP_OTBM_3, CLIENT_VERSION_800);
		version.items_major = 2;
		version.dialect = dialect;
		return version;
	}

	std::string spawnFile(std::string_view blocks) {
		return std::format("<?xml version=\"1.0\"?>\n<spawns>\n{}</spawns>\n", blocks);
	}

	constexpr std::string_view kTwoRats = R"(		<monster name="Rat" x="0" y="0" z="7" spawntime="60" />
		<monster name="Rat" x="1" y="-1" z="7" spawntime="60" />
)";

	std::string spawn(Position centre, int radius, std::string_view entries) {
		return std::format(
			"\t<spawn centerx=\"{}\" centery=\"{}\" centerz=\"{}\" radius=\"{}\">\n{}\t</spawn>\n",
			centre.x,
			centre.y,
			centre.z,
			radius,
			entries
		);
	}

	struct SpawnFixture {
		fs::path root = fs::temp_directory_path() / std::format("rme-spawn-homes-{}", CrashMarker::CurrentProcessId());

		SpawnFixture() {
			fs::remove_all(root);
			fs::create_directories(root);
			g_settings.setDefaults();
			g_settings.setInteger(Config::USE_AUTOMAGIC, 0);
			g_item_definitions.clear();
			g_creatures.clear();
			g_materials.clear();
			ResolvedItemDefinitionRow grass;
			grass.server_id = kGrass;
			grass.client_id = kGrass;
			grass.group = ITEM_GROUP_GROUND;
			g_item_definitions.append(std::move(grass));
			g_item_definitions.MajorVersion = 2;
			g_item_definitions.MinorVersion = 7;
		}
		~SpawnFixture() {
			g_materials.clear();
			g_creatures.clear();
			g_item_definitions.clear();
			std::error_code ec;
			fs::remove_all(root, ec);
		}
		SpawnFixture(const SpawnFixture&) = delete;
		SpawnFixture& operator=(const SpawnFixture&) = delete;

		bool load(Map& map, std::string_view text) const {
			write(root / "in.xml", text);
			map.setSpawnFilename("in.xml");
			return MapXMLIO::loadSpawns(map, fileName(root / "a.otbm"));
		}

		std::string save(Map& map) const {
			map.setSpawnFilename("out.xml");
			const auto saved = MapXMLIO::saveSpawns(map, fileName(root / "a.otbm"));
			INFO(saved.error_or(""));
			REQUIRE(saved);
			return read(root / "out.xml");
		}
	};

	/// A map in an editor, with grass on the tiles the tests use.
	struct OpenMap {
		SpawnFixture files;
		CopyBuffer copybuffer;
		Editor editor;
		Map& map = editor.map;

		explicit OpenMap(std::string_view spawns, MapDialect dialect = MapDialect::TfsRust) : editor(copybuffer, versionOf(dialect)) {
			for (const Position& position : {Position(100, 100, 7), Position(110, 100, 7), Position(120, 100, 7)}) {
				map.getOrCreateTile(position)->ground = Item::Create(kGrass);
			}
			REQUIRE(files.load(map, spawns));
		}

		void selectSpawn(const Position& position) {
			Tile* tile = map.getTile(position);
			REQUIRE(tile);
			REQUIRE(tile->spawn);
			editor.selection.start();
			editor.selection.clear();
			editor.selection.finish();
			editor.selection.start();
			editor.selection.add(tile, tile->spawn.get());
			editor.selection.finish();
			REQUIRE(editor.selection.size() == 1);
		}
	};

	size_t floorCount(const Map& map) {
		size_t floors = 0;
		map.visitLeaves(0, 0, MAP_MAX_WIDTH, MAP_MAX_HEIGHT, [&](const MapNode* node, int, int) {
			for (uint32_t z = 0; z < MAP_LAYERS; ++z) {
				floors += const_cast<MapNode*>(node)->hasFloor(z) ? 1 : 0;
			}
		});
		return floors;
	}

	constexpr uint16_t kChest = 200;

	std::string houseFile(std::string_view rows) {
		return std::format("<?xml version=\"1.0\"?>\n<houses>\n{}</houses>\n", rows);
	}

	/// A map file with five tiles of house 1 and two of house 2. Its header names a house file that does not exist.
	struct HouseFixture {
		SpawnFixture files;
		MapVersion version;
		fs::path map_file = files.root / "forgotten.otbm";

		explicit HouseFixture(MapDialect dialect = MapDialect::TfsRust) : version(versionOf(dialect)) {
			ResolvedItemDefinitionRow chest;
			chest.server_id = kChest;
			chest.client_id = kChest;
			chest.flags = flagMask(ItemFlag::Unpassable);
			g_item_definitions.append(std::move(chest));

			Map map;
			map.convert(version);
			for (int x = 0; x < 7; ++x) {
				Tile* tile = map.getOrCreateTile(Position(100 + x, 100, 7));
				tile->ground = Item::Create(kGrass);
				tile->setHouseID(x < 5 ? 1 : 2);
			}
			// Where the houses are entered.
			map.getOrCreateTile(Position(100, 101, 7))->ground = Item::Create(kGrass);
			map.setHouseFilename("forgotten-house.xml");
			map.setSpawnFilename("spawns.xml");
			IOMapOTBM writer(version);
			REQUIRE(writer.saveMap(map, fileName(map_file)));
			fs::remove(files.root / "forgotten-house.xml");
		}

		std::unique_ptr<Map> load() const {
			auto map = std::make_unique<Map>();
			map->convert(version);
			IOMapOTBM reader(version);
			INFO(reader.getError().utf8_string());
			REQUIRE(reader.loadMap(*map, fileName(map_file)));
			return map;
		}

		std::unique_ptr<Map> load(std::string_view rows) const {
			write(files.root / "forgotten-houses.xml", houseFile(rows));
			return load();
		}

		std::string save(Map& map) const {
			IOMapOTBM writer(version);
			REQUIRE(writer.saveMap(map, fileName(map_file)));
			return read(files.root / map.getHouseFilename());
		}

		std::set<std::string> names() const {
			std::set<std::string> names;
			for (const auto& entry : fs::directory_iterator(files.root)) {
				names.insert(entry.path().filename().string());
			}
			return names;
		}
	};

	/// A map opened in an editor, into which its own file is imported.
	struct ImportedHouses {
		const HouseFixture& fixture;
		CopyBuffer copybuffer;
		Editor editor;

		ImportedHouses(const HouseFixture& fixture, std::string_view rows) : fixture(fixture), editor(copybuffer, fixture.version) {
			write(fixture.files.root / "forgotten-houses.xml", houseFile(rows));
			IOMapOTBM reader(fixture.version);
			REQUIRE(reader.loadMap(editor.map, fileName(fixture.map_file)));
		}

		/// Returns the house file after the import.
		std::string run(int offset, ImportType houses) {
			DialogAnswers dialogs(wxID_OK);
			// The list of warnings needs a screen.
			g_settings.setInteger(Config::SHOW_LOAD_WARNINGS_DIALOG, 0);
			REQUIRE(EditorPersistence::importMap(editor, fileName(fixture.map_file), offset, 0, houses, IMPORT_DONT, false));
			return fixture.save(editor.map);
		}
	};

	constexpr std::string_view kCastle
		= "\t<house name=\"Castle\" houseid=\"1\" entryx=\"100\" entryy=\"101\" entryz=\"7\" rent=\"19210\" townid=\"3\" size=\"687\" />\n";
	constexpr std::string_view kCottage
		= "\t<house name=\"Cottage\" houseid=\"2\" entryx=\"100\" entryy=\"101\" entryz=\"7\" rent=\"5\" townid=\"3\" size=\"9\" />\n";
	constexpr std::string_view kEmptyHouse
		= "\t<house name=\"Nowhere\" houseid=\"3\" entryx=\"900\" entryy=\"900\" entryz=\"6\" rent=\"5\" townid=\"3\" size=\"84\" />\n";

} // namespace

TEST_CASE("spawn_file_comes_back_through_the_map", "[spawn_homes]") {
	const std::string text = rme::test::SpawnSample();
	OpenMap open(text);
	CHECK(open.map.spawns.size() == 5);
	for (TileLocation& location : open.map.tiles()) {
		CHECK_FALSE(location.get()->creature);
	}
	CHECK(open.files.save(open.map) == text);
	// Only the parts that are invisible in the editor are worth a word.
	REQUIRE(open.map.getWarnings().size() == 1);
	CHECK_THAT(open.map.getWarnings()[0], ContainsSubstring("as they are: 3"));
}

TEST_CASE("missing_radius_ends_when_one_is_set", "[spawn_homes]") {
	OpenMap open(spawnFile("\t<spawn centerx=\"100\" centery=\"100\" centerz=\"7\" />\n"));
	REQUIRE(open.map.spawns.size() == 1);
	Spawn& spawn = *open.map.getTile(100, 100, 7)->spawn;
	CHECK_FALSE(spawn.getRadius());
	CHECK(spawn.getSize() == 0);
	spawn.setSize(4);
	CHECK(open.files.save(open.map).contains("radius=\"4\""));
}

TEST_CASE("spawns_with_one_centre_are_joined", "[spawn_homes]") {
	const Position centre(100, 100, 7);
	const std::string bats = "\t\t<monster name=\"Bat\" x=\"0\" y=\"0\" />\n";
	OpenMap open(spawnFile(
		spawn(centre, 5, kTwoRats) + spawn(Position(1, 1, 7), 1, "") + "\t<spawn centerx=\"100\" centery=\"100\" centerz=\"7\">\n" + bats
		+ "\t</spawn>\n" + spawn(centre, 9, bats)
	));
	const std::string joined = spawnFile(
		spawn(centre, 9, std::string(kTwoRats) + bats + bats) + "\t<spawn centerx=\"1\" centery=\"1\" centerz=\"7\" radius=\"1\" />\n"
	);
	CHECK(open.files.save(open.map) == joined);
	CHECK(open.map.getTile(centre)->spawn->getLabel() == "Rat x2, Bat x2");
	REQUIRE(open.map.getWarnings().size() == 2);
	CHECK_THAT(open.map.getWarnings()[0], ContainsSubstring("100, 100, 7"));
}

TEST_CASE("spawn_is_described_with_its_creatures", "[spawn_homes]") {
	const Position centre(100, 100, 7);
	const auto valkyrie = [](std::string_view time) { return std::format("\t\t<monster name=\"Valkyrie\" x=\"0\" y=\"0\"{} />\n", time); };
	const std::string slow = valkyrie(" spawntime=\"600\"");
	const auto described = [&](std::string_view entries, bool spawns = true, bool creatures = true) {
		OpenMap open(spawnFile(spawn(centre, 50, entries)));
		return TileDescriber::GetDescription(open.map.getTile(centre), spawns, creatures, MapDialect::TfsRust);
	};
	CHECK(described(slow + slow) == "Valkyrie x2, 600 s, radius 50");
	CHECK(described(slow + valkyrie(" spawntime=\"400\"")) == "Valkyrie x2, 400 to 600 s, radius 50");
	// The time of the server when the file gives none.
	CHECK(described(valkyrie("")) == "Valkyrie, 60 s, radius 50");
	CHECK(described("") == "Spawn, radius 50");
	CHECK(described("\t\t<!-- note -->\n") == "Spawn, radius 50");
	CHECK(described(slow, false) == "Valkyrie, 600 s");
	CHECK(described(slow, true, false) == "Spawn, radius 50");
	CHECK(described(slow, false, false).starts_with("Item "));

	OpenMap bare(spawnFile("\t<spawn centerx=\"100\" centery=\"100\" centerz=\"7\">\n" + slow + "\t</spawn>\n"));
	CHECK(TileDescriber::GetDescription(bare.map.getTile(centre), true, true, MapDialect::TfsRust) == "Valkyrie, 600 s");
}

TEST_CASE("standard_spawn_is_described_as_before", "[spawn_homes]") {
	const Position centre(100, 100, 7);
	OpenMap open(spawnFile(spawn(centre, 3, kTwoRats)), MapDialect::Standard);
	CHECK(TileDescriber::GetDescription(open.map.getTile(centre), true, true, MapDialect::Standard) == "Spawn radius: 3");
}

TEST_CASE("npc_with_the_name_of_a_monster_has_its_own_look", "[creatures]") {
	const SpawnFixture files;
	write(files.root / "creatures.xml", R"(<creatures>
	<creature name="cobra" type="monster" lookitem="81" />
	<creature name="Sam" type="npc" lookitem="131" />
	<creature name="Cobra" type="npc" lookitem="2051" />
</creatures>)");
	wxString error;
	std::vector<std::string> warnings;
	REQUIRE(g_creatures.loadFromXML(fileName(files.root / "creatures.xml"), true, error, warnings));
	CHECK(warnings.empty());
	CHECK(g_creatures.lookOf("COBRA", false).lookItem == 81);
	CHECK(g_creatures.lookOf("cobra", true).lookItem == 2051);
	CHECK(g_creatures.lookOf("sam", true).lookItem == 131);
	CHECK(g_creatures.lookOf("Nobody", false).lookType == DEFAULT_UNKNOWN_CREATURE_OUTFIT.lookType);
	CHECK_FALSE(g_creatures["Cobra"]->isNpc);

	g_creatures.clear(true);
	CHECK(g_creatures.lookOf("cobra", true).lookItem == 0);
}

TEST_CASE("unknown_spawn_file_is_not_loaded", "[spawn_homes]") {
	SpawnFixture files;
	Map map;
	map.convert(versionOf(MapDialect::TfsRust));
	CHECK_FALSE(files.load(map, "<monsters />"));
	REQUIRE(map.getWarnings().size() == 1);
	CHECK_THAT(map.getWarnings()[0], ContainsSubstring("<spawns>"));
}

TEST_CASE("loading_radius_5000_touches_no_tiles", "[spawn_homes]") {
	SpawnFixture files;
	Map map;
	map.convert(versionOf(MapDialect::TfsRust));
	map.getOrCreateTile(Position(30000, 30000, 7))->ground = Item::Create(kGrass);
	const uint64_t tiles = map.getTileCount();
	const size_t floors = floorCount(map);
	REQUIRE(floors == 1);

	REQUIRE(files.load(map, spawnFile(spawn(Position(30000, 30000, 7), 5000, kTwoRats))));
	CHECK(map.getTileCount() == tiles);
	CHECK(floorCount(map) == floors);
	map.removeSpawn(Position(30000, 30000, 7));
	CHECK(map.spawns.empty());
	CHECK(floorCount(map) == floors);
}

TEST_CASE("move_copy_paste_undo_keep_entries", "[spawn_homes]") {
	const Position from(100, 100, 7);
	const Position to(110, 100, 7);
	const std::string before = spawnFile(spawn(from, 50, kTwoRats));
	const std::string after = spawnFile(spawn(to, 50, kTwoRats));
	OpenMap open(before);
	Editor& editor = open.editor;
	const auto saved = [&] { return open.files.save(open.map); };
	open.selectSpawn(from);

	SECTION("move") {
		SelectionOperations::moveSelection(editor, from - to);
		CHECK(saved() == after);
		editor.actionQueue->undo();
		CHECK(saved() == before);
		editor.actionQueue->redo();
		CHECK(saved() == after);
	}
	SECTION("move to another floor") {
		SelectionOperations::moveSelection(editor, Position(0, 0, 1));
		CHECK(saved() == R"(<?xml version="1.0"?>
<spawns>
	<spawn centerx="100" centery="100" centerz="6" radius="50">
		<monster name="Rat" x="0" y="0" z="6" spawntime="60" />
		<monster name="Rat" x="1" y="-1" z="6" spawntime="60" />
	</spawn>
</spawns>
)");
	}
	SECTION("copy and paste") {
		open.copybuffer.copy(editor, 7);
		open.copybuffer.paste(editor, to);
		CHECK(saved() == spawnFile(spawn(from, 50, kTwoRats) + spawn(to, 50, kTwoRats)));
		editor.actionQueue->undo();
		CHECK(saved() == before);
	}
	SECTION("cut and paste") {
		open.copybuffer.cut(editor, 7);
		CHECK(saved() == "<?xml version=\"1.0\"?>\n<spawns />\n");
		open.copybuffer.paste(editor, to);
		CHECK(saved() == after);
		editor.actionQueue->undo();
		editor.actionQueue->undo();
		CHECK(saved() == before);
	}
	SECTION("delete") {
		SelectionOperations::destroySelection(editor);
		CHECK(open.map.spawns.empty());
		editor.actionQueue->undo();
		CHECK(saved() == before);
	}
}

TEST_CASE("paste_onto_spawn_joins_entries", "[spawn_homes]") {
	const Position from(100, 100, 7);
	const Position to(110, 100, 7);
	const std::string bat = "\t\t<npc name=\"Sam\" x=\"0\" y=\"0\" direction=\"3\" />\n";
	const std::string before = spawnFile(spawn(from, 5, kTwoRats) + spawn(to, 50, bat));
	OpenMap open(before);
	open.selectSpawn(from);
	const bool moved = GENERATE(false, true);
	if (moved) {
		SelectionOperations::moveSelection(open.editor, from - to);
	} else {
		open.copybuffer.copy(open.editor, 7);
		open.copybuffer.paste(open.editor, to);
	}
	const std::string joined = spawn(to, 50, bat + std::string(kTwoRats));
	// The joined spawn takes the earlier place in the file.
	CHECK(open.files.save(open.map) == spawnFile(moved ? joined : spawn(from, 5, kTwoRats) + joined));
	open.editor.actionQueue->undo();
	CHECK(open.files.save(open.map) == before);
}

TEST_CASE("import_joins_spawns", "[spawn_homes]") {
	const Position both(100, 100, 7);
	const Position own(110, 100, 7);
	const Position imported(120, 100, 7);
	const std::string bat = "\t\t<monster name=\"Bat\" x=\"0\" y=\"0\" />\n";
	OpenMap other(spawnFile(spawn(both, 9, bat) + spawn(imported, 3, bat) + "\t<tvpspawn centerx=\"5\" />\n"));
	const FileName file = fileName(other.files.root / "a.otbm");
	other.map.setSpawnFilename("a-spawn.xml");
	IOMapOTBM writer(other.map.getVersion());
	REQUIRE(writer.saveMap(other.map, file));

	CopyBuffer copybuffer;
	Editor editor(copybuffer, versionOf(MapDialect::TfsRust));
	for (const Position& position : {both, own}) {
		editor.map.getOrCreateTile(position)->ground = Item::Create(kGrass);
	}
	const std::string before = spawn(both, 5, kTwoRats) + spawn(own, 7, kTwoRats);
	REQUIRE(other.files.load(editor.map, spawnFile(before)));

	DialogAnswers dialogs(wxID_OK);
	// The list of warnings needs a screen.
	g_settings.setInteger(Config::SHOW_LOAD_WARNINGS_DIALOG, 0);
	const ImportType type = GENERATE(IMPORT_MERGE, IMPORT_DONT);
	REQUIRE(EditorPersistence::importMap(editor, file, 0, 0, IMPORT_DONT, type, false));
	const std::string joined = spawn(both, 9, std::string(kTwoRats) + bat) + spawn(own, 7, kTwoRats) + spawn(imported, 3, bat);
	CHECK(other.files.save(editor.map) == spawnFile(type == IMPORT_DONT ? before : joined));
	CHECK(dialogs.messages.back().contains("not imported: 1") == (type != IMPORT_DONT));
}

TEST_CASE("old_spawn_tools_leave_radius_alone", "[spawn_homes]") {
	const Position home(100, 100, 7);
	const Position free(110, 100, 7);
	const std::string before = spawnFile(spawn(home, 50, kTwoRats));
	OpenMap open(before);
	Map& map = open.map;
	open.selectSpawn(home);

	CHECK(EditorOperations::ApplyBulkSpawnSize(open.editor, 4, 30) == 0);
	CHECK(EditorOperations::ApplyBulkMonsterSpawnTimer(open.editor, 4) == 0);

	int size = 3;
	SpawnBrush spawn_brush;
	CHECK_FALSE(spawn_brush.canDraw(&map, free));
	spawn_brush.draw(&map, map.getTile(free), &size);
	CHECK_FALSE(map.getTile(free)->spawn);

	MonsterBrush monster(g_creatures.addCreatureType("Rat", false, Outfit{}));
	NpcBrush npc(g_creatures.addCreatureType("Sam", true, Outfit{}));
	for (CreatureBrush* brush : std::initializer_list<CreatureBrush*>{&monster, &npc}) {
		for (const Position& position : {home, free}) {
			CHECK(brush->checkPlacement(&map, position) == CreaturePlacement::Result::SpawnsLocked);
			brush->draw(&map, map.getTile(position), &size);
			CHECK_FALSE(map.getTile(position)->creature);
		}
	}
	CHECK(open.files.save(map) == before);
}

TEST_CASE("leftover_creature_stops_save", "[spawn_homes]") {
	OpenMap open(spawnFile(spawn(Position(100, 100, 7), 5, kTwoRats)));
	Map& map = open.map;
	map.setSpawnFilename("out.xml");
	const FileName file = fileName(open.files.root / "a.otbm");
	const auto refusal = [&] {
		IOMapOTBM writer(map.getVersion());
		CHECK_FALSE(writer.saveMap(map, file));
		CHECK_FALSE(fs::exists(open.files.root / "out.xml"));
		return writer.getError().utf8_string();
	};

	SECTION("a creature on a tile") {
		map.getTile(110, 100, 7)->creature = std::make_unique<Creature>(g_creatures.addCreatureType("Rat", false, Outfit{}));
		CHECK_THAT(refusal(), ContainsSubstring("110, 100, 7"));
	}
	SECTION("a spawn the map does not list") {
		map.getTile(120, 100, 7)->spawn = std::make_unique<Spawn>(5);
		CHECK_THAT(refusal(), ContainsSubstring("120, 100, 7"));
	}
	SECTION("a part that is no XML") {
		map.spawn_raw_blocks.push_back({.xml = "<broken"});
		CHECK_THAT(refusal(), ContainsSubstring("3 of 4"));
	}
}

TEST_CASE("only_standard_maps_ask_for_creature_files", "[creatures]") {
	const SpawnFixture fixture;
	g_creatures.addCreatureType("Rat", false, Outfit{});
	CHECK_FALSE(g_creatures.canImportMissing(MapDialect::Standard));

	g_creatures.addMissingCreatureType("Sam", true);
	CHECK(g_creatures.canImportMissing(MapDialect::Standard));
	CHECK_FALSE(g_creatures.canImportMissing(MapDialect::TfsRust));
}

TEST_CASE("standard_map_spawns_unchanged", "[spawn_homes]") {
	const Position centre(100, 100, 7);
	OpenMap open(
		spawnFile(
			"\t<!-- gone -->\n" + spawn(centre, 0, kTwoRats) + spawn(centre, 3, kTwoRats) + spawn(Position(110, 100, 7), 50, "")
			+ "\t<tvpspawn centerx=\"5\" />\n"
		),
		MapDialect::Standard
	);
	const Spawn& spawn_there = *open.map.getTile(centre)->spawn;
	CHECK(spawn_there.getEntries().empty());
	CHECK(open.map.getTile(centre)->creature);
	CHECK(open.map.getTileL(Position(103, 103, 7))->getSpawnCount() == 2);
	CHECK(open.map.getWarnings().empty());
	CHECK(open.files.save(open.map) == R"(<?xml version="1.0"?>
<spawns>
	<spawn centerx="100" centery="100" centerz="7" radius="3">
		<monster name="Rat" x="0" y="0" spawntime="60" direction="2" />
	</spawn>
	<spawn centerx="110" centery="100" centerz="7" radius="50" />
</spawns>
)");

	// A spawn that is pasted takes the place of the old one.
	open.selectSpawn(centre);
	SelectionOperations::moveSelection(open.editor, centre - Position(110, 100, 7));
	CHECK(open.map.getTile(110, 100, 7)->spawn->getSize() == 3);
	CHECK(EditorOperations::ApplyBulkSpawnSize(open.editor, 4, 30) == 1);
}

TEST_CASE("houses_load_from_plural_file", "[houses]") {
	const HouseFixture fixture;
	const std::string rows = std::string(kCastle) + std::string(kCottage);
	{
		const auto map = fixture.load(rows);
		CHECK(map->getWarnings().empty());
		CHECK(map->getHouseFilename() == "forgotten-houses.xml");
		const House* castle = map->houses.getHouse(1);
		REQUIRE(castle);
		CHECK(castle->name == "Castle");
		CHECK(castle->rent == 19210);
		CHECK(castle->townid == 3);
		CHECK(castle->getExit() == Position(100, 101, 7));
		CHECK(fixture.save(*map) == houseFile(rows));
	}
	CHECK(fixture.names() == std::set<std::string>{"forgotten.otbm", "forgotten-houses.xml", "spawns.xml"});
	CHECK(read(fixture.map_file).contains("forgotten-houses.xml"));
	CHECK_FALSE(read(fixture.map_file).contains("forgotten-house.xml"));
	CHECK(fixture.load()->houses.getHouse(1)->name == "Castle");
}

TEST_CASE("house_file_in_another_folder_stops_saves", "[houses]") {
	const HouseFixture fixture;
	{
		const auto map = fixture.load("");
		map->setHouseFilename("sub/h.xml");
		IOMapOTBM writer(fixture.version);
		REQUIRE(writer.saveMap(*map, fileName(fixture.map_file)));
	}
	for (const char* name : {"forgotten-houses.xml", "h.xml"}) {
		fs::remove(fixture.files.root / name);
	}
	fs::create_directories(fixture.files.root / "sub");
	write(fixture.files.root / "sub" / "h.xml", houseFile(kCastle));
	const auto map = fixture.load();
	const auto houses = std::ranges::find(map->companions, "houses", &CompanionFile::label);
	REQUIRE(houses != map->companions.end());
	CHECK(houses->state == CompanionState::Unreadable);
}

TEST_CASE("server_files_are_read_as_utf8", "[houses]") {
	const HouseFixture fixture;
	// The server does not look at the encoding the file claims.
	constexpr std::string_view kDeclaration = R"(<?xml version="1.0" encoding="ISO-8859-1"?>)";
	const bool is_utf8 = GENERATE(true, false);
	const std::string name = is_utf8 ? "S\xC3\xA3o" : "S\xE3o";
	const std::string spawns = std::format(
		R"({}<spawns><spawn centerx="100" centery="100" centerz="7" radius="1"><monster name="{}" x="0" y="0" z="7"/></spawn></spawns>)",
		kDeclaration,
		name
	);
	const std::string houses = std::format(R"({}<houses><house name="{}" houseid="1"/></houses>)", kDeclaration, name);
	write(fixture.files.root / "forgotten-spawn.xml", spawns);
	write(fixture.files.root / "forgotten-houses.xml", houses);

	const auto map = fixture.load();
	for (const char* label : {"spawns", "houses"}) {
		INFO(label);
		const auto file = std::ranges::find(map->companions, label, &CompanionFile::label);
		REQUIRE(file != map->companions.end());
		CHECK((file->state == CompanionState::Loaded) == is_utf8);
	}
	CHECK(
		std::ranges::count_if(map->getWarnings(), [](const std::string& text) { return text.contains("not UTF-8"); }) == (is_utf8 ? 0 : 2)
	);
	if (is_utf8) {
		CHECK(fixture.save(*map).contains("name=\"S\xC3\xA3o\""));
		CHECK(read(fixture.files.root / "forgotten-spawn.xml").contains("name=\"S\xC3\xA3o\""));
	}
}

TEST_CASE("house_file_round_trip", "[houses]") {
	const HouseFixture fixture;
	const std::string text = std::string(R"(<?xml version="1.0" encoding="UTF-8"?>
<!-- Made by hand -->
<houses version="2">
	<house name="Never used" houseid="1" townid="9" />
)") + std::string(kEmptyHouse)
		+ R"(	<!-- No town -->
	<house paint="red" name="Tom &amp; &quot;Jo&quot;" houseid="1" entryx="100" entryy="101" entryz="7" rent="5" size="687" note="sold" />
	<house houseid="2" entryx="7" entryy="0" entryz="99" rent="many" guildhall="0" townid="3" size="0">
		<door id="1" />
	</house>
	<house name="Merchants Guild" houseid="4" />
	<house name="Halfway" houseid="6" guildhall=" True " />
	<house name="Guild Ruins" houseid="7" guildhall=" 0 " />
	<house name="Lost" />
	<shed houseid="5" />
</houses>
)";
	write(fixture.files.root / "forgotten-houses.xml", text);
	const auto map = fixture.load();
	const House* tom = map->houses.getHouse(1);
	REQUIRE(tom);
	CHECK(tom->name == "Tom & \"Jo\"");
	CHECK(tom->townid == 0);
	REQUIRE(map->houses.getHouse(3));
	CHECK(map->houses.getHouse(3)->name == "Nowhere");
	CHECK(map->houses.getHouse(4)->guildhall);
	CHECK_FALSE(map->houses.getHouse(2)->guildhall);
	CHECK(map->houses.getHouse(6)->guildhall);
	CHECK_FALSE(map->houses.getHouse(7)->guildhall);

	const std::string saved = fixture.save(*map);
	CHECK(saved == text);
	const auto differences = rme::map_diff::CompareHouseXml(text, saved);
	REQUIRE(differences);
	CHECK(differences->empty());
}

TEST_CASE("houses_without_a_row_get_none", "[houses]") {
	const HouseFixture fixture;
	const auto map = fixture.load(kCastle);
	REQUIRE(map->houses.getHouse(2));
	CHECK(fixture.save(*map) == houseFile(kCastle));
	map->houses.getHouse(2)->setExit(Position(100, 101, 7));
	CHECK(fixture.save(*map).contains("houseid=\"2\" entryx=\"100\""));
}

TEST_CASE("furniture_does_not_change_house_size", "[houses]") {
	const HouseFixture fixture;
	const auto map = fixture.load(kCastle);
	House* castle = map->houses.getHouse(1);
	REQUIRE(castle);
	Tile* tile = map->getTile(102, 100, 7);
	REQUIRE(tile);
	const size_t walkable = castle->size();
	tile->addItem(Item::Create(kChest));
	TileOperations::update(tile);
	REQUIRE(castle->size() == walkable - 1);
	CHECK(fixture.save(*map) == houseFile(kCastle));

	castle->removeTile(tile);
	CHECK(fixture.save(*map).contains("size=\"686\""));
	castle->addTile(tile);
	CHECK(fixture.save(*map) == houseFile(kCastle));
}

TEST_CASE("changed_house_changes_only_its_values", "[houses]") {
	const HouseFixture fixture;
	const std::string before = "\t<house note=\"x\" name=\"Guild One\" houseid=\"1\" rent=\"07\" size=\"687\" />\n";
	const auto map = fixture.load(before + std::string(kCottage) + std::string(kEmptyHouse));
	House* guild = map->houses.getHouse(1);
	REQUIRE(guild);
	const std::string rest = std::string(kCottage) + std::string(kEmptyHouse);

	SECTION("a new name") {
		// The server takes a house for a guildhall by its name.
		guild->setDetails("Tower", 7, true, 0);
		CHECK(
			fixture.save(*map)
			== houseFile("\t<house note=\"x\" name=\"Tower\" houseid=\"1\" rent=\"07\" size=\"687\" guildhall=\"true\" />\n" + rest)
		);
	}
	SECTION("no guildhall") {
		guild->setDetails("Guild One", 8, false, 0);
		CHECK(
			fixture.save(*map)
			== houseFile("\t<house note=\"x\" name=\"Guild One\" houseid=\"1\" rent=\"8\" size=\"687\" guildhall=\"false\" />\n" + rest)
		);
	}
	SECTION("a new number") {
		map->convertHouseTiles(1, 9);
		map->houses.changeId(guild, 9);
		CHECK(fixture.save(*map) == houseFile("\t<house note=\"x\" name=\"Guild One\" houseid=\"9\" rent=\"07\" size=\"687\" />\n" + rest));
	}
	SECTION("removed") {
		map->houses.removeHouse(guild);
		CHECK(fixture.save(*map) == houseFile(rest));
	}
	SECTION("replaced by a new house") {
		map->houses.removeHouse(guild);
		auto added = std::make_unique<House>(*map);
		added->setID(1);
		added->name = "New";
		REQUIRE(map->houses.addHouse(std::move(added)));
		map->houses.getHouse(1)->addTile(map->getTile(100, 100, 7));
		CHECK(
			fixture.save(*map)
			== houseFile(
				rest + "\t<house name=\"New\" houseid=\"1\" entryx=\"0\" entryy=\"0\" entryz=\"0\" rent=\"0\" townid=\"0\" size=\"1\" />\n"
			)
		);
	}
}

TEST_CASE("imported_houses_keep_size_and_exit", "[houses]") {
	const HouseFixture fixture;
	ImportedHouses open(fixture, std::string(kCastle));
	const auto tileCount = [&](uint32_t id) {
		const House* house = open.editor.map.houses.getHouse(id);
		return house ? house->getTiles().size() : 0;
	};

	SECTION("as houses of their own") {
		const std::string saved = open.run(50, IMPORT_INSERT);
		CHECK(saved.starts_with("<?xml version=\"1.0\"?>\n<houses>\n" + std::string(kCastle)));
		CHECK(saved.contains(
			"<house name=\"Castle\" houseid=\"3\" entryx=\"150\" entryy=\"101\" entryz=\"7\" rent=\"19210\" townid=\"0\" size=\"687\" />"
		));
		// House 2 has neither a row nor an exit.
		CHECK_FALSE(saved.contains("houseid=\"4\""));
		CHECK(open.editor.map.houses.getHouse(4)->getExit() == Position());
		CHECK(tileCount(4) == 2);
	}
	SECTION("without the houses") {
		(void)open.run(50, IMPORT_DONT);
		CHECK(open.editor.map.getTile(150, 100, 7)->getHouseID() == 0);
		CHECK(open.editor.map.getTile(100, 100, 7)->getHouseID() == 1);
		CHECK(tileCount(1) == 5);
	}
	SECTION("with an exit outside the map") {
		(void)open.run(-101, IMPORT_INSERT);
		CHECK(open.editor.map.houses.getHouse(3)->getExit() == Position());
	}
	SECTION("in the same place") {
		(void)open.run(0, IMPORT_INSERT);
		const HouseExitList* exits = open.editor.map.getTile(100, 101, 7)->getLocation()->getHouseExits();
		REQUIRE(exits);
		CHECK(std::ranges::find(*exits, 3) != exits->end());
	}
	SECTION("over the tiles of the same houses") {
		const std::string saved = open.run(1, IMPORT_INSERT);
		// Four of the five tiles now belong to the copy.
		CHECK(saved.contains("houseid=\"1\" entryx=\"100\" entryy=\"101\" entryz=\"7\" rent=\"19210\" townid=\"3\" size=\"683\""));
		CHECK(saved.contains("houseid=\"3\" entryx=\"101\" entryy=\"101\" entryz=\"7\" rent=\"19210\" townid=\"0\" size=\"687\""));
		CHECK(tileCount(1) == 1);
		CHECK(tileCount(2) == 0);
		CHECK(tileCount(3) == 5);
		CHECK(tileCount(4) == 2);
	}
	SECTION("merged beside the old tiles") {
		const std::string saved = open.run(50, IMPORT_MERGE);
		CHECK(saved.contains("houseid=\"1\" entryx=\"150\" entryy=\"101\" entryz=\"7\" rent=\"19210\" townid=\"3\" size=\"692\""));
		CHECK_FALSE(saved.contains("houseid=\"2\""));
		CHECK(tileCount(1) == 10);
	}
	SECTION("merged over the old tiles") {
		const std::string saved = open.run(1, IMPORT_MERGE);
		CHECK(saved.contains("size=\"688\""));
		CHECK(tileCount(1) == 6);
		CHECK(tileCount(2) == 2);
	}
	SECTION("merged into a house with an exit") {
		House* cottage = open.editor.map.houses.getHouse(2);
		REQUIRE(cottage);
		cottage->setExit(Position(100, 101, 7));
		const auto type = GENERATE(IMPORT_MERGE, IMPORT_SMART_MERGE);
		(void)open.run(50, type);
		CHECK(cottage->getExit() == Position(100, 101, 7));
		CHECK(tileCount(2) == 4);
	}
	SECTION("smart merge without such a house") {
		open.editor.map.houses.removeHouse(open.editor.map.houses.getHouse(2));
		(void)open.run(50, IMPORT_SMART_MERGE);
		REQUIRE(tileCount(2) == 2);
		CHECK(open.editor.map.houses.getHouse(2)->getTiles().front().x >= 150);
	}
}

TEST_CASE("import_into_a_standard_map_takes_no_foreign_house", "[houses]") {
	const HouseFixture fixture(MapDialect::Standard);
	ImportedHouses open(fixture, "");
	Map& map = open.editor.map;
	REQUIRE(map.houses.getHouse(1));
	// Only the map that is imported has an entrance.
	write(fixture.files.root / "forgotten-house.xml", houseFile(kCastle));

	SECTION("without the houses") {
		(void)open.run(50, IMPORT_DONT);
		CHECK(map.getTile(150, 100, 7)->getHouseID() == 0);
		CHECK(map.houses.getHouse(1)->getTiles().size() == 5);
	}
	SECTION("with an exit outside the map") {
		(void)open.run(-101, IMPORT_INSERT);
		REQUIRE(map.houses.getHouse(3));
		CHECK(map.houses.getHouse(3)->getExit() == Position());
	}
	SECTION("in the same place") {
		(void)open.run(0, IMPORT_INSERT);
		const HouseExitList* exits = map.getTile(100, 101, 7)->getLocation()->getHouseExits();
		REQUIRE(exits);
		CHECK(std::ranges::find(*exits, 3) != exits->end());
	}
}

TEST_CASE("places_on_floors_that_do_not_exist_are_left_out", "[map_xml]") {
	const SpawnFixture files;
	Map map;
	map.convert(versionOf(MapDialect::Standard));
	const int floor = GENERATE(-1, 16, 200, 1000000);
	const Position centre(100, 100, 7);
	pugi::xml_document doc;
	const auto parse = [&doc](const std::string& text) { REQUIRE(doc.load_buffer(text.data(), text.size())); };
	const auto warned = [&] {
		REQUIRE(map.getWarnings().size() == 1);
		CHECK_THAT(map.getWarnings()[0], ContainsSubstring(std::format("{}", floor)));
	};

	SECTION("spawn") {
		const auto [root, tag] = GENERATE(table<std::string, std::string>({{"spawns", "spawn"}, {"monsters", "monster"}, {"npcs", "npc"}}));
		parse(
			std::format(
				R"(<{0}><{1} centerx="100" centery="100" centerz="{2}" radius="3"/><{1} centerx="100" centery="100" centerz="7" radius="3"/></{0}>)",
				root,
				tag,
				floor
			)
		);
		REQUIRE(MapXMLIO::loadSpawns(map, doc));
		CHECK(map.spawns.size() == 1);
		CHECK(map.getTileCount() == 1);
		warned();
	}
	SECTION("creature") {
		parse(
			std::format(
				R"(<spawns><spawn centerx="100" centery="100" centerz="7" radius="3"><monster name="Rat" x="1" y="0" z="{}"/><npc name="Sam" x="0" y="0"/></spawn></spawns>)",
				floor
			)
		);
		REQUIRE(MapXMLIO::loadSpawns(map, doc));
		CHECK(map.getTile(centre)->creature);
		CHECK(map.getTileCount() == 1);
		warned();
	}
	SECTION("house entrance") {
		auto house = std::make_unique<House>(map);
		house->setID(1);
		REQUIRE(map.houses.addHouse(std::move(house)));
		parse(
			std::format(R"(<houses><house name="Castle" houseid="1" entryx="100" entryy="100" entryz="{}" townid="3"/></houses>)", floor)
		);
		REQUIRE(MapXMLIO::loadHouses(map, doc));
		CHECK(map.houses.getHouse(1)->name == "Castle");
		CHECK(map.houses.getHouse(1)->getExit() == Position());
		CHECK(map.getTileCount() == 0);
		warned();
	}
	SECTION("waypoint") {
		parse(
			std::format(
				R"(<waypoints><waypoint name="Deep" x="100" y="100" z="{}"/><waypoint name="Town" x="100" y="100" z="7"/></waypoints>)",
				floor
			)
		);
		REQUIRE(MapXMLIO::loadWaypoints(map, doc));
		CHECK_FALSE(map.waypoints.getWaypoint("Deep"));
		CHECK(map.waypoints.getWaypoint("Town"));
		CHECK(map.getTileCount() == 1);
		warned();
	}
}

TEST_CASE("clear_invalid_houses", "[houses]") {
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	const HouseFixture fixture(dialect);
	CopyBuffer copybuffer;
	Editor editor(copybuffer, fixture.version);
	Map& map = editor.map;
	const auto addHouse = [&](uint32_t id, uint32_t town) {
		auto house = std::make_unique<House>(map);
		house->setID(id);
		house->townid = town;
		Tile* tile = map.getOrCreateTile(Position(100 + static_cast<int>(id), 100, 7));
		tile->ground = Item::Create(kGrass);
		house->addTile(tile);
		REQUIRE(map.houses.addHouse(std::move(house)));
	};
	auto town = std::make_unique<Town>(3);
	REQUIRE(map.towns.addTown(std::move(town)));
	addHouse(1, 3);
	addHouse(2, 0);
	addHouse(3, 9);
	Tile* lost = map.getOrCreateTile(Position(110, 100, 7));
	lost->setHouseID(8);

	editor.clearInvalidHouseTiles(false);

	CHECK(lost->getHouseID() == 0);
	CHECK(map.getTile(101, 100, 7)->getHouseID() == 1);
	// A house without a town is a valid house of the server.
	const bool kept = dialect == MapDialect::TfsRust;
	CHECK(map.houses.count() == (kept ? 3 : 1));
	CHECK(map.getTile(102, 100, 7)->getHouseID() == (kept ? 2 : 0));
	CHECK(map.getTile(103, 100, 7)->getHouseID() == (kept ? 3 : 0));
}

TEST_CASE("size_set_by_hand_follows_the_tiles", "[houses]") {
	const HouseFixture fixture;
	const auto map = fixture.load(kCastle);
	House* castle = map->houses.getHouse(1);
	REQUIRE(castle);
	map->clearChanges();
	castle->setFileSize(687);
	CHECK_FALSE(map->hasChanged());
	castle->removeTile(map->getTile(102, 100, 7));
	castle->setFileSize(40);
	CHECK(map->hasChanged());
	CHECK(fixture.save(*map).contains("size=\"40\""));
	castle->addTile(map->getTile(102, 100, 7));
	CHECK(fixture.save(*map).contains("size=\"41\""));
}

TEST_CASE("new_name_of_a_map_names_its_files", "[houses]") {
	Map map;
	map.setSpawnFilename("spawns.xml");
	map.setHouseFilename("old-houses.xml");
	SECTION("TFS-RUST") {
		map.convert(versionOf(MapDialect::TfsRust));
		EditorPersistence::nameCompanions(map, "my.town");
		CHECK(map.getSpawnFilename() == "my.town-spawn.xml");
		CHECK(map.getHouseFilename() == "my.town-houses.xml");
		CHECK(map.getWaypointFilename().empty());
	}
	SECTION("standard") {
		map.setWaypointFilename("old-waypoint.xml");
		EditorPersistence::nameCompanions(map, "my.town");
		CHECK(map.getSpawnFilename() == "my.town-spawn.xml");
		CHECK(map.getHouseFilename() == "my.town-house.xml");
		CHECK(map.getWaypointFilename() == "my.town-waypoint.xml");
	}
}

TEST_CASE("standard_map_houses_unchanged", "[houses]") {
	const HouseFixture fixture(MapDialect::Standard);
	write(
		fixture.files.root / "forgotten-house.xml",
		houseFile(
			std::string(kCastle) + "\t<!-- gone -->\n\t<house name=\"No town\" houseid=\"2\" rent=\"5\" />\n" + std::string(kEmptyHouse)
		)
	);
	const auto map = fixture.load();
	CHECK(map->houses.count() == 1);
	CHECK(
		fixture.save(*map)
		== houseFile(
			"\t<house name=\"Castle\" houseid=\"1\" entryx=\"100\" entryy=\"101\" entryz=\"7\" rent=\"19210\" townid=\"3\" "
			"size=\"5\" />\n"
		)
	);
	CHECK(map->getHouseFilename() == "forgotten-house.xml");
}

TEST_CASE("real_spawn_files_come_back", "[real]") {
	const auto data = realFolder("RME_TFS_DATA");
	if (!data) {
		SKIP("RME_TFS_DATA is not set");
	}
	const std::string name = GENERATE("spawns.xml", "map750-spawn.xml");
	INFO(name);
	SpawnFixture files;
	std::string text = read(*data / "world" / name);
	REQUIRE_FALSE(text.empty());
	Map map;
	map.convert(versionOf(MapDialect::TfsRust));
	const auto started = std::chrono::steady_clock::now();
	REQUIRE(files.load(map, text));
	const auto loaded = std::chrono::steady_clock::now();
	const std::string saved = files.save(map);
	const std::chrono::duration<double, std::milli> load_time = loaded - started;
	const std::chrono::duration<double, std::milli> save_time = std::chrono::steady_clock::now() - loaded;
	WARN(std::format("{}: loaded in {:.0f} ms, saved in {:.0f} ms", name, load_time.count(), save_time.count()));
	CHECK(map.getWarnings().empty());
	if (!text.ends_with('\n')) {
		text += '\n';
	}
	CHECK((saved == text));
}

TEST_CASE("real_house_files_come_back", "[real]") {
	const auto data = realFolder("RME_TFS_DATA");
	if (!data) {
		SKIP("RME_TFS_DATA is not set");
	}
	const std::string name = GENERATE("forgotten-houses.xml", "map750-houses.xml");
	INFO(name);
	const HouseFixture fixture;
	const std::string text = read(*data / "world" / name);
	REQUIRE_FALSE(text.empty());
	write(fixture.files.root / "forgotten-houses.xml", text);
	const auto map = fixture.load();
	CHECK((fixture.save(*map) == text));
}
