//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_LUA_STATEMENTS_H_
#define RME_QUEST_LUA_STATEMENTS_H_

#include "quest/lua_reader.h"

#include <optional>

// The statements of a Lua file as a tree. Expressions stay ranges of tokens; nothing is ever run.
namespace rme::quest {

	/// Tokens [begin, end) of a file.
	struct TokenRange {
		size_t begin = 0;
		size_t end = 0;
	};

	struct LuaStatement;

	struct LuaArm {
		/// From "if", "elseif" or "else" to the next of them. For a function or loop: all of it.
		TokenRange range;
		/// Empty for "else", and for everything but "if".
		std::optional<TokenRange> condition;
		std::vector<LuaStatement> body;
	};

	struct LuaStatement {
		/// Loop also stands for a plain "do" block. Other: break, goto and labels.
		enum class Kind : uint8_t { Local, Assign, Call, If, Function, Loop, Return, Other };
		Kind kind = Kind::Other;
		TokenRange range;
		/// Left of the "=", or the name of a function.
		std::vector<TokenRange> names;
		/// Right of the "=", the call, or what is returned.
		std::vector<TokenRange> values;
		/// One for each arm of an "if", one with the body of a function or loop.
		std::vector<LuaArm> arms;
	};

	/// `range` must not be empty.
	[[nodiscard]] SourcePlace PlaceOf(std::span<const LuaToken> tokens, const TokenRange& range);

	[[nodiscard]] std::expected<std::vector<LuaStatement>, ReadError>
	ReadLuaStatements(std::span<const LuaToken> tokens, std::string_view source);

	struct LuaFile {
		std::string text;
		std::vector<LuaToken> tokens;
		std::vector<LuaStatement> statements;
	};
	[[nodiscard]] std::expected<LuaFile, ReadError> ReadLuaFile(std::string text);

} // namespace rme::quest

#endif // RME_QUEST_LUA_STATEMENTS_H_
