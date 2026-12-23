#include "editor/persistence/crash_marker.h"
#include "editor/persistence/save_guard.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

	struct TempFolder {
		fs::path path = fs::temp_directory_path() / std::format("rme-save-guard-{}", CrashMarker::CurrentProcessId());

		TempFolder() {
			fs::remove_all(path);
			fs::create_directories(path);
		}
		~TempFolder() {
			std::error_code ec;
			fs::remove_all(path, ec);
		}

		fs::path write(const fs::path& name, std::string_view content) const {
			const fs::path file = path / name;
			fs::create_directories(file.parent_path());
			std::ofstream(file, std::ios::binary) << content;
			return file;
		}
	};

} // namespace

TEST_CASE("changed_file_is_reported", "[save_guard]") {
	const TempFolder folder;
	const fs::path map = folder.write("a.otbm", "tiles");
	const fs::path houses = folder.write("a-house.xml", "houses");
	const std::vector<FileStamp> stamps{StampFile(map), StampFile(houses)};
	const std::vector<fs::path> targets{map, houses};

	REQUIRE(FilesChangedSince(stamps, targets).empty());

	SECTION("size") {
		const auto time = fs::last_write_time(houses);
		folder.write("a-house.xml", "more houses");
		fs::last_write_time(houses, time);
		CHECK(FilesChangedSince(stamps, targets) == std::vector{houses});
	}
	SECTION("time") {
		fs::last_write_time(map, fs::last_write_time(map) + std::chrono::seconds(2));
		CHECK(FilesChangedSince(stamps, targets) == std::vector{map});
	}
	SECTION("vanished") {
		fs::remove(map);
		CHECK(FilesChangedSince(stamps, targets) == std::vector{map});
	}
	SECTION("a file this save does not write") {
		folder.write("a-house.xml", "more houses");
		CHECK(FilesChangedSince(stamps, std::vector{map}).empty());
	}
}

TEST_CASE("existing_target_without_stamp_is_reported", "[save_guard]") {
	const TempFolder folder;
	const fs::path known = folder.write("a.otbm", "tiles");
	const fs::path unknown = folder.write("a-spawn.xml", "spawns");
	const fs::path missing = folder.path / "a-house.xml";
	const std::vector<FileStamp> stamps{StampFile(known)};

	CHECK(FilesChangedSince(stamps, std::vector{known, unknown, missing}) == std::vector{unknown});
}

TEST_CASE("saving_refreshes_the_stamps", "[save_guard]") {
	const TempFolder folder;
	const fs::path map = folder.write("a.otbm", "tiles");
	std::vector<FileStamp> stamps{StampFile(map)};

	folder.write("a.otbm", "other tiles");
	const std::vector targets{map, folder.write("a-house.xml", "houses")};
	REQUIRE(FilesChangedSince(stamps, targets).size() == 2);

	RefreshStamps(stamps, targets);
	CHECK(FilesChangedSince(stamps, targets).empty());
	CHECK(stamps.size() == 2);
}

TEST_CASE("the_same_file_spelled_differently_keeps_its_stamp", "[save_guard]") {
	const TempFolder folder;
	const fs::path map = folder.write("a.otbm", "tiles");
	const std::vector<FileStamp> stamps{StampFile(folder.path / "sub" / ".." / "a.otbm")};

	CHECK(FilesChangedSince(stamps, std::vector{map}).empty());
}

TEST_CASE("unreadable_companion_refuses", "[save_guard]") {
	const std::vector<CompanionFile> companions{
		{.label = "spawns", .name = "a-spawn.xml", .state = CompanionState::Loaded},
		{.label = "houses", .name = "a-house.xml", .state = CompanionState::Unreadable},
	};
	const auto reason = WhySaveIsRefused(companions, "/maps/a.otbm", "/maps/a.otbm", MapDialect::Standard);

	REQUIRE(reason.has_value());
	CHECK(reason->contains("a-house.xml"));
	CHECK_FALSE(reason->contains("a-spawn.xml"));
}

TEST_CASE("absent_companion_is_fine", "[save_guard]") {
	const std::vector<CompanionFile> companions{
		{.label = "spawns", .name = "a-spawn.xml", .state = CompanionState::Loaded},
		{.label = "houses", .name = "a-house.xml", .state = CompanionState::Absent},
	};
	CHECK_FALSE(WhySaveIsRefused(companions, "/maps/a.otbm", "/maps/a.otbm", MapDialect::Standard).has_value());
	CHECK_FALSE(WhySaveIsRefused({}, {}, {}, MapDialect::Standard).has_value());
}

