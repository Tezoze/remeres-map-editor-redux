#include "app/application.h"
#include "app/settings.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/persistence/crash_marker.h"
#include "editor/persistence/editor_persistence.h"
#include "editor/persistence/map_backup_service.h"
#include "editor/persistence/save_guard.h"
#include "io/iomap_otbm.h"
#include "io/map_xml_io.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "support/dialog_answers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;

namespace {

	struct SaveFixture {
		fs::path root = fs::temp_directory_path() / std::format("rme-editor-save-{}", CrashMarker::CurrentProcessId());
		fs::path maps = root / "maps";
		CopyBuffer copybuffer;
		MapVersion version;

		SaveFixture() {
			// DialogUtil asks the application for its main window.
			if (!wxTheApp) {
				wxApp::SetInstance(new wxApp);
			}
			fs::remove_all(root);
			fs::create_directories(maps);
			g_item_definitions.clear();
			g_settings.setDefaults();
			// Keeps the crash marker out of the real user folder.
			g_settings.setInteger(Config::INDIRECTORY_INSTALLATION, 1);
			g_settings.setString(Config::DATA_DIRECTORY, (root / "").string());
			g_settings.setInteger(Config::ALWAYS_MAKE_BACKUP, 0);
			version.otbm = MAP_OTBM_3;
		}
		~SaveFixture() {
			std::error_code ec;
			fs::remove_all(root, ec);
		}

		std::set<std::string> files() const {
			std::set<std::string> names;
			for (const auto& entry : fs::directory_iterator(maps)) {
				names.insert(entry.path().filename().string());
			}
			return names;
		}

		bool hasMarker() const {
			const fs::path local = root / "user" / "data";
			return fs::exists(local) && !fs::is_empty(local);
		}
	};

	FileName fileName(const fs::path& path) {
		return FileName(wxString(path.wstring()));
	}

	void write(const fs::path& path, std::string_view content) {
		fs::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << content;
	}

