#include "quest/quest_file_writer.h"

#include "support/quest_file_sample.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;

namespace {

	QuestFile parsed(std::string_view text) {
		auto quest = ReadQuestFile(text);
		if (!quest) {
			for (const ReadError& mistake : quest.error()) {
				UNSCOPED_INFO(mistake.line << ": " << mistake.message);
			}
			UNSCOPED_INFO(text);
			FAIL("the file has mistakes");
		}
		return std::move(*quest);
	}

	void comesBack(const QuestFile& quest) {
		const std::string text = WriteQuestFile(quest).text;
		INFO(text);
		const QuestFile again = parsed(text);
		CHECK(WithoutLines(again) == WithoutLines(quest));
		CHECK(WriteQuestFile(again).text == text);
	}

	/// The answer is as wide as `columns` with its tabs and its comma.
	std::string answerOf(size_t columns) {
		const std::string start = "{ words = \"yes$\", says = \"";
		const std::string end = "\" },";
		return start + std::string(columns - 4 * 4 - start.size() - end.size(), 'x') + end;
	}

	const std::string LAYOUT = R"(-- The top.

return {
	name = "Q",
	numbers = { key = 1, ["end"] = 2 },
	uses = { other = 3 },

	steps = {
		{
			name = "Talk",
			npc = "X",
			answers = {
				@120
				{
					words = "yes$",
					says = "@TEXT",
				},
				{ -- one comment
					words = "no$",
				},
				-- two
				-- comments
				{
					words = { "a", "b" },
					after = "question",
					needs = { key = 1, other = { min = 2 }, ["end"] = { max = 4 } },
					level = 8,
					premium = true,
					has = { { id = 5 } },
					wears = { { id = 15 }, { id = 16 } },
					takes = { { id = 6, count = 2 } },
					takes_money = 10,
					gives = { { id = 7, inside = { { id = 8, fluid = 3 } } } },
					gives_money = 20,
					gives_experience = 30,
					gives_outfit = { looks = { 251, 252 }, addon = 1 },
					says = {
						"A long text that does not fit on one line together with the other one, because it is long.",
						"Another long text that does not fit on one line.",
					},
					effect = 3,
					sets = { key = 2 },
					adds = { ["end"] = 1 },
					asks = "more",
				},
			},
		},
		{
			name = "Chest",
			chest = { item = 9, at = { 1, 2, 7 } },
			once = "end",
			gives = { { id = 10 } },
		},
		{
			name = "Door",
			door = { item = 11, at = { 1, 3, 7 } },
			needs = { key = { min = 1, max = 3 } },
			otherwise = "Closed.",
		},
		{
			name = "Walk",
			walk = { at = { 1, 4, 7 } },
			teleport = { 5, 5, 7 },
			otherwise = { says = "No.", teleport = { 6, 6, 7 } },
		},
		{
			name = "Rake",
			use = { on = 12, at = { 1, 5, 7 }, tool = 13 },
			gives_experience = 40,
			gives_outfit = { looks = { 289 } },
			drops = { { id = 14, at = { 1, 6, 7 } } },
			says = "It falls.",
			adds = { key = 3 },
		},
		{
			name = "Script",
			script = "scripts/a.lua",
			needs = { key = 0 },
			sets = { key = 1 },
		},
	},

	log = {
		starts = { key = 1 },
		missions = {
			{
				name = "One",
				number = "key",
				texts = { [1] = "Only one text, which stays on its line even when that line is much longer than the lines of all the others." },
			},
			{
				name = "Two",
				number = "other",
				texts = {
					[1] = "a",
					[2] = "b",
				},
			},
		},
	},
}
)";

	std::string layout() {
		std::string text = LAYOUT;
		text.replace(text.find("@120"), 4, answerOf(120));
		const std::string wide = answerOf(121);
		const size_t begin = wide.find('x');
		text.replace(text.find("@TEXT"), 5, wide.substr(begin, wide.rfind('x') - begin + 1));
		return text;
	}

} // namespace

TEST_CASE("writes_the_layout", "[quest]") {
	const std::string text = layout();
	CHECK(WriteQuestFile(parsed(text)).text == text);
}

TEST_CASE("every_field_comes_back", "[quest]") {
	comesBack(parsed(samples::EVERYTHING));
	comesBack(parsed(layout()));
}

