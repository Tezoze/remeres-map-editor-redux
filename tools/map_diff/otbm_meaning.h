#ifndef RME_TOOLS_MAP_DIFF_OTBM_MEANING_H_
#define RME_TOOLS_MAP_DIFF_OTBM_MEANING_H_

#include "difference.h"

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace rme::map_diff {

	// Reads two uncompressed OTBM files and reports every difference in meaning.
	// The error names the map and the place in the file. docs/build/map-diff.md lists what does not count as a difference.
	[[nodiscard]] std::expected<std::vector<Difference>, std::string>
	CompareOtbm(std::span<const uint8_t> before, std::span<const uint8_t> after);

} // namespace rme::map_diff

#endif
