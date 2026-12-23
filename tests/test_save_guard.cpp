#include "editor/persistence/crash_marker.h"
#include "editor/persistence/save_guard.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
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
	const auto reason = WhySaveIsRefused(companions);

	REQUIRE(reason.has_value());
	CHECK(reason->contains("a-house.xml"));
	CHECK_FALSE(reason->contains("a-spawn.xml"));
}

TEST_CASE("absent_companion_is_fine", "[save_guard]") {
	const std::vector<CompanionFile> companions{
		{.label = "spawns", .name = "a-spawn.xml", .state = CompanionState::Loaded},
		{.label = "houses", .name = "a-house.xml", .state = CompanionState::Absent},
	};
	CHECK_FALSE(WhySaveIsRefused(companions).has_value());
	CHECK_FALSE(WhySaveIsRefused({}).has_value());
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

	const InterruptedSave save = CrashMarker::Take(shared_marker);
	CHECK(save.map == "a.otbm");
	REQUIRE(save.backups.size() == 2);
	CHECK(save.backups[0].backup == "a.otbm~");
	CHECK(save.backups[0].target == "a.otbm");
	CHECK(save.backups[1].backup == "a-spawn.xml~");
	CHECK(save.backups[1].target == "a-spawn.xml");
	CHECK(CrashMarker::FindAbandoned(folder.path, is_running) == std::vector{crashed});
}

TEST_CASE("marker_with_our_own_process_id_is_from_an_earlier_run", "[save_guard]") {
	const TempFolder folder;
	const fs::path marker = CrashMarker::PathFor(folder.path, CrashMarker::CurrentProcessId());
	folder.write(marker.filename(), "a.otbm~\n");

	CHECK(CrashMarker::FindAbandoned(folder.path) == std::vector{marker});
	CHECK(CrashMarker::FindAbandoned(folder.path / "missing").empty());
}

TEST_CASE("recovery_puts_backups_back_under_their_own_names", "[save_guard]") {
	const TempFolder folder;
	const fs::path real = folder.path / u8"r\u00e9al";
	const fs::path link = folder.path / "a.otbm";
	fs::create_directories(real);
	folder.write(real / "h.xml~", "houses");
	folder.write(real / "h.data", "half written");
	const fs::path marker = CrashMarker::PathFor(folder.path, 222);
	CrashMarker::Write(
		marker,
		{
			.map = link,
			.backups = {
				{.backup = real / "gone.otbm~", .target = real / "gone.otbm"},
				{.backup = real / "h.xml~", .target = real / "h.data"},
			},
		}
	);

	const InterruptedSave save = CrashMarker::Take(marker);
	CHECK_FALSE(fs::exists(marker));
	CHECK(save.map == link);
	const auto failed = CrashMarker::PutBack(save);
	REQUIRE(failed.size() == 1);
	CHECK(failed[0].backup == real / "gone.otbm~");
	std::ifstream houses(real / "h.data");
	CHECK(std::string(std::istreambuf_iterator<char>(houses), {}) == "houses");
	CHECK_FALSE(fs::exists(real / "h.xml~"));
}

TEST_CASE("marker_that_was_cut_off_names_only_whole_backups", "[save_guard]") {
	const TempFolder folder;
	const fs::path marker = CrashMarker::PathFor(folder.path, 222);
	CrashMarker::Write(
		marker,
		{.map = "a.otbm", .backups = {{.backup = "a.otbm~", .target = "a.otbm"}, {.backup = "h.xml~", .target = "h.data"}}}
	);
	fs::resize_file(marker, fs::file_size(marker) - 2);
	const InterruptedSave save = CrashMarker::Take(marker);
	CHECK(save.map == "a.otbm");
	CHECK(save.backups.size() == 1);

	folder.write(marker.filename(), "\na-spawn.xml~\n");
	CHECK(CrashMarker::Take(marker).map.empty());
}

TEST_CASE("process_check_knows_this_process", "[save_guard]") {
	CHECK(CrashMarker::IsProcessRunning(CrashMarker::CurrentProcessId()));
	// Above the highest process id of Linux, and never a multiple of four as on Windows.
	CHECK_FALSE(CrashMarker::IsProcessRunning(0x7FFFFFFF));
	CHECK_FALSE(CrashMarker::IsProcessRunning(0));
}
