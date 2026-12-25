//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_return_bar.h"

#include "ui/theme.h"

QuestReturnBar::QuestReturnBar(wxWindow* parent) : wxPanel(parent) {
	SetBackgroundColour(Theme::Get(Theme::Role::Surface));
	auto* sizer = new wxBoxSizer(wxHORIZONTAL);
	auto* back = new wxButton(this, wxID_ANY, "Back to the quest");
	back->SetToolTip("Shows the quest windows again");
	back->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		if (on_back) {
			on_back();
		}
	});
	sizer->Add(back, wxSizerFlags().CentreVertical().Border(wxALL, FromDIP(4)));
	auto* text = new wxStaticText(
		this, wxID_ANY, "The quest window waits while you look at the map.", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END
	);
	text->SetForegroundColour(Theme::Get(Theme::Role::Text));
	sizer->Add(text, wxSizerFlags(1).CentreVertical().Border(wxLEFT | wxRIGHT, FromDIP(4)));
	SetSizer(sizer);
}
