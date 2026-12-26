#include "quest/quest_checks.h"
#include "quest/quest_play.h"
#include "quest/quest_walk.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	using Steps = std::vector<uint32_t>;
	using Said = std::vector<std::string>;

} // namespace

TEST_CASE("walks_in_order", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("c") + asks(40, "=", 2), sets(40, 3)) + rule(words("b") + topic(1), sets(40, 2))
			+ rule(words("job") + asks(40, "=", 1), setsTopic(1)) + rule(words("a") + asks(40, "=", 0), sets(40, 1))
		),
		40
	);
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.steps() == Steps{walked.step(4), walked.step(2), walked.step(1)});
	const std::vector<WalkedMove>& moves = walked.walks.walks[0].moves;
	CHECK(moves[0].said == Said{"hi", "a"});
	CHECK(moves[1].said == Said{"hi", "job", "b"});
	REQUIRE(moves[1].numbers.size() == 1);
	CHECK(moves[1].numbers[0].before == 1);
	CHECK(moves[1].numbers[0].after == 2);
	CHECK(moves[2].after.numbers == std::map<uint32_t, int64_t>{{40, 3}});
	CHECK(moves[2].possible == Steps{walked.step(1)});
	CHECK(moves[0].certain);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
}

TEST_CASE("quest_item_must_be_received", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("done") + asks(40, "<", 2) + has(500), takes("500") + sets(40, 2))
			+ rule(words("letter") + asks(40, "=", 1), gives("500")) + rule(words("a") + asks(40, "=", 0), sets(40, 1))
		),
		40
	);
	CHECK(walked.steps() == Steps{walked.step(3), walked.step(2), walked.step(1)});
	const std::vector<WalkedMove>& moves = walked.walks.walks[0].moves;
	CHECK(moves[1].after.items == std::map<uint32_t, int64_t>{{500, 1}});
	REQUIRE(moves[2].items.size() == 1);
	CHECK(moves[2].items[0].count == -1);
	CHECK(moves[2].after.items.empty());
}

TEST_CASE("door_guards_the_chest", "[walk]") {
	Sample sample = kevin(
		rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(40, "=", 1), sets(40, 2))
		+ rule(words("c") + asks(40, "=", 2) + asks(14, "=", 1), sets(40, 3))
	);
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 40, .value = 1, .at = {11, 10, 7}}};
	const Walked walked(sample, 40);
	// It opens at 1 and is shut again at 2.
	CHECK(walked.steps() == Steps{walked.step(1), walked.firstChest(), walked.step(2), walked.step(3)});
	MoveFinder finder(walked.book, walked.quest(40));
	const auto opens = [&](int64_t value) {
		return std::ranges::contains(finder.find({.numbers = {{40, value}}, .items = {}}, {}), walked.firstChest(), &Move::step);
	};
	CHECK_FALSE(opens(0));
	CHECK(opens(1));
	CHECK_FALSE(opens(2));
}

TEST_CASE("not_set_is_minus_one_for_scripts", "[walk]") {
	Sample sample = kevin(rule(words("a") + asks(40, "=", 0), sets(41, 1)));
	sample.server.script("use.lua", onUse("id(9)", whenNumber(40, -1, "player:setStorageValue(40, 1)")));
	const QuestBook book = sample.book();
	MoveFinder finder(book, *QuestOf(book, 40));
	CHECK(finder.find({}, {}).size() == 2);
	// Once it is set, both see the same.
	CHECK(finder.find({.numbers = {{40, 0}}, .items = {}}, {}).size() == 1);
	CHECK(finder.find({}, {.numbers = {{40, 3}}, .facts = {}}).empty());
}

TEST_CASE("every_chance_is_tried", "[walk]") {
	const std::string dice = "{ set = { var = \"amount\", value = { random = { 1, 6 } } } },";
	const std::string amount = "{ expr = { session = \"amount\" }, op = \"=\", rhs = 6 },";
	const Walked six(
		kevin(rule(words("dice") + asks(40, "=", 0), dice + setsTopic(1)) + rule(words("look") + topic(1) + amount, sets(40, 1))),
		40
	);
	REQUIRE(six.steps().size() == 1);
	CHECK(six.walks.walks[0].moves[0].chances == std::vector<int64_t>{6});

	const Walked smells(
		kevin(
			rule(words("a") + asks(40, "=", 0), sets(40, 1))
			+ rule(words("smell") + asks(40, "=", 1), sets(40, 2) + "{ setQuestValue = { id = 41, value = { random = { 1, 3 } } } }")
			+ rule(words("one") + asks(41, "=", 1), sets(41, 9)) + rule(words("two") + asks(41, "=", 2), sets(41, 9))
			+ rule(words("three") + asks(41, "=", 3), sets(41, 9))
		),
		40
	);
	REQUIRE(smells.walks.walks.size() == 3);
	CHECK(smells.walks.not_reached.empty());
	CHECK(smells.walks.walks[0].same_as_first == 0);
	CHECK(smells.walks.walks[1].same_as_first == 1);
	CHECK(smells.walks.walks[2].same_as_first == 1);
}

