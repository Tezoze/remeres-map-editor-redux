#include "app/application.h"
#include "app/client_config/saved_clients_store.h"
#include "app/client_version.h"
#include "app/managers/version_manager.h"
#include "app/settings.h"
#include "editor/action.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/unreachable_cleaner.h"
#include "editor/persistence/editor_persistence.h"
#include "game/house.h"
#include "game/materials.h"
#include "game/spawn.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/tile.h"
#include "map_diff/map_xml_meaning.h"
#include "map_diff/otbm_meaning.h"
#include "support/dialog_answers.h"
#include "support/server_items.h"
#include "support/spawn_sample.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;
using namespace rme::test;
using Catch::Matchers::ContainsSubstring;

namespace {

	constexpr uint16_t kVoteToken = 50000;
	constexpr uint16_t kEscapedId = 0xFEFD;
	constexpr uint32_t kEscapedHouse = 0xFFFEFD;

	constexpr std::string_view kHouses = R"(<?xml version="1.0"?>
<houses>
	<!-- Sizes and rents belong together -->
	<house name="Castle" houseid="7" entryx="200" entryy="151" entryz="7" rent="19210" townid="3" size="687" note="keep" />
	<house name="No door yet" houseid="8" rent="5" size="3" />
	<house name="Beside the map" houseid="16776957" entryx="900" entryy="900" entryz="6" rent="5" townid="3" size="84" />
</houses>
)";

	/// The three files of a map by name.
	using Files = std::map<std::string, std::string>;

	Files filesIn(const fs::path& folder) {
		Files files;
		for (const auto& entry : fs::directory_iterator(folder)) {
			files[entry.path().filename().string()] = bytesOf(entry.path());
		}
		return files;
	}

	void writeAll(const fs::path& folder, const Files& files) {
		fs::create_directories(folder);
		for (const auto& [name, content] : files) {
			std::ofstream(folder / name, std::ios::binary) << content;
		}
	}

	std::string asText(const Bytes& bytes) {
		return {bytes.begin(), bytes.end()};
	}

	Bytes asBytes(const std::string& text) {
		return {text.begin(), text.end()};
	}

	std::string xmlDifferences(auto compare, const std::string& before, const std::string& after) {
		const auto found = compare(before, after);
		if (!found) {
			return found.error();
		}
		std::string text;
		for (const auto& difference : *found) {
			text += std::format("{}: {} -> {}\n", difference.where, difference.before, difference.after);
		}
		return text;
	}

	/// The cases of one item, and what else can stand on a tile.
	std::vector<Fixture> allTiles() {
		std::vector<Fixture> tiles = fixtures();
		const std::vector<Fixture> more{
			{"own item with the picture of another", [](OtbmBuilder& map) { map.inlineItem(kGrass).item(kVoteToken); }},
			{"unknown bare id behind a known one", [](OtbmBuilder& map) { map.inlineItem(kGrass).inlineItem(kNotInTheList).item(kSign); }},
			{"unknown bare id before a ground with an action id",
			 [](OtbmBuilder& map) { map.inlineItem(kNotInTheList).item(kLooseBoard, U16Attribute(kActionId, 5)).item(kSign); }},
			{"only an unknown bare id", [](OtbmBuilder& map) { map.inlineItem(kNotInTheList); }},
			{"unknown item with contents",
			 [](OtbmBuilder& map) {
				 map.inlineItem(kGrass).item(
					 kNotInTheList,
					 Bytes{kNobodyKnows, 0xFD, 0xFE, 0xFF},
					 {{kNotInTheList, U8Attribute(kCount, 0xFE), {{kKey, U16Attribute(kKeyNumber, 0xFDFF)}}}}
				 );
			 }},
			{"id that needs escapes", [](OtbmBuilder& map) {
				 map.inlineItem(kEscapedId).item(kEscapedId, Attributes({U16Attribute(kActionId, 0xFFFE), U16Attribute(kKeyhole, 0xFDFD)}));
			 }},
		};
		tiles.insert(tiles.end(), more.begin(), more.end());
		return tiles;
	}

	/// Everything a map of the server can hold, with spawns and houses beside it.
	Files everything() {
		OtbmBuilder map;
		map.size(65000, 65000).description("Saved by another program").description("Old \xFD\xFE\xFF town\n2nd line");
		map.spawnFile("a-spawn.xml").houseFile("a-houses.xml");
		uint16_t x = 100;
		for (const Fixture& fixture : allTiles()) {
			map.tile({x++, 100, 7});
			fixture.build(map);
		}

		x = 100;
		for (const uint32_t flags : {1U, 8U, 32U, 33U, 40U}) {
			map.tile({x, 150, 7}, flags).inlineItem(kGrass);
			map.tile({x, 151, 7}, flags);
			map.tile({static_cast<uint16_t>(x + 100), 150, 7}, flags, 7).inlineItem(kGrass).item(kSign);
			map.tile({static_cast<uint16_t>(x + 100), 152, 7}, flags, kEscapedHouse);
			++x;
		}
		map.tile({200, 151, 7}).inlineItem(kGrass);
		map.tile({210, 150, 7}, 0, 8);

		for (const MapPosition place : {MapPosition{0xFDFE, 0xFDFD, 15}, MapPosition{0x01FF, 0x02FE, 0}, MapPosition{64999, 64999, 7}}) {
			map.tile(place).inlineItem(kGrass).item(kKey, U16Attribute(kKeyNumber, 1));
		}
		map.town(3, "Ab'Dendriel", {100, 150, 7}).town(0xFE, "St\xFD\xFF", {0xFDFF, 300, 6});
		// The editor writes them sorted by name.
		map.waypoint("in the \xFE void", {400, 400, 7}).waypoint("Temple", {100, 150, 7});
		return {{"a.otbm", asText(map.bytes())}, {"a-spawn.xml", SpawnSample()}, {"a-houses.xml", std::string(kHouses)}};
	}

	/// Makes the brushes of the 7.72 client know their items: borders, walls, grounds and doodads mark them.
	void loadServerBrushes() {
		g_brushes.clear();
		constexpr ServerItemId kLastId = 5100;
		for (ServerItemId id = 100; id <= kLastId; ++id) {
			if (id != kNotInTheList && !g_item_definitions.exists(id)) {
				defineItem(id, ITEM_GROUP_NONE);
			}
		}
		wxString error;
		std::vector<std::string> warnings;
		const fs::path manifest = fs::path(RME_SOURCE_DIR) / "data" / "tfs-772" / "materials.xml";
		const bool loaded = g_materials.loadMaterials(FileName(wxString(manifest.wstring())), error, warnings);
		INFO(error.utf8_string());
		REQUIRE(loaded);
		g_brushes.init();
		REQUIRE(g_item_definitions.get(kClosedDoor).editorData().brush);
		REQUIRE(g_item_definitions.get(kFloorWithEdge).hasFlag(ItemFlag::AlwaysOnBottom));
		REQUIRE_FALSE(g_item_definitions.exists(kNotInTheList));
	}

	struct RoundTrip {
		ItemsFixture items;
		fs::path folder = items.root / "map";

		explicit RoundTrip(const Files& files) {
			defineItem(kEscapedId, ITEM_GROUP_GROUND);
			ResolvedItemDefinitionRow token;
			token.server_id = kVoteToken;
			token.client_id = kRailing;
			g_item_definitions.append(std::move(token));
			writeAll(folder, files);
		}

		void load(Map& map, const std::string& name = "a.otbm") const {
			map.convert(versionOf(MapDialect::TfsRust));
			IOMapOTBM reader(map.getVersion());
			REQUIRE(reader.loadMap(map, FileName(wxString((folder / name).wstring()))));
			REQUIRE(map.isTfsRust());
		}

		void save(Map& map) const {
			IOMapOTBM writer(map.getVersion());
			const bool saved = writer.saveMap(map, FileName(wxString((folder / "a.otbm").wstring())));
			INFO(writer.getError().utf8_string());
			REQUIRE(saved);
		}

		/// What the files in the folder say differently from `before`, by map_diff.
		std::string changesSince(const Files& before) const {
			const Files after = filesIn(folder);
			std::string text = differences(asBytes(before.at("a.otbm")), asBytes(after.at("a.otbm")));
			text += xmlDifferences(rme::map_diff::CompareSpawnXml, before.at("a-spawn.xml"), after.at("a-spawn.xml"));
			return text + xmlDifferences(rme::map_diff::CompareHouseXml, before.at("a-houses.xml"), after.at("a-houses.xml"));
		}
	};

} // namespace

