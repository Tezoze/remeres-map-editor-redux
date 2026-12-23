//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_PROPERTIES_SPAWN_HOME_WINDOW_H_
#define RME_UI_PROPERTIES_SPAWN_HOME_WINDOW_H_

#include "editor/operations/spawn_home_edits.h"
#include "ui/properties/object_properties_base.h"

#include <vector>

class wxButton;
class wxChoice;
class wxDataViewListCtrl;
class wxSpinCtrl;
class wxStaticText;
class wxTextCtrl;

/// Edits a spawn of a TFS-RUST map with all creatures that belong to it.
/// The fields below the list change the selected line at once; the spawn changes with OK.
class SpawnHomeWindow : public ObjectPropertiesWindowBase {
public:
	SpawnHomeWindow(wxWindow* parent, const Map& map, const Tile& tile, Spawn& spawn);

private:
	wxSizer* CreateFields();

	void OnAdd();
	void OnRemove();
	void OnOK();

	/// The selected line, or nullptr. Text the editor does not know can only be removed.
	[[nodiscard]] SpawnHomeEdits::EntryLine* SelectedLine();
	[[nodiscard]] SpawnHomeEdits::EntryLine* SelectedCreature();
	void FillList(int selected);
	/// Applies a change of a field to the selected creature and its row in the list.
	template <typename Change>
	void ChangeCreature(Change change);
	void ShowSelectedLine();
	void UpdateNote();

	std::vector<SpawnHomeEdits::EntryLine> lines;
	int shown_radius = 0;

	wxSpinCtrl* radius_field = nullptr;
	wxDataViewListCtrl* list = nullptr;
	wxChoice* kind_field = nullptr;
	wxTextCtrl* name_field = nullptr;
	wxSpinCtrl* count_field = nullptr;
	wxSpinCtrl* time_field = nullptr;
	wxChoice* direction_field = nullptr;
	wxStaticText* note = nullptr;
	wxButton* remove_button = nullptr;
	wxButton* ok_button = nullptr;
};

#endif // RME_UI_PROPERTIES_SPAWN_HOME_WINDOW_H_
