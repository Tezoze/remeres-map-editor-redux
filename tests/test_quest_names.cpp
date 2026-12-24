#include "quest/quest_names.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::quest;
using namespace rme::quest::samples;
using Catch::Matchers::ContainsSubstring;
using SaveResult = QuestNames::SaveResult;

namespace {

	using Numbers = std::vector<uint32_t>;
	const std::string MAP = "forgotten.otbm";
	const Position DOOR(32569, 32023, 6);
	const Position CHEST(32569, 32024, 6);

	/// The data folder of a server, without the folder "editor".
	class DataFolder {
	public:
		fs::path data
			= fs::temp_directory_path() / std::format("rme-quest-names-{}", std::chrono::steady_clock::now().time_since_epoch().count());
		fs::path file = data / "editor" / "quests.json";

		DataFolder() {
			fs::create_directories(data);
		}
		~DataFolder() {
			std::error_code ec;
			fs::remove_all(data, ec);
		}
		DataFolder(const DataFolder&) = delete;
		DataFolder& operator=(const DataFolder&) = delete;

		void write(std::string_view text) const {
			fs::create_directories(file.parent_path());
			std::ofstream(file, std::ios::binary) << text;
		}
		[[nodiscard]] std::string text() const {
			std::ifstream in(file, std::ios::binary);
			return {std::istreambuf_iterator<char>(in), {}};
		}
		[[nodiscard]] QuestNames load() const {
			auto names = QuestNames::Load(file);
			INFO((names ? std::string() : names.error()));
			REQUIRE(names);
			return std::move(*names);
		}
		[[nodiscard]] std::string errorOf(std::string_view content) const {
			write(content);
			const auto names = QuestNames::Load(file);
			REQUIRE_FALSE(names);
			CHECK(text() == content);
			return names.error();
		}
	};

	/// The quests that come out of the corrections: {40, 41, 42} belong together by themselves, and so do {60, 61}.
	std::vector<Numbers> questsWith(const QuestNames& names) {
		Sample sample;
		sample.server.npc("Kevin", rule(words("a"), sets(40, 1) + sets(41, 1) + sets(42, 1)) + rule(words("b"), sets(60, 1) + sets(61, 1)));
		sample.corrections = names.forMap(MAP);
		std::vector<Numbers> all;
		for (const Quest& quest : sample.book().quests) {
			all.push_back(quest.numbers);
		}
		return all;
	}

} // namespace

TEST_CASE("writes_and_reads_back", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	names.nameQuest(Numbers{227, 228, 229}, "Postman");
	names.hideQuest(Numbers{300, 301}, true);
	names.nameRow(Numbers{249, 248}, "Bef\xC3\xB6rderung");
	names.joinQuests(280, 278);
	names.takeApart(Numbers{100, 101, 102}, Numbers{102, 101});
	names.linkDoor(MAP, CHEST, DOOR);
	REQUIRE(names.save() == SaveResult::Saved);

	const Corrections read = folder.load().forMap(MAP);
	REQUIRE(read.quests.size() == 2);
	CHECK(read.quests[0].number == 227);
	CHECK(read.quests[0].name == "Postman");
	CHECK_FALSE(read.quests[0].hidden);
	CHECK(read.quests[1].number == 300);
	CHECK(read.quests[1].name.empty());
	CHECK(read.quests[1].hidden);
	REQUIRE(read.rows.size() == 1);
	CHECK(read.rows[0].numbers == Numbers{248, 249});
	CHECK(read.rows[0].name == "Bef\xC3\xB6rderung");
	CHECK(read.together == std::vector<Numbers>{{278, 280}});
	CHECK(read.apart == std::vector<Numbers>{{101, 102}});
	REQUIRE(read.doors.size() == 1);
	CHECK(read.doors[0].door == DOOR);
	CHECK(read.doors[0].chest == CHEST);
	// Nothing but the file itself is left behind.
	CHECK(std::distance(fs::directory_iterator(folder.file.parent_path()), {}) == 1);
}

TEST_CASE("missing_file_is_empty_and_not_created", "[names]") {
	const DataFolder folder;
	const Corrections none = folder.load().forMap(MAP);
	CHECK(none.quests.empty());
	CHECK(none.rows.empty());
	CHECK(none.together.empty());
	CHECK(none.apart.empty());
	CHECK(none.doors.empty());
	CHECK(fs::is_empty(folder.data));
}