TEST_CASE("fixtures_round_trip", "[roundtrip]") {
	const Files before = everything();
	const RoundTrip trip(before);
	if (GENERATE(false, true)) {
		loadServerBrushes();
	}
	Map map;
	trip.load(map);
	CHECK(map.getWidth() == 65000);
	CHECK(map.getMapDescription() == "Old \xFD\xFE\xFF town\n2nd line");
	trip.save(map);
	CHECK(trip.changesSince(before) == "");
}

TEST_CASE("saving_twice_is_identical", "[roundtrip]") {
	const RoundTrip trip(everything());
	{
		Map map;
		trip.load(map);
		trip.save(map);
		const Files first = filesIn(trip.folder);
		trip.save(map);
		CHECK((filesIn(trip.folder) == first));
	}
	const Files first = filesIn(trip.folder);
	Map again;
	trip.load(again);
	trip.save(again);
	CHECK((filesIn(trip.folder) == first));
}

TEST_CASE("one_edit_changes_one_tile", "[roundtrip]") {
	const Files before = everything();
	const RoundTrip trip(before);
	loadServerBrushes();
	CopyBuffer copybuffer;
	Editor editor(copybuffer, versionOf(MapDialect::TfsRust));
	trip.load(editor.map);
	// The first fixture: a door with a keyhole.
	const Position place(100, 100, 7);

	auto changed = editor.map.getTile(place)->deepCopy();
	REQUIRE(changed->items.at(0)->getID() == kClosedDoor);
	changed->items.at(0)->setAttribute(Item::ATTR_KEYHOLE_NUMBER, 3302);
	auto action = editor.actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
	action->addChange(std::make_unique<Change>(std::move(changed)));
	editor.addAction(std::move(action));

	trip.save(editor.map);
	CHECK(trip.changesSince(before) == "100,100,7, item 1628, keyhole number (24): 3301 -> 3302\n");
	editor.actionQueue->undo();
	trip.save(editor.map);
	CHECK(trip.changesSince(before) == "");
}

