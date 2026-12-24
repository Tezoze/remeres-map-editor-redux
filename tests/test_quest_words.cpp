#include "quest/quest_words.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	const std::string ARROW = "\xE2\x86\x92";
	const std::string TIMES = "\xC3\x97";

	std::string itemName(uint32_t item) {
		return item == 3304 ? "crowbar" : item == 3501 ? "mailbox" : std::format("item {}", item);
	}

	Quest questOf(const std::vector<uint32_t>& numbers, const std::string& name = {}) {
		Quest quest;
		quest.numbers = numbers;
		quest.name = name;
		return quest;
	}

	StepText describe(const Walked& walked, uint32_t number, uint32_t step) {
		return DescribeStep(walked.book, walked.quest(number), walked.walks, step, itemName);
	}

	bool says(const StepText& text, const std::string& line) {
		UNSCOPED_INFO("looking for: " << line);
		for (const std::string& one : text.lines) {
			UNSCOPED_INFO("  " << one);
		}
		return std::ranges::contains(text.lines, line);
	}

	/// The step of the only script.
	uint32_t scriptStep(const QuestBook& book) {
		const auto step = std::ranges::find_if(book.steps, [](const Step& one) { return std::holds_alternative<BranchRef>(one.from); });
		REQUIRE(step != book.steps.end());
		return static_cast<uint32_t>(step - book.steps.begin());
	}

	std::string titleOfScript(const std::string& script) {
		Sample sample;
		sample.server.script("tool.lua", script);
		const QuestBook book = sample.book();
		return StepTitle(book, scriptStep(book), itemName);
	}

} // namespace

TEST_CASE("quests_and_rows_have_titles", "[words]") {
	CHECK(QuestTitle(questOf({47})) == "Number 47");
	CHECK(QuestTitle(questOf({227, 228, 229})) == "Numbers 227 to 229");
	CHECK(QuestTitle(questOf({218, 278, 280, 281, 283, 284, 285})) == "Numbers 218, 278, 280, 281, 283 to 285");
	CHECK(QuestTitle(questOf({227}, "Postman")) == "Postman");
	CHECK(RowTitle({.numbers = {248, 249}, .steps = {}, .name = {}}) == "Numbers 248, 249");
	CHECK(RowTitle({.numbers = {248}, .steps = {}, .name = "Ranks"}) == "Ranks");
}

TEST_CASE("steps_have_titles", "[words]") {
	CHECK(titleOfScript(onUse("id(3304)", whenNumber(40, 0, "player:setStorageValue(40, 1)"))) == "Use crowbar");
	CHECK(titleOfScript(onUse("id(3304)", "if target:getId() == 3501 then player:setStorageValue(40, 1) end")) == "Use crowbar on mailbox");
	CHECK(titleOfScript(onUse("aid(1000)", "player:setStorageValue(40, 1)")) == "Use something");
	CHECK(titleOfScript(onStepIn("aid(1000)", "creature:setStorageValue(40, 1)")) == "Step on a tile");

	const Walked kevins(kevin(rule(words("a"), sets(40, 1))), 40);
	CHECK(StepTitle(kevins.book, kevins.step(1), itemName) == "Kevin");
	QuestBook book = kevins.book;
	book.steps[kevins.step(1)].who = {"Angus", "Mortimer"};
	CHECK(StepTitle(book, kevins.step(1), itemName) == "Angus or Mortimer");
	book.steps[kevins.step(1)].who = {"Angus", "Mortimer", "Kevin"};
	CHECK(StepTitle(book, kevins.step(1), itemName) == "Angus or 2 others");
}

TEST_CASE("effects_of_repeats_are_added_up", "[words]") {
	WalkedMove first;
	first.numbers = {{.number = 234, .before = 0, .after = 1}};
	first.items = {{.item = 7, .count = -1}, {.item = 8, .count = 2}};
	WalkedMove second;
	second.numbers = {{.number = 234, .before = 1, .after = 2}, {.number = 235, .before = 0, .after = 5}};
	second.items = {{.item = 7, .count = -1}};
	const std::vector<const WalkedMove*> moves{&first, &second};
	CHECK(EffectText(moves, itemName) == std::format("234: 0 {0} 2, 235: 0 {0} 5, takes item 7 {1}2, gives item 8 {1}2", ARROW, TIMES));
	CHECK(EffectText({}, itemName).empty());
}

