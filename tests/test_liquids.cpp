#include "game/liquids.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

TEST_CASE("server_liquids", "[liquids]") {
	struct Row {
		uint16_t number;
		std::string_view name;
		uint8_t pattern;
	};
	constexpr std::array expected{
		Row{0, "None", 0},
		Row{1, "Water", 1},
		Row{2, "Wine", 7},
		Row{3, "Beer", 3},
		Row{4, "Mud", 3},
		Row{5, "Blood", 2},
		Row{6, "Slime", 4},
		Row{7, "Oil", 3},
		Row{8, "Urine", 5},
		Row{9, "Milk", 6},
		Row{10, "Manafluid", 7},
		Row{11, "Lifefluid", 2},
		Row{12, "Lemonade", 5},
	};
	const auto liquids = LiquidsOf(MapDialect::TfsRust);
	REQUIRE(liquids.size() == expected.size());
	for (const Row& row : expected) {
		INFO(row.name);
		const auto liquid = std::ranges::find(liquids, row.number, &Liquid::number);
		REQUIRE(liquid != liquids.end());
		CHECK(liquid->name == row.name);
		CHECK(liquid->sprite_pattern == row.pattern);
		CHECK(LiquidPattern(row.number, MapDialect::TfsRust) == row.pattern);
	}
}

TEST_CASE("numbers_the_server_does_not_know_are_drawn_empty", "[liquids]") {
	for (const uint16_t number : {13, 14, 18, 255, 1000}) {
		CHECK(LiquidPattern(number, MapDialect::TfsRust) == 0);
	}
}

TEST_CASE("standard_liquids_are_unchanged", "[liquids]") {
	// The pattern of every number from 0 to 50, as standard maps were always drawn.
	constexpr std::array<uint8_t, 51> expected{0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7, 0, 1,
											   2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2};
	for (uint16_t number = 0; number < expected.size(); ++number) {
		INFO(number);
		CHECK(LiquidPattern(number, MapDialect::Standard) == expected[number]);
	}

	constexpr std::array<uint16_t, 23> order{0, 1, 9, 2, 10, 26, 3, 43, 19, 11, 27, 35, 4, 12, 28, 21, 5, 13, 14, 6, 7, 15, 8};
	const auto liquids = LiquidsOf(MapDialect::Standard);
	CHECK(std::ranges::equal(liquids, order, {}, &Liquid::number));
	CHECK(liquids[2].name == "Water (Alternative)");
	CHECK(liquids[13].name == "Slime (Alternative)");
	CHECK(liquids[18].name == "Coconut Milk");
}
