//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_OTBM_TILE_ITEM_APPLIER_H_
#define RME_IO_OTBM_TILE_ITEM_APPLIER_H_

#include "io/otbm/otbm_tile_item_placement.h"
#include "map/map_version_id.h"

#include <memory>

class Item;
class Tile;

namespace rme::io::otbm {

	/**
	 * @brief Applies the OTBM placement decision to a tile without invoking TileOperations::update.
	 *
	 * Callers must invoke TileOperations::update once after finishing all tile items.
	 * On a TFS-RUST map the items keep the order of the file, and none replaces another.
	 */
	void ApplyOtbmTileItemPlacement(Tile& tile, OtbmItemSlot slot, std::unique_ptr<Item> item, MapDialect dialect);

} // namespace rme::io::otbm

#endif // RME_IO_OTBM_TILE_ITEM_APPLIER_H_