TEST_CASE("only_known_files_are_written", "[roundtrip]") {
	using enum Config::WaypointStorageFormat;
	Files before = everything();
	// The server does not read these, or they belong to other programs.
	for (const char* name : {"a-house.xml", "a-waypoint.xml~", "house-prices.ron", "b.otbm", "b-spawn.xml", "spawns.xml"}) {
		before[name] = std::format("mine: {}", name);
	}
	const RoundTrip trip(before);
	const auto format = GENERATE(OTBM, XML, BOTH);
	g_settings.setInteger(Config::WAYPOINT_STORAGE_FORMAT, static_cast<int>(format));
	Map map;
	trip.load(map);
	trip.save(map);
	CHECK(trip.changesSince(before) == "");

	Files after = filesIn(trip.folder);
	for (const char* name : {"a.otbm", "a-spawn.xml", "a-houses.xml"}) {
		before.erase(name);
		after.erase(name);
	}
	CHECK((after == before));
}

TEST_CASE("files_the_server_does_not_know_are_not_read", "[roundtrip]") {
	const bool own_waypoints = GENERATE(false, true);
	const bool damaged = GENERATE(false, true);
	OtbmBuilder map = emptyMap();
	map.tile(kPlace).inlineItem(kGrass);
	if (own_waypoints) {
		map.waypoint("Temple", kPlace);
	}
	Files before{
		{"a.otbm", asText(map.bytes())},
		{"a-waypoint.xml", R"(<?xml version="1.0"?><waypoints><waypoint name="Old" x="5" y="6" z="7"/></waypoints>)"},
		{"a-zones.xml", R"(<?xml version="1.0"?><zones><zone name="Old" zoneid="1"/></zones>)"},
	};
	if (damaged) {
		before["a-waypoint.xml"].resize(50);
		before["a-zones.xml"].resize(40);
	}
	const RoundTrip trip(before);

	SECTION("server map") {
		Map loaded;
		trip.load(loaded);
		CHECK(loaded.waypoints.size() == (own_waypoints ? 1 : 0));
		CHECK(loaded.zones.empty());
		CHECK(std::ranges::none_of(loaded.companions, [](const CompanionFile& file) { return file.state == CompanionState::Unreadable; }));

		// A save through the editor renames these files away and asks about them when they have changed.
		const auto handled = EditorPersistence::filesOfSave(loaded, FileName(wxString((trip.folder / "a.otbm").wstring())));
		CHECK((handled == std::vector{trip.folder / "a.otbm", trip.folder / "a-houses.xml", trip.folder / "a-spawn.xml"}));
		CHECK(FilesChangedSince(loaded.file_stamps, handled).empty());

		trip.save(loaded);
		const Files after = filesIn(trip.folder);
		CHECK(differences(asBytes(before.at("a.otbm")), asBytes(after.at("a.otbm"))) == "");
		CHECK(after.at("a-waypoint.xml") == before.at("a-waypoint.xml"));
		CHECK(after.at("a-zones.xml") == before.at("a-zones.xml"));
	}
	SECTION("standard map") {
		Map loaded;
		loaded.convert(versionOf(MapDialect::Standard));
		IOMapOTBM reader(loaded.getVersion());
		REQUIRE(reader.loadMap(loaded, FileName(wxString((trip.folder / "a.otbm").wstring()))));
		CHECK((loaded.waypoints.getWaypoint("Old") != nullptr) == (!own_waypoints && !damaged));
		CHECK(loaded.zones.size() == (damaged ? 0 : 1));
	}
}

