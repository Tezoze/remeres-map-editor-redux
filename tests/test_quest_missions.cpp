#include "quest/quest_missions.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	const std::string LOG
		= "log = { starts = { a = 1 }, missions = { { name = \"M1\", number = \"a\", texts = { [1] = \"x\", [2] = \"x\" } }, "
		  "{ name = \"M2\", number = \"a\", texts = { [2] = \"x\", [3] = \"x\" } }, "
		  "{ name = \"M3\", number = \"a\", texts = { [5] = \"x\" } } } }";

	/// The missions of the steps, such as "1 2 -".
	std::string missionsOf(const std::string& steps, const std::string& log = LOG) {
		Sample sample;
		sample.server.quest("q.lua", questFile(steps, log));
		const QuestBook book = sample.book();
		const Quest* quest = QuestOf(book, 40);
		REQUIRE(quest);
		const auto missions = MissionsOfSteps(book, *quest);
		std::string text;
		for (const uint32_t step : quest->steps) {
			text += text.empty() ? "" : " ";
			text += missions.contains(step) ? std::to_string(missions.at(step) + 1) : "-";
		}
		return text;
	}

} // namespace

TEST_CASE("value_belongs_to_the_mission_it_ends", "[missions]") {
	CHECK(missionsOf(useStep("S", "sets = { a = 1 }")) == "1");
	CHECK(missionsOf(useStep("S", "needs = { a = 1 }, sets = { a = 2 }")) == "1");
	CHECK(missionsOf(useStep("S", "needs = { a = 2 }, sets = { a = 3 }")) == "2");
}

TEST_CASE("need_belongs_to_the_mission_that_goes_on", "[missions]") {
	CHECK(missionsOf(useStep("S", "needs = { a = 1 }")) == "1");
	CHECK(missionsOf(useStep("S", "needs = { a = 2 }")) == "2");
	CHECK(missionsOf(useStep("S", "needs = { a = { min = 2 } }, sets = { b = 1 }")) == "2");
	CHECK(missionsOf(useStep("S", "needs = { a = 5 }")) == "3");
}

TEST_CASE("value_without_a_text", "[missions]") {
	CHECK(missionsOf(useStep("S", "sets = { a = 4 }")) == "3");
	CHECK(missionsOf(useStep("S", "sets = { a = 9 }")) == "3");
}

TEST_CASE("number_beside_the_state_counts", "[missions]") {
	CHECK(missionsOf(useStep("S", "needs = { b = 1 }, sets = { b = 2, a = 1 }")) == "1");
}

TEST_CASE("step_without_numbers_follows", "[missions]") {
	const std::string plain = walkStep("Plain", 1, "teleport = { 2, 2, 7 }");
	CHECK(missionsOf(plain + useStep("S", "sets = { a = 1 }") + walkStep("After", 3, "teleport = { 2, 2, 7 }")) == "- 1 1");
	CHECK(missionsOf(useStep("S", "sets = { a = 1 }") + useStep("Own", "sets = { b = 1 }") + plain) == "1 - 1");
}

TEST_CASE("upper_end_alone_says_nothing", "[missions]") {
	CHECK(missionsOf(walkStep("S", 1, "needs = { a = { max = 2 } }, teleport = { 2, 2, 7 }")) == "-");
}

TEST_CASE("no_log_no_missions", "[missions]") {
	CHECK(missionsOf(useStep("S", "sets = { a = 1 }"), "") == "-");
}
