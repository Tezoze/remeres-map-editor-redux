//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "map/tile_operations.h"
#include "app/main.h"
#include "ui/tile_properties/item_property_panel.h"
#include "ui/tile_properties/panel_editor.h"
#include "ui/dialog_util.h"
#include "ui/gui.h"
#include "ui/properties/liquid_choice.h"
#include "ui/properties/property_applier.h"
#include "game/item.h"
#include "game/map_text.h"
#include "map/tile.h"
#include "map/map.h"
#include "editor/editor.h"
#include "editor/action.h"
#include "editor/action_queue.h"

ItemPropertyPanel::ItemPropertyPanel(wxWindow* parent) :
	CustomPropertyPanel(parent), current_item(nullptr), current_tile(nullptr), current_map(nullptr) {

	wxBoxSizer* main_sizer = new wxBoxSizer(wxVERTICAL);

	item_info_label = new wxStaticText(this, wxID_ANY, "");
	item_info_label->SetFont(item_info_label->GetFont().Bold());
	main_sizer->Add(item_info_label, wxSizerFlags().Expand().Border(wxALL, 5));

	wxStaticBoxSizer* action_sizer = new wxStaticBoxSizer(wxVERTICAL, this, "Action");

	wxFlexGridSizer* action_grid = new wxFlexGridSizer(2, 2, 5, 5);
	action_grid->AddGrowableCol(1);

	action_grid->Add(new wxStaticText(action_sizer->GetStaticBox(), wxID_ANY, "Action ID:"), wxSizerFlags().CenterVertical());
	action_id_spin = new wxSpinCtrl(action_sizer->GetStaticBox(), wxID_ANY);
	action_id_spin->SetRange(0, 65535);
	action_grid->Add(action_id_spin, wxSizerFlags(1).Expand());

	action_grid->Add(new wxStaticText(action_sizer->GetStaticBox(), wxID_ANY, "Unique ID:"), wxSizerFlags().CenterVertical());
	unique_id_spin = new wxSpinCtrl(action_sizer->GetStaticBox(), wxID_ANY);
	unique_id_spin->SetRange(0, 65535);
	action_grid->Add(unique_id_spin, wxSizerFlags(1).Expand());

	action_sizer->Add(action_grid, wxSizerFlags(1).Expand().Border(wxALL, 5));
	main_sizer->Add(action_sizer, wxSizerFlags().Expand().Border(wxALL, 5));

	server_number_sizer = new wxStaticBoxSizer(wxVERTICAL, this, "Door, Key and Quest");
	// One column: beside its name a field would be too narrow for five digits.
	auto* server_number_grid = new wxFlexGridSizer(1, FromDIP(5), FromDIP(5));
	server_number_grid->AddGrowableCol(0);
	server_numbers.emplace(server_number_sizer->GetStaticBox(), *server_number_grid);
	server_numbers->onChange([this](ServerNumber number, int value) { OnServerNumberChange(number, value); });
	server_number_sizer->Add(server_number_grid, wxSizerFlags(1).Expand().Border(wxALL, 5));
	main_sizer->Add(server_number_sizer, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 5));

	count_sizer = new wxStaticBoxSizer(wxVERTICAL, this, "Quantity");
	count_spin = new wxSpinCtrl(count_sizer->GetStaticBox(), wxID_ANY);
	count_sizer->Add(count_spin, wxSizerFlags().Expand().Border(wxALL, 5));
	splash_type_choice = new wxChoice(count_sizer->GetStaticBox(), wxID_ANY);
	count_sizer->Add(splash_type_choice, wxSizerFlags().Expand().Border(wxALL, 5));
	main_sizer->Add(count_sizer, wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 5));

	text_sizer = new wxStaticBoxSizer(wxVERTICAL, this, "Text Description");
	text_ctrl = new wxTextCtrl(text_sizer->GetStaticBox(), wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(-1, 160)), wxTE_MULTILINE);
	text_sizer->Add(text_ctrl, wxSizerFlags(1).Expand().Border(wxALL, 5));
	main_sizer->Add(text_sizer, wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT | wxBOTTOM, 5));

	SetSizer(main_sizer);

	action_id_spin->Bind(wxEVT_SPINCTRL, &ItemPropertyPanel::OnActionIdChange, this);
	unique_id_spin->Bind(wxEVT_SPINCTRL, &ItemPropertyPanel::OnUniqueIdChange, this);
	count_spin->Bind(wxEVT_SPINCTRL, &ItemPropertyPanel::OnCountChange, this);
	splash_type_choice->Bind(wxEVT_CHOICE, &ItemPropertyPanel::OnSplashTypeChange, this);
	text_ctrl->Bind(wxEVT_KILL_FOCUS, &ItemPropertyPanel::OnTextChange, this);
}

