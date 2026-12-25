#include "rendering/core/place_mark.h"

#include <catch2/catch_test_macros.hpp>

#include <optional>

using rme::rendering::PlaceMarkFrame;
using rme::rendering::PlaceMarkRect;

namespace {

	constexpr float SMALLEST = 16;

	MainMapViewport view() {
		MainMapViewport viewport;
		viewport.view_scroll_x = 3200;
		viewport.view_scroll_y = 3200;
		viewport.pixel_width = 800;
		viewport.pixel_height = 600;
		viewport.floor = 7;
		return viewport;
	}

	std::optional<PlaceMarkRect> frame(const Position& place, const MainMapViewport& viewport = view()) {
		return PlaceMarkFrame(place, viewport, SMALLEST);
	}

} // namespace

TEST_CASE("frame_is_the_tile", "[place_mark]") {
	CHECK(frame({101, 102, 7}) == PlaceMarkRect{.x = 32, .y = 64, .size = 32});
}

TEST_CASE("upper_floors_are_shifted", "[place_mark]") {
	MainMapViewport viewport = view();
	viewport.floor = 5;
	CHECK(frame({105, 106, 5}, viewport) == PlaceMarkRect{.x = 96, .y = 128, .size = 32});
}

TEST_CASE("zoomed_out_it_keeps_its_size", "[place_mark]") {
	MainMapViewport viewport = view();
	viewport.zoom = 16;
	CHECK(frame({101, 102, 7}, viewport) == PlaceMarkRect{.x = -5, .y = -3, .size = 16});
}

TEST_CASE("high_dpi_is_in_dip", "[place_mark]") {
	MainMapViewport viewport = view();
	viewport.scale_factor = 2;
	CHECK(frame({101, 102, 7}, viewport) == PlaceMarkRect{.x = 16, .y = 32, .size = 16});
	// The view is 400 wide then.
	CHECK_FALSE(frame({125, 102, 7}, viewport));
}

TEST_CASE("other_floor_has_none", "[place_mark]") {
	MainMapViewport viewport = view();
	viewport.floor = 6;
	CHECK_FALSE(frame({101, 102, 7}, viewport));
}

TEST_CASE("outside_the_view_has_none", "[place_mark]") {
	CHECK_FALSE(frame({99, 102, 7}));
	CHECK_FALSE(frame({101, 99, 7}));
	CHECK_FALSE(frame({125, 102, 7}));
	CHECK_FALSE(frame({101, 119, 7}));
}

TEST_CASE("partly_in_the_view_counts", "[place_mark]") {
	MainMapViewport viewport = view();
	viewport.view_scroll_x = 3210;
	CHECK(frame({100, 102, 7}, viewport) == PlaceMarkRect{.x = -10, .y = 64, .size = 32});
}
