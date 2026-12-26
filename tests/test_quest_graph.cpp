#include "quest/npc_links.h"
#include "quest/quest_file_steps.h"
#include "quest/quest_graph.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	using Numbers = std::vector<uint32_t>;
	using Tests = std::vector<NumberTest>;

	std::vector<Numbers> numbersOf(const QuestBook& book) {
		std::vector<Numbers> all;
		for (const Quest& quest : book.quests) {
			all.push_back(quest.numbers);
		}
		return all;
	}

	std::vector<const Step*> chestsOf(const QuestBook& book) {
		std::vector<const Step*> chests;
		for (const Step& step : book.steps) {
			if (std::holds_alternative<ChestRef>(step.from)) {
				chests.push_back(&step);
			}
		}
		return chests;
	}

	std::vector<uint32_t> itemsOf(const std::vector<ChestItem>& items) {
		std::vector<uint32_t> ids;
		for (const ChestItem& item : items) {
			ids.push_back(item.item);
		}
		return ids;
	}

	/// The row a step is in, by its lowest number.
	uint32_t rowOf(const QuestBook& book, uint32_t step) {
		for (const Quest& quest : book.quests) {
			for (const QuestRow& row : quest.rows) {
				if (std::ranges::contains(row.steps, step)) {
					return row.numbers.front();
				}
			}
		}
		return 0;
	}

} // namespace

TEST_CASE("conversation_joins_numbers", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("mission") + asks(10, "=", 2), setsTopic(1)) + rule(words("yes") + topic(1), setsTopic(2))
			+ rule(words("yes") + topic(2), sets(11, 1))
	);
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{10, 11}});
	REQUIRE(QuestOf(book, 11));
	CHECK(QuestOf(book, 11) == QuestOf(book, 10));
	CHECK_FALSE(QuestOf(book, 12));
	// Only the answer that changes something is a step.
	CHECK(book.steps.size() == 1);
	CHECK(book.steps[0].who == std::vector<std::string>{"Kevin"});
	CHECK(book.steps[0].certain);
}

TEST_CASE("other_topic_joins_nothing", "[graph]") {
	Sample sample;
	sample.server.npc("Kevin", rule(words("mission") + asks(10, "=", 2), setsTopic(1)) + rule(words("yes") + topic(2), sets(11, 1)));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{11}});
	// A topic belongs to one NPC.
	sample.server.npc("Bob", rule(words("yes") + topic(1), sets(12, 1)));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{11}, {12}});
}

TEST_CASE("endless_talk_ends", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("start"), setsTopic(1)) + rule(words("a") + topic(1) + asks(10, "=", 1), setsTopic(2))
			+ rule(words("b") + topic(2), setsTopic(1) + sets(11, 1)) + rule(words("c") + topic(3) + asks(12, "=", 1), setsTopic(3))
	);
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{10, 11}});
	CHECK(book.steps[0].needs_before == Tests{{10, Compare::Equal, 1}});
}

TEST_CASE("branches_of_one_script_stay_apart", "[graph]") {
	Sample sample;
	sample.server.script(
		"crowbar.lua",
		onUse("id(3304)", whenNumber(20, 1, "player:setStorageValue(21, 2)") + "\n" + whenNumber(30, 1, "player:setStorageValue(30, 2)"))
	);
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{20, 21}, {30}});
}

TEST_CASE("unseparable_branch_joins_nothing", "[graph]") {
	Sample sample;
	sample.server.script(
		"lever.lua",
		onUse("aid(9)", "if player:getStorageValue(20) == 1 or player:getStorageValue(21) == 1 then\n player:setStorageValue(22, 1)\nend")
	);
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{22}});
	CHECK_FALSE(book.steps[0].certain);
}

TEST_CASE("chest_joins_through_its_item", "[graph]") {
	Sample sample;
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 3217) + chest(1015, 15, 777)));
	sample.server.script("bag.lua", onUse("id(3217)", "item:remove(1)\nplayer:setStorageValue(20, 2)"));
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{14, 20}});
	CHECK(book.quests[0].items == std::set<uint32_t>{3217});
	CHECK(book.quests[0].steps.size() == 2);
	REQUIRE(book.single_chests.size() == 1);
	CHECK(book.steps[book.single_chests[0]].sets == std::vector<NumberAssignment>{{15, 1}});
}

TEST_CASE("chest_of_no_quest_is_single", "[graph]") {
	Sample sample;
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1) + chest(1015, 15, 2)));
	sample.server.npc("Kevin", rule(words("reset"), sets(15, 0)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}, {.action_id = 1014, .item = 5, .at = {20, 10, 7}}};
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{15}});
	CHECK(book.quests[0].steps.size() == 2);
	REQUIRE(book.single_chests.size() == 1);
	CHECK(book.steps[book.single_chests[0]].places == std::vector<Position>{{10, 10, 7}, {20, 10, 7}});
}

TEST_CASE("row_is_the_number_needed_and_changed", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("a") + asks(40, "=", 1), sets(41, 1) + sets(40, 2)) + rule(words("b") + asks(40, "=", 2), sets(42, 1) + sets(41, 2))
			+ rule(words("c") + asks(42, ">", 1), sets(42, 0) + sets(40, 0))
	);
	const QuestBook book = sample.book();
	CHECK(rowOf(book, *stepOf(book, "Kevin", 0)) == 40);
	CHECK(rowOf(book, *stepOf(book, "Kevin", 1)) == 42);
	CHECK(rowOf(book, *stepOf(book, "Kevin", 2)) == 42);
	REQUIRE(book.quests.size() == 1);
	REQUIRE(book.quests[0].rows.size() == 2);
	CHECK(book.quests[0].rows[0].numbers == Numbers{40});
	CHECK(book.quests[0].rows[1].steps.size() == 2);
}

