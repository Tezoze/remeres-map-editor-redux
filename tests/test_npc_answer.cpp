#include "quest/npc_answer.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace rme::quest;
using rme::quest::samples::rule;
using rme::quest::samples::Server;

namespace {

	const std::string ANY; // no condition at all

	/// Talks to one NPC.
	struct Talk {
		NpcSet set;
		PlayState state;
		Session session;
		PlayerFacts facts;
		std::set<uint32_t> quest_items{100, 101};
		std::vector<int64_t> results;
		std::vector<std::pair<int64_t, int64_t>> asked;
		std::map<uint32_t, int64_t> outside;
		Unknowns unknowns;

		explicit Talk(const std::string& rules) : set(Server().npc("Kevin", rules).npcs()) {
			unknowns.chance = [this](int64_t low, int64_t high) {
				asked.emplace_back(low, high);
				return results.at(asked.size() - 1);
			};
			unknowns.outside_number = [this](uint32_t number) { return outside[number]; };
		}
		Talk(const Talk&) = delete;
		Talk& operator=(const Talk&) = delete;

		[[nodiscard]] TalkWorld world() const {
			return {.state = state, .quest_items = quest_items, .facts = facts, .unknowns = unknowns};
		}
		[[nodiscard]] std::optional<Answer> choose(const std::string& text, Situation situation = Situation::Default) const {
			return ChooseAnswer(set.npcs[0], situation, text, session, world());
		}
		/// The number of the rule, or -1.
		[[nodiscard]] int pick(const std::string& text, Situation situation = Situation::Default) const {
			const auto answer = choose(text, situation);
			return answer ? static_cast<int>(answer->rule) : -1;
		}
		[[nodiscard]] AnswerEffect run(size_t index) const {
			return RunAnswer(set.npcs[0], {.rule = index}, session, world());
		}
	};

	const std::string YES = "{ words = { \"yes\" } }";
	const std::string SELECT = "{ select = true }";

	std::string test(const std::string& left, const std::string& op, const std::string& right) {
		return "{ expr = " + left + ", op = \"" + op + "\", rhs = " + right + " }";
	}

} // namespace

TEST_CASE("words_like_the_server", "[npc]") {
	CHECK(FindWord("hi$", "hi there") == 0);
	CHECK(FindWord("hi$", "high") == std::nullopt);
	CHECK(FindWord("hi", "high") == 0);
	CHECK(FindWord("bye", "say bye now") == 4);
	CHECK(FindWord("Hi$", "HI") == 0);
	CHECK(FindWord("hi", "oh,hi") == 3);
	CHECK(FindWord("i", "hi") == std::nullopt);
	CHECK(FindWord("", "hi") == std::nullopt);
	CHECK(FindWord("$", "hi") == std::nullopt);
}

TEST_CASE("numbers_like_the_server", "[npc]") {
	CHECK(FindNumber(1, "bet 12 on 34") == 4);
	CHECK(FindNumber(2, "bet 12 on 34") == 10);
	CHECK(FindNumber(3, "bet 12 on 34") == std::nullopt);
	CHECK(FindNumber(1, "12abc") == std::nullopt);
	CHECK(FindNumber(0, "12") == std::nullopt);
}

TEST_CASE("select_ends_the_search", "[npc]") {
	const Talk talk(
		rule(test("{ questValue = 9 }", "=", "1") + "," + SELECT, "") + rule(YES + "," + SELECT, "")
		+ rule(YES + ",{ words = { \"please\" } },{ property = \"premium\" }", "")
	);
	CHECK(talk.pick("yes please") == 1);
	CHECK(talk.pick("no") == -1);
}

TEST_CASE("most_conditions_win", "[npc]") {
	const std::string one = rule(YES, "");
	const std::string two = rule(YES + ",{ property = \"premium\" }", "");
	const std::string three = rule(YES + ",{ property = \"premium\" },{ property = \"male\" }", "");
	CHECK(Talk(one + three + two).pick("yes") == 1);
	CHECK(Talk(one + two + three).pick("yes") == 2);
	CHECK(Talk(one + two + two).pick("yes") == 1);
	CHECK(Talk(rule(ANY, "") + one).pick("no") == 0);
}

TEST_CASE("words_in_order", "[npc]") {
	const Talk talk(rule("{ words = { \"present\" } },{ words = { \"kevin\", \"bob$\" } }", ""));
	CHECK(talk.pick("present for kevin") == 0);
	CHECK(talk.pick("present for bob") == 0);
	CHECK(talk.pick("kevin present") == -1);
}

TEST_CASE("captures_numbers", "[npc]") {
	const Talk talk(
		rule("{ words = { \"buy\" } },{ capture = 1 },{ words = { \"arrow\" } }", "{ set = { var = \"amount\", value = { capture = 1 } } }")
	);
	const auto answer = talk.choose("buy 12 arrows");
	REQUIRE(answer);
	CHECK(answer->captures[0] == 12);
	CHECK(RunAnswer(talk.set.npcs[0], *answer, {}, talk.world()).session.amount == 12);
	CHECK(talk.choose("buy 9999 arrows")->captures[0] == 500);
	CHECK(talk.pick("buy arrows") == -1);
}

