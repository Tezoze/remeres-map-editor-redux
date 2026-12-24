#include "quest/quest_checks.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;
using Kind = Finding::Kind;

namespace {

	std::string itemName(uint32_t item) {
		return "item " + std::to_string(item);
	}

	std::vector<std::string> textsOf(const std::vector<Finding>& findings) {
		std::vector<std::string> texts;
		for (const Finding& finding : findings) {
			texts.push_back(FindingText(finding, itemName));
		}
		return texts;
	}

	std::vector<std::string> textsOf(const Sample& sample) {
		return textsOf(CheckBook(sample.book()));
	}

	std::vector<std::string> placesOf(const Finding& finding) {
		std::vector<std::string> places;
		for (const Finding::Place& place : finding.places) {
			places.push_back(place.what);
		}
		return places;
	}

	std::optional<Finding> checkWalks(const Walked& walked, uint32_t number) {
		return CheckWalks(walked.book, walked.quest(number), walked.walks);
	}

	/// The same as Sample::book, but files may have mistakes.
	QuestBook brokenBook(const Sample& sample) {
		const ServerFiles& files = sample.server.files();
		return BuildQuestBook(
			ReadNpcs(files, sample.server.reader(), {}),
			ReadScripts(files, sample.server.reader(), {}),
			sample.places,
			sample.corrections
		);
	}

	using Texts = std::vector<std::string>;

} // namespace

TEST_CASE("asked_for_a_value_nobody_sets", "[checks]") {
	const std::vector<Finding> findings
		= CheckBook(kevin(rule(words("a") + asks(232, "=", 0), sets(232, 1)) + rule(words("b") + asks(232, "=", 6), sets(232, 0))).book());
	REQUIRE(textsOf(findings) == Texts{"232 = 6 is never true: 232 only gets 0 and 1"});
	CHECK(findings[0].kind == Kind::NeverTrue);
	CHECK(findings[0].known == std::set<int64_t>{0, 1});
	CHECK(findings[0].quest == 232);
	REQUIRE(placesOf(findings[0]) == Texts{"Kevin"});
	REQUIRE(findings[0].places[0].source);
	CHECK(findings[0].places[0].source->name == "npc/scripts/Kevin.lua");
}

TEST_CASE("asked_but_never_set", "[checks]") {
	// Two values and one finding, because the cause is the same. It belongs to the quest of the step.
	const std::vector<Finding> findings = CheckBook(
		kevin(rule(words("a") + asks(252, "=", 1), sets(40, 1)) + rule(words("b") + asks(252, "=", 2), "{ say = \"No.\" }")).book()
	);
	REQUIRE(textsOf(findings) == Texts{"252 is asked for, but nothing sets it"});
	CHECK(findings[0].kind == Kind::NeverSet);
	CHECK(findings[0].places.size() == 2);
	CHECK(findings[0].quest == 40);
}

TEST_CASE("rule_that_is_no_step_is_checked", "[checks]") {
	CHECK(
		textsOf(kevin(rule(words("a"), sets(232, 1)) + rule(words("b") + asks(232, "=", 6), "{ say = \"No.\" }")))
		== Texts{"232 = 6 is never true: 232 only gets 0 and 1"}
	);
}

TEST_CASE("script_asks_for_a_value_nobody_sets", "[checks]") {
	Sample sample;
	sample.server.script("lever.lua", onUse("id(9)", whenNumber(40, 7, "player:setStorageValue(40, 1)")));
	CHECK(textsOf(sample) == Texts{"40 = 7 is never true: 40 only gets -1 and 1"});
}

TEST_CASE("door_that_never_opens", "[checks]") {
	Sample sample = kevin(rule(words("a"), sets(232, 1)));
	sample.places.doors = {{.number = 252, .value = 1, .at = {10, 10, 7}}, {.number = 252, .value = 1, .at = {11, 10, 7}}};
	const std::vector<Finding> findings = CheckBook(sample.book());
	REQUIRE(textsOf(findings) == Texts{"252 is asked for, but nothing sets it"});
	CHECK(placesOf(findings[0]) == Texts{"Door", "Door"});
	CHECK(findings[0].places[1].at == Position(11, 10, 7));
	CHECK_FALSE(findings[0].quest);
}