TEST_CASE("unknown_fields_stay", "[names]") {
	const DataFolder folder;
	folder.write(R"({ "version": 1, "colour": { "b": 1.5, "a": [true, null] },
		"quests": [ { "number": 227, "name": "Postman", "note": "ask Kevin" } ],
		"rows": [ { "numbers": [248, 249], "name": "Ranks", "icon": 3 } ],
		"doors": { "forgotten.otbm": [ { "door": [1, 2, 7], "chest": [2, 2, 7], "sure": true } ] } })");
	QuestNames names = folder.load();
	names.nameQuest(Numbers{227}, "Post");
	names.joinRows(Numbers{248, 249}, Numbers{250});
	REQUIRE(names.save() == SaveResult::Saved);
	const std::string text = folder.text();
	CHECK_THAT(text, ContainsSubstring("\"Post\"") && ContainsSubstring("\"note\": \"ask Kevin\""));
	CHECK_THAT(text, ContainsSubstring("\"icon\": 3") && ContainsSubstring("\"sure\": true"));
	// In the order they had.
	CHECK_THAT(text, ContainsSubstring("\"b\": 1.5"));
	CHECK(text.find("\"b\"") < text.find("\"a\""));

	// An entry with such a field stays, even when nothing else is left in it.
	names.nameQuest(Numbers{227}, "");
	REQUIRE(names.save() == SaveResult::Saved);
	CHECK_THAT(folder.text(), ContainsSubstring("ask Kevin"));
}

TEST_CASE("damaged_file_is_not_overwritten", "[names]") {
	const DataFolder folder;
	CHECK_THAT(folder.errorOf("{ \"version\": 1,\n  \"quests\": [\n<<<<<<< HEAD\n ] }\n"), ContainsSubstring("line 3"));
	CHECK_THAT(folder.errorOf(""), ContainsSubstring("line 1"));
	// Valid JSON, but not what belongs there.
	CHECK_THAT(folder.errorOf("[]"), ContainsSubstring("object"));
	CHECK_THAT(
		folder.errorOf(R"({ "version": 1, "quests": [ { "number": 1 }, { "number": "227" } ] })"),
		ContainsSubstring("quests[1].number")
	);
	CHECK_THAT(folder.errorOf(R"({ "version": 1, "quests": [ { "name": "Postman" } ] })"), ContainsSubstring("quests[0].number"));
	CHECK_THAT(folder.errorOf(R"({ "version": 1, "together": [ [1, -2] ] })"), ContainsSubstring("together[0][1]"));
	CHECK_THAT(folder.errorOf(R"({ "version": 1, "apart": [ [4294967296] ] })"), ContainsSubstring("apart[0][0]"));
	CHECK_THAT(
		folder.errorOf(R"({ "version": 1, "doors": { "a.otbm": [ { "door": [1, 2], "chest": [1, 2, 3] } ] } })"),
		ContainsSubstring("doors.a.otbm[0].door")
	);
}

TEST_CASE("folder_in_place_of_the_file_is_an_error", "[names]") {
	const DataFolder folder;
	fs::create_directories(folder.file);
	CHECK_FALSE(QuestNames::Load(folder.file));
}

TEST_CASE("newer_version_is_refused", "[names]") {
	const DataFolder folder;
	CHECK_THAT(folder.errorOf(R"({ "version": 2, "quests": {} })"), ContainsSubstring("newer"));
	CHECK_THAT(folder.errorOf(R"({ "quests": [] })"), ContainsSubstring("version"));
}

TEST_CASE("changed_file_is_reported", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	names.nameQuest(Numbers{227}, "Postman");

	// Somebody else made the file in the meantime.
	const std::string theirs = "{ \"version\": 1, \"note\": \"theirs\" }";
	folder.write(theirs);
	CHECK(names.save() == SaveResult::ChangedByOthers);
	CHECK(folder.text() == theirs);

	CHECK(names.save(true) == SaveResult::Saved);
	CHECK(folder.load().forMap(MAP).quests.size() == 1);
	// What it wrote itself is no change by others.
	names.hideQuest(Numbers{227}, true);
	CHECK(names.save() == SaveResult::Saved);

	fs::remove(folder.file);
	CHECK(names.save() == SaveResult::ChangedByOthers);
	CHECK_FALSE(fs::exists(folder.file));
}

TEST_CASE("failed_save_is_said", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	names.nameQuest(Numbers{227}, "Postman");
	SECTION("the data folder is gone, and is not made again") {
		fs::remove_all(folder.data);
		CHECK(names.save() == SaveResult::Failed);
		CHECK_FALSE(fs::exists(folder.data));
	}
	SECTION("a file stands where the folder should be") {
		std::ofstream(folder.data / "editor") << "x";
		CHECK(names.save() == SaveResult::Failed);
	}
}

