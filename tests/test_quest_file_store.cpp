#include "quest/quest_file_store.h"

#include "editor/persistence/crash_marker.h"
#include "quest/quest_file_writer.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>

using namespace rme::quest;
using Catch::Matchers::ContainsSubstring;
namespace fs = std::filesystem;

namespace {

	/// A folder with "data" in it, gone at the end.
	class Folder {
	public:
		Folder() {
			fs::create_directories(data());
		}
		~Folder() {
			std::error_code ec;
			fs::remove_all(root_, ec);
		}
		Folder(const Folder&) = delete;
		Folder& operator=(const Folder&) = delete;

		[[nodiscard]] fs::path data() const {
			return root_ / "data";
		}
		fs::path write(std::string_view text) const {
			const fs::path file = data() / "q.lua";
			std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
			return file;
		}

	private:
		fs::path root_ = fs::temp_directory_path() / std::format("rme-quest-store-{}", CrashMarker::CurrentProcessId());
	};

	const std::string PLAIN = "-- top\nreturn {\n\tname = \"Q\",\n\n\tsteps = {},\n}\n";

	std::string withLineEnds(std::string text) {
		for (size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', at + 2)) {
			text.replace(at, 1, "\r\n");
		}
		return text;
	}

} // namespace

TEST_CASE("saves_what_it_opened", "[quest]") {
	const Folder folder;
	const fs::path file = folder.write(PLAIN);
	auto opened = QuestFileStore::Open(file);
	REQUIRE(opened);
	CHECK_FALSE(opened->changes_layout);
	CHECK(opened->store.save(opened->quest) == SaveResult::Saved);
	CHECK(ReadWholeFile(file) == PLAIN);
	opened->quest.name = "R";
	CHECK(opened->store.save(opened->quest) == SaveResult::Saved);
	CHECK_THAT(ReadWholeFile(file).value(), ContainsSubstring("name = \"R\""));

	const auto other = QuestFileStore::Open(folder.write("return { name = 'Q', steps = {} }"));
	REQUIRE(other);
	CHECK(other->changes_layout);
}

TEST_CASE("keeps_windows_line_ends", "[quest]") {
	const Folder folder;
	const fs::path file = folder.write(withLineEnds(PLAIN));
	auto opened = QuestFileStore::Open(file);
	REQUIRE(opened);
	CHECK_FALSE(opened->changes_layout);
	opened->quest.name = "a\nb";
	REQUIRE(opened->store.save(opened->quest) == SaveResult::Saved);
	CHECK(ReadWholeFile(file) == withLineEnds("-- top\nreturn {\n\tname = \"a\\nb\",\n\n\tsteps = {},\n}\n"));
}

TEST_CASE("does_not_open_what_it_would_damage", "[quest]") {
	const Folder folder;
	const auto comment = QuestFileStore::Open(folder.write("return {\n name = 'Q', -- behind\n steps = {} }"));
	REQUIRE_FALSE(comment);
	CHECK_THAT(comment.error(), ContainsSubstring("line 2 would be lost"));
	const auto mistake = QuestFileStore::Open(folder.write("return {\n name = 'Q',\n steps = {}, colour = 1 }"));
	REQUIRE_FALSE(mistake);
	CHECK_THAT(mistake.error(), ContainsSubstring("line 3: there is no field \"colour\""));
	CHECK_FALSE(QuestFileStore::Open(folder.data() / "none.lua"));
	CHECK_FALSE(QuestFileStore::Open(folder.data()));
}

TEST_CASE("sees_changes_of_others", "[quest]") {
	const Folder folder;
	const fs::path file = folder.write(PLAIN);
	auto opened = QuestFileStore::Open(file);
	REQUIRE(opened);
	folder.write("somebody else");
	CHECK(opened->store.save(opened->quest) == SaveResult::ChangedByOthers);
	CHECK(ReadWholeFile(file) == "somebody else");
	CHECK(opened->store.save(opened->quest, true) == SaveResult::Saved);
	CHECK(ReadWholeFile(file) == PLAIN);
	CHECK(opened->store.save(opened->quest) == SaveResult::Saved);

	fs::remove(file);
	CHECK(opened->store.save(opened->quest) == SaveResult::ChangedByOthers);
	CHECK_FALSE(fs::exists(file));

	QuestFileStore fresh = QuestFileStore::New(file);
	folder.write("in between");
	CHECK(fresh.save(opened->quest) == SaveResult::ChangedByOthers);
	CHECK(ReadWholeFile(file) == "in between");
}

TEST_CASE("failed_save_leaves_the_old_file", "[quest]") {
	const Folder folder;
	const fs::path file = folder.write(PLAIN);
	auto opened = QuestFileStore::Open(file);
	REQUIRE(opened);
	fs::create_directory(folder.data() / "q.lua.tmp");
	opened->quest.name = "R";
	CHECK(opened->store.save(opened->quest) == SaveResult::Failed);
	CHECK(ReadWholeFile(file) == PLAIN);
	CHECK(fs::is_directory(folder.data() / "q.lua.tmp"));
}

TEST_CASE("link_stays_a_link", "[quest]") {
	const Folder folder;
	const fs::path file = folder.write(PLAIN);
	const fs::path link = folder.data() / "link.lua";
	std::error_code ec;
	fs::create_symlink(file, link, ec);
	if (ec) {
		SKIP("this system makes no links");
	}
	auto opened = QuestFileStore::Open(link);
	REQUIRE(opened);
	opened->quest.name = "R";
	REQUIRE(opened->store.save(opened->quest) == SaveResult::Saved);
	CHECK(fs::is_symlink(link));
	CHECK_THAT(ReadWholeFile(file).value(), ContainsSubstring("name = \"R\""));
}

TEST_CASE("permissions_stay", "[quest]") {
	const Folder folder;
	const fs::path file = folder.write(PLAIN);
	fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write);
	const fs::perms before = fs::status(file).permissions();
	auto opened = QuestFileStore::Open(file);
	REQUIRE(opened);
	REQUIRE(opened->store.save(opened->quest) == SaveResult::Saved);
	CHECK(fs::status(file).permissions() == before);
}

TEST_CASE("new_file_makes_its_folder", "[quest]") {
	const Folder folder;
	QuestFile quest;
	quest.name = "New";
	const fs::path file = folder.data() / "quests" / "own" / "new.lua";
	QuestFileStore store = QuestFileStore::New(file);
	CHECK(store.save(quest) == SaveResult::Saved);
	CHECK(ReadWholeFile(file) == WriteQuestFile(quest).text);
	CHECK(store.save(quest) == SaveResult::Saved);

	QuestFileStore lost = QuestFileStore::New(folder.data() / "gone" / "quests" / "own" / "new.lua");
	CHECK(lost.save(quest) == SaveResult::Failed);
	CHECK_FALSE(fs::exists(folder.data() / "gone"));
}