TEST_CASE("large_chances_try_the_edges", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("bet") + asks(40, "=", 0) + "{ expr = { random = { 1, 1000 } }, op = \">\", rhs = 990 },", sets(40, 1))
			+ rule(words("other") + asks(40, "=", 1), sets(40, 2))
		),
		40
	);
	CHECK(walked.steps().size() == 2);
	CHECK(walked.walks.walks[0].moves[0].chances == std::vector<int64_t>{991});
}

TEST_CASE("greets_again_after_being_sent_away", "[walk]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule("{ situation = \"address\" }," + words("hi$") + asks(222, "=", 0), "{ say = \"Guards!\" }," + sets(222, 1) + END)
			+ rule("{ situation = \"address\" }," + words("hi$") + asks(222, "=", 1), "{ say = \"Well?\" }")
			+ rule(words("job") + asks(40, "=", 0), sets(40, 1))
	);
	// Not joined, as when more than one quest has to do with the number.
	sample.corrections.apart = {{222}};
	const Walked walked(sample, 40);
	REQUIRE(walked.steps().size() == 1);
	CHECK(walked.walks.walks[0].moves[0].said == Said{"hi", "hi", "job"});
	CHECK(walked.walks.walks[0].moves[0].after.numbers == std::map<uint32_t, int64_t>{{40, 1}, {222, 1}});
}

TEST_CASE("mark_without_use_comes_late", "[walk]") {
	// The first greeting only marks that they have met. A number asked for later is no mark.
	Sample sample;
	sample.server.npc(
		"Markwin",
		rule(GREETING + words("hi$") + asks(10, "=", 0), sets(10, 1) + END) + HELLO + rule(words("letter") + asks(40, "=", 2), sets(40, 3))
	);
	sample.server.npc("Kevin", HELLO + rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(40, "=", 1), sets(40, 2)));
	const Walked walked(sample, 40);
	CHECK(walked.quest(40).numbers == std::vector<uint32_t>{10, 40});
	CHECK(walked.steps() == Steps{walked.step(1), walked.step(2), walked.step(0, "Markwin"), walked.step(2, "Markwin")});
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("conversation_ends_at_idle", "[walk]") {
	const Walked walked(kevin(rule(words("job") + asks(40, "=", 0), setsTopic(1) + END) + rule(words("yes") + topic(1), sets(40, 1))), 40);
	CHECK(walked.steps().empty());
	CHECK(walked.walks.not_reached.size() == 1);
}

TEST_CASE("item_handed_over_on_the_way", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), gives("500") + sets(40, 1)) + rule(words("here") + has(500), takes("500") + setsTopic(1))
			+ rule(words("yes") + topic(1) + asks(40, "=", 1), sets(40, 2)) + rule(words("buy"), gives("500") + setsTopic(2))
			+ rule(words("yes") + topic(2) + has(500) + asks(40, "=", 7), sets(40, 8))
		),
		40
	);
	REQUIRE(walked.steps().size() == 2);
	CHECK(walked.walks.walks[0].moves[1].after.items.empty());
	CHECK(walked.walks.walks[0].moves[1].said == Said{"hi", "here", "yes"});
	// An answer that is no step gives no item of the quest.
	MoveFinder finder(walked.book, walked.quest(40));
	CHECK(finder.find({.numbers = {{40, 7}}, .items = {}}, {}).empty());
}

TEST_CASE("captured_number_is_said", "[walk]") {
	const std::string captured = "{ expr = { capture = 1 }, op = \"=\", rhs = 47 },";
	const Walked walked(kevin(rule(words("bet") + "{ capture = 1 }," + captured + asks(40, "=", 0), sets(40, 1))), 40);
	REQUIRE(walked.steps().size() == 1);
	CHECK(walked.walks.walks[0].moves[0].said == Said{"hi", "bet 47"});
}

TEST_CASE("goes_forward_first", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("back") + asks(7, "=", 2), sets(7, 1)) + rule(words("a") + asks(7, "<", 2), sets(7, 2))
			+ rule(words("b") + asks(7, "=", 2), sets(8, 1))
		),
		7
	);
	const Steps steps = walked.steps();
	REQUIRE(steps.size() >= 2);
	CHECK(steps[0] == walked.step(2));
	CHECK(steps[1] == walked.step(3));
}

TEST_CASE("shop_answer_is_not_repeated", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("letter") + asks(40, "=", 1), gives("500"))
			+ rule(words("done") + asks(40, "=", 1) + has(500) + asks(41, "=", 5), sets(41, 6))
		),
		40
	);
	CHECK(std::ranges::count(walked.steps(), walked.step(2)) == 1);
}

