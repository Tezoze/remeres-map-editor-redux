//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_LUA_CODE_H_
#define RME_QUEST_LUA_CODE_H_

#include "quest/lua_statements.h"
#include "quest/server_files.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What can be said about Lua code without running it: names of plain numbers, and quest values it has to do with.
namespace rme::quest {

	/// The names that stand for one plain number in the whole file.
	using NamedNumbers = std::map<std::string, int64_t, std::less<>>;

	/// Each `local NAME = 8200` at the top of the file whose name gets a value nowhere else.
	[[nodiscard]] NamedNumbers FindNamedNumbers(const LuaFile& lua);

	/// `, V)` at `at`, when V is a plain number or the name of one.
	[[nodiscard]] std::optional<int64_t> LastArgument(std::span<const LuaToken> tokens, size_t at, const NamedNumbers& names = {});

	/// A call of setStorageValue on a player.
	struct StoredValue {
		SourcePlace place;
		/// Without a number: it is computed.
		std::optional<uint32_t> number;
		std::optional<int64_t> value;
	};
	[[nodiscard]] std::vector<StoredValue> FindStoredValues(const LuaFile& lua, const NamedNumbers& names);

	/// Whether a piece of the file reads or sets a quest value, or names something that a statement makes with one.
	/// The answers of an NPC are no such statement: they hold everything it says.
	[[nodiscard]] bool HidesQuestValue(const LuaFile& lua, const SourcePlace& piece);

	/// Every whole number from 1 on that stands in the text, also when it is no valid Lua.
	[[nodiscard]] std::set<uint32_t> WholeNumbersIn(std::string_view source);

	/// Whether it may set a quest number that nobody can name.
	[[nodiscard]] bool MaySetAnyNumber(const Unread& unread);
	/// Such a number is one of the whole numbers of the file, so each of them may be set at `where`.
	void AddPossibleSets(std::span<const LuaToken> tokens, const SourceRef& where, std::vector<UnreadSet>& to);
	/// The same for a file with a mistake, if it has to do with quest values at all.
	void AddPossibleSets(const FileProblem& problem, std::string_view source, std::vector<UnreadSet>& to);

} // namespace rme::quest

#endif // RME_QUEST_LUA_CODE_H_
