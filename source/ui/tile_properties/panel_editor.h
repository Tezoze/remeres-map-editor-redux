//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_PANEL_EDITOR_H_
#define RME_UI_PANEL_EDITOR_H_

#include "editor/editor.h"

/// The editor a panel may write to. A panel keeps its last tile when the user goes to another map,
/// and that tile must not be written into the other one.
[[nodiscard]] inline Editor* EditorOfPanel(Editor* current, const Map* map_of_panel) {
	return current && &current->map == map_of_panel ? current : nullptr;
}

#endif // RME_UI_PANEL_EDITOR_H_