	std::string read(const fs::path& path) {
		std::ifstream file(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	}

	bool save(Editor& editor, const fs::path& path = {}) {
		return EditorPersistence::saveMap(editor, path.empty() ? FileName() : fileName(path), false);
	}

	void saveNewMap(SaveFixture& fixture, const fs::path& path) {
		Editor editor(fixture.copybuffer, fixture.version);
		REQUIRE(save(editor, path));
	}

	std::vector<std::string> load(Editor& editor, const fs::path& path) {
		// A map that is opened starts without this name; the one of a new map would hide the real file.
		editor.map.setWaypointFilename("");
		IOMapOTBM reader(editor.map.getVersion());
		REQUIRE(reader.loadMap(editor.map, fileName(path)));
		return reader.getWarnings();
	}

	const std::set<std::string> kSavedFiles{"a-house.xml", "a-spawn.xml", "a.otbm"};

} // namespace

TEST_CASE("ordinary_save_asks_nothing", "[editor_save]") {
	SaveFixture fixture;
	DialogAnswers dialogs(wxID_CANCEL);
	Editor editor(fixture.copybuffer, fixture.version);

	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	CHECK(fixture.files() == kSavedFiles);
	CHECK_FALSE(editor.map.hasChanged());
	CHECK_FALSE(editor.map.isUnnamed());

	editor.map.setMapDescription("second");
	editor.map.doChange();
	REQUIRE(save(editor));
	CHECK(read(fixture.maps / "a.otbm").contains("second"));
	CHECK(fixture.files() == kSavedFiles);
	CHECK_FALSE(editor.map.hasChanged());

	CHECK(dialogs.messages.empty());
	CHECK_FALSE(fixture.hasMarker());
}

TEST_CASE("opened_map_saves_without_question", "[editor_save]") {
	SaveFixture fixture;
	saveNewMap(fixture, fixture.maps / "a.otbm");
	DialogAnswers dialogs(wxID_CANCEL);

	Editor editor(fixture.copybuffer, fixture.version);
	load(editor, fixture.maps / "a.otbm");
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	REQUIRE(save(editor));
	CHECK(dialogs.messages.empty());
}

TEST_CASE("waypoints_file_that_was_not_read_needs_a_question", "[editor_save]") {
	SaveFixture fixture;
	const auto format = GENERATE(Config::WaypointStorageFormat::OTBM, Config::WaypointStorageFormat::BOTH);
	g_settings.setInteger(Config::WAYPOINT_STORAGE_FORMAT, static_cast<int>(format));
	{
		Editor editor(fixture.copybuffer, fixture.version);
		editor.map.waypoints.addWaypoint(std::make_unique<Waypoint>("temple", Position(100, 100, 7)));
		REQUIRE(save(editor, fixture.maps / "a.otbm"));
	}
	// Differs from the waypoint in the map, which wins when the map is opened.
	const std::string other = "<waypoints><waypoint name=\"depot\" x=\"5\" y=\"5\" z=\"7\"/></waypoints>";
	write(fixture.maps / "a-waypoint.xml", other);
	const std::string map_before = read(fixture.maps / "a.otbm");
	const auto files_before = fixture.files();

	Editor editor(fixture.copybuffer, fixture.version);
	load(editor, fixture.maps / "a.otbm");
	REQUIRE(editor.map.waypoints.size() == 1);
	REQUIRE(editor.map.waypoints.getWaypoint("temple"));
	editor.map.setMapDescription("second");

	SECTION("cancel keeps everything") {
		DialogAnswers dialogs(wxID_CANCEL);
		CHECK_FALSE(save(editor, fixture.maps / "a.otbm"));
		REQUIRE(dialogs.messages.size() == 1);
		CHECK(dialogs.messages[0].contains("a-waypoint.xml"));
		CHECK_FALSE(dialogs.messages[0].contains("a-house.xml"));
		CHECK(read(fixture.maps / "a-waypoint.xml") == other);
		CHECK(read(fixture.maps / "a.otbm") == map_before);
		CHECK(fixture.files() == files_before);
	}
	SECTION("overwrite saves and does not ask again") {
		DialogAnswers dialogs(wxID_OK);
		CHECK(save(editor, fixture.maps / "a.otbm"));
		CHECK(read(fixture.maps / "a.otbm").contains("second"));
		const bool writes_file = format == Config::WaypointStorageFormat::BOTH;
		CHECK(fs::exists(fixture.maps / "a-waypoint.xml") == writes_file);
		CHECK(read(fixture.maps / "a-waypoint.xml").contains("temple") == writes_file);
		CHECK(save(editor));
		CHECK(dialogs.messages.size() == 1);
	}
}

TEST_CASE("save_as_writes_beside_the_old_map", "[editor_save]") {
	SaveFixture fixture;
	DialogAnswers dialogs(wxID_CANCEL);
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	const std::string before = read(fixture.maps / "a.otbm");

	// The file dialog has asked about replacing the map itself.
	write(fixture.maps / "b.otbm", "old");
	REQUIRE(save(editor, fixture.maps / "b.otbm"));
	CHECK(read(fixture.maps / "a.otbm") == before);
	CHECK(read(fixture.maps / "b.otbm") == before);
	CHECK(editor.map.getName() == "b.otbm");
	CHECK(dialogs.messages.empty());
}

TEST_CASE("changed_files_are_overwritten_only_after_a_question", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	write(fixture.maps / "a-house.xml", "written by another program");
	editor.map.doChange();

	SECTION("cancel keeps everything") {
		const std::string map_before = read(fixture.maps / "a.otbm");
		DialogAnswers dialogs(wxID_CANCEL);
		CHECK_FALSE(save(editor));
		REQUIRE(dialogs.messages.size() == 1);
		CHECK(dialogs.messages[0].contains("a-house.xml"));
		CHECK_FALSE(dialogs.messages[0].contains("a-spawn.xml"));
		CHECK(read(fixture.maps / "a-house.xml") == "written by another program");
		CHECK(read(fixture.maps / "a.otbm") == map_before);
		CHECK(fixture.files() == kSavedFiles);
		CHECK(editor.map.hasChanged());
	}
	SECTION("overwrite saves and does not ask again") {
		DialogAnswers dialogs(wxID_OK);
		CHECK(save(editor));
		CHECK(read(fixture.maps / "a-house.xml").contains("<houses"));
		CHECK(save(editor));
		CHECK(dialogs.messages.size() == 1);
	}
}

TEST_CASE("cancelled_question_leaves_a_new_map_unnamed", "[editor_save]") {
	SaveFixture fixture;
	write(fixture.maps / "a-spawn.xml", "spawns of another map");
	Editor editor(fixture.copybuffer, fixture.version);
	const std::string spawns = editor.map.getSpawnFilename();
	editor.map.clearChanges();

	{
		DialogAnswers dialogs(wxID_CANCEL);
		CHECK_FALSE(save(editor, fixture.maps / "a.otbm"));
		REQUIRE(dialogs.messages.size() == 1);
		CHECK(dialogs.messages[0].contains("a-spawn.xml"));
	}
	CHECK(read(fixture.maps / "a-spawn.xml") == "spawns of another map");
	CHECK(fixture.files() == std::set<std::string>{"a-spawn.xml"});
	CHECK(editor.map.isUnnamed());
	CHECK_FALSE(editor.map.hasFile());
	CHECK(editor.map.getSpawnFilename() == spawns);
	CHECK_FALSE(editor.map.hasChanged());

	DialogAnswers dialogs(wxID_CANCEL);
	CHECK(save(editor, fixture.maps / "b.otbm"));
	CHECK(fs::exists(fixture.maps / "b-spawn.xml"));
}

TEST_CASE("failed_save_puts_the_old_files_back", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	const std::string map_before = read(fixture.maps / "a.otbm");
	const std::string spawns_before = read(fixture.maps / "a-spawn.xml");

	// The houses cannot be written, because a folder has their name.
	write(fixture.maps / "blocked.xml" / "file", "");
	editor.map.setHouseFilename("blocked.xml");
	editor.map.setMapDescription("second");
	editor.map.doChange();

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	REQUIRE(dialogs.messages.size() == 2);
	CHECK(dialogs.messages[0].contains("blocked.xml"));
	CHECK(dialogs.messages[1].starts_with("Could not save"));
	CHECK(read(fixture.maps / "a.otbm") == map_before);
	CHECK(read(fixture.maps / "a-spawn.xml") == spawns_before);
	CHECK_FALSE(fs::exists(fixture.maps / "a.otbm~"));
	CHECK(editor.map.hasChanged());
	CHECK_FALSE(fixture.hasMarker());

	// The files put back are the ones the editor knows, so the next save does not ask.
	editor.map.setHouseFilename("a-house.xml");
	dialogs.messages.clear();
	CHECK(save(editor));
	CHECK(dialogs.messages.empty());
}

TEST_CASE("failed_save_puts_back_the_companion_the_writer_replaced", "[editor_save]") {
	SaveFixture fixture;
	g_settings.setInteger(Config::WAYPOINT_STORAGE_FORMAT, static_cast<int>(Config::WaypointStorageFormat::BOTH));
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));

	// The writer leaves out the folder of a companion name, and gives an empty name the usual one.
	const std::string name = GENERATE("sub/h.xml", "");
	const fs::path houses = fixture.maps / (name.empty() ? "a-house.xml" : "h.xml");
	write(houses, "houses before");
	write(fixture.maps / "sub" / "h.xml", "never touched");
	editor.map.setHouseFilename(name);
	// The waypoints are written after the houses and fail.
	write(fixture.maps / "blocked.xml" / "file", "");
	editor.map.setWaypointFilename("blocked.xml");
	const auto files_before = fixture.files();

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	REQUIRE(dialogs.messages.size() == 2);
	CHECK(dialogs.messages[1].starts_with("Could not save"));
	CHECK(read(houses) == "houses before");
	CHECK(read(fixture.maps / "sub" / "h.xml") == "never touched");
	CHECK(fixture.files() == files_before);
	CHECK_FALSE(fixture.hasMarker());
}

