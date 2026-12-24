//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_SCRIPTS_H_
#define RME_QUEST_QUEST_SCRIPTS_H_

#include "map/position.h"
#include "quest/compare.h"
#include "quest/server_files.h"

#include <cstdint>
#include <optional>
#include <set>
#include <stop_token>
#include <utility>
#include <vector>

// Quest chests, and what the other scripts of a TFS-RUST server do with quest values.
namespace rme::quest {

	struct ChestItem {
		uint32_t item = 0;
		int64_t count = 1;
	};

	struct ScriptChest {
		uint32_t action_id = 0;
		/// The quest number it sets.
		uint32_t number = 0;
		/// The main item first, then what is inside it.
		std::vector<ChestItem> items;
		std::optional<Position> at;
		SourceRef where;
		bool certain = true;
	};

	struct NumberTest {
		uint32_t number = 0;
		Compare compare = Compare::Equal;
		int64_t value = 0;
		bool operator==(const NumberTest&) const = default;
	};

	struct ScriptTrigger {
		enum class Kind : uint8_t { ItemId, ActionId, UniqueId, Other };
		Kind kind = Kind::Other;
		uint32_t id = 0;
		/// Someone steps on it, instead of using it.
		bool step_on = false;
	};

	/// A quest number and its new value. Without a value: the script computes it.
	using NumberAssignment = std::pair<uint32_t, std::optional<int64_t>>;

	/// One arm of a script that reads or sets a quest value.
	struct ScriptBranch {
		SourceRef where;
		std::vector<ScriptTrigger> triggers;
		std::optional<Position> at;
		/// Items the item is used on.
		std::vector<uint32_t> targets;
		std::vector<NumberTest> needs;
		std::vector<ChestItem> needs_items;
		std::vector<NumberAssignment> sets;
		std::vector<ChestItem> gives;
		std::vector<ChestItem> takes;
		/// False: a condition could not be read.
		bool certain = true;
		/// False: it joins no numbers.
		bool separable = true;
	};

	struct ScriptSet {
		std::vector<ServerFile> files;
		std::vector<ScriptChest> chests;
		std::vector<ScriptBranch> branches;
		/// Quest values whose number is computed, and code after a condition nobody can read.
		std::vector<Unread> unreadable;
		std::vector<FileProblem> problems;
		/// Numbers that a script with a computed number may set.
		std::vector<UnreadSet> unread_sets;
		/// Every action id a script names with a plain number, whether it has to do with a quest value or not.
		std::set<uint32_t> action_ids;
	};

	[[nodiscard]] ScriptSet ReadScripts(const ServerFiles& files, const ReadFile& read, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_SCRIPTS_H_
