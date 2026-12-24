//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_WALK_H_
#define RME_QUEST_QUEST_WALK_H_

#include "quest/quest_moves.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <set>
#include <stop_token>
#include <utility>
#include <vector>

// Lets a pretend player walk through a quest, to find the order of its steps and which ones can be reached.
namespace rme::quest {

	struct WalkedMove : Move {
		/// The steps that were possible before it.
		std::vector<uint32_t> possible;
	};

	struct Walk {
		Given given;
		std::vector<WalkedMove> moves;
		/// How many moves at the start are those of the first walk.
		size_t same_as_first = 0;
	};

	/// What a walk leaves out, to see where another way leads.
	struct Avoid {
		std::set<uint32_t> steps;
		/// A step with these results of its chances.
		std::set<std::pair<uint32_t, std::vector<int64_t>>> results;
		auto operator<=>(const Avoid&) const = default;
	};

	struct QuestWalks {
		std::vector<Walk> walks;
		/// Steps no walk reaches. Steps with a computed value are not among them.
		std::vector<uint32_t> not_reached;
		/// False: the search stopped early, so a step may be reachable all the same.
		bool complete = true;
	};

	[[nodiscard]] Walk WalkOnce(MoveFinder& finder, const Quest& quest, const Given& given, const Avoid& avoid, std::stop_token stop);
	[[nodiscard]] QuestWalks WalkQuest(const QuestBook& book, const Quest& quest, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_WALK_H_
