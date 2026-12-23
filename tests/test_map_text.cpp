#include "game/map_text.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <optional>
#include <string>
#include <string_view>

using enum MapDialect;

TEST_CASE("latin1_round_trip", "[map_text]") {
	std::string bytes;
	for (int byte = 0; byte < 256; ++byte) {
		bytes.push_back(static_cast<char>(byte));
	}
	const std::u32string text = DecodeMapText(bytes, TfsRust);
	REQUIRE(text.size() == 256);
	for (char32_t byte = 0; byte < 256; ++byte) {
		CHECK(text[byte] == byte);
	}
	CHECK(EncodeMapText(text, TfsRust) == bytes);

	// Also through the UTF-8 of a text box.
	const auto written = EditedMapText("", MapTextToUtf8(bytes, TfsRust), TfsRust);
	REQUIRE(written);
	CHECK(*written == bytes);
}

TEST_CASE("rejects_euro_sign", "[map_text]") {
	const auto encoded = EncodeMapText(U"5 €", TfsRust);
	REQUIRE_FALSE(encoded);
	CHECK(encoded.error() == U'€');

	const auto edited = EditedMapText("5", "5 \xE2\x82\xAC", TfsRust);
	REQUIRE_FALSE(edited);
	CHECK(edited.error() == U'€');
	CHECK(MapTextRefusal(edited.error()) == "The server cannot store the character \"\xE2\x82\xAC\" (U+20AC) in a text.");
}

TEST_CASE("unchanged_text_is_not_rewritten", "[map_text]") {
	const auto dialect = GENERATE(TfsRust, Standard);
	const std::string shown = "R\xC3\xA9sum\xC3\xA9";
	const auto same = EditedMapText(shown, shown, dialect);
	REQUIRE(same);
	CHECK_FALSE(same->has_value());

	const auto changed = EditedMapText(shown, shown + "!", dialect);
	REQUIRE(changed);
	CHECK(*changed == (dialect == TfsRust ? "R\xE9sum\xE9!" : shown + "!"));

	const auto cleared = EditedMapText(shown, "", dialect);
	REQUIRE(cleared);
	CHECK(*cleared == "");
}

TEST_CASE("standard_text_is_utf8", "[map_text]") {
	const std::string text = "a \xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80";
	CHECK(DecodeMapText(text, Standard) == U"a é € \U0001F600");
	CHECK(EncodeMapText(DecodeMapText(text, Standard), Standard) == text);
	CHECK(MapTextToUtf8(text, Standard) == text);
	CHECK(EncodeMapText(U"\xD800", Standard) == std::unexpected(U'\xD800'));
}

TEST_CASE("broken_utf8_shows_a_replacement_for_each_bad_byte", "[map_text]") {
	CHECK(DecodeMapText("caf\xE9!", Standard) == U"caf�!");
	CHECK(DecodeMapText("\xE2\x82", Standard) == U"��");
	CHECK(DecodeMapText("\xC0\xAF", Standard) == U"��"); // longer than needed
	CHECK(DecodeMapText("\xED\xA0\x80", Standard) == U"���"); // half of a pair
	CHECK(DecodeMapText("\xF4\x90\x80\x80", Standard) == U"����"); // above U+10FFFF
}

TEST_CASE("only_whole_utf8_is_utf8", "[map_text]") {
	CHECK(IsUtf8(""));
	CHECK(IsUtf8("S\xC3\xA3o \xE2\x82\xAC"));
	// A replacement character that stands in the text is fine.
	CHECK(IsUtf8("\xEF\xBF\xBD"));
	CHECK_FALSE(IsUtf8("S\xE3o"));
	CHECK_FALSE(IsUtf8("cut off \xC3"));
	CHECK_FALSE(IsUtf8("\xC0\x80"));
}

TEST_CASE("refusal_names_the_item_that_keeps_its_text", "[map_text]") {
	const std::string message = MapTextRefusal(U'\u20AC', "2819 (parchment)");
	CHECK(message.starts_with(MapTextRefusal(U'\u20AC')));
	CHECK(message.contains("2819 (parchment)"));
	CHECK(message.contains("keeps its old text"));
}
