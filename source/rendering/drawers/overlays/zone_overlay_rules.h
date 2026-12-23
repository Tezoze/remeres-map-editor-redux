//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_RENDERING_DRAWERS_OVERLAYS_ZONE_OVERLAY_RULES_H_
#define RME_RENDERING_DRAWERS_OVERLAYS_ZONE_OVERLAY_RULES_H_

#include "rendering/indicators/zone_flags.h"

#include <cstdint>

namespace rme::rendering {

	// One byte per tile: which zones are drawn on it.
	inline constexpr uint8_t ZONE_MASK_PZ = 1u << 0;
	inline constexpr uint8_t ZONE_MASK_NOPVP = 1u << 1;
	inline constexpr uint8_t ZONE_MASK_NOLOGOUT = 1u << 2;
	inline constexpr uint8_t ZONE_MASK_PVPZONE = 1u << 3;
	inline constexpr uint8_t ZONE_MASK_REFRESH = 1u << 4;
	inline constexpr uint8_t ZONE_MASK_SPECIAL = ZONE_MASK_PZ | ZONE_MASK_NOPVP | ZONE_MASK_NOLOGOUT | ZONE_MASK_PVPZONE;

	// The tile flags of a map file. zone_overlay_drawer.cpp checks them against map/tile.h.
	inline constexpr uint32_t MAP_FLAG_PZ = 1;
	inline constexpr uint32_t MAP_FLAG_NOPVP = 4;
	inline constexpr uint32_t MAP_FLAG_NOLOGOUT = 8;
	inline constexpr uint32_t MAP_FLAG_PVPZONE = 16;
	inline constexpr uint32_t MAP_FLAG_REFRESH = 32;

	[[nodiscard]] constexpr uint8_t ZoneMaskOf(uint32_t map_flags, bool show_special, bool show_refresh) noexcept {
		uint32_t mask = 0;
		if (show_special) {
			mask |= (map_flags & MAP_FLAG_PZ) ? ZONE_MASK_PZ : 0u;
			mask |= (map_flags & MAP_FLAG_NOPVP) ? ZONE_MASK_NOPVP : 0u;
			mask |= (map_flags & MAP_FLAG_NOLOGOUT) ? ZONE_MASK_NOLOGOUT : 0u;
			mask |= (map_flags & MAP_FLAG_PVPZONE) ? ZONE_MASK_PVPZONE : 0u;
		}
		if (show_refresh && (map_flags & MAP_FLAG_REFRESH)) {
			mask |= ZONE_MASK_REFRESH;
		}
		return static_cast<uint8_t>(mask);
	}

	[[nodiscard]] constexpr uint32_t OverlayBits(uint8_t mask) noexcept {
		uint32_t bits = 0;
		bits |= (mask & ZONE_MASK_PZ) ? ZONE_FLAG_PZ : 0u;
		bits |= (mask & ZONE_MASK_NOPVP) ? ZONE_FLAG_NOPVP : 0u;
		bits |= (mask & ZONE_MASK_NOLOGOUT) ? ZONE_FLAG_NOLOGOUT : 0u;
		bits |= (mask & ZONE_MASK_PVPZONE) ? ZONE_FLAG_PVPZONE : 0u;
		bits |= (mask & ZONE_MASK_REFRESH) ? ZONE_FLAG_REFRESH : 0u;
		return bits;
	}

	/// The four special zones share one outline. Refresh tiles have their own: many zones lie inside a large refresh area,
	/// and their outline would vanish there.
	[[nodiscard]] constexpr uint32_t BorderBits(uint8_t mask, uint8_t north, uint8_t south, uint8_t west, uint8_t east) noexcept {
		const auto ends_at = [mask](uint8_t neighbour) {
			const bool special_ends = (mask & ZONE_MASK_SPECIAL) && !(neighbour & ZONE_MASK_SPECIAL);
			const bool refresh_ends = (mask & ZONE_MASK_REFRESH) && !(neighbour & ZONE_MASK_REFRESH);
			return special_ends || refresh_ends;
		};
		uint32_t bits = 0;
		bits |= ends_at(north) ? ZONE_FLAG_ZONE_BORDER_N : 0u;
		bits |= ends_at(south) ? ZONE_FLAG_ZONE_BORDER_S : 0u;
		bits |= ends_at(west) ? ZONE_FLAG_ZONE_BORDER_W : 0u;
		bits |= ends_at(east) ? ZONE_FLAG_ZONE_BORDER_E : 0u;
		return bits;
	}

} // namespace rme::rendering

#endif
