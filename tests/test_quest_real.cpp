#include "app/application.h"
#include "editor/persistence/crash_marker.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "quest/map_quest_places.h"
#include "quest/npc_answer.h"
#include "quest/quest_checks.h"
#include "quest/quest_draft_checks.h"
#include "quest/quest_edits.h"
#include "quest/quest_file_steps.h"
#include "quest/quest_file_store.h"
#include "quest/quest_file_writer.h"
#include "quest/quest_flow.h"
#include "quest/quest_form.h"
#include "quest/quest_play.h"
#include "quest/quest_talk.h"
#include "quest/quest_walk.h"
#include "quest/server_files.h"
#include "support/quest_report.h"
#include "support/real_client.h"
#include "support/real_files.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;
using namespace rme::quest;
using rme::quest::samples::QuestReporter;
using rme::test::RealClient;

namespace {

	using Clock = std::chrono::steady_clock;

	double secondsSince(Clock::time_point start) {
		return std::chrono::duration<double>(Clock::now() - start).count();
	}

	std::string contentOf(const fs::path& path) {
		std::ifstream in(path, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), {});
	}

	/// A copy of the files that tell about quests, and what the map says. Shared by all tests, because the map takes seconds to load.
	class RealServer {
	public:
		/// Nothing when the folders are not named.
		static const RealServer* get() {
			static const std::unique_ptr<RealServer> server = [] {
				const auto data = realFolder("RME_TFS_DATA");
				const auto client = realFolder("RME_TFS_CLIENT_772");
				return data && client ? std::unique_ptr<RealServer>(new RealServer(*data, *client)) : nullptr;
			}();
			return server.get();
		}
		~RealServer() {
			std::error_code ignored;
			fs::remove_all(folder_, ignored);
		}
		RealServer(const RealServer&) = delete;
		RealServer& operator=(const RealServer&) = delete;

		[[nodiscard]] const QuestBook& book(uint32_t version) const {
			auto known = books_.find(version);
			if (known == books_.end()) {
				const auto start = Clock::now();
				known = books_.emplace(version, bookWith(version, {})).first;
				seconds_[version] = secondsSince(start);
			}
			return known->second;
		}
		[[nodiscard]] NpcSet npcs(uint32_t version) const {
			return ReadNpcs(ListServerFiles(folder_, version), READ, {});
		}
		[[nodiscard]] QuestBook bookWith(uint32_t version, const Corrections& corrections) const {
			const ServerFiles files = ListServerFiles(folder_, version);
			NpcSet npcs = ReadNpcs(files, READ, {});
			ServerLists lists = ReadListsOf(folder_, version, READ);
			QuestFileSet quest_files = ReadQuestFiles(files, READ, npcs, lists, {});
			JoinTalks(npcs, quest_files);
			QuestBook book = BuildQuestBook(std::move(npcs), ReadScripts(files, READ, {}), std::move(quest_files), places_, corrections);
			book.script_logs = ReadScriptLogs(files, READ, {});
			book.lists = std::move(lists);
			return book;
		}
		[[nodiscard]] ServerFiles files(uint32_t version) const {
			return ListServerFiles(folder_, version);
		}
		[[nodiscard]] DraftSource draftSource(uint32_t version) const {
			return MakeDraftSource(folder_, files(version), book(version), READ);
		}
		[[nodiscard]] double secondsToRead(uint32_t version) const {
			return seconds_.at(version);
		}
		[[nodiscard]] std::string itemName(uint32_t item) const {
			const auto name = names_.find(item);
			return name == names_.end() ? std::format("item {}", item) : std::format("{} ({})", name->second, item);
		}
		/// The files whose original is not as it was when it was copied.
		[[nodiscard]] std::vector<std::string> changedOriginals() const {
			std::vector<std::string> changed;
			for (const auto& [path, stamp] : originals_) {
				if (!fs::exists(data_ / path) || stampOf(data_ / path) != stamp || contentOf(data_ / path) != contentOf(folder_ / path)) {
					changed.push_back(path.string());
				}
			}
			return changed;
		}

	private:
		using Stamp = std::pair<uintmax_t, fs::file_time_type>;

		static inline const ReadFile READ = [](const fs::path& path) { return std::optional(contentOf(path)); };

		fs::path data_;
		fs::path folder_ = fs::temp_directory_path() / std::format("rme-real-quests-{}", CrashMarker::CurrentProcessId());
		std::map<fs::path, Stamp> originals_;
		QuestPlaces places_;
		std::map<uint32_t, std::string> names_;
		mutable std::map<uint32_t, QuestBook> books_;
		mutable std::map<uint32_t, double> seconds_;

		RealServer(const fs::path& data, const fs::path& client_files) : data_(data) {
			fs::remove_all(folder_);
			for (const char* part : {"npc", "scripts", "versions", "quests", "items"}) {
				// A server without quest files has no folder for them.
				if (fs::exists(data / part)) {
					for (const auto& entry : fs::recursive_directory_iterator(data / part)) {
						copy(entry);
					}
				}
			}
			for (const auto& entry : fs::directory_iterator(data / "world")) {
				const fs::path name = entry.path().filename();
				if (name == "forgotten.otbm" || name.extension() == ".xml") {
					copy(entry);
				}
			}
			const RealClient client("TFS-RUST 7.72", client_files, data);
			Map map;
			MapVersion version(MAP_OTBM_3, CLIENT_VERSION_800);
			version.items_major = 2;
			version.dialect = MapDialect::TfsRust;
			map.convert(version);
			IOMapOTBM reader(map.getVersion());
			REQUIRE(reader.loadMap(map, FileName(wxString((folder_ / "world" / "forgotten.otbm").wstring()))));
			places_ = FindQuestPlaces(map);
			for (const ServerItemId id : g_item_definitions.allIds()) {
				if (const auto item = g_item_definitions.get(id); !item.name().empty()) {
					names_[id] = std::string(item.name());
				}
			}
		}

		static Stamp stampOf(const fs::path& path) {
			return {fs::file_size(path), fs::last_write_time(path)};
		}

		void copy(const fs::directory_entry& entry) {
			if (entry.is_regular_file()) {
				const fs::path relative = fs::relative(entry.path(), data_);
				originals_.emplace(relative, stampOf(entry.path()));
				fs::create_directories((folder_ / relative).parent_path());
				fs::copy_file(entry.path(), folder_ / relative);
			}
		}
	};

	const RealServer& realServer() {
		const RealServer* server = RealServer::get();
		if (!server) {
			SKIP("RME_TFS_DATA and RME_TFS_CLIENT_772 are not set");
		}
		return *server;
	}

	/// The quest of the file with The Shattered Isles.
	const Quest& isles() {
		const QuestBook& book = realServer().book(860);
		const std::vector<ServerFile>& files = book.quest_files.files;
		if (std::ranges::none_of(files, [](const ServerFile& file) { return file.relative.ends_with("the_shattered_isles.lua"); })) {
			SKIP("this server has no quest file for The Shattered Isles");
		}
		for (const FileProblem& problem : book.quest_files.problems) {
			FAIL(files[problem.file].relative << ":" << problem.error.line << ": " << problem.error.message);
		}
		const Quest* quest = QuestOf(book, 12184);
		REQUIRE(quest);
		return *quest;
	}

	/// The step of the answer that stood on this line of the original .npc file.
	uint32_t answerStep(const QuestBook& book, std::string_view npc, int line) {
		for (uint32_t i = 0; i < book.steps.size(); ++i) {
			const auto* answer = std::get_if<AnswerRef>(&book.steps[i].from);
			if (!answer || book.steps[i].who.front() != npc) {
				continue;
			}
			const SourceRef& where = book.npcs.npcs[answer->at.front().first].rules[answer->at.front().second].where;
			const std::string rule
				= contentOf(book.npcs.files[where.file].path).substr(where.place.begin, where.place.end - where.place.begin);
			if (rule.contains(std::format("line = {},", line))) {
				return i;
			}
		}
		FAIL(npc << " has no step on line " << line);
		return 0;
	}

	int64_t lastValue(const Walk& walk, uint32_t number) {
		const auto known = walk.moves.empty() ? std::map<uint32_t, int64_t>() : walk.moves.back().after.numbers;
		return known.contains(number) ? known.at(number) : 0;
	}

	bool visits(const QuestBook& book, const Walk& walk, std::string_view npc) {
		return std::ranges::any_of(walk.moves, [&](const WalkedMove& move) {
			return std::ranges::contains(book.steps[move.step].who, npc);
		});
	}

} // namespace

