#include "quest/lua_reader.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using namespace rme::quest;

namespace {

	LuaValue parsed(std::string_view source) {
		const auto tokens = ReadLuaTokens(source);
		REQUIRE(tokens);
		size_t at = 0;
		const auto value = ReadLuaValue(*tokens, at, source);
		if (!value) {
			FAIL(value.error().message);
		}
		CHECK((*tokens)[at].kind == LuaToken::Kind::End);
		return *value;
	}

	ReadError failed(std::string_view source) {
		const auto tokens = ReadLuaTokens(source);
		if (!tokens) {
			return tokens.error();
		}
		size_t at = 0;
		const auto value = ReadLuaValue(*tokens, at, source);
		REQUIRE_FALSE(value);
		return value.error();
	}

	template <typename T>
	const T& as(const LuaValue* value) {
		REQUIRE(value);
		REQUIRE(std::holds_alternative<T>(value->data));
		return std::get<T>(value->data);
	}

	std::string cut(std::string_view source, const LuaValue* value) {
		REQUIRE(value);
		return std::string(source.substr(value->place.begin, value->place.end - value->place.begin));
	}

} // namespace

TEST_CASE("reads_plain_values", "[lua]") {
	const LuaValue table = parsed(R"({ a = 1, ["b"] = "x", [1232] = true, 0x10, -5, 1.5, off = nil; last = false, })");
	CHECK(as<int64_t>(table.find("a")) == 1);
	CHECK(as<std::string>(table.find("b")) == "x");
	CHECK(as<bool>(table.find(1232)));
	CHECK(as<int64_t>(table.find(1)) == 16);
	CHECK(as<int64_t>(table.find(2)) == -5);
	CHECK(as<double>(table.find(3)) == 1.5);
	CHECK(as<std::monostate>(table.find("off")) == std::monostate{});
	CHECK_FALSE(as<bool>(table.find("last")));
	CHECK(table.find("missing") == nullptr);
	CHECK(table.find(4) == nullptr);

	CHECK(as<int64_t>(parsed("{ 09 }").find(1)) == 9);
	CHECK(as<double>(parsed("{ 1e3 }").find(1)) == 1000.0);

	const LuaValue number = parsed("7");
	CHECK(number.find("a") == nullptr);
}

TEST_CASE("reads_escapes", "[lua]") {
	CHECK(as<std::string>(parsed("{ \"a\\n\\\"\\65\\x41\\z  \n  b\" }").find(1)) == "a\n\"AAb");
	CHECK(as<std::string>(parsed("{ 'x' }").find(1)) == "x");
	CHECK(as<std::string>(parsed("{ [[\n]] }").find(1)).empty());
	CHECK(as<std::string>(parsed("{ [[\r\na\r\nb]] }").find(1)) == "a\nb");
	CHECK(as<std::string>(parsed("{ [==[a]]b]==] }").find(1)) == "a]]b");
	CHECK(as<std::string>(parsed("{ '\\u{48}\\u{E9}' }").find(1)) == "H\xC3\xA9");
	CHECK(as<std::string>(parsed("{ 'one\\\ntwo' }").find(1)) == "one\ntwo");
}

TEST_CASE("skips_comments", "[lua]") {
	const std::string source = "{ a = 1, -- x }\n"
							   "--[[ } \n ]] b = 2,\n"
							   "--[==[ ]] \n\n ]==] c = 3 }";
	const LuaValue table = parsed(source);
	CHECK(as<int64_t>(table.find("a")) == 1);
	CHECK(as<int64_t>(table.find("b")) == 2);
	CHECK(as<int64_t>(table.find("c")) == 3);
	CHECK(table.find("a")->place.line == 1);
	CHECK(table.find("b")->place.line == 3);
	CHECK(table.find("c")->place.line == 6);
}

TEST_CASE("keeps_code", "[lua]") {
	const LuaValue table = parsed(
		"{ a = f({1}, function() if x then return 1 end end), b = 2, "
		"c = function(x) for i = 1, 2 do repeat x = { i } until x end return x, 1 end, "
		"d = 10 * 60, e = -x, f = name, g = \"a\" .. b, h = not (x and y).z:w \"s\" { 1 }, i = #t, [KEY] = 5 }"
	);
	CHECK(as<LuaCode>(table.find("a")).source == "f({1}, function() if x then return 1 end end)");
	CHECK(as<int64_t>(table.find("b")) == 2);
	CHECK(as<LuaCode>(table.find("c")).source == "function(x) for i = 1, 2 do repeat x = { i } until x end return x, 1 end");
	CHECK(as<LuaCode>(table.find("d")).source == "10 * 60");
	CHECK(as<LuaCode>(table.find("e")).source == "-x");
	CHECK(as<LuaCode>(table.find("f")).source == "name");
	CHECK(as<LuaCode>(table.find("g")).source == "\"a\" .. b");
	CHECK(as<LuaCode>(table.find("h")).source == "not (x and y).z:w \"s\" { 1 }");
	CHECK(as<LuaCode>(table.find("i")).source == "#t");

	// A key that is code is kept as code and never taken for a name.
	CHECK(table.find("KEY") == nullptr);
	const LuaField& last = std::get<std::vector<LuaField>>(table.data).back();
	REQUIRE(std::holds_alternative<LuaCode>(last.key));
	CHECK(std::get<LuaCode>(last.key).source == "KEY");
}

