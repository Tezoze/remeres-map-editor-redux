//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_PLACE_CHECKS_H_
#define RME_QUEST_QUEST_PLACE_CHECKS_H_

#include "quest/quest_checks.h"

#include <cstdint>
#include <functional>
#include <vector>

// Compares the places that quest files name with a map.
namespace rme::quest {

	/// What stands on one tile.
	struct TileThings {
		bool ground = false;
		/// Nobody can walk there.
		bool blocked = false;
		/// With the ground, without what is inside other things.
		std::vector<uint32_t> items;
	};
	using LookAt = std::function<TileThings(const Position&)>;

	[[nodiscard]] std::vector<Finding> CheckPlaces(const QuestBook& book, const LookAt& look, const ItemName& item_name);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_PLACE_CHECKS_H_