TEST_CASE("postman_is_one_quest", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const QuestBook& book = realServer().book(version);
	INFO(version);
	const Quest* postman = QuestOf(book, 227);
	REQUIRE(postman);
	// Markwin calls his guards at the first greeting: 222.
	std::vector<uint32_t> expected = {222};
	for (uint32_t number = 227; number <= 251; ++number) {
		expected.push_back(number);
	}
	CHECK(postman->numbers == expected);
	std::vector<uint32_t> rows;
	for (const QuestRow& row : postman->rows) {
		rows.push_back(row.numbers.front());
	}
	CHECK(rows == std::vector<uint32_t>{222, 227, 228, 229, 230, 231, 233, 234, 235, 242, 244, 245, 246, 248, 249, 250});
}

TEST_CASE("postman_can_be_finished", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const QuestBook& book = realServer().book(version);
	INFO(version);
	const QuestWalks walks = WalkQuest(book, *QuestOf(book, 227), {});
	std::set<int64_t> smells;
	for (const Walk& walk : walks.walks) {
		if (walk.given == Given() && lastValue(walk, 250) == 5) {
			smells.insert(lastValue(walk, 251));
		}
	}
	CHECK(smells == std::set<int64_t>{1, 2, 3});
	CHECK(walks.complete);
}

