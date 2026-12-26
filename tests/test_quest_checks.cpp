#include "item_definitions/core/item_definition_types.h"
#include "quest/quest_checks.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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
		NpcSet npcs = ReadNpcs(files, sample.server.reader(), {});
		QuestFileSet quest_files = ReadQuestFiles(files, sample.server.reader(), npcs, sample.server.lists(), {});
		JoinTalks(npcs, quest_files);
		QuestBook book = BuildQuestBook(
			std::move(npcs),
			ReadScripts(files, sample.server.reader(), {}),
			std::move(quest_files),
			sample.places,
			sample.corrections
		);
		book.script_logs = ReadScriptLogs(files, sample.server.reader(), {});
		book.lists = sample.server.lists();
		return book;
	}

	using Texts = std::vector<std::string>;
	using Group = FindingGroup::Kind;

	/// The lines of one group of the list that have `part` in them.
	Texts linesWith(const QuestBook& book, Group kind, const std::string& part) {
		Texts lines;
		for (const FindingGroup& group : GroupFindings(CheckBook(book), ReadingGaps(book), itemName)) {
			for (const FindingLine& line : group.lines) {
				if (group.kind == kind && line.text.contains(part)) {
					lines.push_back(line.text + " | " + line.where);
				}
			}
		}
		return lines;
	}

	const std::string MADE_BY_A_LIBRARY = "Guard.make(\"Barry\")\n";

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

TEST_CASE("broken_file_with_short_forms_means_cannot_tell", "[checks]") {
	for (const std::string code : {"setQuest(252, 1)", "quest(252, 1)"}) {
		INFO(code);
		Sample sample = kevin(rule(words("a") + asks(252, "=", 1), sets(40, 1)));
		sample.server.npcFile("Anna.lua", "local npc = NpcType(\"Anna\"\n" + code + "\n");
		CHECK(textsOf(CheckBook(brokenBook(sample))) == Texts{"cannot tell whether 252 = 1 can be true: code sets the number"});
	}
}

TEST_CASE("short_form_means_cannot_tell", "[checks]") {
	Sample sample = kevin(rule(words("a") + asks(252, "=", 1), sets(40, 1)));
	sample.server.npcFile(
		"Cael.lua",
		"local rule, setQuest = NpcTalk.rule, NpcTalk.setQuest\nlocal X = 252\nlocal npc = NpcType(\"Cael\")\n"
		"npc:dialogue(NpcDialogue({ rules = { rule({ \"a\" }, { setQuest(X, 1) }) } }))\n"
	);
	CHECK(textsOf(sample) == Texts{"cannot tell whether 252 = 1 can be true: code sets the number"});
}

TEST_CASE("left_out_quest_is_a_mistake", "[checks]") {
	Sample sample = kevin(rule(words("a") + asks(252, "=", 1), sets(50, 1)));
	sample.server.quest(
		"q.lua",
		"return { name = 'Q', numbers = { a = 40 }, steps = {\n{ name = 'S', npc = 'Kevn', answers = { { words = 'x' } } } } }"
	);
	const QuestBook book = brokenBook(sample);
	const std::vector<FindingGroup> groups = GroupFindings(CheckBook(book), ReadingGaps(book), itemName);
	REQUIRE(groups.size() == 1);
	CHECK(groups[0].kind == Group::Mistakes);
	REQUIRE(groups[0].lines.size() == 2);
	CHECK(groups[0].lines[0].text == "step \"S\": there is no NPC \"Kevn\" in this version. This quest is left out.");
	CHECK(groups[0].lines[0].where == "quests/q.lua:2");
	CHECK(groups[0].lines[1].text == "Kevin: 252 is asked for, but nothing sets it");
}

TEST_CASE("broken_npc_file_is_a_mistake", "[checks]") {
	Sample sample = kevin("");
	sample.server.npcFile("Anna.lua", "local npc = NpcType(\"Anna\"\n");
	const QuestBook book = brokenBook(sample);
	const std::vector<FindingGroup> groups = GroupFindings(CheckBook(book), ReadingGaps(book), itemName);
	REQUIRE(groups.size() == 1);
	CHECK(groups[0].kind == Group::Mistakes);
	REQUIRE(groups[0].lines.size() == 1);
	CHECK(groups[0].lines[0].source->name == "npc/scripts/Anna.lua");
}