TEST_CASE("door_of_another_quest", "[walk]") {
	Sample sample = kevin(rule(words("a") + asks(14, "=", 1), sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 327, .value = 1, .at = {11, 10, 7}}};
	const Walked walked(sample, 40);
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.walks.walks[0].given.numbers == std::map<uint32_t, int64_t>{{327, 1}});
	CHECK(walked.steps() == Steps{walked.firstChest(), walked.step(1)});
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("computed_value_is_not_walked", "[walk]") {
	Sample sample = kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)));
	sample.server.script("tune.lua", onUse("id(9)", "player:setStorageValue(40, x and 1 or 0)"));
	const Walked walked(sample, 40);
	CHECK(walked.quest(40).steps.size() == 2);
	CHECK(walked.steps() == Steps{walked.step(1)});
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("needs_a_number_first", "[walk]") {
	Sample sample;
	const auto greets = [](int value) { return rule("{ situation = \"address\" }," + words("hi$") + asks(278, "=", value), ""); };
	sample.server.npc(
		"Kevin",
		greets(2) + greets(3) + rule(words("a") + asks(278, "=", 2), sets(40, 1)) + rule(words("a") + asks(278, "=", 3), sets(40, 2))
	);
	sample.corrections.apart = {{40}};
	const Walked walked(sample, 40);
	REQUIRE(walked.walks.walks.size() == 2);
	CHECK(walked.walks.walks[0].given.numbers == std::map<uint32_t, int64_t>{{278, 2}});
	CHECK(walked.walks.walks[1].given.numbers == std::map<uint32_t, int64_t>{{278, 3}});
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("needs_a_vocation", "[walk]") {
	const Walked walked(kevin(rule(words("a") + "{ property = \"druid\" }," + asks(40, "=", 0), sets(40, 1))), 40);
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.walks.walks[0].given.facts.vocation == Vocation::Druid);
	const Walked woman(kevin(rule(words("a") + "{ property = \"female\" }," + asks(40, "=", 0), sets(40, 1))), 40);
	CHECK_FALSE(woman.walks.walks.at(0).given.facts.male);
}

TEST_CASE("choices_exclude_each_other", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("start") + asks(8, "=", 0), sets(8, 1)) + rule(words("choose") + asks(8, "=", 1) + asks(9, "=", 0), setsTopic(1))
			+ rule(words("yes") + topic(1), sets(9, 1)) + rule(words("no") + topic(1), sets(9, 2))
			+ rule(words("good") + asks(9, "=", 1), sets(8, 2)) + rule(words("bad") + asks(9, "=", 2), sets(8, 3))
		),
		9
	);
	REQUIRE(walked.walks.walks.size() == 2);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.walks[1].same_as_first == 1);
	CHECK(walked.steps(0).back() != walked.steps(1).back());
}

TEST_CASE("another_way_is_tried_again_after_a_later_walk", "[walk]") {
	// Nothing is possible until the last step, the chest, is given its door.
	Sample sample = kevin(
		rule(words("left") + asks(14, "=", 1) + asks(9, "=", 0), sets(9, 1))
		+ rule(words("right") + asks(14, "=", 1) + asks(9, "=", 0), sets(9, 2))
	);
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 327, .value = 1, .at = {11, 10, 7}}};
	const Walked walked(sample, 9);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.walks.size() == 2);
}

TEST_CASE("unreachable_step_is_listed", "[walk]") {
	const Walked walked(
		kevin(rule(words("a") + asks(232, "=", 0), sets(232, 1)) + rule(words("uniform") + asks(232, "=", 6), sets(232, 7))),
		232
	);
	CHECK(walked.walks.not_reached == Steps{walked.step(2)});
	CHECK(walked.walks.complete);
}

TEST_CASE("endless_quest_ends", "[walk]") {
	const Walked there_and_back(kevin(rule(words("a") + asks(5, "=", 0), sets(5, 1)) + rule(words("b") + asks(5, "=", 1), sets(5, 0))), 5);
	CHECK(there_and_back.steps().size() == 2);
	const Walked counter(
		kevin(rule(words("a"), "{ setQuestValue = { id = 5, value = { binary = { op = \"+\", lhs = { questValue = 5 }, rhs = 1 } } } }")),
		5
	);
	CHECK(counter.steps() == Steps{counter.step(1)});
	CHECK(counter.walks.complete);
}

TEST_CASE("repeats_are_moves", "[walk]") {
	const Walked walked(
		kevin(rule(
			words("bones") + asks(234, "<", 20),
			"{ setQuestValue = { id = 234, value = { binary = { op = \"+\", lhs = { questValue = 234 }, rhs = 1 } } } }"
		)),
		234
	);
	CHECK(walked.steps() == Steps(20, walked.step(1)));
}

TEST_CASE("walk_stops_on_request", "[walk]") {
	const QuestBook book = kevin(rule(words("a") + asks(5, "=", 0), sets(5, 1))).book();
	std::stop_source stop;
	stop.request_stop();
	const QuestWalks walks = WalkQuest(book, *QuestOf(book, 5), stop.get_token());
	CHECK_FALSE(walks.complete);
	CHECK(walks.walks.empty());
}

TEST_CASE("shared_answer_is_reached_at_any_npc", "[walk]") {
	Sample sample;
	sample.server.catalogFile("guards", "return {\n" + HELLO + rule(words("join") + asks(40, "=", 0), sets(40, 1)) + "}\n");
	for (const std::string name : {"Angus", "Mortimer"}) {
		sample.server.npcFile(
			name + ".lua",
			std::format(
				"local npc = NpcType(\"{}\")\nlocal rules = {{}}\nNpcAppendRules(rules, NpcCatalogs[\"guards\"])\n"
				"npc:dialogue(NpcDialogue({{ rules = rules }}))\n",
				name
			)
		);
	}
	const Walked walked(sample, 40);
	CHECK(walked.steps() == Steps{0});
}

