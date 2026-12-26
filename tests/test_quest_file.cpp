#include "quest/quest_file.h"

#include "support/quest_file_sample.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

using namespace rme::quest;
using Catch::Matchers::ContainsSubstring;

namespace {

	QuestFile parsed(std::string_view text) {
		auto quest = ReadQuestFile(text);
		if (!quest) {
			for (const ReadError& mistake : quest.error()) {
				UNSCOPED_INFO(mistake.line << ": " << mistake.message);
			}
			FAIL("the file has mistakes");
		}
		return std::move(*quest);
	}

	std::vector<ReadError> mistakesOf(std::string_view text) {
		auto quest = ReadQuestFile(text);
		return quest ? std::vector<ReadError>() : std::move(quest.error());
	}

	/// A quest with one step.
	std::string withStep(std::string_view step) {
		return std::format(
			"return {{ name = 'Q', numbers = {{ a = 1, b = 2 }}, uses = {{ c = 3 }}, steps = {{ {{ name = 'S', {} }} }} }}",
			step
		);
	}

	/// A quest with this in its log.
	std::string withLog(std::string_view log) {
		return std::format("return {{ name = 'Q', numbers = {{ a = 1 }}, uses = {{ b = 2 }}, steps = {{}}, log = {{ {} }} }}", log);
	}

	std::string repeated(std::string_view text, size_t times) {
		std::string all;
		for (size_t i = 0; i < times; ++i) {
			all += text;
		}
		return all;
	}

	bool isRight(std::string_view text) {
		return mistakesOf(text).empty();
	}

} // namespace

