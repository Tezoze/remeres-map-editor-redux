#include "quest/quest_values.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <set>
#include <string>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	Possible canHold(const QuestValues& values, Compare compare, int64_t value, uint32_t number = 232) {
		return values.canHold({.number = number, .compare = compare, .value = value}, NOT_SET_FOR_NPCS);
	}

	std::string setsTo(const std::string& value) {
		return "{ setQuestValue = { id = 232, value = " + value + " } }";
	}

	uint32_t step(const QuestBook& book, uint32_t rule) {
		const auto index = stepOf(book, "Kevin", rule);
		REQUIRE(index);
		return *index;
	}

} // namespace

TEST_CASE("only_values_that_are_set", "[values]") {
	const QuestValues values(kevin(rule(words("a"), sets(232, 1))).book());
	CHECK(canHold(values, Compare::Equal, 1) == Possible::Yes);
	CHECK(canHold(values, Compare::Equal, 6) == Possible::No);
	CHECK(canHold(values, Compare::Equal, 0) == Possible::Yes);
	CHECK(canHold(values, Compare::Greater, 1) == Possible::No);
	CHECK(values.isSet(232));
	CHECK(values.known(232) == std::set<int64_t>{1});
}

TEST_CASE("not_set_counts", "[values]") {
	const QuestValues values{QuestBook()};
	const auto holds
		= [&](int64_t value, int64_t not_set) { return values.canHold({.number = 5, .compare = Compare::Equal, .value = value}, not_set); };
	CHECK(holds(0, NOT_SET_FOR_NPCS) == Possible::Yes);
	CHECK(holds(-1, NOT_SET_FOR_NPCS) == Possible::No);
	CHECK(holds(0, NOT_SET_FOR_SCRIPTS) == Possible::No);
	CHECK(holds(-1, NOT_SET_FOR_SCRIPTS) == Possible::Yes);
	CHECK_FALSE(values.isSet(5));
}

TEST_CASE("counter_can_have_every_value", "[values]") {
	const QuestValues values(kevin(rule(words("a"), setsTo("{ binary = { op = \"+\", lhs = { questValue = 232 }, rhs = 1 } }"))).book());
	CHECK(canHold(values, Compare::GreaterEqual, 20) == Possible::Yes);
}

TEST_CASE("script_that_computes", "[values]") {
	Sample sample = kevin(rule(words("a"), sets(232, 1)));
	sample.server.script("tune.lua", onUse("id(9)", "player:setStorageValue(232, x and 1 or 0)"));
	const QuestValues values(sample.book());
	CHECK(canHold(values, Compare::Equal, 6) == Possible::CannotTell);
	CHECK(canHold(values, Compare::Equal, 1) == Possible::Yes);
}

TEST_CASE("unread_value_of_an_answer", "[values]") {
	const QuestValues values(kevin(rule(words("a"), setsTo("price(3)"))).book());
	CHECK(canHold(values, Compare::Equal, 6) == Possible::CannotTell);
}

TEST_CASE("code_in_an_npc_file", "[values]") {
	const auto after = [](const std::string& value) {
		Sample sample;
		sample.server.npcFile(
			"Kevin.lua",
			"local npc = NpcType(\"Kevin\")\nnpc:onCustomAction(\"a\", function(npcRef, player) player:setStorageValue(5, " + value
				+ ") end)\nnpc:dialogue(NpcDialogue({ rules = {} }))\n"
		);
		return QuestValues(sample.book());
	};
	CHECK(canHold(after("6"), Compare::Equal, 6, 5) == Possible::Yes);
	CHECK(canHold(after("6"), Compare::Equal, 7, 5) == Possible::No);
	CHECK(canHold(after("x + 1"), Compare::Equal, 7, 5) == Possible::CannotTell);
}

TEST_CASE("out_of_reach_spreads", "[values]") {
	const QuestBook book = kevin(
							   rule(words("a"), sets(40, 1)) + rule(words("b") + asks(40, "=", 2), sets(40, 3))
							   + rule(words("c") + asks(40, "=", 3), sets(40, 4))
	)
							   .book();
	CHECK(StepsOutOfReach(book, *QuestOf(book, 40)) == std::set<uint32_t>{step(book, 2), step(book, 3)});
}

TEST_CASE("number_from_outside_is_left_aside", "[values]") {
	const QuestBook book = kevin(rule(words("b") + asks(327, "=", 1), sets(40, 1))).book();
	CHECK(StepsOutOfReach(book, *QuestOf(book, 40)).empty());
}

TEST_CASE("door_that_never_opens_is_in_the_way", "[values]") {
	Sample sample = kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(14, "=", 1), sets(40, 2)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 40, .value = 6, .at = {11, 10, 7}}};
	const QuestBook book = sample.book();
	const std::set<uint32_t> steps = StepsOutOfReach(book, *QuestOf(book, 40));
	CHECK(steps.size() == 2);
	CHECK(steps.contains(step(book, 2)));
}

TEST_CASE("place_that_counts", "[values]") {
	const QuestBook book
		= withFile(questFile(useStep("Dig", "adds = { a = 1 }") + useStep("Set", "sets = { b = 1 }", ", tool = 6"))).book();
	const QuestValues values(book);
	CHECK(canHold(values, Compare::Equal, 28, 40) == Possible::Yes);
	CHECK(values.isSet(40));
	CHECK(canHold(values, Compare::Equal, 28, 41) == Possible::No);
	const Walked walked(
		withFile(questFile(
			useStep("Dig", "needs = { a = { max = 27 } }, adds = { a = 1 }") + useStep("End", "needs = { a = 28 }, sets = { b = 1 }")
		)),
		40
	);
	CHECK(StepsOutOfReach(walked.book, walked.quest(40)).empty());
}
