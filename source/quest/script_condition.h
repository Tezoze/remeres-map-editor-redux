//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SCRIPT_CONDITION_H_
#define RME_QUEST_SCRIPT_CONDITION_H_

#include "quest/lua_statements.h"
#include "quest/quest_scripts.h"

#include <optional>
#include <span>
#include <vector>

// Reads the condition of an "if" in a script of the server.
namespace rme::quest {

	/// What must be true for an arm of a script to run.
	struct ScriptCondition {
		std::vector<NumberTest> needs;
		std::vector<ChestItem> needs_items;
		std::vector<uint32_t> targets;
		/// Item and action ids the used item must have.
		std::vector<uint32_t> item_ids;
		std::vector<uint32_t> action_ids;
		std::optional<int> x, y, z;
		/// Where the place comes from: "toPosition", "fromPosition", or both.
		bool of_target = false;
		bool of_start = false;
		/// A quest value is part of it.
		bool asks_number = false;
		/// The number of a quest value is computed.
		bool computed_number = false;
		bool certain = true;
		bool separable = true;

		/// Both must hold.
		void add(const ScriptCondition& other);
		[[nodiscard]] std::optional<Position> position() const;
		/// Holds for every player who uses an item, such as "isPlayer()".
		[[nodiscard]] bool alwaysTrue() const;
		/// Both can never hold at once.
		[[nodiscard]] bool excludes(const ScriptCondition& other) const;
		/// The opposite, or nothing when that is more than one test of a quest value.
		[[nodiscard]] std::optional<NumberTest> opposite() const;
	};

	[[nodiscard]] ScriptCondition ReadScriptCondition(std::span<const LuaToken> tokens);

} // namespace rme::quest

#endif // RME_QUEST_SCRIPT_CONDITION_H_