TEST_CASE("reads_every_field", "[quest]") {
	const QuestFile quest = parsed(samples::EVERYTHING);
	CHECK(quest.name == "The lost key");
	REQUIRE(quest.numbers.size() == 3);
	CHECK(quest.numbers[0].name == "key");
	CHECK(quest.numbers[0].number == 50001);
	CHECK(quest.numbers[0].line == 4);
	REQUIRE(quest.uses.size() == 1);
	CHECK(quest.uses[0].number == 7);
	REQUIRE(quest.steps.size() == 6);

	CHECK(quest.steps[0].name == "Talk");
	CHECK(quest.steps[0].line == 7);
	const auto& talk = std::get<QuestTalk>(quest.steps[0].what);
	CHECK(talk.npc == "Eleonore");
	REQUIRE(talk.answers.size() == 2);
	const QuestAnswer& first = talk.answers[0];
	CHECK(first.line == 11);
	CHECK(first.words == std::vector<std::string>{"parrot$", "chest$"});
	CHECK(first.after == "before");
	CHECK(first.asks_question == "key found");
	CHECK_FALSE(first.ends);
	CHECK(
		first.asks.needs
		== std::vector<QuestNeed>{
			{.number = 50001, .min = 0, .max = 1},
			{.number = 50002, .min = 2, .max = 2},
			{.number = 7, .min = 3, .max = INT32_MAX},
		}
	);
	CHECK(first.asks.level == 8);
	CHECK(first.asks.premium);
	REQUIRE(first.asks.has.size() == 1);
	CHECK(first.asks.has[0].id == 100);
	CHECK(first.asks.has[0].count == 1);
	CHECK(first.asks.wears == std::vector<uint32_t>{101, 102});
	REQUIRE(first.does.takes.size() == 1);
	CHECK(first.does.takes[0].key == 4711U);
	CHECK(first.does.takes[0].line == 19);
	CHECK(first.does.takes_money == 20);
	REQUIRE(first.does.gives.size() == 2);
	REQUIRE(first.does.gives[0].inside.size() == 2);
	CHECK(first.does.gives[0].inside[0].count == 50);
	CHECK(first.does.gives[0].inside[1].fluid == "wine");
	CHECK(first.does.gives[1].charges == 5U);
	CHECK(first.does.gives[1].text == "read me");
	CHECK(first.does.gives_money == 30);
	CHECK(first.does.gives_experience == 40);
	REQUIRE(first.does.gives_outfit);
	CHECK(first.does.gives_outfit->looks == std::vector<uint32_t>{251, 252});
	CHECK(first.does.gives_outfit->addon == 1);
	CHECK(first.does.gives_outfit->line == 27);
	CHECK(first.does.adds == std::vector<QuestNumberValue>{{50003, 1}});
	CHECK(first.does.says == std::vector<std::string>{"One.", "Two."});
	CHECK(first.does.effect == 15);
	CHECK(first.does.sets == std::vector<std::pair<uint32_t, int64_t>>{{50001, 1}, {50002, 0}});
	const QuestAnswer& second = talk.answers[1];
	CHECK(second.words == std::vector<std::string>{"yes$"});
	CHECK(second.does.says == std::vector<std::string>{"Bye."});
	CHECK(second.ends);
	CHECK_FALSE(second.does.gives_outfit);
	CHECK(second.does.adds.empty());
	CHECK(second.does.teleport == Position(10, 20, 7));

	const auto& tree = std::get<PlaceStep>(quest.steps[1].what);
	CHECK(tree.kind == PlaceStep::Kind::Use);
	CHECK(tree.item == 6094);
	CHECK(tree.tool == 3452U);
	CHECK(tree.at == Position(101, 100, 7));
	CHECK(tree.asks.wears == std::vector<uint32_t>{103});
	CHECK(tree.does.gives_experience == 60);
	REQUIRE(tree.does.drops.size() == 1);
	CHECK(tree.does.drops[0].item.id == 3004);
	CHECK(tree.does.drops[0].at == Position(102, 100, 7));
	CHECK(tree.does.says == std::vector<std::string>{"Something falls."});
	REQUIRE(tree.otherwise);
	CHECK(tree.otherwise->says == "Nothing.");
	CHECK_FALSE(tree.otherwise->teleport);

	const auto& chest = std::get<PlaceStep>(quest.steps[2].what);
	CHECK(chest.kind == PlaceStep::Kind::Chest);
	CHECK(chest.once == 50002U);
	CHECK(chest.does.gives_money == 50);
	CHECK(std::get<PlaceStep>(quest.steps[3].what).kind == PlaceStep::Kind::Door);
	const auto& barrier = std::get<PlaceStep>(quest.steps[4].what);
	CHECK(barrier.kind == PlaceStep::Kind::Walk);
	CHECK(barrier.at == Position(98, 100, 0));
	CHECK(barrier.does.teleport == Position(110, 100, 7));
	REQUIRE(barrier.otherwise);
	CHECK(barrier.otherwise->teleport == Position(99, 101, 7));

	for (const auto& [step, look, addon] :
		 std::vector<std::tuple<size_t, uint32_t, std::optional<int64_t>>>{{1, 128, {}}, {2, 289, {}}, {3, 288, 2}, {4, 130, {}}}) {
		const QuestDoes& does = std::get<PlaceStep>(quest.steps[step].what).does;
		REQUIRE(does.gives_outfit);
		CHECK(does.gives_outfit->looks == std::vector{look});
		CHECK(does.gives_outfit->addon == addon);
		CHECK(does.adds == std::vector<QuestNumberValue>{{50003, static_cast<int64_t>(step) + 1}});
	}

	const auto& script = std::get<ScriptStep>(quest.steps[5].what);
	CHECK(script.file == "scripts/rake.lua");
	CHECK(script.needs == std::vector<QuestNeed>{{.number = 7, .min = 1, .max = 1}});
	CHECK(script.sets == std::vector<std::pair<uint32_t, int64_t>>{{50001, 2}});

	REQUIRE(quest.log);
	CHECK(quest.log->starts == std::pair<uint32_t, int64_t>(50001, 1));
	REQUIRE(quest.log->missions.size() == 1);
	CHECK(quest.log->missions[0].name == "The key");
	CHECK(quest.log->missions[0].number == 50001);
	CHECK(quest.log->missions[0].texts == std::map<int64_t, std::string>{{1, "Find it, {key} of 3."}, {3, "Done."}});
	CHECK(quest.log->one_completes);
}

