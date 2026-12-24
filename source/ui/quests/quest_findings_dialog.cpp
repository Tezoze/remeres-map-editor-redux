//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_findings_dialog.h"

#include "palette/controls/palette_search_ctrl.h"
#include "ui/theme.h"
#include "util/image_manager.h"
#include "util/nanovg_table_ctrl.h"

#include <format>
#include <iterator>
#include <string_view>
#include <utility>

using namespace rme::quest;

namespace {

	/// Ids of rows. A group has only its own, and a line counts on from it.
	constexpr uint64_t GROUP_SIZE = uint64_t{1} << 32;

	uint64_t groupId(size_t group) {
		return (group + 1) * GROUP_SIZE;
	}

} // namespace

QuestFindingsDialog::QuestFindingsDialog(wxWindow* parent) :
	wxDialog(parent, wxID_ANY, "Findings", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX) {
	SetBackgroundColour(Theme::Get(Theme::Role::Surface));
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	const wxSizerFlags flags = wxSizerFlags().Expand().Border(wxLEFT | wxRIGHT | wxTOP, FromDIP(8));

	search_ = new PaletteSearchCtrl(this);
	search_->SetDescriptiveText("Number, NPC, file or text...");
	search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { fillList(); });
	sizer->Add(search_, flags);

	list_ = new NanoVGTableCtrl(this);
	list_->SetColumns({
		{.id = "finding", .title = "Finding", .width = 0, .align = NVG_ALIGN_LEFT, .sortable = false},
		{.id = "where", .title = "Where", .width = 340, .align = NVG_ALIGN_LEFT, .sortable = false},
	});
	list_->SetOnSelect([this](int, const TableRow& row) { select(&row); });
	list_->SetOnToggleGroup([this](int, const TableRow& row) { toggle(row); });
	list_->SetOnActivate([this](int, const TableRow& row) {
		if (row.is_group) {
			toggle(row);
		} else if (jump_->IsEnabled()) {
			jump();
		} else {
			showQuest();
		}
	});
	sizer->Add(list_, wxSizerFlags(1).Expand().Border(wxLEFT | wxRIGHT | wxTOP, FromDIP(8)));

	// A line of the list may be longer than the window is wide.
	auto* page = new wxPanel(this);
	page->SetBackgroundColour(Theme::Get(Theme::Role::Background));
	auto* page_sizer = new wxBoxSizer(wxVERTICAL);
	text_ = new wxTextCtrl(
		page,
		wxID_ANY,
		"",
		wxDefaultPosition,
		wxDefaultSize,
		wxTE_MULTILINE | wxTE_READONLY | wxTE_BESTWRAP | wxBORDER_NONE
	);
	text_->SetBackgroundColour(Theme::Get(Theme::Role::Background));
	text_->SetForegroundColour(Theme::Get(Theme::Role::Text));
	text_->SetMinSize(FromDIP(wxSize(-1, 62)));
	page_sizer->Add(text_, wxSizerFlags(1).Expand().Border(wxALL, FromDIP(6)));
	page->SetSizer(page_sizer);
	sizer->Add(page, flags);

	auto* buttons = new wxBoxSizer(wxHORIZONTAL);
	const auto addButton = [&](const wxString& label, std::string_view icon, void (QuestFindingsDialog::*action)()) {
		auto* button = new wxButton(this, wxID_ANY, label);
		button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(icon));
		button->Bind(wxEVT_BUTTON, [this, action](wxCommandEvent&) { (this->*action)(); });
		buttons->Add(button, wxSizerFlags().Border(wxRIGHT, FromDIP(6)));
		return button;
	};
	jump_ = addButton("Go to map", ICON_LOCATION_ARROW, &QuestFindingsDialog::jump);
	open_file_ = addButton("Open file", ICON_FOLDER_OPEN, &QuestFindingsDialog::openFile);
	show_quest_ = addButton("Show quest", ICON_LIST, &QuestFindingsDialog::showQuest);
	sizer->Add(buttons, wxSizerFlags().Border(wxALL, FromDIP(8)));
	SetSizer(sizer);

	SetMinSize(FromDIP(wxSize(640, 360)));
	SetSize(FromDIP(wxSize(1000, 600)));
	CenterOnParent();
	Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { Hide(); });
	Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
		if (event.GetKeyCode() == WXK_ESCAPE) {
			Hide();
		} else {
			event.Skip();
		}
	});
	select(nullptr);
}

void QuestFindingsDialog::ShowFindings(std::vector<FindingGroup> groups) {
	groups_ = std::move(groups);
	fillList();
}

void QuestFindingsDialog::fillList() {
	const wxString wanted = search_->GetValue().Lower().Trim().Trim(false);
	std::vector<TableRow> rows;
	for (size_t group = 0; group < groups_.size(); ++group) {
		std::vector<TableRow> lines;
		for (size_t line = 0; line < groups_[group].lines.size(); ++line) {
			const FindingLine& one = groups_[group].lines[line];
			if (!wxstr(one.text + "\n" + one.where).Lower().Contains(wanted)) {
				continue;
			}
			TableRow row;
			row.id = groupId(group) + line + 1;
			row.cells = {one.text, one.where};
			row.indent_level = 1;
			row.group_col = 0;
			lines.push_back(std::move(row));
		}
		if (lines.empty()) {
			continue;
		}
		TableRow title;
		title.id = groupId(group);
		title.cells = {std::format("{} ({})", groups_[group].title, lines.size()), ""};
		title.group_col = 0;
		title.is_group = true;
		// Who searches wants to see what was found.
		title.is_expanded = !wanted.empty() || !folded_[groups_[group].kind];
		rows.push_back(title);
		if (title.is_expanded) {
			rows.insert(rows.end(), std::make_move_iterator(lines.begin()), std::make_move_iterator(lines.end()));
		}
	}
	list_->ClearSelection();
	list_->SetRows(std::move(rows));
	select(nullptr);
}

void QuestFindingsDialog::select(const TableRow* row) {
	selected_ = row && !row->is_group ? &groups_[row->id / GROUP_SIZE - 1].lines[row->id % GROUP_SIZE - 1] : nullptr;
	text_->ChangeValue(selected_ ? wxstr(selected_->text + "\n" + selected_->where) : wxString());
	jump_->Enable(selected_ && selected_->at);
	open_file_->Enable(selected_ && selected_->source);
	show_quest_->Enable(selected_ && selected_->quest);
}

void QuestFindingsDialog::toggle(const TableRow& row) {
	const uint64_t id = row.id;
	bool& folded = folded_[groups_[id / GROUP_SIZE - 1].kind];
	folded = !folded;
	fillList();
	list_->SelectById(id);
}

void QuestFindingsDialog::jump() {
	if (selected_ && selected_->at && on_jump) {
		on_jump(*selected_->at);
	}
}

void QuestFindingsDialog::openFile() {
	if (selected_ && selected_->source && on_open_file) {
		on_open_file(*selected_->source);
	}
}

void QuestFindingsDialog::showQuest() {
	if (selected_ && selected_->quest && on_show_quest) {
		on_show_quest(*selected_->quest);
	}
}
