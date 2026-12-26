#include "quest/quest_loader.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	class DataFolder {
	public:
		fs::path data
			= fs::temp_directory_path() / std::format("rme-quest-loader-{}", std::chrono::steady_clock::now().time_since_epoch().count());

		DataFolder() {
			fs::create_directories(data / "npc" / "scripts");
		}
		~DataFolder() {
			std::error_code ec;
			fs::remove_all(data, ec);
		}
		DataFolder(const DataFolder&) = delete;
		DataFolder& operator=(const DataFolder&) = delete;

		void npc(const std::string& name, const std::string& rules) const {
			std::ofstream(data / "npc" / "scripts" / (name + ".lua"))
				<< std::format("local npc = NpcType(\"{}\")\nnpc:dialogue(NpcDialogue({{ rules = {{\n{}\n}} }}))\n", name, rules);
		}
		/// `name` is below the data folder.
		void file(const std::string& name, const std::string& text) const {
			fs::create_directories((data / name).parent_path());
			std::ofstream(data / name) << text;
		}
		[[nodiscard]] QuestSource source(uint32_t version = 772) const {
			return {.root = data, .version = version, .places = {}};
		}
	};

	bool waitFor(const QuestLoader& loader) {
		for (int i = 0; i < 1000 && loader.isBusy(); ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		return !loader.isBusy();
	}

	const std::string TWO_QUESTS = HELLO + rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b"), sets(50, 1));

} // namespace

TEST_CASE("reads_and_walks_in_the_background", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	std::atomic<int> news = 0;
	QuestLoader loader([&] { ++news; });
	CHECK_FALSE(loader.isBusy());
	CHECK(loader.book() == nullptr);
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	REQUIRE(loader.book()->quests.size() == 2);
	REQUIRE(loader.walksOf(0));
	CHECK(loader.walksOf(0)->walks.size() == 1);
	CHECK(loader.walksOf(1));
	CHECK(loader.walksOf(2) == nullptr);
	loader.stop();
	// The book, two quests, and the end.
	CHECK(news == 4);
}

TEST_CASE("groups_again_without_reading_again", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	QuestLoader loader([] {});
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	// Somebody edits the file in the meantime: only "read again" shows it.
	fs::remove(folder.data / "npc" / "scripts" / "Kevin.lua");
	Corrections joined;
	joined.together = {{40, 50}};
	loader.rebuild(joined);
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->quests.size() == 1);
	CHECK(loader.walksOf(0));

	loader.read(folder.source(), joined);
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->quests.empty());
}

TEST_CASE("talks_are_joined_once", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	fs::create_directories(folder.data / "quests");
	std::ofstream(folder.data / "quests" / "q.lua") << "return { name = \"Q\", numbers = { a = 70 }, steps = { { name = \"S\", npc = "
													   "\"Kevin\", answers = { { words = \"x\", sets = { a = 1 } } } } } }";
	QuestLoader loader([] {});
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	REQUIRE(loader.book()->npcs.npcs.at(0).rules.size() == 4);
	REQUIRE(loader.book()->quest_files.quests.size() == 1);
	loader.rebuild({});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->npcs.npcs.at(0).rules.size() == 4);
	CHECK(loader.book()->quest_files.quests.size() == 1);
}

TEST_CASE("script_logs_stay_when_grouped_again", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	fs::create_directories(folder.data / "scripts" / "quests");
	std::ofstream(folder.data / "scripts" / "quests" / "a.lua") << "Game.createQuest('The Hunt', { missions = {} }):register()";
	QuestLoader loader([] {});
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	REQUIRE(loader.book()->script_logs.logs.size() == 1);
	loader.rebuild({});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	REQUIRE(loader.book()->script_logs.logs.size() == 1);
	CHECK(loader.book()->script_logs.logs[0].name == "The Hunt");
	CHECK(loader.book()->script_logs.files.size() == 1);
}

TEST_CASE("correction_while_still_reading_is_not_lost", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	Corrections joined;
	joined.together = {{40, 50}};
	QuestLoader loader([] {});
	for (int i = 0; i < 20; ++i) {
		loader.read(folder.source(), {});
		loader.rebuild(joined);
		REQUIRE(waitFor(loader));
		REQUIRE(loader.book());
		CHECK(loader.book()->quests.size() == 1);
	}
}