TEST_CASE("chest_is_in_the_row_of_its_door", "[graph]") {
	Sample sample;
	sample.server.npc("Kevin", rule(words("a") + asks(40, "=", 0), sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 3217) + chest(1015, 15, 3217)));
	sample.server.script("bag.lua", onUse("id(3217)", whenNumber(40, 1, "player:setStorageValue(40, 2)")));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}, {.action_id = 1015, .item = 5, .at = {50, 10, 7}}};
	sample.places.doors = {
		{.number = 40, .value = 1, .at = {11, 11, 7}},
		{.number = 40, .value = 2, .at = {30, 10, 7}},
		{.number = 99, .value = 2, .at = {31, 10, 7}},
	};
	const QuestBook book = sample.book();
	const auto chests = chestsOf(book);
	REQUIRE(chests.size() == 2);
	CHECK(chests[0]->door.value().on_map == 0U);
	CHECK(chests[0]->maybe_doors.empty());
	CHECK_FALSE(chests[1]->door);
	CHECK(chests[1]->maybe_doors == Numbers{1});
	REQUIRE(QuestOf(book, 40));
	CHECK(QuestOf(book, 40)->doors == Numbers{0, 1});
	CHECK(rowOf(book, static_cast<uint32_t>(chests[0] - book.steps.data())) == 40);
	CHECK(rowOf(book, static_cast<uint32_t>(chests[1] - book.steps.data())) == 15);
}

TEST_CASE("linked_door_guards_the_chest", "[graph]") {
	Sample sample;
	sample.server.npc("Kevin", rule(words("a") + asks(14, "=", 0), sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 41, .value = 1, .at = {11, 10, 7}}, {.number = 40, .value = 1, .at = {90, 11, 7}}};
	CHECK(chestsOf(sample.book())[0]->door.value().on_map == 0U);
	sample.corrections.doors = {{.door = {90, 11, 7}, .chest = {10, 10, 7}}, {.door = {1, 1, 1}, .chest = {10, 10, 7}}};
	const QuestBook book = sample.book();
	CHECK(chestsOf(book)[0]->door.value().on_map == 1U);
	CHECK(rowOf(book, static_cast<uint32_t>(chestsOf(book)[0] - book.steps.data())) == 40);
}

TEST_CASE("door_of_its_own_number_guards_nothing", "[graph]") {
	Sample sample;
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 14, .value = 1, .at = {11, 10, 7}}};
	CHECK_FALSE(chestsOf(sample.book())[0]->door);
}

TEST_CASE("answer_that_only_gives_the_item_is_a_step", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("letter") + asks(40, "=", 1), gives("500"))
			+ rule(words("done") + has(500) + asks(40, "=", 1), takes("500") + sets(40, 2)) + rule(words("start"), sets(40, 1))
			+ rule(words("else") + asks(40, "=", 1), gives("501"))
	);
	sample.server.npc("Shop", rule(words("letter"), gives("500")));
	const QuestBook book = sample.book();
	CHECK(stepOf(book, "Kevin", 0));
	CHECK_FALSE(stepOf(book, "Kevin", 3));
	CHECK_FALSE(stepOf(book, "Shop", 0));
	REQUIRE(book.quests.size() == 1);
	CHECK(book.quests[0].steps.size() == 3);
	CHECK(book.quests[0].items == std::set<uint32_t>{500});
	CHECK(rowOf(book, *stepOf(book, "Kevin", 0)) == 40);
	CHECK(itemsOf(book.steps[*stepOf(book, "Kevin", 1)].needs_items) == Numbers{500});
}

TEST_CASE("item_from_the_session", "[graph]") {
	const Sample sample = [] {
		Sample made;
		made.server.npc(
			"Kevin",
			rule(words("mission"), setsTopic(1)) + rule(words("yes") + topic(1), setsType(500) + setsTopic(2))
				+ rule(words("yes") + topic(2), takes(OF_TYPE) + sets(40, 1)) + rule(words("other"), setsType(501) + setsTopic(3))
		);
		return made;
	}();
	const QuestBook book = sample.book();
	CHECK(itemsOf(book.steps[*stepOf(book, "Kevin", 2)].takes) == Numbers{500});
}

TEST_CASE("takes_one_type_and_sets_another", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("swap"), setsType(500) + setsTopic(1))
			+ rule(words("yes") + topic(1), takes(OF_TYPE) + setsType(600) + gives(OF_TYPE) + sets(40, 1))
	);
	const QuestBook book = sample.book();
	const Step& step = book.steps[*stepOf(book, "Kevin", 1)];
	CHECK(itemsOf(step.takes) == Numbers{500});
	CHECK(itemsOf(step.gives) == Numbers{600});
}

TEST_CASE("shared_answer_is_one_step", "[graph]") {
	Sample sample;
	sample.server.catalogFile("guards", "return {\n" + rule(words("join") + asks(40, "=", 0), sets(40, 1)) + "}\n");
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
	sample.places.npcs = {{.name = "Mortimer", .at = {2, 2, 7}}, {.name = "angus", .at = {1, 1, 7}}, {.name = "Bob", .at = {3, 3, 7}}};
	const QuestBook book = sample.book();
	REQUIRE(book.steps.size() == 1);
	CHECK(book.steps[0].who == std::vector<std::string>{"Angus", "Mortimer"});
	CHECK(std::get<AnswerRef>(book.steps[0].from).at.size() == 2);
	CHECK(book.steps[0].places == std::vector<Position>{{1, 1, 7}, {2, 2, 7}});
	// catalog_users_are_named
	CHECK(book.catalog_users.at("guards") == std::vector<std::string>{"Angus", "Mortimer"});
}

TEST_CASE("needs_of_the_answer_before", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("a") + asks(40, "=", 4) + asks(41, "=", 1), setsTopic(1)) + rule(words("b") + asks(40, "=", 4), setsTopic(1))
			+ rule(words("yes") + topic(1), sets(42, 1)) + rule(words("c") + asks(43, "=", 1), sets(43, 2) + setsTopic(5))
			+ rule(words("yes") + topic(5), sets(44, 1))
	);
	const QuestBook book = sample.book();
	const Step& step = book.steps[*stepOf(book, "Kevin", 2)];
	CHECK(step.needs.empty());
	CHECK(step.needs_before == Tests{{40, Compare::Equal, 4}});
	// Not true any more once the answer has changed it.
	CHECK(book.steps[*stepOf(book, "Kevin", 4)].needs_before.empty());
}