TEST_CASE("refuses_what_the_server_refuses", "[quest]") {
	struct Case {
		std::string text;
		uint32_t line;
		std::string part;
	};
	const std::vector<Case> cases{
		{"", 1, "must start with"},
		{"x = 1", 1, "must start with"},
		{"return 5", 1, "a table must follow"},
		{"return {\n f = function() end }", 2, "cannot stand here"},
		{"return {\n\n a = b }", 3, "cannot stand here"},
		{"return { a = 1 + 2 }", 1, "cannot stand here"},
		{"return { a = 'x' .. 'y' }", 1, "cannot stand here"},
		{"return { a = 1.5 }", 1, "no whole number"},
		{"return {\n a = 0x10 }", 2, "no whole number"},
		{"return { [0x10] = 1 }", 1, "no whole number"},
		{"return { a = 99999999999999999999 }", 1, "no whole number"},
		{"return { a = 1,\n a = 2 }", 2, "a is there twice"},
		{"return { 1, [1] = 2 }", 1, "[1] is there twice"},
		{"return { a = nil }", 1, "nil"},
		{"return {\n 'x\n' }", 2, "never ends"},
		{"return { '\\x41' }", 1, "is not known in a text"},
		{"return { '\\u{41}' }", 1, "is not known in a text"},
		{"return { '\\a' }", 1, "is not known in a text"},
		{"return { '\\195' }", 1, "UTF-8"},
		{"return { '\xC3' }", 1, "UTF-8"},
		{"return { [true] = 1 }", 1, "cannot be a key"},
		{"return { a = 1 }\nprint(1)", 2, "nothing may follow"},
		{"return { a = 1", 1, "never closed"},
		{"return " + repeated("{", 40) + repeated("}", 40), 1, "inside each other"},
	};
	for (const auto& [text, line, part] : cases) {
		INFO(text);
		const std::vector<ReadError> mistakes = mistakesOf(text);
		REQUIRE(mistakes.size() == 1);
		CHECK(mistakes[0].line == line);
		CHECK_THAT(mistakes[0].message, ContainsSubstring(part));
	}
}

TEST_CASE("escapes_the_server_knows", "[quest]") {
	const QuestFile quest = parsed("\xEF\xBB\xBFreturn { name = 'a\\'\\65\\195\\164\\\\x', steps = {} }");
	CHECK(quest.name == "a'A\xC3\xA4\\x");
}

TEST_CASE("reports_every_mistake", "[quest]") {
	const std::vector<ReadError> mistakes = mistakesOf(R"(return {
	numbers = { a = 1 },
	steps = {
		{ name = "One", npc = "X", answers = {}, colour = 1 },
		{ npc = "X", answers = {} },
		{ name = "Two", npc = "X", answers = {}, walk = { at = { 1, 1, 7 } } },
		{ name = "Three", npc = "X", answers = { { words = "a", needs = { b = 1 } } } },
		{ name = "Four", npc = "X", answers = { { words = "a", needs = { a = { min = 3, max = 2 } } } } },
		{ name = "Five", door = { item = 1, at = { 1, 1, 7 } }, once = "a" },
		{ name = "Six", door = { item = 1, at = { 1, 1, 7 } }, teleport = { 1, 1, 7 } },
	},
	log = { starts = { a = 1 }, missions = { { name = "M", number = "a", texts = {
		[0] = "x" } } } },
})");
	const auto has = [&](uint32_t line, std::string_view part) {
		return std::ranges::any_of(mistakes, [&](const ReadError& one) { return one.line == line && one.message.contains(part); });
	};
	CHECK(has(1, "\"name\" is missing"));
	CHECK(has(4, "step \"One\": there is no field \"colour\" here"));
	CHECK(has(5, "\"name\" is missing"));
	CHECK(has(6, "a step is only one of"));
	CHECK(has(7, "\"b\" is neither in \"numbers\" nor in \"uses\""));
	CHECK(has(8, "min is more than max"));
	CHECK(has(9, "\"once\" is only for a chest"));
	CHECK(has(10, "\"teleport\" does not go with a door"));
	CHECK(has(13, "a value from 1"));
	CHECK(mistakes.size() == 9);
}