TEST_CASE("one_value_ends_where_the_next_statement_begins", "[lua]") {
	const std::string source = "f(1).x + 2 local y = 3";
	const auto tokens = ReadLuaTokens(source);
	REQUIRE(tokens);
	size_t at = 0;
	const auto value = ReadLuaValue(*tokens, at, source);
	REQUIRE(value);
	CHECK(std::get<LuaCode>(value->data).source == "f(1).x + 2");
	CHECK((*tokens)[at].text == "local");
}

TEST_CASE("knows_places", "[lua]") {
	for (const std::string_view newline : {"\n", "\r\n"}) {
		std::string source = "return {";
		for (const std::string_view line : {"\ta = {", "\t\t'x',", "\t},", "\tb = -5,", "}"}) {
			source.append(newline).append(line);
		}
		const auto tokens = ReadLuaTokens(source);
		REQUIRE(tokens);
		size_t at = 1;
		const auto table = ReadLuaValue(*tokens, at, source);
		REQUIRE(table);
		CHECK(table->place.line == 1);
		CHECK(cut(source, table->find("a")).starts_with("{"));
		CHECK(cut(source, table->find("a")).ends_with("}"));
		CHECK(cut(source, table->find("a")->find(1)) == "'x'");
		CHECK(table->find("a")->place.line == 2);
		CHECK(table->find("a")->find(1)->place.line == 3);
		CHECK(cut(source, table->find("b")) == "-5");
		CHECK(table->find("b")->place.line == 5);
	}
}

TEST_CASE("skips_byte_order_mark", "[lua]") {
	const std::string source = "\xEF\xBB\xBF{ a = 7 }";
	const LuaValue table = parsed(source);
	CHECK(table.place.begin == 3);
	CHECK(cut(source, table.find("a")) == "7");
}

TEST_CASE("reports_errors", "[lua]") {
	CHECK(failed("{\n a = \"x\n}").line == 2);
	CHECK(failed("{\n a = \"x").line == 2);
	CHECK(failed("{ a = 1,\n\n b = {\n 1,\n").line == 3);
	CHECK(failed("{ a = 1,\n").line == 1);
	CHECK(failed("{\n\n --[[ x\n\n").line == 3);
	CHECK(failed("{\n [==[ x ]]\n\n").line == 2);
	CHECK(failed("{\n a = f(1,\n 2 }").line == 2);
	CHECK(failed("{\n a = function() if x then end\n}").line == 2);
	CHECK(failed("{\n a = 1\n b = 2 }").line == 3);
	CHECK(failed("{\n a = = 2 }").line == 2);
	CHECK(failed("{\n a = 12abc }").line == 2);
	CHECK(failed("{\n a = '\\q' }").line == 2);
	CHECK(failed("{\n a = $ }").line == 2);
	CHECK_FALSE(failed("").message.empty());
}

TEST_CASE("very_deep_table_is_an_error", "[lua]") {
	CHECK_FALSE(failed(std::string(100'000, '{')).message.empty());
	CHECK_FALSE(failed("{ a = " + std::string(100'000, '(')).message.empty());
	const std::string deep = std::string(150, '{') + std::string(150, '}');
	CHECK(std::holds_alternative<std::vector<LuaField>>(parsed(deep).data));
}

TEST_CASE("comments_are_found", "[lua]") {
	const auto comments = ReadLuaComments("-- one\r\nreturn { a = '-- none', --[[ two\nlines ]] b = 1 } --[=[x]=]\n--[three");
	REQUIRE(comments);
	REQUIRE(comments->size() == 4);
	CHECK((*comments)[0].text == "-- one");
	CHECK_FALSE((*comments)[0].is_block);
	CHECK((*comments)[1].text == "--[[ two\nlines ]]");
	CHECK((*comments)[1].is_block);
	CHECK((*comments)[1].place.line == 2);
	CHECK((*comments)[2].is_block);
	CHECK((*comments)[3].text == "--[three");
	CHECK_FALSE((*comments)[3].is_block);
	CHECK((*comments)[3].place.line == 4);
	CHECK_FALSE(ReadLuaComments("--[[ x"));
}