TEST_CASE("together_and_apart", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("a") + asks(40, "=", 0), sets(41, 1) + sets(42, 1)) + rule(words("b"), sets(50, 1)) + rule(words("c"), sets(60, 1))
	);
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{40, 41, 42}, {50}, {60}});
	sample.corrections.apart = {{41, 42}};
	const QuestBook apart = sample.book();
	// Nothing changes 40, so no quest is left for it.
	CHECK(numbersOf(apart) == std::vector<Numbers>{{41, 42}, {50}, {60}});
	sample.corrections.together = {{42, 60}};
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{41, 42, 60}, {50}});
}

TEST_CASE("row_of_two_numbers", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("a"), sets(40, 1) + sets(41, 1) + sets(42, 1)) + rule(words("b"), sets(41, 2)) + rule(words("c"), sets(42, 2))
	);
	CHECK(sample.book().quests.at(0).rows.size() == 3);
	sample.corrections.rows = {{.numbers = {42, 40, 77}, .name = "Advancement"}, {.numbers = {41}, .name = "Bones"}};
	const QuestBook book = sample.book();
	const std::vector<QuestRow>& rows = book.quests.at(0).rows;
	REQUIRE(rows.size() == 2);
	CHECK(rows[0].numbers == Numbers{40, 42});
	CHECK(rows[0].steps.size() == 2);
	CHECK(rows[0].name == "Advancement");
	CHECK(rows[1].name == "Bones");
}

TEST_CASE("unknown_numbers_are_ignored", "[graph]") {
	Sample sample;
	sample.server.npc("Kevin", rule(words("a"), sets(40, 1)) + rule(words("b") + asks(41, "=", 1), sets(42, 1)));
	sample.corrections = {
		.quests = {{.number = 42, .name = "Second"}, {.number = 41, .name = "First", .hidden = true}, {.number = 999, .name = "None"}},
		.rows = {{.numbers = {999}, .name = "None"}},
		.together = {{999, 998}, {999, 40}},
		.apart = {{999}},
		.doors = {},
	};
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{40}, {41, 42}});
	CHECK(book.quests.at(0).name.empty());
	// Of two names the one of the lower number wins.
	CHECK(book.quests.at(1).name == "First");
	CHECK(book.quests.at(1).hidden);
}

TEST_CASE("answer_for_a_lost_item", "[graph]") {
	Sample sample;
	sample.server.npc(
		"Kevin",
		rule(words("mission"), setsType(500) + setsTopic(1))
			+ rule(
				words("yes") + topic(1) + "{ expr = { count = { session = \"type\" } }, op = \"<\", rhs = { session = \"amount\" } },",
				sets(40, 0)
			)
	);
	CHECK(sample.book().steps.at(0).lacks_items == Numbers{500});
}

TEST_CASE("other_words_for_one_answer_are_one_step", "[graph]") {
	const std::string repeat = "{ repeatPrevious = true },";
	Sample sample;
	sample.places.npcs = {{.name = "Kevin", .at = {1, 2, 7}}};
	sample.server.npc(
		"Kevin",
		rule(words("letter") + asks(10, "=", 0), sets(10, 1)) + rule(words("mail") + asks(10, "=", 0), repeat)
			+ rule(words("post") + asks(10, "=", 0), repeat) + rule(words("bill") + asks(10, "=", 4), repeat)
	);
	const QuestBook book = sample.book();
	REQUIRE(book.steps.size() == 2);
	CHECK(stepOf(book, "Kevin", 0) == stepOf(book, "Kevin", 1));
	CHECK(stepOf(book, "Kevin", 0) == stepOf(book, "Kevin", 2));
	CHECK(book.steps[0].who == std::vector<std::string>{"Kevin"});
	CHECK(book.steps[0].places.size() == 1);
	// It asks for something else.
	CHECK(stepOf(book, "Kevin", 3) == 1);
}

TEST_CASE("number_of_a_greeting_joins_the_quest_of_the_npc", "[graph]") {
	Sample sample;
	sample.server.npc("Umar", rule(words("yes"), sets(78, 2)));
	sample.server.npc("Gabel", rule(GREETING + asks(78, "=", 2), "") + rule(words("report") + asks(83, "=", 0), sets(83, 1)));
	// Angry at first sight, and the same quest again.
	sample.server.npc("Orc King", rule(GREETING + asks(18, "=", 0), sets(18, 1)) + rule(words("lamp") + asks(83, "=", 1), sets(84, 1)));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{18, 78, 83, 84}});
	sample.corrections.apart = {{78}};
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{18, 83, 84}, {78}});
}

TEST_CASE("greetings_of_two_quests_join_nothing", "[graph]") {
	Sample sample;
	sample.server.npc("Umar", rule(words("yes"), sets(78, 2)));
	SECTION("two NPCs") {
		sample.server.npc("Gabel", rule(GREETING + asks(78, "=", 2), "") + rule(words("report"), sets(10, 1)));
		sample.server.npc("Malor", rule(GREETING + asks(78, "=", 3), "") + rule(words("report"), sets(20, 1)));
	}
	SECTION("one NPC") {
		sample.server.npc(
			"Gabel",
			rule(GREETING + asks(78, "=", 2), "") + rule(words("report"), sets(10, 1)) + rule(words("bread"), sets(20, 1))
		);
	}
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{10}, {20}, {78}});
}

TEST_CASE("greeting_does_not_join_whole_quests", "[graph]") {
	Sample sample;
	sample.server.npc("Hairycles", rule(words("moss") + asks(93, "=", 1), sets(94, 1)));
	sample.server.npc("Prophet", rule(GREETING + asks(93, "=", 1), "") + rule(words("report"), sets(10, 1)));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{10}, {93, 94}});
}

TEST_CASE("greeting_number_nothing_sets_is_no_part", "[graph]") {
	Sample sample;
	sample.server.npc("Gabel", rule(GREETING + asks(78, "=", 2), "") + rule(words("report"), sets(10, 1)));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{10}});
}