TEST_CASE("door_with_zero_is_fine", "[checks]") {
	Sample sample;
	sample.places.doors = {{.number = 252, .value = 0, .at = {10, 10, 7}}};
	CHECK(textsOf(sample).empty());
}

TEST_CASE("shared_answer_is_one_place", "[checks]") {
	Sample sample;
	sample.server.catalogFile("guards", "return {\n" + rule(words("b") + asks(252, "=", 1), sets(40, 1)) + "}\n");
	for (const std::string name : {"Angus", "Mortimer"}) {
		sample.server.npcFile(
			name + ".lua",
			"local npc = NpcType(\"" + name
				+ "\")\nlocal rules = {}\nNpcAppendRules(rules, NpcCatalogs[\"guards\"])\n"
				  "npc:dialogue(NpcDialogue({ rules = rules }))\n"
		);
	}
	const std::vector<Finding> findings = CheckBook(sample.book());
	REQUIRE(findings.size() == 1);
	CHECK(placesOf(findings[0]) == Texts{"Angus"});
}

TEST_CASE("chests_missing_on_the_map_are_one_finding", "[checks]") {
	Sample sample;
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1) + chest(1015, 15, 1) + chest(1016, 16, 1)));
	sample.places.marked = {{.action_id = 1015, .item = 5, .at = {10, 10, 7}}};
	const std::vector<Finding> findings = CheckBook(sample.book());
	REQUIRE(textsOf(findings) == Texts{"entries without a chest on the map"});
	CHECK(placesOf(findings[0]) == Texts{"Chest 1014", "Chest 1016"});
	CHECK(findings[0].places[1].source->line == 4);
}

TEST_CASE("chest_on_the_map_without_an_entry", "[checks]") {
	Sample sample;
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)))
		.script("lever.lua", onUse("aid(1500)", "item:transform(3)"))
		.script("stone.lua", onUse("id(9)", "if item:getActionId() == 1501 or 1502 == item:getActionId() then\n item:remove()\nend"));
	for (const uint32_t id : {999U, 1000U, 1014U, 1500U, 1501U, 1502U, 2000U, 2001U}) {
		sample.places.marked.push_back({.action_id = id, .item = 5, .at = {static_cast<int>(id), 10, 7}});
	}
	const std::vector<Finding> findings = CheckBook(sample.book());
	REQUIRE(textsOf(findings) == Texts{"chests on the map without an entry"});
	CHECK(findings[0].kind == Kind::ChestWithoutEntry);
	CHECK(placesOf(findings[0]) == Texts{"Chest 1000", "Chest 2000"});
	CHECK(findings[0].places[0].at == Position(1000, 10, 7));
}

TEST_CASE("broken_script_means_cannot_tell", "[checks]") {
	Sample sample = kevin(rule(words("a") + asks(252, "=", 1) + asks(253, "=", 1), sets(40, 1)));
	sample.server.script("broken.lua", "local chests = {\n[1014] = { storageValue = 252, text = \"no end }\n");
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	const std::vector<Finding> findings = CheckBook(brokenBook(sample));
	CHECK(
		textsOf(findings)
		== Texts{
			"253 is asked for, but nothing sets it",
			"cannot tell whether these chests have an entry: a script has a mistake",
			"cannot tell whether 252 = 1 can be true: code sets the number",
		}
	);
	CHECK(findings[1].kind == Kind::CannotTell);
}

TEST_CASE("broken_npc_file_means_cannot_tell", "[checks]") {
	Sample sample = kevin(rule(words("a") + asks(252, "=", 1) + asks(253, "=", 1), sets(40, 1)));
	sample.server.npcFile("Anna.lua", "local npc = NpcType(\"Anna\"\nplayer:setStorageValue(252, 1)\n");
	CHECK(
		textsOf(CheckBook(brokenBook(sample)))
		== Texts{"253 is asked for, but nothing sets it", "cannot tell whether 252 = 1 can be true: code sets the number"}
	);
}

