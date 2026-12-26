#include "quest/played_log.h"
#include "quest/quest_file.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>

using namespace rme::quest;

namespace {

	using Numbers = std::map<uint32_t, int64_t>;

	/// Mission A follows 8 and mission B follows 9.
	QuestFile questWith(const std::string& log, const std::string& texts = "{ [2] = \"{a} of 3, {b}{b}\", [3] = \"end\" }") {
		auto quest = ReadQuestFile(
			std::format(
				"return {{ name = \"Q\", numbers = {{ a = 8, own = 7 }}, uses = {{ b = 9 }}, steps = {{}}, log = {{ {} missions = {{ "
				"{{ name = \"A\", number = \"a\", texts = {} }}, {{ name = \"B\", number = \"b\", texts = {{ [1] = \"b\" }} }} }} }} }}",
				log,
				texts
			)
		);
		REQUIRE(quest);
		return *quest;
	}

	std::optional<bool> completed(const QuestFile& quest, const Numbers& numbers) {
		const auto log = PlayedLogOf(quest, numbers);
		return log ? std::optional(log->completed) : std::nullopt;
	}

} // namespace

TEST_CASE("listed_with_its_first_mission", "[played_log]") {
	for (const bool one : {false, true}) {
		const QuestFile quest = questWith(one ? "one_completes = true," : "");
		CHECK(completed(quest, {}) == std::nullopt);
		CHECK(completed(quest, {{8, 1}, {9, 0}}) == std::nullopt);
		CHECK(completed(quest, {{8, 2}}) == false);
		CHECK(completed(quest, {{8, 3}}) == one);
		CHECK(completed(quest, {{9, 1}}) == one);
		CHECK(completed(quest, {{8, 3}, {9, 1}}) == true);
	}
	const auto log = PlayedLogOf(questWith(""), {{8, 2}});
	REQUIRE(log);
	CHECK(*log == PlayedLog{.name = "Q", .completed = false, .missions = {{.name = "A", .text = "2 of 3, 00", .completed = false}}});
}

TEST_CASE("listed_from_a_value_on", "[played_log]") {
	const QuestFile quest = questWith("starts = { own = 2 },");
	CHECK_FALSE(PlayedLogOf(quest, {{8, 3}}));
	CHECK_FALSE(PlayedLogOf(quest, {{7, 1}, {8, 3}}));
	const auto log = PlayedLogOf(quest, {{7, 5}});
	REQUIRE(log);
	CHECK(log->missions.empty());
	CHECK_FALSE(log->completed);
	CHECK(completed(questWith("starts = { own = 2 }, one_completes = true,"), {{7, 5}}) == false);
}

TEST_CASE("text_of_the_value_before", "[played_log]") {
	const QuestFile quest = questWith("", "{ [2] = \"two\", [4] = \"four\" }");
	const auto shown = [&](int64_t value) { return PlayedLogOf(quest, {{8, value}}).value().missions.at(0); };
	CHECK(shown(3) == PlayedMission{.name = "A", .text = "two", .completed = false});
	CHECK(shown(4) == PlayedMission{.name = "A", .text = "four", .completed = true});
	CHECK(shown(99) == PlayedMission{.name = "A", .text = "four", .completed = true});
}

TEST_CASE("numbers_in_the_text", "[played_log]") {
	const auto text = [](const Numbers& numbers) { return PlayedLogOf(questWith(""), numbers).value().missions.at(0).text; };
	CHECK(text({{8, 2}, {9, 14}}) == "2 of 3, 1414");
	CHECK(text({{8, 2}, {9, -1}}) == "2 of 3, 00");
}

TEST_CASE("quest_without_a_log", "[played_log]") {
	CHECK_FALSE(PlayedLogOf(QuestFile(), {{8, 3}}));
}
