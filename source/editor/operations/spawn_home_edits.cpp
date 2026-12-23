//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "editor/operations/spawn_home_edits.h"

#include "app/settings.h"
#include "game/creature.h"
#include "game/spawn.h"
#include "map/map.h"
#include "map/tile.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>

namespace SpawnHomeEdits {

	namespace {

		/// The map keeps a list of its spawns, and looks at the tile to find what to add or take away.
		template <typename Edit>
		void EditOnMap(Map& map, Tile& tile, Edit edit) {
			if (tile.spawn) {
				map.removeSpawn(&tile);
			}
			edit();
			if (tile.spawn) {
				map.addSpawn(&tile);
			}
			tile.modify();
		}

	} // namespace

	int SpawnRadiusRange::clamp(int radius) const noexcept {
		return std::clamp(radius, min, max);
	}

	SpawnRadiusRange RadiusRangeFor(const BaseMap& map) noexcept {
		if (map.isTfsRust()) {
			return {.min = 0, .max = std::numeric_limits<uint16_t>::max()};
		}
		return {.min = 1, .max = std::max(1, g_settings.getInteger(Config::MAX_SPAWN_RADIUS))};
	}

	int NewSpawnRadius(const BaseMap& map) noexcept {
		return RadiusRangeFor(map).clamp(g_settings.getInteger(Config::CURRENT_SPAWN_RADIUS));
	}

	SpawnEntry MakeEntry(std::string name, bool is_npc, int spawntime, int direction) {
		SpawnEntry entry{.name = std::move(name), .dz = 0, .spawntime = spawntime};
		if (is_npc) {
			entry.kind = SpawnEntry::Kind::Npc;
			entry.direction = direction;
		}
		return entry;
	}

	void AddEntry(Tile& tile, SpawnEntry entry, int radius) {
		if (!tile.spawn) {
			tile.spawn = std::make_unique<Spawn>(radius);
		}
		std::vector<SpawnEntry> entries = tile.spawn->getEntries();
		entries.push_back(std::move(entry));
		tile.spawn->setEntries(std::move(entries));
	}

	void RemoveEntry(Tile& tile, size_t index) {
		if (!tile.spawn || index >= tile.spawn->getEntries().size()) {
			return;
		}
		std::vector<SpawnEntry> entries = tile.spawn->getEntries();
		entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(index));
		if (entries.empty()) {
			tile.spawn.reset();
		} else {
			tile.spawn->setEntries(std::move(entries));
		}
	}

	void RemoveLastEntry(Tile& tile) {
		if (!tile.spawn) {
			return;
		}
		const auto& entries = tile.spawn->getEntries();
		if (entries.empty()) {
			tile.spawn.reset();
			return;
		}
		const auto is_creature = [](const SpawnEntry& entry) { return entry.kind != SpawnEntry::Kind::Raw; };
		if (const auto last = std::ranges::find_last_if(entries, is_creature); !last.empty()) {
			RemoveEntry(tile, static_cast<size_t>(last.begin() - entries.begin()));
		}
	}

	void TakeCreature(Tile& tile, int radius) {
		if (const std::unique_ptr<Creature> creature = std::move(tile.creature)) {
			AddEntry(tile, MakeEntry(creature->getName(), creature->isNpc(), creature->getSpawnTime(), creature->getDirection()), radius);
		}
	}

	void AddEntryOnMap(Map& map, Tile& tile, SpawnEntry entry, int radius) {
		EditOnMap(map, tile, [&] { AddEntry(tile, std::move(entry), radius); });
	}

	void RemoveLastEntryOnMap(Map& map, Tile& tile) {
		EditOnMap(map, tile, [&] { RemoveLastEntry(tile); });
	}

	void SetRadiusOnMap(Map& map, Tile& tile, int radius) {
		EditOnMap(map, tile, [&] {
			if (tile.spawn) {
				tile.spawn->setSize(radius);
			} else {
				tile.spawn = std::make_unique<Spawn>(radius);
			}
		});
	}

	std::vector<EntryLine> LinesOf(std::span<const SpawnEntry> entries) {
		std::vector<EntryLine> lines;
		for (const SpawnEntry& entry : entries) {
			if (!lines.empty() && lines.back().entry == entry) {
				++lines.back().count;
			} else {
				lines.push_back({.entry = entry});
			}
		}
		return lines;
	}

	std::vector<SpawnEntry> EntriesOf(std::span<const EntryLine> lines) {
		std::vector<SpawnEntry> entries;
		for (const EntryLine& line : lines) {
			entries.insert(entries.end(), static_cast<size_t>(std::max(0, line.count)), line.entry);
		}
		return entries;
	}

} // namespace SpawnHomeEdits