ItemPropertyPanel::~ItemPropertyPanel() { }

void ItemPropertyPanel::SetItem(Item* item, Tile* tile, Map* map) {
	current_item = item;
	current_tile = tile;
	current_map = map;
	server_number_sizer->GetStaticBox()->Show(server_numbers->show(item, map ? map->getVersion().dialect : MapDialect::Standard));

	if (item) {
		if (item->getClientID() != 0 && item->getClientID() != item->getID()) {
			item_info_label->SetLabelText(wxstr(std::format("SID: {}   CID: {} - {}", item->getID(), item->getClientID(), item->getName())));
		} else {
			item_info_label->SetLabelText(wxstr(std::format("{} - {}", item->getID(), item->getName())));
		}
		action_id_spin->SetValue(item->getActionID());
		unique_id_spin->SetValue(item->getUniqueID());
		action_id_spin->Enable(true);
		unique_id_spin->Enable(true);

		if (item->isStackable() || item->isFluidContainer() || item->isSplash() || item->isCharged()) {
			GetSizer()->Show(count_sizer, true);

			if (item->isSplash() || item->isFluidContainer()) {
				count_sizer->GetStaticBox()->SetLabelText("Fluid Type");
				count_spin->Show(false);
				splash_type_choice->Show(true);

				FillLiquidChoice(*splash_type_choice, *item, map->getVersion().dialect);
			} else {
				if (item->isCharged()) {
					count_sizer->GetStaticBox()->SetLabelText("Charges");
				} else {
					count_sizer->GetStaticBox()->SetLabelText("Count");
				}
				count_spin->Show(true);
				splash_type_choice->Show(false);
				const bool charges_only = item->isCharged() && !item->isStackable();
				const bool not_saved = charges_only && map->isTfsRust();
				count_spin->Enable(!not_saved);
				count_spin->SetToolTip(not_saved ? kChargesNotSaved : "");
				int max_val = item->isStackable() ? 100 : 7;
				if (item->isCharged()) {
					max_val = item->isClientCharged() ? 250 : max_val;
				}
				if (item->isExtraCharged()) {
					max_val = 65500;
				}
				count_spin->SetRange(0, max_val);
				count_spin->SetValue(item->getCount());
			}
		} else {
			GetSizer()->Show(count_sizer, false);
			count_spin->Show(false);
			splash_type_choice->Show(false);
		}

		if (item->canHoldText() || item->canHoldDescription()) {
			GetSizer()->Show(text_sizer, true);
			text_ctrl->Show(true);
			text_ctrl->Enable(true);
			text_ctrl->ChangeValue(wxstr(MapTextToUtf8(item->getText(), map->getVersion().dialect)));
			shown_text = text_ctrl->GetValue();
		} else {
			GetSizer()->Show(text_sizer, false);
			text_ctrl->Show(false);
			text_ctrl->Enable(false);
		}
	} else {
		item_info_label->SetLabelText("");
		action_id_spin->SetValue(0);
		unique_id_spin->SetValue(0);
		action_id_spin->Enable(false);
		unique_id_spin->Enable(false);
		GetSizer()->Show(count_sizer, false);
		count_spin->Show(false);
		splash_type_choice->Show(false);
		GetSizer()->Show(text_sizer, false);
		text_ctrl->Show(false);
	}
	Layout();
	GetParent()->Layout();
}

void ItemPropertyPanel::FitTexts(int panel_width) {
	int top = 0;
	int side = 0;
	server_number_sizer->GetStaticBox()->GetBordersForSizer(&top, &side);
	// Around the box and inside it the constructor leaves a border of 5.
	server_numbers->wrapNote(panel_width - 2 * (5 + side + 5));
}