TEST_CASE("postman_needs_its_parts", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const QuestBook& book = realServer().book(version);
	INFO(version);
	const Quest& postman = *QuestOf(book, 227);
	MoveFinder finder(book, postman);
	CHECK(lastValue(WalkOnce(finder, postman, {}, {}, {}), 250) == 5);
	const auto without = [&](const std::vector<std::pair<std::string_view, int>>& answers) {
		Avoid avoid;
		for (const auto& [npc, line] : answers) {
			avoid.steps.insert(answerStep(book, npc, line));
		}
		return lastValue(WalkOnce(finder, postman, {}, avoid, {}), 250);
	};
	CHECK(without({{"Captain Bluebear", 72}}) < 5);
	CHECK(without({{"Kevin", 114}, {"Kevin", 116}, {"Kevin", 119}, {"Kevin", 122}}) < 5);
	CHECK(without({{"Queen Eloise", 21}, {"Hugo", 31}, {"Hugo", 33}}) < 5);
}

TEST_CASE("both_djinn_sides_are_reached", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const QuestBook& book = realServer().book(version);
	INFO(version);
	const Quest& djinns = *QuestOf(book, 280);
	CHECK(djinns.numbers == std::vector<uint32_t>{218, 278, 280, 281, 283, 284, 285, 286, 287, 288});
	const QuestWalks walks = WalkQuest(book, djinns, {});
	const auto goesTo = [&](std::string_view npc, int64_t side) {
		return std::ranges::any_of(walks.walks, [&](const Walk& walk) {
			return walk.given == Given() && lastValue(walk, 278) == side && visits(book, walk, npc);
		});
	};
	CHECK(goesTo("Gabel", 2));
	CHECK(goesTo("Malor", 3));
	CHECK(std::ranges::none_of(walks.walks, [&](const Walk& walk) { return visits(book, walk, "Gabel") && visits(book, walk, "Malor"); }));
}

TEST_CASE("another_quest_opens_the_explorer_society", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const QuestBook& book = realServer().book(version);
	INFO(version);
	const std::vector<uint32_t> steps = StepsThatSet(book, 327, 1);
	REQUIRE(steps.size() == 1);
	CHECK(book.steps[steps.front()].who == std::vector<std::string>{"The Queen of the Banshee"});
	CHECK_FALSE(std::ranges::contains(QuestOf(book, 300)->steps, steps.front()));
}

