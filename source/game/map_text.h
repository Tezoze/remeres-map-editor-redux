#ifndef RME_GAME_MAP_TEXT_H_
#define RME_GAME_MAP_TEXT_H_

#include "map/map_version_id.h"

#include <expected>
#include <optional>
#include <string>
#include <string_view>

// Texts on a map are bytes. TFS-RUST reads each byte as one Latin-1 character, the other servers read UTF-8.

/// A byte that is no UTF-8 becomes U+FFFD.
[[nodiscard]] std::u32string DecodeMapText(std::string_view bytes, MapDialect dialect);

/// The error is the first character that does not fit.
[[nodiscard]] std::expected<std::string, char32_t> EncodeMapText(std::u32string_view text, MapDialect dialect);

/// The text as the windows show it.
[[nodiscard]] std::string MapTextToUtf8(std::string_view bytes, MapDialect dialect);
/// Same, into an existing string, for code that runs every frame.
void MapTextToUtf8(std::string_view bytes, MapDialect dialect, std::string& utf8);

/// The bytes to store after an edit, or nothing when the user left the text as it was shown.
[[nodiscard]] std::expected<std::optional<std::string>, char32_t>
EditedMapText(std::string_view shown_utf8, std::string_view edited_utf8, MapDialect dialect);

/// What to tell the user about a character that does not fit.
[[nodiscard]] std::string MapTextRefusal(char32_t character);
/// Same, when the user may already look at something else than the item.
[[nodiscard]] std::string MapTextRefusal(char32_t character, std::string_view item);

[[nodiscard]] bool IsUtf8(std::string_view bytes);

#endif // RME_GAME_MAP_TEXT_H_
