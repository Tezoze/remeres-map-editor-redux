//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_play_bar.h"

#include "ui/theme.h"
#include "util/image_manager.h"

#include <string_view>

QuestPlayBar::QuestPlayBar(wxWindow* parent) : wxPanel(parent) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	auto* buttons = new wxBoxSizer(wxHORIZONTAL);
	const wxSizerFlags flags = wxSizerFlags().CentreVertical().Border(wxRIGHT, FromDIP(6));
	const auto addButton = [&](const wxString& label, std::string_view icon, const wxString& tip, const std::function<void()>& action) {
		auto* button = new wxButton(this, wxID_ANY, label);
		button->SetBitmap(IMAGE_MANAGER.GetBitmapBundle(icon));
		button->SetToolTip(tip);
		button->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
		buttons->Add(button, flags);
		return button;
	};
	const auto call = [](const std::function<void()>& action) {
		if (action) {
			action();
		}
	};

	play_ = addButton("Play", ICON_PLAY, "Do the quest step by step, as a pretend player", [this] {
		if (on_play) {
			on_play(starts_->IsShown() ? static_cast<size_t>(starts_->GetSelection()) : 0);
		}
	});
	starts_ = new wxChoice(this, wxID_ANY);
	starts_->SetToolTip("What the player has done before");
	buttons->Add(starts_, wxSizerFlags(1).CentreVertical().Border(wxRIGHT, FromDIP(6)));
	undo_ = addButton("Undo", ICON_UNDO, "Takes the last step back (Ctrl+Z)", [this, call] { call(on_undo); });
	restart_ = addButton("Start again", ICON_ROTATE_LEFT, "Forgets every step", [this, call] { call(on_restart); });
	stop_ = addButton("Stop playing", ICON_STOP, "Back to the walks (Escape)", [this, call] { call(on_stop); });
	sizer->Add(buttons, wxSizerFlags().Expand());
	// On a line of its own, because beside the buttons a narrow window has no room for it.
	status_ = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
	status_->SetForegroundColour(Theme::Get(Theme::Role::Text));
	sizer->Add(status_, wxSizerFlags().Expand().Border(wxTOP, FromDIP(4)));
	SetSizer(sizer);
	ShowNothing();
}

void QuestPlayBar::ShowReady(const std::vector<std::string>& starts) {
	starts_->Clear();
	for (const std::string& start : starts) {
		starts_->Append(wxstr(start));
	}
	starts_->SetSelection(0);
	show(true, false);
}

void QuestPlayBar::ShowPlaying(const std::string& status, bool can_undo) {
	status_->SetLabelText(wxstr(status));
	status_->SetToolTip(wxstr(status));
	undo_->Enable(can_undo);
	restart_->Enable(can_undo);
	show(false, true);
}

void QuestPlayBar::ShowNothing() {
	show(false, false);
}

void QuestPlayBar::show(bool ready, bool playing) {
	play_->Show(ready || !playing);
	play_->Enable(ready);
	starts_->Show(ready && starts_->GetCount() > 1);
	status_->Show(playing);
	undo_->Show(playing);
	restart_->Show(playing);
	stop_->Show(playing);
	// The line of the status comes and goes, so the bar gets higher and lower.
	GetParent()->Layout();
	Layout();
}