TEST_CASE("riddler_talks_on", "[.][real]") {
	Corrections corrections;
	corrections.together = {{1, 41, 42, 43}};
	const QuestBook book = realServer().bookWith(772, corrections);
	const QuestWalks walks = WalkQuest(book, *QuestOf(book, 1), {});
	CHECK(walks.also_possible.size() >= 30);
	CHECK(walks.not_reached.size() <= 5);
	for (const uint32_t step : walks.not_reached) {
		CHECK(SourceOf(book, step).name == "npc/scripts/riddler.lua");
	}
}

TEST_CASE("teleporter_belongs_to_its_quest", "[.][real]") {
	const QuestBook& book = realServer().book(772);
	const Quest* quest = QuestOf(book, 259);
	REQUIRE(quest);
	CHECK(std::ranges::any_of(quest->steps, [&](uint32_t step) {
		return std::ranges::contains(book.steps[step].places, Position(33178, 32664, 15));
	}));
}

TEST_CASE("finds_the_known_mistakes", "[.][real]") {
	const std::vector<Finding> findings = CheckBook(realServer().book(772));
	const auto find = [&](Finding::Kind kind, uint32_t number) -> const Finding* {
		const auto found = std::ranges::find_if(findings, [&](const Finding& finding) {
			return finding.kind == kind && finding.test && finding.test->number == number;
		});
		return found == findings.end() ? nullptr : &*found;
	};
	const Finding* kevin = find(Finding::Kind::NeverTrue, 232);
	REQUIRE(kevin);
	CHECK(kevin->test == NumberTest{.number = 232, .compare = Compare::Equal, .value = 6});
	CHECK(std::ranges::any_of(kevin->places, [](const Finding::Place& place) {
		return place.source && place.source->name == "npc/scripts/kevin.lua";
	}));
	const std::pair<uint32_t, Position> doors[]
		= {{256, {32644, 31615, 6}}, {252, {32411, 32170, 6}}, {252, {32408, 32172, 6}}, {47, {32542, 32143, 7}}};
	for (const auto& [number, at] : doors) {
		INFO(number);
		const Finding* finding = find(Finding::Kind::NeverSet, number);
		REQUIRE(finding);
		CHECK(std::ranges::contains(finding->places, std::optional(at), &Finding::Place::at));
	}
	CHECK_FALSE(std::ranges::contains(findings, Finding::Kind::ChestWithoutEntry, &Finding::kind));
	CHECK_FALSE(std::ranges::contains(findings, Finding::Kind::EntryWithoutChest, &Finding::kind));
}

TEST_CASE("every_walk_can_be_played", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const QuestBook& book = realServer().book(version);
	INFO(version);
	for (const Quest& quest : book.quests) {
		const QuestWalks walks = WalkQuest(book, quest, {});
		for (const Walk& walk : walks.walks) {
			QuestPlay play(book, quest, walk.given);
			for (size_t i = 0; i < walk.moves.size(); ++i) {
				const WalkedMove& wanted = walk.moves[i];
				const auto move = std::ranges::find_if(play.possible(), [&](const Move& one) {
					return one.step == wanted.step && one.chances == wanted.chances && one.after == wanted.after;
				});
				INFO("quest of " << quest.numbers.front() << ", move " << i + 1);
				REQUIRE(move != play.possible().end());
				play.make(static_cast<size_t>(move - play.possible().begin()));
			}
		}
	}
}

TEST_CASE("postman_can_be_played", "[.][real]") {
	const QuestBook& book = realServer().book(772);
	const Quest& postman = *QuestOf(book, 227);
	const QuestWalks walks = WalkQuest(book, postman, {});
	REQUIRE(walks.walks.at(0).given == Given());
	QuestPlay play(book, postman, {});
	for (const WalkedMove& wanted : walks.walks[0].moves) {
		const auto move
			= std::ranges::find_if(play.possible(), [&](const Move& one) { return one.step == wanted.step && one.after == wanted.after; });
		REQUIRE(move != play.possible().end());
		play.make(static_cast<size_t>(move - play.possible().begin()));
	}
	CHECK(play.state().numbers.at(250) == 5);
}