TEST_CASE("item_turned_into_itself_is_taken_and_given", "[words]") {
	WalkedMove move;
	move.items = {{.item = 7, .count = -1}, {.item = 7, .count = 1}};
	const std::vector<const WalkedMove*> moves{&move};
	CHECK(EffectText(moves, itemName) == "takes item 7, gives item 7");
}

TEST_CASE("given_says_where_it_comes_from", "[words]") {
	Sample sample = kevin(rule(words("a"), sets(40, 1)));
	sample.server.npc("The Queen", HELLO + rule(words("b"), sets(327, 1)) + rule(words("c"), sets(327, 1)));
	const QuestBook book = sample.book();
	CHECK(GivenText(book, {}, itemName).empty());
	CHECK(GivenText(book, {.numbers = {{327, 1}}, .facts = {}}, itemName) == "needs first: 327 = 1, from The Queen");
	CHECK(GivenText(book, {.numbers = {{327, 0}, {9, 3}}, .facts = {}}, itemName) == "needs first: 9 = 3; 327 = 0");
	PlayerFacts druid;
	druid.vocation = Vocation::Druid;
	druid.male = false;
	CHECK(GivenText(book, {.numbers = {}, .facts = druid}, itemName) == "needs first: a druid; female");
	PlayerFacts knight;
	knight.promoted = false;
	CHECK(GivenText(book, {.numbers = {{327, 1}}, .facts = knight}, itemName) == "needs first: 327 = 1, from The Queen; not promoted");
}

TEST_CASE("details_of_an_answer", "[words]") {
	Sample sample = kevin(
		rule(words("mission") + asks(40, "=", 4), setsTopic(1)) + rule(words("yes") + topic(1) + has(77), sets(40, 5) + takes("77"))
		+ rule(words("a") + asks(40, "=", 0), sets(40, 4) + gives("77"))
	);
	sample.places.npcs = {{.name = "Kevin", .at = {1, 1, 7}}};
	const Walked walked(sample, 40);
	const StepText text = describe(walked, 40, walked.step(2));
	CHECK(text.title == "Kevin");
	CHECK(says(text, "say: hi, mission, yes"));
	CHECK(says(text, "sets 40 to 5"));
	CHECK(says(text, "takes item 77"));
	CHECK(says(text, "needs item 77"));
	CHECK(says(text, "earlier in the talk: 40 = 4"));
	CHECK_FALSE(says(text, "not on this map"));
	CHECK(text.source.name == "npc/scripts/Kevin.lua");
	CHECK(text.source.path == "Kevin.lua");
	CHECK(text.source.line > 1);
	CHECK(text.shared_with.empty());
}

TEST_CASE("needs_of_other_quests_say_where_they_come_from", "[words]") {
	Sample sample = kevin(rule(words("a") + asks(14, "=", 1), sets(40, 1)));
	sample.server.npc("The Queen", HELLO + rule(words("b"), sets(327, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1) + chest(1015, 15, 2)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}, {.action_id = 1015, .item = 5, .at = {12, 10, 7}}};
	sample.places.doors = {{.number = 327, .value = 1, .at = {11, 10, 7}}};
	const Walked walked(sample, 40);
	const StepText chest_text = describe(walked, 40, walked.firstChest());
	CHECK(chest_text.title == "Chest");
	CHECK(says(chest_text, "behind the door: 327 = 1, from The Queen"));
	// It is said once.
	CHECK_FALSE(says(chest_text, "needs first: 327 = 1, from The Queen"));
	// Kevin does not ask for it himself, but nobody gets there without.
	CHECK(says(describe(walked, 40, walked.step(1)), "needs first: 327 = 1, from The Queen"));

	// A chest of no quest.
	REQUIRE(walked.book.single_chests.size() == 1);
	const StepText single = DescribeStep(walked.book, {}, {}, walked.book.single_chests.front(), itemName);
	CHECK(says(single, "behind the door: 327 = 1, from The Queen"));
	CHECK(says(single, "gives item 2"));
	CHECK_FALSE(says(single, "not reached"));
}

TEST_CASE("missing_place_is_said", "[words]") {
	const Walked nobody(kevin(rule(words("a"), sets(40, 1))), 40);
	CHECK(says(describe(nobody, 40, nobody.step(1)), "not on this map"));

	Sample sample;
	sample.server.script("tool.lua", onUse("id(3304)", "player:setStorageValue(40, 1)"));
	// It can be used anywhere, so nothing is missing on the map.
	const Walked anywhere(sample, 40);
	const StepText text = describe(anywhere, 40, scriptStep(anywhere.book));
	CHECK_FALSE(says(text, "not on this map"));
	CHECK(says(text, "the script names no place"));

	Sample marked;
	marked.server.script("lever.lua", onUse("aid(1000)", "player:setStorageValue(40, 1)"));
	const Walked lever(marked, 40);
	CHECK(says(describe(lever, 40, scriptStep(lever.book)), "not on this map"));
}

