//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_MAP_QUEST_PLACES_H_
#define RME_QUEST_MAP_QUEST_PLACES_H_

#include "quest/quest_place_checks.h"
#include "quest/quest_places.h"

class Map;

namespace rme::quest {

	/// Looks at every tile. Changes nothing: a map can only be walked through when it is not const.
	[[nodiscard]] QuestPlaces FindQuestPlaces(Map& map);
	/// Nothing for a place without a tile.
	[[nodiscard]] TileThings LookAtTile(const Map& map, const Position& at);

} // namespace rme::quest

#endif // RME_QUEST_MAP_QUEST_PLACES_H_