TEST_CASE("isles_are_one_quest", "[.][real]") {
	const Quest& quest = isles();
	CHECK(quest.name == "The Shattered Isles");
	CHECK(quest.file);
	for (const uint32_t number : {12175U, 12177U, 12181U, 12184U, 12185U}) {
		INFO(number);
		CHECK(std::ranges::contains(quest.numbers, number));
	}
	// The Ice Islands ask for one of its numbers.
	CHECK_FALSE(std::ranges::contains(quest.numbers, 85018U));
}

TEST_CASE("way_to_meriana_can_be_played", "[.][real]") {
	const Quest& quest = isles();
	const QuestBook& book = realServer().book(860);
	const auto start = Clock::now();
	const QuestWalks walks = WalkQuest(book, quest, {});
	WARN(std::format("The Shattered Isles: walked in {:.2f} s", secondsSince(start)));
	const auto way = std::ranges::find_if(walks.walks, [](const Walk& walk) {
		return walk.given == Given() && lastValue(walk, 12184) == 3 && lastValue(walk, 12185) == 4 && lastValue(walk, 12181) == 1;
	});
	REQUIRE(way != walks.walks.end());
	QuestPlay play(book, quest, {});
	for (const WalkedMove& wanted : way->moves) {
		const auto move
			= std::ranges::find_if(play.possible(), [&](const Move& one) { return one.step == wanted.step && one.after == wanted.after; });
		REQUIRE(move != play.possible().end());
		play.make(static_cast<size_t>(move - play.possible().begin()));
	}
	CHECK(std::ranges::any_of(play.possible(), [&](const Move& move) { return book.steps[move.step].title == "Sail to Meriana"; }));

	// Ray's last mission ends the whole quest.
	CHECK(std::ranges::any_of(walks.walks, [](const Walk& walk) { return lastValue(walk, 87308) == 13; }));

	std::vector<std::string> not_reached;
	for (const uint32_t step : walks.not_reached) {
		if (!book.steps[step].title.empty()) {
			not_reached.push_back(book.steps[step].title);
		}
		if (book.steps[step].title == "Bring the ring back") {
			CHECK(book.steps[step].lacks_items == std::vector<uint32_t>{6093});
		}
	}
	std::ranges::sort(not_reached);
	// The player of a walk never loses the ring, the letter or the pillow.
	CHECK(
		not_reached
		== std::vector<std::string>{
			"Bring the ring back",
			"Morgan's letter",
			"The pillow",
		}
	);
}

TEST_CASE("no_talk_changes", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	INFO(version);
	const NpcSet before = realServer().npcs(version);
	QuestFileSet quests;
	quests.files.push_back({.path = "never.lua", .relative = "quests/never.lua", .layer = 0});
	QuestFile& quest = quests.quests.emplace_back();
	std::vector<std::vector<std::string>> words(before.npcs.size());
	for (size_t i = 0; i < before.npcs.size(); ++i) {
		QuestTalk talk{.npc = before.npcs[i].name, .answers = {}};
		for (const NpcRule& rule : before.npcs[i].rules) {
			for (const Condition& condition : rule.when) {
				if (condition.kind == Condition::Kind::Words) {
					words[i].append_range(condition.texts);
				}
			}
		}
		// Nobody has this level.
		QuestAnswer& answer = talk.answers.emplace_back();
		answer.words = words[i];
		answer.asks.level = 100'000;
		quest.steps.push_back({.line = 1, .comments = {}, .name = "Never", .what = std::move(talk)});
	}
	NpcSet after = before;
	JoinTalks(after, quests);

	const PlayState state;
	const std::set<uint32_t> quest_items;
	const PlayerFacts facts;
	const Unknowns unknowns{.chance = [](int64_t low, int64_t) { return low; }, .outside_number = [](uint32_t) { return 0; }};
	const TalkWorld world{.state = state, .quest_items = quest_items, .facts = facts, .unknowns = unknowns};
	size_t compared = 0;
	size_t changed = 0;
	for (size_t i = 0; i < before.npcs.size(); ++i) {
		const size_t added = after.npcs[i].rules.size() - before.npcs[i].rules.size();
		for (const std::string& pattern : words[i]) {
			const std::string text = pattern.ends_with('$') ? pattern.substr(0, pattern.size() - 1) : pattern;
			for (const Situation situation : {Situation::Address, Situation::Default}) {
				for (int64_t topic = 0; topic <= 10; ++topic) {
					const Session session{.topic = topic};
					const auto own = ChooseAnswer(before.npcs[i], situation, text, session, world);
					const auto with = ChooseAnswer(after.npcs[i], situation, text, session, world);
					const bool same = own.has_value() == with.has_value()
						&& (!own || (own->rule + added == with->rule && own->captures == with->captures && own->certain == with->certain));
					++compared;
					changed += same ? 0 : 1;
				}
			}
		}
	}
	CHECK(compared > 1000);
	CHECK(changed == 0);
}