TEST_CASE("steps_that_set_a_number", "[graph]") {
	Sample sample;
	sample.server.npc("Queen", rule(words("seal"), sets(27, 1)) + rule(words("no"), sets(27, 2)));
	sample.server.npc(
		"King",
		rule(words("a"), "{ setQuestValue = { id = 27, value = { questValue = 5 } } },") + rule(words("b"), sets(28, 1))
	);
	const QuestBook book = sample.book();
	const auto from = [&](uint32_t number, int64_t value) {
		std::vector<std::string> names;
		for (const uint32_t step : StepsThatSet(book, number, value)) {
			names.push_back(book.steps[step].who.front());
		}
		return names;
	};
	CHECK(StepsThatSet(book, 27, 1) == std::vector<uint32_t>{*stepOf(book, "Queen", 0)});
	// Nothing sets it for certain, so whatever may do it.
	CHECK(from(27, 7) == std::vector<std::string>{"King"});
	CHECK(from(28, 3).empty());
	CHECK(from(99, 1).empty());
}

TEST_CASE("step_from_a_script", "[graph]") {
	Sample sample;
	sample.server.script(
		"use.lua",
		onUse("aid(3031)", "if player:getItemCount(9) >= 2 and player:getStorageValue(5) == 1 then\n player:setStorageValue(5, 2)\nend")
			+ onStepIn(
				"id(7)",
				"if fromPosition.x == 1 and fromPosition.y == 2 and fromPosition.z == 3 then\n creature:setStorageValue(5, 1)\nend"
			)
	);
	sample.places.marked = {{.action_id = 3031, .item = 5, .at = {10, 10, 7}}, {.action_id = 1, .item = 5, .at = {11, 10, 7}}};
	const QuestBook book = sample.book();
	REQUIRE(book.steps.size() == 2);
	CHECK(book.steps[0].places == std::vector<Position>{{10, 10, 7}});
	CHECK(book.steps[0].needs == Tests{{5, Compare::Equal, 1}});
	CHECK(itemsOf(book.steps[0].needs_items) == Numbers{9});
	CHECK(book.steps[1].places == std::vector<Position>{{1, 2, 3}});
	CHECK(book.steps[1].who.empty());
}

TEST_CASE("rules_on_the_way", "[links]") {
	const NpcSet set = Server()
						   .npc(
							   "Kevin",
							   rule(words("a"), setsTopic(1)) + rule(words("b"), setsTopic(2))
								   + rule(words("c"), "{ set = { var = \"data\", value = 1 } },")
								   + rule(words("d"), "{ set = { var = \"data\", value = 2 } },")
								   + rule(words("e"), "{ set = { var = \"data\", value = { capture = 1 } } },")
								   + rule(words("f") + topic(1) + "{ expr = { session = \"data\" }, op = \"=\", rhs = 1 },", sets(5, 1))
						   )
						   .npcs();
	CHECK(RulesOnTheWay(set.npcs[0], {5}) == std::set<uint32_t>{0, 2, 4, 5});
	CHECK(RulesOnTheWay(set.npcs[0], {1}) == std::set<uint32_t>{1});
}

TEST_CASE("facts_of_rules", "[links]") {
	const NpcSet set
		= Server()
			  .npc(
				  "Kevin",
				  rule(words("a") + "{ expr = { questValue = 5 }, op = \"<\", rhs = { questValue = 6 } },", sets(7, 1))
					  + rule(
						  words("b"),
						  "{ setQuestValue = { id = 7, value = { binary = { op = \"+\", lhs = { questValue = 7 }, rhs = 1 } } } }"
					  )
					  + rule(words("c"), "{ repeatPrevious = true }") + rule(words("d") + "{ custom = \"rich\" }", "")
					  + rule(words("e"), "{ setQuestValue = { id = f(), value = 1 } }")
			  )
			  .npcs();
	const std::vector<RuleFacts> facts = FactsOfRules(set.npcs[0]);
	REQUIRE(facts.size() == 5);
	CHECK(facts[0].asks == std::set<uint32_t>{5, 6});
	CHECK(facts[0].needs.empty());
	CHECK(facts[0].certain);
	CHECK(facts[1].sets == std::vector<NumberAssignment>{{7, std::nullopt}});
	CHECK(facts[2].sets == facts[1].sets);
	CHECK_FALSE(facts[3].certain);
	CHECK(facts[4].sets.empty());
	CHECK_FALSE(facts[4].certain);
}

TEST_CASE("items_a_rule_asks_for", "[links]") {
	const NpcSet set
		= Server()
			  .npc(
				  "Kevin",
				  rule("{ expr = { count = 5 }, op = \">\", rhs = 2 },", "") + rule("{ expr = { count = 5 }, op = \"<\", rhs = 2 },", "")
					  + rule("{ expr = { count = 5 }, op = \"=\", rhs = 0 },", "")
			  )
			  .npcs();
	const std::vector<RuleFacts> facts = FactsOfRules(set.npcs[0]);
	CHECK(facts[0].asks_items == std::set<uint32_t>{5});
	REQUIRE(facts[0].needs_items.size() == 1);
	CHECK(facts[0].needs_items[0].count == 3);
	// Too few is no need.
	CHECK(facts[1].asks_items == std::set<uint32_t>{5});
	CHECK(facts[1].needs_items.empty());
	CHECK(facts[1].lacks_items == std::vector<uint32_t>{5});
	CHECK(facts[0].lacks_items.empty());
	CHECK(facts[2].needs_items.empty());
	CHECK(facts[2].lacks_items == std::vector<uint32_t>{5});
}

TEST_CASE("rules_that_lead_back_to_their_own_topic", "[graph]") {
	Server server;
	server.npc(
		"Kevin",
		rule(words("again") + topic(1) + asks(5, "=", 1), setsTopic(1)) + rule(words("yes") + topic(1), sets(6, 1))
			+ rule(GREETING + words("hi$") + asks(5, "=", 1), setsTopic(1))
	);
	const std::vector<RuleFacts> facts = FactsOfRules(server.npcs().npcs[0]);
	CHECK(facts[1].needs_before == std::vector<NumberTest>{{5, Compare::Equal, 1}});
	CHECK(facts[0].needs_before.empty());
}

namespace {

	/// A server with a greeting NPC "Kevin", a quest file, and more.
	Sample withQuest(const std::string& text, const std::string& rules = "") {
		Sample sample;
		sample.server.npc("Kevin", rule(words("hi$") + GREETING, "{ say = \"Hello.\" }") + rules).quest("q.lua", text);
		return sample;
	}