TEST_CASE("situations_and_facts", "[npc]") {
	Talk talk(
		rule("{ situation = \"address\" },{ words = { \"hi$\" } },{ property = \"druid\" },{ select = true }", "")
		+ rule("{ situation = \"address\" },{ words = { \"hi$\" } },{ select = true }", "")
		+ rule("{ situation = \"busy\" },{ select = true }", "") + rule("{ words = { \"hi$\" } }", "")
		+ rule("{ expr = \"level\", op = \">=\", rhs = 201 }", "") + rule("{ expr = { hp = true }, op = \"<\", rhs = 40 }", "")
	);
	CHECK(talk.pick("hi", Situation::Address) == 1);
	CHECK(talk.pick("hi") == 3);
	CHECK(talk.pick("name") == -1);
	talk.facts.vocation = Vocation::Druid;
	CHECK(talk.pick("hi", Situation::Address) == 0);
	talk.facts.level = 201;
	CHECK(talk.pick("name") == 4);
	for (const auto& [property, expected] :
		 {std::pair{"male", 0},
		  {"female", -1},
		  {"premium", 0},
		  {"promoted", 0},
		  {"pvpenforced", -1},
		  {"nonpvp", -1},
		  {"pzblock", -1},
		  {"knight", 0},
		  {"sorcerer", -1}}) {
		INFO(property);
		CHECK(Talk(rule(std::string("{ property = \"") + property + "\" }", "")).pick("x") == expected);
	}
}

TEST_CASE("quest_value_not_set_is_zero", "[npc]") {
	Talk talk(rule(test("{ questValue = 9 }", "=", "0"), "") + rule(test("{ questValue = 9 }", "=", "2"), ""));
	CHECK(talk.pick("x") == 0);
	talk.outside[9] = 2;
	CHECK(talk.pick("x") == 1);
	talk.state.numbers[9] = 0;
	CHECK(talk.pick("x") == 0);
}

TEST_CASE("compares_and_counts", "[npc]") {
	const auto fits = [](const std::string& left, const std::string& op, const std::string& right) {
		return Talk(rule(test(left, op, right), "")).pick("x") == 0;
	};
	CHECK(fits("1", "~=", "2"));
	CHECK(fits("1", "<", "2"));
	CHECK(fits("2", "<=", "2"));
	CHECK(fits("3", ">", "2"));
	CHECK_FALSE(fits("2", ">", "2"));
	CHECK(fits("{ binary = { op = \"+\", lhs = 2, rhs = 3 } }", "=", "5"));
	CHECK(fits("{ binary = { op = \"-\", lhs = 2, rhs = 3 } }", "=", "-1"));
	CHECK(fits("{ binary = { op = \"*\", lhs = 2, rhs = 3 } }", "=", "6"));
	CHECK(fits("{ binary = { op = \"<\", lhs = 2, rhs = 3 } }", "=", "1"));
	CHECK(fits("{ countMoney = true }", ">=", "20000"));
	CHECK(fits("{ spellKnown = 5 }", "=", "0"));
	CHECK(fits("{ burning = true }", "=", "0"));
}

TEST_CASE("huge_quest_values_are_counted_with_32_bits", "[npc]") {
	const auto result = [](const std::string& op, const std::string& right, const std::string& expected) {
		Talk talk(rule(test("{ binary = { op = \"" + op + "\", lhs = { questValue = 41 }, rhs = " + right + " } }", "=", expected), ""));
		talk.state.numbers[41] = INT64_MAX;
		return talk.pick("x") == 0;
	};
	CHECK(result("+", "1", "2147483647"));
	CHECK(result("*", "{ questValue = 41 }", "2147483647"));
	CHECK(result("-", "1", "2147483646"));
}

TEST_CASE("topic_is_cleared", "[npc]") {
	Talk talk(rule(test("{ session = \"topic\" }", "=", "3"), "{ set = { var = \"price\", value = { session = \"topic\" } } }"));
	talk.session = {.topic = 3, .price = 7, .amount = 2};
	CHECK(talk.pick("x") == 0);
	const AnswerEffect effect = talk.run(0);
	CHECK(effect.session.topic == 0);
	CHECK(effect.session.price == 0);
	CHECK(effect.session.amount == 2);
	CHECK_FALSE(effect.ended);
}

TEST_CASE("repeats_the_answer_before", "[npc]") {
	const Talk talk(
		rule(YES, "{ say = \"Fine.\" },{ setQuestValue = { id = 9, value = 1 } },{ idle = true }")
		+ rule(YES, "{ repeatPrevious = true },{ say = \"never\" }") + rule(YES, "{ say = \"First.\" },{ repeatPrevious = true }")
	);
	const AnswerEffect effect = talk.run(2);
	CHECK(effect.said == std::vector<std::string>{"First.", "Fine."});
	REQUIRE(effect.numbers.size() == 1);
	CHECK(effect.numbers[0].number == 9);
	CHECK(effect.numbers[0].before == 0);
	CHECK(effect.numbers[0].after == 1);
	CHECK(effect.state.numbers.at(9) == 1);
	CHECK(effect.ended);
	CHECK(EffectiveActions(talk.set.npcs[0], 2).size() == 4);
	CHECK(Talk(rule(YES, "{ repeatPrevious = true }")).run(0).said.empty());
}