TEST_CASE("wrong_values_are_mistakes", "[quest]") {
	const std::vector<std::pair<std::string, std::string>> steps{
		{"npc = 'X', answers = { {} }", "\"words\" is missing"},
		{"npc = 'X', answers = { { words = {} } }", "\"words\" is empty"},
		{"npc = 'X', answers = { { words = ' ' } }", "\"words\" is empty"},
		{"npc = 5, answers = {}", "must be a text"},
		{"npc = 'X'", "\"answers\" is missing"},
		{"npc = 'X', answers = { { words = 'a', needs = { a = {} } } }", "needs \"min\" or \"max\""},
		{"npc = 'X', answers = { { words = 'a', sets = { a = -1 } } }", "must be 0 to"},
		{"npc = 'X', answers = { { words = 'a', premium = 1 } }", "true or false"},
		{"npc = 'X', answers = { { words = 'a', gives = { { id = 0 } } } }", "must be 1 to 65535"},
		{"npc = 'X', answers = { { words = 'a', gives = { id = 5 } } }", "must be a list"},
		{"npc = 'X', answers = { { words = 'a', gives = { { id = 5, fluid = 'tea' } } } }", "there is no fluid \"tea\""},
		{"npc = 'X', answers = { { words = 'a', teleport = { 1, 2 } } }", "must be { x, y, z }"},
		{"npc = 'X', answers = { { words = 'a', teleport = { 1, 2, 16 } } }", "must be 0 to 15"},
		{"npc = 'X', answers = { { words = 'a', drops = {} } }", "no field \"drops\""},
		{"chest = { item = 1, at = { 1, 1, 7 } }", "\"once\" is missing"},
		{"use = { at = { 1, 1, 7 } }", "\"on\" is missing"},
		{"walk = { at = { 1, 1, 7 } }, otherwise = {}", "needs \"says\" or \"teleport\""},
		{"walk = { at = { 1, 1, 7 } }, says = { 'a' }", "must be a text"},
		{"colour = 1", "a step needs one of"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = 5", "\"gives_outfit\" must be a table, not a number"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = {}", "\"looks\" is missing"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = 5 }", "\"looks\" must be a list, not a number"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = {} }", "\"looks\" needs one or two outfits"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 1, 2, 3 } }", "\"looks\" needs one or two outfits"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 0 } }", "\"looks\" must be 1 to 65535, not 0"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 65536 } }", "\"looks\" must be 1 to 65535, not 65536"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 1 }, addon = 3 }", "\"addon\" must be 1 to 2, not 3"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 1 }, addon = 0 }", "\"addon\" must be 1 to 2, not 0"},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 1 }, male = 1 }", "there is no field \"male\" here"},
		{"walk = { at = { 1, 1, 7 } }, adds = { a = 0 }", "\"a\" must be 1 to 2147483647, not 0"},
		{"walk = { at = { 1, 1, 7 } }, adds = { a = 2147483648 }", "\"a\" must be 1 to 2147483647, not 2147483648"},
		{"walk = { at = { 1, 1, 7 } }, adds = { z = 1 }", "\"z\" is neither in \"numbers\" nor in \"uses\""},
		{"walk = { at = { 1, 1, 7 } }, adds = 1", "\"adds\" must be a table, not a number"},
		{"script = 'a.lua', gives_outfit = { looks = { 1 } }", "there is no field \"gives_outfit\" here"},
		{"script = 'a.lua', adds = { a = 1 }", "there is no field \"adds\" here"},
	};
	for (const auto& [step, part] : steps) {
		INFO(step);
		const std::vector<ReadError> mistakes = mistakesOf(withStep(step));
		REQUIRE_FALSE(mistakes.empty());
		CHECK_THAT(mistakes[0].message, ContainsSubstring(part));
	}
}