TEST_CASE("another_version_replaces_the_first", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	fs::create_directories(folder.data / "versions" / "860" / "npc" / "scripts");
	fs::copy_file(folder.data / "npc" / "scripts" / "Kevin.lua", folder.data / "versions" / "860" / "npc" / "scripts" / "Kevin.lua");
	QuestLoader loader([] {});
	for (int i = 0; i < 20; ++i) {
		loader.read(folder.source(772), {});
		loader.read(folder.source(860), {});
	}
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->npcs.files.at(0).layer == 860);
}

TEST_CASE("nothing_is_reported_after_a_stop", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	std::atomic<int> news = 0;
	for (int i = 0; i < 20; ++i) {
		QuestLoader loader([&] { ++news; });
		loader.read(folder.source(), {});
		loader.stop();
		const int before = news;
		CHECK_FALSE(loader.isBusy());
		std::this_thread::yield();
		CHECK(news == before);
	}
	// Going away while it reads is a stop as well.
	QuestLoader([] {}).read(folder.source(), {});
}

TEST_CASE("missing_folder_gives_an_empty_book", "[loader]") {
	QuestLoader loader([] {});
	loader.read({.root = "/there/is/no/such/folder", .version = 772, .places = {}}, {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->quests.empty());
}

TEST_CASE("nothing_is_left_after_clear", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	QuestLoader loader([] {});
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	loader.clear();
	CHECK_FALSE(loader.book());
	CHECK_FALSE(loader.walksOf(0));
	CHECK_FALSE(loader.isBusy());
}

TEST_CASE("broken_table_does_not_hide_other_quests", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	folder.npc("Broken", "{ when = {} actions = {} }");
	QuestLoader loader([] {});
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	CHECK(loader.error().empty());
	REQUIRE(loader.book());
	CHECK(loader.book()->quests.size() == 2);
	CHECK(loader.book()->npcs.problems.size() == 1);
}

TEST_CASE("findings_come_with_the_book", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", HELLO + rule(words("a") + asks(40, "=", 6), sets(40, 1)));
	QuestLoader loader([] {});
	CHECK(loader.findings().empty());
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.findings().size() == 1);
	CHECK(loader.findings()[0].kind == Finding::Kind::NeverTrue);
	loader.clear();
	CHECK(loader.findings().empty());
}

TEST_CASE("findings_are_new_after_a_correction", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS + rule(words("c") + asks(50, "=", 6), "{ say = \"No.\" }"));
	QuestLoader loader([] {});
	loader.read(folder.source(), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.findings().size() == 1);
	CHECK(loader.findings()[0].quest == 50);
	Corrections joined;
	joined.together = {{40, 50}};
	loader.rebuild(joined);
	REQUIRE(waitFor(loader));
	REQUIRE(loader.findings().size() == 1);
	CHECK(loader.findings()[0].quest == 40);
}

TEST_CASE("read_again_sees_a_new_file", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	QuestLoader loader([] {});
	QuestSource source = folder.source();
	source.places.doors.push_back({.number = 40, .value = 1, .at = Position(1, 2, 7)});
	loader.read(source, {});
	REQUIRE(waitFor(loader));
	CHECK(loader.files().npcs.size() == 1);
	CHECK(loader.files().quests.empty());
	fs::create_directories(folder.data / "quests");
	std::ofstream(folder.data / "quests" / "q.lua") << "return { name = 'Q', numbers = { a = 60 }, steps = { { name = 'S', npc = 'Kevin', "
													   "answers = { { words = 'q', sets = { a = 1 } } } } } }";
	loader.readAgain({});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->quests.size() == 3);
	CHECK(loader.book()->places.doors.size() == 1);
	CHECK(loader.files().quests.size() == 1);
	loader.rebuild({});
	REQUIRE(waitFor(loader));
	CHECK(loader.files().quests.size() == 1);
	loader.clear();
	CHECK(loader.files().quests.empty());
}