namespace {

	const std::string MORE
		= "{ set = { var = \"amount\", value = { binary = { op = \"+\", lhs = { session = \"amount\" }, rhs = 1 } } } },";

	std::string dice(const std::string& var) {
		return "{ set = { var = \"" + var + "\", value = { random = { 1, 20 } } } },";
	}

} // namespace

TEST_CASE("endless_conversation_ends", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), setsTopic(1)) + rule(words("more") + topic(1), MORE + setsTopic(1))
			+ rule(words("yes") + topic(1) + asks(40, "=", 0), sets(40, 1))
		),
		40
	);
	CHECK(walked.steps() == Steps{walked.step(3)});
	CHECK_FALSE(walked.walks.complete);
}

TEST_CASE("many_chances_end", "[walk]") {
	const std::string all = dice("amount") + dice("price") + dice("data") + dice("type") + dice("amount") + dice("price");
	const Walked walked(kevin(rule(words("a") + asks(40, "=", 0), all + sets(40, 1))), 40);
	CHECK(walked.steps() == Steps{walked.step(1)});
	CHECK_FALSE(walked.walks.complete);
}

TEST_CASE("stop_ends_a_long_conversation", "[walk]") {
	const std::string all = dice("amount") + dice("price") + dice("data") + dice("type") + dice("amount") + dice("price");
	const Sample sample = kevin(rule(words("a") + asks(40, "=", 0), all + sets(40, 1)));
	const QuestBook book = sample.book();
	std::stop_source stop;
	stop.request_stop();
	MoveFinder finder(book, *QuestOf(book, 40), stop.get_token());
	CHECK(finder.find({}, {}).empty());
}

TEST_CASE("talk_goes_on_after_a_step", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("quest") + asks(212, "=", 0), sets(212, 1) + setsTopic(1))
			+ rule(words("red") + topic(1) + asks(212, "=", 1), sets(212, 2))
		),
		212
	);
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.steps() == Steps{walked.step(1), walked.step(2)});
	const std::vector<WalkedMove>& moves = walked.walks.walks[0].moves;
	CHECK_FALSE(moves[0].goes_on);
	CHECK(moves[0].talk);
	CHECK(moves[1].said == Said{"red"});
	CHECK(moves[1].goes_on);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.also_possible.empty());
}

TEST_CASE("greeting_is_preferred", "[walk]") {
	const Walked walked(
		kevin(rule(words("quest") + asks(212, "=", 0), sets(212, 1) + setsTopic(1)) + rule(words("red") + asks(212, "=", 1), sets(212, 2))),
		212
	);
	REQUIRE(walked.steps().size() == 2);
	const WalkedMove& red = walked.walks.walks[0].moves[1];
	CHECK(red.said == Said{"hi", "red"});
	CHECK_FALSE(red.goes_on);
}

TEST_CASE("idle_closes_the_talk", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("quest") + asks(212, "=", 0), sets(212, 1) + setsTopic(1) + END)
			+ rule(words("red") + topic(1) + asks(212, "=", 1), sets(212, 2))
		),
		212
	);
	CHECK(walked.steps() == Steps{walked.step(1)});
	CHECK_FALSE(walked.walks.walks[0].moves[0].talk);
	CHECK(walked.walks.not_reached == Steps{walked.step(2)});
}

TEST_CASE("another_step_closes_the_talk", "[walk]") {
	Sample sample = kevin(
		rule(words("quest") + asks(212, "=", 0), sets(212, 1) + setsTopic(1))
		+ rule(words("red") + topic(1) + asks(212, "=", 1) + asks(213, "=", 1), sets(212, 2))
	);
	sample.server.npc("Olrik", HELLO + rule(words("dice") + asks(212, "=", 1), sets(213, 1)));
	const Walked walked(sample, 212);
	CHECK(walked.steps() == Steps{walked.step(1), walked.step(1, "Olrik")});
	CHECK(walked.walks.not_reached == Steps{walked.step(2)});
}

TEST_CASE("wrong_answer_is_also_possible", "[walk]") {
	const Walked walked(riddler(), 212);
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.steps() == Steps{walked.step(1), walked.step(2), walked.step(3)});
	REQUIRE(walked.walks.also_possible.contains(walked.step(4)));
	CHECK(walked.walks.also_possible.size() == 1);
	CHECK(walked.walks.also_possible.at(walked.step(4)).said == Said{"blue"});
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("out_of_reach_costs_no_attempts", "[walk]") {
	std::string rules;
	for (int i = 0; i < 10; ++i) {
		rules += rule(words(std::format("step{}$", i)) + asks(40, "=", i), sets(40, i + 1));
	}
	for (int i = 0; i < 40; ++i) {
		rules += rule(words(std::format("late{}$", i)) + asks(40, "=", 100 + i), sets(40, 50));
	}
	const Walked walked(kevin(rules), 40);
	CHECK(walked.steps().size() == 10);
	CHECK(walked.walks.complete);
	CHECK(walked.walks.not_reached.size() == 40);
	CHECK(walked.walks.out_of_reach.size() == 40);
}

