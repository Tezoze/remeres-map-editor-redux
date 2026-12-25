#include "rendering/core/map_view_math.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace {

	constexpr int TILE = 1000;

	/// The tile in the middle of a square canvas, as "From the map" asks for it.
	int middleTile(int start, int size, double scale, double zoom) {
		MainMapViewport viewport;
		viewport.view_scroll_x = start;
		viewport.view_scroll_y = start;
		viewport.scale_factor = scale;
		viewport.zoom = zoom;
		int x = 0;
		int y = 0;
		MainMapViewMath::ScreenToMap(size / 2, size / 2, viewport, &x, &y);
		CHECK(x == y);
		return x;
	}

} // namespace

TEST_CASE("middle_offset_values", "[map_view_middle]") {
	CHECK(MainMapViewMath::MiddleOffset(500, 1, 0.5) == 125);
	CHECK(MainMapViewMath::MiddleOffset(501, 1, 2) == 500);
	CHECK(MainMapViewMath::MiddleOffset(501, 1.25, 2) == 624);
}

TEST_CASE("middle_is_the_tile_that_was_asked_for", "[map_view_middle]") {
	const int size = GENERATE(500, 501);
	const double scale = GENERATE(1.0, 1.25, 1.5, 2.0);
	const double zoom = GENERATE(0.5, 1.0, 2.0, 3.0, 16.0);
	CAPTURE(size, scale, zoom);
	CHECK(middleTile(TILE * TILE_SIZE - MainMapViewMath::MiddleOffset(size, scale, zoom), size, scale, zoom) == TILE);
}

TEST_CASE("middle_stays_when_the_height_changes", "[map_view_middle]") {
	const double scale = GENERATE(1.0, 1.25, 1.5, 2.0);
	const double zoom = GENERATE(0.5, 1.0, 2.0, 3.0, 16.0);
	CAPTURE(scale, zoom);
	const int high = MainMapViewMath::MiddleOffset(864, scale, zoom);
	const int low = MainMapViewMath::MiddleOffset(827, scale, zoom);
	const int start = TILE * TILE_SIZE - high;
	CHECK(middleTile(start + high - low, 827, scale, zoom) == TILE);
	CHECK(middleTile(start, 864, scale, zoom) == TILE);
}
