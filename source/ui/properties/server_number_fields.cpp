//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/properties/server_number_fields.h"

#include "game/item.h"
#include "ui/properties/property_applier.h"
#include "ui/theme.h"

#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include <algorithm>

ServerNumberFields::ServerNumberFields(wxWindow* parent, wxFlexGridSizer& grid) {
	for (size_t i = 0; i < rows.size(); ++i) {
		const ServerNumberInfo& info = InfoOf(static_cast<ServerNumber>(i));
		Row& row = rows[i];
		row.label = new wxStaticText(parent, wxID_ANY, info.label);
		row.field = new wxSpinCtrl(parent, wxID_ANY);
		row.field->SetRange(0, 0xFFFF);
		for (wxWindow* window : {static_cast<wxWindow*>(row.label), static_cast<wxWindow*>(row.field)}) {
			window->SetToolTip(info.help);
			window->Hide();
		}
		grid.Add(row.label, wxSizerFlags().CenterVertical());
		grid.Add(row.field, wxSizerFlags(1).Expand());
	}
	chest_note = {new wxStaticText(parent, wxID_ANY, ""), new wxStaticText(parent, wxID_ANY, kChestQuestNote)};
	for (wxStaticText* cell : chest_note) {
		cell->SetForegroundColour(Theme::Get(Theme::Role::TextSubtle));
		cell->Hide();
		grid.Add(cell);
	}
}

bool ServerNumberFields::show(const Item* item, MapDialect dialect) {
	std::vector<ServerNumber> offered;
	ServerNumbers numbers;
	if (item && dialect == MapDialect::TfsRust) {
		offered = OfferedServerNumbers(*item);
		numbers = ServerNumbersOf(*item);
	}
	for (size_t i = 0; i < rows.size(); ++i) {
		const auto number = static_cast<ServerNumber>(i);
		const bool visible = std::ranges::contains(offered, number);
		rows[i].label->Show(visible);
		rows[i].field->Show(visible);
		rows[i].field->SetValue(numbers[number].value_or(0));
	}
	for (wxStaticText* cell : chest_note) {
		cell->Show(std::ranges::contains(offered, ServerNumber::ChestQuestNumber));
	}
	return !offered.empty();
}

void ServerNumberFields::wrapNote(int width) {
	wxStaticText* note = chest_note.back();
	note->SetLabelText(kChestQuestNote);
	note->Wrap(width);
}

void ServerNumberFields::apply(Item& item) const {
	for (size_t i = 0; i < rows.size(); ++i) {
		if (rows[i].field->IsShown()) {
			PropertyApplier::applyValue(&item, *InfoOf(static_cast<ServerNumber>(i)).key, rows[i].field->GetValue());
		}
	}
}

void ServerNumberFields::onChange(std::function<void(ServerNumber, int)> on_change) {
	for (size_t i = 0; i < rows.size(); ++i) {
		rows[i].field->Bind(wxEVT_SPINCTRL, [on_change, number = static_cast<ServerNumber>(i), field = rows[i].field](wxSpinEvent&) {
			on_change(number, field->GetValue());
		});
	}
}
