//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "map/operations/map_processor.h"
#include "editor/editor.h"
#include "map/map.h"
#include "map/tile_operations.h"
#include "ui/gui.h"
#include "brushes/ground/ground_brush.h"

namespace {
	void markChanged(Editor& editor) {
		editor.map.doChange();
		editor.notifyStateChange();
	}
} // namespace

void MapProcessor::borderizeMap(Editor& editor, bool showdialog) {
	if (showdialog) {
		g_gui.CreateLoadBar("Borderizing map...");
	}

	uint64_t tiles_done = 0;
	for (TileLocation& tileLocation : editor.map) {
		if (showdialog && tiles_done % 4096 == 0) {
			g_gui.SetLoadDone(static_cast<int32_t>(tiles_done / double(editor.map.getTileCount()) * 100.0));
		}

		Tile* tile = tileLocation.get();
		ASSERT(tile);

		TileOperations::borderize(tile, &editor.map);
		++tiles_done;
	}

	if (showdialog) {
		g_gui.DestroyLoadBar();
	}

	if (tiles_done > 0) {
		markChanged(editor);
	}
}

void MapProcessor::randomizeMap(Editor& editor, bool showdialog) {
	if (showdialog) {
		g_gui.CreateLoadBar("Randomizing map...");
	}

	uint64_t tiles_done = 0;
	bool changed = false;
	for (TileLocation& tileLocation : editor.map) {
		if (showdialog && tiles_done % 4096 == 0) {
			g_gui.SetLoadDone(static_cast<int32_t>(tiles_done / double(editor.map.getTileCount()) * 100.0));
		}

		Tile* tile = tileLocation.get();
		ASSERT(tile);

		if (tile->ground && tile->ground->borderBaseGroundId() != 0) {
			++tiles_done;
			continue;
		}

		GroundBrush* groundBrush = tile->getGroundBrush();
		if (groundBrush) {
			Item* oldGround = tile->ground.get();

			uint16_t actionId, uniqueId;
			if (oldGround) {
				actionId = oldGround->getActionID();
				uniqueId = oldGround->getUniqueID();
			} else {
				actionId = 0;
				uniqueId = 0;
			}
			groundBrush->draw(&editor.map, tile, nullptr);
			changed = true;

			Item* newGround = tile->ground.get();
			if (newGround) {
				newGround->setActionID(actionId);
				newGround->setUniqueID(uniqueId);
			}
			TileOperations::update(tile);
		}
		++tiles_done;
	}

	if (showdialog) {
		g_gui.DestroyLoadBar();
	}

	if (changed) {
		markChanged(editor);
	}
}

void MapProcessor::clearInvalidHouseTiles(Editor& editor, bool showdialog) {
	if (showdialog) {
		g_gui.CreateLoadBar("Clearing invalid house tiles...");
	}

	Houses& houses = editor.map.houses;
	bool changed = false;

	HouseMap::iterator iter = houses.begin();
	while (iter != houses.end()) {
		House* h = iter->second.get();
		// The TFS-RUST server accepts a house without a town.
		if (!editor.map.isTfsRust() && editor.map.towns.getTown(h->townid) == nullptr) {
			iter = houses.erase(iter);
			changed = true;
		} else {
			++iter;
		}
	}

	uint64_t tiles_done = 0;
	for (auto& tileLocation : editor.map) {
		if (showdialog && tiles_done % 4096 == 0) {
			g_gui.SetLoadDone(static_cast<int32_t>(tiles_done / double(editor.map.getTileCount()) * 100.0));
		}

		Tile* tile = tileLocation.get();
		ASSERT(tile);
		if (tile->isHouseTile()) {
			if (houses.getHouse(tile->getHouseID()) == nullptr) {
				tile->setHouse(nullptr);
				changed = true;
			}
		}
		++tiles_done;
	}

	if (showdialog) {
		g_gui.DestroyLoadBar();
	}

	if (changed) {
		markChanged(editor);
	}
}

void MapProcessor::clearModifiedTileState(Editor& editor, bool showdialog) {
	if (showdialog) {
		g_gui.CreateLoadBar("Clearing modified state from all tiles...");
	}

	uint64_t tiles_done = 0;
	for (auto& tileLocation : editor.map) {
		if (showdialog && tiles_done % 4096 == 0) {
			g_gui.SetLoadDone(static_cast<int32_t>(tiles_done / double(editor.map.getTileCount()) * 100.0));
		}

		Tile* tile = tileLocation.get();
		ASSERT(tile);
		tile->unmodify();
		++tiles_done;
	}

	if (showdialog) {
		g_gui.DestroyLoadBar();
	}
}
