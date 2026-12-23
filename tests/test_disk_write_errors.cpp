#include "app/application.h"
#include "app/settings.h"
#include "editor/persistence/crash_marker.h"
#include "io/filehandle.h"
#include "io/iomap_otbm.h"
#include "io/map_xml_io.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;

namespace {

	struct TempFolder {
		fs::path path = fs::temp_directory_path() / std::format("rme-disk-write-errors-{}", CrashMarker::CurrentProcessId());

		TempFolder() {
			g_settings.setDefaults();
			g_item_definitions.clear();
			fs::remove_all(path);
			fs::create_directories(path);
		}
		~TempFolder() {
			std::error_code ec;
			fs::remove_all(path, ec);
		}
	};

	constexpr size_t kManyBytes = 200'000;

} // namespace

TEST_CASE("good_disk_stays_ok", "[disk_write_errors]") {
	const TempFolder folder;
	const fs::path file = folder.path / "good.otbm";
	const std::vector<uint8_t> bytes(kManyBytes, 7);

	DiskNodeFileWriteHandle handle(file.string(), "OTBM");
	REQUIRE(handle.isOk());
	handle.addNode(0);
	CHECK(handle.addRAW(bytes.data(), bytes.size()));
	handle.endNode();
	CHECK(handle.isOk());

	handle.close();
	CHECK(handle.isOk());
	CHECK_FALSE(handle.isOpen());
	CHECK(fs::file_size(file) == 4 + 2 + kManyBytes + 1);
}

TEST_CASE("first_error_survives_close", "[disk_write_errors]") {
	const TempFolder folder;
	DiskNodeFileWriteHandle handle((folder.path / "text.otbm").string(), "OTBM");

	CHECK_FALSE(handle.addString(std::string(0x10000, 'a')));
	handle.close();
	CHECK(handle.error_code == FILE_STRING_TOO_LONG);
	CHECK_FALSE(handle.isOk());
}

#ifdef __linux__
TEST_CASE("full_disk_reports_error_and_does_not_overrun", "[disk_write_errors]") {
	const std::vector<uint8_t> bytes(kManyBytes, 7);

	DiskNodeFileWriteHandle handle("/dev/full", "OTBM");
	REQUIRE(handle.isOk());
	for (const uint8_t byte : bytes) {
		handle.addU8(byte);
	}
	handle.close();
	CHECK(handle.error_code == FILE_WRITE_ERROR);
	CHECK_FALSE(handle.isOk());
}

TEST_CASE("full_disk_reports_error_that_only_close_sees", "[disk_write_errors]") {
	DiskNodeFileWriteHandle handle("/dev/full", "OTBM");
	handle.addU8(7);
	handle.close();
	CHECK(handle.error_code == FILE_WRITE_ERROR);
}

TEST_CASE("full_disk_reports_error_for_xml", "[disk_write_errors]") {
	const TempFolder folder;
	Map map;
	map.setHouseFilename("houses.xml");
	const FileName map_file(wxString((folder.path / "a.otbm").wstring()));
	REQUIRE(MapXMLIO::saveHouses(map, map_file));

	fs::remove(folder.path / "houses.xml");
	fs::create_symlink("/dev/full", folder.path / "houses.xml");
	CHECK_FALSE(MapXMLIO::saveHouses(map, map_file));
}

TEST_CASE("full_disk_fails_the_map_before_its_companions", "[disk_write_errors]") {
	const TempFolder folder;
	Map map;
	map.setHouseFilename("a-house.xml");
	map.setSpawnFilename("a-spawn.xml");
	fs::create_symlink("/dev/full", folder.path / "a.otbm");

	IOMapOTBM writer(map.getVersion());
	CHECK_FALSE(writer.saveMap(map, FileName(wxString((folder.path / "a.otbm").wstring()))));
	CHECK_FALSE(fs::exists(folder.path / "a-house.xml"));
	CHECK_FALSE(fs::exists(folder.path / "a-spawn.xml"));
}
#endif