TEST_CASE("takes_and_gives", "[npc]") {
	Talk talk(
		rule(YES, "{ create = { item = 100, count = 3 } },{ create = { item = 555, count = 2 } }")
		+ rule(YES, "{ delete = { item = 100 } }")
		+ rule(YES, "{ set = { var = \"type\", value = 101 } },{ create = { item = { session = \"type\" }, count = 1 } }")
	);
	AnswerEffect effect = talk.run(0);
	CHECK(effect.state.items == std::map<uint32_t, int64_t>{{100, 3}});
	REQUIRE(effect.items.size() == 2);
	CHECK(effect.items[1].item == 555);
	CHECK(effect.items[1].count == 2);

	talk.state = effect.state;
	CHECK(talk.run(1).state.items.at(100) == 2);
	talk.session.amount = 3;
	effect = talk.run(1);
	CHECK(effect.state.items.empty());
	CHECK(effect.items[0].count == -3);
	// The server takes nothing when there is not enough.
	talk.session.amount = 4;
	effect = talk.run(1);
	CHECK(effect.state.items.at(100) == 3);
	CHECK(effect.items.empty());
	CHECK(talk.run(2).state.items.at(101) == 1);
}

TEST_CASE("quest_items_are_counted_and_ordinary_items_are_there", "[npc]") {
	const auto count = [](const char* item, const std::string& op, const std::string& right) {
		return Talk(rule(test(std::string("{ count = ") + item + " }", op, right), "")).pick("x") == 0;
	};
	CHECK(count("555", "=", "1"));
	CHECK(count("555", ">=", "5"));
	CHECK_FALSE(count("555", "<", "1"));
	CHECK_FALSE(count("100", "=", "1"));
	CHECK(count("100", "<", "1"));
	Talk talk(rule(test("{ count = 100 }", "=", "2"), ""));
	talk.state.items[100] = 2;
	CHECK(talk.pick("x") == 0);
}

TEST_CASE("asks_for_a_chance_once", "[npc]") {
	Talk talk(
		rule(test("{ random = { 1, 6 } }", "=", "6"), "") + rule(YES + "," + test("{ random = { 1, 3 } }", "=", "3"), "")
		+ rule(test("{ random = { 0, 9 } }", ">", "4"), "{ set = { var = \"data\", value = { random = { 5, 7 } } } }")
	);
	talk.results = {1, 8, 7};
	CHECK(talk.pick("no") == 2);
	CHECK(talk.asked == std::vector<std::pair<int64_t, int64_t>>{{1, 6}, {0, 9}});
	CHECK(talk.run(2).session.data == 7);
	CHECK(talk.asked.back() == std::pair<int64_t, int64_t>{5, 7});
}

TEST_CASE("unreadable_condition_is_uncertain", "[npc]") {
	const std::string moon = "{ moonPhase = 2 }";
	const Talk talk(rule(YES + "," + moon, "") + rule(YES, ""));
	const auto answer = talk.choose("yes");
	REQUIRE(answer);
	CHECK(answer->rule == 1);
	CHECK_FALSE(answer->certain);

	// It would not have won anyway.
	CHECK(Talk(rule(moon, "") + rule(YES + ",{ property = \"male\" }", "")).choose("yes")->certain);
	CHECK(Talk(rule(YES + "," + SELECT, "") + rule(moon + "," + SELECT, "")).choose("yes")->certain);
	CHECK(Talk(rule("{ words = { \"no\" } }," + moon, "") + rule(YES, "")).choose("yes")->certain);
	CHECK_FALSE(Talk(rule(moon + "," + SELECT, "") + rule(YES + "," + SELECT, "")).choose("yes")->certain);
	CHECK_FALSE(Talk(rule("{ custom = \"rich\" },{ property = \"male\" }", "") + rule(YES, "")).choose("yes")->certain);
	CHECK_FALSE(Talk(rule(test("price(3)", "=", "1") + "," + YES, "") + rule(YES, "")).choose("yes")->certain);

	// What it does cannot be read.
	CHECK_FALSE(Talk(rule(YES, "{ dance = true }")).choose("yes")->certain);
	CHECK_FALSE(Talk(rule(YES, "{ custom = \"pay\" }")).choose("yes")->certain);
	CHECK_FALSE(
		Talk(rule(YES, "{ setQuestValue = { id = 9, value = f() } }") + rule(YES + ",{ property = \"male\" }", "{ repeatPrevious = true }"))
			.choose("yes")
			->certain
	);
	CHECK(Talk(rule(YES, "{ setQuestValue = { id = 9, value = f() } }")).run(0).numbers.empty());
}
