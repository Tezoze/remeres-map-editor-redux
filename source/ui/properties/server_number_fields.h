//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_SERVER_NUMBER_FIELDS_H
#define RME_SERVER_NUMBER_FIELDS_H

#include "game/server_numbers.h"
#include "map/map_version_id.h"

#include <array>
#include <functional>

class wxFlexGridSizer;
class wxSpinCtrl;
class wxStaticText;
class wxWindow;

/// The rows for the door, key and quest numbers of an item, for a grid with one or two columns.
/// An item window and the Tile Properties panel show the same ones.
class ServerNumberFields {
public:
	/// All rows are hidden until show() is called.
	ServerNumberFields(wxWindow* parent, wxFlexGridSizer& grid);

	/// Shows what the item can have; nothing on a map of another server. Returns true if there is anything.
	bool show(const Item* item, MapDialect dialect);

	/// Breaks the lines of the note, which would otherwise make a narrow panel wider than its window.
	void wrapNote(int width);

	/// Writes the shown numbers into the item.
	void apply(Item& item) const;

	/// Calls on_change(number, value) when the user changes one.
	void onChange(std::function<void(ServerNumber, int)> on_change);

private:
	struct Row {
		wxStaticText* label = nullptr;
		wxSpinCtrl* field = nullptr;
	};
	std::array<Row, kServerNumberCount> rows;
	// The empty cell and the text below the chest quest number. Unlike a spacer both can be hidden.
	std::array<wxStaticText*, 2> chest_note{};
};

#endif