	std::string questOf(const std::string& steps, const std::string& log = "") {
		return "return { name = \"The Key\", numbers = { key = 50, door = 51 }, uses = { other = 60 },\nsteps = {\n" + steps + "\n}, " + log
			+ " }";
	}

	const Quest& fileQuest(const QuestBook& book, uint32_t file = 0) {
		const auto quest = std::ranges::find(book.quests, std::optional(file), &Quest::file);
		REQUIRE(quest != book.quests.end());
		return *quest;
	}

	std::vector<std::string> titlesOf(const QuestBook& book, const std::vector<uint32_t>& steps) {
		std::vector<std::string> titles;
		for (const uint32_t step : steps) {
			titles.push_back(book.steps[step].title);
		}
		return titles;
	}

	const Step& stepNamed(const QuestBook& book, std::string_view title) {
		const auto step = std::ranges::find(book.steps, title, &Step::title);
		REQUIRE(step != book.steps.end());
		return *step;
	}

	using Texts = std::vector<std::string>;

} // namespace

TEST_CASE("file_is_one_quest", "[graph]") {
	const QuestBook book
		= withQuest(questOf(
						talkStep("Talk", "{ words = \"a\", needs = { key = 0 }, sets = { key = 1 }, takes = { { id = 9 } } }")
							+ "{ name = \"Use\", use = { on = 5, at = { 1, 1, 7 }, tool = 6 }, needs = { key = { min = 1, max = 3 } }, "
							  "sets = { key = 2 }, gives = { { id = 9, inside = { { id = 8, count = 2 } } } }, drops = { { id = 7, at = { "
							  "1, 2, 7 } } } },\n"
							  "{ name = \"Chest\", chest = { item = 5, at = { 2, 1, 7 } }, once = \"door\", has = { { id = 4 } } },\n"
							  "{ name = \"Door\", door = { item = 5, at = { 3, 9, 7 } }, needs = { key = { min = 2 } } },\n"
							  "{ name = \"Walk\", walk = { at = { 4, 1, 7 } }, needs = { other = { max = 4 } } },",
						"log = { starts = { key = 1 }, missions = { { name = \"Mission\", number = \"key\", texts = { [1] = \"t\" } } } }"
					))
			  .book();
	REQUIRE(book.quests.size() == 1);
	const Quest& quest = book.quests[0];
	CHECK(quest.name == "The Key");
	CHECK(quest.file == 0U);
	CHECK(quest.numbers == Numbers{50, 51});
	CHECK(titlesOf(book, quest.steps) == Texts{"Talk", "Use", "Chest", "Door", "Walk"});
	CHECK(quest.items == std::set<uint32_t>{9});
	REQUIRE(quest.rows.size() == 2);
	CHECK(quest.rows[0].name == "Mission");
	// The door asks for the key. The barrier has no number of the quest and stands with the step before it.
	CHECK(titlesOf(book, quest.rows[0].steps) == Texts{"Talk", "Use", "Door", "Walk"});
	CHECK(quest.rows[1].name == "door");
	CHECK(titlesOf(book, quest.rows[1].steps) == Texts{"Chest"});

	const Step& talk = stepNamed(book, "Talk");
	CHECK(std::holds_alternative<AnswerRef>(talk.from));
	CHECK(talk.who == Texts{"Kevin"});
	CHECK(talk.counts_always);
	const Step& use = stepNamed(book, "Use");
	REQUIRE(std::holds_alternative<FileRef>(use.from));
	CHECK(std::get<FileRef>(use.from).at == QuestStepRef{.quest = 0, .step = 1});
	CHECK(use.needs == Tests{{50, Compare::GreaterEqual, 1}, {50, Compare::LessEqual, 3}});
	CHECK(itemsOf(use.needs_items) == Numbers{6});
	CHECK(itemsOf(use.gives) == Numbers{9, 8, 7});
	CHECK(use.sets == std::vector<NumberAssignment>{{50, 2}});
	CHECK(use.places == std::vector<Position>{{1, 1, 7}});
	CHECK(use.counts_always);
	const Step& chest = stepNamed(book, "Chest");
	CHECK(chest.needs == Tests{{51, Compare::Equal, 0}});
	CHECK(chest.sets == std::vector<NumberAssignment>{{51, 1}});
	CHECK(itemsOf(chest.needs_items) == Numbers{4});
	CHECK(stepNamed(book, "Door").needs == Tests{{50, Compare::GreaterEqual, 2}});
	CHECK(stepNamed(book, "Walk").needs == Tests{{60, Compare::LessEqual, 4}});
}

TEST_CASE("mission_of_a_script_belongs_to_it", "[graph]") {
	const QuestBook book
		= withQuest(
			  questOf(
				  talkStep("Talk", "{ words = \"a\", sets = { key = 1 } }"),
				  "log = { starts = { key = 1 }, missions = { { name = \"Old\", number = \"other\", texts = { [1] = \"t\" } } } }"
			  ),
			  rule(words("b"), sets(60, 1))
		)
			  .book();
	REQUIRE(numbersOf(book) == std::vector<Numbers>{{50, 51, 60}});
	REQUIRE(book.quests[0].rows.size() == 2);
	CHECK(book.quests[0].rows[1].name == "Old");
	CHECK(book.quests[0].rows[1].steps == std::vector<uint32_t>{*stepOf(book, "Kevin", 2)});
}

TEST_CASE("outside_steps_do_not_join", "[graph]") {
	const std::string text = questOf(talkStep("Talk", "{ words = \"a\", needs = { other = 2 }, sets = { key = 1 } }"));
	const QuestBook book
		= withQuest(text, rule(words("b") + asks(50, "=", 1), sets(50, 2) + sets(90, 1) + sets(91, 1)) + rule(words("c"), sets(60, 2)))
			  .book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{50, 51}, {60}, {90, 91}});
	const uint32_t outside = *stepOf(book, "Kevin", 2);
	CHECK(std::ranges::contains(fileQuest(book).steps, outside));
	CHECK(book.quests[2].steps == std::vector<uint32_t>{outside});
	CHECK_FALSE(std::ranges::contains(fileQuest(book).steps, *stepOf(book, "Kevin", 3)));
}

