//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_EDITOR_OPERATIONS_SPAWN_HOME_EDITS_H_
#define RME_EDITOR_OPERATIONS_SPAWN_HOME_EDITS_H_

#include "game/spawn_entry.h"

#include <cstddef>
#include <span>
#include <string>
#include <vector>

class BaseMap;
class Creature;
class Map;
class Tile;

/// Changes to the spawns of a TFS-RUST map, whose creatures belong to a spawn and not to a tile.
/// The functions that take only a tile work on a copy that goes into a Change.
namespace SpawnHomeEdits {

	struct SpawnRadiusRange {
		int min = 0;
		int max = 0;

		[[nodiscard]] int clamp(int radius) const noexcept;
		bool operator==(const SpawnRadiusRange&) const = default;
	};

	[[nodiscard]] SpawnRadiusRange RadiusRangeFor(const BaseMap& map) noexcept;

	/// The radius from the tool options, for spawns that are created on a TFS-RUST map.
	[[nodiscard]] int NewSpawnRadius(const BaseMap& map) noexcept;

	/// Monsters get no direction: the server gives them one.
	[[nodiscard]] SpawnEntry MakeEntry(std::string name, bool is_npc, int spawntime, int direction);

	/// Creates the spawn when there is none.
	void AddEntry(Tile& tile, SpawnEntry entry, int radius);

	/// Removes the spawn as well when nothing is left in it.
	void RemoveEntry(Tile& tile, size_t index);

	/// Takes away the creature that was added last. A spawn that is already empty goes too.
	void RemoveLastEntry(Tile& tile);

	/// A creature that stands on the tile, as on a standard map, becomes an entry.
	void TakeCreature(Tile& tile, int radius);

	/// The same for a tile that is part of the map and not a copy.
	void AddEntryOnMap(Map& map, Tile& tile, SpawnEntry entry, int radius);
	void RemoveLastEntryOnMap(Map& map, Tile& tile);
	/// Keeps the entries of a spawn that is there.
	void SetRadiusOnMap(Map& map, Tile& tile, int radius);

	/// Neighbours that are equal, shown as one line.
	struct EntryLine {
		SpawnEntry entry;
		int count = 1;

		bool operator==(const EntryLine&) const = default;
	};

	[[nodiscard]] std::vector<EntryLine> LinesOf(std::span<const SpawnEntry> entries);
	[[nodiscard]] std::vector<SpawnEntry> EntriesOf(std::span<const EntryLine> lines);

} // namespace SpawnHomeEdits

#endif // RME_EDITOR_OPERATIONS_SPAWN_HOME_EDITS_H_