TEST_CASE("quest_files_can_be_written", "[.][real]") {
	const uint32_t version = GENERATE(772U, 860U);
	const DraftSource source = realServer().draftSource(version);
	for (const ServerFile& file : source.files.quests) {
		INFO(file.path.string());
		const auto opened = QuestFileStore::Open(file.path);
		REQUIRE(opened);
		const auto again = ReadQuestFile(WriteQuestFile(opened->quest).text);
		REQUIRE(again);
		CHECK(WithoutLines(*again) == WithoutLines(opened->quest));

		const auto start = Clock::now();
		const std::vector<DraftMessage> messages = CheckDraft(source, file, opened->quest);
		const double seconds = secondsSince(start);
		INFO(std::format("checked in {:.4f} s", seconds));
		CHECK(std::ranges::any_of(messages, &DraftMessage::stops) == source.left_out.contains(file.relative));
		// The window does this between two keys.
		CHECK(seconds < 0.1);
	}
}

TEST_CASE("shipped_quests_fit_the_item_list", "[.][real]") {
	const QuestBook& book = realServer().book(GENERATE(772U, 800U, 860U));
	INFO(book.lists.items.error);
	REQUIRE(book.lists.items.isKnown());
	CHECK(std::ranges::any_of(book.lists.items.items, [](const auto& item) { return item.second.slots != 0; }));
	for (const FileProblem& problem : book.quest_files.problems) {
		FAIL_CHECK(book.quest_files.files[problem.file].relative << ":" << problem.error.line << ": " << problem.error.message);
	}
}

TEST_CASE("shipped_answers_can_be_told_apart", "[.][real]") {
	const DraftSource source = realServer().draftSource(GENERATE(772U, 860U));
	REQUIRE(source.lists.items.isKnown());
	for (const ServerFile& file : source.files.quests) {
		INFO(file.path.string());
		const auto opened = QuestFileStore::Open(file.path);
		REQUIRE(opened);
		const QuestFile quest = WithoutLines(opened->quest);
		for (uint32_t step = 0; step < quest.steps.size(); ++step) {
			std::set<std::string> titles;
			for (uint32_t i = 0; i < CountBeside(quest, {.kind = QuestNode::Kind::Answer, .index = step}); ++i) {
				const std::string title
					= NodeTitle(quest, {.kind = QuestNode::Kind::Answer, .index = step, .answer = i}, source.lists.items);
				INFO(quest.steps[step].name << ": " << title);
				CHECK(titles.insert(title).second);
			}
		}
	}
}

TEST_CASE("shipped_layout_stays", "[.][real]") {
	const std::vector<ServerFile> files = realServer().files(860).quests;
	const auto file = std::ranges::find(files, std::string("quests/the_shattered_isles.lua"), &ServerFile::relative);
	if (file == files.end()) {
		SKIP("This server has no quests/the_shattered_isles.lua.");
	}
	const std::string before = contentOf(file->path);
	auto opened = QuestFileStore::Open(file->path);
	REQUIRE(opened);
	CHECK_FALSE(opened->changes_layout);
	REQUIRE(opened->store.save(opened->quest) == SaveResult::Saved);
	CHECK(contentOf(file->path) == before);
}