TEST_CASE("companion_path_leaves_out_folders", "[editor_save]") {
	const FileName map(wxString("/maps/a.otbm"));
	for (const std::string name : {"h.xml", "sub/h.xml", "../h.xml", "/other/h.xml", "./h.xml", "sub/../h.xml"}) {
		INFO(name);
		CHECK(MapXMLIO::companionPath(map, name) == fs::path("/maps/h.xml"));
	}
	CHECK(MapXMLIO::companionPath(map, "h.") == fs::path("/maps/h."));
	CHECK(MapXMLIO::companionPath(map, "sub/a.b.xml") == fs::path("/maps/a.b.xml"));
}

TEST_CASE("save_never_touches_the_folder_in_a_companion_name", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	write(fixture.maps / "sub" / "h.xml", "never touched");
	editor.map.setHouseFilename("sub/h.xml");

	const bool save_works = GENERATE(true, false);
	const bool file_exists = GENERATE(true, false);
	if (file_exists) {
		write(fixture.maps / "h.xml", "houses before");
	}
	if (!save_works) {
		editor.map.setMapDescription(std::string(0x10000, 'a'));
	}

	DialogAnswers dialogs(wxID_OK);
	CHECK(save(editor) == save_works);
	CHECK(read(fixture.maps / "sub" / "h.xml") == "never touched");
	CHECK(fs::exists(fixture.maps / "h.xml") == (save_works || file_exists));
	CHECK_FALSE(fs::exists(fixture.maps / "h.xml~"));
}

