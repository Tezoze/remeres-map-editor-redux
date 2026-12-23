#ifndef RME_TOOLS_MAP_DIFF_MAP_XML_MEANING_H_
#define RME_TOOLS_MAP_DIFF_MAP_XML_MEANING_H_

#include "difference.h"

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace rme::map_diff {

	// Both report every element, attribute, comment and text, also those nobody knows.
	[[nodiscard]] std::expected<std::vector<Difference>, std::string> CompareSpawnXml(std::string_view before, std::string_view after);
	[[nodiscard]] std::expected<std::vector<Difference>, std::string> CompareHouseXml(std::string_view before, std::string_view after);

} // namespace rme::map_diff

#endif
