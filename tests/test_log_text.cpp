#include "quest/log_text.h"

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;

TEST_CASE("names_in_a_text", "[log_text]") {
	using Names = std::vector<std::string_view>;
	CHECK(NamesInLogText("{a} of 3, {b}{b}") == Names{"a", "b", "b"});
	CHECK(NamesInLogText("a } b").empty());
	CHECK(NamesInLogText("").empty());
	CHECK(NamesInLogText("{}") == Names{""});
	CHECK(NamesInLogText("{a{b}") == Names{"a{b"});
	CHECK(NamesInLogText("{ a }") == Names{" a "});
	CHECK(NamesInLogText("{a}b}") == Names{"a"});
	CHECK(NamesInLogText("{a} {b") == Names{"a"});
}

TEST_CASE("open_brace", "[log_text]") {
	CHECK(HasOpenBrace("{a} {b"));
	CHECK(HasOpenBrace("{"));
	CHECK_FALSE(HasOpenBrace("}"));
	CHECK_FALSE(HasOpenBrace("{a}"));
	CHECK_FALSE(HasOpenBrace(""));
}

TEST_CASE("longest_number_for_each_name", "[log_text]") {
	CHECK(LongestLogText("{a}x{a}") == "2147483647x2147483647");
	CHECK(LongestLogText("x{a") == "x2147483647");
	CHECK(LongestLogText("plain } text") == "plain } text");
}

TEST_CASE("values_for_names", "[log_text]") {
	const auto fill = [](std::string_view text) {
		return FilledLogText(text, [](std::string_view name) -> std::optional<int64_t> {
			return name == "a" ? std::optional<int64_t>(2) : name == "c" ? std::optional<int64_t>(-1) : std::nullopt;
		});
	};
	CHECK(fill("{a} of 3, {b}{c}") == "2 of 3, 00");
	CHECK(fill("nothing") == "nothing");
}

TEST_CASE("renames_only_the_name", "[log_text]") {
	CHECK(WithNameInLogText("a {a} {ab} {a}", "a", "bird") == "a {bird} {ab} {bird}");
	CHECK(WithNameInLogText("{a} {a", "a", "bird") == "{bird} {a");
	CHECK(WithNameInLogText("\xC3\xA4{a}\xC3\xA4", "a", "\xC3\xB6") == "\xC3\xA4{\xC3\xB6}\xC3\xA4");
	CHECK(WithNameInLogText("} {b}", "a", "c") == "} {b}");
}