void ItemPropertyPanel::OnActionIdChange(wxSpinEvent& event) {
	if (current_item && current_tile && current_map) {
		Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
		if (!editor) {
			return;
		}

		std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
		int index = current_tile->getIndexOf(current_item);
		if (index != -1) {
			Item* new_item = new_tile->getItemAt(index);
			new_item->setActionID(action_id_spin->GetValue());

			std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
			action->addChange(std::make_unique<Change>(std::move(new_tile)));
			editor->addAction(std::move(action));
		}
	}
}

void ItemPropertyPanel::OnUniqueIdChange(wxSpinEvent& event) {
	if (current_item && current_tile && current_map) {
		Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
		if (!editor) {
			return;
		}

		std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
		int index = current_tile->getIndexOf(current_item);
		if (index != -1) {
			Item* new_item = new_tile->getItemAt(index);
			new_item->setUniqueID(unique_id_spin->GetValue());

			std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
			action->addChange(std::make_unique<Change>(std::move(new_tile)));
			editor->addAction(std::move(action));
		}
	}
}

void ItemPropertyPanel::OnServerNumberChange(ServerNumber number, int value) {
	Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
	if (!editor || !current_item || !current_tile || ServerNumbersOf(*current_item)[number].value_or(0) == value) {
		return;
	}
	ChangeItemOfTile(*editor, *current_tile, *current_item, [&](Item& item) {
		PropertyApplier::applyValue(&item, *InfoOf(number).key, value);
	});
}

void ItemPropertyPanel::OnCountChange(wxSpinEvent& event) {
	if (current_item && current_tile && current_map) {
		Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
		if (!editor) {
			return;
		}

		std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
		int index = current_tile->getIndexOf(current_item);
		if (index != -1) {
			Item* new_item = new_tile->getItemAt(index);
			new_item->setSubtype(count_spin->GetValue());

			std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
			action->addChange(std::make_unique<Change>(std::move(new_tile)));
			editor->addAction(std::move(action));
		}
	}
}

void ItemPropertyPanel::OnSplashTypeChange(wxCommandEvent& event) {
	if (current_item && current_tile && current_map) {
		Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
		if (!editor) {
			return;
		}

		std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
		int index = current_tile->getIndexOf(current_item);
		if (index != -1) {
			Item* new_item = new_tile->getItemAt(index);
			if (const auto liquid = ChosenLiquid(*splash_type_choice)) {
				new_item->setSubtype(*liquid);

				std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
				action->addChange(std::make_unique<Change>(std::move(new_tile)));
				editor->addAction(std::move(action));
				g_gui.RefreshView();
			}
		}
	}
}

void ItemPropertyPanel::OnTextChange(wxEvent& event) {
	event.Skip();
	if (!current_item || !current_tile || !current_map) {
		return;
	}
	Editor* editor = EditorOfPanel(g_gui.GetCurrentEditor(), current_map);
	if (!editor) {
		return;
	}

	const wxString edited_text = text_ctrl->GetValue();
	const auto new_text = EditedMapText(shown_text.utf8_string(), edited_text.utf8_string(), current_map->getVersion().dialect);
	if (!new_text) {
		// Not from here: a window that opens while the focus moves takes the click away from its target.
		const std::string item = std::format("{} ({})", current_item->getID(), current_item->getName());
		CallAfter([this, message = MapTextRefusal(new_text.error(), item)] {
			DialogUtil::PopupDialog(this, "Text not changed", wxstr(message), wxOK | wxICON_INFORMATION);
		});
		return;
	}
	const int index = current_tile->getIndexOf(current_item);
	if (!new_text->has_value() || index == -1) {
		return;
	}

	std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(current_tile, *current_map);
	new_tile->getItemAt(index)->setText(**new_text);
	shown_text = edited_text;

	std::unique_ptr<Action> action = editor->actionQueue->createAction(ACTION_CHANGE_PROPERTIES);
	action->addChange(std::make_unique<Change>(std::move(new_tile)));
	editor->addAction(std::move(action));
}
