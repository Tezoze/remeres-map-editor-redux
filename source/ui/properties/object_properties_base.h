//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_ObjectPropertiesWindowBase_H
#define RME_ObjectPropertiesWindowBase_H

#include "app/main.h"
#include "ui/properties/server_number_fields.h"

#include <optional>

class Map;
class Tile;
class Item;
class Creature;
class Spawn;

/**
 * Base for the item properties dialogs
 * There are two versions, one for otbmv4 maps and one for the old maps.
 * They are declared in old_properties_window / properties_window
 */
class ObjectPropertiesWindowBase : public wxDialog {
public:
	ObjectPropertiesWindowBase(
		wxWindow* parent, wxString title,
		const Map* map, const Tile* tile, Item* item,
		wxPoint position = wxDefaultPosition
	);
	ObjectPropertiesWindowBase(
		wxWindow* parent, wxString title,
		const Map* map, const Tile* tile, Spawn* spawn,
		wxPoint position = wxDefaultPosition
	);
	ObjectPropertiesWindowBase(
		wxWindow* parent, wxString title,
		const Map* map, const Tile* tile, Creature* creature,
		wxPoint position = wxDefaultPosition
	);
	ObjectPropertiesWindowBase(
		wxWindow* parent, wxString title, wxPoint position = wxDefaultPosition
	);

	Item* getItemBeingEdited();
	Creature* getCreatureBeingEdited();
	Spawn* getSpawnBeingEdited();

protected:
	// Item classification/tier exists from items version 3.60 onward
	[[nodiscard]] static bool supportsClassificationTiers();

	/// Adds the door, key and quest numbers the item can have. Has no rows on a map of another server.
	void addServerNumberFields(wxWindow* parent, wxFlexGridSizer& grid);
	void applyServerNumbers();

	const Map* edit_map;
	const Tile* edit_tile;
	Item* edit_item;
	Creature* edit_creature;
	Spawn* edit_spawn;

private:
	std::optional<ServerNumberFields> server_numbers;
};

#endif