TEST_CASE("unfilled_fields_have_a_name", "[quest]") {
	const std::vector<std::pair<std::string, std::vector<std::string>>> steps{
		{"npc = 'X', answers = { {} }", {"words"}},
		{"npc = 'X', answers = { { words = {} } }", {"words"}},
		{"npc = '', answers = { { words = 'a', gives = { { id = 0 } } } }", {"npc", "id"}},
		{"npc = 'X', answers = { { words = 'a', teleport = { 0, 0, 7 } } }", {"teleport", "teleport"}},
		{"chest = { item = 0, at = { 0, 1, 7 } }", {"once", "at", "item"}},
		{"use = { on = 0, at = { 1, 1, 7 } }, drops = { { id = 1, at = { 1, 0, 7 } } }", {"on", "drops"}},
		{"walk = { at = { 1, 1, 7 } }, otherwise = { says = 'a', teleport = { 0, 1, 7 } }", {"otherwise.teleport"}},
		{"walk = { at = { 1, 1, 7 } }, otherwise = ' '", {"otherwise"}},
		{"walk = { at = { 1, 1, 7 } }, otherwise = { says = ' ', teleport = { 1, 1, 7 } }", {"otherwise"}},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = {} }", {"looks"}},
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = {}", {"looks"}},
		// Filled in, but wrong.
		{"walk = { at = { 1, 1, 7 } }, gives_outfit = { looks = { 1, 2, 3 } }", {""}},
		{"npc = 5, answers = {}", {""}},
		{"npc = 'X', answers = { { words = 'a', gives = { { id = 70000 } }, sets = { a = -1 } } }", {"", ""}},
	};
	for (const auto& [step, fields] : steps) {
		INFO(step);
		std::vector<std::string> unfilled;
		for (const ReadError& mistake : mistakesOf(withStep(step))) {
			unfilled.push_back(mistake.unfilled);
		}
		std::vector<std::string> wanted = fields;
		std::ranges::sort(unfilled);
		std::ranges::sort(wanted);
		CHECK(unfilled == wanted);
	}
	// "id" is what the user calls a number here.
	const auto of_log = [](std::string_view log) {
		return mistakesOf(std::format("return {{ name = 'Q', numbers = {{ id = 5 }}, steps = {{}}, log = {{ {} }} }}", log)).at(0).unfilled;
	};
	const std::string missions = "missions = { { name = 'M', number = 'id', texts = { [1] = 'x' } } }";
	CHECK(of_log("starts = { id = 0 }, " + missions) == "starts");
	CHECK(of_log("starts = {}, " + missions) == "starts");
	CHECK(of_log("starts = { id = 1, other = 2 }, " + missions).empty());
	CHECK(of_log("starts = { id = 1 }, missions = {}") == "missions");
	CHECK(of_log("starts = { id = 1 }, missions = { { name = 'M', number = 'id', texts = {} } }") == "texts");
	CHECK(mistakesOf("return { name = 'Q', numbers = { id = 0 }, steps = {} }").at(0).unfilled.empty());
}

TEST_CASE("limits_of_the_client", "[quest]") {
	const auto logged = [](const std::string& name, const std::string& mission, const std::string& text, size_t missions) {
		return std::format(
			"return {{ name = '{}', numbers = {{ a = 1 }}, steps = {{}}, log = {{ starts = {{ a = 1 }}, missions = {{ {} }} }} }}",
			name,
			repeated(std::format("{{ name = '{}', number = 'a', texts = {{ [1] = '{}' }} }},", mission, text), missions)
		);
	};
	const auto letters = [](size_t count) { return repeated("\xC3\xA4", count); };
	CHECK(isRight(logged(letters(49), letters(37), letters(199), 60)));
	CHECK_FALSE(isRight(logged(letters(50), "m", "t", 1)));
	CHECK_FALSE(isRight(logged("q", letters(38), "t", 1)));
	CHECK_FALSE(isRight(logged("q", "m", letters(200), 1)));
	CHECK_FALSE(isRight(logged("q", "m", "t", 61)));
	// Without a log nobody sees the name.
	CHECK(isRight(std::format("return {{ name = '{}', steps = {{}} }}", letters(50))));

	const auto walk = [&](size_t says, size_t otherwise) {
		return withStep(std::format("walk = {{ at = {{ 1, 1, 7 }} }}, says = '{}', otherwise = '{}'", letters(says), letters(otherwise)));
	};
	CHECK(isRight(walk(255, 255)));
	CHECK_FALSE(isRight(walk(256, 1)));
	CHECK_FALSE(isRight(walk(1, 256)));

	const auto gives = [](const std::string& item) {
		return withStep(std::format("npc = 'X', answers = {{ {{ words = 'a', gives = {{ {} }} }} }}", item));
	};
	CHECK(isRight(gives("{ id = 5, count = 500 }")));
	CHECK_FALSE(isRight(gives("{ id = 5, count = 501 }")));
	const auto bags
		= [&](size_t count) { return gives(repeated("{ id = 5, inside = { ", count) + "{ id = 6 }" + repeated(" } }", count)); };
	CHECK(isRight(bags(8)));
	CHECK_FALSE(isRight(bags(9)));
}

