//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"
#include "ui/properties/spawn_home_window.h"

#include "editor/operations/bulk_spawn_operations.h"
#include "game/creature.h"
#include "game/creatures.h"
#include "game/spawn.h"
#include "map/map.h"
#include "ui/gui.h"
#include "util/image_manager.h"

#include <wx/dataview.h>
#include <wx/spinctrl.h>

#include <algorithm>
#include <format>
#include <utility>

namespace {

	constexpr int kMaxCount = 1000;

	/// In the order of the choice of kinds.
	enum KindChoice : int {
		kMonster = 0,
		kNpc = 1,
	};

	wxString KindText(SpawnEntry::Kind kind) {
		switch (kind) {
			case SpawnEntry::Kind::Monster:
				return "Monster";
			case SpawnEntry::Kind::Npc:
				return "NPC";
			case SpawnEntry::Kind::Raw:
				return "Other";
		}
		return "";
	}

	wxString OneLine(const std::string& xml) {
		wxString text = wxString::FromUTF8(xml);
		text.Replace("\n", " ");
		text.Replace("\t", " ");
		return text;
	}

	wxVector<wxVariant> RowOf(const SpawnHomeEdits::EntryLine& line) {
		const SpawnEntry& entry = line.entry;
		const bool raw = entry.kind == SpawnEntry::Kind::Raw;
		wxVector<wxVariant> row;
		row.push_back(KindText(entry.kind));
		row.push_back(raw ? OneLine(entry.raw_xml) : wxString::FromUTF8(entry.name));
		row.push_back(wxString(std::to_string(line.count)));
		row.push_back(raw ? wxString() : wxString(std::format("{} s", entry.spawntime.value_or(DEFAULT_SPAWN_TIME))));
		row.push_back(entry.kind == SpawnEntry::Kind::Npc ? wxString(Creature::DirID2Name(DirectionOf(entry))) : wxString());
		return row;
	}

} // namespace

SpawnHomeWindow::SpawnHomeWindow(wxWindow* parent, const Map& map, const Tile& tile, Spawn& spawn) :
	ObjectPropertiesWindowBase(parent, "Spawn Properties", &map, &tile, &spawn), lines(SpawnHomeEdits::LinesOf(spawn.getEntries())) {
	auto* top_sizer = new wxBoxSizer(wxVERTICAL);

	const auto range = SpawnHomeEdits::RadiusRangeFor(map);
	shown_radius = range.clamp(spawn.getSize());
	auto* radius_row = new wxBoxSizer(wxHORIZONTAL);
	radius_row->Add(new wxStaticText(this, wxID_ANY, "Radius"), wxSizerFlags().CenterVertical().Border(wxRIGHT, 10));
	radius_field = new wxSpinCtrl(
		this,
		wxID_ANY,
		wxEmptyString,
		wxDefaultPosition,
		wxDefaultSize,
		wxSP_ARROW_KEYS,
		range.min,
		range.max,
		shown_radius
	);
	radius_field->SetToolTip("How far from this tile the creatures may walk and appear");
	radius_row->Add(radius_field, wxSizerFlags(1));
	top_sizer->Add(radius_row, wxSizerFlags().Expand().Border(wxALL, 10));

	list = new wxDataViewListCtrl(this, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(480, 200)), wxDV_SINGLE | wxDV_ROW_LINES);
	list->AppendTextColumn("Kind", wxDATAVIEW_CELL_INERT, FromDIP(80));
	list->AppendTextColumn("Name", wxDATAVIEW_CELL_INERT, FromDIP(180));
	list->AppendTextColumn("Count", wxDATAVIEW_CELL_INERT, FromDIP(60));
	list->AppendTextColumn("Spawn time", wxDATAVIEW_CELL_INERT, FromDIP(90));
	list->AppendTextColumn("Direction", wxDATAVIEW_CELL_INERT, FromDIP(80));
	top_sizer->Add(list, wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT, 10));

	auto* list_buttons = new wxBoxSizer(wxHORIZONTAL);
	auto* add_button = new wxButton(this, wxID_ADD, "Add");
	add_button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(ICON_PLUS));
	list_buttons->Add(add_button, wxSizerFlags().Border(wxRIGHT, 5));
	remove_button = new wxButton(this, wxID_REMOVE, "Remove");
	remove_button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(ICON_TRASH));
	list_buttons->Add(remove_button);
	top_sizer->Add(list_buttons, wxSizerFlags().Border(wxLEFT | wxRIGHT | wxTOP, 10));

	top_sizer->Add(CreateFields(), wxSizerFlags().Expand().Border(wxALL, 10));

	auto* dialog_buttons = new wxBoxSizer(wxHORIZONTAL);
	ok_button = new wxButton(this, wxID_OK, "OK");
	ok_button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(ICON_CHECK));
	dialog_buttons->Add(ok_button, wxSizerFlags().Border(wxRIGHT, 5));
	auto* cancel_button = new wxButton(this, wxID_CANCEL, "Cancel");
	cancel_button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(ICON_XMARK));
	dialog_buttons->Add(cancel_button);
	top_sizer->Add(dialog_buttons, wxSizerFlags().Center().Border(wxLEFT | wxRIGHT | wxBOTTOM, 10));

	add_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAdd(); });
	remove_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnRemove(); });
	ok_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnOK(); });
	cancel_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EndModal(0); });
	list->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [this](wxDataViewEvent&) { ShowSelectedLine(); });

	SetSizerAndFit(top_sizer);
	Centre(wxBOTH);

	wxIcon icon;
	icon.CopyFromBitmap(IMAGE_MANAGER.GetBitmap(ICON_FIRE, FromDIP(wxSize(32, 32))));
	SetIcon(icon);

	FillList(0);
}