namespace {

	const std::string BASE_ITEMS = "ItemCatalog(items: [Item(id: 200, name: \"boots\", slot_type: Feet)])";
	const std::string ADDS_300 = "ItemChanges(changed: [], added: [Item(id: 300, name: \"hat\", slot_type: Head)])";
	const std::string WANTS_300 = "return { name = 'Q', numbers = { a = 60 }, steps = { { name = 'S', npc = 'Kevin', "
								  "answers = { { words = 'q', wears = { { id = 300 } }, sets = { a = 1 } } } } } }";

} // namespace

TEST_CASE("items_of_the_chosen_version", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	folder.file("quests/q.lua", WANTS_300);
	folder.file("items/items.ron", BASE_ITEMS);
	folder.file("versions/860/item_changes.ron", ADDS_300);
	QuestLoader loader([] {});
	loader.read(folder.source(860), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->lists.items.items.size() == 2);
	CHECK(loader.book()->quest_files.quests.size() == 1);

	loader.read(folder.source(772), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->quest_files.quests.empty());
	REQUIRE(loader.book()->quest_files.problems.size() == 1);
	CHECK(loader.book()->quest_files.problems[0].error.message.contains("there is no item 300"));
}

TEST_CASE("items_are_read_again", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	folder.file("quests/q.lua", WANTS_300);
	folder.file("items/items.ron", BASE_ITEMS);
	QuestLoader loader([] {});
	loader.read(folder.source(860), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->quest_files.quests.empty());
	folder.file("versions/860/item_changes.ron", ADDS_300);
	// Grouping again reads nothing, and forgets nothing.
	loader.rebuild({});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->lists.items.items.size() == 1);
	loader.readAgain({});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->lists.items.items.size() == 2);
	CHECK(loader.book()->quest_files.quests.size() == 1);
}

TEST_CASE("unread_item_files_leave_the_quest_and_say_so", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	folder.file("quests/q.lua", WANTS_300);
	QuestLoader loader([] {});
	const auto finding_after_reading = [&] {
		loader.read(folder.source(860), {});
		REQUIRE(waitFor(loader));
		REQUIRE(loader.book());
		CHECK_FALSE(loader.book()->lists.items.isKnown());
		CHECK(loader.book()->quest_files.quests.size() == 1);
		std::string text;
		for (const Finding& finding : loader.findings()) {
			if (finding.text.starts_with("worn items were not checked: ")) {
				text += finding.text;
			}
		}
		return text;
	};
	CHECK(finding_after_reading() == "worn items were not checked: items.ron: the file cannot be read");
	folder.file("items/items.ron", BASE_ITEMS);
	folder.file("versions/860/item_changes.ron", "ItemChanges(added: [");
	CHECK(finding_after_reading().starts_with("worn items were not checked: item_changes.ron: "));
}

TEST_CASE("outfits_are_read_again", "[loader]") {
	const DataFolder folder;
	folder.npc("Kevin", TWO_QUESTS);
	folder.file(
		"quests/q.lua",
		"return { name = 'Q', numbers = { a = 60 }, steps = { { name = 'S', npc = 'Kevin', "
		"answers = { { words = 'q', sets = { a = 1 }, gives_outfit = { looks = { 7 } } } } } } }"
	);
	QuestLoader loader([] {});
	loader.read(folder.source(860), {});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK_FALSE(loader.book()->lists.outfits.isKnown());
	CHECK(loader.book()->quest_files.quests.size() == 1);
	CHECK(std::ranges::any_of(loader.findings(), [](const Finding& finding) {
		return finding.text.starts_with("outfits were not checked: ");
	}));

	folder.file("XML/outfits.xml", "<outfits><outfit type=\"1\" looktype=\"8\" name=\"Eight\" /></outfits>");
	loader.readAgain({});
	REQUIRE(waitFor(loader));
	REQUIRE(loader.book());
	CHECK(loader.book()->lists.outfits.outfits.size() == 1);
	REQUIRE(loader.book()->quest_files.problems.size() == 1);
	CHECK(loader.book()->quest_files.problems[0].error.message.contains("there is no outfit 7"));
}
