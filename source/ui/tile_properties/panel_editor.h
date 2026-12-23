//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_PANEL_EDITOR_H_
#define RME_UI_PANEL_EDITOR_H_

#include "editor/action.h"
#include "editor/action_queue.h"
#include "editor/editor.h"
#include "map/tile.h"
#include "map/tile_operations.h"

#include <memory>
#include <utility>

/// The editor a panel may write to. A panel keeps its last tile when the user goes to another map,
/// and that tile must not be written into the other one.
[[nodiscard]] inline Editor* EditorOfPanel(Editor* current, const Map* map_of_panel) {
	return current && &current->map == map_of_panel ? current : nullptr;
}

/// Changes an item of the tile in one step that can be undone: edit(Item&) gets its copy.
template <typename Edit>
void ChangeItemOfTile(Editor& editor, const Tile& tile, Item& item, Edit edit) {
	const int index = tile.getIndexOf(&item);
	if (index == -1) {
		return;
	}
	std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(&tile, editor.map);
	edit(*new_tile->getItemAt(index));

	std::unique_ptr<Action> action = editor.actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
	action->addChange(std::make_unique<Change>(std::move(new_tile)));
	editor.addAction(std::move(action));
}

#endif // RME_UI_PANEL_EDITOR_H_
