//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_PLACES_H_
#define RME_QUEST_QUEST_PLACES_H_

#include "map/position.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <numeric>
#include <string>
#include <utility>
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

	/// "100, 101, 7"
	[[nodiscard]] inline std::string PositionText(const Position& at) {
		return std::format("{}, {}, {}", at.x, at.y, at.z);
	}

	/// Same floor, one of the eight tiles around.
	[[nodiscard]] inline bool Touches(const Position& a, const Position& b) {
		return a != b && a.z == b.z && std::abs(a.x - b.x) <= 1 && std::abs(a.y - b.y) <= 1;
	}

	/// Indexes into QuestPlaces::doors, the nearest first. Doors on other floors come after all of the same floor.
	[[nodiscard]] inline std::vector<uint32_t> DoorsByDistance(const QuestPlaces& places, const Position& from) {
		std::vector<uint32_t> order(places.doors.size());
		std::ranges::iota(order, 0U);
		std::ranges::stable_sort(order, {}, [&](uint32_t door) {
			const Position& at = places.doors[door].at;
			return std::pair(std::abs(at.z - from.z), std::max(std::abs(at.x - from.x), std::abs(at.y - from.y)));
		});
		return order;
	}

} // namespace rme::quest

#endif // RME_QUEST_QUEST_PLACES_H_