TEST_CASE("writes_the_quest_report", "[.][real]") {
	const RealServer& server = realServer();
	for (const uint32_t version : {772U, 860U}) {
		const QuestBook& book = server.book(version);
		const QuestReporter reporter(book, [&](uint32_t item) { return server.itemName(item); });
		std::string quests;
		std::string times;
		std::vector<Finding> findings = CheckBook(book);
		const auto start = Clock::now();
		for (const Quest& quest : book.quests) {
			const auto quest_start = Clock::now();
			const QuestWalks walks = WalkQuest(book, quest, {});
			if (auto finding = CheckWalks(book, quest, walks)) {
				findings.push_back(std::move(*finding));
			}
			for (const uint32_t number : {227U, 280U, 293U, 300U}) {
				if (std::ranges::contains(quest.numbers, number)) {
					quests += reporter.quest(quest, walks);
				}
			}
			if (const double seconds = secondsSince(quest_start); seconds > 1 || !walks.complete) {
				times += std::format(
					"  quest of {}: {:.1f} s for {} walks{}\n",
					quest.numbers.front(),
					seconds,
					walks.walks.size(),
					walks.complete ? "" : ", search stopped"
				);
			}
		}
		const double seconds = secondsSince(start);
		const fs::path folder = fs::path(RME_BUILD_DIR) / "quest-report";
		fs::create_directories(folder);
		std::ofstream(folder / std::format("{}.txt", version)) << std::format(
			"Quests of version {}: {} quests, {} single chests\nRead in {:.1f} s, all quests walked in {:.1f} s\n{}",
			version,
			book.quests.size(),
			book.single_chests.size(),
			server.secondsToRead(version),
			seconds,
			times
		) << quests << reporter.findings(findings) << reporter.gaps()
															   << reporter.scriptLogs() << reporter.kinds();
		WARN(std::format("{}: read in {:.1f} s, walked in {:.1f} s\n{}", version, server.secondsToRead(version), seconds, times));
	}
}

TEST_CASE("originals_are_unchanged", "[.][real]") {
	const RealServer& server = realServer();
	static_cast<void>(server.book(772));
	CHECK(server.changedOriginals().empty());
}

TEST_CASE("script_steps_of_npcs_are_found", "[.][real]") {
	const QuestBook& book = realServer().book(860);
	size_t at_npcs = 0;
	for (const Step& step : book.steps) {
		const auto* file = std::get_if<FileRef>(&step.from);
		const auto* script = file ? std::get_if<ScriptStep>(&book.quest_files.quests[file->at.quest].steps[file->at.step].what) : nullptr;
		if (!script) {
			continue;
		}
		INFO(step.title << ": " << script->file);
		const std::vector<std::string> npcs = NpcsOfScript(book.npcs, *script);
		CHECK(npcs.empty() != ScriptPath(*script).starts_with("npc/scripts/"));
		const auto homes = std::ranges::count_if(book.places.npcs, [&](const QuestPlaces::Npc& home) {
			return std::ranges::any_of(npcs, [&](const std::string& npc) { return SameName(npc, home.name); });
		});
		CHECK(step.places.size() == static_cast<size_t>(homes));
		at_npcs += npcs.empty() ? 0 : 1;
	}
	if (book.quest_files.quests.empty()) {
		SKIP("this server has no quest files");
	}
	CHECK(at_npcs > 0);
}

TEST_CASE("quests_are_shown_by_missions", "[.][real]") {
	const RealServer& server = realServer();
	const QuestBook& book = server.book(860);
	for (const Quest& quest : book.quests) {
		if (!quest.file || !book.quest_files.quests[*quest.file].log) {
			continue;
		}
		INFO(quest.name);
		const std::vector<FlowRow> flow
			= BuildFlow(book, quest, WalkQuest(book, quest, {}), [&](uint32_t item) { return server.itemName(item); });
		REQUIRE_FALSE(flow.empty());
		CHECK_FALSE(flow.front().folds);
		std::set<uint32_t> shown;
		for (const FlowRow& row : flow) {
			std::set<uint32_t> in_row;
			for (const FlowLane& lane : row.lanes) {
				CHECK_FALSE(lane.boxes.empty());
				for (const FlowBox& box : lane.boxes) {
					in_row.insert(box.step);
				}
			}
			for (const uint32_t step : in_row) {
				CHECK(shown.insert(step).second);
			}
		}
		CHECK(shown == std::set<uint32_t>(quest.steps.begin(), quest.steps.end()));
	}
}
