#include "quest/lua_statements.h"

#include <catch2/catch_test_macros.hpp>

#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;

namespace {

	/// A file with its tokens, and a short text for each statement to compare with.
	struct Read {
		std::string source;
		std::vector<LuaToken> tokens;
		std::vector<LuaStatement> statements;

		explicit Read(std::string text) : source(std::move(text)) {
			auto all = ReadLuaTokens(source);
			REQUIRE(all);
			tokens = std::move(*all);
			auto parts = ReadLuaStatements(tokens, source);
			if (!parts) {
				FAIL(std::format("line {}: {}", parts.error().line, parts.error().message));
			}
			statements = std::move(*parts);
		}

		[[nodiscard]] std::string cut(const TokenRange& range) const {
			const SourcePlace place = PlaceOf(tokens, range);
			return source.substr(place.begin, place.end - place.begin);
		}
	};

	uint32_t errorLine(std::string_view source) {
		const auto tokens = ReadLuaTokens(source);
		REQUIRE(tokens);
		const auto statements = ReadLuaStatements(*tokens, source);
		REQUIRE_FALSE(statements);
		return statements.error().line;
	}

	using Kind = LuaStatement::Kind;

} // namespace

TEST_CASE("reads_statements", "[lua]") {
	const Read file(
		"local a <const>, b = 1, { 2 }\n"
		"local c\n"
		"x.y[1], z = f(1), 2;\n"
		"npc:register()\n"
		"goto done\n"
		"::done::\n"
		"return a, b"
	);
	REQUIRE(file.statements.size() == 7);
	CHECK(file.statements[0].kind == Kind::Local);
	REQUIRE(file.statements[0].names.size() == 2);
	CHECK(file.cut(file.statements[0].names[1]) == "b");
	CHECK(file.cut(file.statements[0].values[1]) == "{ 2 }");
	CHECK(file.statements[1].values.empty());
	CHECK(file.statements[2].kind == Kind::Assign);
	CHECK(file.cut(file.statements[2].names[0]) == "x.y[1]");
	CHECK(file.cut(file.statements[2].values[0]) == "f(1)");
	CHECK(file.statements[3].kind == Kind::Call);
	CHECK(file.cut(file.statements[3].values[0]) == "npc:register()");
	CHECK(file.statements[4].kind == Kind::Other);
	CHECK(file.statements[5].kind == Kind::Other);
	CHECK(file.statements[6].kind == Kind::Return);
	CHECK(file.statements[6].values.size() == 2);
	CHECK(PlaceOf(file.tokens, file.statements[3].range).line == 4);
}

TEST_CASE("reads_the_arms_of_an_if", "[lua]") {
	const Read file("if a and f(function() return 1 end) then x() elseif b then else y() z() end w()");
	REQUIRE(file.statements.size() == 2);
	const LuaStatement& branch = file.statements[0];
	CHECK(branch.kind == Kind::If);
	REQUIRE(branch.arms.size() == 3);
	CHECK(file.cut(*branch.arms[0].condition) == "a and f(function() return 1 end)");
	CHECK(branch.arms[0].body.size() == 1);
	CHECK(file.cut(*branch.arms[1].condition) == "b");
	CHECK(branch.arms[1].body.empty());
	CHECK_FALSE(branch.arms[2].condition);
	CHECK(branch.arms[2].body.size() == 2);
	CHECK(file.cut(branch.arms[1].range) == "elseif b then");
	CHECK(file.cut(branch.arms[2].range) == "else y() z()");
}

TEST_CASE("reads_functions_and_loops", "[lua]") {
	const Read file(
		"function action.onUse(player, ...) if x then return true end return end\n"
		"local function g() end\n"
		"for i, v in ipairs(t) do a() break end\n"
		"for i = 1, 2 do b() end\n"
		"while x do c() end\n"
		"repeat d() until x == 1\n"
		"do e() end"
	);
	REQUIRE(file.statements.size() == 7);
	CHECK(file.statements[0].kind == Kind::Function);
	CHECK(file.cut(file.statements[0].names[0]) == "action.onUse");
	CHECK(file.statements[0].arms[0].body.size() == 2);
	CHECK(file.cut(file.statements[0].arms[0].range) == file.cut(file.statements[0].range));
	CHECK(file.statements[1].kind == Kind::Function);
	CHECK(file.cut(file.statements[1].names[0]) == "g");
	for (size_t i = 2; i < 7; ++i) {
		CHECK(file.statements[i].kind == Kind::Loop);
		REQUIRE(file.statements[i].arms.size() == 1);
		CHECK_FALSE(file.statements[i].arms[0].body.empty());
	}
	CHECK(file.cut(file.statements[5].range) == "repeat d() until x == 1");
}

TEST_CASE("names_the_line_of_a_broken_statement", "[lua]") {
	CHECK(errorLine("a()\nif x then\n b()\n") == 2);
	CHECK(errorLine("a()\nfunction x()\n if y then\n end\n") == 2);
	CHECK(errorLine("a()\nend\n") == 2);
	CHECK(errorLine("a()\n\nx = = 1\n") == 3);
	CHECK(errorLine("a()\nx\ny()\n") == 2);
	CHECK(errorLine("repeat a()\nend") == 2);
	std::string deep;
	for (int i = 0; i < 100'000; ++i) {
		deep += "do ";
	}
	CHECK(errorLine(deep) == 1);
}