TEST_CASE("saving_in_the_editor_asks_nothing_and_leaves_foreign_files_alone", "[roundtrip]") {
	Files before = everything();
	before["a-waypoint.xml"] = R"(<?xml version="1.0"?><waypoints><waypoint name="Old" x="5" y="6" z="7"/></waypoints>)";
	before["a-zones.xml"] = R"(<?xml version="1.0"?><zones><zone name="Old" zoneid="1"/></zones>)";
	const RoundTrip trip(before);
	trip.items.keepMarkersHere();
	const FileName file(wxString((trip.folder / "a.otbm").wstring()));
	DialogAnswers dialogs(wxID_CANCEL);
	CopyBuffer copybuffer;
	Editor editor(copybuffer, versionOf(MapDialect::TfsRust));
	trip.load(editor.map);
	REQUIRE(EditorPersistence::saveMap(editor, file, false));
	CHECK(trip.changesSince(before) == "");
	CHECK_FALSE(editor.map.hasChanged());

	// Another program may change them while the map is open.
	before["a-waypoint.xml"] += "\n";
	before["a-zones.xml"] += "\n";
	writeAll(trip.folder, {{"a-waypoint.xml", before["a-waypoint.xml"]}, {"a-zones.xml", before["a-zones.xml"]}});
	REQUIRE(EditorPersistence::saveMap(editor, FileName(), false));
	CHECK(dialogs.messages.empty());

	Files after = filesIn(trip.folder);
	for (const char* name : {"a.otbm", "a-spawn.xml", "a-houses.xml"}) {
		before.erase(name);
		after.erase(name);
	}
	CHECK((after == before));
}

TEST_CASE("snapshot_before_cleaning_holds_the_whole_map", "[roundtrip]") {
	const Files before = everything();
	const RoundTrip trip(before);
	trip.items.keepMarkersHere();
	const FileName file(wxString((trip.folder / "a.otbm").wstring()));
	DialogAnswers dialogs(wxID_YES);
	CopyBuffer copybuffer;
	Editor editor(copybuffer, versionOf(MapDialect::TfsRust));
	trip.load(editor.map);
	REQUIRE(EditorPersistence::saveMap(editor, file, false));

	const auto result = EditorOperations::UnreachableCleaner::Clean(editor, {.create_backup = true});
	CHECK(result.error_message == "");
	CHECK(result.tiles_removed > 0);
	REQUIRE(result.backup_created);
	CHECK(trip.changesSince(before) == "");

	const fs::path snapshot(result.backup_path);
	Map kept;
	trip.load(kept, snapshot.filename().string());
	EditorPersistence::nameCompanions(kept, "a");
	trip.save(kept);
	CHECK(trip.changesSince(before) == "");
}