TEST_CASE("doors_that_may_be_in_the_way_are_named", "[words]") {
	Sample sample = kevin(rule(words("a") + asks(14, "=", 1), sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 1)));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	sample.places.doors = {{.number = 40, .value = 1, .at = {50, 10, 7}}};
	const Walked walked(sample, 40);
	CHECK(says(describe(walked, 40, walked.firstChest()), "may be behind this door: 40 = 1"));
}

TEST_CASE("shared_answer_names_the_others", "[words]") {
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
	CHECK(describe(walked, 40, walked.step(1, "Angus")).shared_with == std::vector<std::string>{"Angus", "Mortimer"});
}

TEST_CASE("uncertain_says_see_script", "[words]") {
	Sample sample = kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)));
	sample.server.script("tune.lua", onUse("id(9)", "player:setStorageValue(40, x and 1 or 0)"));
	const Walked walked(sample, 40);
	const uint32_t script = scriptStep(walked.book);
	CHECK(IsComputed(walked.book.steps[script]));
	CHECK(says(describe(walked, 40, script), "changes 40, see script"));
	CHECK_FALSE(IsComputed(walked.book.steps[walked.step(1)]));

	Sample unread;
	unread.server.script(
		"tool.lua",
		onUse("id(9)", "if player:getStorageValue(40) == 0 and os.time() > x then player:setStorageValue(40, 1) end")
	);
	const Walked half(unread, 40);
	CHECK(says(describe(half, 40, scriptStep(half.book)), "a part of it cannot be read, see script"));
}

TEST_CASE("counter_of_an_npc_is_no_mystery", "[words]") {
	const Walked walked(
		kevin(rule(
			words("bones") + asks(234, "<", 20),
			"{ setQuestValue = { id = 234, value = { binary = { op = \"+\", lhs = { questValue = 234 }, rhs = 1 } } } }"
		)),
		234
	);
	const StepText text = describe(walked, 234, walked.step(1));
	CHECK(says(text, "changes 234"));
	CHECK(says(text, "needs 234 < 20"));
}

TEST_CASE("unreached_step_says_so", "[words]") {
	Walked walked(
		kevin(rule(words("a") + asks(232, "=", 0), sets(232, 1)) + rule(words("uniform") + asks(232, "=", 6), sets(232, 7))),
		232
	);
	CHECK(says(describe(walked, 232, walked.step(2)), "not reached"));
	CHECK_FALSE(says(describe(walked, 232, walked.step(1)), "not reached"));
	CHECK(says(describe(walked, 232, walked.step(2)), "nobody can get here: 232 never becomes 6"));
	walked.walks.complete = false;
	CHECK(says(describe(walked, 232, walked.step(2)), "not reached"));
	CHECK(says(describe(walked, 232, walked.step(2)), "nobody can get here: 232 never becomes 6"));

	Walked sent_away(sentAwayTooEarly(), 232);
	sent_away.walks.complete = false;
	CHECK(says(describe(sent_away, 232, sent_away.step(2)), "search stopped"));
	CHECK(says(describe(sent_away, 232, sent_away.step(3)), "nobody can get here: 232 never becomes > 6"));
	CHECK(says(describe(sent_away, 232, sent_away.step(4)), "nobody can get here: a step before it is out of reach"));
}

TEST_CASE("file_of_a_version_is_named_in_full", "[words]") {
	Walked walked(kevin(rule(words("a"), sets(40, 1))), 40);
	walked.book.npcs.files.front().layer = 860;
	CHECK(SourceOf(walked.book, walked.step(1)).name == "versions/860/npc/scripts/Kevin.lua");
}

namespace {

	std::vector<std::string> gapsOf(const QuestBook& book) {
		std::vector<std::string> gaps;
		for (const ReadingGap& gap : ReadingGaps(book)) {
			gaps.push_back(std::format("{}, line {}: {}", gap.source.name, gap.source.line, gap.text));
		}
		return gaps;
	}

} // namespace

