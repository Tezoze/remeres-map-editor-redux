//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_PLACES_H_
#define RME_QUEST_QUEST_PLACES_H_

#include "map/position.h"

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace rme::quest {

	/// What a map has to do with quests.
	struct QuestPlaces {
		struct Npc {
			std::string name;
			Position at;
		};
		/// An item with an action id, such as a chest.
		struct Marked {
			uint32_t action_id = 0;
			uint32_t item = 0;
			Position at;
		};
		/// A door that opens when a quest number has a value.
		struct Door {
			uint32_t number = 0;
			int64_t value = 0;
			Position at;
		};
		std::vector<Npc> npcs;
		std::vector<Marked> marked;
		std::vector<Door> doors;
	};

	/// Same floor, one of the eight tiles around.
	[[nodiscard]] inline bool Touches(const Position& a, const Position& b) {
		return a != b && a.z == b.z && std::abs(a.x - b.x) <= 1 && std::abs(a.y - b.y) <= 1;
	}

} // namespace rme::quest

#endif // RME_QUEST_QUEST_PLACES_H_