TEST_CASE("code_that_may_set_it_means_cannot_tell", "[checks]") {
	Sample sample = kevin(rule(words("a") + asks(12141, "=", 11), sets(40, 1)));
	sample.server.npcFile(
		"Cael.lua",
		"local npc = NpcType(\"Cael\")\nnpc:onCustomAction(\"a\", function(npcRef, player) player:setStorageValue(12141, x + 1) end)\n"
		"npc:dialogue(NpcDialogue({ rules = {} }))\n"
	);
	const std::vector<Finding> findings = CheckBook(sample.book());
	REQUIRE(textsOf(findings) == Texts{"cannot tell whether 12141 = 11 can be true: code sets the number"});
	CHECK(findings[0].kind == Kind::CannotTell);
}

TEST_CASE("no_way_found_is_no_mistake", "[checks]") {
	Sample computed = kevin(rule(words("a") + asks(40, "=", 1), sets(40, 2)));
	computed.server.script("tune.lua", onUse("id(9)", "player:setStorageValue(40, x and 1 or 0)"));
	const auto by_script = checkWalks(Walked(computed, 40), 40);
	REQUIRE(by_script);
	CHECK(by_script->kind == Kind::NoWayFound);
	CHECK(placesOf(*by_script) == Texts{"Kevin"});
	CHECK(FindingText(*by_script, itemName) == "no way found to 1 step");

	Sample order = kevin(
		rule(words("quest") + asks(212, "=", 0), sets(212, 1) + setsTopic(1))
		+ rule(words("red") + topic(1) + asks(213, "=", 1), sets(212, 2))
	);
	order.server.script("quests.lua", chestTable(chest(1014, 213, 5)));
	order.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	const auto by_order = checkWalks(Walked(order, 212), 212);
	REQUIRE(by_order);
	CHECK(by_order->kind == Kind::NoWayFound);
	CHECK(by_order->quest == 212);
}

TEST_CASE("stopped_search_is_said", "[checks]") {
	Walked walked(sentAwayTooEarly(), 232);
	walked.walks.complete = false;
	CHECK(FindingText(checkWalks(walked, 232).value(), itemName) == "no way found to 1 step, the search stopped");
}

TEST_CASE("consequences_are_not_listed", "[checks]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(40, "=", 2), sets(40, 3))
			+ rule(words("c") + asks(40, "=", 3), sets(40, 4))
		),
		40
	);
	CHECK(walked.walks.not_reached.size() == 2);
	CHECK_FALSE(checkWalks(walked, 40));
	CHECK(textsOf(CheckBook(walked.book)) == Texts{"40 = 2 is never true: 40 only gets 0, 1, 3 and 4"});
}

TEST_CASE("item_nobody_gives_is_one_hint_per_quest", "[checks]") {
	Sample sample = kevin(
		rule(words("a") + has(70) + has(71), sets(40, 1)) + rule(words("b") + has(72) + has(70), sets(40, 2))
		+ rule(words("c") + has(73), sets(40, 3)) + rule(words("d"), gives("73"))
	);
	const std::vector<Finding> findings = CheckBook(sample.book());
	REQUIRE(textsOf(findings) == Texts{"maybe from monsters or shops: item 70, item 71, item 72"});
	CHECK(findings[0].kind == Kind::NobodyGives);
	CHECK(findings[0].quest == 40);
	CHECK(findings[0].places.size() == 2);
}

TEST_CASE("findings_have_texts", "[checks]") {
	Finding stopped;
	stopped.kind = Kind::NoWayFound;
	stopped.stopped = true;
	stopped.places.resize(5);
	CHECK(FindingText(stopped, itemName) == "no way found to 5 steps, the search stopped");
	stopped.stopped = false;
	stopped.places.resize(2);
	CHECK(FindingText(stopped, itemName) == "no way found to 2 steps");

	Finding never;
	never.test = NumberTest{.number = 40, .compare = Compare::GreaterEqual, .value = 12};
	never.known = {0, 2, 3, 4, 5, 7, 8};
	CHECK(FindingText(never, itemName) == "40 >= 12 is never true: 40 only gets 0, 2 to 5, 7 and 8");
}