namespace {

	bool isIn(const Walk& walk, uint32_t step) {
		return std::ranges::contains(walk.moves, step, &WalkedMove::step);
	}

	std::vector<uint32_t> keysOf(const std::map<uint32_t, Move>& moves) {
		std::vector<uint32_t> keys;
		for (const auto& [step, move] : moves) {
			keys.push_back(step);
		}
		return keys;
	}

	bool startsWith(const Walked& walked, uint32_t number, int64_t value) {
		return std::ranges::any_of(StartsOf(walked.walks), [&](const Given& given) {
			return given.numbers.contains(number) && given.numbers.at(number) == value;
		});
	}

} // namespace

TEST_CASE("walks_through_a_quest_file", "[walk]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Ask", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
			+ useStep("Dig", "needs = { a = 1 }, gives = { { id = 5 } }, sets = { a = 2 }")
			+ talkStep(
				"Bring",
				"{ words = \"b\", needs = { a = 2 }, asks = \"q\" }, { words = \"yes\", after = \"q\", takes = { { id = 5 } }, sets = { a "
				"= 3 } }"
			)
			+ "{ name = \"Rake\", script = \"x.lua\", needs = { a = 3 }, sets = { b = 1 } },"
		)),
		40
	);
	CHECK(walked.steps() == std::vector<uint32_t>{walked.step("Ask"), walked.step("Dig"), walked.step("Bring"), walked.step("Rake")});
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
	CHECK(walked.walks.walks.at(0).moves.back().after.items.empty());
}

TEST_CASE("steps_without_a_change_are_reached", "[walk]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Start", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
			+ talkStep("Chat", "{ words = \"b\", needs = { a = 1 } }")
			+ "{ name = \"Door\", door = { item = 5, at = { 3, 1, 7 } }, needs = { a = 1 } },\n"
			+ useStep("Reward", "gives = { { id = 77 } }")
			+ talkStep("Sail", "{ words = \"sail\", needs = { a = 1 }, takes_money = 5, teleport = { 1, 1, 7 } }")
		)),
		40
	);
	CHECK(walked.steps() == std::vector<uint32_t>{walked.step("Start")});
	CHECK(walked.walks.not_reached.empty());
	CHECK(
		keysOf(walked.walks.also_possible)
		== std::vector<uint32_t>{walked.step("Chat"), walked.step("Door"), walked.step("Reward"), walked.step("Sail")}
	);
	CHECK(walked.walks.walks.size() == 1);
}

