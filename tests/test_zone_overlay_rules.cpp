#include "rendering/drawers/overlays/zone_overlay_rules.h"

#include <catch2/catch_test_macros.hpp>

using namespace rme::rendering;

namespace {
	constexpr uint8_t kPz = 1;
	constexpr uint8_t kNoPvp = 2;
	constexpr uint8_t kRefresh = 16;

	constexpr uint32_t kBorderN = ZONE_FLAG_ZONE_BORDER_N;
	constexpr uint32_t kBorderS = ZONE_FLAG_ZONE_BORDER_S;
	constexpr uint32_t kBorderW = ZONE_FLAG_ZONE_BORDER_W;
	constexpr uint32_t kBorderE = ZONE_FLAG_ZONE_BORDER_E;
	constexpr uint32_t kAllBorders = kBorderN | kBorderS | kBorderW | kBorderE;
} // namespace

TEST_CASE("zone_mask_follows_the_two_switches", "[zone_overlay]") {
	CHECK(ZoneMaskOf(33, true, true) == 17);
	CHECK(ZoneMaskOf(33, false, true) == 16);
	CHECK(ZoneMaskOf(33, true, false) == 1);
	CHECK(ZoneMaskOf(33, false, false) == 0);
	CHECK(ZoneMaskOf(40, true, false) == 4);
	CHECK(ZoneMaskOf(4 | 8 | 16, true, true) == (2 | 4 | 8));
	// Flag 2 is unused in the map format and has no colour.
	CHECK(ZoneMaskOf(2, true, true) == 0);
}

TEST_CASE("overlay_bits_name_every_zone_of_the_mask", "[zone_overlay]") {
	CHECK(OverlayBits(0) == 0);
	CHECK(OverlayBits(kPz) == ZONE_FLAG_PZ);
	CHECK(OverlayBits(2) == ZONE_FLAG_NOPVP);
	CHECK(OverlayBits(4) == ZONE_FLAG_NOLOGOUT);
	CHECK(OverlayBits(8) == ZONE_FLAG_PVPZONE);
	CHECK(OverlayBits(kRefresh) == ZONE_FLAG_REFRESH);
	CHECK(OverlayBits(kPz | kRefresh) == (ZONE_FLAG_PZ | ZONE_FLAG_REFRESH));
}

TEST_CASE("refresh_bit_is_free", "[zone_overlay]") {
	constexpr uint32_t others = ZONE_FLAG_BLOCKING | ZONE_FLAG_SPAWN | ZONE_FLAG_PZ | ZONE_FLAG_NOPVP | ZONE_FLAG_NOLOGOUT
		| ZONE_FLAG_PVPZONE | ZONE_FLAG_BLOCK_BORDER_N | ZONE_FLAG_BLOCK_BORDER_S | ZONE_FLAG_BLOCK_BORDER_W | ZONE_FLAG_BLOCK_BORDER_E
		| kAllBorders | ZONE_FLAG_SPAWN_BORDER_N | ZONE_FLAG_SPAWN_BORDER_S | ZONE_FLAG_SPAWN_BORDER_W | ZONE_FLAG_SPAWN_BORDER_E
		| ZONE_FLAG_CLUSTER_BADGE | ZONE_FLAG_MULTIPLICATIVE | ZONE_FLAG_HIGHLIGHT_ITEMS | ZONE_FLAG_BORDER_PASS | ZONE_FLAG_HOUSE
		| ZONE_FLAG_ITEM_BLOCKING | ZONE_FLAG_HOUSE_GROUND | ZONE_FLAG_INDICATOR_MASK;
	CHECK((ZONE_FLAG_REFRESH & others) == 0);

	const auto halves = PackZoneFlagsHalves(ZONE_FLAG_REFRESH | ZONE_FLAG_PZ);
	CHECK(UnpackZoneFlagsHalves(halves.lo, halves.hi) == (ZONE_FLAG_REFRESH | ZONE_FLAG_PZ));
}

TEST_CASE("pz_border_stays_next_to_refresh", "[zone_overlay]") {
	CHECK(BorderBits(kPz, kRefresh, kPz, kPz, kPz) == kBorderN);
	CHECK(BorderBits(kPz, kPz, kRefresh, kPz, kPz) == kBorderS);
	CHECK(BorderBits(kPz, kPz, kPz, kRefresh, kPz) == kBorderW);
	CHECK(BorderBits(kPz, kPz, kPz, kPz, kRefresh) == kBorderE);
	CHECK(BorderBits(kPz, kRefresh, kRefresh, kRefresh, kRefresh) == kAllBorders);
	CHECK(BorderBits(kPz | kRefresh, kRefresh, kPz | kRefresh, kPz | kRefresh, kPz | kRefresh) == kBorderN);
}

TEST_CASE("refresh_has_no_border_inside", "[zone_overlay]") {
	CHECK(BorderBits(kRefresh, kRefresh, kRefresh, kRefresh, kRefresh) == 0);
	CHECK(BorderBits(kRefresh, kRefresh | kPz, kRefresh, kRefresh, kRefresh) == 0);
	CHECK(BorderBits(kRefresh, kPz, kRefresh, kRefresh, kRefresh) == kBorderN);
	CHECK(BorderBits(kRefresh, 0, 0, 0, 0) == kAllBorders);
}

TEST_CASE("the_four_old_zones_still_share_one_border", "[zone_overlay]") {
	CHECK(BorderBits(kPz, kNoPvp, kNoPvp, kNoPvp, kNoPvp) == 0);
	CHECK(BorderBits(0, 0, 0, 0, 0) == 0);
}