wxSizer* SpawnHomeWindow::CreateFields() {
	auto* box = new wxStaticBoxSizer(wxVERTICAL, this, "Selected creature");
	wxWindow* parent = box->GetStaticBox();
	auto* grid = new wxFlexGridSizer(2, 5, 10);
	grid->AddGrowableCol(1);
	const auto add_row = [&](const char* label, wxWindow* field) {
		grid->Add(new wxStaticText(parent, wxID_ANY, label), wxSizerFlags().CenterVertical());
		grid->Add(field, wxSizerFlags().Expand());
	};

	kind_field = new wxChoice(parent, wxID_ANY);
	kind_field->Append(KindText(SpawnEntry::Kind::Monster));
	kind_field->Append(KindText(SpawnEntry::Kind::Npc));
	add_row("Kind", kind_field);

	name_field = new wxTextCtrl(parent, wxID_ANY);
	wxArrayString names;
	for (const auto& [_, type] : g_creatures) {
		names.Add(wxString::FromUTF8(type->name));
	}
	name_field->AutoComplete(names);
	add_row("Name", name_field);

	count_field = new wxSpinCtrl(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, kMaxCount, 1);
	add_row("Count", count_field);

	time_field = new wxSpinCtrl(
		parent,
		wxID_ANY,
		wxEmptyString,
		wxDefaultPosition,
		wxDefaultSize,
		wxSP_ARROW_KEYS,
		EditorOperations::kMinSpawnTimerSeconds,
		EditorOperations::kMaxSpawnTimerSeconds,
		DEFAULT_SPAWN_TIME
	);
	add_row("Spawn time (seconds)", time_field);

	direction_field = new wxChoice(parent, wxID_ANY);
	for (int direction = DIRECTION_FIRST; direction <= DIRECTION_LAST; ++direction) {
		direction_field->Append(Creature::DirID2Name(static_cast<uint16_t>(direction)));
	}
	direction_field->SetToolTip("Only for NPCs. The server turns monsters itself.");
	add_row("Direction", direction_field);

	box->Add(grid, wxSizerFlags().Expand().Border(wxALL, 5));
	note = new wxStaticText(parent, wxID_ANY, wxEmptyString);
	box->Add(note, wxSizerFlags().Expand().Border(wxALL, 5));

	kind_field->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
		ChangeCreature([this](SpawnHomeEdits::EntryLine& line) {
			const bool is_npc = kind_field->GetSelection() == kNpc;
			line.entry.kind = is_npc ? SpawnEntry::Kind::Npc : SpawnEntry::Kind::Monster;
			line.entry.direction = is_npc ? std::optional<int>(SOUTH) : std::nullopt;
		});
		ShowSelectedLine();
	});
	name_field->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
		ChangeCreature([this](SpawnHomeEdits::EntryLine& line) { line.entry.name = name_field->GetValue().utf8_string(); });
	});
	// The text event follows typing; the spin event would come only when the field is left.
	count_field->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
		ChangeCreature([this](SpawnHomeEdits::EntryLine& line) { line.count = count_field->GetValue(); });
	});
	time_field->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
		ChangeCreature([this](SpawnHomeEdits::EntryLine& line) { line.entry.spawntime = time_field->GetValue(); });
	});
	direction_field->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
		ChangeCreature([this](SpawnHomeEdits::EntryLine& line) { line.entry.direction = direction_field->GetSelection(); });
	});
	return box;
}