TEST_CASE("quest_has_one_name", "[names]") {
	const DataFolder folder;
	folder.write(R"({ "version": 1, "quests": [ { "number": 228, "name": "Post", "hidden": true }, { "number": 230, "name": "Old" } ] })");
	QuestNames names = folder.load();
	const Numbers quest{227, 228, 230};
	// The entry that counts is changed, whichever number it names.
	names.nameQuest(quest, "Postman");
	const Corrections named = names.forMap(MAP);
	REQUIRE(named.quests.size() == 2);
	CHECK(named.quests[0].number == 228);
	CHECK(named.quests[0].name == "Postman");
	CHECK(named.quests[0].hidden);

	// Taking away both does not bring back the name of the other entry.
	names.nameQuest(quest, "");
	names.hideQuest(quest, false);
	CHECK(names.forMap(MAP).quests.at(0).name.empty());

	// An entry that says nothing is not kept.
	names.nameQuest(Numbers{300}, "Explorers");
	CHECK(names.forMap(MAP).quests.size() == 3);
	names.nameQuest(Numbers{300}, "");
	CHECK(names.forMap(MAP).quests.size() == 2);
}

TEST_CASE("join_after_apart", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	REQUIRE(questsWith(names) == std::vector<Numbers>{{40, 41, 42}, {60, 61}});

	SECTION("taken apart, then joined again") {
		names.takeApart(Numbers{40, 41, 42}, Numbers{41});
		CHECK(questsWith(names) == std::vector<Numbers>{{40, 42}, {41}, {60, 61}});
		names.joinQuests(41, 40);
		CHECK(questsWith(names) == std::vector<Numbers>{{40, 41, 42}, {60, 61}});
	}
	SECTION("joined, then taken apart again") {
		names.joinQuests(42, 60);
		CHECK(questsWith(names) == std::vector<Numbers>{{40, 41, 42, 60, 61}});
		names.takeApart(Numbers{40, 41, 42, 60, 61}, Numbers{60, 61});
		CHECK(questsWith(names) == std::vector<Numbers>{{40, 41, 42}, {60, 61}});
	}
	SECTION("the rest of a joined quest stays together") {
		names.joinQuests(42, 60);
		names.takeApart(Numbers{40, 41, 42, 60, 61}, Numbers{42, 60});
		CHECK(questsWith(names) == std::vector<Numbers>{{40, 41, 61}, {42, 60}});
	}
	SECTION("two parts taken out and joined are one part") {
		names.takeApart(Numbers{40, 41, 42}, Numbers{41});
		names.takeApart(Numbers{40, 42}, Numbers{42});
		names.joinQuests(41, 42);
		CHECK(questsWith(names) == std::vector<Numbers>{{40}, {41, 42}, {60, 61}});
		const Corrections kept = names.forMap(MAP);
		CHECK(kept.apart == std::vector<Numbers>{{41, 42}});
		CHECK(kept.together.empty());
	}
	SECTION("a number of a part taken out before is taken out of it") {
		names.takeApart(Numbers{40, 41, 42}, Numbers{41, 42});
		names.takeApart(Numbers{41, 42}, Numbers{42});
		CHECK(questsWith(names) == std::vector<Numbers>{{40}, {41}, {42}, {60, 61}});
	}
	// What is kept says the same in any order, so writing it sorted changes nothing.
	const std::vector<Numbers> before = questsWith(names);
	REQUIRE(names.save() == SaveResult::Saved);
	CHECK(questsWith(folder.load()) == before);
}

TEST_CASE("wishes_that_say_nothing_are_not_kept", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	names.joinQuests(40, 40);
	names.takeApart(Numbers{40, 41}, Numbers{});
	names.takeApart(Numbers{40, 41}, Numbers{40, 41});
	names.nameRow(Numbers{40}, "");
	const Corrections kept = names.forMap(MAP);
	CHECK(kept.together.empty());
	CHECK(kept.apart.empty());
	CHECK(kept.rows.empty());
}

TEST_CASE("split_gives_single_rows", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	names.nameRow(Numbers{249}, "Ranks");
	names.joinRows(Numbers{248}, Numbers{249});
	names.joinRows(Numbers{248, 249}, Numbers{250});
	REQUIRE(names.forMap(MAP).rows.size() == 1);
	CHECK(names.forMap(MAP).rows[0].numbers == Numbers{248, 249, 250});
	CHECK(names.forMap(MAP).rows[0].name == "Ranks");
	names.nameRow(Numbers{227}, "Tour");
	names.splitRow(Numbers{248, 249, 250});
	REQUIRE(names.forMap(MAP).rows.size() == 1);
	CHECK(names.forMap(MAP).rows[0].name == "Tour");
}

