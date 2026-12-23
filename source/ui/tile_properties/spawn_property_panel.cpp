//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "map/tile_operations.h"
#include "app/main.h"
#include "ui/tile_properties/spawn_property_panel.h"
#include "ui/tile_properties/panel_editor.h"
#include "game/spawn.h"
#include "map/tile.h"
#include "map/map.h"
#include "ui/gui.h"
#include "editor/editor.h"
#include "editor/action.h"
#include "editor/action_queue.h"
#include "editor/operations/spawn_home_edits.h"
#include "ui/dialog_helper.h"
#include "util/image_manager.h"

#include <algorithm>

SpawnPropertyPanel::SpawnPropertyPanel(wxWindow* parent) :
	CustomPropertyPanel(parent), current_spawn(nullptr), current_tile(nullptr), current_map(nullptr) {

	wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);

	radius_sizer = new wxStaticBoxSizer(wxVERTICAL, this, "Spawn Radius");
	radius_spin = new wxSpinCtrl(radius_sizer->GetStaticBox(), wxID_ANY);
	radius_sizer->Add(radius_spin, wxSizerFlags(1).Expand().Border(wxALL, 5));

	main_sizer->Add(radius_sizer, wxSizerFlags().Expand().Border(wxALL, 5));
	creatures_button = new wxButton(this, wxID_ANY, "Edit Creatures...");
	creatures_button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(ICON_PEN));
	main_sizer->Add(creatures_button, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 5));
	SetSizer(main_sizer);

	radius_spin->Bind(wxEVT_SPINCTRL, &SpawnPropertyPanel::OnRadiusChange, this);
	creatures_button->Bind(wxEVT_BUTTON, &SpawnPropertyPanel::OnEditCreatures, this);
}

SpawnPropertyPanel::~SpawnPropertyPanel() {
}

void SpawnPropertyPanel::SetItem(Item* /*item*/, Tile* tile, Map* map) {
	// Not used for items
	SetSpawn(nullptr, tile, map);
}

void SpawnPropertyPanel::SetSpawn(Spawn* spawn, Tile* tile, Map* map) {
	current_spawn = spawn;
	current_tile = tile;
	current_map = map;

	if (spawn) {
		GetSizer()->Show(radius_sizer, true);
		const auto range = map ? SpawnHomeEdits::RadiusRangeFor(*map) : SpawnHomeEdits::SpawnRadiusRange{};
		// Showing a spawn must not cut its radius.
		radius_spin->SetRange(std::min(range.min, spawn->getSize()), std::max(range.max, spawn->getSize()));
		radius_spin->SetValue(spawn->getSize());
	} else {
		GetSizer()->Show(radius_sizer, false);
	}
	creatures_button->Show(spawn && map && map->isTfsRust());
	Layout();
	GetParent()->Layout();
}

void SpawnPropertyPanel::OnRadiusChange(wxSpinEvent& event) {
	if (current_spawn && current_tile && current_map) {
		Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
		if (!editor) {
			return;
		}

		std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
		if (new_tile->spawn) {
			new_tile->spawn->setSize(radius_spin->GetValue());

			std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
			action->addChange(std::make_unique<Change>(std::move(new_tile)));
			editor->addAction(std::move(action));
			g_gui.RefreshView();
		}
	}
}

void SpawnPropertyPanel::OnEditCreatures(wxCommandEvent&) {
	Editor* editor = current_map ? EditorOfPanel(g_gui.GetCurrentEditor(), current_map) : nullptr;
	if (!editor || !current_tile || !current_tile->spawn) {
		return;
	}
	std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
	wxDialog* dialog = DialogHelper::CreateSpawnPropertiesDialog(this, *current_map, *new_tile, *new_tile->spawn);
	if (dialog->ShowModal() != 0) {
		std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
		action->addChange(std::make_unique<Change>(std::move(new_tile)));
		editor->addAction(std::move(action));
		g_gui.RefreshView();
	}
	dialog->Destroy();
}