SpawnHomeEdits::EntryLine* SpawnHomeWindow::SelectedLine() {
	const int row = list->GetSelectedRow();
	return row >= 0 && std::cmp_less(row, lines.size()) ? &lines[row] : nullptr;
}

SpawnHomeEdits::EntryLine* SpawnHomeWindow::SelectedCreature() {
	auto* line = SelectedLine();
	return line && line->entry.kind != SpawnEntry::Kind::Raw ? line : nullptr;
}

void SpawnHomeWindow::FillList(int selected) {
	list->DeleteAllItems();
	for (const auto& line : lines) {
		list->AppendItem(RowOf(line));
	}
	if (!lines.empty()) {
		list->SelectRow(std::clamp(selected, 0, static_cast<int>(lines.size()) - 1));
	}
	ShowSelectedLine();
}

template <typename Change>
void SpawnHomeWindow::ChangeCreature(Change change) {
	auto* line = SelectedCreature();
	if (!line) {
		return;
	}
	change(*line);
	const auto row = RowOf(*line);
	for (unsigned column = 0; column < row.size(); ++column) {
		list->SetValue(row[column], list->GetSelectedRow(), column);
	}
	UpdateNote();
}

void SpawnHomeWindow::ShowSelectedLine() {
	const auto* line = SelectedCreature();
	const bool is_npc = line && line->entry.kind == SpawnEntry::Kind::Npc;
	for (wxWindow* field : std::initializer_list<wxWindow*>{kind_field, name_field, count_field, time_field}) {
		field->Enable(line != nullptr);
	}
	direction_field->Enable(is_npc);
	remove_button->Enable(SelectedLine() != nullptr);

	if (line) {
		// Filling the fields must not count as a change of the line.
		const auto shown = *line;
		const wxEventBlocker count_blocker(count_field, wxEVT_TEXT);
		const wxEventBlocker time_blocker(time_field, wxEVT_TEXT);
		kind_field->SetSelection(is_npc ? kNpc : kMonster);
		name_field->ChangeValue(wxString::FromUTF8(shown.entry.name));
		count_field->SetValue(shown.count);
		time_field->SetValue(shown.entry.spawntime.value_or(DEFAULT_SPAWN_TIME));
		direction_field->SetSelection(is_npc ? static_cast<int>(DirectionOf(shown.entry)) : wxNOT_FOUND);
	} else {
		name_field->ChangeValue(wxEmptyString);
	}
	UpdateNote();
}

void SpawnHomeWindow::UpdateNote() {
	const auto* line = SelectedCreature();
	wxString text;
	if (line && line->entry.name.empty()) {
		text = "Type the name of the creature.";
	} else if (line) {
		const bool is_npc = line->entry.kind == SpawnEntry::Kind::Npc;
		if (!g_creatures.knows(line->entry.name, is_npc)) {
			text = is_npc ? "The server has no NPC with this name." : "The server has no monster with this name.";
		}
	}
	note->SetLabel(text);
	ok_button->Enable(std::ranges::none_of(lines, [](const SpawnHomeEdits::EntryLine& any) {
		return any.entry.kind != SpawnEntry::Kind::Raw && any.entry.name.empty();
	}));
}

void SpawnHomeWindow::OnAdd() {
	lines.push_back({.entry = SpawnHomeEdits::MakeEntry("", false, g_gui.GetSpawnTime(), SOUTH)});
	FillList(static_cast<int>(lines.size()) - 1);
	name_field->SetFocus();
}

void SpawnHomeWindow::OnRemove() {
	if (const auto* line = SelectedLine()) {
		const auto index = line - lines.data();
		lines.erase(lines.begin() + index);
		FillList(static_cast<int>(index));
	}
}

void SpawnHomeWindow::OnOK() {
	auto entries = SpawnHomeEdits::EntriesOf(lines);
	const bool new_radius = radius_field->GetValue() != shown_radius;
	const bool new_entries = entries != edit_spawn->getEntries();
	if (new_radius) {
		edit_spawn->setSize(radius_field->GetValue());
	}
	if (new_entries) {
		edit_spawn->setEntries(std::move(entries));
	}
	EndModal(new_radius || new_entries ? 1 : 0);
}