TEST_CASE("failed_save_puts_back_a_file_two_companions_share", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	write(fixture.maps / "both.xml", "before");
	editor.map.setHouseFilename("both.xml");
	editor.map.setSpawnFilename("both.xml");
	editor.map.setMapDescription(std::string(0x10000, 'a'));

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	CHECK(read(fixture.maps / "both.xml") == "before");
}

TEST_CASE("failed_save_keeps_an_empty_folder_with_the_name_of_a_companion", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	fs::create_directory(fixture.maps / "blocked.xml");
	editor.map.setHouseFilename("blocked.xml");

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	CHECK(fs::is_directory(fixture.maps / "blocked.xml"));
}

TEST_CASE("failed_first_save_leaves_no_files", "[editor_save]") {
	SaveFixture fixture;
	fs::create_directory(fixture.maps / "a-house.xml");
	Editor editor(fixture.copybuffer, fixture.version);

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor, fixture.maps / "a.otbm"));
	CHECK(fixture.files() == std::set<std::string>{"a-house.xml"});
}

TEST_CASE("save_stops_when_a_backup_cannot_be_made", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	const std::string map_before = read(fixture.maps / "a.otbm");
	const std::string houses_before = read(fixture.maps / "a-house.xml");
	const std::string spawns_before = read(fixture.maps / "a-spawn.xml");
	editor.map.setMapDescription("second");
	editor.map.doChange();

	// A folder with files in it cannot be replaced by the backup.
	const std::string blocked = GENERATE("a.otbm", "a-house.xml", "a-spawn.xml");
	const fs::path obstacle = fixture.maps / (blocked + "~");
	write(obstacle / "file", "");
	const auto files_before = fixture.files();

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	REQUIRE(dialogs.messages.size() == 1);
	CHECK(dialogs.messages[0].contains(blocked + "~"));
	CHECK(read(fixture.maps / "a.otbm") == map_before);
	CHECK(read(fixture.maps / "a-house.xml") == houses_before);
	CHECK(read(fixture.maps / "a-spawn.xml") == spawns_before);
	CHECK(fixture.files() == files_before);
	CHECK(editor.map.hasChanged());
	CHECK_FALSE(fixture.hasMarker());

	fs::remove_all(obstacle);
	dialogs.messages.clear();
	CHECK(save(editor));
	CHECK(dialogs.messages.empty());
	CHECK(read(fixture.maps / "a.otbm").contains("second"));
}

