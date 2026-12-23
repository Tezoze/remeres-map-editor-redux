//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_HOUSE_SIZE_H_
#define RME_IO_HOUSE_SIZE_H_

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>

/// The size of a house in the file of a TFS-RUST map. It sets the rent and is not the number of tiles, so it only follows
/// the tiles that were added or removed.
[[nodiscard]] constexpr int32_t HouseSizeToWrite(std::optional<int32_t> file_size, int32_t tiles_at_load, int32_t tiles_now) noexcept {
	if (!file_size) {
		return tiles_now;
	}
	if (tiles_now == tiles_at_load) {
		return *file_size;
	}
	const int64_t size = int64_t{*file_size} + tiles_now - tiles_at_load;
	return static_cast<int32_t>(std::clamp<int64_t>(size, 1, std::numeric_limits<int32_t>::max()));
}

#endif // RME_IO_HOUSE_SIZE_H_
