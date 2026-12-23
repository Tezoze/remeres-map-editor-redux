#ifndef RME_GAME_LIQUIDS_H_
#define RME_GAME_LIQUIDS_H_

#include "map/map_version_id.h"

#include <cstdint>
#include <span>
#include <string_view>

// What a vial holds or a pool is made of. The number is the count of the item on the map.
struct Liquid {
	uint16_t number;
	std::string_view name;
	uint8_t sprite_pattern;
};

// The same in both tables.
inline constexpr uint16_t kNoLiquid = 0;
inline constexpr uint16_t kWater = 1;

/// All liquids in the order the windows list them. The first one is "None".
[[nodiscard]] std::span<const Liquid> LiquidsOf(MapDialect dialect) noexcept;

/// The picture of the eight in the sprite, which is its colour.
[[nodiscard]] uint8_t LiquidPattern(uint16_t number, MapDialect dialect) noexcept;

#endif // RME_GAME_LIQUIDS_H_
