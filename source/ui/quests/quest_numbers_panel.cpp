//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_numbers_panel.h"

#include "ui/theme.h"
#include "util/number_input.h"

#include <format>
#include <limits>
#include <utility>

using namespace rme::quest;

namespace {

	constexpr std::string_view HINT = "A quest remembers how far a player is in quest numbers. One that was never set is 0.\n"
									  "When a number is changed here, it changes everywhere in this quest, but the characters that are "
									  "already saved keep the old one.";

} // namespace

QuestNumbersPanel::QuestNumbersPanel(
	wxWindow* parent,
	const QuestFile& quest,
	std::function<std::optional<uint32_t>()> free_number,
	OnEdit on_edit
) :
	wxPanel(parent), free_number_(std::move(free_number)), on_edit_(std::move(on_edit)) {
	SetBackgroundColour(parent->GetBackgroundColour());
	// The title of the section around it is bold.
	SetFont(Theme::GetFont(9, false));
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	auto* hint = new wxStaticText(this, wxID_ANY, wxstr(HINT));
	hint->SetForegroundColour(Theme::Get(Theme::Role::TextSubtle));
	hint->Wrap(FromDIP(520));
	sizer->Add(hint, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(8)));

	auto* grid = new wxFlexGridSizer(4, FromDIP(4), FromDIP(8));
	grid->AddGrowableCol(0, 1);
	for (const char* title : {"Name", "Number", "", ""}) {
		auto* text = new wxStaticText(this, wxID_ANY, title);
		text->SetForegroundColour(Theme::Get(Theme::Role::TextSubtle));
		grid->Add(text);
	}
	for (const QuestNumber& number : quest.numbers) {
		addNumber(grid, number, true);
	}
	for (const QuestNumber& number : quest.uses) {
		addNumber(grid, number, false);
	}
	sizer->Add(grid, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(6)));

	auto* add = new wxButton(this, wxID_ANY, "+ Add a number", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
	add->SetToolTip("Adds the lowest number that is free");
	add->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		const std::optional<uint32_t> number = free_number_();
		if (!number) {
			showProblem("There is no free number left.");
			return;
		}
		edit([number](QuestFile file) {
			std::string name = UnusedNumberName(file);
			return WithNumber(std::move(file), std::move(name), *number, true);
		});
	});
	sizer->Add(add, wxSizerFlags().Border(wxBOTTOM, FromDIP(6)));

	problem_ = new wxStaticText(this, wxID_ANY, "");
	problem_->SetForegroundColour(Theme::Get(Theme::Role::Error));
	sizer->Add(problem_, wxSizerFlags().Expand());
	SetSizer(sizer);
}

bool QuestNumbersPanel::Commit() {
	for (const std::function<bool()>& commit : commits_) {
		if (!commit()) {
			return false;
		}
	}
	return true;
}

void QuestNumbersPanel::addNumber(wxFlexGridSizer* grid, const QuestNumber& number, bool own) {
	const uint32_t old = number.number;
	addText(grid, number.name, 160, [old](const std::string& typed) -> Edit {
		return [old, typed](QuestFile file) { return WithNumberNamed(std::move(file), old, typed); };
	});
	addText(grid, std::format("{}", old), 90, [old](const std::string& typed) -> Edit {
		const auto to = static_cast<uint32_t>(ResolveNumberInput(typed, 0, std::numeric_limits<uint32_t>::max(), 0));
		return [old, to](QuestFile file) { return WithNumberChanged(std::move(file), old, to); };
	});

	auto* belongs = new wxCheckBox(this, wxID_ANY, "Belongs to this quest");
	belongs->SetForegroundColour(Theme::Get(Theme::Role::Text));
	belongs->SetToolTip("Only the quest a number belongs to may change it. Others may look at it");
	belongs->SetValue(own);
	belongs->Bind(wxEVT_CHECKBOX, [this, old](wxCommandEvent& event) {
		edit([old, checked = event.IsChecked()](QuestFile file) -> Edited { return WithNumberOwned(std::move(file), old, checked); });
	});
	grid->Add(belongs, wxSizerFlags().CentreVertical());

	auto* remove = new wxButton(this, wxID_ANY, wxString::FromUTF8("\xE2\x88\x92"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
	remove->SetToolTip("Remove");
	remove->Bind(wxEVT_BUTTON, [this, old](wxCommandEvent&) {
		edit([old](QuestFile file) { return WithoutNumber(std::move(file), old); });
	});
	grid->Add(remove, wxSizerFlags().CentreVertical());
}

void QuestNumbersPanel::addText(wxSizer* grid, const std::string& text, int width, std::function<Edit(const std::string& typed)> edit_of) {
	auto* control = new wxTextCtrl(this, wxID_ANY, wxstr(text), wxDefaultPosition, FromDIP(wxSize(width, -1)), wxTE_PROCESS_ENTER);
	control->SetBackgroundColour(Theme::Get(Theme::Role::Background));
	control->SetForegroundColour(Theme::Get(Theme::Role::Text));
	grid->Add(control, wxSizerFlags(1).Expand());

	const auto commit = [this, control, text, edit_of = std::move(edit_of)] {
		const std::string typed = control->GetValue().utf8_string();
		if (outdated_ || typed == text) {
			return true;
		}
		if (!edit(edit_of(typed))) {
			control->ChangeValue(wxstr(text));
			return false;
		}
		return true;
	};
	commits_.emplace_back(commit);
	control->Bind(wxEVT_TEXT_ENTER, [commit](wxCommandEvent&) { commit(); });
	control->Bind(wxEVT_KILL_FOCUS, [commit](wxFocusEvent& event) {
		commit();
		event.Skip();
	});
}

bool QuestNumbersPanel::edit(const Edit& change) {
	if (outdated_) {
		return true;
	}
	if (const auto problem = on_edit_(change)) {
		showProblem(*problem);
		return false;
	}
	outdated_ = true;
	return true;
}

void QuestNumbersPanel::showProblem(const std::string& problem) {
	problem_->SetLabelText(wxstr(problem));
	problem_->Wrap(GetClientSize().x);
	Layout();
}
