#include "difference.h"

#include <format>
#include <iterator>

namespace rme::map_diff {

	std::string Quoted(std::string_view text) {
		std::string quoted = "\"";
		for (const char character : text) {
			const auto byte = static_cast<uint8_t>(character);
			if (byte < 0x20 || byte > 0x7E || character == '"' || character == '\\') {
				std::format_to(std::back_inserter(quoted), "\\x{:02X}", byte);
			} else {
				quoted += character;
			}
		}
		return quoted += '"';
	}

} // namespace rme::map_diff
