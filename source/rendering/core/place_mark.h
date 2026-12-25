//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_RENDERING_CORE_PLACE_MARK_H_
#define RME_RENDERING_CORE_PLACE_MARK_H_

#include "map/position.h"
#include "rendering/core/map_view_math.h"

#include <algorithm>
#include <optional>

namespace rme::rendering {

	/// The square around a marked tile, in DIP.
	struct PlaceMarkRect {
		float x = 0;
		float y = 0;
		float size = 0;
		bool operator==(const PlaceMarkRect&) const = default;
	};

	/// Nothing on another floor and outside the view. A tile smaller than `smallest` gets a frame of that size around its middle.
	[[nodiscard]] inline std::optional<PlaceMarkRect>
	PlaceMarkFrame(const Position& place, const MainMapViewport& viewport, float smallest) {
		if (place.z != viewport.floor) {
			return std::nullopt;
		}
		double tile_x = 0;
		double tile_y = 0;
		MainMapViewMath::MapTileToScreenDIP(place.x, place.y, place.z, viewport, &tile_x, &tile_y);
		const double tile_size = TILE_SIZE / (viewport.zoom * viewport.scale_factor);
		const double size = std::max<double>(tile_size, smallest);
		const double x = tile_x + (tile_size - size) / 2;
		const double y = tile_y + (tile_size - size) / 2;
		const bool visible = x + size > 0 && y + size > 0 && x < viewport.pixel_width / viewport.scale_factor
			&& y < viewport.pixel_height / viewport.scale_factor;
		return visible ? std::optional(PlaceMarkRect{.x = float(x), .y = float(y), .size = float(size)}) : std::nullopt;
	}

} // namespace rme::rendering

#endif // RME_RENDERING_CORE_PLACE_MARK_H_
