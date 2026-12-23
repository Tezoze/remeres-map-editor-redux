//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_DIALOG_HELPER_H_
#define RME_DIALOG_HELPER_H_

#include <wx/wx.h>

class Editor;
class Tile;
class Map;
class Item;
class Spawn;

/// Shown for an item of which Item::isSavedAsRead() is true.
inline constexpr const char* kSavedAsReadNote
	= "The editor cannot fully read this item.\nIt is saved exactly as it is in the file, so its values cannot be changed.";

class DialogHelper {
public:
	static void OpenProperties(Editor& editor, Tile* tile);
	static wxDialog* CreateItemPropertiesDialog(wxWindow* parent, const Map* map, const Tile* tile, Item* item, wxPoint pos = wxDefaultPosition);
	/// Edits the spawn it is given, which belongs to a copy of the tile. ShowModal() returns 0 when nothing is to be changed.
	static wxDialog* CreateSpawnPropertiesDialog(wxWindow* parent, const Map& map, const Tile& tile, Spawn& spawn);
};

#endif