TEST_CASE("barriers_with_numbers_from_outside", "[walk]") {
	const Walked walked(
		withFile(questFile(
			walkStep("One", 1, "needs = { x = 3 }, teleport = { 9, 9, 7 }")
			+ walkStep("Two", 2, "needs = { y = { min = 4 } }, teleport = { 9, 9, 7 }")
		)),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(keysOf(walked.walks.also_possible) == std::vector<uint32_t>{walked.step("One"), walked.step("Two")});
	CHECK(startsWith(walked, 60, 3));
	CHECK(startsWith(walked, 61, 4));
}

TEST_CASE("both_sides_get_a_walk", "[walk]") {
	const Walked walked(
		withFile(questFile(talkStep(
			"Choose",
			"{ words = \"good\", needs = { a = 0 }, sets = { a = 1 } }, { words = \"bad\", needs = { a = 0 }, sets = { a = 2 } }"
		))),
		40
	);
	REQUIRE(walked.walks.walks.size() == 2);
	CHECK(isIn(walked.walks.walks[0], walked.step("Choose", 0)) != isIn(walked.walks.walks[0], walked.step("Choose", 1)));
	CHECK(walked.walks.also_possible.empty());
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("many_such_steps_do_not_stop_the_search", "[walk]") {
	std::string steps = talkStep("Start", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }");
	for (int i = 0; i < 20; ++i) {
		steps += walkStep(std::format("Tile {}", i), i + 1, "needs = { a = 1 }, says = \"Hello\"");
	}
	const Walked walked(withFile(questFile(steps)), 40);
	CHECK(walked.walks.complete);
	CHECK(walked.walks.also_possible.size() == 20);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.walks.size() == 1);
}

TEST_CASE("no_start_with_zero", "[walk]") {
	const Walked walked(
		withFile(questFile(
			walkStep("New", 1, "needs = { x = 0, y = { max = 4 } }, sets = { a = 1 }") + walkStep("Never", 2, "needs = { a = 7 }")
		)),
		40
	);
	CHECK(walked.steps() == std::vector<uint32_t>{walked.step("New")});
	CHECK(StartsOf(walked.walks) == std::vector<Given>{Given()});
	const MoveFinder finder(walked.book, walked.quest(40));
	CHECK(finder.givenFor(walked.step("New")).empty());
}

TEST_CASE("question_and_step_in_one_answer", "[walk]") {
	const Walked walked(
		withFile(questFile(talkStep(
			"Talk",
			"{ words = \"gold\", takes_money = 5, asks = \"more\" }, { words = \"yes\", after = \"more\", needs = { a = 0 }, sets = { a = "
			"1 }, asks = \"next\" }, "
			"{ words = \"yes\", after = \"next\", sets = { b = 1 } }"
		))),
		40
	);
	const std::vector<uint32_t> two{walked.step("Talk", 1), walked.step("Talk", 2)};
	CHECK(walked.steps() == two);
	CHECK(walked.walks.walks.at(0).moves[0].said == std::vector<std::string>{"hi", "gold", "yes"});
	CHECK(walked.walks.walks.at(0).moves[1].said == std::vector<std::string>{"yes"});
	CHECK(walked.walks.walks.at(0).moves[1].goes_on);
	CHECK(keysOf(walked.walks.also_possible) == std::vector<uint32_t>{walked.step("Talk", 0)});
}

TEST_CASE("setting_an_unset_number_to_zero_changes_nothing", "[walk]") {
	const Walked walked(withFile(questFile(talkStep("Reset", "{ words = \"a\", sets = { a = 0 } }"))), 40);
	CHECK(walked.walks.walks.at(0).moves.empty());
	CHECK(keysOf(walked.walks.also_possible) == std::vector<uint32_t>{walked.step("Reset")});
}

TEST_CASE("worn_item_must_be_received", "[walk]") {
	const Walked walked(
		withFile(questFile(
			walkStep("Pass", 1, "needs = { a = 1 }, wears = { { id = 5 } }, sets = { a = 2 }")
			+ useStep("Dig", "needs = { b = 0 }, gives = { { id = 5 } }, sets = { b = 1 }")
			+ talkStep("Ask", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
		)),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	const std::vector<WalkedMove>& moves = walked.walks.walks.at(0).moves;
	REQUIRE(moves.size() == 3);
	CHECK(moves.back().step == walked.step("Pass"));
	CHECK(moves.back().after.items == std::map<uint32_t, int64_t>{{5, 1}});
}

TEST_CASE("gift_for_who_has_none_is_reached", "[walk]") {
	const Walked walked(
		withFile(questFile(talkStep(
			"Tear",
			"{ words = \"awaken\", needs = { a = 0 }, has = { { id = 5 } } }, { words = \"awaken\", needs = { a = 0 }, gives = { { id = 5 "
			"} } }"
		))),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	REQUIRE(walked.walks.walks.at(0).moves.size() == 1);
	CHECK(walked.walks.walks[0].moves[0].after.items == std::map<uint32_t, int64_t>{{5, 1}});
}

namespace {

	const std::string BY_A_FUNCTION
		= "local npc = NpcType(\"Kevin\")\nnpc:dialogue(NpcDialogue({ rules = NpcTalk.join(NpcTalk.greeting()) }))\n";

	Sample unreadableKevin(const std::string& steps) {
		Sample sample;
		sample.server.npcFile("Kevin.lua", BY_A_FUNCTION);
		sample.server.quest("q.lua", questFile(steps));
		return sample;
	}

} // namespace

TEST_CASE("talk_begins_when_the_greeting_cannot_be_read", "[walk]") {
	const Walked walked(
		unreadableKevin(
			talkStep("Ask", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
			+ talkStep(
				"Bring",
				"{ words = \"b\", needs = { a = 1 }, asks = \"q\" }, { words = \"yes\", after = \"q\", sets = { a = 2 }, ends = true }"
			)
			+ talkStep("Again", "{ words = \"c\", needs = { a = 2 }, sets = { a = 3 } }")
		),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.steps() == Steps{walked.step("Ask"), walked.step("Bring"), walked.step("Again")});
	for (const WalkedMove& move : walked.walks.walks.at(0).moves) {
		CHECK(move.said.front() == "hi");
		CHECK(move.certain);
	}
	CHECK(walked.walks.walks[0].moves[1].said == Said{"hi", "b", "yes"});
}

TEST_CASE("own_greeting_is_used_when_it_can_be_read", "[walk]") {
	Sample sample;
	// He greets only who has 60 = 1, and more rules come from a function.
	sample.server.npcFile(
		"Kevin.lua",
		"local npc = NpcType(\"Kevin\")\nnpc:dialogue(NpcDialogue({ rules = {\n"
			+ rule(GREETING + words("hello$") + asks(60, "=", 1), "{ say = \"Hello.\" }") + "NpcTalk.more(),\n} }))\n"
	);
	sample.server.quest("q.lua", questFile(talkStep("Ask", "{ words = \"a\", sets = { a = 1 } }")));
	const Walked walked(sample, 40);
	REQUIRE_FALSE(walked.book.npcs.npcs[0].unreadable.empty());
	REQUIRE(walked.walks.walks.size() == 1);
	CHECK(walked.walks.walks[0].given.numbers == std::map<uint32_t, int64_t>{{60, 1}});
	CHECK(walked.walks.walks[0].moves.at(0).said == Said{"hello", "a"});
}

TEST_CASE("no_talk_without_a_greeting", "[walk]") {
	Sample sample;
	sample.server.npc("Kevin", rule(words("job"), "{ say = \"None.\" }"));
	sample.server.quest("q.lua", questFile(talkStep("Ask", "{ words = \"a\", sets = { a = 1 } }")));
	const Walked walked(sample, 40);
	CHECK(walked.steps().empty());
	CHECK(walked.walks.not_reached == std::vector<uint32_t>{walked.step("Ask")});
}

TEST_CASE("no_talk_for_an_unreadable_npc_without_a_quest_file", "[walk]") {
	Sample sample;
	sample.server.npcFile(
		"Kevin.lua",
		"local npc = NpcType(\"Kevin\")\nnpc:dialogue(NpcDialogue({ rules = {\n" + rule(words("a"), sets(40, 1))
			+ "NpcTalk.more(),\n} }))\n"
	);
	const Walked walked(sample, 40);
	CHECK(walked.steps().empty());
	CHECK(walked.walks.not_reached.size() == 1);
}

namespace {

	/// A question for each of the ingredients and the answer that takes it, counting `a`.
	std::string ingredients(uint32_t count, const std::string& reward) {
		std::string numbers;
		std::string steps;
		for (uint32_t i = 0; i < count; ++i) {
			numbers += std::format("n{} = {}, ", i, 100 + i);
			steps += talkStep(
				std::format("Bring {}", i),
				std::format(
					"{{ words = \"i{0}$\", needs = {{ a = {{ max = {1} }}, n{0} = 0 }}, asks = \"q{0}\" }}, {{ words = \"yes$\", after = "
					"\"q{0}\", takes = {{ {{ id = {2} }} }}, sets = {{ n{0} = 1 }}, adds = {{ a = 1 }} }}",
					i,
					count - 1,
					500 + i
				)
			);
		}
		return "return { name = \"Q\", numbers = { a = 40, " + numbers + "}, steps = {" + steps
			+ talkStep("Reward", "{ words = \"mission$\", needs = " + reward + ", gives_outfit = { looks = { 1 } }, sets = { a = 50 } }")
			+ "} }";
	}

} // namespace

TEST_CASE("counts_ingredients_in_any_order", "[walk]") {
	for (const uint32_t count : {2U, 7U}) {
		INFO(count);
		const Walked walked(withFile(ingredients(count, std::format("{{ a = {} }}", count))), 40);
		CHECK(walked.walks.not_reached.empty());
		CHECK(walked.walks.complete);
		REQUIRE(walked.walks.walks.size() == 1);
		const std::vector<WalkedMove>& moves = walked.walks.walks[0].moves;
		REQUIRE(moves.size() == count + 1);
		CHECK(moves[count - 1].after.numbers.at(40) == count);
		CHECK(moves.back().step == walked.step("Reward"));
	}
	// The other way round, by hand.
	const Walked walked(withFile(ingredients(2, "{ a = 2 }")), 40);
	MoveFinder finder(walked.book, walked.quest(40));
	const auto after = [&](const PlayState& state, std::string_view title) {
		for (const Move& move : finder.find(state, {})) {
			if (move.step == walked.step(title)) {
				return move.after;
			}
		}
		FAIL("not possible: " << title);
		return state;
	};
	const PlayState both = after(after({}, "Bring 1"), "Bring 0");
	CHECK(both.numbers == std::map<uint32_t, int64_t>{{40, 2}, {100, 1}, {101, 1}});
	CHECK(after(both, "Reward").numbers.at(40) == 50);
}

TEST_CASE("place_counts_in_a_walk", "[walk]") {
	const Walked walked(
		withFile(questFile(
			useStep("Dig", "needs = { a = { max = 1 } }, adds = { a = 1 }") + useStep("End", "needs = { a = 2 }, sets = { b = 1 }")
		)),
		40
	);
	CHECK(walked.steps() == Steps{walked.step("Dig"), walked.step("Dig"), walked.step("End")});
	const std::vector<WalkedMove>& moves = walked.walks.walks[0].moves;
	REQUIRE(moves[1].numbers.size() == 1);
	CHECK(moves[1].numbers[0].before == 1);
	CHECK(moves[1].numbers[0].after == 2);
	CHECK(walked.walks.not_reached.empty());
	CHECK(CheckBook(walked.book).empty());
}

TEST_CASE("counting_ends_after_the_last_test", "[walk]") {
	const Walked walked(
		withFile(questFile(useStep("Dig", "adds = { a = 1 }") + walkStep("End", 1, "needs = { a = 5 }, sets = { b = 1 }"))),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
	CHECK(std::ranges::count(walked.steps(), walked.step("Dig")) <= 7);
}

TEST_CASE("counter_that_is_reset_ends", "[walk]") {
	const Walked walked(
		withFile(questFile(
			useStep("Count", "needs = { a = 0 }, adds = { a = 1 }")
			+ walkStep("Hand in", 1, "needs = { a = 1 }, sets = { a = 0 }, adds = { b = 1 }")
		)),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
	CHECK(walked.steps().size() < 10);
}

TEST_CASE("counting_step_still_collects", "[walk]") {
	const Walked walked(
		withFile(questFile(
			useStep("Dig", "gives = { { id = 5 } }, adds = { a = 1 }")
			+ talkStep("Reward", "{ words = \"r\", takes = { { id = 5, count = 10 } }, sets = { b = 1 } }")
		)),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
	CHECK(walked.steps().size() < 50);
}

TEST_CASE("counting_answer_opens_its_question_again", "[walk]") {
	const Walked walked(
		withFile(questFile(
			talkStep(
				"Talk",
				"{ words = \"a\", sets = { b = 1 }, adds = { a = 1 }, asks = \"q\" }, { words = \"yes\", after = \"q\", needs = { c = 1 }, "
				"sets = "
				"{ c = 2 } }"
			)
			+ useStep("Use", "needs = { b = 1, c = 0 }, sets = { c = 1 }")
		)),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
}

namespace {

	/// An answer that gives the number the value of `lhs op rhs`.
	std::string computes(int number, const std::string& lhs, const std::string& op, const std::string& rhs) {
		return std::format(
			"{{ setQuestValue = {{ id = {}, value = {{ binary = {{ op = \"{}\", lhs = {}, rhs = {} }} }} }} }},",
			number,
			op,
			lhs,
			rhs
		);
	}
	std::string valueOf(int number) {
		return std::format("{{ questValue = {} }}", number);
	}
	std::string counts(int number) {
		return computes(number, valueOf(number), "+", "1");
	}
	std::string hasFewer(int item, int count) {
		return std::format("{{ expr = {{ count = {} }}, op = \"<\", rhs = {} }},", item, count);
	}

} // namespace

TEST_CASE("counting_down_is_exact", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("start") + asks(40, "=", 0), sets(40, 10))
			+ rule(words("less") + asks(40, ">", 0), computes(40, valueOf(40), "-", "1"))
			+ rule(words("five") + asks(40, "=", 5), sets(41, 1))
		),
		40
	);
	CHECK(walked.walks.not_reached.empty());
}

TEST_CASE("delivers_one_by_one", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("start") + asks(40, "=", 0), "{ create = { item = 500, count = 10 } }," + sets(40, 1))
			+ rule(words("give") + asks(40, "=", 1) + has(500), takes("500") + counts(41))
			+ rule(words("done") + asks(40, "=", 1) + hasFewer(500, 1), sets(40, 2))
		),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
}

TEST_CASE("compared_items_are_collected", "[walk]") {
	const Walked walked(
		kevin(
			rule(words("dig") + asks(40, "=", 0), gives("500") + counts(41))
			+ rule(words("done") + asks(40, "=", 0) + "{ expr = { count = 500 }, op = \">\", rhs = 3 },", takes("500") + sets(40, 1))
		),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
}

TEST_CASE("two_steps_take_the_same_item", "[walk]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Start", "{ words = \"a\", needs = { a = 0 }, gives = { { id = 5, count = 20 } }, sets = { a = 3 } }")
			+ useStep("Dig", "needs = { a = 3 }, takes = { { id = 5 } }, gives = { { id = 6 } }, adds = { b = 1 }")
			+ walkStep("X", 1, "needs = { a = 3 }, takes = { { id = 6, count = 10 } }, sets = { a = 2 }")
			+ walkStep("Y", 2, "needs = { a = 2 }, takes = { { id = 6, count = 10 } }, sets = { a = 9 }")
		)),
		40
	);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
}

TEST_CASE("place_of_another_quest_counts", "[walk]") {
	Sample sample;
	sample.server.quest(
		"a.lua",
		"return { name = \"A\", numbers = { z = 80 }, uses = { n = 40 }, steps = { "
			+ useStep("Other", "needs = { n = { max = 9 } }, sets = { z = 1 }") + " } }"
	);
	sample.server.quest("b.lua", questFile(walkStep("Count", 1, "adds = { a = 1 }") + useStep("Last", "sets = { b = 1 }")));
	const Walked walked(sample, 40);
	CHECK(walked.walks.not_reached.empty());
	CHECK(walked.walks.complete);
}

TEST_CASE("counted_number_compared_with_another", "[walk]") {
	// The first way is the wrong one for "last", which only a walk without it finds.
	const Walked walked(
		kevin(
			rule(words("up"), counts(40) + counts(41))
			+ rule(words("more") + "{ expr = " + valueOf(40) + ", op = \">\", rhs = " + valueOf(41) + " },", sets(42, 1))
			+ rule(words("left") + asks(42, "=", 0), sets(42, 2)) + rule(words("right") + asks(42, "=", 0) + asks(40, ">", 0), sets(42, 3))
			+ rule(words("last") + asks(42, "=", 3), sets(42, 4))
		),
		40
	);
	CHECK(walked.walks.walks.at(0).stopped);
	CHECK_FALSE(walked.walks.complete);
	CHECK_FALSE(std::ranges::contains(walked.walks.not_reached, walked.step(5)));
}

TEST_CASE("count_to_1000", "[walk]") {
	const Walked walked(
		withFile(questFile(useStep("Dig", "adds = { a = 1 }") + walkStep("End", 1, "needs = { a = 1000 }, sets = { b = 1 }"))),
		40
	);
	CHECK(walked.walks.not_reached == Steps{walked.step("End")});
	CHECK_FALSE(walked.walks.complete);
}
