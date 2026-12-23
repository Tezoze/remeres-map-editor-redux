//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_TILE_OPERATIONS_H
#define RME_TILE_OPERATIONS_H

#include "game/item.h"
#include <memory>
#include <vector>

class Tile;
class BaseMap;
class WallBrush;
class House;

namespace TileOperations {
	void borderize(Tile* tile, BaseMap* map);
	// Items that carry values stay on the tile, whatever the clean functions are asked to remove.
	void cleanBorders(Tile* tile);
	/// For borders that borderize will draw again. They stay where it would not do so.
	void cleanBordersToRedraw(Tile* tile, const BaseMap& map);

	void wallize(Tile* tile, BaseMap* map);
	void cleanWalls(Tile* tile);
	void cleanWalls(Tile* tile, WallBrush* wb);

	void tableize(Tile* tile, BaseMap* map);

	void carpetize(Tile* tile, BaseMap* map);

	// Moved from Tile class
	std::unique_ptr<Tile> deepCopy(const Tile* tile, BaseMap& map);
	void merge(Tile* dest, Tile* src, const BaseMap* target_map = nullptr);
	/// Gives an item on the tile another id and returns the item that takes its place.
	/// Nothing, and no change, when it would lose a value.
	Item* transformItem(Item* old_item, uint16_t new_id, Tile* parent = nullptr);

	void select(Tile* tile);
	void deselect(Tile* tile);
	void selectGround(Tile* tile);
	void deselectGround(Tile* tile);
	void markSelectionChanged(Tile* tile);

	std::vector<std::unique_ptr<Item>> popSelectedItems(Tile* tile);
	/// Moves the selected items onto an empty tile and returns how many there were.
	size_t moveSelectedItems(Tile& from, Tile& to, const BaseMap& map);
	/// Adds an item of another tile of `map`. Add the ground first and the others from bottom to top:
	/// on a TFS-RUST map they keep that order.
	void addTakenItem(Tile& to, std::unique_ptr<Item> item, bool was_ground, const BaseMap& map);
	// Removes exactly `item` (the ground or one stacked item) from the tile and returns it.
	// Derived tile state is recalculated. Returns nullptr when the item is not on the tile.
	std::unique_ptr<Item> removeItem(Tile* tile, const Item* item);
	ItemVector getSelectedItems(Tile* tile, bool unzoomed = false);
	Item* getTopSelectedItem(Tile* tile);

	/// Puts a new ground on the tile. The values of the old one go over to it. When they cannot, the old one stays
	/// and the answer is false.
	bool placeGround(Tile* tile, std::unique_ptr<Item> ground);
	/// Do the zone flags go along when the selected part of the tile is copied or moved?
	[[nodiscard]] bool movesTileFlags(const Tile& tile, const BaseMap& map);

	void addBorderItem(Tile* tile, std::unique_ptr<Item> item);
	void addWallItem(Tile* tile, std::unique_ptr<Item> item);

	void addHouseExit(Tile* tile, House* h);
	void removeHouseExit(Tile* tile, House* h);

	void update(Tile* tile);
	void updateSelectionState(Tile* tile);
}

#endif