TEST_CASE("places_that_would_be_lost_are_named", "[roundtrip]") {
	OtbmBuilder map = emptyMap();
	map.tile(kPlace).inlineItem(kGrass);
	map.town(1, "Thais", kPlace).town(1, "Carlin", kPlace).town(2, "", kPlace).town(4, "Nowhere", {0, 0, 0});
	map.town(5, "Deep", {100, 100, 16});
	map.waypoint("Temple", kPlace).waypoint("temple", {101, 100, 7}).waypoint("Zero", {0, 5, 7}).waypoint("Deeper", {100, 100, 255});
	map.tile({100, 100, 16}).inlineItem(kGrass);
	map.tile({900, 100, 16}).inlineItem(kGrass);
	const Files before{{"a.otbm", asText(map.bytes())}};
	const RoundTrip trip(before);
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	Map loaded;
	loaded.convert(versionOf(dialect));
	IOMapOTBM reader(loaded.getVersion());
	REQUIRE(reader.loadMap(loaded, FileName(wxString((trip.folder / "a.otbm").wstring()))));
	CHECK(loaded.towns.count() == 1);
	CHECK(loaded.waypoints.size() == 1);
	const auto& warnings = reader.getWarnings();
	if (dialect == MapDialect::Standard) {
		CHECK(warnings.empty());
		return;
	}
	REQUIRE(warnings.size() == 8);
	CHECK(warnings[0] == "Saving will remove the tiles on floor 16.");
	CHECK_THAT(warnings[1], ContainsSubstring("second town with the number 1"));
	CHECK_THAT(warnings[2], ContainsSubstring("town 2"));
	CHECK_THAT(warnings[3], ContainsSubstring("\"Nowhere\""));
	CHECK_THAT(warnings[4], ContainsSubstring("\"Deep\" at 100, 100, 16"));
	CHECK_THAT(warnings[5], ContainsSubstring("\"temple\""));
	CHECK_THAT(warnings[6], ContainsSubstring("\"Zero\""));
	CHECK_THAT(warnings[7], ContainsSubstring("\"Deeper\" at 100, 100, 255"));
}

TEST_CASE("tiles_that_lie_on_another_are_counted", "[roundtrip]") {
	OtbmBuilder map = emptyMap();
	map.tile({400, 400, 7}).inlineItem(kGrass);
	map.tile({400, 400, 7}).item(kSign);
	map.tile(kPlace).inlineItem(kGrass);
	map.tile(kPlace).item(kSign);
	map.tile(kPlace, 1);
	const RoundTrip trip({{"a.otbm", asText(map.bytes())}});
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	Map loaded;
	loaded.convert(versionOf(dialect));
	IOMapOTBM reader(loaded.getVersion());
	REQUIRE(reader.loadMap(loaded, FileName(wxString((trip.folder / "a.otbm").wstring()))));
	CHECK(loaded.getTile(position(kPlace))->items.empty());
	if (dialect == MapDialect::Standard) {
		CHECK(reader.getWarnings().empty());
		return;
	}
	REQUIRE(reader.getWarnings().size() == 1);
	CHECK(
		reader.getWarnings()[0]
		== "Some places have more than one tile. Saving keeps the first and will remove 3, for example at 100, 100, 7."
	);
}

TEST_CASE("empty_house_tile_is_not_replaced_by_a_second_one", "[roundtrip]") {
	OtbmBuilder map = emptyMap();
	map.tile(kPlace, 0, 5);
	map.tile(kPlace, 0, 6).inlineItem(kGrass);
	const RoundTrip trip({{"a.otbm", asText(map.bytes())}});
	Map loaded;
	trip.load(loaded);
	const Tile* tile = loaded.getTile(position(kPlace));
	CHECK(tile->getHouseID() == 5);
	CHECK_FALSE(tile->hasGround());
	CHECK(loaded.houses.getHouse(6) == nullptr);

	IOMapOTBM reader(loaded.getVersion());
	Map again;
	again.convert(versionOf(MapDialect::TfsRust));
	REQUIRE(reader.loadMap(again, FileName(wxString((trip.folder / "a.otbm").wstring()))));
	REQUIRE(reader.getWarnings().size() == 1);
	CHECK_THAT(reader.getWarnings()[0], ContainsSubstring("will remove 1, for example at 100, 100, 7"));
}

TEST_CASE("import_keeps_values_and_spawns", "[roundtrip]") {
	constexpr std::string_view kThreeRats = R"(<?xml version="1.0"?>
<spawns>
	<spawn centerx="101" centery="100" centerz="7" radius="0">
		<monster name="Rat" x="0" y="0" z="7" spawntime="60" />
		<monster name="Rat" x="0" y="0" z="7" spawntime="60" />
		<monster name="Rat" x="0" y="0" z="7" spawntime="60" />
	</spawn>
</spawns>
)";
	constexpr std::string_view kCottage = R"(<?xml version="1.0"?>
<houses>
	<house name="Cottage" houseid="1" entryx="101" entryy="100" entryz="7" rent="50" townid="3" size="40" />
