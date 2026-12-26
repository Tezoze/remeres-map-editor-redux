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

TEST_CASE("counting_belongs_to_the_mission_it_goes_on_in", "[missions]") {
	const std::string only = "log = { starts = { a = 1 }, missions = { { name = \"M1\", number = \"b\", texts = { [1] = \"x\" } }, "
							 "{ name = \"M2\", number = \"a\", texts = { [1] = \"x\", [2] = \"x\" } } } }";
	CHECK(missionsOf(useStep("S", "adds = { a = 1 }"), only) == "2");
	CHECK(missionsOf(useStep("S", "needs = { a = { max = 1 } }, adds = { a = 1 }"), only) == "2");
	// Two missions with one number.
	const std::string two
		= "log = { starts = { a = 1 }, missions = { { name = \"M1\", number = \"a\", texts = { [1] = \"x\", [3] = \"x\" } }, "
		  "{ name = \"M2\", number = \"a\", texts = { [4] = \"x\", [9] = \"x\" } } } }";
	CHECK(missionsOf(useStep("S", "needs = { a = { min = 4, max = 8 } }, adds = { a = 1 }"), two) == "2");
	CHECK(missionsOf(useStep("S", "needs = { a = { max = 2 } }, adds = { a = 1 }"), two) == "1");
	CHECK(missionsOf(useStep("S", "adds = { a = 1 }"), two) == "-");
	CHECK(missionsOf(useStep("S", "needs = { a = 5 }, sets = { a = 9 }, adds = { b = 1 }"), two) == "2");
}

TEST_CASE("counting_answer_looks_at_its_question", "[missions]") {
	const std::string two
		= "log = { starts = { a = 1 }, missions = { { name = \"M1\", number = \"a\", texts = { [1] = \"x\", [3] = \"x\" } }, "
		  "{ name = \"M2\", number = \"a\", texts = { [4] = \"x\", [9] = \"x\" } } } }";
	// The answer may ask for less than its question does.
	for (const std::string needs : {"", "needs = { a = { min = 1 } }, ", "needs = { a = { max = 9 } }, "}) {
		Sample sample;
		sample.server.npc("Kevin", rule(GREETING, "{ say = \"Hello.\" }"));
		const std::string question = "{ words = \"x\", needs = { a = { min = 4, max = 8 } }, asks = \"q\" }, ";
		const std::string answer = "{ words = \"yes\", after = \"q\", " + needs + "adds = { a = 1 } }";
		sample.server.quest("q.lua", questFile(talkStep("S", question + answer), two));
		const QuestBook book = sample.book();
		const Quest* quest = QuestOf(book, 40);
		REQUIRE(quest);
		const auto missions = MissionsOfSteps(book, *quest);
		REQUIRE(missions.size() == 1);
		CHECK(missions.begin()->second == 1);
	}
}
