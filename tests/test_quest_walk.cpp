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
	CHECK(counter.steps().size() == 500);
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