TEST_CASE("log_without_a_start", "[quest]") {
	const std::string missions = "missions = { { name = 'M', number = 'a', texts = { [1] = 'x' } } }";
	const QuestFile bare = parsed(withLog(missions));
	CHECK_FALSE(bare.log->starts);
	CHECK_FALSE(bare.log->one_completes);
	CHECK(parsed(withLog("one_completes = true, " + missions)).log->one_completes);
	CHECK_FALSE(parsed(withLog("one_completes = false, " + missions)).log->one_completes);

	const std::vector<ReadError> mistakes = mistakesOf(withLog("missions = {}, one_completes = 1, starts = {}"));
	REQUIRE(mistakes.size() == 3);
	CHECK_THAT(mistakes[0].message, ContainsSubstring("\"starts\" needs exactly one number"));
	CHECK(mistakes[1].message == "\"one_completes\" must be true or false, not a number");
	CHECK_THAT(mistakes[2].message, ContainsSubstring("missions"));
	CHECK_FALSE(isRight(withLog("starts = { a = 0 }, " + missions)));
	CHECK_FALSE(isRight(withLog("starts = { z = 1 }, " + missions)));
}

TEST_CASE("names_in_the_texts_of_the_log", "[quest]") {
	const auto with_text = [](std::string_view text) {
		return withLog(std::format("missions = {{ {{ name = '{{z', number = 'a', texts = {{\n[1] = 'x',\n[2] = '{}' }} }} }}", text));
	};
	const std::string unknown = "\"z\" is neither in \"numbers\" nor in \"uses\"";
	const std::string open = "a \"{\" in a text of the log needs a \"}\"";
	const std::vector<std::pair<std::string, std::vector<std::string>>> cases{
		{"{a} of 3, {b}", {}},
		{"a } b", {}},
		{"{z} of 3", {unknown}},
		{"{z} {z}", {unknown, unknown}},
		{"{a} {b", {open}},
		{"{z} {", {unknown, open}},
	};
	for (const auto& [text, wanted] : cases) {
		INFO(text);
		std::vector<std::string> messages;
		if (const auto read = ReadQuestFile(with_text(text)); !read) {
			for (const ReadError& mistake : read.error()) {
				CHECK(mistake.line == 3);
				messages.push_back(mistake.message);
			}
		}
		CHECK(messages == wanted);
	}
	CHECK(isRight(withStep("walk = { at = { 1, 1, 7 } }, says = 'a {z} {'")));

	// Each name has room for the longest number.
	CHECK(isRight(with_text(repeated("x", 199))));
	CHECK_FALSE(isRight(with_text(repeated("x", 200))));
	CHECK(isRight(with_text(repeated("x", 189) + "{a}")));
	const std::vector<ReadError> mistakes = mistakesOf(with_text("{a}" + repeated("x", 190)));
	REQUIRE(mistakes.size() == 1);
	CHECK_THAT(mistakes[0].message, ContainsSubstring("has 200 characters"));
	CHECK_THAT(mistakes[0].message, ContainsSubstring("2147483647xxx"));
}