TEST_CASE("npc_made_by_a_library_is_no_mistake", "[checks]") {
	Sample sample = kevin("");
	sample.server.npcFile("Barry.lua", MADE_BY_A_LIBRARY);
	const QuestBook book = brokenBook(sample);
	const std::vector<FindingGroup> groups = GroupFindings(CheckBook(book), ReadingGaps(book), itemName);
	REQUIRE(groups.size() == 1);
	CHECK(groups[0].kind == Group::CannotBeRead);
	CHECK(groups[0].lines.at(0).text == "no NpcType(\"name\") in this file");
}

TEST_CASE("unknown_npc_is_a_mistake", "[checks]") {
	Sample sample = kevin("");
	sample.server.npcFile("Barry.lua", MADE_BY_A_LIBRARY);
	sample.server.quest(
		"q.lua",
		"return { name = 'Q', numbers = { a = 40 }, steps = {\n{ name = 'S', npc = 'Kevn', answers = { { words = 'x' } } },\n"
		"{ name = 'T', npc = 'Kevn', answers = { { words = 'y' } } } } }"
	);
	const QuestBook book = brokenBook(sample);
	CHECK(
		linesWith(book, Group::Mistakes, "was not found")
		== Texts{"Q: the NPC \"Kevn\" was not found, but not every NPC file can be read | quests/q.lua:2"}
	);
	CHECK(linesWith(book, Group::CannotBeRead, "was not found").empty());
}

TEST_CASE("unread_npc_is_no_mistake", "[checks]") {
	Sample sample;
	sample.server.npcFile("Kevin.lua", "local npc = NpcType(\"Kevin\")\nnpc:dialogue(makeTalk())\n");
	sample.server.quest(
		"q.lua",
		questFile(talkStep("S", "{ words = \"a\", sets = { a = 1 } }") + talkStep("T", "{ words = \"b\", sets = { b = 1 } }"))
	);
	const QuestBook book = sample.book();
	const std::vector<FindingGroup> groups = GroupFindings(CheckBook(book), ReadingGaps(book), itemName);
	REQUIRE(groups.size() == 1);
	CHECK(groups[0].kind == Group::CannotBeRead);
	REQUIRE(groups[0].lines.size() == 2);
	CHECK(groups[0].lines[0].text == "Q: Kevin has more answers in a script that cannot be read, they are not shown");
	CHECK(groups[0].lines[0].where == "quests/q.lua:2");
	const std::vector<FindingGroup> of_quest = FindingsOf(groups, std::vector<uint32_t>{40});
	REQUIRE(of_quest.size() == 1);
	CHECK(of_quest[0].lines.size() == 1);
}

TEST_CASE("unread_npc_is_said_in_each_quest", "[checks]") {
	Sample sample;
	sample.server.npcFile("Kevin.lua", "local npc = NpcType(\"Kevin\")\nnpc:dialogue(makeTalk())\n");
	sample.server.quest("a.lua", questFile(talkStep("S", "{ words = \"a\", sets = { a = 1 } }")));
	sample.server.quest(
		"b.lua",
		"return { name = 'R', numbers = { d = 70 }, steps = { { name = 'S', npc = 'Kevin', answers = { { words = 'b', sets = { d = 1 } } } "
		"} } }"
	);
	const QuestBook book = sample.book();
	const std::vector<FindingGroup> groups = GroupFindings(CheckBook(book), ReadingGaps(book), itemName);
	const std::string text = ": Kevin has more answers in a script that cannot be read, they are not shown";
	for (const auto& [number, name] : {std::pair<uint32_t, std::string>{40, "Q"}, {70, "R"}}) {
		const std::vector<FindingGroup> of_quest = FindingsOf(groups, std::vector{number});
		REQUIRE(of_quest.size() == 1);
		REQUIRE(of_quest[0].lines.size() == 1);
		CHECK(of_quest[0].lines[0].text == name + text);
	}
}