TEST_CASE("number_of_a_file_joins_no_greeting", "[graph]") {
	Sample sample = withQuest(questOf(talkStep("Talk", "{ words = \"a\", sets = { key = 1 } }")));
	sample.server.npc("Gabel", rule(GREETING + asks(50, "=", 1), "") + rule(words("x"), sets(90, 1)));
	sample.server.npc("Malor", rule(GREETING + asks(78, "=", 1), sets(78, 1)) + rule(words("x"), sets(50, 5)));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{50, 51}, {78}, {90}});
}

TEST_CASE("corrections_leave_it_whole", "[graph]") {
	Sample sample = withQuest(
		questOf(talkStep("Talk", "{ words = \"a\", sets = { key = 1 } }, { words = \"b\", sets = { door = 1 } }")),
		rule(words("x"), sets(90, 1)) + rule(words("y"), sets(91, 1))
	);
	sample.corrections = {
		.quests = {{.number = 50, .name = "Mine", .hidden = true}},
		.rows = {{.numbers = {50, 51}, .name = "One row"}},
		.together = {{50, 90, 91}},
		.apart = {{51}},
		.doors = {},
	};
	const QuestBook book = sample.book();
	CHECK(numbersOf(book) == std::vector<Numbers>{{50, 51}, {90, 91}});
	CHECK(book.quests[0].name == "The Key");
	CHECK(book.quests[0].hidden);
	CHECK(book.quests[0].rows.size() == 2);
}

TEST_CASE("box_for_what_does_something", "[graph]") {
	const QuestBook book
		= withQuest(
			  questOf(
				  talkStep(
					  "Order",
					  "{ words = \"a\", asks = \"q\" }, { words = \"yes\", after = \"q\", sets = { door = 1 } }, { words = \"b\" }"
				  )
				  + talkStep(
					  "Sail",
					  "{ words = \"sail\", needs = { key = 2 }, asks = \"sail\" }, "
					  "{ words = \"yes\", after = \"sail\", takes_money = 5, teleport = { 1, 1, 7 } }, { words = \"no\", after = \"sail\" }"
				  )
				  + talkStep("Only words", "{ words = \"c\" }, { words = \"d\" }")
			  )
		)
			  .book();
	const Quest& quest = fileQuest(book);
	CHECK(titlesOf(book, quest.steps) == Texts{"Order", "Sail", "Only words"});
	CHECK(stepOf(book, "Kevin", 1) == quest.steps[0]);
	CHECK(stepOf(book, "Kevin", 4) == quest.steps[1]);
	CHECK(stepOf(book, "Kevin", 6) == quest.steps[2]);
	REQUIRE(quest.rows.size() == 2);
	// The question before it asks for the key. A step without any number stands with the one before it.
	CHECK(titlesOf(book, quest.rows[0].steps) == Texts{"Sail", "Only words"});
	CHECK(titlesOf(book, quest.rows[1].steps) == Texts{"Order"});
}

TEST_CASE("experience_alone_is_a_step", "[graph]") {
	const QuestBook book = withQuest(questOf(talkStep("Learn", "{ words = \"a\" }, { words = \"b\", gives_experience = 5 }"))).book();
	CHECK_FALSE(stepOf(book, "Kevin", 0));
	CHECK(stepOf(book, "Kevin", 1));
}

TEST_CASE("step_without_a_number_can_come_first", "[graph]") {
	const std::string text
		= questOf(talkStep("Only words", "{ words = \"c\" }") + talkStep("Set", "{ words = \"d\", sets = { door = 1 } }"));
	// The step from outside is made before those of the file.
	const QuestBook book = withQuest(text, rule(words("x"), sets(51, 2))).book();
	const Quest& quest = fileQuest(book);
	REQUIRE(quest.rows.size() == 2);
	CHECK(titlesOf(book, quest.rows[0].steps) == Texts{"Only words"});
}

TEST_CASE("file_without_a_number_is_no_quest", "[graph]") {
	const QuestBook book
		= withQuest("return { name = \"Q\", steps = { " + talkStep("S", "{ words = \"a\", gives = { { id = 5 } } }") + " } }").book();
	CHECK(book.quests.empty());
	CHECK(book.steps.empty());
}

TEST_CASE("declared_script_counts_once", "[graph]") {
	Sample sample = withQuest(questOf("{ name = \"Rake\", script = \"scripts/rake.lua\", needs = { other = 1 }, sets = { key = 2 } },"));
	const std::string other = whenNumber(60, 1, "player:setStorageValue(50, 2)") + "\n" + whenNumber(60, 3, "player:setStorageValue(50, 3)")
		+ "\n" + whenNumber(90, 0, "player:addItem(7, 1)\n player:setStorageValue(90, 1)");
	sample.server.script("rake.lua", onUse("id(5)", other))
		.script("other.lua", onUse("id(6)", whenNumber(60, 1, "player:setStorageValue(50, 2)")));
	const QuestBook book = sample.book();
	const Quest& quest = fileQuest(book);
	// The declared one, the arm that sets another value, and that of another script.
	REQUIRE(quest.steps.size() == 3);
	const Step& declared = stepNamed(book, "Rake");
	CHECK(declared.needs == Tests{{60, Compare::Equal, 1}});
	CHECK(declared.sets == std::vector<NumberAssignment>{{50, 2}});
	CHECK_FALSE(declared.counts_always);
	CHECK(numbersOf(book) == std::vector<Numbers>{{50, 51}, {90}});
	CHECK(book.quests[1].steps.size() == 1);
}

TEST_CASE("script_step_is_where_its_npc_stands", "[graph]") {
	const auto places = [](const std::string& script) {
		Sample sample = withQuest(questOf("{ name = \"S\", script = \"" + script + "\", sets = { key = 2 } },"));
		sample.server.script("rake.lua", "");
		sample.places.npcs = {{.name = "kevin", .at = {9, 1, 7}}, {.name = "Gabel", .at = {5, 5, 7}}, {.name = "Kevin", .at = {2, 1, 7}}};
		const QuestBook book = sample.book();
		return stepNamed(book, "S").places;
	};
	const std::vector<Position> both{{9, 1, 7}, {2, 1, 7}};
	CHECK(places("npc/scripts/Kevin.lua") == both);
	CHECK(places("npc/scripts/../scripts/Kevin.lua") == both);
	CHECK(places("scripts/rake.lua").empty());
}