TEST_CASE("server_folder_map_refuses", "[save_guard]") {
	const TempFolder folder;
	const fs::path server_map = folder.write("data/world/a.otbm", "tiles");
	const fs::path other_map = folder.write("data/maps/a.otbm", "tiles");

	SECTION("only with the item list beside it") {
		CHECK_FALSE(IsInServerFolder(server_map));
		CHECK_FALSE(WhySaveIsRefused({}, server_map, server_map, MapDialect::Standard).has_value());
	}
	SECTION("refused") {
		folder.write("data/items/items.ron", "()");
		CHECK(IsInServerFolder(server_map));
		CHECK(IsInServerFolder(folder.path / "data" / "items" / ".." / "world" / "a.otbm"));
		CHECK_FALSE(IsInServerFolder(other_map));
		CHECK_FALSE(IsInServerFolder({}));
		const std::string message = "Saving TFS-RUST maps is switched off until the editor can do it without loss.";
		CHECK(WhySaveIsRefused({}, server_map, other_map, MapDialect::Standard) == message);
		CHECK(WhySaveIsRefused({}, other_map, server_map, MapDialect::Standard) == message);
		CHECK_FALSE(WhySaveIsRefused({}, other_map, other_map, MapDialect::Standard).has_value());
	}
#ifndef _WIN32
	SECTION("through a link") {
		folder.write("data/items/items.ron", "()");
		fs::create_directory_symlink(folder.path / "data" / "world", folder.path / "shortcut");
		CHECK(IsInServerFolder(folder.path / "shortcut" / "a.otbm"));
	}
#endif
}

TEST_CASE("marked_map_is_refused_anywhere", "[save_guard]") {
	const TempFolder folder;
	const fs::path copy = folder.write("maps/a.otbm", "tiles");
	CHECK_FALSE(IsInServerFolder(copy));
	CHECK(
		WhySaveIsRefused({}, copy, copy, MapDialect::TfsRust)
		== "Saving TFS-RUST maps is switched off until the editor can do it without loss."
	);
	CHECK(WhySaveIsRefused({}, {}, copy, MapDialect::TfsRust).has_value());
}

TEST_CASE("marker_of_running_editor_is_ignored", "[save_guard]") {
	const TempFolder folder;
	const fs::path running = CrashMarker::PathFor(folder.path, 111);
	const fs::path crashed = CrashMarker::PathFor(folder.path, 222);
	const fs::path shared_marker = folder.path / ".saving.txt";
	CHECK(running.filename() == ".saving-111.txt");

	for (const fs::path& marker : {running, crashed, shared_marker}) {
		folder.write(marker.filename(), "a.otbm~\n\na-spawn.xml~\n");
	}
	folder.write(".saving-notes.txt", "not a marker");
	folder.write(".saving-.txt", "not a marker");

	const auto is_running = [](uint32_t process_id) { return process_id == 111; };
	auto found = CrashMarker::FindAbandoned(folder.path, is_running);
	std::ranges::sort(found);
	CHECK(found == std::vector{crashed, shared_marker});

	CHECK(CrashMarker::Take(shared_marker) == std::vector<std::string>{"a.otbm~", "", "a-spawn.xml~"});
	CHECK(CrashMarker::FindAbandoned(folder.path, is_running) == std::vector{crashed});
}

TEST_CASE("marker_with_our_own_process_id_is_from_an_earlier_run", "[save_guard]") {
	const TempFolder folder;
	const fs::path marker = CrashMarker::PathFor(folder.path, CrashMarker::CurrentProcessId());
	folder.write(marker.filename(), "a.otbm~\n");

	CHECK(CrashMarker::FindAbandoned(folder.path) == std::vector{marker});
	CHECK(CrashMarker::FindAbandoned(folder.path / "missing").empty());
}

TEST_CASE("process_check_knows_this_process", "[save_guard]") {
	CHECK(CrashMarker::IsProcessRunning(CrashMarker::CurrentProcessId()));
	// Above the highest process id of Linux, and never a multiple of four as on Windows.
	CHECK_FALSE(CrashMarker::IsProcessRunning(0x7FFFFFFF));
	CHECK_FALSE(CrashMarker::IsProcessRunning(0));
}
