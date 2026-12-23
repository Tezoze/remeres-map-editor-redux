//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_OTBM_KEPT_VALUES_H_
#define RME_IO_OTBM_KEPT_VALUES_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "io/otbm/otbm_types.h"

// The bytes an item of a TFS-RUST map keeps because the editor has no place for them; see Item::getRawTail.

/// The length of the attributes that only some kinds of items have a place for.
[[nodiscard]] constexpr std::optional<size_t> LengthOfSpecialValue(uint8_t attribute) noexcept {
	switch (attribute) {
		case OTBM_ATTR_COUNT:
		case OTBM_ATTR_HOUSEDOORID:
			return 1;
		case OTBM_ATTR_DEPOT_ID:
			return 2;
		case OTBM_ATTR_TELE_DEST:
			return 5;
		default:
			return std::nullopt;
	}
}

/// Leaves out the special values for which `leaves_out` is true. Everything from the first other attribute on stays.
template <typename LeavesOut>
[[nodiscard]] std::vector<uint8_t> KeptValuesWithout(std::span<const uint8_t> kept, LeavesOut leaves_out) {
	std::vector<uint8_t> rest;
	while (!kept.empty()) {
		const auto length = LengthOfSpecialValue(kept.front());
		if (!length || kept.size() < 1 + *length) {
			rest.insert(rest.end(), kept.begin(), kept.end());
			break;
		}
		const auto value = kept.first(1 + *length);
		if (!leaves_out(value.front())) {
			rest.insert(rest.end(), value.begin(), value.end());
		}
		kept = kept.subspan(value.size());
	}
	return rest;
}

#endif // RME_IO_OTBM_KEPT_VALUES_H_