TEST_CASE("strange_texts_come_back", "[quest]") {
	QuestFile quest;
	quest.name = std::string(
		"\" \\ \n \t \r \0 \1"
		"2 \x7F \xC3\xA4 ]] -- \\n",
		28
	);
	quest.numbers = {
		{.line = 0, .name = "end", .number = 1},
		{.line = 0, .name = "my key", .number = 2},
		{.line = 0, .name = "1a", .number = 3},
		{.line = 0, .name = "true", .number = 4},
		{.line = 0, .name = "\"", .number = 5},
	};
	comesBack(quest);
}

TEST_CASE("fluid_and_otherwise_come_back", "[quest]") {
	const auto walk = [](std::string_view otherwise) {
		return parsed(
			std::format("return {{ name = 'Q', steps = {{ {{ name = 'S', walk = {{ at = {{ 1, 1, 7 }} }}, {} }} }} }}", otherwise)
		);
	};
	comesBack(walk("gives = { { id = 1, fluid = 3 }, { id = 1, fluid = 'water' } }"));
	comesBack(walk("otherwise = 'No.'"));
	comesBack(walk("otherwise = { teleport = { 2, 2, 7 } }"));
	comesBack(walk("otherwise = { says = 'No.', teleport = { 2, 2, 7 } }"));
}

TEST_CASE("empty_parts_are_left_out", "[quest]") {
	comesBack(parsed("return { name = 'Q', steps = {} }"));
	comesBack(parsed("return { name = 'Q', steps = { { name = 'S', npc = 'X', answers = {} } } }"));
	const std::string text = WriteQuestFile(parsed(
												"return { name = 'Q', numbers = {}, steps = { { name = 'S', npc = 'X', answers = { { words "
												"= { 'a' }, needs = {}, premium = "
												"false, gives = { { id = 1, count = 1 } } } } } } }"
											))
								 .text;
	CHECK_FALSE(text.contains("numbers"));
	CHECK(text.contains("{ words = \"a\", gives = { { id = 1 } } },\n"));
}

TEST_CASE("needs_keep_their_ends", "[quest]") {
	const auto needs = [](std::string_view range) {
		return parsed(
			std::format(
				"return {{ name = 'Q', numbers = {{ a = 1 }}, steps = {{ {{ name = 'S', script = 'x', needs = {{ a = {} }} }} }} }}",
				range
			)
		);
	};
	for (const std::string_view range : {"0", "5", "{ min = 0 }", "{ min = 1 }", "{ max = 0 }", "{ min = 2, max = 3 }"}) {
		comesBack(needs(range));
	}
	CHECK(WriteQuestFile(needs("{ min = 0 }")).text.contains("needs = { a = { min = 0 } }"));
}

TEST_CASE("unnamed_number_is_left_out", "[quest]") {
	QuestFile quest = parsed(
		"return { name = 'Q', numbers = { a = 1 }, steps = { { name = 'S', chest = { item = 1, at = { 1, 1, 7 } }, once = 'a' } } }"
	);
	std::get<PlaceStep>(quest.steps[0].what).once = 9;
	quest.log = QuestLog{
		.line = 0,
		.starts = QuestNumberValue{9, 1},
		.missions = {{.line = 0, .comments = {}, .name = "M", .number = 9, .texts = {{1, "t"}}}}
	};
	const auto again = ReadQuestFile(WriteQuestFile(quest).text);
	REQUIRE_FALSE(again);
	const auto has = [&](std::string_view part) {
		return std::ranges::any_of(again.error(), [&](const ReadError& mistake) { return mistake.message.contains(part); });
	};
	CHECK(has("\"once\" is missing"));
	CHECK(has("\"starts\" needs exactly one number"));
	CHECK(has("\"number\" is missing"));
}

TEST_CASE("log_has_only_what_is_there", "[quest]") {
	const auto quest_with = [](std::string_view log) {
		return parsed(
			std::format(
				"return {{ name = 'Q', numbers = {{ a = 1 }}, steps = {{}}, log = {{ {} "
				"missions = {{ {{ name = 'M', number = 'a', texts = {{ [1] = '{{a}} of 3' }} }} }} }} }}",
				log
			)
		);
	};
	const auto written = [&](std::string_view log) { return WriteQuestFile(quest_with(log)).text; };
	for (const std::string_view log : {"", "one_completes = true,", "starts = { a = 2 },", "starts = { a = 2 }, one_completes = true,"}) {
		comesBack(quest_with(log));
	}
	const std::string bare = written("one_completes = false, ");
	CHECK_FALSE(bare.contains("starts"));
	CHECK_FALSE(bare.contains("one_completes"));
	const std::string full = written("one_completes = true, starts = { a = 2 }, ");
	CHECK(full.find("starts = ") < full.find("one_completes = true"));
	CHECK(full.find("one_completes = true") < full.find("missions = "));
}