TEST_CASE("counts_characters", "[quest]") {
	CHECK(CharacterCount("") == 0U);
	CHECK(CharacterCount("a\xC3\xA4\xE2\x82\xAC\xF0\x9F\x98\x80") == 4U);
	for (const std::string_view wrong : {"\xC3", "\x80", "\xC0\x80", "\xED\xA0\x80", "\xF5\x80\x80\x80", "\xE2\x82"}) {
		CHECK_FALSE(CharacterCount(wrong));
	}
}

TEST_CASE("keeps_the_comments_of_steps", "[quest]") {
	const QuestFile quest = parsed(R"(return { name = "Q", numbers = { a = 1 },
	steps = {
		-- before the step
		-- and a second line

		{ -- behind the brace
			-- and below it
			name = "S",
			npc = "X",
			answers = {
				-- before the answer
				{ words = "a" },
				{ -- lost on the way
					words = "b",
				},
				{ words = "c" },
			},
		},
	},
	log = { starts = { a = 1 }, missions = {
		-- the mission
		{ name = "M", number = "a", texts = { [1] = "t" } },
	} },
})");
	using Lines = std::vector<std::string>;
	CHECK(quest.steps[0].comments == Lines{"-- before the step", "-- and a second line", "-- behind the brace", "-- and below it"});
	const auto& answers = std::get<QuestTalk>(quest.steps[0].what).answers;
	CHECK(answers[0].comments == Lines{"-- before the answer"});
	CHECK(answers[1].comments == Lines{"-- lost on the way"});
	CHECK(answers[2].comments.empty());
	CHECK(quest.log->missions[0].comments == Lines{"-- the mission"});
	CHECK(quest.lost_comments.empty());
}

TEST_CASE("names_comments_it_cannot_keep", "[quest]") {
	const QuestFile quest = parsed(R"(return { -- 1
	name = "Q",
	steps = {
		{ name = "S", npc = "X", answers = { { words = "a", -- 4
			asks = "b" } } }, -- 5
		--[[ 6 ]]
		{ name = "T", npc = "X", answers = {} },
		-- 8
	},
	-- 10
	numbers = { a = 1 }
}
-- 13
)");
	CHECK(quest.lost_comments == std::vector<uint32_t>{1, 4, 5, 6, 8, 10, 13});
	CHECK(quest.steps[1].comments.empty());
}

TEST_CASE("keeps_the_head", "[quest]") {
	const QuestFile quest = parsed("\xEF\xBB\xBF-- one\r\n--[[ two ]]\r\n\r\nreturn { name = 'Q', steps = {} }");
	CHECK(quest.head == "-- one\n--[[ two ]]\n\n");
	CHECK(quest.lost_comments.empty());
	CHECK(parsed("return { name = 'Q', steps = {} }").head.empty());
}

TEST_CASE("compares_without_lines", "[quest]") {
	const QuestFile quest = parsed(samples::EVERYTHING);
	std::string longer = samples::EVERYTHING;
	// Not the "{key}" in a text.
	for (size_t at = longer.find("{ "); at != std::string::npos; at = longer.find("{ ", at + 2)) {
		longer.insert(at + 1, "\n");
	}
	const QuestFile same = parsed(longer);
	CHECK_FALSE(quest == same);
	CHECK(WithoutLines(quest) == WithoutLines(same));
}

TEST_CASE("worn_items_have_only_an_id", "[quest]") {
	const auto mistakeOf = [](const std::string& fields) {
		const auto quest = ReadQuestFile(
			"return { name = \"Q\", numbers = { a = 1 }, steps = { { name = \"S\", npc = \"X\", answers = { { words = \"a\", " + fields
			+ " } } } } }"
		);
		REQUIRE_FALSE(quest);
		return quest.error().front().message;
	};
	for (const char* field : {"count = 1", "key = 1", "fluid = 1", "charges = 1", "text = \"x\"", "inside = {}"}) {
		INFO(field);
		const std::string name = std::string(field).substr(0, std::string(field).find(' '));
		CHECK(mistakeOf(std::string("wears = { { id = 5, ") + field + " } }").contains("\"" + name + "\""));
	}
	CHECK(mistakeOf("wears = { {} }").contains("\"id\""));
	CHECK(mistakeOf("gives_experience = 0").contains("\"gives_experience\""));
}
