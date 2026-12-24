//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "quest/map_quest_places.h"

#include "game/item.h"
#include "game/server_numbers.h"
#include "game/spawn.h"
#include "map/map.h"
#include "map/tile.h"

namespace rme::quest {

	QuestPlaces FindQuestPlaces(Map& map) {
		QuestPlaces places;
		for (const Position& centre : map.spawns) {
			const Tile* tile = map.getTile(centre);
			if (!tile || !tile->spawn) {
				continue;
			}
			for (const SpawnEntry& entry : tile->spawn->getEntries()) {
				if (entry.kind == SpawnEntry::Kind::Npc) {
					places.npcs.push_back({.name = entry.name, .at = centre + Position(entry.dx, entry.dy, entry.dz.value_or(0))});
				}
			}
		}
		const auto look = [&places](const Map&, const Tile* tile, const Item* item, long long) {
			const Position at = tile->getPosition();
			if (const uint16_t action_id = item->getActionID(); action_id != 0) {
				places.marked.push_back({.action_id = action_id, .item = item->getID(), .at = at});
			}
			const ServerNumbers numbers = ServerNumbersOf(*item);
			if (const uint16_t number = numbers[ServerNumber::QuestNumber].value_or(0); number != 0) {
				places.doors.push_back({.number = number, .value = numbers[ServerNumber::QuestValue].value_or(0), .at = at});
			}
		};
		foreach_ItemOnMap(map, look, false);
		return places;
	}

} // namespace rme::quest
