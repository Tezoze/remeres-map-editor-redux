#include "quest/answer_titles.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;

namespace {

	using Titles = std::vector<std::string>;

	ServerItems someItems() {
		ServerItems items;
		items.items[200] = {.name = "garlic necklace"};
		items.items[201] = {.name = "wood"};
		items.items[202] = {.name = "key"};
		items.items[8225] = {.name = "blood crystal"};
		items.items[8453] = {.name = "blood crystal"};
		return items;
	}

	/// Of the answers of one step.
	Titles titlesOf(std::string_view answers) {
		const auto quest = ReadQuestFile(
			std::format(
				"return {{ name = 'Q', numbers = {{ state = 1, ring = 2 }}, "
				"steps = {{ {{ name = 'S', npc = 'X', answers = {{ {} }} }} }} }}",
				answers
			)
		);
		REQUIRE(quest);
		const QuestFile plain = WithoutLines(*quest);
		const auto count = static_cast<uint32_t>(std::get<QuestTalk>(plain.steps[0].what).answers.size());
		Titles titles;
		for (uint32_t i = 0; i < count; ++i) {
			titles.push_back(AnswerTitle(plain, 0, i, someItems()));
		}
		return titles;
	}

} // namespace

TEST_CASE("lonely_answer_has_no_addition", "[quest]") {
	CHECK(
		titlesOf("{ words = { 'ring$', 'job' }, needs = { state = 1 } }, { words = 'yes', after = 'ring' }")
		== Titles{"ring, job", "yes (after \"ring\")"}
	);
	// The same word for another question.
	CHECK(
		titlesOf("{ words = 'yes', after = 'a', needs = { state = 1 } }, { words = 'yes', after = 'b' }")
		== Titles{"yes (after \"a\")", "yes (after \"b\")"}
	);
}

TEST_CASE("twins_show_what_differs", "[quest]") {
	CHECK(
		titlesOf("{ words = 'm', needs = { state = 1 }, wears = { { id = 200 } } }, { words = 'm', needs = { state = 1 } }")
		== Titles{"m [wears garlic necklace]", "m [otherwise]"}
	);
	CHECK(
		titlesOf("{ words = 'm', after = 'q', has = { { id = 9 } } }, { words = 'm', after = 'q', takes_money = 200 }")
		== Titles{"m [has item 9] (after \"q\")", "m [takes 200 gold] (after \"q\")"}
	);
	CHECK(
		titlesOf(
			"{ words = 'm', needs = { state = 1 } }, { words = 'm', needs = { state = { min = 2, max = 4 } } }, "
			"{ words = 'm', needs = { state = { min = 5 } } }, { words = 'm', level = 20 }, { words = 'm', premium = true }"
		)
		== Titles{"m [state = 1]", "m [state 2 to 4]", "m [state 5 or more]", "m [level 20]", "m [premium]"}
	);
	CHECK(
		titlesOf("{ words = 'm', takes = { { id = 201, count = 30 } } }, { words = 'm', takes = { { id = 201 } } }")
		== Titles{"m [takes 30 x wood]", "m [takes wood]"}
	);
}

TEST_CASE("dollar_makes_no_difference", "[quest]") {
	CHECK(
		titlesOf("{ words = 'ring$', wears = { { id = 200 } } }, { words = 'ring' }")
		== Titles{"ring [wears garlic necklace]", "ring [otherwise]"}
	);
}

TEST_CASE("equal_answers_stay_equal", "[quest]") {
	CHECK(titlesOf("{ words = 'm', needs = { state = 1 } }, { words = 'm', needs = { state = 1 } }") == Titles{"m", "m"});
	CHECK(
		titlesOf("{ words = 'm' }, { words = 'm' }, { words = 'm', wears = { { id = 200 } } }")
		== Titles{"m [otherwise]", "m [otherwise]", "m [wears garlic necklace]"}
	);
}

TEST_CASE("order_of_the_rows_does_not_count", "[quest]") {
	const Titles needs
		= titlesOf("{ words = 'm', needs = { ring = 2, state = 1 } }, { words = 'm', needs = { state = 1, ring = 2 } }, { words = 'm' }");
	CHECK(needs == Titles{"m [state = 1, ring = 2]", "m [state = 1, ring = 2]", "m [otherwise]"});
	const Titles items = titlesOf(
		"{ words = 'm', has = { { id = 201 }, { id = 200 } } }, { words = 'm', has = { { id = 200 }, { id = 201 } } }, { words = 'm' }"
	);
	CHECK(items == Titles{"m [has garlic necklace, has wood]", "m [has garlic necklace, has wood]", "m [otherwise]"});
}

TEST_CASE("otherwise_stands_anywhere", "[quest]") {
	CHECK(
		titlesOf("{ words = 'm', level = 5 }, { words = 'm' }, { words = 'm', premium = true }")
		== Titles{"m [level 5]", "m [otherwise]", "m [premium]"}
	);
}

TEST_CASE("each_row_counts_once", "[quest]") {
	CHECK(
		titlesOf("{ words = 'm', has = { { id = 201 }, { id = 201 } } }, { words = 'm', has = { { id = 201 } } }")
		== Titles{"m [has wood]", "m [otherwise]"}
	);
}

TEST_CASE("long_differences_are_cut", "[quest]") {
	CHECK(
		titlesOf("{ words = 'm', needs = { state = 1, ring = 2 }, level = 5 }, { words = 'm' }")
		== Titles{"m [state = 1, ring = 2, ...]", "m [otherwise]"}
	);
	// Cut, the first two would be equal.
	CHECK(
		titlesOf(
			"{ words = 'm', needs = { state = 1, ring = 2 }, level = 5 }, "
			"{ words = 'm', needs = { state = 1, ring = 2 }, premium = true }, { words = 'm' }"
		)
		== Titles{"m [state = 1, ring = 2, level 5]", "m [state = 1, ring = 2, premium]", "m [otherwise]"}
	);
}

TEST_CASE("items_with_one_name", "[quest]") {
	CHECK(
		titlesOf("{ words = 'm', has = { { id = 8453 } } }, { words = 'm', has = { { id = 8225 } } }")
		== Titles{"m [has blood crystal (8453)]", "m [has blood crystal (8225)]"}
	);
	CHECK(
		titlesOf("{ words = 'm', has = { { id = 202, key = 5 } } }, { words = 'm', has = { { id = 202, key = 6 } } }")
		== Titles{"m [has key (key 5)]", "m [has key (key 6)]"}
	);
}