</houses>
)";
	const auto theMap = [](uint16_t moved) {
		OtbmBuilder map;
		map.description("").spawnFile("a-spawn.xml").houseFile("a-houses.xml");
		const auto place = [&](uint16_t x) { return MapPosition{static_cast<uint16_t>(x + moved), 100, 7}; };
		map.tile(place(100), 33, 1).inlineItem(kGrass).item(kClosedDoor, U16Attribute(kDoorLevel, 25));
		map.tile(place(101)).inlineItem(kGrass).item(kChest, U16Attribute(kChestQuest, 7), fifteenCoins());
		map.tile(place(102)).inlineItem(kGrass).item(kForcefield, PositionAttribute(kTarget, place(100)));
		map.tile(place(103)).item(kHoleToElsewhere, PositionAttribute(kTarget, place(102)));
		map.town(3, "Thais", place(101));
		return asText(map.bytes());
	};
	const auto movedBy = [](std::string text, std::string_view from, std::string_view to) {
		for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
			text.replace(at, from.size(), to);
		}
		return text;
	};
	Files source{{"a.otbm", theMap(0)}, {"a-spawn.xml", std::string(kThreeRats)}, {"a-houses.xml", std::string(kCottage)}};
	const RoundTrip trip(source);
	CopyBuffer copybuffer;
	Editor editor(copybuffer, versionOf(MapDialect::TfsRust));
	editor.map.setWidth(1024);
	editor.map.setHeight(1024);
	editor.map.setMapDescription("");
	editor.map.setSpawnFilename("a-spawn.xml");
	editor.map.setHouseFilename("a-houses.xml");

	const uint16_t offset = GENERATE(0, 50);
	{
		DialogAnswers dialogs(wxID_OK);
		// The list of warnings needs a screen.
		g_settings.setInteger(Config::SHOW_LOAD_WARNINGS_DIALOG, 0);
		const FileName file(wxString((trip.folder / "a.otbm").wstring()));
		REQUIRE(EditorPersistence::importMap(editor, file, offset, 0, IMPORT_SMART_MERGE, IMPORT_MERGE, false));
	}
	trip.save(editor.map);

	const std::string x = std::format("x=\"{}\"", 101 + offset);
	source["a.otbm"] = theMap(offset);
	source["a-spawn.xml"] = movedBy(source["a-spawn.xml"], "x=\"101\"", x);
	source["a-houses.xml"] = movedBy(source["a-houses.xml"], "x=\"101\"", x);
	CHECK(trip.changesSince(source) == "");
}

namespace {

	std::optional<fs::path> folderFrom(const char* variable) {
		const char* folder = std::getenv(variable);
		return folder ? std::optional<fs::path>(folder) : std::nullopt;
	}

	/// A client of data/clients.toml with the files of the user, as the client window sets it up.
	struct RealClient {
		std::string name;

		RealClient(std::string client, const fs::path& folder, const fs::path& data) : name(std::move(client)) {
			g_settings.setDefaults();
			const fs::path shipped = fs::path(RME_SOURCE_DIR) / "data";
			const auto records = rme::app::client_config::LoadCatalogFromFile(shipped / "clients.toml");
			const auto record = std::ranges::find(records, name, &rme::app::client_config::ClientProfileRecord::name);
			REQUIRE(record != records.end());
			const OtbVersion otb{name, static_cast<OtbFormatVersion>(record->otbMajor), static_cast<OtbVersionID>(record->otbId)};
			auto version = std::make_unique<ClientVersion>(otb, name, wxString((shipped / record->dataDirectory).wstring()));
			version->setVersion(record->version);
			version->setConfigType("dat_ron");
			version->setClientData(
				record->datSignature,
				record->sprSignature,
				ClientVersion::getDatFormatForVersion(static_cast<int>(record->version))
			);
			version->setMetadataFile(record->metadataFile);
			version->setSpritesFile(record->spritesFile);
			version->setItemsDbFile((data / "items" / "items.ron").string());
			version->setRulesVersion(record->rulesVersion);
			version->setClientPath(FileName::DirName(wxString(folder.wstring())));
			ClientVersion::addVersion(std::move(version));

			wxString error;
			std::vector<std::string> warnings;
			const bool loaded = g_version.LoadVersion(name, error, warnings, true);
			INFO(error.utf8_string());
			REQUIRE(loaded);
		}
		~RealClient() {
			g_version.UnloadVersion();
			ClientVersion::removeVersion(name);
			g_item_definitions.clear();
		}
		RealClient(const RealClient&) = delete;
		RealClient& operator=(const RealClient&) = delete;
	};