TEST_CASE("row_keeps_numbers_of_other_versions", "[names]") {
	const DataFolder folder;
	folder.write(R"({ "version": 1, "rows": [ { "numbers": [248, 249, 900, 901], "name": "Ranks" } ] })");
	QuestNames names = folder.load();
	// The window only knows the numbers of the version it shows.
	names.nameRow(Numbers{248, 249}, "Advancement");
	REQUIRE(names.forMap(MAP).rows.size() == 1);
	CHECK(names.forMap(MAP).rows[0].numbers == Numbers{248, 249, 900, 901});
	names.splitRow(Numbers{248, 249});
	REQUIRE(names.forMap(MAP).rows.size() == 1);
	CHECK(names.forMap(MAP).rows[0].numbers == Numbers{900, 901});
}

TEST_CASE("one_number_of_another_version_keeps_the_name", "[names]") {
	const DataFolder folder;
	folder.write(R"({ "version": 1, "rows": [ { "numbers": [248, 249, 900], "name": "Ranks", "icon": 3 },
		{ "numbers": [10, 11, 901] } ] })");
	QuestNames names = folder.load();
	names.splitRow(Numbers{248, 249});
	names.splitRow(Numbers{10, 11});
	REQUIRE(names.forMap(MAP).rows.size() == 1);
	CHECK(names.forMap(MAP).rows[0].numbers == Numbers{900});
	CHECK(names.forMap(MAP).rows[0].name == "Ranks");
	REQUIRE(names.save() == SaveResult::Saved);
	CHECK_THAT(folder.text(), ContainsSubstring("\"icon\": 3"));
}

TEST_CASE("doors_belong_to_a_map", "[names]") {
	const DataFolder folder;
	QuestNames names = folder.load();
	const Position other_door(1, 2, 7);
	const Position other_chest(5, 2, 7);
	names.linkDoor(MAP, CHEST, DOOR);
	names.linkDoor("map750.otbm", CHEST, other_door);
	CHECK(names.forMap(MAP).doors.at(0).door == DOOR);
	CHECK(names.forMap("map750.otbm").doors.at(0).door == other_door);
	CHECK(names.forMap("new.otbm").doors.empty());

	// A chest is behind one door, but a door may guard several chests.
	names.linkDoor(MAP, CHEST, other_door);
	names.linkDoor(MAP, other_chest, other_door);
	REQUIRE(names.forMap(MAP).doors.size() == 2);
	CHECK(names.forMap(MAP).doors[0].door == other_door);
	names.linkDoor(MAP, CHEST, std::nullopt);
	REQUIRE(names.forMap(MAP).doors.size() == 1);
	CHECK(names.forMap(MAP).doors[0].chest == other_chest);
}

TEST_CASE("same_content_same_bytes", "[names]") {
	const DataFolder first;
	const DataFolder second;
	QuestNames a = first.load();
	a.nameQuest(Numbers{227}, "Postman");
	a.nameQuest(Numbers{100}, "Tombs");
	a.joinRows(Numbers{248}, Numbers{249});
	a.nameRow(Numbers{230}, "Bones");
	a.joinQuests(5, 6);
	a.joinQuests(1, 9);
	a.linkDoor(MAP, CHEST, DOOR);
	a.linkDoor(MAP, DOOR, CHEST);
	QuestNames b = second.load();
	b.linkDoor(MAP, DOOR, CHEST);
	b.linkDoor(MAP, CHEST, DOOR);
	b.joinQuests(9, 1);
	b.joinQuests(6, 5);
	b.nameRow(Numbers{230}, "Bones");
	b.joinRows(Numbers{249}, Numbers{248});
	b.nameQuest(Numbers{100}, "Tombs");
	b.nameQuest(Numbers{227}, "Postman");
	REQUIRE(a.save() == SaveResult::Saved);
	REQUIRE(b.save() == SaveResult::Saved);
	CHECK(first.text() == second.text());
	CHECK_THAT(first.text(), ContainsSubstring("\n\t\"quests\": [\n\t\t{\n\t\t\t\"number\": 100,"));
	CHECK(first.text().ends_with("}\n"));

	// Reading and writing alone changes no byte.
	const std::string before = first.text();
	QuestNames again = first.load();
	REQUIRE(again.save() == SaveResult::Saved);
	CHECK(first.text() == before);
}
