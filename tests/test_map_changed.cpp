#include "app/application.h"
#include "app/settings.h"
#include "brushes/brush.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/managers/editor_manager.h"
#include "editor/operations/clean_operations.h"
#include "editor/operations/map_version_changer.h"
#include "editor/persistence/crash_marker.h"
#include "editor/persistence/editor_persistence.h"
#include "game/house.h"
#include "game/item.h"
#include "game/materials.h"
#include "game/town.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/operations/map_processor.h"
#include "map/tile.h"
#include "ext/pugixml.hpp"

#include <wx/modalhook.h>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <format>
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

namespace {

	constexpr uint16_t kGround = 101;
	constexpr uint16_t kUnknownItem = 1234;

	void clearDefinitions() {
		g_materials.clear();
		g_brushes.clear();
		g_item_definitions.clear();
	}

	// An editor whose map counts as saved, and a count of how often it reported a change.
	struct ChangeFixture {
		CopyBuffer copybuffer;
		Editor editor;
		Map& map = editor.map;
		int notified = 0;

		ChangeFixture() : editor((g_settings.setDefaults(), clearDefinitions(), copybuffer), MapVersion(MAP_OTBM_3, 772)) {
			editor.onStateChange = [this] { ++notified; };
			map.clearChanges();
		}
		~ChangeFixture() {
			clearDefinitions();
		}

		Tile* tile(int x) {
			return map.getOrCreateTile(Position(x, 100, 7));
		}

		House* addHouse(uint32_t id, uint32_t town_id) {
			auto house = std::make_unique<House>(map);
			house->setID(id);
			house->townid = town_id;
			REQUIRE(map.houses.addHouse(std::move(house)));
			return map.houses.getHouse(id);
		}
	};

	void defineGroundBrush() {
		ResolvedItemDefinitionRow row;
		row.server_id = kGround;
		row.client_id = kGround;
		row.group = ITEM_GROUP_GROUND;
		row.type = ITEM_TYPE_NONE;
		row.name = "earth";
		g_item_definitions.append(std::move(row));

		constexpr std::string_view xml
			= R"(<brush name="earth" type="ground" lookid="101" z-order="1"><item id="101" chance="1"/></brush>)";
		pugi::xml_document doc;
		std::vector<std::string> warnings;
		REQUIRE(doc.load_buffer(xml.data(), xml.size()));
		REQUIRE(g_brushes.unserializeBrush(doc.document_element(), warnings));
		g_brushes.init();
	}

	// Answers every message box without showing it.
	class DialogAnswers : public wxModalDialogHook {
	public:
		DialogAnswers() {
			// DialogUtil asks the application for its main window.
			if (!wxTheApp) {
				wxApp::SetInstance(new wxApp);
			}
			Register();
		}
		~DialogAnswers() override {
			Unregister();
		}

	protected:
		int Enter(wxDialog*) override {
			return wxID_YES;
		}
	};

} // namespace

TEST_CASE("borderize_map_marks_the_map", "[map_changed]") {
	ChangeFixture f;
	MapProcessor::borderizeMap(f.editor, false);
	CHECK_FALSE(f.map.hasChanged());
	CHECK(f.notified == 0);

	f.tile(100);
	MapProcessor::borderizeMap(f.editor, false);
	CHECK(f.map.hasChanged());
	CHECK(f.notified == 1);
}

TEST_CASE("randomize_map_marks_the_map_when_it_redraws_ground", "[map_changed]") {
	ChangeFixture f;
	defineGroundBrush();
	f.tile(100);
	MapProcessor::randomizeMap(f.editor, false);
	CHECK_FALSE(f.map.hasChanged());
	CHECK(f.notified == 0);

	f.tile(100)->ground = Item::Create(kGround);
	REQUIRE(f.tile(100)->getGroundBrush());
	MapProcessor::randomizeMap(f.editor, false);
	CHECK(f.map.hasChanged());
	CHECK(f.notified == 1);
}

TEST_CASE("clear_invalid_house_tiles_marks_the_map_when_it_removes", "[map_changed]") {
	ChangeFixture f;
	REQUIRE(f.map.towns.addTown(std::make_unique<Town>(1)));
	f.addHouse(1, 1);
	f.tile(100)->setHouseID(1);
	MapProcessor::clearInvalidHouseTiles(f.editor, false);
	CHECK_FALSE(f.map.hasChanged());
	CHECK(f.notified == 0);

	SECTION("a tile of a missing house") {
		f.tile(101)->setHouseID(9);
	}
	SECTION("a house of a missing town") {
		f.addHouse(2, 7);
	}
	MapProcessor::clearInvalidHouseTiles(f.editor, false);
	CHECK(f.map.hasChanged());
	CHECK(f.notified == 1);
	CHECK(f.map.houses.count() == 1);
	CHECK_FALSE(f.tile(101)->isHouseTile());
}

TEST_CASE("clean_invalid_tiles_marks_the_map_when_it_removes", "[map_changed]") {
	ChangeFixture f;
	defineGroundBrush();
	f.tile(100)->ground = Item::Create(kGround);
	f.map.cleanInvalidTiles();
	CHECK_FALSE(f.map.hasChanged());

	f.tile(100)->items.push_back(std::make_unique<Item>(kUnknownItem, 0));
	f.map.cleanInvalidTiles();
	CHECK(f.tile(100)->items.empty());
	CHECK(f.map.hasChanged());
}

