//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_LUA_READER_H_
#define RME_QUEST_LUA_READER_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Reads Lua as text. Nothing is ever run.
namespace rme::quest {

	/// Bytes [begin, end) of a file, and the line where they begin.
	struct SourcePlace {
		uint32_t begin = 0;
		uint32_t end = 0;
		uint32_t line = 1;
	};

	struct ReadError {
		std::string message;
		uint32_t line = 1;
		/// The field that is empty, 0 or not there, by its name in the format. Never a name that the user gave to a number.
		/// Empty for another mistake.
		std::string unfilled = {};
		/// The field that is wrong, by its name in the format, when `line` is that of the whole part.
		std::string field = {};
	};

	struct LuaToken {
		enum class Kind : uint8_t { Name, Number, Text, Symbol, End };
		Kind kind = Kind::End;
		/// As written; of a text without its quotes and escapes.
		std::string text;
		SourcePlace place;
	};

	struct LuaComment {
		/// As written, with its dashes.
		std::string text;
		SourcePlace place;
		/// `--[[ ... ]]`, not `-- ...` to the end of the line.
		bool is_block = false;
	};
	[[nodiscard]] std::expected<std::vector<LuaComment>, ReadError> ReadLuaComments(std::string_view source);

	/// Ends with one token of kind End.
	[[nodiscard]] std::expected<std::vector<LuaToken>, ReadError> ReadLuaTokens(std::string_view source);

	/// A name or symbol with that text, not a quoted text.
	[[nodiscard]] bool IsCode(const LuaToken& token, std::string_view text);
	/// What closes the bracket or block that this token opens, or empty when it opens none.
	[[nodiscard]] std::string_view CloserOf(const LuaToken& token);
	/// Whether it is a word of the language that cannot be a name.
	[[nodiscard]] bool IsLuaKeyword(std::string_view word);
	/// Whether the tokens from `at` are these names, numbers and symbols.
	[[nodiscard]] bool Follows(std::span<const LuaToken> tokens, size_t at, std::initializer_list<std::string_view> texts);
	/// The value of a whole number.
	[[nodiscard]] std::optional<int64_t> IntegerOf(const LuaToken& token);

	/// Anything that is not a plain value, as written.
	struct LuaCode {
		std::string source;
	};

	struct LuaField;

	struct LuaValue {
		/// monostate is nil.
		std::variant<std::monostate, bool, int64_t, double, std::string, LuaCode, std::vector<LuaField>> data;
		SourcePlace place;

		/// The field of a table, or nullptr. Of two with the same key Lua keeps the last one.
		[[nodiscard]] const LuaValue* find(std::string_view key) const;
		[[nodiscard]] const LuaValue* find(int64_t key) const;
	};

	struct LuaField {
		/// Entries without a key count from 1.
		std::variant<int64_t, std::string, LuaCode> key;
		LuaValue value;
	};

	/// Reads one expression at tokens[at] and moves `at` behind it.
	[[nodiscard]] std::expected<LuaValue, ReadError> ReadLuaValue(std::span<const LuaToken> tokens, size_t& at, std::string_view source);

} // namespace rme::quest

#endif // RME_QUEST_LUA_READER_H_
