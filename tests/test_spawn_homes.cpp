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
#include "game/materials.h"
#include "game/spawn.h"
#include "io/iomap_otbm.h"
#include "io/map_xml_io.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/map_region.h"
#include "map/tile.h"
#include "support/dialog_answers.h"
#include "support/spawn_sample.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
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
	REQUIRE(open.map.getWarnings().size() == 2);
	CHECK_THAT(open.map.getWarnings()[0], ContainsSubstring("100, 100, 7"));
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
	CHECK(spawn_there.entries.empty());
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

TEST_CASE("real_spawn_files_come_back", "[real]") {
	const char* data = std::getenv("RME_TFS_DATA");
	if (!data) {
		SKIP("RME_TFS_DATA is not set");
	}
	const std::string name = GENERATE("spawns.xml", "map750-spawn.xml");
	INFO(name);
	SpawnFixture files;
	std::string text = read(fs::path(data) / "world" / name);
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
