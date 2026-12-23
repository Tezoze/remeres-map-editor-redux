#ifndef RME_TOOLS_MAP_DIFF_DIFFERENCE_H_
#define RME_TOOLS_MAP_DIFF_DIFFERENCE_H_

#include <cstdint>
#include <string>
#include <string_view>

namespace rme::map_diff {

	enum class DiffKind : uint8_t {
		Header,
		Tile,
		Flags,
		HouseId,
		Order,
		Item,
		Attribute,
		Contents,
		Town,
		Waypoint,
		Spawn,
		SpawnEntry,
		House
	};

	// What `before` or `after` says when that side has nothing. Values taken from a file are numbers or quoted.
	inline constexpr std::string_view kNone = "(none)";

	// For DiffKind::Attribute, `where` ends with ", " and the name of the attribute.
	struct Difference {
		DiffKind kind;
		std::string where;
		std::string before;
		std::string after;
	};

	// Quotes a text. Everything but printable ASCII becomes \xNN, so different texts always look different.
	[[nodiscard]] std::string Quoted(std::string_view text);

} // namespace rme::map_diff

#endif