TEST_CASE("line_leads_to_its_part", "[quest]") {
	const WrittenQuest written = WriteQuestFile(parsed(layout()));
	const auto at = [&](std::string_view text) {
		const size_t begin = written.text.find(text);
		REQUIRE(begin != std::string::npos);
		return NodeAt(written, 1 + static_cast<uint32_t>(std::ranges::count(std::string_view(written.text).substr(0, begin), '\n')));
	};
	using Kind = QuestNode::Kind;
	CHECK(NodeAt(written, 1) == QuestNode{});
	CHECK(at("name = \"Q\"") == QuestNode{});
	CHECK(at("uses =") == QuestNode{.kind = Kind::Numbers});
	CHECK(at("steps =") == QuestNode{});
	CHECK(at("npc =") == QuestNode{.kind = Kind::Step, .index = 0});
	CHECK(at("-- one comment") == QuestNode{.kind = Kind::Answer, .index = 0, .answer = 2});
	CHECK(at("gives_money = 20") == QuestNode{.kind = Kind::Answer, .index = 0, .answer = 3});
	CHECK(at("door =") == QuestNode{.kind = Kind::Step, .index = 2});
	CHECK(at("starts =") == QuestNode{.kind = Kind::Log});
	CHECK(at("[2] = \"b\"") == QuestNode{.kind = Kind::Mission, .index = 1});
}

TEST_CASE("fields_have_their_lines", "[quest]") {
	const std::string_view two_answers = "return { name = 'Q', numbers = { a = 50001 }, steps = { { name = 'S', npc = 'X', answers = { "
										 "{ words = 'one', says = 'First.' }, { words = 'two', says = { 'Second.', 'Third.' } } } } } }";
	for (const QuestFile& quest : {parsed(samples::EVERYTHING), parsed(layout()), parsed(two_answers)}) {
		const WrittenQuest written = WriteQuestFile(quest, QuestLayout::OneFieldPerLine);
		CHECK(WithoutLines(parsed(written.text)) == WithoutLines(quest));
	}
	const auto fields_in = [](const WrittenQuest& written) {
		return [&written](std::string_view text) {
			const size_t begin = written.text.find(text);
			REQUIRE(begin != std::string::npos);
			return FieldAt(written, 1 + static_cast<uint32_t>(std::ranges::count(std::string_view(written.text).substr(0, begin), '\n')));
		};
	};
	const WrittenQuest answers = WriteQuestFile(parsed(two_answers), QuestLayout::OneFieldPerLine);
	const auto in_answers = fields_in(answers);
	CHECK(in_answers("\"First.\"") == "says");
	CHECK(in_answers("\"two\"") == "words");
	CHECK(in_answers("\"Third.\"") == "says");

	const WrittenQuest all = WriteQuestFile(parsed(samples::EVERYTHING), QuestLayout::OneFieldPerLine);
	const auto in_all = fields_in(all);
	CHECK(in_all("{ id = 101 }") == "wears");
	CHECK(in_all("on = 6094") == "on");
	CHECK(in_all("tool = 3452") == "tool");
	CHECK(in_all("{ 101, 100, 7 }") == "at");
	CHECK(in_all("\"Nothing.\"") == "otherwise");
	CHECK(in_all("\"No.\"") == "otherwise.says");
	CHECK(in_all("{ 99, 101, 7 }") == "otherwise.teleport");
	CHECK(in_all("{ 110, 100, 7 }") == "teleport");
	CHECK(in_all("[3] =") == "texts");
	CHECK(FieldAt(all, 1).empty());
	// The brace that opens a step is before its first field.
	const size_t npc = all.text.find("name = \"Tree\"");
	CHECK(FieldAt(all, static_cast<uint32_t>(std::ranges::count(std::string_view(all.text).substr(0, npc), '\n'))).empty());
}
