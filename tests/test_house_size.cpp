#include "io/house_size.h"

#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <optional>

TEST_CASE("untouched_house_keeps_its_size", "[house_size]") {
	CHECK(HouseSizeToWrite(687, 565, 565) == 687);
	CHECK(HouseSizeToWrite(0, 4, 4) == 0);
	CHECK(HouseSizeToWrite(84, 0, 0) == 84);
}

TEST_CASE("size_follows_added_and_removed_tiles", "[house_size]") {
	CHECK(HouseSizeToWrite(687, 565, 560) == 682);
	CHECK(HouseSizeToWrite(687, 565, 566) == 688);
	CHECK(HouseSizeToWrite(3, 10, 1) == 1);
	constexpr int32_t largest = std::numeric_limits<int32_t>::max();
	CHECK(HouseSizeToWrite(largest, 1, 2) == largest);
}

TEST_CASE("new_house_counts_its_tiles", "[house_size]") {
	CHECK(HouseSizeToWrite(std::nullopt, 0, 12) == 12);
	CHECK(HouseSizeToWrite(std::nullopt, 0, 0) == 0);
}
