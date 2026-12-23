#include "rendering/utilities/tile_describer.h"
#include "game/creature.h"
#include "game/item.h"
#include "game/server_numbers.h"
#include "game/spawn.h"
#include "map/tile.h"
#include <algorithm>
#include <format>

namespace {

	/// Such as "Valkyrie x2, 600 s, radius 50". Empty when neither spawns nor creatures are shown.
	std::string DescribeSpawnHome(const Spawn& spawn, bool show_spawns, bool show_creatures) {
		std::string text;
		if (const SpawnEntry* first = show_creatures ? FirstCreature(spawn.getEntries()) : nullptr) {
			const auto time_of = [](const SpawnEntry& entry) { return entry.spawntime.value_or(DEFAULT_SPAWN_TIME); };
			int shortest = time_of(*first);
			int longest = shortest;
			for (const SpawnEntry& entry : spawn.getEntries()) {
				if (entry.kind != SpawnEntry::Kind::Raw) {
					shortest = std::min(shortest, time_of(entry));
					longest = std::max(longest, time_of(entry));
				}
			}
			text = std::format("{}, {}", spawn.getLabel(), shortest);
			if (longest != shortest) {
				text += std::format(" to {}", longest);
			}
			text += " s";
		} else if (show_spawns) {
			text = "Spawn";
		}
		if (const auto radius = spawn.getRadius(); show_spawns && radius) {
			text += std::format(", radius {}", *radius);
		}
		return text;
	}

} // namespace

std::string TileDescriber::GetDescription(Tile* tile, bool showSpawns, bool showCreatures, MapDialect dialect) {
	if (!tile) {
		return "Nothing";
	}

	if (tile->spawn && dialect == MapDialect::TfsRust) {
		if (std::string text = DescribeSpawnHome(*tile->spawn, showSpawns, showCreatures); !text.empty()) {
			return text;
		}
	} else if (tile->spawn && showSpawns) {
		return std::format("Spawn radius: {}", tile->spawn->getSize());
	}

	if (tile->creature && showCreatures) {
		return std::format("{} \"{}\" spawntime: {}",
			tile->creature->isNpc() ? "NPC" : "Monster",
			tile->creature->getName(),
			tile->creature->getSpawnTime());
	}

	if (Item* item = tile->getTopItem()) {
		std::string ss = std::format("Item \"{}\" id:{} cid:{}",
			item->getName(),
			item->getID(),
			item->getClientID());

		if (item->getUniqueID()) {
			ss += std::format(" uid:{}", item->getUniqueID());
		}
		if (item->getActionID()) {
			ss += std::format(" aid:{}", item->getActionID());
		}
		if (dialect == MapDialect::TfsRust) {
			if (const std::string numbers = DescribeServerNumbers(ServerNumbersOf(*item)); !numbers.empty()) {
				ss += " " + numbers;
			}
		}
		if (item->hasWeight()) {
			ss += std::format(" weight: {:.2f}", item->getWeight());
		}
		return ss;
	}

	return "Nothing";
}