TEST_CASE("npcs_of_one_script_count_once", "[graph]") {
	Server server;
	const std::string talk = ":dialogue(NpcDialogue({ rules = {} }))\n";
	server.npcFile("two.lua", "local a = NpcType(\"Ann\")\na" + talk + "local b = NpcType(\"Bob\")\nb" + talk);
	server.npcFile("twice.lua", "local a = NpcType(\"Cid\")\na" + talk + "local b = NpcType(\"cid\")\nb" + talk);
	const NpcSet npcs = server.npcs();
	const auto names = [&](const std::string& file) { return NpcsOfScript(npcs, {.file = file, .needs = {}, .sets = {}}); };
	CHECK(names("npc/scripts/two.lua") == Texts{"Ann", "Bob"});
	CHECK(names("npc/scripts/twice.lua") == Texts{"Cid"});
	CHECK(names("npc/lib/two.lua").empty());
}

TEST_CASE("place_of_a_script_step_changes_no_quest", "[graph]") {
	const auto made = [](bool on_map) {
		Sample sample = withQuest(
			questOf("{ name = \"S\", script = \"npc/scripts/Kevin.lua\", sets = { key = 2 } },"),
			rule(words("a") + asks(14, "=", 1), sets(40, 1))
		);
		sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
		sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
		sample.places.doors = {{.number = 40, .value = 1, .at = {50, 10, 7}}, {.number = 50, .value = 1, .at = {51, 10, 7}}};
		if (on_map) {
			sample.places.npcs = {{.name = "Kevin", .at = {50, 11, 7}}};
		}
		return sample.book();
	};
	const QuestBook without = made(false);
	const QuestBook with = made(true);
	CHECK(stepNamed(without, "S").places.empty());
	CHECK(stepNamed(with, "S").places.size() == 1);
	CHECK(numbersOf(without) == numbersOf(with));
	CHECK(without.single_chests == with.single_chests);
	REQUIRE(without.quests.size() == with.quests.size());
	for (size_t i = 0; i < with.quests.size(); ++i) {
		CHECK(without.quests[i].steps == with.quests[i].steps);
		CHECK(without.quests[i].doors == with.quests[i].doors);
	}
	CHECK(chestsOf(without)[0]->maybe_doors == Numbers{0});
	CHECK(chestsOf(with)[0]->maybe_doors == Numbers{0});
	REQUIRE(without.steps.size() == with.steps.size());
	for (size_t i = 0; i < with.steps.size(); ++i) {
		CHECK_FALSE(with.steps[i].door);
		CHECK_FALSE(without.steps[i].door);
	}
}

namespace {

	using Destinations = std::vector<StepDestination>;

	/// Of every step of the quest file, in its order.
	std::vector<Destinations> destinationsIn(const std::string& steps) {
		const QuestBook book = withQuest(questOf(steps)).book();
		std::vector<Destinations> all;
		for (const uint32_t step : fileQuest(book).steps) {
			all.push_back(DestinationsOf(book, step));
		}
		return all;
	}

} // namespace

TEST_CASE("answer_leads_somewhere", "[graph]") {
	const auto all = destinationsIn(
		talkStep("T", "{ words = \"a\", sets = { key = 1 } }, { words = \"b\", sets = { key = 2 }, teleport = { 10, 20, 7 } }")
	);
	CHECK(all == std::vector<Destinations>{{}, {{.at = {10, 20, 7}, .otherwise = false}}});
}

TEST_CASE("place_leads_somewhere_or_else", "[graph]") {
	const std::string walk = "{ name = \"W\", walk = { at = { 1, 1, 7 } }, needs = { key = 1 }, ";
	const std::string otherwise = "otherwise = { teleport = { 3, 3, 7 } } },";
	const StepDestination there{.at = {2, 2, 7}, .otherwise = false};
	const StepDestination back{.at = {3, 3, 7}, .otherwise = true};
	CHECK(destinationsIn(walk + "teleport = { 2, 2, 7 }, " + otherwise) == std::vector<Destinations>{{there, back}});
	CHECK(destinationsIn(walk + "sets = { key = 2 }, " + otherwise) == std::vector<Destinations>{{back}});
	CHECK(destinationsIn(walk + "sets = { key = 2 } },") == std::vector<Destinations>{{}});
}