TEST_CASE("save_stops_when_two_files_need_the_same_backup", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	const std::string map_before = read(fixture.maps / "a.otbm");

	// The backup of h.xml and of h.dat is h.xml~, which can also be a companion itself.
	const auto [houses, spawns] = GENERATE(
		std::pair<std::string, std::string>{"h.xml", "h.dat"},
		std::pair<std::string, std::string>{"h.xml", "h.xml~"},
		std::pair<std::string, std::string>{"h.xml~", "h.xml"}
	);
	// A companion named h.xml~ needs that name even when the save is the first to write it.
	const std::string missing = GENERATE("", "h.xml~");
	INFO(houses << " and " << spawns << ", missing: " << missing);
	const std::string houses_before = houses == missing ? "" : "houses before";
	const std::string spawns_before = spawns == missing ? "" : "spawns before";
	if (houses != missing) {
		write(fixture.maps / houses, houses_before);
	}
	if (spawns != missing) {
		write(fixture.maps / spawns, spawns_before);
	}
	editor.map.setHouseFilename(houses);
	editor.map.setSpawnFilename(spawns);
	const auto files_before = fixture.files();

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	REQUIRE(dialogs.messages.size() == 2);
	CHECK(dialogs.messages[1].starts_with("Nothing was saved"));
	CHECK(dialogs.messages[1].contains("h.xml~"));
	CHECK(read(fixture.maps / houses) == houses_before);
	CHECK(read(fixture.maps / spawns) == spawns_before);
	CHECK(read(fixture.maps / "a.otbm") == map_before);
	CHECK(fixture.files() == files_before);
	CHECK_FALSE(fixture.hasMarker());
}

TEST_CASE("every_companion_of_a_map_version_is_backed_up", "[editor_save]") {
	SaveFixture fixture;
	g_settings.setInteger(Config::ALWAYS_MAKE_BACKUP, 1);
	fixture.version.otbm = GENERATE(MAP_OTBM_3, MAP_OTBM_5);
	std::set<std::string> names{"a-house", "a-waypoint"};
	if (fixture.version.otbm == MAP_OTBM_5) {
		names.insert({"a-monster", "a-npc", "a-zones"});
	} else {
		names.insert("a-spawn");
	}
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	const std::string map_before = read(fixture.maps / "a.otbm");
	for (const std::string& name : names) {
		write(fixture.maps / (name + ".xml"), "old " + name);
	}
	editor.map.setMapDescription("second");

	DialogAnswers dialogs(wxID_OK);
	REQUIRE(save(editor));
	// The backups are named <name>.<date>.<ending>.
	std::set<std::string> backed_up;
	for (const std::string& file : fixture.files()) {
		CHECK_FALSE(file.ends_with('~'));
		if (std::ranges::count(file, '.') == 2) {
			const std::string name = file.substr(0, file.find('.'));
			backed_up.insert(name);
			CHECK(read(fixture.maps / file) == (name == "a" ? map_before : "old " + name));
			CHECK(file.ends_with(name == "a" ? ".otbm" : ".xml"));
		}
	}
	names.insert("a");
	CHECK(backed_up == names);
}

TEST_CASE("save_leaves_files_alone_that_it_neither_names_nor_writes", "[editor_save]") {
	SaveFixture fixture;
	g_settings.setInteger(Config::WAYPOINT_STORAGE_FORMAT, static_cast<int>(Config::WaypointStorageFormat::OTBM));
	fixture.version.otbm = MAP_OTBM_5;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	editor.map.waypoints.addWaypoint(std::make_unique<Waypoint>("temple", Position(100, 100, 7)));
	editor.map.setZoneFilename("");
	editor.map.setWaypointFilename("");
	write(fixture.maps / "a-zones.xml", "zones of another program");
	write(fixture.maps / "a-waypoint.xml", "waypoints of another program");

	DialogAnswers dialogs(wxID_OK);
	CHECK(save(editor));
	CHECK(dialogs.messages.empty());
	CHECK(read(fixture.maps / "a-zones.xml") == "zones of another program");
	CHECK(read(fixture.maps / "a-waypoint.xml") == "waypoints of another program");
}

TEST_CASE("too_long_text_is_named_as_the_cause", "[editor_save]") {
	SaveFixture fixture;
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	const std::string map_before = read(fixture.maps / "a.otbm");
	editor.map.setCompression(GENERATE(OtbmCompression::None, OtbmCompression::Gzip));
	editor.map.setMapDescription(std::string(0x10000, 'a'));

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor));
	REQUIRE(dialogs.messages.size() == 1);
	CHECK(dialogs.messages[0].contains("a.otbm"));
	CHECK(dialogs.messages[0].contains("65535"));
	CHECK_FALSE(dialogs.messages[0].contains("disk"));
	CHECK(read(fixture.maps / "a.otbm") == map_before);
	CHECK(fixture.files() == kSavedFiles);
}