TEST_CASE("label_counts_mistakes", "[checks]") {
	const auto label = [](size_t mistakes, bool all_checked) {
		std::vector<FindingGroup> groups;
		if (mistakes > 0) {
			groups.push_back({.kind = Group::Mistakes, .title = {}, .lines = std::vector<FindingLine>(mistakes)});
		}
		groups.push_back({.kind = Group::Hints, .title = {}, .lines = std::vector<FindingLine>(3)});
		return FindingsLabel(groups, all_checked);
	};
	CHECK(label(2, true) == "2 mistakes...");
	CHECK(label(2, false) == "2 mistakes so far...");
	CHECK(label(1, true) == "1 mistake...");
	CHECK(label(0, true) == "Findings...");
	CHECK(label(0, false) == "Findings so far...");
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

TEST_CASE("groups_stand_in_order", "[checks]") {
	Sample sample = kevin(rule(words("a") + asks(252, "=", 1) + has(70), sets(40, 1)));
	sample.server.npcFile(
		"Cael.lua",
		"local npc = NpcType(\"Cael\")\nnpc:onCustomAction(\"a\", function(npcRef, player) player:setStorageValue(50, x + 1) end)\n"
		"npc:dialogue(NpcDialogue({ rules = { { when = { { expr = { questValue = 50 }, op = \"=\", rhs = 2 } }, actions = {} } } }))\n"
	);
	const QuestBook book = sample.book();
	std::vector<Finding> findings = CheckBook(book);
	Finding no_way;
	no_way.kind = Kind::NoWayFound;
	no_way.quest = 40;
	no_way.places = {{.what = "Kevin", .source = std::nullopt, .at = Position(1, 2, 7)}};
	findings.push_back(no_way);
	const std::vector<ReadingGap> gaps{
		{.source = {.path = "b.lua", .name = "npc/b.lua", .line = 9}, .text = "second in the alphabet", .hides_quest = true},
		{.source = {.path = "a.lua", .name = "npc/a.lua", .line = 3}, .text = "first in the alphabet", .hides_quest = false},
	};
	const std::vector<FindingGroup> groups = GroupFindings(findings, gaps, itemName);
	std::vector<std::string> texts;
	for (const FindingGroup& group : groups) {
		texts.push_back(group.title);
		for (const FindingLine& line : group.lines) {
			texts.push_back(line.text + " | " + line.where);
		}
	}
	CHECK(
		texts
		== Texts{
			"Mistakes",
			"Kevin: 252 is asked for, but nothing sets it | npc/scripts/Kevin.lua:4",
			"Cannot tell",
			"Cael: cannot tell whether 50 = 2 can be true: code sets the number | npc/scripts/Cael.lua:3",
			"Kevin: no way found to 1 step | 1, 2, 7",
			"Cannot be read",
			"second in the alphabet | npc/b.lua:9",
			"first in the alphabet | npc/a.lua:3",
			"Hints",
			"maybe from monsters or shops: item 70 | npc/scripts/Kevin.lua:4",
		}
	);
	CHECK(groups[1].lines[1].quest == 40);
	CHECK(groups[2].lines[0].source->line == 9);
}

TEST_CASE("one_line_per_place", "[checks]") {
	Finding doors;
	doors.kind = Kind::NeverSet;
	doors.test = NumberTest{.number = 252, .compare = Compare::Equal, .value = 1};
	doors.places
		= {{.what = "Door", .source = std::nullopt, .at = Position(1, 2, 7)},
		   {.what = "Door", .source = std::nullopt, .at = Position(3, 4, 7)}};
	Finding hint = doors;
	hint.kind = Kind::NobodyGives;
	hint.items = {70};
	const std::vector<FindingGroup> groups = GroupFindings(std::vector{doors, hint}, {}, itemName);
	REQUIRE(groups.size() == 2);
	REQUIRE(groups[0].lines.size() == 2);
	CHECK(groups[0].lines[1].text == "Door: 252 is asked for, but nothing sets it");
	CHECK(groups[0].lines[1].at == Position(3, 4, 7));
	CHECK_FALSE(groups[0].lines[1].source);
	CHECK(groups[1].lines.size() == 1);
}

TEST_CASE("group_without_lines_is_left_out", "[checks]") {
	CHECK(GroupFindings({}, {}, itemName).empty());
	const ReadingGap gap{.source = {.path = "a.lua", .name = "a.lua", .line = 3}, .text = "a", .hides_quest = false};
	const std::vector<FindingGroup> groups = GroupFindings({}, std::vector{gap}, itemName);
	REQUIRE(groups.size() == 1);
	CHECK(groups[0].kind == FindingGroup::Kind::CannotBeRead);
}

TEST_CASE("lost_answers_mean_cannot_tell", "[checks]") {
	const std::string cannot_tell = "cannot tell whether 252 = 1 can be true: code sets the number";
	const auto asks_for_it = [] { return kevin(rule(words("a") + asks(252, "=", 1), sets(40, 1))); };

	Sample shared = asks_for_it();
	shared.server.catalogFile("guards", "local r = { " + rule(words("b"), sets(252, 1)) + " }\nNpcCatalogs[\"guards\"] = r\n");
	shared.server.npcFile(
		"Guard.lua",
		"local npc = NpcType(\"Guard\")\nlocal rules = {}\nNpcAppendRules(rules, NpcCatalogs[\"guards\"])\n"
		"npc:dialogue(NpcDialogue({ rules = rules }))\n"
	);
	const std::vector<Finding> by_shared = CheckBook(brokenBook(shared));
	CHECK(textsOf(by_shared) == Texts{cannot_tell});

	Sample stored = asks_for_it();
	stored.server.npcFile(
		"Guard.lua",
		"local npc = NpcType(\"Guard\")\nlocal d = NpcDialogue({ rules = { " + rule(words("b"), sets(252, 1)) + " } })\nnpc:dialogue(d)\n"
	);
	const QuestBook book = stored.book();
	CHECK(textsOf(CheckBook(book)) == Texts{cannot_tell});
}

TEST_CASE("reward_of_a_place_is_given", "[checks]") {
	const std::string bring = talkStep("Bring", "{ words = \"b\", takes = { { id = 70 }, { id = 71 } }, sets = { a = 1 } }");
	CHECK(textsOf(withFile(questFile(bring))) == Texts{"maybe from monsters or shops: item 70, item 71"});
	const std::string dig
		= useStep("Dig", "needs = { a = 0 }, sets = { a = 2 }, gives = { { id = 70 } }, drops = { { id = 71, at = { 2, 2, 7 } } }");
	CHECK(textsOf(withFile(questFile(bring + dig))).empty());
}

TEST_CASE("needs_of_a_place_are_checked", "[checks]") {
	const std::vector<Finding> findings
		= CheckBook(withFile(questFile(
								 useStep("Dig", "needs = { x = 3 }, sets = { a = 1 }")
								 + "{ name = \"Script\", script = \"q.lua\", needs = { y = 2 }, sets = { a = 2 } },"
							 ))
						.book());
	REQUIRE(
		textsOf(findings)
		== Texts{"60 is asked for, but nothing sets it", "61 is asked for, but nothing sets it", "there is no script q.lua"}
	);
	CHECK(findings[0].kind == Kind::NeverSet);
	CHECK(findings[0].quest == 40);
	CHECK(placesOf(findings[0]) == Texts{"Dig"});
	REQUIRE(findings[0].places[0].source);
	CHECK(findings[0].places[0].source->name == "quests/q.lua");
	CHECK(findings[0].places[0].source->line == 2);
	CHECK(findings[0].places[0].at == Position(1, 1, 7));
	CHECK(placesOf(findings[1]) == Texts{"Script"});
	CHECK_FALSE(findings[1].places[0].at);
}

TEST_CASE("place_is_named_right", "[checks]") {
	const Walked walked(
		withFile(questFile(useStep("Dig", "sets = { a = 1 }") + talkStep("Ask", "{ words = \"a\", sets = { a = 2 } }"))),
		40
	);
	QuestWalks walks;
	walks.not_reached = {walked.step("Dig"), walked.step("Ask")};
	const auto finding = CheckWalks(walked.book, walked.quest(40), walks);
	REQUIRE(finding);
	CHECK(placesOf(*finding) == Texts{"Dig", "Kevin"});
}

TEST_CASE("notes_of_a_file_are_mistakes", "[checks]") {
	const std::vector<Finding> findings
		= CheckBook(withFile(questFile(useStep("Dig", "needs = { a = 0 }, gives = { { id = 5 } }"))).book());
	REQUIRE(findings.size() == 1);
	CHECK(findings[0].kind == Kind::QuestFile);
	CHECK(findings[0].quest == 40);
	const std::vector<FindingGroup> groups = GroupFindings(findings, {}, itemName);
	REQUIRE(groups.size() == 1);
	CHECK(groups[0].kind == FindingGroup::Kind::Mistakes);
	REQUIRE(groups[0].lines.size() == 1);
	CHECK(groups[0].lines[0].text == "Dig: players can repeat this step and get its things every time");
	CHECK(groups[0].lines[0].where == "quests/q.lua:2");
}

TEST_CASE("note_about_no_step_names_the_quest", "[checks]") {
	const std::vector<Finding> findings = CheckBook(
		withFile(questFile(
					 useStep("Dig", "sets = { a = 1 }"),
					 "log = { starts = { a = 1 }, missions = { { name = \"M\", number = \"a\", texts = { [1] = \"\xE4\xBD\xA0\" } } } }"
				 ))
			.book()
	);
	REQUIRE(findings.size() == 1);
	CHECK(placesOf(findings[0]) == Texts{"Q"});
}

TEST_CASE("log_that_is_there_twice", "[checks]") {
	const std::string script = "Game.createQuest(\"Q\", { missions = {} }):register()";
	const std::string step = useStep("Dig", "sets = { a = 1 }");
	Sample with_log = withFile(
		questFile(step, "log = { starts = { a = 1 }, missions = { { name = \"M\", number = \"a\", texts = { [1] = \"x\" } } } }")
	);
	with_log.server.scriptLog("a.lua", script).scriptLog("b.lua", "Game.createQuest(\"R\", { missions = {} }):register()");
	const std::vector<Finding> findings = CheckBook(with_log.book());
	REQUIRE(textsOf(findings) == Texts{"the quest log has this quest twice, also in scripts/quests/a.lua"});
	CHECK(findings[0].kind == Kind::QuestFile);
	CHECK(findings[0].quest == 40);
	REQUIRE(placesOf(findings[0]) == Texts{"Q"});
	CHECK(findings[0].places[0].source->name == "quests/q.lua");
	CHECK(findings[0].places[0].source->line == 3);

	Sample without_log = withFile(questFile(step));
	without_log.server.scriptLog("a.lua", script);
	CHECK(CheckBook(without_log.book()).empty());
}

TEST_CASE("file_that_is_not_in_the_list_is_a_mistake", "[checks]") {
	const std::vector<Finding> without_number
		= CheckBook(withFile("return { name = \"Q\", steps = {\n" + useStep("Dig", "says = \"Nothing.\"") + "} }").book());
	REQUIRE(textsOf(without_number) == Texts{"it has no number, so it is not in the list of quests"});
	CHECK(without_number[0].kind == Kind::QuestFile);
	CHECK_FALSE(without_number[0].quest);
	REQUIRE(placesOf(without_number[0]) == Texts{"Q"});
	CHECK(without_number[0].places[0].source->name == "quests/q.lua");

	// Kevin may be in the file that cannot be read.
	Sample nobody;
	nobody.server.npcFile("broken.lua", "local npc = {");
	nobody.server.quest("q.lua", questFile(talkStep("Talk", "{ words = \"a\", sets = { a = 1 } }")));
	CHECK(
		std::ranges::contains(textsOf(CheckBook(brokenBook(nobody))), "none of its steps can be shown, so it is not in the list of quests")
	);
}

TEST_CASE("unread_item_list_is_one_finding", "[checks]") {
	const auto findings_with = [](const std::string& asks, const ServerItems& items) {
		Sample sample = kevin("");
		sample.server.quest(
			"q.lua",
			"return { name = 'Q', numbers = { a = 60 }, steps = { { name = 'S', npc = 'Kevin', answers = { "
			"{ words = 'q', "
				+ asks + "sets = { a = 1 } }, { words = 'r', " + asks + "sets = { a = 1 } } } } } }"
		);
		QuestBook book = sample.book();
		book.lists.items = items;
		std::vector<Finding> findings = CheckBook(book);
		std::erase_if(findings, [](const Finding& finding) { return finding.kind != Kind::NotRead; });
		return findings;
	};
	const std::string wears = "wears = { { id = 200 } }, ";
	const ServerItems unread{.items = {}, .error = "items.ron: line 3: no"};
	const ServerItems known{.items = {{200, {.name = "boots", .slots = SLOTP_FEET}}}, .error = {}};
	const std::vector<Finding> findings = findings_with(wears, unread);
	REQUIRE(textsOf(findings) == Texts{"worn items were not checked: items.ron: line 3: no"});
	CHECK(placesOf(findings[0]) == Texts{"Item list"});
	CHECK(GroupFindings(findings, {}, itemName).at(0).kind == Group::CannotBeRead);
	CHECK(findings_with("", unread).empty());
	CHECK(findings_with(wears, known).empty());
}

TEST_CASE("unread_outfit_list_is_one_finding", "[checks]") {
	const auto findings_with = [](const std::string& does, const ServerOutfits& outfits) {
		Sample sample = kevin("");
		sample.server.quest(
			"q.lua",
			"return { name = 'Q', numbers = { a = 60 }, steps = { { name = 'S', npc = 'Kevin', answers = { { words = 'q', " + does
				+ "sets = { a = 1 } } } }, { name = 'T', use = { on = 9, at = { 1, 1, 7 } }, " + does + "sets = { a = 1 } } } }"
		);
		QuestBook book = sample.book();
		book.lists.outfits = outfits;
		std::vector<Finding> findings = CheckBook(book);
		std::erase_if(findings, [](const Finding& finding) { return finding.kind != Kind::NotRead; });
		return findings;
	};
	const std::string gives = "gives_outfit = { looks = { 1 } }, ";
	const ServerOutfits unread{.outfits = {}, .error = "outfits.xml: no"};
	const std::vector<Finding> findings = findings_with(gives, unread);
	REQUIRE(textsOf(findings) == Texts{"outfits were not checked: outfits.xml: no"});
	CHECK(placesOf(findings[0]) == Texts{"Outfit list"});
	CHECK(GroupFindings(findings, {}, itemName).at(0).kind == Group::CannotBeRead);
	CHECK(findings_with("", unread).empty());
	CHECK(findings_with(gives, {.outfits = {{1, {.name = "A"}}}, .error = {}}).empty());
}

TEST_CASE("findings_of_one_quest", "[checks]") {
	using Group = FindingGroup::Kind;
	const auto line = [](const std::string& text, std::optional<uint32_t> quest) {
		return FindingLine{.text = text, .where = {}, .source = {}, .at = {}, .quest = quest};
	};
	const std::vector<FindingGroup> groups{
		{.kind = Group::Mistakes, .title = "Mistakes", .lines = {line("first", 40), line("other", 50), line("second", 41)}},
		{.kind = Group::CannotBeRead, .title = "Cannot be read", .lines = {line("file", std::nullopt)}},
		{.kind = Group::Hints, .title = "Hints", .lines = {line("hint", 41)}},
	};
	const std::vector<FindingGroup> found = FindingsOf(groups, std::vector<uint32_t>{40, 41});
	REQUIRE(found.size() == 2);
	CHECK(found[0].kind == Group::Mistakes);
	CHECK(found[0].title == "Mistakes");
	REQUIRE(found[0].lines.size() == 2);
	CHECK(found[0].lines[0].text == "first");
	CHECK(found[0].lines[1].text == "second");
	CHECK(found[1].kind == Group::Hints);
	CHECK(FindingsOf(groups, {}).empty());
}
