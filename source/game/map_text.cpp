#include "game/map_text.h"

#include <cstdint>
#include <format>

namespace {
	constexpr char32_t kReplacement = U'�';

	constexpr bool IsCharacter(char32_t character) {
		return character <= 0x10FFFF && (character < 0xD800 || character > 0xDFFF);
	}

	/// Takes the first character off the text. A byte that starts none is taken alone.
	char32_t TakeUtf8(std::string_view& text) {
		const auto lead = static_cast<uint8_t>(text.front());
		const size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x06 ? 2 : (lead >> 4) == 0x0E ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
		const auto bad_byte = [&] {
			text.remove_prefix(1);
			return kReplacement;
		};
		if (length == 0 || length > text.size()) {
			return bad_byte();
		}

		char32_t character = length == 1 ? lead : lead & (0x7F >> length);
		for (size_t i = 1; i < length; ++i) {
			const auto byte = static_cast<uint8_t>(text[i]);
			if ((byte & 0xC0) != 0x80) {
				return bad_byte();
			}
			character = (character << 6) | (byte & 0x3F);
		}
		// The smallest character that needs so many bytes.
		constexpr char32_t kSmallest[] = {0, 0, 0x80, 0x800, 0x10000};
		if (character < kSmallest[length] || !IsCharacter(character)) {
			return bad_byte();
		}
		text.remove_prefix(length);
		return character;
	}

	void AppendUtf8(std::string& out, char32_t character) {
		const auto tail = [character](int shift) { return static_cast<char>(0x80 | ((character >> shift) & 0x3F)); };
		if (character < 0x80) {
			out += static_cast<char>(character);
		} else if (character < 0x800) {
			out += static_cast<char>(0xC0 | (character >> 6));
			out += tail(0);
		} else if (character < 0x10000) {
			out += static_cast<char>(0xE0 | (character >> 12));
			out += tail(6);
			out += tail(0);
		} else {
			out += static_cast<char>(0xF0 | (character >> 18));
			out += tail(12);
			out += tail(6);
			out += tail(0);
		}
	}

	template <typename Use>
	void ForEachCharacter(std::string_view bytes, MapDialect dialect, Use use) {
		if (dialect == MapDialect::TfsRust) {
			for (const char byte : bytes) {
				use(static_cast<char32_t>(static_cast<uint8_t>(byte)));
			}
			return;
		}
		while (!bytes.empty()) {
			use(TakeUtf8(bytes));
		}
	}
} // namespace

std::u32string DecodeMapText(std::string_view bytes, MapDialect dialect) {
	std::u32string text;
	text.reserve(bytes.size());
	ForEachCharacter(bytes, dialect, [&text](char32_t character) { text += character; });
	return text;
}

std::expected<std::string, char32_t> EncodeMapText(std::u32string_view text, MapDialect dialect) {
	std::string bytes;
	bytes.reserve(text.size());
	for (const char32_t character : text) {
		if (dialect == MapDialect::TfsRust) {
			if (character > 0xFF) {
				return std::unexpected(character);
			}
			bytes += static_cast<char>(character);
		} else {
			if (!IsCharacter(character)) {
				return std::unexpected(character);
			}
			AppendUtf8(bytes, character);
		}
	}
	return bytes;
}

void MapTextToUtf8(std::string_view bytes, MapDialect dialect, std::string& utf8) {
	utf8.clear();
	ForEachCharacter(bytes, dialect, [&utf8](char32_t character) { AppendUtf8(utf8, character); });
}

std::string MapTextToUtf8(std::string_view bytes, MapDialect dialect) {
	std::string utf8;
	MapTextToUtf8(bytes, dialect, utf8);
	return utf8;
}

std::expected<std::optional<std::string>, char32_t>
EditedMapText(std::string_view shown_utf8, std::string_view edited_utf8, MapDialect dialect) {
	if (edited_utf8 == shown_utf8) {
		return std::nullopt;
	}
	return EncodeMapText(DecodeMapText(edited_utf8, MapDialect::Standard), dialect);
}

std::string MapTextRefusal(char32_t character) {
	std::string shown;
	AppendUtf8(shown, character);
	return std::format("The server cannot store the character \"{}\" (U+{:04X}) in a text.", shown, static_cast<uint32_t>(character));
}

std::string MapTextRefusal(char32_t character, std::string_view item) {
	return std::format("{}\n\nItem {} keeps its old text.", MapTextRefusal(character), item);
}

bool IsUtf8(std::string_view bytes) {
	while (!bytes.empty()) {
		const size_t size_before = bytes.size();
		// A real U+FFFD takes three bytes.
		if (TakeUtf8(bytes) == kReplacement && size_before - bytes.size() == 1) {
			return false;
		}
	}
	return true;
}