TEST_CASE("clean_invalid_zones_marks_the_map_when_it_removes", "[map_changed]") {
	ChangeFixture f;
	f.tile(100);
	f.map.cleanInvalidZones();
	CHECK_FALSE(f.map.hasChanged());

	f.tile(100)->recordUnknownMapFlags(0x8000, 0x8000);
	f.map.cleanInvalidZones();
	CHECK_FALSE(f.tile(100)->hasInvalidZones());
	CHECK(f.map.hasChanged());
}

TEST_CASE("remove_items_marks_the_map_when_it_removes", "[map_changed]") {
	ChangeFixture f;
	f.tile(100)->items.push_back(std::make_unique<Item>(kUnknownItem, 0));

	EditorOperations::RemoveItemCondition absent(kUnknownItem + 1);
	CHECK(RemoveItemOnMap(f.map, absent, false) == 0);
	CHECK_FALSE(f.map.hasChanged());

	EditorOperations::RemoveItemCondition present(kUnknownItem);
	CHECK(RemoveItemOnMap(f.map, present, false) == 1);
	CHECK(f.map.hasChanged());
}

TEST_CASE("house_edits_mark_the_map", "[map_changed]") {
	ChangeFixture f;
	House* house = f.addHouse(1, 1);
	house->setDetails("Castle", 100, true, 2);
	CHECK(house->name == "Castle");
	CHECK(house->rent == 100);
	CHECK(house->guildhall);
	CHECK(house->townid == 2);
	CHECK(f.map.hasChanged());

	f.map.clearChanges();
	house->setDetails("Castle", 100, true, 2);
	CHECK_FALSE(f.map.hasChanged());

	f.map.convertHouseTiles(1, 5);
	CHECK_FALSE(f.map.hasChanged());
	f.tile(100)->setHouseID(1);
	f.map.convertHouseTiles(1, 5);
	CHECK(f.tile(100)->getHouseID() == 5);
	CHECK(f.map.hasChanged());

	f.map.clearChanges();
	f.map.houses.changeId(house, 5);
	CHECK(f.map.houses.getHouse(5) == house);
	CHECK(f.map.hasChanged());
}

TEST_CASE("map_properties_mark_the_map_only_when_they_differ", "[map_changed]") {
	ChangeFixture f;
	const auto setAll = [&](const std::string& text, int size) {
		std::vector<bool> changed;
		const auto note = [&] { changed.push_back(f.map.clearChanges()); };
		f.map.setMapDescription(text);
		note();
		f.map.setHouseFilename(text);
		note();
		f.map.setSpawnFilename(text);
		note();
		f.map.setMonsterFilename(text);
		note();
		f.map.setNpcFilename(text);
		note();
		f.map.setZoneFilename(text);
		note();
		f.map.setWaypointFilename(text);
		note();
		f.map.setWidth(size);
		note();
		f.map.setHeight(size);
		note();
		return changed;
	};
	CHECK(setAll("a.xml", 300) == std::vector<bool>(9, true));
	CHECK(setAll("a.xml", 300) == std::vector<bool>(9, false));
}

TEST_CASE("version_change_marks_the_map", "[map_changed]") {
	ChangeFixture f;
	MapVersion version = f.map.getVersion();
	REQUIRE(MapVersionChanger::changeMapVersion(nullptr, f.editor, version, {}));
	CHECK_FALSE(f.map.hasChanged());

	version.otbm = MAP_OTBM_2;
	REQUIRE(MapVersionChanger::changeMapVersion(nullptr, f.editor, version, {}));
	CHECK(f.map.getVersion().otbm == MAP_OTBM_2);
	CHECK(f.map.hasChanged());
}

TEST_CASE("import_marks_the_map", "[map_changed]") {
	const fs::path folder = fs::temp_directory_path() / std::format("rme-map-changed-{}", CrashMarker::CurrentProcessId());
	fs::create_directories(folder);
	const FileName other(wxString((folder / "other.otbm").wstring()));
	ChangeFixture f;
	{
		Map source;
		source.convert(f.map.getVersion());
		source.getOrCreateTile(Position(100, 100, 7))->items.push_back(std::make_unique<Item>(kUnknownItem, 0));
		IOMapOTBM writer(source.getVersion());
		REQUIRE(writer.saveMap(source, other));
	}

	const DialogAnswers dialogs;
	CHECK(EditorPersistence::importMap(f.editor, other, 0, 0, IMPORT_DONT, IMPORT_DONT, false));
	CHECK(f.map.getTileCount() == 1);
	CHECK(f.map.hasChanged());
	CHECK(f.notified >= 1);
	fs::remove_all(folder);
}

TEST_CASE("closing_asks_for_a_changed_map_without_tiles", "[map_changed]") {
	ChangeFixture f;
	CHECK_FALSE(g_editors.ShouldSave(f.editor));
	f.addHouse(1, 0)->setDetails("Castle", 0, false, 0);
	CHECK(g_editors.ShouldSave(f.editor));
}