TEST_CASE("gaps_name_file_and_line", "[words]") {
	QuestBook book;
	CHECK(ReadingGaps(book).empty());
	book.npcs.files
		= {{.path = {}, .relative = "npc/scripts/a.lua", .layer = 0}, {.path = {}, .relative = "npc/scripts/b.lua", .layer = 860}};
	book.npcs.problems = {{.file = 1, .error = {.message = "a table is not closed", .line = 7}}};
	NpcScript npc;
	npc.unreadable = {{.where = {.file = 0, .place = {.begin = 0, .end = 1, .line = 3}}, .kind = Unread::Kind::Price}};
	book.npcs.npcs = {npc};
	book.scripts.files = {{.path = {}, .relative = "scripts/c.lua", .layer = 0}};
	book.scripts.problems = {{.file = 0, .error = {.message = "a block is not closed", .line = 2}}};
	book.scripts.unreadable
		= {{.where = {.file = 0, .place = {.begin = 0, .end = 1, .line = 9}}, .kind = Unread::Kind::Number, .hides_quest = true}};
	CHECK(
		gapsOf(book)
		== std::vector<std::string>{
			"scripts/c.lua, line 2: a block is not closed",
			"versions/860/npc/scripts/b.lua, line 7: a table is not closed",
			"scripts/c.lua, line 9: the quest number is calculated",
			"npc/scripts/a.lua, line 3: the price is calculated, no quest value in it",
		}
	);
}

TEST_CASE("nearest_door_comes_first", "[words]") {
	QuestPlaces places;
	places.doors = {
		{.number = 1, .value = 1, .at = {10, 10, 6}},
		{.number = 2, .value = 1, .at = {30, 10, 7}},
		{.number = 3, .value = 1, .at = {12, 14, 7}},
	};
	CHECK(DoorsByDistance(places, {10, 10, 7}) == std::vector<uint32_t>{2, 1, 0});
}

TEST_CASE("search_finds_names_numbers_and_npcs", "[words]") {
	Sample sample = kevin(rule(words("a"), sets(40, 1)));
	const Walked walked(sample, 40);
	Quest quest = *QuestOf(walked.book, 40);
	quest.name = "Postman";
	const std::string text = SearchText(walked.book, quest, [](uint32_t) { return "Crowbar"; });
	CHECK(text.contains("postman"));
	CHECK(text.contains("kevin"));
	CHECK(text.contains("40"));
	CHECK_FALSE(text.contains("Kevin"));
}

TEST_CASE("going_on_is_said", "[words]") {
	const Walked walked(riddler(), 212);
	CHECK(SaidText(walked.walks.walks.at(0).moves.at(2)) == "go on: red");
	const StepText blue = describe(walked, 212, walked.step(4));
	CHECK(says(blue, "go on: blue"));
	CHECK(says(blue, "also possible"));
	CHECK_FALSE(says(blue, "not reached"));
}

TEST_CASE("gaps_say_why_and_come_in_order", "[words]") {
	QuestBook book;
	book.npcs.files = {{.path = {}, .relative = "b.lua", .layer = 0}, {.path = {}, .relative = "a.lua", .layer = 0}};
	using Kind = Unread::Kind;
	const auto unread = [](uint32_t file, uint32_t line, Kind kind, bool hides_quest) {
		return Unread{.where = {.file = file, .place = {.begin = 0, .end = 1, .line = line}}, .kind = kind, .hides_quest = hides_quest};
	};
	NpcScript npc;
	npc.unreadable = {
		unread(0, 9, Kind::Answers, true),
		unread(0, 1, Kind::Price, false),
		unread(1, 5, Kind::Condition, true),
		unread(1, 3, Kind::Action, true),
		unread(1, 7, Kind::Value, false),
		unread(1, 8, Kind::Number, false),
		unread(0, 10, Kind::SharedAnswers, true),
		unread(0, 11, Kind::AfterCondition, true),
	};
	// Two NPCs share the same answers.
	book.npcs.npcs = {npc, npc};
	CHECK(
		gapsOf(book)
		== std::vector<std::string>{
			"a.lua, line 3: what the answer does cannot be read",
			"a.lua, line 5: a condition cannot be read",
			"b.lua, line 9: answers are made by a function",
			"b.lua, line 10: the shared answers are missing",
			"b.lua, line 11: it depends on a condition that cannot be read",
			"a.lua, line 7: a value is calculated, no quest value in it",
			"a.lua, line 8: the quest number is calculated, but nothing is set",
			"b.lua, line 1: the price is calculated, no quest value in it",
		}
	);
}