TEST_CASE("unreadable_companion_blocks_save_and_snapshot", "[editor_save]") {
	SaveFixture fixture;
	const std::string companion = GENERATE("a-house.xml", "a-spawn.xml", "a-waypoint.xml");
	saveNewMap(fixture, fixture.maps / "a.otbm");
	const std::string broken = "<houses><house name=\"Castle\"";
	write(fixture.maps / companion, broken);
	const auto files_before = fixture.files();

	Editor editor(fixture.copybuffer, fixture.version);
	CHECK(std::ranges::any_of(load(editor, fixture.maps / "a.otbm"), [&](const std::string& warning) {
		return warning.contains(companion);
	}));

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor, fixture.maps / "a.otbm"));
	REQUIRE(dialogs.messages.size() == 1);
	CHECK(dialogs.messages[0].contains(companion));

	std::string snapshot;
	std::string error;
	CHECK_FALSE(MapBackupService::CreateSnapshot(editor, snapshot, error));
	CHECK(error.contains(companion));

	CHECK(read(fixture.maps / companion) == broken);
	CHECK(fixture.files() == files_before);
}

TEST_CASE("server_folder_map_is_not_saved_anywhere", "[editor_save]") {
	SaveFixture fixture;
	const fs::path server_map = fixture.root / "server" / "world" / "a.otbm";
	fs::create_directories(server_map.parent_path());
	saveNewMap(fixture, server_map);
	write(fixture.root / "server" / "items" / "items.ron", "()");
	const std::string before = read(server_map);

	Editor editor(fixture.copybuffer, fixture.version);
	load(editor, server_map);
	editor.map.setMapDescription("second");

	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor, server_map));
	CHECK_FALSE(save(editor, fixture.maps / "copy.otbm"));
	CHECK(dialogs.messages.size() == 2);

	std::string snapshot;
	std::string error;
	CHECK_FALSE(MapBackupService::CreateSnapshot(editor, snapshot, error));
	CHECK(error == dialogs.messages[0]);

	CHECK(read(server_map) == before);
	CHECK(fixture.files().empty());
}

TEST_CASE("map_from_elsewhere_is_not_saved_into_a_server_folder", "[editor_save]") {
	SaveFixture fixture;
	const fs::path world = fixture.root / "server" / "world";
	write(fixture.root / "server" / "items" / "items.ron", "()");
	write(world / "a.otbm", "the real map");
	const fs::path target = world / GENERATE("a.otbm", "new.otbm");

	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));
	DialogAnswers dialogs(wxID_OK);
	CHECK_FALSE(save(editor, target));
	REQUIRE(dialogs.messages.size() == 1);
	CHECK(dialogs.messages[0] == "Saving TFS-RUST maps is switched off until the editor can do it without loss.");
	CHECK(read(world / "a.otbm") == "the real map");
	CHECK(std::distance(fs::directory_iterator(world), {}) == 1);

	CHECK(editor.map.getName() == "a.otbm");
	CHECK(save(editor));
	CHECK(dialogs.messages.size() == 1);
}

TEST_CASE("crash_marker_carries_our_process_id", "[editor_save]") {
	SaveFixture fixture;
	MapBackupService::WriteCrashMarker({"a.otbm~", "", "a-spawn.xml~"});
	const fs::path marker = CrashMarker::PathFor(fixture.root / "user" / "data", CrashMarker::CurrentProcessId());
	CHECK(read(marker) == "a.otbm~\n\na-spawn.xml~\n");

	MapBackupService::ClearCrashMarker();
	CHECK_FALSE(fixture.hasMarker());
}

TEST_CASE("snapshot_leaves_the_map_as_it_was", "[editor_save]") {
	SaveFixture fixture;
	DialogAnswers dialogs(wxID_CANCEL);
	Editor editor(fixture.copybuffer, fixture.version);
	REQUIRE(save(editor, fixture.maps / "a.otbm"));

	std::string snapshot;
	std::string error;
	REQUIRE(MapBackupService::CreateSnapshot(editor, snapshot, error));
	CHECK(fs::exists(snapshot));
	CHECK(editor.map.getSpawnFilename() == "a-spawn.xml");
	CHECK(save(editor));
	CHECK(dialogs.messages.empty());
}