TEST_CASE("other_steps_lead_nowhere", "[graph]") {
	CHECK(destinationsIn("{ name = \"S\", script = \"npc/scripts/Kevin.lua\", sets = { key = 2 } },") == std::vector<Destinations>{{}});
	Sample sample;
	sample.server.npc("Kevin", rule(words("a"), sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	const QuestBook book = sample.book();
	REQUIRE(book.steps.size() == 2);
	CHECK(DestinationsOf(book, 0).empty());
	CHECK(DestinationsOf(book, 1).empty());
}

TEST_CASE("declared_script_may_compute_its_value", "[graph]") {
	Sample sample = withQuest(questOf("{ name = \"Rake\", script = \"scripts/rake.lua\", sets = { key = 2 } },"));
	sample.server.script("rake.lua", onUse("id(5)", "player:setStorageValue(50, player:getStorageValue(50) + 1)"));
	CHECK(titlesOf(sample.book(), fileQuest(sample.book()).steps) == Texts{"Rake"});
}

TEST_CASE("number_that_two_files_look_at", "[graph]") {
	const auto file = [](const std::string& name, int number) {
		return std::format(
			"return {{ name = \"{}\", numbers = {{ own = {} }}, uses = {{ other = 60 }}, steps = {{ {{ name = \"S\", use = {{ on = 5, at = "
			"{{ 1, 1, 7 }} }}, "
			"sets = {{ own = 1 }} }} }}, log = {{ starts = {{ own = 1 }}, missions = {{ {{ name = \"M\", number = \"other\", texts = {{ "
			"[1] = \"t\" }} }} }} }} }}",
			name,
			number
		);
	};
	Sample sample;
	sample.server.quest("a.lua", file("A", 71)).quest("b.lua", file("B", 50));
	CHECK(numbersOf(sample.book()) == std::vector<Numbers>{{50}, {60, 71}});
}

TEST_CASE("map_numbers_do_not_count_there", "[graph]") {
	Sample sample = withQuest(questOf(
		"{ name = \"D\", door = { item = 5, at = { 1, 1, 7 } } }, { name = \"C\", chest = { item = 6, at = { 2, 1, 7 } }, once = \"key\" },"
		"{ name = \"U\", use = { on = 7, at = { 3, 1, 7 } } },"
	));
	sample.places.doors = {{.number = 90, .value = 1, .at = {1, 1, 7}}, {.number = 90, .value = 1, .at = {9, 1, 7}}};
	sample.places.marked = {
		{.action_id = 1001, .item = 6, .at = {2, 1, 7}},
		{.action_id = 1002, .item = 7, .at = {3, 1, 7}},
		{.action_id = 1003, .item = 8, .at = {2, 1, 7}},
	};
	const QuestBook book = sample.book();
	REQUIRE(book.places.doors.size() == 1);
	CHECK(book.places.doors[0].at == Position(9, 1, 7));
	REQUIRE(book.places.marked.size() == 2);
	CHECK(book.places.marked[0].action_id == 1002);
	CHECK(book.places.marked[1].action_id == 1003);
}

TEST_CASE("chest_behind_a_door_of_a_file", "[graph]") {
	const auto chestBehind = [](const std::string& doors) {
		Sample sample = withQuest(questOf(doors));
		sample.server.script("quests.lua", chestTable(chest(1014, 14, 5)));
		sample.places.marked = {{.action_id = 1014, .item = 9, .at = {10, 10, 7}}};
		return *chestsOf(sample.book())[0];
	};
	const std::string door = "{ name = \"D\", door = { item = 5, at = { 11, 10, 7 } }, ";
	const Step one = chestBehind(door + "needs = { key = { min = 2 } } },");
	REQUIRE(one.door);
	CHECK(one.door->needs == Tests{{50, Compare::GreaterEqual, 2}});
	CHECK_FALSE(one.door->on_map);
	CHECK_FALSE(one.door->asks_more);
	CHECK(one.isCertain());
	CHECK_FALSE(chestBehind(door + "},").door);
	for (const std::string& more :
		 {door + "needs = { key = 1 } }, " + door + "needs = { key = 3 } },",
		  door + "needs = { key = 1 }, has = { { id = 5 } } },",
		  door + "level = 5 },",
		  door + "wears = { { id = 5 } } },",
		  door + "takes_money = 5 },"}) {
		INFO(more);
		const Step unsure = chestBehind(more);
		REQUIRE(unsure.door);
		CHECK(unsure.door->needs.empty());
		CHECK(unsure.door->asks_more);
		CHECK_FALSE(unsure.isCertain());
	}
	// A door that opens with the chest itself is a way out.
	const QuestBook own
		= withQuest(
			  questOf("{ name = \"C\", chest = { item = 6, at = { 10, 10, 7 } }, once = \"key\" }," + door + "needs = { key = 1 } },")
		)
			  .book();
	CHECK_FALSE(stepNamed(own, "C").door);
	const QuestBook other
		= withQuest(
			  questOf("{ name = \"C\", chest = { item = 6, at = { 10, 10, 7 } }, once = \"key\" }," + door + "needs = { door = 1 } },")
		)
			  .book();
	REQUIRE(stepNamed(other, "C").door);
	CHECK(stepNamed(other, "C").door->needs == Tests{{51, Compare::Equal, 1}});
}

TEST_CASE("answer_for_a_lost_item_of_a_file", "[graph]") {
	const auto lacks = [](const std::string& first, const std::string& second) {
		const QuestBook book
			= withQuest(questOf(talkStep(
							"S",
							"{ words = \"a\", sets = { door = 1 }, " + first + " }, { words = \"a\", sets = { door = 2 }, " + second + " }"
						)))
				  .book();
		return book.steps.at(*stepOf(book, "Kevin", 1)).lacks_items;
	};
	const std::string needs = "needs = { key = 2 }";
	const std::string ring = needs + ", takes = { { id = 9 } }";
	CHECK(lacks(ring, needs) == Numbers{9});
	CHECK(lacks(ring, "needs = { key = 3 }").empty());
	CHECK(lacks(ring + ", level = 5", needs).empty());
	CHECK(lacks(ring + ", takes_money = 5", needs).empty());
	CHECK(lacks(ring + ", premium = true", needs).empty());
	CHECK(lacks(ring + ", has = { { id = 8 } }", needs).empty());
	CHECK(lacks(ring + ", wears = { { id = 8 } }", needs).empty());
	CHECK(lacks(needs, needs).empty());
}

TEST_CASE("outfit_or_counter_makes_a_step", "[graph]") {
	const auto steps_with = [](const std::string& does) {
		const QuestBook book
			= withFile(questFile(talkStep("Talk", "{ words = \"z\", sets = { b = 1 } }, { words = \"x\", says = \"Yes.\", " + does + " }")))
				  .book();
		return book.steps;
	};
	CHECK(steps_with("").size() == 1);
	CHECK(steps_with("gives_outfit = { looks = { 1 } }").size() == 2);
	const std::vector<Step> counting = steps_with("adds = { a = 3 }");
	REQUIRE(counting.size() == 2);
	CHECK(counting[1].sets == std::vector<NumberAssignment>{{40, std::nullopt}});
	CHECK(counting[1].adds == std::vector<QuestNumberValue>{{40, 3}});
	const QuestBook place = withFile(questFile(useStep("Dig", "sets = { b = 1 }, adds = { a = 3 }"))).book();
	REQUIRE(place.steps.size() == 1);
	CHECK(place.steps[0].sets == std::vector<NumberAssignment>{{41, 1}, {40, std::nullopt}});
	CHECK(place.steps[0].adds == std::vector<QuestNumberValue>{{40, 3}});
}
