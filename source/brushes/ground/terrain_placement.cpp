//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "brushes/ground/terrain_placement.h"

#include "game/item.h"
#include "map/tile.h"
#include "map/tile_operations.h"

namespace TerrainPlacement {

void placeBrushItem(Tile& tile, std::unique_ptr<Item> item) {
	if (!item) {
		return;
	}

	if (item->isGroundTile()) {
		TileOperations::placeGround(&tile, std::move(item));
		return;
	}

	tile.addItem(std::move(item));
}

void placeBrushItem(Tile& tile, uint16_t item_id) {
	placeBrushItem(tile, Item::Create(item_id));
}

} // namespace TerrainPlacement
