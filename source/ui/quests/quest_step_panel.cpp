//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_step_panel.h"

#include "ui/theme.h"
#include "util/image_manager.h"

#include <format>
#include <utility>

QuestStepPanel::QuestStepPanel(wxWindow* parent) : wxPanel(parent) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	title_ = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
	title_->SetFont(Theme::GetFont(11, true));
	sizer->Add(title_, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(6)));

	// Text controls have no margin of their own everywhere.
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
	page_sizer->Add(text_, wxSizerFlags(1).Expand().Border(wxALL, FromDIP(6)));
	page->SetSizer(page_sizer);
	sizer->Add(page, wxSizerFlags(1).Expand().Border(wxBOTTOM, FromDIP(6)));

	const auto addButton = [&](const wxString& label, std::string_view icon, const std::function<void()>& action) {
		auto* button = new wxButton(this, wxID_ANY, label);
		button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(icon));
		button->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
		sizer->Add(button, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(4)));
		return button;
	};
	missing_ = new wxStaticText(this, wxID_ANY, "");
	missing_->SetForegroundColour(Theme::Get(Theme::Role::Text));
	sizer->Add(missing_, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(6)));
	results_ = new wxChoice(this, wxID_ANY);
	results_->SetToolTip("What the step leads to");
	sizer->Add(results_, wxSizerFlags().Expand().Border(wxBOTTOM, FromDIP(4)));
	make_ = addButton("Do this step", ICON_PLAY, [this] {
		if (on_make) {
			on_make(static_cast<size_t>(results_->GetSelection()));
		}
	});
	jump_ = addButton("Go to map", ICON_LOCATION_ARROW, [this] { Jump(); });
	follow_ = addButton("Go to where it leads", ICON_ANGLES_RIGHT, [this] { follow(); });
	open_file_ = addButton("Open file", ICON_FOLDER_OPEN, [this] {
		if (on_open_file) {
			on_open_file();
		}
	});
	door_ = addButton("Behind this door...", ICON_DOOR_CLOSED, [this] {
		if (on_choose_door) {
			on_choose_door();
		}
	});
	SetSizer(sizer);
	ShowNothing("");
	HidePlay();
}

void QuestStepPanel::ShowStep(
	const rme::quest::StepText& text,
	size_t place_count,
	std::vector<rme::quest::StepDestination> destinations,
	bool has_door_choice
) {
	title_->SetLabelText(wxstr(text.title));
	std::string all;
	for (const std::string& line : text.lines) {
		all += line + "\n\n";
	}
	if (!text.shared_with.empty()) {
		all += "This answer is shared by: ";
		for (size_t i = 0; i < text.shared_with.size(); ++i) {
			all += (i > 0 ? ", " : "") + text.shared_with[i];
		}
		all += "\n\n";
	}
	all += std::format("{}\nline {}", text.source.name, text.source.line);
	text_->ChangeValue(wxstr(all));
	place_count_ = place_count;
	next_place_ = 0;
	destinations_ = std::move(destinations);
	next_destination_ = 0;
	open_file_->Enable();
	door_->Show(has_door_choice);
	showNextPlace();
	showNextDestination();
	Layout();
}

void QuestStepPanel::ShowNothing(const std::string& hint) {
	title_->SetLabelText("");
	text_->ChangeValue(wxstr(hint));
	place_count_ = 0;
	next_place_ = 0;
	destinations_.clear();
	next_destination_ = 0;
	open_file_->Disable();
	door_->Hide();
	showNextPlace();
	showNextDestination();
	Layout();
}

void QuestStepPanel::ShowPlay(const std::vector<std::string>& results, const std::string& missing) {
	results_->Clear();
	for (const std::string& result : results) {
		results_->Append(wxstr(result));
	}
	if (!results.empty()) {
		results_->SetSelection(0);
	}
	results_->Show(results.size() > 1);
	make_->Show(!results.empty());
	missing_->Show(results.empty() && !missing.empty());
	missing_->SetLabelText(wxstr(missing));
	missing_->Wrap(GetClientSize().x);
	Layout();
}

void QuestStepPanel::HidePlay() {
	ShowPlay({}, "");
}

void QuestStepPanel::FocusResults() {
	results_->SetFocus();
}

void QuestStepPanel::Jump() {
	if (place_count_ == 0 || !on_jump) {
		return;
	}
	const size_t place = next_place_;
	next_place_ = (next_place_ + 1) % place_count_;
	showNextPlace();
	on_jump(place);
}

void QuestStepPanel::showNextPlace() {
	jump_->Enable(place_count_ > 0);
	jump_->SetLabel(wxstr(place_count_ > 1 ? std::format("Go to map ({} of {})", next_place_ + 1, place_count_) : "Go to map"));
}

void QuestStepPanel::follow() {
	if (destinations_.empty() || !on_follow) {
		return;
	}
	const Position to = destinations_[next_destination_].at;
	next_destination_ = (next_destination_ + 1) % destinations_.size();
	showNextDestination();
	on_follow(to);
}

void QuestStepPanel::showNextDestination() {
	follow_->Show(!destinations_.empty());
	if (!destinations_.empty()) {
		follow_->SetLabel(destinations_[next_destination_].otherwise ? "Go to where it leads (else)" : "Go to where it leads");
	}
}