	/// The most memory this process ever used, in MB, where the system tells it.
	std::string peakMemory() {
		std::ifstream status("/proc/self/status");
		for (std::string line; std::getline(status, line);) {
			if (line.starts_with("VmHWM:")) {
				return std::format("{} MB", std::stol(line.substr(6)) / 1024);
			}
		}
		return "unknown";
	}

} // namespace

TEST_CASE("real_maps_round_trip", "[real]") {
	struct RealMap {
		const char* stem;
		const char* client;
		const char* folder;
	};
	const auto [stem, client_name, client_folder]
		= GENERATE(RealMap{"forgotten", "TFS-RUST 7.72", "RME_TFS_CLIENT_772"}, RealMap{"map750", "TFS-RUST 7.55", "RME_TFS_CLIENT_755"});
	const auto data = folderFrom("RME_TFS_DATA");
	const auto client_files = folderFrom(client_folder);
	if (!data || !client_files) {
		SKIP("RME_TFS_DATA and " << client_folder << " are not set");
	}
	INFO(stem);
	const fs::path folder = fs::temp_directory_path() / std::format("rme-real-map-{}", CrashMarker::CurrentProcessId());
	const struct Cleanup {
		const fs::path& folder;
		~Cleanup() {
			std::error_code ec;
			fs::remove_all(folder, ec);
		}
	} cleanup{folder};
	fs::remove_all(folder);
	fs::create_directories(folder);
	const std::string map_name = std::format("{}.otbm", stem);
	for (const auto& entry : fs::directory_iterator(*data / "world")) {
		const fs::path name = entry.path().filename();
		if (entry.is_regular_file() && (name == map_name || name.extension() == ".xml")) {
			fs::copy_file(entry.path(), folder / name);
		}
	}
	const Files before = filesIn(folder);
	const RealClient client(client_name, *client_files, *data);
	const FileName file(wxString((folder / map_name).wstring()));

	std::string spawn_file;
	std::string house_file;
	{
		using Clock = std::chrono::steady_clock;
		using Seconds = std::chrono::duration<double>;
		Map map;
		map.convert(versionOf(MapDialect::TfsRust));
		const auto started = Clock::now();
		IOMapOTBM reader(map.getVersion());
		REQUIRE(reader.loadMap(map, file));
		const auto loaded = Clock::now();
		for (const CompanionFile& companion : map.companions) {
			INFO(companion.label);
			CHECK(companion.state != CompanionState::Unreadable);
		}
		IOMapOTBM writer(map.getVersion());
		REQUIRE(writer.saveMap(map, file));
		WARN(
			std::format(
				"{}: {} tiles, loaded in {:.2f} s, saved in {:.2f} s, most memory used {}",
				stem,
				map.getTileCount(),
				Seconds(loaded - started).count(),
				Seconds(Clock::now() - loaded).count(),
				peakMemory()
			)
		);
		spawn_file = map.getSpawnFilename();
		house_file = map.getHouseFilename();
	}

	Files after = filesIn(folder);
	REQUIRE(before.contains(spawn_file));
	REQUIRE(before.contains(house_file));
	CHECK(xmlDifferences(rme::map_diff::CompareSpawnXml, before.at(spawn_file), after.at(spawn_file)) == "");
	CHECK(xmlDifferences(rme::map_diff::CompareHouseXml, before.at(house_file), after.at(house_file)) == "");

	const auto found = rme::map_diff::CompareOtbm(asBytes(before.at(map_name)), asBytes(after.at(map_name)));
	INFO(found.error_or(""));
	REQUIRE(found);
	for (const auto& difference : *found) {
		// A header that names a file which does not exist names the real one afterwards.
		const bool corrected = difference.where == "house file" && difference.after == std::format("\"{}\"", house_file)
			&& !before.contains(difference.before.substr(1, difference.before.size() - 2));
		if (!corrected) {
			FAIL_CHECK(std::format("{}: {} -> {}", difference.where, difference.before, difference.after));
		}
	}

	// No other file was made or touched.
	Files untouched = before;
	for (const std::string& name : {map_name, spawn_file, house_file}) {
		untouched.erase(name);
		after.erase(name);
	}
	CHECK((after == untouched));
}
